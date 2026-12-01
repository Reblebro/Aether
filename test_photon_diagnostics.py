import sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/"tools"))
import photon_diagnostics as p
class Tests(unittest.TestCase):
    def test_profiles(self):
        self.assertEqual(p.va_profiles("VAProfileH264Main : VAEntrypointVLD\nVAProfileVP9Profile0 : VAEntrypointVLD\n/home/private"),[("VAProfileH264Main","VAEntrypointVLD"),("VAProfileVP9Profile0","VAEntrypointVLD")])
        self.assertEqual(p.va_profiles(None),[])
    def test_redact(self):
        self.assertEqual(p.safe_lines("OpenGL renderer string: llvmpipe\nOpenGL renderer string: /home/private\nsecret",("OpenGL renderer string:",)),["OpenGL renderer string: llvmpipe"])
    def test_drm(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);card=root/"card0"/"device";card.mkdir(parents=True)
            (card/"vendor").write_text("0x8086");(card/"device").write_text("0x5917")
            self.assertEqual(p.drm_inventory(root),[{"vendor":"0x8086","device":"0x5917","driver":None}])
            (card/"device").write_text("private");self.assertEqual(p.drm_inventory(root),[])
if __name__=="__main__":unittest.main()
