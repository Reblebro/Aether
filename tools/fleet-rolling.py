#!/usr/bin/env python3
"""Bounded, local-only recorder for Aether Fleet. Never reads browser profiles."""
from collections import deque
import fcntl
import json
import os
from pathlib import Path
import re
import socket
import stat
import subprocess
import sys
import tempfile
import time

WINDOW = 240
FORMAT = re.compile(rb"FLEET1 ([0-9]{1,11}) ([0-9]{1,7}) ([0-9]{1,3}) ([01]) ([01]) ([01])\n")
KEYS = ("elapsed_ms", "gtk_max_gap_ms", "live_views", "workers", "lite", "load_batch")
MEM = re.compile(r"^MemAvailable:\s+(\d+) kB\s*$", re.MULTILINE)


def decode(pkt):
    match = FORMAT.fullmatch(pkt)
    if not match:
        return None
    vals = tuple(map(int, match.groups()))
    if vals[0] > 31536000000 or vals[1] > 3600000 or vals[2] > 500:
        return None
    return dict(zip(KEYS, vals))


def mem_available():
    try:
        match = MEM.search(Path("/proc/meminfo").read_text())
        return int(match[1]) // 1024 if match else None
    except OSError:
        return None


def state_path():
    candidate = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state")
    if not candidate.is_absolute():
        raise OSError("relative XDG_STATE_HOME is unsupported")
    return candidate / "aether-fleet"


def save(path, commit, rows):
    doc = {"schema": 1, "build": commit, "samples": list(rows)}
    fd, temporary = tempfile.mkstemp(prefix=".rolling.", dir=path.parent)
    try:
        with os.fdopen(fd, "w") as out:
            json.dump(doc, out, separators=(",", ":"))
            out.write("\n")
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def record(cmd, commit):
    dest = state_path()
    dest.mkdir(mode=0o700, parents=True, exist_ok=True)
    meta = dest.lstat()
    if not stat.S_ISDIR(meta.st_mode) or meta.st_uid != os.getuid() or meta.st_mode & 0o077:
        raise OSError("unsafe Fleet diagnostics directory")
    lock = os.open(dest / "recorder.lock", os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    try:
        m = os.fstat(lock)
        if not stat.S_ISREG(m.st_mode) or m.st_uid != os.getuid() or m.st_mode & 0o077:
            raise OSError("unsafe Fleet diagnostics lock")
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        reader,writer=socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        with reader, writer:
            return collect(cmd, commit, dest / "rolling.json", reader, writer)
    finally:
        os.close(lock)


def collect(cmd, commit, path, reader, writer):
    reader.settimeout(1.0)
    env = dict(os.environ, AETHER_FLEET_JOURNAL_FD=str(writer.fileno()))
    rows = deque(maxlen=WINDOW)
    publish = 0
    dirty = False
    proc = subprocess.Popen(cmd, env=env, pass_fds=(writer.fileno(),))
    writer.close()
    while proc.poll() is None:
        try:
            row = decode(reader.recv(129))
        except socket.timeout:
            row = None
        except OSError:
            proc.wait()
            break
        if row and (not rows or row["elapsed_ms"] > rows[-1]["elapsed_ms"]):
            row["mem_available_mib"] = mem_available()
            rows.append(row)
            dirty = True
        now = time.monotonic()
        if dirty and now >= publish:
            try:
                save(path, commit, rows)
            except OSError:
                # Disk trouble must never stop Aether or queue unbounded data.
                pass
            else:
                dirty = False
            publish = now + 10
    # Drain only the final bounded burst from this session.
    reader.setblocking(False)
    for _ in range(WINDOW):
        try:
            row = decode(reader.recv(129))
        except OSError:
            break
        if row and (not rows or row["elapsed_ms"] > rows[-1]["elapsed_ms"]):
            row["mem_available_mib"] = mem_available()
            rows.append(row)
            dirty = True
    if dirty:
        try:
            save(path, commit, rows)
        except OSError:
            pass
    return proc.returncode


def main():
    binary, commit, *args = sys.argv[1:]
    cmd = [binary, "--fleet-preview", *args]
    if args == ["--diagnostics-path"]:
        print(state_path() / "rolling.json")
        return 0
    if not re.fullmatch("[0-9a-f]{40}", commit):
        return 2
    off = "--no-diagnostics" in args
    if off:
        cmd.remove("--no-diagnostics")
    if not off and not any(x in args for x in ("--private", "--self-test-ui", "--help", "--version")):
        try:
            return record(cmd, commit)
        except OSError as err:
            # Expected failures are before launch. A post-launch disk failure is
            # handled in collect, so it does not relaunch the browser.
            print("Fleet recorder unavailable:", err.strerror or type(err).__name__, file=sys.stderr)
    env = os.environ.copy()
    env.pop("AETHER_FLEET_JOURNAL_FD", None)
    os.execve(binary, cmd, env)


if __name__ == "__main__":
    raise SystemExit(main())
