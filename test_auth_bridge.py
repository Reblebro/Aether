import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parent
DEPS=Path('/tmp/aether-overdrive-deps/root/usr/bin')

class AuthenticationBridge(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory(prefix='aether-auth-bridge-')
        cls.binary=Path(cls.temp.name)/'auth-bridge'
        flags=subprocess.check_output(['pkg-config','--cflags','--libs','gtk+-3.0'],text=True).split()
        sqlite_flags=[]
        sqlite_deps=Path('/tmp/aether-overdrive-deps/root/usr/lib/x86_64-linux-gnu')
        if (sqlite_deps/'libsqlite3.so').exists():sqlite_flags=['-L'+str(sqlite_deps),'-I/tmp/aether-overdrive-deps/root/usr/include']
        subprocess.run(['cc','-O2','-std=c11','-Wall','-Wextra','-Werror',str(ROOT/'tools/test-auth-bridge.c'),str(ROOT/'core.c'),str(ROOT/'dispatch_store.c'),'-o',str(cls.binary),*flags,*sqlite_flags,'-lsqlite3','-ldl'],check=True)
    @classmethod
    def tearDownClass(cls):cls.temp.cleanup()
    def test_real_callback_and_security_boundaries(self):
        for mode in ('normal','private','cancel','changed','closed','tls','missing','loop'):
            with self.subTest(mode=mode),tempfile.TemporaryDirectory(prefix='aether-auth-args-') as folder:
                home=Path(folder);bin_dir=home/'bin';bin_dir.mkdir();receipt=home/'arguments.json'
                firefox=bin_dir/'firefox'
                if mode=='loop':firefox.symlink_to(self.binary)
                else:
                    firefox.write_text('#!/usr/bin/python3\nimport json,sys\nfrom pathlib import Path\nPath('+repr(str(receipt))+').write_text(json.dumps(sys.argv[1:]))\n');firefox.chmod(0o700)
                env=dict(os.environ,HOME=str(home),PATH=str(bin_dir)+':'+str(DEPS)+':'+os.environ['PATH'],NO_AT_BRIDGE='1',GDK_BACKEND='x11',G_DEBUG='fatal-warnings')
                for key in ('DATA','STATE','CACHE','CONFIG'):env['XDG_'+key+'_HOME']=str(home/key.lower())
                process=subprocess.Popen(['xvfb-run','-a',str(self.binary),mode],env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,start_new_session=True)
                try:
                    output=process.communicate(timeout=15)[0]
                finally:
                    if process.poll() is None:
                        import signal
                        os.killpg(process.pid,signal.SIGKILL);process.wait()
                self.assertEqual(process.returncode,0,output)
                self.assertIn('PASS',output)
                if mode in ('normal','private'):
                    self.assertEqual(json.loads(receipt.read_text()),['--private-window' if mode=='private' else '--new-window','https://github.com/login'])
                else:self.assertFalse(receipt.exists(),mode)

if __name__=='__main__':unittest.main()
