#!/usr/bin/env python3
"""Published historical flat install -> explicit bundle -> next fixture bundle.
All browsing is local, all profiles temporary, no publication or owner install.
"""
import contextlib,hashlib,http.server,importlib.util,json,os,pathlib,shutil,signal,subprocess,sys,tempfile,threading,time
P=pathlib.Path;ROOT=P(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
import bundle_admin as admin,managed_bundle as b,managed_activation as a,preview_channel as p,update_aether as u
spec=importlib.util.spec_from_file_location("package_tool",ROOT/"tools/package-photon.py")
pkg=importlib.util.module_from_spec(spec);spec.loader.exec_module(pkg)
OLD_COMMIT="1f380a57d6b977b43ffa2a2f376dde7455f41830"
OLD_SHA="f0dbd546f9852669b3a0b3b5c70b66f39b2295af4955c49f4e514f1cb47cdad9"
def command(*args):
    return subprocess.check_output(list(map(str,args)),text=True,timeout=15).strip()
def wait(fn,seconds=40):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        result=fn()
        if result:return result
        time.sleep(.1)
    raise RuntimeError("fixture deadline")
def lock_available(root):
    try:
        with contextlib.ExitStack() as stack:a.lock(root/"bundle.lock",stack)
        return True
    except BlockingIOError:return False
def require_lock_release(root):
    start=time.monotonic()
    wait(lambda:lock_available(root),15)
    print("PASS bundle lock released after normal close, seconds=%.3f"%(time.monotonic()-start),flush=True)
def main():
    asset,oldsrc,nextsrc=map(lambda x:P(x).resolve(),sys.argv[1:4])
    assert os.getuid()!=0 and "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" not in os.environ
    assert asset.stat().st_size==126016 and b.sha(asset)==OLD_SHA
    assert command("git","-C",oldsrc,"rev-parse","HEAD")==OLD_COMMIT
    current_commit=command("git","-C",ROOT,"rev-parse","HEAD")
    next_commit=command("git","-C",nextsrc,"rev-parse","HEAD")
    current=(ROOT/"VERSION").read_text().strip()
    successor=(nextsrc/"VERSION").read_text().strip()
    assert p.tag_key("v"+successor)>p.tag_key("v"+current)
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self,*args):pass
        def do_GET(self):
            self.server.events.append(self.path)
            body=b"""<!doctype html><title>Vector migration fixture</title><script>
if(location.pathname==='/selected'){
if(localStorage.getItem('vector')==='yes'&&document.cookie.includes('vector=yes'))fetch('/persisted');
localStorage.setItem('vector','yes');document.cookie='vector=yes; Path=/; Max-Age=3600; SameSite=Lax';fetch('/written');}
</script>"""
            self.send_response(200);self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.events=[]
    threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="vector-migration-") as tmp:
            home=P(tmp);os.environ.update(HOME=tmp,NO_AT_BRIDGE="1")
            for k in ("DATA","STATE","CACHE","CONFIG"):os.environ["XDG_"+k+"_HOME"]=str(home/"xdg"/k.lower())
            legacy=home/".local/share/aether";legacy.mkdir(mode=0o700,parents=True)
            binary=legacy/"aether";shutil.copyfile(asset,binary);binary.chmod(0o700)
            for name in ("update_aether.py","preview_channel.py","managed_activation.py"):
                shutil.copyfile(oldsrc/name,legacy/name);(legacy/name).chmod(0o600)
            old_launcher=home/".local/bin/aether";old_launcher.parent.mkdir(mode=0o700,parents=True)
            old_launcher.write_text((oldsrc/"install-linux.sh").read_text().split("<<'LAUNCH'\n",1)[1].split("\nLAUNCH\n",1)[0]+"\n")
            old_launcher.chmod(0o700)
            assert command(old_launcher,"--version")=="Aether 0.3.14"
            assert "Installed: Aether 0.3.14" in command(old_launcher,"--update-status")
            old_hashes={n:b.sha(legacy/n) for n in ("aether","update_aether.py","preview_channel.py","managed_activation.py")}
            old_launcher_hash=b.sha(old_launcher)
            url=f"http://127.0.0.1:{server.server_port}/selected";other=f"http://127.0.0.1:{server.server_port}/other"
            checkpoint=home/"xdg/state/seth-browser-v0.2/open-tabs-v2.txt"
            def browse(exe,args,expected,extra_check=None):
                start=len(server.events)
                proc=subprocess.Popen([str(exe),*args],start_new_session=True)
                try:
                    wait(lambda:expected in server.events[start:])
                    if extra_check:extra_check()
                    wid=wait(lambda:subprocess.run(["xdotool","search","--onlyvisible","--pid",str(proc.pid)],capture_output=True,text=True).stdout.strip().splitlines()[-1:] or None)[0]
                    subprocess.run(["xdotool","windowactivate","--sync",wid,"key","alt+F4"],check=True,timeout=10)
                    assert proc.wait(20)==0
                finally:
                    if proc.poll() is None:
                        os.killpg(proc.pid,signal.SIGTERM);proc.wait(10)
            browse(binary,["--open",url,"--open-tab",other],"/written",lambda:wait(lambda:"/other" in server.events))
            wait(checkpoint.exists)
            assert checkpoint.read_text().splitlines()==["AETHER-SESSION-2 0",url,other],checkpoint.read_text()
            one=home/"candidate";d1=pkg.package(ROOT,ROOT/"aether",one,current_commit,"v"+current+"-preview.1")
            two=home/"successor";d2=pkg.package(nextsrc,nextsrc/"aether",two,next_commit,"v"+successor+"-preview.1")
            bad=home/"rollback-fixture";db=pkg.package(nextsrc,nextsrc/"aether",bad,next_commit,"v"+successor+"-preview.2")
            try:admin.apply(home,one,d1,current_commit,False)
            except ValueError:pass
            else:raise AssertionError("missing approval accepted")
            assert "Activated" in admin.apply(home,one,d1,current_commit,True)
            review=home/".local/bin/aether-photon";root=home/".local/share/aether-photon"
            assert command(review,"--version")=="Aether "+current
            active=b.active(root)
            for n in admin.CONTROL:
                assert b.sha(active/n)==b.sha(one/n)==b.sha(root/"control"/n)
            assert b.sha(active/"update_aether.py")!=old_hashes["update_aether.py"]
            def check_busy():
                assert not lock_available(root),"active browser must hold shared bundle lock"
            browse(review,["--resume-after-update"],"/persisted",check_busy)
            require_lock_release(root)
            assert checkpoint.read_text().splitlines()==["AETHER-SESSION-2 0",url,other]
            # Execute next approval through installed, verified new helper bootstrap.
            subprocess.run([str(review),"--bundle-apply","--package",str(two),"--manifest-sha256",d2,"--commit",next_commit,"--preview-opt-in"],check=True,timeout=200)
            assert command(review,"--version")=="Aether "+successor
            assert (root/"slots"/d1).is_dir() and b.active(root).name==d2
            browse(review,["--resume-after-update"],"/persisted",check_busy)
            require_lock_release(root)
            calls=[]
            def reject(slot):
                admin.health(slot);calls.append(slot)
                if len(calls)==2:raise RuntimeError("controlled post-health failure")
            try:admin.apply(home,bad,db,next_commit,True,reject)
            except RuntimeError as e:assert str(e)=="controlled post-health failure"
            else:raise AssertionError("rollback missing")
            assert b.active(root).name==d2 and not (root/b.JOURNAL).exists()
            assert command(review,"--version")=="Aether "+successor
            browse(review,["--resume-after-update"],"/persisted")
            assert old_hashes=={n:b.sha(legacy/n) for n in old_hashes}
            assert b.sha(old_launcher)==old_launcher_hash
            print(json.dumps({"historical_binary_sha256":OLD_SHA,"candidate":current_commit,"candidate_manifest_sha256":d1,"candidate_binary_sha256":b.sha(one/"aether"),"fixture_successor_commit":next_commit,"fixture_successor_manifest_sha256":d2,"fixture_successor_binary_sha256":b.sha(two/"aether"),"rollback_rejected_digest":db,"legacy_unchanged":True,"two_ordered_addresses":True,"cookie_localstorage_reopened":True,"production_authorized":False}),flush=True)
    finally:server.shutdown();server.server_close()
if __name__=="__main__":main()
