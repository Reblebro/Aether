#!/usr/bin/env python3
"""Synthetic streaming attribution, X11 root-pixel witness + trusted keyboard.
Not a real ChatGPT workload or physical monitor FPS benchmark. No user data,
external provider, sandbox overrides, or installation changes.
"""
import argparse,hashlib,http.server,json,os,pathlib,random,signal,statistics,subprocess,tempfile,threading,time,urllib.parse
from Xlib import X,display
from PIL import Image
import importlib.util
P=pathlib.Path
spec=importlib.util.spec_from_file_location("velocity_attribution",P(__file__).with_name("velocity-attribution.py"))
attr=importlib.util.module_from_spec(spec);spec.loader.exec_module(attr)
HTML=P(__file__).with_name("velocity-stream-page.html").read_bytes()
class Server(http.server.ThreadingHTTPServer):
    daemon_threads=True
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*a):pass
    def do_GET(self):
        if urllib.parse.urlsplit(self.path).path!="/stream":
            self.send_error(404);return
        self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8")
        self.send_header("Cache-Control","no-store");self.send_header("Content-Security-Policy","default-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'")
        self.send_header("Content-Length",str(len(HTML)));self.end_headers();self.wfile.write(HTML)
    def do_POST(self):
        try:
            n=int(self.headers["Content-Length"])
            if self.path!="/receipt" or not 0<n<2*1024*1024:raise ValueError("invalid receipt")
            row=json.loads(self.rfile.read(n))
            if row["kind"] not in ("ready","start","done"):raise ValueError("invalid kind")
            with self.server.lock:self.server.rows.append((time.monotonic(),row))
            self.send_response(204);self.end_headers()
        except (ValueError,KeyError,TypeError):self.send_error(400)
def wait(server,kind,proc,timeout=45):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        if proc.poll() is not None:raise RuntimeError("browser exited: "+str(proc.returncode))
        with server.lock:
            for t,row in server.rows:
                if row["kind"]==kind:return t,row
        time.sleep(.02)
    raise RuntimeError("missing "+kind)
def x(*args):
    return subprocess.check_output(["xdotool",*map(str,args)],text=True,timeout=10).strip()
def image(root,x,y,w,h):
    r=root.get_image(x,y,w,h,X.ZPixmap,0xffffffff)
    if r is None or len(r.data)!=w*h*4:raise RuntimeError("unsupported X11 root image format")
    return Image.frombytes("RGB",(w,h),r.data,"raw","BGRX")
def locate(root):
    g=root.get_geometry();im=image(root,0,0,g.width,g.height)
    raw=im.tobytes();needle=bytes((17,221,153))*12;idx=raw.find(needle)
    if idx<0 or idx%3:raise RuntimeError("visible marker anchor missing")
    pixel=idx//3;xx=pixel%g.width;yy=pixel//g.width
    if xx+64>g.width or yy+16>g.height:raise RuntimeError("invalid marker coordinates")
    # The first row of the marker must have a full 16px sentinel.
    if im.getpixel((xx+8,yy+8))!=(17,221,153):raise RuntimeError("marker not rectangular")
    return xx,yy
def decode(rgb):
    digits=[round((v-32)/12) for v in rgb]
    if any(n<0 or n>15 or abs(v-(32+n*12))>2 for n,v in zip(digits,rgb)):return None
    return digits[0]+16*digits[1]+256*digits[2]
def read(root,xy):
    im=image(root,*xy,64,16)
    if im.getpixel((8,8))!=(17,221,153):return None
    values=tuple(decode(im.getpixel((i*16+8,8))) for i in (1,2,3))
    return values if None not in values else None
def stats(v):
    if not v:return None
    s=sorted(v)
    def q(p):return round(s[min(len(s)-1,int((len(s)-1)*p+.5))],3)
    return {"n":len(s),"median":q(.5),"p95":q(.95),"p99":q(.99),"max":round(s[-1],3)}
def expected(n):
    return "".join(f"token{i:04d}"+("\n" if i%8==7 else " ") for i in range(n))
