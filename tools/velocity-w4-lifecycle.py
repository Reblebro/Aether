#!/usr/bin/env python3
"""Five-live-tab lifecycle witness, using ordinary native browser actions.
Local deterministic streaming fixture only; no authenticated pages. rAF and
handler delays are not presentation measurements. Process CPU excludes births
and exits between samples; no full-tree or GPU utilization claim.
"""
import argparse
import collections
import hashlib
import http.server
import importlib.util
import json
import os
from pathlib import Path
import secrets
import signal
import statistics
import subprocess
import tempfile
import threading
import time
import urllib.parse

PAGES = ("conversation", "document", "application", "search", "reference")
ALLOWED = (*PAGES, "neutral")
CHUNKS = 200
HISTORY = 1500

HTML = r"""<!doctype html><meta charset=utf-8><title>Velocity lifecycle</title>
<style>
body{margin:0;background:#1d1a24;color:#e7e3ef;font:15px system-ui,sans-serif}
main{max-width:850px;margin:auto;padding:20px}article{border-bottom:1px solid #4b4356;padding:12px}
pre{white-space:pre-wrap;background:#2c2635;padding:10px}strong{color:#c8b0ff}
#control{position:fixed;top:50%;left:50%;transform:translate(-50%,-50%);z-index:4;
background:#31283e;padding:12px;border:1px solid #8e78b0}
#control.active{top:8px;left:50%;transform:translateX(-50%)}
input,button{font:18px system-ui;padding:8px}
</style><main id=history></main><div id=control><button id=start>Start local streaming fixture</button><input id=typing hidden></div>
<script>
const q=new URLSearchParams(location.search), mode=q.get('mode'), cycle=q.get('cycle');
const history=document.querySelector('#history'), control=document.querySelector('#control'), input=document.querySelector('#typing');
let trusted=0, untrusted=0, delays=[],raf=[],last=0,running=false;
function send(kind,extra={}){fetch('/receipt',{method:'POST',body:JSON.stringify({page:'conversation',cycle,mode,kind,visible:document.visibilityState,...extra})}).catch(()=>{});}
for(let i=0;i<1500;i++){
 let a=document.createElement('article');
 a.innerHTML='<h3>Message '+i+'</h3><p>Wrapped Markdown <strong>bold text</strong> and ordinary text.</p><pre><code>function task'+i+'(x) { return x + '+i+'; }</code></pre><table><tr><td>value</td><td>'+i+'</td></tr></table>';
 history.append(a);
}
const answer=document.createElement('article');history.append(answer);
const output=document.createElement('div');answer.append(output);
const fixed=document.createTextNode('');if(mode==='fixed')output.append(fixed);
const expected=Array.from({length:200},(_,i)=>'Token '+i+': exact UTF-8 ☃ code() and Markdown **bold**.\n');
let initialNodes=document.getElementsByTagName('*').length;
function frame(t){if(running){if(last)raf.push(t-last);last=t;requestAnimationFrame(frame);}}
input.addEventListener('input',e=>{if(e.isTrusted){trusted++;delays.push(Math.max(0,performance.now()-e.timeStamp));}else untrusted++;});
document.addEventListener('visibilitychange',()=>send('visibility'));
document.querySelector('#start').onclick=e=>{
 if(!e.isTrusted||running)return;
 e.currentTarget.hidden=true;input.hidden=false;control.classList.add('active');input.focus();
 running=true;last=0;const began=performance.now();let i=0;
 send('started',{initialNodes});requestAnimationFrame(frame);
 const timer=setInterval(()=>{
   if(mode==='fixed')fixed.appendData(expected[i]);
   else {const line=document.createElement('span');line.textContent=expected[i];output.append(line);}
   i++;window.scrollTo(0,document.documentElement.scrollHeight);
   if(i===expected.length){
    clearInterval(timer);running=false;
    send('done',{chunks:i,exact:output.textContent===expected.join(''),elapsed_ms:performance.now()-began,
      initialNodes,finalNodes:document.getElementsByTagName('*').length,raf,delays,trusted,untrusted,
      typed:input.value,viewport:[innerWidth,innerHeight],dpr:devicePixelRatio});
   }
 },75);
};
send('ready',{initialNodes,viewport:[innerWidth,innerHeight],dpr:devicePixelRatio});
</script>"""

def require(condition, message):
    if not condition:
        raise RuntimeError(message)

def command(*args):
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT, timeout=8).strip()

