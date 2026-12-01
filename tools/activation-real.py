#!/usr/bin/env python3
"""Exercise the actual v0.3.14->candidate activation transaction with real sandboxed WebKit."""
import hashlib,os,pathlib,shutil,sys,tempfile
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
import managed_activation as a,preview_channel as p,update_aether as u
old,new=map(lambda x:pathlib.Path(x).resolve(),sys.argv[1:3])
target=(pathlib.Path(__file__).resolve().parents[1]/"VERSION").read_text().strip()
assert u.binary_version(old)=="0.3.14" and u.binary_version(new)==target
with tempfile.TemporaryDirectory(prefix="aether-activation-real-") as d:
    root=pathlib.Path(d);binary=root/"aether";shutil.copyfile(old,binary);binary.chmod(0o700)
    pending=root/a.PENDING;shutil.copyfile(new,pending);pending.chmod(0o600)
    p.select(root,"preview")
    spec={"schema":1,"launcher_schema":1,"tag":f"v{target}-preview.1","url":f"https://github.com/{p.REPO}/releases/download/v{target}-preview.1/{p.ASSET}","size":pending.stat().st_size,"sha256":p.digest_file(pending),"commit":None}
    p.write_json(root/a.RECEIPT,spec)
    sentinel=root/"profile-sentinel";sentinel.write_text("unchanged")
    print(a.activate(root,u.binary_version,a.smoke),flush=True)
    assert u.binary_version(binary)==target
    assert u.binary_version(root/a.BACKUP)=="0.3.14"
    assert sentinel.read_text()=="unchanged"
    assert p.read_json(root/a.ACTIVE)["sha256"]==p.digest_file(binary)
    print("PASS actual two-version activation with normal/private renderer health before and after swap",flush=True)
