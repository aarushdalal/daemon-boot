# DaemonBoot

**A theme-synced, Secure-Boot-ready, 60 FPS graphical UEFI boot selector for DaemonOS / Omarchy & Windows.**

Built in freestanding C11 (`clang` + `lld-link`, ~20 KB PE32+ EFI binary) with zero external UEFI SDK dependencies, **DaemonBoot** sits cleanly in front of `systemd-boot` and Windows Boot Manager on a pure `#000000` OLED black canvas—automatically matching both logos, labels, and accents to your active Omarchy desktop theme.

![DaemonBoot QEMU Demo — Windows Highlighted](docs/screenshots/qemu-active-windows.png)

---

## Demo Screenshots (Captured in QEMU + OVMF)

| Default Selection (`DAEMON OS`) | Active Theme (`WINDOWS 11`) | `osaka-jade` Theme Sync |
| :---: | :---: | :---: |
| ![DaemonOS Selected](docs/screenshots/qemu-active-daemon.png) | ![Windows Selected](docs/screenshots/qemu-active-windows.png) | ![Osaka Jade Theme](docs/screenshots/qemu-osaka-jade-windows.png) |

---

## Features

- **Animated 60 FPS Graphical UI**: Smooth cubic ease-out sliding selection card, radial accent glow, bottom pill stretch, and active logo scale/opacity transitions over double-buffered UEFI GOP (`EfiBltBufferToVideo`) on pure `#000000` black.
- **Automatic Omarchy Theme Sync**:
  - Hooks into `omarchy-theme-set` (`theme-set.d/35-daemon-boot-sync.sh`) and reads `~/.local/state/omarchy/current/theme/colors.toml`.
  - Pre-renders anti-aliased multi-color SVG artwork into lightweight `DBGR` BGRA sprites:
    - **DaemonOS Logo**: 3 harmonious colors (`foreground`, `accent`, `secondary` hue) from the active theme + visible **`DAEMON OS`** label.
    - **Windows Logo**: 4-pane SVG dynamically tinted with active theme colors (never stuck in static blue) + visible **`WINDOWS 11`** label (override anytime via `WIN_LABEL` / `DAEMON_BOOT_WIN_LABEL` or `-DDAEMON_BOOT_WIN_LABEL='\"...\"'`).
  - Atomically installs assets to `/boot/EFI/daemon-boot/` via a strictly validated root helper (`daemon-boot-sync-assets`) with a narrow `/etc/sudoers.d/daemon-boot-theme` grant.
- **Direct OS Chainloading (Zero Text Menu Flash)**:
  - **DaemonOS**: Clears stale `LoaderConfigTimeoutOneShot`, sets volatile `LoaderConfigTimeout="menu-disabled"` (`systemd-boot 262.2` compatibility), and chainloads `\EFI\systemd\systemd-bootx64.efi` directly into your signed kernel/UKI and LUKS unlock splash.
  - **Windows**: Automatically scans all UEFI `EFI_SIMPLE_FILE_SYSTEM_PROTOCOL` volumes to locate and chainload `\EFI\Microsoft\Boot\bootmgfw.efi` even when Windows lives on a separate EFI partition.
  - **On-Demand Snapshots**: Press **`S`** to force `systemd-boot` into snapshot recovery mode (`LoaderConfigTimeoutOneShot="menu-force"`) without cluttering normal boots.
- **Auto-Boot Countdown**: 4-second animated progress bar auto-boots DaemonOS by default and pauses immediately on the first arrow key press.
- **UEFI Secure Boot Ready**: Compiles to a clean PE32+ EFI executable compatible with `sbsign`/`sbverify` and `sbctl`, coexisting with Omarchy's Root CA (`omarchy-boot-secure`) and Microsoft UEFI keys.

---

## Keyboard Controls

| Key | Action |
| :--- | :--- |
| **`←`** / **`→`** (or `H` / `L`, `Tab`) | Animate selection between **DaemonOS** and **Windows** (pauses auto-boot) |
| **`Enter`** / **`Space`** | Boot the selected OS immediately |
| **`S`** / **`↓`** | Open `systemd-boot` Btrfs snapshot recovery menu (`menu-force`) |
| **`F`** / **`Esc`** | Reboot directly into UEFI Firmware Settings |

