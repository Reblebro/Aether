"""Actual source-built two-version transaction using isolated profiles."""
import hashlib,json,pathlib,shutil,sys,tempfile,subprocess,os
P=pathlib.Path;root=P(__file__).resolve().parents[1];sys.path.insert(0,str(root))
import managed_bundle as b,managed_activation as a,preview_channel as p,update_aether as u
def prepare(out,src,tag):
    out.mkdir(mode=0o700)
    modes=b.MODES if (src/'tools/calibrate.py').is_file() else b.FILES
    for name in modes:
        if name=="launcher":
            text=(src/"install-linux.sh").read_text().split("<<'LAUNCH'\n",1)[1].split("\nLAUNCH\n",1)[0]
            (out/name).write_text(text+"\n")
        else:shutil.copyfile((src/'tools'/name) if name in b.CALIBRATION else src/name,out/name)
        (out/name).chmod(0o600)
    raw=json.dumps({"schema":1,"tag":tag,"files":{n:{"size":(out/n).stat().st_size,"sha256":b.sha(out/n)} for n in modes}}).encode()
    (out/"manifest.json").write_bytes(raw);(out/"manifest.json").chmod(0o600)
    return out,hashlib.sha256(raw).hexdigest()
def health(slot):
    version=u.binary_version(slot/"aether")
    expected=json.loads((slot/"manifest.json").read_text())["tag"].split("-")[0][1:]
    assert version==expected
    a.smoke(slot/"aether")
with tempfile.TemporaryDirectory(prefix="aether-bundle-real-") as tmp:
    d=P(tmp);install=d/"install";install.mkdir(mode=0o700);p.select(install,"preview")
    old=prepare(d/"old",P(sys.argv[1]).resolve(),"v0.3.8-preview.1")
    new=prepare(d/"new",root,"v0.3.10-preview.1")
    print(b.transact(install,*old,health),flush=True)
    # Pre/post actual renderer health on both versions. Test rollback on a second isolated installation.
    print(b.transact(install,*new,health),flush=True)
    assert b.active(install).name==new[1] and (install/"slots"/old[1]).exists()
    dispatcher=[sys.executable,str(root/"bundle_dispatch.py"),"--root",str(install),"--"]
    assert subprocess.check_output(dispatcher+["--version"],text=True,timeout=10).strip()=="Aether 0.3.10"
    env=dict(os.environ,NO_AT_BRIDGE="1")
    for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(d/("dispatch-"+k.lower()))
    subprocess.run(dispatcher+["--private","--self-test-ui"],env=env,check=True,timeout=35)
    print("PASS fixed dispatcher verified active version and private launch",flush=True)
    other=d/"rollback";other.mkdir(mode=0o700);p.select(other,"preview")
    b.transact(other,*old,health)
    calls=[]
    def reject(slot):
        health(slot);calls.append(slot)
        if len(calls)==2:raise RuntimeError("controlled post health failure")
    try:b.transact(other,*new,reject)
    except RuntimeError as exc:assert str(exc)=="controlled post health failure"
    else:raise AssertionError("rollback did not occur")
    assert b.active(other).name==old[1]
    print("PASS actual multi-file bundle activation and rollback with real sandboxed WebKit",flush=True)
