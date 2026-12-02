#!/usr/bin/env node
// Read-only exact CI artifact inventory. Do not use without the job gate.
import {readFileSync} from "node:fs";
function artifactPlan(run, snapshot, expectedSha, expectedRun, requireMain=true) {
 const insist=(ok,msg)=>{if(!ok)throw Error(msg)};
 const names=["linux-candidate","dispatch-packaged-receipt","vector-migration-receipt"];
 insist(run.id===expectedRun&&run.head_sha===expectedSha,"unexpected source or run");
 insist(run.repository?.full_name==="Reblebro/Aether"&&run.head_repository?.full_name==="Reblebro/Aether","wrong repository");
 insist(run.run_attempt===1,"ambiguous artifact attempt; use a fresh exact-source run");
 insist(!requireMain||run.head_branch==="main","release source must be main");
 insist(run.status==="completed"&&["success","failure"].includes(run.conclusion),"run is not completed or cancelled");
 insist(Array.isArray(snapshot.artifacts)&&snapshot.total_count===snapshot.artifacts.length,"incomplete artifact inventory");
 const picked=[];
 for(const name of names){
   const matches=snapshot.artifacts.filter(a=>a.name===name);
   insist(matches.length===1,"missing or ambiguous artifact "+name);
   const a=matches[0],w=a.workflow_run;
   insist(Number.isSafeInteger(a.id)&&a.id>0&&a.expired===false&&Number.isSafeInteger(a.size_in_bytes)&&a.size_in_bytes>0&&a.size_in_bytes<=64*1024*1024,"bad artifact metadata "+name);
   insist(typeof a.digest==="string"&&/^sha256:[a-f0-9]{64}$/.test(a.digest),"invalid digest "+name);
   insist(w?.id===expectedRun&&w.head_sha===expectedSha&&w.head_branch===run.head_branch&&w.repository_id===run.repository.id&&w.head_repository_id===run.head_repository.id,"mixed artifact source "+name);
   picked.push({name,id:a.id,sha256:a.digest.slice(7),size:a.size_in_bytes});
 }
 insist(new Set(picked.map(a=>a.id)).size===picked.length,"duplicate artifact ids");
 return picked;
}
try {
 const [r,a,sha,id]=process.argv.slice(2);
 console.log(JSON.stringify(artifactPlan(JSON.parse(readFileSync(r,"utf8")),JSON.parse(readFileSync(a,"utf8")),sha,Number(id)),null,2));
} catch(e){console.error(e.message);process.exitCode=1;}
