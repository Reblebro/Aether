#!/usr/bin/env python3
"""Paired test of exact renderer repair on a disposable loopback-route overlay.
No provider traffic or changes to real accounts. Production executable remains
unmodified; its unrelated-site negative control is tested separately.
"""
import argparse,hashlib,importlib.util,json,pathlib,random,statistics,subprocess,tempfile
P=pathlib.Path
root=P(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location("velocity_repro",root/"tools/velocity-stream-repro.py")
repro=importlib.util.module_from_spec(spec);spec.loader.exec_module(repro)
def sha(p):return hashlib.sha256(P(p).read_bytes()).hexdigest()
def run(*args,**kw):subprocess.run(args,check=True,**kw)
def overlay(output):
    source=(root/"browser.c").read_text()
    a=source.index("static int velocity_view_eligible(")
    b=source.index("static int wake(",a)
    function=source[a:b]
    # Only the test-only synthetic localhost fixture is treated as an eligible
    # ChatGPT destination. No certificate exception, host remap or provider login.
    anchor=" if(!t||t->session||t->popup||"
    assert function.count(anchor)==1 and function.count("t->url")==2
    function=function.replace(anchor," if(!t)return 0;\n const char *url=g_str_has_prefix(t->url,\"http://127.0.0.1:\")&&strstr(t->url,\"/stream?\")?\"https://chatgpt.com/c/velocity-fixture\":t->url;\n if(t->session||t->popup||")
    function=function.replace("aether_chat_origin(t->url)","aether_chat_origin(url)").replace("supported,t->url,major()","supported,url,major()")
    source=source[:a]+function+source[b:]
    with tempfile.TemporaryDirectory(prefix="velocity-overlay-") as tmp:
        c=P(tmp)/"browser.c";c.write_text(source)
        flags=subprocess.check_output(["pkg-config","--cflags","--libs","gtk+-3.0","sqlite3"],text=True).split()
        run("cc","-O2","-g0","-std=c11","-Wall","-Wextra","-Werror","-I",str(root),str(c),str(root/"core.c"),str(root/"dispatch_store.c"),"-o",str(output),*flags,"-ldl")
    return hashlib.sha256(source.encode()).hexdigest()
def engine_ok(row,automatic=False,mode="default"):
    logs=row["engine_receipts"]
    return any("engine=2.52.6" in s and "selected="+mode in s and
               (("velocity_auto=1" in s) if automatic else ("velocity_auto=1" not in s))
               for s in logs if s.startswith("AETHER_RENDER ")) and (
               not automatic or "AETHER_VELOCITY gl_probe=software" in logs)
def cpu(row):
    return sum(row["attribution"]["cpu_seconds_by_role"].values())
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--baseline",required=True);p.add_argument("--production",required=True);p.add_argument("--report",required=True);args=p.parse_args()
    baseline=str(P(args.baseline).resolve());production=str(P(args.production).resolve())
    d=repro.display.Display();screen=d.screen().root
    with tempfile.TemporaryDirectory(prefix="velocity-policy-") as tmp:
        candidate=P(tmp)/"aether-fixture"
        report={"scope":"WebKitGTK 2.52.6 hosted X11 software GL, synthetic fixture only; 5 randomized paired 1500-message repetitions. Not actual owner hardware, physical FPS or authenticated ChatGPT.","baseline_sha256":sha(baseline),"production_sha256":sha(production),"overlay_source_sha256":overlay(candidate),"overlay_binary_sha256":sha(candidate),"trials":[]}
        def trial(label,binary,count,mode,automatic=False,pair=None):
            row=repro.run(str(binary),count,mode,"grow",True,120,screen)
            row.update({"condition":label,"pair":pair})
            row["policy_verified"]=engine_ok(row,automatic,"software" if automatic else "default")
            report["trials"].append(row)
            P(args.report).write_text(json.dumps(report,indent=2)+"\n")
            print(json.dumps({"condition":label,"pair":pair,"count":count,"valid":row["valid"],"policy_verified":row["policy_verified"],"cpu":cpu(row) if "attribution" in row else None,"input":row.get("input_to_visible_marker_ms"),"visible":row.get("visible_frame_change_intervals_ms"),"engine_receipts":row["engine_receipts"],"error":row.get("error")}),flush=True)
            return row
        # Exact production executable must not select auto for unrelated loopback.
        negative=trial("production-unrelated",production,30,"default")
        media=trial("explicit-media-override",candidate,30,"media")
        ratios=[];latencies=[];visible_ratios=[]
        rng=random.Random(2026)
        for i in range(5):
            order=["baseline","candidate"];rng.shuffle(order);rows={}
            for label in order:
                rows[label]=trial(label,baseline if label=="baseline" else candidate,1500,"default",label=="candidate",i)
            b,c=rows["baseline"],rows["candidate"]
            if all(r["valid"] and r["policy_verified"] for r in rows.values()):
                ratios.append(cpu(c)/max(cpu(b),.001))
                latencies.append(c["input_to_visible_marker_ms"]["p95"])
                visible_ratios.append(c["visible_frame_change_intervals_ms"]["p95"]/b["visible_frame_change_intervals_ms"]["p95"])
        large=trial("large-history-auto",candidate,5000,"default",True)
        report["summary"]={"valid_pairs":len(ratios),"median_cpu_reduction_percent":round(100*(1-statistics.median(ratios)),2) if ratios else None,"candidate_worst_input_p95_ms":max(latencies,default=None),"median_visible_p95_ratio":statistics.median(visible_ratios) if visible_ratios else None}
        report["accepted"]=bool(all(r["valid"] and r["policy_verified"] for r in report["trials"]) and len(ratios)==5 and statistics.median(ratios)<=.65 and max(latencies)<100 and statistics.median(visible_ratios)<1)
        P(args.report).write_text(json.dumps(report,indent=2)+"\n");print(json.dumps({"summary":report["summary"],"accepted":report["accepted"]}),flush=True)
        if not report["accepted"]:raise SystemExit("narrow policy did not meet exact evidence gate; do not integrate")
    d.close()
if __name__=="__main__":main()
