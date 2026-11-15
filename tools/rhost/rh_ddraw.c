/* rh_ddraw.c — DirectDraw for retail without GOG's wrapper (experiment, 2026-11-15).
 *
 * --ddraw-census (with the wrapper): counts every call retail makes into the wrapper's COM tables (a counting stub
 * per .rdata function-table entry, installed before rh_scrub thunks them) and, whenever the SGL's DirectDraw
 * objects change, logs what the wrapper ANSWERS: the surface descriptions of the SGL's surfaces, the display
 * modes, the vtable each SGL global points at. That is the spec an own DirectDraw must reproduce. */
#define CINTERFACE
#define COBJMACROS
#include "rhost.h"
#include <initguid.h>
DEFINE_GUID(RH_IID_IUnknown, 0x00000000, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);
#include <ddraw.h>

/* ================= census ================= */
#define CS_MAX 4096
static struct { uint32_t tab, slot, orig; volatile uint32_t n; } g_cs[CS_MAX];
static int g_ncs;
static uint8_t *g_cs_code;

void rh_ddraw_census_wrap(void)
{
    if (!O.ddraw_census) return;
    rh_mod_t *w = rh_mod_by_name("ddraw.dll");
    if (!w) return;
    g_cs_code = VirtualAlloc(NULL, CS_MAX * 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    uint8_t *b = (uint8_t *)(uintptr_t)w->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (memcmp(sec[i].Name, ".rdata", 6)) continue;
        uint32_t *p = (uint32_t *)(b + sec[i].VirtualAddress), *e = p + sec[i].Misc.VirtualSize / 4;
        DWORD old; VirtualProtect(p, sec[i].Misc.VirtualSize, PAGE_READWRITE, &old);
        while (p < e) {
            uint32_t *q = p;
            while (q < e && *q >= w->text_lo && *q < w->text_hi) q++;
            if (q - p >= 3)
                for (uint32_t *r = p; r < q && g_ncs < CS_MAX; r++) {
                    int k = g_ncs++;
                    g_cs[k].tab = (uint32_t)(uintptr_t)p; g_cs[k].slot = (uint32_t)(r - p); g_cs[k].orig = *r;
                    uint8_t *s = g_cs_code + k * 16;
                    s[0] = 0xff; s[1] = 0x05; *(uint32_t *)(s + 2) = (uint32_t)(uintptr_t)&g_cs[k].n;   /* inc dword [n] */
                    s[6] = 0xe9; *(int32_t *)(s + 7) = (int32_t)(*r - (uint32_t)(uintptr_t)(s + 11));   /* jmp orig */
                    *r = (uint32_t)(uintptr_t)s;
                }
            p = q > p ? q : p + 1;
        }
        VirtualProtect(b + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, old, &old);
    }
    rh_log("ddraw-census: %d wrapper table entries counted\n", g_ncs);
}

static void log_pf(const char *tag, const DDPIXELFORMAT *pf)
{
    rh_log("ddraw-census:   %s pf size %lu flags %08lx fourcc %08lx bits %lu masks %08lx %08lx %08lx %08lx\n", tag,
           (unsigned long)pf->dwSize, (unsigned long)pf->dwFlags, (unsigned long)pf->dwFourCC, (unsigned long)pf->dwRGBBitCount,
           (unsigned long)pf->dwRBitMask, (unsigned long)pf->dwGBitMask, (unsigned long)pf->dwBBitMask, (unsigned long)pf->dwRGBAlphaBitMask);
}
static void log_desc(const char *tag, const DDSURFACEDESC *d)
{
    rh_log("ddraw-census:   %s desc flags %08lx %lux%lu pitch %ld backbufs %lu caps %08lx surface %p\n", tag,
           (unsigned long)d->dwFlags, (unsigned long)d->dwWidth, (unsigned long)d->dwHeight, (long)d->lPitch,
           (unsigned long)d->dwBackBufferCount, (unsigned long)d->ddsCaps.dwCaps, d->lpSurface);
    log_pf(tag, &d->ddpfPixelFormat);
}
static FILE *g_cs_raw;
static void raw_out(const char *tag, const void *p, unsigned n)
{
    if (!g_cs_raw) { char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\ddraw_census.txt", O.rundir); g_cs_raw = fopen(path, "w"); }
    if (!g_cs_raw) return;
    fprintf(g_cs_raw, "%s %u ", tag, n);
    for (unsigned i = 0; i < n; i++) fprintf(g_cs_raw, "%02x", ((const uint8_t *)p)[i]);
    fprintf(g_cs_raw, "\n"); fflush(g_cs_raw);
}
static const char *g_mode_tag;
static HRESULT WINAPI census_mode_cb(LPDDSURFACEDESC d, LPVOID ctx)
{
    (*(int *)ctx)++;
    raw_out(g_mode_tag, d, sizeof *d);
    rh_log("ddraw-census:   mode %lux%lu %lubpp refresh %lu flags %08lx pitch %ld\n", (unsigned long)d->dwWidth, (unsigned long)d->dwHeight,
           (unsigned long)d->ddpfPixelFormat.dwRGBBitCount, (unsigned long)d->dwRefreshRate, (unsigned long)d->dwFlags, (long)d->lPitch);
    return DDENUMRET_OK;
}

#define SGL_LPDD  0x05069220u
#define SGL_DD2   0x05069224u
static const struct { uint32_t va; const char *name; } g_sgl_surf[] = {
    { 0x050889acu, "primary" }, { 0x050889b0u, "back" }, { 0x050889b4u, "zbuf" }, { 0x050889b8u, "target" },
    { 0x050889bcu, "clipper?" }, { 0x050889dcu, "copy" },
};
/* the wrapper's window-layer globals (IDA VAs at its preferred 0x18000000; mapped at rh_wrapper()) */
static const struct { uint32_t va; const char *name; int f; } g_wg[] = {
    { 0x18459500, "enabled" }, { 0x1844e5a0, "hwnd" }, { 0x1816f68c, "altmode" }, { 0x1816fcec, "W" }, { 0x1816fcfc, "H" },
    { 0x1816fcf0, "offx" }, { 0x18170160, "offy" }, { 0x1816fce8, "sx", 1 }, { 0x1816fcf8, "sy", 1 },
    { 0x1816f658, "alt_offx" }, { 0x1816f6a0, "alt_offy" }, { 0x1816f664, "alt_sx", 1 }, { 0x1816fcb4, "alt_sy", 1 },
    { 0x1813d084, "C_cursor", 1 }, { 0x1813d08c, "C_msg", 1 }, { 0x1816fcd8, "subclass_on" }, { 0x1849f62c, "subclass_off" },
    { 0x1849f194, "retail_proc" }, { 0x1844dff0, "retail_mousehook" }, { 0x1849f63c, "cw_flag" },
};
static void census_wrapper_globals(void)
{
    rh_mod_t *w = rh_mod_by_name("ddraw.dll");
    if (!w) return;
    static uint32_t last[32]; static int have;
    uint32_t now[32]; int n = (int)(sizeof g_wg / sizeof g_wg[0]);
    for (int i = 0; i < n; i++) now[i] = G32(g_wg[i].va - 0x18000000u + w->base);
    if (have && !memcmp(now, last, n * 4)) return;
    have = 1; memcpy(last, now, n * 4);
    char b[1024]; int o = snprintf(b, sizeof b, "ddraw-census: f%u wrapper", g_frame);
    for (int i = 0; i < n; i++) {
        float f; memcpy(&f, &now[i], 4);
        o += g_wg[i].f ? snprintf(b + o, sizeof b - o, " %s=%.9g(%08x)", g_wg[i].name, (double)f, now[i]) : snprintf(b + o, sizeof b - o, " %s=%d", g_wg[i].name, (int)now[i]);
    }
    rh_log("%s\n", b);
}
static void census_patched_imports(void)
{
    rh_mod_t *w = rh_mod_by_name("ddraw.dll");
    if (!w) return;
    const char *mods[] = { "Patrician3.exe", "ddraw_Dll.dll", "AIM.dll", "VTO.dll", "Archiver.dll", "ijl11.dll", "SchnellTransfer.dll" };
    for (int k = 0; k < 7; k++) {
        rh_mod_t *m = rh_mod_by_name(mods[k]);
        if (!m || m->unloaded) continue;
        uint8_t *b = (uint8_t *)(uintptr_t)m->base;
        IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
        IMAGE_DATA_DIRECTORY *idd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + idd->VirtualAddress); d->Name; d++) {
            IMAGE_THUNK_DATA32 *ilt = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
            IMAGE_THUNK_DATA32 *iat = (void *)(b + d->FirstThunk);
            for (; ilt->u1.AddressOfData; ilt++, iat++) {
                uint32_t t = rh_scrub_target(iat->u1.Function);
                if (t < w->base || t >= w->base + w->size) continue;
                const char *nm = (ilt->u1.Ordinal & IMAGE_ORDINAL_FLAG32) ? "#ord" : (const char *)((IMAGE_IMPORT_BY_NAME *)(b + ilt->u1.AddressOfData))->Name;
                rh_log("ddraw-census: f%u import %s!%s!%s -> wrapper %08x\n", g_frame, m->name, (const char *)(b + d->Name), nm, t - w->base + 0x18000000u);
            }
        }
    }
}
void rh_ddraw_census_frame(void)
{
    if (!O.ddraw_census) return;
    if (g_frame == 1 || g_frame == 320) census_patched_imports();
    census_wrapper_globals();
    static uint32_t last[8];
    uint32_t now[8] = { G32(SGL_LPDD), G32(SGL_DD2) };
    for (int i = 0; i < 6; i++) now[2 + i] = G32(g_sgl_surf[i].va);
    if (!memcmp(now, last, sizeof now)) return;
    memcpy(last, now, sizeof now);
    rh_log("ddraw-census: f%u lpDD %08x (vt %08x) dd2 %08x (vt %08x)\n", g_frame, now[0], now[0] ? G32(now[0]) : 0, now[1], now[1] ? G32(now[1]) : 0);
    for (int i = 0; i < 6; i++) {
        uint32_t o = now[2 + i];
        if (!o) continue;
        rh_log("ddraw-census:  %s %08x vt %08x\n", g_sgl_surf[i].name, o, G32(o));
        if (i == 4) continue;   /* not known to be a surface */
        DDSURFACEDESC d; memset(&d, 0, sizeof d); d.dwSize = sizeof d;
        HRESULT hr = IDirectDrawSurface_GetSurfaceDesc((IDirectDrawSurface *)(uintptr_t)o, &d);
        if (hr) rh_log("ddraw-census:   GetSurfaceDesc %08lx\n", (unsigned long)hr); else { log_desc(g_sgl_surf[i].name, &d); raw_out(g_sgl_surf[i].name, &d, sizeof d); }
        DDSCAPS c = { 0 }; IDirectDrawSurface_GetCaps((IDirectDrawSurface *)(uintptr_t)o, &c);
        rh_log("ddraw-census:   GetCaps %08lx\n", (unsigned long)c.dwCaps);
    }
    static int modes_done;
    if (now[1] && !modes_done) {
        modes_done = 1;
        IDirectDraw2 *dd = (IDirectDraw2 *)(uintptr_t)now[1];
        int n = 0;
        g_mode_tag = "mode0";
        HRESULT hr = IDirectDraw2_EnumDisplayModes(dd, 0, NULL, &n, census_mode_cb);
        rh_log("ddraw-census:  EnumDisplayModes(0) = %08lx, %d modes\n", (unsigned long)hr, n);
        g_mode_tag = "mode1";
        n = 0; hr = IDirectDraw2_EnumDisplayModes(dd, DDEDM_REFRESHRATES, NULL, &n, census_mode_cb);
        rh_log("ddraw-census:  EnumDisplayModes(REFRESHRATES) = %08lx, %d modes\n", (unsigned long)hr, n);
        DDSURFACEDESC d; memset(&d, 0, sizeof d); d.dwSize = sizeof d;
        hr = IDirectDraw2_GetDisplayMode(dd, &d);
        rh_log("ddraw-census:  GetDisplayMode %08lx\n", (unsigned long)hr); log_desc("display", &d); raw_out("display", &d, sizeof d);
        DWORD fr = 0; hr = IDirectDraw2_GetMonitorFrequency(dd, &fr);
        rh_log("ddraw-census:  GetMonitorFrequency %08lx %lu\n", (unsigned long)hr, (unsigned long)fr);
        DDCAPS hw, hel; memset(&hw, 0, sizeof hw); memset(&hel, 0, sizeof hel); hw.dwSize = hel.dwSize = sizeof hw;
        hr = IDirectDraw2_GetCaps(dd, &hw, &hel);
        raw_out("caps_hw", &hw, sizeof hw); raw_out("caps_hel", &hel, sizeof hel);
        rh_log("ddraw-census:  GetCaps(%u) %08lx hw caps %08lx caps2 %08lx ckey %08lx fx %08lx scaps %08lx vidmem %lu\n", (unsigned)sizeof hw,
               (unsigned long)hr, (unsigned long)hw.dwCaps, (unsigned long)hw.dwCaps2, (unsigned long)hw.dwCKeyCaps, (unsigned long)hw.dwFXCaps,
               (unsigned long)hw.ddsCaps.dwCaps, (unsigned long)hw.dwVidMemTotal);
    }
}

