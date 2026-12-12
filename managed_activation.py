"""Controlled Linux binary activation transaction, separate from unattended updater.

Only a verified staged receipt may be applied. Real native/live smoke uses fresh
profiles, never the owner's web content. The production launcher is not wired
to this prototype. All callers must hold the update/profile locks.
"""
import contextlib,fcntl,hashlib,http.server,os,pathlib,platform,re,shutil,signal,stat,subprocess,sys,tempfile,threading,time
import preview_channel as preview
P=pathlib.Path
JOURNAL="activation-journal.json"
ACTIVE="active-release.json"
PENDING="aether.pending"
RECEIPT="staged-release.json"
BACKUP="aether.activation-previous"

def safe_root(root):
    st=root.lstat()
    if not stat.S_ISDIR(st.st_mode) or st.st_uid!=os.getuid() or st.st_mode&0o077:raise ValueError("unsafe install directory")
def fsync_dir(root):
    fd=os.open(root,os.O_RDONLY|os.O_DIRECTORY)
    try:os.fsync(fd)
    finally:os.close(fd)
def atomic_copy(src,dst,mode):
    fd,name=tempfile.mkstemp(prefix=".activation-",dir=dst.parent)
    try:
        with os.fdopen(fd,"wb") as out,src.open("rb") as inp:
            shutil.copyfileobj(inp,out,65536);out.flush();os.fchmod(out.fileno(),mode);os.fsync(out.fileno())
        os.replace(name,dst);fsync_dir(dst.parent)
    finally:P(name).unlink(missing_ok=True)
def unlink_durable(path):
    path.unlink(missing_ok=True);fsync_dir(path.parent)
def hash_equals(path,expected):
    preview.owned(path)
    return preview.digest_file(path)==expected
def validate_spec(spec):
    key=preview.tag_key(spec["tag"])
    if spec.get("schema")!=1 or spec.get("launcher_schema")!=1 or not re.fullmatch("[a-f0-9]{64}",spec.get("sha256","")) or type(spec.get("size")) is not int or not 1<=spec["size"]<=preview.MAX_BINARY:
        raise ValueError("invalid staged receipt")
    expected=f"https://github.com/{preview.REPO}/releases/download/{spec['tag']}/{preview.ASSET}"
    if spec.get("url")!=expected:raise ValueError("staged source mismatch")
    return key
def check_candidate(path,spec):
    if preview.owned(path).st_size!=spec["size"] or not hash_equals(path,spec["sha256"]):raise ValueError("staged integrity mismatch")
    with path.open("rb") as stream:h=stream.read(20)
    if h[:6]!=b"\x7fELF\x02\x01" or h[18:20]!=b"\x3e\x00":raise ValueError("wrong ELF architecture")
def recover(root):
    """If interrupted before journal removal, restore old binary and old receipt.
    Do not erase the only backup or guess from a version string.
    """
    path=root/JOURNAL
    try:j=preview.read_json(path)
    except FileNotFoundError:return False
    if j.get("schema")!=1 or not re.fullmatch("[a-f0-9]{64}",j.get("previous_sha256","")):raise ValueError("invalid activation journal")
    previous=root/BACKUP
    if not hash_equals(previous,j["previous_sha256"]):raise ValueError("rollback copy missing or corrupt; stop")
    atomic_copy(previous,root/"aether",0o700)
    if j["previous_receipt"] is None:unlink_durable(root/ACTIVE)
    else:preview.write_json(root/ACTIVE,j["previous_receipt"])
    unlink_durable(path)
    return True
