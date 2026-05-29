/*
 * cpr — minimal binding to archiver.dll's low-level CPR file IO.
 *
 * Where `arc.{c,h}` binds the *container* API (stacking CPRs for the SGL
 * renderer to read through `sgl_SetArchive`), this binds the `cpr_*` file
 * API so the port can read an archived file's bytes onto the CPU — needed
 * for assets we hit-test / parse ourselves rather than hand to the renderer
 * (e.g. `hmenu_colormap.bmp`, the main-menu hit-test mask).
 *
 * Signatures recovered from archiver.dll disassembly + the SGL DLL's CPR
 * file wrapper (FUN_05001060/.._0d0/.._140/.._1e0 in docs/decompiled-sgl).
 * All exports are __cdecl (undecorated names). Handles are opaque ints.
 */
#ifndef OPENMARE_CPR_H
#define OPENMARE_CPR_H

/* cpr_OpenArchiveRO(path) → archive handle (0 on failure). Read-only open;
 * safe to call even while the SGL renderer has the same CPR mounted. */
typedef int  (*cpr_OpenArchiveRO_fn)(const char *path);
/* cpr_OpenFile(name, archive) → file handle (0 if not found). `name` is the
 * in-archive path, backslash-separated, case as stored (e.g.
 * "images\\Options\\hmenu_colormap.bmp"). */
typedef int  (*cpr_OpenFile_fn)(const char *name, int archive);
typedef int  (*cpr_GetFileLength_fn)(int file);
/* cpr_ReadFromFile(file, buf, size) → bytes read. */
typedef int  (*cpr_ReadFromFile_fn)(int file, void *buf, int size);
typedef void (*cpr_CloseFile_fn)(int file);
typedef void (*cpr_CloseArchive_fn)(int archive);

extern cpr_OpenArchiveRO_fn cpr_OpenArchiveRO;
extern cpr_OpenFile_fn       cpr_OpenFile;
extern cpr_GetFileLength_fn  cpr_GetFileLength;
extern cpr_ReadFromFile_fn   cpr_ReadFromFile;
extern cpr_CloseFile_fn      cpr_CloseFile;
extern cpr_CloseArchive_fn   cpr_CloseArchive;

/* LoadLibraryA(dll_path) + resolve the six exports. Returns 1 on success,
 * 0 if the DLL or any symbol is missing (all globals NULL on failure so
 * callers can fail-soft). Idempotent. Default dll_path "archiver.dll". */
int  cpr_load(const char *dll_path);
void cpr_unload(void);

/* Read a whole archived file into a freshly malloc'd buffer. On success
 * returns 1 with *out_buf (caller frees) and *out_len set; 0 on any failure
 * (archive/file not found, read short, OOM) with *out_buf = NULL. */
int  cpr_read_whole(const char *cpr_path, const char *name,
                    void **out_buf, int *out_len);

#endif /* OPENMARE_CPR_H */
