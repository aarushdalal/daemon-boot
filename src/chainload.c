#include "efi.h"

static UINTN wstr_len(const CHAR16 *s) {
    UINTN n = 0;
    while (s[n]) n++;
    return n;
}

static void mem_copy(void *dst, const void *src, UINTN n) {
    UINT8 *d = (UINT8 *)dst;
    const UINT8 *s = (const UINT8 *)src;
    for (UINTN i = 0; i < n; i++) d[i] = s[i];
}

EFI_STATUS uefi_read_file(EFI_BOOT_SERVICES *BS, EFI_HANDLE dev_handle, const CHAR16 *path,
                          UINT8 **out_buf, UINT32 *out_len) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    EFI_FILE_PROTOCOL *root = NULL;
    EFI_FILE_PROTOCOL *file = NULL;
    EFI_STATUS st;

    st = BS->HandleProtocol(dev_handle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&fs);
    if (EFI_ERROR(st) || !fs) return st;

    st = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(st) || !root) return st;

    st = root->Open(root, &file, path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(st) || !file) {
        root->Close(root);
        return st;
    }

    UINT8 info_buf[sizeof(EFI_FILE_INFO) + 128];
    UINTN info_sz = sizeof(info_buf);
    st = file->GetInfo(file, &gEfiFileInfoGuid, &info_sz, info_buf);
    if (EFI_ERROR(st)) {
        file->Close(file);
        root->Close(root);
        return st;
    }

    EFI_FILE_INFO *fi = (EFI_FILE_INFO *)info_buf;
    if (fi->FileSize == 0 || fi->FileSize > 16ULL * 1024ULL * 1024ULL) {
        file->Close(file);
        root->Close(root);
        return EFI_NOT_FOUND;
    }

    UINTN alloc_sz = (UINTN)fi->FileSize;
    UINT8 *buf = NULL;
    st = BS->AllocatePool(EfiLoaderData, alloc_sz + 1, (VOID **)&buf);
    if (EFI_ERROR(st) || !buf) {
        file->Close(file);
        root->Close(root);
        return st;
    }

    UINTN read_sz = alloc_sz;
    st = file->Read(file, &read_sz, buf);
    file->Close(file);
    root->Close(root);
    if (EFI_ERROR(st)) {
        BS->FreePool(buf);
        return st;
    }
    buf[read_sz] = 0;
    *out_buf = buf;
    *out_len = (UINT32)read_sz;
    return EFI_SUCCESS;
}

static EFI_DEVICE_PATH_PROTOCOL *build_file_dp(EFI_BOOT_SERVICES *BS, EFI_HANDLE dev_handle, const CHAR16 *path) {
    EFI_DEVICE_PATH_PROTOCOL *dev_dp = NULL;
    if (EFI_ERROR(BS->HandleProtocol(dev_handle, &gEfiDevicePathProtocolGuid, (VOID **)&dev_dp)) || !dev_dp) {
        return NULL;
    }

    UINTN prefix_len = 0;
    EFI_DEVICE_PATH_PROTOCOL *cur = dev_dp;
    while (!(cur->Type == 0x7Fu && cur->SubType == 0xFFu)) {
        UINT16 nlen = (UINT16)cur->Length[0] | ((UINT16)cur->Length[1] << 8);
        if (nlen < 4) return NULL;
        prefix_len += nlen;
        cur = (EFI_DEVICE_PATH_PROTOCOL *)((UINT8 *)cur + nlen);
    }

    UINTN path_bytes = (wstr_len(path) + 1) * sizeof(CHAR16);
    UINTN file_node_len = 4 + path_bytes;
    UINTN total_len = prefix_len + file_node_len + 4;

    UINT8 *buf = NULL;
    if (EFI_ERROR(BS->AllocatePool(EfiLoaderData, total_len, (VOID **)&buf)) || !buf) {
        return NULL;
    }

    mem_copy(buf, dev_dp, prefix_len);
    EFI_DEVICE_PATH_PROTOCOL *fnode = (EFI_DEVICE_PATH_PROTOCOL *)(buf + prefix_len);
    fnode->Type = 0x04u;    /* MEDIA_DEVICE_PATH */
    fnode->SubType = 0x04u; /* MEDIA_FILEPATH_DP */
    fnode->Length[0] = (UINT8)(file_node_len & 0xFFu);
    fnode->Length[1] = (UINT8)((file_node_len >> 8) & 0xFFu);
    mem_copy(buf + prefix_len + 4, path, path_bytes);

    EFI_DEVICE_PATH_PROTOCOL *end = (EFI_DEVICE_PATH_PROTOCOL *)(buf + prefix_len + file_node_len);
    end->Type = 0x7Fu;
    end->SubType = 0xFFu;
    end->Length[0] = 4u;
    end->Length[1] = 0u;

    return (EFI_DEVICE_PATH_PROTOCOL *)buf;
}

static int file_exists_on_handle(EFI_BOOT_SERVICES *BS, EFI_HANDLE dev_handle, const CHAR16 *path) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    EFI_FILE_PROTOCOL *root = NULL;
    EFI_FILE_PROTOCOL *file = NULL;
    if (EFI_ERROR(BS->HandleProtocol(dev_handle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&fs)) || !fs) {
        return 0;
    }
    if (EFI_ERROR(fs->OpenVolume(fs, &root)) || !root) return 0;
    EFI_STATUS st = root->Open(root, &file, path, EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR(st) && file) {
        file->Close(file);
        root->Close(root);
        return 1;
    }
    root->Close(root);
    return 0;
}

