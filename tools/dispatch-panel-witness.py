#!/usr/bin/env python3
"""Independent Launchpoint UI witness. Actual installed Aether, AT-SPI actions,
isolated profile, local conversation fixture, no service account or auto-send.
Use dbus-run-session and Xvfb as an ordinary user. No direct queue writes.
"""
import argparse
import hashlib
import http.server
import json
import os
from pathlib import Path
import signal
import secrets
import sqlite3
import statistics
import subprocess
import tempfile
import threading
import time

import pyatspi

HTML = b"""<!doctype html><meta charset=utf-8><title>Dispatch local draft fixture</title>
<textarea id="draft">Unsaved local draft: do not overwrite.</textarea>
<input type="file" id="attachment"><button id="send">Send fixture</button>
<script>
const expected='Unsaved local draft: do not overwrite.';
let changes=0,sends=0;
const d=document.querySelector('#draft'),a=document.querySelector('#attachment');
const transfer=new DataTransfer();
transfer.items.add(new File(['fixture bytes'],'unsent.txt',{type:'text/plain'}));
a.files=transfer.files;
d.addEventListener('input',()=>changes++);
a.addEventListener('change',()=>changes++);
document.querySelector('#send').onclick=()=>sends++;
function emit(){fetch('/receipt',{method:'POST',body:JSON.stringify({
draft:d.value===expected,attachment:a.files.length===1&&a.files[0].name==='unsent.txt'&&a.files[0].size===13,
changes,sends,viewport:[innerWidth,innerHeight],dpr:devicePixelRatio})}).catch(()=>{});}
emit();setInterval(emit,500);
</script>"""
BODY = "Local synthetic directive\nPreserve exact formatting.\nUnicode: \u2603 \U0001f680\n"
PROJECTS = ["Naroth", "Aether", "Parallax", "!Scale", "Nexio", "Voramnia", "Moros",
            "Fixture8", "Fixture9", "Fixture10", "Fixture11", "Fixture12"]


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def until(fn, description, timeout=15):
    end = time.monotonic() + timeout
    last = None
    while time.monotonic() < end:
        try:
            value = fn()
            if value:
                return value
        except (RuntimeError, LookupError, AttributeError, sqlite3.OperationalError) as exc:
            last = exc
        time.sleep(.08)
    raise RuntimeError(f"deadline: {description}; last error={last!r}")


def children(node):
    try:
        return [node.getChildAtIndex(i) for i in range(node.childCount)]
    except (RuntimeError, AttributeError):
        return []


def walk(node, depth=0):
    if node is None or depth > 12:
        return
    yield node
    # Never inspect the contents of a live web document.
    if node.getRole() in (pyatspi.ROLE_DOCUMENT_WEB, pyatspi.ROLE_DOCUMENT_FRAME):
        return
    for child in children(node):
        yield from walk(child, depth + 1)


def tops():
    return [w for app in children(pyatspi.Registry.getDesktop(0)) for w in children(app)]


def visible(node):
    return node.getState().contains(pyatspi.STATE_SHOWING)


def named_window(name):
    # GTK modal dialogs may temporarily be reported without SHOWING by AT-SPI.
    # Confirm the actual X11 window, then find the matching native accessible.
    x = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "^" + name + "$"],
                       capture_output=True, text=True, timeout=3)
    if x.returncode != 0 or not x.stdout.strip():
        return None
    for w in tops():
        if w.name == name:
            return w
        for n in walk(w):
            if n.name == name and n.getRole() in (pyatspi.ROLE_DIALOG, pyatspi.ROLE_FRAME):
                return n
    return None


def dialog(name):
    return until(lambda: named_window(name), "window " + name)


def button(node, name):
    return next((n for n in walk(node) if n.getRole() == pyatspi.ROLE_PUSH_BUTTON and n.name == name and visible(n)), None)


