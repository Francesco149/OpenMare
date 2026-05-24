#include <stdio.h>
#include <windows.h>

#include "arc.h"

arc_CreateContainerEx_fn arc_CreateContainerEx = NULL;
arc_AppendArchive_fn     arc_AppendArchive     = NULL;
arc_ReleaseContainer_fn  arc_ReleaseContainer  = NULL;

static HMODULE g_arc_dll = NULL;

int arc_load(const char *dll_path)
{
    if (g_arc_dll) return 1;

    g_arc_dll = LoadLibraryA(dll_path);
    if (!g_arc_dll) {
        fprintf(stderr, "[arc] LoadLibraryA(\"%s\") failed: %lu\n",
                dll_path, GetLastError());
        return 0;
    }

    /* GetProcAddress returns FARPROC (a zero-arg stdcall fn ptr); cast via
     * void* to suppress -Wcast-function-type without changing semantics. */
    arc_CreateContainerEx = (arc_CreateContainerEx_fn)(void *)
        GetProcAddress(g_arc_dll, "arc_CreateContainerEx");
    arc_AppendArchive = (arc_AppendArchive_fn)(void *)
        GetProcAddress(g_arc_dll, "arc_AppendArchive");
    arc_ReleaseContainer = (arc_ReleaseContainer_fn)(void *)
        GetProcAddress(g_arc_dll, "arc_ReleaseContainer");

    if (!arc_CreateContainerEx || !arc_AppendArchive || !arc_ReleaseContainer) {
        fprintf(stderr, "[arc] missing exports — CreateContainerEx=%p "
                "AppendArchive=%p ReleaseContainer=%p\n",
                (void *)arc_CreateContainerEx,
                (void *)arc_AppendArchive,
                (void *)arc_ReleaseContainer);
        FreeLibrary(g_arc_dll);
        g_arc_dll = NULL;
        arc_CreateContainerEx = NULL;
        arc_AppendArchive     = NULL;
        arc_ReleaseContainer  = NULL;
        return 0;
    }
    fprintf(stderr, "[arc] loaded \"%s\" (3 symbols)\n", dll_path);
    return 1;
}

void arc_unload(void)
{
    if (!g_arc_dll) return;
    FreeLibrary(g_arc_dll);
    g_arc_dll = NULL;
    arc_CreateContainerEx = NULL;
    arc_AppendArchive     = NULL;
    arc_ReleaseContainer  = NULL;
}
