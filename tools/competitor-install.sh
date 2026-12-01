#!/usr/bin/env bash
# Only on disposable CI hosts. Signed APT repositories, no security overrides.
set -euo pipefail
case "$1" in
 Firefox) command -v firefox ;;
 Chrome) command -v google-chrome || command -v google-chrome-stable ;;
 Edge)
  curl -fsSL --retry 2 https://packages.microsoft.com/keys/microsoft.asc | gpg --dearmor > /tmp/edge-key.gpg
  sudo install -m 644 /tmp/edge-key.gpg /usr/share/keyrings/aether-edge.gpg
  echo 'deb [arch=amd64 signed-by=/usr/share/keyrings/aether-edge.gpg] https://packages.microsoft.com/repos/edge stable main' | sudo tee /etc/apt/sources.list.d/aether-edge.list
  sudo apt-get update
  sudo DEBIAN_FRONTEND=noninteractive apt-get install -y microsoft-edge-stable ;;
 'Opera GX')
  curl -fsSL --retry 2 https://deb.opera.com/archive.key | gpg --dearmor > /tmp/opera-key.gpg
  sudo install -m 644 /tmp/opera-key.gpg /usr/share/keyrings/aether-opera.gpg
  echo 'deb [arch=amd64 signed-by=/usr/share/keyrings/aether-opera.gpg] https://deb.opera.com/opera-gx-stable/ stable non-free' | sudo tee /etc/apt/sources.list.d/aether-opera.list
  sudo apt-get update
  sudo DEBIAN_FRONTEND=noninteractive apt-get install -y opera-gx-stable ;;
 Brave)
  curl -fsSL --retry 2 https://brave-browser-apt-release.s3.brave.com/brave-browser-archive-keyring.gpg -o /tmp/brave-key.gpg
  sudo install -m 644 /tmp/brave-key.gpg /usr/share/keyrings/brave-browser-archive-keyring.gpg
  echo 'deb [arch=amd64 signed-by=/usr/share/keyrings/brave-browser-archive-keyring.gpg] https://brave-browser-apt-release.s3.brave.com/ stable main' | sudo tee /etc/apt/sources.list.d/aether-brave.list
  sudo apt-get update
  sudo DEBIAN_FRONTEND=noninteractive apt-get install -y brave-browser ;;
 *) exit 2 ;;
esac
