#include "efi.h"
#include "render.h"

/* MSVC/Windows PE ABI float symbol required in freestanding mode */
int _fltused = 1;

EFI_STATUS uefi_read_file(EFI_BOOT_SERVICES *BS, EFI_HANDLE dev_handle, const CHAR16 *path,
                          UINT8 **out_buf, UINT32 *out_len);
EFI_STATUS uefi_launch_daemonos(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *ST,
                                EFI_HANDLE self_dev, int show_snapshots);
EFI_STATUS uefi_launch_windows(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *ST, EFI_HANDLE self_dev);
void uefi_reboot_to_firmware(EFI_SYSTEM_TABLE *ST);

static void copy_ascii(char *dst, const char *src, UINTN max_len) {
    UINTN i = 0;
    while (src[i] && i + 1 < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void select_best_gop_mode(EFI_GRAPHICS_OUTPUT_PROTOCOL *gop) {
    UINT32 best_mode = gop->Mode->Mode;
    UINT64 best_pixels = 0;
    if (gop->Mode && gop->Mode->Info) {
        best_pixels = (UINT64)gop->Mode->Info->HorizontalResolution * gop->Mode->Info->VerticalResolution;
    }

    for (UINT32 m = 0; m < gop->Mode->MaxMode; m++) {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
        UINTN sz = 0;
        if (EFI_ERROR(gop->QueryMode(gop, m, &sz, &info)) || !info) continue;
        if (info->PixelFormat != PixelRedGreenBlueReserved8BitPerColor &&
            info->PixelFormat != PixelBlueGreenRedReserved8BitPerColor &&
            info->PixelFormat != PixelBltOnly) {
            continue;
        }
        UINT64 px = (UINT64)info->HorizontalResolution * info->VerticalResolution;
        if (info->HorizontalResolution == 1920u && info->VerticalResolution == 1080u) {
            best_mode = m;
            break;
        }
        if (px > best_pixels) {
            best_pixels = px;
            best_mode = m;
        }
    }
    if (best_mode != gop->Mode->Mode) {
        gop->SetMode(gop, best_mode);
    }
}

static void load_assets(EFI_BOOT_SERVICES *BS, EFI_HANDLE dev_handle, UiState *ui) {
    UINT8 *buf = NULL;
    UINT32 len = 0;

    if (!EFI_ERROR(uefi_read_file(BS, dev_handle, u"\\EFI\\daemon-boot\\theme.cfg", &buf, &len))) {
        ui_parse_theme_cfg(&ui->cfg, (const char *)buf, len);
        BS->FreePool(buf);
    }
    if (!EFI_ERROR(uefi_read_file(BS, dev_handle, u"\\EFI\\daemon-boot\\daemon_logo.bgra", &buf, &len))) {
        if (!ui_load_sprite_memory(&ui->daemon_logo, buf, len)) BS->FreePool(buf);
    }
    if (!EFI_ERROR(uefi_read_file(BS, dev_handle, u"\\EFI\\daemon-boot\\windows_logo.bgra", &buf, &len))) {
        if (!ui_load_sprite_memory(&ui->windows_logo, buf, len)) BS->FreePool(buf);
    }
    if (!EFI_ERROR(uefi_read_file(BS, dev_handle, u"\\EFI\\daemon-boot\\daemon_label.bgra", &buf, &len))) {
        if (!ui_load_sprite_memory(&ui->daemon_label, buf, len)) BS->FreePool(buf);
    }
    if (!EFI_ERROR(uefi_read_file(BS, dev_handle, u"\\EFI\\daemon-boot\\windows_label.bgra", &buf, &len))) {
        if (!ui_load_sprite_memory(&ui->windows_label, buf, len)) BS->FreePool(buf);
    }
    if (!EFI_ERROR(uefi_read_file(BS, dev_handle, u"\\EFI\\daemon-boot\\hint_bar.bgra", &buf, &len))) {
        if (!ui_load_sprite_memory(&ui->hint_bar, buf, len)) BS->FreePool(buf);
    }

    if (ui->cfg.default_os) {
        ui->target_index = 1;
        ui->sel_pos = 1.0f;
        ui->sel_start = 1.0f;
        ui->sel_target = 1.0f;
    }
}

static void present_frame(EFI_GRAPHICS_OUTPUT_PROTOCOL *gop, UiState *ui) {
    ui_render_frame(ui);
    gop->Blt(
        gop,
        (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)ui->backbuffer,
        EfiBltBufferToVideo,
        0, 0,
        0, 0,
        ui->screen_w, ui->screen_h,
        ui->screen_w * 4u
    );
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
    EFI_BOOT_SERVICES *BS = SystemTable->BootServices;

    /* Prevent 5-minute UEFI watchdog reset while user interacts with menu */
    BS->SetWatchdogTimer(0, 0, 0, NULL);
    SystemTable->ConOut->EnableCursor(SystemTable->ConOut, FALSE);
    SystemTable->ConIn->Reset(SystemTable->ConIn, FALSE);

    EFI_LOADED_IMAGE_PROTOCOL *loaded = NULL;
    EFI_STATUS st = BS->HandleProtocol(ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&loaded);
    if (EFI_ERROR(st) || !loaded) return st;

    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    st = BS->LocateProtocol(&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&gop);
    if (EFI_ERROR(st) || !gop || !gop->Mode || !gop->Mode->Info) {
        return uefi_launch_daemonos(ImageHandle, SystemTable, loaded->DeviceHandle, 0);
    }

    select_best_gop_mode(gop);

    UINT32 sw = gop->Mode->Info->HorizontalResolution;
    UINT32 sh = gop->Mode->Info->VerticalResolution;
    UINTN fb_bytes = (UINTN)sw * (UINTN)sh * 4u;
    UINT8 *backbuffer = NULL;
    st = BS->AllocatePool(EfiLoaderData, fb_bytes, (VOID **)&backbuffer);
    if (EFI_ERROR(st) || !backbuffer) {
        return uefi_launch_daemonos(ImageHandle, SystemTable, loaded->DeviceHandle, 0);
    }

    UiState ui;
    ui_init_defaults(&ui, sw, sh, backbuffer);
    load_assets(BS, loaded->DeviceHandle, &ui);
    present_frame(gop, &ui);

    const UINT32 frame_ms = 16u;
    for (;;) {
        EFI_INPUT_KEY key;
        int launch = 0;
        int launch_snapshots = 0;

        while (!EFI_ERROR(SystemTable->ConIn->ReadKeyStroke(SystemTable->ConIn, &key))) {
            ui.status_msg[0] = '\0';
            if (key.ScanCode == SCAN_LEFT || key.UnicodeChar == u'h' || key.UnicodeChar == u'H') {
                ui_select(&ui, 0);
            } else if (key.ScanCode == SCAN_RIGHT || key.UnicodeChar == u'l' || key.UnicodeChar == u'L') {
                ui_select(&ui, 1);
            } else if (key.UnicodeChar == u'\t') {
                ui_select(&ui, ui.target_index ^ 1);
            } else if (key.UnicodeChar == u'\r' || key.UnicodeChar == u'\n' || key.UnicodeChar == u' ') {
                launch = 1;
            } else if (key.UnicodeChar == u's' || key.UnicodeChar == u'S' || key.ScanCode == SCAN_DOWN) {
                ui_select(&ui, 0);
                launch = 1;
                launch_snapshots = 1;
            } else if (key.UnicodeChar == u'f' || key.UnicodeChar == u'F' || key.ScanCode == SCAN_ESC) {
                ui.auto_paused = 1;
                copy_ascii(ui.status_msg, "REBOOTING TO UEFI FIRMWARE...", sizeof(ui.status_msg));
                present_frame(gop, &ui);
                uefi_reboot_to_firmware(SystemTable);
                copy_ascii(ui.status_msg, "FIRMWARE REBOOT NOT SUPPORTED", sizeof(ui.status_msg));
            } else if (key.UnicodeChar == u'1') {
                ui_select(&ui, 0);
            } else if (key.UnicodeChar == u'2') {
                ui_select(&ui, 1);
            } else {
                ui.auto_paused = 1;
            }
        }

        if (!ui.auto_paused && ui.cfg.timeout_ms > 0 && ui.elapsed_ms >= ui.cfg.timeout_ms) {
            launch = 1;
        }

        if (launch) {
            EFI_STATUS bst;
            if (ui.target_index == 0 || launch_snapshots) {
                bst = uefi_launch_daemonos(ImageHandle, SystemTable, loaded->DeviceHandle, launch_snapshots);
            } else {
                bst = uefi_launch_windows(ImageHandle, SystemTable, loaded->DeviceHandle);
            }
            /* Only reached if LoadImage/StartImage failed or returned */
            ui.auto_paused = 1;
            if (bst == EFI_NOT_FOUND) {
                copy_ascii(ui.status_msg, "BOOT TARGET NOT FOUND ON ESP", sizeof(ui.status_msg));
            } else {
                copy_ascii(ui.status_msg, "BOOT FAILED - CHECK SECURE BOOT SIGNATURE", sizeof(ui.status_msg));
            }
            present_frame(gop, &ui);
        }

        ui_tick(&ui, frame_ms);
        if (ui.sel_animating || (!ui.auto_paused && ui.cfg.timeout_ms > 0) || ui.timer_fade > 0.0f) {
            present_frame(gop, &ui);
        }
        BS->Stall(frame_ms * 1000u);
    }
}
