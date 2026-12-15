#!/usr/bin/env bash
set -euo pipefail
umask 077
src="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
commit="$(git -C "$src" rev-parse HEAD)"
mode="${2:-}"
if [[ -n "$mode" && "$mode" != "--install-only" ]]; then exit 2; fi
if [[ ${1:-} != "$commit" || ! "$commit" =~ ^[a-f0-9]{40}$ ]]; then
  echo 'Expected the exact Fleet preview commit; not installing.' >&2
  exit 2
fi
if [[ -n "$(git -C "$src" status --porcelain --untracked-files=no)" ]]; then
  echo 'Tracked sources are modified; not installing.' >&2
  exit 2
fi
if ! command -v cc >/dev/null || ! command -v make >/dev/null || ! command -v pkg-config >/dev/null ||
   ! pkg-config --exists gtk+-3.0 || ! ldconfig -p | grep -F 'libwebkit2gtk-4.1.so.0' >/dev/null; then
  printf '%s\n' 'Missing build/runtime dependencies. Install, then repeat:' \
    'sudo apt install build-essential pkg-config libgtk-3-dev libwebkit2gtk-4.1-0' >&2
  exit 3
fi
[[ $(git -C "$src" hash-object assets/aether-fleet.png) == 54b7a1760ef0ae4cb85e2b669d920ce3e5250517 ]] || { echo "Fleet artwork integrity check failed." >&2; exit 1; }
make -C "$src" all
base="${XDG_DATA_HOME:-$HOME/.local/share}/aether-fleet-preview"
slot="$base/$commit"
mkdir -p "$slot" "$HOME/.local/bin"
binary_tmp="$(mktemp "$slot/.aether.XXXXXX")"
trap 'rm -f -- "$binary_tmp"' EXIT
install -m 0755 "$src/aether" "$binary_tmp"
mv -fT -- "$binary_tmp" "$slot/aether"
trap - EXIT
install -m 0644 "$src/assets/aether-fleet.png" "$slot/aether-fleet.png"
install -m 0644 "$src/tools/fleet-pop-trace.py" "$slot/fleet-pop-trace.py"
install -m 0644 "$src/tools/fleet-rolling.py" "$slot/fleet-rolling.py"
install -d -m 700 "$slot/peer"
install -m 600 "$src/tools/peer/peer_chat.py" "$src/tools/peer/omnilink.py" "$slot/peer/"
launcher="$(mktemp "$HOME/.local/bin/.aether-fleet.XXXXXX")"
trap 'rm -f -- "$launcher"' EXIT
printf '#!/usr/bin/env bash\nexec python3 %q %q %q "$@"\n' "$slot/fleet-rolling.py" "$slot/aether" "$commit" > "$launcher"
chmod 0755 "$launcher"
mv -fT -- "$launcher" "$HOME/.local/bin/aether-fleet"
trap - EXIT
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$apps"
desktop_tmp="$(mktemp "$apps/.aether-fleet.XXXXXX.desktop")"
trap 'rm -f -- "$desktop_tmp"' EXIT
python3 - "$desktop_tmp" "$HOME/.local/bin/aether-fleet" "$slot/aether-fleet.png" <<'PY'
from pathlib import Path
import sys
target, launcher, icon = sys.argv[1:]
if any(ord(c) < 32 for c in launcher + icon):
    raise SystemExit("Unsupported control character in launcher path")
cmd = '"' + ''.join((chr(92) if c in ('"', chr(92), chr(96), '$') else '') + c for c in launcher) + '"'
cmd = cmd.replace(chr(92), chr(92) * 2).replace('%', '%%')
icon = icon.replace(chr(92), chr(92) * 2)
Path(target).write_text(
    "[Desktop Entry]\nType=Application\nName=Aether Fleet\n"
    "Comment=Open the Aether Fleet preview\n"
    f"Exec={cmd}\n"
    f"Icon={icon}\nTerminal=false\nCategories=Network;WebBrowser;\n"
    "StartupWMClass=io.github.reblebro.AetherFleet\n",
    encoding="utf-8",
)
PY
chmod 0644 "$desktop_tmp"
mv -fT -- "$desktop_tmp" "$apps/io.github.reblebro.AetherFleet.desktop"
# Preserve an old desktop shortcut for existing pins, but do not make a second search hit.
desktop_tmp="$(mktemp "$apps/.aether-fleet.XXXXXX.desktop")"
sed '/^\[Desktop Entry\]$/a NoDisplay=true' "$apps/io.github.reblebro.AetherFleet.desktop" > "$desktop_tmp"
chmod 0644 "$desktop_tmp"
mv -fT -- "$desktop_tmp" "$apps/aether-fleet.desktop"
trap - EXIT
printf '%s\n' "Installed Aether Fleet in your app menu."
if [[ "$mode" == "--install-only" ]]; then exit 0; fi
mkdir -p "$HOME/Downloads"
report="$HOME/Downloads/Aether-Fleet-Trace-$(date -u +%Y%m%dT%H%M%SZ)-$$.jsonl"
printf 'Fleet preview installed separately. Report: %s\n' "$report"
printf 'Test Workers and Fleet, then close Aether normally to finish.\n'
exec python3 "$slot/fleet-pop-trace.py" --binary "$slot/aether" --commit "$commit" --report "$report"
