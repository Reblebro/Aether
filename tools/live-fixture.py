#!/usr/bin/env python3
"""Live WebKit test; no sandbox exceptions, real renderer, isolated XDG profile."""
import http.server, os, pathlib, subprocess, tempfile, threading, sys
if any(x!='--software-rendering' for x in sys.argv[1:]):raise SystemExit('unsupported mode')

class Fixture(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        phase=self.path.split('?')[0]
        if phase=="/download":
            body=b"aether download fixture"
            self.send_response(200)
            self.send_header("Content-Type","application/octet-stream")
            self.send_header("Content-Disposition","attachment; filename=fixture.txt")
        else:
            body=("""
            <!doctype html><title>fixture pending</title><input id="form"><script>
            const phase=location.pathname;
            const input=document.querySelector('#form');
            input.addEventListener('input',()=>input.dataset.ok='yes');
            input.value='Aether';input.dispatchEvent(new Event('input'));
            const cookie=document.cookie.includes('aether_ci=persisted');
            if(phase==='/write'){
              localStorage.setItem('aether_ci','persisted');
              if(cookie&&input.dataset.ok==='yes')document.title='AETHER-WRITE-OK';
            }else if(phase==='/read'&&cookie&&localStorage.getItem('aether_ci')==='persisted'){
              document.title='AETHER-READ-OK';
            }else if(phase==='/private'&&!cookie&&localStorage.getItem('aether_ci')===null){
              document.title='AETHER-PRIVATE-OK';
            }
            </script>
            """).encode()
            self.send_response(200)
            self.send_header("Content-Type","text/html; charset=utf-8")
            if phase=="/write":self.send_header("Set-Cookie","aether_ci=persisted; Path=/; Max-Age=86400; SameSite=Lax")
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        try:self.wfile.write(body)
        except (ConnectionError,BrokenPipeError):pass
    def log_message(self,*args):pass

with tempfile.TemporaryDirectory(prefix="aether-live-") as temp:
    p=pathlib.Path(temp)
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Fixture)
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    try:
        for phase in ("write","read","private"):
            env=os.environ.copy()
            env.update({f"XDG_{key}_HOME":str(p/key.lower()) for key in ("DATA","STATE","CACHE","CONFIG")})
            env.update(AETHER_FIXTURE_PHASE=phase,AETHER_FIXTURE_DOWNLOAD=str(p/"fixture.txt"),NO_AT_BRIDGE="1")
            cmd=["./aether-live-test","--open",f"http://127.0.0.1:{server.server_port}/{phase}"]
            cmd.extend(sys.argv[1:])
            if phase=="private":cmd.append("--private")
            expected={"write":"HTML/JS, input event, cookie/storage write and download", "read":"persistent cookie/storage after restart", "private":"no normal-profile cookie/storage"}[phase]
            print(f"BEGIN {phase}: {expected}", flush=True)
            try:
                subprocess.run(cmd,env=env,check=True,timeout=60)
            except subprocess.CalledProcessError as exc:
                raise SystemExit(f"FAIL {phase}: renderer exit={exc.returncode}; expected {expected}") from exc
            except subprocess.TimeoutExpired as exc:
                raise SystemExit(f"FAIL {phase}: 60s deadline; expected {expected}") from exc
            print(f"PASS {phase}: {expected}", flush=True)
        if not (p/"fixture.txt").is_file() or (p/"fixture.txt").read_bytes()!=b"aether download fixture":
            raise SystemExit("FAIL download: missing or incorrect exact fixture contents")
        print("PASS live Linux fixture")
    finally:server.shutdown();server.server_close()
