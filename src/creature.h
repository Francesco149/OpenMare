/*
 * creature.h — the `.lcr` animated creature-sprite parser (the M3 building /
 * NPC sprite system). Pure: bytes → struct, no SGL/Win32, host-testable.
 *
 * Ports the engine's `.lcr` loader FUN_00558770 (the `anim`-member's parser,
 * reached via the creature `vtable[0x10]` wrapper FUN_00567c20). `.lcr` is the
 * animated cousin of the terrain `.let` (see src/worldrender.c parse_let): same
 * "header → records → length-prefixed .aim path" skeleton, magic 0x0600 vs
 * 0x5200, but with per-rotation banks of animation frames + an optional shadow
 * track. Full RE: docs/findings/ingame-sim-objects.md §"The `.lcr` format + the
 * `anim` object".
 *
 * The 12-byte frame record below is byte-identical to what the leaf blit
 * FUN_00559470 reads (anim+0x18[rot] + subframe*12), so a ported blit can index
 * lcr_frame() and feed sgl_DrawBitmapRect directly.
 */
#ifndef OPENMARE_CREATURE_H
#define OPENMARE_CREATURE_H

#include <stdint.h>

/* One animation frame — the 12-byte record FUN_00558770 builds and the leaf
 * blit FUN_00559470 reads: a source rect into the `.aim` texture plus the blit
 * offset relative to the rotation's anchor. */
typedef struct {
    int16_t src_x, src_y;   /* source rect origin in the `.aim` atlas    */
    int16_t w, h;           /* source rect size (= x2-x1+1, y2-y1+1)      */
    int16_t off_x, off_y;   /* dest offset from the rotation anchor       */
} lcr_frame_t;

/* A parsed `.lcr` — the port mirror of the runtime `anim` object (the engine
 * offsets it maps to are noted). v1 keeps only the primary render path: the
 * shadow track (engine anim+0x1c/+0x38), the per-frame flag sub-animation
 * (+0x24) and the trailing child sprites are walked-and-skipped to keep the
 * cursor aligned, not stored (aim_shadow is kept as a lead). */
typedef struct {
    uint32_t      type;         /* `.lcr@0x04` → anim+0x08: the 0..36 class    */
    uint32_t      colorkey;     /* `.lcr@0x08`: magenta/black/none key          */
    int           rotcount;     /* `.lcr@0x14` → anim+0x14: rotation banks (pow2)*/
    int           ms_per_frame; /* anim+0x10 = max(1, 1000/rate@0x18)           */
    uint8_t       has_shadow;   /* 1 if a shadow track is present               */
    uint8_t       flag;         /* `.lcr@0x1c` → anim+0x30: flag sub-anim present*/
    char         *aim;          /* main texture path (anim+0x34); malloc'd      */
    char         *aim_shadow;   /* shadow texture path (anim+0x38) or NULL      */
    int          *frame_count;  /* [rotcount] frames per rotation (anim+0x20)   */
    lcr_frame_t **frames;       /* [rotcount][frame_count[r]] (anim+0x18)       */
} lcr_anim_t;

/* Parse one `.lcr` blob (magic 0x0600). The caller zero-inits *out; on success
 * it owns *out (free with lcr_anim_free) and the function returns 1. Returns 0
 * on a malformed/short/over-running file, leaving *out zeroed. */
int lcr_parse(const uint8_t *d, int len, lcr_anim_t *out);

/* The rotation bank for an orientation byte (0..255), exactly as the blit picks
 * it: (orient*rotcount + 0x80) >> 8 & (rotcount-1). */
int lcr_rot_for_orient(const lcr_anim_t *a, uint8_t orient);

/* The frame record for (orientation, subframe), subframe clamped to the bank;
 * NULL if that bank is empty. */
const lcr_frame_t *lcr_frame(const lcr_anim_t *a, uint8_t orient, uint8_t sub);

void lcr_anim_free(lcr_anim_t *a);

#endif /* OPENMARE_CREATURE_H */
