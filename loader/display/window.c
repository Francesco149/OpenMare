/* window.c: the game's window on a modern desktop.
 *
 * The game believes in a full screen of its own size: its window lies at 0,0, is w x h big, and the mouse moves in there.  The imports below say so to the
 * game and to the renderer library; a window procedure in front of theirs does the rest.  The real window covers a monitor without a border, or is an
 * ordinary window, and the picture lies somewhere in it (dp_view). */
#include "display.h"
#include <windowsx.h>
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>

static WNDPROC g_next;                                  /* the game's procedure (or the library's in front of it) */
static HCURSOR g_cursor;
static uint8_t g_key[256];                              /* pressed, as far as the game knows */
static int g_buttons;                                   /* pressed mouse buttons, MK_* */
static POINT g_sent = { -1, -1 };                       /* the position the game was told last */
static POINT g_set_game, g_set_real = { INT_MIN, 0 };   /* SetCursorPos of the game: this pixel of it lies at this place of the screen */
static RECT g_window; static int g_max;                 /* window mode: outer rectangle, maximized */
static int g_placing;
int dp_film;

/* ---- between the game's pixels and the client area ---- */
static RECT view(void) { RECT c; GetClientRect(dp.hwnd, &c); return dp_view(c.right, c.bottom, dp.w, dp.h); }
static POINT to_game(POINT client)                      /* the pixel that is shown there; beside the picture counts as its edge, so that the map scrolls there too */
{
    RECT v = view(); int vw = max(1, v.right - v.left), vh = max(1, v.bottom - v.top);
    int x = client.x < v.left ? 0 : (int)((2 * (int64_t)(client.x - v.left) + 1) * dp.w / (2 * vw)), y = client.y < v.top ? 0 : (int)((2 * (int64_t)(client.y - v.top) + 1) * dp.h / (2 * vh));
    POINT s = client, g = { min(x, dp.w - 1), min(y, dp.h - 1) };
    ClientToScreen(dp.hwnd, &s);
    return s.x == g_set_real.x && s.y == g_set_real.y ? g_set_game : g;         /* below scale 1 several of its pixels share one of ours */
}
static POINT to_screen(POINT g)                         /* the middle of a pixel */
{
    RECT v = view();
    POINT p = { v.left + (int)((2 * (int64_t)g.x + 1) * (v.right - v.left) / (2 * dp.w)), v.top + (int)((2 * (int64_t)g.y + 1) * (v.bottom - v.top) / (2 * dp.h)) };
    ClientToScreen(dp.hwnd, &p);
    return p;
}

