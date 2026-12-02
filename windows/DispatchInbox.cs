using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text;
using Microsoft.Win32.SafeHandles;

// Windows implementation of the existing AETHER-INBOX/1 HMAC envelope.
// Only explicit local owner actions. No listener, polling, queue writes or
// browser interactions. Same-account programs and administrators are trusted
// at the OS boundary; this is not protection against a compromised account.
internal static class DispatchInbox
{
    internal const string DirectoryName = "directive-inbox";
    internal const string KeyName = "directive-inbox.key";
    internal const string MessageName = "directive-inbox.msg";
    private static readonly byte[] Prefix = Encoding.ASCII.GetBytes("AETHER-INBOX/1\n");
    private static readonly UTF8Encoding Utf8 = new(false, true);
    private static readonly SecurityIdentifier SystemSid = new(WellKnownSidType.LocalSystemSid, null);
    private static readonly SecurityIdentifier AdminSid = new(WellKnownSidType.BuiltinAdministratorsSid, null);

    [StructLayout(LayoutKind.Sequential)]
    private struct FileInfoByHandle
    {
        internal uint Attributes, CreationLow, CreationHigh, AccessLow, AccessHigh,
            WriteLow, WriteHigh, Volume, SizeHigh, SizeLow, Links, IndexHigh, IndexLow;
    }
    [DllImport("kernel32.dll", SetLastError=true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetFileInformationByHandle(SafeFileHandle handle, out FileInfoByHandle info);

    private static SecurityIdentifier CurrentSid()
    {
        using var identity = WindowsIdentity.GetCurrent();
        return identity.User ?? throw new IOException("Windows user SID unavailable");
    }
    private static void Normal(bool privateProfile)
    {
        if (privateProfile || !OperatingSystem.IsWindows())
            throw new InvalidOperationException("Local inbox unavailable outside normal Windows profile");
    }
    private static bool Trusted(SecurityIdentifier sid, SecurityIdentifier owner, bool parent) =>
        sid.Equals(owner) || sid.Equals(SystemSid) || (parent && sid.Equals(AdminSid));
    private static void CheckAcl(FileSystemSecurity security, SecurityIdentifier owner, bool parent)
    {
        if (security.GetOwner(typeof(SecurityIdentifier)) is not SecurityIdentifier actual ||
            !(actual.Equals(owner) || (parent && actual.Equals(AdminSid))))
            throw new IOException("Unexpected local inbox owner");
        // Dedicated inbox files may inherit only from the protected inbox
        // directory. The host root may additionally allow administrators.
        const FileSystemRights mutation = FileSystemRights.Write |
            FileSystemRights.Delete | FileSystemRights.DeleteSubdirectoriesAndFiles |
            FileSystemRights.ChangePermissions | FileSystemRights.TakeOwnership;
        foreach (FileSystemAccessRule rule in security.GetAccessRules(true,true,typeof(SecurityIdentifier)))
        {
            if (rule.AccessControlType != AccessControlType.Allow) continue;
            if (rule.IdentityReference is not SecurityIdentifier sid)
                throw new IOException("Unknown local inbox access identity");
            if (!Trusted(sid, owner, parent) &&
                (!parent || (rule.FileSystemRights & mutation) != 0))
                throw new IOException("Local inbox accessible to another identity");
        }
    }
    private static DirectorySecurity DirectoryAcl(SecurityIdentifier sid)
    {
        var security = new DirectorySecurity();
        security.SetOwner(sid);
        security.SetAccessRuleProtection(true,false);
        foreach (var who in new[]{sid,SystemSid}.Distinct())
            security.AddAccessRule(new FileSystemAccessRule(who,FileSystemRights.FullControl,
                InheritanceFlags.ContainerInherit|InheritanceFlags.ObjectInherit,
                PropagationFlags.None,AccessControlType.Allow));
        return security;
    }
    private static FileSecurity FileAcl(SecurityIdentifier sid)
    {
        var security = new FileSecurity();
        security.SetOwner(sid);
        security.SetAccessRuleProtection(true,false);
        foreach (var who in new[]{sid,SystemSid}.Distinct())
            security.AddAccessRule(new FileSystemAccessRule(who,FileSystemRights.FullControl,AccessControlType.Allow));
        return security;
    }
    private static void NoReparseDirectory(DirectoryInfo info)
    {
        for (DirectoryInfo? current=info; current!=null; current=current.Parent)
        {
            var attributes=current.Attributes;
            if ((attributes&FileAttributes.ReparsePoint)!=0 || (attributes&FileAttributes.Directory)==0)
                throw new IOException("Local inbox path cannot use reparse points");
        }
    }
    private static DirectoryInfo Root(string normalStateRoot, bool create)
    {
        if (!Path.IsPathFullyQualified(normalStateRoot))
            throw new IOException("Absolute normal-profile state path required");
        var host=new DirectoryInfo(Path.GetFullPath(normalStateRoot));
        string? drive=Path.GetPathRoot(host.FullName);
        if (drive==null || drive.Length!=3 || drive[1]!=':' ||
            new DriveInfo(drive).DriveType!=DriveType.Fixed)
            throw new IOException("Local fixed Windows drive required");
        NoReparseDirectory(host);
        var sid=CurrentSid();
        CheckAcl(host.GetAccessControl(AccessControlSections.Owner|AccessControlSections.Access),sid,true);
        var inbox=new DirectoryInfo(Path.Combine(host.FullName,DirectoryName));
        if (create && !inbox.Exists)
            inbox.Create(DirectoryAcl(sid));
        inbox.Refresh();
        NoReparseDirectory(inbox);
        var security=inbox.GetAccessControl(AccessControlSections.Owner|AccessControlSections.Access);
        if (!security.AreAccessRulesProtected) throw new IOException("Inbox ACL must be protected");
        CheckAcl(security,sid,false);
        return inbox;
    }
    private static byte[] ReadPrivate(DirectoryInfo inbox,string name,int maximum)
    {
        var path=Path.Combine(inbox.FullName,name);
        if ((File.GetAttributes(path)&(FileAttributes.ReparsePoint|FileAttributes.Directory))!=0)
            throw new IOException("Inbox entry must be an ordinary file");
        using var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read);
        if (!GetFileInformationByHandle(stream.SafeFileHandle,out var info) || info.Links!=1 ||
            (info.Attributes&(uint)(FileAttributes.ReparsePoint|FileAttributes.Directory))!=0)
            throw new IOException("Linked or unsafe inbox file");
        CheckAcl(stream.GetAccessControl(),CurrentSid(),false);
        long length=stream.Length;
        if (length<=0 || length>maximum) throw new IOException("Inbox entry exceeds size bound");
        byte[] data=new byte[(int)length];
        stream.ReadExactly(data);
        if (stream.ReadByte()!=-1) throw new IOException("Inbox entry changed during read");
        return data;
    }
    private static void WriteNew(string path,byte[] bytes)
    {
        // Directory already has a protected owner-only ACL. Explicit file ACL
        // preserves privacy even if a same-account process later moves the file.
        bool created=false;
        try
        {
            using var stream=new FileInfo(path).Create(FileMode.CreateNew,
                FileSystemRights.Write,FileShare.None,4096,FileOptions.WriteThrough,
                FileAcl(CurrentSid()));
            created=true;
            stream.Write(bytes);
            stream.Flush(true);
        }
        catch
        {
            if (created) File.Delete(path);
            throw;
        }
    }
    internal static string Enable(string normalStateRoot,bool privateProfile)
    {
        Normal(privateProfile);
        var inbox=Root(normalStateRoot,true);
        try
        {
            byte[] key=ReadPrivate(inbox,KeyName,32);
            try { if(key.Length!=32) throw new IOException("Invalid inbox key"); }
            finally { CryptographicOperations.ZeroMemory(key); }
        }
        catch(FileNotFoundException)
        {
            byte[] key=RandomNumberGenerator.GetBytes(32);
            try { WriteNew(Path.Combine(inbox.FullName,KeyName),key); }
            finally { CryptographicOperations.ZeroMemory(key); }
        }
        return inbox.FullName;
    }
    private static byte[] Key(DirectoryInfo inbox)
    {
        var key=ReadPrivate(inbox,KeyName,32);
        if(key.Length==32) return key;
        CryptographicOperations.ZeroMemory(key);
        throw new IOException("Invalid inbox key");
    }
    internal static DispatchRouter.Plan Preview(string normalStateRoot,
        IEnumerable<DispatchRouter.Registration> registry,bool privateProfile)
    {
        Normal(privateProfile);
        var inbox=Root(normalStateRoot,false);
        byte[] key=Key(inbox);
        try
        {
            byte[] envelope=ReadPrivate(inbox,MessageName,DispatchRouter.MaxEnvelopeBytes+100);
            int offset=Prefix.Length+65;
            if(envelope.Length<=offset || !envelope.AsSpan(0,Prefix.Length).SequenceEqual(Prefix) ||
                envelope[offset-1]!=(byte)'\n')
                throw new FormatException("Malformed authenticated inbox envelope");
            var hex=envelope.AsSpan(Prefix.Length,64);
            foreach(byte b in hex)
                if(!((b>=(byte)'0'&&b<=(byte)'9')||(b>=(byte)'a'&&b<=(byte)'f')))
                    throw new FormatException("Malformed inbox authentication");
            byte[] mac=Convert.FromHexString(Encoding.ASCII.GetString(hex));
            byte[] actual=HMACSHA256.HashData(key,envelope.AsSpan(offset));
            if(!CryptographicOperations.FixedTimeEquals(mac,actual))
                throw new FormatException("Local inbox authentication failed");
            return DispatchRouter.Preview(envelope.AsSpan(offset),registry,false);
        }
        finally { CryptographicOperations.ZeroMemory(key); }
    }
    // Reference same-account producer. Only an explicitly enabled inbox can
    // accept an envelope. Never overwrite earlier work unless requested.
    internal static void Publish(string normalStateRoot,byte[] directive,bool replace,bool privateProfile)
    {
        Normal(privateProfile);
        if(directive.Length==0 || directive.Length>DispatchRouter.MaxEnvelopeBytes ||
            directive.Contains((byte)0))
            throw new FormatException("Invalid directive bounds");
        string source=Utf8.GetString(directive);
        if(!source.StartsWith("AETHER-DIRECTIVE/1\n",StringComparison.Ordinal) ||
            !source.Contains("\n\n",StringComparison.Ordinal))
            throw new FormatException("Structured directive required");
        var inbox=Root(normalStateRoot,false);
        byte[] key=Key(inbox);
        string temporary=Path.Combine(inbox.FullName,".directive-"+Guid.NewGuid().ToString("N"));
        try
        {
            string mac=Convert.ToHexString(HMACSHA256.HashData(key,directive)).ToLowerInvariant();
            byte[] header=Encoding.ASCII.GetBytes("AETHER-INBOX/1\n"+mac+"\n");
            byte[] envelope=new byte[header.Length+directive.Length];
            header.CopyTo(envelope,0);directive.CopyTo(envelope,header.Length);
            WriteNew(temporary,envelope);
            string destination=Path.Combine(inbox.FullName,MessageName);
            if(replace)
            {
                try { _=ReadPrivate(inbox,MessageName,DispatchRouter.MaxEnvelopeBytes+100); }
                catch(FileNotFoundException) { }
            }
            File.Move(temporary,destination,replace);
        }
        finally
        {
            CryptographicOperations.ZeroMemory(key);
            if(File.Exists(temporary)) File.Delete(temporary);
        }
    }
}
