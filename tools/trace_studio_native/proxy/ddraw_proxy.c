/* OpenMare native Trace Studio — proxy ddraw_Dll.dll (SGL capture).
 *
 * A drop-in ddraw_Dll.dll staged in the game dir IN PLACE of the real Ascaron
 * SGL renderer (renamed to ddraw_Dll_orig.dll). Used by BOTH the port and retail
 * — both LoadLibrary "ddraw_dll.dll" by name and resolve 180 sgl_* exports, so
 * one proxy captures both sides with byte-identical semantics.
 *
 * Almost all 198 exports are pass-throughs forwarded straight to the real DLL by
 * the generated .def (`name = ddraw_Dll_orig.name`). Only TWO are intercepted as
 * exports: sgl_InitScreen (windowing + DEV_PARAMS + install the hook) and
 * sgl_SwapBuffer (frame delimiter + arm + finalize). The render program itself is
 * captured one layer down, at the SGL RASTERIZER CHOKEPOINT — the secondary
 * surface's blit/fill/clear vtable slots (15/24/25) — where every draw funnels
 * regardless of whether it came from the sgl_* exports, retail's C2DAnimation
 * scene-graph, or DrawText's per-glyph blits. Each hit records a self-contained
 * op group (+ snapshots the bound source bitmap, content-hash dedup'd) into a
 * flat container (sgltrace_format.h). See the RASTERIZER HOOK section below.
 *
 * Capture is windowed by present-count [capframe, capframe+capcount): the
 * harness arms the window (cfg for the port's deterministic frames, or the
 * OrSglArmWindowAt export at an anchor for retail's nondeterministic load
 * stretch). Outside the window NOTHING is recorded/snapshotted, so a long load
 * costs zero capture work. Each kept frame writes [new RES][scalar preamble]
 * [calls][Present] + a reference readback of the secondary surface.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include "../format/sgltrace_format.h"
#include "ordmap_generated.h"

#define ORIG_DLL "ddraw_Dll_orig.dll"

/* ── SGL surface/texture struct offsets (from docs/findings/ddraw-dll.md) ── */
#define OFF_BUF     0x18   /* pixel buffer base ptr */
#define OFF_W       0x20   /* u16 width  */
#define OFF_H       0x22   /* u16 height */
#define OFF_BPP     0x24   /* u8 bytes-per-pixel */
#define OFF_STRIDE  0x28   /* u32 stride (bytes/row) */
#define OFF_BLEND   0x37   /* u8 blend-mode byte */
#define RVA_SECONDARY 0x80b38  /* DAT_05080b38 — secondary surface ptr global */

/* ── logging / output path ── */
static FILE     *g_log;
static HINSTANCE g_self;
static char      g_cfg_out[MAX_PATH];
static unsigned  g_cfg_capframe = 0xFFFFFFFFu;
static unsigned  g_cfg_capcount = 1u;
static int       g_cfg_armwait;
static int       g_cfg_loaded;
/* Force the SGL screen dims so port + retail render at the SAME res/depth (a 1:1
 * diff). Default = the port's standard 1280x1024x32; a 32-bit secondary also shows
 * the port's 565 texel banding vs retail's true 888. force_w=0 disables forcing. */
static unsigned  g_cfg_force_w = 1280, g_cfg_force_h = 1024, g_cfg_force_bpp = 32;
/* Force the SGL InitScreen fullscreen arg → 0 (windowed). Default on (menu
 * captures rely on it). MUST be 0 for an INGAME capture: retail's fullscreen=1
 * takes the exclusive-DDraw surface-setup path the town-load world-build needs;
 * forcing 0 routes it onto the windowed-cooperative path, which renders the menu
 * fine but HANGS the in-game world-build (the SUBSCREEN→INGAME transition never
 * completes). With fs_force=0 the agent's force_windowed (D3D9 Windowed=1) keeps
 * the window hideable WITHOUT changing the SGL surface path — same as the proven
 * no-proxy INGAME control. See docs/findings/water-desaturation.md. */
static int       g_cfg_fs_force = 1;

