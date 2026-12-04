import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import shutil

ROOT=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('auth_diagnostics',ROOT/'tools/auth_diagnostics.py')
probe=importlib.util.module_from_spec(spec);spec.loader.exec_module(probe)

@unittest.skipUnless((Path.home()/'.local/share/aether/aether').is_file() and shutil.which('firefox'), 'Owner-host anonymous diagnostic; requires installed Aether and Firefox')
class NativeAuthenticationDiagnostic(unittest.TestCase):
    def test_public_login_script_diagnostics(self):
        """Preserve only public static assets from the observed anonymous page."""
        import urllib.request
        output=Path.home()/'Downloads'/'Aether-Authentication-Patch'
        observed=json.loads((output/'ANONYMOUS-GITHUB-COMPARISON.json').read_text())
        target=output/'public-site-scripts';target.mkdir(exist_ok=True)
        urls=list(observed['rows'][0]['server_source']['scripts'])
        urls.extend(url for row in observed['rows'] for url in row.get('observation',{}).get('authAssets',[]) if url.startswith('https://github.githubassets.com/assets/'))
        for existing in target.glob('core-*.js'):
            import re
            urls.extend('https://github.githubassets.com/assets/'+name for name in re.findall(r'\./(wp-runtime-[a-f0-9]+\.js)',existing.read_text()))
        for url in urls:
            self.assertTrue(url.startswith('https://github.githubassets.com/assets/'))
            if (target/url.rsplit('/',1)[1]).exists():continue
            with urllib.request.urlopen(url,timeout=20) as response:body=response.read(4*1024*1024+1)
            self.assertLessEqual(len(body),4*1024*1024)
            (target/url.rsplit('/',1)[1]).write_bytes(body)

    def test_anonymous_github_comparison(self):
        output=Path.home()/'Downloads'/'Aether-Authentication-Patch'
        output.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='aether-auth-library-') as folder:
            library=Path(folder)/'auth-probe.so';probe.build_probe(library)
            rows=[probe.native(Path.home()/'.local/share/aether/aether','https://github.com/login',library),
                  probe.firefox('https://github.com/login')]
        target=output/'ANONYMOUS-GITHUB-COMPARISON.json'
        if target.exists():
            import shutil
            index=1
            while (output/f'ANONYMOUS-GITHUB-COMPARISON-{index:03d}.json').exists():index+=1
            shutil.copy2(target,output/f'ANONYMOUS-GITHUB-COMPARISON-{index:03d}.json')
        target.write_text(json.dumps({'scope':'Anonymous fresh profiles on owner ThinkPad; no credentials, no session success claim','rows':rows},indent=2)+'\n')
        for row in rows:self.assertIn('observation',row,row)
        self.assertEqual(rows[0]['observation']['origin'],'https://github.com')
        self.assertEqual(rows[1]['observation']['origin'],'https://github.com')

if __name__=='__main__':unittest.main()
