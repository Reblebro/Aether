#!/usr/bin/env python3
"""Repeat matched native-shell workloads against a pinned earlier executable."""
import json, os, pathlib, statistics, sys, tempfile
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
from benchmark import measure
baseline,current=map(lambda x:str(pathlib.Path(x).resolve()),sys.argv[1:3])
results={}
for count in (0,499):
    runs={"before":[],"after":[]}
    for repeat in range(3):
        for name,binary in ([("before",baseline),("after",current)] if repeat%2==0 else [("after",current),("before",baseline)]):
            with tempfile.TemporaryDirectory(prefix="aether-shell-") as t:
                env=os.environ.copy();env.update({f"XDG_{k}_HOME":t+"/"+k.lower() for k in ("DATA","CACHE","STATE","CONFIG")})
                # Private mode suppresses theme network checks in both versions.
                cmd=[binary,"--private"]+(["--dormant",str(count)] if count else [])
                result=measure(cmd,3,2,env);runs[name].append(result)
    summary={}
    for name,items in runs.items():
        summary[name]={}
        for metric in ("mean_pss_mib","mean_cpu_percent_one_core"):
            values=[x[metric] for x in items if x[metric] is not None]
            summary[name][metric]={"median":statistics.median(values),"min":min(values),"max":max(values)} if values else None
    results[str(count+1)]={"runs":runs,"summary":summary}
print(json.dumps({"workload":"native private blank shell; 1 or 500 tabs, 499 dormant when applicable; no live renderer","baseline":baseline,"current":current,"repeats":3,"warmup_seconds":2,"sample_seconds":3,"results":results,"limits":"Hosted Linux Xvfb, PSS of process session, CPU percent of one core; not physical power, active websites or startup latency."},indent=2))
