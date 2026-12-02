using System.IO;
using System.Text;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Automation;
using Aether.Dispatch;

internal sealed class DispatchWindow : Window
{
    private readonly DispatchStore store;
    private readonly string? currentUrl;
    private readonly ListBox queue=new();
    private readonly TextBlock summary=new(){TextWrapping=TextWrapping.Wrap};
    private sealed record JobLine(DispatchStore.Job Job,string Caption);
    internal string? RequestedUrl {get;private set;}
    internal DispatchStore.Job? RequestedJob {get;private set;}
    internal int VisibleJobs=>queue.Items.Count;
    private static Button Button(string text,Action act)
    {
        var b=new Button{Content=text,Padding=new Thickness(8,5,8,5),Margin=new Thickness(3)};
        AutomationProperties.SetName(b,text);b.Click+=(_,_)=>act();return b;
    }
    private static TextBlock Label(string text)=>new(){Text=text,TextWrapping=TextWrapping.Wrap,Margin=new Thickness(4)};
    private static TextBox Input(string text,bool multiline=false)=>new(){Text=text,Margin=new Thickness(4),AcceptsReturn=multiline,TextWrapping=TextWrapping.Wrap,VerticalScrollBarVisibility=multiline?ScrollBarVisibility.Auto:ScrollBarVisibility.Disabled};
    private static Window Dialog(Window owner,string title,double width=640,double height=400)=>new(){Owner=owner,Title=title,Width=width,Height=height,WindowStartupLocation=WindowStartupLocation.CenterOwner};
    private void Guard(Action a)
    {
        try{a();Refresh();}
        catch(Exception ex) when(ex is IOException or InvalidDataException or FormatException or InvalidOperationException or System.Text.Json.JsonException or UnauthorizedAccessException or System.Security.Cryptography.CryptographicException or ArgumentException)
        {MessageBox.Show(this,ex.Message,"Dispatch",MessageBoxButton.OK,MessageBoxImage.Warning);}
    }
    private DispatchStore.Job Selected()=>(queue.SelectedItem as JobLine)?.Job??throw new InvalidOperationException("Select a queue entry first");
    internal DispatchWindow(Window owner,DispatchStore store,string? currentUrl)
    {
        Owner=owner;this.store=store;this.currentUrl=currentUrl;
        Title="Naroth.Dispatch";Width=860;Height=640;MinWidth=650;MinHeight=430;WindowStartupLocation=WindowStartupLocation.CenterOwner;
        var layout=new DockPanel{Margin=new Thickness(10)};Content=layout;
        DockPanel.SetDock(summary,Dock.Top);layout.Children.Add(summary);
        var hint=Label("Prepare one swarm directive, then review each worker. Dispatch copies approved text only; paste and send manually. Owner-confirmed is your receipt, not provider verification.");
        DockPanel.SetDock(hint,Dock.Top);layout.Children.Add(hint);
        var buttons=new WrapPanel();DockPanel.SetDock(buttons,Dock.Bottom);layout.Children.Add(buttons);
        void Add(string name,Action action)=>buttons.Children.Add(Button(name,()=>Guard(action)));
        Add("Register worker",()=>Register(false));Add("Register Prompt Maker",()=>Register(true));
        Add("Open Prompt Maker",()=>{RequestedUrl=store.Snapshot().PromptMaker??throw new InvalidOperationException("Register Prompt Maker first");Close();});
        Add("Structured directive",Import);Add("Directive history",History);
        Add("Open / review worker",()=>{RequestedJob=Selected();Close();});
        Add("Mark manually sent",()=>{var j=Selected();if(MessageBox.Show(this,"Confirm only if you manually sent this exact message to the registered conversation.","Owner receipt",MessageBoxButton.OKCancel)==MessageBoxResult.OK)store.Transition(j.Id,"confirm");});
        Add("Cancel selected",()=>store.Transition(Selected().Id,"cancel"));
        Add("Pause all",()=>store.Control("pause",null));Add("Resume all",()=>store.Control("resume",null));
        Add("Pause project",()=>store.Control("pause",Selected().Project));Add("Resume project",()=>store.Control("resume",Selected().Project));
        Add("Emergency stop",()=>store.Control("stop",null));Add("Reset stop",()=>{if(MessageBox.Show(this,"Reset emergency stop? Unknown outcomes cannot be retried.","Dispatch",MessageBoxButton.OKCancel)==MessageBoxResult.OK)store.Control("reset-stop",null);});
        buttons.Children.Add(new TextBlock{Text="Windows local inbox unavailable pending ACL validation.",TextWrapping=TextWrapping.Wrap,Margin=new Thickness(4)});
        buttons.Children.Add(Button("Close",Close));
        AutomationProperties.SetName(queue,"Dispatch jobs");queue.DisplayMemberPath="Caption";layout.Children.Add(queue);Refresh();
    }
    private void Refresh()
    {
        var state=store.Snapshot();string? selected=(queue.SelectedItem as JobLine)?.Job.Id;
        summary.Text=string.Join(" · ",state.Workers.GroupBy(x=>x.Project).OrderBy(x=>x.Key,StringComparer.Ordinal).Select(g=>$"{g.Key}: {g.Count()} workers"))+
            $"\n{state.Jobs.Length} jobs · {state.Jobs.Count(x=>x.State=="queued")} queued · {(state.Paused?"Paused":"Running")} · {(state.Stopped?"Emergency stop":"Stop clear")}";
        var lines=state.Jobs.Reverse().Select(j=>new JobLine(j,$"{j.Project} / Worker {j.Worker}  |  {j.State}  |  {j.Directive}  |  {j.Url}")).ToArray();
        queue.ItemsSource=lines;
        if(selected!=null)queue.SelectedItem=lines.FirstOrDefault(x=>x.Job.Id==selected);
    }
    private void Register(bool maker)
    {
        var d=Dialog(this,maker?"Register Prompt Maker":"Register worker",540,250);
        var panel=new StackPanel{Margin=new Thickness(12)};d.Content=panel;
        var project=Input("Aether");var worker=Input("1");
        if(!maker){panel.Children.Add(Label("Exact project name"));panel.Children.Add(project);panel.Children.Add(Label("Worker number (1–1000)"));panel.Children.Add(worker);}
        var url=Input(DispatchDelivery.Destination(currentUrl)?currentUrl!:"");
        panel.Children.Add(Label("Exact normal-profile ChatGPT conversation URL"));panel.Children.Add(url);
        panel.Children.Add(Button("Save",()=>{
            try{if(maker)store.RegisterMaker(url.Text);else{if(!int.TryParse(worker.Text,out int n))throw new FormatException("Invalid worker number");store.Register(project.Text,n,url.Text);}d.DialogResult=true;}
            catch(Exception e){MessageBox.Show(d,e.Message,"Dispatch",MessageBoxButton.OK,MessageBoxImage.Warning);}
        }));
        d.SizeToContent=SizeToContent.Height;d.ShowDialog();
    }
    private static string NormalizeEnvelopeHeader(string text)
    {
        int crlf=text.IndexOf("\r\n\r\n",StringComparison.Ordinal),lf=text.IndexOf("\n\n",StringComparison.Ordinal);
        if(crlf>=0&&(lf<0||crlf<lf))return text[..crlf].Replace("\r\n","\n")+"\n\n"+text[(crlf+4)..];
        return text;
    }
    private void Import()
    {
        var d=Dialog(this,"Naroth.Dispatch directive gateway",730,530);
        var panel=new DockPanel{Margin=new Thickness(10)};d.Content=panel;
        var hint=Label("Paste a structured directive. Supported commands: Run Naroth Swarm, Run Aether Swarm, Run Parallax IPA Swarm, Run all swarms, Continue selected workers, Pause all swarms.");
        DockPanel.SetDock(hint,Dock.Top);panel.Children.Add(hint);
        var body=Input("AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: \n\n",true);
        var b=Button("Preview pasted directive",()=>{
            try{var plan=store.Plan(new UTF8Encoding(false,true).GetBytes(NormalizeEnvelopeHeader(body.Text)));if(Preview(plan))d.DialogResult=true;}
            catch(Exception ex){MessageBox.Show(d,ex.Message,"Dispatch",MessageBoxButton.OK,MessageBoxImage.Warning);}
        });
        DockPanel.SetDock(b,Dock.Bottom);panel.Children.Add(b);panel.Children.Add(body);d.ShowDialog();
    }
    private bool Preview(DispatchRouter.Plan plan)
    {
        var d=Dialog(this,"Review routed directive",740,540);var panel=new DockPanel{Margin=new Thickness(10)};d.Content=panel;
        var info=Label(plan.Pause?"Pause all projects. Queued messages remain intact.":$"{plan.Rows.Count} exact registered destinations. Review each message before approving the queue. Nothing is sent.");
        DockPanel.SetDock(info,Dock.Top);panel.Children.Add(info);
        var b=Button(plan.Pause?"Pause all":"Queue for review",()=>{try{store.Enqueue(plan);d.DialogResult=true;}catch(Exception ex){MessageBox.Show(d,ex.Message,"Dispatch",MessageBoxButton.OK,MessageBoxImage.Warning);}});
        DockPanel.SetDock(b,Dock.Bottom);panel.Children.Add(b);
        if(!plan.Pause){
            var select=new ComboBox{Margin=new Thickness(4),ItemsSource=plan.Rows.Select(x=>$"{x.Project} / Worker {x.Worker}").ToArray()};
            var dest=Label("");var text=Input("",true);text.IsReadOnly=true;
            select.SelectionChanged+=(_,_)=>{if(select.SelectedIndex>=0){var row=plan.Rows[select.SelectedIndex];dest.Text=row.Url;text.Text=row.Text;}};
            DockPanel.SetDock(select,Dock.Top);panel.Children.Add(select);DockPanel.SetDock(dest,Dock.Top);panel.Children.Add(dest);panel.Children.Add(text);select.SelectedIndex=0;
        }
        return d.ShowDialog()==true;
    }
    private void History()
    {
        var d=Dialog(this,"Project directive history");var text=Input(string.Join("\n",store.Snapshot().Jobs.GroupBy(j=>(j.Project,j.Directive)).Reverse().Select(g=>$"{g.Key.Project} / {g.Key.Directive}: {g.Count()} jobs, {g.Count(j=>j.State=="confirmed")} owner-confirmed, {g.Count(j=>j.State=="unknown")} unknown")),true);
        text.IsReadOnly=true;d.Content=text;d.ShowDialog();
    }
    internal static bool ApproveCopy(Window owner,DispatchStore.Job job)
    {
        var d=Dialog(owner,"Review exact worker message",740,540);var panel=new DockPanel{Margin=new Thickness(10)};d.Content=panel;
        var caption=Label($"{job.Project} / Worker {job.Worker} · Normal profile\n{job.Url}");DockPanel.SetDock(caption,Dock.Top);panel.Children.Add(caption);
        var bottom=new StackPanel();DockPanel.SetDock(bottom,Dock.Bottom);panel.Children.Add(bottom);
        var check=new CheckBox{Content="I inspected the exact conversation: signed in, composer ready, no generation, unsent text or attachments.",Margin=new Thickness(4)};
        bottom.Children.Add(check);bottom.Children.Add(Label("Copy replaces your clipboard. Dispatch never inserts text or sends messages."));
        var approve=Button("Copy for manual paste",()=>{if(check.IsChecked==true)d.DialogResult=true;});approve.IsEnabled=false;
        check.Checked+=(_,_)=>approve.IsEnabled=true;check.Unchecked+=(_,_)=>approve.IsEnabled=false;bottom.Children.Add(approve);
        var text=Input(job.Text,true);text.IsReadOnly=true;panel.Children.Add(text);
        return d.ShowDialog()==true;
    }
}
