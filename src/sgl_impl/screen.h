/*
 * SGL renderer — Screen object (0x7c bytes).
 *
 * Allocated by sgl_InitScreen (ddraw_Dll.dll @ VA 0x05019df0) — see
 * docs/findings/ddraw-dll.md §"sgl_InitScreen".  Activation (currently
 * labeled FUN_050167c0) stores `this` into the global active-screen
 * pointer DAT_05080b3c and allocates the 0x254-byte back buffer at
 * this->back_buffer.
 *
 * Layout reverse-engineered from:
 *   FUN_05024630 — constructor (sets vftable, flag_4)
 *   FUN_050167c0 — activate-screen (sets back_buffer, calls
 *                  sgl_SetRenderSource(0) + sgl_SetRenderDest(-1))
 *   FUN_050246f0 — destructor (saves/restores GWL_USERDATA via hwnd)
 *
 * The vftable pointer is &PTR_FUN_050512b8 (in the SGL DLL's .rdata).
 * Many offsets are still unknown — pad bytes hold their slots so the
 * struct ends at exactly 0x7c.  Add fields as RE proceeds.
 *
 * Tagging note: Ghidra's CParser doesn't run the preprocessor — so no
 * #include / #define / #pragma / header guards here.  Natural C struct
 * alignment (all fields 4-byte aligned, total = 0x7c) makes #pragma
 * pack unnecessary.  All types are plain C, no <stdint.h>.
 */

/* CParser caveat: array sizes must be literal integers — it doesn't
 * fold arithmetic like `[0x4c - 0x08]`.  Sizes below are precomputed;
 * the byte-range comments make the layout audit-able. */
/* Forward decl — sgl_back_buffer.h is parsed separately by
 * ParseCSource, so its tag exists in the DTM by the time auto-this
 * resolution runs for sgl_screen methods that touch back_buffer. */
struct sgl_back_buffer;

struct sgl_screen {
    void                   *vftable;            /* +0x00 — &PTR_FUN_050512b8 */
    unsigned int            flag_4;             /* +0x04 — = 4 after ctor */
    unsigned char           pad_08_4c[68];      /* +0x08..+0x4b — unknown (0x4c-0x08=0x44=68) */
    void                   *hwnd;               /* +0x4c — HWND from sgl_InitScreen */
    unsigned char           pad_50_6c[28];      /* +0x50..+0x6b — unknown (0x6c-0x50=0x1c=28) */
    struct sgl_back_buffer *back_buffer;        /* +0x6c — 0x254-byte struct */
    unsigned char           clipper_state[8];   /* +0x70..+0x77 — sub-struct (0x78-0x70=8) */
    int                     original_user_data; /* +0x78 — saved GWL_USERDATA */
};
