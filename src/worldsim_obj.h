/*
 * worldsim_obj.h — pure C30C building-cell → screen-dst geometry (pm64).
 *
 * The faithful in-game building render (findings/ingame-sim-objects.md §pm64):
 * the buildings are C30C (layer-1) tiles drawn by the object pass FUN_00591440.
 * A building cell `idx` (= row*128 + col on the 0.town grid) carrying a frame
 * record {w, h, flip} blits bottom-anchored ONE half-row (HALF_H = 11px) below
 * the image bottom, the wide right-strip flipped by +w — the validated transform
 * (predicted dst == retail dst, 280/280, 0 mismatch). This is the *same* iso
 * transform the port's worldrender draw_objects uses (scroll row 48 / col 59),
 * with the building-class `+11` anchor (engine quirk #54) vs the veg `blit_cell`.
 *
 * Header-only + SGL-free so the host suite (tests/test_worldsim_obj.c) can pin
 * the geometry bit-exactly against the captured retail dst.
 */
#ifndef OPENMARE_WORLDSIM_OBJ_H
#define OPENMARE_WORLDSIM_OBJ_H

/* 0.town grid width — idx = row*WORLDSIM_OBJ_GRID_W + col (findings/save-load.md). */
#define WORLDSIM_OBJ_GRID_W 128

/* iso transform constants — must match worldrender.c (TILE_W/HALF_W/HALF_H/VP_Y).
 * The building anchor is one HALF_H below the veg anchor (quirk #54). */
#define WORLDSIM_OBJ_HALF_W  17
#define WORLDSIM_OBJ_TILE_W  34
#define WORLDSIM_OBJ_HALF_H  11
#define WORLDSIM_OBJ_OY      42   /* screen-y origin (== worldrender VP_Y) */

/* Screen dst (top-left) for building cell `idx` drawing a `w`x`h` frame with the
 * given wide-strip `flip`, at scroll origin (scroll_row, scroll_col). */
static inline void worldsim_obj_cell_dst(unsigned idx, int w, int h, int flip,
                                         int scroll_row, int scroll_col,
                                         int *out_dx, int *out_dy)
{
    int row = (int)(idx / (unsigned)WORLDSIM_OBJ_GRID_W);
    int col = (int)(idx % (unsigned)WORLDSIM_OBJ_GRID_W);
    int par = row & 1;
    int sx = -WORLDSIM_OBJ_HALF_W + (col - scroll_col) * WORLDSIM_OBJ_TILE_W
             + (par ? WORLDSIM_OBJ_HALF_W : 0);
    int sy = WORLDSIM_OBJ_OY + (row - scroll_row) * WORLDSIM_OBJ_HALF_H;
    *out_dx = sx + (flip ? w : 0);
    *out_dy = sy - h + WORLDSIM_OBJ_HALF_H;   /* building anchor: +HALF_H (quirk #54) */
}

#endif /* OPENMARE_WORLDSIM_OBJ_H */