def click(node):
    require(node is not None, "missing button")
    rect = node.queryComponent().getExtents(pyatspi.DESKTOP_COORDS)
    require(rect.width > 0 and rect.height > 0, "invalid accessible button bounds")
    subprocess.run(["xdotool", "mousemove", str(rect.x + rect.width//2), str(rect.y + rect.height//2),
                    "click", "1"], check=True, timeout=5)
    time.sleep(.12)


def press(window, name):
    click(until(lambda: button(window, name), "button " + name))


def editables(window):
    result = []
    for n in walk(window):
        if not visible(n) or not n.getState().contains(pyatspi.STATE_EDITABLE):
            continue
        if n.getRole() not in (pyatspi.ROLE_TEXT, pyatspi.ROLE_ENTRY, pyatspi.ROLE_SPIN_BUTTON):
            continue
        try:
            n.queryEditableText()
        except (NotImplementedError, RuntimeError):
            continue
        result.append(n)
    return result


def set_fields(window, values):
    fields = until(lambda: editables(window) if len(editables(window)) == len(values) else None,
                   "editable field count " + str(len(values)))
    for n, value in zip(fields, values):
        if n.getRole() == pyatspi.ROLE_SPIN_BUTTON:
            # EditableText changes the displayed string, not necessarily GTK's
            # GtkAdjustment value. Actual keyboard entry and focus-out commit it.
            click(n)
            subprocess.run(["xdotool", "key", "ctrl+a", "BackSpace"], check=True, timeout=5)
            subprocess.run(["xdotool", "type", value], check=True, timeout=5)
            subprocess.run(["xdotool", "key", "Tab"], check=True, timeout=5)
        else:
            require(n.queryEditableText().setTextContents(value), "field edit refused")
        require(n.queryText().getText(0, -1) == value, "field content changed")


class Fixture(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path != "/":
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(HTML)))
        self.end_headers()
        self.wfile.write(HTML)

    def do_POST(self):
        try:
            size = int(self.headers["Content-Length"])
            require(self.path == "/receipt" and 0 < size < 1024, "bad fixture request")
            receipt = json.loads(self.rfile.read(size))
            with self.server.lock:
                self.server.receipts.append(receipt)
            self.send_response(204)
            self.end_headers()
        except (ValueError, RuntimeError, KeyError):
            self.send_error(400)


def rows(path, sql, params=()):
    if not path.is_file():
        return []
    with sqlite3.connect(path.as_uri() + "?mode=ro", uri=True, timeout=.1) as db:
        return db.execute(sql, params).fetchall()


