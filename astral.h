#ifndef SETH_ASTRAL_H
#define SETH_ASTRAL_H
/* Static GTK gradients and native controls. No animations, render loops or JavaScript. */
#define ASTRAL_CSS \
 "#astral-header {background-image:linear-gradient(110deg,#35204f,#17172e 50%,#18324d);color:#edf0ff;border:0;border-bottom:1px solid #5b4b77;box-shadow:none;padding:5px 12px;}" \
 "#astral-header .title {color:#edf0ff;font-weight:bold;font-size:13px;} #astral-header .subtitle {color:#d0b6ff;font-size:10px;}" \
 "#astral-root {background-color:#050711;color:#edf0ff;}" \
 "#nav-bar {background-image:linear-gradient(100deg,#2c1b43,#171b30,#18324d);padding:8px 12px 5px;}" \
 "#waypoint-bar {background-image:linear-gradient(100deg,#2c1b43,#171b30,#18324d);padding:2px 12px 7px;}" \
 "#astral-root button,#astral-header button {background-image:linear-gradient(135deg,#22243e,#131c30);color:#e5dcfa;border:1px solid #514765;border-radius:9px;box-shadow:none;text-shadow:none;padding:4px 10px;min-height:23px;}" \
 "#astral-root button:hover,#astral-header button:hover {background-image:linear-gradient(130deg,#4a3166,#243d57);border-color:#bca3f9;}" \
 "#astral-root button:active {background-color:#4a386c;} #astral-root button:disabled {background-image:none;background-color:#151827;color:#787991;border-color:#292d42;}" \
 "#astral-root button:focus {border-color:#d0b6ff;}" \
 "#orbit-address {background-image:none;background-color:#090d1b;color:#edf0ff;border:1px solid #695583;border-radius:18px;box-shadow:none;caret-color:#d9c4ff;padding:6px 15px;}" \
 "#orbit-address:focus {border-color:#d0b6ff;box-shadow:0 0 0 1px #6b548e;} #orbit-address selection {background-color:#65498b;color:white;}" \
 "#status {color:#bdc2dc;font-size:11px;padding:3px;}" \
 "#orbit-notebook {background-color:#050711;border:0;} #orbit-notebook > header {background-image:linear-gradient(100deg,#281a3d,#11182c 55%,#142b41);border:0;border-bottom:1px solid #5a4874;padding:5px 10px 4px;}" \
 "#orbit-notebook > header > tabs > tab {background-image:linear-gradient(135deg,#1e2038,#0d1528);color:#adb6d3;border:1px solid #393c59;border-radius:12px;padding:6px 8px;margin:0 4px 0 0;box-shadow:none;min-height:27px;}" \
 "#orbit-notebook > header > tabs > tab:hover {background-image:linear-gradient(135deg,#35264b,#203650);border-color:#8270a7;}" \
 "#orbit-notebook > header > tabs > tab:checked {background-image:linear-gradient(110deg,#4a2d66,#253d5a);color:#fff2ff;border:1px solid #c2a4ff;border-bottom:2px solid #d0b6ff;box-shadow:inset 0 1px #8c74af;}" \
 "#tab-blank {color:#d0b6ff;font-size:15px;} #tab-live {color:#a6e5d4;font-size:12px;} #tab-dormant {color:#a3a9ce;font-size:14px;} #orbit-tab label {color:inherit;}" \
 "#astral-root #tab-close {background-image:none;background-color:transparent;color:#c7b9e0;border:1px solid transparent;border-radius:12px;min-width:21px;min-height:21px;padding:0;font-size:16px;}" \
 "#astral-root #tab-close:hover {background-color:#583d70;color:white;border-color:#8065a2;}" \
 "#tab-actions {padding:0 2px 0 8px;} #tab-count {font-size:10px;color:#aeb9d4;} #astral-root #new-tab {border-radius:16px;min-width:29px;min-height:29px;padding:0;font-size:20px;color:#e8d6ff;}" \
 "#orbit-notebook > stack {background-color:#050711;border:0;}" \
 "#workspace {background-image:radial-gradient(circle at center,rgba(226,219,255,0.65) 0px,rgba(226,219,255,0.65) 0.7px,transparent 1.5px),radial-gradient(circle at center,rgba(168,199,255,0.42) 0px,rgba(168,199,255,0.42) 0.5px,transparent 1.2px),radial-gradient(ellipse at 10% 8%,#35204f 0%,transparent 65%),radial-gradient(ellipse at 88% 20%,#18324d 0%,transparent 70%);background-color:#050711;background-size:173px 191px,251px 233px,100% 100%,100% 100%;background-position:23px 13px,64px 39px,center,center;background-repeat:repeat,repeat,no-repeat,no-repeat;color:#edf0ff;}" \
 "#home-panel {padding:24px;} #dormant-panel {padding:26px;border:1px solid #4c4166;border-radius:18px;background-image:linear-gradient(135deg,#202039,#0b1020);}" \
 "#home-brand {font-size:11px;font-weight:bold;color:#edf0ff;border-bottom:1px solid #52476d;padding-bottom:12px;} #kicker {font-size:10px;font-weight:bold;color:#d0b6ff;}" \
 "#hero {font-size:49px;font-weight:normal;color:#edf0ff;} #home-copy {font-size:13px;color:#aeb9d4;} #workspace-footer {font-size:10px;color:#a8a3c7;border-top:1px solid #52476d;padding-top:12px;}" \
 "#home-orb {background-image:radial-gradient(circle,#fff 0%,#e3c9ff 4%,#a07ce5 10%,#51438b 23%,#171c38 49%,#070a18 70%);border:1px solid #a69bd5;border-radius:100px;box-shadow:0 0 24px #49356b;color:#f1e7ff;font-size:30px;}" \
 "#astral-root #primary-link {background-image:linear-gradient(135deg,#473060,#18324d);border-color:#9e83d1;padding:10px 18px;font-weight:bold;}"
#endif
