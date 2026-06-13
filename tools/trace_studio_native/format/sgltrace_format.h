/* OpenMare native Trace Studio — SGL render-program capture container (shared:
 * proxy + replay + python reader).
 *
 * Patrician 3 renders through the Ascaron SGL renderer (`ddraw_Dll.dll`), a
 * software 2D rasterizer that composites every sprite/fill/text into a CPU
 * "secondary" surface, then Blt_RC's it to the screen back-buffer and presents
 * via sgl_SwapBuffer. The RICH render program is therefore the `sgl_*` 2D call
 * stream (the analog of a D3D8 draw-call stream) — NOT the final DDraw/D3D9
 * surface (which is one fullscreen present = a PNG). Both the port and retail
 * load the SAME real ddraw_Dll.dll by name, so ONE proxy captures both sides
 * identically. See docs/findings/sgl-renderer.md + ddraw-dll.md.
 *
 * A container is a flat, streaming, self-describing record sequence. The proxy
 * WRITES records as calls happen; the replayer READS them sequentially and
 * re-issues the calls into a fresh real-SGL screen, then reads back the
 * secondary surface — pure CPU software rasterization ⇒ deterministic, bit-exact.
 *
 * MULTI-FRAME: a container holds a present-count WINDOW of kept frames. Each kept
 * frame is a section [new RES…][scalar-state preamble][this frame's calls]
 * [Present]; source bitmaps (textures) are content-hash dedup'd across the whole
 * window, so an atlas bound every frame is stored ONCE. Present (= SwapBuffer)
 * records delimit sections; the replayer renders any kept-frame INDEX (0-based)
 * standalone (its preamble supplies the inherited scalar device state).
 *
 * Endianness = native (both ends are i686). Each record: [u32 type] then a fixed
 * payload per type.
 */
#ifndef SGLTRACE_FORMAT_H
#define SGLTRACE_FORMAT_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SGLT_MAGIC   0x314C4753u   /* "SGL1" */
#define SGLT_VERSION 1u

enum {
    SGLT_DEV_PARAMS = 1,   /* w,h,bpp,refresh,fullscreen,flags */
    SGLT_RES_TEX    = 2,   /* id,w,h,bpp,blend(+0x37),flags(+0x34),colorkey(+0x8),pallen,pal[],datalen,data[] */
    SGLT_RES_CLIPPER= 3,   /* id  (a render-target clipper; clip rects come from the call stream) */
    SGLT_RES_FONT   = 4,   /* id,atlas_resid,kind,cell_w,cell_h,a5,a6,charsetlen,charset[] */
    SGLT_RES_RAW    = 5,   /* id,w,h,datalen,data[] — a captured pixel-delta region (BGRA, for
                            * elements the call-replay can't reproduce: text, sgl_blit_alpha
                            * CPU composites). Applied verbatim (straight copy) by RawBlit. */

    /* ── scalar state (shadowed → emitted as the inherited-state preamble) ── */
    SGLT_SetRenderSource     = 16,  /* i32 v: v>=0 → resid (mapped to a recreated tex); v<0 → sentinel passthrough */
    SGLT_SetRenderDest       = 17,  /* i32 v: same encoding (v<0 sentinel: -1/-4 secondary, -3 back_buffer) */
    SGLT_SetConstantColor    = 18,  /* u32 argb */
    SGLT_SetBlendMode        = 19,  /* u32 mode */
    SGLT_Set2dClippingMode   = 20,  /* i32 mode */
    SGLT_SetActiveClipper    = 21,  /* i32 resid (-1 = NULL) */
    SGLT_SetColorKey         = 22,  /* u32 color */
    SGLT_SetFont             = 23,  /* i32 resid (-1 = NULL) */
    SGLT_SetTextMode         = 24,  /* i32 mode */
    SGLT_SetZoomFactor       = 25,  /* f32 a,b,c (bits) */
    SGLT_SetScreenDimensions = 26,  /* x,y,w,h, f32 znear,zfar (bits) */

    /* ── clip-region ops (not shadowed; replayed in stream order) ── */
    SGLT_ResetClipper        = 32,
    SGLT_SetClipRect4i       = 33,  /* l,t,r,b */
    SGLT_AddClipRect4i       = 34,  /* l,t,r,b */
    SGLT_SubClipRect4i       = 35,  /* l,t,r,b */

    /* ── draws / clears / composite ── */
    SGLT_FillSolidRect       = 40,  /* x,y,w,h */
    SGLT_ClearBuffer         = 41,  /* mode,color, f32 depth(bits) */
    SGLT_DrawBitmapRect      = 42,  /* sx,sy,dx,dy,w,h */
    SGLT_StretchBitmapRect   = 43,  /* sx,sy,dx,dy,sw,sh,dw,dh */
    SGLT_DrawBitmapAlphaMask = 44,  /* sx,sy,dx,dy,w,h  (DrawBitmapRectWithAlphaMask) */
    SGLT_Blt_RC              = 45,  /* i32 arg */
    SGLT_Blt                 = 46,  /* i32 arg */
    SGLT_DrawText            = 47,  /* x,y,len,str[] */
    SGLT_DrawLine            = 48,  /* x0,y0,x1,y1 (TBD signature) */
    SGLT_Begin3D             = 49,
    SGLT_Finish3D            = 50,
    SGLT_OffscreenToFront    = 51,  /* i32 arg */
    SGLT_RawBlit             = 52,  /* resid, dx, dy — straight-copy a RES_RAW region onto the secondary */

    /* a call the proxy saw inside a kept frame but does not yet model — recorded
     * so the replayer FAILS LOUDLY (a silent skip would mis-render). payload:
     * the sgl export ordinal that was hit. */
    SGLT_UNSUPPORTED         = 80,  /* u32 export_ordinal */

    SGLT_Present             = 90,  /* frame-end marker (= sgl_SwapBuffer); payload: present-count frame index */
    SGLT_EOF                 = 99,
};

#define SGLT_DEV_FIELDS 6   /* w,h,bpp,refresh,fullscreen,flags */

/* tiny write helpers (proxy) */
static inline void sglt_wu(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static inline void sglt_wf(FILE *f, float v)    { uint32_t b; memcpy(&b, &v, 4); fwrite(&b, 4, 1, f); }
static inline void sglt_wbytes(FILE *f, const void *p, uint32_t n) { fwrite(&n, 4, 1, f); if (n) fwrite(p, 1, n, f); }

/* tiny read helper (replayer) */
static inline uint32_t sglt_ru(FILE *f) { uint32_t v = 0; if (fread(&v, 4, 1, f) != 1) return 0xffffffffu; return v; }

#endif /* SGLTRACE_FORMAT_H */