static void load_cfg(void)
{
    if (g_cfg_loaded) return;
    g_cfg_loaded = 1;
    char dll[MAX_PATH]; DWORD n = GetModuleFileNameA(g_self, dll, sizeof dll);
    if (!n || n >= sizeof dll) return;
    char *slash = strrchr(dll, '\\'); if (!slash) return; slash[1] = 0;
    char cfg[MAX_PATH + 24]; snprintf(cfg, sizeof cfg, "%ssgltrace.cfg", dll);
    FILE *f = fopen(cfg, "r"); if (!f) return;
    char line[MAX_PATH + 32];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq) continue;
        *eq = 0; char *key = line, *val = eq + 1;
        size_t vl = strlen(val);
        while (vl && (val[vl-1]=='\n'||val[vl-1]=='\r'||val[vl-1]==' '||val[vl-1]=='\t')) val[--vl] = 0;
        if      (!strcmp(key, "capframe")) g_cfg_capframe = (unsigned)strtoul(val, NULL, 0);
        else if (!strcmp(key, "capcount")) { g_cfg_capcount = (unsigned)strtoul(val, NULL, 0); if (!g_cfg_capcount) g_cfg_capcount = 1u; }
        else if (!strcmp(key, "armwait"))  g_cfg_armwait = (int)strtoul(val, NULL, 0);
        else if (!strcmp(key, "fs_force"))  g_cfg_fs_force   = (int)strtoul(val, NULL, 0);
        else if (!strcmp(key, "force_w"))   g_cfg_force_w   = (unsigned)strtoul(val, NULL, 0);
        else if (!strcmp(key, "force_h"))   g_cfg_force_h   = (unsigned)strtoul(val, NULL, 0);
        else if (!strcmp(key, "force_bpp")) g_cfg_force_bpp = (unsigned)strtoul(val, NULL, 0);
        else if (!strcmp(key, "out") && *val) { snprintf(g_cfg_out, sizeof g_cfg_out, "%s", val); CreateDirectoryA(g_cfg_out, NULL); }
    }
    fclose(f);
}

/* Output to Windows-LOCAL NTFS (never the \\wsl.localhost 9p mount — writing the
 * container there throttles the engine). Default %LOCALAPPDATA%\openmare\trace. */
static void out_path(char *out, size_t n, const char *leaf)
{
    load_cfg();
    if (g_cfg_out[0]) { snprintf(out, n, "%s\\%s", g_cfg_out, leaf); return; }
    static char base[MAX_PATH]; static int inited;
    if (!inited) {
        const char *lad = getenv("LOCALAPPDATA");
        if (lad && *lad) {
            char a[MAX_PATH]; snprintf(a, sizeof a, "%s\\openmare", lad); CreateDirectoryA(a, NULL);
            snprintf(base, sizeof base, "%s\\openmare\\trace", lad); CreateDirectoryA(base, NULL);
        } else { char t[MAX_PATH]; GetTempPathA(sizeof t, t); snprintf(base, sizeof base, "%sopenmare_trace", t); CreateDirectoryA(base, NULL); }
        inited = 1;
    }
    snprintf(out, n, "%s\\%s", base, leaf);
}
static void plog(const char *fmt, ...)
{
    if (!g_log) { char p[MAX_PATH+24]; out_path(p, sizeof p, "sgltrace.log");
        g_log = fopen(p, "w"); if (!g_log) return; setvbuf(g_log, NULL, _IONBF, 0); }
    va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
}

/* ── real SGL exports we call through to (snapshot + passthrough) ── */
typedef int  (*fn_LockTexture)(void*, void*, int);
typedef void (*fn_UnlockTexture)(void*);
static HMODULE g_orig;
static void   *g_orig_base;
static fn_LockTexture   r_LockTexture;
static fn_UnlockTexture r_UnlockTexture;
/* the intercepted exports' real bodies, resolved by name (we tail-call them) */
#include "intercept_list.h"
#define X(name) static void *r_##name;
SGLT_INTERCEPTS
#undef X

