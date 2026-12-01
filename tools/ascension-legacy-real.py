#!/usr/bin/env python3
"""Real historical updater -> real binary -> embedded helper migration.
The only simulated boundary is HTTPS release metadata and asset delivery.
No live publication, owner profile, or external website account is used.
"""
import hashlib,http.server,importlib.util,io,json,os,pathlib,shutil,signal,subprocess,sys,tempfile,threading,time
from unittest.mock import patch
P=pathlib.Path;SOURCE=P(__file__).resolve().parents[1]
sys.path.insert(0,str(SOURCE))
import helper_migration as h
OLD_COMMIT="3924a29148351cb4844daf810005de390a0431fe"
OLD_SHA="66e920ee51a22c7b3f1cd9922e9acc3d3055fbbcd10bb5bb2a1c2269e3ce3ccb"
def command(*args):
    return subprocess.check_output(list(map(str,args)),text=True,timeout=15).strip()
def wait(fn,seconds=40):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        result=fn()
        if result:return result
        time.sleep(.1)
    raise RuntimeError("fixture deadline")
def module(path,name):
    spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
def release(body,version):
    tag="v"+version
    return {"draft":False,"prerelease":False,"tag_name":tag,"assets":[{"name":"aether-linux-x86_64","state":"uploaded","browser_download_url":"https://github.com/Reblebro/Aether/releases/download/"+tag+"/aether-linux-x86_64","size":len(body),"digest":"sha256:"+hashlib.sha256(body).hexdigest()}]}
def update(updater,root,body,version):
    meta=json.dumps(release(body,version)).encode()
    def open_url(url,accept):
        if url==updater.API:return io.BytesIO(meta)
        if url==release(body,version)["assets"][0]["browser_download_url"]:return io.BytesIO(body)
        raise AssertionError("unexpected fixture URL")
    with patch.object(updater,"open_url",side_effect=open_url):updater.run(root,force=True)
