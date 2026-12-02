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
import sqlite3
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
changes,sends})}).catch(()=>{});}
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
    args = ap.parse_args()
    require(os.getuid() != 0, "ordinary user required")
    binary = args.binary.resolve(strict=True)
    report = {"schema": 1, "scope": "actual installed GTK browser, local draft fixture, no provider delivery",
              "binary_sha256": db_digest(binary), "version": subprocess.check_output([binary, "--version"], text=True).strip(),
              "counts": [], "status": "failed"}
    with tempfile.TemporaryDirectory(prefix="dispatch-panel-w4-") as tmp:
        root = Path(tmp)
        env = dict(os.environ, HOME=str(root), NO_AT_BRIDGE="0", GTK_A11Y="1")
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
            require(data and all(r == {"draft": True, "attachment": True, "changes": 0, "sends": 0} for r in data),
                    "local draft/attachment modified or sent")
        def toolbar():
            for w in tops():
                if visible(w):
                    b = button(w, "Dispatch")
                    if b is not None:
                        return b
            return None
        def open_panel():
            click(until(toolbar, "Dispatch toolbar"))
            return dialog("Naroth.Dispatch")
        def close_panel(panel):
            press(panel, "Close")
            until(lambda: not named_window("Naroth.Dispatch"), "panel closed")
        try:
            proc = launch()
            until(receipt_count, "local draft ready", 30)
            inspect_draft()
            # Clipboard sentinel is entirely synthetic and never contains owner information.
            sentinel = b"w4-local-clipboard-unchanged"
            subprocess.run(["xclip", "-selection", "clipboard", "-in"], input=sentinel, check=True, timeout=5,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            panel = open_panel()
            started = time.monotonic()
            for p, project in enumerate(PROJECTS):
                for w in range(1, 5):
                    press(panel, "Register worker")
                    child = dialog("Register worker")
                    address = f"https://chatgpt.com/c/w4-fixture-{p}-{w}"
                    set_fields(child, [project, str(w), address])
                    press(child, "Save")
                    until(lambda: rows(db, "SELECT url FROM workers WHERE project=? AND worker=?", (project, w)) == [(address,)],
                          "registered worker")
                    until(lambda: not named_window("Register worker"), "registration closed")
                press(panel, "Import directive")
                child = dialog("Import owner-supplied directive")
                set_fields(child, [project, "w4-ui-d1", BODY])
                press(child, "Queue for review")
                expected = [(w, f"https://chatgpt.com/c/w4-fixture-{p}-{w}", "normal",
                             f"Project: {project}\nWorker {w}\nDirective: w4-ui-d1\n\n{BODY}", "queued") for w in range(1,5)]
                until(lambda: rows(db, "SELECT worker,url,profile,body,state FROM jobs WHERE project=? ORDER BY worker", (project,)) == expected,
                      "exact four-worker import")
                until(lambda: not named_window("Import owner-supplied directive"), "import closed")
                n = (p+1)*4
                require(rows(db, "SELECT count(DISTINCT url),count(*) FROM jobs") == [(n,n)], "cross-project duplicate")
                if n in (4,16,24,48):
                    report["counts"].append({"workers":n,"elapsed_ui_seconds":time.monotonic()-started,
                                             "db_bytes":db.stat().st_size,"status":"passed"})
                    print(json.dumps(report["counts"][-1]), flush=True)
            press(panel, "Pause all")
            until(lambda: rows(db,"SELECT value FROM settings WHERE key='paused'")==[("1",)],"pause persisted")
            press(panel, "Resume all")
            until(lambda: rows(db,"SELECT value FROM settings WHERE key='paused'")==[("0",)],"resume persisted")
            press(panel, "Emergency stop")
            until(lambda: rows(db,"SELECT value FROM settings WHERE key='stopped'")==[("1",)],"stop persisted")
            require(rows(db,"SELECT count(*) FROM jobs WHERE state='queued'")==[(48,)],"unexpected queue transition")
            close_panel(panel)
            inspect_draft()
            require(subprocess.check_output(["xclip","-selection","clipboard","-out"],timeout=5)==sentinel,
                    "clipboard overwritten by import/control")
            # Force process interruption after all UI actions. No direct DB writes.
            os.killpg(proc.pid, signal.SIGKILL);proc.wait(5);proc=None
            before = db_digest(db)
            proc=launch()
            panel=open_panel()
            require(rows(db,"SELECT count(*) FROM workers")==[(48,)] and rows(db,"SELECT count(*) FROM jobs WHERE state='queued'")==[(48,)],
                    "restart lost queue")
            require(rows(db,"SELECT value FROM settings WHERE key='stopped'")==[("1",)],"restart lost stop")
            close_panel(panel)
            stop(proc);proc=None
            before=db_digest(db)
            old=receipt_count()
            proc=launch(private=True)
            until(lambda: receipt_count()>old,"private local fixture",30)
            require(toolbar() is None,"Dispatch visible in private mode")
            require(db_digest(db)==before,"private browser changed Dispatch store")
            inspect_draft()
            report.update(status="passed", draft_preserved=True, attachment_preserved=True, clipboard_preserved=True,
                          restart_persistence=True, private_isolation=True, emergency_stop_persisted=True,
                          limitations="No provider page opened, no delivery or review claim exercised; busy/unknown delivery and exact destination adapter require separate native fixture.")
        except Exception as exc:
            report["error"]=str(exc)
            report["browser_exit_code"] = proc.poll() if proc is not None else None
            report["accessible_windows"] = [{"name":w.name,"role":w.getRoleName(),"showing":visible(w)} for w in tops()]
            x = subprocess.run(["xdotool","search","--onlyvisible","--name","."], capture_output=True,text=True,timeout=5)
            report["x11_windows"] = [subprocess.run(["xdotool","getwindowname",wid], capture_output=True,text=True,timeout=3).stdout.strip() for wid in x.stdout.split()]
            if db.is_file():
                report["db_exists"] = True
                report["persisted_workers"] = rows(db,"SELECT count(*) FROM workers")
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
