"""Regression witnesses for the staging/activation transaction (no network)."""
import hashlib, io, json, tempfile, unittest
from pathlib import Path
from unittest.mock import patch
import managed_activation as a
import preview_channel as p
import update_aether as u

def body(v):
    return b"\x7fELF\x02\x01"+b"\0"*12+b"\x3e\x00"+v.encode()

def release(v):
    tag="v"+v
    data=body(v)
    return {"draft":False,"prerelease":False,"tag_name":tag,"target_commitish":"a"*40,
            "assets":[{"name":p.ASSET,"state":"uploaded",
                       "browser_download_url":f"https://github.com/{p.REPO}/releases/download/{tag}/{p.ASSET}",
                       "size":len(data),"digest":"sha256:"+hashlib.sha256(data).hexdigest()}]}

class DeliveryTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.r=Path(self.tmp.name)
        self.b=self.r/"aether"
        self.b.write_bytes(body("0.3.15"))
        self.b.chmod(0o700)
        self.profile=self.r/"profile-sentinel"
        self.profile.write_bytes(b"preserve")

    def version(self,path):
        return path.read_bytes()[20:].decode()

    def stage(self,v):
        meta=release(v)
        def open_url(url,accept):
            return io.BytesIO(json.dumps(meta).encode() if url==u.API else body(v))
        # CI runs as a normal user; no uid spoofing and no network.
        with patch.object(u,"open_url",side_effect=open_url), patch.object(u,"binary_version",side_effect=self.version):
            u.run(self.r,force=True)
        self.assertEqual(p.read_json(self.r/a.RECEIPT)["tag"],"v"+v)
        self.assertEqual((self.r/a.PENDING).read_bytes(),body(v))

    def activate(self,v):
        def health(path):
            self.assertEqual(path.read_bytes(),body(v))
        self.assertIn("Activated",a.activate(self.r,self.version,health))
        self.assertEqual(self.b.read_bytes(),body(v))
        self.assertEqual(self.profile.read_bytes(),b"preserve")

    def test_two_explicit_successive_stable_updates(self):
        self.stage("0.3.16")
        self.assertEqual(self.b.read_bytes(),body("0.3.15"))
        self.assertFalse((self.r/a.BACKUP).exists())
        self.activate("0.3.16")
        self.assertEqual((self.r/a.BACKUP).read_bytes(),body("0.3.15"))
        self.stage("0.3.17")
        self.assertEqual(self.b.read_bytes(),body("0.3.16"))
        self.activate("0.3.17")
        self.assertEqual((self.r/a.BACKUP).read_bytes(),body("0.3.16"))

    def test_completed_activation_with_unclean_staging_slot(self):
        self.stage("0.3.16")
        receipt=p.read_json(self.r/a.RECEIPT)
        self.activate("0.3.16")
        # Model interruption after commit, before removal of the staging slot.
        (self.r/a.PENDING).write_bytes(body("0.3.16"))
        (self.r/a.PENDING).chmod(0o600)
        p.write_json(self.r/a.RECEIPT,receipt)
        self.stage("0.3.17")
        self.assertEqual(self.b.read_bytes(),body("0.3.16"))
        self.activate("0.3.17")

    def test_identity_change_after_health_rolls_back(self):
        self.stage("0.3.16")
        def health(path):
            if path==self.b:path.write_bytes(body("0.3.99"))
        with self.assertRaisesRegex(ValueError,"identity changed"):
            a.activate(self.r,self.version,health)
        self.assertEqual(self.b.read_bytes(),body("0.3.15"))
        self.assertFalse((self.r/a.JOURNAL).exists())
        self.assertFalse((self.r/a.ACTIVE).exists())
        self.assertEqual(self.profile.read_bytes(),b"preserve")

if __name__=="__main__":unittest.main()
