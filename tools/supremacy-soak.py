#!/usr/bin/env python3
"""Thirty-minute exact binary mixed-live soak, local fixtures only.
Real video and five live pages, trusted tab switching and input; no external logins.
The soak measures frame callbacks/counters, not physical presentation or audio."""
import importlib.util,http.server,json,os,pathlib,subprocess,sys,tempfile,threading,time,statistics,hashlib,secrets
from photon_accounting import scope_available,scope_path,scope_sample,scoped_snapshot,display_identity,display_cpu,own_cpu
P=pathlib.Path
spec=importlib.util.spec_from_file_location("media_fixture",P(__file__).with_name("weightless-media.py"))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
m.MEDIA=m.MEDIA.replace('<video id=v controls','<video id=v loop controls').replace("let waits=0, seeks=0;","let waits=0, seeks=0, callbackCount=0;let generation=crypto.randomUUID();if(v.requestVideoFrameCallback){function cb(){callbackCount++;v.requestVideoFrameCallback(cb)}v.requestVideoFrameCallback(cb)}").replace("page:'media',kind,","page:'media',kind,generation,callbackCount,")
original=m.page
def page(kind):
    s=original(kind)
    if kind=="conversation":
        # Actual full DOM, not virtualized or shortened content.
        extra="".join(f"<article><h3>Message {i}</h3><p>Wrapped conversation text <strong>with formatting</strong></p><pre>function f{i}(n) {{ return n * {i+1}; }}</pre><table><tr><td>Memory</td><td>{i%97}</td></tr></table></article>" for i in range(1500,5000))
        s=s.replace("<script>\n    let page=",extra+"<script>\n    let page=")
    s=s.replace("let page="+json.dumps(kind)+";","let page="+json.dumps(kind)+";let generation=crypto.randomUUID();")
    s=s.replace("{page,kind,visible:","{page,kind,generation,visible:")
    s=s.replace("receipt('ready');","receipt('ready');setInterval(()=>receipt('heartbeat'),5000);")
    if kind=="conversation":
        s=s.replace("receipt('ready');","receipt('ready');setInterval(()=>{let a=document.createElement('article');a.textContent='Dynamic message '+Date.now();document.body.append(a)},20000);")
    if kind=="search":
        s=s.replace("receipt('ready');","document.querySelector('input').addEventListener('input',e=>{if(e.isTrusted)receipt('trusted-input')});receipt('ready');")
    return s
