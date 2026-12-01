import copy,sys,time,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/"tools"))
import calibrate as c
def report():
    out={"summaries":{},"trials":[]}
    for n in ("30","1500"):
        out["summaries"][n]={}
        for name,cpu in (("Aether",20),("Aether baseline",100)):
            m={}
            for metric,val in (("scroll_cpu_percent_one_core",cpu),("scroll_pss_mib",100),("frame_ms_p95",17),("frame_ms_p99",17)):
                m[metric]={"valid_trials":5,"stats":{"median":val,"min":val,"max":val}}
            out["summaries"][n][name]={"passed":5,"failed":0,"metrics":m}
            for i in range(5):out["trials"].append({"browser":name,"messages":int(n),"status":"passed","ready":{"client":[798,418],"dpr":1,"scroll_height":int(n)*360,"dom_nodes":int(n)*18,"images":int(n)}})
    return out
class Tests(unittest.TestCase):
    def test_valid(self):self.assertTrue(c.decision(report()))
    def test_missing(self):
        r=report();r["summaries"]["30"]["Aether"]["metrics"]["scroll_cpu_percent_one_core"]["valid_trials"]=4;self.assertFalse(c.decision(r))
    def test_geometry(self):
        r=report();r["trials"][0]["ready"]["scroll_height"]+=1;self.assertFalse(c.decision(r))
    def test_short_regression(self):
        r=report();r["summaries"]["30"]["Aether"]["metrics"]["scroll_cpu_percent_one_core"]["stats"]["median"]=120;self.assertFalse(c.decision(r))
    def test_frame_regression(self):
        r=report();r["summaries"]["1500"]["Aether"]["metrics"]["frame_ms_p99"]["stats"]["median"]=18;self.assertFalse(c.decision(r))
    def test_overlap(self):
        r=report();r["summaries"]["1500"]["Aether"]["metrics"]["scroll_cpu_percent_one_core"]["stats"]["max"]=101;self.assertFalse(c.decision(r))
    def test_expiry(self):
        row={"schema":1,"identity":"abc","accepted":True,"created":1000}
        self.assertTrue(c.accepted(row,"abc",1001));self.assertFalse(c.accepted(row,"other",1001));self.assertFalse(c.accepted(row,"abc",999));self.assertFalse(c.accepted(row,"abc",1000+8*86400));self.assertFalse(c.accepted(row,None,1001))
    def test_private_receipt(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"receipt";c.write_receipt(p,{"schema":1});self.assertEqual(c.safe_receipt(p),{"schema":1})
            link=Path(d)/"link";link.symlink_to(p);self.assertIsNone(c.safe_receipt(link));p.chmod(0o644);self.assertIsNone(c.safe_receipt(p))
if __name__=="__main__":unittest.main()
