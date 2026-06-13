/* OpenMare native Trace Studio — proxy ddraw_Dll.dll (SGL capture).
 *
 * A drop-in ddraw_Dll.dll staged in the game dir IN PLACE of the real Ascaron
 * SGL renderer (renamed to ddraw_Dll_orig.dll). Used by BOTH the port and retail
 * — both LoadLibrary "ddraw_dll.dll" by name and resolve 180 sgl_* exports, so
 * one proxy captures both sides with byte-identical semantics.
 *
 * Most of the 198 exports are pass-throughs forwarded straight to the real DLL
 * by the generated .def (`name = ddraw_Dll_orig.name`). The ~35 render-program
 * calls are INTERCEPTED here: their bodies record the call (+ snapshot any bound
 * source bitmap, content-hash dedup'd) into a flat container (sgltrace_format.h),
 * then tail-call the real export. The frame delimiter is sgl_SwapBuffer.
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

/* ── device-state shadow (inherited-state preamble) ──
 * Scalar state set in an earlier frame and not re-set inside a sliced kept frame
 * is inherited; we shadow every scalar Set and emit it at each kept-frame start. */
static int32_t  g_sh_src_tag, g_sh_src_val,  g_sh_src_set;     /* SetRenderSource */
static int32_t  g_sh_dst_val, g_sh_dst_set;                     /* SetRenderDest (sentinel) */
static uint32_t g_sh_cc, g_sh_cc_set;                           /* constant color */
static uint32_t g_sh_blend, g_sh_blend_set;                     /* blend mode */
static int32_t  g_sh_clipmode, g_sh_clipmode_set;               /* 2d clip mode */
static uint32_t g_sh_colorkey, g_sh_colorkey_set;               /* color key */
static int32_t  g_sh_textmode, g_sh_textmode_set;               /* text mode */
static int32_t  g_sh_clipper, g_sh_clipper_set;                 /* active clipper resid */
static int32_t  g_sh_font = -1, g_sh_font_set;                  /* active font resid */

/* font registry: created at boot (before the window), referenced by SetFont in
 * kept frames. Like resources, fonts + their atlas are written to the container
 * eagerly at create time (the container is open from sgl_InitScreen); the ptr->id
 * map lets SetFont reference them. SGL fonts use a separate id space from textures
 * (SetFont resid vs SetRenderSource resid). */
#define MAXFONT 64
static void *g_font_ptr[MAXFONT]; static int g_font_id[MAXFONT]; static int g_n_fonts; static int g_next_fontid;
static int map_font(void *p){ for(int i=0;i<g_n_fonts;i++) if(g_font_ptr[i]==p) return g_font_id[i]; return -1; }

static void write_shadow_preamble(void)
{
    if (g_sh_clipper_set)  { sglt_wu(g_cap, SGLT_SetActiveClipper);  sglt_wu(g_cap, (uint32_t)g_sh_clipper); }
    if (g_sh_clipmode_set) { sglt_wu(g_cap, SGLT_Set2dClippingMode); sglt_wu(g_cap, (uint32_t)g_sh_clipmode); }
    if (g_sh_blend_set)    { sglt_wu(g_cap, SGLT_SetBlendMode);      sglt_wu(g_cap, g_sh_blend); }
    if (g_sh_cc_set)       { sglt_wu(g_cap, SGLT_SetConstantColor);  sglt_wu(g_cap, g_sh_cc); }
    if (g_sh_colorkey_set) { sglt_wu(g_cap, SGLT_SetColorKey);       sglt_wu(g_cap, g_sh_colorkey); }
    if (g_sh_textmode_set) { sglt_wu(g_cap, SGLT_SetTextMode);       sglt_wu(g_cap, (uint32_t)g_sh_textmode); }
    if (g_sh_font_set)     { sglt_wu(g_cap, SGLT_SetFont);           sglt_wu(g_cap, (uint32_t)g_sh_font); }
    if (g_sh_dst_set)      { sglt_wu(g_cap, SGLT_SetRenderDest);     sglt_wu(g_cap, 1); sglt_wu(g_cap, (uint32_t)g_sh_dst_val); }
    if (g_sh_src_set)      { sglt_wu(g_cap, SGLT_SetRenderSource);   sglt_wu(g_cap, (uint32_t)g_sh_src_tag); sglt_wu(g_cap, (uint32_t)g_sh_src_val); }
}