m.page=page
def x(*args):return subprocess.check_output(["xdotool",*args],text=True,timeout=8).strip()
def main():
    binary=P(sys.argv[1]).resolve();assert os.getuid()!=0 and scope_available()
    report={"status":"incomplete","duration_target_seconds":1800,"binary_sha256":hashlib.sha256(binary.read_bytes()).hexdigest(),"samples":[],"coverage":"five simultaneously live pages, looped generated H264/AAC video, 5000-message dynamic DOM, trusted input and switching; no repeated download or creation/destruction claims; Xvfb hosted, no physical audio or GPU/power","switch_commands":0}
    out=P("supremacy-soak.json")
    def save():out.write_text(json.dumps(report,indent=2)+"\n")
    save()
    with tempfile.TemporaryDirectory(prefix="supremacy-soak-") as d:
      root=P(d);clip=root/"fixture.mp4";report["fixture"]=m.make_clip(clip,"720p30");report["fixture_sha256"]=hashlib.sha256(clip.read_bytes()).hexdigest();save()
      server=http.server.ThreadingHTTPServer(("127.0.0.1",0),m.Handler);server.clip=clip;server.receipts=[];server.lock=threading.Lock()
      threading.Thread(target=server.serve_forever,daemon=True).start()
      def receipts():
          with server.lock:return list(server.receipts)
      def wait(fn,seconds=30):
          end=time.monotonic()+seconds
          while time.monotonic()<end:
              value=fn(receipts())
              if value:return value
              time.sleep(.2)
          raise RuntimeError("receipt timeout")
      env=dict(os.environ,NO_AT_BRIDGE="1")
      for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(root/k.lower())
      url=f"http://127.0.0.1:{server.server_port}/";pages=["media","document","conversation","application","search"];unit="aether-soak-"+secrets.token_hex(6)+".scope"
      command=[str(binary),"--renderer-report","--scheduler-report","--open-media",url+"media","--open-tab",url+"document","--open-text-tab",url+"conversation","--open-tab",url+"application","--open-tab",url+"search"]
      with (root/"browser.log").open("wb") as log:
        proc=subprocess.Popen(["systemd-run","--user","--scope","--quiet","--unit="+unit,"--property=CPUAccounting=yes",*command],env=env,stdout=log,stderr=log)
        try:
          wait(lambda rs:set(t["page"] for t in rs if t["kind"]=="ready")>=set(pages),45)
          loc=scope_path(unit);assert loc
          _,_,_,_,detail=scoped_snapshot(loc)
          pids=[str(v["pid"]) for v in detail if v["role"]=="aether"]
          assert len(pids)==1,pids
          win=x("search","--onlyvisible","--pid",pids[0]).splitlines()[-1]
          x("windowactivate","--sync",win);x("mousemove","--window",win,"500","400","click","1")
          wait(lambda rs:any(t["kind"]=="playing" for t in rs),20)
          start=time.monotonic();display=display_identity();cpu0,_=scope_sample(loc,{},proc.pid);display0=display_cpu(display);observer=own_cpu()
          assert cpu0 is not None
          # Ten groups of five switches over 30 minutes; each page remains live.
          next_switch=start+120;cycles=0;next_sample=start
          while time.monotonic()-start<1800:
              now=time.monotonic()
              if proc.poll() is not None:raise RuntimeError("browser exited during soak")
              rs=receipts()
              if any(t["kind"] in ("error","play-error") for t in rs):raise RuntimeError("media error")
              if cycles<10 and now>=next_switch:
                  for name in pages[1:]+pages[:1]:
                      before=time.monotonic();x("key","ctrl+Tab");report["switch_commands"]+=1
                      wait(lambda r:any(t["page"]==name and t["visible"]=="visible" and t["wall"]>=before for t in r),12)
                      if name=="conversation":x("click","5");time.sleep(.5)
                      if name=="search":
                          # Real DOM input, not injected text. Input at upper part of visible page.
                          x("mousemove","--window",win,"115","285","click","1")
                          x("key","Tab");x("type","soak")
                      time.sleep(.6)
                  cycles+=1;next_switch=start+120+cycles*168
              if now>=next_sample:
                  _,pss,missing,_,detail=scoped_snapshot(loc);cpu,mem=scope_sample(loc,{},proc.pid)
                  recent={name:sum(t["page"]==name and now-30<=t["wall"] for t in rs) for name in pages}
                  last=next((t for t in reversed(rs) if t["page"]=="media"),{})
                  fd_count=0;fd_missing=0
                  for q in detail:
                      try:fd_count+=len(list(P(f"/proc/{q['pid']}/fd").iterdir()))
                      except OSError:fd_missing+=1
                  report["samples"].append({"seconds":now-start,"cpu_seconds":cpu,"pss_mib":pss,"missing_pss":missing,"cgroup_memory_mib":mem,"fds":fd_count,"fd_missing":fd_missing,"recent_receipts":recent,"media_time":last.get("time"),"media_frames":last.get("frames"),"media_dropped":last.get("dropped"),"callback_count":last.get("callbackCount"),"media_visible":last.get("visible")})
                  if now-start>60 and min(recent.values())<1:raise RuntimeError("live page heartbeat lost")
                  next_sample=now+10;save()
              time.sleep(.5)
          elapsed=time.monotonic()-start;rs=receipts();cpu1,_=scope_sample(loc,{},proc.pid);display1=display_cpu(display)
          report["elapsed_seconds"]=elapsed
          report["browser_cpu_seconds"]=cpu1-cpu0 if cpu1 is not None else None
          report["display_cpu_seconds"]=display1-display0 if display1 is not None and display0 is not None else None
          report["observer_cpu_seconds"]=own_cpu()-observer
          report["ready_counts"]={name:sum(t["page"]==name and t["kind"]=="ready" for t in rs) for name in pages}
          report["generations"]={name:len({t["generation"] for t in rs if t["page"]==name and t.get("generation")}) for name in pages}
          report["trusted_input_count"]=sum(t["kind"]=="trusted-input" for t in rs)
          report["media_callbacks"]=max((t.get("callbackCount",0) for t in rs if t["page"]=="media"),default=0)
          valid=[s for s in report["samples"] if s["pss_mib"] is not None];report["pss_valid_samples"]=len(valid)
          if len(valid)>1:
              a,b=valid[0],valid[-1];report["pss_endpoint_slope_mib_per_min"]=(b["pss_mib"]-a["pss_mib"])*60/(b["seconds"]-a["seconds"]);report["pss_mib_median"]=statistics.median(s["pss_mib"] for s in valid)
          assert elapsed>=1800 and report["switch_commands"]==50 and all(v==1 for v in report["generations"].values()) and report["media_callbacks"]>1000
          report["status"]="passed" if report["trusted_input_count"] else "partial-input-not-observed"
          print(json.dumps({k:v for k,v in report.items() if k not in ("samples","fixture")}),flush=True)
        except Exception as exc:
          report["error"]=str(exc);report["status"]="failed";raise
        finally:
          save()
          subprocess.run(["systemctl","--user","stop",unit],timeout=15,check=False,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
          try:proc.wait(10)
          except subprocess.TimeoutExpired:proc.kill();proc.wait()
          server.shutdown();server.server_close()
if __name__=="__main__":main()
