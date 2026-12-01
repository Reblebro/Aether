#!/usr/bin/env python3
"""Opt-in local media/five-live-tab measurements, fresh profiles, no personal data.
Requires ffmpeg, ffprobe, xdotool, an X11 session, system WebKit, and ordinary user.
No package installs or sandbox overrides. Video is synthetic testsrc2 plus sine.
"""
import argparse,array,collections,hashlib,math,http.server,json,os,pathlib,platform,re,secrets,shutil,signal,statistics,subprocess,tempfile,threading,time,urllib.parse
from apex_accounting import scoped_snapshot, scope_path, scope_sample, scope_available, command_output
from inertia_flow import parse as parse_flow
P=pathlib.Path
QUALITIES={"720p30":(1280,720,30),"1080p30":(1920,1080,30),"1080p60":(1920,1080,60)}
MEDIA="""<!doctype html><meta charset=utf-8><title>Weightless media</title>
<style>body{margin:0;background:#17151d;color:white;font:18px sans-serif}video{width:800px;height:420px;object-fit:contain}button{position:fixed;inset:0;z-index:1;font:24px sans-serif;background:#292238;color:white}button[hidden]{display:none}</style>
<video id=v controls preload=auto src="/clip.mp4"></video><button id=start>Start controlled playback</button>
<script>
const v=document.querySelector('#v'), b=document.querySelector('#start');
let waits=0, seeks=0, stalls=0, presented=0, lastMedia=null, lastCallback=null, callbackGaps=0;
v.addEventListener('stalled',()=>stalls++);
if(v.requestVideoFrameCallback){const cb=(now,meta)=>{presented=meta.presentedFrames;if(lastCallback!==null&&now-lastCallback>100)callbackGaps++;lastCallback=now;lastMedia=meta.mediaTime;v.requestVideoFrameCallback(cb)};v.requestVideoFrameCallback(cb)}
v.addEventListener('waiting',()=>waits++);v.addEventListener('seeked',()=>seeks++);
function emit(kind){let q=v.getVideoPlaybackQuality?v.getVideoPlaybackQuality():null;
fetch('/receipt',{method:'POST',body:JSON.stringify({page:'media',kind,visible:document.visibilityState,time:v.currentTime,width:v.videoWidth,height:v.videoHeight,paused:v.paused,frames:q?q.totalVideoFrames:null,dropped:q?q.droppedVideoFrames:null,ready:v.readyState,waits,seeks,stalls,presented,lastMedia,callbackGaps,muted:v.muted,volume:v.volume,audioDecodedBytes:typeof v.webkitAudioDecodedByteCount==='number'?v.webkitAudioDecodedByteCount:null,error:v.error?v.error.code:null})}).catch(()=>{})}
b.onclick=async()=>{try{await v.play();b.hidden=true;emit('playing')}catch(e){emit('play-error')}};
v.addEventListener('loadedmetadata',()=>emit('ready'));v.addEventListener('error',()=>emit('error'));
document.addEventListener('visibilitychange',()=>emit('visibility'));setInterval(()=>emit('sample'),1000);
</script>"""
def page(kind):
    if kind=="conversation":
        body="".join(f"<article><h3>Message {i}</h3><p>Wrapped conversation text <strong>with formatting</strong></p><pre>function f{i}(n) {{ return n * {i+1}; }}</pre><table><tr><td>Memory</td><td>{i%97}</td></tr></table></article>" for i in range(1500))
    elif kind=="application":
        body='<button id="app">Calculate</button><output id="out">Ready</output><script>document.querySelector("#app").onclick=()=>{let x=0;for(let i=0;i<50000;i++)x+=i%17;document.querySelector("#out").textContent=x}</script>'
    else:body='<h1>'+kind+'</h1><p>Controlled static document.</p><input placeholder="Search">'
    return f"""<!doctype html><meta charset=utf-8><title>{kind}</title><style>body{{font:15px sans-serif}}article{{border-bottom:1px solid #aaa;padding:12px}}</style>{body}<script>
    let page={json.dumps(kind)},documentID=crypto.randomUUID(),heartbeats=0;setInterval(()=>heartbeats++,1000);
    function receipt(kind){{fetch('/receipt',{{method:'POST',body:JSON.stringify({{page,kind,visible:document.visibilityState,nodes:document.querySelectorAll('*').length,scroll:scrollY,documentID,heartbeats}})}}).catch(()=>{{}})}}
    receipt('ready');document.addEventListener('visibilitychange',()=>receipt('visibility'));
    </script>"""
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_POST(self):
        try:
            n=int(self.headers['Content-Length'])
            if self.path!='/receipt' or not 0<n<4096:raise ValueError()
            data=json.loads(self.rfile.read(n))
            if data.get('page') not in ('media','document','conversation','application','search'):raise ValueError()
            with self.server.lock:self.server.receipts.append(dict(data,wall=time.monotonic()))
            self.send_response(204);self.end_headers()
        except (ValueError,KeyError,TypeError):self.send_error(400)
    def do_GET(self):
        path=urllib.parse.urlsplit(self.path).path
        if path=='/clip.mp4':
            size=self.server.clip.stat().st_size;lo,hi=0,size-1
            header=self.headers.get('Range')
            if header:
                m=re.fullmatch(r'bytes=(\d+)-(\d*)',header)
                if not m:self.send_error(416);return
                lo=int(m[1]);hi=min(hi,int(m[2])) if m[2] else hi
                if lo>hi:self.send_error(416);return
            self.send_response(206 if header else 200);self.send_header('Content-Type','video/mp4' if self.server.clip.suffix=='.mp4' else 'video/webm');self.send_header('Accept-Ranges','bytes')
            self.send_header('Content-Length',str(hi-lo+1))
            if header:self.send_header('Content-Range',f'bytes {lo}-{hi}/{size}')
            self.end_headers()
            try:
                with self.server.clip.open('rb') as f:
                    f.seek(lo);remaining=hi-lo+1
                    while remaining:
                        part=f.read(min(remaining,65536))
                        if not part:break
                        self.wfile.write(part);remaining-=len(part)
            except (BrokenPipeError,ConnectionError):pass
            return
        kind=path[1:]
        if kind not in ('media','document','conversation','application','search'):self.send_error(404);return
        body=(MEDIA if kind=='media' else page(kind)).encode()
        self.send_response(200);self.send_header('Content-Type','text/html; charset=utf-8');self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
