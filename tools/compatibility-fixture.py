#!/usr/bin/env python3
"""Real X11 keyboard, native clipboard and related-view popup regression.
No public accounts, profiles, clipboard contents or credentials are used."""
import http.server, json, os, pathlib, signal, struct, subprocess, tempfile, threading, time, zlib, urllib.parse, secrets
P=pathlib.Path
PAGE=b"""<!doctype html><meta charset=utf-8><title>Compatibility fixture</title>
<style>body{margin:0;font:18px sans-serif} #editor{position:absolute;left:25px;top:25px;width:850px;height:150px;border:2px solid #888}button{position:absolute;left:25px;top:200px;width:400px;height:70px}</style>
<div id=editor contenteditable=true>Paste here</div><button id=auth>Open login popup</button>
<script>
const report=(kind,body={})=>fetch('/report',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({kind,...body})});
editor.addEventListener('focus',()=>report('editor-focus'));
editor.addEventListener('keydown',e=>{if(e.ctrlKey&&e.altKey)report('image-shortcut-key',{key:e.key});});
editor.addEventListener('paste',async e=>{
 const f=e.clipboardData?.files?.[0];
 if(f){e.preventDefault();const bytes=new Uint8Array(await f.arrayBuffer());const v=new DataView(bytes.buffer);report('image',{mime:f.type,bytes:bytes.length,signature:[...bytes.slice(0,8)],width:v.getUint32(16),height:v.getUint32(20),trusted:e.isTrusted});}
 else report('text',{value:e.clipboardData?.getData('text/plain'),trusted:e.isTrusted});
});
localStorage.setItem('fixture-origin','relying');auth.onclick=()=>window.open('about:blank','fixture-auth','width=500,height=400').location.replace('PROVIDER_URL');
window.addEventListener('message',e=>{if(e.origin===location.origin&&e.data==='fixture-auth-ok'&&localStorage.getItem('fixture-origin')==='relying')report('opener');});
setTimeout(()=>window.open('/blocked','unsolicited'),2000);
const rect=e=>{let r=e.getBoundingClientRect();return [r.x,r.y,r.width,r.height]};
report('ready',{viewport:[innerWidth,innerHeight],editor:rect(editor),auth:rect(auth)});
</script>"""
POPUP=b"""<!doctype html><title>Auth fixture popup</title><script>
fetch('/report',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({kind:'popup',opener:!!window.opener})});
if(window.opener)window.opener.postMessage('fixture-auth-ok',location.origin);
setTimeout(()=>window.close(),1200);
</script>"""
class Server(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        if self.path.startswith("/authorize"):
            assert self.headers["Host"].startswith("localhost:")
            self.server.events.append({"kind":"provider-entry","relying_cookie_leaked":"relying_fixture=" in self.headers.get("Cookie","")})
            body=b"""<!doctype html><title>Provider fixture</title><script>
localStorage.setItem('fixture-origin','provider');location.replace('/provider-return?state=STATE')
</script>""".replace(b"STATE",self.server.token.encode())
            self.send_response(200);self.send_header("Set-Cookie","provider_fixture=present; Path=/; SameSite=Lax");self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body);return
        elif self.path.startswith("/provider-return"):
            query=urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
            self.server.events.append({"kind":"provider-return","state":query.get("state")==[self.server.token],"provider_cookie":"provider_fixture=present" in self.headers.get("Cookie","")})
            self.send_response(302);self.send_header("Location",f"http://127.0.0.1:{self.server.server_port}/callback?state={self.server.token}");self.send_header("Content-Length","0");self.end_headers();return
        elif self.path.startswith("/callback"):
            query=urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
            self.server.events.append({"kind":"callback","state":query.get("state")==[self.server.token],"relying_cookie":"relying_fixture=present" in self.headers.get("Cookie",""),"provider_cookie_leaked":"provider_fixture=" in self.headers.get("Cookie","")})
            body=POPUP
        elif self.path=="/blocked":
            self.server.events.append({"kind":"unsolicited"});body=b"blocked"
        else:body=PAGE.replace(b"PROVIDER_URL",f"http://localhost:{self.server.server_port}/authorize?state={self.server.token}".encode())
        self.send_response(200)
        if self.path=="/":self.send_header("Set-Cookie","relying_fixture=present; Path=/; SameSite=Lax")
        self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(body)));self.end_headers()
        try:self.wfile.write(body)
        except BrokenPipeError:pass
    def do_POST(self):
        n=int(self.headers["Content-Length"]);assert 0<n<8192
        self.server.events.append(json.loads(self.rfile.read(n)))
        self.send_response(204);self.end_headers()
def png():
    def chunk(kind,data):return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)
    return b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",13,11,8,2,0,0,0))+chunk(b"IDAT",zlib.compress((b"\0"+b"\x17\x77\xc0"*13)*11))+chunk(b"IEND",b"")
