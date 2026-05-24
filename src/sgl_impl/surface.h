/*
 * SGL renderer — base "surface" class (~0x48 bytes).
 *
 * Every concrete renderable in the SGL DLL inherits from this:
 *   - sgl_screen        (extends to 0x7c — adds HWND, back_buffer ptr, clipper)
 *   - sgl_back_buffer   (extends to 0x254 — adds rasterizer state)
 *   - "primary"  (DAT_05080b34, 0x70 bytes)
 *   - "secondary" (DAT_05080b38, 0x48 — base class with no extras)
 *
 * Base ctor: FUN_05012e60 — sets vftable to &PTR_FUN_05050ad0, zeroes
 * all fields except `flag_3b=1`, `pad_3e=0xffff`, `pad_31=0xff`,
 * `pad_0c=1`, `dispatch_self=this`.  Registers `this` onto the global
 * dispatch list at DAT_0506e960 via FUN_0501d9d0.
 *
 * Base dtor body: FUN_05012ff0 — removes from dispatch list (FUN_0501d9f0),
 * frees `+0x18` buffer and `+0x1c` palette source IFF `+0x40 == 0` (i.e.
 * the buffer is owned, not borrowed from the wrapper), frees `+0x44`
 * lazy palette.
 *
 * Pixel-buffer plumbing (the load-bearing fields):
 *
 *   +0x18 = buffer base pointer  ← rasterizer (FUN_050921fb) writes here
 *   +0x20 = width  (ushort)
 *   +0x22 = height (ushort)
 *   +0x24 = bytes-per-pixel (4 for 32bpp BGRA, 1 for 8bpp indexed)
 *   +0x28 = stride in bytes (round_up(bpp*width, 4))
 *   +0x34 = flags (bit 5 = has palette, bit 6 = Resize-allocated)
 *   +0x38 = refcount (short; +1 per set_dest acquire)
 *
 * Allocated by FUN_05013800 (Resize) — frees old, sets the geometry
 * fields, allocates `H*stride` bytes via FUN_0501d5b0, zeroes them.
 * Secondary's vtable slot 5 (FUN_0501bf60) is a thunk over Resize.
 *
 * The "secondary surface" (DAT_05080b38) is THIS base class with no
 * extra fields — secondary's ctor (FUN_0501bf30) just sets vftable +
 * `flag_4 = 3` after calling the base ctor.  After secondary gets a
 * pixel buffer (via `screen::activate -> secondary->Resize(w, h, 0)`),
 * every `sgl_FillSolidRect` / `sgl_ClearBuffer` / `sgl_Blt_RC` writes
 * into this buffer.
 *
 * Tagging note: see docs/findings/cpp-recovery-workflow.md "Header
 * authoring rules" — literal sizes only, no preprocessor.
 */

struct sgl_surface {
    void          *vftable;             /* +0x00 */
    unsigned int   flag_4;              /* +0x04 — class tag (1=primary, 3=secondary, ...) */
    unsigned char  pad_08_0c[4];        /* +0x08..+0x0b — unknown */
    void          *dispatch_self;       /* +0x0c — = this (intrusive list head) */
    void          *dispatch_prev;       /* +0x10 */
    void          *dispatch_next;       /* +0x14 */
    void          *buffer;              /* +0x18 — PIXEL BUFFER BASE */
    void          *palette_src;         /* +0x1c */
    unsigned short width;               /* +0x20 */
    unsigned short height;              /* +0x22 */
    unsigned char  bpp_byte;            /* +0x24 — bytes per pixel */
    unsigned char  pad_25;              /* +0x25 — alt bpp / format */
    unsigned short pad_26;              /* +0x26 */
    unsigned int   stride;              /* +0x28 — bytes per row */
    unsigned char  pad_2c_30[4];        /* +0x2c..+0x2f — unknown */
    unsigned char  pad_30;              /* +0x30 */
    unsigned char  pad_31;              /* +0x31 — init=0xff */
    unsigned char  pad_32_34[2];        /* +0x32..+0x33 */
    unsigned int   flags_34;            /* +0x34 — bit5=palette, bit6=owned buffer */
    unsigned char  pad_38;              /* +0x38 — refcount lo */
    unsigned char  pad_39;              /* +0x39 — refcount hi */
    unsigned char  acquire_flags_3a;    /* +0x3a — OR'd with set_dest's mode arg */
    unsigned char  flag_3b;             /* +0x3b — init=1 */
    unsigned char  pad_3c;              /* +0x3c — init=DAT_05080b6e */
    unsigned char  pad_3d;              /* +0x3d */
    unsigned short pad_3e;              /* +0x3e — init=0xffff */
    unsigned int   pad_40;              /* +0x40 — !=0 means buffer is borrowed (dtor won't free) */
    void          *palette_lazy;        /* +0x44 — lazy 0x400-byte alloc on acquire */
};
