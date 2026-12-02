using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

// Pure structured directive gateway for Windows. No browser, clipboard, file,
// network, provider or queue side effects. The host owns the normal-profile
// registry, owner review and durable transaction, including duplicate protection.
internal static class DispatchRouter
{
    internal const int MaxBodyBytes = 240000;
    internal const int MaxEnvelopeBytes = MaxBodyBytes + 4096;
    internal const int MaxWorkers = 1000;
    internal const int MaxBatchBytes = 16 * 1024 * 1024;
    private static readonly UTF8Encoding Utf8 = new(false, true);
    private static readonly Regex Id = new(@"\A[A-Za-z0-9_.-]{1,128}\z", RegexOptions.CultureInvariant);
    private static readonly Regex Destination = new(@"\Ahttps://chatgpt\.com/(?:g/g-[A-Za-z0-9_-]+/)?c/[A-Za-z0-9_-]{1,128}\z", RegexOptions.CultureInvariant);
    private static readonly StringComparer Exact = StringComparer.Ordinal;
    internal sealed record Registration(string Project, int Worker, string Url, string Profile = "normal");
    internal sealed record Row(string Project, int Worker, string Url, string Text);
    internal sealed class Plan
    {
        private readonly byte[] source;
        internal string Id { get; }
        internal string Command { get; }
        internal bool Pause { get; }
        internal ReadOnlyCollection<Row> Rows { get; }
        internal Plan(byte[] source, string id, string command, bool pause, List<Row> rows)
        {
            this.source = (byte[])source.Clone();
            Id = id; Command = command; Pause = pause;
            Rows = Array.AsReadOnly(rows.ToArray());
        }
        internal byte[] Source() => (byte[])source.Clone();
    }

    private static int Bytes(string value) => Utf8.GetByteCount(value);
    private static bool Label(string? value, int max) =>
        !string.IsNullOrEmpty(value) && Bytes(value) <= max &&
        !value.Any(c => c < 32 || c == 127);
    internal static bool ValidDestination(string? url) =>
        url is not null && url.Length <= 2048 && Destination.IsMatch(url);
    private static FormatException Invalid(string message) => new(message);
    private static bool Space(char c) => c is ' ' or '\t' or '\r' or '\n' or '\v' or '\f';

