using System.IO;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text.RegularExpressions;
using System.Runtime.Versioning;

// Quarantine only. A digest authenticates bytes against metadata, not a publisher.
// No activation API and no reference from BrowserWindow or Updates.Check.
[SupportedOSPlatform("windows")]
internal sealed class UpdateQuarantine
{
    internal const long MaximumBytes=256L*1024*1024;
    internal sealed record Spec(string Version,long Length,string Sha256)
    {
        internal string Name
        {
            get {
                if(!Regex.IsMatch(Version,@"\A(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\z")||
                    Length<1||Length>MaximumBytes||!Regex.IsMatch(Sha256,@"\A[a-f0-9]{64}\z"))throw new InvalidDataException("Invalid quarantine specification");
                return $"payload-{Version}-{Length}-{Sha256}.pending";
            }
        }
    }
    private readonly DirectoryInfo root;
    private readonly SecurityIdentifier owner,system=new(WellKnownSidType.LocalSystemSid,null);
    internal UpdateQuarantine(string directoryName="Aether.UpdateQuarantine")
    {
        if(!OperatingSystem.IsWindows())throw new PlatformNotSupportedException();
        if(!Regex.IsMatch(directoryName,@"\AAether[.][a-zA-Z0-9.-]{1,100}\z")||directoryName.EndsWith('.'))throw new InvalidDataException("Invalid quarantine directory");
        owner=WindowsIdentity.GetCurrent().User??throw new UnauthorizedAccessException("Current SID missing");
        string parent=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        if(string.IsNullOrWhiteSpace(parent)||!Path.IsPathFullyQualified(parent))throw new UnauthorizedAccessException("Local application data unavailable");
        for(DirectoryInfo? p=new(parent);p!=null;p=p.Parent)
            if((p.Attributes&FileAttributes.ReparsePoint)!=0)throw new UnauthorizedAccessException("Reparse ancestor");
        root=new DirectoryInfo(Path.Combine(parent,directoryName));
        if(!root.Exists){
            var security=new DirectorySecurity();security.SetOwner(owner);security.SetAccessRuleProtection(true,false);
            foreach(var sid in new[]{owner,system})security.AddAccessRule(new FileSystemAccessRule(sid,FileSystemRights.FullControl,InheritanceFlags.ContainerInherit|InheritanceFlags.ObjectInherit,PropagationFlags.None,AccessControlType.Allow));
            root.Create(security);
        }
        CheckRoot();
    }
    private void CheckAcl(FileSystemSecurity security,bool requireProtected)
    {
        if(!owner.Equals(security.GetOwner(typeof(SecurityIdentifier)))||(requireProtected&&!security.AreAccessRulesProtected))throw new UnauthorizedAccessException("Unexpected quarantine ownership or inheritance");
        bool ownRule=false;
        foreach(FileSystemAccessRule rule in security.GetAccessRules(true,true,typeof(SecurityIdentifier))){
            if(rule.AccessControlType!=AccessControlType.Allow)continue;
            if(!owner.Equals(rule.IdentityReference)&&!system.Equals(rule.IdentityReference))throw new UnauthorizedAccessException("Quarantine grants access to unexpected principal");
            if(owner.Equals(rule.IdentityReference)&&(rule.FileSystemRights&FileSystemRights.FullControl)==FileSystemRights.FullControl)ownRule=true;
        }
        if(!ownRule)throw new UnauthorizedAccessException("Quarantine owner control missing");
    }
    private void CheckRoot()
    {
        root.Refresh();
        if(!root.Exists||(root.Attributes&FileAttributes.ReparsePoint)!=0)throw new UnauthorizedAccessException("Unsafe quarantine root");
        CheckAcl(root.GetAccessControl(AccessControlSections.Owner|AccessControlSections.Access),true);
    }
    private void CheckFile(string path)
    {
        var f=new FileInfo(path);
        if(!f.Exists||(f.Attributes&(FileAttributes.ReparsePoint|FileAttributes.Directory))!=0)throw new UnauthorizedAccessException("Unsafe quarantine file");
        CheckAcl(f.GetAccessControl(AccessControlSections.Owner|AccessControlSections.Access),false);
    }
    private FileStream CreateOwnedFile(string path,int bufferSize,FileOptions options)
    {
        // An elevated token can default to the Administrators owner SID even
        // under a user-owned directory. Set the intended owner at creation,
        // never widen the ACL or repair a pre-existing unknown file.
        var security=new FileSecurity();security.SetOwner(owner);security.SetAccessRuleProtection(true,false);
        foreach(var sid in new[]{owner,system})security.AddAccessRule(new FileSystemAccessRule(sid,FileSystemRights.FullControl,AccessControlType.Allow));
        return new FileInfo(path).Create(FileMode.CreateNew,FileSystemRights.FullControl,FileShare.None,bufferSize,options,security);
    }
    private FileStream Acquire()
    {
        CheckRoot();string path=Path.Combine(root.FullName,"stage.lock");
        if(File.Exists(path)){CheckFile(path);return new FileStream(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None);}
        return CreateOwnedFile(path,4096,FileOptions.None);
    }
    private void RecoverInterrupted()
    {
        foreach(string path in Directory.EnumerateFiles(root.FullName,"incoming-*.part")){
            if(!Regex.IsMatch(Path.GetFileName(path),@"\Aincoming-[a-f0-9]{32}[.]part\z"))throw new InvalidDataException("Unexpected partial file");
            CheckFile(path);File.Delete(path);
        }
    }
    private async Task VerifyFile(string path,Spec spec,CancellationToken token)
    {
        CheckFile(path);
        using var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read,65536,FileOptions.Asynchronous|FileOptions.SequentialScan);
        if(stream.Length!=spec.Length)throw new InvalidDataException("Quarantine size mismatch");
        byte[] hash=await SHA256.HashDataAsync(stream,token);
        if(!CryptographicOperations.FixedTimeEquals(hash,Convert.FromHexString(spec.Sha256)))throw new InvalidDataException("Quarantine digest mismatch");
    }
    internal async Task<string> StageAsync(Spec spec,Stream source,CancellationToken cancellation=default)
    {
        string final=Path.Combine(root.FullName,spec.Name);
        using var deadline=CancellationTokenSource.CreateLinkedTokenSource(cancellation);deadline.CancelAfter(TimeSpan.FromSeconds(120));var token=deadline.Token;
        token.ThrowIfCancellationRequested();
        using var guard=Acquire();RecoverInterrupted();
        // One payload maximum; explicit verified cleanup required before replacing
        // a different staged version. Never discard an earlier receipt silently.
        string[] existing=Directory.GetFiles(root.FullName,"*.pending");
        if(existing.Length>1||(existing.Length==1&&!String.Equals(existing[0],final,StringComparison.OrdinalIgnoreCase)))throw new IOException("Other candidate already quarantined");
        if(File.Exists(final)){await VerifyFile(final,spec,token);return final;}
        string temp=Path.Combine(root.FullName,"incoming-"+Guid.NewGuid().ToString("N")+".part");
        try{
            using(var output=CreateOwnedFile(temp,65536,FileOptions.Asynchronous|FileOptions.WriteThrough)){
                using var hash=IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
                byte[] buffer=new byte[65536];long count=0;int n;
                while((n=await source.ReadAsync(buffer.AsMemory(),token))!=0){
                    count+=n;if(count>spec.Length)throw new InvalidDataException("Oversize payload");
                    hash.AppendData(buffer,0,n);await output.WriteAsync(buffer.AsMemory(0,n),token);
                }
                if(count!=spec.Length||!CryptographicOperations.FixedTimeEquals(hash.GetHashAndReset(),Convert.FromHexString(spec.Sha256)))throw new InvalidDataException("Quarantine size or digest mismatch");
                await output.FlushAsync(token);output.Flush(true);
            }
            token.ThrowIfCancellationRequested();CheckFile(temp);CheckRoot();
            File.Move(temp,final,false);
            return final;
        }finally{if(File.Exists(temp)){CheckFile(temp);File.Delete(temp);}}
    }
    internal async Task VerifyStagedAsync(Spec spec,CancellationToken token=default)
    {
        using var guard=Acquire();await VerifyFile(Path.Combine(root.FullName,spec.Name),spec,token);
    }
}
