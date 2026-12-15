#!/usr/bin/env python3
"""Visible, loopback-only workload; isolated profiles; no browser settings changed.
Run on the same desktop, display, GPU and power mode for useful comparisons.
CI's virtual display is a smoke test, not proof of physical GPU performance.
"""
import argparse
import http.server
import json
import os
import pathlib
import platform
import queue
import secrets
import signal
import statistics
import subprocess
import tempfile
import threading
import time

HTML = b"""<!doctype html><meta charset=utf-8><title>Aether streaming benchmark</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#171923;color:#e8eaf4;font:15px system-ui,sans-serif}
#viewport{width:min(800px,100vw);height:min(500px,85vh);overflow:auto;margin:auto;padding:20px}
article{padding:12px;border-bottom:1px solid #353849;line-height:1.5}
pre{background:#282d3a;border-radius:6px;padding:10px;white-space:pre-wrap}
#effect-probe{position:sticky;top:0;z-index:1;padding:8px;background:#171923b0;backdrop-filter:blur(12px);-webkit-backdrop-filter:blur(12px);animation:pulse 2s infinite alternate}@keyframes pulse{from{opacity:.85}to{opacity:1}}
</style><div id=viewport><header id=effect-probe>Streaming text workload</header><main id=content></main></div>
<script>
const viewport=document.getElementById('viewport'), content=document.getElementById('content');
const text='A browser streams generated text while preserving a responsive page, stable rendering, and a readable interface. ';
for(let i=0;i<160;i++){let a=document.createElement('article');a.textContent=text.repeat(3);if(i%8===0){let code=document.createElement('pre');code.textContent='function render(value) { return value + 1; }';a.append(code)}content.append(a)}
let current=document.createElement('article');content.append(current);
const effect=document.getElementById('effect-probe');
let animationIterations=0;
effect.addEventListener('animationiteration', e=>{if(e.target===effect)animationIterations++});

const p=(v,q)=>{const sorted=v.slice().sort((a,b)=>a-b);return sorted.length?sorted[Math.ceil(sorted.length*q)-1]:null};
requestAnimationFrame(()=>requestAnimationFrame(()=>{
 let start=performance.now(), last=start, frames=[], costs=[], chunks=0, hidden=false, previous=0;
 let duration=7000, target=32;
 const timer=setInterval(()=>{
  const t=performance.now(), step=Math.min(Math.floor((t-start)/target),Math.floor(duration/target));
  if(step<=previous)return;
  // Same fixed number of tokens in all browsers, with no dropped work hidden by batching.
  while(previous<step){current.append(document.createTextNode(text.slice(0,28)));previous++;chunks++}
  viewport.scrollTop=viewport.scrollHeight;
  costs.push(performance.now()-t);
 },target);
 function frame(t){
  frames.push(t-last);last=t;hidden=hidden||document.hidden;
  if(t-start<duration){requestAnimationFrame(frame);return}
  clearInterval(timer);
  const missing=Math.floor(duration/target)-previous;
  for(let i=0;i<missing;i++){current.append(document.createTextNode(text.slice(0,28)));chunks++}
  const result={elapsed_ms:t-start,frames:frames.length,fps:frames.length*1000/(t-start),
   p95_frame_ms:p(frames,.95),p99_frame_ms:p(frames,.99),long_frames:frames.filter(v=>v>50).length,
   p95_update_ms:p(costs,.95),stream_ticks:costs.length,chunks,late_chunks:missing,hidden,
   css_animation_iterations:animationIterations,css_animation_running:effect.getAnimations().some(a=>a.playState==='running'),css_iteration_count:getComputedStyle(effect).animationIterationCount, viewport:[innerWidth,innerHeight],workload_viewport:[viewport.clientWidth,viewport.clientHeight],
   device_pixel_ratio:devicePixelRatio,blur:getComputedStyle(document.getElementById('effect-probe')).backdropFilter||getComputedStyle(document.getElementById('effect-probe')).webkitBackdropFilter,motion:getComputedStyle(document.getElementById('effect-probe')).animationDuration};
  fetch(location.pathname,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(result)}).then(()=>{document.title='Benchmark complete'});
 }
 requestAnimationFrame(frame);
}));
</script>"""