def capabilities():
    return {"platform":platform.platform(),"session":os.environ.get("XDG_SESSION_TYPE"),"logical_cpus":os.cpu_count(),
        "cpu":command_output(["lscpu"]),"graphics":command_output(["glxinfo","-B"]),
        "drm_driver":[str(x.resolve()) for x in P("/sys/class/drm").glob("card*/device/driver")],
        "vaapi_capabilities_not_decoder_proof":command_output(["vainfo"]),
        "gstreamer":command_output(["gst-inspect-1.0","--version"]),
        "decoder_plugins_available_not_selected":{x:command_output(["gst-inspect-1.0",x]) is not None for x in ("vah264dec","vaapih264dec","avdec_h264","vavp9dec","avdec_av1")},
        "webkit":command_output(["dpkg-query","-W","libwebkit2gtk-4.1-0"]),
        "gpu_video_engine_usage":None,"actual_decoder_identity":None,"energy":None,
        "limitations":"Capability detection only. No root, no GPU/energy measurement or decoder identity claim. X11 input driver requires visible window. No personal profile."}
def make_clip(path,quality,codec):
    w,h,fps=QUALITIES[quality]
    enc={"h264":["-c:v","libx264","-preset","ultrafast","-crf","25","-c:a","aac","-b:a","96k","-movflags","+faststart"],"vp9":["-c:v","libvpx-vp9","-deadline","realtime","-cpu-used","8","-crf","32","-b:v","0","-c:a","libopus","-b:a","96k"],"av1":["-c:v","libsvtav1","-preset","12","-crf","35","-c:a","libopus","-b:a","96k"]}[codec]
    subprocess.run(["ffmpeg","-hide_banner","-loglevel","error","-y","-f","lavfi","-i",f"testsrc2=size={w}x{h}:rate={fps}","-f","lavfi","-i","sine=frequency=440:sample_rate=48000","-t","82","-pix_fmt","yuv420p","-threads","4",*enc,str(path)],check=True,timeout=420)
    return json.loads(subprocess.check_output(["ffprobe","-v","error","-show_streams","-show_format","-of","json",str(path)]))
