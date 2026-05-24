/*
 * SGL renderer — Back-buffer object (0x254 bytes).
 *
 * Allocated by activate-screen (FUN_050167c0) via FUN_050419f6(0x254)
 * → FUN_05016630 (ctor — sets vftable, zeroes byte at +0x3b).  Stored
 * at sgl_screen::back_buffer (+0x6c of the Screen).
 *
 * Vftable is &PTR_FUN_05050d70.  Known vtable slots (from how the
 * thunks dispatch on DAT_0506e984, which is set to a back_buffer
 * instance during composite):
 *
 *   slot 0   (offset 0x00) — virtual scalar-deleting dtor (FUN_05016770)
 *   slot 1   (offset 0x04) — ?  read by FUN_0501dbf0's flag-2 check
 *   slot 2   (offset 0x08) — "unbind" (called by sgl_dispatch::set_dest on
 *                            old dest before it swaps to a new one)
 *   slot 19  (offset 0x4c) — Blt_RC                  (sgl_Blt_RC dispatch)
 *   slot 24  (offset 0x60) — FillSolidRect           (sgl_FillSolidRect dispatch)
 *   slot 25  (offset 0x64) — ClearBuffer             (sgl_ClearBuffer dispatch)
 *   slot 48  (offset 0xc0) — pre-release teardown    (called by sgl_screen dtor
 *                                                     just before back_buffer release)
 *
 * Known fields:
 *   +0x00  vftable
 *   +0x3b  byte flag (cleared in ctor; unknown purpose)
 *   +0x4c  owning sgl_screen* (set by FUN_05021360, called by activate-screen)
 *
 * Padding fills the rest.  0x254 = 596 bytes total.
 *
 * Tagging note: see docs/findings/cpp-recovery-workflow.md "Header
 * authoring rules" — literal sizes only.  Padding regions are
 * deliberately split so the known field offsets are auditable.
 */

struct sgl_back_buffer {
    void          *vftable;             /* +0x000 — &PTR_FUN_05050d70 */
    unsigned char  pad_004_03b[55];     /* +0x004..+0x03a (0x3b-4=55) */
    unsigned char  flag_03b;            /* +0x03b — byte flag */
    unsigned char  pad_03c_04c[16];     /* +0x03c..+0x04b (0x4c-0x3c=16) */
    void          *owning_screen;       /* +0x04c — set by activate-screen */
    unsigned char  pad_050_254[516];    /* +0x050..+0x253 (0x254-0x50=0x204=516) */
};
