# Aether 0.3.38 | Shared engineering baseline

Owner directive: John and JohnDOT work against this single branch (`john/aether-038`).
Parent 1: Multiplicity 72a3fbcb6e12f9991539c0b584872f7505930d67
Parent 2: Windows in-app update 622b4e9094949a2b27aeaf29fe615c3d50892736

Preserve native Linux WebKit and Windows WebView2 profiles, security and verified update behavior. No automatic installation of unsigned releases. Use focused commits and compare the current branch head before editing; do not overwrite concurrent changes. Both platforms must demonstrate eight live visible pages, correct input routing and preservation of live page state on layout changes. Keep release gates independent; do not bypass failed tests. Build version 0.3.38. No new releases on the old branches are required by this merge.

Owner priorities: eight chat screens in one window, then sixteen after measured headroom; high-resolution displays without degrading web content; high FPS; no added expenditure. Display presets set logical window dimensions, not monitor modes. Ctrl+V remains native and Ctrl+Shift+V is the explicit Linux image paste shortcut (old shortcut kept as a compatibility alias). No changes to clipboard destination validation. Actual physical FPS and high-resolution behavior remain unverified.
