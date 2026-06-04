#include <stdio.h>
#include <windows.h>

#include "sgl.h"

/* Slot storage — one global per sgl_* symbol. */
#define SGL_DEFN(name) sgl_fn name = NULL;
SGL_FUNCTIONS(SGL_DEFN)
#undef SGL_DEFN

static HMODULE g_sgl_dll = NULL;

int sgl_load(const char *dll_path)
{
    if (g_sgl_dll) return 1;  /* already loaded */

    g_sgl_dll = LoadLibraryA(dll_path);
    if (!g_sgl_dll) {
        fprintf(stderr, "[sgl] LoadLibraryA(\"%s\") failed: %lu\n",
                dll_path, GetLastError());
        return 0;
    }

    int missing = 0;
#define SGL_RESOLVE(name)                                                    \
    name = (sgl_fn)GetProcAddress(g_sgl_dll, #name);                         \
    if (!name) {                                                             \
        fprintf(stderr, "[sgl] missing: %s\n", #name);                       \
        missing++;                                                           \
    }
    SGL_FUNCTIONS(SGL_RESOLVE)
#undef SGL_RESOLVE

    if (missing) {
        fprintf(stderr, "[sgl] %d unresolved symbols out of %d\n",
                missing, SGL_FUNCTION_COUNT);
        return 0;
    }
    fprintf(stderr, "[sgl] loaded \"%s\" (%d symbols)\n",
            dll_path, SGL_FUNCTION_COUNT);
    return 1;
}

void *sgl_module_base(void)
{
    return (void *)g_sgl_dll;
}

void sgl_unload(void)
{
    if (!g_sgl_dll) return;
    FreeLibrary(g_sgl_dll);
    g_sgl_dll = NULL;

#define SGL_CLEAR(name) name = NULL;
    SGL_FUNCTIONS(SGL_CLEAR)
#undef SGL_CLEAR
}
