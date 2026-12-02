#!/usr/bin/env python3
"""Owner-version upgrade witness. Actual v0.3.13 asset and updater, exact
candidate binary; only HTTPS metadata/asset transport simulated. No publishing.
Two isolated profiles exercise legacy stable replacement and preview staging.
"""
import argparse
import hashlib
import http.server
import importlib
import io
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from unittest.mock import patch

OLD_SHA="bb02efee28d29a95283f0aae0bf9eeb9db71763749d0c103a3d2ceb3f492dff8"
OLD_COMMIT="c9dcf5d388f7ad7e16fcaa617272691b66db906b"
HELPERS=("update_aether.py","preview_channel.py","managed_activation.py")

def require(ok,msg):
    if not ok:raise RuntimeError(msg)

def digest(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()

def cmd(*args):
    return subprocess.check_output(list(map(str,args)),text=True,timeout=15).strip()

def wait(fn,label,seconds=35):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        value=fn()
        if value:return value
        time.sleep(.1)
    raise RuntimeError("deadline: "+label)

class Fixture(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        with self.server.lock:self.server.events.append(self.path)
        body=b"""<!doctype html><title>Velocity upgrade fixture</title><script>
if(location.pathname==='/selected'){
 if(localStorage.getItem('velocity')==='yes'&&document.cookie.includes('velocity=yes'))fetch('/persisted');
 localStorage.setItem('velocity','yes');document.cookie='velocity=yes; Path=/; Max-Age=3600; SameSite=Lax';fetch('/written');
}
</script>"""
        self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8")
        self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)

def browser(binary,args,server,expected):
    with server.lock:start=len(server.events)
    p=subprocess.Popen([str(binary),*args],start_new_session=True)
    try:
        def receipt():
            require(p.poll() is None,"browser exited early")
            with server.lock:return all(x in server.events[start:] for x in expected)
        wait(receipt,"fixture browser receipts")
        def window():
            x=subprocess.run(["xdotool","search","--onlyvisible","--pid",str(p.pid)],capture_output=True,text=True,timeout=5)
            for wid in reversed(x.stdout.split()):
                geo=subprocess.run(["xdotool","getwindowgeometry","--shell",wid],capture_output=True,text=True,timeout=5)
                data=dict(l.split("=",1) for l in geo.stdout.splitlines() if "=" in l)
                if int(data.get("WIDTH",0))>=800 and int(data.get("HEIGHT",0))>=400:return wid
        wid=wait(window,"native window geometry")
        subprocess.run(["xdotool","windowactivate","--sync",wid,"key","alt+F4"],check=True,timeout=10)
        require(p.wait(20)==0,"browser did not close cleanly")
        with server.lock:return list(server.events[start:])
    finally:
        if p.poll() is None:
            os.killpg(p.pid,signal.SIGTERM)
            try:p.wait(8)
            except subprocess.TimeoutExpired:os.killpg(p.pid,signal.SIGKILL);p.wait()

def legacy_modules(root):
    for name in ("update_aether","preview_channel","managed_activation"):sys.modules.pop(name,None)
    sys.path.insert(0,str(root))
    return importlib.import_module("update_aether")

def metadata(tag,payload,commit):
    return {"draft":False,"prerelease":False,"tag_name":tag,"target_commitish":commit,
            "assets":[{"name":"aether-linux-x86_64","state":"uploaded",
                       "browser_download_url":f"https://github.com/Reblebro/Aether/releases/download/{tag}/aether-linux-x86_64",
                       "digest":"sha256:"+hashlib.sha256(payload).hexdigest(),"size":len(payload)}]}

def stage(updater,root,meta,payload,channel):
    calls=[]
    def open_url(url,accept):
        calls.append(url)
        if url==updater.API:return io.BytesIO(json.dumps(meta).encode())
        if url=="https://api.github.com/repos/Reblebro/Aether/releases?per_page=100":
            return io.BytesIO(json.dumps([meta]).encode())
        if url==meta["assets"][0]["browser_download_url"]:return io.BytesIO(payload)
        raise AssertionError("unexpected updater URL "+url)
    with patch.object(updater,"open_url",side_effect=open_url):updater.run(root,force=True,channel=channel)
    return calls

def run(old,oldsrc,candidate,product,mode):
    result={"channel":mode,"status":"failed"}
    version=(product/"VERSION").read_text().strip()
    commit=cmd("git","-C",product,"rev-parse","HEAD")
    payload=candidate.read_bytes()
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Fixture);server.events=[];server.lock=threading.Lock()
    threading.Thread(target=server.serve_forever,daemon=True).start()
    previous_env=os.environ.copy();previous_path=sys.path[:]
    try:
        with tempfile.TemporaryDirectory(prefix="velocity-legacy13-") as temp:
            home=Path(temp);os.environ.update(HOME=temp,NO_AT_BRIDGE="1")
            for k in ("DATA","STATE","CACHE","CONFIG"):os.environ["XDG_"+k+"_HOME"]=str(home/"xdg"/k.lower())
            root=home/".local/share/aether";root.mkdir(mode=0o700,parents=True)
            binary=root/"aether";shutil.copyfile(old,binary);binary.chmod(0o700)
            originals={}
            for name in HELPERS:
                originals[name]=(oldsrc/name).read_bytes()
                (root/name).write_bytes(originals[name]);(root/name).chmod(0o600)
            launcher=home/".local/bin/aether";launcher.parent.mkdir(mode=0o700,parents=True)
            launcher.write_text((oldsrc/"install-linux.sh").read_text().split("<<'LAUNCH'\n",1)[1].split("\nLAUNCH\n",1)[0]+"\n");launcher.chmod(0o700)
            launcher_hash=digest(launcher)
            base=f"http://127.0.0.1:{server.server_port}"
            selected,other=base+"/selected",base+"/other"
            browser(binary,["--open",selected,"--open-tab",other],server,["/written","/other"])
            checkpoint=home/"xdg/state/seth-browser-v0.2/open-tabs-v2.txt"
            expect=["AETHER-SESSION-2 0",selected,other]
            require(checkpoint.read_text().splitlines()==expect,"old ordered tabs missing")
            updater=legacy_modules(root)
            # Reproduce the actual inconsistent Latest metadata shape without
            # changing any public release. Both channels must fail closed.
            wrong=metadata("v0.3.14-preview.1",payload,commit)
            calls=stage(updater,root,wrong,payload,mode)
            require(len(calls)==1 and digest(binary)==OLD_SHA and not (root/"aether.pending").exists(),"inconsistent preview/stable tag accepted")
            result["inconsistent_latest_refused"]=True
            # Validate bad candidate bytes without activating.
            good=metadata("v"+version,payload,commit)
            bad=bytearray(payload);bad[-1]^=1
            stage(updater,root,good,bytes(bad),mode)
            require(digest(binary)==OLD_SHA and not (root/"aether.pending").exists(),"corrupt candidate activated/staged")
            result["corrupt_download_refused"]=True
            calls=stage(updater,root,good,payload,mode)
            require(len(calls)==2,"historical updater did not fetch exact candidate")
            if mode=="stable":
                require(digest(binary)==digest(candidate),"historical stable did not replace binary")
                require(digest(root/"aether.previous")==OLD_SHA,"legacy rollback bytes missing")
            else:
                require(digest(binary)==OLD_SHA and digest(root/"aether.pending")==digest(candidate),"preview channel did not stage stable release")
                output=cmd(launcher,"--apply-staged")
                require("Activated v"+version in output,"old launcher activation failed")
                require(digest(binary)==digest(candidate),"staged binary identity")
                require(digest(root/"aether.activation-previous")==OLD_SHA,"activation rollback bytes missing")
            result["rollback_copy_verified"]=True
            require(digest(launcher)==launcher_hash,"original launcher changed")
            require(cmd(launcher,"--version")=="Aether "+version,"new binary not launcher-visible")
            events=browser(binary,["--resume-after-update"],server,["/persisted"])
            # Current release restores unselected tabs dormant by design.
            require("/other" not in events,"dormant tab unexpectedly loaded on update restart")
            result["dormant_tab_not_loaded"]=True
            require(checkpoint.read_text().splitlines()==expect,"ordered tabs changed")
            marker=wait(lambda:(root/"helpers-release.json").is_file(),"embedded helper migration")
            require(json.loads((root/"helpers-release.json").read_text())["version"]==version,"helper version")
            require(all((root/n).read_bytes()==(product/n).read_bytes() for n in HELPERS),"embedded helper bytes differ")
            require(digest(launcher)==launcher_hash,"launcher changed during migration")
            result.update(status="passed",candidate_sha256=digest(candidate),profile_cookie_localstorage=True,
                          ordered_addresses=True,launcher_preserved=True,embedded_helpers_verified=True,
                          update_transport="simulated HTTPS metadata and payload; actual updater and browser")
    except Exception as exc:
        result["error"]=str(exc)
        with server.lock:result["fixture_requests"]=list(server.events)
    finally:
        os.environ.clear();os.environ.update(previous_env);sys.path[:]=previous_path
        for name in ("update_aether","preview_channel","managed_activation"):sys.modules.pop(name,None)
        server.shutdown();server.server_close()
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("old","oldsrc","candidate","product","output"):p.add_argument("--"+k,type=Path,required=True)
    a=p.parse_args()
    old,oldsrc,candidate,product=map(lambda x:x.resolve(strict=True),(a.old,a.oldsrc,a.candidate,a.product))
    require(os.getuid()!=0 and "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" not in os.environ,"ordinary sandboxed user required")
    require(digest(old)==OLD_SHA and cmd(old,"--version")=="Aether 0.3.13","published historical identity")
    require(cmd("git","-C",oldsrc,"rev-parse","HEAD")==OLD_COMMIT,"historical helper commit")
    require(cmd(candidate,"--version")=="Aether "+(product/"VERSION").read_text().strip(),"candidate version")
    report={"schema":1,"old_sha256":OLD_SHA,"old_source":OLD_COMMIT,
            "candidate_sha256":digest(candidate),"candidate_source":cmd("git","-C",product,"rev-parse","HEAD"),
            "production_authorized":False,"trials":[]}
    for mode in ("stable","preview"):
        report["trials"].append(run(old,oldsrc,candidate,product,mode))
        print(json.dumps(report["trials"][-1]),flush=True)
        a.output.write_text(json.dumps(report,indent=2)+"\n")
    return int(any(x["status"]!="passed" for x in report["trials"]))

if __name__=="__main__":raise SystemExit(main())
