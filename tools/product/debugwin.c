/* debugwin.c — --debug-window: the developers' own "Patrizier 2 Debug Window" beside a running game (docs/standalone.md).
 *
 * The window is the game's code (0x4103d0, 0x4105d0), which nothing in the game calls.  Three things keep it from being shown as it is: GOG's
 * wrapper answers BeginPaint with 0 for every window but the game's; an open menu or a dragged frame holds the thread, and with it the game;
 * and the game hides the cursor for its whole thread.  So the original stays hidden on the game's thread and draws into a picture; what the
 * player sees is a frame of ours on a thread of its own, with the original's menu, that shows the picture and hands commands and keys over.
 * They run between two frames of the game, in frame_limiter's Sleep, with the system's functions in place of the wrapper's.
 * Its six dialogs are the original's own windows: while one is open the game waits. */
#include "product.h"

#define AT(type, va) (*(type *)(uintptr_t)(va))
#define GAME_WND     AT(HWND, 0x6dcbb4)
#define CURSOR_SHOWN AT(int, 0x6dcba4)                  /* the game's note about ShowCursor */
#define TICKING      AT(int, 0x6dfc04)
#define SCREEN_W     AT(int, 0x6dab4c)                  /* the game's resolution */
#define SCREEN_H     AT(int, 0x6dab44)
#define FRAME_LIMITER 0x4bd180u
#define TITLE        "Patrizier 2 Debug Window"
enum { PAGE_TOWN_MAP = 16, SHOW = WM_APP, HIDE, NEW_GAME = 0, BY_KEY, BACK, W = 1000, H = 720 };

static uint8_t *g_obj;                                  /* the original's object; the game's thread only */
static HWND volatile g_hidden, g_frame;                 /* its window; ours */
static volatile LONG g_busy;                            /* a command runs (a dialog may be open) */
static struct { UINT msg; WPARAM w; } g_ring[16];       /* from the frame to the game's thread */
static volatile LONG g_put, g_got;
static CRITICAL_SECTION g_cs;                           /* the picture */
static HDC g_dc;
static int g_cx, g_cy;

/* ---- the game's imports: the system's while the debug window's code runs, else what the wrapper made of them ---- */
static void **g_iat, *g_plain[1024], *g_patched[1024];
static size_t g_niat;
static void **slot(void **t, const char *dll, const char *name)
{
    void *p = (void *)GetProcAddress(GetModuleHandleA(dll), name);
    for (size_t i = 0; i < g_niat; i++) if (p && t[i] == p) return &t[i];
    stop("--debug-window: the game does not import %s.", name);
}
static void enter(void) { memcpy(g_patched, g_iat, g_niat * sizeof *g_iat); memcpy(g_iat, g_plain, g_niat * sizeof *g_iat); }
static void leave(void) { memcpy(g_iat, g_patched, g_niat * sizeof *g_iat); }

static HDC WINAPI my_BeginPaint(HWND w, PAINTSTRUCT *ps)
{
    if (w != g_hidden) return BeginPaint(w, ps);
    memset(ps, 0, sizeof *ps);
    SetRect(&ps->rcPaint, 0, 0, g_cx, g_cy);
    return ps->hdc = g_dc;
}
static BOOL WINAPI my_EndPaint(HWND w, const PAINTSTRUCT *ps) { return w == g_hidden || EndPaint(w, ps); }
static BOOL WINAPI my_ShowWindow(HWND w, int how) { return g_hidden ? ShowWindow(w, how) : FALSE; }     /* the original stays hidden */

