/*
 * SGL — the renderer-DLL function-pointer table.
 *
 * Patrician 3 does not call DirectDraw directly. Instead it runtime-
 * resolves 180 sgl_* symbols out of a renderer DLL (default
 * "ddraw_dll.dll", overridable via gl.cfg's [Renderer] section). All
 * actual DDraw 7 / D3D 7 surface management, mode switching, Flip, Blt,
 * Lock/Unlock calls live *inside* that DLL.
 *
 * See docs/findings/sgl-renderer.md for the full picture. The 180-entry
 * symbol list is generated into sgl_table.h by
 * tools/analyze/gen_sgl_table_h.py.
 *
 * Signatures: we don't yet know the parameter or return types for any
 * sgl_* function — the engine's call sites pass them through 6-byte
 * thunks (jmp [slot]) that strip all type information. Each slot is
 * declared as an untyped `sgl_fn` here; callers cast to the real
 * signature at the use site as we discover them. As signatures become
 * known they'll move into this file as proper typedefs.
 */
#ifndef OPENMARE_SGL_H
#define OPENMARE_SGL_H

#include <windows.h>
#include <stdint.h>
#include "sgl_table.h"

typedef void (*sgl_fn)(void);

/* One extern slot per symbol — declared via the X-macro to keep the
 * list of 180 names in exactly one place (sgl_table.h). */
#define SGL_DECL(name) extern sgl_fn name;
SGL_FUNCTIONS(SGL_DECL)
#undef SGL_DECL

/* LoadLibraryA(dll_path) + GetProcAddress for all 180 sgl_* entries.
 * Returns 1 on success (every symbol resolved), 0 otherwise. On failure
 * the partial bindings are left in place + every missing symbol is
 * logged to stderr, so the caller can choose to soldier on or bail. */
int sgl_load(const char *dll_path);

/* Free the DLL handle. Idempotent. */
void sgl_unload(void);

/* --- Typed signatures (recovered from retail call sites) ---
 *
 * Convention: sgl_* exports are __cdecl. The engine reaches them via
 * 6-byte `jmp [slot]` thunks (FUN_004bbXXX) — the thunks preserve the
 * caller's stack frame, so the convention matches retail's compile-time
 * default (MSVC 6 / __cdecl). If we ever see a stack imbalance crash
 * the most likely culprit is __stdcall here. */
typedef int  (*sgl_InitHardware_fn)       (void);
typedef int  (*sgl_InitScreen_fn)         (HWND hwnd, int windowed, uint32_t flags, int *width_height);
typedef void (*sgl_SetScreenDimensions_fn)(int x, int y, int width, int height, float z_near, float z_far);
typedef void*(*sgl_GetRectClipper_fn)     (void);
typedef void (*sgl_SetActiveClipper_fn)   (void *rt);
typedef void (*sgl_ResetClipper_fn)       (void);
typedef int  (*sgl_SwapBuffer_fn)         (int mode);
typedef int  (*sgl_GrabScreen_fn)         (int format, int unknown);
typedef void (*sgl_ShotDown_fn)           (void);
typedef void (*sgl_SetConstantColor_fn)   (uint32_t argb);
typedef void (*sgl_FillSolidRect_fn)      (int x, int y, int w, int h);
/* Bind the active source/dest surface for blit-family calls.
 *
 * Both accept either:
 *   - A magic index (negative): -1 = secondary, -2 = active screen,
 *     -3 = active-screen back_buffer, -4 = secondary (alias).
 *     0 resolves to the primary surface.
 *   - A direct surface/texture pointer (any positive, non-zero value)
 *     — returned by sgl_LoadTexture(name, slot, flags) or
 *     sgl_GetTexture(slot).
 *
 * Returns the previously-bound resolved-pointer (save/restore protocol
 * used by retail's per-frame end_of_frame composite).
 *
 * See docs/findings/ddraw-dll.md §"sgl_dispatch::set_dest" +
 * docs/findings/sgl-renderer.md §"Bitmap-draw vtable dispatch".
 */
typedef int  (*sgl_SetRenderSource_fn)    (int handle_or_idx);
typedef int  (*sgl_SetRenderDest_fn)      (int handle_or_idx);
/* sgl_LoadTexture(name, slot_idx, flags) — load a texture image from
 * the active archive into a fixed 2048-entry slot table at SGL DLL
 * VA 0x0506e9b0.  slot_idx must be 0..0x7ff.  flags is the texture
 * format/blend bitmask read off the asset stream (retail typically
 * passes either 0 or a precomputed value).
 *
 * Returns the resolved texture pointer on success, NULL on failure.
 * Pass the pointer to sgl_SetRenderSource before sgl_DrawBitmapRect. */
