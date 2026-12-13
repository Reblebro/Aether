#!/usr/bin/env python3
"""Compare installed startup paths on a real loopback WebKit page, not a shell-only timer."""
import argparse
import http.server
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import tempfile
import threading
import time

SOURCE = Path(__file__).resolve().parents[1]
MARK = re.compile(r"^AETHER_PERF (\w+) ms=([0-9.]+)", re.M)

def trial(binary, url, candidate):
    with tempfile.TemporaryDirectory(prefix="aether-startup-io-") as tmp:
        home = Path(tmp)
        root = home / ".local/share/aether"
        root.mkdir(mode=0o700, parents=True)
        installed = root / "aether"
        shutil.copyfile(binary, installed)
        installed.chmod(0o700)
        for name in ("update_aether.py", "preview_channel.py", "managed_activation.py"):
            shutil.copyfile(SOURCE / name, root / name)
            (root / name).chmod(0o600)
        env = dict(os.environ, HOME=tmp, NO_AT_BRIDGE="1")
        for name in ("DATA", "STATE", "CACHE", "CONFIG"):
            env["XDG_" + name + "_HOME"] = str(home / name.lower())
        log = home / "trace.log"
        with log.open("w") as out:
            child = subprocess.Popen([str(installed), "--perf-trace", "--open", url],
                                     env=env, stdout=out, stderr=out)
            try:
                end = time.monotonic() + 30
                while time.monotonic() < end:
                    trace = log.read_text(errors="replace")
                    if child.poll() is not None:
                        raise RuntimeError("browser exited: " + trace[-3000:])
                    if "AETHER_PERF load_finished " in trace and "AETHER_UPDATE Update" in trace:
                        break
                    time.sleep(.05)
                else:
                    raise RuntimeError("startup or update probe did not finish: " + trace[-3000:])
                marks = {}
                for key, value in MARK.findall(trace):
                    marks.setdefault(key, float(value))
                required = ("shell_shown", "engine_ready", "navigation_request", "load_committed", "load_finished")
                assert all(k in marks for k in required), trace
                if candidate:
                    assert trace.index("AETHER_PERF navigation_request ") < trace.index("AETHER_UPDATE_WORK probes=1 "), trace
                    assert trace.count("AETHER_UPDATE_WORK probes=") == 1, trace
                return {k: marks[k] for k in required}
            finally:
                child.terminate()
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--baseline", required=True, type=Path)
    p.add_argument("--candidate", required=True, type=Path)
    p.add_argument("--out", required=True, type=Path)
    p.add_argument("--trials", type=int, default=5, choices=range(1,11))
    args = p.parse_args()
    assert os.getuid() != 0 and "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" not in os.environ
    class Fixture(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_): pass
        def do_GET(self):
            body = b"<!doctype html><title>Startup fixture</title><p>Actual WebKit document</p>"
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Fixture)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    rows = {"baseline": [], "candidate": []}
    try:
        for i in range(args.trials):
            order = ("baseline", "candidate") if i % 2 == 0 else ("candidate", "baseline")
            for name in order:
                rows[name].append(trial(getattr(args, name).resolve(),
                                        f"http://127.0.0.1:{server.server_port}/", name == "candidate"))
                print(name, i + 1, rows[name][-1], flush=True)
        medians = {name: {k: statistics.median(r[k] for r in group)
                          for k in group[0]} for name, group in rows.items()}
        args.out.write_text(json.dumps({"schema": 1, "fixture": "local page, fresh profile, virtual display",
                                         "trials": rows, "medians_ms": medians}, indent=2) + "\n")
    finally:
        server.shutdown()
        server.server_close()

if __name__ == "__main__":
    main()
