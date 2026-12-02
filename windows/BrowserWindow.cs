using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.Wpf;
using Aether.Dispatch;

internal sealed class BrowserWindow : Window
{
    private static readonly string Version=typeof(BrowserWindow).Assembly.GetName().Version!.ToString(3);
    private readonly string root;
    private readonly bool priv,test;
    private readonly string? phase;
    private readonly Session session;
    private readonly TabControl tabs=new();
    private readonly TextBox address=new();
    private readonly TextBlock status=new(){Text="Ready to explore"};
    private readonly DispatcherTimer checkpoint=new(){Interval=TimeSpan.FromSeconds(1)};
    private CoreWebView2Environment? environment;
    private Task<CoreWebView2Environment>? environmentTask;
    private bool starting=true,closing,checkingUpdate;
    private DispatchStore? dispatch;
    private bool dispatchActive;
    private static readonly Dictionary<string,BitmapImage> artworks=new();
    private sealed class Page {internal TabItem Tab=new();internal Grid Host=new();internal WebView2? View;internal string Url="";internal bool Busy;internal bool Closed;internal bool Loading;internal bool LoadedSuccessfully;internal int Downloads;internal double Zoom=1;internal Guid ViewId;internal ulong Navigation;internal ulong? PendingNavigation;}
    private readonly List<Page> pages=[];
    private Page? Active=>pages.FirstOrDefault(x=>x.Tab==tabs.SelectedItem);
    private static Brush Color(string s)=>(Brush)new BrushConverter().ConvertFromString(s)!;
    private static TextBlock Text(string s,double size=14)=>new(){Text=s,FontSize=size,Foreground=Color("#EDF0FF"),TextWrapping=TextWrapping.Wrap};
    private Button Button(string label,Action action)
    {
        var b=new Button{Content=label,Margin=new Thickness(3),Padding=new Thickness(12,7,12,7),Foreground=Color("#F0E2FF"),Background=Color("#302441"),BorderBrush=Color("#8266AD")};
        b.Click+=(_,_)=>action();return b;
    }
    internal BrowserWindow(string root,bool priv,bool test,string? phase,string[] args)
    {
        this.root=root;this.priv=priv;this.test=test;this.phase=phase;
        session=new(root);if(!priv)session.Load();
        Title="✦  A E T H E R  ·  "+Version+(priv?"  /  Private":"");
        Width=1100;Height=760;MinWidth=700;MinHeight=460;Background=Color("#080912");Foreground=Color("#EDF0FF");
        FontFamily=new FontFamily("Segoe UI");
        var shell=new DockPanel();Content=shell;
        var nav=new DockPanel{Background=Color("#211A36"),Margin=new Thickness(0),LastChildFill=true};
        DockPanel.SetDock(nav,Dock.Top);shell.Children.Add(nav);
        var left=new StackPanel{Orientation=Orientation.Horizontal};DockPanel.SetDock(left,Dock.Left);nav.Children.Add(left);
        left.Children.Add(Button("←",()=>{if(Active?.View?.CoreWebView2?.CanGoBack==true)Active.View.GoBack();}));
        left.Children.Add(Button("→",()=>{if(Active?.View?.CoreWebView2?.CanGoForward==true)Active.View.GoForward();}));
        left.Children.Add(Button("↻",()=>Active?.View?.Reload()));
        left.Children.Add(Button("■",()=>Active?.View?.CoreWebView2?.Stop()));
        left.Children.Add(Button("⌂",()=>AddPage("",true)));
        var go=Button("Go ↗",()=>NavigateActive());DockPanel.SetDock(go,Dock.Right);nav.Children.Add(go);
        address.Margin=new Thickness(5);address.Padding=new Thickness(9);address.Background=Color("#090D1B");address.Foreground=Color("#EDF0FF");address.BorderBrush=Color("#8266AD");
        address.ToolTip="Search or enter HTTPS address";address.KeyDown+=(_,e)=>{if(e.Key==Key.Enter){NavigateActive();e.Handled=true;}};nav.Children.Add(address);
        var tools=new StackPanel{Orientation=Orientation.Horizontal,Background=Color("#151326")};DockPanel.SetDock(tools,Dock.Top);shell.Children.Add(tools);
        tools.Children.Add(Button("+ New tab",()=>AddPage("",true)));
        tools.Children.Add(Button("Suspend",()=>{if(Active is Page p)Suspend(p);}));
        if(!priv){tools.Children.Add(Button("Bookmark",()=>{if(Active is Page p){session.Bookmark(p.Url);Save();}}));tools.Children.Add(Button("Bookmarks",()=>ShowList(session.Data.Bookmarks)));tools.Children.Add(Button("History",()=>ShowList(session.Data.History)));tools.Children.Add(Button("Check updates",()=>CheckUpdates()));tools.Children.Add(Button("Dispatch",()=>OpenDispatch()));}
        status.Margin=new Thickness(12,8,0,0);status.Foreground=Color("#D5B5FF");tools.Children.Add(status);
        tabs.Background=Color("#100E20");tabs.BorderThickness=new Thickness(0);tabs.SelectionChanged+=(_,e)=>{if(e.Source==tabs&&Active is Page p){if(p.View==null&&p.Host.Children.Count==0)Home(p);address.Text=p.Url;status.Text=p.View is null?(p.Url==""?"Ready to explore":"Suspended tab"):"Page ready";QueueSave();}};shell.Children.Add(tabs);
        PreviewKeyDown+=(_,e)=>{
            if(e.Key==Key.F11){WindowStyle=WindowStyle==WindowStyle.None?WindowStyle.SingleBorderWindow:WindowStyle.None;WindowState=WindowStyle==WindowStyle.None?WindowState.Maximized:WindowState.Normal;e.Handled=true;return;}
            if((Keyboard.Modifiers&ModifierKeys.Control)!=0){
                if(e.Key==Key.R){Active?.View?.Reload();e.Handled=true;}
                else if(e.Key is Key.OemPlus or Key.Add or Key.OemMinus or Key.Subtract or Key.D0 or Key.NumPad0){if(Active is Page z&&z.View!=null){z.Zoom=e.Key is Key.D0 or Key.NumPad0?1:Math.Clamp(z.Zoom+(e.Key is Key.OemMinus or Key.Subtract?-.1:.1),.5,3);z.View.ZoomFactor=z.Zoom;}e.Handled=true;}
                else if(e.Key==Key.L){address.Focus();address.SelectAll();e.Handled=true;}
                else if(e.Key==Key.T){AddPage("",true);e.Handled=true;}
                else if(e.Key==Key.W&&Active is Page p){ClosePage(p);e.Handled=true;}
            }
        };
        Closing+=(_,e)=>{if(!test&&pages.Any(p=>p.Downloads>0)){e.Cancel=true;status.Text="Wait for active downloads";return;}closing=true;checkpoint.Stop();Save();dispatch?.Dispose();dispatch=null;foreach(var p in pages)p.View?.Dispose();};
        checkpoint.Tick+=(_,_)=>{checkpoint.Stop();Save();};
        Loaded+=async (_,_)=>{
            if(!priv)foreach(var url in session.Data.Tabs)AddPage(url,false);
            if(pages.Count==0)AddPage("",true);else tabs.SelectedIndex=Math.Min(session.Data.Selected,pages.Count-1);
            starting=false;
            var requested=args.FirstOrDefault(x=>Policy.Persistable(x));
            if(!test&&requested!=null){var p=AddPage("",true);await Navigate(p,requested);}
            if(test)await RunTest();
            else if(!priv)_=CheckUpdatesAsync();
        };
    }
    private Page AddPage(string url,bool select)
    {
        if(pages.Count>=500){status.Text="Tab limit reached";return Active??pages[0];}
        var p=new Page{Url=url};p.Tab.Content=p.Host;
        p.Tab.Background=Color("#302441");p.Tab.Foreground=Color("#EDF0FF");
        var header=new StackPanel{Orientation=Orientation.Horizontal};
        var label=Text(url==""?"✧ New tab":new Uri(url).Host,13);label.MaxWidth=180;label.TextTrimming=TextTrimming.CharacterEllipsis;header.Children.Add(label);
        header.Children.Add(Button("×",()=>ClosePage(p)));p.Tab.Header=header;
        pages.Add(p);tabs.Items.Add(p.Tab);if(select||tabs.SelectedItem==p.Tab)Home(p);
        if(select)tabs.SelectedItem=p.Tab;QueueSave();return p;
    }
    private void Caption(Page p,string title){if(p.Tab.Header is StackPanel header&&header.Children[0] is TextBlock text)text.Text=string.IsNullOrWhiteSpace(title)?"New tab":title;}
    private Image Artwork(string name,Stretch stretch){
        if(!artworks.TryGetValue(name,out var image)){image=new BitmapImage();image.BeginInit();image.UriSource=new Uri(Path.Combine(AppContext.BaseDirectory,"assets",name));image.CacheOption=BitmapCacheOption.OnLoad;image.EndInit();image.Freeze();artworks.Add(name,image);}
        return new Image{Source=image,Stretch=stretch};
    }
    private void Home(Page p)
    {
        p.Host.Children.Clear();
        p.Host.Background=Color("#080912");
        if(p.Url!=""){
            var stack=new StackPanel{VerticalAlignment=VerticalAlignment.Center,HorizontalAlignment=HorizontalAlignment.Center};
            stack.Children.Add(Text("Resting in orbit.",32));stack.Children.Add(Text(p.Url));
            stack.Children.Add(Button("Resume tab ↗",()=>_ = Navigate(p,p.Url)));p.Host.Children.Add(stack);return;
        }
        p.Host.Children.Add(Artwork("scene.png",Stretch.UniformToFill));
        var card=new Border{Background=Color("#D918142D"),BorderBrush=Color("#8266AD"),BorderThickness=new Thickness(1),CornerRadius=new CornerRadius(18),Padding=new Thickness(28),VerticalAlignment=VerticalAlignment.Center,HorizontalAlignment=HorizontalAlignment.Center};
        var content=new StackPanel();card.Child=content;content.Children.Add(Text("✧   A E T H E R",15));
        var hero=new StackPanel{Orientation=Orientation.Horizontal};
        var copy=new StackPanel{VerticalAlignment=VerticalAlignment.Center};
        copy.Children.Add(Text(priv?"PRIVATE SESSION":"YOUR CORNER OF THE UNIVERSE",12));copy.Children.Add(Text("Beyond\nthe horizon.",42));copy.Children.Add(Text("The web, at your fingertips."));
        hero.Children.Add(copy);var orb=Artwork("orb.png",Stretch.Uniform);orb.Width=240;orb.Height=240;hero.Children.Add(orb);content.Children.Add(hero);
        var links=new StackPanel{Orientation=Orientation.Horizontal};links.Children.Add(Button("✧ reble.net ↗",()=>_ = Navigate(p,Policy.Resolve("reble.net")!)));links.Children.Add(Button("✦ ChatGPT ↗",()=>_ = Navigate(p,"https://chatgpt.com/")));content.Children.Add(links);content.Children.Add(Text("Ctrl+L  Navigate     ·     Ctrl+T  New tab",12));p.Host.Children.Add(card);
    }
    private async Task<CoreWebView2Environment> Engine()
    {
        if(environment!=null)return environment;
        environmentTask??=CoreWebView2Environment.CreateAsync(null,Path.Combine(root,"WebView2"));
        try{return environment=await environmentTask;}catch{environmentTask=null;throw;}
    }
    private async Task Navigate(Page p,string uri)
    {
        if(closing||p.Closed||!Policy.Persistable(uri)||p.Busy)return;
        p.Url=uri;p.Busy=true;
        try{
            if(p.View==null){
                var view=new WebView2();p.View=view;p.ViewId=Guid.NewGuid();p.Navigation++;p.Host.Children.Clear();p.Host.Children.Add(view);
                var env=await Engine();
                if(p.Closed||closing)return;
                var options=env.CreateCoreWebView2ControllerOptions();options.IsInPrivateModeEnabled=priv;
                await view.EnsureCoreWebView2Async(env,options);
                if(p.Closed||closing)return;
                var core=view.CoreWebView2;
                core.Settings.AreHostObjectsAllowed=false;core.Settings.IsWebMessageEnabled=false;core.Settings.AreDevToolsEnabled=false;core.Settings.IsPasswordAutosaveEnabled=false;core.Settings.IsGeneralAutofillEnabled=false;
                core.NavigationStarting+=(_,e)=>{if(p.View!=view||p.Closed)return;p.Navigation++;p.PendingNavigation=e.NavigationId;p.LoadedSuccessfully=false;if(!Policy.Allowed(e.Uri)){e.Cancel=true;p.PendingNavigation=null;p.Loading=false;status.Text="Blocked unsupported or insecure navigation";return;}p.Loading=true;};
                core.FrameNavigationStarting+=(_,e)=>{if(!Policy.Allowed(e.Uri))e.Cancel=true;};
                core.NewWindowRequested+=(_,e)=>{e.Handled=true;if(e.IsUserInitiated&&pages.Count<500&&Policy.Persistable(e.Uri)){var next=AddPage("",true);_ = Navigate(next,e.Uri);}};
                core.PermissionRequested+=(_,e)=>{e.State=CoreWebView2PermissionState.Deny;};
                core.ServerCertificateErrorDetected+=(_,e)=>e.Action=CoreWebView2ServerCertificateErrorAction.Cancel;
                core.SourceChanged+=(_,_)=>{if(p.View!=view||p.Closed)return;p.Navigation++;if(Policy.Persistable(core.Source)){p.Url=core.Source;if(Active==p)address.Text=p.Url;QueueSave();}};
                core.DocumentTitleChanged+=(_,_)=>Caption(p,core.DocumentTitle);
                core.NavigationCompleted+=(_,e)=>{if(p.View!=view||p.Closed||p.PendingNavigation!=e.NavigationId)return;p.PendingNavigation=null;p.Loading=false;p.LoadedSuccessfully=e.IsSuccess;if(Active==p)status.Text=e.IsSuccess?"Page ready":"Navigation failed: "+e.WebErrorStatus;if(e.IsSuccess&&!priv){session.Visit(p.Url);QueueSave();}};
                core.ProcessFailed+=(_,e)=>{if(p.View!=view||p.Closed)return;p.Navigation++;p.PendingNavigation=null;p.LoadedSuccessfully=false;p.Loading=false;status.Text="Renderer stopped: "+e.ProcessFailedKind;};
                // Native download UI remains enabled. Private downloads are blocked.
                core.DownloadStarting+=(_,e)=>{
                    if(priv||p.Downloads>=8){e.Cancel=true;return;}
                    var op=e.DownloadOperation;p.Downloads++;
                    bool finished=false;
                    void End(){if(!finished&&op.State!=CoreWebView2DownloadState.InProgress){finished=true;p.Downloads=Math.Max(0,p.Downloads-1);}}
                    op.StateChanged+=(_,_)=>End();End();
                    if(test){e.ResultFilePath=Path.Combine(root,"fixture-download.txt");e.Handled=true;}
                };
            }
            p.View.ZoomFactor=p.Zoom;p.Navigation++;p.Loading=true;p.LoadedSuccessfully=false;p.View.CoreWebView2.Navigate(uri);if(Active==p)address.Text=uri;QueueSave();
        }catch(Exception e){p.View?.Dispose();p.View=null;p.Loading=false;if(!p.Closed&&!closing)Home(p);status.Text="Engine unavailable: "+e.Message;if(test)throw;}
        finally{p.Busy=false;}
    }
    private void NavigateActive(){var uri=Policy.Resolve(address.Text);if(uri==null){status.Text="Enter a valid HTTPS destination";return;}if(Active is Page p)_=Navigate(p,uri);}
    private bool CanRelease(Page p){
        if(p.Busy||p.Loading||p.Downloads>0||p.View?.CoreWebView2?.IsDocumentPlayingAudio==true){status.Text="Wait for loading, audio or downloads";return false;}
        return p.View==null||test||MessageBox.Show(this,"Live forms, scripts and media state may be lost. Continue?","Aether",MessageBoxButton.OKCancel,MessageBoxImage.Warning)==MessageBoxResult.OK;
    }
    private void Suspend(Page p){if(!CanRelease(p))return;p.View?.Dispose();p.View=null;p.Navigation++;p.LoadedSuccessfully=false;Home(p);QueueSave();}
    private void ClosePage(Page p){if(!CanRelease(p))return;p.Closed=true;p.View?.Dispose();pages.Remove(p);tabs.Items.Remove(p.Tab);if(pages.Count==0&&!closing)AddPage("",true);QueueSave();}
    private void QueueSave(){if(starting||closing||priv||checkpoint.IsEnabled)return;checkpoint.Start();}
    private void Save(){if(priv||starting)return;try{session.Save(pages.Select(x=>x.Url),tabs.SelectedIndex);}catch(Exception e){status.Text="Session could not be saved: "+e.Message;}}
    private void ShowList(string[] urls){
        var list=new ListBox{ItemsSource=urls,Background=Color("#151326"),Foreground=Color("#EDF0FF")};
        var dialog=new Window{Owner=this,Title="Aether · Saved destinations",Width=660,Height=420,Content=list};
        list.MouseDoubleClick+=(_,_)=>{if(list.SelectedItem is string url){dialog.Close();var p=AddPage("",true);_=Navigate(p,url);}};dialog.ShowDialog();
    }
    private string? ExactSource(Page? p)
    {
        try{return p?.View?.CoreWebView2?.Source;}
        catch(InvalidOperationException){return null;}
    }
    private bool Matching(Page p,string url)=>!p.Closed&&(p.View==null?p.Url==url:ExactSource(p)==url);
    private async Task OpenExactWorker(string url)
    {
        if(priv||!DispatchDelivery.Destination(url))throw new InvalidOperationException("Invalid normal-profile conversation");
        var matches=pages.Where(p=>Matching(p,url)).ToArray();
        if(matches.Length>1)throw new InvalidOperationException("Multiple tabs match this conversation");
        if(matches.Length==1){var p=matches[0];tabs.SelectedItem=p.Tab;if(p.View==null)await Navigate(p,url);return;}
        if(pages.Count>=500)throw new InvalidOperationException("Tab limit reached");
        await Navigate(AddPage("",true),url);
    }
    private DeliveryView? DispatchSnapshot(string url,bool attested)
    {
        var p=Active;
        if(p==null)return null;
        return new DeliveryView(ExactSource(p),"normal",p.ViewId,p.Navigation,priv,p.View?.CoreWebView2!=null,
            p.Loading||p.Busy,!p.LoadedSuccessfully,attested?PageReadiness.Ready:PageReadiness.Unknown,
            attested,false,(uint)pages.Count(x=>Matching(x,url)));
    }
    private async void OpenDispatch()
    {
        if(priv||test||closing||dispatchActive)return;
        dispatchActive=true;
        try{
            dispatch??=new DispatchStore(root,false);
            var panel=new DispatchWindow(this,dispatch,ExactSource(Active));panel.ShowDialog();
            if(panel.RequestedUrl is string maker){await OpenExactWorker(maker);return;}
            if(panel.RequestedJob is not DispatchStore.Job job)return;
            if(job.State!="queued")throw new InvalidOperationException("Only queued jobs can be reviewed");
            if(ExactSource(Active)!=job.Url){
                await OpenExactWorker(job.Url);
                status.Text="Inspect the exact worker conversation, then reopen Dispatch to review. Nothing copied.";return;
            }
            var initial=DispatchSnapshot(job.Url,false);
            if(initial==null||!initial.Exists||initial.Loading||initial.Failed||initial.MatchingTabs!=1)throw new InvalidOperationException("Exact conversation is loading, failed or ambiguous");
            if(!DispatchWindow.ApproveCopy(this,job))return;
            var current=DispatchSnapshot(job.Url,true);
            if(current==null||current.Tab!=initial.Tab||current.Navigation!=initial.Navigation)throw new InvalidOperationException("Destination changed during review");
            var target=new DeliveryTarget(job.Project,(uint)job.Worker,job.Url,"normal",job.Id,current.Tab);
            var result=DispatchDelivery.Prepare(target,current,job.Text,out var review);
            if(result==DeliveryResult.Ok)result=DispatchDelivery.CopyReviewed(review,true,()=>DispatchSnapshot(job.Url,true),dispatch.Claim,
                text=>{Clipboard.SetDataObject(text,false);return true;});
            if(result==DeliveryResult.CopyUnknown){
                if(dispatch.Snapshot().Jobs.Any(x=>x.Id==job.Id&&x.State=="reviewing"))dispatch.Transition(job.Id,"unknown");
                status.Text="Copy outcome uncertain. No automatic retry.";
            }else status.Text=result==DeliveryResult.CopiedNotSent?"Copied, not sent. Recheck the visible conversation; paste and send manually.":"Dispatch review refused: "+result;
        }catch(Exception ex){MessageBox.Show(this,ex.Message,"Dispatch",MessageBoxButton.OK,MessageBoxImage.Warning);}
        finally{dispatchActive=false;}
    }
    private void DispatchInstalledTest(Action<bool,string> require)
    {
        using var store=new DispatchStore(root,false);
        if(phase=="write"){
            store.RegisterMaker("https://chatgpt.com/c/test-maker");
            for(int n=1;n<=48;n++){
                store.Register(n<=4?"Aether":"Fixture"+((n-1)/4),(n-1)%4+1,"https://chatgpt.com/c/test-worker-"+n);
                if(n is 4 or 16 or 24 or 48){
                    var plan=store.Plan(Encoding.UTF8.GetBytes("AETHER-DIRECTIVE/1\nCommand: Run all swarms\nID: native-"+n+"\n\nExact test"));
                    require(plan.Rows.Count==n,"Dispatch routed "+n+" workers");store.Enqueue(plan);
                }
            }
            var job=store.Snapshot().Jobs[0];var id=Guid.NewGuid();
            var target=new DeliveryTarget(job.Project,(uint)job.Worker,job.Url,"normal",job.Id,id);
            var snapshot=new DeliveryView(job.Url,"normal",id,1,false,true,false,false,PageReadiness.Ready,true,false,1);
            require(DispatchDelivery.Prepare(target,snapshot,job.Text,out var review)==DeliveryResult.Ok&&store.Claim(review!),"Dispatch durable review claim");
        }else{
            require(store.Snapshot().Jobs.Count(j=>j.State=="unknown")==1,"Dispatch interrupted review recovery");
            require(store.Snapshot().PromptMaker=="https://chatgpt.com/c/test-maker","Dispatch Prompt Maker persisted");
        }
        require(store.Snapshot().Workers.Length==48&&store.Snapshot().Jobs.Length==92,"Dispatch durable registry and 92 jobs");
        var panel=new DispatchWindow(this,store,null);panel.Show();panel.UpdateLayout();
        require(panel.IsVisible&&panel.VisibleJobs==92,"Actual WPF Dispatch panel rendered 92 queue rows");panel.Close();
    }
    private async void CheckUpdates()=>await CheckUpdatesAsync();
    private async Task CheckUpdatesAsync(){if(checkingUpdate)return;checkingUpdate=true;try{var message=await Updates.Check(Version);if(!closing)status.Text=message;}catch{if(!closing)status.Text="Update check unavailable";}finally{checkingUpdate=false;}}
    private async Task RunTest()
    {
        try{
            void Require(bool b,string m){if(!b)throw new Exception(m);File.AppendAllText(Path.Combine(root,"assertions-"+phase+".txt"),"PASS "+m+Environment.NewLine);}
            DispatchInstalledTest(Require);
            Require(Policy.Resolve("reble.net")?.StartsWith("https://")==true,"alias");
            Require(Policy.Resolve("? C++ GTK")=="https://duckduckgo.com/?q=C%2B%2B%20GTK","shared search encoding");
            Require(Policy.Resolve("http://example.com")==null&&!Policy.Allowed("file:///C:/Windows/win.ini"),"navigation policy");
            if(phase=="read"){
                Require(session.Data.Tabs.Length==3&&session.Data.Tabs[1]==""&&session.Data.Selected==2,"restored tab order, blank slot and selected index");
                Require(session.Data.Tabs.Any(u=>u.Contains("127.0.0.1")),"restored tab");
                var p=Active??pages[0];var fixture=session.Data.Tabs.First(u=>u.Contains("127.0.0.1"));
                await Navigate(p,fixture);
                var core=p.View!.CoreWebView2;
                var cookies=await core.CookieManager.GetCookiesAsync(fixture);
                Require(cookies.Any(c=>c.Name=="aether_ci"&&c.Value=="persisted"),"persistent cookie");
            }else{
                using var server=new TcpListener(IPAddress.Loopback,0);server.Start();
                int port=((IPEndPoint)server.LocalEndpoint).Port;string uri="http://127.0.0.1:"+port+"/";
                using var cancel=new CancellationTokenSource();
                var serve=Task.Run(async()=>{
                    while(!cancel.IsCancellationRequested){
                        TcpClient client;
                        try{client=await server.AcceptTcpClientAsync(cancel.Token);}
                        catch(OperationCanceledException) when(cancel.IsCancellationRequested){break;}
                        catch(SocketException) when(cancel.IsCancellationRequested){break;}
                        using(client){
                            try{
                                using var stream=client.GetStream();
                                using var requestTimeout=CancellationTokenSource.CreateLinkedTokenSource(cancel.Token);
                                requestTimeout.CancelAfter(TimeSpan.FromSeconds(4));
                                using var reader=new StreamReader(stream,leaveOpen:true);
                                string request=await reader.ReadLineAsync(requestTimeout.Token)??"";
                                if(request.Length==0)continue;
                                string? line;
                                do{line=await reader.ReadLineAsync(requestTimeout.Token);}while(!string.IsNullOrEmpty(line));
                                bool download=request.Contains("/download");
                                string body=download?"aether download fixture":"<html><title>Aether fixture</title><body><a id='dl' href='/download'>download</a><p id='proof'>ready</p></body></html>";
                                var bytes=Encoding.UTF8.GetBytes(body);
                                string headers="HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Type: "+(download?"application/octet-stream":"text/html")+"\r\nContent-Length: "+bytes.Length+"\r\n"+(download?"Content-Disposition: attachment; filename=fixture-download.txt\r\n":"")+"\r\n";
                                await stream.WriteAsync(Encoding.ASCII.GetBytes(headers),requestTimeout.Token);
                                await stream.WriteAsync(bytes,requestTimeout.Token);
                            }catch(IOException){/* A browser may cancel a speculative or obsolete request. */}
                            catch(OperationCanceledException){/* Bound idle connections; browser assertions still gate success. */}
                        }
                    }
                });
                var p=Active!;await Navigate(p,uri);
                for(int i=0;i<100;i++){await Task.Delay(150);if(await p.View!.CoreWebView2.ExecuteScriptAsync("document.getElementById('proof')?.textContent")=="\"ready\"")break;}
                Require(await p.View!.CoreWebView2.ExecuteScriptAsync("document.getElementById('proof')?.textContent")=="\"ready\"","real local HTML rendered");
                var cookie=p.View.CoreWebView2.CookieManager.CreateCookie("aether_ci","persisted","127.0.0.1","/");cookie.Expires=DateTime.UtcNow.AddDays(2);p.View.CoreWebView2.CookieManager.AddOrUpdateCookie(cookie);
                await p.View.CoreWebView2.ExecuteScriptAsync("document.getElementById('dl').click()");
                var downloaded=Path.Combine(root,"fixture-download.txt");
                for(int i=0;i<100&&!File.Exists(downloaded);i++)await Task.Delay(100);
                for(int i=0;i<30;i++){try{if(File.Exists(downloaded)&&File.ReadAllText(downloaded)=="aether download fixture")break;}catch(IOException){}await Task.Delay(100);}
                Require(File.ReadAllText(downloaded)=="aether download fixture","download content");
                for(int i=0;i<50&&p.Downloads>0;i++)await Task.Delay(100);Require(p.Downloads==0,"download completion");
                var external=AddPage("",true);await Navigate(external,"https://example.com/");
                for(int i=0;i<100;i++){await Task.Delay(200);if(external.LoadedSuccessfully&&!external.Loading&&await external.View!.CoreWebView2.ExecuteScriptAsync("document.title")=="\"Example Domain\"")break;}
                Require(external.LoadedSuccessfully&&!external.Loading&&await external.View!.CoreWebView2.ExecuteScriptAsync("document.title")=="\"Example Domain\"","external HTTPS browsing");
                Suspend(external);Require(external.View==null,"tab suspension");await Navigate(external,external.Url);for(int i=0;i<150&&!external.LoadedSuccessfully;i++)await Task.Delay(100);Require(external.View!=null&&external.LoadedSuccessfully&&!external.Loading&&await external.View.CoreWebView2.ExecuteScriptAsync("document.title")=="\"Example Domain\"","tab resumed");ClosePage(external);AddPage("",false);AddPage("https://example.com/",true);Save();
                await Task.Delay(700);cancel.Cancel();server.Stop();await serve;
            }
            File.WriteAllText(Path.Combine(root,"result-"+phase+".txt"),"PASS");Application.Current.Shutdown(0);
        }catch(Exception e){File.WriteAllText(Path.Combine(root,"failure.txt"),e.ToString());Application.Current.Shutdown(1);}
    }
}
