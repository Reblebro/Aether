import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
source = here / "fleet-pop-trace.py"
spec = importlib.util.spec_from_file_location("trace", source)
trace = importlib.util.module_from_spec(spec)
spec.loader.exec_module(trace)
assert trace.allowed("AETHER_FLEET batch_done ms=123.4 clicked=12 skipped=0 unknown=0")
assert not trace.allowed("AETHER_FLEET batch_done ms=123.4 token=https://chatgpt.com/c/secret")
assert not trace.allowed("session id and draft at https://example.invalid")
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    test = root / "fake-aether"
    test.write_text("#!/bin/sh\nprintf '%s\\n' 'private-draft-test-marker https://example.invalid/id' 'AETHER_PERF shell_shown ms=1.2'\n")
    test.write_text(test.read_text() + """test "$1" = --fleet-preview || exit 33
printf '%s\n' 'AETHER_FLEET observed ms=606.5 worker=4 state=5 click_known=1 after_click_ms=500.0'
""")
    test.chmod(0o700)
    report = root / "trace.jsonl"
    subprocess.run([sys.executable, str(source), "--binary", str(test),
                    "--commit", "a" * 40, "--report", str(report)], check=True)
    data = report.read_text()
    assert "private-draft-test-marker" not in data and "example.invalid" not in data
    assert any(r.get("line") == "AETHER_PERF shell_shown ms=1.2" for r in map(json.loads, data.splitlines()))
    assert any("state=5 click_known=1" in r.get("line", "") for r in map(json.loads, data.splitlines()))
    assert os.stat(report).st_mode & 0o077 == 0
print("PASS only approved telemetry is retained; report is owner-readable only")
