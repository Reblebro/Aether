#!/usr/bin/env python3
"""Write a local, shareable Aether performance report. Never upload it."""
import argparse
import datetime
import json
import os
import platform
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

NUM = r"[0-9]+(?:\.[0-9]+)?"
PAIRS = r"(?: [a-z][a-z0-9_]*=" + NUM + r")+"
FORMATS = [re.compile(x) for x in [
    r"AETHER_(?:PERF|FLEET) [a-z][a-z0-9_]*" + PAIRS,
    r"AETHER_(?:SCHED|PAGE|STARTUP|DISPLAY)" + PAIRS,
    r"AETHER_RENDER intent=\d+ calibrated=\d+ selected=(?:software|default) effective=[a-z-]+ engine=\d+\.\d+\.\d+ decoder=unknown gpu_work=unknown",
    r"AETHER_WORKERS (?:enter slots=\d+ live=\d+|exit)",
    r"AETHER_LOAD_FAILURE stage=\d+ domain=\d+ code=-?\d+",
    r"AETHER_AUTO_RESUME selected",
    r"AETHER_WARMUP context_ms=" + NUM,
]]
PROFILE_BUSY = "Aether: normal profile is busy or unsafe."


def allowed(line):
    return len(line) < 768 and any(p.fullmatch(line) for p in FORMATS)


def read(path):
    try:
        return Path(path).read_text(errors="replace")
    except OSError:
        return ""


def command(args):
    try:
        p = subprocess.run(args, capture_output=True, encoding="utf-8", errors="replace", timeout=4)
        return p.stdout if p.returncode == 0 else ""
    except (OSError, subprocess.TimeoutExpired):
        return ""


def environment():
    release = platform.freedesktop_os_release()
    cpu = next((x.split(":", 1)[1].strip() for x in read("/proc/cpuinfo").splitlines()
                if x.startswith("model name") and ":" in x), None)
    packages = command(["dpkg-query", "-W", "-f=${Package} ${Version}\n",
                        "libgtk-3-0*", "libwebkit2gtk-4.1-0", "libegl-mesa0", "mesa-vulkan-drivers"])
    # Only GPU class descriptions, not bus addresses or per-device inventory.
    gpus = [x.split(" ", 1)[1] for x in command(["lspci", "-nn"]).splitlines()
            if " " in x and re.match(r"^(?:VGA compatible controller|3D controller|Display controller) ", x.split(" ", 1)[1])]
    return dict(os=release.get("PRETTY_NAME"), kernel=platform.release(), arch=platform.machine(),
                session=os.environ.get("XDG_SESSION_TYPE") if os.environ.get("XDG_SESSION_TYPE") in {"x11","wayland","tty"} else None,
                cpu=cpu, logical_cpus=os.cpu_count(), clock_ticks=os.sysconf("SC_CLK_TCK"),
                numa_page_bytes=os.sysconf("SC_PAGE_SIZE"), gpu=gpus, packages=packages.splitlines(),
                power_profile=command(["powerprofilesctl", "get"]).strip() or None)


def snapshot(root):
    owned = set()
    entries = []
    queue = [root]
    while queue:
        pid = queue.pop()
        if pid in owned:
            continue
        owned.add(pid)
        raw = read(f"/proc/{pid}/stat")
        try:
            cols = raw[raw.rindex(")") + 2:].split()
            entries.append((int(cols[11]) + int(cols[12]), int(cols[21])))
        except (IndexError, ValueError):
            continue
        for listing in Path(f"/proc/{pid}/task").glob("*/children"):
            queue.extend(int(x) for x in read(listing).split() if x.isdigit())
    mem = {}
    for line in read("/proc/meminfo").splitlines():
        bits = line.split()
        if len(bits) >= 2 and bits[0] in {"MemTotal:", "MemAvailable:", "SwapTotal:", "SwapFree:"}:
            mem[bits[0][:-1]] = int(bits[1])
    freqs = []
    for path in Path("/sys/devices/system/cpu").glob("cpu[0-9]*/cpufreq/scaling_cur_freq"):
        value = read(path).strip()
        if value.isdigit():
            freqs.append(int(value))
    stat = read("/proc/stat").splitlines()
    cpu = stat[0].split()[1:] if stat else []
    return dict(aether_processes=len(entries), aether_cpu_ticks=sum(x[0] for x in entries),
                aether_rss_pages_sum=sum(x[1] for x in entries), total_cpu_ticks=list(map(int, cpu)),
                host_mem_kib=mem, cpu_khz_range=[min(freqs), max(freqs)] if freqs else [],
                pressure={k:read("/proc/pressure/"+k).splitlines() for k in ("cpu","memory","io")})


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--report", required=True, type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r"[a-f0-9]{40}", args.commit):
        parser.error("a full commit SHA is required")
    os.umask(0o077)
    with args.report.open("x", encoding="utf-8") as report:
        start = time.monotonic()
        lock = threading.Lock()
        def record(kind, **data):
            with lock:
                print(json.dumps(dict(event=kind, elapsed_s=round(time.monotonic()-start, 3), **data)),
                      file=report, flush=True)
        record("system", commit=args.commit, utc=datetime.datetime.now(datetime.timezone.utc).isoformat(), **environment())
        child = subprocess.Popen([str(args.binary.resolve()), "--fleet-preview", "--resume-after-update", "--perf-trace", "--scheduler-report"],
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        def consume():
            for line in child.stdout:
                line = line.rstrip("\n")
                if allowed(line):
                    record("aether", line=line)
                elif line.startswith(PROFILE_BUSY):
                    record("profile_unavailable")
                    print("Close the existing Aether window normally, then rerun the command.", file=sys.stderr)
        reader = threading.Thread(target=consume, daemon=True)
        reader.start()
        try:
            while child.poll() is None:
                record("resources", **snapshot(child.pid))
                time.sleep(1)
        except KeyboardInterrupt:
            print("Close Aether normally if it is still open so it can save your tabs.", file=sys.stderr)
            child.wait()
        finally:
            reader.join()
            record("exit", code=child.returncode)
        print(f"Diagnostic report: {args.report}")
        print("Review it and attach it in your chat with John. Nothing was uploaded.")
        return child.returncode


if __name__ == "__main__":
    raise SystemExit(main())
