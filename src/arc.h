/*
 * arc — minimal binding to archiver.dll's container / archive API.
 *
 * Patrician 3 ships its own `archiver.dll` (in the game directory)
 * exporting an `arc_*` API for managing "containers" of stacked CPR
 * archives, plus a `cpr_*` API for low-level CPR file IO.  We bind two
 * slices: the container ops needed for `sgl_SetArchive` (create the
 * container, append CPRs by path, release — so the SGL renderer DLL can
 * read its sprites), and the CArcFile *file* ops the engine's world-loader
 * uses to read individual members (.town/.spawn/.nodes) by name onto the
 * CPU through that same container (see the CArcFile section below).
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

/* ── CArcFile file IO ──────────────────────────────────────────────────
 *
 * Reads an individual member *by name* out of a mounted container (the
 * stack of CPRs built by arc_CreateContainerEx + arc_AppendArchive).  This
 * is the path the engine's world-loader uses, and it is distinct from the
 * `cpr_*` direct API in `cpr.h`:
 *   - cpr_read_whole(cpr_path, name, …) opens ONE .cpr by filesystem path.
 *   - arc_read_member(container, name, …) reads through the container, so a
 *     later-appended patch CPR (p2arch1_eng.cpr) overlays p2arch0_eng.cpr —
 *     the precedence the world-loader relies on.
 *
 * The four Archiver.dll file exports (all __cdecl, undecorated).  Recovered
 * from the engine's CArcFile wrapper (FUN_004027{60,a0,80,860}) cross-checked
 * against the Archiver.dll export disassembly:
 *
 *   arc_CreateFile(container, name) -> file handle (0 = not found)
 *   arc_FileLength(file)            -> byte length
 *   arc_Read(file, buf, size)       -> bytes read
 *   arc_ReleaseFile(file)           -> void
 *
 * Note the wrapper's CArcFile::Open(name, flags) takes a flags word —
 * retail always passes 0x8000 — but the wrapper DISCARDS it before calling
 * the 2-arg arc_CreateFile(container, name).  See engine-quirks.md #36; this
 * is why arc_file_open() below omits a flags parameter. */
typedef int  (*arc_CreateFile_fn)(int container, const char *name);
typedef int  (*arc_FileLength_fn)(int file);
typedef int  (*arc_Read_fn)(int file, void *buf, int size);
typedef void (*arc_ReleaseFile_fn)(int file);

extern arc_CreateFile_fn  arc_CreateFile;
extern arc_FileLength_fn  arc_FileLength;
extern arc_Read_fn        arc_Read;
extern arc_ReleaseFile_fn arc_ReleaseFile;

/* CArcFile — faithful port of the engine's tiny {vtable, handle} RAII class
 * (ctor FUN_00402740 .. close FUN_00402780).  We keep only the handle; the
 * single virtual (a scalar-deleting dtor that just calls Close) folds into
 * arc_file_close.  `handle` is 0 when no file is open. */
typedef struct arc_file { int handle; } arc_file;

void arc_file_init  (arc_file *f);                                 /* FUN_00402740 */
int  arc_file_open  (arc_file *f, int container, const char *name);/* FUN_00402760 */
int  arc_file_length(arc_file *f);                                 /* FUN_00402860 */
int  arc_file_read  (arc_file *f, void *buf, int size);            /* FUN_004027a0 */
void arc_file_close (arc_file *f);                                 /* FUN_00402780 */

/* The whole-file read idiom every M2 reader performs (FUN_0058e8c0 /
 * FUN_0058eb30): open(name) -> length -> malloc -> read -> close.  Reads
 * through `container` (retail: the DAT_006dccc8 handle; in the drop-in,
 * main.c's g_sgl_archive).  On success returns 1 with *out_buf (caller
 * frees) and *out_len set; on any failure (binding unresolved, file not
 * found, zero/negative length, short read, OOM) returns 0 with *out_buf =
 * NULL.  The short-read check is a defensive addition over retail (which
 * ignores arc_Read's return), matching cpr_read_whole(). */
int  arc_read_member(int container, const char *name,
                     void **out_buf, int *out_len);

/* LoadLibraryA(dll_path) + GetProcAddress for all seven exports above (the
 * three container ops + the four CArcFile file ops).  Returns 1 on success,
 * 0 if the DLL or any symbol is missing.  On failure all seven globals are
 * NULL so callers can fail-soft.  Default `dll_path` for retail's GOG
 * install is "archiver.dll" (resolved via the cwd / SetDllDirectoryA chain
 * set up in `init_game_dir`). */
int  arc_load(const char *dll_path);
void arc_unload(void);

#endif /* OPENMARE_ARC_H */
