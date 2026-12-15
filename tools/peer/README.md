# Aether Peer Chat / !Scale LAN Preview

This opt-in desktop companion shares one private direct TLS session with
!Scale’s two-player Peer Lab. It does not open a webpage, access browser
profiles, start automatically, or depend on a phone number or relay service.

Run from the preview source with Python 3 and Tk (on some Linux systems Tk is
provided by `python3-tk`). The host also needs the `openssl` command.

```sh
python3 tools/peer/peer_chat.py
```

1. **Host:** Enter the host computer’s private LAN IPv4 address (not a public
   IP), click **Host**, then **Show private invite**. Share it privately only
   with the intended peer. It expires after three minutes and cannot be used
   to join twice.
2. **Join:** Paste it into the masked field and click **Join**. No code is
   passed via command-line arguments. You can exchange text after both see
   **Connected**. “Queued” is not a delivery receipt.
3. Both players click **Copy !Scale game folder**, then use their own copied
   path with the matching !Scale preview executable:
   `./scale-frontier --peer-lab "/path/to/local/session"`.
   Use WASD or arrows, stand on opposite pads, and hold Space together.
4. Use **Disconnect** or close the companion to end the session. Keep the
   companion open while the game plays. The window removes its temporary
   session files on normal close; it does not keep a permanent history.

The two machines need direct reachability on the same LAN and the host
firewall must allow the chosen local port. Do not forward that port on a
router. Trust the channel carrying the invite: it contains both the server
certificate fingerprint and the one-time authorization token. The joiner
checks the fingerprint before sending the token. Remote text and position
are bounded data, not commands. The game lab does not change campaign saves.

This preview is **text only** and **LAN only**. It does not provide microphone
calls, navigation of NAT between homes, public matchmaking, or a production
campaign multiplayer mode.

```sh
python3 -B -m unittest discover -s tools/peer -v
```

The transport tests use real loopback TLS and cover both-way chat and game
state, out-of-order state rejection, disconnect, and rejection of a wrong
host fingerprint or invite token. Loopback is not separate-device proof.
