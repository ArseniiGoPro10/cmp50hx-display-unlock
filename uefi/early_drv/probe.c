/* Early-boot environment probe v2 (Driver#### experiment).
 * Sets marker UEFI variables, writes a diagnostic log to the ESP, returns EFI_SUCCESS.
 * No hardware state is modified.
 */
#include <efi.h>
#include <efilib.h>
#include <stdarg.h>

static EFI_FILE_HANDLE g_log = NULL;
static EFI_HANDLE g_img = NULL;
static EFI_GUID g_global = { 0x8be4df61, 0x93ca, 0x11d2, { 0xaa, 0x0d, 0x00, 0xe0, 0x98, 0x03, 0x2b, 0x8c } };
static EFI_GUID g_vendor = { 0x7d5c2120, 0x4c53, 0x4f2e, { 0x9b, 0x8a, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 } };

static VOID set_marker(const CHAR16 *name, UINT32 val)
{
    uefi_call_wrapper(RT->SetVariable, 5, (CHAR16 *)name, &g_vendor,
                      EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS | EFI_VARIABLE_NON_VOLATILE,
                      sizeof(val), &val);
}

static VOID wstr(const CHAR16 *s)
{
    UINTN len;
    if (!g_log || !s) return;
    len = StrLen(s);
    if (len) uefi_call_wrapper(g_log->Write, 3, g_log, &len, (VOID *)s);
}

