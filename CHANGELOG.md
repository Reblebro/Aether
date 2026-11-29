# Changelog

## 0.2.2 Observatory (migration baseline)

- Static deep-space GTK theme, rounded reorderable tabs, individual close buttons, dormant indicators and tab counter.
- Native homepage with no WebKit view; dynamically load the system WebKitGTK engine when needed.
- Manual tab hibernation and locally saved waypoints.
- Explicit custom-name resolution; HTTPS destination remains visible.
- Verified core tests: 31 checks and 100,000 lookalike addresses. Native GTK ABI smoke test: 500 tabs without initializing WebKit. Live renderer not tested in the build environment.

This imports the previously built browser sources, not the separate public website or host administration utilities.
