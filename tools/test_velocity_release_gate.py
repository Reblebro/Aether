import importlib.util
from pathlib import Path
import unittest
spec=importlib.util.spec_from_file_location("release_gate",Path(__file__).with_name("velocity-release-gate.py"))
g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
class Gate(unittest.TestCase):
 def setUp(self):
  self.req=dict(schema=1,source_sha="a"*40,run_id=42,linux_sha256="b"*64,version="0.3.18")
  self.run=dict(id=42,head_sha="a"*40,head_branch=g.BRANCH,status="completed",repository={"full_name":g.REPO},path=".github/workflows/cross-platform.yml")
  self.jobs=[dict(name=x,status="completed",conclusion="success",head_sha="a"*40) for x in g.REQUIRED]
  self.art=[dict(name=x,expired=False,digest="sha256:"+"c"*64) for x in g.ARTIFACTS]
 def check(self):g.validate_run(self.req,self.run,self.jobs,self.art)
 def test_windows_not_coupled(self):
  self.jobs.append(dict(name="windows",status="completed",conclusion="failure"));self.check()
 def test_missing_stream_gate(self):
  self.jobs=[x for x in self.jobs if x["name"]!="velocity-streaming-acceptance"]
  with self.assertRaises(ValueError):self.check()
 def test_cancelled_media_gate(self):
  next(x for x in self.jobs if "720p30" in x["name"])["conclusion"]="cancelled"
  with self.assertRaises(ValueError):self.check()
 def test_wrong_source(self):
  self.run["head_sha"]="d"*40
  with self.assertRaises(ValueError):self.check()
 def test_duplicate_artifact(self):
  self.art.append(self.art[0])
  with self.assertRaises(ValueError):self.check()
 def test_version(self):
  self.assertGreater(g.version("0.3.18"),g.latest_version("v0.3.14-preview.1"))
  with self.assertRaises(ValueError):g.version("0.3.18-preview.1")
 def test_legacy13(self):
  row=dict(status="passed",candidate_sha256=self.req["linux_sha256"],**{k:True for k in ("inconsistent_latest_refused","corrupt_download_refused","rollback_copy_verified","dormant_tab_not_loaded","profile_cookie_localstorage","ordered_addresses","launcher_preserved","embedded_helpers_verified")})
  receipt=dict(schema=1,candidate_source=self.req["source_sha"],candidate_sha256=self.req["linux_sha256"],production_authorized=False,old_sha256="bb02efee28d29a95283f0aae0bf9eeb9db71763749d0c103a3d2ceb3f492dff8",trials=[dict(row,channel="stable"),dict(row,channel="preview")])
  g.validate_legacy13(self.req,receipt)
  receipt["trials"][0]["launcher_preserved"]=False
  with self.assertRaises(ValueError):g.validate_legacy13(self.req,receipt)
if __name__=="__main__":unittest.main()