static void resolve_real(void)
{
    if (g_orig) return;
    g_orig = GetModuleHandleA(ORIG_DLL);
    if (!g_orig) g_orig = LoadLibraryA(ORIG_DLL);
    if (!g_orig) { plog("FATAL: cannot load " ORIG_DLL "\n"); return; }
    g_orig_base = (void*)g_orig;
    r_LockTexture   = (fn_LockTexture)  (void*)GetProcAddress(g_orig, "sgl_LockTexture");
    r_UnlockTexture = (fn_UnlockTexture)(void*)GetProcAddress(g_orig, "sgl_UnlockTexture");
    #define X(name) r_##name = (void*)GetProcAddress(g_orig, #name);
    SGLT_INTERCEPTS
    #undef X
    plog("resolved real SGL exports from " ORIG_DLL " @ %p\n", g_orig_base);
}

/* ── capture state ── */
static FILE    *g_cap;
static unsigned g_capframe = 0xFFFFFFFFu, g_capcount = 1u;
static unsigned g_frame;            /* present-count (SwapBuffer) index */
static int      g_capturing;
static unsigned g_kept;
static int      g_dev_written;      /* DEV_PARAMS emitted yet? */
/* deferred DEV_PARAMS (from sgl_InitScreen, before the container opens) */
static uint32_t g_dev[SGLT_DEV_FIELDS];
static int      g_dev_have;

static int in_window(void) { return g_capframe != 0xFFFFFFFFu && g_frame >= g_capframe && g_frame < g_capframe + g_capcount; }
#define CAP (g_capturing && g_cap && in_window())

/* content-hash resource dedup (session-wide), fnv1a-64 over type+body */
#define MAXRES 65536
static uint64_t g_res_hash[MAXRES];
static int      g_res_id[MAXRES];
static int      g_n_res, g_next_resid;
#define FNV_SEED 0xcbf29ce484222325ull
static uint64_t fnv1a(const void *p, size_t n, uint64_t h)
{ const uint8_t *b = (const uint8_t*)p; for (size_t i=0;i<n;i++){h^=b[i];h*=0x100000001b3ull;} return h; }

/* reusable blob buffer for a RES body */
static uint8_t *g_bl; static size_t g_bl_len, g_bl_cap;
static void bl_reset(void){ g_bl_len = 0; }
static void bl_ensure(size_t n){ if(g_bl_len+n<=g_bl_cap)return; size_t c=g_bl_cap?g_bl_cap:(1u<<16); while(c<g_bl_len+n)c<<=1; g_bl=realloc(g_bl,c); g_bl_cap=c; }
static void bl_u(uint32_t v){ bl_ensure(4); memcpy(g_bl+g_bl_len,&v,4); g_bl_len+=4; }
static void bl_data(const void *p,size_t n){ bl_ensure(n); if(n)memcpy(g_bl+g_bl_len,p,n); g_bl_len+=n; }

static int dedup_or_write(uint32_t type, const uint8_t *body, size_t bodylen)
{
    uint64_t h = fnv1a(body, bodylen, fnv1a(&type, 4, FNV_SEED));
    for (int i=0;i<g_n_res;i++) if (g_res_hash[i]==h) return g_res_id[i];
    int id = g_next_resid++;
    sglt_wu(g_cap, type); sglt_wu(g_cap, (uint32_t)id);
    fwrite(body, 1, bodylen, g_cap);
    if (g_n_res < MAXRES) { g_res_hash[g_n_res]=h; g_res_id[g_n_res]=id; g_n_res++; }
    return id;
}

/* in-memory CALL buffer for the current (kept) frame; dropped/flushed per frame */
static uint8_t *g_cb; static size_t g_cb_len, g_cb_cap;
static void cb_ensure(size_t n){ if(g_cb_len+n<=g_cb_cap)return; size_t c=g_cb_cap?g_cb_cap:(1u<<20); while(c<g_cb_len+n)c<<=1; g_cb=realloc(g_cb,c); g_cb_cap=c; }
static void cb_u(uint32_t v){ cb_ensure(4); memcpy(g_cb+g_cb_len,&v,4); g_cb_len+=4; }
static void cb_f(float v){ uint32_t b; memcpy(&b,&v,4); cb_u(b); }
static void cb_data(const void *p,size_t n){ cb_ensure(n); if(n)memcpy(g_cb+g_cb_len,p,n); g_cb_len+=n; }
static void cb_reset(void){ g_cb_len = 0; }

