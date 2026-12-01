using System.IO;
using System.Security.Cryptography;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Runtime.Versioning;
static void Require(bool ok,string message){if(!ok)throw new Exception(message);Console.WriteLine("PASS "+message);}
static async Task Reject<T>(Func<Task> work,string name) where T:Exception
{
    try{await work();}catch(T){Console.WriteLine("PASS "+name);return;}
    throw new Exception("Accepted "+name);
}
if(!OperatingSystem.IsWindows())throw new PlatformNotSupportedException();
string name="Aether.QuarantineFixture-"+Guid.NewGuid().ToString("N");
string root=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),name);
byte[] good="controlled fixture bytes; not an executable"u8.ToArray();
var spec=new UpdateQuarantine.Spec("0.3.5",good.Length,Convert.ToHexString(SHA256.HashData(good)).ToLowerInvariant());
try{
    var store=new UpdateQuarantine(name);
    string marker=Path.Combine(root,"unrelated-profile-marker");File.WriteAllText(marker,"must survive");
    await Reject<InvalidDataException>(()=>store.StageAsync(spec with {Version="../escape"},new MemoryStream(good)),"path traversal rejected");
    await Reject<InvalidDataException>(()=>store.StageAsync(spec with {Length=0},new MemoryStream(good)),"zero length rejected");
    await Reject<InvalidDataException>(()=>store.StageAsync(spec with {Sha256=new string('x',64)},new MemoryStream(good)),"bad digest rejected");
    await Reject<InvalidDataException>(()=>store.StageAsync(spec,new MemoryStream(good[..^1])),"truncated payload");
    await Reject<InvalidDataException>(()=>store.StageAsync(spec,new MemoryStream(good.Concat(new byte[]{1}).ToArray())),"oversized payload");
    await Reject<InvalidDataException>(()=>store.StageAsync(spec,new MemoryStream(new byte[good.Length])),"wrong digest");
    Require(Directory.GetFiles(root,"*.part").Length==0&&Directory.GetFiles(root,"*.pending").Length==0,"failed writes leave no staged or partial files");
    using(var c=new CancellationTokenSource()){c.CancelAfter(30);await Reject<OperationCanceledException>(()=>store.StageAsync(spec,new StalledStream(),c.Token),"stalled transfer cancellation");}
    Require(Directory.GetFiles(root,"*.part").Length==0,"cancelled transfer cleaned");
    string interrupted=Path.Combine(root,"incoming-"+Guid.NewGuid().ToString("N")+".part");
    var acl=new FileSecurity();var sid=WindowsIdentity.GetCurrent().User!;acl.SetOwner(sid);acl.SetAccessRuleProtection(true,false);
    foreach(var allowed in new[]{sid,new SecurityIdentifier(WellKnownSidType.LocalSystemSid,null)})acl.AddAccessRule(new FileSystemAccessRule(allowed,FileSystemRights.FullControl,AccessControlType.Allow));
    using(var interruptedFile=new FileInfo(interrupted).Create(FileMode.CreateNew,FileSystemRights.FullControl,FileShare.None,4096,FileOptions.None,acl)){interruptedFile.Write("interrupted"u8);}
    using(var busy=new FileStream(Path.Combine(root,"stage.lock"),FileMode.Open,FileAccess.ReadWrite,FileShare.None)){
        await Reject<IOException>(()=>store.StageAsync(spec,new MemoryStream(good)),"concurrent staging denied");
    }
    string staged=await store.StageAsync(spec,new MemoryStream(good));
    Require(!File.Exists(interrupted),"interrupted write recovered under lock");
    Require(Path.GetExtension(staged)==".pending"&&File.ReadAllBytes(staged).SequenceEqual(good),"verified bytes quarantined as non-installer");
    await store.VerifyStagedAsync(spec);
    Require(await store.StageAsync(spec,new MemoryStream(Array.Empty<byte>()))==staged,"existing verified payload reused");
    await Reject<IOException>(()=>store.StageAsync(spec with{Version="0.3.6"},new MemoryStream(good)),"second candidate cannot replace existing quarantine");
    File.WriteAllBytes(staged,new byte[good.Length]);
    await Reject<InvalidDataException>(()=>store.VerifyStagedAsync(spec),"tampering detected");
    Require(File.ReadAllText(marker)=="must survive","unrelated files preserved");
    var dir=new DirectoryInfo(root);
    var original=dir.GetAccessControl(AccessControlSections.Owner|AccessControlSections.Access);
    var altered=dir.GetAccessControl(AccessControlSections.Owner|AccessControlSections.Access);
    altered.AddAccessRule(new FileSystemAccessRule(new SecurityIdentifier(WellKnownSidType.WorldSid,null),FileSystemRights.ReadAndExecute,AccessControlType.Allow));
    try{dir.SetAccessControl(altered);await Reject<UnauthorizedAccessException>(()=>store.VerifyStagedAsync(spec),"unsafe ACL rejected");}
    finally{dir.SetAccessControl(original);}
    Console.WriteLine("PASS all quarantine fixtures; no installer executed or trusted");
}finally{if(Directory.Exists(root))Directory.Delete(root,true);}
sealed class StalledStream:MemoryStream{public override async ValueTask<int> ReadAsync(Memory<byte> buffer,CancellationToken cancellationToken=default){await Task.Delay(Timeout.Infinite,cancellationToken);return 0;}}