def run(binary,count,mode,variant,effects,tokens,display_root):
    server=Server(("127.0.0.1",0),Handler);server.rows=[];server.lock=threading.Lock()
    threading.Thread(target=server.serve_forever,daemon=True).start()
    url=f"http://127.0.0.1:{server.server_port}/stream?count={count}&tokens={tokens}&variant={variant}&effects={int(effects)}"
    result={"count":count,"mode":mode,"variant":variant,"effects":effects,"tokens":tokens}
    with tempfile.TemporaryDirectory(prefix="aether-velocity-") as tmp:
        env=dict(os.environ,HOME=tmp,NO_AT_BRIDGE="1",GDK_BACKEND="x11")
        for k in ("DATA","CACHE","STATE","CONFIG"):env["XDG_"+k+"_HOME"]=str(P(tmp)/k.lower())
        # Disable neither sandbox nor acceleration using environment variables.
        if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in env:raise RuntimeError("unsafe environment")
        logfile=P(tmp)/"stderr"
        with logfile.open("wb") as err:
            # Existing flags explicitly select per-view policy, not site injection.
            args=[binary,"--renderer-report","--scheduler-report"]
            if mode=="software":args.extend(["--software-rendering","--open",url])
            elif mode=="media":args.extend(["--open-media",url])
            else:args.extend(["--open",url])
            proc=subprocess.Popen(args,env=env,start_new_session=True,stdout=subprocess.DEVNULL,stderr=err)
            try:
                _,ready=wait(server,"ready",proc,60);result["ready"]=ready
                if ready["dpr"]!=1:raise RuntimeError("fixture requires matched DPR=1")
                # Locate real visible content, not just DOM rAF callbacks.
                end=time.monotonic()+10
                while True:
                    try:xy=locate(display_root);break
                    except RuntimeError:
                        if time.monotonic()>end:raise
                        time.sleep(.1)
                origin=(xy[0]-ready["probe"]["x"],xy[1]-ready["probe"]["y"])
                button=ready["button"]
                x("mousemove",round(origin[0]+button["x"]+button["w"]/2),round(origin[1]+button["y"]+button["h"]/2),"click",1)
                start,_=wait(server,"start",proc,10);result["origin"]=origin
                a=attr.Attribution(proc.pid);last_sample=start;last_mem=start
                prev=None;last_frame=None;last_token=None;frame_intervals=[];token_intervals=[];input_latency=[];samples=0;invalid=0;sent=0;pending={};next_key=start+.5;end=start+max(45,tokens*.15)
                while time.monotonic()<end:
                    now=time.monotonic()
                    if proc.poll() is not None:raise RuntimeError("browser exited during stream")
                    # One real key at a time. Timestamp is host dispatch, not
                    # OS input-device interrupt. No untrusted synthetic DOM input.
                    if now>=next_key and sent<8 and not pending:
                        sent+=1;pending[sent]=time.monotonic();x("key","--clearmodifiers","a");next_key=now+.6
                    v=read(display_root,xy);now=time.monotonic();samples+=1
                    if v is None:invalid+=1
                    else:
                        if prev is None or v[0]!=prev[0]:
                            if last_token is not None:token_intervals.append((now-last_token)*1000)
                            last_token=now
                        if prev is None or v[1]!=prev[1]:
                            if last_frame is not None:frame_intervals.append((now-last_frame)*1000)
                            last_frame=now
                        for n,t in list(pending.items()):
                            if v[2]>=n:input_latency.append((now-t)*1000);del pending[n]
                        prev=v
                    if now-last_sample>=.5:
                        mem=now-last_mem>=1
                        a.sample(mem);last_sample=now
                        if mem:last_mem=now
                    with server.lock:
                        done=next((row for _,row in server.rows if row["kind"]=="done"),None)
                    if done is not None and prev is not None and prev[0]==tokens:break
                    time.sleep(.012)
                a.sample(True)
                result.update({"attribution":a.receipt(),"screen_samples":samples,"invalid_screen_samples":invalid,"visible_frame_change_intervals_ms":stats(frame_intervals),"visible_token_change_intervals_ms":stats(token_intervals),"observed_frame_changes":len(frame_intervals),"input_to_visible_marker_ms":stats(input_latency),"keys_sent":sent,"keys_unobserved":len(pending),"final_marker":prev})
                if done is None:raise RuntimeError("stream completion timeout")
                result.update({"completion_ms":done["elapsed_ms"],"exact_output":done["output"]==expected(tokens),"exact_trusted_input":done["input"]=="a"*sent and done["trusted"]==sent and done["untrusted"]==0,"js_token_intervals_ms":stats(done["intervals"]),"raf_callback_intervals_ms":stats(done["rafIntervals"]),"long_task_supported":done["longTaskSupported"],"long_tasks_ms":stats(done["longTasks"]),"final_nodes":done["nodes"]})
                result["valid"]=bool(result["exact_output"] and result["exact_trusted_input"] and not pending and prev and prev[0]==tokens and invalid==0)
            except (RuntimeError,subprocess.SubprocessError,OSError) as e:
                result["valid"]=False;result["error"]=str(e)
            finally:
                # Normal window-manager close records scheduler counters where possible.
                if proc.poll() is None:
                    try:x("key","--clearmodifiers","alt+F4");proc.wait(3)
                    except (subprocess.SubprocessError,OSError):pass
                try:os.killpg(proc.pid,signal.SIGTERM)
                except ProcessLookupError:pass
                try:proc.wait(5)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid,signal.SIGKILL);proc.wait()
        result["engine_receipts"]=[l for l in logfile.read_text(errors="replace").splitlines() if l.startswith(("AETHER_RENDER ","AETHER_SCHED ","AETHER_VELOCITY "))]
    server.shutdown();server.server_close()
    return result
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--binary",required=True);p.add_argument("--report",required=True);p.add_argument("--tokens",type=int,default=160);p.add_argument("--quick",action="store_true");args=p.parse_args()
    if not 40<=args.tokens<=1000:p.error("tokens outside fixture bounds")
    binary=str(P(args.binary).resolve());d=display.Display();root=d.screen().root
    cases=[(n,m,"grow",True) for n in (30,1500,5000) for m in ("default","software")]
    if not args.quick:cases.extend([(1500,"default","grow",False),(1500,"default","rebuild",True),(1500,"default","fixed",True)])
    random.Random(42).shuffle(cases)
    report={"binary_sha256":hashlib.sha256(P(binary).read_bytes()).hexdigest(),"fixture_sha256":hashlib.sha256(HTML).hexdigest(),"scope":"one synthetic active generation, no real ChatGPT. X11 sampled pixel changes are not physical presented FPS. Fixed variant is diagnostic only, not a rendering optimization. No valid matched speedup claim from one run per cell.","trials":[]}
    for case in cases:
        row=run(binary,*case,args.tokens,root);report["trials"].append(row)
        P(args.report).write_text(json.dumps(report,indent=2)+"\n")
        print(json.dumps({k:v for k,v in row.items() if k not in ("attribution","ready","engine_receipts")}),flush=True)
    d.close()
    if not all(r["valid"] for r in report["trials"]):raise SystemExit("incomplete/invalid fixture trials; retain evidence, no performance claim")
if __name__=="__main__":main()
