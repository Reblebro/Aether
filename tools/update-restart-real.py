#!/usr/bin/env python3
"""Trusted native click, real old/new process, real activation and restored selected URL.
The successor binary here is a test-only future-version fixture, never a published asset."""
import http.server,os,pathlib,shutil,signal,subprocess,sys,tempfile,threading,time
P=pathlib.Path;SOURCE=P(__file__).resolve().parents[1]
sys.path.insert(0,str(SOURCE))
import preview_channel as p,managed_activation as a,update_aether as u
def wait(fn,seconds=45):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        result=fn()
        if result:return result
        time.sleep(.1)
    raise RuntimeError("deadline waiting for "+str(fn))
def x(*args):return subprocess.check_output(["xdotool",*args],text=True,timeout=8).strip()
def main():
    old,new=map(lambda s:P(s).resolve(),sys.argv[1:3])
    source_version=(SOURCE/"VERSION").read_text().strip()
    current=sys.argv[3] if len(sys.argv)>3 else source_version
    major,minor,patch=map(int,current.split("."))
    successor=source_version if len(sys.argv)>3 else f"{major}.{minor}.{patch+1}"
    assert p.tag_key("v"+successor)>p.tag_key("v"+current)
    assert u.binary_version(old)==current and u.binary_version(new)==successor
    assert os.getuid()!=0 and "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" not in os.environ
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self,*args):pass
        def do_GET(self):
            self.server.events.append(self.path);body=b"""<!doctype html><title>Restart fixture</title><p>Real selected tab</p><script>if(location.pathname==="/selected"){if(localStorage.getItem("saved")==="yes"&&document.cookie.includes("restart_fixture=yes"))fetch("/persisted");localStorage.setItem("saved","yes");document.cookie="restart_fixture=yes; Path=/; SameSite=Lax; Max-Age=3600";fetch("/written")}</script>"""
            self.send_response(200);self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(body)));self.end_headers()
            self.wfile.write(body)
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.events=[]
    threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="aether-restart-") as d:
            home=P(d);root=home/".local/share/aether";root.mkdir(mode=0o700,parents=True)
            binary=root/"aether";shutil.copyfile(old,binary);binary.chmod(0o700)
            for name in ("update_aether.py","preview_channel.py","managed_activation.py"):
                shutil.copyfile(SOURCE/name,root/name);(root/name).chmod(0o600)
            pending=root/a.PENDING;shutil.copyfile(new,pending);pending.chmod(0o600)
            p.select(root,"preview");spec={"schema":1,"launcher_schema":1,"tag":f"v{successor}-preview.1","url":f"https://github.com/{p.REPO}/releases/download/v{successor}-preview.1/{p.ASSET}","size":pending.stat().st_size,"sha256":p.digest_file(pending),"commit":None}
            env=dict(os.environ,HOME=d,NO_AT_BRIDGE="1")
            for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(home/"xdg"/k.lower())
            url=f"http://127.0.0.1:{server.server_port}/selected";other=f"http://127.0.0.1:{server.server_port}/other";third=f"http://127.0.0.1:{server.server_port}/third"
            log=home/"browser.log"
            def owner_processes():
                rows=[]
                for proc in P("/proc").iterdir():
                    if not proc.name.isdigit():continue
                    try:
                        if os.readlink(proc/"exe").removesuffix(" (deleted)")==str(binary):rows.append(int(proc.name))
                    except (OSError,ValueError):pass
                return rows
            with log.open("wb") as out:
                process=subprocess.Popen([str(binary),"--renderer-report","--open",url,"--open-tab",other,"--open-tab",third],env=env,stdout=out,stderr=out,start_new_session=True)
                def point(name):
                    prefix="AETHER_UPDATE_POINT "+name+" "
                    lines=[s for s in log.read_text(errors="replace").splitlines() if s.startswith(prefix)]
                    return lines[-1].split()[-2:] if lines else None
                try:
                    wait(lambda:"/written" in server.events and "/other" in server.events and "/third" in server.events,30)
                    wait(lambda:"AETHER_UPDATE Update" in log.read_text(errors="replace"),15)
                    p.write_json(root/a.RECEIPT,spec)
                    restart=wait(lambda:point("restart"),20)
                    print("PASS staged receipt detected while browser stayed open",flush=True)
                    # Trusted click of actual native header button.
                    x("mousemove",*restart,"click","1")
                    confirm=wait(lambda:point("confirm"),15)
                    time.sleep(.15)
                    x("mousemove",*confirm,"click","1")
                    assert process.wait(25)==0
                    wait(lambda:(root/a.ACTIVE).exists(),90)
                    wait(lambda:server.events.count("/selected")>=2,35)
                    assert p.read_json(root/a.ACTIVE)["sha256"]==spec["sha256"]
                    assert u.binary_version(binary)==successor and u.binary_version(root/a.BACKUP)==current
                    assert not (root/a.JOURNAL).exists() and not pending.exists()
                    cp=home/"xdg/state/seth-browser-v0.2/open-tabs-v2.txt"
                    assert cp.read_text().splitlines()==["AETHER-SESSION-2 0",url,other,third],cp.read_text()
                    wait(lambda:"/persisted" in server.events,20)
                    assert owner_processes(),"new browser did not stay open"
                    print("PASS real native Update click, confirmation, process exit, actual validated activation, selected page reload, three ordered addresses, persisted cookie/localStorage and backup",flush=True)
                except Exception:
                    print(log.read_text(errors="replace")[-12000:],flush=True)
                    for n in ("update-status.json",a.ACTIVE,a.JOURNAL):
                        if (root/n).exists():print(n,(root/n).read_text(),flush=True)
                    raise
                finally:
                    for pid in owner_processes():
                        try:os.kill(pid,signal.SIGTERM)
                        except ProcessLookupError:pass
                    try:process.wait(5)
                    except subprocess.TimeoutExpired:process.kill();process.wait()
    finally:server.shutdown();server.server_close()
if __name__=="__main__":main()
