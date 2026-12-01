import hashlib,json,tempfile,unittest
from pathlib import Path
import managed_bundle as b
import bundle_dispatch as dispatch
import os
import preview_channel as p
def source(parent,tag):
    d=parent/tag;d.mkdir(mode=0o700)
    modes=b.MODES if '0.3.9' in tag else b.FILES
    for name in modes:
        payload=(b"\x7fELF\x02\x01"+b"\0"*12+b"\x3e\x00"+tag.encode()) if name=="aether" else b"pass\n" if name.endswith(".py") else b"#!/bin/sh\nexit 0\n"
        (d/name).write_bytes(payload);(d/name).chmod(0o600)
    raw=json.dumps({"schema":1,"tag":tag,"files":{n:{"size":(d/n).stat().st_size,"sha256":b.sha(d/n)} for n in modes}}).encode()
    (d/"manifest.json").write_bytes(raw);(d/"manifest.json").chmod(0o600)
    return d,hashlib.sha256(raw).hexdigest()
class Tests(unittest.TestCase):
    def setUp(self):
        t=tempfile.TemporaryDirectory();self.addCleanup(t.cleanup);self.root=Path(t.name)/"install";self.root.mkdir(mode=0o700);p.select(self.root,"preview")
        self.old=source(Path(t.name),"v0.3.8-preview.1");self.new=source(Path(t.name),"v0.3.9-preview.1")
        self.sentinel=self.root/"profile-sentinel";self.sentinel.write_text("keep")
        b.transact(self.root,*self.old,lambda _:None)
    def test_activate(self):
        self.assertIn("Activated",b.transact(self.root,*self.new,lambda _:None))
        self.assertEqual(b.active(self.root).name,self.new[1]);self.assertTrue((self.root/"slots"/self.old[1]).exists());self.assertEqual(self.sentinel.read_text(),"keep")
    def test_post_health_failure(self):
        calls=[]
        def health(path):
            calls.append(path)
            if len(calls)==2:raise RuntimeError("controlled post failure")
        with self.assertRaises(RuntimeError):b.transact(self.root,*self.new,health)
        self.assertEqual(b.active(self.root).name,self.old[1])
        with self.assertRaises(ValueError):b.transact(self.root,*self.new,lambda _:None)
    def test_pre_health_failure(self):
        def fail(_):raise RuntimeError("pre failure")
        with self.assertRaises(RuntimeError):b.transact(self.root,*self.new,fail)
        self.assertEqual(b.active(self.root).name,self.old[1])
    def test_manifest_tamper(self):
        (self.new[0]/"manifest.json").write_text("{}")
        with self.assertRaises(ValueError):b.transact(self.root,*self.new,lambda _:None)
    def test_payload_tamper(self):
        (self.new[0]/"update_aether.py").write_text("tampered")
        with self.assertRaises(ValueError):b.transact(self.root,*self.new,lambda _:None)
        self.assertEqual(b.active(self.root).name,self.old[1])
    def test_replay(self):
        with self.assertRaises(ValueError):b.transact(self.root,*self.old,lambda _:None)
    def test_preview_optout(self):
        p.select(self.root,"stable")
        with self.assertRaises(ValueError):b.transact(self.root,*self.new,lambda _:None)
    def test_recover_interruption(self):
        old=b.pointer(self.root);b.stage(self.root,*self.new)
        new={"schema":1,"digest":self.new[1],"tag":"v0.3.9-preview.1"}
        p.write_json(self.root/b.JOURNAL,{"schema":1,"previous":old,"candidate":new});p.write_json(self.root/b.POINTER,new)
        with self.assertRaises(ValueError):b.active(self.root)
        self.assertTrue(b.recover(self.root));self.assertEqual(b.active(self.root).name,self.old[1])
    def test_symlink(self):
        target=self.new[0]/"launcher";target.unlink();target.symlink_to(self.old[0]/"launcher")
        with self.assertRaises(ValueError):b.transact(self.root,*self.new,lambda _:None)
    def test_live_lock_blocks_activation(self):
        fd=dispatch.shared_lock(self.root)
        try:
            self.assertTrue(os.get_inheritable(fd))
            with self.assertRaises(BlockingIOError):b.transact(self.root,*self.new,lambda _:None)
        finally:os.close(fd)
        b.transact(self.root,*self.new,lambda _:None)
    def test_companion_tamper(self):
        b.transact(self.root,*self.new,lambda _:None)
        (b.active(self.root)/'calibrate.py').write_text('bad')
        with self.assertRaises(ValueError):b.active(self.root)
    def test_journal_invalid_path(self):
        p.write_json(self.root/b.JOURNAL,{'schema':1,'previous':{'schema':1,'digest':'../escape','tag':'v0.3.8-preview.1'},'candidate':b.pointer(self.root)})
        with self.assertRaises(ValueError):b.recover(self.root)
    def test_active_tamper(self):
        (b.active(self.root)/"launcher").write_text("corrupt")
        with self.assertRaises(ValueError):b.active(self.root)
if __name__=="__main__":unittest.main()
