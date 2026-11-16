/*
 * winhook.c — see winhook.h.  IAT-patches the GOG ddraw.dll wrapper's
 * imports of user32!SetWindowLongA / user32!SetWindowPos / d3d9!Direct3DCreate9
 * and the d3d9 vtable slots for IDirect3D9::CreateDevice + IDirect3DDevice9::Reset,
 * rewriting the window style/size and the D3D9 present-params so the game
 * renders 1:1 in a client-sized caption window.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "winhook.h"

/* D3DPRESENT_PARAMETERS field indices (DWORD units):
 *   [0] BackBufferWidth   [1] BackBufferHeight   [8] Windowed (+0x20)
 *   [12] FullScreen_RefreshRateInHz (+0x30)
 * IDirect3D9::CreateDevice and IDirect3DDevice9::Reset both sit at vtable
 * index 16 (offset 0x40). */
#define PP_WIDTH_IDX     0
#define PP_HEIGHT_IDX    1
#define PP_WINDOWED_IDX  8
#define PP_REFRESH_IDX   12
#define VT_CREATEDEVICE  16
#define VT_RESET         16

static winhook_log_fn g_log;
static int g_cw = 800, g_ch = 600;
static int g_hide;   /* suppress the wrapper making the window visible */

static void wh_log(const char *fmt, ...)
{
    if (!g_log) return;
    /* Forward verbatim — g_log is main.c's log_line, itself variadic. We
     * can't portably forward a va_list into another variadic fn, so format
     * here into a buffer and pass "%s". */
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    buf[sizeof buf - 1] = '\0';
    g_log("%s", buf);
}

/* ---- real (saved) function pointers ---- */
typedef LONG   (WINAPI *SetWindowLongA_t)(HWND, int, LONG);
typedef BOOL   (WINAPI *SetWindowPos_t)(HWND, HWND, int, int, int, int, UINT);
typedef BOOL   (WINAPI *ShowWindow_t)(HWND, int);
typedef void  *(WINAPI *Direct3DCreate9_t)(UINT);
typedef HRESULT(WINAPI *CreateDevice_t)(void *self, UINT adapter, int devtype,
                                        HWND hfocus, DWORD flags,
                                        void *pp, void **ret);
typedef HRESULT(WINAPI *Reset_t)(void *self, void *pp);

static SetWindowLongA_t  real_SetWindowLongA;
static SetWindowPos_t    real_SetWindowPos;
static ShowWindow_t      real_ShowWindow;
static Direct3DCreate9_t real_Direct3DCreate9;
static CreateDevice_t    real_CreateDevice;
static Reset_t           real_Reset;

/* ---- present-params rewrite ---- */
static void patch_pp(void *pp, const char *tag)
{
    if (!pp) return;
    uint32_t *p = (uint32_t *)pp;
    wh_log("winhook: %s present-params %ux%u Windowed=%u BackBufferFormat=%u -> %dx%d",
         tag, p[PP_WIDTH_IDX], p[PP_HEIGHT_IDX], p[PP_WINDOWED_IDX],
         p[2] /* BackBufferFormat (D3DFORMAT) at +0x08 */, g_cw, g_ch);
    p[PP_WIDTH_IDX]    = (uint32_t)g_cw;
    p[PP_HEIGHT_IDX]   = (uint32_t)g_ch;
    p[PP_WINDOWED_IDX] = 1;   /* TRUE */
    p[PP_REFRESH_IDX]  = 0;   /* must be 0 in windowed */
}

