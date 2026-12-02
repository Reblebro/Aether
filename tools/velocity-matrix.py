#!/usr/bin/env python3
"""Five randomized blocks across old, parent, candidate overlay and Firefox.

A disposable local fixture overlay verifies a scoped policy intervention;
it is never the production executable and never contacts a provider account.
"""
import argparse
import hashlib
import importlib.util
import json
import pathlib
import subprocess
import sys
import tempfile

P=pathlib.Path
HERE=P(__file__).resolve().parent
BASE="40183965ea60f988ed5496cf220b3a3c64ccf085"
CANDIDATE="f922ace5609c3b63bdd23bb84a6fd3a178d0995d"
OLD_SHA="bb02efee28d29a95283f0aae0bf9eeb9db71763749d0c103a3d2ceb3f492dff8"
spec=importlib.util.spec_from_file_location("velocity_lab",HERE/"velocity-lab.py")
lab=importlib.util.module_from_spec(spec);spec.loader.exec_module(lab)


def sha(path):
    return hashlib.sha256(P(path).read_bytes()).hexdigest()


def git_head(root):
    return subprocess.check_output(["git","-C",str(root),"rev-parse","HEAD"],text=True).strip()


def overlay(candidate,tmp):
    original=(candidate/"browser.c").read_text()
    a=original.index("static int velocity_view_eligible(")
    b=original.index("static int wake(",a)
    function=original[a:b]
    anchor=" if(!t||t->session||t->popup||"
    if function.count(anchor)!=1 or function.count("t->url")!=2:
        raise ValueError("candidate overlay preimage mismatch")
    function=function.replace(anchor,' if(!t)return 0;\n const char *url=g_str_has_prefix(t->url,"http://127.0.0.1:")&&strstr(t->url,"/conversation?")?"https://chatgpt.com/c/velocity-fixture":t->url;\n if(t->session||t->popup||')
    function=function.replace("aether_chat_origin(t->url)","aether_chat_origin(url)").replace("supported,t->url,major()","supported,url,major()")
    source=tmp/"browser.c";source.write_text(original[:a]+function+original[b:])
    binary=tmp/"aether-test-overlay"
    flags=subprocess.check_output(["pkg-config","--cflags","--libs","gtk+-3.0","sqlite3"],text=True).split()
    subprocess.run(["cc","-O2","-g0","-std=c11","-Wall","-Wextra","-Werror","-I",str(candidate),str(source),str(candidate/"core.c"),str(candidate/"dispatch_store.c"),"-o",str(binary),*flags,"-ldl"],check=True)
    return binary,sha(source)


def effects_fixture(tmp):
    source=(HERE/"velocity-stream-fixture.html").read_text()
    if source.count("</style>")!=1:
        raise ValueError("fixture preimage mismatch")
    # History scrolls behind the transparent fixed composer and header.
    # Same markup/content in every arm, same supported CSS requested.
    css="""main{inset:0;padding:54px 0 58px}
header,footer{background:rgba(36,38,52,.72);backdrop-filter:blur(12px)}
article{box-shadow:0 2px 10px #0005}
"""
    output=tmp/"effects-fixture.html"
    output.write_text(source.replace("</style>",css+"</style>"))
    return output


def validate_arm(row,binaries):
    label=row["arm"]
    if row["status"]!="passed":
        return
    actual=row.get("window_process",{}).get("sha256")
    if label!="firefox" and actual!=sha(binaries[label]):
        row["status"]="failed";row["error"]="window process binary identity mismatch";return
    if label=="firefox":
        row["policy_verified"]="Firefox default requested; effective compositor not proved"
        return
    logs=row.get("engine_receipts",[])
    if label=="candidate-overlay":
        good=any("engine=2.52.6" in x and "selected=software" in x and
                 "effective=never" in x and "velocity_auto=1" in x for x in logs)
    else:
        good=any("engine=2.52.6" in x and "selected=default" in x and
                 "velocity_auto=1" not in x for x in logs)
    row["policy_verified"]=good
    if not good:
        row["status"]="failed";row["error"]="required measured WebKit policy receipt missing"


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--parent",type=P,required=True)
    p.add_argument("--candidate",type=P,required=True)
    p.add_argument("--old",type=P,required=True)
    p.add_argument("--firefox",type=P,required=True)
    p.add_argument("--size",type=int,choices=[30,1500,5000],required=True)
    p.add_argument("--output",type=P,required=True)
    a=p.parse_args()
    parent,candidate,old,firefox=[x.resolve() for x in (a.parent,a.candidate,a.old,a.firefox)]
    if git_head(parent)!=BASE or git_head(candidate)!=CANDIDATE or sha(old)!=OLD_SHA:
        raise ValueError("source or historical artifact identity mismatch")
    out=a.output.resolve()
    with tempfile.TemporaryDirectory(prefix="velocity-matrix-") as temp:
        tmp=P(temp)
        binary,source_sha=overlay(candidate,tmp)
        lab.FIXTURE=effects_fixture(tmp)
        binaries={"parent":parent/"aether","old":old,"candidate-overlay":binary,"firefox":firefox}
        original_trial=lab.trial
        def checked(*args,**kwargs):
            row=original_trial(*args,**kwargs)
            validate_arm(row,binaries)
            return row
        lab.trial=checked
        sys.argv=[str(HERE/"velocity-lab.py"),*[item for name,path in binaries.items() for item in ("--arm",f"{name}={path}")],"--sizes",str(a.size),"--repeats","5","--policy","default","--output",str(out)]
        code=lab.main()
        report=json.loads(out.read_text())
        report["matrix_provenance"]={"parent_commit":BASE,"candidate_commit":CANDIDATE,
            "candidate_production_sha256":sha(candidate/"aether"),"candidate_overlay_source_sha256":source_sha,
            "candidate_overlay_binary_sha256":sha(binary),"historical_release":"v0.3.13-preview.1",
            "historical_sha256":OLD_SHA,"overlay_scope":"disposable loopback conversation eligibility only",
            "effects":"same translucent fixed header/footer, blur and shadows in every arm",
            "limitations":"Xvfb root pixel samples, no hardware presentation or actual authenticated ChatGPT; candidate is a test-only overlay, not the packaged browser"}
        firefox_hashes={r.get("window_process",{}).get("sha256") for r in report["trials"] if r["arm"]=="firefox" and r["status"]=="passed"}
        report["firefox_binary_consistent"]=len(firefox_hashes)==1 and None not in firefox_hashes
        report["matrix_complete"]=code==0 and len(report["trials"])==20 and report["firefox_binary_consistent"] and all(v["valid_pairs"]==5 for v in report["pairs"][str(a.size)].values())
        out.write_text(json.dumps(report,indent=2,allow_nan=False)+"\n")
        print("VELOCITY_MATRIX_COMPLETE",report["matrix_complete"],flush=True)
        return 0 if report["matrix_complete"] else 1


if __name__=="__main__":raise SystemExit(main())
