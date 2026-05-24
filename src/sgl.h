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
typedef int  (*sgl_SetRenderSource_fn)    (int idx);  /* idx -1 = ? — retail uses for save/restore */
typedef int  (*sgl_SetRenderDest_fn)      (int idx);  /* idx -3 = ? — retail uses for save/restore */
typedef void (*sgl_Blt_RC_fn)             (int arg);  /* retail's end_of_frame composite — arg=0 */
typedef void (*sgl_Begin3D_fn)            (void);
typedef void (*sgl_Finish3D_fn)           (void);
typedef void (*sgl_ClearBuffer_fn)        (int mode, int color, float depth);
typedef void (*sgl_SetZoomFactor_fn)      (float fa, float fb, float fc);  /* TBD what each means; retail passes (400, 400, 1.0) */
typedef int  (*sgl_SetArchive_fn)         (int container);  /* register an archiver.dll container as the texture/sprite source — 0 to clear */
typedef int  (*sgl_Set2dClippingMode_fn)  (int mode);  /* save+set 2D clip mode; returns prior mode. Retail per-frame: 1=fullscreen / 2=windowed */
typedef void (*sgl_AddClipRect_4i_fn)     (int l, int t, int r, int b);

#endif /* OPENMARE_SGL_H */
