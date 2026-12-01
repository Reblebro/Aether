import hashlib,io,tempfile,unittest
from pathlib import Path
import preview_channel as p
BODY=b"\x7fELF\x02\x01"+b"\0"*12+b"\x3e\x00"+b"fixture"
def release(tag,body=BODY):
    return {"draft":False,"prerelease":"-preview." in tag,"tag_name":tag,"target_commitish":"a"*40,"assets":[{"name":p.ASSET,"state":"uploaded","browser_download_url":f"https://github.com/{p.REPO}/releases/download/{tag}/{p.ASSET}","size":len(body),"digest":"sha256:"+hashlib.sha256(body).hexdigest()}]}
class Tests(unittest.TestCase):
    def test_default_and_opt_in(self):
        with tempfile.TemporaryDirectory() as d:
            r=Path(d);self.assertEqual(p.selected(r),"stable");p.select(r,"preview");self.assertEqual(p.selected(r),"preview");p.select(r,"stable");self.assertEqual(p.selected(r),"stable")
    def test_order(self):
        self.assertLess(p.tag_key("v0.3.5-preview.9"),p.tag_key("v0.3.5-preview.10"))
        self.assertLess(p.tag_key("v0.3.5-preview.10"),p.tag_key("v0.3.5"))
        self.assertLess(p.tag_key("v0.3.5"),p.tag_key("v0.3.6-preview.1"))
        for tag in ("v0.3.5-preview.0","v0.3.5-preview.01","0.3.5","v00.3.5","v0.3.5\n"):
            with self.assertRaises(ValueError):p.tag_key(tag)
    def test_policy(self):
        current=p.tag_key("v0.3.5-preview.1")
        releases=[release("v0.3.4"),release("v0.3.6-preview.2"),release("v0.3.6-preview.10"),release("v0.3.5")]
        self.assertEqual(p.choose(releases,current,"stable")["tag"],"v0.3.5")
        self.assertEqual(p.choose(releases,current,"preview")["tag"],"v0.3.6-preview.10")
        self.assertIsNone(p.choose([release("v0.3.4")],current,"preview"))
    def test_ambiguity_and_asset_rejection(self):
        current=p.tag_key("v0.3.5")
        a=release("v0.3.6-preview.1")
        with self.assertRaises(ValueError):p.choose([a,a],current,"preview")
        a["assets"]*=2
        with self.assertRaises(ValueError):p.choose([a],current,"preview")
        a["assets"]=[]
        with self.assertRaises(ValueError):p.choose([a],current,"preview")
    def test_receipt_identity(self):
        with tempfile.TemporaryDirectory() as d:
            r=Path(d);b=r/"aether";b.write_bytes(BODY)
            self.assertEqual(p.installed_key(r,b,"0.3.5"),p.tag_key("v0.3.5"))
            p.write_json(r/"migration-receipt.json",{"tag":"v0.3.5-preview.1","sha256":p.digest_file(b)})
            self.assertEqual(p.installed_key(r,b,"0.3.5"),p.tag_key("v0.3.5-preview.1"))
            b.write_bytes(b"changed");self.assertEqual(p.installed_key(r,b,"0.3.5"),p.tag_key("v0.3.5"))
    def test_stage_never_executes_or_replaces_active(self):
        with tempfile.TemporaryDirectory() as d:
            r=Path(d);b=r/"aether";b.write_bytes(b"installed")
            spec=p.choose([release("v0.3.6-preview.1")],p.tag_key("v0.3.5"),"preview")
            with self.assertRaises(ValueError):p.stage(r,spec,lambda *_:io.BytesIO(b"corrupt"))
            self.assertFalse((r/"aether.pending").exists())
            self.assertIn("Verified bytes staged",p.stage(r,spec,lambda *_:io.BytesIO(BODY)))
            self.assertEqual(b.read_bytes(),b"installed")
            self.assertEqual((r/"aether.pending").stat().st_mode&0o777,0o600)
            self.assertIn("Already staged",p.stage(r,spec,lambda *_:self.fail("unexpected download")))
            later=p.choose([release("v0.3.7-preview.1")],p.tag_key("v0.3.5"),"preview")
            self.assertIn("Other release",p.stage(r,later,lambda *_:self.fail("unexpected overwrite")))
    def test_interrupted_receipt(self):
        with tempfile.TemporaryDirectory() as d:
            r=Path(d);pending=r/"aether.pending";pending.write_bytes(b"interrupted");pending.chmod(0o600)
            spec=p.choose([release("v0.3.6-preview.1")],p.tag_key("v0.3.5"),"preview")
            p.stage(r,spec,lambda *_:io.BytesIO(BODY))
            self.assertEqual(p.read_json(r/"staged-release.json"),spec)
if __name__=="__main__":unittest.main()
