import copy
import importlib.util
import json
import pathlib
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('vector', pathlib.Path(__file__).with_name('swarm-w3-vector.py'))
v = importlib.util.module_from_spec(spec)
spec.loader.exec_module(v)


def receipt():
    rows = []
    for n in v.SIZES:
        for i in range(1, 6):
            for arm in (['Aether', 'Aether baseline'] if i % 2 else ['Aether baseline', 'Aether']):
                row = dict(messages=n, trial=i, browser=arm, status='passed', profile='fresh isolated normal profile', process_cleanup_ok=True, profile_cleanup_ok=True, accounting='delegated user cgroup-v2', launch_flags=['--software-rendering', '--open'], observer_cpu_seconds=.5, first_interactive_page_ms=100, frame_ms={'p95':17,'p99':17}, scroll_pss_mib=200, scroll_cpu_percent_one_core=20, samples=[], ready=dict(visibility='visible', count=n, viewport=[800,420], client=[798,418], window=[1100,569], dpr=1, screen=[1440,900], images=n, scroll_height=n*360, dom_nodes=n*18), done=dict(ok=True, appended=12, final_nodes=n*18+216, final_scroll=0, frames_ms=[16,17]))
                for phase, wall in [('idle',7),('scroll',4)]:
                    row[phase+'_cpu_percent_one_core_covered_cpu_seconds'] = wall*.2
                    row[phase+'_cpu_percent_one_core_covered_wall_seconds'] = wall
                    row['samples'] += [dict(phase=phase, pss_mib=200, missing_pss=0) for _ in range(10)]
                rows.append(row)
    return dict(schema=1, configuration=dict(messages=v.SIZES,repeats=5,aether_software_policy=True,profile_only=False,accounting='delegated user cgroup-v2'), provenance=dict(binary_sha256=dict(v.BINARIES),fixture_sha256=v.FIXTURE), trials=rows)


class TestVector(unittest.TestCase):
    def test_clean(self):
        result=v.audit(receipt())
        self.assertTrue(result['clean_gate'])
        self.assertEqual(result['sizes']['5000']['valid_pairs'],5)

    def test_asymmetric_profile(self):
        d=receipt();d['trials'][0]['profile']={'status':'blocked'}
        self.assertFalse(v.audit(d)['clean_gate'])

    def test_order(self):
        d=receipt();d['trials'][0],d['trials'][1]=d['trials'][1],d['trials'][0]
        with self.assertRaises(ValueError):v.audit(d)

    def test_incomplete_pss(self):
        d=receipt();d['trials'][0]['samples'][0]['pss_mib']=None
        self.assertFalse(v.audit(d)['clean_gate'])

    def test_coverage(self):
        d=receipt();d['trials'][0]['scroll_cpu_percent_one_core_covered_wall_seconds']=1
        self.assertFalse(v.audit(d)['clean_gate'])

    def test_digest(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp)/'x';p.write_bytes(b'bad')
            with self.assertRaises(ValueError):v.verify(p,v.FIXTURE)

    def test_provenance(self):
        d=receipt();d['provenance']['binary_sha256']['Aether']='0'*64
        with self.assertRaises(ValueError):v.audit(d)

    def test_profile_flag_collision(self):
        source = '''def trial(server,label,binary,count,repeat,software=False,use_scope=False,profile=False):
    profile = pathlib.Path("profile")
    phase, perf, loc = "scroll", None, True
    if profile and phase=="scroll" and perf is None and loc is not None and label.startswith("Aether"):
        return True
    return False
'''
        ns={'pathlib':pathlib}
        exec(source, ns)
        self.assertTrue(ns['trial'](None,'Aether',None,30,1,False,True,False))
        exec(v.repair_profile_flag(source), ns)
        self.assertFalse(ns['trial'](None,'Aether',None,30,1,False,True,False))
        self.assertTrue(ns['trial'](None,'Aether',None,30,1,False,True,True))
        self.assertFalse(ns['trial'](None,'Aether baseline',None,30,1,False,True,False))

    def test_repair_requires_exact_preimage(self):
        with self.assertRaises(ValueError):v.repair_profile_flag('def trial(): pass')

    def test_guard(self):
        attempts=[]
        v.guard(attempts,'subprocess.Popen',('/usr/bin/true',))
        with self.assertRaises(RuntimeError):v.guard(attempts,'subprocess.Popen',('/usr/bin/perf',))
        self.assertEqual(attempts,['perf'])


if __name__=='__main__':unittest.main()
