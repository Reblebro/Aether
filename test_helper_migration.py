import errno,fcntl,json,os,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import helper_migration as h

class MigrationTests(unittest.TestCase):
    def setUp(self):
        d=tempfile.TemporaryDirectory();self.addCleanup(d.cleanup)
        self.root=Path(d.name);self.binary=self.root/"aether"
        self.binary.write_bytes(b"fixture");self.binary.chmod(0o700)
        self.payload={n:("x="+repr(n)+"\n").encode() for n in h.HELPERS}
        self.old=b"# historical updater\n"
        self.write("update_aether.py",self.old)
    def write(self,n,data):
        p=self.root/n;p.write_bytes(data);p.chmod(0o600)
    def migrate(self,version="0.3.15",payload=None):
        with patch.object(h.subprocess,"check_output",return_value="Aether "+version+"\n"):
            h.migrate_helpers(self.root,version,payload or self.payload)
    def test_legacy_single_helper_migrates_and_backup_retained(self):
        self.migrate()
        self.assertEqual(h.helper_read_marker(self.root),h.helper_receipt("0.3.15",self.payload))
        self.assertEqual({n:(self.root/n).read_bytes() for n in h.HELPERS},self.payload)
        self.assertEqual(next((self.root/"helper-backups").glob("*/update_aether.py")).read_bytes(),self.old)
    def test_idempotent_no_write(self):
        self.migrate()
        with patch.object(h,"helper_write",side_effect=AssertionError("unexpected write")):self.migrate()
    def test_interruption_entrypoint_last_then_retry(self):
        real=h.helper_write
        def interrupted(path,data):
            if path.name=="managed_activation.py" and path.parent==self.root:raise OSError(errno.ENOSPC,"disk full fixture")
            real(path,data)
        with patch.object(h,"helper_write",side_effect=interrupted),self.assertRaises(OSError):self.migrate()
        self.assertEqual((self.root/"update_aether.py").read_bytes(),self.old)
        self.assertFalse((self.root/h.HELPER_MARKER).exists())
        self.migrate()
        self.assertEqual((self.root/"update_aether.py").read_bytes(),self.payload["update_aether.py"])
    def test_reject_symlink_without_writing(self):
        target=self.root/"target";target.write_bytes(b"protected")
        (self.root/"preview_channel.py").symlink_to(target)
        with self.assertRaises(ValueError):self.migrate()
        self.assertEqual(target.read_bytes(),b"protected")
    def test_lock_busy(self):
        fd=os.open(self.root/".update.lock",os.O_CREAT|os.O_RDWR,0o600)
        try:
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            with self.assertRaises(BlockingIOError):self.migrate()
        finally:os.close(fd)
        self.assertEqual((self.root/"update_aether.py").read_bytes(),self.old)
    def test_newer_generation_not_downgraded(self):
        self.migrate("0.3.16")
        self.migrate("0.3.15")
        self.assertEqual(h.helper_read_marker(self.root)["version"],"0.3.16")
    def test_same_version_conflict(self):
        self.migrate()
        changed=dict(self.payload);changed["update_aether.py"]=b"pass\n"
        with self.assertRaisesRegex(ValueError,"identity conflict"):self.migrate(payload=changed)
    def test_binary_changed_no_migration(self):
        with patch.object(h.subprocess,"check_output",return_value="Aether 0.3.99\n"),self.assertRaisesRegex(ValueError,"binary changed"):
            h.migrate_helpers(self.root,"0.3.15",self.payload)
    def test_invalid_payload_compile_before_writes(self):
        invalid=dict(self.payload);invalid["update_aether.py"]=b"if:"
        with self.assertRaises(SyntaxError):self.migrate(payload=invalid)
        self.assertEqual((self.root/"update_aether.py").read_bytes(),self.old)
    def test_activation_journal_refuses(self):
        self.write("activation-journal.json",b"{}")
        with self.assertRaisesRegex(ValueError,"recovery"):self.migrate()
    def test_corrupt_current_set_repair(self):
        self.migrate()
        self.write("managed_activation.py",b"corrupt")
        self.migrate()
        self.assertEqual((self.root/"managed_activation.py").read_bytes(),self.payload["managed_activation.py"])

if __name__=="__main__":unittest.main()
