# Aether Peer Chat Preview

This is a separate, opt-in desktop companion for the OmniLink LAN preview. It
does not open a web page, access Aether profiles, or start automatically. It
needs Python 3 with Tk (on some Linux installations, install `python3-tk`) and
a verified local copy of the OmniLink service.

```sh
python3 tools/peer/peer_chat.py --transport /path/to/omnilink.py
```

- **Host:** enter the local machine's LAN IPv4 address. Click **Host**, then
  **Show private invite** when the session is waiting. Share the code only with
  the intended peer via a channel you trust. The window does not copy it
  automatically or put it in a URL.
- **Join:** paste the code into the masked field and click **Join**. The code is
  passed to the local service through stdin, not through command-line arguments.
- Send plain text after **Connected** appears. “Queued” is not a delivery receipt.
- **Disconnect** or close the window to stop the child and clean up its temporary
  session directory. There is no permanent chat history. The two computers must
  be able to reach each other on the LAN. This first preview is text only; no
  microphone, phone number, public relay, or Aether account connection.

```sh
python3 -B -m unittest discover -s tools/peer -v
```
