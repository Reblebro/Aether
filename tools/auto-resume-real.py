#!/usr/bin/env python3
"""Check selected-only automatic restoration against a real local web server."""
import http.server
import os
import pathlib
import subprocess
import tempfile
import threading
import time

def main():
    requests = []
    lock = threading.Lock()
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_): pass
        def do_GET(self):
            if self.path not in ("/one","/two","/three"):
                self.send_error(404);return
            with lock: requests.append(self.path)
            body=b"<!doctype html><title>Auto resume fixture</title>Loaded"
            self.send_response(200);self.send_header("Content-Type","text/html")
            self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler)
    threading.Thread(target=server.serve_forever,daemon=True).start()
    def seen():
        with lock: return set(requests)
    def wait_for(path, child):
        until=time.monotonic()+30
        while time.monotonic()<until:
            if path in seen(): return
            if child.poll() is not None: raise RuntimeError("browser exited")
            time.sleep(.1)
        raise RuntimeError("missing request "+path)
    try:
        for enabled in (True,False):
            with lock: requests.clear()
            with tempfile.TemporaryDirectory(prefix="aether-resume-") as tmp:
                env=os.environ.copy()
                for key in ("DATA","STATE","CACHE","CONFIG"):
                    env["XDG_"+key+"_HOME"]=str(pathlib.Path(tmp)/key.lower())
                profile=pathlib.Path(env["XDG_STATE_HOME"])/"seth-browser-v0.2"
                profile.mkdir(parents=True,mode=0o700)
                checkpoint=profile/"open-tabs-v2.txt"
                checkpoint.write_text("AETHER-SESSION-2 1\n"+"".join(f"http://127.0.0.1:{server.server_port}/{name}\n" for name in ("one","two","three")))
                checkpoint.chmod(0o600)
                settings=profile/"settings-v2.ini"
                settings.write_text("[layout]\nschema=2\n[general]\nrestore-on-startup=1\n[browser]\nauto-resume="+str(int(enabled))+"\n")
                settings.chmod(0o600)
                log=pathlib.Path(tmp)/"browser.log"
                if enabled:
                    original=checkpoint.read_bytes()
                    with log.open("w") as out:
                        probe=subprocess.Popen(["./aether","--perf-single-tab","--open",f"http://127.0.0.1:{server.server_port}/one"],env=env,stdout=out,stderr=out)
                        try:
                            wait_for("/one",probe)
                            assert seen()=={"/one"},seen()
                            receipt=log.read_text()
                            assert "AETHER_PERF startup_begin" in receipt and "AETHER_PERF engine_ready" in receipt
                            milestones=["shell_shown","launch_queued","main_loop_enter","launch_dispatched","engine_begin"]
                            positions=[receipt.index("AETHER_PERF "+name+" ") for name in milestones]
                            assert positions==sorted(positions),receipt
                            print("PASS shell shown and event loop entered before first renderer initialization")
                            win=subprocess.check_output(["xdotool","search","--onlyvisible","--pid",str(probe.pid)],text=True).split()[-1]
                            # Wait until navigation has completed before closing. A map
                            # notification or initial request alone does not imply a ready window.
                            deadline=time.monotonic()+15
                            while "AETHER_PERF load_finished " not in log.read_text():
                                if probe.poll() is not None or time.monotonic()>=deadline:
                                    raise RuntimeError("probe did not finish loading: "+log.read_text()[-5000:])
                                time.sleep(.1)
                            subprocess.run(["xdotool","windowactivate","--sync",win,"key","--clearmodifiers","alt+F4"],check=True)
                            try:
                                code=probe.wait(timeout=5)
                            except subprocess.TimeoutExpired:
                                # Retry a native close if the initial accelerator was swallowed.
                                subprocess.run(["xdotool","windowactivate","--sync",win,"key","--clearmodifiers","alt+F4"],check=True)
                                try: code=probe.wait(timeout=15)
                                except subprocess.TimeoutExpired:
                                    raise RuntimeError("diagnostic window did not close normally: "+log.read_text()[-5000:])
                            assert code==0
                            assert checkpoint.read_bytes()==original
                            print("PASS single-tab trace preserves the existing session checkpoint")
                        finally:
                            if probe.poll() is None:
                                probe.terminate()
                                try: probe.wait(timeout=5)
                                except subprocess.TimeoutExpired: probe.kill();probe.wait()
                    with lock: requests.clear()
                with log.open("w") as out:
                    child=subprocess.Popen(["./aether","--renderer-report"],env=env,stdout=out,stderr=out)
                    try:
                        if enabled:
                            wait_for("/two",child)
                            assert seen()=={"/two"},seen()
                        else:
                            time.sleep(2)
                            assert not seen(),seen()
                        deadline=time.monotonic()+15
                        while time.monotonic()<deadline:
                            result=subprocess.run(["xdotool","search","--onlyvisible","--pid",str(child.pid)],capture_output=True,text=True)
                            if result.returncode==0 and result.stdout.strip(): break
                            time.sleep(.1)
                        else: raise RuntimeError("missing window")
                        win=result.stdout.split()[-1]
                        subprocess.run(["xdotool","windowactivate","--sync",win],check=True)
                        if enabled:
                            subprocess.run(["xdotool","key","--delay","0","ctrl+Tab","ctrl+Tab"],check=True)
                            wait_for("/one",child)
                            assert seen()=={"/one","/two"},seen()
                            print("PASS rapid tab cycling did not start intermediate renderer")
                            subprocess.run(["xdotool","key","ctrl+shift+Tab"],check=True)
                            wait_for("/three",child)
                            assert seen()=={"/one","/two","/three"},seen()
                            print("PASS deliberate suspended-tab selection resumes normally")
                        else:
                            subprocess.run(["xdotool","key","ctrl+Tab"],check=True)
                            time.sleep(2)
                            assert not seen(),seen()
                            print("PASS opt-out keeps suspended tabs manual")
                    except Exception:
                        print(log.read_text()[-5000:]);raise
                    finally:
                        if child.poll() is None:
                            child.terminate()
                            try: child.wait(timeout=5)
                            except subprocess.TimeoutExpired: child.kill();child.wait()
    finally:
        server.shutdown();server.server_close()

if __name__=="__main__": main()
