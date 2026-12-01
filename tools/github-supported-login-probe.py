#!/usr/bin/env python3
"""Public anonymous control availability in actual supported browsers; no account data."""
import json,os,pathlib,shutil,socket,subprocess,tempfile,time,urllib.request,sys
kind=sys.argv[1]
assert kind in ("Firefox","Chrome")
name="geckodriver" if kind=="Firefox" else "chromedriver"
driver=shutil.which(name)
if not driver:
    directory=os.environ.get("GECKOWEBDRIVER" if kind=="Firefox" else "CHROMEWEBDRIVER")
    driver=str(pathlib.Path(directory)/name) if directory else None
if not driver or not pathlib.Path(driver).is_file():raise SystemExit("preinstalled driver unavailable")
with socket.socket() as s:s.bind(("127.0.0.1",0));port=s.getsockname()[1]
base=f"http://127.0.0.1:{port}"
def api(path,body=None,method=None):
    req=urllib.request.Request(base+path,data=json.dumps(body).encode() if body is not None else None,headers={"Content-Type":"application/json"},method=method)
    with urllib.request.urlopen(req,timeout=45) as response:return json.load(response)["value"]
with tempfile.TemporaryDirectory(prefix="login-rival-") as root:
    proc=subprocess.Popen([driver,"--port",str(port)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    sid=None
    try:
        for n in range(50):
            try:api("/status");break
            except OSError:time.sleep(.2)
        options={"browserName":"firefox" if kind=="Firefox" else "chrome"}
        if kind=="Firefox":options["moz:firefoxOptions"]={"args":["-headless"]}
        else:options["goog:chromeOptions"]={"args":["--headless=new","--user-data-dir="+root,"--window-size=1100,720"]}
        sess=api("/session",{"capabilities":{"alwaysMatch":options}});sid=sess["sessionId"];path="/session/"+sid
        api(path+"/timeouts",{"pageLoad":35000,"script":10000})
        api(path+"/url",{"url":"https://github.com/login"})
        time.sleep(12)
        script="""let rows=[...document.querySelectorAll('a,button,input[type=submit],[role=button]')];let count=q=>rows.filter(e=>q.test([e.innerText,e.value,e.getAttribute('aria-label'),e.getAttribute('href'),e.getAttribute('formaction')].filter(Boolean).join(' ')));let visible=e=>e.getClientRects().length>0&&getComputedStyle(e).visibility!=='hidden';let g=count(/google/i),a=count(/apple/i);return {origin:location.origin,path:location.pathname,google:g.length,google_visible:g.filter(visible).length,apple:a.length,apple_visible:a.filter(visible).length,password_field:!!document.querySelector('input[type=password]'),passkey_api:typeof PublicKeyCredential!=='undefined',webdriver:navigator.webdriver};"""
        result=api(path+"/execute/sync",{"script":script,"args":[]});result.update(browser=kind,version=sess["capabilities"].get("browserVersion"))
        print(json.dumps(result),flush=True)
        assert result["origin"]=="https://github.com" and result["path"]=="/login"
    finally:
        if sid:
            try:api("/session/"+sid,method="DELETE")
            except OSError:pass
        proc.terminate()
        try:proc.wait(5)
        except subprocess.TimeoutExpired:proc.kill();proc.wait()
