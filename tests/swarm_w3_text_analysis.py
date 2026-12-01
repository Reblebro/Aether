#!/usr/bin/env python3
"""Audit paired Aether text benchmark receipts; never change browser behavior."""
import argparse
import hashlib
import json
import math
import statistics
import zipfile
from pathlib import Path


def number(value):
    return type(value) in (int, float) and math.isfinite(value) and value >= 0


def metric(pairs, get):
    values = [(get(a), get(b)) for a, b in pairs]
    valid = [(a, b) for a, b in values if number(a) and number(b) and a > 0]
    if not valid:
        return {"valid_pairs": 0, "median_paired_reduction_pct": None}
    old, new = zip(*valid)
    return {"valid_pairs": len(valid), "baseline_median": statistics.median(old),
            "candidate_median": statistics.median(new),
            "median_paired_reduction_pct": statistics.median(100*(1-b/a) for a,b in valid),
            "pairs_improved": sum(b < a for a,b in valid),
            "baseline_range": [min(old),max(old)], "candidate_range": [min(new),max(new)]}


def weighted_cpu(t):
    a=t.get("scroll_cpu_percent_one_core_covered_cpu_seconds")
    b=t.get("scroll_cpu_percent_one_core_covered_wall_seconds")
    if t.get("scroll_cpu_percent_one_core") is None or not number(a) or not number(b) or b <= 0:
        return None
    return 100*a/b


def analyze(report, baseline, candidate):
    config=report["configuration"]
    if report.get("schema") != 1 or config.get("profile_only") is not False:
        raise ValueError("not a comparative speed report")
    if config.get("accounting") != "delegated user cgroup-v2":
        raise ValueError("require cgroup accounting including churn")
    identities=report["provenance"]["binary_sha256"]
    for label in (baseline,candidate):
        if len(identities.get(label,"")) != 64 or any(c not in "0123456789abcdef" for c in identities[label]):
            raise ValueError("missing binary identity")
    rows={}
    for t in report["trials"]:
        key=(t["messages"],t["trial"],t["browser"])
        if key in rows:
            raise ValueError("duplicate trial identity")
        rows[key]=t
    out={"binary_sha256": {k:identities[k] for k in (baseline,candidate)},
         "fixture_sha256":report["provenance"]["fixture_sha256"],"sizes":{},
         "limitations":"Programmatic scrolling, not trusted input latency. Process-role data cannot establish a source-level hotspot. No physical GPU or power evidence."}
    for count in config["messages"]:
        pairs=[]; exclusions=[]
        for i in range(1,config["repeats"]+1):
            a,b=(rows.get((count,i,k)) for k in (baseline,candidate))
            reason=None
            if not a or not b: reason="missing arm"
            elif any(isinstance(t.get("profile"),dict) for t in (a,b)): reason="profiling attempt in speed trial"
            elif any(t.get("status")!="passed" or not t.get("process_cleanup_ok") or not t.get("profile_cleanup_ok") for t in (a,b)): reason="failed trial or cleanup"
            elif any(t.get("accounting")!="delegated user cgroup-v2" for t in (a,b)): reason="accounting mismatch"
            elif any(t.get("ready",{}).get("visibility")!="visible" or not t.get("done",{}).get("ok") for t in (a,b)): reason="fixture failure"
            elif any(a["ready"].get(k)!=b["ready"].get(k) or a["ready"].get(k) is None for k in ("count","viewport","client","window","dpr","screen","images","scroll_height","dom_nodes")): reason="fixture geometry/content mismatch"
            elif any(a["done"].get(k)!=b["done"].get(k) or a["done"].get(k) is None for k in ("appended","final_nodes","final_scroll")): reason="final content mismatch"
            elif a.get("launch_flags")!=b.get("launch_flags") or a.get("profile")!="fresh isolated normal profile" or b.get("profile")!="fresh isolated normal profile": reason="launch/profile mismatch"
            if reason: exclusions.append({"trial":i,"reason":reason})
            else: pairs.append((a,b))
        metrics={k:metric(pairs,f) for k,f in {
            "scroll_cpu_weighted_pct":weighted_cpu,
            "scroll_cpu_reported_pct":lambda t:t.get("scroll_cpu_percent_one_core"),
            "scroll_pss_mib":lambda t:t.get("scroll_pss_mib"),
            "startup_ms":lambda t:t.get("first_interactive_page_ms"),
            "frame_p95_ms":lambda t:t.get("frame_ms",{}).get("p95"),
            "frame_p99_ms":lambda t:t.get("frame_ms",{}).get("p99")}.items()}
        out["sizes"][str(count)]={"valid_pairs":len(pairs),"exclusions":exclusions,"metrics":metrics,
            "target_35pct_met":len(pairs)>=5 and metrics["scroll_cpu_weighted_pct"]["valid_pairs"]>=5 and metrics["scroll_cpu_weighted_pct"]["median_paired_reduction_pct"]>=35,
            "trusted_input_p99":"not measured"}
    return out


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive",type=Path); p.add_argument("--sha256",required=True)
    p.add_argument("--baseline",default="Aether baseline");p.add_argument("--candidate",default="Aether")
    a=p.parse_args()
    if hashlib.sha256(a.archive.read_bytes()).hexdigest()!=a.sha256:
        p.error("archive digest mismatch")
    with zipfile.ZipFile(a.archive) as z:
        report=json.loads(z.read("competitive-results.json"))
    print(json.dumps(analyze(report,a.baseline,a.candidate),indent=2,allow_nan=False))


if __name__=="__main__":
    main()
