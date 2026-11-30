import hashlib
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import io
import update_aether as u

def release(tag="v0.2.8", body=b"binary"):
    return {"draft": False, "prerelease": False, "tag_name": tag,
            "assets": [{"name": u.ASSET, "state": "uploaded",
                        "browser_download_url": f"https://github.com/{u.REPO}/releases/download/{tag}/{u.ASSET}",
                        "size": len(body), "digest": "sha256:" + hashlib.sha256(body).hexdigest()}]}

class UpdaterTests(unittest.TestCase):
    def test_newer(self):
        self.assertEqual(u.asset_spec(release(), "0.2.7")[3], (0, 2, 8))
    def test_no_downgrade(self):
        self.assertIsNone(u.asset_spec(release(), "0.2.9"))
    def test_no_equal(self):
        self.assertIsNone(u.asset_spec(release(), "0.2.8"))
    def test_preview(self):
        data = release()
        data["prerelease"] = True
        with self.assertRaises(ValueError): u.asset_spec(data, "0.2.7")
    def test_draft(self):
        data = release()
        data["draft"] = True
        with self.assertRaises(ValueError): u.asset_spec(data, "0.2.7")
    def test_digest_required(self):
        data = release()
        data["assets"][0]["digest"] = None
        with self.assertRaises(ValueError): u.asset_spec(data, "0.2.7")
    def test_bad_url(self):
        data = release()
        data["assets"][0]["browser_download_url"] = "https://evil.example/aether"
        with self.assertRaises(ValueError): u.asset_spec(data, "0.2.7")
    def test_redirect_scope(self):
        self.assertTrue(u.valid_url("https://release-assets.githubusercontent.com/a"))
        self.assertFalse(u.valid_url("https://github.com.evil.example/a"))
        self.assertFalse(u.valid_url("http://github.com/a"))
        self.assertFalse(u.valid_url("https://user@github.com/a"))
    def test_corrupt_asset_preserves_binary(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            binary = root / "aether"
            binary.write_bytes(b"old")
            with patch.object(u, "open_url", return_value=io.BytesIO(b"wrong!")):
                with self.assertRaises(ValueError): u.fetch_binary(u.asset_spec(release(), "0.2.7"), root, binary)
            self.assertEqual(binary.read_bytes(), b"old")
            self.assertEqual(list(root.iterdir()), [binary])
    def test_atomic_install(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            binary = root / "aether"
            binary.write_bytes(b"old")
            with patch.object(u, "open_url", return_value=io.BytesIO(b"binary")), patch.object(u, "binary_version", side_effect=["0.2.8","0.2.7"]):
                u.fetch_binary(u.asset_spec(release(), "0.2.7"), root, binary)
            self.assertEqual(binary.read_bytes(), b"binary")
            self.assertEqual((root / "aether.previous").read_bytes(), b"old")

if __name__ == "__main__":
    unittest.main()
