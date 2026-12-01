import copy
import importlib.util
import json
import hashlib
from pathlib import Path
import tempfile
import unittest
import zipfile

spec = importlib.util.spec_from_file_location('audit', Path(__file__).with_name('swarm-w4-media-audit.py'))
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)


def fixture():
    start = dict(wall=10, time=5, frames=150, dropped=0, visible='visible', paused=False, width=1280, height=720, error=None)
    end = dict(start, wall=70, time=65, frames=1950)
    trial = dict(quality='720p30', status='passed', software_compositing=False, loaded_tabs=5,
                 ready_pages=sorted(a.PAGES), visible_pages_seen=sorted(a.PAGES), switch_commands=50,
                 foreground_start=start, foreground_end=end, dropped_fraction=0, background_progress_seconds=8,
                 receipts=[dict(page='media', kind='playing')],
                 samples=[dict(phase='foreground_video', cpu_one_core=80, pss_mib=700, missing_pss=0) for _ in range(60)])
    return dict(aether='Aether 0.3.16', fixtures={'720p30': {'streams': [
        dict(codec_type='video', codec_name='h264', width=1280, height=720, avg_frame_rate='30/1'),
        dict(codec_type='audio', codec_name='aac')]}}, trials=[dict(copy.deepcopy(trial), mixed_text_tab=False), dict(copy.deepcopy(trial), mixed_text_tab=True)])


class AuditTests(unittest.TestCase):
    def audit(self, d):
        return a.audit(d, 'Aether 0.3.16', '720p30')

    def test_good(self):
        self.assertEqual(self.audit(fixture())['status'], 'passed')

    def test_version(self):
        d = fixture(); d['aether'] = 'Aether 0.3.15'
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_quality(self):
        d = fixture(); d['trials'][0]['foreground_end']['width'] = 640
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_low_frame_rate(self):
        d = fixture(); d['trials'][0]['foreground_end']['frames'] = 1200
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_counter_reset(self):
        d = fixture(); d['trials'][0]['foreground_end']['dropped'] = -1
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_faked_drop_fraction(self):
        d = fixture(); d['trials'][0]['foreground_end']['dropped'] = 5
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_missing_process_coverage(self):
        d = fixture()
        for row in d['trials'][0]['samples'][:15]: row['missing_pss'] = 1
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_background_and_switches(self):
        d = fixture(); d['trials'][0]['background_progress_seconds'] = 0; d['trials'][0]['switch_commands'] = 1
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_missing_mode(self):
        d = fixture(); d['trials'][0]['mixed_text_tab'] = True
        self.assertEqual(self.audit(d)['status'], 'failed')

    def test_archive_identity(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / 'receipt.zip'
            with zipfile.ZipFile(p, 'w') as z: z.writestr('weightless-media.json', json.dumps(fixture()))
            digest = hashlib.sha256(p.read_bytes()).hexdigest()
            self.assertEqual(self.audit(a.read_archive(p, digest))['status'], 'passed')
            with self.assertRaises(ValueError): a.read_archive(p, '0' * 64)


if __name__ == '__main__':
    unittest.main()
