/*
 * sgl_alpha.h — CPU source-alpha "over" compositor for the SGL secondary.
 *
 * The SGL DLL's exposed blit (sgl_DrawBitmapRect → vtable[15] FUN_05014740)
 * cannot composite a 32-bit RGBA source with `dst·(1−α) + src·α`: its blend
 * kernels live in the runtime-generated `-rwx` ASSEG segment (0x0508d000), and
 * no `+0x37` blend byte / SetConstantColor combination reachable through that
 * path selects a lerp kernel — index 3 is *additive* (engine-quirks #22,
 * RESOLVED 2026-06-02; the kernels are JIT-emitted so there is no static lerp
 * to call).  Retail composites alpha widgets (the feather cursor, the toolbar
 * glyphs, the minimap bevel, the detail-square lip/shadow) through the DLL's
 * internal C2DAnimation path, which the EXE/our drop-in never reaches.
 *
 * Rather than reproduce the generated blitter, we do the lerp on the CPU
 * directly into the active dest's pixel buffer (the SGL secondary is a plain
 * 32-bpp CPU surface — plans/sgl-impl-own-device.md §P0 sanctions exactly
 * this).  This is the single piece that unblocks all four alpha widgets.
 */
#ifndef OPENMARE_SGL_ALPHA_H
#define OPENMARE_SGL_ALPHA_H

/* Composite a loaded SGL texture's (sx,sy,w,h) sub-rect onto the active dest
 * surface (DAT_0506e984 — the secondary during a normal frame) at (dx,dy),
 * using straight source-alpha: out.rgb = dst.rgb·(1−a) + src.rgb·a, a = the
 * source pixel's high (alpha) byte.  No scaling (src rect == dst rect).
 * Clipped to the dest surface bounds.
 *
 *   src_tex  — handle from sgl_LoadTexture / sgl_GetTexture (a direct ptr).
 *   sx,sy    — top-left of the source sub-rect (atlas cell origin).
 *   dx,dy    — top-left on the dest surface.
 *   w,h      — sub-rect size.
 *
 * Returns 1 on a successful composite, 0 if a precondition failed (slots
 * unresolved, lock failed, or either surface is not 32-bpp).  Safe to call
 * every frame; it only reads+writes the locked pixel windows. */
int sgl_blit_alpha(void *src_tex, int sx, int sy, int dx, int dy, int w, int h);

/* Saturating per-channel ADD of rgb_add (0x00RRGGBB) over a dest rect of the
 * active render target — the blend retail's line/box overlays use (the
 * minimap viewport box brightens the pixels under it by the constant color,
 * +200 where edges overlap at corners; see findings/ingame-minimap.md
 * §viewport box).  Same lock mechanics as sgl_blit_alpha.  Returns 1 on
 * success. */
int sgl_add_rect(int dx, int dy, int w, int h, unsigned rgb_add);

#endif /* OPENMARE_SGL_ALPHA_H */
