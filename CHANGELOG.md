# Changelog

## 0.2.4 Connection hardening

- Validate WebKit navigation decisions, including subframes; permit HTTP(S), about:blank and about:srcdoc, reject other schemes and new-window decisions. Response handling remains WebKit's responsibility.
- Deny permission requests; disable hyperlink auditing and require a user gesture for media autoplay using WebKit settings.
- Keep TLS fail-closed; report certificate failures, generic load failures and unencrypted HTTP in native status. Clear custom alias when origin is invalid or a load fails. No TLS exceptions.
- Avoid a repeat submission of the exact currently loading URL; retain the explicit reload control. Reuse the existing WebKit context, caches and connection management, without introducing an extra proxy or DNS service.
- Reject raw bidi controls in URLs; correct scheme detection when a bare address contains an embedded URL in the path or query.
- 51 core checks and 100,000 lookalike addresses passed under normal and AddressSanitizer/UndefinedBehaviorSanitizer builds. Native GTK ABI build and 500-tab smoke test passed; no WebKit loaded. Live renderer integration, TLS failure UI, actual network savings and official GTK-header build remain unverified.
- This conservative navigation policy may prevent some embedded content, blob/data navigation and external application links; permission-dependent websites may not work. No new runtime dependencies, app workers or timers.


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
