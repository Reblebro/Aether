# Changelog

## 0.2.3 Aether

- Adopt Aether branding, keep Observatory styling and all existing custom names.
- Add a display-independent `--version` command.
- Lazily create dormant-tab interface content only when selected; no additional services, polling, engine loads or dependencies.
- Preserve existing v0.2 data paths, add Aether launcher and optional benchmark.
- Core checks: 31 plus 100,000 lookalikes passed. Native GTK ABI shell smoke: 500 tabs, lazy placeholder creation and no WebKit load passed. Installer syntax passed.
- Matched 499-dormant-tab shell benchmark: 80.33 MiB to 61.86 MiB mean PSS, 0.4% to 0.2% idle CPU (one core, five-second samples, Xvfb). Live renderer, real hardware and official GTK-header build not verified.

## 0.2.2 Observatory (migration baseline)

- Static deep-space GTK theme, rounded reorderable tabs, individual close buttons, dormant indicators and tab counter.
- Native homepage; system WebKitGTK engine loads dynamically on demand.
- Manual tab hibernation and locally saved waypoints.
- Explicit custom-name resolution; actual HTTPS destination visible.
- 31 core checks, 100,000 lookalike addresses and 500-tab native GTK ABI smoke test passed.
- Public website and host administration are separate from this repository.
