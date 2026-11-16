/*
 * test_worldcam.c — the world-load camera/scroll tail (src/worldcam.c, the
 * engine-state tail of FUN_0058eb30 + the pure core of FUN_00590ae0).
 *
 * Pure arithmetic: no fixtures, no I/O. Every expected value is hand-derived
 * from the disassembly (see worldcam.c / docs/findings/save-load.md) so the
 * test is the executable spec for the camera math. Mirrors test_world.c's
 * EXPECT/main shape; runs under ASan/UBSan like the rest of the host suite.
 */
#include <stdio.h>
#include <string.h>

#include "worldcam.h"

static int failures = 0;
static int total    = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

/* A clean synthetic viewport used across the placement tests. Chosen so the
 * ratios are easy to verify by hand:
 *   visible_x = ceil((800 + 32) / 64)         = ceil(13.0)   = 13
 *   r_y       = (600 + 16) / (31 + 1)          = 616/32 = 19.25
 *   visible_y = ceil(2 * 19.25) = ceil(38.5)                = 39
 */
static const worldcam_viewport_t VP = {
    .vp_w = 800, .vp_h = 600,
    .tile_w = 64, .tile_h = 31,    /* tile_h+1 = 32 */
    .half_w = 32, .half_h = 16,
};

static void test_resolve_index(void)
{
    /* table[i] = 0x10 + i; eight towns. */
    uint8_t remap[8];
    for (int i = 0; i < 8; i++) remap[i] = (uint8_t)(0x10 + i);

    /* 0xff is the pass-through sentinel regardless of table/count. */
    EXPECT(worldcam_resolve_index(0xff, remap, 8, 0xfd) == 0xff, "sentinel");
    EXPECT(worldcam_resolve_index(0xff, NULL, 0, 0x00) == 0xff, "sentinel/null");

    /* in-range: table lookup, high bit untouched. */
    EXPECT(worldcam_resolve_index(0x03, remap, 8, 0xfd) == 0x13, "in-range");
    EXPECT(worldcam_resolve_index(0x00, remap, 8, 0xfd) == 0x10, "in-range 0");
    EXPECT(worldcam_resolve_index(0x07, remap, 8, 0xfd) == 0x17, "in-range last");

    /* high bit (0x80) rides through the lookup: (raw&0x7f)=3 → table[3]=0x13,
     * OR'd with 0x80 → 0x93. */
    EXPECT(worldcam_resolve_index(0x83, remap, 8, 0xfd) == 0x93, "high bit");

    /* out of range (0x40 & 0x7f = 64 >= count 8) → fallback. */
    EXPECT(worldcam_resolve_index(0x40, remap, 8, 0xfd) == 0xfd, "oob → fallback");
    /* high bit set but oob still takes the fallback (no table OR). */
    EXPECT(worldcam_resolve_index(0xc0, remap, 8, 0xfb) == 0xfb, "oob high → fallback");

    /* NULL table forces the fallback for every non-sentinel raw. */
    EXPECT(worldcam_resolve_index(0x02, NULL, 0, 0xfe) == 0xfe, "null → fallback");
    EXPECT(worldcam_resolve_index(0x02, remap, 0, 0xfe) == 0xfe, "count0 → fallback");

    /* boundary: raw&0x7f == count-1 is in range, == count is not. */
    EXPECT(worldcam_resolve_index(0x07, remap, 8, 0xfd) == 0x17, "last in-range");
    EXPECT(worldcam_resolve_index(0x08, remap, 8, 0xfd) == 0xfd, "first oob");
}

static void test_visible_tiles(void)
{
    int vx = -1, vy = -1;
    worldcam_visible_tiles(&VP, &vx, &vy);
    EXPECT(vx == 13, "visible_x: got %d want 13", vx);
    EXPECT(vy == 39, "visible_y: got %d want 39", vy);

    /* exact-division x: (800+32)/64 = 13.0 → no ceil bump. Already 13 above.
     * Force a non-integer x ratio: half_w 40 → 840/64 = 13.125 → 14. */
    worldcam_viewport_t v = VP;
    v.half_w = 40;
    worldcam_visible_tiles(&v, &vx, &vy);
    EXPECT(vx == 14, "visible_x ceil: got %d want 14", vx);

    /* exact y ratio: (vp_h+half_h)=640, denom 32 → r=20.0, 2r=40.0 exact →
     * no bump: 40. (Quirk #40 as first read — trunc(r) vs 2r → 21 — was a
     * misread; retail's __ftol takes the doubled value, 0x590b8e.) */
    v = VP;
    v.vp_h = 624;   /* (624+16)=640 → 640/32 = 20.0 */
    worldcam_visible_tiles(&v, &vx, &vy);
    EXPECT(vy == 40, "visible_y exact 2r: got %d want 40", vy);

    /* divide-by-zero guards → 0 span on that axis. */
    v = VP; v.tile_w = 0;
    worldcam_visible_tiles(&v, &vx, &vy);
    EXPECT(vx == 0, "tile_w=0 guard: got %d", vx);
    v = VP; v.tile_h = -1;   /* tile_h+1 = 0 */
    worldcam_visible_tiles(&v, &vx, &vy);
    EXPECT(vy == 0, "tile_h+1=0 guard: got %d", vy);
}

