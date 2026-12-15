import json
from pathlib import Path
import tempfile
import time
import unittest

from peer_chat import Session, message_line, clean_favorite, load_favorites, save_favorites

FAKE = r'''
import argparse, json, pathlib, sys, time
p=argparse.ArgumentParser()
p.add_argument('mode')
p.add_argument('--session-dir', type=pathlib.Path)
p.add_argument('--ip')
p.add_argument('--invite-stdin', action='store_true')
a=p.parse_args()
a.session_dir.mkdir(mode=0o700)
if a.mode=='join':
    assert a.invite_stdin and sys.stdin.readline().strip()=='example-invite'
else:
    (a.session_dir/'invite.txt').write_text('example-invite')
(a.session_dir/'chat.in').write_text(json.dumps('<hello>')+'\n')
(a.session_dir/'status.json').write_text(json.dumps({'state':'connected'}))
time.sleep(20)
'''

class PeerChatTest(unittest.TestCase):
    def test_favorites_are_display_names_only(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "peer" / "favorites.json"
            save_favorites(path, [" Axl ", "Co-op friend"])
            self.assertEqual(load_favorites(path), ["Axl", "Co-op friend"])
            for value in ("omni2example", "127.0.0.1", "example:443", "x\\y"):
                with self.assertRaises(ValueError):
                    clean_favorite(value)

    def test_text_bounds(self):
        self.assertEqual(json.loads(message_line("🙂 <hello>")), "🙂 <hello>")
        self.assertEqual(json.loads(message_line("é" * 500)), "é" * 500)
        for text in (" ", "é" * 501):
            with self.assertRaises(ValueError):
                message_line(text)

    def test_child_lifecycle_and_local_messages(self):
        with tempfile.TemporaryDirectory() as d:
            script = Path(d) / "transport.py"
            script.write_text(FAKE)
            for mode, value in (("host", "127.0.0.1"), ("join", "example-invite")):
                s = Session(script, mode, value)
                path = s.path
                try:
                    for _ in range(100):
                        if s.status() == "connected":
                            break
                        time.sleep(.02)
                    self.assertEqual(s.status(), "connected")
                    self.assertNotIn("example-invite", s.proc.args)
                    if mode == "host":
                        self.assertEqual(s.invite(), "example-invite")
                    self.assertEqual(s.received(), ["<hello>"])
                    self.assertEqual(s.received(), [])
                    with (path / "chat.in").open("ab") as stream:
                        stream.write(b'"partial')
                    self.assertEqual(s.received(), [])
                    with (path / "chat.in").open("ab") as stream:
                        stream.write(b' record"\n')
                    self.assertEqual(s.received(), ["partial record"])
                    s.send("two\nlines")
                    self.assertEqual(json.loads((path / "chat.out").read_text()), "two\nlines")
                finally:
                    s.stop()
                self.assertFalse(path.exists())
                self.assertIsNotNone(s.proc.poll())


if __name__ == "__main__":
    unittest.main()
