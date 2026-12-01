#!/usr/bin/env python3
"""Actual old binary, distinct review installation, synthetic profile sentinels."""
import json,os,pathlib,shutil,subprocess,sys,tempfile
P=pathlib.Path;ROOT=P(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
import bundle_admin as admin,managed_bundle as b,managed_activation as a,update_aether as u
RELEASES={"v0.2.13":(83480,"66e920ee51a22c7b3f1cd9922e9acc3d3055fbbcd10bb5bb2a1c2269e3ce3ccb"),"v0.3.6-preview.1":(92792,"00edc00a5ed40311604c2f2feff3df922e075655b732867ded57c377105726d8"),"v0.3.7-preview.1":(97320,"91967ade055f4a555bd7ca4815e9c07a8e1d1444775abb08c38056761913a09c"),"v0.3.8-preview.1":(97392,"3f3b478efdec225cc8c72b229cedf4c997188f0f7ee861eec5a5e00b61fa5b5c")}
def digest_tree(root):return {str(x.relative_to(root)):b.sha(x) for x in root.rglob("*") if x.is_file() and not x.name.endswith(".lock")}
def main():
    tag,asset,package,digest,commit=sys.argv[1:6];asset=P(asset).resolve();package=P(package).resolve()
    size,sha=RELEASES[tag];assert asset.stat().st_size==size and b.sha(asset)==sha
    with tempfile.TemporaryDirectory(prefix="photon-history-") as tmp:
        home=P(tmp);os.environ["HOME"]=str(home);os.environ["NO_AT_BRIDGE"]="1"
        for k in ("DATA","STATE","CACHE","CONFIG"):os.environ["XDG_"+k+"_HOME"]=str(home/"xdg"/k.lower())
        legacy=home/".local/share/aether";legacy.mkdir(mode=0o700,parents=True)
        binary=legacy/"aether";shutil.copyfile(asset,binary);binary.chmod(0o700)
        assert u.binary_version(binary)==tag.split("-")[0][1:];a.smoke(binary)
        old_launcher=home/".local/bin/aether";old_launcher.parent.mkdir(mode=0o700,parents=True)
        old_launcher.write_text('#!/bin/sh\nexec "$HOME/.local/share/aether/aether" "$@"\n');old_launcher.chmod(0o700)
        profile=home/"xdg/data/seth-browser-v0.2/webkit";profile.mkdir(mode=0o700,parents=True)
        for name in ("cookies-fixture","session-fixture","bookmarks-fixture"):(profile/name).write_bytes(os.urandom(256))
        before=digest_tree(legacy);profile_before=digest_tree(profile);launcher_before=b.sha(old_launcher)
        try:admin.apply(home,package,digest,commit,False)
        except ValueError:pass
        else:raise AssertionError("implicit preview accepted")
        calls=[]
        def fail(slot):
            admin.health(slot);calls.append(slot)
            if len(calls)==2:raise RuntimeError("injected post activation failure")
        try:admin.apply(home,package,digest,commit,True,fail)
        except RuntimeError as exc:assert str(exc)=="injected post activation failure"
        else:raise AssertionError("post health failure not propagated")
        root=home/".local/share/aether-photon"
        assert b.pointer(root) is None and not (home/".local/bin/aether-photon").exists()
        shutil.rmtree(root)
        assert "Activated" in admin.apply(home,package,digest,commit,True)
        launcher=home/".local/bin/aether-photon"
        assert subprocess.check_output([str(launcher),"--version"],text=True,timeout=10).strip()=="Aether 0.3.10"
        assert subprocess.check_output([str(old_launcher),"--version"],text=True,timeout=10).strip()=="Aether "+tag.split("-")[0][1:]
        subprocess.run([str(launcher),"--private","--self-test-ui"],check=True,timeout=35)
        assert subprocess.check_output([str(launcher),"--version"],text=True,timeout=10).strip()=="Aether 0.3.10"
        # The package may be removed after install: the verified slot and fixed bootstrap own execution.
        assert json.loads(subprocess.check_output([str(launcher),"--bundle-status"],text=True,timeout=10))["digest"]==digest
        assert digest_tree(legacy)==before and digest_tree(profile)==profile_before and b.sha(old_launcher)==launcher_before
        assert b.sha(b.active(root)/"aether")==json.loads((package/"manifest.json").read_text())["files"]["aether"]["sha256"]
        print("PASS historical",tag,"old binary, explicit opt-in, post-health rollback, real launcher, legacy and synthetic profile bytes unchanged",flush=True)
if __name__=="__main__":main()