static void test_extents(void)
{
    int ex = -1, ey = -1;
    /* town-0 grid 128x226: extent_x = 64*128 = 8192;
     * extent_y = (226>>1)*(31+1) = 113*32 = 3616. */
    worldcam_extents(&VP, 128, 226, &ex, &ey);
    EXPECT(ex == 8192, "extent_x: got %d want 8192", ex);
    EXPECT(ey == 3616, "extent_y: got %d want 3616", ey);

    /* odd height: (227>>1) = 113 (floor) → same 3616. Confirms the >>1 floor. */
    worldcam_extents(&VP, 128, 227, &ex, &ey);
    EXPECT(ey == 3616, "extent_y odd height floor: got %d want 3616", ey);
}

static void test_clamp(void)
{
    int sx = -1, sy = -1;
    /* visible_x=13, visible_y=39 for VP; grid 128x226. */

    /* in-range request passes (y even). req (61,64): hi_x=115, hi_y=187;
     * 61<115, 186<=64? no → (61,64); 64 even → 64. */
    worldcam_clamp_scroll(&VP, 128, 226, 61, 64, &sx, &sy);
    EXPECT(sx == 61 && sy == 64, "in-range: got (%d,%d) want (61,64)", sx, sy);

    /* negative → 0 on both axes; 0 is even. */
    worldcam_clamp_scroll(&VP, 128, 226, -5, -3, &sx, &sy);
    EXPECT(sx == 0 && sy == 0, "negative clamp: got (%d,%d)", sx, sy);

    /* over-max x → grid_w - visible_x = 128-13 = 115. */
    worldcam_clamp_scroll(&VP, 128, 226, 9999, 10, &sx, &sy);
    EXPECT(sx == 115, "x over-max: got %d want 115", sx);

    /* over-max y → grid_h - visible_y = 226-39 = 187, snapped even → 186. */
    worldcam_clamp_scroll(&VP, 128, 226, 10, 9999, &sx, &sy);
    EXPECT(sy == 186, "y over-max: got %d want 186", sy);

    /* y upper off-by-one: hi_y=187, hi_y-1=186. req_y=186 → 186<=186 → set
     * to 187, then the even snap → 186; req_y=185 passes, snaps to 184. */
    worldcam_clamp_scroll(&VP, 128, 226, 10, 186, &sx, &sy);
    EXPECT(sy == 186, "y off-by-one upper: got %d want 186", sy);
    worldcam_clamp_scroll(&VP, 128, 226, 10, 185, &sx, &sy);
    EXPECT(sy == 184, "y below the upper test: got %d want 184", sy);

    /* odd in-range y snaps down to even: req_y=63 → stays in range, snap→62. */
    worldcam_clamp_scroll(&VP, 128, 226, 10, 63, &sx, &sy);
    EXPECT(sy == 62, "odd y snap: got %d want 62", sy);
}

static void test_place(void)
{
    /* Synthetic world: only width/height + the .town centre trailer
     * (field_a/field_b) matter to worldcam_place. Town-0's observed centre
     * is (67, 74) per the .town fixture. */
    world_t w;
    memset(&w, 0, sizeof w);
    w.width  = 128;
    w.height = 226;
    w.town.field_a = 67;   /* centre x (retail local_20) */
    w.town.field_b = 74;   /* centre y (retail local_1c) */

    worldcam_t cam;
    worldcam_place(&w, &VP, &cam);

    EXPECT(cam.visible_x == 13 && cam.visible_y == 39,
           "place visible: got (%d,%d)", cam.visible_x, cam.visible_y);
    /* req_x = 67 - 13/2 = 61; req_y = 74 - 39/2 = 55 (retail 0x58ece4: cdq;
     * sub; sar 1). Both in range; 55 snaps even → scroll (61,54). */
    EXPECT(cam.scroll_x == 61 && cam.scroll_y == 54,
           "place scroll: got (%d,%d) want (61,54)", cam.scroll_x, cam.scroll_y);
    EXPECT(cam.extent_x == 8192 && cam.extent_y == 3616,
           "place extents: got (%d,%d)", cam.extent_x, cam.extent_y);
}

int main(void)
{
    test_resolve_index();
    test_visible_tiles();
    test_extents();
    test_clamp();
    test_place();

    if (failures) {
        fprintf(stderr, "test_worldcam: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("test_worldcam: all %d checks passed\n", total);
    return 0;
}
