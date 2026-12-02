"""Linux stable publication gate. No release mutation occurs here.
The approval commit changes only the release request; the published target
is the preceding tested source, and artifacts are taken from that exact run.
Windows CI may fail or be absent, but every Linux gate must be green.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re

REQUIRED = {
    "linux", "linux-live-and-benchmark", "vector-migration",
    "dispatch-native-acceptance", "dispatch-packaged-acceptance",
    "linux-release-receipts", "media-regression / media (720p30)",
    "media-regression / media (1080p30)", "media-regression / media (1080p60)",
    "velocity-streaming-acceptance", "velocity-geometry-acceptance",
    "velocity-five-tab-acceptance", "velocity-legacy13",
}
ARTIFACTS = {
    "linux-candidate", "dispatch-packaged-receipt", "vector-migration-receipt",
    "velocity-legacy13-receipt",
}
BRANCH = "swarm/aether-dispatch/integration"
REPO = "Reblebro/Aether"
def require(ok, msg):
    if not ok:
        raise ValueError(msg)
def read(path):
    with Path(path).open("rb") as f:
        raw=f.read(8*1024*1024+1)
    require(len(raw)<=8*1024*1024,"oversized gate input")
    def pairs(items):
        out={}
        for k,v in items:
            require(k not in out,"duplicate JSON key")
            out[k]=v
        return out
    return json.loads(raw,object_pairs_hook=pairs)
def request(obj):
    require(type(obj) is dict and set(obj)=={"schema","source_sha","run_id","linux_sha256","version"},"invalid release request")
    require(type(obj["schema"]) is int and obj["schema"]==1,"wrong schema")
    require(type(obj["run_id"]) is int and obj["run_id"]>0,"invalid run ID")
    for field,length in (("source_sha",40),("linux_sha256",64)):
        require(type(obj[field]) is str and re.fullmatch("[a-f0-9]{%d}"%length,obj[field]),"invalid "+field)
    version(obj["version"])
    return obj
def version(v):
    require(type(v) is str and re.fullmatch(r"(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})",v),"invalid stable version")
    return tuple(map(int,v.split(".")))
def latest_version(tag):
    require(type(tag) is str and re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+(?:-preview\.[1-9][0-9]*)?",tag),"unrecognized Latest tag")
    return version(tag[1:].split("-")[0])
def validate_run(req, run, jobs, artifacts):
    request(req)
    require(run.get("id")==req["run_id"] and run.get("head_sha")==req["source_sha"] and
            run.get("head_branch")==BRANCH and run.get("status")=="completed" and
            run.get("repository",{}).get("full_name")==REPO and
            str(run.get("path","")).split("@")[0]==".github/workflows/cross-platform.yml",
            "not the exact completed cumulative source run")
    for name in REQUIRED:
        rows=[x for x in jobs if x.get("name")==name]
        require(len(rows)==1 and rows[0].get("status")=="completed" and
                rows[0].get("conclusion")=="success" and
                rows[0].get("head_sha",req["source_sha"])==req["source_sha"],"required Linux gate not green: "+name)
    for name in ARTIFACTS:
        rows=[x for x in artifacts if x.get("name")==name]
        require(len(rows)==1 and rows[0].get("expired") is False and
                type(rows[0].get("digest")) is str and re.fullmatch(r"sha256:[a-f0-9]{64}",rows[0]["digest"]),"missing exact artifact: "+name)
def validate_legacy13(req, receipt):
    require(receipt.get("schema")==1 and receipt.get("candidate_source")==req["source_sha"] and
            receipt.get("candidate_sha256")==req["linux_sha256"] and receipt.get("production_authorized") is False and
            receipt.get("old_sha256")=="bb02efee28d29a95283f0aae0bf9eeb9db71763749d0c103a3d2ceb3f492dff8","owner-version migration tested different bytes")
    trials=receipt.get("trials")
    require(type(trials) is list and len(trials)==2 and {x.get("channel") for x in trials}=={"stable","preview"},"both historical channels required")
    for x in trials:
        require(x.get("status")=="passed" and x.get("candidate_sha256")==req["linux_sha256"] and
            all(x.get(k) is True for k in ("inconsistent_latest_refused","corrupt_download_refused","rollback_copy_verified","dormant_tab_not_loaded","profile_cookie_localstorage","ordered_addresses","launcher_preserved","embedded_helpers_verified")),"owner-version historical gate failed")
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--request",required=True)
    p.add_argument("--run");p.add_argument("--jobs");p.add_argument("--artifacts")
    p.add_argument("--binary");p.add_argument("--legacy13")
    p.add_argument("--latest")
    a=p.parse_args()
    req=request(read(a.request))
    if any((a.run,a.jobs,a.artifacts)):
        require(all((a.run,a.jobs,a.artifacts)),"missing CI inputs")
        jobs=[j for page in read(a.jobs) for j in page["jobs"]]
        artifacts=[j for page in read(a.artifacts) for j in page["artifacts"]]
        validate_run(req,read(a.run),jobs,artifacts)
    if a.binary:
        with Path(a.binary).open("rb") as f:
            require(hashlib.file_digest(f,"sha256").hexdigest()==req["linux_sha256"],"exact binary hash mismatch")
    if a.legacy13:validate_legacy13(req,read(a.legacy13))
    if a.latest:require(version(req["version"])>latest_version(a.latest),"not newer than public Latest")
    print(json.dumps(req,sort_keys=True))
if __name__=="__main__":main()
