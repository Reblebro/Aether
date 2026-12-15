import importlib.util
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time

COMMIT = "a" * 40
SCRIPT = Path(__file__).with_name("fleet-rolling.py")


def call(binary, state, *args):
    return subprocess.check_output([sys.executable, str(SCRIPT), str(binary), COMMIT, *args],
                                   text=True, env=dict(os.environ, XDG_STATE_HOME=str(state)), timeout=14)


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    fake = root / "fixture"
    fake.write_text("#!" + sys.executable + "\n" + '''
import os,socket
v=os.getenv("AETHER_FLEET_JOURNAL_FD")
if not v:
    print("no recorder")
else:
    s=socket.socket(fileno=int(v))
    s.send(b"https://example.invalid/private?message=not-a-metric")
    s.send(b"FLEET1 99999999999 6 6 1 1 0\\n")
    for n in range(265):
        s.send(f"FLEET1 {n*2000} 251 6 1 1 0\\n".encode())
''')
    fake.chmod(0o700)
    state = root / "state"
    file = Path(call(fake, state, "--diagnostics-path").strip())
    assert not file.exists()
    assert call(fake, state, "--private").strip() == "no recorder"
    assert call(fake, state, "--no-diagnostics").strip() == "no recorder"
    call(fake, state)
    assert file.stat().st_mode & 0o777 == 0o600
    assert file.parent.stat().st_mode & 0o777 == 0o700
    raw = file.read_text()
    assert len(raw) < 100000 and "example.invalid" not in raw
    doc = json.loads(raw)
    assert doc["schema"] == 2 and doc["build"] == COMMIT
    rows = doc["samples"]
    assert len(rows) == 240 and rows[0]["elapsed_ms"] == 50000 and rows[-1]["elapsed_ms"] == 528000
    assert set(rows[-1]) - {"pressure"} == {"elapsed_ms", "gtk_max_gap_ms", "live_views", "workers", "lite", "load_batch", "mem_available_mib"}
    print("PASS rolling and owner-only; private/off gates; nonnumeric and out-of-bounds inputs excluded")

spec = importlib.util.spec_from_file_location("fleet_rolling", SCRIPT)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    (root / "pressure").mkdir()
    (root / "33").mkdir()
    def counters(cpu, memory, swap, ticks):
        (root / "pressure/cpu").write_text(f"some avg10=0.00 total={cpu}\n")
        (root / "pressure/memory").write_text(f"some avg10=0.00 total={memory}\n")
        (root / "vmstat").write_text(f"pswpin {swap}\npswpout 40\n")
        (root / "33/stat").write_text("33 (private text including ) characters) "
                                     + " ".join(["S"] + ["0"] * 10 + [str(ticks), "0"]))
    window = module.PressureWindow()
    counters(10, 200, 2, 0)
    assert window.sample(33, 10**9, root) is None
    assert window.sample(33, 2 * 10**9, root) is None
    counters(500010, 100200, 9, os.sysconf("SC_CLK_TCK"))
    assert window.sample(33, 3 * 10**9, root) == {
        "window_ms": 2000, "cpu_wait_pct": 25.0, "memory_wait_pct": 5.0,
        "swap_in_pages": 7, "swap_out_pages": 0, "native_cpu_pct_one_core": 50.0}
    counters(1, 100200, 9, os.sysconf("SC_CLK_TCK"))
    assert "cpu_wait_pct" not in window.sample(33, 5 * 10**9, root)
    assert module.PressureWindow().sample(33, 10**9, root/"missing") is None
    print("PASS aggregate deltas and native CPU rate; missing or reset counters omitted")

if len(sys.argv) == 2:
    with tempfile.TemporaryDirectory() as d:
        p = Path(d)
        env = dict(os.environ, HOME=d, XDG_STATE_HOME=str(p/"state"),
                   XDG_DATA_HOME=str(p/"data"), XDG_CACHE_HOME=str(p/"cache"),
                   NO_AT_BRIDGE="1")
        cmd = [sys.executable, str(SCRIPT), sys.argv[1], COMMIT]
        group = subprocess.Popen(cmd, env=env, start_new_session=True)
        try:
            report = p / "state/aether-fleet/rolling.json"
            deadline = time.monotonic() + 12
            while not report.exists() and group.poll() is None and time.monotonic() < deadline:
                time.sleep(0.1)
            assert report.exists(), f"no GTK pulse, browser status {group.poll()}"
            row = json.loads(report.read_text())["samples"][0]
            assert row["gtk_max_gap_ms"] >= 200 and row["live_views"] == 0
            assert row["workers"] == row["lite"] == row["load_batch"] == 0
            print("PASS real Fleet GTK window sends counters without opening WebKit")
        finally:
            try:
                os.killpg(group.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
            group.wait(timeout=5)
