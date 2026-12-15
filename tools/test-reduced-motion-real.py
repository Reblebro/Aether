#!/usr/bin/env python3
"""Verify reduced page effects settle, using the same real WebKit text workload."""
from pathlib import Path
import sys
import runpy

execute = runpy.run_path(str(Path(__file__).with_name("streaming-benchmark.py")))["execute"]

if __name__ == "__main__":
    before, after = (str(Path(x).resolve()) for x in sys.argv[1:])
    for name, binary, mode in (
        ("baseline", before, "reduced-effects"),
        ("candidate", after, "reduced-effects"),
        ("default", after, "system"),
    ):
        for repetition in (1, 2):
            row = execute(binary, mode, repetition, False)
            count = row["css_animation_iterations"]
            running = row["css_animation_running"]
            css_count = row["css_iteration_count"]
            print(f"{name} trial {repetition}: CSS loop events={count}, animation running={running}, "
                  f"CSS iterations={css_count}, rAF p95={row['p95_frame_ms']}ms, text chunks={row['chunks']}", flush=True)
            assert row["late_chunks"] <= 2, row
            if name == "candidate":
                assert (count, running, css_count) == (0, False, "1"), row
            else:
                assert count > 1 and running and css_count == "infinite", row