/* ---- the frame: a thread of its own, none of the game's code ---- */
static BOOL CALLBACK other_monitor(HMONITOR m, HDC dc, RECT *r, LPARAM p)
{
    (void)dc; (void)r;
    if (m == MonitorFromWindow(GAME_WND, MONITOR_DEFAULTTOPRIMARY)) return TRUE;
    *(HMONITOR *)p = m;
    return FALSE;
}
static void place(HWND w)                               /* top left on a second monitor, else on the game's picture: the wrapper locks the mouse into it */
{
    HMONITOR game = MonitorFromWindow(GAME_WND, MONITOR_DEFAULTTOPRIMARY), m = game;
    MONITORINFO i = { .cbSize = sizeof i };
    EnumDisplayMonitors(NULL, NULL, other_monitor, (LPARAM)&m);
    GetMonitorInfoA(m, &i);
    RECT r = i.rcWork;
    if (m == game) {
        double cx = i.rcMonitor.right - i.rcMonitor.left, cy = i.rcMonitor.bottom - i.rcMonitor.top, s = min(cx / SCREEN_W, cy / SCREEN_H);
        r = i.rcMonitor;
        InflateRect(&r, -(int)((cx - SCREEN_W * s) / 2), -(int)((cy - SCREEN_H * s) / 2));
    }
    SetWindowPos(w, HWND_TOPMOST, r.left, r.top, min(W, r.right - r.left), min(H, r.bottom - r.top), SWP_NOACTIVATE);
}
static BOOL CALLBACK open_dialog(HWND w, LPARAM p)
{
    char c[16] = "";
    if (!IsWindowVisible(w) || !GetClassNameA(w, c, sizeof c) || strcmp(c, "#32770")) return TRUE;
    *(HWND *)p = w;
    return FALSE;
}
static void stay_above(HWND w)                          /* above the game, below its dialogs, not above other programs */
{
    static int above = 1;
    const UINT how = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    HWND f = GetForegroundWindow(), d = NULL;
    DWORD pid = 0;
    if (!f) return;
    GetWindowThreadProcessId(f, &pid);
    int ours = pid == GetCurrentProcessId();
    if (ours != above || (f == GAME_WND && GetWindowLongA(f, GWL_EXSTYLE) & WS_EX_TOPMOST)) SetWindowPos(w, ours ? HWND_TOPMOST : f, 0, 0, 0, 0, how);
    if (g_busy) EnumThreadWindows(GetWindowThreadProcessId(GAME_WND, NULL), open_dialog, (LPARAM)&d);
    if (d) {
        if (!(GetWindowLongA(d, GWL_EXSTYLE) & WS_EX_TOPMOST)) SetWindowPos(d, HWND_TOPMOST, 0, 0, 0, 0, how);
        if (f == w) SetForegroundWindow(d);             /* the game waits for the dialog: that one first */
    }
    above = ours;
}
static void hand_over(UINT msg, WPARAM w)
{
    if (g_busy || g_put - g_got >= 16) return;
    g_ring[g_put & 15].msg = msg; g_ring[g_put & 15].w = w;
    InterlockedIncrement(&g_put);
}
static LRESULT CALLBACK frame_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    static int open;
    PAINTSTRUCT ps; DWORD_PTR r;
    switch (msg) {
    case SHOW:
        if (wp == NEW_GAME) place(w);
        if (wp != BACK) open = 1;
        if (open) ShowWindow(w, SW_SHOWNOACTIVATE);
        if (wp == BY_KEY) SetForegroundWindow(w);
        return 0;
    case WM_CLOSE: open = 0;                            /* by the player: until the key or the next game */
        /* fall through */
    case HIDE: ShowWindow(w, SW_HIDE); return 0;
    case WM_TIMER: if (IsWindowVisible(w)) stay_above(w); return 0;
    case WM_COMMAND: hand_over(msg, LOWORD(wp)); return 0;
    case WM_KEYDOWN: hand_over(msg, wp); return 0;
    case WM_INITMENUPOPUP:                              /* the original greys its entries */
        if (!HIWORD(lp) && !g_busy) SendMessageTimeoutA(g_hidden, msg, wp, lp, SMTO_ABORTIFHUNG, 500, &r);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
        BeginPaint(w, &ps);
        EnterCriticalSection(&g_cs);
        BitBlt(ps.hdc, 0, 0, g_cx, g_cy, g_dc, 0, 0, SRCCOPY);
        LeaveCriticalSection(&g_cs);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcA(w, msg, wp, lp);
}
static DWORD WINAPI frame_thread(void *ready)
{
    HMODULE me = GetModuleHandleA(NULL); MSG m;
    WNDCLASSA c = { .lpfnWndProc = frame_proc, .hInstance = me, .hIcon = LoadIconA(me, MAKEINTRESOURCEA(1)), .hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW), .lpszClassName = "OpenMareDebug" };
    /* Not owned by the game's window: Windows would join the two threads' input again.  Under wine it is: there "topmost" alone stays below a
     * full screen window that has the focus. */
    HWND owner = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") ? GAME_WND : NULL;
    RegisterClassA(&c);
    g_frame = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, c.lpszClassName, TITLE, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, 0, 0, W, H, owner,
                              LoadMenuA((HMODULE)(uintptr_t)g_mods[0].base, MAKEINTRESOURCEA(133)), me, NULL);
    SetTimer(g_frame, 1, 250, NULL);
    SetEvent(ready);
    while (GetMessageA(&m, NULL, 0, 0) > 0) DispatchMessageA(&m);
    return 0;
}

