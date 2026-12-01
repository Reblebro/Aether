"""Experimental explicit multi-file activation. No remote fetch or production launcher integration.
Expected manifest SHA256 must come from an independently trusted release/commit.
Never accept a digest merely supplied by the downloaded bundle itself.
"""
import ast,contextlib,hashlib,json,os,pathlib,re,shutil,stat,tempfile
import managed_activation as activation
import preview_channel as preview
P=pathlib.Path
FILES={"aether":0o700,"update_aether.py":0o600,"preview_channel.py":0o600,"managed_activation.py":0o600,"launcher":0o700}
CALIBRATION={"calibrate.py":0o600,"competitive.py":0o600,"conversation-fixture.html":0o600}
MODES={**FILES,**CALIBRATION}
PHOTON={**MODES,"photon_diagnostics.py":0o600,"bundle_admin.py":0o600,"bundle_dispatch.py":0o600,"managed_bundle.py":0o600}
MAX=32*1024*1024
POINTER="bundle-active.json";JOURNAL="bundle-journal.json";BAD="bundle-rejected.json"
HEX=re.compile(r"[0-9a-f]{64}\Z")
def sha(path):return preview.digest_file(path)
def plain(path,limit=MAX):
    s=path.lstat()
    if not stat.S_ISREG(s.st_mode) or s.st_size<1 or s.st_size>limit or s.st_uid!=os.getuid() or s.st_mode&0o022:raise ValueError("unsafe bundle file")
    return s
def manifest(path,expected):
    if not isinstance(expected,str) or not HEX.fullmatch(expected):raise ValueError("trusted manifest digest required")
    plain(path,16384);raw=path.read_bytes()
    if hashlib.sha256(raw).hexdigest()!=expected:raise ValueError("manifest digest mismatch")
    data=json.loads(raw)
    if data.get("schema")==1:
        if set(data)!={"schema","tag","files"} or set(data["files"]) not in (set(FILES),set(MODES)):raise ValueError("invalid legacy manifest")
    elif data.get("schema")==2:
        if set(data)!={"schema","tag","commit","files"} or set(data["files"])!=set(PHOTON) or not re.fullmatch(r"[0-9a-f]{40}",data["commit"]):raise ValueError("invalid Photon manifest")
    else:raise ValueError("invalid bundle manifest")
    preview.tag_key(data["tag"])
    for v in data["files"].values():
        if set(v)!={"size","sha256"} or type(v["size"]) is not int or not 0<v["size"]<=MAX or not HEX.fullmatch(v["sha256"]):raise ValueError("invalid file receipt")
    return data
def verify(slot,expected):
    activation.safe_root(slot)
    data=manifest(slot/"manifest.json",expected)
    if set(p.name for p in slot.iterdir())!=set(data["files"])|{"manifest.json"}:raise ValueError("unexpected bundle contents")
    for name,entry in data["files"].items():
        mode=PHOTON[name];path=slot/name
        st=plain(path)
        if stat.S_IMODE(st.st_mode)!=mode or st.st_size!=entry["size"] or sha(path)!=entry["sha256"]:raise ValueError("bundle payload integrity")
        if name.endswith(".py"):ast.parse(path.read_text(),filename=name)
    with (slot/"aether").open("rb") as stream:h=stream.read(20)
    if h[:6]!=b"\x7fELF\x02\x01" or h[18:20]!=b"\x3e\x00":raise ValueError("wrong binary architecture")
    return data
def stage(root,source,expected):
    activation.safe_root(root)
    data=manifest(source/"manifest.json",expected)
    slots=root/"slots";slots.mkdir(mode=0o700,exist_ok=True);activation.safe_root(slots)
    slot=slots/expected
    if slot.exists() or slot.is_symlink():verify(slot,expected);return slot
    with tempfile.TemporaryDirectory(prefix=".bundle-",dir=slots) as tmp:
        temp=P(tmp)/"payload";temp.mkdir(mode=0o700)
        for name in data["files"]:
            mode=PHOTON[name];src=source/name;plain(src)
            if src.stat().st_size!=data["files"][name]["size"] or sha(src)!=data["files"][name]["sha256"]:raise ValueError("candidate digest mismatch")
            activation.atomic_copy(src,temp/name,mode)
        activation.atomic_copy(source/"manifest.json",temp/"manifest.json",0o600)
        verify(temp,expected);os.rename(temp,slot);activation.fsync_dir(slots)
    return slot
def pointer(root,name=POINTER):
    try:data=preview.read_json(root/name)
    except FileNotFoundError:return None
    if set(data)!={"schema","digest","tag"} or data["schema"]!=1 or not HEX.fullmatch(data["digest"]):raise ValueError("invalid bundle pointer")
    preview.tag_key(data["tag"]);return data
def resolve(root,entry):
    if not isinstance(entry,dict) or set(entry)!={"schema","digest","tag"} or entry["schema"]!=1 or not isinstance(entry["digest"],str) or not HEX.fullmatch(entry["digest"]):raise ValueError("invalid bundle entry")
    preview.tag_key(entry["tag"])
    slots=root/"slots";activation.safe_root(slots)
    slot=slots/entry["digest"]
    data=verify(slot,entry["digest"])
    if data["tag"]!=entry["tag"]:raise ValueError("bundle tag mismatch")
    return slot
def recover(root):
    try:j=preview.read_json(root/JOURNAL)
    except FileNotFoundError:return False
    if set(j)!={"schema","previous","candidate"} or j["schema"]!=1:raise ValueError("invalid bundle journal")
    # Validate previous slot before changing the pointer. Never guess the old version.
    if j["previous"] is not None:
        resolve(root,j["previous"]);preview.write_json(root/POINTER,j["previous"])
    else:activation.unlink_durable(root/POINTER)
    preview.write_json(root/BAD,j["candidate"])
    activation.unlink_durable(root/JOURNAL)
    return True
def transact(root,source,expected,health):
    activation.safe_root(root)
    with contextlib.ExitStack() as stack:
        activation.lock(root/"bundle.lock",stack)
        if recover(root):return "Recovered interrupted bundle; explicit retry required"
        old=pointer(root)
        if old:resolve(root,old)
        slot=stage(root,source,expected);data=verify(slot,expected)
        candidate={"schema":1,"digest":expected,"tag":data["tag"]}
        if old and preview.tag_key(candidate["tag"])<=preview.tag_key(old["tag"]):raise ValueError("downgrade or replay")
        if preview.selected(root)!="preview" and preview.tag_key(candidate["tag"])[3]==0:raise ValueError("preview not opted in")
        rejected=pointer(root,BAD)
        if rejected and rejected["digest"]==expected:raise ValueError("candidate quarantined after failed activation")
        try:health(slot)
        except BaseException:
            preview.write_json(root/BAD,candidate);raise
        verify(slot,expected)
        preview.write_json(root/JOURNAL,{"schema":1,"previous":old,"candidate":candidate})
        try:
            preview.write_json(root/POINTER,candidate)
            health(resolve(root,pointer(root)))
            verify(slot,expected)
            activation.unlink_durable(root/JOURNAL)
        except BaseException:
            recover(root);raise
        return "Activated verified bundle "+data["tag"]
def active(root):
    activation.safe_root(root)
    if (root/JOURNAL).exists() or (root/JOURNAL).is_symlink():raise ValueError("interrupted bundle: recover before launch")
    return resolve(root,pointer(root))
