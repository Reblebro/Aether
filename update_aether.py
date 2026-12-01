#!/usr/bin/env python3
"""Aether stable-release updater. No source builds, remote scripts or root access."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import stat
import subprocess
import sys
import tempfile
import time
import urllib.parse
import urllib.request
import preview_channel as preview
import managed_activation as activation

REPO = "Reblebro/Aether"
API = f"https://api.github.com/repos/{REPO}/releases/latest"
ASSET = "aether-linux-x86_64"
MAX_META = 2 * 1024 * 1024
MAX_BINARY = 32 * 1024 * 1024
INTERVAL = 24 * 3600
VERSION = re.compile(r"(?:v)?(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\Z")
HOSTS = {"api.github.com", "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com"}


def version(text):
    match = VERSION.fullmatch(text)
    if not match:
        raise ValueError("not a stable version")
    return tuple(int(x) for x in match.groups())


def asset_spec(meta, installed):
    if not isinstance(meta, dict) or meta.get("draft") is not False or meta.get("prerelease") is not False:
        raise ValueError("not a published stable release")
    tag = meta["tag_name"]
    if version(tag) <= version(installed):
        return None
    assets = [a for a in meta["assets"] if isinstance(a, dict) and a.get("name") == ASSET]
    if len(assets) != 1:
        raise ValueError("missing or ambiguous platform asset")
    asset = assets[0]
    expected = f"https://github.com/{REPO}/releases/download/{tag}/{ASSET}"
    digest, size = asset.get("digest"), asset.get("size")
    if (asset.get("browser_download_url") != expected or asset.get("state") != "uploaded"
            or not isinstance(digest, str) or not re.fullmatch(r"sha256:[a-f0-9]{64}", digest)
            or type(size) is not int or not 1 <= size <= MAX_BINARY):
        raise ValueError("invalid release asset metadata")
    return expected, digest[7:], size, version(tag)


def valid_url(url):
    u = urllib.parse.urlsplit(url)
    return u.scheme == "https" and u.hostname in HOSTS and u.username is None and u.password is None and u.port in (None, 443)


class RestrictedRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not valid_url(newurl):
            raise ValueError("unapproved update redirect")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def open_url(url, accept):
    if not valid_url(url):
        raise ValueError("unapproved update URL")
    opener = urllib.request.build_opener(RestrictedRedirect())
    request = urllib.request.Request(url, headers={"User-Agent": "Aether-Updater", "Accept": accept})
    return opener.open(request, timeout=15)


def binary_version(path):
    out = subprocess.check_output([str(path), "--version"], timeout=5, text=True, stderr=subprocess.DEVNULL)
    match = re.fullmatch(r"Aether ([^\s]+)\s*", out)
    if not match:
        raise ValueError("unexpected executable version")
    version(match[1])
    return match[1]


def private_root(root):
    st = root.lstat()
    return stat.S_ISDIR(st.st_mode) and st.st_uid == os.getuid() and not st.st_mode & 0o077


def fetch_binary(spec, root, binary):
    url, expected, size, target = spec
    fd, name = tempfile.mkstemp(prefix=".incoming-", dir=root)
    stage = Path(name)
    try:
        digest = hashlib.sha256()
        count = 0
        deadline = time.monotonic() + 120
        with os.fdopen(fd, "wb") as out, open_url(url, "application/octet-stream") as response:
            while True:
                if time.monotonic() > deadline:
                    raise ValueError("download deadline")
                chunk = response.read(65536)
                if not chunk:
                    break
                count += len(chunk)
                if count > size:
                    raise ValueError("unexpected asset size")
                digest.update(chunk)
                out.write(chunk)
            out.flush()
            os.fsync(out.fileno())
        if count != size or digest.hexdigest() != expected:
            raise ValueError("release digest mismatch")
        stage.chmod(0o700)
        if version(binary_version(stage)) != target:
            raise ValueError("binary version does not match release")
        if version(binary_version(binary)) >= target:
            return "Already updated"
        # Keep the installed executable as a rollback copy. Running Linux processes
        # continue using their original inode; the new version opens next launch.
        backup = root / ".previous-stage"
        try:
            backup.unlink(missing_ok=True)
            os.link(binary, backup, follow_symlinks=False)
            os.replace(backup, root / "aether.previous")
        finally:
            backup.unlink(missing_ok=True)
        os.replace(stage, binary)
        dirfd = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(dirfd)
        finally:
            os.close(dirfd)
        return "Update installed; available next launch"
    finally:
        stage.unlink(missing_ok=True)


def write_status(root, value):
    fd, name = tempfile.mkstemp(prefix=".status-", dir=root)
    try:
        with os.fdopen(fd, "w") as stream:
            json.dump({"checked": int(time.time()), "status": value}, stream)
        os.replace(name, root / "update-status.json")
    finally:
        Path(name).unlink(missing_ok=True)


def run(root, force=False, channel=None):
    if os.getuid() == 0 or os.geteuid() == 0 or platform.system() != "Linux" or platform.machine() != "x86_64":
        return
    if not private_root(root):
        raise ValueError("unsafe install directory")
    binary = root / "aether"
    st = binary.lstat()
    if not stat.S_ISREG(st.st_mode) or st.st_uid != os.getuid() or st.st_mode & 0o022:
        raise ValueError("unsafe installed executable")
    fd = os.open(root / ".update.lock", os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW | os.O_CLOEXEC, 0o600)
    with os.fdopen(fd, "r+") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return
        if (root/activation.JOURNAL).exists():
            write_status(root,"Interrupted activation; run aether --recover-update")
            return
        if channel is not None:
            preview.select(root,channel)
            force=True
        selected=preview.selected(root)
        status_file = root / "update-status.json"
        if not force:
            try:
                elapsed = time.time() - status_file.lstat().st_mtime
                if 0 <= elapsed < INTERVAL:
                    return
            except FileNotFoundError:
                pass
        try:
            installed = binary_version(binary)
            endpoint=API if selected=="stable" else f"https://api.github.com/repos/{REPO}/releases?per_page=100"
            with open_url(endpoint, "application/vnd.github+json") as response:
                data = response.read(MAX_META + 1)
            if len(data) > MAX_META:
                raise ValueError("release metadata too large")
            current=preview.installed_key(root,binary,installed)
            if selected=="preview" or current[3]==0:
                releases=json.loads(data)
                if selected=="stable":releases=[releases]
                spec=preview.choose(releases,current,selected)
                result=preview.stage(root,spec,open_url) if spec else "No newer eligible release"
            else:
                spec = asset_spec(json.loads(data), installed)
                result = fetch_binary(spec, root, binary) if spec else "Current stable version"
        except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError):
            result = "Update unavailable or rejected; installed version retained"
        write_status(root, result)


if __name__ == "__main__":
    try:
        import argparse
        parser=argparse.ArgumentParser(description=__doc__)
        parser.add_argument("--check-now",action="store_true")
        parser.add_argument("--channel",choices=("stable","preview"))
        parser.add_argument("--status",action="store_true")
        parser.add_argument("--apply-staged",action="store_true")
        parser.add_argument("--recover-only",action="store_true")
        args=parser.parse_args()
        root=Path(__file__).resolve().parent
        if sum((args.status,args.apply_staged,args.recover_only))>1 or ((args.status or args.apply_staged or args.recover_only) and (args.channel or args.check_now)):parser.error("choose one update operation")
        if not private_root(root):raise ValueError("unsafe install directory")
        if args.status:
            print("Selected channel: "+preview.selected(root))
            if (root/activation.JOURNAL).exists():print("Interrupted activation; recover before launch")
            else:print("Installed: Aether "+binary_version(root/"aether"))
            for name in ("active-release.json","migration-receipt.json","staged-release.json","update-status.json"):
                try:receipt=preview.read_json(root/name)
                except FileNotFoundError:continue
                print(name+": "+json.dumps(receipt,sort_keys=True))
        elif args.apply_staged or args.recover_only:
            print(activation.apply(root,recovery_only=args.recover_only))
        else:run(root,force=args.check_now,channel=args.channel)
    except (OSError, ValueError, RuntimeError, KeyError, subprocess.SubprocessError) as exc:
        print("Aether update stopped: "+str(exc),file=sys.stderr)
        sys.exit(1)