def process_sample(root_pid):
    """Read only resource counters for the isolated browser's process tree.
    RSS is a double-counted upper estimate; PSS is reported only for complete
    samples. CPU is observed cumulative delta, not a claim about missed exits."""
    processes = {}
    for entry in pathlib.Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            raw = (entry / "stat").read_text()
            fields = raw[raw.rfind(")") + 2:].split()
            processes[int(entry.name)] = (int(fields[1]), int(fields[3]), int(fields[19]),
                int(fields[11]) + int(fields[12]), max(0, int(fields[21])))
        except (OSError, ValueError, IndexError):
            continue
    members = {pid for pid, v in processes.items() if v[1] == root_pid}
    if root_pid in processes:
        members.add(root_pid)
    while True:
        children = {pid for pid, v in processes.items() if v[0] in members}
        if children <= members:
            break
        members.update(children)
    cpu = {(pid, processes[pid][2]): processes[pid][3] for pid in members}
    rss = sum(processes[pid][4] for pid in members) * os.sysconf("SC_PAGE_SIZE")
    pss = 0
    complete = bool(members)
    for pid in members:
        try:
            lines = pathlib.Path("/proc", str(pid), "smaps_rollup").read_text().splitlines()
            pss += int(next(line.split()[1] for line in lines if line.startswith("Pss:"))) * 1024
        except (OSError, ValueError, StopIteration):
            complete = False
    return cpu, rss, pss if complete else None, len(members)

def resource_summary(samples):
    last = {}
    ticks = 0
    for _, (cpu, _, _, _) in samples:
        for identity, total in cpu.items():
            if identity in last:
                ticks += max(0, total - last[identity])
            elif last:
                ticks += total
            last[identity] = total
    pss = [v[2] for _, v in samples if v[2] is not None]
    mib = 1024**2
    return {
        "resource_samples": len(samples),
        "resource_elapsed_ms": (samples[-1][0]-samples[0][0])*1000 if len(samples)>1 else None,
        "cpu_core_seconds_observed": ticks / os.sysconf("SC_CLK_TCK"),
        "peak_rss_sum_mib": max((v[1] for _, v in samples), default=0)/mib,
        "peak_pss_mib_complete_samples": max(pss)/mib if pss else None,
        "complete_pss_samples": len(pss),
        "peak_process_count": max((v[3] for _, v in samples), default=0),
    }