static VOID wline(const CHAR16 *fmt, ...)
{
    CHAR16 buf[1024];
    va_list ap;
    UINTN n = 0;
    buf[0] = 0;
    va_start(ap, fmt);
    UnicodeVSPrint(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    n = StrLen(buf);
    if (n + 2 < 1024) { buf[n] = L'\r'; buf[n + 1] = L'\n'; buf[n + 2] = 0; }
    wstr(buf);
}

static BOOLEAN file_exists(EFI_FILE_HANDLE root, const CHAR16 *path)
{
    EFI_FILE_HANDLE f = NULL;
    EFI_STATUS st = uefi_call_wrapper(root->Open, 5, root, &f, (CHAR16 *)path, EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR(st) && f) { uefi_call_wrapper(f->Close, 1, f); return TRUE; }
    return FALSE;
}

static VOID log_open(EFI_HANDLE img)
{
    EFI_LOADED_IMAGE *li = NULL;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    EFI_FILE_HANDLE root = NULL;
    EFI_STATUS st;
    UINTN i, count = 0;
    EFI_HANDLE *handles = NULL;

    /* Prefer every SimpleFileSystem volume that contains our own image. */
    st = uefi_call_wrapper(BS->LocateHandleBuffer, 5, ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &count, &handles);
    if (!EFI_ERROR(st) && handles) {
        for (i = 0; i < count; i++) {
            fs = NULL;
            if (EFI_ERROR(uefi_call_wrapper(BS->HandleProtocol, 3, handles[i], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&fs)) || !fs) continue;
            root = NULL;
            if (EFI_ERROR(uefi_call_wrapper(fs->OpenVolume, 2, fs, &root)) || !root) continue;
            if (file_exists(root, L"\\EFI\\50HX\\DRVPROBE.EFI")) {
                st = uefi_call_wrapper(root->Open, 5, root, &g_log, L"\\50hx_drv_log.txt",
                                       EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
                if (!EFI_ERROR(st) && g_log) return;
            }
        }
        FreePool(handles);
    }

    /* Fallback: the loaded-image device handle. */
    st = uefi_call_wrapper(BS->HandleProtocol, 3, img, &gEfiLoadedImageProtocolGuid, (VOID **)&li);
    if (EFI_ERROR(st) || !li || !li->DeviceHandle) return;
    st = uefi_call_wrapper(BS->HandleProtocol, 3, li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&fs);
    if (EFI_ERROR(st) || !fs) return;
    st = uefi_call_wrapper(fs->OpenVolume, 2, fs, &root);
    if (EFI_ERROR(st) || !root) return;
    st = uefi_call_wrapper(root->Open, 5, root, &g_log, L"\\50hx_drv_log.txt",
                           EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
}

static VOID dump_var(const CHAR16 *name)
{
    EFI_STATUS st;
    UINTN size = 0;
    UINT8 *buf = NULL;
    st = uefi_call_wrapper(RT->GetVariable, 5, (CHAR16 *)name, &g_global, NULL, &size, NULL);
    wline(L"VAR %s: probe_status=%r size=%lu", name, st, (UINT64)size);
    if (st == EFI_BUFFER_TOO_SMALL && size > 0) {
        buf = AllocatePool(size);
        if (buf) {
            st = uefi_call_wrapper(RT->GetVariable, 5, (CHAR16 *)name, &g_global, NULL, &size, buf);
            wline(L"  read_status=%r size=%lu", st, (UINT64)size);
            if (!EFI_ERROR(st) && (StrCmp(name, L"ConOut") == 0 || StrCmp(name, L"ConIn") == 0 || StrCmp(name, L"ErrOut") == 0)) {
                CHAR16 *s = DevicePathToStr((EFI_DEVICE_PATH *)buf);
                if (s) { wline(L"  devpath=%s", s); FreePool(s); }
            }
            FreePool(buf);
        }
    }
}

EFI_STATUS efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    EFI_STATUS st;
    UINTN i, count = 0;
    EFI_HANDLE *handles = NULL;

    g_img = ImageHandle;
    set_marker(L"50HxProbeStart", 0x50524F42u);   /* "PROB" */
    InitializeLib(ImageHandle, SystemTable);
    set_marker(L"50HxProbeInit", 0x494E4954u);    /* "INIT" */
    log_open(ImageHandle);
    wline(L"=== 50HX early probe v2 === ImageHandle=%p SystemTable=%p log=%p", ImageHandle, SystemTable, g_log);
    wline(L"FirmwareVendor=%s Rev=%u", gST->FirmwareVendor ? gST->FirmwareVendor : L"?", gST->FirmwareRevision);
    wline(L"ConOut=%p ConIn=%p StdErr=%p", gST->ConOut, gST->ConIn, gST->StdErr);

    if (gST->ConOut) {
        UINTN cols = 0, rows = 0;
        st = uefi_call_wrapper(gST->ConOut->QueryMode, 4, gST->ConOut, 0, &cols, &rows);
        wline(L"ConOut.QueryMode(0): status=%r cols=%lu rows=%lu", st, (UINT64)cols, (UINT64)rows);
    }

    dump_var(L"ConOut");
    dump_var(L"ConIn");
    dump_var(L"ErrOut");
    dump_var(L"BootOrder");
    dump_var(L"DriverOrder");
    dump_var(L"BootCurrent");
    dump_var(L"BootNext");

    st = uefi_call_wrapper(BS->LocateHandleBuffer, 5, ByProtocol, &gEfiGraphicsOutputProtocolGuid, NULL, &count, &handles);
    wline(L"GOP handles: status=%r count=%lu", st, (UINT64)count);
    if (!EFI_ERROR(st) && handles) {
        for (i = 0; i < count; i++) {
            EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
            st = uefi_call_wrapper(BS->HandleProtocol, 3, handles[i], &gEfiGraphicsOutputProtocolGuid, (VOID **)&gop);
            if (EFI_ERROR(st) || !gop) { wline(L"  GOP[%lu] handle=%p proto_err=%r", (UINT64)i, handles[i], st); continue; }
            wline(L"  GOP[%lu] handle=%p MaxMode=%u Mode=%u FB=%p FBsize=%lu",
                  (UINT64)i, handles[i],
                  gop->Mode ? gop->Mode->MaxMode : 0,
                  gop->Mode ? gop->Mode->Mode : 0,
                  gop->Mode ? (VOID *)gop->Mode->FrameBufferBase : NULL,
                  gop->Mode ? (UINT64)gop->Mode->FrameBufferSize : 0);
            if (gop->Mode && gop->Mode->MaxMode > 0) {
                EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
                UINTN sz = 0;
                st = uefi_call_wrapper(gop->QueryMode, 4, gop, 0, &sz, &info);
                if (!EFI_ERROR(st) && info) {
                    wline(L"    mode0: %ux%u pitch=%u fmt=%u", info->HorizontalResolution, info->VerticalResolution,
                          info->PixelsPerScanLine, info->PixelFormat);
                    FreePool(info);
                } else wline(L"    QueryMode(0) status=%r", st);
            }
            {
                EFI_DEVICE_PATH *dp = DevicePathFromHandle(handles[i]);
                if (dp) { CHAR16 *s = DevicePathToStr(dp); if (s) { wline(L"    dp=%s", s); FreePool(s); } }
            }
        }
        FreePool(handles);
    }

    wline(L"=== probe done ===");
    if (g_log) uefi_call_wrapper(g_log->Close, 1, g_log);
    set_marker(L"50HxProbeDone", 0x444F4E45u);   /* "DONE" */
    return EFI_SUCCESS;
}