/* ---- the game's thread, between two frames ---- */
static void draw(void)
{
    RECT r = { 0, 0, g_cx, g_cy };
    EnterCriticalSection(&g_cs);
    int s = SaveDC(g_dc);
    FillRect(g_dc, &r, GetSysColorBrush(COLOR_WINDOW));
    enter();
    ((void (__attribute__((thiscall)) *)(void *))0x4106c0)(g_obj);
    leave();
    RestoreDC(g_dc, s);
    LeaveCriticalSection(&g_cs);
    InvalidateRect(g_frame, NULL, FALSE);
}
static void run(UINT msg, WPARAM w)
{
    static const WORD dialogs[] = { 0x8010, 0x8017, 0x801f, 0x8021, 0x8023, 0x8032 };
    int dialog = 0;
    for (size_t i = 0; i < sizeof dialogs / sizeof *dialogs; i++) dialog |= msg == WM_COMMAND && w == dialogs[i];
    g_busy = 1;
    if (dialog) {                                       /* belongs to the game's window, and the game waits for it */
        SetForegroundWindow(GAME_WND);
        ReleaseCapture();
        if (!CURSOR_SHOWN) { ShowCursor(TRUE); CURSOR_SHOWN = 1; }
    }
    enter();
    SendMessageA(g_hidden, msg, w, 1);
    leave();
    if (dialog) SetForegroundWindow(g_frame);
    g_busy = 0;
}
static void open_it(void)
{
    if (!g_frame) {
        HDC s = GetDC(NULL);
        HANDLE ready = CreateEventA(NULL, TRUE, FALSE, NULL);
        g_cx = GetSystemMetrics(SM_CXVIRTUALSCREEN); g_cy = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        g_dc = CreateCompatibleDC(s);
        SelectObject(g_dc, CreateCompatibleBitmap(s, g_cx, g_cy));
        /* the system font by name: the stock one has no umlauts where the system's language is, say, Japanese */
        SelectObject(g_dc, CreateFontA(16, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, 0, 0, 0, VARIABLE_PITCH | FF_SWISS, "System"));
        ReleaseDC(NULL, s);
        CloseHandle(CreateThread(NULL, 0, frame_thread, ready, 0, NULL));
        WaitForSingleObject(ready, INFINITE);
        CloseHandle(ready);
    }
    enter();
    g_obj = ((uint8_t *(*)(void))0x4103d0)();
    ((HWND (__attribute__((thiscall)) *)(void *))0x4105d0)(g_obj);
    leave();
    g_hidden = AT(HWND, g_obj + 28);
    g_got = g_put;
    draw();
    PostMessageA(g_frame, SHOW, NEW_GAME, 0);
    say("debug window: open\n");
}
static void between_frames(void)
{
    static DWORD last; static int armed, was;
    const int world = AT(uint32_t, 0x6dfc14) < AT(uint16_t, 0x6de4aa) && AT(int, 0x6de4b0) > 0;                 /* the player's merchant exists, towns */
    const uint8_t *top = AT(int, 0x6da600) > 0 ? AT(uint8_t *, 0x6da5fc) : NULL;                                /* g_screen_list: count, last */
    const int playing = world && top && AT(void *, top + 8) == AT(void *, 0x6cbb40);                            /* the game's screen, not options or a load */
    if (g_busy) return;
    if (g_obj && !world) {                              /* the object deletes itself with its window */
        HWND w = g_hidden;
        PostMessageA(g_frame, HIDE, 0, 0);
        enter(); DestroyWindow(w); leave();
        g_obj = NULL; g_hidden = NULL;
        say("debug window: closed with the game\n");
    }
    if (g_obj && playing != was) PostMessageA(g_frame, playing ? SHOW : HIDE, BACK, 0);
    was = playing;
    if (!playing) return;
    if (!g_obj) open_it();

    int drew = 0;
    for (; g_got != g_put; g_got++, drew = 1) run(g_ring[g_got & 15].msg, g_ring[g_got & 15].w);
    if (!drew && TICKING && AT(uint16_t, g_obj + 198) != PAGE_TOWN_MAP && GetTickCount() - last >= 1000) drew = 1;      /* as the original's timer */
    if (drew && IsWindowVisible(g_frame)) { draw(); last = GetTickCount(); }

    /* Ctrl+Shift+D: acts when the keys are up again, else the game would never hear that they are */
    const int down = (GetAsyncKeyState(VK_CONTROL) < 0) + (GetAsyncKeyState(VK_SHIFT) < 0) + ((GetAsyncKeyState('D') & 0x8001) != 0);     /* 1: pressed since the last frame */
    if (down == 3 && GetForegroundWindow() == GAME_WND) armed = 1;
    if (armed && !down) { armed = 0; draw(); PostMessageA(g_frame, SHOW, BY_KEY, 0); }
}
static void WINAPI my_Sleep(DWORD ms)
{
    uint32_t from = (uint32_t)(uintptr_t)__builtin_return_address(0) - (uint32_t)(uintptr_t)g_rows[row_first(FRAME_LIMITER)].fn;
    if (from < 256) between_frames();                   /* called by frame_limiter: the main thread, once per frame */
    Sleep(ms);
}

