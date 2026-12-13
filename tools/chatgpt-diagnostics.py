#!/usr/bin/env python3
"""Local Aether startup + ChatGPT performance capture. No third-party upload."""
import argparse
import collections
import json
import os
import pathlib
import re
import shutil
import subprocess
import threading
import time

P = pathlib.Path
CLOCK = os.sysconf("SC_CLK_TCK")
PAGE = os.sysconf("SC_PAGE_SIZE")
EVENT = re.compile(r"AETHER_PERF ([a-z_]+) ms=([0-9.]+)(?: gap_ms=([0-9.]+))?$")
NUMERIC = re.compile(r"(?:[a-z0-9_]+=[0-9.]+)(?: [a-z0-9_]+=[0-9.]+)*$")
RENDER = re.compile(r"AETHER_RENDER intent=\d+ calibrated=\d+ selected=[a-z-]+ effective=[a-z-]+ engine=\d+\.\d+\.\d+ decoder=unknown gpu_work=unknown$")
ALLOWED = {"launch_queued","launch_dispatched","startup_begin","gtk_ready","profile_ready","shell_built","shell_shown","main_loop_enter","engine_begin","engine_dlopen_end","context_begin","context_end","engine_ready","view_begin","view_created","view_configured","view_attached","load_started","load_redirected","load_committed","load_finished","main_gap"}
PAGE_KEYS = {"ms","dns_ms","connect_ms","ttfb_ms","dom_ms","load_ms","sample_ms","frames","p95_ms","max_ms","slow_frames","long_tasks","hidden"}
def read(path):
    try: return P(path).read_text().strip()
    except (OSError,UnicodeError): return ""
def number(path):
    value=read(path)
    try: return int(value)
    except ValueError: return None
def command(args):
    try: return subprocess.check_output(args,stderr=subprocess.DEVNULL,text=True,timeout=5).strip()
    except (OSError,subprocess.SubprocessError): return ""
def gpu_info():
    out=[]
    for p in sorted(P("/sys/class/drm").glob("card[0-9]*")):
        if not re.fullmatch(r"card\d+",p.name): continue
        d=p/"device"
        if not d.exists(): continue
        driver=d/"driver"
        out.append({"card":p.name,"vendor":read(d/"vendor"),"device":read(d/"device"),
                    "driver":driver.resolve().name if driver.exists() else None,
                    "busy_percent":number(d/"gpu_busy_percent"),
                    "frequency_mhz":number(p/"gt_cur_freq_mhz") or number(p/"gt"/"gt0"/"rps_act_freq_mhz"),
                    "runtime_status":read(d/"power/runtime_status")})
    return out
def system():
    mem={}
    for line in read("/proc/meminfo").splitlines():
        if ":" not in line: continue
        key,val=line.split(":",1)
        if key in ("MemTotal","MemAvailable","SwapTotal","SwapFree"): mem[key]=int(val.split()[0])
    pressure={}
    for k in ("cpu","memory","io"):
        pressure[k]=read("/proc/pressure/"+k)
    return {"memory_kib":mem,"pressure":pressure,"gpu":gpu_info()}
def hardware():
    cpu=next((x.split(":",1)[1].strip() for x in read("/proc/cpuinfo").splitlines() if x.startswith("model name")),None)
    version=command(["dpkg-query","-W","-f=${Version}","libwebkit2gtk-4.1-0"])
    return {"cpu":cpu,"logical_cpus":os.cpu_count(),"kernel":os.uname().release,
            "session_type":os.environ.get("XDG_SESSION_TYPE","unknown"),
            "webkit_package":version,"gpu":gpu_info(),
            "gtk_package":command(["dpkg-query","-W","-f=${Version}","libgtk-3-0t64"])}