/* ── snapshot a bound source texture/surface (content-hash dedup'd) → resid ──
 * Locks read-only via the real sgl_LockTexture (out[0]=buf, out[2]=w, out[3]=h,
 * out[4]=pitch), reads bpp/blend off the struct, copies TIGHT w*bpp rows. */
static int snap_tex(void *tex)
{
    if (!tex || !r_LockTexture || !r_UnlockTexture) return -1;
    /* lock-result struct is [buf, palette, w, h, stride] (FUN_05013dd0) */
    uint32_t out[8] = {0};
    if (!r_LockTexture(tex, out, 1)) return -1;     /* mode 1 = read-only */
    uint8_t *buf = (uint8_t*)out[0];
    uint8_t *pal = (uint8_t*)out[1];                /* 256-ARGB palette for 8-bit sources */
    uint32_t w = out[2], h = out[3], pitch = out[4];
    uint8_t  bpp    = *((uint8_t*)tex + OFF_BPP);
    uint8_t  blend  = *((uint8_t*)tex + OFF_BLEND);
    uint32_t flags34   = *(uint32_t*)((uint8_t*)tex + 0x34);  /* format/colorkey-enable (bit0-2) flags */
    uint32_t colorkey  = *(uint32_t*)((uint8_t*)tex + 0x08);  /* per-texture colorkey (sgl_GetColorKey) */
    if (!buf || !w || !h || (bpp != 4 && bpp != 1)) { r_UnlockTexture(tex);
        plog("snap_tex: skip (buf=%p w=%u h=%u bpp=%u)\n", buf, w, h, bpp); return -1; }
    /* keep the native format: 8-bit sources carry their palette so the replay can
     * recreate a true 8-bit surface (the blit's blend/colorkey kernel is keyed on
     * bpp, so resolving to 32-bit would change the blend semantics). */
    uint32_t rowbytes = w * bpp, datalen = rowbytes * h;
    uint32_t pallen = (bpp == 1 && pal) ? 1024u : 0u;   /* 256 * 4 bytes */
    bl_reset();
    bl_u(w); bl_u(h); bl_u(bpp); bl_u(blend); bl_u(flags34); bl_u(colorkey);
    bl_u(pallen); if (pallen) bl_data(pal, pallen);
    bl_u(datalen);
    for (uint32_t r=0; r<h; r++) bl_data(buf + (size_t)r*pitch, rowbytes);
    r_UnlockTexture(tex);
    return dedup_or_write(SGLT_RES_TEX, g_bl, g_bl_len);
}

/* NB: no device-state shadow / inherited-state preamble, and no font/text
 * registry. The rasterizer hook (below) emits a SELF-CONTAINED scalar-state
 * group ahead of every draw (read live from the SGL globals), so a sliced kept
 * frame already replays standalone — nothing is inherited across frames. Text
 * is captured as ordinary glyph blits through the same hook (DrawText loops
 * vtable[15] per glyph inside the DLL), so the old pixel-delta + font-atlas
 * machinery is gone. */

/* ── reference readback: the RENDER region of the live secondary surface ──
 * The secondary is allocated desktop-sized (e.g. 1920x1080) while the render
 * res is DEV w×h (e.g. 1280x1024) with content in the top-left. The desktop-pad
 * size varies by environment, so we read back the top-left DEV region (clamped
 * to the secondary's actual dims) — deterministic + crops the garbage. The
 * replayer reads the SAME region the same way ⇒ a fair bit-exact compare. */
static uint8_t *read_secondary(uint32_t *ow, uint32_t *oh)
{
    if (!g_orig_base) return NULL;
    void *sec = *(void**)((uint8_t*)g_orig_base + RVA_SECONDARY);
    if (!sec) return NULL;
    uint8_t *buf = *(uint8_t**)((uint8_t*)sec + OFF_BUF);
    uint32_t sw = *(uint16_t*)((uint8_t*)sec + OFF_W);
    uint32_t sh = *(uint16_t*)((uint8_t*)sec + OFF_H);
    uint32_t pitch = *(uint32_t*)((uint8_t*)sec + OFF_STRIDE);
    uint8_t  bpp = *((uint8_t*)sec + OFF_BPP);
    if (!buf || !sw || !sh || bpp != 4) { plog("read_secondary: bad (buf=%p %ux%u bpp=%u)\n", buf, sw, sh, bpp); return NULL; }
    uint32_t w = g_dev[0] && g_dev[0] < sw ? g_dev[0] : sw;
    uint32_t h = g_dev[1] && g_dev[1] < sh ? g_dev[1] : sh;
    uint8_t *dst = malloc((size_t)w*h*4);
    if (!dst) return NULL;
    for (uint32_t r=0;r<h;r++) memcpy(dst + (size_t)r*w*4, buf + (size_t)r*pitch, (size_t)w*4);
    *ow = w; *oh = h;
    return dst;
}