def db_digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("binary", type=Path)
    ap.add_argument("--output", type=Path, default=Path("dispatch-panel-witness.json"))
    ap.add_argument("--compact", action="store_true", help="require accessible new compact toolbar and <=72 logical pixels")
    ap.add_argument("--geometry-only", action="store_true", help="independent compact normal/private geometry and trigger test")
    args = ap.parse_args()
    require(not args.geometry_only or args.compact,"geometry-only requires compact mode")
    require(os.getuid() != 0, "ordinary user required")
    binary = args.binary.resolve(strict=True)
    report = {"schema": 1, "scope": "actual installed GTK browser, local draft fixture, no provider delivery",
              "binary_sha256": db_digest(binary), "version": subprocess.check_output([binary, "--version"], text=True).strip(),
              "counts": [], "status": "failed"}
    with tempfile.TemporaryDirectory(prefix="dispatch-panel-w4-") as tmp:
        root = Path(tmp)
        token=secrets.token_hex(16)
        env = dict(os.environ, HOME=str(root), NO_AT_BRIDGE="0", GTK_A11Y="1", AETHER_W4_TOKEN=token)
        for key in ("DATA", "STATE", "CACHE", "CONFIG"):
            env["XDG_" + key + "_HOME"] = str(root / key.lower())
        # No real personal profile or account. Launch executable directly (no network updater).
        db = root / "state/seth-browser-v0.2/dispatch/dispatch.sqlite3"
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Fixture)
        server.lock, server.receipts = threading.Lock(), []
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        proc = None
        log = (root / "browser.log").open("wb")
        def launch(private=False):
            return subprocess.Popen([str(binary), *(["--private"] if private else []), "--open", url],
                                    env=env, stdout=log, stderr=log, start_new_session=True)
        def stop(p):
            if p is None:
                return
            if p.poll() is None:
                os.killpg(p.pid, signal.SIGTERM)
                try:
                    p.wait(8)
                except subprocess.TimeoutExpired:
                    os.killpg(p.pid, signal.SIGKILL)
                    p.wait(5)
        def receipt_count():
            with server.lock:
                return len(server.receipts)
        def inspect_draft():
            with server.lock:
                data = list(server.receipts)
            require(data and all(all(r.get(k)==v for k,v in {"draft": True, "attachment": True, "changes": 0, "sends": 0}.items()) for r in data),
                    "local draft/attachment modified or sent")
        def toolbar():
            for w in tops():
                if visible(w) or args.compact:
                    b = button(w, "Dispatch")
                    if b is not None:
                        return b
            return None
        def main_window():
            x=subprocess.run(["xdotool","search","--onlyvisible","--pid",str(proc.pid)],
                             capture_output=True,text=True,timeout=5)
            windows=[]
            for wid in x.stdout.split():
                try:
                    geo=subprocess.check_output(["xdotool","getwindowgeometry","--shell",wid],
                                                stderr=subprocess.DEVNULL,text=True,timeout=3)
                    data=dict(line.split("=",1) for line in geo.splitlines() if "=" in line)
                    width,height=int(data.get("WIDTH",0)),int(data.get("HEIGHT",0))
                    if width>=800 and height>=400:
                        windows.append((width*height,wid))
                except (subprocess.SubprocessError,ValueError):
                    continue
            if proc.poll() is not None:
                raise RuntimeError("browser exited before main window")
            return max(windows)[1] if windows else None
        def native_control(name):
            for w in tops():
                for n in walk(w):
                    if n.name==name and visible(n) and n.getRole() in (pyatspi.ROLE_PUSH_BUTTON,pyatspi.ROLE_TOGGLE_BUTTON,pyatspi.ROLE_MENU_ITEM):
                        return n
            return None
        def shortcut():
            wid=until(main_window,"compact browser main window",30)
            subprocess.run(["xdotool","windowactivate","--sync",wid,"key","ctrl+shift+d"],check=True,timeout=5)
        def menu_panel():
            click(until(lambda:native_control("Browser tools and session menu"),"accessible tools menu"))
            click(until(lambda:native_control("Dispatch"),"Dispatch in compact menu"))
            return dialog("Naroth.Dispatch")
        def inventory():
            # Identity-aware role counts, include detached same-UID helpers
            # inheriting this unique fixture marker. No private process data logged.
            entries={}
            marker=("AETHER_W4_TOKEN="+token).encode()
            for q in Path("/proc").iterdir():
                if not q.name.isdigit():continue
                try:
                    if q.stat().st_uid!=os.getuid():continue
                    t=(q/"stat").read_text().rsplit(")",1)[1].split()
                    entries[int(q.name)]=(int(t[1]),int(t[3]),int(t[19]),(q/"comm").read_text().strip())
                except (OSError,ValueError,IndexError):continue
            chosen={p for p,v in entries.items() if v[1]==proc.pid}
            for p in entries.keys()-chosen:
                try:
                    if marker in (Path("/proc")/str(p)/"environ").read_bytes().split(b"\0"):chosen.add(p)
                except OSError:pass
            while True:
                more={p for p,v in entries.items() if v[0] in chosen}
                if more<=chosen:break
                chosen|=more
            counts={}
            for p in chosen:
                q=Path("/proc")/str(p)
                try:
                    t=(q/"stat").read_text().rsplit(")",1)[1].split()
                    if int(t[19])!=entries[p][2]:continue
                except (OSError,ValueError,IndexError):continue
                role=entries[p][3]
                counts[role]=counts.get(role,0)+1
            return counts
        def web_count(counts):
            return sum(v for k,v in counts.items() if k.startswith("WebKitWebProces"))
        def wmstate():
            wid=until(main_window,"actual main window")
            return subprocess.check_output(["xprop","-id",wid,"_NET_WM_STATE"],text=True,timeout=5)
        def change_window(mode):
            wid=until(main_window,"actual window")
            old=receipt_count()
            if mode=="maximized":
                subprocess.run(["wmctrl","-ir",hex(int(wid)),"-b","add,maximized_vert,maximized_horz"],check=True,timeout=5)
                until(lambda:all(x in wmstate() for x in ("_NET_WM_STATE_MAXIMIZED_VERT","_NET_WM_STATE_MAXIMIZED_HORZ")),"actual EWMH maximized",12)
            elif mode=="restored":
                subprocess.run(["wmctrl","-ir",hex(int(wid)),"-b","remove,maximized_vert,maximized_horz"],check=True,timeout=5)
                until(lambda:"_NET_WM_STATE_MAXIMIZED_" not in wmstate(),"actual EWMH restored",12)
            elif mode in ("fullscreen","unfullscreen"):
                subprocess.run(["xdotool","windowactivate","--sync",wid,"key","F11"],check=True,timeout=5)
                until(lambda:("_NET_WM_STATE_FULLSCREEN" in wmstate())==(mode=="fullscreen"),"actual EWMH "+mode,12)
            until(lambda:receipt_count()>old,"fresh page geometry after "+mode)
            return geometry_gate(mode)
        def geometry():
            wid=until(main_window,"actual main native window",30)
            text=subprocess.check_output(["xdotool","getwindowgeometry","--shell",wid],text=True,timeout=5)
            geo=dict(a.split("=",1) for a in text.splitlines() if "=" in a)
            with server.lock:r=server.receipts[-1]
            dpr=r["dpr"];width,height=map(int,(geo["WIDTH"],geo["HEIGHT"]))
            require(isinstance(dpr,(int,float)) and .5<=dpr<=4,"invalid display scale")
            vp=r["viewport"]
            result={"x11_client_pixels":[width,height],"content_css_pixels":vp,"device_pixel_ratio":dpr,
                    "noncontent_logical_pixels":height/dpr-vp[1],
                    "horizontal_noncontent_logical_pixels":width/dpr-vp[0]}
            return result
        def geometry_gate(label):
            # Use settled successive page receipts and X11 client geometry,
            # not internal self-test allocation or a screenshot guess.
            def measured():
                g=geometry()
                return g if 0<=g["noncontent_logical_pixels"]<=72 and 0<=g["horizontal_noncontent_logical_pixels"]<=24 else None
            try:g=until(measured,label+" <=72 logical pixel client geometry",12)
            except RuntimeError:
                report.setdefault("geometry",{})[label]=geometry()
                raise
            report.setdefault("geometry",{})[label]=g
            return g
        def header_click():
            # Test-only fallback for the known compact titlebar layout, never
            # used by product code or for an actual provider conversation.
            wid=until(main_window,"actual new main X11 window",30)
            subprocess.run(["xdotool","windowactivate","--sync",wid],check=True,timeout=5)
            subprocess.run(["xdotool","mousemove","--window",wid,"118","26","click","1"],check=True,timeout=5)
            report["test_only_header_click"]=True
        def shell_idle():
            # Native browser process only; exclude renderers and test driver.
            # Short within-process observation, not paired release comparison.
            samples=[]
            base=Path("/proc")/str(proc.pid)
            for i in range(5):
                tail=(base/"stat").read_text().rsplit(")",1)[1].split()
                pss=next(int(line.split()[1]) for line in (base/"smaps_rollup").read_text().splitlines() if line.startswith("Pss:"))
                samples.append((time.monotonic(),int(tail[11])+int(tail[12]),pss,len(list((base/"fd").iterdir()))))
                if i<4:time.sleep(1)
            return {"scope":"shell process only, unpaired", "elapsed_seconds":samples[-1][0]-samples[0][0],
                    "cpu_seconds":(samples[-1][1]-samples[0][1])/os.sysconf("SC_CLK_TCK"),
                    "median_pss_kib":statistics.median(x[2] for x in samples),
                    "median_fds":statistics.median(x[3] for x in samples)}
        def open_panel():
            if args.compact:
                shortcut()
            else:
                b=toolbar()
                if b is not None:click(b)
                else:header_click()
            return dialog("Naroth.Dispatch")
        def close_panel(panel):
            if args.geometry_only:
                subprocess.run(["xdotool","key","Escape"],check=True,timeout=5)
                # GTK modal close via native Escape; if unavailable use explicit accessible action.
                time.sleep(.4)
                if named_window("Naroth.Dispatch"):
                    b=until(lambda:button(panel,"Close"),"native Close")
                    action=b.queryAction();require(action.nActions>0 and action.doAction(0),"native Close action refused")
            else:press(panel, "Close")
            until(lambda: not named_window("Naroth.Dispatch"), "panel closed")
        try:
            proc = launch()
            until(receipt_count, "local draft ready", 30)
            inspect_draft()
            if args.compact:
                geometry_gate("normal")
                change_window("maximized")
                change_window("restored")
                change_window("fullscreen")
                change_window("unfullscreen")
                report["actual_window_state_transitions"]=True
            report["shell_before_queue"]=shell_idle()
            if args.compact:
                report["process_roles_before_queue"]=inventory()
                require(web_count(report["process_roles_before_queue"])>=1,"web renderer count unavailable")
            if args.geometry_only:
                panel=open_panel();close_panel(panel)
                stop(proc);proc=None
                before=db_digest(db)
                old=receipt_count()
                proc=launch(private=True)
                until(main_window,"private browser window",30)
                until(lambda:receipt_count()>old,"private local fixture",30)
                shortcut();time.sleep(.6)
                require(not named_window("Naroth.Dispatch"),"private shortcut opened Dispatch")
                require(toolbar() is None,"Dispatch visible in private mode")
                geometry_gate("private")
                require(db_digest(db)==before,"private browser changed Dispatch store")
                inspect_draft()
                report.update(status="passed",geometry_only=True,compact_trigger=True,private_isolation=True)
            else:
                # Clipboard sentinel is entirely synthetic and never contains owner information.
                sentinel = b"w4-local-clipboard-unchanged"
                subprocess.run(["xclip", "-selection", "clipboard", "-in"], input=sentinel, check=True, timeout=5,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                if args.compact:
                    panel=menu_panel();close_panel(panel)
                    report["compact_menu_verified"]=True
                panel = open_panel()
                require(button(panel,"Structured directive") is not None,"structured router not integrated")
                press(panel,"Register Prompt Maker")
                child=dialog("Register Prompt Maker")
                set_fields(child,["https://chatgpt.com/c/w4-prompt-maker"])
                press(child,"Save")
                until(lambda:rows(db,"SELECT value FROM settings WHERE key='prompt_maker'")==[("https://chatgpt.com/c/w4-prompt-maker",)],"prompt maker persisted")
                until(lambda:not named_window("Register Prompt Maker"),"maker closed")
                started=time.monotonic()
                total=0
                def notice(fragment):
                    def find():
                        for w in tops():
                            if w.getRole() not in (pyatspi.ROLE_DIALOG,pyatspi.ROLE_ALERT):
                                continue
                            if button(w,"Close") and any(fragment in (n.name or "") for n in walk(w)):
                                return w
                        return None
                    w=until(find,"native result notice "+fragment)
                    press(w,"Close")
                    until(lambda:not find(),"result notice closed")
                def structured(envelope, approve=True, duplicate=False):
                    press(panel,"Structured directive")
                    gateway=dialog("Naroth.Dispatch directive gateway")
                    set_fields(gateway,[envelope])
                    press(gateway,"Preview pasted directive")
                    preview=dialog("Review routed directive")
                    old=rows(db,"SELECT count(*) FROM jobs")
                    require(old==[(total,)],"preview wrote jobs before approval")
                    press(preview,"Queue for review" if approve else "Cancel")
                    until(lambda:not named_window("Review routed directive"),"preview closed")
                    if approve and not duplicate:
                        notice("Directive queued for individual owner review")
                        until(lambda:not named_window("Naroth.Dispatch directive gateway"),"gateway closed")
                    else:
                        if duplicate:
                            notice("duplicate")
                        press(gateway,"Close")
                        until(lambda:not named_window("Naroth.Dispatch directive gateway"),"gateway cancelled")
                for p,project in enumerate(PROJECTS):
                    for w in range(1,5):
                        report["last_registration"]={"project":project,"worker":w}
                        press(panel,"Register worker")
                        child=dialog("Register worker")
                        address=f"https://chatgpt.com/c/w4-fixture-{p}-{w}"
                        set_fields(child,[project,str(w),address])
                        press(child,"Save")
                        until(lambda:rows(db,"SELECT url FROM workers WHERE project=? AND worker=?",(project,w))==[(address,)],"registered worker")
                        until(lambda:not named_window("Register worker"),"registration closed")
                    n=(p+1)*4
                    require(rows(db,"SELECT count(DISTINCT url),count(*) FROM workers")==[(n,n)],"cross-project registration mismatch")
                    if n not in (4,16,24,48):
                        continue
                    directive=f"w4-structured-{n}"
                    command="Run Naroth Swarm" if n==4 else "Run all swarms"
                    envelope=f"AETHER-DIRECTIVE/1\nCommand: {command}\nID: {directive}\n\n{BODY}"
                    if n==4:
                        structured(envelope,False)
                        require(rows(db,"SELECT count(*) FROM jobs")==[(0,)],"cancelled preview wrote queue")
                    prepare=time.monotonic()
                    structured(envelope)
                    expected=sorted((pr,w,f"https://chatgpt.com/c/w4-fixture-{idx}-{w}","normal",
                                     f"Project: {pr}\nWorker {w}\nDirective: {directive}\n\n{BODY}","queued")
                                    for idx,pr in enumerate(PROJECTS[:p+1]) for w in range(1,5))
                    sql="SELECT j.project,j.worker,j.url,j.profile,j.body,j.state FROM jobs j JOIN batches b ON j.batch=b.id WHERE b.directive=? ORDER BY j.project,j.worker"
                    until(lambda:rows(db,sql,(directive,))==expected,"exact structured all-project queue")
                    total+=n
                    require(rows(db,"SELECT count(*) FROM jobs")==[(total,)],"unexpected queue count")
                    report["counts"].append({"workers":n,"queued_this_batch":n,"queued_total":total,
                                              "elapsed_ui_seconds":time.monotonic()-started,
                                              "review_and_queue_ui_seconds":time.monotonic()-prepare,
                                              "db_bytes":db.stat().st_size,"status":"passed"})
                    print(json.dumps(report["counts"][-1]),flush=True)
                    if n==4:
                        structured(envelope,duplicate=True)
                        require(rows(db,"SELECT count(*) FROM jobs")==[(total,)],"duplicate import wrote queue")
                        report["duplicate_rejected"]=True
                report.pop("last_registration",None)
                press(panel, "Pause all")
                until(lambda: rows(db,"SELECT value FROM settings WHERE key='paused'")==[("1",)],"pause persisted")
                press(panel, "Resume all")
                until(lambda: rows(db,"SELECT value FROM settings WHERE key='paused'")==[("0",)],"resume persisted")
                # Select the latest actual GTK queue row and cancel it.
                latest=rows(db,"SELECT id FROM jobs ORDER BY rowid DESC LIMIT 1")[0][0]
                tree=until(lambda:next((n for n in walk(panel) if n.getRole() in (pyatspi.ROLE_TREE_TABLE,pyatspi.ROLE_TABLE) and visible(n)),None),"native queue tree")
                first=tree.queryTable().getAccessibleAt(0,0)
                click(first)
                press(panel,"Cancel selected")
                until(lambda:rows(db,"SELECT state FROM jobs WHERE id=?",(latest,))==[("cancelled",)],"native cancellation")
                report["cancelled_one"]=True
                press(panel, "Emergency stop")
                until(lambda: rows(db,"SELECT value FROM settings WHERE key='stopped'")==[("1",)],"stop persisted")
                require(rows(db,"SELECT count(*) FROM jobs WHERE state='queued'")==[(total-1,)],"unexpected queue transition")
                close_panel(panel)
                inspect_draft()
                require(subprocess.check_output(["xclip","-selection","clipboard","-out"],timeout=5)==sentinel,
                        "clipboard overwritten by import/control")
                report.update(draft_preserved=True,attachment_preserved=True,clipboard_preserved=True,emergency_stop_persisted=True,prompt_maker_persisted=True,structured_preview_cancelled_without_queue=True)
                report["shell_after_queue"]=shell_idle()
                if args.compact:
                    checkpoint=root/"state/seth-browser-v0.2/open-tabs-v2.txt"
                    until(lambda:checkpoint.is_file() and checkpoint.read_text().splitlines()[1:]==[url],"only original local tab after 48 registrations")
                    report["process_roles_after_queue"]=inventory()
                    require(0<web_count(report["process_roles_after_queue"])<=web_count(report["process_roles_before_queue"]),"Dispatch unexpectedly added web renderers")
                    report["no_additional_worker_tabs_or_web_renderers"]=True
                # Force process interruption after all UI actions. No direct DB writes.
                os.killpg(proc.pid, signal.SIGKILL);proc.wait(5);proc=None
                old=receipt_count()
                proc=launch()
                until(main_window,"restarted browser main window",30)
                until(lambda:receipt_count()>old,"restarted local fixture",30)
                panel=open_panel()
                require(rows(db,"SELECT count(*) FROM workers")==[(48,)] and rows(db,"SELECT count(*) FROM jobs WHERE state='queued'")==[(total-1,)],
                        "restart lost queue")
                require(rows(db,"SELECT value FROM settings WHERE key='stopped'")==[("1",)],"restart lost stop")
                report["restart_persistence"]=True
                close_panel(panel)
                stop(proc);proc=None
                before=db_digest(db)
                old=receipt_count()
                proc=launch(private=True)
                until(main_window,"private browser main window",30)
                until(lambda: receipt_count()>old,"private local fixture",30)
                require(toolbar() is None,"Dispatch visible in private mode")
                if args.compact:
                    shortcut();time.sleep(.6)
                    require(not named_window("Naroth.Dispatch"),"private shortcut opened Dispatch")
                    geometry_gate("private")
                else:
                    header_click();time.sleep(.5)
                    require(not named_window("Naroth.Dispatch"),"private header opened Dispatch")
                require(db_digest(db)==before,"private browser changed Dispatch store")
                inspect_draft()
                report.update(status="passed", draft_preserved=True, attachment_preserved=True, clipboard_preserved=True,
                              restart_persistence=True, private_isolation=True, emergency_stop_persisted=True,
                              prompt_maker_persisted=True, structured_preview_cancelled_without_queue=True,
                              limitations="No provider page opened, no delivery or review claim exercised; busy/unknown delivery and exact destination adapter require separate native fixture.")
        except Exception as exc:
            report["error"]=str(exc)
            report["browser_exit_code"] = proc.poll() if proc is not None else None
            report["accessible_windows"] = [{"name":w.name,"role":w.getRoleName(),"showing":visible(w)} for w in tops()]
            x = subprocess.run(["xdotool","search","--onlyvisible","--name","."], capture_output=True,text=True,timeout=5)
            report["x11_windows"] = [subprocess.run(["xdotool","getwindowname",wid], capture_output=True,text=True,timeout=3).stdout.strip() for wid in x.stdout.split()]
            if db.is_file():
                report["db_exists"] = True
                report["persisted_workers"] = rows(db,"SELECT project,worker,url FROM workers ORDER BY project,worker")
            subprocess.run(["import","-window","root",str(args.output.with_suffix(".png"))],timeout=5,check=False)
            # Only synthetic fixture data and GTK titles; no webpage contents.
            report["browser_log_tail"]=(root/"browser.log").read_text(errors="replace")[-2000:]
        finally:
            stop(proc);server.shutdown();server.server_close();log.close()
    args.output.write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2),flush=True)
    return int(report["status"]!="passed")


if __name__ == "__main__":
    raise SystemExit(main())