def process_tree(pid):
    proc={}
    for p in P("/proc").iterdir():
        if not p.name.isdigit(): continue
        s=read(p/"stat")
        if not s: continue
        try:
            end=s.rfind(")")
            f=s[end+2:].split()
            proc[int(p.name)]=(int(f[1]),int(f[19]),int(f[11])+int(f[12]),int(f[21]),s[s.find("(")+1:end])
        except (ValueError,IndexError): pass
    members={pid} if pid in proc else set()
    while True:
        new=members|{k for k,v in proc.items() if v[0] in members}
        if new==members: break
        members=new
    data={}
    for k in members:
        _,start,ticks,rss,name=proc[k]
        role="browser" if k==pid else "web" if "WebKitWebProcess" in name or name.startswith("WebKitWebProces") else "network" if name.startswith("WebKitNetwork") else "gpu" if name.startswith("WebKitGPU") else "helper"
        pss=None
        for line in read(f"/proc/{k}/smaps_rollup").splitlines():
            if line.startswith("Pss:"):
                pss=int(line.split()[1]);break
        io={}
        for line in read(f"/proc/{k}/io").splitlines():
            if ":" not in line: continue
            key,val=line.split(":",1)
            if key in ("read_bytes","write_bytes"): io[key]=int(val)
        main_ticks=None
        try:
            task_stat=read(f"/proc/{k}/task/{k}/stat")
            fields=task_stat[task_stat.rfind(")")+2:].split()
            main_ticks=int(fields[11])+int(fields[12])
        except (ValueError,IndexError): pass
        data[(k,start)]={"role":role,"ticks":ticks,"main_ticks":main_ticks,"rss_kib":max(0,rss)*PAGE//1024,"pss_kib":pss,"io":io}
    return data
def parse_drm_fdinfo(raw):
    """Return only PCI DRM client identity and standard cumulative ns counters."""
    fields={}
    for line in raw.splitlines():
        if ":" in line:
            key,value=line.split(":",1);fields[key]=value.strip()
    device=fields.get("drm-pdev","")
    client=fields.get("drm-client-id","")
    driver=fields.get("drm-driver","")
    if not re.fullmatch(r"[0-9a-fA-F]{4}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}\.[0-7]",device) or not client.isdecimal() or not re.fullmatch(r"[a-zA-Z0-9_-]+",driver):
        return None
    engines={}
    for key,value in fields.items():
        if not re.fullmatch(r"drm-engine-[a-zA-Z0-9_-]+",key): continue
        match=re.fullmatch(r"(\d+)\s+ns",value)
        if match: engines[key[11:]]=int(match[1])
    return ((device,driver,client),engines) if engines else None

def drm_sample(processes,previous,dt):
    clients={};readable=0;limited=0
    for pid,_ in processes:
        try: descriptors=list(P(f"/proc/{pid}/fdinfo").iterdir())
        except OSError: continue
        if len(descriptors)>512: limited+=1
        for descriptor in descriptors[:512]:
            try:
                with descriptor.open() as f: raw=f.read(16384)
            except (OSError,UnicodeError): continue
            readable+=1
            parsed=parse_drm_fdinfo(raw)
            if parsed is None: continue
            identity,engines=parsed
            # The same DRM file can be held by multiple processes/descriptors.
            # Deduplicate before differencing to avoid inflated utilization.
            record=clients.setdefault(identity,{})
            for key,value in engines.items(): record[key]=max(value,record.get(key,0))
    totals={};matched=0
    for identity,engines in clients.items():
        old=previous.get(identity,{})
        common=old.keys()&engines.keys()
        if common: matched+=1
        for key in common:
            if engines[key]<old[key]: continue
            totals[key]=totals.get(key,0)+engines[key]-old[key]
    return {"clients":len(clients),"matched_clients":matched,"readable_fdinfo":readable,
        "processes_over_descriptor_cap":limited,
        "observed_engine_busy_ms":{k:v/1e6 for k,v in totals.items()} if totals else None,
        "interval_ms":dt*1000},clients

def sample(pid,previous,dt):
    current=process_tree(pid)
    groups={}
    for identity,d in current.items():
        g=groups.setdefault(d["role"],{"processes":0,"cpu_percent_one_core":0.,"main_thread_cpu_percent_one_core":0.,"main_thread_samples":0,"rss_kib":0,"pss_kib":0,"pss_complete":True,"read_bytes":0,"write_bytes":0})
        g["processes"]+=1;g["rss_kib"]+=d["rss_kib"]
        if d["pss_kib"] is None: g["pss_complete"]=False
        else: g["pss_kib"]+=d["pss_kib"]
        old=previous.get(identity)
        if old and dt>0:
            g["cpu_percent_one_core"]+=max(0,d["ticks"]-old["ticks"])*100/CLOCK/dt
            if d["main_ticks"] is not None and old["main_ticks"] is not None:
                g["main_thread_samples"]+=1
                g["main_thread_cpu_percent_one_core"]+=max(0,d["main_ticks"]-old["main_ticks"])*100/CLOCK/dt
            for key in ("read_bytes","write_bytes"):
                g[key]+=max(0,d["io"].get(key,0)-old["io"].get(key,0))
    return groups,current
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--binary",default=str(P.home()/".local/share/aether/aether"))
    p.add_argument("--seconds",type=int,default=90,choices=range(20,301),metavar="20-300")
    p.add_argument("--out",default="aether-chatgpt-diagnostics.json")
    p.add_argument("--single-tab",action="store_true",help="skip saved tabs without replacing their checkpoint; requires instrumented Aether")
    p.add_argument("--compositor",choices=("default","software"),default="default",help="request a compositor for this run only")
    p.add_argument("--site-policy",action="store_true",help="include automatic site compositor policy in a single-tab run")
    p.add_argument("--gpu-counters",action="store_true",help="sample available DRM client engine counters; adds measurement overhead")
    p.add_argument("--self-test",action="store_true",help="check local resource sampling without launching a browser")
    args=p.parse_args()
    if args.self_test:
        assert EVENT.fullmatch("AETHER_PERF main_gap ms=100.000 gap_ms=90.000")
        assert NUMERIC.fullmatch("ms=10.0 frames=5")
        assert not NUMERIC.fullmatch("ms=10.0 url=https://example.com")
        assert RENDER.fullmatch("AETHER_RENDER intent=0 calibrated=0 selected=default effective=always engine=2.50.0 decoder=unknown gpu_work=unknown")
        result,previous=sample(os.getpid(),{},1)
        assert result["browser"]["processes"]==1 and previous
        assert system()["memory_kib"]["MemTotal"]>0
        assert parse_drm_fdinfo("drm-driver: i915\ndrm-pdev: 0000:00:02.0\ndrm-client-id: 19\ndrm-engine-render: 123 ns\n")==(("0000:00:02.0","i915","19"),{"render":123})
        assert parse_drm_fdinfo("drm-engine-render: 123 ns\n") is None
        print("PASS sanitized trace patterns and Linux resource sampler")
        return
    out=P(args.out).expanduser()
    if out.exists() or out.is_symlink(): p.error("output already exists; choose a new --out")
    binary=str(P(args.binary).expanduser().resolve())
    if not P(binary).is_file(): p.error("Aether binary not found; use --binary /path/to/aether")
    version=command([binary,"--version"])
    if not re.fullmatch(r"Aether \d+\.\d+\.\d+",version): p.error("unrecognized Aether binary version")
    help_text=command([binary,"--help"])
    native="--perf-trace" in help_text
    if not native: print("Older binary: OS and renderer capture only; native timings require 0.3.34.")
    if args.single_tab and "--perf-single-tab" not in help_text: p.error("single-tab capture requires the corrected diagnostic build")
    if args.site_policy and (not args.single_tab or "--perf-site-policy" not in help_text): p.error("--site-policy requires --single-tab and Aether 0.3.36 or newer")
    print("This uses your existing local profile. Other normal Aether windows must be closed.")
    print("During capture, open a conversation and generate a response. Close Aether when finished.")
    traces=[];lock=threading.Lock();collect=True
    launch=[binary,"--perf-single-tab" if args.single_tab else "--perf-trace" if native else "--renderer-report"]
    if args.compositor=="software": launch.append("--software-rendering")
    if args.site_policy: launch.append("--perf-site-policy")
    launch.extend(["--open","https://chatgpt.com/"])
    child=subprocess.Popen(launch,
                           stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,text=True,errors="replace",start_new_session=True)
    started=time.monotonic()
    def drain():
        for raw in child.stderr:
            line=raw.strip()
            entry=None
            m=EVENT.fullmatch(line)
            if m and m[1] in ALLOWED:
                entry={"event":m[1],"ms":float(m[2])}
                if m[3]: entry["gap_ms"]=float(m[3])
            elif line.startswith("AETHER_PAGE ") and NUMERIC.fullmatch(line[12:]):
                try:
                    values={k:float(v) for k,v in (x.split("=") for x in line[12:].split())}
                    if set(values)==PAGE_KEYS: entry={"event":"page_sample",**values}
                except ValueError: pass
            elif RENDER.fullmatch(line): entry={"event":"renderer","receipt":line}
            if entry is not None:
                with lock:
                    if collect and len(traces)<3000: traces.append(entry)
    reader=threading.Thread(target=drain,daemon=True);reader.start()
    report={"schema":2,"version":version,"native_trace_available":native,"single_tab_startup":args.single_tab,"site_policy_requested":args.site_policy,"compositor_request":args.compositor,"gpu_counters_requested":args.gpu_counters,"hardware":hardware(),"samples":[]}
    previous={};previous_drm={};last=started
    try:
        while child.poll() is None and time.monotonic()-started<args.seconds:
            now=time.monotonic()
            groups,previous=sample(child.pid,previous,now-last)
            record={"elapsed_ms":round((now-started)*1000),"processes":groups,"system":system()}
            if args.gpu_counters:
                record["drm"],previous_drm=drm_sample(previous,previous_drm,now-last)
            report["samples"].append(record)
            last=now
            time.sleep(max(.05,1-(time.monotonic()-now)))
    except KeyboardInterrupt: pass
    with lock:
        collect=False
        report["trace"]=list(traces)
    report["capture_seconds"]=round(time.monotonic()-started,2)
    report["browser_exit_code"]=child.poll()
    if not report["samples"] or report["capture_seconds"]<3:
        report["capture_warning"]="Browser exited early or profile was busy; no meaningful performance capture."
    report["notes"]=["CPU counters cover observed live processes; exits between samples can be missed.",
        "PSS is reliable only where pss_complete is true; RSS can double count shared memory.",
        "Frame samples measure page requestAnimationFrame scheduling, not actual displayed GPU FPS. Hidden samples are not comparable.",
        "Long-task count can be zero when the engine does not implement that API.",
        "DRM engine busy time is observed only for matched accessible clients, not whole-system GPU utilization. Missing counters are unknown, not zero; parallel engines may overlap.",
        "No raw browser output, cookies, page contents, credentials, URL paths, process command lines or environment dumps are included."]
    fd=os.open(out,os.O_WRONLY|os.O_CREAT|os.O_EXCL|os.O_NOFOLLOW,0o600)
    with os.fdopen(fd,"w") as f: json.dump(report,f,indent=2);f.write("\n")
    print("Report saved:",out.resolve(),flush=True)
    if child.poll() is None:
        print("Capture complete. Close the browser normally to finish this collector.",flush=True)
        try: child.wait()
        except KeyboardInterrupt: print("Browser remains open; report already saved.")
    else:
        reader.join(timeout=1)
if __name__=="__main__":main()
