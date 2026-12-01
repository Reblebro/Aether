# Modern hosted Linux sandbox probe

This isolated research branch descends from v0.3.4 candidate 6aa7fa4561f944a564084b9c333dac442f221b36. It cannot publish a preview. Ubuntu 22.04 remains the verified runtime gate pending evidence.

Run the real fixture on stock GitHub-hosted Ubuntu 24.04 and 26.04. Record package versions, namespace restriction state, loaded AppArmor profiles, kernel logs on failure, and the mandatory Bubblewrap loopback preflight. No custom AppArmor allow rules, global sysctl writes, root browser execution, or disabled WebKit sandbox. A preflight failure is an infrastructure block, not a browser pass. A live-fixture failure after successful preflight still blocks adoption.

GitHub runner retirement notice: https://github.com/actions/runner-images/issues/14254 (Ubuntu 22.04 retirement April 17, 2027). If either modern image actually passes, rerun the live and benchmark gates on that image before changing the release workflow. If both fail, preserve logs and investigate supported distro Bubblewrap/AppArmor package integration or an authorized isolated host. Do not relax host security to force CI green.

No claim of modern runner compatibility until the matrix finishes. Continue from the candidate branch for product changes; this probe is intentionally separate to avoid re-running or overwriting preview publication for the same version.
