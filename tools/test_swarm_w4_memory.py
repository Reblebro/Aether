import importlib.util
import os
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('w4', Path(__file__).with_name('swarm-w4-memory.py'))
w4 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(w4)


class MemoryTests(unittest.TestCase):
    def test_incomplete_samples_not_used(self):
        rows = [dict(seconds=i * 60, pss_mib=p, missing_pss=m) for i, (p, m) in enumerate([(10, 0), (12, 0), (1000, 1), (16, 0)])]
        out = w4.analyze(dict(samples=rows), 0, 120)
        self.assertEqual(out['complete_pss_samples'], 3)
        self.assertEqual(out['after_warmup']['robust_mib_per_min'], 2)
        self.assertFalse(out['process_attribution_present'])

    def test_role_trends_ignore_churn(self):
        rows = [dict(seconds=i*60, pss_mib=100, missing_pss=0, role_pss_kib={"web": k}, membership_changed=churn)
                for i, (k, churn) in enumerate([(1024, False), (900000, True), (3072, False)])]
        out = w4.analyze(dict(samples=rows), 0, 300)
        self.assertEqual(out["complete_attributed_samples"], 2)
        self.assertEqual(out["role_trends_after_warmup"]["web"]["robust_mib_per_min"], 1)

    def test_missing_and_duplicate_times(self):
        self.assertIsNone(w4.trend([], 'pss_mib'))
        self.assertIsNone(w4.trend([dict(seconds=1, pss_mib=3), dict(seconds=1, pss_mib=4)], 'pss_mib')['robust_mib_per_min'])
        with self.assertRaises(ValueError):
            w4.analyze(dict(samples=[]), window=0)

    def test_live_process(self):
        row = w4.read_process(os.getpid())
        self.assertEqual(row['pid'], os.getpid())
        self.assertGreater(row['memory_kib']['Pss'], 0)
        self.assertGreater(row['fds'], 0)
        self.assertEqual(row['role'], 'other')

    def test_nested_cgroup_and_missing_process(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp); group = root / 'group'; group.mkdir(); child = group / 'child'; child.mkdir()
            (group / 'cgroup.procs').write_text(str(os.getpid()))
            (child / 'cgroup.procs').write_text('999999999')
            (group / 'memory.stat').write_text('anon 1048576\nfile 2097152\nshmem 0\n')
            (group / 'memory.current').write_text('3145728')
            row = w4.snapshot(group)
            self.assertEqual(row['missing_pss'], 1)
            self.assertEqual(row['fd_missing'], 1)
            self.assertEqual(row['cgroup_memory_mib'], 3)
            self.assertEqual(row['role_pss_kib']['other'], row['processes'][0]['memory_kib']['Pss'])


if __name__ == '__main__':
    unittest.main()
