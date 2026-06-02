#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

#include "arc.h"

/* container ops */
arc_CreateContainerEx_fn arc_CreateContainerEx = NULL;
arc_AppendArchive_fn     arc_AppendArchive     = NULL;
arc_ReleaseContainer_fn  arc_ReleaseContainer  = NULL;
/* CArcFile file ops */
arc_CreateFile_fn        arc_CreateFile        = NULL;
arc_FileLength_fn        arc_FileLength        = NULL;
arc_Read_fn              arc_Read              = NULL;
arc_ReleaseFile_fn       arc_ReleaseFile       = NULL;

static HMODULE g_arc_dll = NULL;

static void arc_null_exports(void)
{
    arc_CreateContainerEx = NULL;
    arc_AppendArchive     = NULL;
    arc_ReleaseContainer  = NULL;
    arc_CreateFile        = NULL;
    arc_FileLength        = NULL;
    arc_Read              = NULL;
    arc_ReleaseFile       = NULL;
}

int arc_load(const char *dll_path)
{
    if (g_arc_dll) return 1;

    g_arc_dll = LoadLibraryA(dll_path);
    if (!g_arc_dll) {
        fprintf(stderr, "[arc] LoadLibraryA(\"%s\") failed: %lu\n",
                dll_path, GetLastError());
        return 0;
    }

    int missing = 0;
    /* GetProcAddress returns FARPROC (a zero-arg stdcall fn ptr); cast via
     * void* to suppress -Wcast-function-type without changing semantics. */
#define ARC_RESOLVE(var, sym, ty)                                            \
    var = (ty)(void *)GetProcAddress(g_arc_dll, sym);                        \
    if (!var) { fprintf(stderr, "[arc] missing: %s\n", sym); missing++; }
    ARC_RESOLVE(arc_CreateContainerEx, "arc_CreateContainerEx", arc_CreateContainerEx_fn)
    ARC_RESOLVE(arc_AppendArchive,     "arc_AppendArchive",     arc_AppendArchive_fn)
    ARC_RESOLVE(arc_ReleaseContainer,  "arc_ReleaseContainer",  arc_ReleaseContainer_fn)
    ARC_RESOLVE(arc_CreateFile,        "arc_CreateFile",        arc_CreateFile_fn)
    ARC_RESOLVE(arc_FileLength,        "arc_FileLength",        arc_FileLength_fn)
    ARC_RESOLVE(arc_Read,              "arc_Read",              arc_Read_fn)
    ARC_RESOLVE(arc_ReleaseFile,       "arc_ReleaseFile",       arc_ReleaseFile_fn)
#undef ARC_RESOLVE

    if (missing) {
        fprintf(stderr, "[arc] %d unresolved symbol(s)\n", missing);
        FreeLibrary(g_arc_dll);
        g_arc_dll = NULL;
        arc_null_exports();
        return 0;
    }
    fprintf(stderr, "[arc] loaded \"%s\" (7 symbols)\n", dll_path);
    return 1;
}

void arc_unload(void)
{
    if (!g_arc_dll) return;
    FreeLibrary(g_arc_dll);
    g_arc_dll = NULL;
    arc_null_exports();
}

/* ── CArcFile — port of FUN_004027{40,60,80,a0,860}. ─────────────────── */

/* FUN_00402740: ctor. Retail also installs the vtable ptr (PTR @ 0x66a7dc);
 * we drop it (no virtual dispatch). */
void arc_file_init(arc_file *f)
{
    f->handle = 0;
}

/* FUN_00402760: open `name` out of `container`. Retail's CArcFile::Open
 * takes a trailing flags word (always 0x8000) that the wrapper discards
 * before calling the 2-arg arc_CreateFile — so we omit it (quirk #36). */
int arc_file_open(arc_file *f, int container, const char *name)
{
    f->handle = arc_CreateFile ? arc_CreateFile(container, name) : 0;
    return f->handle;
}

/* FUN_00402860: byte length of the open file, 0 if none open. */
int arc_file_length(arc_file *f)
{
    if (f->handle == 0) return 0;
    return arc_FileLength(f->handle);
}

/* FUN_004027a0: read `size` bytes into `buf`, returning bytes read (0 if no
 * file open). */
int arc_file_read(arc_file *f, void *buf, int size)
{
    if (f->handle == 0) return 0;
    return arc_Read(f->handle, buf, size);
}

/* FUN_00402780: release the handle (idempotent). */
void arc_file_close(arc_file *f)
{
    if (f->handle != 0) {
        arc_ReleaseFile(f->handle);
        f->handle = 0;
    }
}

int arc_read_member(int container, const char *name,
                    void **out_buf, int *out_len)
{
    *out_buf = NULL;
    if (out_len) *out_len = 0;

    if (!arc_CreateFile || !arc_FileLength || !arc_Read || !arc_ReleaseFile)
        return 0;

    arc_file f;
    arc_file_init(&f);
    if (arc_file_open(&f, container, name) == 0) {
        fprintf(stderr, "[arc] open(\"%s\") not found in container %d\n",
                name, container);
        return 0;
    }

    int ok = 0;
    int len = arc_file_length(&f);
    if (len <= 0) {
        fprintf(stderr, "[arc] length(\"%s\") = %d\n", name, len);
        goto close;
    }

    void *buf = malloc((size_t)len);
    if (!buf) {
        fprintf(stderr, "[arc] OOM allocating %d bytes for %s\n", len, name);
        goto close;
    }

    int got = arc_file_read(&f, buf, len);
    if (got != len) {
        fprintf(stderr, "[arc] read(\"%s\") got %d of %d\n", name, got, len);
        free(buf);
        goto close;
    }

    *out_buf = buf;
    if (out_len) *out_len = len;
    ok = 1;

close:
    arc_file_close(&f);
    return ok;
}
