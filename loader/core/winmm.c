/* winmm.c: the way in.  Patrician3.exe imports winmm.dll, and Windows looks in the game's folder first, so this DLL carries that name.  Its exports
 * (winmm.names, gen_winmm.py) are jumps; each finds the system's function on its first call.
 * Wine and Proton prefer their own winmm.dll to the one in the folder, unless told otherwise (WINEDLLOVERRIDES).  There the way in is Patrician3.exe.manifest beside
 * the exe: it sends the name winmm.dll to openmare\openmare.dll, the same file under a name Wine has none for.
 * That works for Steam's exe.  GOG has put a manifest into its own, which counts instead of one beside it: there the player sets WINEDLLOVERRIDES=winmm=n,b. */
#include "om.h"
#include <string.h>

extern void *om_wm_fn[]; extern const char *const om_wm_name[]; extern const DWORD om_wm_ordinal[];

static int WINAPI missing(void) { return 0; }

__attribute__((force_align_arg_pointer)) void *om_wm_resolve(int i)
{
    static HMODULE real;
    DWORD err = GetLastError();
    if (!real) {
        wchar_t p[MAX_PATH];
        UINT n = GetSystemDirectoryW(p, MAX_PATH - 16);
        lstrcpyW(p + n, L"\\winmm.dll");
        real = LoadLibraryW(p);
    }
    const char *name = om_wm_name[i] ? om_wm_name[i] : MAKEINTRESOURCEA(om_wm_ordinal[i]);
    void *f = real ? (void *)GetProcAddress(real, name) : NULL;
    if (!f) om_log("winmm: the system has no export %lu (%s)", om_wm_ordinal[i], om_wm_name[i] ? om_wm_name[i] : "no name");
    else om_wm_fn[i] = f;
    SetLastError(err);
    return f ? f : (void *)missing;
}

/* Windows would take the manifest too, for Steam's exe, and then a player who removes the loader and forgets this one file has a game that does not start: its winmm.dll
 * is sent to a folder that is gone.  Windows does not need it, so there it goes at the first start (it is asked for by content: another one stays).  Tried on Windows 11:
 * the next start takes winmm.dll from the game's folder, or the system's.  A game that was started before the unzipping never sees the manifest: Windows remembers. */
void om_manifest_tidy(void)
{
    wchar_t p[MAX_PATH + 40]; char b[1024]; DWORD n = 0;
    if (GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")) return;
    wsprintfW(p, L"%swinmm.dll", om_game_dir);
    if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) return;       /* the only way in: it stays */
    wsprintfW(p, L"%sPatrician3.exe.manifest", om_game_dir);
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    if (!ReadFile(f, b, sizeof b - 1, &n, NULL)) n = 0;
    CloseHandle(f);
    b[n] = 0;
    if (!strstr(b, "loadFrom='openmare\\openmare.dll'")) return;
    if (DeleteFileW(p)) om_log("Patrician3.exe.manifest removed: only Wine and Proton need it");
    else om_log("Patrician3.exe.manifest cannot be removed (%lu): whoever deletes the loader has to delete it too", GetLastError());
}
