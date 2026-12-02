#!/usr/bin/env python3
"""Compile complete owner-review directive metadata into existing Aether v1 text.
Pure transformation: no queue writes, network, conversation addresses or authority.
Portable authoring tool; native Windows Dispatch is a separate requirement.
"""
import argparse
import json
import re
import sys
from pathlib import Path

FORMAT = "naroth-directive-authoring-v1"
PROJECTS = {"Naroth", "Aether", "Parallax", "!Scale", "Nexio", "Voramnia", "Moros"}
FIXED = {"Naroth": "Run Naroth Swarm", "Aether": "Run Aether Swarm",
         "Parallax": "Run Parallax IPA Swarm"}
FIELDS = {"format", "project", "directive_id", "objective", "repository",
          "verified_baseline", "worker_assignments", "shared_requirements",
          "acceptance_tests", "reserve_assignments", "dependencies", "owner_authorization"}
MAX_JSON = 256000

def need(ok, reason):
    if not ok:
        raise ValueError(reason)

def text(value, limit):
    need(type(value) is str and value.strip() and len(value.encode("utf-8")) <= limit
         and all(ord(c) >= 32 or c in "\n\t\r" for c in value)
         and "\x7f" not in value, "invalid directive text")
    return value

def lines(values, required=True):
    need(type(values) is list and (1 if required else 0) <= len(values) <= 64,
         "invalid requirements list")
    for item in values:
        text(item, 8000)
    return values

def assignments(rows, required=True):
    need(type(rows) is list and (1 if required else 0) <= len(rows) <= 1000,
         "invalid assignment list")
    workers = set()
    for row in rows:
        need(type(row) is dict and set(row) == {"worker", "assignment"},
             "invalid assignment fields")
        n = row["worker"]
        need(type(n) is int and 1 <= n <= 1000 and n not in workers,
             "invalid or duplicate worker")
        workers.add(n)
        text(row["assignment"], 8000)
    return workers

def parse(raw):
    need(type(raw) is bytes and 0 < len(raw) <= MAX_JSON, "document bounds")
    def pairs(items):
        result = {}
        for key, value in items:
            need(key not in result, "duplicate JSON key")
            result[key] = value
        return result
    def bad_constant(value):
        raise ValueError("nonfinite JSON")
    return json.loads(raw.decode("utf-8"), object_pairs_hook=pairs,
                      parse_constant=bad_constant)

def compile_directive(doc):
    """Compile explicit selected-worker routing. No unregistered target is created.
    The native router still verifies registry membership and requires owner approval.
    Metadata records claims; it does not independently verify the Git baseline.
    """
    need(type(doc) is dict and set(doc) == FIELDS and doc["format"] == FORMAT,
         "directive schema")
    p, ident = doc["project"], doc["directive_id"]
    need(type(p) is str and p in PROJECTS, "unknown project")
    need(type(ident) is str and re.fullmatch(r"[A-Za-z0-9_.-]{1,128}", ident),
         "directive identifier")
    need(type(doc["repository"]) is str and
         re.fullmatch(r"[A-Za-z0-9_.-]{1,100}/[A-Za-z0-9_.-]{1,100}", doc["repository"]),
         "repository identity")
    need(type(doc["verified_baseline"]) is str and
         re.fullmatch("[a-f0-9]{40}", doc["verified_baseline"]), "baseline commit")
    need(doc["owner_authorization"] == "review_required",
         "authoring cannot grant authorization")
    text(doc["objective"], 16000)
    workers = assignments(doc["worker_assignments"])
    reserve = assignments(doc["reserve_assignments"], required=False)
    need(reserve <= workers, "reserve assignment must target a selected worker")
    for name in ("shared_requirements", "acceptance_tests", "dependencies"):
        lines(doc[name], required=name != "dependencies")
    # Always use explicit worker subset, even for a default four-worker project:
    # a future registry expansion must not silently add destinations to this batch.
    selected = ",".join(str(n) for n in sorted(workers))
    body = json.dumps(doc, ensure_ascii=False, sort_keys=True, indent=2,
                      allow_nan=False)
    need(len(body.encode("utf-8")) <= 240000, "directive body exceeds native limit")
    header = ("AETHER-DIRECTIVE/1\nCommand: Continue selected workers\n"
              f"ID: {ident}\nProject: {p}\nWorkers: {selected}")
    need(len(header.encode("utf-8")) <= 4096, "selected worker header exceeds native limit")
    payload = (header + "\n\n" + body).encode("utf-8")
    need(len(payload) <= 244096, "native envelope exceeds limit")
    return payload

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("document", type=Path)
    args = parser.parse_args()
    try:
        with args.document.open("rb") as f:
            raw = f.read(MAX_JSON + 1)
        result = compile_directive(parse(raw))
        sys.stdout.buffer.write(result)
    except (ValueError, UnicodeError, OSError, RecursionError) as exc:
        print("Directive refused: " + type(exc).__name__, file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
