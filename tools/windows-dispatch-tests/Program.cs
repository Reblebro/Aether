using System.IO;
using Aether.Dispatch;
using System.Text;
using System.Windows;

internal static class Program
{
    private const string Uri1 = "https://chatgpt.com/c/fixture-1";
    private const string Uri2 = "https://chatgpt.com/c/fixture-2";
    private static int checks;
    private static void Check(bool result, string name)
    {
        if (!result) throw new InvalidOperationException(name);
        checks++;
    }
    [STAThread]
    private static void Main()
    {
        var tab=Guid.NewGuid();
        var target=new DeliveryTarget("!Scale",2,Uri1,"normal","job-1");
        var view=new DeliveryView(Uri1,"normal",tab,3,false,true,false,false,PageReadiness.Ready,true,false,1);
        const string message="Worker 2\nLine 2\t☃\n";
        DeliveryView current=view;
        int claims=0,copies=0;
        bool allow=true,mutate=false,throwClaim=false,throwCopy=false,copyFail=false;
        DeliveryView? Snapshot()=>current;
        bool Claim(DeliveryReview r)
        {
            Check(r.Target==target && r.Text==message,"immutable exact claim");
            claims++;
            if(mutate)current=current with {Navigation=4};
            if(throwClaim)throw new IOException("uncertain claim");
            return allow;
        }
        bool Copy(string text)
        {
            copies++;Check(text==message,"exact copied text");
            if(throwCopy)throw new IOException("uncertain copy");
            return !copyFail;
        }
        DeliveryReview Review()
        {
            Check(DispatchDelivery.Prepare(target,view,message,out var r)==DeliveryResult.Ok && r!=null,"prepare");
            return r!;
        }
        Check(DispatchDelivery.Destination(Uri1),"plain route");
        Check(DispatchDelivery.Destination("https://chatgpt.com/g/g-example-aether/c/fixture-1"),"project route");
        foreach(string bad in new[]{Uri1+"/",Uri1+"?x=1",Uri1+"#x",Uri1+"\n","http://chatgpt.com/c/a",
            "https://chatgpt.com.evil/c/a","https://chatgpt.com@evil/c/a","https://chatgpt.com:443/c/a",
            "https://chatgpt.com/c/a%2Fb","https://chatgpt.com/g/../c/a","https://chatgpt.com/c/",
            "https://chatgpt.com/c/"+new string('a',129),"http://127.0.0.1:8080/c/a"})
            Check(!DispatchDelivery.Destination(bad),"reject route");
        Check(DispatchDelivery.Prompt(message),"UTF8 multiline");
        Check(DispatchDelivery.Prompt(new string('x',DispatchDelivery.MaxBytes)),"max bytes");
        Check(!DispatchDelivery.Prompt(new string('x',DispatchDelivery.MaxBytes+1)),"oversize");
        Check(!DispatchDelivery.Prompt(new string('雪',DispatchDelivery.MaxBytes/2)),"UTF8 byte limit");
        foreach(string bad in new[]{"","x\0y","\u001b","\u007f","\ud800","\udfff"})
            Check(!DispatchDelivery.Prompt(bad),"reject malformed text");
        Check(DispatchDelivery.Project("Parallax IPA")&&DispatchDelivery.Project("!Scale"),"project labels");
        Check(!DispatchDelivery.Project("Aether\nOther"),"reject control in project");
        Check(DispatchDelivery.Check(target,view)==DeliveryResult.Ok,"ready");
        foreach(var item in new[]{
            (view with {Private=true},DeliveryResult.Private),
            (view with {Profile="wrong"},DeliveryResult.Profile),
            (view with {Uri=Uri2},DeliveryResult.Destination),
            (view with {MatchingTabs=2},DeliveryResult.Destination),
            (view with {MatchingTabs=0},DeliveryResult.Destination),
            (view with {Exists=false},DeliveryResult.Unavailable),
            (view with {Failed=true},DeliveryResult.Unavailable),
            (view with {Tab=Guid.Empty},DeliveryResult.Unavailable),
            (view with {Loading=true},DeliveryResult.Loading),
            (view with {Readiness=PageReadiness.Unknown},DeliveryResult.UnknownState),
            (view with {Readiness=PageReadiness.Busy},DeliveryResult.Busy),
            (view with {Readiness=PageReadiness.Restricted},DeliveryResult.Restricted),
            (view with {Readiness=PageReadiness.Disabled},DeliveryResult.Unavailable),
            (view with {Readiness=PageReadiness.LoggedOut},DeliveryResult.Unavailable),
            (view with {DraftKnown=false},DeliveryResult.UnknownState),
            (view with {DraftPresent=true},DeliveryResult.DraftPresent)})
            Check(DispatchDelivery.Check(target,item.Item1)==item.Item2,"readiness refusal");
        Check(DispatchDelivery.Check(target with {Worker=0},view)==DeliveryResult.Invalid,"invalid worker");
        Check(DispatchDelivery.Check(target with {Tab=Guid.NewGuid()},view)==DeliveryResult.Destination,"wrong tab");
        var r=Review();
        Check(DispatchDelivery.CopyReviewed(r,false,Snapshot,Claim,Copy)==DeliveryResult.Cancelled&&claims==0&&copies==0,"no approval");
        current=view with {Navigation=4};
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.NavigationChanged&&claims==0,"stale navigation");
        current=view with {DraftPresent=true};
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.DraftPresent&&claims==0,"new draft");
        current=view;
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.CopiedNotSent&&claims==1&&copies==1,"copy not sent");
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.Duplicate&&copies==1,"repeat rejected");
        r=Review();r.Cancel();
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.Cancelled&&claims==1,"cancel");
        r=Review();allow=false;
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.ClaimRefused&&copies==1,"durable claim refused");
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.Duplicate,"no retry");
        allow=true;r=Review();mutate=true;
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.CopyUnknown&&copies==1,"navigation during claim");
        mutate=false;current=view;r=Review();throwClaim=true;
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.CopyUnknown&&copies==1,"claim exception uncertain");
        throwClaim=false;r=Review();copyFail=true;
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.CopyUnknown&&copies==2,"copy refusal uncertain");
        copyFail=false;r=Review();throwCopy=true;
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,Copy)==DeliveryResult.CopyUnknown&&copies==3,"copy exception uncertain");
        throwCopy=false;
        // Real WPF clipboard transfer on isolated Windows CI only.
        Clipboard.SetDataObject("fixture sentinel",false);
        r=Review();
        Check(DispatchDelivery.CopyReviewed(r,true,Snapshot,Claim,text=>{
            Clipboard.SetDataObject(text,false);return true;
        })==DeliveryResult.CopiedNotSent,"native clipboard copy");
        Check(Clipboard.GetText(TextDataFormat.UnicodeText)==message,"native Unicode exact clipboard");
        Clipboard.Clear();
        Console.WriteLine($"PASS {checks} Windows delivery guard and native clipboard checks; zero page sends");
        NativeBrowserWitness.Run(Check);
        Console.WriteLine($"PASS {checks} Windows guard and browser-boundary checks");
    }
}