EFI_STATUS uefi_chainload_on_handle(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *ST,
                                     EFI_HANDLE dev_handle, const CHAR16 *path) {
    EFI_BOOT_SERVICES *BS = ST->BootServices;
    EFI_DEVICE_PATH_PROTOCOL *dp = build_file_dp(BS, dev_handle, path);
    if (!dp) return EFI_NOT_FOUND;

    EFI_HANDLE child = NULL;
    EFI_STATUS st = BS->LoadImage(FALSE, image_handle, dp, NULL, 0, &child);
    BS->FreePool(dp);
    if (EFI_ERROR(st)) return st;

    ST->ConOut->SetAttribute(ST->ConOut, 0x07u);
    ST->ConOut->ClearScreen(ST->ConOut);
    st = BS->StartImage(child, NULL, NULL);
    BS->UnloadImage(child);
    return st;
}

EFI_STATUS uefi_launch_daemonos(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *ST,
                                EFI_HANDLE self_dev, int show_snapshots) {
    static const CHAR16 *sd_paths[] = {
        u"\\EFI\\systemd\\systemd-bootx64.efi",
        u"\\EFI\\BOOT\\BOOTX64.EFI"
    };
    /* Drain any pending keystrokes before handing off to systemd-boot */
    EFI_INPUT_KEY drain;
    while (!EFI_ERROR(ST->ConIn->ReadKeyStroke(ST->ConIn, &drain))) {}

    if (show_snapshots) {
        static const CHAR16 oneshot[] = u"menu-force";
        ST->RuntimeServices->SetVariable(
            u"LoaderConfigTimeout",
            &gSystemdBootVendorGuid,
            0, 0, NULL
        );
        ST->RuntimeServices->SetVariable(
            u"LoaderConfigTimeoutOneShot",
            &gSystemdBootVendorGuid,
            EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
            sizeof(oneshot),
            oneshot
        );
    } else {
        static const CHAR16 timeout_disabled[] = u"menu-disabled";
        /* Delete any prior oneshot var so systemd-boot 262.2 does not set force_menu=1 */
        ST->RuntimeServices->SetVariable(
            u"LoaderConfigTimeoutOneShot",
            &gSystemdBootVendorGuid,
            0, 0, NULL
        );
        ST->RuntimeServices->SetVariable(
            u"LoaderConfigTimeout",
            &gSystemdBootVendorGuid,
            0, 0, NULL
        );
        ST->RuntimeServices->SetVariable(
            u"LoaderConfigTimeout",
            &gSystemdBootVendorGuid,
            EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
            sizeof(timeout_disabled),
            timeout_disabled
        );
    }
    for (UINTN i = 0; i < 2; i++) {
        if (file_exists_on_handle(ST->BootServices, self_dev, sd_paths[i])) {
            return uefi_chainload_on_handle(image_handle, ST, self_dev, sd_paths[i]);
        }
    }
    return EFI_NOT_FOUND;
}

EFI_STATUS uefi_launch_windows(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *ST, EFI_HANDLE self_dev) {
    static const CHAR16 win_path[] = u"\\EFI\\Microsoft\\Boot\\bootmgfw.efi";
    EFI_BOOT_SERVICES *BS = ST->BootServices;

    if (file_exists_on_handle(BS, self_dev, win_path)) {
        return uefi_chainload_on_handle(image_handle, ST, self_dev, win_path);
    }

    EFI_HANDLE *handles = NULL;
    UINTN count = 0;
    EFI_STATUS st = BS->LocateHandleBuffer(ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &count, &handles);
    if (EFI_ERROR(st) || !handles) return EFI_NOT_FOUND;

    EFI_STATUS result = EFI_NOT_FOUND;
    for (UINTN i = 0; i < count; i++) {
        if (handles[i] == self_dev) continue;
        if (file_exists_on_handle(BS, handles[i], win_path)) {
            result = uefi_chainload_on_handle(image_handle, ST, handles[i], win_path);
            break;
        }
    }
    BS->FreePool(handles);
    return result;
}

void uefi_reboot_to_firmware(EFI_SYSTEM_TABLE *ST) {
    UINT64 supported = 0;
    UINTN sz = sizeof(supported);
    EFI_STATUS st = ST->RuntimeServices->GetVariable(
        u"OsIndicationsSupported", &gEfiGlobalVariableGuid, NULL, &sz, &supported);
    if (!EFI_ERROR(st) && (supported & EFI_OS_INDICATIONS_BOOT_TO_FW_UI)) {
        UINT64 ind = 0;
        sz = sizeof(ind);
        ST->RuntimeServices->GetVariable(u"OsIndications", &gEfiGlobalVariableGuid, NULL, &sz, &ind);
        ind |= EFI_OS_INDICATIONS_BOOT_TO_FW_UI;
        ST->RuntimeServices->SetVariable(
            u"OsIndications",
            &gEfiGlobalVariableGuid,
            EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
            sizeof(ind),
            &ind
        );
        ST->RuntimeServices->ResetSystem(EfiResetWarm, EFI_SUCCESS, 0, NULL);
    }
}
