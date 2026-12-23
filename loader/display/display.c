/* display.c: settings, and getting the pieces into the game.
 *
 * The renderer library keeps drawing on the CPU.  It gets a DirectDraw of ours (ddraw.c) instead of the system's or GOG's; the finished pictures go to
 * present.cpp, which shows them with Direct3D 11 from a thread of its own; window.c owns the window and translates the mouse. */
#include "display.h"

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
    RECT r = { (cw - vw) / 2, (ch - vh) / 2, (cw - vw) / 2 + vw, (ch - vh) / 2 + vh };
    return r;
}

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
    om_log("display: the renderer is loaded, %d of its 3 ways to DirectDraw lead here", n);
    return m;
}

void om_display_init(void)
{
    static const char *const mode[] = { "borderless", "window", NULL }, *const filter[] = { "sharp", "integer", "smooth", NULL }, *const pointer[] = { "game", "system", NULL },
                      *const driver[] = { "d3d11", "gdi", NULL };
    dp.mode = choice("mode", "borderless", mode);
    dp.filter = choice("filter", "sharp", filter);
    dp.pointer = choice("pointer", "system", pointer);
    dp.gdi = choice("driver", "d3d11", driver);
    dp.vsync = om_get_int("display", "vsync", 1);
    dp.confine = om_get_int("display", "confine", 1);
    dp.monitor = om_get_int("display", "monitor", 0);
    dp.stats = om_get_int("display", "stats", 0);
    om_log("display: %s, %s, pointer %s, vsync %d, confine %d, monitor %d", mode[dp.mode], filter[dp.filter], pointer[dp.pointer], dp.vsync, dp.confine, dp.monitor);
    dp_window_init();
    dp_window_imports(GetModuleHandleW(NULL));
    if (dp.pointer) dp_pointer_init();
    dp_film_init();
    if (!om_import_set(GetModuleHandleW(NULL), "KERNEL32.dll", "LoadLibraryA", (void *)my_LoadLibraryA)) om_log("display: the game does not import LoadLibraryA?");
}
