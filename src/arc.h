/*
 * arc — minimal binding to archiver.dll's container / archive API.
 *
 * Patrician 3 ships its own `archiver.dll` (in the game directory)
 * exporting an `arc_*` API for managing "containers" of stacked CPR
 * archives, plus a `cpr_*` API for low-level CPR file IO.  We bind just
 * the container ops needed for `sgl_SetArchive`: create the container,
 * append CPRs by path, release.  The CPR IO is read by the SGL renderer
 * DLL directly once the container has been registered via sgl_SetArchive.
 *
 * See `docs/findings/sgl-renderer.md` ("renderer bring-up sequence") and
 * the decompile of `FUN_004bc880` (the engine wrapper that calls
 * `arc_CreateContainerEx("sgl2d", 1)` + `arc_AppendArchive` ×N +
 * `sgl_SetArchive`).
 */
#ifndef OPENMARE_ARC_H
#define OPENMARE_ARC_H

/* All exports are __cdecl (the archiver.dll names are undecorated). */

/* Create a named container.  Retail call: `arc_CreateContainerEx("sgl2d", 1)`
 * — the second arg is a flag (likely "writable" or "kind"; retail always
 * passes 1).  Returns an opaque container handle (treated as int by the
 * engine), or 0 on failure. */
typedef int (*arc_CreateContainerEx_fn)(const char *name, int kind);

/* Append a CPR archive by file path to an existing container.  Returns
 * non-zero on success, 0 if the file is missing / not a CPR / etc.
 * (Retail uses the 0-return as the loop terminator when probing for
 * `p2arch0_eng.cpr`, `p2arch1_eng.cpr`, ….) */
typedef int (*arc_AppendArchive_fn)(int container, const char *path);

/* Release a container handle.  Called on the no-archives-found path
 * in `FUN_004bc880`. */
typedef void (*arc_ReleaseContainer_fn)(int container);

extern arc_CreateContainerEx_fn arc_CreateContainerEx;
extern arc_AppendArchive_fn     arc_AppendArchive;
extern arc_ReleaseContainer_fn  arc_ReleaseContainer;

/* LoadLibraryA(dll_path) + GetProcAddress for the three exports above.
 * Returns 1 on success, 0 if the DLL or any symbol is missing.  On
 * failure all three globals are NULL so callers can fail-soft.  Default
 * `dll_path` for retail's GOG install is "archiver.dll" (resolved via
 * the cwd / SetDllDirectoryA chain set up in `init_game_dir`). */
int  arc_load(const char *dll_path);
void arc_unload(void);

#endif /* OPENMARE_ARC_H */
