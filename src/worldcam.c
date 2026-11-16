/*
 * worldcam.c — the world-load camera/scroll tail of FUN_0058eb30.
 *
 * Pure port of the engine-state tail of FUN_0058eb30 (@ 0x58eb30) and the
 * pure core of the scroll setter FUN_00590ae0 (@ 0x590ae0). See worldcam.h
 * for the full boundary note + field provenance, and
 * docs/findings/save-load.md (M2 camera-tail section).
 */
#include "worldcam.h"
#include "x87.h"

/* ── town-index remap (FUN_0058eb30 @ 0x58eb44 / FUN_0058f1b0 @ 0x58f1c0) ──
 *
 *   raw == 0xff                 → 0xff
 *   (raw & 0x7f) < count         → table[raw & 0x7f] | (raw & 0x80)
 *   else                         → fallback & 0xff
 *
 * The high bit (raw & 0x80) rides through the table lookup untouched. */
int worldcam_resolve_index(int raw, const uint8_t *remap, int remap_count,
                           uint8_t fallback)
{
    unsigned r = (unsigned)raw & 0xffu;

    if (r == 0xff)
        return 0xff;

    if (remap != NULL && (int)(r & 0x7f) < remap_count)
        return (int)((unsigned)remap[r & 0x7f] | (r & 0x80));

    return (int)fallback;   /* retail masks the FUN_00515d20 result & 0xff;
                             * fallback is already a byte. */
}

/* ── visible iso-tile span (FUN_00590ae0 @ 0x590b02..0x590bb1; the same code
 *    inline in FUN_0058eb30 @ 0x58ec18..0x58ece2, and FUN_00593b70 = Y alone) ──
 *
 *   vx = ceil32((vp_w + half_w) / tile_w)
 *   vy = ceil32(2 * ((vp_h + half_h) / (tile_h + 1)))   ← the iso grid's doubled rows
 *
 * x87-exact (src/x87.h): every operand goes through an m32 slot (fild; fstp m32),
 * the quotient is spilled m32, Y doubles it with `fadd st,st` and spills again;
 * __ftol truncates (fistp m64, low dword) and the bump compares the m32-spilled
 * integer against the m32 value (`test ah,44h`: bump when not equal). The int
 * sums wrap like retail's `add`. The divide-by-zero guards are the drop-in's
 * (retail geometry is never zero; retail would ftol an infinity).
 *
 * Quirk #40 (corrected 2026-11-16 from the IDA disassembly): Y truncates 2r, not r. */
void worldcam_visible_tiles(const worldcam_viewport_t *vp, int *vx, int *vy)
{
    int32_t tx = 0, ty = 0;

    if (vp->tile_w != 0) {
        int32_t sum = (int32_t)((uint32_t)vp->vp_w + (uint32_t)vp->half_w);
        float r = spill32((long double)spill32((long double)sum) /
                          (long double)spill32((long double)vp->tile_w));
        tx = x87_ftol((long double)r);
        if (spill32((long double)tx) != r)
            tx++;
    }

    {
        int32_t denom = (int32_t)((uint32_t)vp->tile_h + 1u);
        if (denom != 0) {
            int32_t sum = (int32_t)((uint32_t)vp->vp_h + (uint32_t)vp->half_h);
            float r = spill32((long double)spill32((long double)sum) /
                              (long double)spill32((long double)denom));
            float r2 = spill32((long double)r + (long double)r);
            ty = x87_ftol((long double)r2);
            if (spill32((long double)ty) != r2)
                ty++;
        }
    }

    if (vx) *vx = tx;
    if (vy) *vy = ty;
}

/* ── map pixel extents (FUN_0058eb30: this+0xc31c / this+0xc320) ── */
void worldcam_extents(const worldcam_viewport_t *vp, int grid_w, int grid_h,
                      int *extent_x, int *extent_y)
{
    if (extent_x) *extent_x = vp->tile_w * grid_w;
    if (extent_y) *extent_y = (grid_h >> 1) * (vp->tile_h + 1);
}

/* ── scroll-cell clamp + even-row snap (pure core of FUN_00590ae0) ── */
void worldcam_clamp_scroll(const worldcam_viewport_t *vp, int grid_w, int grid_h,
                           int req_x, int req_y, int *scroll_x, int *scroll_y)
{
    int vx, vy;
    int px = req_x, py = req_y;

    worldcam_visible_tiles(vp, &vx, &vy);

    /* x: clamp to [0, grid_w - vx] */
    if (px < 0) {
        px = 0;
    } else {
        int32_t hi = (int32_t)((uint32_t)grid_w - (uint32_t)vx);   /* retail's sub wraps */
        if (hi <= px) px = hi;
    }

    /* y: clamp to [0, grid_h - vy] (retail's `hi-1 <= py` upper test) */
    if (py < 0) {
        py = 0;
    } else {
        int32_t hi = (int32_t)((uint32_t)grid_h - (uint32_t)vy);
        if ((int32_t)((uint32_t)hi - 1u) <= py) py = hi;   /* lea edi,[edx-1]: wraps */
    }

    /* even-row snap: py -= (py mod 2), retail's sign-correct `& 0x80000001`
     * bit dance (faithful — equals `py & ~1` for the py >= 0 we always hit
     * after the clamp, but ported exactly for the negative-grid edge). */
    {
        unsigned u = (unsigned)py & 0x80000001u;
        if ((int)u < 0)
            u = ((u - 1u) | 0xfffffffeu) + 1u;
        py = (int32_t)((uint32_t)py - u);
    }

    if (scroll_x) *scroll_x = px;
    if (scroll_y) *scroll_y = py;
}

/* ── full pure tail of FUN_0058eb30's success branch ── */
void worldcam_place(const world_t *w, const worldcam_viewport_t *vp,
                    worldcam_t *out)
{
    int vx, vy;
    int req_x, req_y;

    worldcam_visible_tiles(vp, &vx, &vy);

    /* requested origin = town centre cell - half the visible span. The
     * centre is the `.town` trailer words (world.town.field_a/field_b =
     * retail local_20/local_1c).
     *
     * Both half-spans are retail's (`cdq; sub; sar 1` of vx / vy; vy = ceil(2r),
     * quirk #40). ⚠ The CENTRE is not: the .town trailer gives town-0 row 67 → 22,
     * the live scroll is 48 — the engine's centre is likely the town record
     * DAT_006de508[town]+0x800 (findings/save-load.md "The Y half-span is the bug",
     * update 2026-11-16). */
    req_x = w->town.field_a - vx / 2;
    req_y = w->town.field_b - vy / 2;

    out->visible_x = vx;
    out->visible_y = vy;
    worldcam_clamp_scroll(vp, w->width, w->height, req_x, req_y,
                          &out->scroll_x, &out->scroll_y);
    worldcam_extents(vp, w->width, w->height, &out->extent_x, &out->extent_y);
}