def x(*args):return subprocess.check_output(["xdotool",*args],text=True,timeout=8).strip()
def wait(server,kind,seconds=12):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        for item in server.events:
            if item["kind"]==kind:return item
        time.sleep(.1)
    raise RuntimeError("missing "+kind+"; received "+str(server.events))
def clipboard(data,mime):
    proc=subprocess.Popen(["xclip","-selection","clipboard","-t",mime,"-quiet"],stdin=subprocess.PIPE,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    proc.stdin.write(data);proc.stdin.close();time.sleep(.25)
    assert subprocess.check_output(["xclip","-selection","clipboard","-t",mime,"-o"],timeout=5)==data
    return proc
def main():
    if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:raise RuntimeError("ordinary user sandbox required")
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Server);server.events=[]
    threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        for private in (False,True):
            server.events.clear();server.token=secrets.token_hex(12)
            with tempfile.TemporaryDirectory(prefix="aether-compat-") as d:
                root=P(d);env=dict(os.environ,NO_AT_BRIDGE="1")
                for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(root/k.lower())
                log=root/"browser.log";owners=[]
                with log.open("wb") as out:
                    proc=subprocess.Popen([str(P("./aether").resolve()),*(["--private"] if private else []),"--renderer-report","--open",f"http://127.0.0.1:{server.server_port}/"],env=env,stdout=out,stderr=out,start_new_session=True)
                    try:
                        ready=wait(server,"ready",30)
                        candidates=x("search","--onlyvisible","--pid",str(proc.pid)).splitlines()
                        def size(win):
                            g=dict(line.split("=",1) for line in x("getwindowgeometry","--shell",win).splitlines() if "=" in line)
                            return int(g["WIDTH"])*int(g["HEIGHT"])
                        win=max(candidates,key=size)
                        print("Visible windows",[(w,size(w),x("getwindowname",w)) for w in candidates],flush=True)
                        x("windowactivate","--sync",win);time.sleep(2.5)
                        g=dict(line.split("=",1) for line in x("getwindowgeometry","--shell",win).splitlines() if "=" in line)
                        w,h=int(g["WIDTH"]),int(g["HEIGHT"]);vw,vh=ready["viewport"]
                        print("Fixture geometry",w,h,ready,flush=True)
                        assert 0<vw<=w and 0<vh<=h
                        def click_element(name):
                            left,top,width,height=ready[name]
                            x("mousemove","--window",win,str(int((w-vw)/2+left+width/2)),str(int(h-vh+top+height/2-8)),"click","1")
                        assert not any(i["kind"]=="unsolicited" for i in server.events)
                        click_element("editor");wait(server,"editor-focus",5);time.sleep(.2)
                        owners.append(clipboard(png(),"image/png"))
                        x("key","--clearmodifiers","ctrl+v")
                        time.sleep(2)
                        native=[v for v in server.events if v["kind"]=="image"]
                        print("OBSERVE native Ctrl+V image delivery",{"private":private,"images":len(native),"trusted":native[0]["trusted"] if native else None},flush=True)
                        server.events[:]=[v for v in server.events if v["kind"] not in ("image","text")]
                        x("key","--clearmodifiers","ctrl+alt+v")
                        im=wait(server,"image")
                        assert im["mime"]=="image/png" and im["bytes"]>60 and im["width"]==13 and im["height"]==11 and im["signature"]==[137,80,78,71,13,10,26,10],im
                        print("PASS image-only fallback",im,flush=True)
                        owners.append(clipboard(b"Aether clipboard regression","UTF8_STRING"))
                        x("key","--clearmodifiers","ctrl+v")
                        item=wait(server,"text");assert item["value"]=="Aether clipboard regression" and item["trusted"],item
                        print("PASS ordinary trusted text paste",flush=True)
                        click_element("auth")
                        item=wait(server,"popup");assert item["opener"],item
                        wait(server,"opener")
                        provider=wait(server,"provider-entry");returned=wait(server,"provider-return");callback=wait(server,"callback")
                        assert not provider["relying_cookie_leaked"] and returned["state"] and returned["provider_cookie"] and callback["state"] and callback["relying_cookie"] and not callback["provider_cookie_leaked"],(provider,returned,callback)
                        print("PASS cross-site loopback redirect, state, first-party SameSite=Lax cookie and opener notification",private,flush=True)
                        time.sleep(2)
                        assert not any(i["kind"]=="unsolicited" for i in server.events)
                        print("PASS user-triggered related popup with opener handoff; unsolicited popup blocked",private,flush=True)
                    except Exception:
                        print(log.read_text(errors="replace")[-5000:],flush=True);raise
                    finally:
                        for owner in owners:
                            if owner.poll() is None:owner.terminate()
                        try:os.killpg(proc.pid,signal.SIGTERM)
                        except ProcessLookupError:pass
                        try:proc.wait(5)
                        except subprocess.TimeoutExpired:proc.kill();proc.wait()
    finally:server.shutdown();server.server_close()
if __name__=="__main__":main()