class Server(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        name=urllib.parse.urlsplit(self.path).path.strip("/")
        if name not in ALLOWED:
            self.send_error(404);return
        if name=="conversation":
            body=HTML
        else:
            body=f"""<!doctype html><meta charset=utf-8><title>{name}</title><h1>{name}</h1>
            <p>Independent live page.</p><input><script>
            function emit(kind){{fetch('/receipt',{{method:'POST',body:JSON.stringify({{page:'{name}',kind,visible:document.visibilityState}})}}).catch(()=>{{}})}}
            emit('ready');document.addEventListener('visibilitychange',()=>emit('visibility'));
            </script>"""
        data=body.encode()
        self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8")
        self.send_header("Content-Length",str(len(data)));self.send_header("Cache-Control","no-store")
        self.end_headers();self.wfile.write(data)

    def do_POST(self):
        try:
            size=int(self.headers["Content-Length"])
            require(self.path=="/receipt" and 0<size<=256000,"invalid receipt")
            row=json.loads(self.rfile.read(size))
            require(row.get("page") in ALLOWED and row.get("kind") in ("ready","visibility","started","done"),"invalid receipt fields")
            with self.server.lock:
                require(len(self.server.receipts)<2000,"receipt limit")
                self.server.receipts.append(dict(row,host_time=time.monotonic()))
            self.send_response(204);self.end_headers()
        except (ValueError,KeyError,RuntimeError):
            self.send_error(400)

def load_sampler(path):
    spec=importlib.util.spec_from_file_location("velocity_sampler",path)
    mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    return mod

def proc_sample(sampler,pid,marker,known):
    # Use inherited process-tree discovery, then recheck PID birth and obtain
    # role PSS/private dirty. Never treat incomplete samples as zero.
    now,_,_,_,_=sampler.snapshot(pid,marker,known)
    known.update(now)
    data=[]
    for (p,born),ticks in now.items():
        path=Path("/proc")/str(p)
        try:
            def stat():
                return (path/"stat").read_text().rsplit(")",1)[1].split()
            t=stat()
            if int(t[19])!=born:continue
            role=(path/"comm").read_text().strip()
            mem={}
            for line in (path/"smaps_rollup").read_text().splitlines():
                k,_,v=line.partition(":")
                if k in ("Pss","Private_Dirty","Pss_Anon","Pss_File","Pss_Shmem"):
                    mem[k]=int(v.split()[0])
            fds=len(list((path/"fd").iterdir()))
            if int(stat()[19])!=born:continue
            data.append(dict(pid=p,born=born,role=role,ticks=ticks,memory_kib=mem,fds=fds))
        except (OSError,ValueError,IndexError):pass
    missing=len(now)-sum("Pss" in x["memory_kib"] for x in data)
    roles=collections.Counter()
    for x in data:
        if "Pss" in x["memory_kib"]:roles[x["role"]]+=x["memory_kib"]["Pss"]
    return dict(time=time.monotonic(),processes=data,missing_pss=missing,
                pss_kib=sum(roles.values()) if not missing and data else None,
                role_pss_kib=dict(roles),expected_processes=len(now))

def summarize(rows):
    good=[r for r in rows if r["pss_kib"] is not None]
    roles=sorted({k for r in good for k in r["role_pss_kib"]})
    cpu=[]
    for a,b in zip(rows,rows[1:]):
        x={(p["pid"],p["born"]):p["ticks"] for p in a["processes"]}
        y={(p["pid"],p["born"]):p["ticks"] for p in b["processes"]}
        if x and x.keys()==y.keys() and a["expected_processes"]==len(x) and b["expected_processes"]==len(y) and all(y[k]>=x[k] for k in x):
            cpu.append(sum(y[k]-x[k] for k in x)/os.sysconf("SC_CLK_TCK")/(b["time"]-a["time"])*100)
    return dict(samples=len(rows),complete_pss=len(good),median_pss_mib=statistics.median(r["pss_kib"] for r in good)/1024 if good else None,
                role_pss_mib={k:statistics.median(r["role_pss_kib"].get(k,0) for r in good)/1024 for k in roles},
                median_private_dirty_mib=statistics.median(sum(p["memory_kib"]["Private_Dirty"] for p in r["processes"]) for r in good if all("Private_Dirty" in p["memory_kib"] for p in r["processes"]))/1024 if any(all("Private_Dirty" in p["memory_kib"] for p in r["processes"]) for r in good) else None,
                stable_identity_cpu_intervals=len(cpu),median_cpu_one_core=statistics.median(cpu) if cpu else None)

def trial(binary,sampler,mode,cycles):
    result=dict(mode=mode,status="failed",samples=[],cycles=[])
    with tempfile.TemporaryDirectory(prefix="velocity-w4-") as tmp:
        root=Path(tmp)
        server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Server)
        server.lock=threading.Lock();server.receipts=[]
        threading.Thread(target=server.serve_forever,daemon=True).start()
        base=f"http://127.0.0.1:{server.server_port}/"
        token=secrets.token_hex(16);marker=("AETHER_BENCH_TOKEN="+token).encode()
        env=dict(os.environ,HOME=str(root),NO_AT_BRIDGE="1",AETHER_BENCH_TOKEN=token)
        for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(root/k.lower())
        def url(c):return base+f"conversation?mode={mode}&cycle={c}"
        cmd=[str(binary),"--open",url(1)]
        for page in PAGES[1:]:cmd+=["--open-tab",base+page]
        known=set()
        with (root/"browser.log").open("wb") as log:
            p=subprocess.Popen(cmd,env=env,start_new_session=True,stdout=log,stderr=log)
            def receipts():
                with server.lock:return list(server.receipts)
            def wait(fn,label,timeout=30):
                end=time.monotonic()+timeout
                while time.monotonic()<end:
                    value=fn()
                    if value:return value
                    require(p.poll() is None,"browser exited: "+label)
                    time.sleep(.1)
                raise RuntimeError("deadline: "+label)
            def event(c,kind):
                return next((r for r in reversed(receipts()) if r.get("cycle")==str(c) and r["kind"]==kind),None)
            def visible():
                states={}
                for r in receipts():states[(r["page"],r.get("cycle"))]=r["visible"]
                return states
            def sample(phase,c):
                row=proc_sample(sampler,p.pid,marker,known);row.update(phase=phase,cycle=c)
                result["samples"].append(row)
                require(p.poll() is None,"browser exited during sample")
            def measure(phase,c,seconds):
                end=time.monotonic()+seconds
                while time.monotonic()<end:
                    sample(phase,c);time.sleep(min(1,max(0,end-time.monotonic())))
            def x(*args):return command("xdotool",*args)
            def windows():
                out=subprocess.run(["xdotool","search","--onlyvisible","--pid",str(p.pid)],capture_output=True,text=True,timeout=5)
                found=[]
                for wid in out.stdout.splitlines():
                    try:
                        geo=dict(a.split("=",1) for a in x("getwindowgeometry","--shell",wid).splitlines() if "=" in a)
                        found.append((wid,int(geo["WIDTH"]),int(geo["HEIGHT"])))
                    except (ValueError,KeyError,subprocess.SubprocessError):pass
                return found
            def main_window():
                big=[(w*h,i) for i,w,h in windows() if w>=800 and h>=400]
                return max(big)[1] if big else None
            checkpoint=root/"state/seth-browser-v0.2/open-tabs-v2.txt"
            def tab_urls():
                try:return checkpoint.read_text().splitlines()[1:]
                except OSError:return []
            def close_live():
                x("key","ctrl+w")
                modal=wait(lambda:next(((i,w,h) for i,w,h in windows() if i!=win and 180<=w<800 and 70<=h<400),None),"native close confirmation",8)
                wid,w,h=modal
                x("windowactivate","--sync",wid)
                # The isolated fixture owns the only live-tab confirmation.
                # GTK's OK/Cancel dialog uses _OK on this English X11 runner.
                x("key","alt+o")
                end=time.monotonic()+2
                while time.monotonic()<end:
                    if not any(i==wid for i,_,_ in windows()):break
                    time.sleep(.1)
                else:
                    # Native GTK action area, rightmost button is OK in the
                    # runner's default GTK theme; never used outside fixture.
                    x("mousemove","--window",wid,str(w-45),str(h-24),"click","1")
                wait(lambda:len(tab_urls())==4 and set(tab_urls())=={base+name for name in PAGES[1:]},"four exact persisted tabs after close",12)
            try:
                wait(lambda:set(r["page"] for r in receipts() if r["kind"]=="ready")>=set(PAGES),"five live pages")
                win=wait(main_window,"main window")
                x("windowactivate","--sync",win)
                for c in range(1,cycles+1):
                    wait(lambda:event(c,"ready"),"conversation ready")
                    for _ in range(5):
                        if visible().get(("conversation",str(c)))=="visible":break
                        x("key","ctrl+Tab");time.sleep(.5)
                    require(visible().get(("conversation",str(c)))=="visible","conversation not selected")
                    measure("idle_five",c,8)
                    # Fixed-center start control; native browser window bounds,
                    # no page scripting from host. Account for top chrome by
                    # using reported content height in actual window geometry.
                    geo=dict(s.split("=",1) for s in x("getwindowgeometry","--shell",win).splitlines() if "=" in s)
                    width,height=int(geo["WIDTH"]),int(geo["HEIGHT"])
                    vp=event(c,"ready")["viewport"]
                    dpr=event(c,"ready")["dpr"]
                    x("mousemove","--window",win,str(width//2),str(round(height-vp[1]*dpr/2)),"click","1")
                    wait(lambda:event(c,"started"),"trusted fixture start",10)
                    end=time.monotonic()+60;sent=0
                    while time.monotonic()<end and not event(c,"done"):
                        x("key","a");sent+=1
                        sample("active_stream",c);time.sleep(1)
                    done=wait(lambda:event(c,"done"),"complete output",3)
                    require(done["chunks"]==CHUNKS and done["exact"] is True,"stream content lost")
                    require(done["trusted"]>=3 and done["untrusted"]==0 and done["typed"]=="a"*done["trusted"],"trusted input witness absent or text changed")
                    require(done["finalNodes"]-done["initialNodes"]==(CHUNKS if mode=="growing" else 0),"wrong DOM control")
                    measure("post_generation",c,10)
                    if c==2:
                        x("key","ctrl+l");x("type","--clearmodifiers",base+"neutral");x("key","Return")
                        wait(lambda:any(r["page"]=="neutral" and r["kind"]=="ready" for r in receipts()),"real navigation after streaming")
                        measure("navigated_five",c,10)
                    close_live()
                    wait(lambda:any(v=="visible" and k[0] in PAGES[1:] for k,v in visible().items()),"other page visible after close",12)
                    measure("closed_four",c,12)
                    result["cycles"].append(dict(cycle=c,input_commands=sent,receipt=done,phases={phase:summarize([r for r in result["samples"] if r["cycle"]==c and r["phase"]==phase]) for phase in ("idle_five","active_stream","post_generation","navigated_five","closed_four")}))
                    print(json.dumps(dict(mode=mode,cycle=c,elapsed_ms=done["elapsed_ms"],trusted=done["trusted"],phases=result["cycles"][-1]["phases"])),flush=True)
                    if c<cycles:
                        x("key","ctrl+t","ctrl+l");x("type","--clearmodifiers",url(c+1));x("key","Return")
                result["status"]="passed"
            except (OSError,ValueError,RuntimeError,subprocess.SubprocessError,IndexError) as exc:
                result["error"]=str(exc)
                result["persisted_tabs_at_failure"]=tab_urls()
                result["windows_at_failure"]=windows() if p.poll() is None else []
            finally:
                result["receipts"]=receipts()
                try:os.killpg(p.pid,signal.SIGTERM)
                except ProcessLookupError:pass
                try:p.wait(8)
                except subprocess.TimeoutExpired:os.killpg(p.pid,signal.SIGKILL);p.wait()
                server.shutdown();server.server_close()
        if result["status"]!="passed":result["log_tail"]=(root/"browser.log").read_text(errors="replace")[-2000:]
    return result

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--binary",type=Path,required=True)
    ap.add_argument("--sampler",type=Path,required=True)
    ap.add_argument("--output",type=Path,required=True)
    ap.add_argument("--cycles",type=int,choices=(1,2),default=2)
    a=ap.parse_args()
    require(os.getuid()!=0 and os.environ.get("DISPLAY") and "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" not in os.environ,"ordinary sandboxed X11 user required")
    b=a.binary.resolve(strict=True)
    with b.open("rb") as f:sha=hashlib.file_digest(f,"sha256").hexdigest()
    report=dict(schema=1,binary_sha256=sha,version=command(str(b),"--version"),history_messages=HISTORY,
                scope="synthetic local five-tab lifecycle; rAF and event handler delays are not presented FPS/latency; no authenticated ChatGPT or physical GPU claim",
                webkit=command("dpkg-query","-W","libwebkit2gtk-4.1-0"),trials=[])
    sampler=load_sampler(a.sampler.resolve())
    for mode in ("fixed","growing"):
        report["trials"].append(trial(b,sampler,mode,a.cycles))
        a.output.write_text(json.dumps(report,indent=2)+"\n")
    return int(any(r["status"]!="passed" for r in report["trials"]))

if __name__=="__main__":raise SystemExit(main())
