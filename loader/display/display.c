/* display.c: settings, and getting the pieces into the game.
 *
 * The renderer library keeps drawing on the CPU.  It gets a DirectDraw of ours (ddraw.c) instead of the system's or GOG's; the finished pictures go to
 * present.cpp, which shows them with Direct3D 11 from a thread of its own; window.c owns the window and translates the mouse. */
#include "display.h"
#include "mirror.h"
#include "../ui/ui.h"
#include <stdlib.h>

display dp = { .w = 800, .h = 600 };

RECT dp_view(int cw, int ch, int w, int h)
{
    int vw = cw, vh = ch;
    if (w > 0 && h > 0) {
        int k = min(cw / w, ch / h);
        if (dp.filter == INTEGER && k) vw = w * k, vh = h * k;
        else if ((int64_t)cw * h > (int64_t)ch * w) vw = (int)(((int64_t)ch * w + h / 2) / h);
        else vh = (int)(((int64_t)cw * h + w / 2) / w);
    }
    if (abs(cw - vw) < 2 && abs(ch - vh) < 2) vw = cw, vh = ch;         /* a size rounded to whole pixels (size.c) still fills the screen */
    RECT r = { (cw - vw) / 2, (ch - vh) / 2, (cw - vw) / 2 + vw, (ch - vh) / 2 + vh };
    return r;
}

char dp_card[128], dp_slow_card[128];

static int choice(const char *key, const char *def, const char *const *names)
{
    const char *v = om_get("display", key, def);
    int d = 0;
    for (int i = 0; names[i]; i++) {
        if (!lstrcmpiA(v, names[i])) return i;
        if (!lstrcmpiA(def, names[i])) d = i;
    }
    om_log("display.%s: \"%s\" is not known, %s is used", key, v, def);
    return d;
}

/* The game loads the renderer by name (sgl_load@0x4bad00).  Its DirectDraw, and that of the picture library below it, become ours before it is called.
 * Loading it can bring in GOG's ddraw.dll, which changes the game's imports as it starts: those go back too. */
static HMODULE WINAPI my_LoadLibraryA(LPCSTR name)
{
    HMODULE m = LoadLibraryA(name);
    if (!m || !GetProcAddress(m, "sgl_InitScreen")) return m;
    HMODULE exe = GetModuleHandleW(NULL), gog = GetModuleHandleA("ddraw.dll"), aim = GetModuleHandleA("AIM.dll");
    if (gog && gog != m) om_imports_undo(exe, gog), om_imports_undo(m, gog);
    HMODULE lib[2] = { m, aim };
    int n = 0;
    for (int i = 0; i < 2; i++) if (lib[i]) {
        n += om_import_set(lib[i], "DDRAW.dll", "DirectDrawCreate", (void *)dp_DirectDrawCreate) != NULL;
        n += om_import_set(lib[i], "DDRAW.dll", "DirectDrawEnumerateA", (void *)dp_DirectDrawEnumerateA) != NULL;
    }
    dp_window_imports(exe);
    dp_window_imports(m);
    dp_mirror_sgl(m);
    om_log("display: the renderer is loaded, %d of its 3 ways to DirectDraw lead here", n);
    return m;
}

static const char *const mode[] = { "borderless", "window", NULL }, *const filter[] = { "sharp", "integer", "smooth", NULL }, *const pointer[] = { "game", "system", NULL }, *const renderer[] = { "original", "mirror", "check", "auto", NULL }, *const pictures[] = { "original", "fine", NULL };

static int heard(const char *key, const char *v)        /* a new value from the options screen: 1 = it acts already */
{
    (void)v;
    if (!strcmp(key, "fps")) return om_pace_set(v);
    if (!strcmp(key, "size") || !strcmp(key, "interface")) return 1;    /* size.c reads them when the game is entered next */
    if (!strcmp(key, "scroll")) return dp_scroll_set(v);
    if (!strcmp(key, "pictures")) { fine_wanted = choice("pictures", "fine", pictures); return 1; }
    if (!strcmp(key, "renderer") || !strcmp(key, "zoom")) dp_mirror_forgive();
    if (!strcmp(key, "zoom")) return dp_zoom_set(om_get_int("display", "zoom", 1));
    if (!strcmp(key, "renderer") && !dp.gdi) { dp.renderer = choice("renderer", "auto", renderer); dp_mirror_hook(); dp_present_wake(); return 1; }
    if (!dp.hwnd) return 0;
    if (!strcmp(key, "mode")) { if (choice("mode", "borderless", mode) != dp.mode) dp_toggle(); return 1; }
    if (!strcmp(key, "filter")) { dp.filter = choice("filter", "sharp", filter); dp_present_wake(); return 1; }
    if (!strcmp(key, "vsync")) { dp.vsync = om_get_int("display", "vsync", 1); dp_present_again(); return 1; }
    if (!strcmp(key, "confine")) { dp.confine = om_get_int("display", "confine", 1); dp_confine(); return 1; }
    return 0;
}

