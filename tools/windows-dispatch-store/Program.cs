using System.Text;
using Aether.Dispatch;
static void Assert(bool v,string m){if(!v)throw new Exception(m);}
static void Reject(Action a,string m){try{a();}catch(Exception e) when(e is IOException or InvalidDataException or InvalidOperationException or FormatException or System.Text.Json.JsonException){return;}throw new Exception("Accepted "+m);}
string root=Path.Combine(Path.GetTempPath(),"aether-dispatch-"+Guid.NewGuid().ToString("N"));
Directory.CreateDirectory(root);
try{
 Reject(()=>{using var x=new DispatchStore(root,true);},"private");
 Assert(!Directory.Exists(Path.Combine(root,"dispatch")),"private wrote store");
 string? claimed=null;
 using(var store=new DispatchStore(root,false)){
  Reject(()=>{using var rival=new DispatchStore(root,false);},"concurrent store");
  store.RegisterMaker("https://chatgpt.com/c/maker");
  int total=0;
  for(int n=1;n<=48;n++){
   string project=n<=4?"Aether":"Project"+((n-1)/4);
   store.Register(project,(n-1)%4+1,"https://chatgpt.com/c/w"+n);
   if(n is not (4 or 16 or 24 or 48))continue;
   var plan=store.Plan(Encoding.UTF8.GetBytes("AETHER-DIRECTIVE/1\nCommand: Run all swarms\nID: batch-"+n+"\n\nExact body ☃\n"));
   Assert(plan.Rows.Count==n&&store.Snapshot().Jobs.Length==total,"preview side effect");
   store.Enqueue(plan);total+=n;
   Assert(store.Snapshot().Jobs.Length==total,"atomic queue");
   Reject(()=>store.Enqueue(plan),"duplicate");
  }
  Assert(total==92,"scale");
  var job=store.Snapshot().Jobs[0];var tab=Guid.NewGuid();
  var target=new DeliveryTarget(job.Project,(uint)job.Worker,job.Url,"normal",job.Id);
  var view=new DeliveryView(job.Url,"normal",tab,1,false,true,false,false,PageReadiness.Ready,true,false,1);
  Assert(DispatchDelivery.Prepare(target,view,job.Text,out var review)==DeliveryResult.Ok,"prepare");
  store.Control("pause",null);Assert(!store.Claim(review!),"paused claim");store.Control("resume",null);
  Assert(store.Claim(review!),"claim");Assert(!store.Claim(review!),"duplicate claim");claimed=job.Id;
  Reject(()=>store.Register(job.Project,job.Worker,"https://chatgpt.com/c/changed"),"outstanding rebind");
  store.EnableInbox();
  byte[] body=Encoding.UTF8.GetBytes("AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: inbox\n\nFixture");
  byte[] key=File.ReadAllBytes(Path.Combine(store.DirectoryPath,"directive-inbox.key"));
  string signature=Convert.ToHexString(System.Security.Cryptography.HMACSHA256.HashData(key,body));
  File.WriteAllBytes(Path.Combine(store.DirectoryPath,"directive-inbox.msg"),Encoding.ASCII.GetBytes("AETHER-INBOX/1\n"+signature+"\n").Concat(body).ToArray());
  Assert(store.InboxPlan().Rows.Count==4&&store.Snapshot().Jobs.Length==92,"inbox side effect");
 }
 using(var store=new DispatchStore(root,false)){
  Assert(store.Snapshot().Jobs.Length==92&&store.Snapshot().Jobs.Single(j=>j.Id==claimed).State=="unknown","restart recovery");
  Assert(store.Snapshot().PromptMaker=="https://chatgpt.com/c/maker","maker persistence");
  store.Transition(claimed!,"cancel");store.Control("stop",null);
 }
 using(var store=new DispatchStore(root,false))Assert(store.Snapshot().Stopped&&store.Snapshot().Jobs.Single(j=>j.Id==claimed).State=="cancelled","stop persistence");
 string path=Path.Combine(root,"dispatch","queue.json");File.WriteAllText(path,"{broken");
 Reject(()=>{using var store=new DispatchStore(root,false);},"malformed queue");
 Assert(File.ReadAllText(path)=="{broken","corrupt queue overwritten");
 Console.WriteLine("PASS Windows Dispatch persistent store: 4/16/24/48, 92 jobs, preview, duplicate, claim, restart, inbox and private isolation");
}finally{Directory.Delete(root,true);}
