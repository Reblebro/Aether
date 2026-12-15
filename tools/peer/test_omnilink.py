import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

from omnilink import decode_invite, encode_invite, lan_ip, pack, state_record


def until(predicate, seconds=7):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        try:
            value = predicate()
            if value:
                return value
        except (FileNotFoundError, json.JSONDecodeError):
            pass
        time.sleep(.025)
    raise AssertionError('Timed out waiting for expected state')


class Peer(unittest.TestCase):
    def test_input_validation(self):
        for ip in ('8.8.8.8', '224.0.0.1', '100.64.0.1'):
            with self.assertRaises(ValueError):
                lan_ip(ip)
        for data in (b'SCALE1 0 0 0 0\n', b'SCALE1 1 -100001 0 0\n', b'SCALE1 1 0 0 4\n',
                     b'SCALE1 18446744073709551616 0 0 0\n', b'SCALE1 1 0 0 0\nsh'):
            self.assertIsNone(state_record(data))
        self.assertEqual(state_record(b'SCALE1 3 -100000 100000 1\n'), 3)

    @unittest.skipUnless(shutil.which('openssl'), 'OpenSSL CLI required to host')
    def test_bidirectional_lan_session(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            secret = root / 'host'
            procs = []
            def start(*args, invite=None):
                p = subprocess.Popen([sys.executable, str(Path(__file__).with_name('omnilink.py')), *args],
                                     stdin=subprocess.PIPE if invite is not None else subprocess.DEVNULL,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                procs.append(p)
                if invite is not None:
                    p.stdin.write((invite+'\n').encode())
                    p.stdin.close()
                return p
            def status(directory):
                return json.loads((directory / 'status.json').read_text())['state']
            def append(directory, text):
                with (directory / 'chat.out').open('ab') as f:
                    f.write(pack(text))
            try:
                start('host', '--ip', '127.0.0.1', '--session-dir', str(secret))
                invite = until(lambda: (secret / 'invite.txt').read_text())
                found = decode_invite(invite)
                self.assertEqual(status(secret), 'waiting')
                for field in ('cert', 'token'):
                    fake = dict(found)
                    fake[field] = '0' * 64
                    bad = root / ('bad-' + field)
                    p = start('join', '--session-dir', str(bad), '--invite-stdin', invite=encode_invite(**fake))
                    self.assertEqual(p.wait(timeout=8), 1)
                    self.assertEqual(status(bad), 'error')
                    self.assertEqual(status(secret), 'waiting')
                guest = root / 'guest'
                peer = start('join', '--session-dir', str(guest), '--invite-stdin', invite=invite.strip())
                until(lambda: status(secret) == status(guest) == 'connected')
                self.assertFalse((secret / 'invite.txt').exists())
                self.assertFalse((secret / 'tls-key.pem').exists())
                if os.name == 'posix':
                    self.assertEqual((secret.stat().st_mode & 0o777), 0o700)
                append(secret, 'hello from !Scale 🧪')
                append(guest, 'hello from Aether')
                self.assertEqual(json.loads(until(lambda: (guest / 'chat.in').read_text())),
                                 'hello from !Scale 🧪')
                self.assertEqual(json.loads(until(lambda: (secret / 'chat.in').read_text())),
                                 'hello from Aether')
                host_state = b'SCALE1 2 -1200 42 1\n'
                guest_state = b'SCALE1 6 80 -42 0\n'
                (secret / 'local.state').write_bytes(host_state)
                (guest / 'local.state').write_bytes(guest_state)
                until(lambda: (guest / 'peer.state').read_bytes() == host_state)
                until(lambda: (secret / 'peer.state').read_bytes() == guest_state)
                (secret / 'local.state').write_bytes(b'SCALE1 1 9999 9999 0\n')
                append(secret, 'heartbeat')
                until(lambda: 'heartbeat' in (guest / 'chat.in').read_text())
                self.assertEqual((guest / 'peer.state').read_bytes(), host_state)
                peer.terminate()
                peer.wait(timeout=5)
                until(lambda: status(secret) in ('closed', 'error') and not (secret / 'peer.state').exists())
            finally:
                for process in procs:
                    if process.poll() is None:
                        process.terminate()
                    process.wait(timeout=6)


if __name__ == '__main__':
    unittest.main()
