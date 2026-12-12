import hashlib,os,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import preview_channel as p
import managed_activation as a
def payload(n):return b"\x7fELF\x02\x01"+b"\0"*12+b"\x3e\x00"+n.encode()
OLD=payload("0.3.5");NEW=payload("0.3.6")
class ActivationTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup);self.r=Path(self.tmp.name);self.b=self.r/"aether"
        self.b.write_bytes(OLD);self.b.chmod(0o700);p.select(self.r,"preview")
        self.spec={"schema":1,"launcher_schema":1,"tag":"v0.3.6-preview.1","url":f"https://github.com/{p.REPO}/releases/download/v0.3.6-preview.1/{p.ASSET}","size":len(NEW),"sha256":hashlib.sha256(NEW).hexdigest(),"commit":"a"*40}
        pending=self.r/a.PENDING;pending.write_bytes(NEW);pending.chmod(0o600);p.write_json(self.r/a.RECEIPT,self.spec)
        self.profile=self.r/"profile-sentinel";self.profile.write_bytes(b"untouched")
    def version(self,path):return path.read_bytes()[20:].decode()
    def health(self,path):self.assertEqual(path.read_bytes(),NEW)
    def test_success(self):
        self.assertIn("Activated",a.activate(self.r,self.version,self.health))
        self.assertEqual(self.b.read_bytes(),NEW);self.assertEqual((self.r/a.BACKUP).read_bytes(),OLD)
        self.assertEqual(p.read_json(self.r/a.ACTIVE)["tag"],self.spec["tag"]);self.assertFalse((self.r/a.JOURNAL).exists());self.assertFalse((self.r/a.PENDING).exists());self.assertEqual(self.profile.read_bytes(),b"untouched")
    def test_prehealth_failure(self):
        with self.assertRaises(RuntimeError):a.activate(self.r,self.version,lambda _:self.fail_health())
        self.assertEqual(self.b.read_bytes(),OLD);self.assertFalse((self.r/a.JOURNAL).exists())
    def fail_health(self):raise RuntimeError("health failed")
    def test_posthealth_rollback(self):
        def health(path):
            if path==self.b:self.fail_health()
        with self.assertRaises(RuntimeError):a.activate(self.r,self.version,health)
        self.assertEqual(self.b.read_bytes(),OLD);self.assertFalse((self.r/a.ACTIVE).exists());self.assertFalse((self.r/a.JOURNAL).exists());self.assertEqual(self.profile.read_bytes(),b"untouched")
    def test_corrupt_pending(self):
        (self.r/a.PENDING).write_bytes(b"bad")
        with self.assertRaises(ValueError):a.activate(self.r,self.version,lambda _:self.fail("executed corrupt payload"))
        self.assertEqual(self.b.read_bytes(),OLD)
    def test_interrupted_activation(self):
        previous=self.r/a.BACKUP;previous.write_bytes(OLD);previous.chmod(0o700)
        self.b.write_bytes(NEW)
        p.write_json(self.r/a.JOURNAL,{"schema":1,"previous_sha256":p.digest_file(previous),"previous_receipt":None,"next":self.spec})
        self.assertIn("Recovered",a.activate(self.r,self.version,self.health))
        self.assertEqual(self.b.read_bytes(),OLD)
    def test_stable_opt_out(self):
        p.select(self.r,"stable")
        with self.assertRaises(ValueError):a.activate(self.r,self.version,self.health)
        self.assertEqual(self.b.read_bytes(),OLD)
    def test_replay(self):
        self.b.write_bytes(NEW)
        with self.assertRaises(ValueError):a.activate(self.r,self.version,self.health)
    def test_bad_backup_fails_closed(self):
        p.write_json(self.r/a.JOURNAL,{"schema":1,"previous_sha256":"a"*64,"previous_receipt":None})
        with self.assertRaises(FileNotFoundError):a.activate(self.r,self.version,self.health)
    def test_wrong_version(self):
        self.spec["tag"]="v0.3.7-preview.1";self.spec["url"]=f"https://github.com/{p.REPO}/releases/download/{self.spec['tag']}/{p.ASSET}";p.write_json(self.r/a.RECEIPT,self.spec)
        with self.assertRaises(ValueError):a.activate(self.r,self.version,self.health)
        self.assertEqual(self.b.read_bytes(),OLD)
class DisplayIsolationTests(unittest.TestCase):
    def test_virtual_display_selected(self):
        with patch.object(a.shutil,"which",side_effect=lambda n:"/usr/bin/"+n),patch.object(a,"isolated_smoke") as quiet,patch.object(a,"smoke_on_display") as visible:
            a.smoke(Path("/tmp/candidate"))
            quiet.assert_called_once_with(Path("/tmp/candidate"),"/usr/bin/xvfb-run")
            visible.assert_not_called()
    def test_no_visible_retry_when_isolation_fails(self):
        with patch.object(a.shutil,"which",side_effect=lambda n:"/usr/bin/"+n),patch.object(a,"isolated_smoke",side_effect=RuntimeError("probe failed")),patch.object(a,"smoke_on_display") as visible:
            with self.assertRaises(RuntimeError):a.smoke(Path("/tmp/candidate"))
            visible.assert_not_called()
    def test_no_virtual_display_refuses_visible_checks(self):
        with patch.object(a.shutil,"which",return_value=None),patch.object(a,"smoke_on_display") as visible:
            with self.assertRaisesRegex(RuntimeError,"Quiet update requires"):a.smoke(Path("/tmp/candidate"))
            visible.assert_not_called()
if __name__=="__main__":unittest.main()
