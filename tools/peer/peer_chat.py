#!/usr/bin/env python3
"""Explicitly launched local chat window for the OmniLink LAN preview."""
import argparse
import ipaddress
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

MAX_TEXT = 1000
MAX_INVITE = 4096
MAX_LINE = 8192
LOG_LIMIT = 1024 * 1024


def message_line(text):
    if not text.strip() or len(text.encode("utf-8")) > MAX_TEXT:
        raise ValueError("Enter 1–1,000 UTF-8 bytes of text.")
    return (json.dumps(text, ensure_ascii=False) + "\n").encode("utf-8")


def read_text(path, limit):
    with path.open("rb") as stream:
        raw = stream.read(limit + 1)
    if len(raw) > limit:
        raise ValueError("Session record exceeds its size limit.")
    return raw.decode("utf-8")


class Session:
    def __init__(self, transport, role, value, routed=False):
        self.offset = 0
        self.temp = tempfile.TemporaryDirectory(prefix="aether-peer-")
        self.path = Path(self.temp.name) / "session"
        # Only a child process implements the transport; no browser content or shell.
        args = [sys.executable, str(transport), role, "--session-dir", str(self.path)]
        stdin = subprocess.DEVNULL
        if role == "host":
            args += ["--ip", str(ipaddress.ip_address(value))]
            if routed:
                args += ["--network", "routed"]
        else:
            if not value or len(value.encode("utf-8")) > MAX_INVITE or any(c in value for c in "\r\n"):
                raise ValueError("Paste one valid invite from your peer.")
            args += ["--invite-stdin"]
            stdin = subprocess.PIPE
        try:
            self.proc = subprocess.Popen(args, stdin=stdin, stdout=subprocess.DEVNULL,
                                         stderr=subprocess.DEVNULL)
            if self.proc.stdin:
                try:
                    self.proc.stdin.write(value.encode("utf-8") + b"\n")
                    self.proc.stdin.close()
                except OSError:
                    self.stop()
                    raise
        except Exception:
            self.temp.cleanup()
            raise

    def status(self):
        p = self.path / "status.json"
        if p.exists():
            data = json.loads(read_text(p, MAX_LINE))
            state = data.get("state")
            if state in {"closed", "error"} or self.proc.poll() is None:
                return state if state in {"waiting", "connected", "closed", "error"} else "waiting"
        return "closed" if self.proc.poll() is not None else "waiting"

    def invite(self):
        return read_text(self.path / "invite.txt", MAX_INVITE).strip()

    def send(self, text):
        if self.status() != "connected":
            raise ValueError("Connect to a peer before sending.")
        lined = message_line(text)
        path = self.path / "chat.out"
        with path.open("ab") as output:
            if output.tell() + len(lined) > LOG_LIMIT:
                raise ValueError("Chat log is full. Start a new session.")
            output.write(lined)

    def received(self):
        path = self.path / "chat.in"
        if not path.exists():
            return []
        out = []
        with path.open("rb") as stream:
            stream.seek(self.offset)
            for _ in range(20):
                raw = stream.readline(MAX_LINE + 1)
                if len(raw) > MAX_LINE:
                    raise ValueError("Invalid incoming message.")
                if not raw.endswith(b"\n"):
                    break
                self.offset = stream.tell()
                try:
                    text = json.loads(raw)
                    if isinstance(text, str):
                        message_line(text)
                        out.append(text)
                except (ValueError, UnicodeError):
                    pass
        return out

    def stop(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=1)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.temp.cleanup()


def clean_favorite(name):
    name = name.strip()
    if not 1 <= len(name) <= 48 or not name.isprintable():
        raise ValueError("Enter a display name (1–48 characters).")
    # Labels cannot store complete invitations or network endpoints by mistake.
    if any(ch in name for ch in ":/\\") or name.lower().startswith(("omni1", "omni2")):
        raise ValueError("Use a display name, not an address or invite.")
    try:
        ipaddress.ip_address(name)
    except ValueError:
        return name
    raise ValueError("Use a display name, not an IP address.")


