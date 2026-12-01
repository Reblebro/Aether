#!/usr/bin/env python3
"""Real X11 keyboard, native clipboard and related-view popup regression.
No public accounts, profiles, clipboard contents or credentials are used."""
import hashlib, http.server, json, os, pathlib, select, signal, struct, subprocess, tempfile, threading, time, zlib, urllib.parse, secrets
P=pathlib.Path
PAGE=b"""<!doctype html><meta charset=utf-8><title>Compatibility fixture</title>
<style>body{margin:0;font:18px sans-serif} #editor{position:absolute;left:25px;top:25px;width:850px;height:150px;border:2px solid #888}button{position:absolute;left:25px;top:200px;width:400px;height:70px}</style>
<div id=editor contenteditable=true>Paste here</div><button id=auth>Open login popup</button>
<div style='position:absolute;left:25px;top:300px;display:grid;gap:12px;width:400px'><textarea id=second placeholder='Second editor'></textarea><input id=password type=password aria-label='Fixture password'><textarea id=readonly readonly>Read only</textarea><input id=file type=file><div id=plain tabindex=0>Noneditable target</div></div>
<script>
const report=(kind,body={})=>fetch('/report',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({kind,...body})});
editor.addEventListener('focus',()=>report('editor-focus'));
editor.addEventListener('keydown',e=>{if(e.ctrlKey&&e.altKey)report('image-shortcut-key',{key:e.key});});
document.addEventListener('paste',async e=>{
 const dt=e.clipboardData, f=dt?.files?.[0], meta={types:[...(dt?.types||[])],items:[...(dt?.items||[])].map(i=>({kind:i.kind,type:i.type})),trusted:e.isTrusted,target:e.target.id};
 if(f){
  e.preventDefault();
  try {
   const bytes=new Uint8Array(await f.arrayBuffer()),v=new DataView(bytes.buffer);
   const out={...meta,mime:f.type,bytes:bytes.length,signature:[...bytes.slice(0,8)],width:bytes.length>=24?v.getUint32(16):null,height:bytes.length>=24?v.getUint32(20):null,pixels_ok:false};
   if(out.width===13&&out.height===11){
    const url=URL.createObjectURL(f);
    try {const img=new Image();img.src=url;await img.decode();const c=document.createElement('canvas');c.width=13;c.height=11;const ctx=c.getContext('2d');ctx.drawImage(img,0,0);const p=ctx.getImageData(0,0,13,11).data;out.pixels_ok=p.every((v,i)=>v===[23,119,192,255][i%4]);} finally{URL.revokeObjectURL(url);}
   }
   report('image',out);
   if(out.pixels_ok){const response=await fetch('/upload',{method:'POST',headers:{'Content-Type':f.type},body:f});report('upload-result',{ok:response.ok,...await response.json()});}
  } catch(err){report('image-error',{...meta,error:String(err)});}
 } else report('text',{...meta,value:dt?.getData('text/plain'),html:dt?.getData('text/html'),uri:dt?.getData('text/uri-list')});
});
localStorage.setItem('fixture-origin','relying');auth.onclick=()=>window.open('about:blank','fixture-auth','width=500,height=400').location.replace('PROVIDER_URL');
window.addEventListener('message',e=>{if(e.origin===location.origin&&e.data==='fixture-auth-ok'&&localStorage.getItem('fixture-origin')==='relying')report('opener');});
setTimeout(()=>window.open('/blocked','unsolicited'),2000);
const rect=e=>{let r=e.getBoundingClientRect();return [r.x,r.y,r.width,r.height]};
report('ready',{viewport:[innerWidth,innerHeight],editor:rect(editor),auth:rect(auth),...Object.fromEntries(['second','password','readonly','file','plain'].map(id=>[id,rect(document.getElementById(id))]))});
document.addEventListener('focusin',e=>report('focus-target',{target:e.target.id}));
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
        n=int(self.headers["Content-Length"])
        if self.path=="/upload":
            assert 0<n<=8*1024*1024 and self.headers["Content-Type"]=="image/png"
            data=self.rfile.read(n)
            assert data[:8]==b"\x89PNG\r\n\x1a\n" and struct.unpack(">II",data[16:24])==(13,11)
            receipt={"sha256":hashlib.sha256(data).hexdigest(),"bytes":len(data)}
            self.server.events.append({"kind":"upload-received",**receipt})
            body=json.dumps(receipt).encode();self.send_response(200);self.send_header("Content-Type","application/json");self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body);return
        assert 0<n<8192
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
def owner_line(owner, expected, seconds=8):
    """Wait for the exact native selection-owner milestone, not a guessed delay."""
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        readable,_,_=select.select([owner.stdout],[],[],max(0,end-time.monotonic()))
        if not readable:break
        line=owner.stdout.readline().strip()
        if line==expected.encode():return
        if not line or line.endswith(b"-error"):raise RuntimeError("clipboard owner failed")
    raise RuntimeError("clipboard owner did not reach "+expected)
def mixed_owner(root, owners, delay):
    image=root/"fixture.png";image.write_bytes(png())
    helper=os.environ["AETHER_W2_OWNER"]
    owner=subprocess.Popen([helper,str(image),str(delay)],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    owners.append(owner);owner_line(owner,"ready")
    targets=subprocess.check_output(["xclip","-selection","clipboard","-t","TARGETS","-o"],timeout=5,text=True).splitlines()
    assert "image/png" in targets and "UTF8_STRING" in targets,targets
    return owner,targets
def confirm_native_close(main):
    """Accept the real GTK close warning; never suppress the product dialog."""
    deadline=time.monotonic()+1.2
    dialog=None
    while time.monotonic()<deadline:
        candidate=x("getactivewindow")
        if candidate!=main:
            dialog=candidate;break
        time.sleep(.03)
    if dialog is None:raise RuntimeError("native close confirmation did not appear")
    x("key","--clearmodifiers","alt+o")
    time.sleep(.12)
    if x("getactivewindow")==dialog:
        # GTK3 OK/Cancel uses the rightmost affirmative button on this runner.
        geometry=dict(line.split("=",1) for line in x("getwindowgeometry","--shell",dialog).splitlines() if "=" in line)
        x("mousemove","--window",dialog,str(int(geometry["WIDTH"])-45),str(int(geometry["HEIGHT"])-25),"click","1")
    deadline=time.monotonic()+2
    while time.monotonic()<deadline:
        if x("getactivewindow")==main:return
        time.sleep(.03)
    raise RuntimeError("native close confirmation did not resolve")
def wait_release(log, offset, seconds=10):
    """Require the native callback to finish before asserting a negative result."""
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        with log.open("rb") as f:
            f.seek(offset);lines=f.read().decode(errors="replace").splitlines()
        if "AETHER_IMAGE_PASTE request-released" in lines:return lines
        time.sleep(.05)
    raise RuntimeError("image request did not reach cleanup")
def image_ok(item, trusted):
    return (item.get("kind")=="image" and item.get("mime")=="image/png"
            and item.get("bytes",0)>60 and item.get("width")==13 and item.get("height")==11
            and item.get("signature")==[137,80,78,71,13,10,26,10]
            and item.get("pixels_ok") is True and item.get("trusted") is trusted)
def main():
    result={"schema":2,"binary_sha256":hashlib.sha256(P("./aether").read_bytes()).hexdigest(),
            "fixture_sha256":hashlib.sha256(P(__file__).read_bytes()).hexdigest(),
            "run":os.getenv("GITHUB_RUN_ID"),"source":os.getenv("GITHUB_SHA"),"trials":[]}
    strict=os.getenv("AETHER_REQUIRE_NATIVE_IMAGE")=="1"
    strict_failures=[]
    if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:raise RuntimeError("ordinary user sandbox required")
    server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Server);server.events=[]
    threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        for private in (False,True):
            server.events.clear();server.token=secrets.token_hex(12)
            trial={"private":private,"status":"incomplete"};result["trials"].append(trial)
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
                        trial["image_targets"]=subprocess.check_output(["xclip","-selection","clipboard","-t","TARGETS","-o"],timeout=5,text=True).splitlines()
                        x("key","--clearmodifiers","ctrl+v")
                        time.sleep(2)
                        native=[v for v in server.events if v["kind"] in ("image","image-error","text")]
                        trial["native_events"]=native
                        trial["native_image_pass"]=len(native)==1 and image_ok(native[0],True)
                        print("OBSERVE native Ctrl+V",private,native,flush=True)
                        if strict and not trial["native_image_pass"]:strict_failures.append(private)
                        server.events[:]=[v for v in server.events if v["kind"] not in ("image","image-error","text","upload-result","upload-received")]
                        x("key","--clearmodifiers","ctrl+alt+v")
                        im=wait(server,"image")
                        time.sleep(.4)
                        trial["fallback_events"]=[v for v in server.events if v["kind"] in ("image","image-error","text")]
                        assert len(trial["fallback_events"])==1 and image_ok(im,False),trial["fallback_events"]
                        uploaded=wait(server,"upload-received");receipt=wait(server,"upload-result")
                        assert receipt["ok"] and receipt["sha256"]==uploaded["sha256"] and receipt["bytes"]==im["bytes"],(uploaded,receipt,im)
                        trial["local_upload"]=uploaded
                        print("PASS image-only fallback pixels, single event and local HTTP file upload",im,flush=True)
                        def clear_paste():
                            server.events[:]=[v for v in server.events if v["kind"] not in ("image","image-error","text","upload-result","upload-received","focus-target")]
                        def paste_events():
                            return [v for v in server.events if v["kind"] in ("image","image-error","text","upload-result","upload-received")]
                        for field in ("password","readonly","plain"):
                            clear_paste();click_element(field)
                            assert wait(server,"focus-target")["target"]==field
                            x("key","--clearmodifiers","ctrl+alt+v");time.sleep(.6)
                            assert not paste_events(),(field,paste_events())
                        clear_paste();click_element("second");assert wait(server,"focus-target")["target"]=="second"
                        x("key","--clearmodifiers","ctrl+alt+v");second=wait(server,"image");assert image_ok(second,False) and second["target"]=="second",second
                        wait(server,"upload-result");time.sleep(.4)
                        assert len([v for v in paste_events() if v["kind"]=="image"])==1,paste_events()
                        trial["focus_guards"]=["password","readonly","plain","second-editor"]
                        clear_paste();click_element("editor");assert wait(server,"focus-target")["target"]=="editor"
                        if os.getenv("AETHER_W2_OWNER"):
                            # Same native selection owner offers PNG and UTF8_STRING.
                            # Record actual native behavior; do not require an engine
                            # with the known image-paste regression to emit an image.
                            owner,targets=mixed_owner(root,owners,0)
                            trial["mixed_targets"]=targets
                            clear_paste()
                            x("key","--clearmodifiers","ctrl+v");time.sleep(2)
                            observed=paste_events()
                            trial["mixed_native"]=observed
                            assert not any(e["kind"]=="image-error" for e in observed),observed
                            assert all(e.get("trusted") is True for e in observed if e["kind"] in ("image","text")),observed
                            clear_paste()
                            x("key","--clearmodifiers","ctrl+alt+v")
                            mixed=wait(server,"image");wait(server,"upload-result")
                            time.sleep(.4)
                            assert image_ok(mixed,False) and mixed["types"]==["Files"],mixed
                            assert len([e for e in paste_events() if e["kind"] in ("image","text","image-error")])==1,paste_events()
                            trial["mixed_fallback"]=mixed
                            # A delayed native selection reply makes the focus race
                            # observable: the selection owner confirms image retrieval started.
                            clear_paste()
                            owner,_=mixed_owner(root,owners,1800)
                            offset=log.stat().st_size
                            x("key","--clearmodifiers","ctrl+alt+v")
                            owner_line(owner,"image-request")
                            click_element("second");assert wait(server,"focus-target")["target"]=="second"
                            owner_line(owner,"image-served")
                            focus_trace=wait_release(log,offset);time.sleep(.3)
                            assert not paste_events(),("focus race",paste_events())
                            assert not any("event-dispatched" in line for line in focus_trace),focus_trace
                            trial["focus_race"]={"result":"no delivery to either editor","trace":focus_trace}
                            clear_paste();click_element("editor");assert wait(server,"focus-target")["target"]=="editor"
                            owner,_=mixed_owner(root,owners,1800)
                            x("key","--clearmodifiers","ctrl+alt+v")
                            owner_line(owner,"image-request")
                            x("key","--clearmodifiers","ctrl+alt+v")
                            owner_line(owner,"image-served")
                            repeat=wait(server,"image");wait(server,"upload-result");time.sleep(.6)
                            assert image_ok(repeat,False),repeat
                            assert len([e for e in paste_events() if e["kind"] in ("image","text","image-error")])==1,paste_events()
                            trial["overlap"]="one event"
                            # A same-URI reload must invalidate the captured document.
                            clear_paste()
                            owner,_=mixed_owner(root,owners,1800)
                            offset=log.stat().st_size
                            x("key","--clearmodifiers","ctrl+alt+v")
                            owner_line(owner,"image-request")
                            server.events[:]=[e for e in server.events if e["kind"]!="ready"]
                            x("key","--clearmodifiers","ctrl+r")
                            owner_line(owner,"image-served")
                            wait(server,"ready",20)
                            reload_trace=wait_release(log,offset);time.sleep(.3)
                            assert not paste_events(),("reload race",paste_events())
                            assert not any("event-dispatched" in line for line in reload_trace),reload_trace
                            trial["reload_race"]={"result":"no delivery across reload","trace":reload_trace}
                            clear_paste();click_element("editor");assert wait(server,"focus-target")["target"]=="editor"
                            # Destroy the original renderer/tab during retrieval.
                            owner,_=mixed_owner(root,owners,1800)
                            offset=log.stat().st_size
                            x("key","--clearmodifiers","ctrl+alt+v")
                            owner_line(owner,"image-request")
                            render_count=log.read_text(errors="replace").count("AETHER_RENDER ")
                            x("key","--clearmodifiers","ctrl+w")
                            confirm_native_close(win)
                            owner_line(owner,"image-served")
                            close_trace=wait_release(log,offset);time.sleep(.3)
                            assert not paste_events(),("tab-close race",paste_events())
                            assert not any("event-dispatched" in line for line in close_trace),close_trace
                            assert proc.poll() is None,"browser closed unexpectedly"
                            trial["close_race"]={"result":"no delivery after confirmed close","trace":close_trace}
                            server.events[:]=[e for e in server.events if e["kind"]!="ready"]
                            x("key","--clearmodifiers","ctrl+l")
                            x("type","--clearmodifiers",f"http://127.0.0.1:{server.server_port}/")
                            x("key","Return")
                            ready=wait(server,"ready",20)
                            assert log.read_text(errors="replace").count("AETHER_RENDER ")>render_count,"reopen did not create a new renderer"
                            trial["close_race"]["new_renderer_confirmed"]=True
                            clear_paste();click_element("editor");assert wait(server,"focus-target")["target"]=="editor"
                        owners.append(clipboard(b"Aether clipboard regression","UTF8_STRING"))
                        x("key","--clearmodifiers","ctrl+v")
                        item=wait(server,"text");assert item["value"]=="Aether clipboard regression" and item["trusted"],item
                        trial["text"]=item
                        print("PASS ordinary trusted text paste",flush=True)
                        for mime,payload in (("text/html",b"<b>Aether HTML fixture</b>"),("text/uri-list",b"http://127.0.0.1/aether-fixture\r\n")):
                            server.events[:]=[v for v in server.events if v["kind"] not in ("image","image-error","text")]
                            owners.append(clipboard(payload,mime))
                            x("key","--clearmodifiers","ctrl+v")
                            time.sleep(1)
                            trial[mime]=[v for v in server.events if v["kind"] in ("image","image-error","text")]
                            print("OBSERVE MIME",mime,trial[mime],flush=True)
                        click_element("auth")
                        item=wait(server,"popup");assert item["opener"],item
                        wait(server,"opener")
                        provider=wait(server,"provider-entry");returned=wait(server,"provider-return");callback=wait(server,"callback")
                        assert not provider["relying_cookie_leaked"] and returned["state"] and returned["provider_cookie"] and callback["state"] and callback["relying_cookie"] and not callback["provider_cookie_leaked"],(provider,returned,callback)
                        print("PASS cross-site loopback redirect, state, first-party SameSite=Lax cookie and opener notification",private,flush=True)
                        time.sleep(2)
                        assert not any(i["kind"]=="unsolicited" for i in server.events)
                        print("PASS user-triggered related popup with opener handoff; unsolicited popup blocked",private,flush=True)
                        trial["redirect"]=[provider,returned,callback]
                        trial["status"]="passed" if not(strict and not trial["native_image_pass"]) else "native-failed"
                    except Exception as exc:
                        trial["status"]="failed";trial["error"]=str(exc)
                        print(log.read_text(errors="replace")[-5000:],flush=True);raise
                    finally:
                        trial["renderer"]=[line for line in log.read_text(errors="replace").splitlines() if line.startswith("AETHER_RENDER ")]
                        trial["paste_trace"]=[line for line in log.read_text(errors="replace").splitlines() if line.startswith("AETHER_IMAGE_PASTE ")]
                        for owner in owners:
                            if owner.poll() is None:owner.terminate()
                            try:owner.wait(3)
                            except subprocess.TimeoutExpired:owner.kill();owner.wait()
                            if owner.stdout:owner.stdout.close()
                        try:os.killpg(proc.pid,signal.SIGTERM)
                        except ProcessLookupError:pass
                        try:proc.wait(5)
                        except subprocess.TimeoutExpired:proc.kill();proc.wait()
    finally:
        server.shutdown();server.server_close()
        if os.getenv("AETHER_COMPAT_REPORT"):
            P(os.environ["AETHER_COMPAT_REPORT"]).write_text(json.dumps(result,indent=2)+"\n")
    if strict_failures:raise RuntimeError("Native image gate failed, private flags: "+str(strict_failures))
if __name__=="__main__":main()
