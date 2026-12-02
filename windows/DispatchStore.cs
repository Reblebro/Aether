using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using Aether.Dispatch;

// Single-owner normal-profile store. Immutable snapshots and atomic same-directory
// replacement; corrupted or unsupported files are preserved, never silently reset.
internal sealed class DispatchStore : IDisposable
{
    internal sealed record Job(string Id,string Project,int Worker,string Url,string Directive,string Text,string State);
    internal sealed record State(int Schema,DispatchRouter.Registration[] Workers,Job[] Jobs,string? PromptMaker,bool Paused,bool Stopped,string[] PausedProjects);
    private const int MaxFile=64*1024*1024;
    private static readonly UTF8Encoding Utf8=new(false,true);
    private static readonly Regex DirectiveId=new(@"\A[A-Za-z0-9_.-]{1,128}\z",RegexOptions.CultureInvariant);
    private static readonly JsonSerializerOptions Json=new(){UnmappedMemberHandling=System.Text.Json.Serialization.JsonUnmappedMemberHandling.Disallow};
    private readonly string directory,path;
    private readonly FileStream ownership;
    private State state;
    internal DispatchStore(string profile,bool privateProfile)
    {
        if(privateProfile)throw new InvalidOperationException("Private profile cannot open Dispatch");
        directory=Path.Combine(profile,"dispatch");
        Directory.CreateDirectory(directory);Safe(directory);
        path=Path.Combine(directory,"queue.json");
        string lockPath=Path.Combine(directory,"queue.lock");Safe(lockPath);
        ownership=new FileStream(lockPath,FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None);
        try{
            Safe(path);
            state=File.Exists(path)?JsonSerializer.Deserialize<State>(Read(path,MaxFile),Json)??throw new InvalidDataException("Missing queue"):new(1,[],[],null,false,false,[]);
            Validate(state);
            if(state.Jobs.Any(j=>j.State=="reviewing"))
                Commit(state with {Jobs=state.Jobs.Select(j=>j.State=="reviewing"?j with {State="unknown"}:j).ToArray()});
        }catch{ownership.Dispose();throw;}
    }
    private static void Safe(string p)
    {
        try{if((File.GetAttributes(p)&FileAttributes.ReparsePoint)!=0)throw new IOException("Unsafe Dispatch path");}
        catch(FileNotFoundException){}catch(DirectoryNotFoundException){}
    }
    private static byte[] Read(string p,int maximum)
    {
        Safe(p);
        using var f=new FileStream(p,FileMode.Open,FileAccess.Read,FileShare.Read);
        if(f.Length<1||f.Length>maximum)throw new InvalidDataException("Dispatch file outside size bounds");
        byte[] bytes=new byte[checked((int)f.Length)];f.ReadExactly(bytes);
        if(f.ReadByte()!=-1)throw new InvalidDataException("Dispatch file changed");
        return bytes;
    }
    private static string Hash(params string[] fields)
    {
        using var h=IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        foreach(string field in fields){byte[] b=Utf8.GetBytes(field);h.AppendData(Encoding.ASCII.GetBytes(b.Length.ToString(System.Globalization.CultureInfo.InvariantCulture)+":"));h.AppendData(b);}
        return Convert.ToHexString(h.GetHashAndReset()).ToLowerInvariant();
    }
    private static string Identity(string project,string directive,int worker)=>Hash(Hash(project,directive),worker.ToString(System.Globalization.CultureInfo.InvariantCulture));
    private static bool ValidProject(string? v)=>DispatchDelivery.Project(v);
    private static bool ValidRegistration(DispatchRouter.Registration w)=>w!=null&&ValidProject(w.Project)&&w.Worker is >=1 and <=1000&&DispatchDelivery.Destination(w.Url)&&w.Profile=="normal";
    private static void Require(bool ok,string message){if(!ok)throw new InvalidDataException(message);}
    private static void Validate(State s)
    {
        Require(s.Schema==1&&s.Workers!=null&&s.Jobs!=null&&s.PausedProjects!=null,"Unsupported or invalid Dispatch schema");
        Require(s.Workers.Length<=10000&&s.Jobs.Length<=10000&&s.PausedProjects.Length<=10000,"Dispatch storage limit");
        var members=new HashSet<(string,int)>();var urls=new HashSet<string>(StringComparer.Ordinal);
        foreach(var w in s.Workers)Require(ValidRegistration(w)&&members.Add((w.Project,w.Worker))&&urls.Add(w.Url),"Invalid or duplicate registered worker");
        if(s.PromptMaker!=null)Require(DispatchDelivery.Destination(s.PromptMaker)&&!urls.Contains(s.PromptMaker),"Invalid Prompt Maker");
        Require(s.PausedProjects.All(ValidProject)&&s.PausedProjects.Distinct(StringComparer.Ordinal).Count()==s.PausedProjects.Length,"Invalid project pause state");
        var ids=new HashSet<string>();var content=new HashSet<(string,int,string)>();
        foreach(var j in s.Jobs){
            Require(j!=null&&ValidProject(j.Project)&&j.Worker is >=1 and <=1000&&DispatchDelivery.Destination(j.Url)&&j.Directive!=null&&DirectiveId.IsMatch(j.Directive)&&DispatchDelivery.Prompt(j.Text)&&j.Id==Identity(j.Project,j.Directive,j.Worker)&&ids.Add(j.Id)&&content.Add((j.Project,j.Worker,Hash(j.Text)))&&j.State is "queued" or "reviewing" or "unknown" or "confirmed" or "cancelled","Invalid or duplicate stored job");
        }
    }
    private void Commit(State next)
    {
        Validate(next);
        byte[] data=JsonSerializer.SerializeToUtf8Bytes(next,Json);
        Require(data.Length<=MaxFile,"Dispatch store size limit");
        Safe(directory);Safe(path);
        string temp=Path.Combine(directory,".queue-"+Guid.NewGuid().ToString("N"));
        try{
            using(var f=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None,65536,FileOptions.WriteThrough)){f.Write(data);f.Flush(true);}
            File.Move(temp,path,true);
            state=next;
        }finally{if(File.Exists(temp))File.Delete(temp);}
    }
    internal State Snapshot()=>state with {Workers=(DispatchRouter.Registration[])state.Workers.Clone(),Jobs=(Job[])state.Jobs.Clone(),PausedProjects=(string[])state.PausedProjects.Clone()};
    internal void Register(string project,int worker,string url)
    {
        var entry=new DispatchRouter.Registration(project,worker,url);
        Require(ValidRegistration(entry)&&url!=state.PromptMaker,"Invalid registration or Prompt Maker collision");
        Require(!state.Workers.Any(w=>w.Url==url&&(w.Project!=project||w.Worker!=worker)),"Conversation already registered");
        Require(!state.Jobs.Any(j=>j.Project==project&&j.Worker==worker&&j.State is "queued" or "reviewing" or "unknown"),"Resolve outstanding jobs before changing worker");
        Commit(state with {Workers=state.Workers.Where(w=>w.Project!=project||w.Worker!=worker).Append(entry).ToArray()});
    }
    internal void RegisterMaker(string url)
    {
        Require(DispatchDelivery.Destination(url)&&!state.Workers.Any(w=>w.Url==url),"Invalid or registered worker destination");
        Commit(state with {PromptMaker=url});
    }
    internal DispatchRouter.Plan Plan(byte[] source)=>DispatchRouter.Preview(source,state.Workers,false);
    internal void Enqueue(DispatchRouter.Plan approved)
    {
        Require(DispatchRouter.MatchesCurrent(approved,state.Workers,false),"Registry changed; preview again");
        if(approved.Pause){Control("pause",null);return;}
        var projects=approved.Rows.Select(x=>x.Project).Distinct().ToHashSet(StringComparer.Ordinal);
        Require(!state.Jobs.Any(j=>j.Directive==approved.Id&&projects.Contains(j.Project)),"Duplicate directive");
        var jobs=approved.Rows.Select(x=>new Job(Identity(x.Project,approved.Id,x.Worker),x.Project,x.Worker,x.Url,approved.Id,x.Text,"queued")).ToArray();
        Commit(state with {Jobs=state.Jobs.Concat(jobs).ToArray()});
    }
    internal bool Claim(DeliveryReview review)
    {
        var t=review.Target;
        var j=state.Jobs.SingleOrDefault(x=>x.Id==t.Id);
        if(j==null||j.State!="queued"||j.Project!=t.Project||j.Worker!=(int)t.Worker||j.Url!=t.Uri||j.Text!=review.Text||t.Profile!="normal"||state.Paused||state.Stopped||state.PausedProjects.Contains(j.Project)||!state.Workers.Any(w=>w.Project==j.Project&&w.Worker==j.Worker&&w.Url==j.Url&&w.Profile=="normal"))return false;
        SetJob(j,"reviewing");return true;
    }
    private void SetJob(Job j,string next)=>Commit(state with {Jobs=state.Jobs.Select(x=>x.Id==j.Id?x with {State=next}:x).ToArray()});
    internal void Transition(string id,string action)
    {
        var j=state.Jobs.SingleOrDefault(x=>x.Id==id)??throw new InvalidDataException("Unknown job");
        string next=action switch{
            "confirm" when j.State=="reviewing"=>"confirmed",
            "unknown" when j.State=="reviewing"=>"unknown",
            "cancel" when j.State is "queued" or "reviewing" or "unknown"=>"cancelled",
            _=>throw new InvalidDataException("Invalid queue transition")};
        SetJob(j,next);
    }
    internal void Control(string action,string? project)
    {
        switch(action){
            case "stop":Commit(state with {Stopped=true,Jobs=state.Jobs.Select(j=>j.State=="reviewing"?j with {State="unknown"}:j).ToArray()});break;
            case "reset-stop":Commit(state with {Stopped=false});break;
            case "pause":case "resume":
                bool pause=action=="pause";
                if(project==null)Commit(state with {Paused=pause});
                else{
                    Require(state.Workers.Any(w=>w.Project==project),"Unknown project");
                    var set=state.PausedProjects.ToHashSet(StringComparer.Ordinal);if(pause)set.Add(project);else set.Remove(project);
                    Commit(state with {PausedProjects=set.OrderBy(x=>x,StringComparer.Ordinal).ToArray()});
                }break;
            default:throw new InvalidDataException("Invalid queue control");
        }
    }
    internal void EnableInbox()
    {
        string key=Path.Combine(directory,"directive-inbox.key");Safe(key);
        if(File.Exists(key)){Require(Read(key,32).Length==32,"Invalid inbox key");return;}
        using var f=new FileStream(key,FileMode.CreateNew,FileAccess.Write,FileShare.None,4096,FileOptions.WriteThrough);
        f.Write(RandomNumberGenerator.GetBytes(32));f.Flush(true);
    }
    internal DispatchRouter.Plan InboxPlan()
    {
        byte[] key=Read(Path.Combine(directory,"directive-inbox.key"),32);
        try{
            Require(key.Length==32,"Invalid inbox key");
            byte[] bytes=Read(Path.Combine(directory,"directive-inbox.msg"),DispatchRouter.MaxEnvelopeBytes+100);
            byte[] prefix=Encoding.ASCII.GetBytes("AETHER-INBOX/1\n");
            int offset=prefix.Length+65;
            Require(bytes.Length>offset&&bytes.AsSpan(0,prefix.Length).SequenceEqual(prefix)&&bytes[offset-1]==10,"Invalid inbox envelope");
            byte[] signature=Convert.FromHexString(Encoding.ASCII.GetString(bytes,prefix.Length,64));
            Require(CryptographicOperations.FixedTimeEquals(signature,HMACSHA256.HashData(key,bytes.AsSpan(offset))),"Inbox authentication failed");
            return Plan(bytes[offset..]);
        }finally{CryptographicOperations.ZeroMemory(key);}
    }
    internal string DirectoryPath=>directory;
    public void Dispose()=>ownership.Dispose();
}