/* ---- place and style ---- */
static MONITORINFO g_mi; static int g_want, g_seen;
static BOOL CALLBACK count_monitor(HMONITOR m, HDC dc, LPRECT r, LPARAM lp) { (void)dc; (void)r; (void)lp; if (++g_seen == g_want) GetMonitorInfoA(m, &g_mi); return TRUE; }
static MONITORINFO monitor(int by_window)
{
    MONITORINFO m = { .cbSize = sizeof m };
    g_mi = m; g_mi.cbSize = 0;
    if (by_window) { GetMonitorInfoA(MonitorFromWindow(dp.hwnd, MONITOR_DEFAULTTONEAREST), &m); return m; }
    if (dp.monitor > 0) { g_mi.cbSize = sizeof g_mi; g_want = dp.monitor; g_seen = 0; EnumDisplayMonitors(NULL, NULL, count_monitor, 0); if (g_mi.rcMonitor.right > g_mi.rcMonitor.left) return g_mi; }
    GetMonitorInfoA(MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &m);
    return m;
}
static void confine(void)                               /* the pointer stays on the monitor of the picture while the game has the focus */
{
    static int on;
    if (dp.focus && dp.confine && dp.mode == BORDERLESS && !IsIconic(dp.hwnd)) { RECT r = monitor(1).rcMonitor; on = ClipCursor(&r); }
    else if (on) { ClipCursor(NULL); on = 0; }
}
static void remember(void)
{
    WINDOWPLACEMENT p = { .length = sizeof p }; char b[64];
    if (dp.mode != WINDOW || g_placing || IsIconic(dp.hwnd) || !GetWindowPlacement(dp.hwnd, &p)) return;
    RECT w = monitor(1).rcWork, m = monitor(1).rcMonitor;
    g_window = p.rcNormalPosition;                      /* counted from the work area, not from the monitor */
    OffsetRect(&g_window, w.left - m.left, w.top - m.top);
    g_max = p.showCmd == SW_SHOWMAXIMIZED;
    snprintf(b, sizeof b, "%ld %ld %ld %ld%s", g_window.left, g_window.top, g_window.right - g_window.left, g_window.bottom - g_window.top, g_max ? " max" : "");
    om_set("display", "window", b);
}
static void place(int by_window)
{
    MONITORINFO m = monitor(by_window);
    RECT r = m.rcMonitor;
    DWORD style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
    g_placing = 1;
    if (dp.mode == WINDOW) {
        style = WS_OVERLAPPEDWINDOW;
        r = g_window;
        if (IsRectEmpty(&r) || !MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {   /* the first time, or its monitor is gone */
            int h = (m.rcWork.bottom - m.rcWork.top) * 4 / 5, w = min(h * 4 / 3, (m.rcWork.right - m.rcWork.left) * 9 / 10);
            SetRect(&r, 0, 0, w, h);
            AdjustWindowRectEx(&r, style, FALSE, WS_EX_APPWINDOW);
            OffsetRect(&r, (m.rcWork.left + m.rcWork.right - r.left - r.right) / 2, (m.rcWork.top + m.rcWork.bottom - r.top - r.bottom) / 2);
            g_window = r;
        }
    }
    if (IsZoomed(dp.hwnd)) ShowWindow(dp.hwnd, SW_RESTORE);
    SetWindowLongA(dp.hwnd, GWL_STYLE, style | (IsWindowVisible(dp.hwnd) ? WS_VISIBLE : 0));
    SetWindowLongA(dp.hwnd, GWL_EXSTYLE, WS_EX_APPWINDOW);
    SetWindowPos(dp.hwnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    if (dp.mode == WINDOW && g_max) ShowWindow(dp.hwnd, SW_MAXIMIZE);
    g_placing = 0;
    confine();
    dp_present_wake();
}
void dp_confine(void) { confine(); }
void dp_area(int *w, int *h)
{
    RECT r;
    if (dp.mode == WINDOW && dp.hwnd) { if (IsIconic(dp.hwnd) || !GetClientRect(dp.hwnd, &r) || IsRectEmpty(&r)) return; }
    else r = monitor(dp.hwnd != NULL).rcMonitor;
    *w = r.right - r.left; *h = r.bottom - r.top;
}
void dp_toggle(void)
{
    remember();
    dp.mode = !dp.mode;
    om_set("display", "mode", dp.mode == WINDOW ? "window" : "borderless");
    place(1);
    om_log("display: %s", dp.mode == WINDOW ? "window" : "borderless");
}
void dp_set_mode(int w, int h)
{
    if (w != dp.w || h != dp.h) om_log("display: the game draws %d x %d", w, h);
    dp.w = w; dp.h = h;
    g_set_real.x = INT_MIN;
    dp_mirror_hook();
}
void dp_cursor(HCURSOR c)
{
    POINT p; RECT r;
    if (c == g_cursor) return;
    g_cursor = c;
    if (!dp.hwnd || !GetCursorPos(&p) || WindowFromPoint(p) != dp.hwnd) return;
    GetClientRect(dp.hwnd, &r);
    ScreenToClient(dp.hwnd, &p);
    if (PtInRect(&r, p)) SetCursor(c);
}

/* Leaving by the window's button.  WM_QUIT ends only one of the game's nested loops, and then it crashes; -5 is what a loop returns for "Exit" in the
 * main menu (app_run@0x463d20), and from there everything is closed in order.  Every loop that is still running gets the same answer. */
static DWORD g_leaving;
static int (__attribute__((thiscall)) *real_body)(void *);
static int __attribute__((thiscall)) my_body(void *list)
{
    if (!g_leaving) return real_body(list);
    if (GetTickCount() - g_leaving > 5000) { om_log("display: the game does not end by itself"); om_settings_tick(1); ExitProcess(0); }
    return -5;
}

/* ---- the window procedure in front ---- */
static LRESULT next(UINT m, WPARAM wp, LPARAM lp) { return CallWindowProcA(g_next, dp.hwnd, m, wp, lp); }
static WPARAM g_sent_keys;
static void move_to(POINT g, WPARAM keys)
{
    g_sent = g; g_sent_keys = keys;
    next(WM_MOUSEMOVE, keys, MAKELPARAM(g.x, g.y));
}
void dp_mouse_again(void) { if (dp.focus && g_sent.x >= 0) move_to(g_sent, g_buttons); }      /* something else is below it now */
static void let_go(void)                                /* the game hears of no key while it is in the background: what is pressed counts as released */
{
    static const struct { int mk; UINT up; } b[] = { { MK_LBUTTON, WM_LBUTTONUP }, { MK_RBUTTON, WM_RBUTTONUP }, { MK_MBUTTON, WM_MBUTTONUP } };
    for (int k = 0; k < 256; k++) if (g_key[k]) { g_key[k] = 0; next(WM_KEYUP, k, 0xc0000001 | MapVirtualKeyA(k, 0) << 16); }
    for (int i = 0; i < 3; i++) if (g_buttons & b[i].mk) next(b[i].up, 0, MAKELPARAM(g_sent.x, g_sent.y));
    g_buttons = 0;
    if (GetCapture() == dp.hwnd) ReleaseCapture();
    if (g_sent.x < 0) return;
    POINT p = { min(max(g_sent.x, 24), dp.w - 25), min(max(g_sent.y, 24), dp.h - 25) };        /* .. and the map does not go on scrolling */
    if (p.x != g_sent.x || p.y != g_sent.y) move_to(p, 0);
}
static LRESULT CALLBACK front(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    switch (m) {
    case WM_MOUSEMOVE:
        if (!(wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON))) { g_buttons = 0; if (GetCapture() == h) ReleaseCapture(); }
        if (!dp.focus) return 0;
        p = to_game(p);
        if (p.x == g_sent.x && p.y == g_sent.y && wp == g_sent_keys) return 0;         /* no movement: Windows sends one after ReleaseCapture, and the lists of tutorials and campaigns forget the click over it */
        move_to(p, wp);
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: {
        int b = m == WM_LBUTTONDOWN || m == WM_LBUTTONUP ? MK_LBUTTON : m == WM_RBUTTONDOWN || m == WM_RBUTTONUP ? MK_RBUTTON : MK_MBUTTON;
        int down = m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || m == WM_MBUTTONDOWN;
        if (!down && !(g_buttons & b)) return 0;        /* its beginning was not for the game */
        p = to_game(p);
        if (p.x != g_sent.x || p.y != g_sent.y) move_to(p, wp);         /* the game takes the place of a click from the last movement */
        g_sent_keys = wp;
        if (b == MK_MBUTTON) {                          /* a click, not a pull */
            static POINT at; static DWORD when;
            if (down) at = p, when = GetTickCount();
            else if (GetTickCount() - when < 300 && labs(p.x - at.x) + labs(p.y - at.y) < 3) dp_zoom_click(p);
        }
        if (down) { g_buttons |= b; SetCapture(h); confine(); } else if (!(g_buttons &= ~b) && GetCapture() == h) ReleaseCapture();
        return next(m, wp, MAKELPARAM(p.x, p.y));
    }
    case WM_MOUSEWHEEL:
        ScreenToClient(h, &p);
        p = to_game(p);
        if (dp.focus && dp_zoom_wheel(p, GET_WHEEL_DELTA_WPARAM(wp))) return 0;
        return next(m, wp, MAKELPARAM(p.x, p.y));
    case WM_MOUSEACTIVATE: return LOWORD(lp) == HTCLIENT ? MA_ACTIVATEANDEAT : MA_ACTIVATE;     /* the click that brings the window back does nothing in the game */
    case WM_SETCURSOR:
        if (LOWORD(lp) != HTCLIENT) return DefWindowProcA(h, m, wp, lp);
        SetCursor(dp_film ? NULL : g_cursor);
        return TRUE;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN) { if (!(lp & 1 << 30)) dp_toggle(); return 0; }
        /* fall through */
    case WM_KEYDOWN: if (m == WM_KEYDOWN && dp_zoom_key(wp)) return 0;
        g_key[wp & 255] = 1; return next(m, wp, lp);
    case WM_SYSKEYUP:
        if (wp == VK_RETURN) return 0;
        /* fall through */
    case WM_KEYUP: g_key[wp & 255] = 0; return next(m, wp, lp);
    case WM_KILLFOCUS: let_go(); return next(m, wp, lp);
    case WM_ACTIVATE:
        dp.focus = LOWORD(wp) != WA_INACTIVE;
        confine();
        if (dp.focus && !dp_film) { GetCursorPos(&p); if (WindowFromPoint(p) == h) { ScreenToClient(h, &p); move_to(to_game(p), 0); } }
        return next(m, wp, lp);
    /* the window's size and state are no business of the game or of the renderer library, which would change the display mode or its buffers */
    case WM_DISPLAYCHANGE: if (dp.mode == BORDERLESS) place(1); return 0;
    case WM_SIZE: case WM_MOVE: g_set_real.x = INT_MIN; remember(); confine(); dp_present_wake(); return DefWindowProcA(h, m, wp, lp);
    case WM_ACTIVATEAPP: case WM_WINDOWPOSCHANGING: case WM_WINDOWPOSCHANGED: case WM_NCPAINT: case WM_NCACTIVATE: case WM_NCCALCSIZE: case WM_NCHITTEST: case WM_SHOWWINDOW:
        return DefWindowProcA(h, m, wp, lp);
    case WM_GETMINMAXINFO: DefWindowProcA(h, m, wp, lp); ((MINMAXINFO *)lp)->ptMinTrackSize = (POINT){ 400, 330 }; return 0;
    case 0x02e0: {                                      /* WM_DPICHANGED: moved to a monitor with another scale */
        RECT *r = (RECT *)lp;
        if (dp.mode == WINDOW) SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_KEYMENU || (dp.focus && ((wp & 0xfff0) == SC_SCREENSAVE || (wp & 0xfff0) == SC_MONITORPOWER))) return 0;        /* the Alt key alone would stop the game */
        return DefWindowProcA(h, m, wp, lp);
    case WM_CLOSE:                                      /* the game ignores it: it never had a border */
        if (MessageBoxA(h, "Leave Patrician III?\n\nWhat has not been saved is lost.", "Patrician III", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) == IDOK) { g_leaving = GetTickCount() | 1; om_log("display: the window was closed"); }
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(h, NULL); dp_present_wake(); return 0;
    case WM_DESTROY: {
        dp.focus = 0;
        confine();
        dp_present_stop();
        om_settings_tick(1);
        LRESULT r = next(m, wp, lp);
        SetWindowLongA(h, GWL_WNDPROC, (LONG)g_next);
        dp.hwnd = NULL;
        return r;
    }
    }
    return next(m, wp, lp);
}