typedef void *(*sgl_LoadTexture_fn)       (const char *name, int slot_idx, uint32_t flags);
/* sgl_GetTexture(slot_idx) — lookup the texture previously loaded
 * into `slot_idx`.  Returns NULL if the slot is unset (= the
 * "primary placeholder" sentinel from FUN_0500fcf0). */
typedef void *(*sgl_GetTexture_fn)        (int slot_idx);
/* sgl_DrawBitmapRect(src_x, src_y, dst_x, dst_y, w, h) — non-stretching
 * blit from the source bound via sgl_SetRenderSource to the active
 * destination surface.  Source-sample and destination-blit are both
 * (w, h) — vtable[15] of the active dest gets called with
 * (src_x, src_y, dst_x, dst_y, w, h, w, h). */
typedef void (*sgl_DrawBitmapRect_fn)     (int src_x, int src_y, int dst_x, int dst_y, int w, int h);
/* sgl_StretchBitmapRect(src_x, src_y, dst_x, dst_y, src_w, src_h, dst_w, dst_h)
 * — stretching variant; source-sample and destination-blit sizes are
 * independent.  Same vtable[15] slot as DrawBitmapRect, but with
 * src_w/h and dst_w/h passed independently. */
typedef void (*sgl_StretchBitmapRect_fn)  (int src_x, int src_y, int dst_x, int dst_y,
                                           int src_w, int src_h, int dst_w, int dst_h);
typedef void (*sgl_Blt_RC_fn)             (int arg);  /* retail's end_of_frame composite — arg=0 */
typedef void (*sgl_Begin3D_fn)            (void);
typedef void (*sgl_Finish3D_fn)           (void);
typedef void (*sgl_ClearBuffer_fn)        (int mode, int color, float depth);
typedef void (*sgl_SetZoomFactor_fn)      (float fa, float fb, float fc);  /* TBD what each means; retail passes (400, 400, 1.0) */
typedef int  (*sgl_SetArchive_fn)         (int container);  /* register an archiver.dll container as the texture/sprite source — 0 to clear */
typedef int  (*sgl_Set2dClippingMode_fn)  (int mode);  /* save+set 2D clip mode; returns prior mode. Retail per-frame: 1=fullscreen / 2=windowed */
typedef void (*sgl_AddClipRect_4i_fn)     (int l, int t, int r, int b);
/* sgl_LoadMemoryTexture(name, mode) — loads a font atlas (.aim) or
 * other texture image from the active archive into SGL's memory-texture
 * cache.  Returns a `texture *` (object with vtable in slot 0) that
 * can be passed to sgl_MemoryFont_Create* as the glyph source.
 *
 * The `mode` arg gets passed to the texture-build worker (FUN_0501de60
 * in the SGL DLL) as a format/blend flag.  Retail's font loader
 * (FUN_004bca00) always passes mode=3 — the value used by the .aim
 * format for monochrome alpha glyphs.  Other values are TBD; we follow
 * retail.
 *
 * Retail wraps the call in a save/set/restore around
 * sgl_SetArchive(g_sgl_archive); our drop-in does the same. */
typedef void *(*sgl_LoadMemoryTexture_fn) (const char *name, int mode);
/* sgl_MemoryFont_CreateProportional(charset, texture, cell_w, cell_h,
 *                                    baseline_adjust, space_width)
 * — build a proportional-width font from a glyph atlas.  `charset`
 * is a contiguous string of the characters the atlas covers in their
 * draw order (retail uses the printable ASCII range " !\"#$%...~");
 * the constructor records each char's position-in-charset and uses
 * that as the X-offset into the atlas (src_x = cell_w * glyph_idx).
 * `texture` is the result of sgl_LoadMemoryTexture.  `baseline_adjust`
 * is a per-glyph width offset (added to the measured width inside
 * FUN_0500e7e0; retail passes the third INI Params int, which is 0
 * for all shipped fonts).  `space_width` is the fallback glyph width
 * used when the measured width is <= baseline_adjust (retail passes
 * SpaceWidth from the INI, default 4).
 *
 * IMPORTANT: the SGL impl is `ret 0x18` — callee pops 6 stack args.
 * Calling with the wrong arity reads garbage stack values for the
 * missing args, which makes font+0x120 / font+0x124 garbage bytes,
 * which makes the width-scanner produce garbled widths, which makes
 * sgl_DrawText render glyphs at wrong widths (= visually scrambled
 * text).  See PROGRESS 2026-05-25 "Text-render charset RE'd". */
