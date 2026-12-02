#!/usr/bin/env python3
"""Velocity independent release-order witness; no network or publication side effects.

Run from the repository root: python3 tools/velocity_release_order.py --self-test
Workflow integration: python3 tools/velocity_release_order.py "$tag" "$latest"
Keep strict stable tags for the NEW release. A historically misclassified preview
may be the Latest endpoint value; order it with the existing preview grammar,
not by weakening updater channel selection. Reject unknown tags and downgrades.
"""
import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from preview_channel import tag_key

STABLE = re.compile(r"v(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\Z")

def require_successor(candidate, latest):
    if not isinstance(candidate, str) or not STABLE.fullmatch(candidate):
        raise ValueError("candidate must have a canonical stable tag")
    if tag_key(candidate) <= tag_key(latest):
        raise ValueError("candidate must be newer than current Latest")


def self_test():
    import unittest
    from preview_channel import choose
    class ReleaseOrder(unittest.TestCase):
        def test_legacy_latest(self):
            require_successor("v0.3.18", "v0.3.14-preview.1")
        def test_same_number_promotion(self):
            require_successor("v0.3.14", "v0.3.14-preview.1")
        def test_normal_successor(self):
            require_successor("v0.3.18", "v0.2.13")
        def test_non_successors(self):
            for latest in ("v0.3.18", "v0.3.19", "v0.3.19-preview.1"):
                with self.subTest(latest=latest), self.assertRaises(ValueError):
                    require_successor("v0.3.18", latest)
        def test_invalid_tags(self):
            for candidate, latest in (("v0.3.18-preview.1", "v0.3.14"), ("v00.3.18", "v0.3.14"), ("v0.3.18", "unrecognized")):
                with self.subTest(candidate=candidate, latest=latest), self.assertRaises(ValueError):
                    require_successor(candidate, latest)
        def test_misclassified_preview_still_rejected(self):
            release = {"tag_name":"v0.3.14-preview.1", "draft":False, "prerelease":False, "assets":[]}
            for channel in ("stable", "preview"):
                self.assertIsNone(choose([release], tag_key("v0.3.13"), channel))
        def test_canonical_stable_asset_eligible(self):
            tag = "v0.3.18"
            asset = {"name":"aether-linux-x86_64", "state":"uploaded", "size":100, "digest":"sha256:"+"a"*64, "browser_download_url":f"https://github.com/Reblebro/Aether/releases/download/{tag}/aether-linux-x86_64"}
            release = {"tag_name":tag, "draft":False, "prerelease":False, "assets":[asset]}
            self.assertEqual(choose([release], tag_key("v0.3.13"), "stable")["tag"], tag)
    result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(ReleaseOrder))
    return 0 if result.wasSuccessful() else 1

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", nargs="?")
    parser.add_argument("latest", nargs="?")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        sys.exit(self_test())
    if args.candidate is None or args.latest is None:
        parser.error("candidate and latest required")
    try:
        require_successor(args.candidate, args.latest)
    except (ValueError, TypeError) as exc:
        sys.exit(str(exc))
    print("Release order accepted")
