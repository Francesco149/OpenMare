/*
 * test_worldsim_obj.c — the C30C building-cell render geometry (pm64).
 *
 * Two checks, both SGL-free:
 *   1. The descriptor map (src/worldsim_objtiles_data.h) parses to the expected
 *      shape — a handful of named building tiles with their captured sub counts.
 *   2. The PARITY check: for every on-grid building blit captured from retail
 *      (tests/objtile_dst_check.h), worldsim_obj_cell_dst (the pure transform in
 *      src/worldsim_obj.h) must reproduce the exact retail {dx,dy} from
 *      {idx,w,h,flip} at the live town-0 framing (scroll 48/59).  This is the
 *      guarantee that the grid-driven building render is pixel-identical to the
 *      verified pm62 snapshot — 280/280, 0 mismatch (findings §pm64).
 */
#include <stdio.h>

#include "worldsim_obj.h"
#include "worldsim_objtiles_data.h"
#include "objtile_dst_check.h"
#include "creature_anchor_check.h"

static int failures = 0;
static int total = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

/* OBJTILE[t] holds a descriptor iff nframe != 0; frame[sub] = OBJFRAME[frame0+sub]. */
static void test_descriptors(void)
{
    /* the town hall: 9 footprint strips captured (subs 0..8) */
    EXPECT(OBJTILE[953].nframe == 9, "rathaus nframe=%u", OBJTILE[953].nframe);
    /* a wall segment: 8bit_mauer2, 3 strips */
    EXPECT(OBJTILE[957].nframe == 3, "mauer2 nframe=%u", OBJTILE[957].nframe);
    /* the shipyard: 9 strips */
    EXPECT(OBJTILE[1018].nframe == 9, "werft nframe=%u", OBJTILE[1018].nframe);
    /* a single-cell decoration */
    EXPECT(OBJTILE[178].nframe == 1, "deko1 nframe=%u", OBJTILE[178].nframe);
    /* an absent (off-screen) tile has no descriptor */
    EXPECT(OBJTILE[924].nframe == 0, "tile 924 unexpectedly present");

    /* every populated frame index is in range, and real frames are non-empty */
    int real = 0;
    for (int t = 0; t < OBJTILE_MAX; t++) {
        if (!OBJTILE[t].nframe) continue;
        EXPECT(OBJTILE[t].frame0 + OBJTILE[t].nframe <= OBJFRAME_COUNT,
               "tile %d frame range OOB", t);
        EXPECT(OBJTILE[t].aim != 0, "tile %d null aim", t);
        for (unsigned s = 0; s < OBJTILE[t].nframe; s++)
            if (OBJFRAME[OBJTILE[t].frame0 + s].w) real++;
    }
    EXPECT(real == 207, "real (non-gap) frames = %d (want 207)", real);
    printf("  descriptors: %d real frames across the captured tiles\n", real);
}

/* The parity check — the pure transform reproduces every captured retail dst. */
static void test_dst_parity(void)
{
    int mism = 0;
    for (int i = 0; i < OBJDST_CHECK_COUNT; i++) {
        const objdst_check_t *c = &OBJDST_CHECK[i];
        int dx, dy;
        worldsim_obj_cell_dst(c->idx, c->w, c->h, c->flip,
                              OBJDST_SCROLL_ROW, OBJDST_SCROLL_COL, &dx, &dy);
        if (dx != c->exp_dx || dy != c->exp_dy) {
            if (mism < 6)
                fprintf(stderr, "  FAIL cell idx=%u: got (%d,%d) want (%d,%d)\n",
                        c->idx, dx, dy, c->exp_dx, c->exp_dy);
            mism++;
        }
    }
    total++;
    if (mism) { failures++; fprintf(stderr, "  %d/%d cells mismatch\n",
                                    mism, OBJDST_CHECK_COUNT); }
    printf("  dst parity: %d/%d building cells reproduce retail dst exactly\n",
           OBJDST_CHECK_COUNT - mism, OBJDST_CHECK_COUNT);
}

/* The creature world-anchor RE pin (pm65): each creature leaf's INDEPENDENTLY
 * captured fine origin plc + frame offset must reproduce its dst through the
 * object-layer scroll origin — dst = plc - SCROLL_PX + frame_off.  This proves
 * SCROLL_PX (2023,496) is the real scrollmap+0xc650/+0xc654 offset (so the
 * world-anchored raw blits scroll correctly), not a coincidence of the dst fold. */
static void test_creature_anchor(void)
{
    int mism = 0;
    for (int i = 0; i < CREANCHOR_CHECK_COUNT; i++) {
        const creanchor_check_t *c = &CREANCHOR_CHECK[i];
        int dx = c->plc_x - CREANCHOR_SCROLL_PX_X + c->ox;
        int dy = c->plc_y - CREANCHOR_SCROLL_PX_Y + c->oy;
        if (dx != c->exp_dx || dy != c->exp_dy) {
            if (mism < 6)
                fprintf(stderr, "  FAIL creature %d: got (%d,%d) want (%d,%d)\n",
                        i, dx, dy, c->exp_dx, c->exp_dy);
            mism++;
        }
    }
    total++;
    if (mism) { failures++; fprintf(stderr, "  %d/%d creatures mismatch\n",
                                    mism, CREANCHOR_CHECK_COUNT); }
    printf("  creature anchor: %d/%d creatures reproduce dst from plc - scroll "
           "origin + frame off\n", CREANCHOR_CHECK_COUNT - mism,
           CREANCHOR_CHECK_COUNT);
}

int main(void)
{
    printf("test_worldsim_obj: C30C building + creature render geometry (pm64/pm65)\n");
    test_descriptors();
    test_dst_parity();
    test_creature_anchor();
    if (failures) {
        fprintf(stderr, "%d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("%d/%d checks passed\nOK\n", total, total);
    return 0;
}
