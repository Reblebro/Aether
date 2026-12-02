using System.Text;
using static DispatchRouter;

int checks=0;
void Check(bool ok,string label) { if(!ok) throw new Exception(label); checks++; }
void Reject(Action run,string label)
{
    try { run(); }
    catch(FormatException) { checks++; return; }
    throw new Exception("Accepted invalid case: "+label);
}
byte[] Doc(string command,string id="test-001",string extra="",string body="Exact ☃\n\nbody\r\n")
    => Encoding.UTF8.GetBytes($"AETHER-DIRECTIVE/1\nCommand: {command}\nID: {id}\n{extra}\n{body}");
var names=new[]{"Naroth","Aether","Parallax","Custom"};
var workers=names.SelectMany((p,i)=>Enumerable.Range(1,12).Select(w=>
    new Registration(p,w,$"https://chatgpt.com/c/fixture-{i}-{w}"))).ToArray();
foreach(int n in new[]{4,16,24,48})
{
    var registry=workers.Where(w=>w.Worker<=n/4).ToArray();
    var plan=Preview(Doc("Run all swarms"),registry,false);
    Check(plan.Rows.Count==n,"scale");
    Check(plan.Rows.Select(r=>r.Url).Distinct().Count()==n,"unique destinations");
    Check(plan.Rows.All(r=>r.Text==$"Project: {r.Project}\nWorker {r.Worker}\nDirective: test-001\n\nExact ☃\n\nbody\r\n"),"exact body");
    Check(MatchesCurrent(plan,registry.Reverse(),false),"order independent");
}
foreach(var pair in new[]{("Run Naroth Swarm","Naroth"),("Run Aether Swarm","Aether"),("Run Parallax IPA Swarm","Parallax")})
{
    var p=Preview(Doc(pair.Item1),workers,false);
    Check(p.Rows.Count==12&&p.Rows.All(r=>r.Project==pair.Item2),"fixed project");
}
var selected=Doc("Continue selected workers",extra:"Project: Custom\nWorkers: 4,2\n");
var subset=Preview(selected,workers,false);
Check(subset.Rows.Select(r=>r.Worker).SequenceEqual(new[]{2,4}),"exact selection");
Check(!MatchesCurrent(subset,workers.Where(r=>r.Project!="Custom"||r.Worker!=2),false),"missing selected worker");
var changed=workers.Select(r=>r.Project=="Custom"&&r.Worker==2?r with{Url="https://chatgpt.com/c/replaced"}:r).ToArray();
Check(!MatchesCurrent(subset,changed,false),"changed destination");
Check(!MatchesCurrent(subset,workers,true),"private revalidation");
selected[0]=0;
Check(MatchesCurrent(subset,workers,false),"source defensive copy");
var exposed=subset.Source();exposed[0]=0;
Check(MatchesCurrent(subset,workers,false),"source accessor copy");
var pause=Preview(Doc("Pause all swarms",body:""),workers,false);
Check(pause.Pause&&pause.Rows.Count==0,"pause has no messages");
Check(MatchesCurrent(pause,workers,false),"pause revalidation");
Reject(()=>Preview(Doc("Pause all swarms"),workers,false),"pause payload");
Reject(()=>Preview(Doc("Run all swarms"),workers,true),"private");
Reject(()=>Preview(Doc("Run shell"),workers,false),"arbitrary command");
Reject(()=>Preview(Doc("Run all swarms",extra:"URL: https://evil.test\n"),workers,false),"imported URL");
Reject(()=>Preview(Doc("Run all swarms",extra:"ID: another\n"),workers,false),"duplicate field");
Reject(()=>Preview(Doc("Run Aether Swarm",extra:"Project: Aether\n"),workers,false),"fixed command override");
Reject(()=>Preview(Doc("Run Aether Swarm",id:"../bad"),workers,false),"invalid id");
Reject(()=>Preview(Doc("Run Aether Swarm",body:" \t\r\n"),workers,false),"blank");
Reject(()=>Preview(Doc("Run Aether Swarm",body:"x\u0001"),workers,false),"control");
Reject(()=>Preview(Doc("Run Aether Swarm",body:"x\0"),workers,false),"NUL");
Reject(()=>Preview(Doc("Run Aether Swarm",body:new string('x',240001)),workers,false),"size");
Reject(()=>Preview(new byte[]{0xff,0xfe},workers,false),"bad UTF8");
foreach(string list in new[]{"1,1","0","1001","1,","1, 2","+1","1e1","99"})
    Reject(()=>Preview(Doc("Continue selected workers",extra:$"Project: Aether\nWorkers: {list}\n"),workers,false),"bad worker list "+list);
foreach(string url in new[]{"https://chatgpt.com.evil.test/c/a","https://chatgpt.com/c/a?x=1","https://chatgpt.com/c/a#x","https://user@chatgpt.com/c/a","http://chatgpt.com/c/a","https://chatgpt.com/c/a%2Fb","https://chatgpt.com:443/c/a","https://chatgpt.com/c/a/","https://chatgpt.com/c/a\n"})
    Check(!ValidDestination(url),"destination policy "+url);
Check(ValidDestination("https://chatgpt.com/g/g-fixture/c/conversation-1"),"project route");
Reject(()=>Preview(Doc("Run all swarms"),workers.Append(workers[0]),false),"duplicate identity");
Reject(()=>Preview(Doc("Run all swarms"),workers.Append(new Registration("Other",1,workers[0].Url)),false),"duplicate URL");
Reject(()=>Preview(Doc("Run all swarms"),workers.Select(r=>r with{Profile="private"}),false),"private registry");
Reject(()=>Preview(Doc("Run all swarms",body:new string('x',240000)),Enumerable.Range(1,100).Select(w=>new Registration("Aether",w,$"https://chatgpt.com/c/large-{w}")),false),"total batch limit");
Console.WriteLine($"PASS Windows structured router {checks} assertions, 4/16/24/48 worker previews; no queue or browser actions");
