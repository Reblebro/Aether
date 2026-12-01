#!/usr/bin/env python3
"""Anonymous public login-page compatibility diagnostic. No login attempts."""
import gi,json,os,sys
gi.require_version("Gtk","3.0");gi.require_version("WebKit2","4.1")
from gi.repository import Gtk,GLib,WebKit2
if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:raise SystemExit("ordinary user sandbox required")
mode=sys.argv[1]
assert mode in ("stock","aether-policy")
context=WebKit2.WebContext.new_ephemeral()
context.set_sandbox_enabled(True)
assert context.get_sandbox_enabled()
manager=context.get_website_data_manager()
manager.set_tls_errors_policy(WebKit2.TLSErrorsPolicy.FAIL)
assert manager.is_ephemeral()
view=WebKit2.WebView.new_with_context(context)
settings=view.get_settings()
if mode=="aether-policy":
    manager.set_itp_enabled(True);manager.set_persistent_credential_storage_enabled(False)
    for k,v in {"disable-web-security":False,"allow-file-access-from-file-urls":False,"allow-universal-access-from-file-urls":False,"javascript-can-access-clipboard":False,"javascript-can-open-windows-automatically":False,"enable-fullscreen":False,"enable-developer-extras":False,"enable-dns-prefetching":False,"enable-webrtc":False,"enable-media-stream":False,"enable-write-console-messages-to-stdout":False}.items():
        settings.set_property(k,v)
    settings.set_enable_hyperlink_auditing(False);settings.set_media_playback_requires_user_gesture(True)
def deny(v,request):
    request.deny();return True
view.connect("permission-request",deny)
win=Gtk.Window();win.set_default_size(1100,720);win.add(view);win.show_all()
done=False;result={"mode":mode,"engine":[WebKit2.get_major_version(),WebKit2.get_minor_version(),WebKit2.get_micro_version()],"itp":manager.get_itp_enabled(),"ua":settings.get_user_agent(),"status":"unmeasured"}
script="""JSON.stringify((()=>{let rows=[...document.querySelectorAll('a,button,input[type=submit],[role=button]')];let count=(q)=>rows.filter(e=>q.test([e.innerText,e.value,e.getAttribute('aria-label'),e.getAttribute('href'),e.getAttribute('formaction')].filter(Boolean).join(' ')));let visible=e=>e.getClientRects().length>0&&getComputedStyle(e).visibility!=='hidden';let g=count(/google/i),a=count(/apple/i);return {origin:location.origin,path:location.pathname,google:g.length,google_visible:g.filter(visible).length,apple:a.length,apple_visible:a.filter(visible).length,password_field:!!document.querySelector('input[type=password]'),javascript:true,script_count:document.scripts.length,passkey_api:typeof PublicKeyCredential!=='undefined',load_error:document.body.innerText.includes('There was an error while loading')};})())"""
def finish(v,task):
    global done
    if done:return
    try:
        val=v.evaluate_javascript_finish(task)
        result.update(json.loads(val.to_string()),status="observed")
    except Exception:result["status"]="evaluation failed"
    done=True;Gtk.main_quit()
def inspect():
    if not done:view.evaluate_javascript(script,-1,None,None,None,finish)
    return GLib.SOURCE_REMOVE
def loaded(v,event):
    if event==WebKit2.LoadEvent.FINISHED:GLib.timeout_add_seconds(12,inspect)
def timeout():
    global done
    if not done:done=True;result["status"]="deadline";Gtk.main_quit()
    return GLib.SOURCE_REMOVE
view.connect("load-changed",loaded)
GLib.timeout_add_seconds(45,timeout)
view.load_uri("https://github.com/login")
Gtk.main()
print(json.dumps(result),flush=True)
raise SystemExit(0 if result["status"]=="observed" else 1)
