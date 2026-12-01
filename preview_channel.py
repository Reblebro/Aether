"""Opt-in preview discovery/staging; never runs a downloaded executable.
Stable default and explicit switching; no implicit activation or self-replacement."""
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import tempfile
import time

TAG=re.compile(r"v(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})(?:-preview\.([1-9][0-9]{0,5}))?\Z")
REPO="Reblebro/Aether"
ASSET="aether-linux-x86_64"
MAX_BINARY=32*1024*1024
def tag_key(tag):
    m=TAG.fullmatch(tag)
    if not m:raise ValueError("invalid release tag")
    x,y,z,n=m.groups()
    # A stable tag ranks above all previews of the same numeric version.
    return int(x),int(y),int(z),int(n is None),int(n or 0)
def digest_file(path):
    h=hashlib.sha256()
    with path.open("rb") as stream:
        while (chunk:=stream.read(65536)):h.update(chunk)
    return h.hexdigest()
def owned(path,private=True):
    s=path.lstat()
    if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&(0o077 if private else 0o022):
        raise ValueError("unsafe local update file")
    return s
def read_json(path):
    owned(path)
    with path.open("rb") as stream:data=stream.read(16385)
    if len(data)>16384:raise ValueError("local update receipt too large")
    return json.loads(data)
def write_json(path,data):
    fd,name=tempfile.mkstemp(prefix=".receipt-",dir=path.parent)
    try:
        with os.fdopen(fd,"w") as stream:
            json.dump(data,stream);stream.flush();os.fsync(stream.fileno())
        os.replace(name,path)
        directory=os.open(path.parent,os.O_DIRECTORY|os.O_RDONLY)
        try:os.fsync(directory)
        finally:os.close(directory)
    finally:Path(name).unlink(missing_ok=True)
def selected(root):
    path=root/"update-channel.json"
    try:choice=read_json(path)
    except FileNotFoundError:return "stable"
    if choice not in ({"schema":1,"channel":"stable"},{"schema":1,"channel":"preview"}):raise ValueError("invalid channel preference")
    return choice["channel"]
def select(root,channel):
    if channel not in ("stable","preview"):raise ValueError("invalid channel")
    write_json(root/"update-channel.json",{"schema":1,"channel":channel})
def installed_key(root,binary,version):
    numeric=tag_key("v"+version)[:3]
    # Imported explicit migration receipt or verified local active receipt.
    for name in ("active-release.json","migration-receipt.json"):
        try:r=read_json(root/name)
        except FileNotFoundError:continue
        if tag_key(r["tag"])[:3]==numeric and r["sha256"]==digest_file(binary):
            return tag_key(r["tag"])
    # Unknown same-number identity: conservatively regard as stable. No replay.
    return (*numeric,1,0)
def choose(releases,current,channel):
    if channel not in ("preview","stable") or not isinstance(releases,list):raise ValueError("bad release collection")
    eligible=[]
    for release in releases:
        if not isinstance(release,dict) or release.get("draft") is not False:continue
        try:tag=release["tag_name"];key=tag_key(tag)
        except (KeyError,ValueError,TypeError):continue
        preview=key[3]==0
        if release.get("prerelease") is not preview or (preview and channel=="stable") or key<=current:continue
        eligible.append((key,release))
    if not eligible:return None
    best=max(x[0] for x in eligible)
    winners=[x[1] for x in eligible if x[0]==best]
    if len(winners)!=1:raise ValueError("ambiguous release identity")
    r=winners[0];tag=r["tag_name"]
    assets=[a for a in r["assets"] if isinstance(a,dict) and a.get("name")==ASSET]
    if len(assets)!=1:raise ValueError("missing or ambiguous Linux asset")
    a=assets[0];url=f"https://github.com/{REPO}/releases/download/{tag}/{ASSET}"
    d,n=a.get("digest"),a.get("size")
    if a.get("state")!="uploaded" or a.get("browser_download_url")!=url or not isinstance(d,str) or not re.fullmatch("sha256:[a-f0-9]{64}",d) or type(n) is not int or not 1<=n<=MAX_BINARY:raise ValueError("invalid Linux asset metadata")
    target=r.get("target_commitish")
    return {"schema":1,"tag":tag,"url":url,"sha256":d[7:],"size":n,"commit":target if isinstance(target,str) and re.fullmatch("[0-9a-f]{40}",target) else None,"launcher_schema":1}
def stage(root,spec,open_url):
    # Caller owns existing update lock. One staging slot; never execute payload.
    pending=root/"aether.pending";receipt=root/"staged-release.json"
    if pending.exists() or pending.is_symlink():
        owned(pending)
        try:previous=read_json(receipt)
        except FileNotFoundError:previous=None
        if previous==spec and pending.stat().st_size==spec["size"] and digest_file(pending)==spec["sha256"]:return "Already staged "+spec["tag"]+"; activation not enabled"
        # Retain a different verified payload unless it is the exact release
        # already activated. A crash after journal removal but before staging
        # cleanup must not permanently occupy the single staging slot.
        if previous and previous.get("sha256")==digest_file(pending):
            try:active=read_json(root/"active-release.json")
            except FileNotFoundError:active=None
            consumed=(isinstance(active,dict) and
                      active.get("tag")==previous.get("tag") and
                      active.get("sha256")==previous.get("sha256") and
                      owned(root/"aether").st_size==previous.get("size") and
                      digest_file(root/"aether")==previous.get("sha256"))
            if not consumed:return "Other release already staged; activation not enabled"
        # Interrupted unverified slot: no execution; replace only after download verifies.
    fd,name=tempfile.mkstemp(prefix=".preview-incoming-",dir=root)
    try:
        count=0;h=hashlib.sha256();deadline=time.monotonic()+120
        with os.fdopen(fd,"wb") as stream,open_url(spec["url"],"application/octet-stream") as response:
            while (chunk:=response.read(65536)):
                if time.monotonic()>deadline:raise ValueError("preview deadline")
                count+=len(chunk)
                if count>spec["size"]:raise ValueError("preview exceeds declared size")
                h.update(chunk);stream.write(chunk)
            if count!=spec["size"] or h.hexdigest()!=spec["sha256"]:raise ValueError("preview integrity failed")
            stream.flush();os.fsync(stream.fileno())
        with open(name,"rb") as stream:header=stream.read(20)
        if header[:6]!=b"\x7fELF\x02\x01" or header[18:20]!=b"\x3e\x00":raise ValueError("not Linux x86-64 ELF")
        os.replace(name,pending);write_json(receipt,spec)
        return "Verified bytes staged "+spec["tag"]+"; activation not enabled"
    finally:Path(name).unlink(missing_ok=True)