void rh_ddraw_own_report(void);
void rh_ddraw_report(void)
{
    rh_ddraw_own_report();
    if (!O.ddraw_census) return;
    rh_mod_t *w = rh_mod_by_name("ddraw.dll");
    for (int k = 0; k < g_ncs; k++)
        if (g_cs[k].n)
            rh_log("ddraw-census: table %08x (+%x) slot %2u fn %08x (+%x) calls %u\n", g_cs[k].tab, w ? g_cs[k].tab - w->base : 0, g_cs[k].slot,
                   g_cs[k].orig, w ? g_cs[k].orig - w->base : 0, g_cs[k].n);
}

/* ================= the own DirectDraw (--own-ddraw) =================
 * What retail uses (the census above, rh-newgame): DirectDrawEnumerateA + DirectDrawCreate (SGL, AIM); IDirectDraw
 * (v1) EnumDisplayModes / GetCaps / GetDisplayMode / GetMonitorFrequency / SetCooperativeLevel / RestoreDisplayMode /
 * WaitForVerticalBlank (every frame); IDirectDraw2 (QueryInterface'd) CreateSurface / SetDisplayMode /
 * RestoreDisplayMode; IDirectDrawSurface (v1) GetAttachedSurface / GetSurfaceDesc / Lock / Unlock / Blt (every frame:
 * back buffer -> primary). The SGL rasterizes in software into its own buffers, so a surface is plain memory.
 *
 * Every object, every method table and every pixel lives in the DEV region (rh_dev9.c's allocator): deterministic
 * addresses, part of savestates. The method tables hold rh_scrub forward thunks (the methods are host code: they
 * run on the system stack like any external call); retail callbacks (enumerations) go through reverse thunks. The
 * answers (modes, caps) are the wrapper's on the reference machine (rh_ddraw_ref.h, gen_ddraw_ref.py). */
#include "rh_ddraw_ref.h"

typedef struct dd_s { void *vt1, *vt2; uint32_t refs; HWND hwnd; DWORD coop; uint32_t w, h, bpp, mode_set; } dd_t;
typedef struct surf_s {
    void *vt; uint32_t refs;
    DDSURFACEDESC d;             /* what GetSurfaceDesc answers (lpSurface = bits) */
    uint8_t *bits; uint32_t size;
    struct surf_s *back, *front; /* a primary's attached back buffer / a back buffer's primary */
    void *clipper, *palette;
    uint32_t locks;
} surf_t;
typedef struct { void *vt; uint32_t refs; HWND hwnd; } clip_t;
typedef struct { void *vt; uint32_t refs; DWORD caps; PALETTEENTRY e[256]; } pal_t;

static void **g_vt_dd1, **g_vt_dd2, **g_vt_surf, **g_vt_clip, **g_vt_pal;
static void vt_init(void);
static int g_dd_log = 1;   /* the first calls of each kind are logged */
#define DLOG(...) do { if (g_dd_log) rh_log("own-ddraw: " __VA_ARGS__); } while (0)
static char *guid_str(REFIID g, char *b)
{
    snprintf(b, 40, "%08lx-%04x-%04x-%02x%02x", (unsigned long)g->Data1, g->Data2, g->Data3, g->Data4[0], g->Data4[1]);
    return b;
}

static void pf_for(uint32_t bpp, DDPIXELFORMAT *pf)
{
    memset(pf, 0, sizeof *pf);
    pf->dwSize = sizeof *pf; pf->dwRGBBitCount = bpp;
    if (bpp == 8) { pf->dwFlags = DDPF_RGB | DDPF_PALETTEINDEXED8; pf->dwRBitMask = 0xe0; pf->dwGBitMask = 0x18; pf->dwBBitMask = 0x7; }
    else if (bpp == 16) { pf->dwFlags = DDPF_RGB; pf->dwRBitMask = 0xf800; pf->dwGBitMask = 0x7e0; pf->dwBBitMask = 0x1f; }
    else { pf->dwFlags = DDPF_RGB; pf->dwRBitMask = 0xff0000; pf->dwGBitMask = 0xff00; pf->dwBBitMask = 0xff; }
}

/* ================= the wrapper's window layer, emulated (--own-ddraw) =================
 * GOG's wrapper does more than DirectDraw: it patches 20 user32/gdi32 imports of Patrician3.exe (at its DllMain) and
 * MoveWindow / SetWindowLongA / ClientToScreen of the SGL (at SetCooperativeLevel), puts its own window procedure in
 * front of retail's, and — while its Direct3D object lives ("enabled": DirectDrawCreate .. RestoreDisplayMode, again at
 * SetDisplayMode) — shows retail a window of exactly the display mode at (0,0), maps the cursor and mouse messages
 * between the desktop and the mode (the 4:3 fit: 800x600 in 1280x1024 = scale 1.6, y offset 31), and swallows window
 * moves. Every scenario's coordinates rely on it. Handlers at their wrapper VAs (relocated: VA - 0x17000000):
 * 0x180456b0 SetWindowLongA .. 0x18046a40 SetCapture, window procedure 0x18044100 (decompiles: IDA gogddraw; the
 * handler block is not a function in IDA — objdump it). Release of a DirectDraw object to zero unpatches every import
 * (0x1801aab0); SetCooperativeLevel patches them again (0x1801c3e0). Pass-through calls go where the wrapper's OWN
 * imports go under rhost (rh_load_rebind_wrapper / rh_display_wrapper_import / the system), so the layering matches
 * the wrapper runs exactly. */
