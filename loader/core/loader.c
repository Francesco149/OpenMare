/* loader.c: start-up.
 *
 * DllMain runs before the game's code exists: Steam's exe is still encrypted then.  So it only redirects one import, GetCommandLineA.  The C runtime
 * of the game calls that once, on the main thread, before WinMain and after Steam's wrapper has decrypted the code: that call is the start of the
 * loader (`begin`).  In a program other than the game (the map editor and the setup live in the same folder) this DLL is winmm.dll and nothing else. */
#include "om.h"
#include "../display/display.h"

static LPSTR (WINAPI *real_GetCommandLineA)(void);
static int g_begun, g_host;

static void begin(const char *how)
{
    if (g_begun) return;
    g_begun = 1;
    om_thread = GetCurrentThreadId();
    om_settings_load();
    int e = g_host ? OM_KNOWN : om_edition();           /* a host has changed the code already; it answers for the build */
    if (g_host) om_edition_name = "the host's";
    HMODULE exe = GetModuleHandleW(NULL), gog = GetModuleHandleA("ddraw.dll");
    om_log("start: %s, edition %s", how, om_edition_name);
    int others = g_host ? OM_ALONE : om_others(e == OM_KNOWN);
    if (others == OM_STAY_OFF) return;
    if (gog) {
        int n = om_imports_undo(exe, gog);
        if (n) om_log("%d imports taken back from ddraw.dll", n);
    }
    om_hooks_begin();
    om_mute_init();
    om_strings_init();
    om_frame_init();
    om_pace_init();
    if (g_host) om_mirror_host();                       /* a host has a screen of its own (but for a test of the mirror, [dev] mirror = on) .. */
    else if (others != OM_NO_DISPLAY) om_display_init();
    if (!g_host || om_get_int("dev", "host-ui", 0)) om_ui_init();        /* .. and compares pictures with the original's */
    if (g_host && om_get_int("dev", "host-scroll", 0)) dp_scroll_set("smooth");     /* on a cell the pictures must be the original's: the recorded games compare them */
    if (g_host) om_zoom_host(om_get_int("dev", "host-zoom", 0));
    om_host_init();
    om_hooks_end();
}

static LPSTR WINAPI my_GetCommandLineA(void)
{
    uint32_t from = (uint32_t)(uintptr_t)__builtin_return_address(0) - 0x401000;
    if (from < 0x2682c5) {
        om_import_set(GetModuleHandleW(NULL), "KERNEL32.dll", "GetCommandLineA", (void *)real_GetCommandLineA);
        begin("from the game's folder");
    }
    return real_GetCommandLineA();
}

/* For a host that has the game's code at its addresses in a process of its own (tools/rhost, openmare-standalone.exe) */
static HMODULE g_self;
__declspec(dllexport) void OpenMareAttach(void) { if (!om_game_dir[0]) om_log_open(g_self); g_host = 1; begin("called by a host"); }

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID r)
{
    (void)r;
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    g_self = self;
    if (GetEnvironmentVariableA("OPENMARE_OFF", NULL, 0) || !om_is_the_game()) return TRUE;
    om_log_open(self);
    om_crash_init();
    om_manifest_tidy();
    real_GetCommandLineA = om_import_set(GetModuleHandleW(NULL), "KERNEL32.dll", "GetCommandLineA", (void *)my_GetCommandLineA);
    if (!real_GetCommandLineA) om_log("no import GetCommandLineA: the loader cannot start");
    return TRUE;
}
