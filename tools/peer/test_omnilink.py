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

from omnilink import decode_invite, encode_invite, lan_ip, routed_ip, pack, state_record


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

    def test_route_invite_opt_in_and_endpoint_bounds(self):
        for ip in ('2600:1000::11', '100.73.20.9', 'fd7a:115c:a1e0::11'):
            parsed = decode_invite(encode_invite(ip, 43800, 'a'*64, 'b'*64, 'routed'))
            self.assertEqual(parsed['ip'], ip)
            with self.assertRaises(ValueError):
                decode_invite(encode_invite(ip, 43800, 'a'*64, 'b'*64))
        for ip in ('::1', 'fe80::1%eth0', '2001:db8::1', '3fff::1', '::ffff:100.73.20.9',
                   'ff02::1', '0.0.0.0', '192.168.1.3', '8.8.8.8', '169.254.169.254'):
            with self.assertRaises(ValueError):
                routed_ip(ip)

    @unittest.skipUnless(shutil.which('openssl'), 'OpenSSL CLI required to host')
    def test_bidirectional_lan_session(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            secret = root / 'host'
            procs = []
            def start(*args, invite=None):
                launch_prefix = {
                    'host': os.environ.get('OMNI_TEST_HOST_NS'),
                    'join': os.environ.get('OMNI_TEST_GUEST_NS')
                }[args[0]]
                prefix = ['sudo', 'ip', 'netns', 'exec', launch_prefix, 'sudo', '-u', os.environ['USER'], '--'] if launch_prefix else []
                p = subprocess.Popen([*prefix, sys.executable, str(Path(__file__).with_name('omnilink.py')), *args],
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
                routed = 'OMNI_TEST_HOST_NS' in os.environ
                host_ip = '2600:1000:1::2' if routed else '127.0.0.1'
                network = 'routed' if routed else 'lan'
                start('host', '--ip', host_ip, '--network', network, '--session-dir', str(secret))

                invite = until(lambda: (secret / 'invite.txt').read_text())
                found = decode_invite(invite)
                self.assertEqual(found['ip'], host_ip)
                self.assertTrue(invite.startswith('omni2.' if routed else 'omni1.'))
                self.assertEqual(status(secret), 'waiting')
                for field in ('cert', 'token'):
                    fake = dict(found)
                    fake[field] = '0' * 64
                    bad = root / ('bad-' + field)
                    p = start('join', '--session-dir', str(bad), '--invite-stdin', invite=encode_invite(**fake, network=network))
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
                if os.environ.get('OMNI_TEST_SCALE_BINARY'):
                    self.play_scale(root)
                peer.terminate()
                peer.wait(timeout=5)
                until(lambda: status(secret) in ('closed', 'error') and not (secret / 'peer.state').exists())
            finally:
                for process in procs:
                    if process.poll() is None:
                        process.terminate()
                    process.wait(timeout=6)


    def play_scale(self, root):
        # Do not reuse manual snapshots: native instances start their own counters.
        # Each peer needs a fresh OmniLink exchange before the game test.
        scale = os.environ['OMNI_TEST_SCALE_BINARY']
        sessions = [root / 'game-left', root / 'game-right']
        launcher = str(Path(__file__).with_name('omnilink.py').resolve())
        environment = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
        processes = []
        def launch(cmd, **kwargs):
            p = subprocess.Popen(cmd, cwd=root, env=environment, **kwargs)
            processes.append(p)
            return p
        def network(*args, ns, **kwargs):
            prefix = ['sudo', 'ip', 'netns', 'exec', os.environ[ns], 'sudo', '-u', os.environ['USER'], '--']
            return launch([*prefix, sys.executable, launcher, *args], **kwargs)
        try:
            network('host', '--network', 'routed', '--port', '0', '--ip', '2600:1000:1::2',
                    '--session-dir', str(sessions[0]), ns='OMNI_TEST_HOST_NS')
            invite = until(lambda: (sessions[0] / 'invite.txt').read_text())
            join = network('join', '--invite-stdin', '--session-dir', str(sessions[1]),
                           ns='OMNI_TEST_GUEST_NS', stdin=subprocess.PIPE, text=True)
            join.stdin.write(invite)
            join.stdin.close()
            until(lambda: all(json.loads((s / 'status.json').read_text())['state'] == 'connected'
                              for s in sessions))
            # Two actual !Scale processes, not a Python stand-in for either player.
            games = [launch([scale, '--peer-lab', str(session), '--smoke-' + side],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                     for session, side in zip(sessions, ('left', 'right'))]
            with (sessions[0] / 'chat.out').open('ab') as stream:
                stream.write(pack('Aether chat during routed !Scale co-op'))
            until(lambda: 'Aether chat during routed !Scale co-op' in (sessions[1] / 'chat.in').read_text())
            for game, side in zip(games, ('left', 'right')):
                out, err = game.communicate(timeout=20)
                self.assertEqual(game.returncode, 0, err)
                self.assertIn(f'Peer Lab {side}: remote pawn received and relay charged', out)
                print(out.strip())
        finally:
            for process in reversed(processes):
                if process.poll() is None:
                    process.terminate()
                process.wait(timeout=6)


if __name__ == '__main__':
    unittest.main()
