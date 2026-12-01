# Apex v0.3.11 review candidate

Demand-driven native tab metadata updates, duplicate widget-write guards, and opt-in counter receipts. Origin, TLS, audio and page navigation updates remain immediate. No live tab suspension, frame-rate change, engine migration or new release. Performance validation pending.

# Photon review

Complete versioned review distribution uses a separately pinned manifest and explicit owner opt-in, installs aether-photon without replacing the normal Aether launcher or default browser. No unattended activation. Local media diagnostics only; no GPU decode claim. See docs/photon-09.md for current evidence.

# Photon v0.3.10 review candidate

Explicit Media + view uses unchanged system compositor, independent of calibrated text intent. Local opt-in media inventory distinguishes availability from actual decoder selection. Cached static orb per scale and size, audio status, and existing live-view security policy. No forced decoder, automatic page reload, or measured video acceleration claim. Versioned bundle code imported from validated Zero Drag branch; production migration still under review. No release publication from this branch.

## v0.3.9 Zero Drag review candidate

Adaptive text intent resolves compositing before a new view navigates. General/media views keep WebKit defaults; a calibrated text launch can select software for new text views. Unknown evidence defaults to the system policy. No live policy changes, automatic discarding, or decoder selection claims. Opt-in renderer receipts omit URLs and report engine version, policy readback and unknown decoder/GPU work. This is partial adaptive architecture; physical calibration, media CPU improvement and approval remain outstanding. Full release gates run on a review branch without publication.

## v0.3.8 candidate: mixed text/media rendering

v0.3.7 published. The hosted software compositor reduced scroll CPU 158.49 to 17.68% in five matched trials, but all-software video stalled in all three quality tests. This candidate adds Text + and Default + tabs, Ctrl+Tab switching, and mandatory mixed-mode real-media gates. Default graphics and security unchanged. New tab policies last for the lifetime of the tab; restored URLs use default. No physical GPU or YouTube proof. Candidate not yet published.

# Aether

The Aether will allow you to browse the internet without bloat.

A native C/GTK3 browser with a deep-space interface, manual tab suspension and an on-demand system WebKitGTK 4.1 renderer. No bundled browser engine, mandatory account, application telemetry or permanent AI workers.

## Cross-platform development candidate (0.3.7)

The v0.3.6 preview passed functional CI. v0.3.7 exposes opt-in software compositing via `--software-rendering`; default hardware/system policy is unchanged. The same-source hosted llvmpipe experiment reduced long-scroll CPU from 184.55% to 21.52% of one core and PSS from 464.06 to 308.82 MiB, five trials each. Physical GPU/media behavior remains unverified. Both policies require live tests. Explicit `--open-tab URL` loads additional real views; no automatic suspension. Integrated Linux explicit staged activation and recovery are gated by a real two-version test. The trusted install includes companion modules; self-upgrade of those modules and automatic preview activation remain outstanding.

## Historical cross-platform candidate (0.3.6)

v0.3.5-preview.1 published and passed cross-platform and competitive workflows. See TEST-RESULTS.json for inspected valid trial counts, memory and CPU ranges; software graphics, unequal Chrome content width and invalid samples limit comparisons. v0.3.6 adds opt-in Linux preview discovery and non-executable staging, with explicit channel preference; **preview activation is not yet implemented**. Stable remains the default. Existing installations must migrate the updater and its companion module through a trusted install. The normal release renderer default is unchanged; a separate experiment binary compares the system WebKit software policy against the default, with per-process CPU receipts. No candidate performance gain claimed before measurements.

## Historical cross-platform candidate (0.3.5)

The v0.3.4 preview is published with all existing functional gates passed. v0.3.5 migrates hosted live validation to Ubuntu 26.04 after a successful stock-runner WebKit probe and reduces avoidable live palette polling: first automatic check after 12 seconds, then adaptive 60–300 second delays, with explicit refresh from the palette button. A local compiled policy simulation produces 14 scheduled checks rather than 60 in one unchanged-palette hour (ideal immediate responses; not measured energy). Private and fixture modes retain no automatic polling. Actual startup and scroll impact still require the matched renderer benchmark; no superiority claim. The separate Windows quarantine prototype passed controlled ACL/integrity tests but is not part of production activation.