def activate(root,version_reader,health):
    safe_root(root)
    if recover(root):return "Recovered interrupted activation; retry explicitly"
    selected=preview.selected(root)
    binary=root/"aether";preview.owned(binary)
    spec=preview.read_json(root/RECEIPT);key=validate_spec(spec)
    if selected!="preview" and key[3]==0:raise ValueError("preview channel not selected")
    current=preview.installed_key(root,binary,version_reader(binary))
    if key<=current:raise ValueError("downgrade, replay or unknown same-version identity")
    pending=root/PENDING;check_candidate(pending,spec)
    version=".".join(map(str,key[:3]))
    # An untrusted file is never made executable until metadata, content and
    # local channel/monotonic identity all passed validation.
    with tempfile.TemporaryDirectory(prefix=".activation-test-",dir=root) as d:
        candidate=P(d)/"candidate";atomic_copy(pending,candidate,0o700)
        if version_reader(candidate)!=version:raise ValueError("candidate numeric version mismatch")
        health(candidate)
        check_candidate(pending,spec)
        if not hash_equals(candidate,spec["sha256"]):raise ValueError("candidate changed during health probe")
        try:prior_receipt=preview.read_json(root/ACTIVE)
        except FileNotFoundError:prior_receipt=None
        previous=root/BACKUP
        if previous.exists() or previous.is_symlink():preview.owned(previous)
        atomic_copy(binary,previous,0o700)
        previous_hash=preview.digest_file(previous)
        preview.write_json(root/JOURNAL,{"schema":1,"previous_sha256":previous_hash,"previous_receipt":prior_receipt,"next":spec})
        try:
            atomic_copy(candidate,binary,0o700)
            if not hash_equals(binary,spec["sha256"]) or version_reader(binary)!=version:raise ValueError("installed identity mismatch")
            health(binary)
            if not hash_equals(binary,spec["sha256"]):raise ValueError("installed identity changed during health probe")
            preview.write_json(root/ACTIVE,dict(spec,health="normal/private isolated live smoke passed"))
            unlink_durable(root/JOURNAL)
        except BaseException:
            recover(root)
            raise
    # Keep last known-good previous binary. Clean staged data only after commit.
    unlink_durable(root/PENDING);unlink_durable(root/RECEIPT)
    return "Activated "+spec["tag"]+"; previous binary retained"
def lock(path,stack):
    fd=os.open(path,os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW|os.O_CLOEXEC|os.O_NONBLOCK,0o600);stack.callback(os.close,fd)
    st=os.fstat(fd)
    if not stat.S_ISREG(st.st_mode) or st.st_uid!=os.getuid() or st.st_mode&0o077:raise ValueError("unsafe lock file")
    fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
def require_idle(binary):
    for p in P("/proc").iterdir():
        if not p.name.isdigit():continue
        try:
            if p.stat().st_uid!=os.getuid():continue
            exe=os.readlink(p/"exe").removesuffix(" (deleted)")
            if exe==str(binary) or P(exe).name in ("aether","aether-linux-x86_64"):raise RuntimeError("Close all Aether windows normally before applying update")
        except (FileNotFoundError,PermissionError,ProcessLookupError):pass
def isolated_smoke(binary, runner):
    # Run ALL four checks on a single disposable, authenticated X server.
    # Do not let Wayland or a caller's GDK preference select the owner display.
    env=dict(os.environ,GDK_BACKEND="x11",NO_AT_BRIDGE="1")
    for name in ("WAYLAND_DISPLAY","WAYLAND_SOCKET","GDK_DISPLAY"):
        env.pop(name,None)
    original=env.pop("DISPLAY","")
    module_dir=str(P(__file__).resolve().parent)
    code=("import sys,signal,pathlib,os;"
          "sys.path.insert(0,sys.argv[1]);"
          "import managed_activation as a;"
          "assert os.environ.get('DISPLAY') and os.environ['DISPLAY']!=sys.argv[3];"
          "signal.signal(signal.SIGTERM,lambda *_:sys.exit(143));"
          "a.smoke_on_display(pathlib.Path(sys.argv[2]))")
    command=[runner,"-a","-s","-screen 0 1280x800x24 -nolisten tcp",sys.executable,"-I","-B","-c",code,module_dir,str(P(binary).resolve()),original]
    process=subprocess.Popen(command,env=env,start_new_session=True)
    try:
        if process.wait(timeout=180)!=0:raise RuntimeError("isolated display health failed")
    finally:
        if process.poll() is None:
            try:os.killpg(process.pid,signal.SIGTERM)
            except ProcessLookupError:pass
            try:process.wait(8)
            except subprocess.TimeoutExpired:
                try:os.killpg(process.pid,signal.SIGKILL)
                except ProcessLookupError:pass
                process.wait()

