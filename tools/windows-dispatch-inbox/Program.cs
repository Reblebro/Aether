using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text;

int checks=0;
void Check(bool value,string name){if(!value)throw new Exception(name);checks++;}
void Reject(Action test,string name)
{
    try{test();}
    catch(Exception e) when(e is IOException or UnauthorizedAccessException or FormatException or InvalidOperationException)
    {checks++;return;}
    throw new Exception("Accepted unsafe case: "+name);
}
using var identity=WindowsIdentity.GetCurrent();
var sid=identity.User!;
var root=Directory.CreateTempSubdirectory("aether-inbox-");
try
{
    var acl=new DirectorySecurity();
    acl.SetOwner(sid);acl.SetAccessRuleProtection(true,false);
    acl.AddAccessRule(new FileSystemAccessRule(sid,FileSystemRights.FullControl,
        InheritanceFlags.ContainerInherit|InheritanceFlags.ObjectInherit,PropagationFlags.None,AccessControlType.Allow));
    root.SetAccessControl(acl);
    byte[] directive=Encoding.UTF8.GetBytes("AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: inbox-1\n\nExact ☃\n");
    var registry=Enumerable.Range(1,4).Select(w=>new DispatchRouter.Registration("Aether",w,$"https://chatgpt.com/c/inbox-{w}")).ToArray();
    string dir=Path.Combine(root.FullName,DispatchInbox.DirectoryName);
    Reject(()=>DispatchInbox.Enable(root.FullName,true),"private enable");
    Check(!Directory.Exists(dir),"no private files");
    Reject(()=>DispatchInbox.Publish(root.FullName,directive,false,false),"no implicit enable");
    Check(!Directory.Exists(dir),"no implicit directory");
    Check(DispatchInbox.Enable(root.FullName,false)==dir,"enable");
    string key=Path.Combine(dir,DispatchInbox.KeyName);
    string message=Path.Combine(dir,DispatchInbox.MessageName);
    byte[] originalKey=File.ReadAllBytes(key);
    Check(originalKey.Length==32,"random key length");
    Check(DispatchInbox.Enable(root.FullName,false)==dir&&originalKey.SequenceEqual(File.ReadAllBytes(key)),"idempotent enable");
    Reject(()=>DispatchInbox.Preview(root.FullName,registry,true),"private preview");
    Reject(()=>DispatchInbox.Publish(root.FullName,directive,false,true),"private publish");
    Check(!File.Exists(message),"private no write");
    DispatchInbox.Publish(root.FullName,directive,false,false);
    byte[] original=File.ReadAllBytes(message);
    var plan=DispatchInbox.Preview(root.FullName,registry,false);
    Check(plan.Rows.Count==4&&plan.Rows.All(r=>r.Text.EndsWith("Exact ☃\n",StringComparison.Ordinal)),"exact authenticated routing");
    var bytes=Encoding.ASCII.GetBytes("AETHER-INBOX/1\n"+Convert.ToHexString(HMACSHA256.HashData(originalKey,directive)).ToLowerInvariant()+"\n");
    Check(original.SequenceEqual(bytes.Concat(directive)),"Linux v1 wire parity");
    Reject(()=>DispatchInbox.Publish(root.FullName,directive,false,false),"no clobber");
    Check(File.ReadAllBytes(message).SequenceEqual(original),"existing envelope intact");
    Check(Directory.GetFiles(dir).Length==2,"temporary cleanup");
    File.WriteAllBytes(message,original[..^1]);
    Reject(()=>DispatchInbox.Preview(root.FullName,registry,false),"tamper");
    File.WriteAllBytes(message,original);
    string changed=Encoding.UTF8.GetString(directive).Replace("inbox-1","inbox-2");
    DispatchInbox.Publish(root.FullName,Encoding.UTF8.GetBytes(changed),true,false);
    Check(DispatchInbox.Preview(root.FullName,registry,false).Id=="inbox-2","explicit replace");
    var keyInfo=new FileInfo(key);var safeAcl=keyInfo.GetAccessControl();
    var unsafeAcl=keyInfo.GetAccessControl();
    unsafeAcl.AddAccessRule(new FileSystemAccessRule(new SecurityIdentifier(WellKnownSidType.WorldSid,null),FileSystemRights.Read,AccessControlType.Allow));
    keyInfo.SetAccessControl(unsafeAcl);
    Reject(()=>DispatchInbox.Preview(root.FullName,registry,false),"other user key access");
    keyInfo.SetAccessControl(safeAcl);
    string alias=Path.Combine(dir,"key-hardlink");
    Check(Native.CreateHardLink(alias,key,IntPtr.Zero),"fixture hardlink created");
    Reject(()=>DispatchInbox.Preview(root.FullName,registry,false),"key hardlink rejected");
    File.Delete(alias);
    Check(DispatchInbox.Preview(root.FullName,registry,false).Id=="inbox-2","restored safe key");
    var dirInfo=new DirectoryInfo(dir);var safeDirAcl=dirInfo.GetAccessControl();
    var unsafeDirAcl=dirInfo.GetAccessControl();unsafeDirAcl.SetAccessRuleProtection(false,true);dirInfo.SetAccessControl(unsafeDirAcl);
    Reject(()=>DispatchInbox.Preview(root.FullName,registry,false),"unprotected directory");
    dirInfo.SetAccessControl(safeDirAcl);
    Check(DispatchInbox.Preview(root.FullName,registry,false).Rows.Count==4,"safe directory restored");
    Console.WriteLine($"PASS Windows authenticated inbox {checks} assertions; exact HMAC wire format, private isolation, ACL and hardlink guards; preview only");
}
finally { root.Delete(true); }

internal static class Native
{
    [DllImport("kernel32.dll",EntryPoint="CreateHardLinkW",CharSet=CharSet.Unicode,SetLastError=true)]
    [return:MarshalAs(UnmanagedType.Bool)]
    internal static extern bool CreateHardLink(string file,string existing,IntPtr reserved);
}