typedef struct {
    uint32_t enabled, patched_exe, patched_sgl, subclassed, sub_off, clip;
    HWND hwnd;
    int32_t W, H, offx, offy, desk_w, desk_h;
    float sx, sy;
    WNDPROC retail_proc;
} ww_t;
static ww_t g_ww;
static const float C_CUR = 0.49f, C_MSG = 0.5f;
static void *g_front_thunk;

/* x87-exact maps (the wrapper's own sequences; precision = the caller's control word, like the wrapper's) */
static int32_t map_in(int32_t v, int32_t off, float s, float c)    /* fild m64 (zero-extended); fdiv m32; fadd m32; ftol */
{
    uint64_t q = (uint32_t)(v - off); int64_t r;
    __asm__ volatile("fildll %1\n\tfdivs %2\n\tfadds %3\n\tfisttpll %0" : "=m"(r) : "m"(q), "m"(s), "m"(c) : "st");
    return (int32_t)r;
}
static int32_t map_out(int32_t v, float s, int32_t off, int32_t org, float c)   /* fild m32; fmul m32; fiadd; fiadd; fadd m32; ftol */
{
    int64_t r;
    __asm__ volatile("fildl %1\n\tfmuls %2\n\tfiaddl %3\n\tfiaddl %4\n\tfadds %5\n\tfisttpll %0" : "=m"(r) : "m"(v), "m"(s), "m"(off), "m"(org), "m"(c) : "st");
    return (int32_t)r;
}
static int32_t map_size(int32_t v, float s)                         /* fild m64 (zero-extended); fmul m32; ftol */
{
    uint64_t q = (uint32_t)v; int64_t r;
    __asm__ volatile("fildll %1\n\tfmuls %2\n\tfisttpll %0" : "=m"(r) : "m"(q), "m"(s) : "st");
    return (int32_t)r;
}

