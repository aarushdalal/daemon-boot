#!/usr/bin/env bash
# Re-verify DaemonBoot after Omarchy updates (safe no-op inside Btrfs snapshots).
set -euo pipefail

if grep -q 'rootflags=subvol=@/\.snapshots/' /proc/cmdline 2>/dev/null; then
  exit 0
fi

GUARD_BIN="/usr/local/bin/daemon-boot-guard"
INSTALL_SCRIPT="$HOME/Work/daemon-boot/scripts/daemon-boot-install"

if [[ -x $GUARD_BIN ]]; then
  sudo -n "$GUARD_BIN" >/dev/null 2>&1 || true
elif [[ -x $INSTALL_SCRIPT ]] && command -v notify-send >/dev/null 2>&1; then
  notify-send -a "DaemonBoot" -u normal \
    "DaemonBoot Guard Not Installed" \
    "Run: sudo ~/Work/daemon-boot/scripts/daemon-boot-install --install-guard" || true
fi
