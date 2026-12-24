/* winmm.c: the way in.  Patrician3.exe imports winmm.dll, and Windows looks in the game's folder first, so this DLL carries that name.  Its exports
 * (winmm.names, gen_winmm.py) are jumps; each finds the system's function on its first call.
 * Wine and Proton prefer their own winmm.dll to the one in the folder, unless told otherwise (WINEDLLOVERRIDES).  There the way in is Patrician3.exe.manifest beside
 * the exe: it sends the name winmm.dll to openmare\openmare.dll, the same file under a name Wine has none for.
 * That works for Steam's exe.  GOG has put a manifest into its own, which counts instead of one beside it: there the player sets WINEDLLOVERRIDES=winmm=n,b. */
#include "om.h"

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
