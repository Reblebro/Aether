#!/usr/bin/env python3
"""Velocity: controlled local streaming, cgroup CPU and observed X11 pixel changes.

Xvfb screen samples are NOT physical-display presentation timestamps or
authenticated ChatGPT results. No profiler, private account, or sandbox override.
"""
import argparse
import hashlib
import http.server
import json
import os
import pathlib
import random
import re
import resource
import secrets
import statistics
import subprocess
import tempfile
import threading
import time
import urllib.parse

HERE = pathlib.Path(__file__).resolve().parent
FIXTURE = HERE / "velocity-stream-fixture.html"
VIEW = (960, 600)
TOKENS = 480
HZ = 60
INPUTS = 8
PIXELS = 140
MAGIC = bytes([255, 0, 255, 255, 0, 255, 255, 0, 255, 255, 0, 255,
               0, 255, 255, 0, 255, 255, 0, 255, 255, 0, 255, 255,
               255, 255, 0, 255, 255, 0, 255, 255, 0, 255, 255, 0])


def token_text(n):
    return f" token {n:04d}: café π " + ("const value = 42; " if n % 4 == 0 else "streamed text. ")


def payload_hash():
    body = "".join(token_text(n) for n in range(1, TOKENS + 1)).encode()
    return hashlib.sha256(body).hexdigest(), len(body)


def percentile(values, p):
    a = sorted(values)
    if not a:
        return None
    at = (len(a)-1)*p
    i = int(at)
    return a[i] + (a[min(i+1,len(a)-1)]-a[i])*(at-i)


def quantiles(values):
    return {f"p{int(p*100)}": percentile(values,p) for p in (.5,.95,.99)}


