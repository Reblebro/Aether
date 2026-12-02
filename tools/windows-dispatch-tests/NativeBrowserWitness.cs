using System.IO;
using System.Text;
using System.Text.Json;
using System.Windows;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.Wpf;
using Aether.Dispatch;

// Test-only controlled WebView2 content, with a unique temporary profile.
// All page resource requests are fulfilled locally or denied. No provider
// login, actual conversation access, real file attachments, or network send.
internal static class NativeBrowserWitness
{
    private const string DraftUri="https://chatgpt.com/c/aether-w2-fixture-draft";
    private const string EmptyUri="https://chatgpt.com/c/aether-w2-fixture-empty";
    private const string Draft="Unsent owner draft";
    private const string Prompt="Worker 2\nNative WebView2 ☃\n";
    private const string Html="""
        <!doctype html><meta charset="utf-8"><title>Aether isolated fixture</title>
        <textarea id="draft"></textarea><input id="attachment" type="file"><button id="send">Send</button>
        <script>
        window.mutations=0;
        if(location.pathname.endsWith('-draft')){
          document.querySelector('#draft').value='Unsent owner draft';
          const transfer=new DataTransfer();
          transfer.items.add(new File(['fixture attachment'],'fixture.txt',{type:'text/plain'}));
          document.querySelector('#attachment').files=transfer.files;
        }
        for(const type of ['input','paste','change']) document.addEventListener(type,()=>window.mutations++);
        document.querySelector('#send').addEventListener('click',()=>window.mutations++);
        </script>
        """;
    private sealed class State
    {
        internal Guid Tab=Guid.NewGuid();
        internal ulong Epoch;
        internal bool Loading=true, Failed=true;
    }
    internal static void Run(Action<bool,string> require)
    {
        string root=Path.Combine(Path.GetTempPath(),"aether-dispatch-witness-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var app=new Application{ShutdownMode=ShutdownMode.OnExplicitShutdown};
        var view=new WebView2();
        var window=new Window{Title="Aether isolated delivery fixture",Width=760,Height=480,Content=view};
        Exception? failure=null;bool started=false;
        window.Loaded+=async (_,_)=>{
            if(started)return;
            started=true;
            try{await Exercise(view,root,require);}
            catch(Exception e){failure=e;}
            finally{view.Dispose();window.Close();app.Shutdown();}
        };
        app.Run(window);
        try{Directory.Delete(root,true);}catch(IOException){}catch(UnauthorizedAccessException){}
        if(failure!=null)throw new InvalidOperationException("Native WebView2 delivery witness failed",failure);
    }
    private static async Task Exercise(WebView2 view,string root,Action<bool,string> require)
    {
        var env=await CoreWebView2Environment.CreateAsync(null,root);
        await view.EnsureCoreWebView2Async(env);
        var core=view.CoreWebView2;
        var state=new State();
        int localDocuments=0, claims=0, copies=0;
        core.Settings.AreHostObjectsAllowed=false;
        core.Settings.IsWebMessageEnabled=false;
        core.Settings.AreDevToolsEnabled=false;
        core.Settings.IsPasswordAutosaveEnabled=false;
        core.Settings.IsGeneralAutofillEnabled=false;
        core.AddWebResourceRequestedFilter("*",CoreWebView2WebResourceContext.All,CoreWebView2WebResourceRequestSourceKinds.All);
        core.WebResourceRequested+=(_,e)=>{
            bool allowed=e.Request.Method=="GET"&&(e.Request.Uri==DraftUri||e.Request.Uri==EmptyUri);
            if(allowed)localDocuments++;
            var bytes=Encoding.UTF8.GetBytes(allowed?Html:"Fixture blocked request");
            e.Response=env.CreateWebResourceResponse(new MemoryStream(bytes,false),allowed?200:403,
                allowed?"OK":"Forbidden","Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; connect-src 'none'; form-action 'none'");
        };
        core.NavigationStarting+=(_,e)=>{
            state.Epoch++;state.Loading=true;state.Failed=true;
            if(e.Uri!=DraftUri&&e.Uri!=EmptyUri)e.Cancel=true;
        };
        core.SourceChanged+=(_,_)=>state.Epoch++;
        core.NavigationCompleted+=(_,e)=>{state.Loading=false;state.Failed=!e.IsSuccess;};
        core.ProcessFailed+=(_,_)=>{state.Epoch++;state.Loading=false;state.Failed=true;};
        core.NewWindowRequested+=(_,e)=>e.Handled=true;
        core.PermissionRequested+=(_,e)=>e.State=CoreWebView2PermissionState.Deny;
        async Task Navigate(string uri)
        {
            var completion=new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
            void Done(object? sender,CoreWebView2NavigationCompletedEventArgs args)
                => completion.TrySetResult(args.IsSuccess);
            core.NavigationCompleted+=Done;
            try{core.Navigate(uri);require(await completion.Task.WaitAsync(TimeSpan.FromSeconds(20)),"native fixture navigation success");}
            finally{core.NavigationCompleted-=Done;}
            require(core.Source==uri&&!state.Loading&&!state.Failed,"exact live source and navigation health");
        }
        // The readiness values below are synthetic owner decisions for this
        // fixture, not provider DOM-derived readiness in the production guard.
        DeliveryView Snapshot(PageReadiness ready=PageReadiness.Ready,bool hasDraft=false,bool known=true)=>
            new(core.Source,"normal",state.Tab,state.Epoch,false,true,state.Loading,state.Failed,ready,known,hasDraft,1);
        DeliveryTarget Target(string uri)=>new("Aether",2,uri,"normal","fixture-native-job");
        bool Claim(DeliveryReview r){claims++;return r.Text==Prompt;}
        bool Copy(string text){copies++;Clipboard.SetDataObject(text,false);return true;}
        async Task<string> Inspect()
        {
            // This script is strictly fixture-only evidence; no real provider content.
            return JsonSerializer.Deserialize<string>(await core.ExecuteScriptAsync(
              "JSON.stringify({draft:document.querySelector('#draft').value,files:Array.from(document.querySelector('#attachment').files,f=>[f.name,f.size]),mutations:window.mutations})"))!;
        }
        Clipboard.SetDataObject("fixture sentinel",false);
        await Navigate(DraftUri);
        string original=await Inspect();
        require(original.Contains(Draft)&&original.Contains("fixture.txt"),"actual synthetic draft and File attachment present");
        require(DispatchDelivery.Prepare(Target(DraftUri),Snapshot(hasDraft:true),Prompt,out _)==DeliveryResult.DraftPresent,"owner-declared draft/attachment refusal");
        require(DispatchDelivery.Prepare(Target(DraftUri),Snapshot(PageReadiness.Busy),Prompt,out _)==DeliveryResult.Busy,"owner-declared busy refusal");
        require(DispatchDelivery.Prepare(Target(DraftUri),Snapshot(known:false),Prompt,out _)==DeliveryResult.UnknownState,"unverified composer refusal");
        require(await Inspect()==original&&Clipboard.GetText()=="fixture sentinel"&&claims==0&&copies==0,"draft and attachment unchanged; no clipboard or claim");
        await Navigate(EmptyUri);
        require(DispatchDelivery.Prepare(Target(EmptyUri),Snapshot(),Prompt,out var stale)==DeliveryResult.Ok,"prepare actual empty synthetic conversation");
        await Navigate(DraftUri);
        require(DispatchDelivery.CopyReviewed(stale,true,()=>Snapshot(hasDraft:true),Claim,Copy)==DeliveryResult.Destination,"real navigation invalidates prior review");
        require(claims==0&&copies==0&&await Inspect()==original,"cross-conversation copy refusal preserves attachment");
        await Navigate(EmptyUri);
        require(DispatchDelivery.Prepare(Target(EmptyUri),Snapshot(),Prompt,out var reload)==DeliveryResult.Ok,"prepare before same URL reload");
        await Navigate(EmptyUri);
        require(DispatchDelivery.CopyReviewed(reload,true,()=>Snapshot(),Claim,Copy)==DeliveryResult.NavigationChanged,"same URL native navigation epoch invalidates review");
        require(claims==0&&copies==0,"stale epoch no claim/copy");
        require(DispatchDelivery.Prepare(Target(EmptyUri),Snapshot(),Prompt,out var ready)==DeliveryResult.Ok,"fresh exact review");
        string empty=await Inspect();
        require(DispatchDelivery.CopyReviewed(ready,true,()=>Snapshot(),Claim,Copy)==DeliveryResult.CopiedNotSent,"explicit native reviewed transfer");
        require(Clipboard.GetText(TextDataFormat.UnicodeText)==Prompt&&claims==1&&copies==1,"actual native clipboard exact");
        require(DispatchDelivery.CopyReviewed(ready,true,()=>Snapshot(),Claim,Copy)==DeliveryResult.Duplicate&&copies==1,"native repeat refused");
        require(await Inspect()==empty&&empty.Contains("\"mutations\":0"),"zero fixture DOM input, attachment or send mutations");
        require(localDocuments>=5,"all native fixture pages served by local response handler");
        Clipboard.Clear();
        Console.WriteLine("PASS real WebView2 navigation, actual synthetic draft/file preservation, exact native clipboard, zero page sends");
    }
}