    internal static Plan Preview(ReadOnlySpan<byte> envelope,
        IEnumerable<Registration> registry, bool privateProfile)
    {
        if (privateProfile) throw Invalid("Private profile cannot use Dispatch");
        if (envelope.Length == 0 || envelope.Length > MaxEnvelopeBytes || envelope.Contains((byte)0))
            throw Invalid("Invalid directive size or encoding");
        string source;
        try { source = Utf8.GetString(envelope); }
        catch (DecoderFallbackException) { throw Invalid("Invalid directive UTF-8"); }
        int split = source.IndexOf("\n\n", StringComparison.Ordinal);
        if (split < 0 || Bytes(source[..split]) > 4096)
            throw Invalid("Invalid directive header");
        string[] lines = source[..split].Split('\n');
        if (lines[0] != "AETHER-DIRECTIVE/1") throw Invalid("Unsupported directive version");
        var fields = new Dictionary<string,string>(Exact);
        foreach (string line in lines.Skip(1))
        {
            int colon = line.IndexOf(": ", StringComparison.Ordinal);
            if (colon < 0) throw Invalid("Malformed directive field");
            string key = line[..colon];
            if (key is not ("Command" or "ID" or "Project" or "Workers") ||
                !fields.TryAdd(key, line[(colon + 2)..]))
                throw Invalid("Unknown or duplicate directive field");
        }
        if (!fields.TryGetValue("ID", out string? id) || !Id.IsMatch(id) ||
            !fields.TryGetValue("Command", out string? command))
            throw Invalid("Missing directive identity or command");
        string body = source[(split + 2)..];
        if (Bytes(body) > MaxBodyBytes) throw Invalid("Directive body too large");
        fields.TryGetValue("Project", out string? project);
        fields.TryGetValue("Workers", out string? workers);
        bool pause = command == "Pause all swarms";
        bool all = command == "Run all swarms";
        string? fixedProject = command switch
        {
            "Run Naroth Swarm" => "Naroth",
            "Run Aether Swarm" => "Aether",
            "Run Parallax IPA Swarm" => "Parallax",
            _ => null
        };
        var selected = new HashSet<int>();
        if (fixedProject != null)
        {
            if (project != null || workers != null) throw Invalid("Unexpected target fields");
            project = fixedProject;
        }
        else if (all || pause)
        {
            if (project != null || workers != null) throw Invalid("Unexpected target fields");
        }
        else if (command == "Continue selected workers")
        {
            if (!Label(project, 80) || string.IsNullOrEmpty(workers))
                throw Invalid("Selected workers require a project and worker list");
            foreach (string token in workers.Split(','))
            {
                if (token.Length is < 1 or > 4 || token.Any(c => c < '0' || c > '9') ||
                    !int.TryParse(token, NumberStyles.None, CultureInfo.InvariantCulture, out int n) ||
                    n is < 1 or > MaxWorkers || !selected.Add(n))
                    throw Invalid("Invalid or duplicate worker");
            }
        }
        else throw Invalid("Unsupported command");
        if (pause)
        {
            if (body.Length != 0) throw Invalid("Pause cannot carry a directive");
            return new Plan(envelope.ToArray(), id, command, true, new());
        }
        if (body.Any(c => (c < 32 && c is not ('\n' or '\r' or '\t')) || c == 127) ||
            !body.Any(c => !Space(c)))
            throw Invalid("Empty or invalid directive body");

        // Registry is supplied by the host, never by the imported envelope.
        // Bound enumeration to avoid unbounded native work and reject ambiguity.
        var rows = new List<Row>();
        var identities = new HashSet<(string,int)>();
        var urls = new HashSet<string>(Exact);
        int total = 0, seen = 0;
        foreach (Registration item in registry)
        {
            if (++seen > 10000) throw Invalid("Registry exceeds supported bound");
            if (item == null || !Label(item.Project, 80) || item.Worker is < 1 or > MaxWorkers ||
                !ValidDestination(item.Url) || item.Profile != "normal" ||
                !identities.Add((item.Project, item.Worker)) || !urls.Add(item.Url))
                throw Invalid("Unsafe or ambiguous registered destination");
            if ((!all && !Exact.Equals(item.Project, project)) ||
                (selected.Count != 0 && !selected.Contains(item.Worker))) continue;
            if (rows.Count >= MaxWorkers) throw Invalid("Too many batch destinations");
            string number = item.Worker.ToString(CultureInfo.InvariantCulture);
            string text = $"Project: {item.Project}\nWorker {number}\nDirective: {id}\n\n{body}";
            int size = Bytes(text);
            if (size > 262144 || size > MaxBatchBytes - total)
                throw Invalid("Batch exceeds local size limit");
            rows.Add(new Row(item.Project, item.Worker, item.Url, text));
            total += size;
        }
        if (rows.Count == 0 || (selected.Count != 0 && rows.Count != selected.Count))
            throw Invalid("No registered destinations or selected worker missing");
        // SQLite BINARY orders UTF-8 bytes, not UTF-16 code units. Match Linux.
        rows.Sort((a,b) =>
        {
            int n = Utf8.GetBytes(a.Project).AsSpan().SequenceCompareTo(Utf8.GetBytes(b.Project));
            return n != 0 ? n : a.Worker.CompareTo(b.Worker);
        });
        return new Plan(envelope.ToArray(), id, command, false, rows);
    }

    // Call inside the host's exclusive registry/queue transaction immediately
    // before committing. Never treat revalidation alone as owner approval.
    internal static bool MatchesCurrent(Plan approved, IEnumerable<Registration> registry,
        bool privateProfile)
    {
        if (privateProfile) return false;
        try
        {
            Plan current = Preview(approved.Source(), registry, privateProfile);
            return approved.Pause == current.Pause && approved.Id == current.Id &&
                approved.Command == current.Command && approved.Rows.SequenceEqual(current.Rows);
        }
        catch (FormatException) { return false; }
        catch (EncoderFallbackException) { return false; }
    }
}
