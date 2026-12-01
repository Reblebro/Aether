#!/usr/bin/env python3
"""Exact installed binary: private-window refusal, corrupt staged file, and changed approval.
No future executable is created or run. Staged bytes are the exact current binary."""
import http.server,os,pathlib,shutil,signal,subprocess,sys,tempfile,threading,time,hashlib
P=pathlib.Path;SOURCE=P(__file__).resolve().parents[1];sys.path.insert(0,str(SOURCE))
import preview_channel as p,managed_activation as a,update_aether as u
def wait(fn,seconds=30):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        value=fn()
        if value:return value
        time.sleep(.1)
    raise RuntimeError("deadline: "+str(fn))
def x(*args):return subprocess.check_output(["xdotool",*args],text=True,timeout=8).strip()
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        self.server.events.append(self.path);body=b"<!doctype html><title>Update edge fixture</title><p>Local only</p>"
        self.send_response(200);self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(body)));self.end_headers()
        self.wfile.write(body)
def main():
    exact=P(sys.argv[1]).resolve();assert u.binary_version(exact)=="0.3.15"
    digest=p.digest_file(exact);assert os.getuid()!=0
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.events=[]
    threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
      with tempfile.TemporaryDirectory(prefix="aether-restart-edges-") as d:
        home=P(d);root=home/".local/share/aether";root.mkdir(mode=0o700,parents=True)
        binary=root/"aether";shutil.copyfile(exact,binary);binary.chmod(0o700)
        for name in ("update_aether.py","preview_channel.py","managed_activation.py"):
            shutil.copyfile(SOURCE/name,root/name);(root/name).chmod(0o600)
        p.select(root,"preview")
        pending=root/a.PENDING;shutil.copyfile(exact,pending);pending.chmod(0o600)
        def spec(tag):
            return {"schema":1,"launcher_schema":1,"tag":tag,"url":f"https://github.com/{p.REPO}/releases/download/{tag}/{p.ASSET}","size":pending.stat().st_size,"sha256":digest,"commit":None}
        p.write_json(root/a.RECEIPT,spec("v0.3.16-preview.1"))
        env=dict(os.environ,HOME=d,NO_AT_BRIDGE="1")
        for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(home/"xdg"/k.lower())
        base=f"http://127.0.0.1:{server.server_port}/"
        log=home/"browser.log";private_log=home/"private.log";private=None
        def lines():return log.read_text(errors="replace").splitlines()
        def count(prefix):return sum(s.startswith(prefix) for s in lines())
        def point(name,after=0):
            rows=[s for s in lines() if s.startswith("AETHER_UPDATE_POINT "+name+" ")]
            return rows[-1].split()[-2:] if len(rows)>after else None
        def owners():
            found=[]
            for proc in P("/proc").iterdir():
                if not proc.name.isdigit():continue
                try:
                    if os.readlink(proc/"exe").removesuffix(" (deleted)")==str(binary):found.append(int(proc.name))
                except (OSError,ValueError):pass
            return found
        with log.open("wb") as out,private_log.open("wb") as pout:
          proc=subprocess.Popen([str(binary),"--renderer-report","--open",base+"ordinary"],env=env,stdout=out,stderr=out,start_new_session=True)
          try:
            wait(lambda:"/ordinary" in server.events)
            wait(lambda:point("restart"))
            # Another private process must block activation, and expose no update UI.
            private=subprocess.Popen([str(binary),"--private","--renderer-report","--open",base+"private"],env=env,stdout=pout,stderr=pout,start_new_session=True)
            wait(lambda:"/private" in server.events)
            win=x("search","--onlyvisible","--pid",str(proc.pid)).splitlines()[-1]
            x("windowactivate","--sync",win)
            time.sleep(.3)
            before=count("AETHER_UPDATE Restart to update")
            x("mousemove",*point("restart"),"click","1")
            wait(lambda:count("AETHER_UPDATE Restart to update")>before)
            assert count("AETHER_UPDATE_POINT confirm")==0 and proc.poll() is None
            assert "AETHER_UPDATE " not in private_log.read_text(errors="replace")
            print("PASS private window blocks restart and has no updater",flush=True)
            os.killpg(private.pid,signal.SIGTERM);private.wait(10);private=None
            # A staged file changed after discovery must not be accepted.
            before=count("AETHER_UPDATE Update")
            with pending.open("r+b") as stream:stream.seek(0);stream.write(b"bad!");stream.flush();os.fsync(stream.fileno())
            wait(lambda:count("AETHER_UPDATE Update")>before)
            assert proc.poll() is None and p.digest_file(binary)==digest
            print("PASS corrupt staged bytes detected; current runtime unchanged",flush=True)
            # Restore bytes and enter confirmation, then replace only the approved identity.
            before=count("AETHER_UPDATE_POINT restart")
            replacement=root/".test-payload";shutil.copyfile(exact,replacement);replacement.chmod(0o600);os.replace(replacement,pending)
            p.write_json(root/a.RECEIPT,spec("v0.3.16-preview.1"))
            restart=wait(lambda:point("restart",before))
            x("mousemove",*restart,"click","1")
            confirm=wait(lambda:point("confirm"))
            p.write_json(root/a.RECEIPT,spec("v0.3.17-preview.1"))
            x("mousemove",*confirm,"click","1")
            assert proc.wait(25)==0
            wait(lambda:server.events.count("/ordinary")>=2,30)
            assert p.digest_file(binary)==digest and u.binary_version(binary)=="0.3.15"
            assert not (root/a.ACTIVE).exists() and not (root/a.JOURNAL).exists()
            status=p.read_json(root/"update-status.json")
            assert "Update failed" in status["status"],status
            assert owners()
            print("PASS approval digest/tag mutation rejected; prior binary and selected page reopened",flush=True)
          except Exception:
            print(log.read_text(errors="replace")[-12000:],flush=True);raise
          finally:
            if private is not None:
                try:os.killpg(private.pid,signal.SIGTERM)
                except ProcessLookupError:pass
                private.wait(10)
            for pid in owners():
                try:os.kill(pid,signal.SIGTERM)
                except ProcessLookupError:pass
            try:proc.wait(5)
            except subprocess.TimeoutExpired:proc.kill();proc.wait()
    finally:server.shutdown();server.server_close()
if __name__=="__main__":main()