/* ---- the imports: only the game's own window is treated differently ---- */
#define OURS(h) ((h) && (h) == dp.hwnd)
static BOOL whole(RECT *r) { SetRect(r, 0, 0, dp.w, dp.h); return TRUE; }
static HWND WINAPI my_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD st, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID lp)
{
    int it = !dp.hwnd && !parent && !(st & WS_CHILD) && GetCurrentThreadId() == om_thread && HIWORD(cls) && !strncmp(cls, "Afx:", 4);
    if (it) { st = WS_POPUP; x = y = 0; w = h = 100; }
    HWND r = CreateWindowExA(ex, cls, name, st, x, y, w, h, parent, menu, inst, lp);
    if (!it || !r) return r;
    dp.hwnd = r;
    g_next = (WNDPROC)SetWindowLongA(r, GWL_WNDPROC, (LONG)front);
    place(0);
    dp_present_start(r);
    return r;
}
static BOOL WINAPI my_ShowWindow(HWND h, int how) { return !OURS(h) || (how != SW_HIDE && how != SW_MAXIMIZE) ? ShowWindow(h, how) : TRUE; }
static LONG WINAPI my_GetWindowLongA(HWND h, int i) { return OURS(h) && i == GWL_WNDPROC ? (LONG)g_next : GetWindowLongA(h, i); }
static LONG WINAPI my_SetWindowLongA(HWND h, int i, LONG v)
{
    if (!OURS(h) || (i != GWL_WNDPROC && i != GWL_STYLE && i != GWL_EXSTYLE)) return SetWindowLongA(h, i, v);
    if (i != GWL_WNDPROC) return GetWindowLongA(h, i);
    LONG old = (LONG)g_next;
    g_next = (WNDPROC)v;
    return old;
}
static BOOL WINAPI my_SetWindowPos(HWND h, HWND after, int x, int y, int w, int hh, UINT f) { return OURS(h) ? TRUE : SetWindowPos(h, after, x, y, w, hh, f); }
static BOOL WINAPI my_MoveWindow(HWND h, int x, int y, int w, int hh, BOOL paint) { return OURS(h) ? TRUE : MoveWindow(h, x, y, w, hh, paint); }
static BOOL WINAPI my_GetClientRect(HWND h, RECT *r) { return OURS(h) ? whole(r) : GetClientRect(h, r); }
static BOOL WINAPI my_GetWindowRect(HWND h, RECT *r) { return OURS(h) ? whole(r) : GetWindowRect(h, r); }
static BOOL WINAPI my_ClientToScreen(HWND h, POINT *p) { return OURS(h) ? TRUE : ClientToScreen(h, p); }
static BOOL WINAPI my_ScreenToClient(HWND h, POINT *p) { return OURS(h) ? TRUE : ScreenToClient(h, p); }
static BOOL WINAPI my_GetCursorPos(POINT *p)
{
    if (!GetCursorPos(p)) return FALSE;
    if (dp.hwnd) { ScreenToClient(dp.hwnd, p); *p = to_game(*p); }
    return TRUE;
}
static BOOL WINAPI my_SetCursorPos(int x, int y)
{
    if (!dp.hwnd || !dp.focus) return TRUE;             /* not while the player is somewhere else */
    g_set_game = (POINT){ min(max(x, 0), dp.w - 1), min(max(y, 0), dp.h - 1) };
    g_set_real = to_screen(g_set_game);
    return SetCursorPos(g_set_real.x, g_set_real.y);
}
int om_pointer(double *x, double *y)                    /* where the pointer is in the game's pixels, with fractions; 0 = not in our window */
{
    POINT p; RECT v;
    if (!dp.hwnd || !dp.focus || dp_film || !GetCursorPos(&p)) return 0;
    ScreenToClient(dp.hwnd, &p);
    v = view();
    if (v.right <= v.left || v.bottom <= v.top) return 0;
    *x = (p.x + 0.5 - v.left) * dp.w / (v.right - v.left); *y = (p.y + 0.5 - v.top) * dp.h / (v.bottom - v.top);
    return 1;
}
int om_point(double x, double y)                        /* .. and puts it there: the game sees exactly the pixel x,y lies in */
{
    double a, b;
    if (!om_pointer(&a, &b)) return 0;
    RECT v = view();
    x = min(max(x, 0), dp.w - 0.01); y = min(max(y, 0), dp.h - 0.01);
    POINT p = { min(v.left + (int)(x * (v.right - v.left) / dp.w), v.right - 1), min(v.top + (int)(y * (v.bottom - v.top) / dp.h), v.bottom - 1) };
    g_set_game = (POINT){ (int)x, (int)y };
    ClientToScreen(dp.hwnd, &p);
    g_set_real = p;
    return SetCursorPos(p.x, p.y);
}
static HWND WINAPI my_SetCapture(HWND h) { return OURS(h) ? NULL : SetCapture(h); }     /* it would keep the mouse for ever */
static HCURSOR WINAPI my_SetCursor(HCURSOR c) { return dp.hwnd ? NULL : SetCursor(c); }
static int WINAPI my_ShowCursor(BOOL on) { static int n; return n += on ? 1 : -1; }     /* the pointer is ours (dp_cursor); a message box needs one in any case */
static int WINAPI my_MessageBoxA(HWND h, LPCSTR text, LPCSTR title, UINT f) { return MessageBoxA(h || !dp.hwnd || !IsWindowVisible(dp.hwnd) ? h : dp.hwnd, text, title, f); }

