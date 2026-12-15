"""Compare first window draw and renderer startup against a local fixture."""
import http.server
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading
import time

requests = []
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass
    def do_GET(self):
        requests.append(self.path)
        payload = b"<!doctype html><title>Selected restoration fixture</title>Ready"
        self.send_response(200)
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

def execute(binary, expected, port):
    requests.clear()
    with tempfile.TemporaryDirectory(prefix="aether-first-draw-") as temp:
        root = Path(temp)
        env = dict(os.environ, NO_AT_BRIDGE="1")
        for key in ("DATA", "STATE", "CACHE", "CONFIG"):
            env["XDG_"+key+"_HOME"] = str(root/key)
        profile = root/"STATE"/"seth-browser-v0.2"
        profile.mkdir(mode=0o700, parents=True)
        checkpoint = profile/"open-tabs-v2.txt"
        checkpoint.write_text(f"AETHER-SESSION-2 1\nhttp://127.0.0.1:{port}/other\nhttp://127.0.0.1:{port}/selected\n")
        checkpoint.chmod(0o600)
        original = checkpoint.read_bytes()
        logfile = root/"browser.log"
        with logfile.open("w") as output:
            child = subprocess.Popen([str(Path(binary).resolve()), "--resume-after-update", "--perf-trace"],
                                     env=env, stdout=output, stderr=output)
            try:
                deadline = time.monotonic()+22
                while time.monotonic()<deadline:
                    log = logfile.read_text()
                    if "AETHER_PERF load_finished " in log and "AETHER_PERF first_draw " in log:
                        break
                    if child.poll() is not None:
                        raise RuntimeError(log)
                    time.sleep(.05)
                else:
                    raise RuntimeError(log)
                fields = {name:float(ms) for name,ms in re.findall(r"AETHER_PERF ([a-z_]+) ms=([0-9.]+)",log)
                          if name in ("shell_shown","first_draw","engine_begin","engine_ready","load_finished")}
                print(f"FIRST_DRAW {expected} {fields} selected_only={requests==['/selected']}", flush=True)
                assert requests==["/selected"], requests
                assert checkpoint.read_bytes()==original
                if expected=="baseline":
                    assert fields["engine_begin"] <= fields["engine_ready"] < fields["first_draw"], fields
                else:
                    assert fields["first_draw"] < fields["engine_begin"] < fields["engine_ready"], fields
            finally:
                child.terminate()
                child.wait(timeout=5)

if __name__=="__main__":
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler)
    worker=threading.Thread(target=server.serve_forever,daemon=True)
    worker.start()
    try:
        execute(sys.argv[1],"baseline",server.server_port)
        execute(sys.argv[2],"candidate",server.server_port)
    finally:
        server.shutdown()
        server.server_close()
        worker.join()
