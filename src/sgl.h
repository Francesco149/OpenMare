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
#include "sgl_table.h"

typedef void (WINAPI *sgl_fn)(void);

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

#endif /* OPENMARE_SGL_H */