static void write_reference(unsigned kept, unsigned present)
{
    uint32_t w=0, h=0;
    uint8_t *px = read_secondary(&w, &h);
    if (!px) { plog("readback FAILED kept#%u\n", kept); return; }
    char leaf[40]; snprintf(leaf, sizeof leaf, "ref_%04u.raw", kept);
    char path[MAX_PATH+40]; out_path(path, sizeof path, leaf);
    FILE *fp = fopen(path, "wb");
    if (fp) { fwrite(&w,4,1,fp); fwrite(&h,4,1,fp); fwrite(px,1,(size_t)w*h*4,fp); fclose(fp); }
    free(px);
}

static void open_container(void)
{
    if (g_cap) return;
    char path[MAX_PATH+24]; out_path(path, sizeof path, "sgltrace.bin");
    g_cap = fopen(path, "wb");
    if (!g_cap) { plog("FATAL: cannot open %s\n", path); return; }
    setvbuf(g_cap, NULL, _IOFBF, 1u<<20);
    sglt_wu(g_cap, SGLT_MAGIC); sglt_wu(g_cap, SGLT_VERSION);
    sglt_wu(g_cap, SGLT_DEV_PARAMS);
    for (int i=0;i<SGLT_DEV_FIELDS;i++) sglt_wu(g_cap, g_dev_have ? g_dev[i] : 0);
    g_dev_written = 1;
    g_capturing = 1;
    plog("container open: dev=%ux%u bpp=%u capframe=%u capcount=%u\n",
         g_dev[0], g_dev[1], g_dev[2], g_capframe, g_capcount);
}

static void write_frame(void)
{
    if (!CAP) return;
    fwrite(g_cb, 1, g_cb_len, g_cap);
    sglt_wu(g_cap, SGLT_Present); sglt_wu(g_cap, g_frame);
    write_reference(g_kept, g_frame);
    fflush(g_cap);
    plog("KEEP frame %u (kept#%u, %u call-bytes, %d res)\n", g_frame, g_kept, (unsigned)g_cb_len, g_next_resid);
    g_kept++;
}

/* ── runtime arm (retail anchor-relative) ──
 * Two forms. OrSglArmWindowAt(start,count) sets an ABSOLUTE present-count window
 * (the agent would need the proxy's present clock). OrSglArmRelative(offset,count)
 * arms the window `offset` presents from NOW (the proxy's own g_frame) — the agent
 * calls it the moment a target anchor fires, so no present-clock alignment between
 * the agent (≈2× the loop counter) and the proxy is needed. Until armed the proxy
 * idles (g_capframe unset ⇒ in_window false ⇒ nothing kept through the boot/intro). */
__declspec(dllexport) void __stdcall OrSglArmWindowAt(unsigned start, unsigned count)
{
    g_capframe = start; if (count) g_capcount = count;
    plog("ARM window [%u,%u) (now at present %u)\n", g_capframe, g_capframe+g_capcount, g_frame);
}
__declspec(dllexport) void __stdcall OrSglArmRelative(unsigned offset, unsigned count)
{
    g_capframe = g_frame + offset; if (count) g_capcount = count;
    plog("ARM relative +%u count=%u -> window [%u,%u) (now at present %u)\n",
         offset, count, g_capframe, g_capframe + g_capcount, g_frame);
}

/* ============================ intercepted exports ============================ */
/* Each: resolve real once; if CAP, record (+ snapshot/shadow); tail-call real. */
static void patch_secondary_vtable(void);   /* defined below (rasterizer hook) */

