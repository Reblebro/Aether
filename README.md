# Aether

Native desktop browser for Linux and Windows. This source tree contains the 0.3.18 Launchpoint candidate; the GitHub Latest release is the published installation source.

Linux includes compact browser chrome and Naroth.Dispatch. Register normal-profile worker conversations and a Prompt Maker, import one structured directive, preview exact worker destinations, and queue messages for individual review. Dispatch copies approved text for manual paste/send; it never submits messages automatically or reads provider responses. Jobs, project membership and the optional authenticated local inbox remain on the local machine. Private browsing does not open Dispatch.

See [the local directive format](docs/dispatch-inbox-contract.md) for Naroth integration. Windows uses native WebView2 and a WPF Dispatch panel with durable registry, routed directives and owner-reviewed copy. Windows local inbox is withheld pending access-control validation; automatic installer activation and rollback are not implemented. The cumulative Windows installation test is required before release. Stable publication requires trusted Windows signing and exact tested Linux/Windows artifacts.

Use the [GitHub releases](https://github.com/Reblebro/Aether/releases) page for published builds and SHA256SUMS when available.
