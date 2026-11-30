#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
[[ $EUID != 0 ]] || { echo 'Run as your regular desktop user, not root.'; exit 1; }
if ! command -v cc >/dev/null || ! command -v make >/dev/null || ! command -v pkg-config >/dev/null || ! pkg-config --exists gtk+-3.0 || ! dpkg-query -W -f='${Status}' libwebkit2gtk-4.1-0 2>/dev/null | grep -q 'install ok installed'; then
  sudo apt-get update
  sudo apt-get install -y build-essential pkg-config libgtk-3-dev libwebkit2gtk-4.1-0
fi
make clean
make core-test all
if [[ -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
  G_DEBUG=fatal-warnings ./aether --self-test-ui
  G_DEBUG=fatal-warnings ./aether --private --self-test-ui
fi
# Keep the v0.2 storage paths and launcher compatible; do not migrate private data.
root="$HOME/.local/share/seth-browser-v0.2"
mkdir -p "$root" "$HOME/.local/bin" "$HOME/.local/share/applications"
tmp=$(mktemp "$root/.aether.XXXXXX")
trap 'rm -f -- "$tmp"' EXIT
install -m 755 aether "$tmp"
mv -f -- "$tmp" "$root/seth-browser"
install -m 644 benchmark.py README.md "$root/"
cat > "$HOME/.local/bin/aether" <<'LAUNCH'
#!/usr/bin/env bash
exec "$HOME/.local/share/seth-browser-v0.2/seth-browser" "$@"
LAUNCH
chmod 755 "$HOME/.local/bin/aether"
cat > "$HOME/.local/share/applications/io.github.reblebro.SethBrowserV02.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Aether
Comment=Browse the internet without bloat
Exec="$HOME/.local/bin/aether"
Icon=web-browser
Terminal=false
Categories=Network;WebBrowser;
Actions=Private;

[Desktop Action Private]
Name=Private session
Exec="$HOME/.local/bin/aether" --private
DESKTOP
printf '\nAether installed. Existing v0.2 profile preserved.\nLaunch: ~/.local/bin/aether\n'
