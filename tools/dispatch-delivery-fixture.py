#!/usr/bin/env python3
"""Build/test exact W1 native browser with W2 overlay, never publish fixture binary."""
import http.server, os, pathlib, shutil, subprocess, sys, tempfile, threading
P=pathlib.Path
here=P(__file__).resolve().parents[1]
w1=P(sys.argv[1]).resolve()
def replace(s,a,b):
    if s.count(a)!=1: raise RuntimeError("unexpected source anchor: "+a)
    return s.replace(a,b)
def run(*args,**kw): subprocess.run(args,check=True,**kw)
for name in ("dispatch_delivery.h","dispatch_delivery_gtk.h"):
    shutil.copyfile(here/name,w1/name)
panel=w1/"dispatch_panel.h"; s=panel.read_text()
a=s.index("static gboolean dispatch_selected_destination(")
b=s.index("static void dispatch_panel_response(",a)
s=s[:a]+'#include "dispatch_delivery_gtk.h"\nstatic void dispatch_review(GtkWindow *parent,const char *id){(void)dispatch_delivery_review(parent,&dispatch_store,id);}\n'+s[b:]
panel.write_text(s)
run("make","all",cwd=w1)
run("xvfb-run","-a","env","NO_AT_BRIDGE=1","G_DEBUG=fatal-warnings","./aether","--self-test-ui",cwd=w1)
run("xvfb-run","-a","env","NO_AT_BRIDGE=1","G_DEBUG=fatal-warnings","./aether","--private","--self-test-ui",cwd=w1)
# Test-only disposable copy, explicit loopback restriction.
shutil.copyfile(here/"tools/dispatch-native-delivery.h",w1/"dispatch-native-delivery.h")
browser=w1/"browser.c"; s=browser.read_text()
s=replace(s,'#include "dispatch_panel.h"','#include "dispatch_panel.h"\n#include "dispatch-native-delivery.h"')
s=replace(s,' if(!private_mode&&!test_mode)update_install(header);',' if(!private_mode&&!test_mode&&!g_getenv("AETHER_DISPATCH_FIXTURE_ORIGIN"))update_install(header);')
s=replace(s,' schedule_live_theme(AETHER_THEME_INITIAL);',' if(!g_getenv("AETHER_DISPATCH_FIXTURE_ORIGIN"))schedule_live_theme(AETHER_THEME_INITIAL);')
s=replace(s,' gtk_main();',' g_timeout_add(100,df_run,NULL);\n gtk_main();')
browser.write_text(s)
store=w1/"dispatch_store.c"; s=store.read_text()
a=s.index("gboolean dispatch_destination(");b=s.index("static gboolean stmt(",a)
s=s[:a]+'#include "dispatch_delivery.h"\ngboolean dispatch_destination(const char *url){return ad_uri(url);}\n'+s[b:]
store.write_text(s)
flags=subprocess.check_output(["pkg-config","--cflags","--libs","gtk+-3.0","sqlite3"],text=True).split()
run("cc","-DAETHER_DISPATCH_TEST","-O2","-std=c11","-Wall","-Wextra","-Werror","browser.c","core.c","dispatch_store.c","-o","aether-dispatch-fixture",*flags,"-ldl",cwd=w1)
page=b"""<!doctype html><meta charset=utf-8><title>AETHER-DRAFT-INTACT</title>
<textarea id=draft>Unsent owner draft</textarea><input type=file id=attachment>
<button id=send>Send</button><script>
const report=()=>fetch('/mutation',{method:'POST'});
document.addEventListener('input',report);document.addEventListener('paste',report);
document.querySelector('#send').addEventListener('click',report);
setInterval(()=>{if(document.querySelector('#draft').value!=='Unsent owner draft'){document.title='MUTATED';report()}},50);
</script>"""
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_GET(self):
        self.server.paths.append(self.path)
        self.send_response(200);self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(page)));self.end_headers();self.wfile.write(page)
    def do_POST(self):
        self.server.mutations+=1;self.send_response(204);self.end_headers()
server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.paths=[];server.mutations=0
threading.Thread(target=server.serve_forever,daemon=True).start()
try:
    with tempfile.TemporaryDirectory(prefix="aether-dispatch-native-") as tmp:
        root=P(tmp); env=dict(os.environ,HOME=tmp,NO_AT_BRIDGE="1",G_DEBUG="fatal-criticals",AETHER_DISPATCH_FIXTURE_ORIGIN=f"http://127.0.0.1:{server.server_port}",AETHER_DISPATCH_FIXTURE_STORE=str(root/"dispatch"))
        for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(root/k.lower())
        assert os.getuid()!=0 and "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" not in env
        run("xvfb-run","-a","-s","-screen 0 1440x900x24","./aether-dispatch-fixture",cwd=w1,env=env,timeout=100)
        assert all(f"/c/fixture-{i}" in server.paths for i in range(1,5)),server.paths
        assert server.mutations==0,server.mutations
        print("PASS four real loopback destinations loaded; zero webpage input/paste/send events")
finally:server.shutdown();server.server_close()
