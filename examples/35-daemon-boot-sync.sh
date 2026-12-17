#!/usr/bin/env bash
# Sync DaemonBoot UEFI theme colors & pre-rendered sprites on Omarchy theme change.
set -euo pipefail

RENDER_SCRIPT="$HOME/Work/daemon-boot/scripts/daemon-boot-theme-render"
SYNC_BIN="/usr/local/bin/daemon-boot-sync-assets"

[[ -x "$RENDER_SCRIPT" && -x "$SYNC_BIN" ]] || exit 0
sudo -n -l "$SYNC_BIN" /tmp >/dev/null 2>&1 || exit 0

(
  exec 9>"${XDG_RUNTIME_DIR:-/tmp}/daemon-boot-theme-sync.lock"
  flock 9
  python3 "$RENDER_SCRIPT" --sync >/dev/null 2>&1 || true
) </dev/null >/dev/null 2>&1 &
