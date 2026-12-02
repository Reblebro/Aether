import hashlib
import hmac
import os
import tempfile
import unittest
from pathlib import Path

import naroth_dispatch_inbox as client


class InboxTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.key = bytes(range(32))
        self.keyfile = self.root / client.KEY
        self.keyfile.write_bytes(self.key)
        self.keyfile.chmod(0o600)
        self.msg = self.root / client.MESSAGE
        self.payload = ('AETHER-DIRECTIVE/1\nCommand: Run Aether Swarm\nID: x\n\n'
                        'Exact content ☃\n').encode()

    def test_exact_hmac_and_mode(self):
        client.publish(self.root, self.payload)
        prefix, mac, body = self.msg.read_bytes().split(b'\n', 2)
        self.assertEqual(prefix, b'AETHER-INBOX/1')
        self.assertEqual(body, self.payload)
        self.assertEqual(mac, hmac.new(self.key, body, hashlib.sha256).hexdigest().encode())
        self.assertEqual(self.msg.stat().st_mode & 0o777, 0o600)
        self.assertEqual(self.msg.stat().st_nlink, 1)
        self.assertEqual(set(self.root.iterdir()), {self.keyfile, self.msg})

    def test_no_clobber(self):
        client.publish(self.root, self.payload)
        before = self.msg.read_bytes()
        with self.assertRaises(FileExistsError):
            client.publish(self.root, self.payload + b'new')
        self.assertEqual(self.msg.read_bytes(), before)
        self.assertEqual(set(self.root.iterdir()), {self.keyfile, self.msg})

    def test_explicit_replace(self):
        client.publish(self.root, self.payload)
        client.publish(self.root, self.payload + b'new', True)
        self.assertTrue(self.msg.read_bytes().endswith(b'new'))

    def test_unsafe_key_and_directory(self):
        self.keyfile.chmod(0o644)
        with self.assertRaises(ValueError):
            client.publish(self.root, self.payload)
        self.keyfile.chmod(0o600)
        self.root.chmod(0o755)
        with self.assertRaises(ValueError):
            client.publish(self.root, self.payload)
        self.root.chmod(0o700)
        self.assertFalse(self.msg.exists())

    def test_symlink_and_hardlink(self):
        self.msg.symlink_to(self.keyfile)
        with self.assertRaises(ValueError):
            client.publish(self.root, self.payload, True)
        self.assertEqual(self.keyfile.read_bytes(), self.key)
        self.msg.unlink()
        os.link(self.keyfile, self.root / 'extra')
        with self.assertRaises(ValueError):
            client.publish(self.root, self.payload)
        self.assertFalse(self.msg.exists())

    def test_invalid_payloads(self):
        for payload in (b'', b'not structured', self.payload + b'\x00',
                        self.payload + b'\xff', self.payload + b'x' * client.MAX):
            with self.subTest(payload_size=len(payload)), self.assertRaises(ValueError):
                client.publish(self.root, payload)
        self.assertFalse(self.msg.exists())

    def test_key_not_created_by_producer(self):
        self.keyfile.unlink()
        with self.assertRaises(FileNotFoundError):
            client.publish(self.root, self.payload)
        self.assertEqual(list(self.root.iterdir()), [])


if __name__ == '__main__':
    unittest.main()
