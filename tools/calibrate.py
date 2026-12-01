#!/usr/bin/env python3
"""Explicit local calibration; no browsing profile or remote evidence is consumed.
A selection is a local preference, never a claim about actual hardware decode."""
import argparse,hashlib,json,os,pathlib,platform,re,stat,subprocess,sys,tempfile,time
P=pathlib.Path
HERE=P(__file__).resolve().parent
def digest(path):
    h=hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda:f.read(65536),b""):h.update(chunk)
    return h.hexdigest()
def command(args):
    try:return subprocess.check_output(args,text=True,stderr=subprocess.DEVNULL,timeout=5).strip()
    except (OSError,subprocess.SubprocessError):return ""
def identity(binary):
    # GLX probe describes the host context, not WebKit's actual compositor or decoder.
    graphics=command(["glxinfo","-B"])
    renderer=next((x.split(":",1)[1].strip() for x in graphics.splitlines() if x.startswith("OpenGL renderer string:")),"")
    gl=next((x.split(":",1)[1].strip() for x in graphics.splitlines() if x.startswith("OpenGL version string:")),"")
    webkit=command(["dpkg-query","-W","-f=${Version}","libwebkit2gtk-4.1-0"])
    if not renderer or not gl or not webkit or not os.getenv("DISPLAY"):return None
    material=json.dumps([digest(binary),digest(HERE/"competitive.py"),digest(HERE/"conversation-fixture.html"),platform.release(),platform.machine(),renderer,gl,webkit,os.getenv("XDG_SESSION_TYPE",""),os.getenv("DISPLAY"),os.getenv("WAYLAND_DISPLAY",""),command(["xrandr","--current"]),os.getenv("LIBGL_ALWAYS_SOFTWARE",""),os.getenv("GDK_BACKEND","")],sort_keys=True)
    return hashlib.sha256(material.encode()).hexdigest()
def decision(report):
    """Predeclared thresholds; five complete paired trials per workload and policy."""
    try:
        for count in ("30","1500"):
            group=report["summaries"][count]
            a,b=group["Aether"],group["Aether baseline"]
            if a["passed"]!=5 or b["passed"]!=5 or a["failed"] or b["failed"]:return False
            rows=[r for r in report["trials"] if str(r["messages"])==count]
            if len(rows)!=10 or any(r["status"]!="passed" or r["ready"]["client"]!=[798,418] or r["ready"]["dpr"]!=1 for r in rows):return False
            if len({(r["ready"]["scroll_height"],r["ready"]["dom_nodes"],r["ready"]["images"]) for r in rows})!=1:return False
            am,bm=a["metrics"],b["metrics"]
            for metric in ("scroll_cpu_percent_one_core","scroll_pss_mib","frame_ms_p95","frame_ms_p99"):
                x,y=am[metric],bm[metric]
                if x["valid_trials"]!=5 or y["valid_trials"]!=5:return False
                x,y=x["stats"],y["stats"]
                if any(not isinstance(v,(int,float)) or not 0<=v<1e9 for v in (x["median"],x["min"],x["max"],y["median"],y["min"],y["max"])):return False
                if metric=="scroll_cpu_percent_one_core":
                    if y["median"]<=0 or x["median"]>y["median"]*(.75 if count=="1500" else 1.0) or x["max"]>y["min"]:return False
                elif x["median"]>y["median"]:return False
        return True
    except (KeyError,TypeError,ValueError):return False
def safe_receipt(path):
    try:
        fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
        with os.fdopen(fd,"rb") as f:
            s=os.fstat(f.fileno())
            if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&0o077 or s.st_size>8192:return None
            return json.loads(f.read(8193))
    except (OSError,ValueError):return None
def accepted(receipt,fingerprint,now=None):
    now=time.time() if now is None else now
    try:return bool(fingerprint and receipt["schema"]==1 and receipt["identity"]==fingerprint and receipt["accepted"] is True and 0<=now-receipt["created"]<=7*86400)
    except (TypeError,KeyError,ValueError):return False
def write_receipt(path,row):
    path.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
    s=path.parent.lstat()
    if not stat.S_ISDIR(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&0o077:raise ValueError("unsafe receipt directory")
    fd,tmp=tempfile.mkstemp(prefix=".calibration-",dir=path.parent)
    try:
        with os.fdopen(fd,"w") as f:json.dump(row,f);f.flush();os.fsync(f.fileno())
        os.replace(tmp,path)
        d=os.open(path.parent,os.O_DIRECTORY);os.fsync(d);os.close(d)
    finally:P(tmp).unlink(missing_ok=True)
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--binary",required=True);ap.add_argument("--receipt",required=True);ap.add_argument("--report",default="calibration-results.json");ap.add_argument("operation",choices=["calibrate","status","launch"]);ap.add_argument("args",nargs=argparse.REMAINDER);args=ap.parse_args()
    binary=P(args.binary).resolve();receipt=P(args.receipt)
    if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:ap.error("ordinary user and enabled sandbox required")
    fp=identity(binary)
    if args.operation=="calibrate":
        if not fp:ap.error("local graphics evidence unavailable; default remains selected")
        # Do not retain an older positive calibration if the new measurement fails.
        write_receipt(receipt,{"schema":1,"identity":fp,"accepted":False,"created":time.time()})
        out=P(args.report)
        with tempfile.TemporaryDirectory(prefix="aether-calibration-") as d:
            raw=P(d)/"report.json"
            rc=subprocess.run([sys.executable,str(HERE/"competitive.py"),"--aether",str(binary),"--baseline",str(binary),"--aether-only","--aether-software","--repeats","5","--sizes","30","1500","--output",str(raw)],timeout=600).returncode
            if not raw.exists():raise RuntimeError("calibration did not produce evidence")
            report=json.loads(raw.read_text());ok=rc==0 and identity(binary)==fp and decision(report)
            # Evidence is local; remove display details and UA/URLs from persisted calibration report.
            clean={"schema":1,"accepted":ok,"identity":fp,"summaries":report.get("summaries",{}),"validity":[{"browser":r["browser"],"messages":r["messages"],"trial":r["trial"],"status":r["status"],"geometry":{k:r.get("ready",{}).get(k) for k in ("client","dpr","scroll_height","dom_nodes","images")}} for r in report["trials"]]}
            out.write_text(json.dumps(clean,indent=2)+"\n")
            write_receipt(receipt,{"schema":1,"identity":fp,"accepted":ok,"created":time.time()})
        print("Local text calibration accepted" if ok else "Default retained: local evidence did not meet thresholds")
        if rc!=0:raise SystemExit(rc)
    elif args.operation=="status":print("Calibrated text intent enabled" if accepted(safe_receipt(receipt),fp) else "Default retained; no current accepted local calibration")
    else:
        extra=args.args
        if extra and extra[0]=="--":extra=extra[1:]
        if "--calibrated-text" in extra:ap.error("calibrated launch owns the selection flag")
        ok=accepted(safe_receipt(receipt),fp)
        os.execv(str(binary),[str(binary),*(["--calibrated-text"] if ok else []),*extra])
if __name__=="__main__":main()
