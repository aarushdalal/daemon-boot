#!/usr/bin/env bash
# Zero-risk QEMU + OVMF graphical boot simulation for DaemonBoot.
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
EFI_BIN="$PROJECT_ROOT/build/daemon-bootx64.efi"
RENDER_SCRIPT="$SCRIPT_DIR/daemon-boot-theme-render"

command -v qemu-system-x86_64 >/dev/null || {
  echo "qemu-system-x86_64 not found. Install with: sudo pacman -S --needed qemu-base edk2-ovmf" >&2
  exit 1
}

OVMF_CODE=""
OVMF_VARS=""
for c in /usr/share/edk2/x64/OVMF_CODE.4m.fd /usr/share/edk2-ovmf/x64/OVMF_CODE.4m.fd /usr/share/ovmf/x64/OVMF_CODE.4m.fd /usr/share/edk2/x64/OVMF_CODE.fd; do
  if [[ -f $c ]]; then
    OVMF_CODE="$c"
    OVMF_VARS="${c/CODE/VARS}"
    break
  fi
done
[[ -n $OVMF_CODE && -f $OVMF_VARS ]] || {
  echo "OVMF firmware not found. Install with: sudo pacman -S --needed edk2-ovmf" >&2
  exit 1
}
[[ -f $EFI_BIN ]] || (cd "$PROJECT_ROOT" && make)

WORK=$(mktemp -d /tmp/daemon-boot-qemu.XXXXXX)
trap 'rm -rf "$WORK"' EXIT

ESP="$WORK/esp"
mkdir -p "$ESP/EFI/BOOT" "$ESP/EFI/daemon-boot" "$ESP/EFI/systemd" "$ESP/EFI/Microsoft/Boot"
cp "$EFI_BIN" "$ESP/EFI/BOOT/BOOTX64.EFI"
cp "$EFI_BIN" "$ESP/EFI/daemon-boot/daemon-bootx64.efi"

# Render active theme assets into virtual ESP
COLORS="${1:-$HOME/.local/state/omarchy/current/theme/colors.toml}"
python3 "$RENDER_SCRIPT" --colors "$COLORS" --out-dir "$ESP/EFI/daemon-boot"

cp "$OVMF_VARS" "$WORK/OVMF_VARS.fd"

echo "Launching QEMU OVMF test (close QEMU window or press Ctrl+C to stop)..."
qemu-system-x86_64 \
  -machine q35 \
  -m 512M \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
  -drive if=pflash,format=raw,file="$WORK/OVMF_VARS.fd" \
  -drive format=raw,file=fat:rw:"$ESP" \
  -vga std \
  -net none