def trial(binary,clip,quality,mixed,five,baseline=False,codec='h264',trace=False):
    software=False
    result={"quality":quality,"experimental_sink":"stock WebKit","trace_only":trace,"codec":codec,"source":"baseline" if baseline else "candidate","software_compositing":software,"mixed_text_tab":mixed,"loaded_tabs":5 if five else 1,"status":"failed","samples":[]}
    with tempfile.TemporaryDirectory(prefix="aether-media-") as d:
        root=P(d);server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.clip=clip;server.receipts=[];server.lock=threading.Lock()
        threading.Thread(target=server.serve_forever,daemon=True).start()
        token=secrets.token_hex(16);env=dict(os.environ,NO_AT_BRIDGE="1",AETHER_BENCH_TOKEN=token,PULSE_SINK="apex_fixture")
        for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(root/k.lower())
        base=f"http://127.0.0.1:{server.server_port}/"
        cmd=[str(binary),*(["--software-rendering"] if software else []),"--open",base+"media"]
        others=["document","conversation","application","search"] if five else []
        cmd[cmd.index("--open")]="--open-media"
        for key in ("WEBKIT_GST_DISABLE_GL_SINK","WEBKIT_GST_CUSTOM_VIDEO_SINK","GST_DEBUG","GST_DEBUG_FILE","GST_DEBUG_DUMP_DOT_DIR","GST_PLUGIN_FEATURE_RANK"):env.pop(key,None)
        env.pop("GST_TRACERS",None)
        if trace:env["GST_TRACERS"]="inertiapath"
        if trace:
            env["GST_DEBUG"]="1"
            env["GST_DEBUG_NO_COLOR"]="1"
        if mixed:cmd.extend(["--calibrated-text","--renderer-report"])
        for name in others:cmd+=["--open-auto-text-tab" if mixed and name=="conversation" else "--open-tab",base+name]
        with (root/"browser.log").open("wb") as log:
            unit="apex-media-"+token+".scope";p=subprocess.Popen(["systemd-run","--user","--scope","--quiet","--unit="+unit,"--property=CPUAccounting=yes",*cmd],env=env,start_new_session=True,stdout=log,stderr=log);loc=None;prev=None;previous_time=None;previous_phase=None;display=display_identity();prev_display=None
            def receipts():
                with server.lock:return list(server.receipts)
            def wait(fn,limit):
                end=time.monotonic()+limit
                while time.monotonic()<end:
                    value=fn(receipts())
                    if value:return value
                    if p.poll() is not None:raise RuntimeError("browser exited")
                    if any(x.get("kind") in ("error","play-error") for x in receipts()):raise RuntimeError("media playback error")
                    time.sleep(.2)
                raise RuntimeError("receipt deadline")
            def latest(rs):return next((x for x in reversed(rs) if x["page"]=="media"),None)
            def measure(phase,seconds):
                nonlocal prev,previous_time,previous_phase,loc,prev_display
                end=time.monotonic()+seconds
                while time.monotonic()<end:
                    if loc is None:loc=scope_path(unit)
                    now,pss,missing,roles,detail=scoped_snapshot(loc);ticks,_=scope_sample(loc,now,p.pid)
                    t=time.monotonic();dt=display_ticks(display)
                    complete=prev is not None and ticks is not None and ticks>=prev and phase==previous_phase
                    cpu=100*(ticks-prev)/(t-previous_time) if complete else None
                    dcpu=100*(dt-prev_display)/(t-previous_time) if complete and dt is not None and prev_display is not None and dt>=prev_display else None
                    result["samples"].append({"phase":phase,"wall":t,"pss_mib":pss,"cpu_one_core":cpu,"cpu_machine":cpu/os.cpu_count() if cpu is not None else None,"display_cpu_one_core":dcpu,"browser_plus_display_cpu":cpu+dcpu if cpu is not None and dcpu is not None else None,"processes":detail})
                    prev=ticks;previous_time=t;previous_phase=phase;prev_display=dt
                    if p.poll() is not None:raise RuntimeError("browser exited during measurement")
                    time.sleep(1)
            try:
                wait(lambda rs:set(x["page"] for x in rs if x["kind"]=="ready")>=set(["media"]+others),35)
                result["ready_pages"]=sorted(set(x["page"] for x in receipts() if x["kind"]=="ready"))
                loc=scope_path(unit)
                win=browser_window(loc,binary)
                subprocess.run(["xdotool","windowactivate","--sync",win],check=True,timeout=5)
                time.sleep(5)
                measure("idle_loaded_paused",8)
                subprocess.run(["xdotool","mousemove","--window",win,"500","400","click","1"],check=True,timeout=5)
                wait(lambda rs:any(x["kind"]=="playing" for x in rs),15)
                start=wait(lambda rs:(x if (x:=latest(rs)) and x["time"]>=5 and not x["paused"] else None),20)
                capture=root/"audio.raw"
                with capture.open("wb") as audio_out:
                    recorder=subprocess.Popen(["parec","--device=apex_fixture.monitor","--raw","--format=s16le","--rate=48000","--channels=1"],stdout=audio_out,stderr=subprocess.DEVNULL)
                    try:
                        result["first_pixels"]=pixel_witness(win)
                        measure("foreground_video",61)
                        result["last_pixels"]=pixel_witness(win)
                    finally:
                        recorder.terminate()
                        try:recorder.wait(5)
                        except subprocess.TimeoutExpired:recorder.kill();recorder.wait()
                result["audio_monitor"]=audio_receipt(capture)
                if not result["audio_monitor"]["passed"]:raise RuntimeError("synthetic audio continuity gate")
                if result["first_pixels"]["sha256"]==result["last_pixels"]["sha256"]:raise RuntimeError("visible video crop unchanged")
                end=latest(receipts());result["foreground_start"]=start;result["foreground_end"]=end
                result["foreground_stalls"]=end["stalls"]-start["stalls"];result["foreground_waits"]=end["waits"]-start["waits"];result["presented_frame_delta"]=end["presented"]-start["presented"] if end["presented"] and start["presented"] else None
                result["frame_callback_gap_delta"]=end["callbackGaps"]-start["callbackGaps"];result["decoded_audio_byte_delta"]=end["audioDecodedBytes"]-start["audioDecodedBytes"] if end["audioDecodedBytes"] is not None and start["audioDecodedBytes"] is not None else None
                if start["muted"] or end["muted"] or start["volume"]!=end["volume"]:raise RuntimeError("audio state differs")
                w,h,fps=QUALITIES[quality]
                if [end["width"],end["height"]]!=[w,h] or end["time"]-start["time"]<58 or end["paused"]:raise RuntimeError("wrong decoded dimensions or insufficient playback progress")
                if start["frames"] is not None and end["frames"] is not None and end["frames"]>start["frames"]:
                    result["dropped_fraction"]=(end["dropped"]-start["dropped"])/(end["frames"]-start["frames"])
                else:raise RuntimeError("video counters unavailable")
                if result["dropped_fraction"]>=.01:raise RuntimeError("video frame drop budget exceeded")
                result["callback_delivery_fraction"]=(result["presented_frame_delta"] or 0)/(fps*(end["time"]-start["time"]))
                if result["callback_delivery_fraction"]<.99:raise RuntimeError("frame callback delivery below 99%")
                if five:
                    subprocess.run(["xdotool","key","ctrl+Tab"],check=True,timeout=5)
                    hidden=wait(lambda rs:any(x["page"]=="media" and x["kind"]=="visibility" and x["visible"]=="hidden" for x in rs),8)
                    before=latest(receipts());measure("background_video",8);after=latest(receipts())
                    result["background_progress_seconds"]=after["time"]-before["time"]
                    if after["paused"] or result["background_progress_seconds"]<5:raise RuntimeError("background playback did not continue")
                    # Cycle with genuine keyboard input, not view deletion.
                    for i in range(50):subprocess.run(["xdotool","key","ctrl+Tab"],check=True,timeout=5);time.sleep(.12)
                    result["switch_commands"]=50
                    result["visible_pages_seen"]=sorted(set(x["page"] for x in receipts() if x["kind"]=="visibility" and x["visible"]=="visible"))
                    if len(result["visible_pages_seen"])<5:raise RuntimeError("not all live views revisited")
                    for name in others:
                        view_receipts=[x for x in receipts() if x["page"]==name]
                        if len({x["documentID"] for x in view_receipts})!=1 or max(x["heartbeats"] for x in view_receipts)<1:raise RuntimeError("live document identity or heartbeat lost: "+name)
                    measure("post_switch",5)
                if mixed:
                    log.flush();diagnostic=(root/"browser.log").read_text(errors="replace")
                    if not any("intent=3 " in line and "selected=default" in line for line in diagnostic.splitlines()):raise RuntimeError("media policy receipt missing")
                    if "intent=2 calibrated=1 selected=software effective=never" not in diagnostic or diagnostic.count("intent=0 calibrated=1 selected=default")<3:raise RuntimeError("mixed policy receipt missing")
                result["status"]="passed"
            except (OSError,RuntimeError,subprocess.SubprocessError,IndexError,ValueError) as exc:result["error"]=str(exc)
            finally:
                result["receipts"]=receipts()
                try:subprocess.run(["systemctl","--user","stop",unit],check=True,timeout=8,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
                except (OSError,subprocess.SubprocessError):pass
                try:p.wait(5)
                except subprocess.TimeoutExpired:p.kill();p.wait()
                if scoped_snapshot(loc)[0]:result.update(status="failed",error="fixture scope cleanup failed")
                if trace:
                    log.flush()
                    with (root/"browser.log").open(errors="replace") as stream:result["flow"]=parse_flow(stream,*QUALITIES[quality][:2])
                server.shutdown();server.server_close()
        if result["status"]!="passed":result["diagnostic"]=(root/"browser.log").read_text(errors="replace")[-2000:]
        result["metrics"]={}
        for phase in set(s["phase"] for s in result["samples"]):
            rows=[s for s in result["samples"] if s["phase"]==phase]
            result["metrics"][phase]={}
            for metric in ("pss_mib","cpu_one_core","cpu_machine","display_cpu_one_core","browser_plus_display_cpu"):
                vals=[s[metric] for s in rows if s[metric] is not None]
                result["metrics"][phase][metric]={"valid_samples":len(vals),"total_samples":len(rows),"median":statistics.median(vals) if len(vals)>=3 and len(vals)/len(rows)>=.8 else None,"min":min(vals) if vals else None,"max":max(vals) if vals else None}
        return result
def display_identity():
    wanted=os.environ.get("DISPLAY","").split(".")[0].encode()
    for proc in P("/proc").iterdir():
        if not proc.name.isdigit():continue
        try:
            if proc.stat().st_uid!=os.getuid() or (proc/"comm").read_text().strip()!="Xvfb":continue
            if wanted not in (proc/"cmdline").read_bytes().split(b"\0"):continue
            st=(proc/"stat").read_text().rsplit(")",1)[1].split()
            return int(proc.name),int(st[19])
        except (OSError,ValueError,IndexError):pass
    return None
def display_ticks(identity):
    if identity is None:return None
    try:
        pid,born=identity;st=P(f"/proc/{pid}/stat").read_text().rsplit(")",1)[1].split()
        return (int(st[11])+int(st[12]))/os.sysconf("SC_CLK_TCK") if int(st[19])==born else None
    except (OSError,ValueError,IndexError):return None
def browser_window(loc,binary):
    for pid,born in scoped_snapshot(loc)[0]:
        try:
            if P(f"/proc/{pid}/exe").resolve()==binary.resolve():
                return subprocess.check_output(["xdotool","search","--onlyvisible","--pid",str(pid)],text=True,timeout=5).splitlines()[-1]
        except (OSError,subprocess.SubprocessError,IndexError):pass
    raise RuntimeError("scoped browser window missing")
def pixel_witness(win):
    from PIL import ImageGrab
    fields=dict(x.split("=",1) for x in subprocess.check_output(["xdotool","getwindowgeometry","--shell",win],text=True,timeout=5).splitlines() if "=" in x)
    x,y=int(fields["X"])+350,int(fields["Y"])+300
    im=ImageGrab.grab(bbox=(x,y,x+280,y+160)).convert("RGB");colors=len(set(im.getdata()))
    if colors<32:raise RuntimeError("blank or uniform video crop")
    return {"sha256":hashlib.sha256(im.tobytes()).hexdigest(),"colors":colors,"size":im.size}
def audio_receipt(path):
    samples=array.array("h");raw=path.read_bytes();samples.frombytes(raw[:len(raw)//2*2])
    if os.sys.byteorder!="little":samples.byteswap()
    bins=[samples[i:i+4800] for i in range(48000,len(samples)-52800,4800)]
    active=[math.sqrt(sum(x*x for x in b)/len(b))>100 for b in bins]
    ratio=sum(active)/len(active) if active else 0;longest=gap=0
    for ok in active:
        gap=0 if ok else gap+1;longest=max(longest,gap)
    return {"seconds":len(samples)/48000,"active_bin_fraction":ratio,"longest_silent_ms":longest*100,"passed":len(samples)>=58*48000 and ratio>=.99 and longest<=2,"scope":"virtual PulseAudio monitor, not physical audio"}
def trace_receipt(path):
    factories=set();caps=set();fallback=False
    with path.open(errors="replace") as stream:
        for line in stream:
            if "Disabling hardware-accelerated rendering per user request" in line:fallback=True
            if "GST_ELEMENT_FACTORY" in line and "creating element" in line:
                m=re.search(r'creating element ["\x27]([a-zA-Z0-9_-]{1,80})["\x27]',line)
                if m:factories.add(m[1])
            if "video/x-raw" in line and ("set_caps" in line or "set caps" in line or "caps changed" in line.lower()):
                match=re.search(r'video/x-raw(?:\([a-zA-Z0-9:_-]+\))?',line)
                fmt=re.search(r'format=\(string\)([A-Za-z0-9_-]+)',line)
                w=re.search(r'width=\(int\)(\d+)',line);h=re.search(r'height=\(int\)(\d+)',line)
                if match and fmt and w and h:caps.add((match[0],fmt[1],int(w[1]),int(h[1])))
    return {"fallback_log_seen":fallback,"created_factories":sorted(factories),"caps_set_log_matches":sorted(caps),"active_decoder":None,"scope":"factory creation/caps logs only; active decoder not inferred; trace timings excluded"}
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--aether",default="./aether");ap.add_argument("--diagnostics-only",action="store_true");ap.add_argument("--qualities",nargs="+",choices=QUALITIES,default=list(QUALITIES));ap.add_argument("--baseline");ap.add_argument("--trace",action="store_true");ap.add_argument("--codec",choices=("h264","vp9","av1"),default="h264");ap.add_argument("--repeats",type=int,choices=(1,2,3,5),default=1);ap.add_argument("--output",default="weightless-media.json");args=ap.parse_args()
    report={"schema":1,"environment":capabilities(),"trials":[],"fixtures":{},"aether":command_output([args.aether,"--version"])}
    out=P(args.output)
    def save():out.write_text(json.dumps(report,indent=2)+"\n")
    save()
    if args.diagnostics_only:return 0
    if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ or not os.environ.get("DISPLAY"):ap.error("ordinary user, sandbox and X11 session required")
    if not scope_available():ap.error("dedicated user scope required")
    if any(not shutil.which(x) for x in ("ffmpeg","ffprobe","xdotool","parec")):ap.error("optional diagnostic tools unavailable; no automatic installation")
    with tempfile.TemporaryDirectory(prefix="aether-video-") as d:
        for quality in args.qualities:
            clip=P(d)/(quality+(".mp4" if args.codec=="h264" else ".webm"));report["fixtures"][quality]=make_clip(clip,quality,args.codec);report["fixtures"][quality]["sha256"]=hashlib.sha256(clip.read_bytes()).hexdigest();save()
            for repeat in range(args.repeats):
                cases=[(P(args.baseline).resolve(),True),(P(args.aether).resolve(),False)] if args.baseline else [(P(args.aether).resolve(),False)]
                if repeat%2:cases.reverse()
                for binary,baseline in cases:
                    row=trial(binary,clip,quality,True,True,baseline,args.codec,args.trace);row["repeat"]=repeat+1;report["trials"].append(row);save()
                    print(quality,args.codec,row["source"],repeat+1,row["status"],row.get("error",""),json.dumps(row["metrics"]),flush=True)
                if any(x["status"]!="passed" for x in report["trials"][-len(cases):]):return 1
    return int(any(t["status"]!="passed" for t in report["trials"]))
if __name__=="__main__":raise SystemExit(main())
