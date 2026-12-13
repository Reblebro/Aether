#!/usr/bin/env python3
"""Local sign-in-shaped popup regression. No real identity provider or credentials."""
import http.server
import os
import pathlib
import subprocess
import tempfile
import threading
import time

def main():
    version = subprocess.check_output(['./aether','--version'],text=True).strip().split()[-1]
    events = set()
    lock = threading.Lock()
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_): pass
        def do_GET(self):
            path = self.path.split("?",1)[0]
            if path in ("/ready","/complete","/unexpected","/popup-ready"):
                with lock: events.add(path)
                self.send_response(204); self.end_headers(); return
            if path == "/":
                if ("Aether/"+version) in self.headers.get("User-Agent",""):
                    with lock: events.add("/identified")
                body = f"""<!doctype html><meta charset=utf-8><title>Local opener fixture</title>
<style>html,body{{margin:0;height:100%}}button{{position:absolute;inset:10%;width:80%;height:80%;font:32px sans-serif}}</style>
<button id="open">Open local sign-in fixture</button>
<script>
const identityOrigin={("http://127.0.0.1:"+str(identity.server_port))!r};
document.getElementById('open').onclick=()=>window.open(identityOrigin+'/authorize','aether-fixture','popup');
addEventListener('message',e=>{{
 if(e.origin!==identityOrigin||e.data!=='fixture-complete')return;
 document.title='AETHER-OPENER-OK';fetch('/complete');
}});
setTimeout(()=>{{window.open('/unexpected');fetch('/ready')}},300);
</script>"""
            elif path == "/authorize":
                origin="http://127.0.0.1:"+str(site.server_port)
                body=f"""<!doctype html><title>Local identity fixture</title>
<script>
document.cookie='aether_fixture=ok; SameSite=Lax; path=/';
if(window.opener && document.cookie.includes('aether_fixture=ok')) {{
 fetch('/popup-ready');
 setTimeout(()=>{{window.opener.postMessage('fixture-complete',{origin!r});window.close()}},500);
}}
</script>"""
            else:
                self.send_error(404); return
            payload=body.encode()
            self.send_response(200)
            self.send_header("Content-Type","text/html; charset=utf-8")
            self.send_header("Cache-Control","no-store")
            self.send_header("Content-Length",str(len(payload)))
            self.end_headers();self.wfile.write(payload)
    site=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler)
    identity=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler)
    for server in (site,identity):
        threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="aether-popup-") as tmp:
            env=os.environ.copy()
            for key in ("DATA","STATE","CACHE","CONFIG"):
                env["XDG_"+key+"_HOME"]=str(pathlib.Path(tmp)/key.lower())
            url=f"http://127.0.0.1:{site.server_port}/"
            log=pathlib.Path(tmp)/"browser.log"
            with log.open("w") as out:
                child=subprocess.Popen(["./aether","--renderer-report","--open",url],env=env,stdout=out,stderr=out)
                try:
                    deadline=time.monotonic()+35
                    while time.monotonic()<deadline:
                        with lock: ready="/ready" in events
                        if ready: break
                        if child.poll() is not None: raise RuntimeError("Aether exited")
                        time.sleep(.1)
                    else: raise RuntimeError("opener did not load")
                    windows=subprocess.check_output(["xdotool","search","--onlyvisible","--pid",str(child.pid)],text=True).split()
                    if not windows: raise RuntimeError("no visible browser window")
                    win=windows[-1]
                    subprocess.run(["xdotool","windowactivate","--sync",win],check=True)
                    geometry=subprocess.check_output(["xdotool","getwindowgeometry","--shell",win],text=True)
                    dims=dict(line.split("=",1) for line in geometry.splitlines() if "=" in line)
                    subprocess.run(["xdotool","mousemove","--window",win,str(int(dims["WIDTH"])//2),str(int(dims["HEIGHT"])//2),"click","1"],check=True)
                    deadline=time.monotonic()+25
                    while time.monotonic()<deadline:
                        with lock: done={"/popup-ready","/complete","/identified"} <= events
                        receipt=log.read_text()
                        if done and "AETHER_POPUP_READY" in receipt and "AETHER_POPUP_CLOSED" in receipt and "AETHER_POPUP_OPENER_RESTORED" in receipt:
                            with lock: assert "/unexpected" not in events
                            print("PASS real click, related popup, first-party fixture cookie, cross-origin opener message, genuine browser identity and opener address restoration")
                            return
                        if child.poll() is not None: raise RuntimeError("Aether exited")
                        time.sleep(.1)
                    raise RuntimeError("popup did not complete: "+repr(events))
                except Exception:
                    print(log.read_text()[-5000:])
                    raise
                finally:
                    if child.poll() is None:
                        child.terminate()
                        try: child.wait(timeout=5)
                        except subprocess.TimeoutExpired: child.kill();child.wait()
    finally:
        for server in (site,identity): server.shutdown();server.server_close()

if __name__=="__main__": main()
