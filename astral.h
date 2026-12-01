#ifndef AETHER_UI_H
#define AETHER_UI_H
/* Static GTK gradients and native controls. No animations, render loops or JavaScript. */
#define AETHER_CSS \
 "#aether-header {background-image:linear-gradient(100deg,#080d19,#14283c 35%,#10162a 70%,#080d19);color:#edf0ff;border:0;border-bottom:1px solid #568e9d;box-shadow:none;padding:5px 14px;}" \
 "#aether-header .title {color:#edf0ff;font-weight:bold;font-size:15px;} #aether-header .subtitle {color:#8ef3ff;font-size:10px;}" \
 "#aether-root {background-color:#050912;color:#edf0ff;}" \
 "#nav-bar {background-image:linear-gradient(100deg,#080f1c,#101d2d 50%,#111627);padding:9px 12px 5px;}" \
 "#session-bar {background-image:linear-gradient(100deg,#080f1c,#101d2d 50%,#111627);padding:2px 12px 7px;}" \
 "#aether-root button,#aether-header button {background-image:linear-gradient(155deg,#1b2d40,#0a1221);color:#e5dcfa;border:1px solid #233a50;border-radius:5px;box-shadow:inset 0 1px #35465c;text-shadow:none;padding:4px 10px;min-height:23px;}" \
 "#aether-root button:hover,#aether-header button:hover {background-image:linear-gradient(130deg,#1c5062,#222a49);border-color:#97f5f0;}" \
 "#aether-root button:active {background-color:#4a386c;} #aether-root button:disabled {background-image:none;background-color:#151827;color:#787991;border-color:#292d42;}" \
 "#aether-root button:focus {border-color:#8ef3ff;}" \
 "#orbit-address {background-image:none;background-color:#090d1b;color:#edf0ff;border:1px solid #3b8193;border-radius:5px;box-shadow:inset 0 1px 4px #02040b,0 0 4px #203e50;caret-color:#d9c4ff;padding:6px 15px;}" \
 "#orbit-address:focus {border-color:#8ef3ff;box-shadow:0 0 0 1px #6b548e;} #orbit-address selection {background-color:#1b586d;color:white;}" \
 "#status {color:#aabed2;font-size:11px;padding:3px;}" \
 "#orbit-notebook {background-color:#050912;border:0;} #orbit-notebook > header {background-image:linear-gradient(100deg,#08101d,#111b2b 55%,#0b1525);border:0;border-bottom:1px solid #2b586b;padding:5px 10px 4px;}" \
 "#orbit-notebook > header > tabs > tab {background-image:linear-gradient(135deg,#142233,#0b1321);color:#adb6d3;border:1px solid #233349;border-radius:5px;padding:6px 12px;margin:0 4px 0 0;box-shadow:none;min-height:27px;}" \
 "#orbit-notebook > header > tabs > tab:hover {background-image:linear-gradient(135deg,#35264b,#203650);border-color:#8270a7;}" \
 "#orbit-notebook > header > tabs > tab:checked {background-image:linear-gradient(110deg,#185063,#12263a 55%,#191f39);color:#fff2ff;border:1px solid #8ef3ff;border-bottom:2px solid #8ef3ff;box-shadow:inset 0 1px #65c7d7,0 1px 7px #28526b;}" \
 "#tab-blank {color:#8ef3ff;font-size:15px;} #tab-live {color:#a6e5d4;font-size:12px;} #tab-dormant {color:#a3a9ce;font-size:14px;} #orbit-tab label {color:inherit;}" \
 "#aether-root #tab-close {background-image:none;background-color:transparent;color:#c7b9e0;border:1px solid transparent;border-radius:12px;min-width:21px;min-height:21px;padding:0;font-size:16px;}" \
 "#aether-root #tab-close:hover {background-color:#25485f;color:white;border-color:#8065a2;}" \
 "#tab-actions {padding:0 2px 0 8px;} #tab-count {font-size:10px;color:#aeb9d4;} #aether-root #new-tab {border-radius:16px;min-width:29px;min-height:29px;padding:0;font-size:20px;color:#b1f7f4;}" \
 "#orbit-notebook > stack {background-color:#050912;border:0;}" \
 "#workspace {background-image:radial-gradient(circle at center,rgba(226,219,255,0.65) 0px,rgba(226,219,255,0.65) 0.7px,transparent 1.5px),radial-gradient(circle at center,rgba(168,199,255,0.42) 0px,rgba(168,199,255,0.42) 0.5px,transparent 1.2px),radial-gradient(ellipse at 10% 8%,#10263e 0%,transparent 65%),radial-gradient(ellipse at 88% 20%,#171b38 0%,transparent 70%);background-color:#050912;background-size:173px 191px,251px 233px,100% 100%,100% 100%;background-position:23px 13px,64px 39px,center,center;background-repeat:repeat,repeat,no-repeat,no-repeat;color:#edf0ff;}" \
 "#home-panel {padding:30px;background-image:linear-gradient(125deg,rgba(11,25,40,0.92),rgba(12,14,31,0.93));border:1px solid #29465b;border-radius:8px;box-shadow:inset 0 1px #42647a,0 8px 26px #030610;} #dormant-panel {padding:26px;border:1px solid #34576b;border-radius:12px;background-image:linear-gradient(135deg,#202039,#0b1020);}" \
 "#home-brand {font-size:11px;font-weight:bold;color:#edf0ff;border-bottom:1px solid #2e5668;padding-bottom:12px;} #kicker {font-size:10px;font-weight:bold;color:#8ef3ff;}" \
 "#hero {font-size:48px;font-weight:normal;color:#edf0ff;} #home-copy {font-size:13px;color:#aeb9d4;} #workspace-footer {font-size:10px;color:#a8a3c7;border-top:1px solid #2e5668;padding-top:12px;}" \
 "#home-orb {background-image:radial-gradient(circle,#fff 0%,#e3c9ff 4%,#a07ce5 10%,#51438b 23%,#171c38 49%,#070a18 70%);border:1px solid #80dfe8;border-radius:100px;box-shadow:0 0 24px #49356b;color:#f1e7ff;font-size:30px;}" \
 "#aether-root #primary-link {background-image:linear-gradient(135deg,#473060,#171b38);border-color:#9e83d1;padding:10px 18px;font-weight:bold;}" \
 "#signal-idle,#signal-https,#signal-warning,#signal-danger {font-size:10px;font-weight:bold;border-radius:5px;padding:4px 8px;background-color:#0c1826;border:1px solid #385468;color:#a5bbd1;} #signal-https {color:#8ef3ff;border-color:#3c7585;} #signal-warning {color:#ffd08a;border-color:#936f39;} #signal-danger {color:#ff9aa9;border-color:#9c4258;}" \
 "#aether-root #go-button {background-image:linear-gradient(135deg,#17445a,#24334d);border-color:#5599ae;color:#d9fbff;font-weight:bold;} #aether-root #go-button:hover {border-color:#8ef3ff;background-image:linear-gradient(135deg,#235b70,#333758);}" \
 "#system-cell {background-image:linear-gradient(135deg,#101f31,#0b1524);border:1px solid #263e53;border-radius:4px;padding:10px 14px;}  #cell-label {font-size:10px;color:#8da9c0;font-weight:bold;} #cell-value {font-size:11px;color:#a0e9f5;font-weight:bold;} #core-display {background-color:transparent;} #hero-index {font-size:10px;color:#84e3ef;font-weight:bold;}" \
 "#aether-root #chatgpt-link {background-image:linear-gradient(135deg,#17455a,#11283a);border:1px solid #518fa1;color:#d7faff;padding:10px 18px;font-weight:bold;} #aether-root #chatgpt-link:hover {border-color:#8ef3ff;background-image:linear-gradient(135deg,#24617a,#1b3548);}"
#endif