def favorite_path():
    base = Path(os.environ.get("XDG_CONFIG_HOME") or (Path.home() / ".config"))
    return base / "aether-peer" / "favorites.json"


def load_favorites(path):
    try:
        records = json.loads(read_text(path, 16384))
        if not isinstance(records, list):
            return []
        return [clean_favorite(s) for s in records[:32] if isinstance(s, str)]
    except (OSError, ValueError):
        return []


def save_favorites(path, records):
    if len(records) > 32:
        raise ValueError("Up to 32 favorite labels can be saved.")
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    temp = tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, delete=False)
    try:
        with temp:
            json.dump([clean_favorite(s) for s in records], temp, ensure_ascii=False)
        os.replace(temp.name, path)
    finally:
        Path(temp.name).unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--transport", type=Path, default=Path(__file__).with_name("omnilink.py"), help="Local OmniLink Python script")
    args = parser.parse_args()
    transport = args.transport.resolve()
    if not transport.is_file():
        parser.error("OmniLink script not found.")
    import tkinter as tk
    from tkinter import ttk

    root = tk.Tk()
    root.title("Aether · Peer Chat Preview")
    root.minsize(480, 360)
    root.geometry("680x460")
    frame = ttk.Frame(root, padding=14)
    frame.pack(fill="both", expand=True)
    ttk.Label(frame, text="Aether Peer Chat", font=("TkDefaultFont", 15, "bold")).pack(anchor="w")
    ttk.Label(frame, text="Private Peer Chat Preview · One peer · Text only").pack(anchor="w")
    routed = tk.BooleanVar(value=False)
    ttk.Checkbutton(frame, text="Across networks (reachable IPv6 or private mesh IP)", variable=routed).pack(anchor="w")
    forms = ttk.Frame(frame)
    forms.pack(fill="x", pady=8)
    ttk.Label(forms, text="Host address").pack(side="left")
    ip = ttk.Entry(forms, width=23)
    ip.pack(side="left")
    ttk.Label(forms, text="Invite").pack(side="left", padx=(8, 0))
    invite = ttk.Entry(forms, show="•")
    invite.pack(side="left", fill="x", expand=True, padx=4)
    status = tk.StringVar(value="Host with your IP, or paste a private invite and click Join.")
    favorites_path = favorite_path()
    favorites = load_favorites(favorites_path)
    favorite_row = ttk.Frame(frame)
    favorite_row.pack(fill="x", pady=(0, 6))
    ttk.Label(favorite_row, text="Favorite label:").pack(side="left")
    favorite_box = ttk.Combobox(favorite_row, values=favorites, width=20)
    favorite_box.pack(side="left", padx=5)

    def change_favorite(remove=False):
        try:
            name = clean_favorite(favorite_box.get())
            updated = [n for n in favorites if n != name]
            if not remove:
                updated.append(name)
            save_favorites(favorites_path, updated)
            favorites[:] = updated
            favorite_box.configure(values=favorites)
            if remove:
                favorite_box.set("")
            status.set("Favorite labels do not identify peers. Joining always needs a fresh invite.")
        except (ValueError, OSError) as exc:
            status.set(str(exc))

    ttk.Button(favorite_row, text="Save label", command=change_favorite).pack(side="left")
    ttk.Button(favorite_row, text="Remove", command=lambda: change_favorite(True)).pack(side="left")
    ttk.Label(frame, textvariable=status, wraplength=620).pack(anchor="w")
    log = tk.Text(frame, height=10, wrap="word", state="disabled")
    log.pack(fill="both", expand=True, pady=6)
    compose = ttk.Entry(frame)
    compose.pack(fill="x")
    controls = ttk.Frame(frame)
    controls.pack(fill="x", pady=(6, 0))
    session = None
    role = None

    def note(who, body):
        log.configure(state="normal")
        # Insert literally, never as HTML; keep the local visible transcript bounded.
        log.insert("end", who + ": " + body + "\n")
        if int(log.index("end-1c").split(".")[0]) > 300:
            log.delete("1.0", "51.0")
        log.see("end")
        log.configure(state="disabled")

    def close_session():
        nonlocal session, role
        if session:
            session.stop()
        session = role = None
        invite.delete(0, "end")
        compose.delete(0, "end")
        log.configure(state="normal")
        log.delete("1.0", "end")
        log.configure(state="disabled")
        status.set("Disconnected.")

    def start(which):
        nonlocal session, role
        if session:
            status.set("Disconnect before starting another session.")
            return
        value = (ip if which == "host" else invite).get().strip()
        try:
            session = Session(transport, which, value, routed=routed.get())
            role = which
            invite.delete(0, "end")
            status.set("Waiting for peer…" if which == "host" else "Connecting…")
        except (OSError, ValueError) as exc:
            status.set(str(exc))

    def show_invite():
        if not session or role != "host":
            return
        try:
            value = session.invite()
        except (OSError, ValueError):
            status.set("Invite isn’t ready.")
            return
        dialog = tk.Toplevel(root)
        dialog.title("Private invitation")
        ttk.Label(dialog, text="Share this only with the person you want to join.").pack(padx=12, pady=6)
        field = ttk.Entry(dialog, width=72)
        field.insert(0, value)
        field.configure(state="readonly")
        field.pack(padx=12, pady=(0, 12))
        field.focus_set()
        field.selection_range(0, "end")

    def copy_invite():
        if not session or role != "host":
            return
        try:
            value = session.invite()
        except (OSError, ValueError):
            status.set("Invite isn’t ready, or it has expired.")
            return
        root.clipboard_clear()
        root.clipboard_append(value)
        status.set("Invite copied. Share it privately with one person.")

    def copy_game_folder():
        if session and session.status() == "connected":
            root.clipboard_clear()
            root.clipboard_append(str(session.path))
            status.set("Copied the local game folder. Open it with !Scale’s peer lab.")

    def send(_event=None):
        if not session or session.status() != "connected":
            return
        value = compose.get()
        try:
            session.send(value)
        except (OSError, ValueError) as exc:
            status.set(str(exc))
            return
        note("You (queued)", value)
        compose.delete(0, "end")

    last = None
    def poll():
        nonlocal last
        host_has_invite = session and role == "host" and (session.path / "invite.txt").is_file()
        invite_state = ["!disabled"] if host_has_invite else ["disabled"]
        show.state(invite_state)
        copy.state(invite_state)
        state = None
        if session:
            try:
                for message in session.received():
                    note("Peer", message)
                state = session.status()
                if (session, state) != last:
                    status.set({"waiting": "Waiting for peer…", "connected": "Connected",
                                "closed": "Session ended.", "error": "Connection failed."}[state])
            except (OSError, ValueError, KeyError):
                status.set("Could not read session status.")
        last = (session, state)
        send_button.state(["!disabled"] if state == "connected" else ["disabled"])
        game_folder.state(["!disabled"] if state == "connected" else ["disabled"])
        root.after(150, poll)

    ttk.Button(forms, text="Host", command=lambda: start("host")).pack(side="left")
    ttk.Button(forms, text="Join", command=lambda: start("join")).pack(side="left")
    send_button = ttk.Button(controls, text="Send", command=send)
    send_button.pack(side="right")
    show = ttk.Button(controls, text="Show private invite", command=show_invite)
    show.pack(side="left")
    copy = ttk.Button(controls, text="Copy invite", command=copy_invite)
    copy.pack(side="left")
    game_folder = ttk.Button(controls, text="Copy !Scale game folder", command=copy_game_folder)
    game_folder.pack(side="left")
    ttk.Button(controls, text="Disconnect", command=close_session).pack(side="left")
    compose.bind("<Return>", send)
    root.protocol("WM_DELETE_WINDOW", lambda: (close_session(), root.destroy()))
    poll()
    root.mainloop()


if __name__ == "__main__":
    main()
