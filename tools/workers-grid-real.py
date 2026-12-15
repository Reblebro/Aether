#!/usr/bin/env python3
"""Exercise eight real WebKit views in one native window, using trusted X11 input."""
import http.server
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import time

def wait(predicate, child, log, seconds=35):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if predicate(): return
        if child.poll() is not None: break
        time.sleep(.1)
    raise RuntimeError("worker grid condition failed:\n" + log.read_text(errors="replace")[-8000:])

def x(*args):
    return subprocess.check_output(["xdotool", *args], text=True, timeout=10).strip()

def main():
    requests = []
    lock = threading.Lock()
    class Fixture(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_): pass
        def do_GET(self):
            with lock: requests.append(self.path)
            if self.path.startswith("/worker/"):
                n = int(self.path.rsplit("/", 1)[-1])
                assert 1 <= n <= 8
                body = f"""<!doctype html><title>Worker {n}</title><style>
                html,body{{margin:0;width:100%;height:100%;overflow:hidden}}
                textarea{{display:block;box-sizing:border-box;width:100%;height:100%;font:16px sans-serif}}
                </style><textarea aria-label="Worker {n}"></textarea><script>
                const report=()=>{{if(!document.hidden&&innerWidth>50&&innerHeight>50)fetch('/visible/{n}').catch(()=>{{}})}};
                setInterval(report,200);addEventListener('resize',report);document.addEventListener('visibilitychange',report);
                const field=document.querySelector('textarea');
                field.addEventListener('pointerdown',e=>{{if(e.isTrusted)fetch('/clicked/{n}')}});
                field.addEventListener('focus',()=>fetch('/focused/{n}'));
                field.addEventListener('input',e=>{{if(e.isTrusted)fetch('/typed/{n}')}});
                report();</script>""".encode()
            else: body = b"ok"
            self.send_response(200)
            self.send_header("Content-Type","text/html")
            self.send_header("Cache-Control","no-store")
            self.send_header("Content-Length",str(len(body)))
            self.end_headers()
            self.wfile.write(body)
    def seen():
        with lock: return set(requests)
    server = http.server.ThreadingHTTPServer(("127.0.0.1",0),Fixture)
    threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="aether-workers-") as d:
            home=Path(d); env=dict(os.environ,HOME=d,NO_AT_BRIDGE="1")
            for name in ("DATA","STATE","CACHE","CONFIG"):
                env["XDG_"+name+"_HOME"]=str(home/name.lower())
            base=f"http://127.0.0.1:{server.server_port}"
            cmd=["./aether","--renderer-report","--open",base+"/worker/1"]
            for i in range(2,9): cmd.extend(["--open-tab",base+f"/worker/{i}"])
            log=home/"browser.log"
            with log.open("w") as out:
                child=subprocess.Popen(cmd,env=env,stdout=out,stderr=out)
                try:
                    pages={f"/worker/{i}" for i in range(1,9)}
                    visible={f"/visible/{i}" for i in range(1,9)}
                    wait(lambda: pages <= seen(),child,log)
                    win=x("search","--onlyvisible","--pid",str(child.pid)).split()[-1]
                    x("windowactivate","--sync",win)
                    x("windowmove",win,"0","0")
                    x("windowsize",win,"1360","820")
                    x("key","ctrl+l","ctrl+shift+g")
                    wait(lambda:"AETHER_WORKERS enter slots=12 live=8" in log.read_text(),child,log)
                    wait(lambda:visible <= seen(),child,log)
                    def point(kind):
                        lines=[line.split() for line in log.read_text().splitlines() if line.startswith("AETHER_WORKER_"+kind+" 6 ")]
                        return lines[-1][2:] if lines else None
                    try:
                        wait(lambda:point("HEADER") and point("POINT"),child,log)
                        x("windowactivate","--sync",win)
                        x("mousemove","--sync",*point("HEADER"))
                        x("click","1")
                        wait(lambda:"AETHER_WORKER_SELECTED slot=6" in log.read_text(),child,log)
                        x("mousemove","--sync",*point("POINT"))
                        x("click","1")
                        wait(lambda:"/clicked/6" in seen() and "/focused/6" in seen(),child,log)
                        x("type","--clearmodifiers","--delay","80","worker-six")
                        wait(lambda:"/typed/6" in seen(),child,log)
                    except RuntimeError:
                        print("Observed input endpoints:",sorted(p for p in seen() if p.startswith(("/typed/","/clicked/","/focused/"))),flush=True)
                        raise
                    assert not any(p.startswith("/typed/") and p!="/typed/6" for p in seen()),seen()
                    x("key","ctrl+l","ctrl+shift+g")
                    wait(lambda:"AETHER_WORKERS exit" in log.read_text(),child,log)
                    x("key","ctrl+l","ctrl+shift+g")
                    wait(lambda:log.read_text().count("AETHER_WORKERS enter slots=12 live=8")==2,child,log)
                    time.sleep(.5)
                    with lock:
                        assert all(requests.count(p)==1 for p in pages),requests
                    print("PASS eight visible WebKit views, trusted input to worker 6, reversible grid without page reloads")
                finally:
                    if child.poll() is None:
                        child.terminate()
                        try: child.wait(timeout=5)
                        except subprocess.TimeoutExpired: child.kill();child.wait()
    finally:
        server.shutdown();server.server_close()
if __name__=="__main__": main()