def execute(binary, mode, repetition, resources=False):
    results = queue.Queue(maxsize=1)
    path = "/bench/" + secrets.token_urlsafe(20)
    first_request = [None]
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_): pass
        def do_GET(self):
            if self.path != path:
                self.send_error(404)
                return
            if first_request[0] is None:
                first_request[0] = time.monotonic()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(HTML)))
            self.end_headers()
            self.wfile.write(HTML)
        def do_POST(self):
            if self.path != path:
                self.send_error(404)
                return
            n = int(self.headers.get("Content-Length", "0"))
            if not 0 < n <= 8192:
                self.send_error(400)
                return
            value = json.loads(self.rfile.read(n))
            try:
                results.put_nowait(value)
            except queue.Full:
                pass
            self.send_response(204)
            self.end_headers()
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    url = "http://127.0.0.1:%d%s" % (server.server_port, path)
    try:
        with tempfile.TemporaryDirectory(prefix="aether-benchmark-") as directory:
            root = pathlib.Path(directory)
            env = os.environ.copy()
            # Retain the actual desktop's authentication, but not the owner's profile.
            original_auth = pathlib.Path.home() / ".Xauthority"
            if "XAUTHORITY" not in env and original_auth.is_file():
                env["XAUTHORITY"] = str(original_auth)
            env["HOME"] = str(root)
            for key, name in (("XDG_DATA_HOME","data"),("XDG_STATE_HOME","state"),("XDG_CACHE_HOME","cache"),("XDG_CONFIG_HOME","config")):
                env[key] = str(root / name)
            if mode == "firefox":
                profile = root / "firefox"
                profile.mkdir(mode=0o700)
                (profile / "user.js").write_text('user_pref("browser.shell.checkDefaultBrowser", false);\nuser_pref("browser.startup.homepage_override.mstone", "ignore");\nuser_pref("datareporting.healthreport.uploadEnabled", false);\nuser_pref("browser.startup.page", 0);\n')
                command = [binary, "--no-remote", "--profile", str(profile), "--width", "1100", "--height", "720", "--new-window", url]
            else:
                profile = root / "state" / "seth-browser-v0.2"
                profile.mkdir(parents=True, mode=0o700)
                settings = profile / "settings-v2.ini"
                acceleration = {"system":0,"hardware":1,"software":2,"reduced-effects":0}[mode]
                settings.write_text("[layout]\nschema=2\n[browser]\nacceleration=%d\npage-effects=%d\nwindow-width=1100\nwindow-height=720\n[general]\nautosave=0\n" % (acceleration, 2 if mode=="reduced-effects" else 0))
                settings.chmod(0o600)
                command = [binary, "--renderer-report", "--open", url]
            with (root / "browser.log").open("w+") as log:
                started = time.monotonic()
                child = subprocess.Popen(command, env=env, stdout=log, stderr=log, start_new_session=True)
                try:
                    samples = []
                    deadline = started + 40
                    if resources:
                        while True:
                            now = time.monotonic()
                            if now >= deadline:
                                raise queue.Empty()
                            samples.append((now, process_sample(child.pid)))
                            try:
                                result = results.get(timeout=min(1.0,max(.01,deadline-time.monotonic())))
                                samples.append((time.monotonic(),process_sample(child.pid)))
                                break
                            except queue.Empty:
                                if child.poll() is not None:
                                    raise RuntimeError(mode + " exited before completing workload")
                        result.update(resource_summary(samples))
                    else:
                        result = results.get(timeout=40)
                    if result.get("hidden") or result.get("chunks") != 218 or result.get("frames",0) < 5 or not result.get("stream_ticks"):
                        raise RuntimeError("invalid/hidden workload: " + repr(result))
                    if mode=="reduced-effects" and (result.get("blur")!="none" or result.get("motion")!="0.001s"):
                        raise RuntimeError("reduced effects not applied: "+repr(result))
                    result["startup_to_request_ms"] = (first_request[0]-started)*1000
                except queue.Empty:
                    log.flush(); log.seek(0)
                    raise RuntimeError(mode + " timed out: " + log.read()[-3000:])
                finally:
                    if child.poll() is None:
                        os.killpg(child.pid, signal.SIGTERM)
                        try: child.wait(timeout=5)
                        except subprocess.TimeoutExpired:
                            os.killpg(child.pid, signal.SIGKILL)
                            child.wait()
                log.flush(); log.seek(0)
                result["renderer_report"] = next((line.strip() for line in log if line.startswith("AETHER_RENDER")), None)
            if mode != "firefox" and not result["renderer_report"]:
                raise RuntimeError("missing effective compositor receipt")
            return dict(result, mode=mode, repetition=repetition)
    finally:
        server.shutdown()
        server.server_close()
        thread.join()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--aether", default="./aether")
    parser.add_argument("--firefox", help="path to an installed Firefox binary; optional")
    parser.add_argument("--trials", type=int, default=3, choices=range(1,8))
    parser.add_argument("--out", default="streaming-benchmark.json")
    parser.add_argument("--resources", action="store_true", help="sample Linux process-tree CPU and memory (adds measurement overhead)")
    parser.add_argument("--effects", action="store_true", help="also verify and benchmark optional reduced webpage effects")
    args = parser.parse_args()
    aether = str(pathlib.Path(args.aether).resolve())
    variants = [(aether,mode) for mode in ("system","hardware","software")]
    if args.effects:
        variants.append((aether,"reduced-effects"))
    if args.firefox:
        variants.append((str(pathlib.Path(args.firefox).resolve()),"firefox"))
    records = []
    for trial in range(args.trials):
        ordered = variants[trial%len(variants):]+variants[:trial%len(variants)]
        for binary, mode in ordered:
            row = execute(binary,mode,trial+1,args.resources)
            records.append(row)
            print(json.dumps(row), flush=True)
    keys = ("fps","p95_frame_ms","p99_frame_ms","long_frames","p95_update_ms","late_chunks","startup_to_request_ms")
    if args.resources:
        keys += ("cpu_core_seconds_observed","peak_rss_sum_mib","peak_pss_mib_complete_samples","peak_process_count")
    def median_available(mode,key):
        values = [row[key] for row in records if row["mode"]==mode and row.get(key) is not None]
        return statistics.median(values) if values else None
    summary = {mode:{k:median_available(mode,k) for k in keys} for _,mode in variants}
    comparable = len({(tuple(row["workload_viewport"]),row["device_pixel_ratio"]) for row in records}) == 1
    output = {"schema":2,"resource_sampling":args.resources,"equal_workload_viewport_and_dpr":comparable,"machine":platform.platform(),"display":os.environ.get("XDG_SESSION_TYPE","unknown"),"trials":args.trials,"records":records,"median":summary}
    pathlib.Path(args.out).write_text(json.dumps(output,indent=2)+"\n")
    print(json.dumps(summary,indent=2))
if __name__ == "__main__":
    main()
