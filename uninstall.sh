#!/usr/bin/env bash
# Safe uninstaller for DaemonBoot theme-sync hook & staged user artifacts.
# Does NOT modify /boot/EFI or UEFI boot order unless you explicitly remove entries.
set -euo pipefail

DRY_RUN=0
if [[ "${1:-}" == "--dry-run" || "${1:-}" == "-n" ]]; then
  DRY_RUN=1
fi

run_rm() {
  local target="$1"
  if [[ -e "$target" || -L "$target" ]]; then
    if (( DRY_RUN )); then
      echo "[DRY-RUN] would remove: $target"
    else
      rm -rf "$target"
      echo "removed: $target"
    fi
  else
    echo "absent:  $target"
  fi
}

run_rm "$HOME/.config/omarchy/hooks/theme-set.d/35-daemon-boot-sync.sh"
run_rm "$HOME/.local/state/omarchy/daemon-boot-sync.log"

echo ""
echo "System/EFI rollback (manual, requires sudo):"
echo "  1. Restore original boot order with: efibootmgr"
echo "  2. Remove /usr/local/bin/daemon-boot-sync-assets and /etc/sudoers.d/daemon-boot-theme if desired"
echo "  3. Optionally remove /boot/EFI/daemon-boot/ after verifying systemd-boot boots cleanly"
