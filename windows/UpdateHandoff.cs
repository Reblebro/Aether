using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;

// The updater owns only the exact default per-user install and its private transaction area.
internal static class UpdateHandoff
{
    private static readonly string Local=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
    private static string StageRoot=>Path.Combine(Local,"Aether","update-stage");
    private static string InstallDir=>Path.Combine(Local,"Programs","Aether");
    private static bool TokenShape(string value)=>Regex.IsMatch(value,@"\A[0-9a-f]{32}\z",RegexOptions.CultureInvariant);
    private static string Ticket(string id)=>Path.Combine(StageRoot,"tx-"+id);
    private static void CheckDirectory(string path)
    {
        for(var p=new DirectoryInfo(Path.GetFullPath(path));p!=null;p=p.Parent){
            if(!p.Exists)throw new IOException("Update directory missing");
            if((p.Attributes&FileAttributes.ReparsePoint)!=0)throw new IOException("Unsafe update directory");
        }
    }
    internal static bool IsInstalling()
    {
        try{using var file=new FileStream(Path.Combine(StageRoot,"activation.lock"),FileMode.Open,FileAccess.Read,FileShare.ReadWrite);}
        catch(FileNotFoundException){return false;}catch(DirectoryNotFoundException){return false;}
        catch(IOException){return true;}catch(UnauthorizedAccessException){return true;}
        return false;
    }
    internal static string? PendingHealth(string[] args)
    {
        var options=args.Where(x=>x.StartsWith("--update-health=",StringComparison.Ordinal)).ToArray();
        if(options.Length!=1)return null;
        string id=options[0][16..];
        if(!TokenShape(id)||!IsInstalling())return null;
        try{
            CheckDirectory(Ticket(id));
            var plant=new FileInfo(Path.Combine(Ticket(id),"awaiting-health"));
            return plant.Exists&&plant.Length==0&&(plant.Attributes&FileAttributes.ReparsePoint)==0?id:null;
        }catch(IOException){return null;}catch(UnauthorizedAccessException){return null;}
    }
    internal static void SignalHealthy(string id)
    {
        if(PendingHealth(["--update-health="+id])!=id)throw new IOException("Update health ticket invalid");
        using var ready=new FileStream(Path.Combine(Ticket(id),"healthy"),FileMode.CreateNew,FileAccess.Write,FileShare.Read);
        ready.Flush(true);
    }
    internal static bool TakeRollbackNotice()
    {
        try{
            if(!Directory.Exists(StageRoot))return false;CheckDirectory(StageRoot);
            var f=Path.Combine(StageRoot,"rolled-back");
            if(!File.Exists(f)||(File.GetAttributes(f)&FileAttributes.ReparsePoint)!=0)return false;
            File.Delete(f);return true;
        }catch(IOException){return false;}catch(UnauthorizedAccessException){return false;}
    }
    internal sealed class TicketHandle(Process worker,FileStream consent) : IDisposable
    {
        // Worker waits for parent exit AND this one-shot consent signal.
        private bool approved;
        internal void Commit(){consent.WriteByte(0x41);consent.Flush(true);approved=true;}
        public void Dispose(){consent.Dispose();if(!approved&&!worker.HasExited){try{worker.Kill();}catch(InvalidOperationException){}}worker.Dispose();}
    }
    internal static async Task<TicketHandle> StartAsync(Updates.Ready update,string current,CancellationToken cancellation)
    {
        string exe=Path.Combine(InstallDir,"Aether.exe");
        if(!string.Equals(Environment.ProcessPath,exe,StringComparison.OrdinalIgnoreCase))throw new IOException("Unsupported install path");
        CheckDirectory(InstallDir);CheckDirectory(StageRoot);
        if(IsInstalling())throw new IOException("An update is already in progress");
        string id=Guid.NewGuid().ToString("N"),tx=Ticket(id);
        Directory.CreateDirectory(tx);CheckDirectory(tx);
        var consent=new FileStream(Path.Combine(tx,"commit"),FileMode.CreateNew,FileAccess.Write,FileShare.Read);
        Process? worker=null;
        try{
            using var input=Assembly.GetExecutingAssembly().GetManifestResourceStream("Aether.UpdateWorker.ps1")??throw new IOException("Missing updater");
            using var reader=new StreamReader(input);
            string script=await reader.ReadToEndAsync(cancellation)+"\nInvoke-AetherMain\n";
            string encoded=Convert.ToBase64String(Encoding.Unicode.GetBytes(script));
            if(encoded.Length>26000)throw new IOException("Update worker too large");
            var info=new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,"WindowsPowerShell","v1.0","powershell.exe")){
                UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=tx
            };
            foreach(var arg in new[]{"-NoLogo","-NoProfile","-NonInteractive","-EncodedCommand",encoded})
                info.ArgumentList.Add(arg);
            // This is Windows PowerShell 5.1, even when Aether itself was
            // launched from PowerShell 7. Let it resolve its own inbox modules.
            info.Environment.Remove("PSModulePath");
            using var parent=Process.GetCurrentProcess();
            info.Environment["AETHER_UP_TX"]=id;
            info.Environment["AETHER_UP_PID"]=parent.Id.ToString(System.Globalization.CultureInfo.InvariantCulture);
            info.Environment["AETHER_UP_START"]=parent.StartTime.ToUniversalTime().Ticks.ToString(System.Globalization.CultureInfo.InvariantCulture);
            info.Environment["AETHER_UP_OLD"]=current;
            info.Environment["AETHER_UP_TAG"]=update.Asset.Tag;
            info.Environment["AETHER_UP_DIGEST"]=update.Asset.Digest;
            info.Environment["AETHER_UP_LENGTH"]=update.Asset.Length.ToString(System.Globalization.CultureInfo.InvariantCulture);
            info.Environment["AETHER_UP_SIGNER"]=update.Publisher;
            worker=Process.Start(info)??throw new IOException("Could not start updater");
            using var deadline=CancellationTokenSource.CreateLinkedTokenSource(cancellation);
            deadline.CancelAfter(TimeSpan.FromSeconds(25));
            var token=deadline.Token;
            while(!File.Exists(Path.Combine(tx,"ready"))){
                if(worker.HasExited)throw new IOException("Update preparation was refused");
                await Task.Delay(125,token);
            }
            if(worker.HasExited)throw new IOException("Update preparation ended");
            var handle=new TicketHandle(worker,consent);worker=null;return handle;
        }catch{
            consent.Dispose();
            if(worker!=null){try{if(!worker.HasExited)worker.Kill();}catch(InvalidOperationException){}finally{worker.Dispose();}}
            throw;
        }
    }
}
