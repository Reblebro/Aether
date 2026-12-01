"""Exercise the exact installed launcher without internet or a browser engine."""
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest

LAUNCHER = Path(__file__).with_name("install-linux.sh").read_text().split("<<'LAUNCH'\n", 1)[1].split("\nLAUNCH\n", 1)[0]

class LauncherTests(unittest.TestCase):
    def test_launch_is_not_blocked_and_special_modes_do_not_update(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            root = home / ".local/share/aether"
            root.mkdir(parents=True)
            launcher = home / "launcher"
            launcher.write_text(LAUNCHER + "\n")
            binary = root / "aether"
            binary.write_text("#!/bin/sh\nprintf '%s\\n' \"$@\"\n")
            binary.chmod(0o700)
            (root / "update_aether.py").write_text(
                "import pathlib,sys,time\n"
                "p=pathlib.Path(__file__).parent\n"
                "(p/'started').write_text(repr(sys.argv[1:]))\n"
                "deadline=time.monotonic()+8\n"
                "while not (p/'release').exists() and time.monotonic()<deadline: time.sleep(.03)\n"
                "(p/'finished').touch()\n")
            env = dict(os.environ, HOME=tmp)
            def launch(*args):
                return subprocess.run(["bash",str(launcher),*args],env=env,capture_output=True,text=True,check=True,timeout=3)
            def wait(path):
                deadline=time.monotonic()+5
                while not path.exists() and time.monotonic()<deadline: time.sleep(.03)
                self.assertTrue(path.exists(),str(path))
            try:
                for flag in ("--private","--version","--help","--self-test-ui"):
                    self.assertEqual(launch(flag).stdout.strip(),flag)
                self.assertFalse((root/"started").exists())
                self.assertEqual(launch("--open","https://example.com").stdout.splitlines(),["--open","https://example.com"])
                wait(root/"started")
                self.assertEqual((root/"started").read_text(),"[]")
                self.assertFalse((root/"finished").exists(),"launcher waited for updater")
            finally:
                (root/"release").touch()
                if (root/"started").exists(): wait(root/"finished")

if __name__ == "__main__":
    unittest.main()
