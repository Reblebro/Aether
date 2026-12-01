"""Local migration of the updater companions carried by a verified Aether binary.

No network, no root, no profile writes. The flat launcher remains compatible.
The three companion APIs retain backwards compatibility; publish the entrypoint
last, so a crash leaves either the old updater or the new complete updater.
The next normal launch can repair an interrupted companion migration.
"""
import contextlib
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import tempfile

HELPERS=("preview_channel.py","managed_activation.py","update_aether.py")
HELPER_MARKER="helpers-release.json"
HELPER_LIMIT=256*1024

def helper_version(v):
    if not isinstance(v,str) or not re.fullmatch(r"(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})",v):
        raise ValueError("invalid helper version")
    return tuple(map(int,v.split(".")))

def helper_safe(path,directory=False):
    s=path.lstat()
    if s.st_uid!=os.getuid() or s.st_mode&0o077 or not (stat.S_ISDIR(s.st_mode) if directory else stat.S_ISREG(s.st_mode)):
        raise ValueError("unsafe helper path")
    return s

def helper_read(path):
    helper_safe(path)
    with path.open("rb") as f:
        data=f.read(HELPER_LIMIT+1)
    if len(data)>HELPER_LIMIT:raise ValueError("helper too large")
    return data

def helper_hash(data):
    return hashlib.sha256(data).hexdigest()

def helper_fsync(root):
    fd=os.open(root,os.O_RDONLY|os.O_DIRECTORY)
    try:os.fsync(fd)
    finally:os.close(fd)

def helper_write(path,data):
    fd,tmp=tempfile.mkstemp(prefix=".helper-",dir=path.parent)
    try:
        with os.fdopen(fd,"wb") as out:
            out.write(data);out.flush();os.fsync(out.fileno())
        os.replace(tmp,path);helper_fsync(path.parent)
    finally:Path(tmp).unlink(missing_ok=True)

def helper_receipt(version,files):
    helper_version(version)
    if set(files)!=set(HELPERS):raise ValueError("wrong embedded helper set")
    if any(not isinstance(x,bytes) or not 0<len(x)<=HELPER_LIMIT for x in files.values()):
        raise ValueError("invalid embedded helper payload")
    return {"schema":1,"version":version,"files":{n:helper_hash(files[n]) for n in HELPERS}}

def helper_read_marker(root):
    try:r=json.loads(helper_read(root/HELPER_MARKER))
    except FileNotFoundError:return None
    if not isinstance(r,dict) or set(r)!={"schema","version","files"} or r["schema"]!=1 or not isinstance(r["files"],dict) or set(r["files"])!=set(HELPERS):
        raise ValueError("invalid helper receipt")
    helper_version(r["version"])
    if any(not isinstance(h,str) or not re.fullmatch(r"[a-f0-9]{64}",h) for h in r["files"].values()):
        raise ValueError("invalid helper digest")
    return r

def helper_backup(root,current):
    if not current:return
    backups=root/"helper-backups"
    backups.mkdir(mode=0o700,exist_ok=True);helper_safe(backups,True)
    identity=helper_hash(json.dumps({n:helper_hash(x) for n,x in current.items()},sort_keys=True).encode())
    slot=backups/identity
    if slot.exists() or slot.is_symlink():
        helper_safe(slot,True)
        if set(x.name for x in slot.iterdir())!=set(current) or any(helper_read(slot/n)!=data for n,data in current.items()):
            raise ValueError("helper backup integrity mismatch")
        return
    with tempfile.TemporaryDirectory(prefix=".snapshot-",dir=backups) as tmp:
        stage=Path(tmp)/"snapshot";stage.mkdir(mode=0o700)
        for n,data in current.items():helper_write(stage/n,data)
        os.rename(stage,slot);helper_fsync(backups)

def migrate_helpers(root,version,embedded):
    """Returns only after the installed flat helper set is coherent."""
    root=Path(root);helper_safe(root,True);helper_safe(root/"aether")
    wanted=helper_receipt(version,embedded)
    fd=os.open(root/".update.lock",os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW|os.O_CLOEXEC|os.O_NONBLOCK,0o600)
    with contextlib.ExitStack() as stack:
        stack.callback(os.close,fd)
        s=os.fstat(fd)
        if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&0o077:raise ValueError("unsafe helper lock")
        fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
        if (root/"activation-journal.json").exists() or (root/"activation-journal.json").is_symlink():
            raise ValueError("activation recovery required")
        marker=helper_read_marker(root)
        current={}
        for n in HELPERS:
            try:current[n]=helper_read(root/n)
            except FileNotFoundError:pass
        hashes={n:helper_hash(data) for n,data in current.items()}
        if marker and helper_version(marker["version"])>=helper_version(version):
            if marker["version"]==version and marker!=wanted:raise ValueError("same-version helper identity conflict")
            if hashes==marker["files"]:return
            if helper_version(marker["version"])>helper_version(version):raise ValueError("newer helper set damaged; refusing downgrade")
        # Old browser processes must not replace newer installed companions.
        installed=subprocess.check_output([str(root/"aether"),"--version"],text=True,timeout=5).strip()
        if installed!="Aether "+version:raise ValueError("installed binary changed before helper migration")
        for n in HELPERS:compile(embedded[n],n,"exec")
        if hashes!=wanted["files"]:
            helper_backup(root,current)
            for n in HELPERS:
                if current.get(n)!=embedded[n]:helper_write(root/n,embedded[n])
        if any(helper_hash(helper_read(root/n))!=wanted["files"][n] for n in HELPERS):
            raise ValueError("helper migration integrity mismatch")
        helper_write(root/HELPER_MARKER,(json.dumps(wanted,sort_keys=True)+"\n").encode())