typedef void *(*sgl_MemoryFont_CreateProportional_fn)(const char *charset,
                                                      void *texture,
                                                      int cell_w, int cell_h,
                                                      int baseline_adjust,
                                                      int space_width);
/* sgl_MemoryFont_CreateKerning — same 6-arg shape as Proportional;
 * additionally reads a kerning table from the atlas (per-pair advance
 * offsets).  Used by Font3 (elgreco24.aim) in retail.  SGL impl is
 * `ret 0x18`. */
typedef void *(*sgl_MemoryFont_CreateKerning_fn)    (const char *charset,
                                                      void *texture,
                                                      int cell_w, int cell_h,
                                                      int baseline_adjust,
                                                      int space_width);
/* sgl_MemoryFont_CreateFixed(charset, texture, cell_w, cell_h, advance)
 * — fixed-width font; every char advances by `advance` pixels
 * regardless of the glyph's visual width.  5th arg goes to this+0xc
 * which the proportional/kerning variants leave as 0xffffffff. */
typedef void *(*sgl_MemoryFont_CreateFixed_fn)      (const char *charset,
                                                      void *texture,
                                                      int cell_w, int cell_h,
                                                      int advance);
typedef void (*sgl_FreeFont_fn)           (void *font);
typedef void (*sgl_SetFont_fn)            (void *font);
typedef void (*sgl_SetTextMode_fn)        (int mode);  /* x-anchor alignment: 2 = right, 3 = center, else left.  0 and 1
                                                        * draw identically (DLL FUN_0500edb0 only tests ==2 / ==3);
                                                        * retail passes 1 for left-aligned top-bar text. */
typedef void (*sgl_DrawText_fn)           (int x, int y, const char *str);
/* sgl_SetBlendMode(mode) — save+set the active blend mode; returns
 * prior mode (single-byte at screen+0x37 inside the SGL DLL).  Mode 0
 * is "opaque" (no blending); other values toggle additive / source-
 * alpha / etc. — values TBD by experiment.  Used by retail's UI
 * drawing helpers (FUN_0040cda0 etc.) wrapping their per-rect ops. */
typedef uint32_t (*sgl_SetBlendMode_fn)   (uint32_t mode);
/* sgl_CreateMemoryTexture(w, h, flags) — allocate an offscreen memory
 * surface.  flags 0 = the default (32-bit) render surface; 0x5000010 =
 * the 8-bit paletted working surface used by the minimap recolor (the
 * stretch into it does the engine's 32→8 quantization).  Returns a
 * surface handle (pass to SetRenderSource/SetRenderDest as an int). */
typedef void *(*sgl_CreateMemoryTexture_fn)(int w, int h, uint32_t flags);
typedef void  (*sgl_FreeMemoryTexture_fn) (void *surf);
/* sgl_GetTextureInfo(tex, out) — fills out[0]=width, out[1]=height
 * (further dwords TBD).  Used by the minimap build to read the source
 * .aim dims for the stretch. */
typedef void  (*sgl_GetTextureInfo_fn)    (void *tex, int *out);
/* sgl_LockTexture(tex, out, mode) — lock a memory surface for CPU pixel
 * access.  Writes out[0]=pixel base pointer and out[4]=row pitch (bytes);
 * out[1..3] are surface metadata (unused here).  mode 3 = read/write
 * (the value the minimap recolor passes).  Pair with UnlockTexture. */
typedef int   (*sgl_LockTexture_fn)       (void *tex, void *out, int mode);
typedef void  (*sgl_UnlockTexture_fn)     (void *tex);
/* sgl_ChangeTextureFlags(tex, flags) — set a texture's format/blend
 * flags; returns the prior flags (save/restore protocol).  The minimap
 * build wraps the stretch in ChangeTextureFlags(src, 0) … (restore). */
typedef int   (*sgl_ChangeTextureFlags_fn)(void *tex, uint32_t flags);

/* Base load address of the resolved ddraw_Dll.dll (the SGL renderer), or
 * NULL before sgl_load().  On Win32 the HMODULE *is* the module base VA, so
 * an SGL DLL global at decompile VA 0x05xxxxxx is reachable as
 * base + (VA - 0x05000000).  Used by the CPU alpha compositor to read the
 * active dest-surface global DAT_0506e984 (see src/sgl_alpha.c). */
void *sgl_module_base(void);

#endif /* OPENMARE_SGL_H */
