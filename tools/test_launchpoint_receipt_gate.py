import copy
import json
import unittest
import launchpoint_receipt_gate as gate


class ReceiptTests(unittest.TestCase):
    def setUp(self):
        self.binary = "a"*64
        self.panel = dict(status="passed", binary_sha256=self.binary,
                          counts=[dict(status="passed",workers=n,queued_this_batch=n,queued_total=t)
                                  for n,t in ((4,4),(16,20),(24,44),(48,92))])
        self.panel.update({k: True for k in gate.PANEL_FLAGS})
        self.migration = dict(historical_binary=gate.OLD_SHA,candidate_sha256=self.binary,
                              successor_sha256="b"*64,successor_helper_version="0.3.19",
                              production_authorized=False)
        self.migration.update({k: True for k in gate.MIGRATION_FLAGS})
    def check(self,panel=None,migration=None,version="0.3.18"):
        return gate.validate(self.binary,self.panel if panel is None else panel,
                             self.migration if migration is None else migration,version)
    def test_exact(self):
        self.assertEqual(self.check()["queued"],92)
    def test_wrong_binary_or_status(self):
        for change in ({"status":"failure"},{"binary_sha256":"b"*64}):
            with self.subTest(change=change),self.assertRaises(ValueError):
                self.check(panel=self.panel|change)
    def test_required_behavior_flags(self):
        for flag in gate.PANEL_FLAGS:
            for value in (False,1,None):
                with self.subTest(flag=flag,value=value),self.assertRaises(ValueError):
                    self.check(panel=self.panel|{flag:value})
        for flag in gate.MIGRATION_FLAGS:
            with self.subTest(flag=flag),self.assertRaises(ValueError):
                self.check(migration=self.migration|{flag:False})
    def test_scale_counts(self):
        for key,value in (("workers",16),("queued_this_batch",47),("queued_total",91),("status","failed")):
            panel=copy.deepcopy(self.panel)
            panel["counts"][-1][key]=value
            with self.subTest(key=key),self.assertRaises(ValueError):
                self.check(panel=panel)
        with self.assertRaises(ValueError):
            self.check(panel=self.panel|{"counts":self.panel["counts"][:3]})
    def test_migration_identity(self):
        for change in ({"candidate_sha256":"c"*64},{"historical_binary":"c"*64},
                       {"successor_sha256":self.binary},{"successor_helper_version":"0.3.20"},
                       {"production_authorized":True}):
            with self.subTest(change=change),self.assertRaises(ValueError):
                self.check(migration=self.migration|change)
    def test_log_and_json(self):
        row=json.dumps(self.migration).encode()
        self.assertEqual(gate.migration_receipt(b"PASS startup\n"+row+b"\n"),self.migration)
        for invalid in (b"PASS startup\n",row+b"\n"+row,b'{"historical_binary":1,"historical_binary":2}'):
            with self.subTest(invalid=invalid),self.assertRaises(ValueError):
                gate.migration_receipt(invalid)
        with self.assertRaises(ValueError):
            gate.object_json(b'{"foo":NaN}')
    def test_version(self):
        with self.assertRaises(ValueError):
            self.check(version="0.03.18")


if __name__=="__main__":
    unittest.main()