/* GOG's wrapper takes the screen for itself (Direct3D's exclusive full screen: nothing shows above it, and the picture stops when another
 * window has the focus) unless dxcfg.ini says presentation=windowed.  It gets that answer; the window still covers the desktop. */
static DWORD WINAPI my_GetPrivateProfileStringW(LPCWSTR sect, LPCWSTR key, LPCWSTR def, LPWSTR out, DWORD n, LPCWSTR file)
{
    if (key && !lstrcmpiW(key, L"presentation")) { lstrcpynW(out, L"windowed", (int)n); return (DWORD)lstrlenW(out); }
    return GetPrivateProfileStringW(sect, key, def, out, n, file);
}
void *debugwin_import(const char *name) { return g_niat && !strcmp(name, "GetPrivateProfileStringW") ? (void *)my_GetPrivateProfileStringW : NULL; }

/* after the game is mapped, before the wrapper changes its imports */
void debugwin_init(void)
{
    uint8_t *b = (uint8_t *)(uintptr_t)g_mods[0].base; DWORD old;
    const IMAGE_DATA_DIRECTORY *d = &((IMAGE_NT_HEADERS32 *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew))->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT];
    InitializeCriticalSection(&g_cs);
    g_iat = (void **)(b + d->VirtualAddress);
    g_niat = d->Size / sizeof *g_iat;
    if (!g_niat || g_niat > 1024 || !VirtualProtect(g_iat, d->Size, PAGE_READWRITE, &old)) stop("--debug-window: the import table is not as expected.");
    *slot(g_iat, "kernel32.dll", "Sleep") = (void *)my_Sleep;
    memcpy(g_plain, g_iat, d->Size);
    *slot(g_plain, "user32.dll", "BeginPaint") = (void *)my_BeginPaint;
    *slot(g_plain, "user32.dll", "EndPaint") = (void *)my_EndPaint;
    *slot(g_plain, "user32.dll", "ShowWindow") = (void *)my_ShowWindow;
}
