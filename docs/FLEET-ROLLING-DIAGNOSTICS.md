# Fleet rolling diagnostics (Linux preview)

The Fleet app-menu launcher records a small performance snapshot about every two seconds while Fleet is open. It stores only elapsed time, the largest GTK heartbeat gap in the window, live view count, grid/Lite/loading flags, available system RAM and the build revision. The browser sends those counters through a nonblocking local Unix socket. The separate recorder replaces one owner-only JSON file at most every ten seconds and keeps up to 240 samples from the current session. Existing data is replaced when the next recorded session publishes. If Fleet crashes, the most recently published snapshot remains.

- Locate the report: `aether-fleet --diagnostics-path`
- Launch without recording: `aether-fleet --no-diagnostics`
- Private windows do not record. The regular Aether launcher is unchanged.
- There is no automatic upload, remote discovery, or GitHub credential. No chat text, page URLs, cookies, profile files, account info, or command lines enter the report. Share the report directly with your support contact when needed.
- A browser that cannot start the recorder can still launch. The recorder does not wake or reload pages, retry messages, or instruct the site to change its behavior.
