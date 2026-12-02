#!/usr/bin/env node
// Read-only Linux job readiness, not release authorization or artifact validation.
// Inputs: trusted current GitHub run JSON and complete latest-attempt jobs JSON.
import {readFileSync} from "node:fs";
function auditLinuxRun(run, snapshot, expectedSha, expectedId) {
  const require = (condition, message) => { if (!condition) throw new Error(message); };
  const required = ["linux", "linux-live-and-benchmark", "media-regression / media (720p30)", "media-regression / media (1080p30)", "media-regression / media (1080p60)", "vector-migration", "dispatch-native-acceptance", "dispatch-packaged-acceptance", "linux-release-receipts"];
  const optional = ["windows", "publish-preview"];
  require(typeof expectedSha === "string" && /^[0-9a-f]{40}$/.test(expectedSha), "invalid expected source");
  require(Number.isSafeInteger(expectedId) && expectedId > 0, "invalid expected run");
  require(run && run.id === expectedId && run.head_sha === expectedSha, "run identity mismatch");
  require(run.repository?.full_name === "Reblebro/Aether" && run.head_repository?.full_name === "Reblebro/Aether", "unexpected repository");
  require(run.name === "Cross-platform candidate" && run.path === ".github/workflows/cross-platform.yml", "unexpected workflow");
  require(Number.isSafeInteger(run.run_attempt) && run.run_attempt > 0, "invalid attempt");
  require(run.status === "completed" && ["success","failure","cancelled"].includes(run.conclusion), "run not terminal");
  require(Array.isArray(snapshot?.jobs) && snapshot.total_count === snapshot.jobs.length, "incomplete jobs response");
  const seen = new Map(), ids = new Set();
  for (const job of snapshot.jobs) {
    require(job && Number.isSafeInteger(job.id) && job.id > 0 && !ids.has(job.id), "duplicate or invalid job ID");
    require(job.run_id === expectedId && job.run_attempt === run.run_attempt && job.head_sha === expectedSha, "mixed source/run/attempt");
    require(required.includes(job.name) || optional.includes(job.name), "unclassified job: " + job.name);
    require(!seen.has(job.name), "ambiguous job name: " + job.name);
    ids.add(job.id); seen.set(job.name,job);
  }
  const blockers = required.filter(name => !seen.has(name) || seen.get(name).status !== "completed" || seen.get(name).conclusion !== "success").map(name => ({name,conclusion:seen.get(name)?.conclusion ?? "missing"}));
  for (const name of optional) {
    const job=seen.get(name);
    if (job && job.status !== "completed") blockers.push({name,conclusion:"not completed"});
    if (name === "publish-preview" && job && job.conclusion !== "skipped") blockers.push({name,conclusion:"unexpected publication job"});
    if (name === "windows" && job && !["success","failure","skipped"].includes(job.conclusion)) blockers.push({name,conclusion:job.conclusion});
  }
  if(run.conclusion === "cancelled") blockers.push({name:"workflow",conclusion:"cancelled"});
  if(run.conclusion === "failure" && seen.get("windows")?.conclusion !== "failure") blockers.push({name:"workflow",conclusion:"unexplained failure"});
  if(run.conclusion === "success" && seen.get("windows")?.conclusion === "failure") blockers.push({name:"workflow",conclusion:"inconsistent aggregate success"});
  return {format:"aether-linux-run-review-v1", run_id:expectedId, source:expectedSha, attempt:run.run_attempt, required_linux:required.length, linux_green:required.filter(name=>seen.get(name)?.status==="completed" && seen.get(name)?.conclusion==="success").length, windows:seen.get("windows")?.conclusion??"missing", linux_job_gate:blockers.length===0, blockers, production_authorized:false, artifact_gate:"separate exact same-run artifact and receipt validation required"};
}
try {
  const [runPath,jobsPath,sha,id]=process.argv.slice(2);
  const result=auditLinuxRun(JSON.parse(readFileSync(runPath,"utf8")),JSON.parse(readFileSync(jobsPath,"utf8")),sha,Number(id));
  console.log(JSON.stringify(result,null,2));
  if (!result.linux_job_gate) process.exitCode=1;
} catch (error) { console.error(error.message); process.exitCode=1; }
