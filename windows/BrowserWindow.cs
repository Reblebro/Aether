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

internal sealed class BrowserWindow : Window
{
    private static readonly string Version=typeof(BrowserWindow).Assembly.GetName().Version!.ToString(3);
    private readonly string root;
    private readonly bool priv,test;
    private readonly string? phase;
    private readonly Session session;
    private readonly TabControl tabs=new();
    private readonly Grid workspace=new();
    private readonly System.Windows.Controls.Primitives.UniformGrid workerGrid=new(){Columns=4,Rows=2,Visibility=Visibility.Collapsed};
    private readonly List<Page> workers=[];
    private Button? workerButton;
    private bool arrangingWorkers;
    private const int WorkerCapacity=8;
    private readonly TextBox address=new();
    private readonly TextBlock status=new(){Text="Ready to explore"};
    private readonly DispatcherTimer checkpoint=new(){Interval=TimeSpan.FromSeconds(1)};
    private CoreWebView2Environment? environment;
    private Task<CoreWebView2Environment>? environmentTask;
    private bool starting=true,closing,checkingUpdate,handingOff;
    private readonly CancellationTokenSource updateLifetime=new();
    private UpdateHandoff.TicketHandle? installTicket;
    private static readonly Dictionary<string,BitmapImage> artworks=new();
    private sealed class Page {internal TabItem Tab=new();internal Grid Host=new();internal WebView2? View;internal string Url="";internal bool Busy;internal bool Closed;internal bool Loading;internal bool LoadedSuccessfully;internal int Downloads;internal double Zoom=1;internal Button? WorkerSelector;}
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
        workerButton=Button("Workers",ToggleWorkers);workerButton.ToolTip="Eight tabs in one window (Ctrl+Shift+G)";tools.Children.Add(workerButton);
        tools.Children.Add(Button("Suspend",()=>{if(Active is Page p)Suspend(p);}));
        tools.Children.Add(Button("Display",DisplaySettings));
        if(!priv){tools.Children.Add(Button("Bookmark",()=>{if(Active is Page p){session.Bookmark(p.Url);Save();}}));tools.Children.Add(Button("Bookmarks",()=>ShowList(session.Data.Bookmarks)));tools.Children.Add(Button("History",()=>ShowList(session.Data.History)));tools.Children.Add(Button("Update",()=>CheckUpdates()));}
        status.Margin=new Thickness(12,8,0,0);status.Foreground=Color("#D5B5FF");tools.Children.Add(status);
        tabs.Background=Color("#100E20");tabs.BorderThickness=new Thickness(0);tabs.SelectionChanged+=(_,e)=>{if(e.Source==tabs&&Active is Page p){if(!arrangingWorkers&&workers.Count>0&&!workers.Contains(p))ExitWorkers();if(p.View==null&&p.Host.Children.Count==0)Home(p);address.Text=p.Url;status.Text=p.View is null?(p.Url==""?"Ready to explore":"Suspended tab"):"Page ready";HighlightWorkers();QueueSave();}};
        workspace.Children.Add(tabs);workspace.Children.Add(workerGrid);shell.Children.Add(workspace);
        PreviewKeyDown+=(_,e)=>{
            if(e.Key==Key.F11){WindowStyle=WindowStyle==WindowStyle.None?WindowStyle.SingleBorderWindow:WindowStyle.None;WindowState=WindowStyle==WindowStyle.None?WindowState.Maximized:WindowState.Normal;e.Handled=true;return;}
            if((Keyboard.Modifiers&ModifierKeys.Control)!=0){
                if(e.Key==Key.G&&(Keyboard.Modifiers&ModifierKeys.Shift)!=0){ToggleWorkers();e.Handled=true;}
                else if(e.Key==Key.R){Active?.View?.Reload();e.Handled=true;}
                else if(e.Key is Key.OemPlus or Key.Add or Key.OemMinus or Key.Subtract or Key.D0 or Key.NumPad0){if(Active is Page z&&z.View!=null){z.Zoom=e.Key is Key.D0 or Key.NumPad0?1:Math.Clamp(z.Zoom+(e.Key is Key.OemMinus or Key.Subtract?-.1:.1),.5,3);z.View.ZoomFactor=z.Zoom;}e.Handled=true;}
                else if(e.Key==Key.L){address.Focus();address.SelectAll();e.Handled=true;}
                else if(e.Key==Key.T){AddPage("",true);e.Handled=true;}
                else if(e.Key==Key.W&&Active is Page p){ClosePage(p);e.Handled=true;}
            }
        };
        Closing+=(_,e)=>{if(!test&&pages.Any(p=>p.Downloads>0)){e.Cancel=true;status.Text="Wait for active downloads";return;}if(handingOff){
            if(!TrySave()){e.Cancel=true;return;}
            try{installTicket!.Commit();}catch(IOException){status.Text="The update could not be started.";e.Cancel=true;return;}
        }closing=true;updateLifetime.Cancel();checkpoint.Stop();if(!handingOff)Save();foreach(var p in pages)p.View?.Dispose();};
        checkpoint.Tick+=(_,_)=>{checkpoint.Stop();Save();};
        Loaded+=async (_,_)=>{
            if(!priv)foreach(var url in session.Data.Tabs)AddPage(url,false);
            if(pages.Count==0)AddPage("",true);else tabs.SelectedIndex=Math.Min(session.Data.Selected,pages.Count-1);
            starting=false;
            var requested=args.FirstOrDefault(x=>Policy.Persistable(x));
            if(!test&&requested!=null){var p=AddPage("",true);await Navigate(p,requested);}
            if(test)await RunTest();
            else if(!priv){
                if(UpdateHandoff.PendingHealth(args) is string tx){
                    try{await Engine();UpdateHandoff.SignalHealthy(tx);}
                    catch{status.Text="The new browser could not initialize its engine.";}
                }else{
                    if(UpdateHandoff.TakeRollbackNotice())status.Text="Update failed. Your previous Aether was restored.";
                    else _=CheckUpdatesAsync(false);
                }
            }
        };
    }
    private void DisplaySettings(){
        var dpi=VisualTreeHelper.GetDpi(this);
        var panel=new StackPanel{Margin=new Thickness(16)};
        panel.Children.Add(Text("Display & resolution",22));
        panel.Children.Add(Text($"Window scale {dpi.DpiScaleX*100:0}% · desktop controls physical resolution and refresh rate."));
        foreach(var size in new[]{(1280,720),(1920,1080),(2560,1440),(3840,2160)}){
            var target=size;
            panel.Children.Add(Button($"{target.Item1} × {target.Item2} window (logical pixels)",()=>{
                WindowState=WindowState.Normal;Width=target.Item1;Height=target.Item2;
            }));
        }
        panel.Children.Add(Button("Maximize to current display",()=>WindowState=WindowState.Maximized));
        var dialog=new Window{Owner=this,Title="Aether · Display & resolution",Width=460,Height=420,Content=panel,Background=Color("#080912")};
        dialog.ShowDialog();
    }
    private void HighlightWorkers(){
        foreach(var p in workers)if(p.WorkerSelector!=null)p.WorkerSelector.Background=Color(p==Active?"#68509A":"#302441");
    }
    private void SelectWorker(Page p){
        if(!arrangingWorkers&&workers.Contains(p)&&!p.Closed&&Active!=p)tabs.SelectedItem=p.Tab;
        HighlightWorkers();
    }
    private void ExitWorkers(){
        if(workers.Count==0)return;
        arrangingWorkers=true;
        var previous=workers.ToArray();workers.Clear();
        foreach(var p in previous){
            if(p.Host.Parent is Panel panel)panel.Children.Remove(p.Host);
            p.Tab.Content=p.Host;p.WorkerSelector=null;
            if(p.View==null)Home(p);
        }
        workerGrid.Children.Clear();workerGrid.Visibility=Visibility.Collapsed;
        tabs.Visibility=Visibility.Visible;arrangingWorkers=false;
        if(workerButton!=null)workerButton.Content="Workers";
    }
    private void ToggleWorkers(){
        if(closing||arrangingWorkers)return;
        if(workers.Count>0){ExitWorkers();return;}
        if(pages.Any(p=>p.Busy)){status.Text="Wait for renderer initialization";return;}
        int start=Math.Max(0,tabs.SelectedIndex);
        arrangingWorkers=true;
        while(pages.Count<WorkerCapacity)AddPage("",false);
        for(int i=0;i<WorkerCapacity;i++){
            var p=pages[(start+i)%pages.Count];workers.Add(p);p.Tab.Content=null;
        }
        tabs.UpdateLayout();
        for(int i=0;i<workers.Count;i++){
            var p=workers[i];
            var card=new DockPanel{Margin=new Thickness(2),Background=Color("#151326"),LastChildFill=true};
            var head=new DockPanel();DockPanel.SetDock(head,Dock.Top);card.Children.Add(head);
            var selector=Button($"W{i+1:00}",()=>{SelectWorker(p);p.View?.Focus();});p.WorkerSelector=selector;
            DockPanel.SetDock(selector,Dock.Left);head.Children.Add(selector);
            var title=Text(p.Url==""?"New tab":new Uri(p.Url).Host,12);title.TextWrapping=TextWrapping.NoWrap;title.TextTrimming=TextTrimming.CharacterEllipsis;head.Children.Add(title);
            card.Children.Add(p.Host);workerGrid.Children.Add(card);
            if(p.View==null)Home(p);
        }
        tabs.Visibility=Visibility.Collapsed;workerGrid.Visibility=Visibility.Visible;
        arrangingWorkers=false;HighlightWorkers();
        if(workerButton!=null)workerButton.Content="Tabs";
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
        if(workers.Contains(p)&&p.View==null){
            var open=Button(p.Url==""?"Open ChatGPT":"Resume tab",()=>{SelectWorker(p);_=Navigate(p,p.Url==""?"https://chatgpt.com/":p.Url);});
            open.HorizontalAlignment=HorizontalAlignment.Center;open.VerticalAlignment=VerticalAlignment.Center;p.Host.Children.Add(open);return;
        }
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
                var view=new WebView2();p.View=view;p.Host.Children.Clear();p.Host.Children.Add(view);
                view.GotKeyboardFocus+=(_,_)=>SelectWorker(p);
                var env=await Engine();
                if(p.Closed||closing)return;
                var options=env.CreateCoreWebView2ControllerOptions();options.IsInPrivateModeEnabled=priv;
                await view.EnsureCoreWebView2Async(env,options);
                if(p.Closed||closing)return;
                var core=view.CoreWebView2;
                core.Settings.AreHostObjectsAllowed=false;core.Settings.IsWebMessageEnabled=false;core.Settings.AreDevToolsEnabled=false;core.Settings.IsPasswordAutosaveEnabled=false;core.Settings.IsGeneralAutofillEnabled=false;
                core.NavigationStarting+=(_,e)=>{if(!Policy.Allowed(e.Uri)){e.Cancel=true;status.Text="Blocked unsupported or insecure navigation";return;}p.Loading=true;p.LoadedSuccessfully=false;};
                core.FrameNavigationStarting+=(_,e)=>{if(!Policy.Allowed(e.Uri))e.Cancel=true;};
                core.NewWindowRequested+=(_,e)=>{e.Handled=true;if(e.IsUserInitiated&&pages.Count<500&&Policy.Persistable(e.Uri)){var next=AddPage("",true);_ = Navigate(next,e.Uri);}};
                core.PermissionRequested+=(_,e)=>{e.State=CoreWebView2PermissionState.Deny;};
                core.ServerCertificateErrorDetected+=(_,e)=>e.Action=CoreWebView2ServerCertificateErrorAction.Cancel;
                core.SourceChanged+=(_,_)=>{if(Policy.Persistable(core.Source)){p.Url=core.Source;if(Active==p)address.Text=p.Url;QueueSave();}};
                core.DocumentTitleChanged+=(_,_)=>Caption(p,core.DocumentTitle);
                core.NavigationCompleted+=(_,e)=>{p.Loading=false;p.LoadedSuccessfully=e.IsSuccess;if(Active==p)status.Text=e.IsSuccess?"Page ready":"Navigation failed: "+e.WebErrorStatus;if(e.IsSuccess&&!priv){session.Visit(p.Url);QueueSave();}};
                core.ProcessFailed+=(_,e)=>{p.Loading=false;status.Text="Renderer stopped: "+e.ProcessFailedKind;};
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
            p.View.ZoomFactor=p.Zoom;p.Loading=true;p.LoadedSuccessfully=false;p.View.CoreWebView2.Navigate(uri);if(Active==p)address.Text=uri;QueueSave();
        }catch(Exception e){p.View?.Dispose();p.View=null;p.Loading=false;if(!p.Closed&&!closing)Home(p);status.Text="Engine unavailable: "+e.Message;if(test)throw;}
        finally{p.Busy=false;}
    }
    private void NavigateActive(){var uri=Policy.Resolve(address.Text);if(uri==null){status.Text="Enter a valid HTTPS destination";return;}if(Active is Page p)_=Navigate(p,uri);}
    private bool CanRelease(Page p){
        if(p.Busy||p.Loading||p.Downloads>0||p.View?.CoreWebView2?.IsDocumentPlayingAudio==true){status.Text="Wait for loading, audio or downloads";return false;}
        return p.View==null||test||MessageBox.Show(this,"Live forms, scripts and media state may be lost. Continue?","Aether",MessageBoxButton.OKCancel,MessageBoxImage.Warning)==MessageBoxResult.OK;
    }
    private void Suspend(Page p){if(!CanRelease(p))return;p.View?.Dispose();p.View=null;Home(p);QueueSave();}
    private void ClosePage(Page p){if(!CanRelease(p))return;if(workers.Count>0)ExitWorkers();p.Closed=true;p.View?.Dispose();pages.Remove(p);tabs.Items.Remove(p.Tab);if(pages.Count==0&&!closing)AddPage("",true);QueueSave();}
    private void QueueSave(){if(starting||closing||priv||checkpoint.IsEnabled)return;checkpoint.Start();}
    private void Save()=>TrySave();
    private bool TrySave(){
        if(priv||starting)return false;
        try{session.Save(pages.Select(x=>x.Url),tabs.SelectedIndex);return true;}
        catch{status.Text="Session could not be saved. Aether will stay open.";return false;}
    }
    private void ShowList(string[] urls){
        var list=new ListBox{ItemsSource=urls,Background=Color("#151326"),Foreground=Color("#EDF0FF")};
        var dialog=new Window{Owner=this,Title="Aether · Saved destinations",Width=660,Height=420,Content=list};
        list.MouseDoubleClick+=(_,_)=>{if(list.SelectedItem is string url){dialog.Close();var p=AddPage("",true);_=Navigate(p,url);}};dialog.ShowDialog();
    }
    private async void CheckUpdates()=>await CheckUpdatesAsync(true);
    private async Task CheckUpdatesAsync(bool manual)
    {
        if(checkingUpdate||closing||priv||handingOff)return;
        checkingUpdate=true;
        if(manual)status.Text="Checking Windows updates…";
        try{
            var result=await Updates.Check(Version,manual,updateLifetime.Token);
            if(closing)return;
            status.Text=result.Message;
            if(!manual||result.Update is not Updates.Ready update)return;
            if(pages.Any(p=>p.Downloads>0)){status.Text="Finish active downloads before updating.";return;}
            if(MessageBox.Show(this,"Install Aether "+update.Asset.Tag[1..]+" and reopen? Saved tabs are kept, but unsent forms may be lost.",
                  "Aether update",MessageBoxButton.OKCancel,MessageBoxImage.Question)!=MessageBoxResult.OK)return;
            if(!TrySave())return;
            status.Text="Preparing verified update…";
            using var handoff=await UpdateHandoff.StartAsync(update,Version,updateLifetime.Token);
            if(closing)return;
            if(pages.Any(p=>p.Downloads>0)){status.Text="New download started. Update postponed.";return;}
            handingOff=true;installTicket=handoff;
            Close();
            installTicket=null;
            if(!closing)handingOff=false;
        }catch(OperationCanceledException){if(!closing)status.Text="Update paused; nothing installed.";}
        catch(Exception e) when(e is IOException or UnauthorizedAccessException or InvalidOperationException
             or ArgumentException or System.ComponentModel.Win32Exception or System.Net.Http.HttpRequestException
             or System.Security.Cryptography.CryptographicException){
            if(!closing)status.Text="Update could not start. Your current Aether is unchanged.";
        }finally{checkingUpdate=false;}
    }
    private async Task RunTest()
    {
        try{
            void Require(bool b,string m){if(!b)throw new Exception(m);File.AppendAllText(Path.Combine(root,"assertions-"+phase+".txt"),"PASS "+m+Environment.NewLine);}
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
                var clients=new System.Collections.Concurrent.ConcurrentBag<Task>();
                var serve=Task.Run(async()=>{
                    while(!cancel.IsCancellationRequested){
                        TcpClient client;
                        try{client=await server.AcceptTcpClientAsync(cancel.Token);}
                        catch(OperationCanceledException) when(cancel.IsCancellationRequested){break;}
                        catch(SocketException) when(cancel.IsCancellationRequested){break;}
                        clients.Add(Task.Run(async()=>{
                        using(client){
                            try{
                                using var stream=client.GetStream();
                                using var requestTimeout=CancellationTokenSource.CreateLinkedTokenSource(cancel.Token);
                                requestTimeout.CancelAfter(TimeSpan.FromSeconds(4));
                                using var reader=new StreamReader(stream,leaveOpen:true);
                                string request=await reader.ReadLineAsync(requestTimeout.Token)??"";
                                if(request.Length==0)return;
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
                        }));
                    }
                    await Task.WhenAll(clients);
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
                // Exercise the actual eight WebView2 instances before returning to the
                // established session/upgrade smoke fixture.
                var original=p.View;var originalCore=p.View!.CoreWebView2;
                await originalCore.ExecuteScriptAsync("window.__workerProof=17");
                tabs.SelectedItem=p.Tab;ToggleWorkers();
                Require(workers.Count==8&&workerGrid.Visibility==Visibility.Visible,"eight worker slots in one window");
                var extra=workers.Where(w=>w!=p).ToArray();
                foreach(var w in extra)await Navigate(w,uri);
                // Ensure the selected tab's old presentation is detached before
                // verifying the new presentation. Keep the original cores intact.
                workerGrid.UpdateLayout();
                for(int i=0;i<300&&workers.Any(w=>!w.LoadedSuccessfully||w.View==null||!w.View.IsVisible);i++)await Task.Delay(100);
                for(int i=0;i<workers.Count;i++){
                    var w=workers[i];
                    File.AppendAllText(Path.Combine(root,"assertions-"+phase+".txt"),
                        $"Worker {i+1}: loaded={w.LoadedSuccessfully} loading={w.Loading} busy={w.Busy} hostVisible={w.Host.IsVisible} viewVisible={w.View?.IsVisible} width={w.View?.ActualWidth} height={w.View?.ActualHeight}"+Environment.NewLine);
                }
                Require(workers.All(w=>w.LoadedSuccessfully&&w.View!=null&&w.View.IsVisible&&w.View.ActualWidth>50&&w.View.ActualHeight>50),"eight visible live WebView2 pages");
                foreach(var w in workers)Require(await w.View!.CoreWebView2.ExecuteScriptAsync("!document.hidden && innerWidth>50 && innerHeight>50")=="true","worker document visible");
                for(int i=0;i<extra.Length;i++)await extra[i].View!.CoreWebView2.ExecuteScriptAsync("window.__workerProof="+(i+20));
                SelectWorker(extra[4]);Require(Active==extra[4],"independent worker selection");
                ExitWorkers();Require(workers.Count==0&&tabs.Visibility==Visibility.Visible&&p.View==original,"return to tabs with original renderer");
                Require(await originalCore.ExecuteScriptAsync("window.__workerProof")=="17","original page state preserved");
                for(int i=0;i<extra.Length;i++){
                    Require(await extra[i].View!.CoreWebView2.ExecuteScriptAsync("window.__workerProof")== (i+20).ToString(),"worker state preserved "+i);
                    ClosePage(extra[i]);
                }
                tabs.SelectedItem=p.Tab;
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
