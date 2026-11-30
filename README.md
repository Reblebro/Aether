# Aether

The Aether will allow you to browse the internet without bloat.

A native C/GTK3 browser with a deep-space interface, manual Waypoint hibernation and an on-demand system WebKitGTK 4.1 renderer. No bundled browser engine, mandatory account, application telemetry or permanent AI workers.

## Linux preview (0.2.5)

Close previous instances before installing. On Pop!_OS 24.04 or Ubuntu 24.04, run `bash install-linux.sh`. Launch Aether with `~/.local/bin/aether`. The existing v0.2 profile and launcher paths remain compatible. No server or DNS changes are made.

Custom names `reble.net`, `reble.4200` and `reblebro4200.net` are local application aliases when entered without a scheme; the real HTTPS destination stays visible. Explicit URLs do not enter the custom namespace. These aliases do not confer public DNS ownership.

Sleep tabs manually; unsaved forms, scripts, scroll and media state may be lost. Navigation history is restored where WebKit supports it. Saved Waypoint URLs are local and owner-only. Browser-engine processes may remain after a view is released. The browser is experimental; full live rendering, security and compatibility have not been validated. Do not run as root or disable the sandbox. Use a supported mainstream browser for sensitive accounts until validation is complete.

## Connection security (experimental)

Aether checks WebKit navigation policy decisions, refuses non-web schemes except internal blank/srcdoc frames, denies permission requests, disables hyperlink auditing and requires a gesture for media autoplay. The real URL is visible, HTTP is marked unencrypted, and TLS verification remains fail-closed. It avoids resubmitting an identical currently loading URL; explicit reload is still available. These policies have core-level tests but have not yet been exercised with a live WebKit engine. Some iframe, data/blob, external-app link and permission-dependent workflows may be incompatible. WebKit's own updated engine remains necessary for network and renderer security. This is not a complete security audit or a measured network performance claim.

### Defense-in-depth policy (0.2.5)

Public HTTP navigation is blocked; exact loopback HTTP authorities remain available for local development. This is not a network firewall and does not guarantee all subresources are encrypted. Downloads are cancelled until a safe download UI exists. WebKit's Intelligent Tracking Prevention is enabled, persistent HTTP authentication credential storage disabled, and TLS policy checked at startup. File access relaxation, automatic clipboard access, fullscreen and other permissive settings are disabled. Profile leaf directories must be owned by the user, mode 0700, and not symlinks; existing unsafe profiles are refused rather than recursively modified. Waypoint input is bounded and embedded NULs rejected. Live WebKit behavior has not been validated; some settings may be redundant or version-dependent. Some sites and downloads will not work in this preview.

## Without bloat

- Native UI first; load the security-updated system engine only when needed.
- No mandatory background services, polling, analytics or AI inference.
- Create dormant-tab controls only on demand.
- Prefer measured whole-process PSS, CPU and startup costs over unsupported speed claims.
- Preserve security isolation, TLS validation and user data.

## Tests and measurements

`make core-test` runs 75 core checks plus 100,000 lookalike address tests. `make all` builds against official GTK headers. Run `G_DEBUG=fatal-warnings ./aether --self-test-ui` on a graphical desktop for the 500-tab smoke test.

Optional benchmark: `python3 benchmark.py --dormant 499 --seconds 30`. To compare supported installed browsers on a common page, use `python3 benchmark.py --page https://example.org/ --compare --seconds 30`. Benchmarking is not a runtime dependency.

The v0.2.3 native shell reduced mean PSS from 80.33 to 61.86 MiB with 499 dormant tabs in a matched five-second Xvfb sample (23.0%). No WebKit loaded. CPU was 0.4% and 0.2% of one core respectively; these brief samples are not energy measurements. GTK runtime ABI smoke build was tested locally; the official-header build and full live browsing remain unverified in the development environment.

## Development and release policy

Commit every version with its version number, changelog and test evidence. Publish significant validated milestones as GitHub releases and designate the newest stable milestone Latest; keep incremental patches as commits. Do not publish unvalidated work as stable. See CHANGELOG.md.