/* write a RES_FONT (+ snapshot its atlas as a RES_TEX) eagerly at font-create
 * time and map the font ptr to a font resid. body: [atlas_resid][kind][cw][ch]
 * [a5][a6][charsetlen][charset]. */
static int emit_font(void *font, void *atlas, int kind, int cw, int ch, int a5, int a6, const char *cs)
{
    if (!g_cap || !font) return -1;
    int atlas_resid = snap_tex(atlas);
    int id = g_next_fontid++;
    uint32_t clen = 0; if (cs) { while (clen < 255 && cs[clen]) clen++; }
    sglt_wu(g_cap, SGLT_RES_FONT); sglt_wu(g_cap, (uint32_t)id);
    sglt_wu(g_cap, (uint32_t)atlas_resid); sglt_wu(g_cap, (uint32_t)kind);
    sglt_wu(g_cap, (uint32_t)cw); sglt_wu(g_cap, (uint32_t)ch);
    sglt_wu(g_cap, (uint32_t)a5); sglt_wu(g_cap, (uint32_t)a6);
    sglt_wu(g_cap, clen); if (clen) fwrite(cs, 1, clen, g_cap);
    if (g_n_fonts < MAXFONT) { g_font_ptr[g_n_fonts]=font; g_font_id[g_n_fonts]=id; g_n_fonts++; }
    plog("emit_font id=%d atlas_res=%d kind=%d %dx%d a5=%d a6=%d cs=%u\n", id, atlas_resid, kind, cw, ch, a5, a6, clen);
    return id;
}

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
    write_shadow_preamble();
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
    if (fullscreen) plog("sgl_InitScreen: forcing fullscreen %d -> 0 (windowed capture)\n", fullscreen);
    fullscreen = 0;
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

/* state setters: shadow always; record into cb iff CAP */
__cdecl int sgl_SetRenderSource(int v)
{
    resolve_real();
    int32_t tag, val;
    if (v > 0) { /* a texture/surface pointer → snapshot to a resid (only if CAP) */
        if (CAP) { int rid = snap_tex((void*)(intptr_t)v); tag = 0; val = rid; }
        else     { tag = 0; val = -1; }   /* out-of-window: shadow placeholder */
    } else { tag = 1; val = v; }          /* sentinel passthrough (-1/-3/0) */
    g_sh_src_tag = tag; g_sh_src_val = val; g_sh_src_set = 1;
    if (CAP) { cb_u(SGLT_SetRenderSource); cb_u((uint32_t)tag); cb_u((uint32_t)val); }
    typedef int (*fn)(int); return ((fn)r_sgl_SetRenderSource)(v);
}
__cdecl int sgl_SetRenderDest(int v)
{
    resolve_real();
    g_sh_dst_val = v; g_sh_dst_set = 1;
    if (CAP) { cb_u(SGLT_SetRenderDest); cb_u(1); cb_u((uint32_t)v); }   /* sentinel only (P0) */
    typedef int (*fn)(int); return ((fn)r_sgl_SetRenderDest)(v);
}
__cdecl void sgl_SetConstantColor(uint32_t c)
{ resolve_real(); g_sh_cc=c; g_sh_cc_set=1; if (CAP){cb_u(SGLT_SetConstantColor);cb_u(c);}
  typedef void(*fn)(uint32_t); ((fn)r_sgl_SetConstantColor)(c); }
__cdecl uint32_t sgl_SetBlendMode(uint32_t m)
{ resolve_real(); g_sh_blend=m; g_sh_blend_set=1; if (CAP){cb_u(SGLT_SetBlendMode);cb_u(m);}
  typedef uint32_t(*fn)(uint32_t); return ((fn)r_sgl_SetBlendMode)(m); }