## Historical cross-platform candidate (0.3.4)

[v0.3.3-preview.1](https://github.com/Reblebro/Aether/releases/tag/v0.3.3-preview.1) passed all four CI jobs and published all three assets. Linux live WebKit passed with ordinary-user sandbox enabled on Ubuntu 22.04. Stable v0.2.13 is unchanged. v0.3.4 adds an independent competitive benchmark workflow and bounded Windows update metadata discovery (no installer execution). No competitive advantage or current candidate test success is established until actual results are inspected. `tools/competitive.py` uses fresh isolated normal profiles, fixed 800×420 scrolling surface, real local HTML/JS with 30/1500 messages, five alternating trials, page receipts, frame tails and PSS/CPU process-attribution diagnostics. Script scrolling is not physical input latency. See `docs/continuation-05.md` for limitations.

## Historical cross-platform candidate (0.3.3)

Stable Linux remains v0.2.13. The last published opt-in Windows/Linux preview is v0.3.0-preview.1 (unsigned Windows installer). The v0.3.2 source passed Linux native and Windows installed WebView2 checks, but its real Linux fixture failed during Bubblewrap initialization; no newer preview was published. See `TEST-RESULTS.json` and [the verified CI run](https://github.com/Reblebro/Aether/actions/runs/46563151972). v0.3.3 tests an alternative standard hosted runner with mandatory sandbox preflight, clearer fixture failure evidence, and a nonblocking Linux launcher with daily update throttling. These are candidate changes pending CI, not verified release claims. Existing installations retain their existing launcher until the installation script is run again; automatic Linux binary updates do not replace that script. Preview builds retain the stable-only update policy. Windows updates remain discovery-only; signed activation and rollback are not implemented. No physical-device or active-page resource results are established.

The versioned sections below describe historical behavior and limitations at the named versions; do not interpret them as current cross-platform acceptance results.

## Linux preview (0.2.13)

Close previous instances before installing. On Pop!_OS 24.04 or Ubuntu 24.04, run `bash install-linux.sh`. Launch Aether with `~/.local/bin/aether`. The existing v0.2 profile and launcher paths remain compatible. No server or DNS changes are made.

Custom names `reble.net`, `reble.4200` and `reblebro4200.net` are local application aliases when entered without a scheme; the real HTTPS destination stays visible. Explicit URLs do not enter the custom namespace. These aliases do not confer public DNS ownership.

Sleep tabs manually; unsaved forms, scripts, scroll and media state may be lost. Navigation history is restored where WebKit supports it. Saved session URLs are local and owner-only. Browser-engine processes may remain after a view is released. The browser is experimental; full live rendering, security and compatibility have not been validated. Do not run as root or disable the sandbox. Use a supported mainstream browser for sensitive accounts until validation is complete.

## Celestial interface (0.2.13)

Aether uses an amethyst glass navigation shell, luminous rounded controls and a native celestial start page: a starfield, violet nebula, distant planet, layered horizon and ringed central orb. The technical status cards are removed; security and connection indicators remain visible. The start-page scene is generated locally using Cairo, cached in one shared 1280x720 surface and uniformly scaled to fill the viewport without stretching. No animation timers, web renderer, extra requests, or third-party art are needed to draw it. Existing ChatGPT and project shortcuts remain available. The live palette channel can update colors independently; the new layout and artwork need the updated executable. Compilation and live visual quality have not yet been verified for this revision.

## Live interface updates (0.2.11)

While a regular browser window is open, Aether checks a fixed public GitHub HTTPS palette file every 15 seconds, asynchronously. The only remotely configurable values are three validated RGB colors (accent, dark panel, border); malformed data or failures retain the last valid appearance for the current process. No downloaded CSS, scripts or executable code is accepted by this channel, and web pages and tabs are not reloaded. The request sends no browsing history, cookies or credentials; GitHub still receives normal connection metadata. Private mode and self-tests skip polling. GitHub caching and connection delays can make delivery slower than the poll interval. The native binary and engine still require a new launch to activate updates. The installer includes curl; no new persistent service is added. Native palette parsing and application smoke assertions are included but not yet run for this revision.

## Session continuity (0.2.12)

Normal windows automatically checkpoint valid open-tab URLs locally after changes and on clean window close, in a separate owner-only file from manually saved sessions. On the next normal launch, those URLs are restored in their original order as suspended tabs; select Resume tab to reload a page. Empty tabs, active selection, live form contents, scroll position and JavaScript state are not retained by this mechanism. The existing profile and manual session file remain unchanged. WebKit is explicitly configured to persist non-session cookies in a local SQLite file; login persistence depends on the website's cookie and session policies. Session-only cookies are not persisted, and an initial sign-in may be necessary. Private mode skips disk session recovery and uses an ephemeral profile. A local profile lock prevents simultaneous normal instances of this version from overwriting the same recovery file. The desktop entry and terminal launcher both use the same verified-release update check. These changes have not yet been compiled or tested against a live login in this development session.

## Connection security (experimental)

Aether checks WebKit navigation policy decisions, refuses non-web schemes except internal blank/srcdoc frames, denies permission requests, disables hyperlink auditing and requires a gesture for media autoplay. The real URL is visible, HTTP is marked unencrypted, and TLS verification remains fail-closed. It avoids resubmitting an identical currently loading URL; explicit reload is still available. These policies have core-level tests but have not yet been exercised with a live WebKit engine. Some iframe, data/blob, external-app link and permission-dependent workflows may be incompatible. WebKit's own updated engine remains necessary for network and renderer security. This is not a complete security audit or a measured network performance claim.

### Defense-in-depth policy (0.2.5)

Public HTTP navigation is blocked; exact loopback HTTP authorities remain available for local development. This is not a network firewall and does not guarantee all subresources are encrypted. Downloads are cancelled until a safe download UI exists. WebKit's Intelligent Tracking Prevention is enabled, persistent HTTP authentication credential storage disabled, and TLS policy checked at startup. File access relaxation, automatic clipboard access, fullscreen and other permissive settings are disabled. Profile leaf directories must be owned by the user, mode 0700, and not symlinks; existing unsafe profiles are refused rather than recursively modified. Session input is bounded and embedded NULs rejected. Live WebKit behavior has not been validated; some settings may be redundant or version-dependent. Some sites and downloads will not work in this preview.

### Private sessions (0.2.6)

Launch the separate private session using `aether --private` or the desktop entry's Private session action. Its WebKit data manager is ephemeral and checked before use; it does not initialize the regular profile directories, save or restore session URLs, or intentionally persist website cookies and storage. Normal mode preserves the existing profile and logins. Private mode also disables WebGL; both modes disable WebRTC, media streams and web console output to stdout, with WebRTC/media-stream settings checked before navigation. This may break video calls, peer-to-peer apps and WebGL-dependent sites in private mode. The browser does not disguise your public IP, browser fingerprint or logged-in account; websites and network operators can still observe their usual traffic metadata. OS-level caches, swap and crash artifacts are outside this guarantee. No live renderer or build validation for this version has been performed yet.

## Automatic updates (0.2.10)

One-time installation of this version installs a user-local updater. Every normal launch checks for the latest published stable GitHub release before starting the browser executable. The launcher bounds the check to 25 seconds (plus a two-second termination grace period); an offline, rejected or timed-out check falls back to the installed version. No permanent updater service is used. Private sessions, version queries and native tests do not start it. The updater requires a newer numeric release tag, the fixed Linux x86_64 asset name, the exact GitHub download URL, the SHA-256 digest published by GitHub and the expected byte length. It stages the executable in the private install directory, checks its reported version, retains the prior executable and atomically replaces the binary before the browser starts, if the check completes within the launch budget. It never runs a remote installer, requests root, or changes browser profiles. If a release or digest is unavailable, the existing version remains installed. The trust boundary is the GitHub repository/release account and HTTPS; this is not independent code signing. Only the application binary is updated automatically; system WebKit updates remain with the operating system.

A versioned changelog update on main triggers the release workflow, which builds, runs core and updater regression tests and both native UI smoke tests, and publishes a new version only after those checks succeed. Full live WebKit integration is not covered. Untagged commits are not downloadable stable releases. This new workflow and updater have not yet been executed in this development session.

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