---

## Architecture

```mermaid
flowchart LR
    UEFI["UEFI Firmware (Secure Boot ON)"] --> DB["daemon-bootx64.efi\n(#000000 GOP Canvas, 60 FPS)"]
    DB -- "Auto-boot / Enter on DaemonOS" --> SB["systemd-bootx64.efi\n(LoaderConfigTimeout=menu-disabled)"]
    DB -- "Press S" --> SBS["systemd-bootx64.efi\n(LoaderConfigTimeoutOneShot=menu-force)"]
    DB -- "Enter on Windows" --> WIN["\\EFI\\Microsoft\\Boot\\bootmgfw.efi\n(Multi-ESP Scan)"]
    THEME["omarchy-theme-set\n(colors.toml)"] -- "theme-set.d hook" --> RENDER["daemon-boot-theme-render\n-> daemon-boot-sync-assets"]
    RENDER -- "/boot/EFI/daemon-boot/*.bgra + theme.cfg" --> DB
```

---

## Requirements

- **Build**: `clang`, `lld` (`lld-link`), `make`, `python3`, `python-pillow`, `resvg` (or `rsvg-convert` / `imagemagick`)
- **QEMU Preview**: `qemu-base`, `edk2-ovmf`
- **Secure Boot & Install**: `sbctl`, `sbsigntools` (`sbsign` / `sbverify`), `efibootmgr`

---

## Quick Start

### 1. Build & Run Tests
```bash
make
make test
```

### 2. Preview Safely in QEMU + OVMF
```bash
./scripts/test-qemu.sh
```

### 3. Install Theme Sync Hook & Trial Boot (`BootNext`)
```bash
cp examples/35-daemon-boot-sync.sh ~/.config/omarchy/hooks/theme-set.d/35-daemon-boot-sync.sh
chmod +x ~/.config/omarchy/hooks/theme-set.d/35-daemon-boot-sync.sh

# Installs /usr/local/bin/daemon-boot-sync-assets, syncs active theme, and arms 1 safe trial reboot
sudo ./scripts/daemon-boot-install --install-sync --install --trial
```

### 4. Enable UEFI Secure Boot & Promote Boot Entry
1. *(If dual-booting Windows with BitLocker)* Save your 48-digit recovery key and suspend BitLocker (`manage-bde -protectors -disable C: -RebootCount 0`).
2. Enter UEFI Firmware Settings (`systemctl reboot --firmware-setup`) and clear Secure Boot keys (**Setup Mode**), keeping TPM 2.0 & IOMMU enabled.
3. Boot back into Linux and run:
   ```bash
   sudo ./scripts/daemon-boot-install --setup-secure-boot
   ```
4. Re-enable Secure Boot in UEFI Settings if prompted, then verify with `bootctl status` and `sudo omarchy-boot-secure status`.

---

## Project Structure

```
daemon-boot/
├── assets/
│   ├── daemon-os-logo.svg.tpl     # 3-color DaemonOS SVG template
│   └── windows-logo.svg.tpl       # 4-pane theme-tinted Windows SVG template
├── docs/screenshots/              # Live QEMU + OVMF screenshots
├── examples/
│   └── 35-daemon-boot-sync.sh     # Omarchy theme-set.d hook
├── scripts/
│   ├── daemon-boot-install        # ESP installer, sbsign signer, Secure Boot & BootOrder manager
│   ├── daemon-boot-sync-assets    # Root-validated atomic ESP asset writer
│   ├── daemon-boot-theme-render   # colors.toml -> DBGR BGRA sprite & theme.cfg generator
│   └── test-qemu.sh               # Virtual FAT32 ESP + OVMF runner
├── src/
│   ├── chainload.c                # systemd-boot & multi-ESP Windows chainloader
│   ├── efi.h                      # Minimal freestanding UEFI 2.x ABI headers
│   ├── main.c                     # GOP setup, input loop & frame pacing
│   ├── render.c                   # Double-buffered 60 FPS compositor & easing engine
│   └── render.h
├── tests/
│   ├── render_preview.c           # Native host framebuffer test harness
│   └── test_daemon_boot.py        # Build, signing, renderer & validation test suite
└── Makefile
```

## License

[MIT](LICENSE)