__cdecl int sgl_Set2dClippingMode(int m)
{ resolve_real(); g_sh_clipmode=m; g_sh_clipmode_set=1; if (CAP){cb_u(SGLT_Set2dClippingMode);cb_u((uint32_t)m);}
  typedef int(*fn)(int); return ((fn)r_sgl_Set2dClippingMode)(m); }
__cdecl void sgl_SetColorKey(uint32_t c)
{ resolve_real(); g_sh_colorkey=c; g_sh_colorkey_set=1; if (CAP){cb_u(SGLT_SetColorKey);cb_u(c);}
  typedef void(*fn)(uint32_t); ((fn)r_sgl_SetColorKey)(c); }
__cdecl void sgl_SetTextMode(int m)
{ resolve_real(); g_sh_textmode=m; g_sh_textmode_set=1; if (CAP){cb_u(SGLT_SetTextMode);cb_u((uint32_t)m);}
  typedef void(*fn)(int); ((fn)r_sgl_SetTextMode)(m); }
__cdecl void sgl_SetActiveClipper(void *rt)
{ resolve_real(); g_sh_clipper=0; g_sh_clipper_set=1; if (CAP){cb_u(SGLT_SetActiveClipper);cb_u(0);}
  typedef void(*fn)(void*); ((fn)r_sgl_SetActiveClipper)(rt); }
__cdecl void sgl_ResetClipper(void)
{ resolve_real(); if (CAP) cb_u(SGLT_ResetClipper); typedef void(*fn)(void); ((fn)r_sgl_ResetClipper)(); }