/* Wine says 60 whatever the screen does, and on a Steam Deck the player changes it while he plays (40 to 60, 45 to 90 on the newer one; a limit of 30).  So there it is measured: when more
 * pictures are made than shown, those shown are the screen's.  The game then makes the smallest multiple from 50 on, 80 turns at 40 Hz: each picture is as far from the last as the next.
 * Whether the screen could show more is only seen by making more: for a moment at the start and every two minutes. */
static void measure(int hz)
{
    static DWORD t0; static LONG made0, shown0, sum; static DWORD ms; static int calm, was, probe, wait = 3;
    LONG made, shown; const DWORD t = GetTickCount(), dt = t - t0;
    dp_present_counts(&made, &shown);
    const LONG m = made - made0, s = shown - shown0;
    t0 = t; made0 = made; shown0 = shown;
    if (dt > 3000 || m < 25) { calm = 0; return; }      /* a film, a game being loaded */
    const int rate = (int)(s * 1000.0 / dt + 0.5);
    if (rate >= 24 && m > s + s / 25 + 1) {
        if (!calm || abs(rate - was) > 1) calm = 0, sum = 0, ms = 0;
        was = rate; sum += s; ms += dt;
        if (++calm < 3) return;
        int real = (int)(sum * 1000.0 / ms + 0.5);
        if (real >= hz - hz / 20 && real <= hz + hz / 20) real = hz;            /* a hitch in between, not a screen of 58 */
        int turns = real;
        while (turns < 50) turns += real;
        om_pace_set_auto(turns);
        calm = probe = 0; wait = 120;
        return;
    }
    calm = 0;
    if (probe && !--probe) om_pace_set_auto(hz), wait = 120;            /* nothing was dropped: the computer or the screen has no limit to be found */
    else if (!probe && --wait <= 0 && om_pace_probe(2 * hz)) probe = 5;
}

static void watch(void)                                 /* the rate of the monitor that shows the game, for `fps = auto` */
{
    static DWORD last; static int hz = -1;
    if (!dp.hwnd || (last && GetTickCount() - last < 1000)) return;
    last = GetTickCount() | 1;
    MONITORINFOEXA m = { .cbSize = sizeof m };
    DEVMODEA d = { .dmSize = sizeof d };
    if (!GetMonitorInfoA(MonitorFromWindow(dp.hwnd, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&m) || !EnumDisplaySettingsA(m.szDevice, ENUM_CURRENT_SETTINGS, &d)) return;
    int now = d.dmDisplayFrequency;
    static int wine = -1;
    if (wine < 0) wine = dp.vsync && GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version");
    if (wine && hz > 1) measure(hz);
    if (now % 10 == 9) now++;                           /* 59 is 59.94, 143 and 119 likewise: turns a little too many are dropped, too few would be seen */
    if (now == 143 || now == 164) now++;
    if (now == hz) return;
    hz = now;
    om_log("display: the monitor shows %lu pictures per second", d.dmDisplayFrequency);
    om_pace_set_auto(now > 1 ? now : 60);               /* 0 and 1 mean "the hardware's default" */
}

void om_display_init(void)
{
    static const char *const driver[] = { "d3d11", "gdi", NULL };
    dp.mode = choice("mode", "borderless", mode);
    dp.filter = choice("filter", "sharp", filter);
    dp.pointer = choice("pointer", "system", pointer);
    dp.gdi = choice("driver", "d3d11", driver);
    dp.renderer = dp.gdi ? ORIGINAL : choice("renderer", "auto", renderer);
    fine_wanted = !dp.gdi && choice("pictures", "fine", pictures);
    dp.vsync = om_get_int("display", "vsync", 1);
    dp.confine = om_get_int("display", "confine", 1);
    dp.monitor = om_get_int("display", "monitor", 0);
    dp.stats = om_get_int("display", "stats", 0);
    om_log("display: %s, %s, pointer %s, vsync %d, confine %d, monitor %d", mode[dp.mode], filter[dp.filter], pointer[dp.pointer], dp.vsync, dp.confine, dp.monitor);
    dp_window_init();
    dp_window_imports(GetModuleHandleW(NULL));
    if (dp.pointer) dp_pointer_init();
    dp_film_init();
    lstrcpynA(dp_slow_card, om_get("display", "slow-card", ""), sizeof dp_slow_card);
    dp_mirror_init();
    dp_size_init();
    dp_scroll_set(om_get("display", "scroll", "smooth"));
    if (om_get_int("display", "zoom", 1)) dp_zoom_set(1);
    om_on_frame(watch);
    om_ui_listen("display", heard);
    if (!om_import_set(GetModuleHandleW(NULL), "KERNEL32.dll", "LoadLibraryA", (void *)my_LoadLibraryA)) om_log("display: the game does not import LoadLibraryA?");
}
