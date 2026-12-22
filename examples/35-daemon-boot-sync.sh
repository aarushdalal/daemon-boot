#!/usr/bin/env bash
# Sync DaemonBoot UEFI theme colors & pre-rendered sprites on Omarchy theme/wallpaper change.
# Mirrors 25-sddm-wallpaper-sync.sh by reading settled colors.toml / MultiEnv colors.json
# and running synchronously under flock so the ESP never misses a theme switch.
set -euo pipefail

RENDER_SCRIPT="$HOME/Work/daemon-boot/scripts/daemon-boot-theme-render"
SYNC_BIN="/usr/local/bin/daemon-boot-sync-assets"
LOG_FILE="$HOME/.local/state/omarchy/daemon-boot-sync.log"
LOCK_FILE="${XDG_RUNTIME_DIR:-/tmp}/daemon-boot-theme-sync.lock"

[[ -x "$RENDER_SCRIPT" && -x "$SYNC_BIN" ]] || exit 0
sudo -n -l "$SYNC_BIN" /tmp >/dev/null 2>&1 || exit 0

COLORS_SRC=""
if [[ -f "$HOME/.local/state/omarchy/current/theme/colors.toml" ]]; then
  COLORS_SRC="$HOME/.local/state/omarchy/current/theme/colors.toml"
elif [[ -n "${1:-}" && -f "$HOME/.config/omarchy/themes/$1/colors.toml" ]]; then
  COLORS_SRC="$HOME/.config/omarchy/themes/$1/colors.toml"
elif [[ -f "/var/cache/multienv/colors.json" ]]; then
  COLORS_SRC="/var/cache/multienv/colors.json"
fi

[[ -n "$COLORS_SRC" ]] || exit 0

mkdir -p "$(dirname "$LOG_FILE")"
{
  exec 9>"$LOCK_FILE"
  flock -w 10 9
  printf '[%s] syncing from %s\n' "$(date -Iseconds)" "$COLORS_SRC"
  python3 "$RENDER_SCRIPT" --colors "$COLORS_SRC" --sync
  printf '[%s] sync ok\n' "$(date -Iseconds)"
} >>"$LOG_FILE" 2>&1 || {
  printf '[%s] sync failed (see above)\n' "$(date -Iseconds)" >>"$LOG_FILE"
  exit 0
}
