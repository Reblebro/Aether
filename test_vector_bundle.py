"""Explicit migration guards, using only temporary directories and fixtures."""
import errno,hashlib,os,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import bundle_admin as admin
import managed_activation as a
import preview_channel as p

class MigrationGuards(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.home=Path(self.tmp.name)
        self.legacy=self.home/".local/share/aether"
        self.legacy.mkdir(mode=0o700,parents=True)
        self.binary=self.legacy/"aether"
        self.binary.write_bytes(b"historical")
        self.binary.chmod(0o700)
    def test_first_migration_no_downgrade_or_same_version_unknown_identity(self):
        with patch.object(admin.u,"binary_version",return_value="0.3.14"):
            for tag in ("v0.3.13-preview.1","v0.3.14-preview.1","v0.3.14"):
                with self.subTest(tag=tag),self.assertRaisesRegex(ValueError,"newer"):
                    admin.require_newer_than_legacy(self.home,tag)
            admin.require_newer_than_legacy(self.home,"v0.3.16-preview.1")
    def test_verified_same_numeric_preview_successor(self):
        p.write_json(self.legacy/"migration-receipt.json",{"tag":"v0.3.14-preview.1","sha256":p.digest_file(self.binary)})
        with patch.object(admin.u,"binary_version",return_value="0.3.14"):
            admin.require_newer_than_legacy(self.home,"v0.3.14-preview.2")
            with self.assertRaises(ValueError):
                admin.require_newer_than_legacy(self.home,"v0.3.14-preview.1")
    def test_atomic_replacement_disk_full_preserves_old_launcher(self):
        launcher=self.home/"launcher";launcher.write_bytes(b"old");launcher.chmod(0o700)
        with patch.object(admin.os,"fsync",side_effect=OSError(errno.ENOSPC,"fixture disk full")):
            with self.assertRaises(OSError):admin.atomic_bytes(launcher,b"new",0o700)
        self.assertEqual(launcher.read_bytes(),b"old")
        self.assertFalse(list(self.home.glob(".photon-*")))
    def test_unsafe_legacy_binary_rejected_before_execution(self):
        self.binary.chmod(0o777)
        with patch.object(admin.u,"binary_version") as probe:
            with self.assertRaises(ValueError):admin.require_newer_than_legacy(self.home,"v0.3.16-preview.1")
            probe.assert_not_called()

if __name__=="__main__":unittest.main()
