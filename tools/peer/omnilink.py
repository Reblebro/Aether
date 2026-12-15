#!/usr/bin/env python3
"""OmniLink v1: one invited peer, authenticated direct TLS, no discovery or relay."""
import argparse
import base64
import hashlib
import hmac
import ipaddress
import json
import os
from pathlib import Path
import re
import secrets
import select
import socket
import ssl
import stat
import subprocess
import sys
import tempfile
import time

MAX_WIRE = 4096
MAX_INVITE = 512
MAX_CHAT = 1000
LAN = tuple(map(ipaddress.ip_network, ('10.0.0.0/8', '172.16.0.0/12',
                                       '192.168.0.0/16', '127.0.0.0/8')))
ROUTED = tuple(map(ipaddress.ip_network, ('100.64.0.0/10', 'fd7a:115c:a1e0::/48',
                                          '2000::/3')))
# These special ranges must not be used to target local/synthetic endpoints.
NO_ROUTED = tuple(map(ipaddress.ip_network, ('2001:db8::/32', '2001::/23',
                                             '2002::/16', '3fff::/20')))
HEX64 = re.compile(r'[0-9a-f]{64}')
SCALE = re.compile(rb'SCALE1 ([1-9][0-9]{0,19}) (-?[0-9]{1,6}) (-?[0-9]{1,6}) ([0-3])\n')


def lan_ip(value):
    ip = ipaddress.IPv4Address(value)
    if not any(ip in network for network in LAN):
        raise ValueError('Choose a private LAN IPv4 address.')
    return str(ip)


def routed_ip(value):
    if '%' in value:
        raise ValueError('Scoped addresses are not accepted.')
    ip = ipaddress.ip_address(value)
    if (any(ip in net for net in ROUTED) and not any(ip in net for net in NO_ROUTED)
            and (ip.is_global or ip in ROUTED[0] or ip in ROUTED[1])):
        return str(ip)
    raise ValueError('Choose a global IPv6 address or a supported private mesh address.')


def pack(obj):
    return json.dumps(obj, separators=(',', ':'), ensure_ascii=False).encode('utf-8') + b'\n'


def encode_invite(ip, port, cert, token, network='lan'):
    d = {'ip': ip, 'port': port, 'cert': cert, 'token': token}
    return ('omni2.' if network == 'routed' else 'omni1.') + base64.urlsafe_b64encode(pack(d)).decode().rstrip('=')


def decode_invite(value):
    value = value.strip()
    if not re.fullmatch(r'omni[12]\.[A-Za-z0-9_-]{20,500}', value) or len(value) > MAX_INVITE:
        raise ValueError('Invalid OmniLink invite.')
    b = value[6:]
    d = json.loads(base64.b64decode(b + '=' * (-len(b) % 4), altchars=b'-_', validate=True))
    if not isinstance(d, dict) or set(d) != {'ip', 'port', 'cert', 'token'}:
        raise ValueError('Invalid OmniLink invite.')
    if not isinstance(d['ip'], str) or type(d['port']) is not int or not 1 <= d['port'] <= 65535:
        raise ValueError('Invalid invite address.')
    for field in ('cert', 'token'):
        if not isinstance(d[field], str) or not HEX64.fullmatch(d[field]):
            raise ValueError('Invalid invite key.')
    d['ip'] = (routed_ip if value.startswith('omni2.') else lan_ip)(d['ip'])
    return d


def state_record(data):
    if len(data) > 96:
        return None
    m = SCALE.fullmatch(data)
    if not m:
        return None
    seq, x, z, flags = map(int, m.groups())
    if seq >= 2**64 or not (-100000 <= x <= 100000 and -100000 <= z <= 100000):
        return None
    return seq


def chat_text(value):
    if not isinstance(value, str) or not value.strip():
        raise ValueError('Expected nonempty chat text.')
    if any(ord(c) < 32 and c not in '\n\t' for c in value):
        raise ValueError('Unexpected control character.')
    if len(value.encode('utf-8')) > MAX_CHAT:
        raise ValueError('Chat text exceeds limit.')
    return value