/* where the wrapper's own import of NAME lands under rhost */
static void *ww_fn(const char *name)
{
    static const char *rebound[] = { "PeekMessageA", "GetMessageA", "GetCursorPos", "SetCursorPos", "ClientToScreen", "ScreenToClient",
                                     "GetWindowRect", "GetSystemMetrics", "GetKeyState", "GetAsyncKeyState", NULL };
    for (int k = 0; rebound[k]; k++) if (!strcmp(name, rebound[k])) return iat_lookup(name);
    static const char *dl[] = { "user32.dll", "gdi32.dll", "kernel32.dll", "ole32.dll", NULL };
    void *real = NULL;
    for (int i = 0; dl[i] && !real; i++) { HMODULE h = GetModuleHandleA(dl[i]); if (!h) h = LoadLibraryA(dl[i]); real = h ? (void *)GetProcAddress(h, name) : NULL; }
    void *p = rh_display_wrapper_import(name, real);
    if (!p) rh_fatal("own-ddraw: no target for the wrapper import %s", name);
    return p;
}
#define WW(T, name) static T ww_##name; static void ww_bind_##name(void) { ww_##name = (T)ww_fn(#name); }
typedef LONG (WINAPI *pSWL)(HWND, int, LONG); typedef LONG (WINAPI *pGWL)(HWND, int); typedef BOOL (WINAPI *pPT)(LPPOINT);
typedef BOOL (WINAPI *pSCP)(int, int); typedef HWND (WINAPI *pSF)(HWND); typedef HWND (WINAPI *pGF)(void);
typedef BOOL (WINAPI *pSWP)(HWND, HWND, int, int, int, int, UINT); typedef BOOL (WINAPI *pMW)(HWND, int, int, int, int, BOOL);
typedef BOOL (WINAPI *pRC)(HWND, LPRECT); typedef BOOL (WINAPI *pHP)(HWND, LPPOINT); typedef BOOL (WINAPI *pGWP)(HWND, WINDOWPLACEMENT *);
typedef int (WINAPI *pGSM)(int); typedef int (WINAPI *pGCB)(HDC, LPRECT); typedef HDC (WINAPI *pBP)(HWND, LPPAINTSTRUCT);
typedef BOOL (WINAPI *pPM)(LPMSG, HWND, UINT, UINT, UINT); typedef HHOOK (WINAPI *pSWH)(int, HOOKPROC, HINSTANCE, DWORD);
typedef HWND (WINAPI *pCWA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
typedef BOOL (WINAPI *pCC)(const RECT *); typedef BOOL (WINAPI *pSW)(HWND, int); typedef HWND (WINAPI *pWFD)(HDC);
typedef LRESULT (WINAPI *pCWP)(WNDPROC, HWND, UINT, WPARAM, LPARAM);
WW(pSWL, SetWindowLongA) WW(pGWL, GetWindowLongA) WW(pPT, GetCursorPos) WW(pSCP, SetCursorPos) WW(pSF, SetFocus) WW(pGF, GetFocus)
WW(pSWP, SetWindowPos) WW(pMW, MoveWindow) WW(pRC, GetClientRect) WW(pRC, GetWindowRect) WW(pHP, ClientToScreen) WW(pHP, ScreenToClient)
WW(pGWP, GetWindowPlacement) WW(pGSM, GetSystemMetrics) WW(pGCB, GetClipBox) WW(pBP, BeginPaint) WW(pPM, PeekMessageA)
WW(pSWH, SetWindowsHookExA) WW(pCWA, CreateWindowExA) WW(pCC, ClipCursor) WW(pSW, ShowWindow) WW(pSF, SetCapture) WW(pWFD, WindowFromDC)
WW(pCWP, CallWindowProcA)
static void ww_bind(void)
{
    static int done; if (done) return; done = 1;
    ww_bind_SetWindowLongA(); ww_bind_GetWindowLongA(); ww_bind_GetCursorPos(); ww_bind_SetCursorPos(); ww_bind_SetFocus(); ww_bind_GetFocus();
    ww_bind_SetWindowPos(); ww_bind_MoveWindow(); ww_bind_GetClientRect(); ww_bind_GetWindowRect(); ww_bind_ClientToScreen(); ww_bind_ScreenToClient();
    ww_bind_GetWindowPlacement(); ww_bind_GetSystemMetrics(); ww_bind_GetClipBox(); ww_bind_BeginPaint(); ww_bind_PeekMessageA();
    ww_bind_SetWindowsHookExA(); ww_bind_CreateWindowExA(); ww_bind_ClipCursor(); ww_bind_ShowWindow(); ww_bind_SetCapture(); ww_bind_WindowFromDC();
    ww_bind_CallWindowProcA();
}
static void client_screen_rect(RECT *rc)   /* the wrapper: GetClientRect (its import: the system) + ClientToScreen ×2 (rhost's) */
{
    RECT r; ww_GetClientRect(g_ww.hwnd, &r);
    ww_ClientToScreen(g_ww.hwnd, (POINT *)&r.left); ww_ClientToScreen(g_ww.hwnd, (POINT *)&r.right);
    *rc = r;
}
#define EN (g_ww.enabled)
static LONG WINAPI h_SetWindowLongA(HWND h, int i, LONG v)
{
    if (!EN || h != g_ww.hwnd) return ww_SetWindowLongA(h, i, v);
    if (i == GWL_STYLE || i == GWL_EXSTYLE) return ww_GetWindowLongA(h, i);
    if (i == GWL_WNDPROC && g_ww.subclassed && !g_ww.sub_off) { g_ww.retail_proc = (WNDPROC)(uintptr_t)v; return (LONG)(uintptr_t)g_front_thunk; }
    return ww_SetWindowLongA(h, i, v);
}
static LONG WINAPI h_GetWindowLongA(HWND h, int i)
{
    if (EN && h == g_ww.hwnd && i == GWL_WNDPROC && g_ww.subclassed && !g_ww.sub_off) return (LONG)(uintptr_t)g_ww.retail_proc;
    return ww_GetWindowLongA(h, i);
}
static BOOL WINAPI h_GetCursorPos(LPPOINT p)
{
    if (!EN) return ww_GetCursorPos(p);
    if (!p) return FALSE;
    POINT c; ww_GetCursorPos(&c);
    RECT rc; client_screen_rect(&rc);
    p->x = map_in(c.x, g_ww.offx + rc.left, g_ww.sx, C_CUR);   /* (c.x - offx - left): one subtraction chain, same 32-bit wrap */
    p->y = map_in(c.y, g_ww.offy + rc.top, g_ww.sy, C_CUR);
    return TRUE;
}
static BOOL WINAPI h_SetCursorPos(int x, int y)
{
    if (!EN) return ww_SetCursorPos(x, y);
    RECT rc; client_screen_rect(&rc);
    return ww_SetCursorPos(map_out(x, g_ww.sx, g_ww.offx, rc.left, C_CUR), map_out(y, g_ww.sy, g_ww.offy, rc.top, C_CUR));
}
static HWND WINAPI h_SetFocus(HWND h) { return EN ? ww_GetFocus() : ww_SetFocus(h); }
static BOOL WINAPI h_SetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT fl)
{
    if (EN && (after == HWND_TOPMOST || (fl & 3) != 3)) return TRUE;
    return ww_SetWindowPos(h, after, x, y, cx, cy, fl);
}
static BOOL WINAPI h_MoveWindow(HWND h, int x, int y, int w, int hh, BOOL rep)
{
    if (!EN) return ww_MoveWindow(h, x, y, w, hh, rep);
    if (!(ww_GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return TRUE;
    return ww_MoveWindow(h, g_ww.offx, g_ww.offy, map_size(g_ww.W, g_ww.sx), map_size(g_ww.H, g_ww.sy), rep);
}
static BOOL mode_rect(LPRECT r) { if (!r) return FALSE; r->left = 0; r->top = 0; r->right = g_ww.W; r->bottom = g_ww.H; return TRUE; }
static BOOL WINAPI h_GetClientRect(HWND h, LPRECT r) { return EN ? mode_rect(r) : ww_GetClientRect(h, r); }
static BOOL WINAPI h_GetWindowRect(HWND h, LPRECT r) { return EN ? mode_rect(r) : ww_GetWindowRect(h, r); }
static BOOL WINAPI h_ClientToScreen(HWND h, LPPOINT p) { return EN ? TRUE : ww_ClientToScreen(h, p); }
static BOOL WINAPI h_ScreenToClient(HWND h, LPPOINT p) { return EN ? TRUE : ww_ScreenToClient(h, p); }
static BOOL WINAPI h_GetWindowPlacement(HWND h, WINDOWPLACEMENT *wp) { return EN ? (wp ? mode_rect(&wp->rcNormalPosition) : FALSE) : ww_GetWindowPlacement(h, wp); }
static int WINAPI h_GetSystemMetrics(int i)
{
    if (EN) { if (i == SM_CXSCREEN) return g_ww.W; if (i == SM_CYSCREEN) return g_ww.H; if (i == SM_CMONITORS) return 1; }
    return ww_GetSystemMetrics(i);
}
static int WINAPI h_GetClipBox(HDC dc, LPRECT r)
{
    if (EN) { HWND w = ww_WindowFromDC(dc); if (r && w == g_ww.hwnd) { mode_rect(r); return SIMPLEREGION; } }
    return ww_GetClipBox(dc, r);
}
static HDC WINAPI h_BeginPaint(HWND h, LPPAINTSTRUCT ps)
{
    if (!EN) return ww_BeginPaint(h, ps);
    HDC r = ww_BeginPaint(h, ps);
    if (!ps || h != g_ww.hwnd) return NULL;      /* the wrapper's: BeginPaint on another window answers 0 */
    mode_rect(&ps->rcPaint);
    return r;
}
static void map_mouse_lparam(MSG *m)
{
    uint32_t lp = (uint32_t)m->lParam;
    int32_t x = map_in((int32_t)(lp & 0xffff), g_ww.offx, g_ww.sx, C_MSG);
    int32_t y = map_in((int32_t)(((int32_t)lp >> 16) & 0xffff), g_ww.offy, g_ww.sy, C_MSG);
    m->lParam = (LPARAM)((uint32_t)y << 16 | (uint32_t)x);
}
static BOOL WINAPI h_PeekMessageA(LPMSG m, HWND h, UINT a, UINT b, UINT rm)
{
    BOOL r = ww_PeekMessageA(m, h, a, b, rm);
    if (r != 1 || !m || !EN) return r;
    UINT k = m->message;
    if (k >= WM_MOUSEMOVE && k <= WM_MOUSEWHEEL) { map_mouse_lparam(m); m->wParam |= 0x80; }   /* 0x200..0x20a: marked as mapped */
    else if (k == WM_MOVE) m->lParam = 0;
    else if (k == WM_SIZE) m->lParam = (LPARAM)((uint32_t)g_ww.H << 16 | (uint32_t)g_ww.W);
    else if ((k == WM_WINDOWPOSCHANGING || k == WM_WINDOWPOSCHANGED) && m->lParam) {
        WINDOWPOS *p = (WINDOWPOS *)m->lParam; p->x = 0; p->y = 0; p->cx = g_ww.W; p->cy = g_ww.H;
    }
    return r;
}
static HHOOK WINAPI h_SetWindowsHookExA(int id, HOOKPROC fn, HINSTANCE mod, DWORD tid)
{
    if (EN && id == WH_MOUSE) rh_log("own-ddraw: SetWindowsHookExA(WH_MOUSE): the wrapper's mouse-hook mapping is not emulated\n");
    return ww_SetWindowsHookExA(id, fn, mod, tid);
}
static HWND WINAPI h_CreateWindowExA(DWORD ex, LPCSTR c, LPCSTR n, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID lp)
{
    if (w == g_ww.W && h == g_ww.H) { w = g_ww.desk_w; h = g_ww.desk_h; }   /* no enabled test, as the wrapper's */
    return ww_CreateWindowExA(ex, c, n, st, x, y, w, h, p, m, i, lp);
}
static BOOL WINAPI h_ClipCursor(const RECT *r) { return EN ? TRUE : ww_ClipCursor(r); }
static BOOL WINAPI h_ShowWindow(HWND h, int cmd) { return (EN && h == g_ww.hwnd && cmd == SW_MAXIMIZE) ? TRUE : ww_ShowWindow(h, cmd); }
static HWND WINAPI h_SetCapture(HWND h) { return EN ? NULL : ww_SetCapture(h); }

/* the wrapper's window procedure (0x18044100), in front of retail's */
static LRESULT CALLBACK ww_front(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    WNDPROC nx = g_ww.retail_proc;
    switch (m) {
    case WM_ACTIVATE: if (LOWORD(wp)) break; /* fall through */
    case WM_KILLFOCUS: ww_ClipCursor(NULL); g_ww.clip = 0; break;
    case WM_MOVE: lp = 0; break;
    case WM_SIZE: lp = (LPARAM)((uint32_t)g_ww.H << 16 | (uint32_t)g_ww.W); break;
    case WM_WINDOWPOSCHANGING: return 0;
    case 0x500: return 0;   /* the wrapper's own cross-thread device requests: never retail's */
    default:
        if (m >= WM_MOUSEMOVE && m <= WM_MOUSEWHEEL) {
            if ((m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN) && !g_ww.clip) {
                RECT r = { g_ww.offx, g_ww.offy, 0, 0 };
                r.right = map_out(g_ww.W, g_ww.sx, g_ww.offx, 0, C_MSG);   /* W*s + off + 0.5 (the wrapper: fild m64; the same for W < 2^31) */
                r.bottom = map_out(g_ww.H, g_ww.sy, g_ww.offy, 0, C_MSG);
                ww_ClientToScreen(h, (POINT *)&r.left); ww_ClientToScreen(h, (POINT *)&r.right);
                ww_ClipCursor(&r); g_ww.clip = 1;
            }
            if (wp & 0x80) wp &= ~(WPARAM)0x80;
            else { MSG t; t.lParam = lp; map_mouse_lparam(&t); lp = t.lParam; }
        }
        break;
    }
    return ww_CallWindowProcA(nx, h, m, wp, lp);
}

static const struct { const char *name; void *h; int sgl; } g_hooks[] = {
    { "SetWindowLongA", (void *)h_SetWindowLongA, 1 }, { "GetWindowLongA", (void *)h_GetWindowLongA }, { "GetCursorPos", (void *)h_GetCursorPos },
    { "SetCursorPos", (void *)h_SetCursorPos }, { "SetFocus", (void *)h_SetFocus }, { "SetWindowPos", (void *)h_SetWindowPos },
    { "MoveWindow", (void *)h_MoveWindow, 1 }, { "GetClientRect", (void *)h_GetClientRect }, { "GetWindowRect", (void *)h_GetWindowRect },
    { "ClientToScreen", (void *)h_ClientToScreen, 1 }, { "ScreenToClient", (void *)h_ScreenToClient }, { "GetWindowPlacement", (void *)h_GetWindowPlacement },
    { "GetSystemMetrics", (void *)h_GetSystemMetrics }, { "GetClipBox", (void *)h_GetClipBox }, { "BeginPaint", (void *)h_BeginPaint },
    { "PeekMessageA", (void *)h_PeekMessageA }, { "SetWindowsHookExA", (void *)h_SetWindowsHookExA }, { "CreateWindowExA", (void *)h_CreateWindowExA },
    { "ClipCursor", (void *)h_ClipCursor }, { "ShowWindow", (void *)h_ShowWindow }, { "SetCapture", (void *)h_SetCapture },
};
#define NHOOKS ((int)(sizeof g_hooks / sizeof g_hooks[0]))
static void *g_hook_thunk[NHOOKS];
static struct { uint32_t base; uint32_t orig[NHOOKS]; } g_saved[2];   /* [0] the exe, [1] the SGL image it was taken from */
/* patch (on) or restore (off) one module's imports: user32 / gdi32 by name */
static int ww_patch_mod(const char *mod, int sgl, int on)
{
    rh_mod_t *m = rh_mod_by_name(mod);
    if (!m || m->unloaded) return 0;
    uint8_t *b = (uint8_t *)(uintptr_t)m->base;
    IMAGE_NT_HEADERS32 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *idd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    int n = 0;
    if (on && g_saved[sgl].base != m->base) { memset(&g_saved[sgl], 0, sizeof g_saved[sgl]); g_saved[sgl].base = m->base; }
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(b + idd->VirtualAddress); d->Name; d++) {
        const char *dll = (const char *)(b + d->Name);
        if (_stricmp(dll, "user32.dll") && _stricmp(dll, "gdi32.dll")) continue;
        IMAGE_THUNK_DATA32 *ilt = (void *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA32 *iat = (void *)(b + d->FirstThunk);
        for (; ilt->u1.AddressOfData; ilt++, iat++) {
            if (ilt->u1.Ordinal & IMAGE_ORDINAL_FLAG32) continue;
            const char *nm = (const char *)((IMAGE_IMPORT_BY_NAME *)(b + ilt->u1.AddressOfData))->Name;
            for (int k = 0; k < NHOOKS; k++) {
                if (strcmp(nm, g_hooks[k].name) || (sgl && !g_hooks[k].sgl)) continue;
                uint32_t th = (uint32_t)(uintptr_t)g_hook_thunk[k];
                DWORD old; VirtualProtect(&iat->u1.Function, 4, PAGE_READWRITE, &old);
                if (on && iat->u1.Function != th) { g_saved[sgl].orig[k] = iat->u1.Function; iat->u1.Function = th; n++; }
                else if (!on && iat->u1.Function == th && g_saved[sgl].orig[k]) { iat->u1.Function = g_saved[sgl].orig[k]; n++; }
                VirtualProtect(&iat->u1.Function, 4, old, &old);
            }
        }
    }
    return n;
}
static void ww_patch_all(int on, const char *why)
{
    int a = ww_patch_mod("Patrician3.exe", 0, on), b = ww_patch_mod("ddraw_Dll.dll", 1, on);
    if (a || b) DLOG("%s: exe %d + SGL %d imports %s (f%u)\n", why, a, b, on ? "patched" : "restored", g_frame);
}
static void ww_init(void)
{
    static int done; if (done) return; done = 1;
    ww_bind();
    for (int k = 0; k < NHOOKS; k++) g_hook_thunk[k] = rh_scrub_forward(g_hooks[k].h);
    g_front_thunk = rh_scrub_forward((void *)ww_front);
    g_ww.W = g_ww.desk_w = (int32_t)O.screen_w; g_ww.H = g_ww.desk_h = (int32_t)O.screen_h;   /* the wrapper's DllMain: the current mode */
    g_ww.sx = g_ww.sy = 1.0f;
    rh_snap_register("ddraw.ww", &g_ww, sizeof g_ww);
    rh_snap_register("ddraw.saved", g_saved, sizeof g_saved);
}
void rh_ddraw_attach(void)
{
    if (!O.own_ddraw) return;
    ww_init();
    ww_patch_all(1, "attach");
}
/* the 4:3 fit of the mode in the desktop (values as the wrapper's 0x180446c0 left them: rh-newgame census) */
static void ww_set_mode(int32_t w, int32_t h)
{
    g_ww.W = w; g_ww.H = h;
    volatile float fx = (float)g_ww.desk_w / (float)w, fy = (float)g_ww.desk_h / (float)h;   /* float spills: 1.6f, not 1.6 */
    float s = fx < fy ? fx : fy;
    g_ww.sx = g_ww.sy = s;
    g_ww.offx = (int32_t)(((double)g_ww.desk_w - (double)w * (double)s) / 2.0);
    g_ww.offy = (int32_t)(((double)g_ww.desk_h - (double)h * (double)s) / 2.0);
    DLOG("window layer: mode %dx%d in %dx%d: scale %.9g, offset %d,%d\n", w, h, g_ww.desk_w, g_ww.desk_h, (double)s, g_ww.offx, g_ww.offy);
}

/* ---- exports ---- */
static dd_t *g_dd_last;
static HRESULT WINAPI own_DirectDrawCreate(GUID *g, LPDIRECTDRAW *out, IUnknown *outer)
{
    (void)outer;
    vt_init();
    dd_t *d = rh_dev_alloc(sizeof *d);
    d->vt1 = g_vt_dd1; d->vt2 = g_vt_dd2; d->refs = 1;
    d->w = O.screen_w; d->h = O.screen_h; d->bpp = 32;
    *out = (LPDIRECTDRAW)&d->vt1;
    g_dd_last = d;
    ww_init(); g_ww.enabled = 1;   /* the wrapper's Direct3D object */
    DLOG("DirectDrawCreate(%p) -> %p (f%u)\n", (void *)g, (void *)d, g_frame);
    return DD_OK;
}
static HRESULT WINAPI own_DirectDrawEnumerateA(LPDDENUMCALLBACKA cb, LPVOID ctx)
{
    if (!cb) return DDERR_INVALIDPARAMS;
    static char *drv, *nm;   /* retail keeps the strings' copies, not the pointers; still: deterministic memory */
    if (!drv) { drv = rh_dev_alloc(32); strcpy(drv, "Primary Display Driver"); nm = rh_dev_alloc(16); strcpy(nm, "display"); }
    LPDDENUMCALLBACKA rcb = (LPDDENUMCALLBACKA)rh_scrub_reverse((void *)cb);
    rcb(NULL, drv, nm, ctx);
    return DD_OK;
}
void *rh_ddraw_export(const char *name)
{
    if ((uintptr_t)name < 0x10000) { rh_log("own-ddraw: import by ordinal %u: unresolved\n", (unsigned)(uintptr_t)name); return NULL; }
    if (!strcmp(name, "DirectDrawCreate")) return (void *)own_DirectDrawCreate;
    if (!strcmp(name, "DirectDrawEnumerateA")) return (void *)own_DirectDrawEnumerateA;
    rh_log("own-ddraw: import %s: unresolved\n", name);
    return NULL;
}

/* ---- IDirectDraw / IDirectDraw2 (one object, two method tables) ---- */
#define DD1(p) ((dd_t *)(p))
#define DD2(p) ((dd_t *)((uint8_t *)(p) - 4))
static HRESULT dd_qi(dd_t *d, REFIID r, void **o)
{
    char b[40];
    if (IsEqualGUID(r, &RH_IID_IUnknown) || IsEqualGUID(r, &IID_IDirectDraw)) { *o = &d->vt1; d->refs++; return DD_OK; }
    if (IsEqualGUID(r, &IID_IDirectDraw2)) { *o = &d->vt2; d->refs++; return DD_OK; }
    rh_log("own-ddraw: IDirectDraw::QueryInterface(%s): E_NOINTERFACE\n", guid_str(r, b));
    *o = NULL; return E_NOINTERFACE;
}
static ULONG dd_release(dd_t *d)
{
    ULONG r = --d->refs;
    if (!r) {
        DLOG("IDirectDraw %p freed (f%u)\n", (void *)d, g_frame);
        if (d == g_dd_last) { g_ww.W = g_ww.desk_w; g_ww.H = g_ww.desk_h; }
        ww_patch_all(0, "release");
        rh_dev_free(d);
    }
    return r;
}
static HRESULT dd_enum_modes(DWORD fl, LPDDSURFACEDESC filt, LPVOID ctx, LPDDENUMMODESCALLBACK cb)
{
    LPDDENUMMODESCALLBACK rcb = (LPDDENUMMODESCALLBACK)rh_scrub_reverse((void *)cb);
    int hz = (fl & DDEDM_REFRESHRATES) != 0, n = hz ? REF_DD_MODES_HZ_N : REF_DD_MODES_N;
    if (filt) DLOG("EnumDisplayModes with a filter (flags %08lx): ignored\n", (unsigned long)filt->dwFlags);
    DDSURFACEDESC *d = rh_dev_alloc(sizeof *d);   /* the callback's desc: deterministic memory, not the host's stack */
    for (int i = 0; i < n; i++) {
        uint32_t w = hz ? REF_DD_MODES_HZ[i].w : REF_DD_MODES[i].w, h = hz ? REF_DD_MODES_HZ[i].h : REF_DD_MODES[i].h;
        uint32_t bpp = hz ? REF_DD_MODES_HZ[i].bpp : REF_DD_MODES[i].bpp, f = hz ? REF_DD_MODES_HZ[i].hz : 0;
        memset(d, 0, sizeof *d);
        d->dwSize = sizeof *d; d->dwFlags = 0x4100e; d->dwHeight = h; d->dwWidth = w; d->lPitch = (LONG)(w * bpp / 8); d->dwRefreshRate = f;
        pf_for(bpp, &d->ddpfPixelFormat);
        if (rcb(d, ctx) == DDENUMRET_CANCEL) break;
    }
    rh_dev_free(d);
    return DD_OK;
}
static HRESULT dd_get_caps(LPDDCAPS hw, LPDDCAPS hel)
{
    LPDDCAPS c[2] = { hw, hel };
    for (int i = 0; i < 2; i++) {
        if (!c[i]) continue;
        DWORD n = c[i]->dwSize;
        if (n < 4 || n > sizeof REF_DD_CAPS) { rh_log("own-ddraw: GetCaps dwSize %lu\n", (unsigned long)n); return DDERR_INVALIDPARAMS; }
        memcpy(c[i], REF_DD_CAPS, n); c[i]->dwSize = n;
    }
    return DD_OK;
}
static HRESULT dd_get_mode(dd_t *d, LPDDSURFACEDESC o)
{
    DWORD sz = o->dwSize;
    memset(o, 0, sz == sizeof(DDSURFACEDESC2) ? sizeof(DDSURFACEDESC2) : sizeof(DDSURFACEDESC));
    o->dwSize = sz; o->dwFlags = 0x100e; o->dwWidth = d->w; o->dwHeight = d->h; o->lPitch = (LONG)(d->w * d->bpp / 8);
    pf_for(d->bpp, &o->ddpfPixelFormat);
    return DD_OK;
}
static HRESULT dd_create_surface(dd_t *dd, LPDDSURFACEDESC in, LPDIRECTDRAWSURFACE *out);
static HRESULT dd_create_clipper(LPDIRECTDRAWCLIPPER *out)
{
    clip_t *c = rh_dev_alloc(sizeof *c); c->vt = g_vt_clip; c->refs = 1; *out = (LPDIRECTDRAWCLIPPER)c;
    DLOG("CreateClipper -> %p\n", (void *)c);
    return DD_OK;
}
static HRESULT dd_create_palette(DWORD fl, LPPALETTEENTRY e, LPDIRECTDRAWPALETTE *out)
{
    pal_t *p = rh_dev_alloc(sizeof *p); p->vt = g_vt_pal; p->refs = 1; p->caps = fl;
    if (e) memcpy(p->e, e, (fl & DDPCAPS_8BIT) ? 256 * sizeof *e : 16 * sizeof *e);
    *out = (LPDIRECTDRAWPALETTE)p;
    DLOG("CreatePalette(%08lx) -> %p\n", (unsigned long)fl, (void *)p);
    return DD_OK;
}
static HRESULT dd_set_coop(dd_t *d, HWND h, DWORD fl)
{
    DLOG("SetCooperativeLevel(%p, %08lx) (f%u)\n", (void *)h, (unsigned long)fl, g_frame);
    d->hwnd = h; d->coop = fl;
    HWND w = IsWindow(h) ? h : GetActiveWindow();
    g_ww.hwnd = w;
    int normal = (fl & (DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN)) == 0;
    if ((ww_GetWindowLongA(w, GWL_STYLE) & WS_CHILD) && normal) { g_ww.sub_off = 1; ww_patch_all(0, "coop (child window)"); }
    else ww_patch_all(1, "coop");
    if (!normal && !g_ww.subclassed && w) { g_ww.retail_proc = (WNDPROC)(uintptr_t)rh_display_own_subclass(w, (WNDPROC)g_front_thunk); g_ww.subclassed = 1; }
    return DD_OK;
}
static HRESULT dd_set_mode(dd_t *d, DWORD w, DWORD h, DWORD bpp)
{
    DLOG("SetDisplayMode(%lu, %lu, %lu) (f%u)\n", (unsigned long)w, (unsigned long)h, (unsigned long)bpp, g_frame);
    d->w = w; d->h = h; d->bpp = bpp; d->mode_set = 1;
    g_ww.enabled = 1; ww_set_mode((int32_t)w, (int32_t)h);
    return DD_OK;
}
static HRESULT dd_restore_mode(dd_t *d)
{
    DLOG("RestoreDisplayMode (f%u)\n", g_frame);
    d->w = O.screen_w; d->h = O.screen_h; d->bpp = 32; d->mode_set = 0;
    g_ww.enabled = 0;
    return DD_OK;
}

#define DD_COMMON(I, CAST) \
static HRESULT WINAPI I##_x_QueryInterface(I *p, REFIID r, void **o) { return dd_qi(CAST(p), r, o); } \
static ULONG WINAPI I##_x_AddRef(I *p) { return ++CAST(p)->refs; } \
static ULONG WINAPI I##_x_Release(I *p) { return dd_release(CAST(p)); } \
static HRESULT WINAPI I##_x_CreateClipper(I *p, DWORD f, LPDIRECTDRAWCLIPPER *o, IUnknown *u) { (void)p; (void)f; (void)u; return dd_create_clipper(o); } \
static HRESULT WINAPI I##_x_CreatePalette(I *p, DWORD f, LPPALETTEENTRY e, LPDIRECTDRAWPALETTE *o, IUnknown *u) { (void)p; (void)u; return dd_create_palette(f, e, o); } \
static HRESULT WINAPI I##_x_CreateSurface(I *p, LPDDSURFACEDESC d, LPDIRECTDRAWSURFACE *o, IUnknown *u) { (void)u; return dd_create_surface(CAST(p), d, o); } \
static HRESULT WINAPI I##_x_EnumDisplayModes(I *p, DWORD f, LPDDSURFACEDESC d, LPVOID c, LPDDENUMMODESCALLBACK cb) { (void)p; return dd_enum_modes(f, d, c, cb); } \
static HRESULT WINAPI I##_x_GetCaps(I *p, LPDDCAPS a, LPDDCAPS b) { (void)p; return dd_get_caps(a, b); } \
static HRESULT WINAPI I##_x_GetDisplayMode(I *p, LPDDSURFACEDESC d) { return dd_get_mode(CAST(p), d); } \
static HRESULT WINAPI I##_x_GetMonitorFrequency(I *p, LPDWORD f) { (void)p; *f = 0; return DD_OK; } \
static HRESULT WINAPI I##_x_RestoreDisplayMode(I *p) { return dd_restore_mode(CAST(p)); } \
static HRESULT WINAPI I##_x_SetCooperativeLevel(I *p, HWND h, DWORD f) { return dd_set_coop(CAST(p), h, f); } \
static HRESULT WINAPI I##_x_WaitForVerticalBlank(I *p, DWORD f, HANDLE e) { (void)p; (void)f; (void)e; return DD_OK; } \
static HRESULT WINAPI I##_x_Compact(I *p) { (void)p; return DD_OK; } \
static HRESULT WINAPI I##_x_FlipToGDISurface(I *p) { (void)p; return DD_OK; }
DD_COMMON(IDirectDraw, DD1)
DD_COMMON(IDirectDraw2, DD2)
static HRESULT WINAPI IDirectDraw_x_SetDisplayMode(IDirectDraw *p, DWORD w, DWORD h, DWORD b) { return dd_set_mode(DD1(p), w, h, b); }
static HRESULT WINAPI IDirectDraw2_x_SetDisplayMode(IDirectDraw2 *p, DWORD w, DWORD h, DWORD b, DWORD hz, DWORD f)
{ (void)hz; (void)f; return dd_set_mode(DD2(p), w, h, b); }
static HRESULT WINAPI IDirectDraw2_x_GetAvailableVidMem(IDirectDraw2 *p, LPDDSCAPS c, LPDWORD tot, LPDWORD fr)
{ (void)p; (void)c; if (tot) *tot = REF_DD_CAPS[15]; if (fr) *fr = REF_DD_CAPS[16]; return DD_OK; }

/* ---- surfaces ---- */
static surf_t *surf_new(uint32_t w, uint32_t h, uint32_t bpp, DWORD caps, DWORD flags)
{
    surf_t *s = rh_dev_alloc(sizeof *s);
    s->vt = g_vt_surf; s->refs = 1;
    uint32_t pitch = w * bpp / 8;
    s->size = pitch * h;
    s->bits = rh_dev_alloc(s->size ? s->size : 4);
    DDSURFACEDESC *d = &s->d;
    d->dwSize = sizeof *d; d->dwFlags = flags; d->dwWidth = w; d->dwHeight = h; d->lPitch = (LONG)pitch;
    d->ddsCaps.dwCaps = caps; d->lpSurface = s->bits;
    pf_for(bpp, &d->ddpfPixelFormat);
    return s;
}
static HRESULT dd_create_surface(dd_t *dd, LPDDSURFACEDESC in, LPDIRECTDRAWSURFACE *out)
{
    DWORD fl = in->dwFlags, caps = (fl & DDSD_CAPS) ? in->ddsCaps.dwCaps : 0;
    if (in->dwSize == sizeof(DDSURFACEDESC2)) caps = ((LPDDSURFACEDESC2)in)->ddsCaps.dwCaps;   /* the SGL's copy surface passes a v2 desc */
    surf_t *s;
    if (caps & DDSCAPS_PRIMARYSURFACE) {
        DWORD nb = (fl & DDSD_BACKBUFFERCOUNT) ? in->dwBackBufferCount : 0;
        DWORD pc = caps | DDSCAPS_FRONTBUFFER | DDSCAPS_3DDEVICE;
        s = surf_new(dd->w, dd->h, dd->bpp, pc, 0x102f);
        s->d.dwBackBufferCount = nb;
        if (nb) {
            if (nb > 1) rh_log("own-ddraw: %lu back buffers asked: one made\n", (unsigned long)nb);
            DWORD bc = (caps & ~(DDSCAPS_PRIMARYSURFACE | DDSCAPS_COMPLEX | DDSCAPS_FRONTBUFFER)) | DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE;
            surf_t *b = surf_new(dd->w, dd->h, dd->bpp, bc, 0x102f);
            s->back = b; b->front = s;
        }
    } else {
        uint32_t w = in->dwWidth, h = in->dwHeight, bpp = dd->bpp;
        if (!(fl & DDSD_WIDTH) || !(fl & DDSD_HEIGHT)) { rh_log("own-ddraw: CreateSurface without a size (flags %08lx caps %08lx)\n", (unsigned long)fl, (unsigned long)caps); return DDERR_INVALIDPARAMS; }
        if (fl & DDSD_PIXELFORMAT) {
            const DDPIXELFORMAT *pf = in->dwSize == sizeof(DDSURFACEDESC2) ? &((LPDDSURFACEDESC2)in)->ddpfPixelFormat : &in->ddpfPixelFormat;
            if (pf->dwFlags & DDPF_RGB) bpp = pf->dwRGBBitCount;
        }
        if (caps & DDSCAPS_ZBUFFER) { rh_log("own-ddraw: CreateSurface z-buffer: unsupported\n"); return DDERR_UNSUPPORTED; }
        if (!(caps & (DDSCAPS_SYSTEMMEMORY | DDSCAPS_VIDEOMEMORY))) caps |= DDSCAPS_VIDEOMEMORY;
        s = surf_new(w, h, bpp, caps, 0x100f);
    }
    DLOG("CreateSurface(flags %08lx caps %08lx %lux%lu) -> %p %lux%lux%lu caps %08lx%s (f%u)\n", (unsigned long)fl, (unsigned long)in->ddsCaps.dwCaps,
         (unsigned long)in->dwWidth, (unsigned long)in->dwHeight, (void *)s, (unsigned long)s->d.dwWidth, (unsigned long)s->d.dwHeight,
         (unsigned long)s->d.ddpfPixelFormat.dwRGBBitCount, (unsigned long)s->d.ddsCaps.dwCaps, s->back ? " + back" : "", g_frame);
    *out = (LPDIRECTDRAWSURFACE)s;
    return DD_OK;
}
#define SF(p) ((surf_t *)(p))
static void surf_free(surf_t *s)
{
    DLOG("surface %p freed (f%u)\n", (void *)s, g_frame);
    rh_dev_free(s->bits);
    rh_dev_free(s);
}
static HRESULT WINAPI IDirectDrawSurface_x_QueryInterface(IDirectDrawSurface *p, REFIID r, void **o)
{
    char b[40];
    if (IsEqualGUID(r, &RH_IID_IUnknown) || IsEqualGUID(r, &IID_IDirectDrawSurface)) { *o = p; SF(p)->refs++; return DD_OK; }
    rh_log("own-ddraw: IDirectDrawSurface::QueryInterface(%s): E_NOINTERFACE (f%u)\n", guid_str(r, b), g_frame);
    *o = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI IDirectDrawSurface_x_AddRef(IDirectDrawSurface *p) { return ++SF(p)->refs; }
static ULONG WINAPI IDirectDrawSurface_x_Release(IDirectDrawSurface *p)
{
    surf_t *s = SF(p);
    ULONG r = --s->refs;
    if (r) return r;
    if (s->front) { s->front->back = NULL; }      /* a back buffer released after its primary let go of it */
    if (s->back) {                                /* the primary takes its implicit back buffer along */
        surf_t *b = s->back; b->front = NULL;
        if (b->refs <= 1) surf_free(b); else b->refs--;
    }
    surf_free(s);
    return 0;
}
static HRESULT WINAPI IDirectDrawSurface_x_GetAttachedSurface(IDirectDrawSurface *p, LPDDSCAPS c, LPDIRECTDRAWSURFACE *o)
{
    surf_t *s = SF(p);
    if (!s->back || !(c->dwCaps & (DDSCAPS_BACKBUFFER | DDSCAPS_FLIP))) {
        rh_log("own-ddraw: GetAttachedSurface(%08lx) on %p: not found\n", (unsigned long)c->dwCaps, (void *)s);
        *o = NULL; return DDERR_NOTFOUND;
    }
    s->back->refs++;
    *o = (LPDIRECTDRAWSURFACE)s->back;
    return DD_OK;
}
static HRESULT WINAPI IDirectDrawSurface_x_GetCaps(IDirectDrawSurface *p, LPDDSCAPS c) { *c = SF(p)->d.ddsCaps; return DD_OK; }
static void copy_desc(const surf_t *s, LPDDSURFACEDESC o)
{
    DWORD sz = o->dwSize;
    if (sz == sizeof(DDSURFACEDESC2)) {
        LPDDSURFACEDESC2 d2 = (LPDDSURFACEDESC2)o;
        memset(d2, 0, sizeof *d2);
        memcpy(d2, &s->d, offsetof(DDSURFACEDESC, ddpfPixelFormat));
        d2->ddpfPixelFormat = s->d.ddpfPixelFormat; d2->ddsCaps.dwCaps = s->d.ddsCaps.dwCaps;
    } else *o = s->d;
    o->dwSize = sz;
}
static HRESULT WINAPI IDirectDrawSurface_x_GetSurfaceDesc(IDirectDrawSurface *p, LPDDSURFACEDESC o)
{
    if (o->dwSize != sizeof(DDSURFACEDESC) && o->dwSize != sizeof(DDSURFACEDESC2)) return DDERR_INVALIDPARAMS;
    copy_desc(SF(p), o);
    return DD_OK;
}
static HRESULT WINAPI IDirectDrawSurface_x_GetPixelFormat(IDirectDrawSurface *p, LPDDPIXELFORMAT o) { *o = SF(p)->d.ddpfPixelFormat; return DD_OK; }
static HRESULT WINAPI IDirectDrawSurface_x_Lock(IDirectDrawSurface *p, LPRECT r, LPDDSURFACEDESC o, DWORD f, HANDLE e)
{
    (void)f; (void)e;
    surf_t *s = SF(p);
    if (o->dwSize != sizeof(DDSURFACEDESC) && o->dwSize != sizeof(DDSURFACEDESC2)) return DDERR_INVALIDPARAMS;
    copy_desc(s, o);
    if (r) {
        uint8_t *at = s->bits + r->top * s->d.lPitch + r->left * (s->d.ddpfPixelFormat.dwRGBBitCount / 8);
        if (o->dwSize == sizeof(DDSURFACEDESC2)) ((LPDDSURFACEDESC2)o)->lpSurface = at; else o->lpSurface = at;
    }
    s->locks++;
    return DD_OK;
}
static HRESULT WINAPI IDirectDrawSurface_x_Unlock(IDirectDrawSurface *p, LPVOID a) { (void)a; if (SF(p)->locks) SF(p)->locks--; return DD_OK; }
static HRESULT WINAPI IDirectDrawSurface_x_IsLost(IDirectDrawSurface *p) { (void)p; return DD_OK; }
static HRESULT WINAPI IDirectDrawSurface_x_Restore(IDirectDrawSurface *p) { (void)p; return DD_OK; }
static HRESULT WINAPI IDirectDrawSurface_x_SetClipper(IDirectDrawSurface *p, LPDIRECTDRAWCLIPPER c) { SF(p)->clipper = c; return DD_OK; }
static HRESULT WINAPI IDirectDrawSurface_x_GetClipper(IDirectDrawSurface *p, LPDIRECTDRAWCLIPPER *c)
{ if (!SF(p)->clipper) return DDERR_NOCLIPPERATTACHED; *c = SF(p)->clipper; ((clip_t *)*c)->refs++; return DD_OK; }
static HRESULT WINAPI IDirectDrawSurface_x_SetPalette(IDirectDrawSurface *p, LPDIRECTDRAWPALETTE pl) { SF(p)->palette = pl; return DD_OK; }
static HRESULT WINAPI IDirectDrawSurface_x_Flip(IDirectDrawSurface *p, LPDIRECTDRAWSURFACE t, DWORD f)
{
    (void)t; (void)f;
    surf_t *s = SF(p);
    if (!s->back) return DDERR_NOTFLIPPABLE;
    static int warned; if (!warned++) rh_log("own-ddraw: Flip (f%u): buffers swapped\n", g_frame);
    uint8_t *x = s->bits; s->bits = s->back->bits; s->back->bits = x;
    s->d.lpSurface = s->bits; s->back->d.lpSurface = s->back->bits;
    return DD_OK;
}
static int rect_ok(const RECT *r, const surf_t *s)
{ return r->left >= 0 && r->top >= 0 && r->right <= (LONG)s->d.dwWidth && r->bottom <= (LONG)s->d.dwHeight && r->left < r->right && r->top < r->bottom; }
static void fill(surf_t *d, const RECT *r, uint32_t c)
{
    int bpp = (int)d->d.ddpfPixelFormat.dwRGBBitCount / 8;
    for (LONG y = r->top; y < r->bottom; y++) {
        uint8_t *row = d->bits + y * d->d.lPitch + r->left * bpp;
        for (LONG x = 0; x < r->right - r->left; x++)
            if (bpp == 4) ((uint32_t *)row)[x] = c; else if (bpp == 2) ((uint16_t *)row)[x] = (uint16_t)c; else row[x] = (uint8_t)c;
    }
}
static HRESULT WINAPI IDirectDrawSurface_x_Blt(IDirectDrawSurface *p, LPRECT dr, LPDIRECTDRAWSURFACE src, LPRECT sr, DWORD f, LPDDBLTFX fx)
{
    surf_t *d = SF(p), *s = SF(src);
    RECT D = { 0, 0, (LONG)d->d.dwWidth, (LONG)d->d.dwHeight }, S;
    (void)sr;
    if (dr) D = *dr;
    S = s ? (RECT){ 0, 0, (LONG)s->d.dwWidth, (LONG)s->d.dwHeight } : D;
    if (s && sr) S = *sr;
    if (!rect_ok(&D, d)) {
        /* the SGL blits its back buffer to the primary at the window's CLIENT position (3,26 under a caption): the
         * wrapper accepts that; here the part on the surface is copied (unstretched blits only) */
        static int n; if (n++ < 4) rh_log("own-ddraw: Blt dest rect %ld,%ld..%ld,%ld clipped to %lux%lu (f%u)\n", D.left, D.top, D.right, D.bottom, (unsigned long)d->d.dwWidth, (unsigned long)d->d.dwHeight, g_frame);
        LONG cl = D.left < 0 ? -D.left : 0, ct = D.top < 0 ? -D.top : 0;
        LONG cr = D.right > (LONG)d->d.dwWidth ? D.right - (LONG)d->d.dwWidth : 0, cb = D.bottom > (LONG)d->d.dwHeight ? D.bottom - (LONG)d->d.dwHeight : 0;
        if (s && (S.right - S.left != D.right - D.left || S.bottom - S.top != D.bottom - D.top) && (cl | ct | cr | cb)) return DDERR_INVALIDRECT;
        D.left += cl; D.top += ct; D.right -= cr; D.bottom -= cb;
        S.left += cl; S.top += ct; S.right -= cr; S.bottom -= cb;
        if (D.left >= D.right || D.top >= D.bottom) return DD_OK;
    }
    DWORD known = DDBLT_WAIT | DDBLT_COLORFILL | DDBLT_ASYNC;
    if (f & ~known) { static int n; if (n++ < 8) rh_log("own-ddraw: Blt flags %08lx: %08lx ignored (f%u)\n", (unsigned long)f, (unsigned long)(f & ~known), g_frame); }
    if (f & DDBLT_COLORFILL) { fill(d, &D, fx ? fx->dwFillColor : 0); return DD_OK; }
    if (!s) return DDERR_INVALIDPARAMS;
    if (!rect_ok(&S, s)) return DDERR_INVALIDRECT;
    if (s->d.ddpfPixelFormat.dwRGBBitCount != d->d.ddpfPixelFormat.dwRGBBitCount) {
        static int n; if (n++ < 8) rh_log("own-ddraw: Blt between %lu and %lu bpp: unsupported\n", (unsigned long)s->d.ddpfPixelFormat.dwRGBBitCount, (unsigned long)d->d.ddpfPixelFormat.dwRGBBitCount);
        return DDERR_UNSUPPORTED;
    }
    int bpp = (int)d->d.ddpfPixelFormat.dwRGBBitCount / 8;
    LONG dw = D.right - D.left, dh = D.bottom - D.top, sw = S.right - S.left, sh = S.bottom - S.top;
    if (dw == sw && dh == sh) {
        if (s == d && D.top > S.top) {   /* overlapping, downward: bottom-up */
            for (LONG y = dh - 1; y >= 0; y--) memmove(d->bits + (D.top + y) * d->d.lPitch + D.left * bpp, s->bits + (S.top + y) * s->d.lPitch + S.left * bpp, (size_t)dw * bpp);
        } else
            for (LONG y = 0; y < dh; y++) memmove(d->bits + (D.top + y) * d->d.lPitch + D.left * bpp, s->bits + (S.top + y) * s->d.lPitch + S.left * bpp, (size_t)dw * bpp);
        return DD_OK;
    }
    { static int n; if (n++ < 4) rh_log("own-ddraw: stretching Blt %ldx%ld -> %ldx%ld (nearest) (f%u)\n", sw, sh, dw, dh, g_frame); }
    for (LONG y = 0; y < dh; y++) {
        const uint8_t *srow = s->bits + (S.top + y * sh / dh) * s->d.lPitch;
        uint8_t *drow = d->bits + (D.top + y) * d->d.lPitch;
        for (LONG x = 0; x < dw; x++) memcpy(drow + (D.left + x) * bpp, srow + (S.left + x * sw / dw) * bpp, bpp);
    }
    return DD_OK;
}
static HRESULT WINAPI IDirectDrawSurface_x_BltFast(IDirectDrawSurface *p, DWORD x, DWORD y, LPDIRECTDRAWSURFACE src, LPRECT sr, DWORD t)
{
    surf_t *s = SF(src);
    if (t & ~(DDBLTFAST_WAIT)) { static int n; if (n++ < 8) rh_log("own-ddraw: BltFast trans %08lx ignored\n", (unsigned long)t); }
    RECT S = { 0, 0, (LONG)s->d.dwWidth, (LONG)s->d.dwHeight };
    if (sr) S = *sr;
    RECT D = { (LONG)x, (LONG)y, (LONG)x + S.right - S.left, (LONG)y + S.bottom - S.top };
    return IDirectDrawSurface_x_Blt(p, &D, src, &S, DDBLT_WAIT, NULL);
}

/* ---- clipper, palette ---- */
static HRESULT WINAPI IDirectDrawClipper_x_QueryInterface(IDirectDrawClipper *p, REFIID r, void **o)
{ char b[40]; if (IsEqualGUID(r, &RH_IID_IUnknown) || IsEqualGUID(r, &IID_IDirectDrawClipper)) { *o = p; ((clip_t *)p)->refs++; return DD_OK; }
  rh_log("own-ddraw: IDirectDrawClipper::QueryInterface(%s)\n", guid_str(r, b)); *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI IDirectDrawClipper_x_AddRef(IDirectDrawClipper *p) { return ++((clip_t *)p)->refs; }
static ULONG WINAPI IDirectDrawClipper_x_Release(IDirectDrawClipper *p) { clip_t *c = (clip_t *)p; ULONG r = --c->refs; if (!r) rh_dev_free(c); return r; }
static HRESULT WINAPI IDirectDrawClipper_x_SetHWnd(IDirectDrawClipper *p, DWORD f, HWND h) { (void)f; ((clip_t *)p)->hwnd = h; return DD_OK; }
static HRESULT WINAPI IDirectDrawClipper_x_GetHWnd(IDirectDrawClipper *p, HWND *h) { *h = ((clip_t *)p)->hwnd; return DD_OK; }
static HRESULT WINAPI IDirectDrawPalette_x_QueryInterface(IDirectDrawPalette *p, REFIID r, void **o)
{ char b[40]; if (IsEqualGUID(r, &RH_IID_IUnknown) || IsEqualGUID(r, &IID_IDirectDrawPalette)) { *o = p; ((pal_t *)p)->refs++; return DD_OK; }
  rh_log("own-ddraw: IDirectDrawPalette::QueryInterface(%s)\n", guid_str(r, b)); *o = NULL; return E_NOINTERFACE; }
static ULONG WINAPI IDirectDrawPalette_x_AddRef(IDirectDrawPalette *p) { return ++((pal_t *)p)->refs; }
static ULONG WINAPI IDirectDrawPalette_x_Release(IDirectDrawPalette *p) { pal_t *c = (pal_t *)p; ULONG r = --c->refs; if (!r) rh_dev_free(c); return r; }
static HRESULT WINAPI IDirectDrawPalette_x_GetEntries(IDirectDrawPalette *p, DWORD f, DWORD b, DWORD n, LPPALETTEENTRY e)
{ (void)f; if (b + n > 256) return DDERR_INVALIDPARAMS; memcpy(e, ((pal_t *)p)->e + b, n * sizeof *e); return DD_OK; }
static HRESULT WINAPI IDirectDrawPalette_x_SetEntries(IDirectDrawPalette *p, DWORD f, DWORD b, DWORD n, LPPALETTEENTRY e)
{ (void)f; if (b + n > 256) return DDERR_INVALIDPARAMS; memcpy(((pal_t *)p)->e + b, e, n * sizeof *e); return DD_OK; }

static void dd_note(int i);
#include "rh_ddraw_gen.h"
static void dd_note(int i)
{
    if (!g_dd_note_calls[i]++) rh_log("own-ddraw: %s defaulted (DDERR_UNSUPPORTED) at f%u\n", g_dd_note_names[i], g_frame);
}

/* method tables in the DEV region, entries = forward thunks (built once, in a fixed order) */
static void **mk_vt(void *const *src, int n)
{
    void **t = rh_dev_alloc((uint32_t)n * 4);
    for (int i = 0; i < n; i++) t[i] = rh_scrub_forward(src[i]);
    return t;
}
static void vt_init(void)
{
    if (g_vt_dd1) return;
    g_vt_dd1 = mk_vt(vt_IDirectDraw, VTN_IDirectDraw);
    g_vt_dd2 = mk_vt(vt_IDirectDraw2, VTN_IDirectDraw2);
    g_vt_surf = mk_vt(vt_IDirectDrawSurface, VTN_IDirectDrawSurface);
    g_vt_clip = mk_vt(vt_IDirectDrawClipper, VTN_IDirectDrawClipper);
    g_vt_pal = mk_vt(vt_IDirectDrawPalette, VTN_IDirectDrawPalette);
}

void rh_ddraw_own_report(void)
{
    if (!O.own_ddraw) return;
    for (int i = 0; i < DD_NOTE_COUNT; i++) if (g_dd_note_calls[i]) rh_log("own-ddraw: defaulted %s x%u\n", g_dd_note_names[i], g_dd_note_calls[i]);
}
