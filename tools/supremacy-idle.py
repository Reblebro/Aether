#!/usr/bin/env python3
"""Installed exact binaries, five loaded local pages, real helper cadence.
No network check is due within the 75-second sampled interval; no test-only changes."""
import http.server,json,os,pathlib,shutil,subprocess,sys,tempfile,threading,time,statistics,hashlib
from photon_accounting import scope_available,scope_path,scoped_snapshot,scope_sample,display_identity,display_cpu,own_cpu
P=pathlib.Path;SOURCE=P(__file__).resolve().parents[1]
class Fixture(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        path=self.path.split("?")[0]
        if path.startswith("/beat/"):
            with self.server.lock:self.server.beats.setdefault(path[6:],[]).append(time.monotonic())
            body=b"ok";kind="text/plain"
        else:
            name=path[1:]
            assert name in ("text","form","document","worker","search")
            text="<p>Independent live content and input.</p>"*({"text":1500,"form":30,"document":150,"worker":30,"search":30}[name])
            body=("<!doctype html><meta charset=utf-8><title>"+name+"</title><textarea></textarea>"+text+"<script>let n=0;function beat(){fetch('/beat/"+name+"?n='+(++n))}beat();setInterval(beat,5000)</script>").encode();kind="text/html"
        self.send_response(200);self.send_header("Content-Type",kind);self.send_header("Content-Length",str(len(body)));self.end_headers()
        try:self.wfile.write(body)
        except BrokenPipeError:pass
def trial(binary,label,server):
    with tempfile.TemporaryDirectory(prefix="aether-idle-") as d:
        home=P(d);root=home/".local/share/aether";root.mkdir(mode=0o700,parents=True);dest=root/"aether";shutil.copyfile(binary,dest);dest.chmod(0o700)
        for n in ("update_aether.py","managed_activation.py","preview_channel.py"):
            shutil.copyfile(SOURCE/n,root/n);(root/n).chmod(0o600)
        env=dict(os.environ,HOME=d,NO_AT_BRIDGE="1")
        for k in ("DATA","CACHE","STATE","CONFIG"):env["XDG_"+k+"_HOME"]=str(home/k.lower())
        base=f"http://127.0.0.1:{server.server_port}/"
        unit="aether-idle-"+os.urandom(6).hex()+".scope";log=home/"browser.log"
        with server.lock:server.beats={}
        report={"arm":label,"sha256":hashlib.sha256(binary.read_bytes()).hexdigest(),"status":"failed","samples":[]}
        observer=own_cpu();display=display_identity()
        with log.open("wb") as stream:
            proc=subprocess.Popen(["systemd-run","--user","--scope","--quiet","--unit="+unit,"--property=CPUAccounting=yes",str(dest),"--renderer-report","--scheduler-report","--software-rendering","--open",base+"text","--open-tab",base+"form","--open-tab",base+"document","--open-tab",base+"worker","--open-tab",base+"search"],env=env,stdout=stream,stderr=stream)
            try:
                deadline=time.monotonic()+35;loc=None
                while time.monotonic()<deadline:
                    loc=loc or scope_path(unit)
                    with server.lock:ready=len(server.beats)==5
                    if ready and loc:break
                    if proc.poll() is not None:raise RuntimeError("browser exited")
                    time.sleep(.2)
                else:raise RuntimeError("scope or five live pages missing")
                # Warm-up, but sample includes the real 60s legacy probe.
                time.sleep(5);start=time.monotonic();cpu0,mem0=scope_sample(loc,{},proc.pid);disp0=display_cpu(display)
                assert cpu0 is not None
                while time.monotonic()-start<75:
                    if proc.poll() is not None:raise RuntimeError("browser exited")
                    _,pss,missing,_,detail=scoped_snapshot(loc)
                    cpu,mem=scope_sample(loc,{},proc.pid)
                    report["samples"].append({"seconds":time.monotonic()-start,"cpu_seconds":cpu,"pss_mib":pss,"missing_pss":missing,"cgroup_memory_mib":mem,"roles":[x["role"] for x in detail]})
                    time.sleep(5)
                cpu1,_=scope_sample(loc,{},proc.pid);disp1=display_cpu(display);elapsed=time.monotonic()-start
                assert cpu1 is not None and cpu1>=cpu0
                with server.lock:counts={k:sum(t>=start for t in v) for k,v in server.beats.items()}
                assert len(counts)==5 and min(counts.values())>=3,counts
                lines=log.read_text(errors="replace").splitlines()
                labels=[l for l in lines if l.startswith("AETHER_UPDATE ")]
                work=[l for l in lines if l.startswith("AETHER_UPDATE_WORK ")]
                valid=[s["pss_mib"] for s in report["samples"] if s["pss_mib"] is not None]
                report.update(status="passed",elapsed_seconds=elapsed,browser_cpu_seconds=cpu1-cpu0,browser_cpu_percent_one_core=100*(cpu1-cpu0)/elapsed,display_cpu_seconds=disp1-disp0 if disp0 is not None and disp1 is not None else None,pss_mib_median=statistics.median(valid) if valid else None,pss_valid=len(valid),heartbeat_counts=counts,update_labels=labels,update_work=work,observer_cpu_seconds=own_cpu()-observer)
            finally:
                subprocess.run(["systemctl","--user","stop",unit],timeout=15,check=False,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
                try:proc.wait(10)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()
        return report
def main():
    if not scope_available():raise RuntimeError("dedicated user cgroup unavailable")
    old,new=map(lambda x:P(x).resolve(),sys.argv[1:3]);index=int(sys.argv[3])
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Fixture);server.beats={};server.lock=threading.Lock()
    threading.Thread(target=server.serve_forever,daemon=True).start()
    result={"pair":index,"scope":"browser cgroup incl helper process churn; Xvfb separately; fresh isolated installed profiles; five loaded text/form pages; no actual media; 75s measured idle; observer separate","trials":[]}
    try:
        order=[(old,"0.3.14"),(new,"0.3.15")]
        if index%2:order.reverse()
        for binary,label in order:
            t=trial(binary,label,server);result["trials"].append(t)
            P("idle-pair.json").write_text(json.dumps(result,indent=2))
            print(json.dumps({k:v for k,v in t.items() if k!="samples"}),flush=True)
        a,b=sorted(result["trials"],key=lambda t:t["arm"])
        assert len(a["update_labels"])>=2 and len(b["update_work"])==1,(a["update_labels"],b["update_work"])
        print("PASS event-driven helper launches reduced in installed idle witness",flush=True)
    finally:server.shutdown();server.server_close()
if __name__=="__main__":main()
