using System.IO;
using System.Windows;
using System.Windows.Threading;

internal static class Program
{
    [STAThread]
    public static int Main(string[] args)
    {
        var phase=args.FirstOrDefault(x=>x.StartsWith("--self-test="))?.Split('=',2)[1];
        bool test=phase is "write" or "read";
        bool priv=args.Contains("--private");
        string root=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Aether");
        if(test)root=Environment.GetEnvironmentVariable("AETHER_TEST_PROFILE")??throw new InvalidOperationException("Test profile required");
        Directory.CreateDirectory(root);
        FileStream? profileLock=null;
        string? transient=null;
        try{
            if(!test&&UpdateHandoff.IsInstalling()&&(priv||UpdateHandoff.PendingHealth(args) is null)){
                MessageBox.Show("Aether is finishing an update. It will reopen when it is ready.","Aether");
                return 2;
            }
            if(!priv)profileLock=new FileStream(Path.Combine(root,"profile.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None);
            else{transient=Path.Combine(root,"private-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(transient);}
            var app=new Application{ShutdownMode=ShutdownMode.OnMainWindowClose};
            var main=new BrowserWindow(transient??root,priv,test,phase,args);
            app.MainWindow=main;
            return app.Run(main);
        }catch(Exception e){
            if(test)File.WriteAllText(Path.Combine(root,"failure.txt"),e.ToString());
            else MessageBox.Show("Aether could not open its profile or engine.\n"+e.Message,"Aether");
            return 1;
        }finally{profileLock?.Dispose();if(transient!=null)try{Directory.Delete(transient,true);}catch(IOException){}catch(UnauthorizedAccessException){}}
    }
}