def atomic(path, data):
    fd, tmp_name = tempfile.mkstemp(prefix='.omni-', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
        os.replace(tmp_name, path)
    finally:
        if os.path.lexists(tmp_name):
            os.unlink(tmp_name)


def state_file(path):
    # Bounded read of a regular, non-link file, even if a companion misbehaves.
    if not stat.S_ISREG(path.lstat().st_mode):
        raise OSError('Expected a regular state file.')
    with path.open('rb') as f:
        return f.read(97)


def update_status(directory, state, detail=''):
    atomic(directory / 'status.json', pack({'state': state, 'detail': detail}))


def cert_context(directory):
    cert, key = directory / 'tls-cert.pem', directory / 'tls-key.pem'
    subprocess.run(['openssl', 'req', '-new', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256',
                    '-x509', '-nodes', '-days', '1', '-subj', '/CN=OmniLink LAN Session',
                    '-keyout', str(key), '-out', str(cert)], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_3
    ctx.load_cert_chain(cert, key)
    fingerprint = hashlib.sha256(ssl.PEM_cert_to_DER_cert(cert.read_text())).hexdigest()
    key.unlink()
    cert.unlink()
    return ctx, fingerprint


class Link:
    def __init__(self, conn):
        self.conn = conn
        self.buffer = bytearray()

    def send(self, obj):
        wire = pack(obj)
        if len(wire) > MAX_WIRE:
            raise ValueError('Frame too large.')
        self.conn.sendall(wire)

    def receive(self, wait):
        end = time.monotonic() + wait
        while b'\n' not in self.buffer:
            if len(self.buffer) >= MAX_WIRE:
                raise ValueError('Oversized peer frame.')
            left = max(0, end - time.monotonic())
            if not self.conn.pending() and not select.select([self.conn], [], [], left)[0]:
                return None
            # TLS can consume a control record without yielding application bytes.
            self.conn.settimeout(max(.05, min(1, left)))
            try:
                data = self.conn.recv(MAX_WIRE - len(self.buffer))
            except (TimeoutError, ssl.SSLWantReadError):
                return None
            finally:
                self.conn.settimeout(2)
            if not data:
                raise EOFError()
            self.buffer.extend(data)
        line, _, remaining = self.buffer.partition(b'\n')
        self.buffer = bytearray(remaining)
        # JSON null is a malformed frame, not the timeout sentinel.
        obj = json.loads(line)
        if not isinstance(obj, dict):
            raise ValueError('Unsupported peer frame.')
        return obj


def accept_peer(args, directory):
    validator = routed_ip if args.network == 'routed' else lan_ip
    ip = validator(args.ip)
    family = socket.AF_INET6 if ':' in ip else socket.AF_INET
    context, fingerprint = cert_context(directory)
    code = secrets.token_hex(32)
    with socket.socket(family, socket.SOCK_STREAM) as listener:
        if family == socket.AF_INET6:
            listener.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
        port = args.port if args.port is not None else (43800 if args.network == 'routed' else 0)
        listener.bind((ip, port))
        listener.listen(2)
        listener.settimeout(.5)
        atomic(directory / 'invite.txt',
               (encode_invite(ip, listener.getsockname()[1], fingerprint, code, args.network) + '\n').encode())
        update_status(directory, 'waiting', 'Waiting for one invited peer.')
        end = time.monotonic() + 180
        while time.monotonic() < end:
            try:
                raw, address = listener.accept()
            except TimeoutError:
                continue
            wrapped = None
            try:
                validator(address[0])
                raw.settimeout(1.5)
                wrapped = context.wrap_socket(raw, server_side=True)
                link = Link(wrapped)
                hello = link.receive(2.5)
                if (isinstance(hello, dict) and set(hello) == {'kind', 'token'} and
                        hello['kind'] == 'hello' and isinstance(hello['token'], str) and
                        HEX64.fullmatch(hello['token']) and hmac.compare_digest(code, hello['token'])):
                    link.send({'kind': 'welcome'})
                    (directory / 'invite.txt').unlink(missing_ok=True)
                    return link
            except (ValueError, OSError, EOFError):
                pass
            if wrapped:
                wrapped.close()
            else:
                raw.close()
    raise TimeoutError('Invite expired without an authenticated peer.')


def join_peer(args, directory):
    if args.invite_stdin:
        value = sys.stdin.readline(MAX_INVITE + 1)
    else:
        with Path(args.invite_file).open(encoding='ascii') as f:
            value = f.readline(MAX_INVITE + 1)
    if len(value) > MAX_INVITE:
        raise ValueError('Invite too long.')
    d = decode_invite(value)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_3
    # Verify an out-of-band pinned certificate before revealing the invite.
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE
    update_status(directory, 'waiting', 'Connecting directly to your invited peer.')
    raw = socket.create_connection((d['ip'], d['port']), timeout=4)
    wrapped = None
    try:
        wrapped = ctx.wrap_socket(raw, server_hostname=None)
        fingerprint = hashlib.sha256(wrapped.getpeercert(binary_form=True)).hexdigest()
        if not hmac.compare_digest(fingerprint, d['cert']):
            raise ValueError('Host did not match the invite.')
        link = Link(wrapped)
        link.send({'kind': 'hello', 'token': d['token']})
        if link.receive(3) != {'kind': 'welcome'}:
            raise ValueError('Host did not accept the invite.')
        return link
    except BaseException:
        (wrapped or raw).close()
        raise


def exchange(link, directory):
    sent, received = 0, 0
    last_ping, last_peer = 0., time.monotonic()
    quota_since, quota = last_peer, 0
    transcript_bytes = 0
    with (directory / 'chat.out').open('rb') as outbound, (directory / 'chat.in').open('ab', buffering=0) as inbound:
        update_status(directory, 'connected', 'One peer connected over direct TLS.')
        while True:
            now = time.monotonic()
            if now - last_peer > 12:
                raise TimeoutError('Peer disconnected.')
            if now - last_ping >= 3:
                link.send({'kind': 'ping'})
                last_ping = now
            try:
                source = state_file(directory / 'local.state')
            except (FileNotFoundError, PermissionError):
                source = b''
            seq = state_record(source)
            if seq and seq > sent:
                link.send({'kind': 'scale', 'state': source.decode('ascii')})
                sent = seq
            position = outbound.tell()
            line = outbound.readline(MAX_WIRE + 1)
            if line:
                if len(line) > MAX_WIRE:
                    raise ValueError('Local chat file contains an oversized record.')
                if not line.endswith(b'\n'):
                    outbound.seek(position)
                else:
                    link.send({'kind': 'chat', 'text': chat_text(json.loads(line))})
            # Bound work per loop: the game and local chat still get serviced
            # even if the peer continuously sends events.
            for packet_no in range(8):
                msg = link.receive(.05 if packet_no == 0 else 0)
                if msg is None:
                    break
                now = time.monotonic()
                if now - quota_since >= 1:
                    quota_since, quota = now, 0
                quota += 1
                if quota > 160:
                    raise ValueError('Peer exceeded the session message rate.')
                last_peer = now
                kind = msg.get('kind')
                if kind == 'chat' and set(msg) == {'kind', 'text'}:
                    message = pack(chat_text(msg['text']))
                    transcript_bytes += len(message)
                    if transcript_bytes > 2 * 1024 * 1024:
                        raise ValueError('Session transcript reached its local size limit.')
                    inbound.write(message)
                elif kind == 'scale' and set(msg) == {'kind', 'state'} and isinstance(msg['state'], str):
                    record = msg['state'].encode('ascii')
                    seq = state_record(record)
                    if seq is None:
                        raise ValueError('Peer sent invalid game state.')
                    if seq > received:
                        atomic(directory / 'peer.state', record)
                        received = seq
                elif msg != {'kind': 'ping'}:
                    raise ValueError('Peer sent an unsupported message.')


def setup_session(path):
    if path.is_symlink():
        raise ValueError('Session directory must not be a link.')
    path.mkdir(mode=0o700, parents=True, exist_ok=True)
    if any(path.iterdir()):
        raise ValueError('Choose a new, empty session directory.')
    if os.name == 'posix':
        path.chmod(0o700)
    for file in ('chat.in', 'chat.out'):
        (path / file).touch(mode=0o600, exist_ok=False)


def main():
    os.umask(0o077)
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest='mode', required=True)
    host, join = sub.add_parser('host'), sub.add_parser('join')
    for parser in (host, join):
        parser.add_argument('--session-dir', type=Path, required=True)
    host.add_argument('--ip', required=True, help='Your private LAN IPv4, global IPv6, or private mesh address.')
    host.add_argument('--network', choices=('lan', 'routed'), default='lan')
    host.add_argument('--port', type=int, choices=range(65536), metavar='0-65535',
                      help='Default: 43800 for routed sessions, automatic for LAN.')
    sources = join.add_mutually_exclusive_group(required=True)
    sources.add_argument('--invite-file', type=Path)
    sources.add_argument('--invite-stdin', action='store_true')
    args = p.parse_args()
    try:
        setup_session(args.session_dir)
    except (OSError, ValueError) as error:
        print(str(error), file=sys.stderr)
        return 2
    directory = args.session_dir
    link = None
    try:
        link = (accept_peer if args.mode == 'host' else join_peer)(args, directory)
        with link.conn:
            exchange(link, directory)
    except KeyboardInterrupt:
        update_status(directory, 'closed', 'Session closed.')
    except EOFError:
        if link is None:
            update_status(directory, 'error', 'Host disconnected before accepting the invite.')
            return 1
        update_status(directory, 'closed', 'Peer disconnected.')
    except (OSError, ValueError, RecursionError, subprocess.SubprocessError):
        # Parse errors can contain untrusted strings. Never surface raw peer data.
        detail = ('Session ended or could not connect. Check the invite, reachability, '
                  'local firewall, and OpenSSL availability on the host.')
        update_status(directory, 'error', detail)
        print(detail, file=sys.stderr)
        return 1
    finally:
        for transient in ('invite.txt', 'peer.state', 'tls-key.pem', 'tls-cert.pem'):
            (directory / transient).unlink(missing_ok=True)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