__cdecl int sgl_InitScreen(HWND hwnd, int fullscreen, uint32_t flags, int *wh)
{
    resolve_real();
    typedef int (*fn)(HWND,int,uint32_t,int*);
    /* FORCE WINDOWED. Retail passes fullscreen=1, which makes SGL request an
     * EXCLUSIVE-fullscreen DDraw/D3D9 device (SetCooperativeLevel) — that takes
     * over the user's whole display and bypasses hide_window. The port passes 0
     * (windowed cooperative level, hideable). Forcing 0 in the proxy unifies both
     * onto the port's proven windowed path; the agent's force_windowed (winhook)
     * + hide_window then keep the window off-screen. The secondary surface the
     * studio captures is identical either way, so this never affects capture. */
    if (g_cfg_fs_force) {
        if (fullscreen) plog("sgl_InitScreen: forcing fullscreen %d -> 0 (windowed capture)\n", fullscreen);
        fullscreen = 0;
    } else {
        plog("sgl_InitScreen: fs_force=0 — passing fullscreen=%d through (agent force_windowed handles windowing)\n", fullscreen);
    }
    /* unify port + retail to the same res/depth (default 1280x1024x32) for a 1:1
     * diff — retail natively runs 800x600x16, which would also defeat the 32-bit
     * secondary readback. force_w=0 in the cfg leaves the engine's dims. */
    if (wh && g_cfg_force_w) {
        plog("sgl_InitScreen: forcing dims %d,%d,%d -> %u,%u,%u\n",
             wh[0], wh[1], wh[2], g_cfg_force_w, g_cfg_force_h, g_cfg_force_bpp);
        wh[0] = (int)g_cfg_force_w; wh[1] = (int)g_cfg_force_h; wh[2] = (int)g_cfg_force_bpp;
    }
    int rv = ((fn)r_sgl_InitScreen)(hwnd, fullscreen, flags, wh);
    /* capture DEV_PARAMS: wh = {w,h,bpp,refresh} */
    if (wh) { g_dev[0]=wh[0]; g_dev[1]=wh[1]; g_dev[2]=wh[2]; g_dev[3]=wh[3]; }
    g_dev[4]=(uint32_t)fullscreen; g_dev[5]=flags; g_dev_have=1;
    plog("sgl_InitScreen(fs=%d flags=0x%x) dims=%d,%d,%d,%d -> %d\n",
         fullscreen, flags, wh?wh[0]:-1, wh?wh[1]:-1, wh?wh[2]:-1, wh?wh[3]:-1, rv);
    open_container();   /* header + DEV_PARAMS; the window gate guards recording */
    patch_secondary_vtable();   /* MECHANISM TEST: hook the blit chokepoint */
    return rv;
}

__cdecl int sgl_SwapBuffer(int mode)
{
    resolve_real();
    if (g_capturing && g_cap) {
        if (in_window()) {
            write_frame();
            if (g_frame + 1u == g_capframe + g_capcount) {
                sglt_wu(g_cap, SGLT_EOF); fclose(g_cap); g_cap = NULL; g_capturing = 0;
                plog("FINALIZE window [%u,%u) (%u kept)\n", g_capframe, g_capframe+g_capcount, g_kept);
            }
        }
        cb_reset();
    }
    typedef int (*fn)(int);
    int rv = ((fn)r_sgl_SwapBuffer)(mode);
    g_frame++;
    return rv;
}

