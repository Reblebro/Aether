"""Offline Linux measurements for the local-only Fleet visibility fixture."""
import argparse
from collections import defaultdict, namedtuple
import os
from pathlib import Path
from queue import Empty, Queue
import statistics
import subprocess
from threading import Thread
import time

Proc = namedtuple("Proc", "name ppid ticks birth rss")
PER_SECOND = os.sysconf("SC_CLK_TCK")
PAGE_BYTES = os.sysconf("SC_PAGE_SIZE")
SAMPLE_SECONDS = 0.15
WINDOW_SECONDS = 3.0


def parse_stat(raw):
    left = raw.index("(")
    right = raw.rindex(")")
    f = raw[right + 1:].split()
    return Proc(raw[left + 1:right], int(f[1]), int(f[11]) + int(f[12]),
                int(f[19]), int(f[21]) * PAGE_BYTES)


def snapshot(root):
    procs = {}
    children = defaultdict(list)
    for entry in os.scandir("/proc"):
        if not entry.name.isdecimal():
            continue
        try:
            p = parse_stat(Path(entry.path, "stat").read_text(errors="replace"))
        except (OSError, ValueError, IndexError):
            continue
        pid = int(entry.name)
        procs[pid] = p
        children[p.ppid].append(pid)
    result = {}
    todo = [root]
    while todo:
        pid = todo.pop()
        if pid not in procs:
            continue
        p = procs[pid]
        key = (pid, p.birth)
        if key in result:
            continue
        result[key] = p
        todo.extend(children[pid])
    return result


def measure_pss(rows):
    """One post-CPU-window sample; opt out of sums if a process denies access."""
    total = {"tree": [0, 0, 0], "web": [0, 0, 0]}
    for (pid, birth), p in rows.items():
        groups = ["tree", "web"] if p.name.startswith("WebKitWebProc") else ["tree"]
        for group in groups:
            total[group][2] += 1
        try:
            mem = Path(f"/proc/{pid}/smaps_rollup").read_text()
            current = parse_stat(Path(f"/proc/{pid}/stat").read_text(errors="replace"))
            if current.birth != birth:
                continue
            value = int(next(line for line in mem.splitlines()
                             if line.startswith("Pss:")).split()[1])
        except (OSError, ValueError, IndexError, StopIteration):
            continue
        for group in groups:
            total[group][0] += value
            total[group][1] += 1
    def portable(group):
        kib, readable, count = total[group]
        return f"{kib/1024:.1f}" if count and count == readable else "unavailable"
    return (portable("tree"), portable("web"), total["tree"][1:], total["web"][1:])


def measure(exe, mode):
    opts = {"one": ["full", "one"], "six": ["full"], "lite": ["lite"], "lite12": ["lite", "twelve"], "full12": ["full", "twelve"]}
    events = Queue()
    with subprocess.Popen([exe, *opts[mode]], stdout=subprocess.PIPE, text=True,
                          bufsize=1) as child:
        def output():
            for line in child.stdout:
                events.put(line)
            events.put(None)

        thread = Thread(target=output, daemon=True)
        thread.start()
        deadline = time.monotonic() + 25
        begin = None
        samples = []
        pss = None
        try:
            end_of_output = False
            while not end_of_output:
                now = time.monotonic()
                if now >= deadline:
                    raise TimeoutError(f"{mode} fixture exceeded 25 seconds")
                if begin is not None and 0.3 <= now - begin <= 0.3 + WINDOW_SECONDS:
                    samples.append((now, snapshot(child.pid)))
                if begin is not None and now - begin > 0.3 + WINDOW_SECONDS and pss is None:
                    pss = measure_pss(snapshot(child.pid))
                # Read arrivals without relying on TextIO/select buffering.
                try:
                    while True:
                        line = events.get(timeout=SAMPLE_SECONDS if not end_of_output else 0)
                        if line is None:
                            end_of_output = True
                            break
                        if line.startswith("RESOURCE_WINDOW_BEGIN"):
                            begin = time.monotonic()
                        if line.startswith(("GRID_PACING", "LITE_VISIBILITY", "HIDDEN_CALLBACKS", "LITE_SELECTION")):
                            print(line.rstrip(), flush=True)
                except Empty:
                    pass
            status = child.wait(timeout=2)
        except BaseException:
            child.kill()
            raise
    if status or len(samples) < 10 or not all(rows for _, rows in samples):
        raise RuntimeError(f"{mode} fixture status={status}, valid samples={len(samples)}")

    def renderer(p):
        return p.name.startswith("WebKitWebProc")

    def summarize(pred):
        cpu_ticks = 0
        mem = []
        counts = []
        for i, (_, rows) in enumerate(samples):
            current = {k: v for k, v in rows.items() if pred(v)}
            mem.append(sum(p.rss for p in current.values()) / (1024 ** 2))
            counts.append(len(current))
            if i:
                previous = samples[i - 1][1]
                cpu_ticks += sum(max(0, p.ticks - previous[k].ticks)
                                 for k, p in current.items() if k in previous)
        duration = samples[-1][0] - samples[0][0]
        return (100 * cpu_ticks / (PER_SECOND * duration), statistics.median(mem),
                statistics.median(counts))

    tree = summarize(lambda _: True)
    web = summarize(renderer)
    two_or_more = mode != "one"
    if web[2] < (2 if two_or_more else 1):
        raise RuntimeError(f"{mode}: failed to identify WebKit renderer processes: median={web[2]}")
    if mode.endswith("12") and web[2] != 12:
        raise RuntimeError(f"{mode}: expected twelve resident WebKit renderers, got {web[2]}")
    print(f"FLEET_RESOURCE mode={mode} samples={len(samples)} duration_s="
          f"{samples[-1][0]-samples[0][0]:.2f} tree_cpu_pct={tree[0]:.1f} "
          f"tree_rss_mib={tree[1]:.1f} web_cpu_pct={web[0]:.1f} "
          f"web_rss_mib={web[1]:.1f} web_processes={web[2]:g}", flush=True)
    if pss is None:
        pss = ("unavailable", "unavailable", [0, 0], [0, 0])
    print(f"FLEET_PSS mode={mode} tree_pss_mib={pss[0]} web_pss_mib={pss[1]} "
          f"tree_readable={pss[2][0]}/{pss[2][1]} web_readable={pss[3][0]}/{pss[3][1]}",
          flush=True)
    return tree[:2] + web


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("fixture")
    p.add_argument("--repeats", type=int, default=3, choices=range(1, 6))
    p.add_argument("--lite-capacity", action="store_true")
    p.add_argument("--twelve-compare", action="store_true")
    opts = p.parse_args()
    modes = ["lite", "lite12"] if opts.lite_capacity else ["one", "six", "lite"]
    if opts.twelve_compare:
        modes = ["full12", "lite12"]
    rows = defaultdict(list)
    # Rotate ordering so warm caches and runner drift aren't tied to a mode.
    for repetition in range(opts.repeats):
        shift = repetition % len(modes)
        for mode in modes[shift:] + modes[:shift]:
            rows[mode].append(measure(opts.fixture, mode))
    for mode in modes:
        a, b, c, d, e = (statistics.median(x) for x in zip(*rows[mode]))
        print(f"FLEET_MEDIAN mode={mode} runs={len(rows[mode])} tree_cpu_pct={a:.1f} "
              f"tree_rss_mib={b:.1f} web_cpu_pct={c:.1f} web_rss_mib={d:.1f} "
              f"web_processes={e:g}", flush=True)


if __name__ == "__main__":
    main()