/* clip-region ops (4-int) */
#define CLIP4(NAME, REC) \
  __cdecl void NAME(int l,int t,int r,int b){ resolve_real(); \
    if (CAP){cb_u(REC);cb_u((uint32_t)l);cb_u((uint32_t)t);cb_u((uint32_t)r);cb_u((uint32_t)b);} \
    typedef void(*fn)(int,int,int,int); ((fn)r_##NAME)(l,t,r,b); }
CLIP4(sgl_AddClipRect_4i, SGLT_AddClipRect4i)
CLIP4(sgl_SetClipRect_4i, SGLT_SetClipRect4i)
CLIP4(sgl_SubClipRect_4i, SGLT_SubClipRect4i)

/* draws / clears / composite */
__cdecl void sgl_FillSolidRect(int x,int y,int w,int h)
{ resolve_real(); if (CAP){cb_u(SGLT_FillSolidRect);cb_u((uint32_t)x);cb_u((uint32_t)y);cb_u((uint32_t)w);cb_u((uint32_t)h);}
  typedef void(*fn)(int,int,int,int); ((fn)r_sgl_FillSolidRect)(x,y,w,h); }
__cdecl void sgl_ClearBuffer(int mode,int color,float depth)
{ resolve_real(); if (CAP){cb_u(SGLT_ClearBuffer);cb_u((uint32_t)mode);cb_u((uint32_t)color);cb_f(depth);}
  typedef void(*fn)(int,int,float); ((fn)r_sgl_ClearBuffer)(mode,color,depth); }
__cdecl void sgl_DrawBitmapRect(int sx,int sy,int dx,int dy,int w,int h)
{ resolve_real(); if (CAP){cb_u(SGLT_DrawBitmapRect);cb_u((uint32_t)sx);cb_u((uint32_t)sy);cb_u((uint32_t)dx);cb_u((uint32_t)dy);cb_u((uint32_t)w);cb_u((uint32_t)h);}
  typedef void(*fn)(int,int,int,int,int,int); ((fn)r_sgl_DrawBitmapRect)(sx,sy,dx,dy,w,h); }
__cdecl void sgl_StretchBitmapRect(int sx,int sy,int dx,int dy,int sw,int sh,int dw,int dh)
{ resolve_real(); if (CAP){cb_u(SGLT_StretchBitmapRect);cb_u((uint32_t)sx);cb_u((uint32_t)sy);cb_u((uint32_t)dx);cb_u((uint32_t)dy);cb_u((uint32_t)sw);cb_u((uint32_t)sh);cb_u((uint32_t)dw);cb_u((uint32_t)dh);}
  typedef void(*fn)(int,int,int,int,int,int,int,int); ((fn)r_sgl_StretchBitmapRect)(sx,sy,dx,dy,sw,sh,dw,dh); }
__cdecl void sgl_Blt_RC(int arg)
{ resolve_real(); if (CAP){cb_u(SGLT_Blt_RC);cb_u((uint32_t)arg);} typedef void(*fn)(int); ((fn)r_sgl_Blt_RC)(arg); }
__cdecl void sgl_Begin3D(void){ resolve_real(); if (CAP) cb_u(SGLT_Begin3D); typedef void(*fn)(void); ((fn)r_sgl_Begin3D)(); }
__cdecl void sgl_Finish3D(void){ resolve_real(); if (CAP) cb_u(SGLT_Finish3D); typedef void(*fn)(void); ((fn)r_sgl_Finish3D)(); }

/* ── fonts + text ──
 * Font creation is captured eagerly (container is open from InitScreen); SetFont
 * binds by mapped resid; DrawText records (x,y,str) — replayed against the
 * recreated font. Conventions MATCH the port's working sgl.h typedefs (cdecl). */
__cdecl void *sgl_MemoryFont_CreateProportional(const char *cs, void *atlas, int cw, int ch, int a5, int a6)
{ resolve_real(); typedef void*(*fn)(const char*,void*,int,int,int,int);
  void *f = ((fn)r_sgl_MemoryFont_CreateProportional)(cs,atlas,cw,ch,a5,a6);
  emit_font(f, atlas, 0, cw, ch, a5, a6, cs); return f; }
__cdecl void *sgl_MemoryFont_CreateKerning(const char *cs, void *atlas, int cw, int ch, int a5, int a6)
{ resolve_real(); typedef void*(*fn)(const char*,void*,int,int,int,int);
  void *f = ((fn)r_sgl_MemoryFont_CreateKerning)(cs,atlas,cw,ch,a5,a6);
  emit_font(f, atlas, 1, cw, ch, a5, a6, cs); return f; }
__cdecl void *sgl_MemoryFont_CreateFixed(const char *cs, void *atlas, int cw, int ch, int advance)
{ resolve_real(); typedef void*(*fn)(const char*,void*,int,int,int);
  void *f = ((fn)r_sgl_MemoryFont_CreateFixed)(cs,atlas,cw,ch,advance);
  emit_font(f, atlas, 2, cw, ch, advance, 0, cs); return f; }
__cdecl void sgl_SetFont(void *font)
{ resolve_real(); int id = map_font(font); g_sh_font = id; g_sh_font_set = 1;
  if (CAP) { cb_u(SGLT_SetFont); cb_u((uint32_t)id); }
  typedef void(*fn)(void*); ((fn)r_sgl_SetFont)(font); }
/* DrawText is hard to replay faithfully (the glyph blit's atlas alpha/colorkey
 * format isn't reproducible from a recreated atlas), so we capture the PIXEL
 * DELTA: snapshot the secondary before/after, store the changed region's final
 * pixels (content-hash dedup'd as RES_RAW), and replay them with a straight copy
 * (RawBlit). The semantic DrawText(x,y,str) is ALSO recorded for the studio's
 * richer per-frame info (replay treats it as a no-op). This same mechanism will
 * capture sgl_blit_alpha CPU composites + any other direct-pixel element. */
__cdecl void sgl_DrawText(int x, int y, const char *str)
{
    typedef void(*fn)(int,int,const char*);
    resolve_real();
    if (!CAP) { ((fn)r_sgl_DrawText)(x,y,str); return; }
    cb_u(SGLT_DrawText); cb_u((uint32_t)x); cb_u((uint32_t)y);
    { uint32_t n=0; if (str){ while(str[n]) n++; } cb_u(n); cb_data(str, n); }
    uint32_t w0=0,h0=0,w1=0,h1=0;
    uint8_t *pre = read_secondary(&w0,&h0);
    ((fn)r_sgl_DrawText)(x,y,str);
    uint8_t *post = read_secondary(&w1,&h1);
    if (pre && post && w0==w1 && h0==h1) {
        int minx=(int)w0, miny=(int)h0, maxx=-1, maxy=-1;
        for (uint32_t yy=0; yy<h0; yy++) {
            const uint8_t *a=pre+(size_t)yy*w0*4, *b=post+(size_t)yy*w0*4;
            if (!memcmp(a,b,(size_t)w0*4)) continue;
            for (uint32_t xx=0; xx<w0; xx++)
                if (memcmp(a+xx*4, b+xx*4, 4)) {
                    if ((int)xx<minx) minx=(int)xx; if ((int)xx>maxx) maxx=(int)xx;
                    if ((int)yy<miny) miny=(int)yy; if ((int)yy>maxy) maxy=(int)yy;
                }
        }
        if (maxx>=minx && maxy>=miny) {
            uint32_t rw=(uint32_t)(maxx-minx+1), rh=(uint32_t)(maxy-miny+1);
            bl_reset(); bl_u(rw); bl_u(rh); bl_u(rw*rh*4);
            for (uint32_t yy=0; yy<rh; yy++)
                bl_data(post + ((size_t)(miny+yy)*w0 + minx)*4, (size_t)rw*4);
            int resid = dedup_or_write(SGLT_RES_RAW, g_bl, g_bl_len);
            cb_u(SGLT_RawBlit); cb_u((uint32_t)resid); cb_u((uint32_t)minx); cb_u((uint32_t)miny);
        }
    }
    free(pre); free(post);
}

/* calls we see but don't model yet → record an UNSUPPORTED marker so the
 * replayer fails loudly instead of silently mis-rendering. (variadic-safe: a
 * naked record; the real call still happens via a generic forward.) Because we
 * can't know arg counts generically, these are NOT auto-forwarded here — they
 * are in the .def forward list instead, and we only flag them if a kept frame
 * is missing them. P0 menu hits none; the in-game iso/mesh path adds them. */

/* ── RASTERIZER-HOOK MECHANISM TEST ──
 * The robust capture layer hooks the active-dest surface's blit vtable (where
 * exports, the scene-graph, AND DrawText's glyph blits all funnel). Before
 * rewriting the capture on it, prove the mechanism: patch the secondary's
 * vtable[15] (the blit worker FUN_05014740 @ RVA 0x14740) with a __thiscall
 * interceptor that logs + tail-calls the original, and confirm rendering still
 * works. RVA 0x50fc8 = the sgl_surface vtable (slot1=AcquireAsDest FUN_0501bfb0
 * confirmed); slot 15 = +0x3c. */
#define RVA_SEC_VTABLE 0x50fc8
typedef int (__attribute__((thiscall)) *vtbl15_fn)(void*, int,int,int,int,int,int,int,int);
static vtbl15_fn r_vtbl15;
static int g_blit_hits;
static int __attribute__((thiscall)) my_vtbl15(void *self, int a,int b,int c,int d,int e,int f,int g,int h)
{
    g_blit_hits++;
    if (g_blit_hits <= 4)
        plog("vtbl15 hit #%d self=%p src=%p args=(%d,%d,%d,%d,%d,%d,%d,%d) CAP=%d\n",
             g_blit_hits, self, *(void**)((uint8_t*)g_orig_base+0x6e980), a,b,c,d,e,f,g,h, CAP);
    return r_vtbl15(self, a,b,c,d,e,f,g,h);
}
static void patch_secondary_vtable(void)
{
    if (r_vtbl15 || !g_orig_base) return;
    void **vt = (void**)((uint8_t*)g_orig_base + RVA_SEC_VTABLE);
    DWORD old;
    if (VirtualProtect(&vt[15], sizeof(void*), PAGE_READWRITE, &old)) {
        r_vtbl15 = (vtbl15_fn)vt[15];
        vt[15] = (void*)my_vtbl15;
        VirtualProtect(&vt[15], sizeof(void*), old, &old);
        plog("patched vtable[15]: orig=%p (expect base+0x14740=%p) my=%p\n",
             (void*)r_vtbl15, (uint8_t*)g_orig_base+0x14740, (void*)my_vtbl15);
    } else plog("VirtualProtect vtable[15] FAILED (%lu)\n", GetLastError());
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