/* Overwrite one absolute pointer slot (IAT entry or vtable slot). */
static void patch_slot(void **slot, void *fn)
{
    DWORD old;
    if (VirtualProtect(slot, sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) {
        *slot = fn;
        VirtualProtect(slot, sizeof(void *), old, &old);
    }
}

/* ---- hook thunks ---- */
static LONG WINAPI hook_SetWindowLongA(HWND h, int idx, LONG v)
{
    if (idx == GWL_STYLE && (v & (LONG)WS_POPUP)) {
        /* Hidden harness mode keeps WS_VISIBLE off so the restyle doesn't
         * pop the window onto the desktop. */
        v = WS_CAPTION | WS_SYSMENU | (g_hide ? 0 : (LONG)WS_VISIBLE);
        wh_log("winhook: SetWindowLongA WS_POPUP -> WS_CAPTION%s",
               g_hide ? " (hidden)" : "");
    }
    return real_SetWindowLongA(h, idx, v);
}

static BOOL WINAPI hook_SetWindowPos(HWND h, HWND after, int x, int y,
                                     int cx, int cy, UINT flags)
{
    /* The wrapper's takeover sizes to ~desktop; rewrite that to a
     * client-sized, centered window.  Smaller legitimate SetWindowPos
     * calls (cx<=1000 && cy<=800) pass through untouched. */
    if (cx > 1000 || cy > 800) {
        RECT rc = { 0, 0, g_cw, g_ch };
        AdjustWindowRect(&rc, WS_CAPTION | WS_SYSMENU, FALSE);
        int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        wh_log("winhook: SetWindowPos %dx%d -> %dx%d (client %dx%d)",
             cx, cy, ww, wh, g_cw, g_ch);
        x = (sw - ww) / 2; y = (sh - wh) / 2; cx = ww; cy = wh;
    }
    if (g_hide) {
        /* Never let the wrapper show the window; force it hidden. */
        flags = (flags & ~(UINT)SWP_SHOWWINDOW) | SWP_HIDEWINDOW;
    }
    return real_SetWindowPos(h, after, x, y, cx, cy, flags);
}

static BOOL WINAPI hook_ShowWindow(HWND h, int cmd)
{
    /* The D3D9 windowed device-creation path inside the wrapper re-shows
     * the focus window; in hidden mode force it back to SW_HIDE. */
    if (g_hide) cmd = SW_HIDE;
    return real_ShowWindow(h, cmd);
}

static HRESULT WINAPI hook_Reset(void *self, void *pp)
{
    patch_pp(pp, "Reset");
    return real_Reset(self, pp);
}

static HRESULT WINAPI hook_CreateDevice(void *self, UINT adapter, int devtype,
                                        HWND hfocus, DWORD flags,
                                        void *pp, void **ret)
{
    patch_pp(pp, "CreateDevice");
    HRESULT hr = real_CreateDevice(self, adapter, devtype, hfocus, flags, pp, ret);
    /* the x87 CW check (x87.h): D3D9 drops the calling thread to 24-bit precision unless
     * D3DCREATE_FPU_PRESERVE (0x2) is in the wrapper's flags */
    {
        unsigned short cw;
        __asm__ volatile ("fnstcw %0" : "=m"(cw));
        wh_log("winhook: CreateDevice flags 0x%lx (FPU_PRESERVE %s) hr 0x%lx, x87 CW after 0x%04x",
               (unsigned long)flags, (flags & 0x2) ? "yes" : "no", (unsigned long)hr, cw);
    }
    /* Patch the returned device's Reset slot so a later device reset keeps
     * the client-size backbuffer. */
    if (hr == 0 /*D3D_OK*/ && ret && *ret) {
        void **dev = (void **)*ret;
        void **vt  = (void **)dev[0];
        if (vt[VT_RESET] != (void *)hook_Reset) {
            real_Reset = (Reset_t)vt[VT_RESET];
            patch_slot(&vt[VT_RESET], (void *)hook_Reset);
            wh_log("winhook: hooked IDirect3DDevice9::Reset");
        }
    }
    return hr;
}

static void *WINAPI hook_Direct3DCreate9(UINT sdk)
{
    void *d3d = real_Direct3DCreate9(sdk);
    if (d3d) {
        void **vt = *(void ***)d3d;   /* the IDirect3D9 vtable (shared/static) */
        if (vt[VT_CREATEDEVICE] != (void *)hook_CreateDevice) {
            real_CreateDevice = (CreateDevice_t)vt[VT_CREATEDEVICE];
            patch_slot(&vt[VT_CREATEDEVICE], (void *)hook_CreateDevice);
            wh_log("winhook: hooked IDirect3D9::CreateDevice");
        }
    }
    return d3d;
}

/* ---- IAT patcher ---- */
static int patch_iat(HMODULE mod, const char *dll, const char *func,
                     void *hook, void **saved_orig)
{
    BYTE *base = (BYTE *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    IMAGE_DATA_DIRECTORY *dir =
        &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir->VirtualAddress) return 0;

    IMAGE_IMPORT_DESCRIPTOR *desc =
        (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
    for (; desc->Name; desc++) {
        const char *dname = (const char *)(base + desc->Name);
        if (_stricmp(dname, dll) != 0) continue;

        /* OriginalFirstThunk holds the names; FirstThunk holds the live
         * (resolved) addresses we patch.  Some linkers leave OFT = 0, in
         * which case FirstThunk holds names pre-bind. */
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)
            (base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk
                                              : desc->FirstThunk));
        IMAGE_THUNK_DATA *addrs = (IMAGE_THUNK_DATA *)(base + desc->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue; /* by ordinal */
            IMAGE_IMPORT_BY_NAME *ibn =
                (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (strcmp((const char *)ibn->Name, func) != 0) continue;
            if (saved_orig)
                *saved_orig = (void *)(uintptr_t)addrs->u1.Function;
            patch_slot((void **)&addrs->u1.Function, hook);
            return 1;
        }
    }
    return 0;
}

int winhook_install_ddraw_windowed(int client_w, int client_h, int hide,
                                   winhook_log_fn log)
{
    g_log  = log;
    g_cw   = client_w;
    g_ch   = client_h;
    g_hide = hide;

    HMODULE dd = GetModuleHandleA("ddraw.dll");
    if (!dd) {
        wh_log("winhook: ddraw.dll not loaded — windowed override skipped");
        return 0;
    }

    int a = patch_iat(dd, "USER32.dll", "SetWindowLongA",
                      (void *)hook_SetWindowLongA, (void **)&real_SetWindowLongA);
    int b = patch_iat(dd, "USER32.dll", "SetWindowPos",
                      (void *)hook_SetWindowPos, (void **)&real_SetWindowPos);
    int c = patch_iat(dd, "d3d9.dll", "Direct3DCreate9",
                      (void *)hook_Direct3DCreate9, (void **)&real_Direct3DCreate9);
    /* ShowWindow only needs hooking in hidden mode (the wrapper's windowed
     * D3D9 path re-shows the focus window otherwise). Not required for the
     * visible path, so it doesn't gate the return. */
    int d = 1;
    if (g_hide)
        d = patch_iat(dd, "USER32.dll", "ShowWindow",
                      (void *)hook_ShowWindow, (void **)&real_ShowWindow);

    wh_log("winhook: ddraw windowed override @ %dx%d%s — "
         "SetWindowLongA=%d SetWindowPos=%d Direct3DCreate9=%d ShowWindow=%d",
         g_cw, g_ch, g_hide ? " (hidden)" : "", a, b, c, d);
    return a && b && c;
}