/* ── RASTERIZER HOOK — the single capture chokepoint ──
 * We patch the secondary surface's vtable slots 15 (blit), 24 (fill), 25 (clear).
 * EVERY draw funnels through these regardless of path: the sgl_* export draws,
 * retail's C2DAnimation scene-graph blits, AND sgl_DrawText's per-glyph blits
 * (DrawText loops vtable[15] inside the DLL). Capturing at the worker (vs the
 * exports) is what lets ONE proxy capture retail's scene-graph identically to the
 * port — the exports it bypasses no longer matter.
 *
 * Self-contained ops: at each hit we read the LIVE scalar state the worker
 * consumes straight from the SGL globals and emit it ahead of the draw, so a
 * sliced kept frame replays standalone (no inherited-state preamble). The replay
 * loads the REAL (unpatched) DLL, so issuing the export (StretchBitmapRect /
 * FillSolidRect / ClearBuffer) re-enters the SAME worker with the SAME clip/blend
 * kernels ⇒ bit-exact. The export forwards its args 1:1 to the worker
 * (sgl_StretchBitmapRect(p1..p8) → vtable[15](p1..p8); see findings/sgl-renderer.md),
 * so the worker args we capture replay positionally even though we don't decode
 * their src/dst semantics.
 *
 * Re-entrancy guard: ClearBuffer (slot 25) calls this->vtable[24] (FillSolidRect)
 * THROUGH the patched vtable, so a clear would otherwise emit ClearBuffer AND a
 * spurious full-surface fill. A depth counter emits ONLY at the outermost hooked
 * call; nested hits (the clear's inner fill) are suppressed — the real
 * ClearBuffer reproduces them on replay. SGL renders single-threaded, so a plain
 * counter suffices.
 *
 * Live-state globals (RVAs in ddraw_Dll.dll, image base 0x05000000):
 *   0x6e980 active source surface     0x6e93c constant color
 *   0x80acc color key                 0x6e898 2d clipping mode
 *   0x6e758/75c/760/764 2d clip-rect global (l,t,r,b) — what sgl_SetClipRect_4i
 *     writes; used by clip-mode 1, and intersected with the clipper in mode 3.
 * The active clipper OBJECT's rect (mode-2 input) is reproduced as full-DEV: for
 * the menu the engine sets the screen clipper once to the whole screen, which the
 * port confirms bit-exact. (The effective-clip global 0x6e314..320 looks tempting
 * to read post-call, but FUN_05001a90 early-returns without rewriting it on some
 * paths → stale.) Per-widget sub-rect clippers — the in-game HUD viewport — need
 * the live clipper-object rect read back: that's P1. */
#define RVA_SEC_VTABLE 0x50fc8
#define RVA_SRC        0x6e980
#define RVA_COLOR      0x6e93c
#define RVA_COLORKEY   0x80acc
#define RVA_CLIPMODE   0x6e898
#define RVA_CLIP_L     0x6e758
#define RVA_CLIP_T     0x6e75c
#define RVA_CLIP_R     0x6e760
#define RVA_CLIP_B     0x6e764

static int g_hook_depth;             /* re-entrancy depth (single-threaded render) */
static unsigned g_blit_hits, g_fill_hits, g_clear_hits;
static uint32_t rd_glob(uint32_t rva) { return *(uint32_t*)((uint8_t*)g_orig_base + rva); }

/* scalar state every blit/fill consumes, read live from the globals. The clipper
 * object's rect (mode-2 input) is pinned full-DEV; the clip-rect global (mode-1/3
 * input) is read live. Both are set each draw so a sliced frame replays
 * standalone. */
static void emit_state(void)
{
    cb_u(SGLT_SetActiveClipper);  cb_u(0);
    cb_u(SGLT_ResetClipper);
    cb_u(SGLT_AddClipRect4i);     cb_u(0); cb_u(0); cb_u(g_dev[0]); cb_u(g_dev[1]);
    cb_u(SGLT_SetClipRect4i);     cb_u(rd_glob(RVA_CLIP_L)); cb_u(rd_glob(RVA_CLIP_T));
                                  cb_u(rd_glob(RVA_CLIP_R)); cb_u(rd_glob(RVA_CLIP_B));
    cb_u(SGLT_Set2dClippingMode); cb_u(rd_glob(RVA_CLIPMODE));
    cb_u(SGLT_SetConstantColor);  cb_u(rd_glob(RVA_COLOR));
    cb_u(SGLT_SetColorKey);       cb_u(rd_glob(RVA_COLORKEY));
}

typedef int (__attribute__((thiscall)) *vt_blit_fn) (void*, int,int,int,int,int,int,int,int);
typedef int (__attribute__((thiscall)) *vt_fill_fn) (void*, int,int,int,int);
typedef int (__attribute__((thiscall)) *vt_clear_fn)(void*, int,int,int);
static vt_blit_fn  r_vtbl15;
static vt_fill_fn  r_vtbl24;
static vt_clear_fn r_vtbl25;

/* slot 15 — blit (StretchBitmapRect worker). 8 args replayed positionally; the
 * source surface (DAT_0506e980) is snapshotted in its native format (incl. its
 * own +0x8 colorkey / +0x37 blend / +0x34 flags / palette). */
