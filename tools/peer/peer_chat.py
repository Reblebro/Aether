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
    def __init__(self, transport, role, value):
        self.offset = 0
        self.temp = tempfile.TemporaryDirectory(prefix="aether-peer-")
        self.path = Path(self.temp.name) / "session"
        # Only a child process implements the transport; no browser content or shell.
        args = [sys.executable, str(transport), role, "--session-dir", str(self.path)]
        stdin = subprocess.DEVNULL
        if role == "host":
            args += ["--ip", str(ipaddress.ip_address(value))]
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
    ttk.Label(frame, text="Private LAN preview · One peer · Text only").pack(anchor="w")
    forms = ttk.Frame(frame)
    forms.pack(fill="x", pady=8)
    ip = ttk.Entry(forms, width=18)
    ip.pack(side="left")
    invite = ttk.Entry(forms, show="•")
    invite.pack(side="left", fill="x", expand=True, padx=4)
    status = tk.StringVar(value="Enter your LAN IP to host, or paste an invite to join.")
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
        status.set("Disconnected.")

    def start(which):
        nonlocal session, role
        if session:
            status.set("Disconnect before starting another session.")
            return
        value = (ip if which == "host" else invite).get().strip()
        try:
            session = Session(transport, which, value)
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

    def copy_game_folder():
        if session and session.status() == "connected":
            root.clipboard_clear()
            root.clipboard_append(str(session.path))
            status.set("Copied the local game folder. Open it with !Scale’s peer lab.")

    def send(_event=None):
        if not session:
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
        show.state(["!disabled"] if session and role == "host" else ["disabled"])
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
    game_folder = ttk.Button(controls, text="Copy !Scale game folder", command=copy_game_folder)
    game_folder.pack(side="left")
    ttk.Button(controls, text="Disconnect", command=close_session).pack(side="left")
    compose.bind("<Return>", send)
    root.protocol("WM_DELETE_WINDOW", lambda: (close_session(), root.destroy()))
    poll()
    root.mainloop()


if __name__ == "__main__":
    main()
