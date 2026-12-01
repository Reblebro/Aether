#!/usr/bin/env python3
"""Exercise exact published binaries, migrated launcher and explicit apply/recover.
All profiles, home directories and files are temporary; no real browsing data.
"""
import hashlib,os,pathlib,shutil,subprocess,sys,tempfile
P=pathlib.Path
ROOT=P(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import preview_channel as p,managed_activation as a,update_aether as u
RELEASES={
"v0.2.13":(83480,"66e920ee51a22c7b3f1cd9922e9acc3d3055fbbcd10bb5bb2a1c2269e3ce3ccb"),
"v0.3.5-preview.1":(92792,"e9809677d1aa9e7701f61804284a6830466dc3dde29bdf87596857da4c36e552"),
"v0.3.6-preview.1":(92792,"00edc00a5ed40311604c2f2feff3df922e075655b732867ded57c377105726d8"),
"v0.3.7-preview.1":(97320,"91967ade055f4a555bd7ca4815e9c07a8e1d1444775abb08c38056761913a09c")}
TARGET="v0.3.7-preview.1"
def install(path,asset):
    shutil.copyfile(asset,path);path.chmod(0o700)
def ensure_asset(folder,tag):
    asset=folder/tag/"aether-linux-x86_64"
    size,digest=RELEASES[tag]
    assert asset.stat().st_size==size and p.digest_file(asset)==digest,tag
    asset.chmod(0o700)
    assert u.binary_version(asset)==tag.split("-")[0][1:]
    return asset
def fixture(folder,old_tag):
    old,new=ensure_asset(folder,old_tag),ensure_asset(folder,TARGET)
    with tempfile.TemporaryDirectory(prefix="aether-historical-") as tmp:
        home=P(tmp);root=home/".local/share/aether";root.mkdir(parents=True,mode=0o700)
        binary=root/"aether";install(binary,old)
        bin_dir=home/".local/bin";bin_dir.mkdir();launcher=bin_dir/"aether"
        source=(ROOT/"install-linux.sh").read_text()
        launcher.write_text(source.split("<<'LAUNCH'\n",1)[1].split("\nLAUNCH\n",1)[0]+"\n");launcher.chmod(0o700)
        for name in ("update_aether.py","preview_channel.py","managed_activation.py"):
            shutil.copyfile(ROOT/name,root/name);(root/name).chmod(0o600)
        env=dict(os.environ,HOME=str(home),NO_AT_BRIDGE="1")
        for key in ("DATA","STATE","CACHE","CONFIG"):
            loc=home/"xdg"/key.lower();loc.mkdir(parents=True,mode=0o700);env["XDG_"+key+"_HOME"]=str(loc)
        # Verify actual old binary launch before staging, using isolated test profiles.
        a.smoke(binary)
        sentinel=home/"xdg/data/profile-sentinel";sentinel.write_text("unchanged")
        p.write_json(root/"migration-receipt.json",{"tag":old_tag,"sha256":RELEASES[old_tag][1]})
        p.select(root,"preview")
        size,digest=RELEASES[TARGET]
        spec={"schema":1,"tag":TARGET,"url":f"https://github.com/{p.REPO}/releases/download/{TARGET}/{p.ASSET}","sha256":digest,"size":size,"commit":"8e6eabed4179595956965ae551abbc6cd7d77cdf","launcher_schema":1}
        shutil.copyfile(new,root/a.PENDING);(root/a.PENDING).chmod(0o600);p.write_json(root/a.RECEIPT,spec)
        # Inject a post-swap failure using the real binary; all other checks execute.
        def failure(path):
            if path==binary:raise RuntimeError("controlled post-activation failure")
            a.smoke(path)
        try:a.activate(root,u.binary_version,failure)
        except RuntimeError as exc:assert str(exc)=="controlled post-activation failure"
        else:raise AssertionError("failed health did not roll back")
        assert p.digest_file(binary)==RELEASES[old_tag][1]
        assert not (root/a.JOURNAL).exists() and sentinel.read_text()=="unchanged"
        # Actual production command route, lock and live health before/after.
        subprocess.run([str(launcher),"--apply-staged"],env=env,check=True,timeout=100)
        assert subprocess.check_output([str(launcher),"--version"],env=env,text=True,timeout=5).strip()=="Aether 0.3.7"
        assert p.digest_file(binary)==digest and p.digest_file(root/a.BACKUP)==RELEASES[old_tag][1]
        assert p.read_json(root/a.ACTIVE)["tag"]==TARGET
        status=subprocess.check_output([str(launcher),"--update-status"],env=env,text=True,timeout=8)
        assert "Selected channel: preview" in status and TARGET in status
        assert sentinel.read_text()=="unchanged"
        # Private and diagnostics still work without updater invocation.
        subprocess.run([str(launcher),"--private","--software-rendering","--self-test-ui"],env=env,check=True,timeout=35)
        print("PASS actual released",old_tag,"->",TARGET,"including failed candidate rollback, migrated launcher, profile sentinel",flush=True)
if __name__=="__main__":
    fixture(P(sys.argv[1]).resolve(),sys.argv[2])
