#ifndef AETHER_UI_H
#define AETHER_UI_H
/* Static GTK gradients and native controls. No animations, render loops or JavaScript. */
#define AETHER_CSS \
 "#aether-header {background-image:linear-gradient(100deg,#080d19,#241b3c 35%,#141326 70%,#080d19);color:#edf0ff;border:0;border-bottom:1px solid #665184;box-shadow:none;padding:2px 5px;min-height:0;}" \
 "#chrome-brand {color:#e8dafa;font-weight:bold;font-size:12px;padding:0 5px;}" \
 "#aether-root {background-color:#050912;color:#edf0ff;}" \
 "#nav-bar {background-image:none;background-color:transparent;padding:0;}" \
 "#session-bar {background-image:linear-gradient(100deg,#0e0b1b,#201730 50%,#141222);padding:6px;min-width:185px;} #chrome-popover {background-color:#151225;color:#edf0ff;border:1px solid #665184;}" \
 "#aether-root button,#aether-header button {background-image:linear-gradient(155deg,#2c2244,#100e1e);color:#e5dcfa;border:1px solid #4b3c65;border-radius:9px;box-shadow:inset 0 1px #5b487c;text-shadow:none;padding:4px 10px;min-height:23px;}" \
 "#aether-root button:hover,#aether-header button:hover {background-image:linear-gradient(130deg,#63458b,#312443);border-color:#e7caff;}" \
 "#aether-root button:active {background-color:#4a386c;} #aether-root button:disabled {background-image:none;background-color:#151827;color:#787991;border-color:#292d42;}" \
 "#aether-root button:focus {border-color:#d5b5ff;}" \
 "#orbit-address {background-image:none;background-color:#090d1b;color:#edf0ff;border:1px solid #8266ad;border-radius:6px;box-shadow:none;caret-color:#d9c4ff;padding:2px 8px;min-height:24px;}" \
 "#orbit-address:focus {border-color:#d5b5ff;box-shadow:0 0 0 1px #6b548e;} #orbit-address selection {background-color:#61458a;color:white;}" \
 "#status {color:#aabed2;font-size:11px;padding:3px;}" \
 "#orbit-notebook {background-color:#050912;border:0;} #orbit-notebook > header {background-image:linear-gradient(100deg,#0d0b19,#20172e 55%,#121020);border:0;border-bottom:1px solid #5d467e;padding:1px 5px;}" \
 "#orbit-notebook > header > tabs > tab {background-image:linear-gradient(135deg,#231b35,#110f21);color:#adb6d3;border:1px solid #433453;border-radius:5px 5px 0 0;padding:2px 7px;margin:0 2px 0 0;box-shadow:none;min-height:24px;}" \
 "#orbit-notebook > header > tabs > tab:hover {background-image:linear-gradient(135deg,#35264b,#203650);border-color:#8270a7;}" \
 "#orbit-notebook > header > tabs > tab:checked {background-image:linear-gradient(110deg,#523773,#302441 55%,#191f39);color:#fff2ff;border:1px solid #d5b5ff;border-bottom:2px solid #d5b5ff;box-shadow:none;}" \
 "#tab-blank {color:#d5b5ff;font-size:15px;} #tab-live {color:#a6e5d4;font-size:12px;} #tab-dormant {color:#a3a9ce;font-size:14px;} #orbit-tab label {color:inherit;}" \
 "#aether-root #tab-close {background-image:none;background-color:transparent;color:#c7b9e0;border:1px solid transparent;border-radius:12px;min-width:21px;min-height:21px;padding:0;font-size:16px;}" \
 "#aether-root #tab-close:hover {background-color:#4d356b;color:white;border-color:#8065a2;}" \
 "#tab-actions {padding:0 2px 0 8px;} #tab-count {font-size:10px;color:#aeb9d4;} #aether-root #new-tab {border-radius:5px;min-width:25px;min-height:25px;padding:0;font-size:16px;color:#e3ceff;}" \
 "#orbit-notebook > stack {background-color:#050912;border:0;}" \
 "#workspace {background-image:radial-gradient(circle at center,rgba(226,219,255,0.65) 0px,rgba(226,219,255,0.65) 0.7px,transparent 1.5px),radial-gradient(circle at center,rgba(168,199,255,0.42) 0px,rgba(168,199,255,0.42) 0.5px,transparent 1.2px),radial-gradient(ellipse at 10% 8%,#211a36 0%,transparent 65%),radial-gradient(ellipse at 88% 20%,#211735 0%,transparent 70%);background-color:#050912;background-size:173px 191px,251px 233px,100% 100%,100% 100%;background-position:23px 13px,64px 39px,center,center;background-repeat:repeat,repeat,no-repeat,no-repeat;color:#edf0ff;}" \
 "#home-panel {padding:30px 36px;background-image:linear-gradient(135deg,rgba(23,16,42,0.79),rgba(9,10,24,0.88));border:1px solid #7d639e;border-radius:18px;box-shadow:inset 0 1px #a68ac8,0 0 26px rgba(138,92,225,0.26),0 8px 26px #030610;} #dormant-panel {padding:26px;border:1px solid #71588f;border-radius:12px;background-image:linear-gradient(135deg,#202039,#0b1020);}" \
 "#home-brand {font-size:14px;font-weight:bold;color:#edf0ff;border-bottom:1px solid #5e497f;padding-bottom:12px;} #kicker {font-size:10px;font-weight:bold;color:#d5b5ff;}" \
 "#hero {font-size:49px;font-weight:normal;color:#edf0ff;} #home-copy {font-size:14px;color:#aeb9d4;} #workspace-footer {font-size:11px;color:#a8a3c7;border-top:1px solid #5e497f;padding-top:12px;}" \
 "#home-orb {background-image:radial-gradient(circle,#fff 0%,#e3c9ff 4%,#a07ce5 10%,#51438b 23%,#171c38 49%,#070a18 70%);border:1px solid #80dfe8;border-radius:100px;box-shadow:0 0 24px #49356b;color:#f1e7ff;font-size:30px;}" \
 "#aether-root #primary-link {background-image:linear-gradient(135deg,#654393,#2a1b44);border-color:#c1a1f3;border-radius:14px;padding:12px 18px;font-weight:bold;box-shadow:0 0 13px rgba(161,109,245,0.22);}" \
 "#signal-idle,#signal-https,#signal-warning,#signal-danger {font-size:10px;font-weight:bold;border-radius:5px;padding:4px 8px;background-color:#0c1826;border:1px solid #385468;color:#a5bbd1;} #signal-https {color:#8ef3ff;border-color:#3c7585;} #signal-warning {color:#ffd08a;border-color:#936f39;} #signal-danger {color:#ff9aa9;border-color:#9c4258;}" \
 "#aether-root #go-button {background-image:linear-gradient(135deg,#493263,#2b2041);border-color:#a283cc;color:#d9fbff;font-weight:bold;} #aether-root #go-button:hover {border-color:#d5b5ff;background-image:linear-gradient(135deg,#684797,#333758);}" \
 "#system-cell {background-image:linear-gradient(135deg,#101f31,#0b1524);border:1px solid #263e53;border-radius:4px;padding:10px 14px;}  #cell-label {font-size:10px;color:#8da9c0;font-weight:bold;} #cell-value {font-size:11px;color:#a0e9f5;font-weight:bold;} #core-display {background-color:transparent;} #hero-index {font-size:10px;color:#84e3ef;font-weight:bold;}" \
 "#aether-root #chatgpt-link {background-image:linear-gradient(135deg,#30264b,#151a35);border:1px solid #a88bd2;border-radius:14px;color:#f0e2ff;padding:12px 18px;font-weight:bold;} #aether-root #chatgpt-link:hover {border-color:#d5b5ff;background-image:linear-gradient(135deg,#6b4b96,#322443);}" \
 "#aether-header button {background-image:none;background-color:transparent;border:1px solid transparent;border-radius:4px;box-shadow:none;min-width:24px;min-height:24px;padding:1px 5px;}" \
 "#aether-header button:hover {background-image:none;background-color:#38294f;border-color:#655080;} #aether-header button:disabled {background-image:none;color:#787991;border-color:transparent;}" \
 "#aether-header button.titlebutton {border:0;border-radius:0;background-image:none;box-shadow:none;padding:1px 4px;min-width:24px;min-height:24px;} #aether-header button.titlebutton:hover {background-color:#38294f;} #aether-header button.titlebutton.close:hover {background-color:#a93450;}" \
 "#aether-header #go-button {color:#d9fbff;} #aether-header #chrome-menu {font-size:18px;}" \
 "#chrome-popover button {background-image:none;background-color:transparent;color:#e5dcfa;border:1px solid transparent;border-radius:4px;box-shadow:none;padding:5px 8px;min-height:24px;} #chrome-popover button:hover,#chrome-popover button:focus {background-color:#38294f;border-color:#655080;} #chrome-popover button:disabled {color:#787991;}" \
 "#aether-header {background-image:none;background-color:#171324;padding:0 4px;min-height:0;border-bottom:1px solid #423451;}" \
 "#aether-header button,#nav-bar button {background-image:none;background-color:transparent;color:#e5dcfa;border:1px solid transparent;border-radius:4px;box-shadow:none;text-shadow:none;min-width:24px;min-height:22px;padding:0 3px;margin:0;}" \
 "#aether-header button:hover,#nav-bar button:hover {background-image:none;background-color:#38294f;border-color:#655080;} #nav-bar button:disabled {color:#787991;background-color:transparent;border-color:transparent;}" \
 "#aether-header button.titlebutton {padding:0 2px;min-height:22px;min-width:22px;margin:0;} #aether-header button.titlebutton.close:hover {background-color:#a93450;}" \
 "#chrome-scroll,#chrome-tabs {background-color:transparent;border:0;padding:0;} #orbit-tab {background-color:#20192d;border:1px solid transparent;border-radius:4px;} #orbit-tab.selected {background-color:#3a2a51;border-bottom-color:#c2a4f4;}" \
 "#aether-header #tab-select {min-height:22px;padding:0 4px;} #aether-header #tab-close {min-width:17px;min-height:22px;padding:0 2px;font-size:13px;border-radius:4px;}" \
 "#aether-header #new-tab {min-height:22px;min-width:24px;padding:0;font-size:16px;} #nav-bar {background-color:#100e1a;border-bottom:1px solid #423451;padding:1px 5px;}" \
 "#orbit-address {min-height:22px;padding:1px 7px;border-radius:4px;} #nav-bar #chrome-menu,#nav-bar #dispatch-trigger {font-size:15px;}" \
 "#nav-bar #signal-idle,#nav-bar #signal-https,#nav-bar #signal-warning,#nav-bar #signal-danger {padding:1px 4px;border-radius:3px;font-size:10px;}" \
 "#aether-header.touch button,#nav-bar.touch button,#aether-header.touch #tab-select,#aether-header.touch #tab-close,#aether-header.touch #new-tab {min-height:38px;min-width:38px;} #nav-bar.touch #orbit-address {min-height:38px;}"
#endif
