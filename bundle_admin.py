#!/usr/bin/env python3
"""Explicit local review installer. Independent trusted digest and commit required.
Existing flat Aether installation and desktop entry are not replaced."""
import argparse,contextlib,json,os,pathlib,shlex,stat,subprocess,tempfile
import managed_bundle as b,managed_activation as a,preview_channel as p,update_aether as u
P=pathlib.Path
CONTROL=("bundle_admin.py","bundle_dispatch.py","managed_bundle.py","managed_activation.py","preview_channel.py","update_aether.py")
def owned_dir(path):
    path.mkdir(mode=0o700,parents=True,exist_ok=True)
    s=path.lstat()
    if not stat.S_ISDIR(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&0o022:raise ValueError("unsafe install path")
def owned_target(path):
    if path.exists() or path.is_symlink():
        s=path.lstat()
        if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&0o022:raise ValueError("unsafe launcher target")
def atomic_bytes(path,data,mode):
    owned_target(path);fd,tmp=tempfile.mkstemp(prefix=".photon-",dir=path.parent)
    try:
        with os.fdopen(fd,"wb") as f:f.write(data);f.flush();os.fchmod(f.fileno(),mode);os.fsync(f.fileno())
        os.replace(tmp,path);a.fsync_dir(path.parent)
    finally:P(tmp).unlink(missing_ok=True)
def health(slot):
    data=json.loads((slot/"manifest.json").read_text())
    version=".".join(map(str,p.tag_key(data["tag"])[:3]))
    if u.binary_version(slot/"aether")!=version:raise ValueError("binary version mismatch")
    a.smoke(slot/"aether")
def home_paths(home):
    if not home.is_absolute() or home.is_symlink():raise ValueError("unsafe home")
    for sub in (".local",".local/share",".local/bin",".local/share/applications"):owned_dir(home/sub)
    root=home/".local/share/aether-photon";owned_dir(root);a.safe_root(root)
    return root,home/".local/bin/aether-photon",home/".local/share/applications/io.github.reblebro.AetherPhotonReview.desktop"
def legacy_guard(home,stack):
    legacy=home/".local/share/aether"
    if legacy.exists() or legacy.is_symlink():
        a.safe_root(legacy);a.lock(legacy/".update.lock",stack)
        if (legacy/a.JOURNAL).exists() or (legacy/a.JOURNAL).is_symlink():raise ValueError("legacy update recovery required")
        a.require_idle(legacy/"aether")
    state=P(os.environ.get("XDG_STATE_HOME",str(home/".local/state")))/"seth-browser-v0.2"
    if state.exists() or state.is_symlink():a.safe_root(state);a.lock(state/"profile.lock",stack)
def require_newer_than_legacy(home,tag):
    # Only for the initial explicit migration, while legacy/profile locks
    # are held. Never infer a preview identity from a numeric version alone.
    legacy=home/".local/share/aether"
    if not legacy.exists():return
    binary=legacy/"aether"
    a.safe_root(legacy);p.owned(binary)
    current=p.installed_key(legacy,binary,u.binary_version(binary))
    if p.tag_key(tag)<=current:
        raise ValueError("bundle must be newer than the installed legacy release")
def install_control(root,slot):
    control=root/"control"
    if control.exists() or control.is_symlink():
        a.safe_root(control);receipt=p.read_json(root/"control-receipt.json")
        if set(x.name for x in control.iterdir())!=set(CONTROL):raise ValueError("unexpected bootstrap files")
        if set(receipt)!=set(CONTROL):raise ValueError("invalid bootstrap receipt")
        for name in CONTROL:
            if not a.hash_equals(control/name,receipt[name]):raise ValueError("bootstrap integrity mismatch")
        return receipt
    receipt={name:b.sha(slot/name) for name in CONTROL}
    with tempfile.TemporaryDirectory(prefix=".control-",dir=root) as d:
        tmp=P(d)/"control";tmp.mkdir(mode=0o700)
        for name in CONTROL:a.atomic_copy(slot/name,tmp/name,0o600)
        p.write_json(root/"control-receipt.json",receipt)
        os.rename(tmp,control);a.fsync_dir(root)
    return receipt
def launcher_text(receipt):
    args=" ".join(shlex.quote(digest+"  "+name) for name,digest in sorted(receipt.items()))
    lines=['#!/bin/sh','set -eu','root="$HOME/.local/share/aether-photon"']
    lines.extend('test -f "$root/control/'+name+'" && test ! -L "$root/control/'+name+'"' for name in sorted(receipt))
    lines.append('test "$(find "$root/control" -mindepth 1 -maxdepth 1 | wc -l)" = '+str(len(receipt)))
    lines.extend(["printf '%s\\n' "+args+' | (cd "$root/control" && sha256sum --status -c -)',
        'case "'+chr(36)+'{1:-}" in',
        '  --bundle-apply) shift; exec python3 -B -E -s "$root/control/bundle_admin.py" apply "$@";;',
        '  --bundle-recover) shift; exec python3 -B -E -s "$root/control/bundle_admin.py" recover "$@";;',
        'esac','exec python3 -B -E -s "$root/control/bundle_dispatch.py" --root "$root" -- "$@"'])
    return "\n".join(lines)+"\n"
def apply(home,package,digest,commit,opt_in,health_fn=health):
    a.safe_root(package);data=b.manifest(package/"manifest.json",digest)
    if data.get("schema")!=2 or data.get("commit")!=commit:raise ValueError("unexpected source commit")
    b.verify(package,digest)
    if not opt_in:raise ValueError("explicit review preview opt-in required")
    root,launcher,desktop=home_paths(home);owned_target(launcher);owned_target(desktop)
    name=str(launcher)
    if any(x in name for x in ('"',"\n","\r","\\","%","$",chr(96))):raise ValueError("unsupported desktop path")
    with contextlib.ExitStack() as stack:
        a.lock(root/"admin.lock",stack);legacy_guard(home,stack);a.require_idle(root/"aether")
        old=b.pointer(root)
        if old is None:require_newer_than_legacy(home,data["tag"])
        p.select(root,"preview")
        if old and old["digest"]==digest:
            slot=b.active(root);health_fn(slot);msg="Verified existing active bundle"
        else:
            msg=b.transact(root,package,digest,health_fn)
            if msg.startswith("Recovered"):raise ValueError(msg)
            slot=b.active(root)
        receipt=install_control(root,slot)
        atomic_bytes(launcher,launcher_text(receipt).encode(),0o700)
        desktop_text='[Desktop Entry]\nType=Application\nName=Aether Photon Review\nComment=Explicit opt-in review browser\nExec="'+name+'"\nIcon=web-browser\nTerminal=false\nCategories=Network;WebBrowser;\n'
        atomic_bytes(desktop,desktop_text.encode(),0o600)
        return msg
def recover(home):
    root,_,_=home_paths(home)
    with contextlib.ExitStack() as stack:
        a.lock(root/"admin.lock",stack);legacy_guard(home,stack);a.require_idle(root/"aether");a.lock(root/"bundle.lock",stack)
        return "Recovered previous slot" if b.recover(root) else "No interrupted activation"
def main():
    ap=argparse.ArgumentParser(description=__doc__);sub=ap.add_subparsers(dest="operation",required=True)
    x=sub.add_parser("apply");x.add_argument("--package",required=True);x.add_argument("--manifest-sha256",required=True);x.add_argument("--commit",required=True);x.add_argument("--preview-opt-in",action="store_true")
    sub.add_parser("recover");ns=ap.parse_args()
    if os.getuid()==0 or os.geteuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:ap.error("ordinary user and enabled sandbox required")
    try:print(apply(P.home(),P(ns.package).absolute(),ns.manifest_sha256,ns.commit,ns.preview_opt_in) if ns.operation=="apply" else recover(P.home()))
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as exc:ap.exit(1,"Photon review install stopped: "+str(exc)+"\n")
if __name__=="__main__":main()