static int __attribute__((thiscall)) my_vtbl15(void *self, int a,int b,int c,int d,int e,int f,int g,int h)
{
    int top = (++g_hook_depth == 1);
    if (top && CAP) {
        g_blit_hits++;
        void *src = *(void**)((uint8_t*)g_orig_base + RVA_SRC);
        int rid = src ? snap_tex(src) : -1;
        emit_state();
        cb_u(SGLT_SetRenderSource); cb_u(0); cb_u((uint32_t)rid);
        cb_u(SGLT_StretchBitmapRect);
        cb_u((uint32_t)a); cb_u((uint32_t)b); cb_u((uint32_t)c); cb_u((uint32_t)d);
        cb_u((uint32_t)e); cb_u((uint32_t)f); cb_u((uint32_t)g); cb_u((uint32_t)h);
    }
    int rv = r_vtbl15(self, a,b,c,d,e,f,g,h);
    --g_hook_depth;
    return rv;
}
/* slot 24 — FillSolidRect worker (x,y,w,h), uses the constant color. */
static int __attribute__((thiscall)) my_vtbl24(void *self, int x,int y,int w,int h)
{
    int top = (++g_hook_depth == 1);
    if (top && CAP) {
        g_fill_hits++;
        emit_state();
        cb_u(SGLT_FillSolidRect); cb_u((uint32_t)x); cb_u((uint32_t)y); cb_u((uint32_t)w); cb_u((uint32_t)h);
    }
    int rv = r_vtbl24(self, x,y,w,h);
    --g_hook_depth;
    return rv;
}
/* slot 25 — ClearBuffer worker (mode, color, depth-bits). The mode&1 path
 * re-enters slot 24, suppressed by the depth guard. */
static int __attribute__((thiscall)) my_vtbl25(void *self, int mode,int color,int depthbits)
{
    int top = (++g_hook_depth == 1);
    if (top && CAP) {
        g_clear_hits++;
        cb_u(SGLT_ClearBuffer); cb_u((uint32_t)mode); cb_u((uint32_t)color); cb_u((uint32_t)depthbits);
    }
    int rv = r_vtbl25(self, mode,color,depthbits);
    --g_hook_depth;
    return rv;
}

static void patch_slot(void **vt, int slot, void *hook, void **save, const char *tag)
{
    DWORD old;
    if (VirtualProtect(&vt[slot], sizeof(void*), PAGE_READWRITE, &old)) {
        *save = vt[slot];
        vt[slot] = hook;
        VirtualProtect(&vt[slot], sizeof(void*), old, &old);
        plog("patched vtable[%d] %s: orig=%p my=%p\n", slot, tag, *save, hook);
    } else plog("VirtualProtect vtable[%d] %s FAILED (%lu)\n", slot, tag, GetLastError());
}
static void patch_secondary_vtable(void)
{
    if (r_vtbl15 || !g_orig_base) return;
    void **vt = (void**)((uint8_t*)g_orig_base + RVA_SEC_VTABLE);
    patch_slot(vt, 15, (void*)my_vtbl15, (void**)&r_vtbl15, "blit");
    patch_slot(vt, 24, (void*)my_vtbl24, (void**)&r_vtbl24, "fill");
    patch_slot(vt, 25, (void*)my_vtbl25, (void**)&r_vtbl25, "clear");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        load_cfg();
        if (g_cfg_capframe != 0xFFFFFFFFu) { g_capframe = g_cfg_capframe; g_capcount = g_cfg_capcount; }
        const char *cf = getenv("OPENMARE_CAPFRAME"); if (cf && *cf) g_capframe = (unsigned)atoi(cf);
        const char *cc = getenv("OPENMARE_CAPCOUNT"); if (cc && *cc) { int n=atoi(cc); if (n>0) g_capcount=(unsigned)n; }
        plog("DllMain attach (capframe=%u capcount=%u armwait=%d)\n", g_capframe, g_capcount, g_cfg_armwait);
        /* open the container eagerly so DEV_PARAMS slot exists; InitScreen fills
         * dims, the first in-window SwapBuffer starts writing frames. */
    }
    return TRUE;
}
