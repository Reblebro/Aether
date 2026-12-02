"""Independent Launchpoint Linux receipt gate; no publishing or installer changes.

Use only receipts from the same trusted CI run as the supplied binary.
This validates receipt semantics and identity, not authenticity of arbitrary logs.
Windows Dispatch, signing, and installer/updater acceptance remain separate gates.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path

OLD_SHA = "66e920ee51a22c7b3f1cd9922e9acc3d3055fbbcd10bb5bb2a1c2269e3ce3ccb"
PANEL_FLAGS = ("duplicate_rejected", "cancelled_one", "draft_preserved",
               "attachment_preserved", "clipboard_preserved", "emergency_stop_persisted",
               "prompt_maker_persisted", "structured_preview_cancelled_without_queue",
               "restart_persistence", "private_isolation")
MIGRATION_FLAGS = ("legacy_binary_only_update", "embedded_helper_migration",
                   "second_verified_approved_update", "profile_cookie_localstorage",
                   "ordered_addresses", "original_launcher_preserved")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def object_json(raw):
    def pairs(items):
        result = {}
        for k, v in items:
            require(k not in result, "duplicate receipt key: " + k)
            result[k] = v
        return result
    result = json.loads(raw, object_pairs_hook=pairs,
                        parse_constant=lambda _: (_ for _ in ()).throw(ValueError("nonfinite JSON")))
    require(type(result) is dict, "receipt must be an object")
    return result


def read_bounded(path):
    with path.open("rb") as stream:
        data = stream.read(2*1024*1024+1)
    require(len(data) <= 2*1024*1024, "receipt exceeds bound")
    return data


def migration_receipt(raw):
    # The migration script emits one machine-readable final record. A second
    # identity-bearing record is ambiguous even if the last one appears green.
    receipts = []
    for line in raw.splitlines():
        if line.lstrip().startswith(b"{"):
            row = object_json(line)
            if "historical_binary" in row or "candidate_sha256" in row:
                receipts.append(row)
    require(len(receipts) == 1, "expected one migration receipt")
    return receipts[0]


def validate(binary_sha, panel, migration, version):
    require(type(binary_sha) is str and re.fullmatch("[a-f0-9]{64}", binary_sha),
            "invalid binary digest")
    require(type(version) is str and re.fullmatch(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)", version),
            "invalid version")
    require(panel.get("status") == "passed" and panel.get("binary_sha256") == binary_sha,
            "panel failed or tested different bytes")
    require(all(panel.get(k) is True for k in PANEL_FLAGS), "missing panel behavior gate")
    counts = panel.get("counts")
    require(type(counts) is list and len(counts) == 4, "four exact scale batches required")
    total = 0
    for row, n in zip(counts, (4, 16, 24, 48)):
        total += n
        require(type(row) is dict and row.get("status") == "passed" and
                all(type(row.get(k)) is int and row[k] == v for k, v in
                    (("workers", n), ("queued_this_batch", n), ("queued_total", total))),
                "incorrect scale or queue totals")
    require(migration.get("historical_binary") == OLD_SHA and
            migration.get("candidate_sha256") == binary_sha,
            "migration tested different binary")
    require(all(migration.get(k) is True for k in MIGRATION_FLAGS),
            "missing historical migration gate")
    require(migration.get("production_authorized") is False, "not a fixture migration")
    successor = migration.get("successor_sha256")
    require(type(successor) is str and re.fullmatch("[a-f0-9]{64}", successor) and
            successor not in (OLD_SHA, binary_sha), "successor identity")
    a, b, c = map(int, version.split("."))
    require(migration.get("successor_helper_version") == f"{a}.{b}.{c+1}", "wrong successor version")
    return dict(format="aether-launchpoint-linux-acceptance-v1", binary_sha256=binary_sha,
                historical_sha256=OLD_SHA, successor_sha256=successor, version=version,
                workers=[4, 16, 24, 48], queued=total, panel_verified=True,
                migration_verified=True, production_authorized=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--panel", type=Path, required=True)
    parser.add_argument("--migration", type=Path, required=True)
    parser.add_argument("--version", required=True)
    args = parser.parse_args()
    print(json.dumps(validate(digest(args.binary), object_json(read_bounded(args.panel)),
                              migration_receipt(read_bounded(args.migration)), args.version),
                     sort_keys=True))


if __name__ == "__main__":
    main()