def decode_marker(rgb):
    if len(rgb) != PIXELS*3 or rgb[:36] != MAGIC:
        return None
    values = [0,0]
    for i in range(32):
        c = rgb[(12+4*i+2)*3:(12+4*i+2)*3+3]
        if c == b"\xff\xff\xff":
            values[i//16] |= 1 << (i%16)
        elif c != b"\x00\x00\x00":
            return None
    return tuple(values)


def locate_marker(rgb, width, height):
    hits = []
    for y in range(height):
        row = rgb[y*width*3:(y+1)*width*3]
        start = 0
        while True:
            i = row.find(MAGIC,start)
            if i < 0:
                break
            start = i+1
            if i%3 == 0 and decode_marker(row[i:i+PIXELS*3]) is not None:
                hits.append((i//3,y))
    if not hits or len({x for x,y in hits}) != 1:
        raise RuntimeError("unique visible marker not found")
    x = hits[0][0]
    ys = [y for _,y in hits]
    if len(ys) < 4 or max(ys)-min(ys)+1 != len(ys):
        raise RuntimeError("marker geometry ambiguous")
    return x,ys[len(ys)//2],min(ys)-8


def order_for(labels, sizes, repeats, seed):
    rng = random.Random(seed)
    result = []
    for size in sizes:
        for repeat in range(1,repeats+1):
            order = list(labels)
            rng.shuffle(order)
            result.extend((size,repeat,label) for label in order)
    return result


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass
    def token(self):
        return urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query).get("token",[None])[0]
    def do_GET(self):
        s=self.server
        path=urllib.parse.urlsplit(self.path).path
        if self.token()!=s.token:
            self.send_error(404);return
        if path=="/conversation":
            data=FIXTURE.read_bytes()
            self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8");self.send_header("Cache-Control","no-store");self.send_header("Content-Length",str(len(data)));self.end_headers();self.wfile.write(data)
        elif path=="/start":
            if not s.begin.wait(45):
                self.send_error(408);return
            self.send_response(200);self.send_header("Content-Length","0");self.end_headers()
        elif path=="/stream":
            if not s.begin.is_set():
                self.send_error(409);return
            self.send_response(200);self.send_header("Content-Type","application/x-ndjson");self.send_header("Cache-Control","no-store");self.end_headers()
            start=time.monotonic()
            try:
                for n in range(1,TOKENS+1):
                    delay=start+(n-1)/HZ-time.monotonic()
                    if delay>0:time.sleep(delay)
                    sent=time.monotonic()
                    self.wfile.write((json.dumps({"seq":n,"text":token_text(n)},ensure_ascii=False)+"\n").encode());self.wfile.flush()
                    s.sent.append(sent)
            except (BrokenPipeError,ConnectionResetError):
                pass
        else:self.send_error(404)
    def do_POST(self):
        s=self.server
        try:
            n=int(self.headers["Content-Length"])
            if self.token()!=s.token or urllib.parse.urlsplit(self.path).path!="/report" or not 0<n<=1000000:raise ValueError()
            data=json.loads(self.rfile.read(n));phase=data["phase"]
            if phase not in ("ready","resize","begin","done","error"):raise ValueError()
            with s.lock:
                if phase in ("ready","resize"):
                    if not s.geometry or data["geometry_clock"]>=s.geometry["geometry_clock"]:
                        s.geometry=data
                if phase!="resize":
                    if phase in s.receipts:raise ValueError()
                    s.receipts[phase]=(time.monotonic(),data)
            self.send_response(204);self.end_headers()
        except (ValueError,KeyError,TypeError):self.send_error(400)


def command(args,timeout=8):
    return subprocess.check_output(args,text=True,stderr=subprocess.STDOUT,timeout=timeout).strip()


def scope_path(unit):
    value=command(["systemctl","--user","show",unit,"-p","ControlGroup","--value"])
    root=pathlib.Path("/sys/fs/cgroup")
    loc=(root/value.lstrip("/")).resolve()
    if not value.startswith("/") or root not in loc.parents or not (loc/"cpu.stat").is_file():
        raise RuntimeError("missing delegated browser cgroup")
    return loc


def cpu(loc):
    fields=dict(x.split() for x in (loc/"cpu.stat").read_text().splitlines())
    return int(fields["usage_usec"])/1e6


def members(loc):
    return {int(x) for file in [loc/"cgroup.procs",*loc.glob("**/cgroup.procs")] for x in file.read_text().split()}


def memory(loc):
    before=members(loc);detail=[];errors=[]
    for pid in sorted(before):
        proc=pathlib.Path(f"/proc/{pid}")
        try:
            stat=(proc/"stat").read_text().rsplit(")",1)[1].split()
            born=int(stat[19])
            fields=dict((x.split(":")[0],int(x.split()[1])) for x in (proc/"smaps_rollup").read_text().splitlines() if x.startswith(("Pss:","Private_Dirty:")))
            role=(proc/"comm").read_text().strip()
            if int((proc/"stat").read_text().rsplit(")",1)[1].split()[19])!=born:raise ValueError("PID reused")
            detail.append({"pid":pid,"birth":born,"role":role,"pss_kib":fields["Pss"],"private_dirty_kib":fields["Private_Dirty"]})
        except (OSError,ValueError,KeyError,IndexError) as exc:errors.append({"pid":pid,"error":type(exc).__name__})
    complete=bool(before) and before==members(loc) and not errors
    return {"at":time.monotonic(),"complete":complete,"detail":detail,"errors":errors,
            "pss_kib":sum(x["pss_kib"] for x in detail) if complete else None,
            "private_dirty_kib":sum(x["private_dirty_kib"] for x in detail) if complete else None}


def own_cpu():
    u=resource.getrusage(resource.RUSAGE_SELF)
    return u.ru_utime+u.ru_stime


class Screen:
    def __init__(self):
        from Xlib import X, display
        self.X=X
        self.d=display.Display()
        self.root=self.d.screen().root
    def image(self,x,y,w,h):
        from PIL import Image
        data=self.root.get_image(x,y,w,h,self.X.ZPixmap,0xffffffff)
        if data is None or len(data.data)!=w*h*4:
            raise RuntimeError("unsupported X11 image layout")
        return Image.frombytes("RGB",(w,h),data.data,"raw","BGRX").tobytes()
    def locate(self):
        g=self.root.get_geometry()
        return locate_marker(self.image(0,0,g.width,g.height),g.width,g.height)
    def sample(self,x,y):
        return decode_marker(self.image(x,y,PIXELS,1))
    def input(self):
        from Xlib import XK
        from Xlib.ext import xtest
        key=self.d.keysym_to_keycode(XK.string_to_keysym("a"))
        if not key:raise RuntimeError("missing keyboard mapping")
        t=time.monotonic()
        xtest.fake_input(self.d,self.X.KeyPress,key)
        xtest.fake_input(self.d,self.X.KeyRelease,key)
        self.d.flush()
        return t
    def close(self):
        self.d.close()


def wait_for(server,phase,process,timeout=35):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        with server.lock:r=dict(server.receipts)
        if "error" in r:raise RuntimeError(r["error"][1]["message"])
        if phase in r:return r[phase]
        if process.poll() is not None:raise RuntimeError("browser exited early")
        time.sleep(.05)
    raise RuntimeError("missing "+phase+" receipt")


def browser_window(loc,label):
    # WM client list is authoritative for top-level windows; GTK titlebars
    # can override WM_NAME, so titles alone are not a reliable identity.
    deadline=time.monotonic()+10
    while time.monotonic()<deadline:
        raw=command(["xprop","-root","_NET_CLIENT_LIST"])
        ids=re.findall(r"0x[0-9a-fA-F]+",raw)
        found=[]
        current=members(loc)
        for value in ids:
            w=str(int(value,16))
            try:
                pid=int(command(["xdotool","getwindowpid",w]))
                if pid in current and "IsViewable" in command(["xwininfo","-id",w]):found.append((w,pid))
            except (ValueError,subprocess.SubprocessError):pass
        if len(found)==1:return found[0]
        time.sleep(.15)
    raise RuntimeError("unique mapped WM client in dedicated cgroup not found")


def match_viewport(server,window):
    # Firefox may settle its chrome after the first navigation. Use fresh
    # page resize receipts, never infer actual content from requested size.
    adjustments=[]
    for _ in range(6):
        time.sleep(.4)
        with server.lock:latest=dict(server.geometry)
        current=latest["viewport"]
        if current==list(VIEW):
            time.sleep(.3)
            with server.lock:stable=dict(server.geometry)
            if stable["viewport"]==list(VIEW):return adjustments
            current=stable["viewport"]
        g=command(["xdotool","getwindowgeometry","--shell",window])
        fields=dict(x.split("=",1) for x in g.splitlines() if "=" in x)
        w=int(fields["WIDTH"])+VIEW[0]-current[0]
        h=int(fields["HEIGHT"])+VIEW[1]-current[1]
        adjustments.append({"actual":current,"requested_outer":[w,h]})
        command(["xdotool","windowsize",window,str(w),str(h)])
    raise RuntimeError("could not match viewport: "+str(adjustments))


def trial(server,label,binary,size,repeat,memory_witness=False,policy="software"):
    result={"arm":label,"size":size,"repeat":repeat,"status":"failed","memory":[],"samples":[],"inputs":[]}
    token=secrets.token_hex(16)
    server.token=token;server.receipts={};server.sent=[];server.geometry={};server.begin=threading.Event()
    unit="aether-velocity-"+token+".scope"
    screen=None;process=None;loc=None;stop=threading.Event();observer=None
    with tempfile.TemporaryDirectory(prefix="aether-velocity-") as temp:
        root=pathlib.Path(temp);env=dict(os.environ,HOME=str(root),NO_AT_BRIDGE="1",GDK_BACKEND="x11",GDK_SCALE="1",GDK_DPI_SCALE="1")
        if policy=="software":env["LIBGL_ALWAYS_SOFTWARE"]="1"
        else:env.pop("LIBGL_ALWAYS_SOFTWARE",None)
        for key in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+key+"_HOME"]=str(root/key.lower())
        profile=root/"profile";profile.mkdir()
        url=f"http://127.0.0.1:{server.server_port}/conversation?count={size}&token={token}"
        if label=="firefox":
            prefs='user_pref("layout.css.devPixelsPerPx","1.0");\nuser_pref("browser.shell.checkDefaultBrowser",false);\nuser_pref("browser.startup.homepage_override.mstone","ignore");\n'
            if policy=="software":prefs+='user_pref("gfx.webrender.software",true);\nuser_pref("layers.acceleration.disabled",true);\n'
            (profile/"user.js").write_text(prefs)
            cmd=[binary,"--no-remote","--profile",str(profile),"--new-window",url]
        else:cmd=[binary,"--renderer-report",*(["--software-rendering"] if policy=="software" else []),"--open",url]
        result["render_policy"]=policy+" requested (Xvfb); actual hardware presentation not measured"
        begin_cpu=None;begin_time=None
        with (root/"browser.log").open("wb") as log:
            try:
                t0=time.monotonic()
                process=subprocess.Popen(["systemd-run","--user","--scope","--quiet","--unit="+unit,"--property=CPUAccounting=yes",*cmd],env=env,stdout=log,stderr=log,start_new_session=True)
                ready_t,ready=wait_for(server,"ready",process);result["startup_ms"]=(ready_t-t0)*1000;result["ready"]=ready
                loc=scope_path(unit);window,pid=browser_window(loc,label)
                executable=pathlib.Path(f"/proc/{pid}/exe")
                result["window_process"]={"pid":pid,"exe":str(executable.resolve()),"sha256":hashlib.sha256(executable.read_bytes()).hexdigest()}
                command(["xdotool","windowmove",window,"100","80"])
                command(["xdotool","windowactivate","--sync",window])
                result["viewport_adjustments"]=match_viewport(server,window)
                time.sleep(.3)
                screen=Screen();deadline=time.monotonic()+5
                while True:
                    try:x,y,content_top=screen.locate();break
                    except RuntimeError:
                        if time.monotonic()>=deadline:raise
                        time.sleep(.15)
                geometry=command(["xwininfo","-id",window])
                match=re.search(r"Absolute upper-left Y:\s+(-?\d+)",geometry)
                extents=command(["xprop","-id",window,"_NET_FRAME_EXTENTS"])
                values=re.search(r"=\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)",extents)
                if match and values:
                    frame_top=int(match.group(1))-int(values.group(3))
                    chrome=content_top-frame_top
                else:
                    frame_top=chrome=None
                with server.lock:focus_geometry=dict(server.geometry)
                rect=focus_geometry["composer_rect"]
                content_left=x-8
                click_x=round(content_left+rect[0]+rect[2]/2);click_y=round(content_top+rect[1]+rect[3]/2)
                command(["xdotool","mousemove",str(click_x),str(click_y),"click","1"])
                result["trusted_focus_click_root"]=[click_x,click_y]
                time.sleep(.2)
                result["marker_geometry"]={"x":x,"y":y,"content_top_root":content_top,
                    "decorated_frame_top_root":frame_top,"content_allocation_logical_pixels":chrome,
                    "xwininfo":geometry,"frame_extents":extents}
                # Idle window, no page polling (long-held /start fetch).
                idle0=cpu(loc);idle_t=time.monotonic();time.sleep(3)
                result["idle_cpu_seconds"]=cpu(loc)-idle0;result["idle_wall_seconds"]=time.monotonic()-idle_t
                def observe_memory():
                    while not stop.is_set():
                        try:result["memory"].append(memory(loc))
                        except (OSError,ValueError,KeyError) as exc:result["memory"].append({"complete":False,"error":type(exc).__name__})
                        stop.wait(1)
                result["memory_mode"]="separate instrumented witness" if memory_witness else "phase-boundary snapshots only"
                result["memory"].append(memory(loc))
                observer_start=own_cpu()
                if memory_witness:
                    observer=threading.Thread(target=observe_memory,daemon=True);observer.start()
                begin_cpu=cpu(loc);begin_time=time.monotonic();server.begin.set()
                bt,begin=wait_for(server,"begin",process);result["begin"]=begin
                if begin["viewport"]!=list(VIEW) or begin["dpr"]!=1 or begin["visibility"]!="visible" or not begin["focused"] or begin["history"]!=size:
                    raise RuntimeError("unmatched viewport, scale, history or focus")
                sent_inputs=[];end=begin_time+30;next_sample=time.monotonic();next_input=bt+.65;previous=None
                while time.monotonic()<end:
                    now=time.monotonic()
                    if len(sent_inputs)<INPUTS and now>=next_input:
                        sent_inputs.append(screen.input());next_input=bt+.65+len(sent_inputs)*.8
                    sample_start=time.monotonic();seen=screen.sample(x,y);observed=time.monotonic()
                    result["samples"].append({"start":sample_start,"t":observed,"seq":seen[0] if seen else None,"ack":seen[1] if seen else None})
                    with server.lock:receipts=dict(server.receipts)
                    if "error" in receipts:raise RuntimeError(receipts["error"][1]["message"])
                    if "done" in receipts and seen and seen[0]==TOKENS:
                        break
                    if process.poll() is not None:raise RuntimeError("browser exited during stream")
                    next_sample+=1/120
                    if next_sample<time.monotonic():next_sample=time.monotonic()
                    time.sleep(max(0,next_sample-time.monotonic()))
                finish_cpu=cpu(loc);finish=time.monotonic()
                result["stream_cpu_seconds"]=finish_cpu-begin_cpu;result["stream_wall_seconds"]=finish-begin_time
                result["observer_cpu_seconds"]=own_cpu()-observer_start
                stop.set()
                if observer:observer.join(3)
                result["memory"].append(memory(loc))
                done_t,done=wait_for(server,"done",process,timeout=2);result["done"]=done
                result["server_sent_times"]=list(server.sent)
                result["input_injected_times"]=sent_inputs
                result.update(summarize_trial(result))
            except (RuntimeError,OSError,ValueError,KeyError,TypeError,subprocess.SubprocessError) as exc:
                result["error"]=str(exc)[-800:]
            finally:
                stop.set()
                if observer:observer.join(3)
                if screen:screen.close()
                try:subprocess.run(["systemctl","--user","stop",unit],timeout=8,check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
                except (OSError,subprocess.SubprocessError):result["cleanup_failed"]=True
                if process:
                    try:process.wait(3)
                    except subprocess.TimeoutExpired:process.kill();process.wait();result["cleanup_failed"]=True
                if loc and loc.exists() and members(loc):result["cleanup_failed"]=True
                if result.get("cleanup_failed"):result["status"]="failed"
        log_text=(root/"browser.log").read_text(errors="replace")
        result["engine_receipts"]=[line for line in log_text.splitlines() if line.startswith("AETHER_RENDER ")]
        if result["status"]!="passed":result["diagnostic"]=log_text[-1500:].replace(token,"<fixture-token>")
    return result


def summarize_trial(r):
    done=r["done"];samples=r["samples"];sends=r["server_sent_times"];injections=r["input_injected_times"]
    expected,nbytes=payload_hash()
    if done["sha256"]!=expected or done["text_bytes"]!=nbytes or done["sequence"]!=TOKENS or done["history"]!=r["size"] or done["visibility"]!="visible" or len(sends)!=TOKENS:
        raise RuntimeError("stream output integrity failed")
    if len(injections)!=INPUTS or done["ack"]!=INPUTS or len(done["trusted"])!=INPUTS or done["composer"]!="a"*INPUTS:
        raise RuntimeError("trusted input integrity failed")
    good=[s for s in samples if s["seq"] is not None and s["ack"] is not None]
    if len(good)<2 or len(good)/len(samples)<.98 or good[-1]["seq"]!=TOKENS:
        raise RuntimeError("insufficient visible pixel samples")
    if any(b["seq"]<a["seq"] or b["ack"]<a["ack"] for a,b in zip(good,good[1:])):
        raise RuntimeError("nonmonotonic screen witness")
    transitions=[s for i,s in enumerate(good) if i==0 or s["seq"]!=good[i-1]["seq"]]
    transitions=[s for s in transitions if s["seq"]>0]
    intervals=[(b["t"]-a["t"])*1000 for a,b in zip(transitions,transitions[1:])]
    if not transitions:raise RuntimeError("no visible streaming transitions")
    # Retain slow cases: a one-frame final update is a real responsiveness failure,
    # not a reason to drop an otherwise valid complete stream.
    if transitions[-1]["t"]<=sends[0]:raise RuntimeError("invalid visible stream timing")
    intervals=[max(0,(transitions[0]["t"]-sends[0])*1000),*intervals]
    gaps=[(b["t"]-a["t"])*1000 for a,b in zip(good,good[1:])]
    if percentile(gaps,.95)>25 or max(gaps)>100:
        raise RuntimeError("observer sampling too sparse for latency claim")
    latencies=[]
    for i,t in enumerate(injections,1):
        matches=[s for s in good if s["ack"]>=i and s["t"]>=t]
        if not matches:raise RuntimeError("missing visible trusted input acknowledgement")
        first=matches[0];previous=[s for s in good if s["t"]<first["t"] and s["ack"]<i]
        lower=max(t,previous[-1]["start"] if previous else t)
        latencies.append({"input":i,"lower_ms":(lower-t)*1000,"upper_ms":(first["t"]-t)*1000})
    server_elapsed=sends[-1]-sends[0]
    if not 7.5<=server_elapsed<=9.0:raise RuntimeError("unmatched server stream cadence")
    return {"status":"passed","pixel_transitions":len(transitions),
        "observed_stream_changes_per_second":len(transitions)/(transitions[-1]["t"]-sends[0]),
        "visible_intervals_ms":quantiles(intervals),"max_visible_gap_ms":max(intervals),
        "visible_gaps_over_100ms":sum(x>100 for x in intervals),
        "visible_gaps_over_1000ms":sum(x>1000 for x in intervals),
        "sample_intervals_ms":quantiles(gaps),"input_latency_bounds":latencies,
        "input_visible_upper_ms":quantiles([x["upper_ms"] for x in latencies]),
        "raf_intervals_ms":quantiles(done["raf_intervals_ms"]),
        "timer_gaps_ms":quantiles(done["timer_gaps_ms"]),
        "long_tasks_ms":done["long_tasks_ms"] if done["long_task_supported"] else None,
        "server_wall_seconds":server_elapsed}


def paired(trials,labels,sizes,repeats):
    metrics={"stream_cpu_seconds":lambda r:r["stream_cpu_seconds"],
             "observed_stream_changes_per_second":lambda r:r["observed_stream_changes_per_second"],
             "input_visible_upper_p95_ms":lambda r:r["input_visible_upper_ms"]["p95"]}
    out={}
    for size in sizes:
        out[str(size)]={}
        for label in labels[1:]:
            pairs=[];excluded=[]
            for n in range(1,repeats+1):
                a=[r for r in trials if (r["size"],r["repeat"],r["arm"])==(size,n,labels[0])]
                b=[r for r in trials if (r["size"],r["repeat"],r["arm"])==(size,n,label)]
                if len(a)==len(b)==1 and a[0]["status"]==b[0]["status"]=="passed":pairs.append((a[0],b[0]))
                else:excluded.append(n)
            values={}
            for name,fn in metrics.items():
                left=[fn(a) for a,b in pairs];right=[fn(b) for a,b in pairs]
                values[name]={"baseline":left,"comparison":right,"baseline_median":statistics.median(left) if left else None,
                              "comparison_median":statistics.median(right) if right else None,
                              "median_paired_change_pct":statistics.median([100*(b-a)/a for a,b in zip(left,right) if a>0]) if left and all(a>0 for a in left) else None}
            out[str(size)][label]={"valid_pairs":len(pairs),"excluded_repetitions":excluded,"metrics":values}
    return out


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--arm",action="append",required=True,help="label=/absolute/browser/path; firefox label uses Firefox launch contract")
    p.add_argument("--sizes",nargs="+",type=int,default=[30,1500,5000])
    p.add_argument("--repeats",type=int,default=5)
    p.add_argument("--seed",type=int,default=1729)
    p.add_argument("--policy",choices=("default","software"),default="software")
    p.add_argument("--memory-witness",action="store_true",help="separate instrumented run, excluded from paired speed claims")
    p.add_argument("--output",type=pathlib.Path,required=True)
    a=p.parse_args()
    if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:p.error("ordinary user and intact sandbox required")
    if not 1<=a.repeats<=20 or any(n not in (30,1500,5000) for n in a.sizes) or len(set(a.sizes))!=len(a.sizes):p.error("invalid trial plan")
    arms=dict(item.split("=",1) for item in a.arm)
    if len(arms)!=len(a.arm) or len(arms)<2 or any(not pathlib.Path(v).is_file() for v in arms.values()):p.error("unique existing binaries required")
    arms={k:str(pathlib.Path(v).resolve()) for k,v in arms.items()}
    report={"schema":1,"scope":"deterministic local fixture, Xvfb root-pixel changes not physical presented FPS","seed":a.seed,
            "sizes":a.sizes,"repeats":a.repeats,"memory_witness":a.memory_witness,"render_policy":a.policy,"viewport":VIEW,"token_count":TOKENS,"send_hz":HZ,
            "fixture_sha256":hashlib.sha256(FIXTURE.read_bytes()).hexdigest(),
            "binaries":{k:{"path":v,"sha256":hashlib.sha256(pathlib.Path(v).read_bytes()).hexdigest()} for k,v in arms.items()},
            "trials":[],"environment":{}}
    for key,cmd in {"kernel":["uname","-a"],"packages":["dpkg-query","-W","libwebkit2gtk-4.1-0","libgtk-3-0t64","libgtk-3-0","xvfb"],"graphics":["glxinfo","-B"],"display":["xdpyinfo"],"firefox_version":[arms.get("firefox","/bin/false"),"--version"]}.items():
        try:report["environment"][key]=command(cmd)[:12000]
        except (OSError,subprocess.SubprocessError) as exc:report["environment"][key]={"error":type(exc).__name__}
    for size,repeat,label in order_for(list(arms),a.sizes,a.repeats,a.seed):
        # Dedicated server lifetime prevents an old request thread from
        # contaminating the next trial's token/timestamp ledger.
        server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.lock=threading.Lock()
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:result=trial(server,label,arms[label],size,repeat,a.memory_witness,a.policy)
        finally:
            if hasattr(server,"begin"):server.begin.set()
            server.shutdown();server.server_close()
        report["trials"].append(result)
        report["pairs"]=None if a.memory_witness else paired(report["trials"],list(arms),a.sizes,a.repeats)
        a.output.parent.mkdir(parents=True,exist_ok=True)
        a.output.write_text(json.dumps(report,indent=2,allow_nan=False)+"\n")
        print(size,repeat,label,result["status"],result.get("error",""),flush=True)
    return 0 if all(t["status"]=="passed" for t in report["trials"]) else 1


if __name__=="__main__":raise SystemExit(main())
