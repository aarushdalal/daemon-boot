#!/usr/bin/env bash
# Notify the user after login if a BIOS update disabled Secure Boot or reset BootOrder.
set -euo pipefail

if [[ -f /run/daemon-boot-secureboot-disabled ]]; then
  if command -v notify-send >/dev/null 2>&1; then
    notify-send -a "DaemonBoot" -u critical \
      "Secure Boot Is Disabled" \
      "A BIOS update likely turned Secure Boot off. Your keys are intact — reboot to UEFI (F10) and enable Secure Boot." || true
  fi
fi