def smoke(binary):
    if "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:raise RuntimeError("sandbox override refused")
    runner=shutil.which("xvfb-run")
    if runner and shutil.which("Xvfb") and shutil.which("xauth"):
        # No fallback to a visible desktop after a failed virtual-display check.
        return isolated_smoke(binary,runner)
    # Existing installs without the optional virtual-display packages remain
    # updatable. Never silently skip a renderer health check.
    print("Aether: virtual display unavailable; using desktop health checks",file=sys.stderr)
    return smoke_on_display(binary)

def smoke_on_display(binary):
    if not os.environ.get("DISPLAY") and not os.environ.get("WAYLAND_DISPLAY"):raise RuntimeError("graphical display required for health probe")
    if "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ:raise RuntimeError("sandbox override refused")
    with tempfile.TemporaryDirectory(prefix="aether-health-") as d:
        env=dict(os.environ,NO_AT_BRIDGE="1")
        for key in ("DATA","STATE","CACHE","CONFIG"):
            path=P(d)/key.lower();path.mkdir(mode=0o700);env["XDG_"+key+"_HOME"]=str(path)
        for flags in ([],["--private"]):
            subprocess.run([str(binary),*flags,"--self-test-ui"],env=env,check=True,timeout=35,stdout=subprocess.DEVNULL)
        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self,*args):pass
            def do_GET(self):
                if self.path=="/receipt/"+self.server.token:
                    self.server.seen.set();body=b"OK"
                else:
                    body=('<!doctype html><title>Aether health</title><p id="proof">Aether</p><script>if(document.querySelector("#proof").textContent==="Aether")fetch("/receipt/'+self.server.token+'")</script>').encode()
                self.send_response(200);self.send_header("Content-Type","text/html");self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
        server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.seen=threading.Event()
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:
            for flags in ([],["--private"]):
                server.token=os.urandom(16).hex();server.seen.clear()
                process=subprocess.Popen([str(binary),*flags,"--open",f"http://127.0.0.1:{server.server_port}/"],env=env,start_new_session=True,stdout=subprocess.DEVNULL)
                try:
                    deadline=time.monotonic()+20
                    while not server.seen.wait(.1):
                        if process.poll() is not None or time.monotonic()>deadline:raise RuntimeError("isolated real page health failed")
                    if process.poll() is not None:raise RuntimeError("renderer exited after page receipt")
                finally:
                    try:os.killpg(process.pid,signal.SIGTERM)
                    except ProcessLookupError:pass
                    try:process.wait(5)
                    except subprocess.TimeoutExpired:process.kill();process.wait()
        finally:server.shutdown();server.server_close()
def apply(root,recovery_only=False):
    if os.getuid()==0 or os.geteuid()==0 or platform.system()!="Linux" or platform.machine()!="x86_64":raise ValueError("regular Linux x86-64 user required")
    safe_root(root);require_idle(root/"aether")
    from update_aether import binary_version
    with contextlib.ExitStack() as stack:
        lock(root/".update.lock",stack)
        state=P(os.environ.get("XDG_STATE_HOME",str(P.home()/".local/state")))/"seth-browser-v0.2"
        if state.exists():safe_root(state);lock(state/"profile.lock",stack)
        require_idle(root/"aether")
        if recovery_only:return "Recovered interrupted activation" if recover(root) else "No interrupted activation"
        return activate(root,binary_version,smoke)
