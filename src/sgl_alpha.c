/*
 * sgl_alpha.c — CPU source-alpha "over" compositor.  See sgl_alpha.h for the
 * why (the SGL DLL's generated blitter has no reachable RGBA lerp; quirk #22).
 */
#include <stdint.h>
#include <stddef.h>

#include "sgl.h"
#include "sgl_alpha.h"

/* DAT_0506e984 — the SGL DLL's "active dest surface" global (the surface
 * sgl_DrawBitmapRect targets; the secondary during a normal frame).  Decompile
 * VA 0x0506e984; image base 0x05000000 → RVA 0x6e984. */
#define SGL_ACTIVE_DEST_RVA 0x6e984u

/* lk[0]=pixel base, lk[2]=width, lk[3]=height, lk[4]=row pitch (bytes).
 * (FUN_05013dd0 fills these five; see findings/sgl-renderer.md.) */
enum { LK_BASE = 0, LK_W = 2, LK_H = 3, LK_STRIDE = 4 };

static inline uint32_t over_px(uint32_t dst, uint32_t src)
{
    unsigned a = src >> 24;
    if (a == 0)   return dst;        /* fully transparent — keep background  */
    if (a == 255) return src;        /* fully opaque — overwrite             */

    /* Componentwise lerp on the low 24 bits (channel order is irrelevant —
     * src and dst share the engine's ARGB layout).  out = dst + (src−dst)·a,
     * with /255 rounded; the (x*257+257)>>16 trick is exact /255 for the
     * 0..255*255 range, but the explicit form is clearer and just as fast. */
    unsigned sr = (src >> 16) & 0xff, sg = (src >> 8) & 0xff, sb = src & 0xff;
    unsigned dr = (dst >> 16) & 0xff, dg = (dst >> 8) & 0xff, db = dst & 0xff;
    unsigned r = dr + (((int)sr - (int)dr) * (int)a + 127) / 255;
    unsigned g = dg + (((int)sg - (int)dg) * (int)a + 127) / 255;
    unsigned b = db + (((int)sb - (int)db) * (int)a + 127) / 255;
    return (dst & 0xff000000u) | (r << 16) | (g << 8) | b;
}

int sgl_blit_alpha(void *src_tex, int sx, int sy, int dx, int dy, int w, int h)
{
    if (!src_tex || !sgl_LockTexture || !sgl_UnlockTexture) return 0;
    uint8_t *mbase = (uint8_t *)sgl_module_base();
    if (!mbase) return 0;

    /* Active dest surface (the secondary).  Reading the global is the ground
     * truth for "where the chrome/terrain just landed", regardless of which
     * magic-index that surface corresponds to. */
    void *dst_surf = *(void **)(mbase + SGL_ACTIVE_DEST_RVA);
    if (!dst_surf) return 0;

    uintptr_t sl[8] = {0}, dl[8] = {0};

    /* Source: read-only lock (mode 1) so we don't invalidate its GPU upload. */
    ((sgl_LockTexture_fn)sgl_LockTexture)(src_tex, sl, 1);
    const uint8_t *sbuf = (const uint8_t *)sl[LK_BASE];
    int sw = (int)sl[LK_W], sh = (int)sl[LK_H], sstride = (int)sl[LK_STRIDE];
    if (!sbuf || sw <= 0 || sh <= 0 || sstride < sw * 4 || sstride / sw != 4) {
        ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(src_tex);
        return 0;   /* not a 32-bpp source — nothing to composite */
    }

    /* Dest: read+write lock (mode 3) — bit 2 invalidates any cached upload so
     * our CPU writes are what SwapBuffer presents (matches the minimap recolor). */
    ((sgl_LockTexture_fn)sgl_LockTexture)(dst_surf, dl, 3);
    uint8_t *dbuf = (uint8_t *)dl[LK_BASE];
    int dw = (int)dl[LK_W], dh = (int)dl[LK_H], dstride = (int)dl[LK_STRIDE];
    if (!dbuf || dw <= 0 || dh <= 0 || dstride < dw * 4 || dstride / dw != 4) {
        ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(dst_surf);
        ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(src_tex);
        return 0;
    }

    /* Clip the (dx,dy,w,h) dest rect to both surfaces, carrying the source
     * origin along so the sampled texels stay aligned with the dest pixels. */
    int cx0 = dx, cy0 = dy, cx1 = dx + w, cy1 = dy + h;
    if (cx0 < 0)  { sx -= cx0; cx0 = 0; }
    if (cy0 < 0)  { sy -= cy0; cy0 = 0; }
    if (cx1 > dw) cx1 = dw;
    if (cy1 > dh) cy1 = dh;
    if (cx1 - cx0 > sw - sx) cx1 = cx0 + (sw - sx);
    if (cy1 - cy0 > sh - sy) cy1 = cy0 + (sh - sy);

    for (int y = cy0; y < cy1; y++) {
        const uint32_t *srow = (const uint32_t *)(sbuf + (size_t)(sy + (y - cy0)) * sstride);
        uint32_t       *drow = (uint32_t *)(dbuf + (size_t)y * dstride);
        for (int x = cx0; x < cx1; x++)
            drow[x] = over_px(drow[x], srow[sx + (x - cx0)]);
    }

    ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(dst_surf);
    ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(src_tex);
    return 1;
}

int sgl_add_rect(int dx, int dy, int w, int h, unsigned rgb_add)
{
    if (!sgl_LockTexture || !sgl_UnlockTexture) return 0;
    uint8_t *mbase = (uint8_t *)sgl_module_base();
    if (!mbase) return 0;
    void *dst_surf = *(void **)(mbase + SGL_ACTIVE_DEST_RVA);
    if (!dst_surf) return 0;

    uintptr_t dl[8] = {0};
    ((sgl_LockTexture_fn)sgl_LockTexture)(dst_surf, dl, 3);
    uint8_t *dbuf = (uint8_t *)dl[LK_BASE];
    int dw = (int)dl[LK_W], dh = (int)dl[LK_H], dstride = (int)dl[LK_STRIDE];
    if (!dbuf || dw <= 0 || dh <= 0 || dstride < dw * 4 || dstride / dw != 4) {
        ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(dst_surf);
        return 0;
    }

    unsigned ar = (rgb_add >> 16) & 0xff, ag = (rgb_add >> 8) & 0xff,
             ab = rgb_add & 0xff;
    int cx0 = dx < 0 ? 0 : dx, cy0 = dy < 0 ? 0 : dy;
    int cx1 = dx + w > dw ? dw : dx + w, cy1 = dy + h > dh ? dh : dy + h;

    for (int y = cy0; y < cy1; y++) {
        uint32_t *drow = (uint32_t *)(dbuf + (size_t)y * dstride);
        for (int x = cx0; x < cx1; x++) {
            uint32_t d = drow[x];
            unsigned r = ((d >> 16) & 0xff) + ar;
            unsigned g = ((d >>  8) & 0xff) + ag;
            unsigned b = ( d        & 0xff) + ab;
            drow[x] = (d & 0xff000000u) | ((r > 255 ? 255 : r) << 16)
                                        | ((g > 255 ? 255 : g) <<  8)
                                        |  (b > 255 ? 255 : b);
        }
    }
    ((sgl_UnlockTexture_fn)sgl_UnlockTexture)(dst_surf);
    return 1;
}
