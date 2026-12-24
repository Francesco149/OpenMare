/* others.c: other mods in the game's folder.  Several exist for this game (docs/reference/mods-and-wishes.md), and each changes the same places in the
 * code and draws the picture itself: two at once end in a crash that nobody can explain.  So the loader looks first, stays off when it is not alone,
 * and says so to the player in words, once. */
#include "om.h"
#include <stdio.h>
#include <stdlib.h>

#define SGL_DATE 0x3bcea135u                            /* ddraw_Dll.dll of 2001, GOG's and Steam's */
#define GOG_DATE 0x6079be00u                            /* GOG's ddraw.dll: it comes with the game, and the display part makes it idle */

static DWORD link_date(const char *name, DWORD *size)   /* of a file in the game's folder; 0 = there is none */
{
    wchar_t p[MAX_PATH]; uint8_t b[4096]; DWORD n = 0, at;
    _snwprintf(p, MAX_PATH - 1, L"%ls%hs", om_game_dir, name);
    p[MAX_PATH - 1] = 0;
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    *size = GetFileSize(f, NULL);
    if (!ReadFile(f, b, sizeof b, &n, NULL)) n = 0;
    CloseHandle(f);
    if (n < 64 || (at = *(DWORD *)(b + 60)) > n - 12) return 1;         /* not a DLL at all: not a known one either */
    at = *(DWORD *)(b + at + 8);
    return at ? at : 1;
}
static int is_loaded(const char *name)                  /* from the game's folder, not the system's own of that name */
{
    wchar_t p[MAX_PATH];
    HMODULE m = GetModuleHandleA(name);
    return m && GetModuleFileNameW(m, p, MAX_PATH) && !_wcsnicmp(p, om_game_dir, wcslen(om_game_dir));
}
static void renderer(char *out)                         /* the name in gl.cfg, as the game reads it */
{
    char l[256], v[64];
    lstrcpyA(out, "ddraw_dll.dll");
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH - 1, L"%lsgl.cfg", om_game_dir);
    p[MAX_PATH - 1] = 0;
    FILE *f = _wfopen(p, L"r");
    if (!f) return;
    while (fgets(l, sizeof l, f)) if (sscanf(l, " DLL = %63[^ \t\r\n;]", v) == 1) lstrcpyA(out, v);
    fclose(f);
}
static void compatibility(void)                         /* with such a mode Windows brings DLLs of its own into the game: worth a line in every log */
{
    wchar_t exe[MAX_PATH], v[256];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    HKEY root[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    for (int i = 0; i < 2; i++) {
        HKEY k; DWORD n = sizeof v - 2, type;
        if (RegOpenKeyExW(root[i], L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers", 0, KEY_READ | KEY_WOW64_64KEY, &k)) continue;
        if (!RegQueryValueExW(k, exe, NULL, &type, (BYTE *)v, &n) && type == REG_SZ) { v[n / 2] = 0; om_log("a Windows compatibility mode is on for the game: %ls", v); }
        RegCloseKey(k);
    }
}

int om_others(int known)
{
    static const char *const look[] = { "version.dll", "ddraw.dll", "dinput.dll", "dsound.dll", "d3d8.dll", "d3d9.dll", "d3d11.dll", "dxgi.dll" };
    char sgl[64], text[900]; DWORD size = 0, other;
    for (unsigned i = 0; i < sizeof look / sizeof *look; i++) {
        DWORD d = link_date(look[i], &size);
        if (d && !(i == 1 && d == GOG_DATE)) om_log("in the game's folder: %s, %lu bytes, date %08lx%s", look[i], size, d, is_loaded(look[i]) ? ", loaded" : "");
    }
    compatibility();
    renderer(sgl);
    DWORD d = link_date(sgl, &size);
    int drawn = d && d != SGL_DATE, second = link_date("version.dll", &other) != 0;      /* nothing of the game's: who put it there is a mod */
    if (drawn) om_log("the renderer %s is not the game's own: %lu bytes, date %08lx", sgl, size, d);
    const char *who = second ? "version.dll" : drawn ? sgl : known ? "" : "Patrician3.exe";
    if (known && *who && om_get_int("loader", "beside_others", 0)) {
        om_log("the loader starts beside %s: beside_others is on%s", who, drawn ? "; the picture is the other renderer's" : "");
        return drawn ? OM_NO_DISPLAY : OM_ALONE;
    }
    if (strcmp(who, om_get("loader", "told", ""))) {    /* once for each; again when it was gone and is back */
        om_set("loader", "told", who);
        om_settings_tick(1);
        if (*who) {
            const char *how = om_get("loader", "message", "on");
            if (second || drawn) snprintf(text, sizeof text,
                "There is another mod in the game's folder: %s\n\n"
                "It changes the same parts of the game as the OpenMare mod loader. The loader stays off, and the game starts with the other mod alone.\n\n"
                "To play with OpenMare: %s\n"
                "To play with the other mod: delete winmm.dll, Patrician3.exe.manifest and the folder openmare.\n\n"
                "This message comes only once.", who,
                second ? "take version.dll out of the folder." : "put the game's own file back (Steam: Verify integrity of game files. GOG: Verify / Repair).");
            else snprintf(text, sizeof text,
                "This Patrician3.exe is not the one that GOG and Steam sell in English, or it has been changed by a patch.\n\n"
                "The OpenMare mod loader does not know it and stays off. The game starts without it.\n\n"
                "To get the original back: Steam: Verify integrity of game files. GOG: Verify / Repair.\n\n"
                "This message comes only once.");
            if (_stricmp(how, "off")) MessageBoxA(NULL, text, "OpenMare mod loader", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        }
    }
    if (*who) om_log("the loader stays off, because of %s", who);
    return *who ? OM_STAY_OFF : OM_ALONE;
}
