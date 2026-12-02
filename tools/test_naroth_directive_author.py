import copy
import json
import unittest
import naroth_directive_author as author

def fixture():
    return dict(format=author.FORMAT,project="Aether",directive_id="launch-1",
                objective="Repair clipboard 🛠\nPreserve private tabs.",
                repository="Reblebro/Aether",verified_baseline="a"*40,
                worker_assignments=[dict(worker=3,assignment="Router"),dict(worker=1,assignment="Core")],
                shared_requirements=["No automatic send"],acceptance_tests=["Exact preview"],
                reserve_assignments=[dict(worker=3,assignment="Tests")],dependencies=[],
                owner_authorization="review_required")

class AuthorTests(unittest.TestCase):
    def test_exact_native_route_and_body(self):
        d=fixture()
        h,b=author.compile_directive(d).split(b"\n\n",1)
        self.assertEqual(h,b"AETHER-DIRECTIVE/1\nCommand: Continue selected workers\nID: launch-1\nProject: Aether\nWorkers: 1,3")
        self.assertEqual(json.loads(b),d)
        self.assertEqual(author.compile_directive(d),author.compile_directive(copy.deepcopy(d)))
    def test_other_projects(self):
        for p in author.PROJECTS:
            d=fixture();d["project"]=p
            self.assertIn(("Project: "+p+"\n").encode(),author.compile_directive(d))
    def test_authority_and_bad_identity(self):
        for field,value in [("owner_authorization","approved"),("owner_authorization",True),
                            ("project","Aether\nWorkers: 99"),("directive_id","x\nProject: Naroth"),
                            ("repository","https://example.org"),("verified_baseline","main")]:
            with self.subTest(field=field,value=value),self.assertRaises(ValueError):
                author.compile_directive(dict(fixture(),**{field:value}))
    def test_duplicate_json_keys_and_nonfinite(self):
        for raw in (b'{"project":"Aether","project":"Naroth"}',b'{"x":NaN}',b'\xff'):
            with self.subTest(raw=raw),self.assertRaises(ValueError):author.parse(raw)
    def test_assignment_bounds(self):
        for rows in ([],[dict(worker=True,assignment="x")],
                     [dict(worker=1001,assignment="x")],
                     [dict(worker=1,assignment="x"),dict(worker=1,assignment="y")]):
            with self.subTest(rows=rows),self.assertRaises(ValueError):
                author.compile_directive(dict(fixture(),worker_assignments=rows))
    def test_unselected_reserve(self):
        with self.assertRaises(ValueError):
            author.compile_directive(dict(fixture(),reserve_assignments=[dict(worker=2,assignment="Other")]))
    def test_unknown_missing_fields(self):
        d=fixture();del d["dependencies"]
        with self.assertRaises(ValueError):author.compile_directive(d)
        with self.assertRaises(ValueError):author.compile_directive(dict(fixture(),url="https://example.org"))
    def test_body_control_and_size(self):
        for body in ("","a\x00b","a\x7fb","x"*16001):
            with self.subTest(length=len(body)),self.assertRaises(ValueError):
                author.compile_directive(dict(fixture(),objective=body))
    def test_utf8_round_trip(self):
        d=fixture()
        self.assertEqual(author.parse(json.dumps(d,ensure_ascii=False).encode()),d)

if __name__=="__main__":unittest.main()