def main():
    asset,oldsrc,candidate,successor=map(lambda s:P(s).resolve(),sys.argv[1:5])
    version=(SOURCE/"VERSION").read_text().strip()
    next_version=".".join(map(str,(*map(int,version.split(".")[:2]),int(version.split(".")[2])+1)))
    assert command("git","-C",oldsrc,"rev-parse","HEAD")==OLD_COMMIT
    assert asset.stat().st_size==83480 and h.helper_hash(asset.read_bytes())==OLD_SHA
    assert command(asset,"--version")=="Aether 0.2.13"
    assert command(candidate,"--version")=="Aether "+version
    assert command(successor,"--version")=="Aether "+next_version
    assert os.getuid()!=0 and "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" not in os.environ
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self,*args):pass
        def do_GET(self):
            self.server.events.append(self.path)
            body=b"""<!doctype html><title>Ascension fixture</title><script>
if(location.pathname==='/selected'){
if(localStorage.getItem('ascension')==='yes'&&document.cookie.includes('ascension=yes'))fetch('/persisted');
localStorage.setItem('ascension','yes');document.cookie='ascension=yes; Path=/; Max-Age=3600; SameSite=Lax';fetch('/written');}
</script>"""
            self.send_response(200);self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.events=[]
    threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="ascension-legacy-") as tmp:
            home=P(tmp);os.environ.update(HOME=tmp,NO_AT_BRIDGE="1")
            for k in ("DATA","STATE","CACHE","CONFIG"):os.environ["XDG_"+k+"_HOME"]=str(home/"xdg"/k.lower())
            root=home/".local/share/aether";root.mkdir(mode=0o700,parents=True)
            binary=root/"aether";shutil.copyfile(asset,binary);binary.chmod(0o700)
            oldhelper=root/"update_aether.py";shutil.copyfile(oldsrc/"update_aether.py",oldhelper);oldhelper.chmod(0o600)
            original=oldhelper.read_bytes()
            launcher=home/".local/bin/aether";launcher.parent.mkdir(mode=0o700,parents=True)
            launcher.write_text((oldsrc/"install-linux.sh").read_text().split("<<'LAUNCH'\n",1)[1].split("\nLAUNCH\n",1)[0]+"\n");launcher.chmod(0o700)
            launchhash=h.helper_hash(launcher.read_bytes())
            url=f"http://127.0.0.1:{server.server_port}/selected"
            other=f"http://127.0.0.1:{server.server_port}/other"
            def start(args,log):
                return subprocess.Popen([str(binary),*args],stdout=log,stderr=log,start_new_session=True)
            def close(proc):
                if proc.poll() is None:
                    wid=wait(lambda:subprocess.run(["xdotool","search","--onlyvisible","--pid",str(proc.pid)],capture_output=True,text=True).stdout.strip().splitlines()[-1:] or None)[0]
                    subprocess.run(["xdotool","windowactivate","--sync",wid,"key","alt+F4"],check=True,timeout=10)
                    assert proc.wait(20)==0
            def kill(proc):
                if proc.poll() is None:
                    os.killpg(proc.pid,signal.SIGTERM);proc.wait(10)
            with (home/"old.log").open("wb") as log:
                proc=start(["--open",url],log)
                try:wait(lambda:"/written" in server.events);close(proc)
                finally:kill(proc)
            old_tabs=home/"xdg/state/seth-browser-v0.2/open-tabs.txt"
            assert old_tabs.read_text().splitlines()==[url],old_tabs.read_text()
            # Execute exact historical updater logic. No helper from the new
            # source checkout participates in the download or replacement.
            legacy=module(oldhelper,"historical_updater")
            update(legacy,root,candidate.read_bytes(),version)
            assert binary.read_bytes()==candidate.read_bytes()
            assert (root/"aether.previous").read_bytes()==asset.read_bytes()
            assert oldhelper.read_bytes()==original
            assert not (root/h.HELPER_MARKER).exists()
            assert command(launcher,"--version")=="Aether "+version
            print("PASS historical updater replaced only binary; legacy launcher unchanged",flush=True)
            # Private browsing must not install or migrate updater helpers.
            with (home/"private.log").open("wb") as log:
                proc=start(["--private","--open",url.replace("/selected","/private")],log)
                try:wait(lambda:"/private" in server.events);close(proc)
                finally:kill(proc)
            assert not (root/h.HELPER_MARKER).exists()
            assert oldhelper.read_bytes()==original
            print("PASS actual private launch left historical updater untouched",flush=True)
            with (home/"candidate.log").open("wb") as log:
                # Resume the historical tab; explicit --open would append a
                # second copy by design, rather than resume the saved address.
                proc=start(["--renderer-report","--resume-after-update","--open-tab",other],log)
                try:
                    wait(lambda:"/persisted" in server.events and "/other" in server.events)
                    wait(lambda:(root/h.HELPER_MARKER).exists())
                    wanted={n:(SOURCE/n).read_bytes() for n in h.HELPERS}
                    assert h.helper_read_marker(root)==h.helper_receipt(version,wanted)
                    assert all((root/n).read_bytes()==wanted[n] for n in h.HELPERS)
                    assert any(p.read_bytes()==original for p in (root/"helper-backups").glob("*/update_aether.py"))
                    assert h.helper_hash(launcher.read_bytes())==launchhash
                    print("PASS normal native launch migrated exact embedded helpers; old helper backup retained",flush=True)
                    # Load the installed modules, not the checkout versions.
                    sys.path.insert(0,str(root))
                    for n in ("preview_channel","managed_activation","update_aether"):sys.modules.pop(n,None)
                    import update_aether as installed
                    assert P(installed.__file__).parent==root
                    # Explicitly select stable (default for the historical user).
                    update(installed,root,successor.read_bytes(),next_version)
                    assert binary.read_bytes()==candidate.read_bytes()
                    assert (root/"aether.pending").read_bytes()==successor.read_bytes()
                    assert json.loads((root/"staged-release.json").read_text())["tag"]=="v"+next_version
                    def point(name):
                        prefix="AETHER_UPDATE_POINT "+name+" "
                        lines=[s for s in (home/"candidate.log").read_text(errors="replace").splitlines() if s.startswith(prefix)]
                        return lines[-1].split()[-2:] if lines else None
                    checkpoint=home/"xdg/state/seth-browser-v0.2/open-tabs-v2.txt"
                    expected=["AETHER-SESSION-2 0",url,other]
                    wait(lambda:checkpoint.exists() and checkpoint.read_text().splitlines()==expected)
                    coords=wait(lambda:point("restart"),20)
                    subprocess.run(["xdotool","mousemove",*coords,"click","1"],check=True,timeout=10)
                    coords=wait(lambda:point("confirm"),15)
                    subprocess.run(["xdotool","mousemove",*coords,"click","1"],check=True,timeout=10)
                    assert proc.wait(25)==0
                    wait(lambda:(root/"active-release.json").exists(),100)
                    wait(lambda:h.helper_read_marker(root)["version"]==next_version,45)
                    wait(lambda:server.events.count("/persisted")>=2,30)
                    assert binary.read_bytes()==successor.read_bytes()
                    assert (root/"aether.activation-previous").read_bytes()==candidate.read_bytes()
                    assert not (root/"activation-journal.json").exists()
                    assert not (root/"aether.pending").exists()
                    checkpoint=home/"xdg/state/seth-browser-v0.2/open-tabs-v2.txt"
                    assert checkpoint.read_text().splitlines()==expected,checkpoint.read_text()
                    print(json.dumps({"historical_binary":OLD_SHA,"candidate_sha256":h.helper_hash(candidate.read_bytes()),"successor_sha256":h.helper_hash(successor.read_bytes()),"legacy_binary_only_update":True,"embedded_helper_migration":True,"second_verified_approved_update":True,"profile_cookie_localstorage":True,"ordered_addresses":True,"original_launcher_preserved":True,"successor_helper_version":next_version,"production_authorized":False}),flush=True)
                except Exception:
                    print((home/"candidate.log").read_text(errors="replace")[-12000:],flush=True)
                    raise
                finally:
                    for row in P("/proc").iterdir():
                        if not row.name.isdigit():continue
                        try:
                            if os.readlink(row/"exe").removesuffix(" (deleted)")==str(binary):os.kill(int(row.name),signal.SIGTERM)
                        except (OSError,ValueError):pass
                    kill(proc)
    finally:server.shutdown();server.server_close()
if __name__=="__main__":main()
