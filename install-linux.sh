#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
[[ $EUID != 0 ]] || { echo 'Run as your regular desktop user, not root.'; exit 1; }
if ! command -v xvfb-run >/dev/null || ! command -v Xvfb >/dev/null || ! command -v xauth >/dev/null || ! command -v curl >/dev/null || ! command -v python3 >/dev/null || ! command -v cc >/dev/null || ! command -v make >/dev/null || ! command -v pkg-config >/dev/null || ! pkg-config --exists gtk+-3.0 || ! dpkg-query -W -f='${Status}' libwebkit2gtk-4.1-0 2>/dev/null | grep -q 'install ok installed'; then
  sudo apt-get update
  sudo apt-get install -y build-essential pkg-config python3 curl libgtk-3-dev libwebkit2gtk-4.1-0 xvfb xauth
fi
printf '%s  %s\n' 'e4b9a2e0a1cb157eef254d0811d263563e38910d39d8f21a437cdc1e305881d0' assets/aether-64.png | sha256sum --check --status
make clean
make core-test render-test all
python3 -m unittest -v test_update_aether test_launcher test_preview_channel test_managed_activation test_calibration test_managed_bundle test_photon_diagnostics
if [[ -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
  G_DEBUG=fatal-warnings ./aether --self-test-ui
  G_DEBUG=fatal-warnings ./aether --private --self-test-ui
fi
# Keep the existing browsing profile. Install only the app and its updater here.
umask 077
root="$HOME/.local/share/aether"
mkdir -p "$root" "$HOME/.local/bin" "$HOME/.local/share/applications"
[[ ! -L "$root" && -d "$root" && -O "$root" ]] || { echo 'Unsafe application directory.'; exit 1; }
chmod 700 "$root"
tmp=$(mktemp "$root/.aether.XXXXXX")
trap 'rm -f -- "$tmp"' EXIT
install -m 700 aether "$tmp"
mv -fT -- "$tmp" "$root/aether"
install -m 644 assets/aether-64.png "$root/aether-64.png"
install -d -m 700 "$root/peer"
install -m 600 tools/peer/peer_chat.py tools/peer/omnilink.py "$root/peer/"
install -m 600 update_aether.py preview_channel.py managed_activation.py README.md "$root/"
mkdir -p "$root/tools"
install -m 600 tools/calibrate.py tools/competitive.py tools/conversation-fixture.html tools/photon_diagnostics.py "$root/tools/"
cat > "$HOME/.local/bin/aether" <<'LAUNCH'
#!/usr/bin/env bash
root="$HOME/.local/share/aether"
case "${1:-}" in
  --media-diagnostics) [[ $# == 1 ]] || exit 2; exec python3 "$root/tools/photon_diagnostics.py";;
  --calibrate-text|--calibration-status|--calibrated-launch)
    mode="$1"; shift
    [[ ! -e "$root/activation-journal.json" && ! -L "$root/activation-journal.json" ]] || exit 1
    case "$mode" in --calibrate-text) op=calibrate;; --calibration-status) op=status;; *) op=launch;; esac
    exec python3 "$root/tools/calibrate.py" --binary "$root/aether" --receipt "$root/calibration.json" --report "$root/calibration-results.json" "$op" "$@" ;;
  --update-channel) [[ $# == 2 ]] || exit 2; exec python3 "$root/update_aether.py" --channel "$2";;
  --update-status) [[ $# == 1 ]] || exit 2; exec python3 "$root/update_aether.py" --status;;
  --apply-staged) [[ $# == 1 ]] || exit 2; exec python3 "$root/update_aether.py" --apply-staged;;
  --recover-update) [[ $# == 1 ]] || exit 2; exec python3 "$root/update_aether.py" --recover-only;;
esac
if [[ -e "$root/activation-journal.json" || -L "$root/activation-journal.json" ]]; then
  echo 'Interrupted Aether update. Close all Aether windows and run aether --recover-update.' >&2
  exit 1
fi
private=0
for arg in "$@"; do
  case "$arg" in --private|--version|--help|--self-test-ui) private=1;; esac
done
if [[ "$private" == 0 && -f "$root/update_aether.py" ]]; then
  # Launch immediately; one bounded, lock-protected updater may stage the next launch.
  # Its daily interval prevents repeated network requests. Linux rename preserves a running inode.
  timeout --kill-after=2s 150s python3 "$root/update_aether.py" </dev/null >/dev/null 2>&1 &
fi
exec "$root/aether" "$@"
LAUNCH
chmod 755 "$HOME/.local/bin/aether"
# Preserve the older desktop entry identifier for existing pinned launchers.
cat > "$HOME/.local/share/applications/io.github.reblebro.SethBrowserV02.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Aether
Comment=Browse the internet without bloat
Exec="$HOME/.local/bin/aether"
Icon=$root/aether-64.png
StartupWMClass=io.github.reblebro.SethBrowserV02
Terminal=false
Categories=Network;WebBrowser;
Actions=Private;Software;

[Desktop Action Private]
Name=Private session
Exec="$HOME/.local/bin/aether" --private

[Desktop Action Software]
Name=Software compositing (experimental)
Exec="$HOME/.local/bin/aether" --software-rendering
DESKTOP
printf '\nAether installed. Existing profile preserved. Stable updates checked asynchronously on normal launches.\nLaunch: ~/.local/bin/aether\n'
