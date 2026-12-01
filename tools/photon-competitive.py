#!/usr/bin/env python3
"""Controlled Linux full-renderer comparison. No sandbox overrides or user profiles."""
import hashlib, argparse, errno, http.server, json, os, pathlib, platform, secrets, shutil, signal
import resource, statistics, subprocess, tempfile, threading, time, urllib.parse

HERE=pathlib.Path(__file__).resolve().parent
HTML=(HERE/"photon-competitive-fixture.html").read_bytes()
SVG=b'<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48"><rect width="48" height="48" fill="#8367a9"/><circle cx="24" cy="24" r="14" fill="#ded5ec"/></svg>'
def command_output(cmd):
    try:return subprocess.check_output(cmd,stderr=subprocess.STDOUT,text=True,timeout=8).strip()
    except (OSError,subprocess.SubprocessError):return None
class Fixture(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        path=urllib.parse.urlsplit(self.path).path
        body,kind=(HTML,"text/html; charset=utf-8") if path=="/conversation" else (SVG,"image/svg+xml") if path=="/tile.svg" else (None,None)
        if body is None:self.send_error(404);return
        self.send_response(200);self.send_header("Content-Type",kind);self.send_header("Content-Length",str(len(body)));self.send_header("Cache-Control","public, max-age=60" if path=="/tile.svg" else "no-store");self.end_headers();self.wfile.write(body)
    def do_POST(self):
        url=urllib.parse.urlsplit(self.path)
        try:
            token=urllib.parse.parse_qs(url.query)["token"][0]
            n=int(self.headers["Content-Length"])
            if url.path!="/report" or not 0<n<=256000:raise ValueError()
            data=json.loads(self.rfile.read(n));phase=data["phase"]
            if phase not in ("ready","scroll","done","error"):raise ValueError()
            with self.server.lock:
                if token!=self.server.token or phase in self.server.receipts:raise ValueError()
                self.server.receipts[phase]=(time.monotonic(),data)
            self.send_response(204);self.end_headers()
        except (ValueError,KeyError,TypeError):self.send_error(400)

def scoped_snapshot(loc):
    """Inspect only PIDs belonging to the dedicated benchmark cgroup."""
    current={};roles={};detail=[];missing=0
    if loc is None:return current,None,missing,roles,detail
    try:
        members=set()
        for file in [loc/"cgroup.procs",*loc.glob("**/cgroup.procs")]:members.update(int(x) for x in file.read_text().split())
    except (OSError,ValueError):return current,None,missing,roles,detail
    for pid in members:
        proc=pathlib.Path(f"/proc/{pid}")
        try:
            st=(proc/"stat").read_text().rsplit(")",1)[1].split()
            born,ticks=int(st[19]),int(st[11])+int(st[12])
            role=(proc/"comm").read_text().strip()
            fields=dict(line.split(":",1) for line in (proc/"status").read_text().splitlines() if ":" in line)
            if proc.stat().st_uid!=os.getuid():continue
        except (OSError,ValueError,IndexError):continue
        key=(pid,born);current[key]=ticks;roles[key]=role
        memory=None;error=None;rss=None
        try:memory=int(next(x.split()[1] for x in (proc/"smaps_rollup").read_text().splitlines() if x.startswith("Pss:")))/1024
        except (OSError,StopIteration,ValueError) as exc:missing+=1;error=errno.errorcode.get(getattr(exc,"errno",None),type(exc).__name__)
        try:rss=int(fields["VmRSS"].split()[0])/1024
        except (KeyError,ValueError,IndexError):pass
        def counter(name):
            try:return int(fields[name].strip())
            except (KeyError,ValueError):return None
        detail.append({"pid":pid,"starttime":born,"role":role,"pss_mib":memory,"pss_error":error,"rss_mib":rss,"cpu_ticks":ticks,"voluntary_switches":counter("voluntary_ctxt_switches"),"involuntary_switches":counter("nonvoluntary_ctxt_switches")})
    return current,sum(x["pss_mib"] for x in detail) if current and not missing and len(current)==len(members) else None,missing,roles,detail

def summary(values):
    if not values:return None
    return {"median":statistics.median(values),"min":min(values),"max":max(values)}
def percentile(values,p):
    ordered=sorted(values);idx=(len(ordered)-1)*p;lo=int(idx);hi=min(lo+1,len(ordered)-1)
    return ordered[lo]+(ordered[hi]-ordered[lo])*(idx-lo)
def alive_identity(pid,born):
    try:
        st=pathlib.Path(f"/proc/{pid}/stat").read_text().rsplit(")",1)[1].split()
        return int(st[19])==born and st[0] not in ("Z","X")
    except (OSError,ValueError,IndexError):return False

def stop_trial(process,marker,known):
    # Preserve PID birth identity. Re-scan after parent exits so late helpers
    # are stopped before removing a profile. Never kill by browser name.
    deadline=time.monotonic()+8
    seen=set(known)
    while time.monotonic()<deadline:
        now,_,_,_,_=snapshot(process.pid,marker,seen);seen.update(now)
        live=[(pid,born) for pid,born in now if alive_identity(pid,born)]
        if not live:
            try:process.wait(.2)
            except subprocess.TimeoutExpired:pass
            time.sleep(.15)
            again,_,_,_,_=snapshot(process.pid,marker,seen)
            if not any(alive_identity(*k) for k in again):return True
            continue
        sig=signal.SIGTERM if deadline-time.monotonic()>4 else signal.SIGKILL
        for pid,born in live:
            try:
                if alive_identity(pid,born):os.kill(pid,sig)
            except (ProcessLookupError,PermissionError):pass
        time.sleep(.2)
    return False

def scope_available():
    if not pathlib.Path("/sys/fs/cgroup/cgroup.controllers").is_file() or not shutil.which("systemd-run"):return False
    try:
        proc=subprocess.run(["systemd-run","--user","--scope","--quiet","--unit=aether-probe-"+secrets.token_hex(5),"/bin/true"],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=5)
        return proc.returncode==0
    except (OSError,subprocess.SubprocessError):return False
def scope_path(unit):
    try:
        value=subprocess.check_output(["systemctl","--user","show",unit,"-p","ControlGroup","--value"],text=True,stderr=subprocess.DEVNULL,timeout=3).strip()
        root=pathlib.Path("/sys/fs/cgroup");loc=(root/value.lstrip("/")).resolve()
        if not value.startswith("/") or loc==root or root not in loc.parents or not (loc/"cpu.stat").is_file():return None
        return loc
    except (OSError,subprocess.SubprocessError):return None
def scope_sample(loc,known,wrapper):
    if loc is None:return None,None
    try:
        members=set()
        for path in [loc/"cgroup.procs",*loc.glob("**/cgroup.procs")]:
            members.update(int(x) for x in path.read_text().split())
        if not members or any(pid!=wrapper and pid not in members for pid,born in known):return None,None
        counters=dict(x.split() for x in (loc/"cpu.stat").read_text().splitlines())
        ticks=int(counters["usage_usec"])/1e6
        try:memory=int((loc/"memory.current").read_text())/1048576
        except (OSError,ValueError):memory=None
        return ticks,memory
    except (OSError,ValueError,KeyError):return None,None
def display_identity():
    wayland=os.environ.get("GDK_BACKEND")=="wayland"
    wanted=("--socket="+os.environ.get("WAYLAND_DISPLAY","")).encode() if wayland else os.environ.get("DISPLAY","").split(".")[0].encode()
    name="weston" if wayland else "Xvfb"
    matches=[]
    for proc in pathlib.Path("/proc").iterdir():
        if not proc.name.isdigit():continue
        try:
            if proc.stat().st_uid!=os.getuid() or (proc/"comm").read_text().strip()!=name:continue
            if wanted not in (proc/"cmdline").read_bytes().split(b"\0"):continue
            fields=(proc/"stat").read_text().rsplit(")",1)[1].split()
            matches.append((int(proc.name),int(fields[19])))
        except (OSError,ValueError,IndexError):pass
    return matches[0] if len(matches)==1 else None
def display_cpu(identity):
    if identity is None:return None
    try:
        pid,born=identity
        fields=pathlib.Path(f"/proc/{pid}/stat").read_text().rsplit(")",1)[1].split()
        if int(fields[19])!=born:return None
        return (int(fields[11])+int(fields[12]))/os.sysconf("SC_CLK_TCK")
    except (OSError,ValueError,IndexError):return None
def own_cpu():
    u=resource.getrusage(resource.RUSAGE_SELF)
    return u.ru_utime+u.ru_stime
def trial(server,label,binary,count,repeat,software=False,use_scope=False,profile=False):
    token=secrets.token_hex(16);marker=("AETHER_BENCH_TOKEN="+token).encode()
    with server.lock:server.token=token;server.receipts={}
    with tempfile.TemporaryDirectory(prefix="aether-competitive-",ignore_cleanup_errors=True) as temp:
        root=pathlib.Path(temp);env=dict(os.environ,AETHER_BENCH_TOKEN=token,NO_AT_BRIDGE="1")
        for key in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+key+"_HOME"]=str(root/key.lower())
        profile=root/"profile";profile.mkdir()
        url=f"http://127.0.0.1:{server.server_port}/conversation?count={count}&token={token}"
        if label.startswith("Aether"):cmd=[binary,*(['--software-rendering'] if software else []),"--renderer-report","--open",url]
        elif label=="Firefox":cmd=[binary,"--no-remote","--profile",str(profile),"--new-window",url]
        else:cmd=[binary,"--user-data-dir="+str(profile),"--no-first-run","--no-default-browser-check","--window-size=1100,720",url]
        result={"launch_flags":[x for x in cmd[1:] if x.startswith('--') and not x.startswith('--user-data-dir') and not x.startswith('--profile')],"browser":label,"messages":count,"trial":repeat,"profile":"fresh isolated normal profile","status":"failed","samples":[]}
        known=set();prev=None;prev_time=None;prev_phase=None;prev_scope=None;loc=None;unit="aether-bench-"+token+".scope";display=display_identity();previous_display=None;observer_start=own_cpu();perf=None;perf_log=None
        with (root/"stderr").open("wb") as log:
            start=time.monotonic();p=subprocess.Popen((["systemd-run","--user","--scope","--quiet","--unit="+unit,"--property=CPUAccounting=yes"]+cmd) if use_scope else cmd,env=env,start_new_session=True,stdout=log,stderr=log)
            result["accounting"]="delegated user cgroup-v2" if use_scope else "strict proc membership"
            try:
                deadline=start+65
                while time.monotonic()<deadline:
                    with server.lock:receipts=dict(server.receipts)
                    if "error" in receipts:raise RuntimeError(receipts["error"][1]["message"])
                    if "done" in receipts:break
                    if p.poll() is not None:raise RuntimeError(f"browser exited {p.returncode}")
                    if loc is None:loc=scope_path(unit)
                    now,pss,missing,roles,detail=scoped_snapshot(loc);known.update(now);sample_time=time.monotonic()
                    phase="scroll" if "scroll" in receipts else "idle" if "ready" in receipts else "startup"
                    if profile and phase=="scroll" and perf is None and loc is not None and label.startswith("Aether"):
                        targets=[str(pid) for pid,born in now if roles[(pid,born)]=="aether" or roles[(pid,born)]=="aether-linux-x86"]
                        if not targets:
                            targets=[str(pid) for pid,born in now if roles[(pid,born)].startswith("aether")]
                        if len(targets)==1:
                            perf_log=(root/"perf-errors").open("wb")
                            perf=subprocess.Popen(["perf","record","-e","cpu-clock:u","-F","99","-g","-p",targets[0],"-o",str(root/"perf.data"),"--","sleep","3"],stdout=perf_log,stderr=perf_log)
                    complete=prev is not None and bool(now) and set(prev)==set(now) and phase==prev_phase
                    cpu=(100*sum(max(0,t-prev[k]) for k,t in now.items())/os.sysconf("SC_CLK_TCK")/(sample_time-prev_time)) if complete else None
                    role_cpu={}
                    if complete:
                        for k,t in now.items():
                            role=roles[k];role_cpu[role]=role_cpu.get(role,0)+100*max(0,t-prev[k])/os.sysconf("SC_CLK_TCK")/(sample_time-prev_time)
                    if use_scope and loc is None:loc=scope_path(unit)
                    scope,charged_memory=scope_sample(loc,now,p.pid) if use_scope else (None,None)
                    if use_scope:
                        cpu=100*(scope-prev_scope)/(sample_time-prev_time) if scope is not None and prev_scope is not None and scope>=prev_scope and phase==prev_phase else None
                    else:charged_memory=None
                    rss=sum(x["rss_mib"] for x in detail) if detail and all(x["rss_mib"] is not None for x in detail) else None
                    display_now=display_cpu(display)
                    elapsed=sample_time-prev_time if prev_time is not None and phase==prev_phase else None
                    dcpu=100*(display_now-previous_display)/elapsed if elapsed and display_now is not None and previous_display is not None and display_now>=previous_display else None
                    result["samples"].append({"interval_seconds":elapsed,"display_cpu_percent_one_core":dcpu,"browser_plus_display_cpu_percent_one_core":cpu+dcpu if cpu is not None and dcpu is not None else None,"cgroup_memory_mib":charged_memory,"rss_sum_mib":rss,"phase":phase,"seconds":sample_time-start,"pss_mib":pss,"cpu_percent_one_core":cpu,"processes":len(now),"missing_pss":missing,"cpu_complete":cpu is not None,"role_cpu":role_cpu if complete else None,"process_detail":detail})
                    prev=now;prev_time=sample_time;prev_phase=phase;prev_scope=scope;previous_display=display_now;time.sleep(.4)
                with server.lock:receipts=dict(server.receipts)
                if "done" not in receipts or "ready" not in receipts or "scroll" not in receipts:raise RuntimeError("fixture deadline or missing receipts")
                ready=receipts["ready"][1];done=receipts["done"][1];frames=done["frames_ms"]
                if not done["ok"] or ready["visibility"]!="visible" or ready["client"]!=[798,418] or ready["dpr"]!=1 or ready["scroll_height"]!=count*360 or len(frames)<2 or done["elapsed_ms"]>10000:raise RuntimeError("visual/content/frame assertion failed")
                result.update(status="passed",ready=ready,done=done,first_interactive_page_ms=1000*(receipts["ready"][0]-start),
                    frame_ms={f"p{int(pct*100)}":percentile(frames,pct) for pct in (.5,.95,.99)},late_over_25ms=sum(x>25 for x in frames),late_over_50ms=sum(x>50 for x in frames),frame_count=len(frames))
                for phase in ("idle","scroll"):
                    items=[s for s in result["samples"] if s["phase"]==phase]
                    for metric in ("pss_mib","rss_sum_mib","cgroup_memory_mib","cpu_percent_one_core","display_cpu_percent_one_core","browser_plus_display_cpu_percent_one_core"):
                        vals=[s[metric] for s in items if s[metric] is not None]
                        # Each accepted sample covers unchanged attributed processes; require 80% coverage and >=5 samples.
                        result[phase+"_"+metric]=statistics.mean(vals) if len(vals)>=5 and len(vals)/max(1,len(items))>=.8 else None
                    for field in ("cpu_percent_one_core","browser_plus_display_cpu_percent_one_core"):
                        good=[s for s in items if s[field] is not None and s["interval_seconds"]]
                        result[phase+"_"+field+"_covered_cpu_seconds"]=sum(s[field]*s["interval_seconds"]/100 for s in good) if good else None
                        result[phase+"_"+field+"_covered_wall_seconds"]=sum(s["interval_seconds"] for s in good) if good else None
                    valid=[s["pss_mib"] for s in items if s["pss_mib"] is not None]
                    result[phase+"_peak_pss_mib"]=max(valid) if len(valid)>=3 and len(valid)==len(items) else None
            except (RuntimeError,KeyError,ValueError,TypeError) as exc:result["error"]=str(exc)
            finally:
                if perf is not None:
                    try:code=perf.wait(5)
                    except subprocess.TimeoutExpired:perf.terminate();code=perf.wait(3)
                    perf_log.close()
                    # No sample addresses, user URLs or unrelated system processes in report.
                    if code==0 and (root/"perf.data").exists():
                        report=command_output(["perf","report","--stdio","--no-children","--sort","dso,symbol","--percent-limit","2","-i",str(root/"perf.data")])
                        result["profile"]={"status":"captured","scope":"native browser process only; profile trial excluded from speed comparison","report":report[-15000:] if report else None}
                    else:result["profile"]={"status":"blocked","error":(root/"perf-errors").read_text(errors="replace")[-1500:]}
                result["observer_cpu_seconds"]=own_cpu()-observer_start
                result["observer_scope"]="measurement process and fixture server CPU, not browser; includes reporting and sampling"
                if use_scope:
                    try:subprocess.run(["systemctl","--user","stop",unit],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=8)
                    except (OSError,subprocess.SubprocessError):pass
                result["process_cleanup_ok"]=not scoped_snapshot(loc)[0]
                if not result["process_cleanup_ok"]:
                    result["status"]="failed";result["error"]="isolated helper cleanup deadline"
                try:p.wait(1)
                except subprocess.TimeoutExpired:
                    p.kill();p.wait()
        # Explicitly retry the isolated profile removal after helpers exit.
        # Retain the raw trial even on failure; never call a cleanup error a slow browser.
        for retry in range(5):
            try:shutil.rmtree(profile);break
            except FileNotFoundError:break
            except OSError:time.sleep(.25*(retry+1))
        result["profile_cleanup_ok"]=not profile.exists()
        if not result["profile_cleanup_ok"]:
            result["status"]="failed";result["error"]="isolated profile cleanup deadline"
        result["render_policy_receipts"]=[l for l in (root/"stderr").read_text(errors="replace").splitlines() if l.startswith("AETHER_RENDER ")][:5]
        if result["status"]!="passed":result["diagnostic"]= (root/"stderr").read_text(errors="replace")[-3000:].replace(token,"<fixture-token>")
        return result

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--aether",default="./aether");ap.add_argument("--baseline");ap.add_argument("--photon");ap.add_argument("--profile",action="store_true");ap.add_argument("--aether-only",action="store_true");ap.add_argument("--aether-software",action="store_true");ap.add_argument("--baseline-software",action="store_true");ap.add_argument("--only",choices=("Firefox","Chrome","Edge","Opera GX","Brave","Chromium"));ap.add_argument("--repeats",type=int,default=5);ap.add_argument("--sizes",type=int,nargs="+",default=[30,1500]);ap.add_argument("--output",default="competitive-results.json");args=ap.parse_args()
    if os.getuid()==0 or os.geteuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:ap.error("ordinary user and enabled renderer sandbox required")
    if not 1<=args.repeats<=20 or any(n not in (30,300,1500,5000) for n in args.sizes):ap.error("invalid repeats or sizes")
    if not (os.environ.get("DISPLAY") or (os.environ.get("GDK_BACKEND")=="wayland" and os.environ.get("WAYLAND_DISPLAY"))):ap.error("graphical session required")
    browsers={"Aether":str(pathlib.Path(args.aether).resolve())}
    if args.baseline:browsers["Aether baseline"]=str(pathlib.Path(args.baseline).resolve())
    if args.photon:browsers["Aether Photon"]=str(pathlib.Path(args.photon).resolve())
    for label,names in (("Firefox",["firefox"]),("Chrome",["google-chrome","google-chrome-stable"]),("Chromium",["chromium","chromium-browser"]),("Edge",["microsoft-edge-stable","microsoft-edge"]),("Opera GX",["opera-gx","opera-gx-stable"]),("Brave",["brave-browser","brave-browser-stable"])):
        if args.aether_only or (args.only and label!=args.only):continue
        for name in names:
            binary=shutil.which(name)
            if binary:browsers[label]=binary;break
    if args.only and args.only not in browsers:ap.error("requested real browser is not installed: "+args.only)
    versions={name:command_output([binary,"--version"]) for name,binary in browsers.items()}
    use_scope=scope_available()
    if not use_scope:ap.error("dedicated user cgroup required; no unrelated process scan fallback")
    print("ACCOUNTING", "delegated user cgroup-v2" if use_scope else "strict proc fallback; user scope unavailable",flush=True)
    if "Opera GX" in browsers:
        package=command_output(["dpkg-query","-W","opera-gx-stable"])
        if not package or not package.startswith("opera-gx-stable"):ap.error("real Opera GX package not verified")
    report={"schema":1,"versions":versions,"unavailable":[x for x in ("Firefox","Chrome","Chromium","Edge","Opera GX","Brave") if x not in browsers],
        "environment":{"logical_cpus":os.cpu_count(),"locale":command_output(["locale"]),"font":command_output(["fc-match","sans-serif"]),"os":platform.platform(),"cpu":command_output(["lscpu"]),"ram":pathlib.Path("/proc/meminfo").read_text().splitlines()[0],"display":command_output(["xrandr","--current"]),"gpu":command_output(["glxinfo","-B"]),"webkit":command_output(["dpkg-query","-W","libwebkit2gtk-4.1-0"]),"commit":os.environ.get("GITHUB_SHA") or command_output(["git","rev-parse","HEAD"]),"run_id":os.environ.get("GITHUB_RUN_ID")},
        "provenance":{"binary_sha256":{name:hashlib.sha256(pathlib.Path(binary).read_bytes()).hexdigest() for name,binary in browsers.items()},"fixture_sha256":hashlib.sha256(HTML).hexdigest()},"configuration":{"display_backend":os.environ.get("GDK_BACKEND","auto"),"profile_only":args.profile,"order":"alternating two arms, rotated three or more arms","accounting":"delegated user cgroup-v2" if use_scope else "strict proc fallback","seed":0,"aether_software_policy":args.aether_software,"repeats":args.repeats,"messages":args.sizes,"fixed_scroll_viewport":[800,420],"idle_seconds":8,"scroll_seconds":5,"deadline_seconds":65,"threshold_memory_startup_pct":15,"threshold_late_frame_pct":20,"late_frame_threshold_ms":25,"scroll_method":"deterministic requestAnimationFrame programmatic scrolling; not physical wheel or input latency","limitations":"Fresh normal profiles, cold profile (not cold OS caches); ordinary networking available; first interactive fixture receipt is not chrome-ready time. Xvfb measurements are not physical refresh/GPU/power. Full process attribution best effort: dedicated delegated scope only; no unrelated process environment scanning. PSS/CPU sampling overhead not separately calibrated; Scoped CPU includes process churn; per-role and context-switch counters are stable-membership diagnostics only. RSS sum is a separate diagnostic, double-counts shared pages and never replaces PSS; unreadable PSS stays null with errno. Cross-phase CPU deltas excluded. Cleanup failure preserves raw receipts and is not a browser speed result. No GPU energy or physical input metrics."},"trials":[]}
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Fixture);server.lock=threading.Lock();server.token=None;server.receipts={}
    threading.Thread(target=server.serve_forever,daemon=True).start()
    output=pathlib.Path(args.output)
    def save():output.write_text(json.dumps(report,indent=2)+"\n")
    try:
        for count in args.sizes:
            for repeat in range(args.repeats):
                order=list(browsers.items())
                if len(order)>2:
                    shift=repeat%len(order);order=order[shift:]+order[:shift]
                    if (repeat//len(order))%2:order.reverse()
                elif repeat%2:order.reverse()
                for label,binary in order:
                    try:t=trial(server,label,binary,count,repeat+1,(args.aether_software and label=="Aether") or (args.baseline_software and label in ("Aether baseline","Aether Photon")),use_scope,args.profile)
                    except (OSError,RuntimeError,ValueError) as e:t={"browser":label,"messages":count,"trial":repeat+1,"status":"failed","error":str(e)}
                    report["trials"].append(t);save()
                    print(label,count,repeat+1,t["status"],t.get("error",""),flush=True)
        report["summaries"]={}
        for count in args.sizes:
            group={}
            for name in browsers:
                runs=[t for t in report["trials"] if t["browser"]==name and t["messages"]==count]
                passed=[t for t in runs if t["status"]=="passed"]
                metrics={}
                for metric in ("first_interactive_page_ms","idle_pss_mib","scroll_pss_mib","idle_rss_sum_mib","scroll_rss_sum_mib","idle_cgroup_memory_mib","scroll_cgroup_memory_mib","idle_browser_plus_display_cpu_percent_one_core","scroll_browser_plus_display_cpu_percent_one_core","idle_display_cpu_percent_one_core","scroll_display_cpu_percent_one_core","observer_cpu_seconds","idle_cpu_percent_one_core","scroll_cpu_percent_one_core","late_over_25ms","late_over_50ms"):
                    vals=[t[metric] for t in passed if t.get(metric) is not None]
                    metrics[metric]={"valid_trials":len(vals),"stats":summary(vals)}
                role_rows={}
                for t in passed:
                    samples=[s["role_cpu"] for s in t["samples"] if s["phase"]=="scroll" and s["role_cpu"] is not None]
                    if len(samples)<3:continue
                    for role in set().union(*(set(s) for s in samples)):
                        role_rows.setdefault(role,[]).append(statistics.mean(s.get(role,0) for s in samples))
                metrics["scroll_role_cpu"]={role:{"valid_trials":len(vals),"stats":summary(vals)} for role,vals in role_rows.items()}
                for key in ("p50","p95","p99"):metrics["frame_ms_"+key]={"valid_trials":len(passed),"stats":summary([t["frame_ms"][key] for t in passed])}
                group[name]={"passed":len(passed),"failed":len(runs)-len(passed),"metrics":metrics}
            report["summaries"][str(count)]=group
        save();print(json.dumps(report["summaries"],indent=2))
        return int(any(t["status"]!="passed" for t in report["trials"]))
    finally:server.shutdown();server.server_close()
if __name__=="__main__":raise SystemExit(main())
