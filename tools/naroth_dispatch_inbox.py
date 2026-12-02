#!/usr/bin/env python3
"""Publish one authenticated, owner-reviewed Aether directive. POSIX only."""
import argparse
import hashlib
import hmac
import os
import secrets
import stat
import sys
from pathlib import Path

KEY = 'directive-inbox.key'
MESSAGE = 'directive-inbox.msg'
MAX = 244096


def private_stat(s, directory=False):
    return (s.st_uid == os.getuid() and not s.st_mode & 0o077
            and (stat.S_ISDIR(s.st_mode) if directory else
                 stat.S_ISREG(s.st_mode) and s.st_nlink == 1))


def read_key(root):
    fd = os.open(KEY, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=root)
    with os.fdopen(fd, 'rb') as f:
        if not private_stat(os.fstat(f.fileno())):
            raise ValueError('unsafe inbox key')
        key = f.read(33)
        if len(key) != 32:
            raise ValueError('invalid inbox key length')
        return key


def envelope(key, payload):
    if not (0 < len(payload) <= MAX) or b'\x00' in payload:
        raise ValueError('invalid directive size or encoding')
    payload.decode('utf-8', errors='strict')
    if not payload.startswith(b'AETHER-DIRECTIVE/1\n') or b'\n\n' not in payload:
        raise ValueError('structured directive envelope required')
    mac = hmac.new(key, payload, hashlib.sha256).hexdigest().encode('ascii')
    return b'AETHER-INBOX/1\n' + mac + b'\n' + payload


def publish(directory, payload, replace=False):
    """Write a signed inbox file, never write the queue or send messages."""
    root = os.open(directory, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    temporary = None
    try:
        if not private_stat(os.fstat(root), directory=True):
            raise ValueError('unsafe inbox directory')
        data = envelope(read_key(root), payload)
        temporary = '.directive-' + secrets.token_hex(16)
        fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                     0o600, dir_fd=root)
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        if replace:
            try:
                current = os.stat(MESSAGE, dir_fd=root, follow_symlinks=False)
                if not private_stat(current):
                    raise ValueError('unsafe existing inbox file')
            except FileNotFoundError:
                pass
            os.replace(temporary, MESSAGE, src_dir_fd=root, dst_dir_fd=root)
        else:
            # link is atomic and refuses to overwrite an existing envelope.
            # Aether rejects multiple links; after unlink only the inbox remains.
            os.link(temporary, MESSAGE, src_dir_fd=root, dst_dir_fd=root,
                    follow_symlinks=False)
            os.unlink(temporary, dir_fd=root)
        temporary = None
        os.fsync(root)
    finally:
        if temporary is not None:
            try:
                os.unlink(temporary, dir_fd=root)
            except FileNotFoundError:
                pass
        os.close(root)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('directive', type=Path, help='UTF-8 structured directive file')
    p.add_argument('--directory', type=Path, required=True, help='owner-approved normal Dispatch state directory')
    p.add_argument('--replace', action='store_true', help='explicitly replace an earlier inbox envelope')
    a = p.parse_args()
    try:
        with a.directive.open('rb') as f:
            payload = f.read(MAX + 1)
        publish(a.directory, payload, a.replace)
    except (OSError, ValueError) as exc:
        # No secret or message body in diagnostics. Path strings may be private.
        print('Inbox write refused: ' + type(exc).__name__, file=sys.stderr)
        return 1
    print('Authenticated directive available for explicit owner review. Not queued or sent.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
