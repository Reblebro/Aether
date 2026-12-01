#!/usr/bin/env python3
"""Linux cgroup-v2 memory attribution and offline Aether soak analysis.
No browser settings are changed; no command lines, URLs, or profile paths logged.
"""
import argparse
import json
import math
import os
from pathlib import Path
import statistics
import time
from collections import Counter


def numeric(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def trend(rows, field):
    points = [(r['seconds'], r[field]) for r in rows if numeric(r.get(field))]
    if not points:
        return None
    slopes = [(b[1] - a[1]) * 60 / (b[0] - a[0])
              for i, a in enumerate(points) for b in points[i + 1:] if b[0] > a[0]]
    return dict(n=len(points), median=statistics.median(v for _, v in points),
                first=points[0][1], last=points[-1][1],
                robust_mib_per_min=statistics.median(slopes) if slopes else None)


def analyze(report, warmup=300, window=300):
    if window <= 0 or warmup < 0:
        raise ValueError('invalid warmup or window')
    rows = sorted(report['samples'], key=lambda r: r['seconds'])
    if any(not numeric(r['seconds']) or r['seconds'] < 0 for r in rows):
        raise ValueError('invalid sample timestamp')
    valid = [r for r in rows if r.get('missing_pss') == 0 and numeric(r.get('pss_mib'))]
    groups = {}
    for r in valid:
        groups.setdefault(int(r['seconds'] // window), []).append(r)
    bins = [dict(start_seconds=i * window, pss=trend(rs, 'pss_mib'),
                 charged=trend(rs, 'cgroup_memory_mib'),
                 fd_median=statistics.median(fds) if (fds := [r['fds'] for r in rs if r.get('fd_missing') == 0 and numeric(r.get('fds'))]) else None)
            for i, rs in sorted(groups.items())]
    attributed = [r for r in valid if isinstance(r.get('role_pss_kib'), dict) and not r.get('membership_changed')]
    roles = sorted({role for r in attributed for role in r['role_pss_kib']})
    role_trends = {role: trend([dict(seconds=r['seconds'], mib=r['role_pss_kib'].get(role, 0) / 1024)
                                for r in attributed if r['seconds'] >= warmup], 'mib') for role in roles}
    return dict(samples=len(rows), complete_pss_samples=len(valid), windows=bins,
                complete_attributed_samples=len(attributed), role_trends_after_warmup=role_trends,

                after_warmup=trend([r for r in valid if r['seconds'] >= warmup], 'pss_mib'),
                warmup_seconds=warmup, process_attribution_present=any('processes' in r for r in rows),
                caveat='Growth alone does not establish a leak; compare repeated fixed workloads and lifecycle recovery.')


def identity(path):
    # /proc/stat field 22 is starttime; comm may contain spaces and parentheses.
    tail = (path / 'stat').read_text().rsplit(')', 1)[1].split()
    return int(tail[19])


def role(path):
    try:
        name = Path(os.readlink(path / 'exe')).name
    except OSError:
        name = (path / 'comm').read_text().strip()
    for prefix, label in [('WebKitWebProcess', 'web'), ('WebKitNetworkProcess', 'network'),
                          ('WebKitGPUProcess', 'gpu'), ('WebKit', 'webkit-other'), ('aether', 'aether')]:
        if name.startswith(prefix):
            return label
    return 'other'


def read_process(pid, proc=Path('/proc')):
    path = proc / str(pid)
    try:
        start = identity(path)
        kind = role(path)
    except (OSError, ValueError, IndexError):
        return None
    memory = {}
    try:
        for line in (path / 'smaps_rollup').read_text().splitlines():
            key, _, value = line.partition(':')
            if key in ('Pss', 'Pss_Anon', 'Pss_File', 'Pss_Shmem', 'Private_Clean', 'Private_Dirty', 'SwapPss'):
                memory[key] = int(value.split()[0])
    except (OSError, ValueError, IndexError):
        memory = {}
    try:
        fds = sum(1 for _ in (path / 'fd').iterdir())
    except OSError:
        fds = None
    try:
        if identity(path) != start:
            return None
    except (OSError, ValueError, IndexError):
        return None
    return dict(pid=pid, start_ticks=start, role=kind, memory_kib=memory, fds=fds)


def members(group):
    return {int(pid) for p in [group / 'cgroup.procs', *group.glob('**/cgroup.procs')]
            for pid in p.read_text().split()}


def snapshot(group, proc=Path('/proc')):
    before = members(group)
    records = [r for pid in sorted(before) if (r := read_process(pid, proc)) is not None]
    after = members(group)
    records = [r for r in records if r['pid'] in after]
    pss = [r['memory_kib']['Pss'] for r in records if 'Pss' in r['memory_kib']]
    fds = [r['fds'] for r in records if r['fds'] is not None]
    expected = before | after
    missing = len(expected) - len(pss)
    totals = Counter()
    for r in records:
        if 'Pss' in r['memory_kib']:
            totals[r['role']] += r['memory_kib']['Pss']
    stats = {}
    for line in (group / 'memory.stat').read_text().splitlines():
        key, value = line.split()
        if key in ('anon', 'file', 'shmem', 'kernel', 'slab', 'sock'):
            stats[key] = int(value)
    return dict(processes=records, missing_pss=missing, membership_changed=before != after,
                pss_mib=sum(pss) / 1024 if pss else None,
                role_pss_kib=dict(totals), fds=sum(fds), fd_missing=len(expected) - len(fds),
                cgroup_memory_mib=int((group / 'memory.current').read_text()) / 1048576,
                cgroup_memory_bytes_by_kind=stats)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    a = sub.add_parser('analyze'); a.add_argument('report', type=Path)
    a.add_argument('--warmup', type=float, default=300); a.add_argument('--window', type=float, default=300)
    s = sub.add_parser('sample'); s.add_argument('group', type=Path)
    s.add_argument('--duration', type=float, default=1800); s.add_argument('--interval', type=float, default=10)
    args = parser.parse_args()
    if args.command == 'analyze':
        raw = args.report.read_text()
        try:
            report = json.loads(raw)
        except json.JSONDecodeError:
            report = dict(samples=[json.loads(line) for line in raw.splitlines() if line.strip()])
        if 'samples' not in report:
            report = dict(samples=[report])
        print(json.dumps(analyze(report, args.warmup, args.window), indent=2))
    else:
        group = args.group.resolve(); root = Path('/sys/fs/cgroup').resolve()
        if root not in group.parents or args.interval <= 0 or args.duration <= 0:
            parser.error('choose a dedicated non-root cgroup and positive timing')
        start = time.monotonic()
        while time.monotonic() - start < args.duration:
            sample = snapshot(group); sample['seconds'] = time.monotonic() - start
            print(json.dumps(sample), flush=True)
            time.sleep(min(args.interval, max(0, args.duration - (time.monotonic() - start))))


if __name__ == '__main__':
    main()
