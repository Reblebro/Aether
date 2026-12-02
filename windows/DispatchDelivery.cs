using System.Text;
using System.Text.RegularExpressions;

namespace Aether.Dispatch;

// Native Windows delivery contract. No network, page scripts, composer edits,
// clipboard reads, send actions or automatic retry. UI must own approval and
// provide the fresh live WebView snapshot and a durable queue claim.
internal enum DeliveryResult
{
    Ok, Invalid, Private, Profile, Destination, Unavailable, Loading,
    UnknownState, Busy, Restricted, DraftPresent, NavigationChanged,
    Duplicate, Cancelled, ClaimRefused, CopyUnknown, CopiedNotSent
}
internal enum PageReadiness { Unknown, Ready, LoggedOut, Busy, Restricted, Disabled }
internal sealed record DeliveryTarget(string Project, uint Worker, string Uri, string Profile, string Id, Guid? Tab = null);
internal sealed record DeliveryView(string? Uri, string Profile, Guid Tab, ulong Navigation,
    bool Private, bool Exists, bool Loading, bool Failed, PageReadiness Readiness,
    bool DraftKnown, bool DraftPresent, uint MatchingTabs);

internal sealed class DeliveryReview
{
    internal DeliveryTarget Target { get; }
    internal string Text { get; }
    internal Guid Tab { get; }
    internal ulong Navigation { get; }
    private int attempted, cancelled;
    internal DeliveryReview(DeliveryTarget target, DeliveryView view, string text)
    { Target = target; Text = text; Tab = view.Tab; Navigation = view.Navigation; }
    internal bool Attempted => Volatile.Read(ref attempted) != 0;
    internal bool Cancelled => Volatile.Read(ref cancelled) != 0;
    internal bool TakeAttempt() => Interlocked.CompareExchange(ref attempted, 1, 0) == 0;
    internal void Cancel() => Interlocked.Exchange(ref cancelled, 1);
}

internal static class DispatchDelivery
{
    internal const int MaxBytes = 256 * 1024;
    private static readonly UTF8Encoding Utf8 = new(false, true);
    private static readonly Regex DestinationPattern = new(
        @"\Ahttps://chatgpt\.com/(?:g/g-[A-Za-z0-9_-]+/)?c/[A-Za-z0-9_-]{1,128}\z",
        RegexOptions.CultureInvariant | RegexOptions.NonBacktracking);
    private static readonly Regex IdPattern = new(@"\A[A-Za-z0-9_-]{1,128}\z",
        RegexOptions.CultureInvariant | RegexOptions.NonBacktracking);
    internal static bool Destination(string? uri) =>
        uri is {Length: > 0 and <= 2048} && DestinationPattern.IsMatch(uri);
    private static bool Id(string? value) =>
        value is {Length: > 0 and <= 128} && IdPattern.IsMatch(value);
    private static bool TextValid(string? value, int limit)
    {
        if (string.IsNullOrEmpty(value) || value.Length > limit) return false;
        foreach (char c in value)
            if ((c < 32 && c != '\t' && c != '\r' && c != '\n') || c == 127) return false;
        try { return Utf8.GetByteCount(value) <= limit; }
        catch (EncoderFallbackException) { return false; }
    }
    internal static bool Prompt(string? text) => TextValid(text, MaxBytes);
    internal static bool Project(string? project) =>
        TextValid(project, 80) && project!.IndexOfAny(['\r','\n','\t']) < 0;
    internal static DeliveryResult Check(DeliveryTarget? t, DeliveryView? v)
    {
        if (t is null || v is null || !Project(t.Project) || t.Worker is < 1 or > 1000 ||
            !Destination(t.Uri) || !Id(t.Id) || t.Profile != "normal")
            return DeliveryResult.Invalid;
        if (v.Private) return DeliveryResult.Private;
        if (!v.Exists || v.Tab == Guid.Empty || v.Failed) return DeliveryResult.Unavailable;
        if (v.Profile != t.Profile) return DeliveryResult.Profile;
        if (!string.Equals(t.Uri, v.Uri, StringComparison.Ordinal) ||
            (t.Tab.HasValue && t.Tab.Value != v.Tab) || v.MatchingTabs != 1)
            return DeliveryResult.Destination;
        if (v.Loading) return DeliveryResult.Loading;
        switch (v.Readiness)
        {
            case PageReadiness.Ready: break;
            case PageReadiness.Busy: return DeliveryResult.Busy;
            case PageReadiness.Restricted: return DeliveryResult.Restricted;
            case PageReadiness.LoggedOut: case PageReadiness.Disabled: return DeliveryResult.Unavailable;
            default: return DeliveryResult.UnknownState;
        }
        if (!v.DraftKnown) return DeliveryResult.UnknownState;
        return v.DraftPresent ? DeliveryResult.DraftPresent : DeliveryResult.Ok;
    }
    internal static DeliveryResult Prepare(DeliveryTarget t, DeliveryView v, string text, out DeliveryReview? review)
    {
        review = null;
        var check = Check(t, v);
        if (check != DeliveryResult.Ok) return check;
        if (!Prompt(text)) return DeliveryResult.Invalid;
        review = new DeliveryReview(t, v, text);
        return DeliveryResult.Ok;
    }
    private static DeliveryResult Recheck(DeliveryReview r, DeliveryView? v)
    {
        var result = Check(r.Target with {Tab = r.Tab}, v);
        if (result != DeliveryResult.Ok) return result;
        return v!.Navigation == r.Navigation ? DeliveryResult.Ok : DeliveryResult.NavigationChanged;
    }
    // Run synchronously on the trusted UI thread. The claim must atomically
    // verify the immutable job content, registration, pause/stop state and
    // persist the one-shot review before any clipboard write. Neither callback
    // may pump events; no claim or copy failure is automatically retried.
    internal static DeliveryResult CopyReviewed(DeliveryReview? review, bool approved,
        Func<DeliveryView?> snapshot, Func<DeliveryReview,bool> durableClaim, Func<string,bool> copy)
    {
        if (review is null || snapshot is null || durableClaim is null || copy is null)
            return DeliveryResult.Invalid;
        if (!approved || review.Cancelled) return DeliveryResult.Cancelled;
        if (review.Attempted) return DeliveryResult.Duplicate;
        DeliveryResult check;
        try { check = Recheck(review, snapshot()); }
        catch { return DeliveryResult.Unavailable; }
        if (check != DeliveryResult.Ok) return check;
        if (!review.TakeAttempt()) return DeliveryResult.Duplicate;
        if (review.Cancelled) return DeliveryResult.Cancelled;
        // An exception could follow a committed durable claim. Treat it as
        // uncertain, rather than permit a replay or report no side effects.
        try
        {
            if (!durableClaim(review)) return DeliveryResult.ClaimRefused;
            if (review.Cancelled || Recheck(review, snapshot()) != DeliveryResult.Ok)
                return DeliveryResult.CopyUnknown;
            return copy(review.Text) ? DeliveryResult.CopiedNotSent : DeliveryResult.CopyUnknown;
        }
        catch { return DeliveryResult.CopyUnknown; }
    }
}
