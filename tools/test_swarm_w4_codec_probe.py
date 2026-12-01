"""Actual local codec fixtures; skip absent optional runtimes, never fake playback."""
import importlib.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('probe', Path(__file__).with_name('swarm-w4-codec-probe.py'))
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class CodecProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not shutil.which('ffmpeg') or not probe.ctypes.util.find_library('gstreamer-1.0'):
            raise unittest.SkipTest('optional ffmpeg/GStreamer runtime absent')
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)

    def fixture(self, name, size, fps, encoder, options, audio='aac', suffix='mp4'):
        path = Path(self.tmp.name) / (name + '.' + suffix)
        subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y',
                        '-f', 'lavfi', '-i', f'testsrc2=size={size}:rate={fps}',
                        '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000',
                        '-t', '2', '-c:v', encoder, *options, '-threads', '4',
                        '-c:a', audio, str(path)], check=True, timeout=90)
        return path

    def check_fixture(self, name, size, fps, encoder, options, audio='aac', suffix='mp4'):
        path = self.fixture(name, size, fps, encoder, options, audio, suffix)
        report = probe.decode(path, 20)
        width, height = size.split('x')
        video = report['sinks']['video']
        self.assertIn('width=(int)' + width, video['caps'])
        self.assertIn('height=(int)' + height, video['caps'])
        self.assertIn(f'framerate=(fraction){fps}/1', video['caps'])
        self.assertEqual(video['rendered_buffers'], fps * 2)
        self.assertEqual(video['dropped_buffers'], 0)
        self.assertGreater(report['sinks']['audio']['rendered_buffers'], 0)
        self.assertEqual(report['sinks']['audio']['dropped_buffers'], 0)
        return report

    def test_h264_720p30(self):
        self.check_fixture('h264-720', '1280x720', 30, 'libx264', ['-preset', 'ultrafast'])

    def test_h264_1080p30(self):
        self.check_fixture('h264-1080-30', '1920x1080', 30, 'libx264', ['-preset', 'ultrafast'])

    def test_h264_1080p60(self):
        self.check_fixture('h264-1080-60', '1920x1080', 60, 'libx264', ['-preset', 'ultrafast'])

    def test_vp9(self):
        self.check_fixture('vp9', '1280x720', 30, 'libvpx-vp9', ['-deadline', 'realtime', '-cpu-used', '8'], 'libopus', 'webm')

    def test_av1(self):
        self.check_fixture('av1', '1280x720', 30, 'libaom-av1', ['-cpu-used', '8', '-row-mt', '1'], 'libopus', 'webm')

    def test_corrupt_fixture_fails(self):
        path = Path(self.tmp.name) / 'invalid.mp4'
        path.write_bytes(b'not a media stream')
        with self.assertRaises(RuntimeError):
            probe.decode(path, 3)

    def test_missing_and_invalid_timeout(self):
        with self.assertRaises(FileNotFoundError):
            probe.decode(Path(self.tmp.name) / 'absent.mp4')
        for value in (0, -1, float('nan'), float('inf'), 301):
            with self.assertRaises(ValueError):
                probe.decode(Path(self.tmp.name), value)


if __name__ == '__main__':
    unittest.main()
