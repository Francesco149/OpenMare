/* cpr — archiver.dll low-level CPR file IO binding. See cpr.h. */
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

#include "cpr.h"

cpr_OpenArchiveRO_fn cpr_OpenArchiveRO = NULL;
cpr_OpenFile_fn      cpr_OpenFile      = NULL;
cpr_GetFileLength_fn cpr_GetFileLength = NULL;
cpr_ReadFromFile_fn  cpr_ReadFromFile  = NULL;
cpr_CloseFile_fn     cpr_CloseFile     = NULL;
cpr_CloseArchive_fn  cpr_CloseArchive  = NULL;

static HMODULE g_cpr_dll = NULL;

int cpr_load(const char *dll_path)
{
    if (g_cpr_dll) return 1;  /* already loaded */
    g_cpr_dll = LoadLibraryA(dll_path);
    if (!g_cpr_dll) {
        fprintf(stderr, "[cpr] LoadLibraryA(\"%s\") failed: %lu\n",
                dll_path, GetLastError());
        return 0;
    }
    int missing = 0;
#define CPR_RESOLVE(var, sym, ty)                                            \
    var = (ty)(void *)GetProcAddress(g_cpr_dll, sym);                        \
    if (!var) { fprintf(stderr, "[cpr] missing: %s\n", sym); missing++; }
    CPR_RESOLVE(cpr_OpenArchiveRO, "cpr_OpenArchiveRO", cpr_OpenArchiveRO_fn)
    CPR_RESOLVE(cpr_OpenFile,      "cpr_OpenFile",      cpr_OpenFile_fn)
    CPR_RESOLVE(cpr_GetFileLength, "cpr_GetFileLength", cpr_GetFileLength_fn)
    CPR_RESOLVE(cpr_ReadFromFile,  "cpr_ReadFromFile",  cpr_ReadFromFile_fn)
    CPR_RESOLVE(cpr_CloseFile,     "cpr_CloseFile",     cpr_CloseFile_fn)
    CPR_RESOLVE(cpr_CloseArchive,  "cpr_CloseArchive",  cpr_CloseArchive_fn)
#undef CPR_RESOLVE
    if (missing) {
        fprintf(stderr, "[cpr] %d unresolved symbol(s)\n", missing);
        return 0;
    }
    return 1;
}

void cpr_unload(void)
{
    if (g_cpr_dll) { FreeLibrary(g_cpr_dll); g_cpr_dll = NULL; }
    cpr_OpenArchiveRO = NULL; cpr_OpenFile = NULL;
    cpr_GetFileLength = NULL; cpr_ReadFromFile = NULL;
    cpr_CloseFile = NULL;     cpr_CloseArchive = NULL;
}

int cpr_read_whole(const char *cpr_path, const char *name,
                   void **out_buf, int *out_len)
{
    *out_buf = NULL;
    if (out_len) *out_len = 0;
    if (!cpr_OpenArchiveRO || !cpr_OpenFile || !cpr_GetFileLength ||
        !cpr_ReadFromFile  || !cpr_CloseFile || !cpr_CloseArchive) {
        return 0;
    }

    int arc = cpr_OpenArchiveRO(cpr_path);
    if (!arc) {
        fprintf(stderr, "[cpr] OpenArchiveRO(\"%s\") failed\n", cpr_path);
        return 0;
    }

    int ok = 0;
    int fh = cpr_OpenFile(name, arc);
    if (!fh) {
        fprintf(stderr, "[cpr] OpenFile(\"%s\") not found in %s\n",
                name, cpr_path);
        goto close_arc;
    }

    int len = cpr_GetFileLength(fh);
    if (len <= 0) {
        fprintf(stderr, "[cpr] GetFileLength(\"%s\") = %d\n", name, len);
        goto close_file;
    }

    void *buf = malloc((size_t)len);
    if (!buf) {
        fprintf(stderr, "[cpr] OOM allocating %d bytes for %s\n", len, name);
        goto close_file;
    }

    int got = cpr_ReadFromFile(fh, buf, len);
    if (got != len) {
        fprintf(stderr, "[cpr] ReadFromFile(\"%s\") read %d of %d\n",
                name, got, len);
        free(buf);
        goto close_file;
    }

    *out_buf = buf;
    if (out_len) *out_len = len;
    ok = 1;

close_file:
    cpr_CloseFile(fh);
close_arc:
    cpr_CloseArchive(arc);
    return ok;
}
