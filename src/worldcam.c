/*
 * worldcam.c — the world-load camera/scroll tail of FUN_0058eb30.
 *
 * Pure port of the engine-state tail of FUN_0058eb30 (@ 0x58eb30) and the
 * pure core of the scroll setter FUN_00590ae0 (@ 0x590ae0). See worldcam.h
 * for the full boundary note + field provenance, and
 * docs/findings/save-load.md (M2 camera-tail section).
 */
#include "worldcam.h"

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

/* ── visible iso-tile span (FUN_00590ae0 @ 0x590ae0, dup'd in 0x58eb30) ──
 *
 *   vx = ceil((vp_w + half_w) / tile_w)
 *   r  = (vp_h + half_h) / (tile_h + 1)
 *   vy = trunc(r) + (trunc(r) != 2*r ? 1 : 0)      ← the engine's odd formula
 *
 * The float ops mirror retail exactly; the divide-by-zero guards are the
 * drop-in's (retail geometry is never zero). */
void worldcam_visible_tiles(const worldcam_viewport_t *vp, int *vx, int *vy)
{
    int tx = 0, ty = 0;

    if (vp->tile_w != 0) {
        float ratio = (float)(vp->vp_w + vp->half_w) / (float)vp->tile_w;
        tx = (int)ratio;                 /* __ftol: trunc toward zero */
        if ((float)tx != ratio)          /* ceil */
            tx++;
    }

    {
        int denom = vp->tile_h + 1;
        if (denom != 0) {
            float r = (float)(vp->vp_h + vp->half_h) / (float)denom;
            ty = (int)r;                 /* __ftol: trunc(r) */
            if ((float)ty != r + r)      /* compare against 2*r — quirk #40 */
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
        int hi = grid_w - vx;
        if (hi <= px) px = hi;
    }

    /* y: clamp to [0, grid_h - vy] (retail's `hi-1 <= py` upper test) */
    if (py < 0) {
        py = 0;
    } else {
        int hi = grid_h - vy;
        if (hi - 1 <= py) py = hi;
    }

    /* even-row snap: py -= (py mod 2), retail's sign-correct `& 0x80000001`
     * bit dance (faithful — equals `py & ~1` for the py >= 0 we always hit
     * after the clamp, but ported exactly for the negative-grid edge). */
    {
        unsigned u = (unsigned)py & 0x80000001u;
        if ((int)u < 0)
            u = ((u - 1u) | 0xfffffffeu) + 1u;
        py = py - (int)u;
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
     * ⚠ KNOWN-OFF for Y (the row-44↔48 reconciliation, pm65 disasm of
     * FUN_0058eb30 @ 0x58ec6e): the engine's Y centring half-span is NOT vy/2 —
     * it is `ceil(2*(vp_h+half_h)/(tile_h+1)) >> 1` (the iso grid doubles in the
     * row direction; X has no doubling, so X is faithful). AND the real centre is
     * likely the town record DAT_006de508[town]+0x800, not the .town trailer. The
     * two errors near-cancel (net −4), so town-0 lands 44 vs the live 48; fixing
     * only the half-span regresses it. Resolve together with a live centre +
     * load-time vp_h capture — see findings/save-load.md "The Y half-span is the
     * bug". (X is exact: field_a 74 − 15 = col 59 ✓.) */
    req_x = w->town.field_a - vx / 2;
    req_y = w->town.field_b - vy / 2;

    out->visible_x = vx;
    out->visible_y = vy;
    worldcam_clamp_scroll(vp, w->width, w->height, req_x, req_y,
                          &out->scroll_x, &out->scroll_y);
    worldcam_extents(vp, w->width, w->height, &out->extent_x, &out->extent_y);
}