void dp_window_imports(HMODULE m)
{
#define IT(f) { #f, (void *)my_##f }
    static const struct { const char *name; void *fn; } t[] = { IT(CreateWindowExA), IT(ShowWindow), IT(GetWindowLongA), IT(SetWindowLongA), IT(SetWindowPos), IT(MoveWindow), IT(GetClientRect), IT(GetWindowRect),
        IT(ClientToScreen), IT(ScreenToClient), IT(GetCursorPos), IT(SetCursorPos), IT(SetCapture), IT(SetCursor), IT(ShowCursor), IT(MessageBoxA) };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) om_import_set(m, "USER32.dll", t[i].name, t[i].fn);
}
void dp_window_init(void)
{
    /* real pixels on every monitor, before the first window exists; older systems know older ways to say it */
    HMODULE u = GetModuleHandleA("user32.dll"), s;
    BOOL (WINAPI *v2)(HANDLE) = (void *)GetProcAddress(u, "SetProcessDpiAwarenessContext"), (WINAPI *v0)(void) = (void *)GetProcAddress(u, "SetProcessDPIAware");
    HRESULT (WINAPI *v1)(int);
    if (!(v2 && v2((HANDLE)-4))) {
        s = LoadLibraryA("shcore.dll");
        v1 = s ? (void *)GetProcAddress(s, "SetProcessDpiAwareness") : NULL;
        if (!(v1 && v1(2) == S_OK) && v0) v0();
    }
    DisableProcessWindowsGhosting();                    /* loading takes longer than the 5 s after which Windows covers a window with a white one */
    om_hook(0x4b8a40, (void *)my_body, (void **)&real_body);
    int x, y, w, h; char max[8] = "";
    if (sscanf(om_get("display", "window", ""), "%d %d %d %d %7s", &x, &y, &w, &h, max) >= 4 && w >= 200 && h >= 150) { SetRect(&g_window, x, y, x + w, y + h); g_max = !strcmp(max, "max"); }
}
