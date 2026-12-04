"""Anonymous native Aether/Firefox comparison on fresh profiles; no credentials."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time

ROOT=Path(__file__).resolve().parents[1]
DEPS=Path('/tmp/aether-overdrive-deps')
SCRIPT="return {origin:location.origin,path:location.pathname,title:document.title,ready:document.readyState,userAgent:navigator.userAgent,secure:isSecureContext,publicKeyCredential:typeof PublicKeyCredential,passwordInputs:document.querySelectorAll('input[type=password]').length,googleControls:[...document.querySelectorAll('button,a,input[type=submit]')].filter(e=>/google/i.test(e.innerText||e.value||e.getAttribute('aria-label')||'')).map(e=>(e.innerText||e.value||e.getAttribute('aria-label')||'').slice(0,100)),fragments:[...document.querySelectorAll('include-fragment')].map(e=>e.src?new URL(e.src,location.href).pathname:''),sameOriginResources:performance.getEntriesByType('resource').filter(e=>new URL(e.name,location.href).origin===location.origin).map(e=>new URL(e.name,location.href).pathname),googleAncestors:[...document.querySelectorAll('button,a')].filter(e=>/google/i.test(e.innerText||'')).map(e=>{const a=[];for(let i=0;e&&i<5;i++,e=e.parentElement)a.push(e.tagName.toLowerCase());return a}),authAssets:performance.getEntriesByType('resource').filter(e=>/webauthn|82517/.test(e.name)).map(e=>e.name),bodyText:document.body.innerText.slice(0,900)};"

def environment(home):
    env=dict(os.environ,HOME=str(home),NO_AT_BRIDGE='1',GDK_BACKEND='x11')
    env['PATH']=str(DEPS/'root/usr/bin')+':'+env.get('PATH','')
    for key in ('DATA','CACHE','STATE','CONFIG'):env['XDG_'+key+'_HOME']=str(home/key.lower())
    return env

def native(binary,url,library):
    with tempfile.TemporaryDirectory(prefix='aether-auth-native-') as folder:
        home=Path(folder);env=environment(home)
        env.update(AETHER_AUTH_PROBE='1',LD_PRELOAD=str(library))
        # Preserve WebKit's own sandbox. Outer PID namespace is the existing
        # project's supported local test setup; it does not disable isolation.
        argv=['bwrap','--die-with-parent','--unshare-pid','--dev-bind','/','/','--proc','/proc','--',
              'xvfb-run','-a','-s','-screen 0 1200x900x24',str(binary),'--open',url]
        with (home/'probe.log').open('w+') as log:
            process=subprocess.Popen(argv,env=env,stdout=log,stderr=log,start_new_session=True)
            try:
                deadline=time.monotonic()+50
                while time.monotonic()<deadline:
                    log.flush();log.seek(0);lines=log.read().splitlines()
                    rows=[line[18:] for line in lines if line.startswith('AETHER_AUTH_PROBE ')]
                    source=[line[19:] for line in lines if line.startswith('AETHER_AUTH_SOURCE ')]
                    if rows and source:
                        import re
                        errors=[re.sub(r'https?://[^\s]+','[public script URL]',line)[:500] for line in lines if 'CONSOLE' in line and any(word in line for word in ('Error','error','module','Import','import'))]
                        return dict(engine='Aether',binary_sha256=hashlib.sha256(Path(binary).read_bytes()).hexdigest(),observation=json.loads(rows[-1]),server_source=json.loads(source[-1]),console_errors=errors)
                    if process.poll() is not None:break
                    time.sleep(.1)
                return dict(engine='Aether',error='no anonymous page observation',log='\n'.join(lines)[-1800:])
            finally:
                import signal
                if process.poll() is None:os.killpg(process.pid,signal.SIGTERM)
                try:process.wait(5)
                except subprocess.TimeoutExpired:os.killpg(process.pid,signal.SIGKILL);process.wait()

class Marionette:
    def __init__(self,connection):self.connection=connection;self.ident=0;self.receive()
    def receive(self):
        length=b''
        while True:
            c=self.connection.recv(1)
            if not c:raise RuntimeError('Marionette closed')
            if c==b':':break
            length+=c
        count=int(length);data=b''
        while len(data)<count:
            more=self.connection.recv(count-len(data))
            if not more:raise RuntimeError('Marionette closed')
            data+=more
        return json.loads(data)
    def command(self,name,parameters):
        self.ident+=1;data=json.dumps([0,self.ident,name,parameters]).encode()
        self.connection.sendall(str(len(data)).encode()+b':'+data)
        result=self.receive()
        if result[2] is not None:raise RuntimeError(str(result[2]))
        return result[3]

def firefox(url):
    with tempfile.TemporaryDirectory(prefix='aether-auth-firefox-') as folder:
        home=Path(folder);profile=home/'profile';profile.mkdir()
        with socket.socket() as probe:probe.bind(('127.0.0.1',0));port=probe.getsockname()[1]
        (profile/'user.js').write_text(f'user_pref("marionette.port",{port});\nuser_pref("browser.shell.checkDefaultBrowser",false);\n')
        with (home/'firefox.log').open('w') as log:
            process=subprocess.Popen(['/usr/bin/firefox','--headless','--no-remote','--profile',str(profile),'--marionette','about:blank'],env=environment(home),stdout=log,stderr=log,start_new_session=True)
            connection=None
            try:
                end=time.monotonic()+25
                while time.monotonic()<end:
                    try:connection=socket.create_connection(('127.0.0.1',port),timeout=2);break
                    except OSError:
                        if process.poll() is not None:raise RuntimeError('Firefox exited')
                        time.sleep(.1)
                if connection is None:raise RuntimeError('Firefox diagnostic connection unavailable')
                connection.settimeout(55);driver=Marionette(connection)
                driver.command('WebDriver:NewSession',{'capabilities':{}})
                driver.command('WebDriver:Navigate',{'url':url})
                time.sleep(2.5)
                value=driver.command('WebDriver:ExecuteScript',{'script':SCRIPT,'args':[]})
                source=driver.command('WebDriver:ExecuteAsyncScript',{'script':"const done=arguments[arguments.length-1];fetch(location.href,{credentials:'omit'}).then(r=>r.text()).then(t=>{const d=new DOMParser().parseFromString(t,'text/html');done({bytes:t.length,googleControls:[...d.querySelectorAll('button,a,input[type=submit]')].filter(e=>/google/i.test(e.textContent||e.value||e.getAttribute('aria-label')||'')).map(e=>(e.textContent||e.value||'').trim()),scripts:[...d.scripts].map(e=>e.src).filter(Boolean)});}).catch(e=>done({error:String(e)}));",'args':[]})
                return dict(engine='Firefox',observation=value.get('value',value),server_source=source.get('value',source))
            finally:
                if connection:connection.close()
                import signal
                if process.poll() is None:os.killpg(process.pid,signal.SIGTERM)
                try:process.wait(5)
                except subprocess.TimeoutExpired:os.killpg(process.pid,signal.SIGKILL);process.wait()

def build_probe(path):
    flags=subprocess.check_output(['pkg-config','--cflags','--libs','gtk+-3.0'],text=True).split()
    subprocess.run(['cc','-shared','-fPIC','-O2','-Wall','-Wextra','-Werror',str(ROOT/'tools/auth-probe-preload.c'),'-o',str(path),*flags,'-ldl'],check=True)
