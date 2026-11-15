/* rh_display.c — the hidden display: retail renders "fullscreen" and never touches the desktop.
 *
 * Retail Patrician 3 runs fullscreen: the SGL (ddraw_Dll.dll) asks DirectDraw for an EXCLUSIVE
 * cooperative level + SetDisplayMode, calls ChangeDisplaySettingsA itself, sizes its window to
 * SM_CX/CYSCREEN, and the GOG wrapper (<game>\ddraw.dll, DirectDraw on D3D9) turns the window
 * into a desktop-sized WS_POPUP, clips the cursor and creates a FULLSCREEN D3D9 device. Here:
 *   - the "desktop" retail and the wrapper see is a fixed --screen WxH (default 1280x1024: the
 *     game's own resolution, so the wrapper's 4:3 fit is the identity and mouse coordinates map
 *     1:1): GetSystemMetrics, EnumDisplaySettingsA, GetDeviceCaps, SPI_GETWORKAREA;
 *   - ChangeDisplaySettingsA and every SystemParametersInfoA SET (screensaver / power timeouts)
 *     are no-ops: the owner's display and settings are never changed;
 *   - every window retail or the wrapper creates lives off-screen (-32000,-32000), never
 *     activated, no taskbar button (--show / --record: a visible window at the top centre of the
 *     real screen, or --show-at X,Y, that the human can click into focus; retail's own show /
 *     z-order calls get the hidden run's flags either way, so a recording replays identically);
 *     retail sees its windows at the position it asked for (ClientToScreen, ScreenToClient,
 *     GetWindowRect, MapWindowPoints, GetWindowPlacement are shifted back); the wrapper's
 *     takeover (SetWindowLongA WS_POPUP, SetWindowPos to the desktop, ShowWindow, focus) is ignored;
 *   - ClipCursor never clips; SetCursorPos only moves rh_input's virtual cursor; global low-level
 *     hooks are refused;
 *   - the wrapper's IDirect3D9::CreateDevice / IDirect3DDevice9::Reset get Windowed=TRUE (no D3D9
 *     exclusive mode, no display mode change): the device renders into the hidden window;
 *   - activation is synthetic and fixed: one WM_ACTIVATEAPP(1) / WM_ACTIVATE(WA_ACTIVE) /
 *     WM_SETFOCUS when the game window is first shown; OS activation, focus, paint, timer and
 *     system-broadcast messages never reach retail's window procedures (a filter in front of
 *     whatever procedure retail installs: MFC subclasses through SetWindowLongA(GWL_WNDPROC)). */
#include "rhost.h"
#include <d3d9.h>

#define OFFX (-32000)
#define OFFY (-32000)
static int g_showx = 50, g_showy;   /* --show: set at the first top-level window (show_pos) */
static int g_hostpos;               /* inside a host-side SetWindowPos (present_to_human): not retail's messages */

/* ---- retail's windows: virtual position + the procedure retail installed ---- */
typedef struct { HWND h; int vx, vy; WNDPROC proc; int top; } win_t;
#define MAXW 64
static win_t g_w[MAXW]; static int g_nw;
static HWND g_game;
static int g_activated;
volatile int rh_dispatching;   /* rh_input.c: retail is dispatching one of our scripted messages */
extern volatile int rh_os_peek;  /* rh_input.c: inside the real PeekMessageA */
static long g_os_sent;          /* --log-win: OS-sent messages kept from retail */

HWND rh_game_hwnd(void) { return g_game; }

/* every USER / GDI handle value retail received: written into state dumps so the differ can tell a
 * session-numbered handle (masked by address, like a system pointer) from a real state difference */
static uint32_t g_hnote[8192]; static int g_nhnote;
void rh_handle_note(uint32_t v)
{
    if (!v) return;
    for (int i = g_nhnote - 1; i >= 0 && i >= g_nhnote - 64; i--) if (g_hnote[i] == v) return;
    if (g_nhnote < 8192) g_hnote[g_nhnote++] = v;
}
int rh_handles_noted(const uint32_t **out) { *out = g_hnote; return g_nhnote; }
#define NOTE(T, call) do { T r_ = call; rh_handle_note((uint32_t)(uintptr_t)r_); return r_; } while (0)
static HCURSOR WINAPI h_LoadCursorA(HINSTANCE i, LPCSTR n) { NOTE(HCURSOR, LoadCursorA(i, n)); }
static HICON WINAPI h_LoadIconA(HINSTANCE i, LPCSTR n) { NOTE(HICON, LoadIconA(i, n)); }
static HANDLE WINAPI h_LoadImageA(HINSTANCE i, LPCSTR n, UINT t, int cx, int cy, UINT f) { NOTE(HANDLE, LoadImageA(i, n, t, cx, cy, f)); }
static HMENU WINAPI h_LoadMenuA(HINSTANCE i, LPCSTR n) { NOTE(HMENU, LoadMenuA(i, n)); }
static HMENU WINAPI h_GetSubMenu(HMENU m, int p) { NOTE(HMENU, GetSubMenu(m, p)); }
static HMENU WINAPI h_GetMenu(HWND h) { NOTE(HMENU, GetMenu(h)); }
static HMENU WINAPI h_GetSystemMenu(HWND h, BOOL r) { NOTE(HMENU, GetSystemMenu(h, r)); }
static HMENU WINAPI h_CreateMenu(void) { NOTE(HMENU, CreateMenu()); }
static HMENU WINAPI h_CreatePopupMenu(void) { NOTE(HMENU, CreatePopupMenu()); }
static HACCEL WINAPI h_LoadAcceleratorsA(HINSTANCE i, LPCSTR n) { NOTE(HACCEL, LoadAcceleratorsA(i, n)); }
static HBITMAP WINAPI h_LoadBitmapA(HINSTANCE i, LPCSTR n) { NOTE(HBITMAP, LoadBitmapA(i, n)); }
static HDC WINAPI h_GetDC(HWND h) { NOTE(HDC, GetDC(h)); }
static HDC WINAPI h_GetWindowDC(HWND h) { NOTE(HDC, GetWindowDC(h)); }
static HDC WINAPI h_BeginPaint(HWND h, LPPAINTSTRUCT ps) { NOTE(HDC, BeginPaint(h, ps)); }
static HGDIOBJ WINAPI h_GetStockObject(int i) { NOTE(HGDIOBJ, GetStockObject(i)); }
static HBRUSH WINAPI h_GetSysColorBrush(int i) { NOTE(HBRUSH, GetSysColorBrush(i)); }
static HBITMAP WINAPI h_CreateBitmap(int w, int h, UINT p, UINT b, const void *d) { NOTE(HBITMAP, CreateBitmap(w, h, p, b, d)); }
static HDC WINAPI h_CreateCompatibleDC(HDC d) { NOTE(HDC, CreateCompatibleDC(d)); }
static HFONT WINAPI h_CreateFontIndirectA(const LOGFONTA *l) { NOTE(HFONT, CreateFontIndirectA(l)); }
static HFONT WINAPI h_CreateFontA(int a, int b, int c, int d, int e, DWORD f, DWORD g, DWORD h, DWORD i, DWORD j, DWORD k, DWORD l, DWORD m, LPCSTR n)
{ NOTE(HFONT, CreateFontA(a, b, c, d, e, f, g, h, i, j, k, l, m, n)); }
static HGDIOBJ WINAPI h_SelectObject(HDC d, HGDIOBJ o) { NOTE(HGDIOBJ, SelectObject(d, o)); }
static win_t *wfind(HWND h) { for (int i = 0; i < g_nw; i++) if (g_w[i].h == h) return &g_w[i]; return NULL; }
static win_t *wtop(HWND h)
{
    for (int k = 0; h && k < 32; k++) {
        win_t *w = wfind(h);
        if (w && w->top) return w;
        h = GetParent(h);
    }
    return NULL;
}
static int quiet(void) { return O.quiet; }
/* real screen position of a top-level retail window − the position retail believes in */
static void offset_of(HWND h, int *dx, int *dy)
{
    win_t *w = wtop(h);
    *dx = *dy = 0;
    if (!w) return;
    RECT r; GetWindowRect(w->h, &r);
    *dx = r.left - w->vx; *dy = r.top - w->vy;
}

/* retail's window procedures run on the retail stack (rh_scrub.c): one reverse thunk per procedure */
static struct { WNDPROC proc, rev; } g_rev[32]; static int g_nrev;
static WNDPROC retail_proc(WNDPROC p)
{
    if (!p || !rh_mod_is_retail((HMODULE)(uintptr_t)p)) return p;   /* DefWindowProc & co: external */
    for (int i = 0; i < g_nrev; i++) if (g_rev[i].proc == p) return g_rev[i].rev;
    if (g_nrev == 32) rh_fatal("rh_display: more than 32 retail window procedures");
    g_rev[g_nrev].proc = p; g_rev[g_nrev].rev = (WNDPROC)rh_scrub_reverse((void *)p);
    return g_rev[g_nrev++].rev;
}
static LRESULT CALLBACK filter_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (g_hostpos) return DefWindowProcA(h, m, wp, lp);
    /* a message SENT while retail's PeekMessage pumps is the OS's (activation by a click, z-order, shell
     * queries): retail never sees it — a --show window gets these, a hidden one doesn't, and MFC stores
     * every message it sees (m_lastSentMsg) */
    if (rh_os_peek && m != WM_CLOSE) {
        if (O.log_win && g_os_sent++ < 200) rh_log("os-sent %04x to %p kept from retail (frame %u)\n", m, (void *)h, g_frame);
        return DefWindowProcA(h, m, wp, lp);
    }
    win_t *w = wfind(h);
    WNDPROC proc = retail_proc(w && w->proc ? w->proc : DefWindowProcA);
    switch (m) {
    case WM_ACTIVATEAPP: case WM_ACTIVATE: case WM_NCACTIVATE: case WM_SETFOCUS: case WM_KILLFOCUS:
    case WM_MOUSEACTIVATE: case WM_CAPTURECHANGED:
        if (!quiet()) {   /* a human's window: clicking focuses it (keyboard reaches its queue) — retail never sees it */
            if (m == WM_MOUSEACTIVATE) return MA_ACTIVATEANDEAT;   /* the focusing click is not a game click */
            return DefWindowProcA(h, m, wp, lp);
        }
        if (m == WM_NCACTIVATE) return TRUE;
        if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return 0;
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: case WM_NCHITTEST: case WM_NCMOUSEMOVE: case WM_NCMOUSELEAVE: case WM_MOUSELEAVE:
    case WM_DISPLAYCHANGE: case WM_SETTINGCHANGE: case WM_DEVICECHANGE: case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE: case WM_FONTCHANGE: case WM_TIMECHANGE: case WM_POWERBROADCAST:
    case WM_DWMCOMPOSITIONCHANGED: case WM_DWMNCRENDERINGCHANGED: case WM_DWMCOLORIZATIONCOLORCHANGED:
    case WM_INPUTLANGCHANGE: case WM_INPUTLANGCHANGEREQUEST: case WM_QUERYENDSESSION: case WM_ENDSESSION:
    case WM_TIMER:
    /* the OS sends these to a desktop window only (not to --headless's message-only one); retail answers them with
     * DefWindowProc but MFC's message-map cache (0x6ef35c / 0x6ef74c..) keeps their lookups: headless != real */
    case WM_GETOBJECT: case WM_IME_SETCONTEXT: case WM_IME_NOTIFY: case WM_IME_CONTROL: case WM_IME_COMPOSITIONFULL:
    case WM_IME_SELECT: case WM_IME_CHAR: case WM_IME_REQUEST: case WM_IME_KEYDOWN: case WM_IME_KEYUP:
    case WM_IME_STARTCOMPOSITION: case WM_IME_ENDCOMPOSITION: case WM_IME_COMPOSITION:
        return DefWindowProcA(h, m, wp, lp);
    case WM_CLOSE:
        if (O.record) rh_finish("window-closed");
        return 0;
    case WM_MOVE: {
        int dx, dy; offset_of(h, &dx, &dy);
        if (w && w->top) lp = MAKELPARAM((short)LOWORD(lp) - dx, (short)HIWORD(lp) - dy);
        break;
    }
    case WM_WINDOWPOSCHANGING: case WM_WINDOWPOSCHANGED:
        if (w && w->top && lp) {
            WINDOWPOS wp2 = *(WINDOWPOS *)lp;
            int dx, dy; offset_of(h, &dx, &dy);
            if (m == WM_WINDOWPOSCHANGING) { dx = (quiet() ? OFFX : g_showx) - w->vx; dy = (quiet() ? OFFY : g_showy) - w->vy; }
            wp2.x -= dx; wp2.y -= dy;
            return CallWindowProcA(proc, h, m, wp, (LPARAM)&wp2);
        }
        break;
    default:
        if (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST && !rh_dispatching) return 0;      /* OS input never reaches retail */
        if (m >= WM_KEYFIRST && m <= WM_KEYLAST && !rh_dispatching) return 0;
        break;
    }
    return CallWindowProcA(proc, h, m, wp, lp);
}

static void track(HWND h, int vx, int vy, int top)
{
    if (!h || wfind(h)) return;
    if (g_nw == MAXW) rh_fatal("rh_display: more than %d retail windows", MAXW);
    win_t *w = &g_w[g_nw++];
    w->h = h; w->vx = vx; w->vy = vy; w->top = top;
    w->proc = (WNDPROC)GetWindowLongA(h, GWL_WNDPROC);
    SetWindowLongA(h, GWL_WNDPROC, (LONG)(uintptr_t)filter_proc);
    if (O.log_win) rh_log("window %p '%s' top=%d at (%d,%d) proc %p (frame %u)\n", (void *)h, "", top, vx, vy, (void *)w->proc, g_frame);
}

/* --show: the first top-level window goes to the top centre of the REAL screen (the host's own
 * GetSystemMetrics: retail's is the fake desktop) — a 1280x1024 window fits a 1080p desktop above the taskbar */
static void show_pos(int w)
{
    static int done;
    if (done) return;
    done = 1;
    if (O.show_at) { g_showx = O.show_x; g_showy = O.show_y; return; }
    int sw = GetSystemMetrics(SM_CXSCREEN);
    g_showx = w > 0 && w < sw ? (sw - w) / 2 : 0; g_showy = 0;
}
/* --show: once the game window is visible, put it above the other windows (no activation: Windows does not let a
 * background process take the foreground) and flash its taskbar button; the human clicks it to focus */
static void present_to_human(HWND h)
{
    static int done;
    if (quiet() || done || h != g_game || !IsWindowVisible(h)) return;
    done = 1;
    g_hostpos++;
    SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    g_hostpos--;
    if (O.record && !O.show_at) { FLASHWINFO fi = { sizeof fi, h, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0 }; FlashWindowEx(&fi); }
    RECT r; GetWindowRect(h, &r);
    rh_log("--show: game window visible at (%ld,%ld) %ldx%ld — click it to focus; Alt+F4 / Pause / close ends a recording\n",
           r.left, r.top, r.right - r.left, r.bottom - r.top);
}

/* ---- retail's window APIs ---- */
static ATOM WINAPI my_RegisterClassA(const WNDCLASSA *wc)
{
    ATOM a = RegisterClassA(wc);
    if (O.log_win || !a) rh_log("RegisterClassA('%s', hinst %p) = %u (err %lu, frame %u)\n", HIWORD((uintptr_t)wc->lpszClassName) ? wc->lpszClassName : "#",
                                (void *)wc->hInstance, a, a ? 0 : GetLastError(), g_frame);
    return a;
}
static HWND WINAPI my_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID lp)
{
    int top = !(st & WS_CHILD);
    int vx = x == CW_USEDEFAULT ? 0 : x, vy = y == CW_USEDEFAULT ? 0 : y;
    if (top) {
        if (quiet()) { ex |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW; x = OFFX; y = OFFY; }
        else { show_pos(w); x = g_showx; y = g_showy; }
        /* --headless: a message-only window (openrecet's answer): it needs no desktop and no display driver —
         * wine without an X server refuses any other top-level window — and keeps retail's WndProc and queue */
        if (O.headless && !p) p = HWND_MESSAGE;
    }
    HWND r = CreateWindowExA(ex, cls, name, st, x, y, w, h, p, m, i, lp);
    rh_handle_note((uint32_t)(uintptr_t)r);
    if (O.log_win || !r) rh_log("CreateWindowExA('%s', '%s', style %08lx, %d,%d %dx%d, hinst %p) = %p (err %lu, frame %u)\n",
                                HIWORD((uintptr_t)cls) ? cls : "#", name ? name : "", (unsigned long)st, vx, vy, w, h, (void *)i, (void *)r,
                                r ? 0 : GetLastError(), g_frame);
    track(r, vx, vy, top);   /* MFC subclassed it during creation (its CBT hook): the filter goes in front */
    if (top && !g_game && r) { g_game = r; rh_log("game window %p '%s' %dx%d style %08lx (frame %u)\n", (void *)r, name ? name : "", w, h, (unsigned long)st, g_frame); }
    return r;
}
static LONG WINAPI my_SetWindowLongA(HWND h, int idx, LONG v)
{
    win_t *w = wfind(h);
    if (w && idx == GWL_WNDPROC) {
        for (int i = 0; i < g_nrev; i++) if ((LONG)(uintptr_t)g_rev[i].rev == v) v = (LONG)(uintptr_t)g_rev[i].proc;   /* the wrapper restoring */
        LONG old = (LONG)(uintptr_t)w->proc; w->proc = (WNDPROC)(uintptr_t)v; return old;
    }
    if (w && w->top && idx == GWL_EXSTYLE && quiet()) v |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    return SetWindowLongA(h, idx, v);
}
/* retail chaining to a procedure it saved itself (the SGL's subclass 0x05024850 → CallWindowProcA(MFC's AfxWndProc)):
 * user32 would call that retail procedure on the system stack — hand it the retail-stack thunk instead (loan-default:
 * the letter window 0x41da05 copied a padding byte that system code had left there) */
static LRESULT WINAPI my_CallWindowProcA(WNDPROC p, HWND h, UINT m, WPARAM wp, LPARAM lp) { return CallWindowProcA(retail_proc(p), h, m, wp, lp); }
static LRESULT WINAPI my_CallWindowProcW(WNDPROC p, HWND h, UINT m, WPARAM wp, LPARAM lp) { return CallWindowProcW(retail_proc(p), h, m, wp, lp); }
static LONG WINAPI my_GetWindowLongA(HWND h, int idx)
{
    win_t *w = wfind(h);
    if (w && idx == GWL_WNDPROC) return (LONG)(uintptr_t)w->proc;
    LONG v = GetWindowLongA(h, idx);
    if (w && w->top && idx == GWL_EXSTYLE && quiet()) v &= ~(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
    return v;
}
static void place(HWND h, int *x, int *y, UINT *fl)
{
    win_t *w = wtop(h);
    if (!w || w->h != h) return;
    if (!(*fl & SWP_NOMOVE)) { w->vx = *x; w->vy = *y; }
    *x = quiet() ? OFFX : g_showx; *y = quiet() ? OFFY : g_showy;
    *fl &= ~SWP_NOMOVE;
    *fl |= SWP_NOACTIVATE;
}
static void maybe_activate(HWND h)
{
    if (h != g_game || g_activated) return;
    g_activated = 1;
    rh_log("synthetic activation of the game window (frame %u)\n", g_frame);
    win_t *w = wfind(h);
    WNDPROC proc = retail_proc(w && w->proc ? w->proc : DefWindowProcA);
    CallWindowProcA(proc, h, WM_ACTIVATEAPP, TRUE, 0);
    CallWindowProcA(proc, h, WM_ACTIVATE, WA_ACTIVE, 0);
    CallWindowProcA(proc, h, WM_SETFOCUS, 0, 0);
}
static BOOL WINAPI my_SetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT fl)
{
    UINT f0 = fl;
    place(h, &x, &y, &fl);
    fl |= SWP_NOZORDER | SWP_NOACTIVATE; after = NULL;
    BOOL r = SetWindowPos(h, after, x, y, cx, cy, fl);
    if (f0 & SWP_SHOWWINDOW) { maybe_activate(h); present_to_human(h); }
    return r;
}
static BOOL WINAPI my_MoveWindow(HWND h, int x, int y, int cx, int cy, BOOL rp)
{
    UINT fl = 0;
    place(h, &x, &y, &fl);
    return MoveWindow(h, x, y, cx, cy, rp);
}
static BOOL WINAPI my_ShowWindow(HWND h, int cmd)
{
    /* SW_SHOWNOACTIVATE in --show too: the same messages as a hidden run — and a plain SW_SHOW would be
     * swallowed: Windows applies the launcher's STARTUPINFO (the runner's -WindowStyle Hidden) to a
     * process's first ShowWindow(SW_SHOW), so the --record window stayed invisible */
    int c = cmd != SW_HIDE ? SW_SHOWNOACTIVATE : cmd;
    BOOL r = ShowWindow(h, c);
    if (O.log_win) rh_log("ShowWindow(%p, %d -> %d) visible=%d (frame %u)\n", (void *)h, cmd, c, IsWindowVisible(h), g_frame);
    if (cmd != SW_HIDE) { maybe_activate(h); present_to_human(h); }
    return r;
}
static HWND WINAPI my_GetForegroundWindow(void) { return g_game ? g_game : GetForegroundWindow(); }
static HWND WINAPI my_GetActiveWindow(void) { return g_game ? g_game : GetActiveWindow(); }
static HWND WINAPI my_GetFocus(void) { return g_game ? g_game : GetFocus(); }
static BOOL WINAPI my_SetForegroundWindow(HWND h) { (void)h; return TRUE; }
static HWND WINAPI my_SetActiveWindow(HWND h) { (void)h; return g_game; }
static HWND WINAPI my_SetFocus(HWND h) { (void)h; return g_game; }
static BOOL WINAPI my_BringWindowToTop(HWND h) { (void)h; return TRUE; }
static HWND WINAPI my_SetCapture(HWND h) { (void)h; return NULL; }
static BOOL WINAPI my_ReleaseCapture(void) { return TRUE; }
static HWND WINAPI my_GetCapture(void) { return NULL; }
static BOOL WINAPI my_ClipCursor(const RECT *r) { (void)r; return TRUE; }
static BOOL WINAPI my_GetWindowRect(HWND h, LPRECT r)
{
    BOOL ok = GetWindowRect(h, r);
    int dx, dy; offset_of(h, &dx, &dy);
    if (ok) OffsetRect(r, -dx, -dy);
    return ok;
}
static BOOL WINAPI my_ClientToScreen(HWND h, LPPOINT p)
{
    BOOL ok = ClientToScreen(h, p);
    int dx, dy; offset_of(h, &dx, &dy);
    if (ok) { p->x -= dx; p->y -= dy; }
    return ok;
}
static BOOL WINAPI my_ScreenToClient(HWND h, LPPOINT p)
{
    int dx, dy; offset_of(h, &dx, &dy);
    p->x += dx; p->y += dy;
    return ScreenToClient(h, p);
}
static int WINAPI my_MapWindowPoints(HWND from, HWND to, LPPOINT p, UINT n)
{
    int fx = 0, fy = 0, tx = 0, ty = 0;
    if (from) offset_of(from, &fx, &fy);
    if (to) offset_of(to, &tx, &ty);
    for (UINT i = 0; i < n; i++) { p[i].x += fx; p[i].y += fy; }   /* virtual → real */
    int r = MapWindowPoints(from, to, p, n);
    for (UINT i = 0; i < n; i++) { p[i].x -= tx; p[i].y -= ty; }   /* real → virtual */
    return r;
}
static BOOL WINAPI my_GetWindowPlacement(HWND h, WINDOWPLACEMENT *wp)
{
    BOOL ok = GetWindowPlacement(h, wp);
    int dx, dy; offset_of(h, &dx, &dy);
    if (ok) OffsetRect(&wp->rcNormalPosition, -dx, -dy);
    return ok;
}

/* ---- the fixed desktop ---- */
static int WINAPI my_GetSystemMetrics(int i)
{
    switch (i) {
    case SM_CXSCREEN: case SM_CXFULLSCREEN: case SM_CXVIRTUALSCREEN: case SM_CXMAXIMIZED: return (int)O.screen_w;
    case SM_CYSCREEN: case SM_CYVIRTUALSCREEN: case SM_CYMAXIMIZED: return (int)O.screen_h;
    case SM_CYFULLSCREEN: return (int)O.screen_h - GetSystemMetrics(SM_CYCAPTION);
    case SM_XVIRTUALSCREEN: case SM_YVIRTUALSCREEN: return 0;
    case SM_CMONITORS: return 1;
    case SM_MOUSEPRESENT: return 1;
    case SM_CMOUSEBUTTONS: return 3;
    case SM_SWAPBUTTON: return 0;
    }
    return GetSystemMetrics(i);
}
static const struct { int w, h; } MODES[] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1152, 864 }, { 1280, 960 }, { 1280, 1024 }, { 1600, 1200 } };
#include <stddef.h>
static void fill_mode(DEVMODEA *d, int w, int h, int bpp)
{
    /* callers do not always set dmSize: the wrapper's DllMain passes a 148-byte stack DEVMODEA with dmSize
     * uninitialized (sub esp,94h at 0x18040440) — honor dmSize only when it is a real DEVMODEA size, else write
     * the 124-byte base (through dmDisplayFrequency: everything the callers read) */
    WORD sz = d->dmSize >= 124 && d->dmSize <= sizeof *d ? d->dmSize : 124;
    memset(d, 0, sz); d->dmSize = sz; d->dmDriverExtra = 0;
    snprintf((char *)d->dmDeviceName, sizeof d->dmDeviceName, "OPENMARE");
    d->dmSpecVersion = DM_SPECVERSION;
    d->dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY | DM_DISPLAYFLAGS;
    d->dmPelsWidth = (DWORD)w; d->dmPelsHeight = (DWORD)h; d->dmBitsPerPel = (DWORD)bpp; d->dmDisplayFrequency = 60;
}
static BOOL WINAPI my_EnumDisplaySettingsA(LPCSTR dev, DWORD n, DEVMODEA *d)
{
    (void)dev;
    if (n == ENUM_CURRENT_SETTINGS || n == ENUM_REGISTRY_SETTINGS) { fill_mode(d, (int)O.screen_w, (int)O.screen_h, 32); return TRUE; }
    int nm = (int)(sizeof MODES / sizeof *MODES);
    if (n >= (DWORD)(nm * 2)) return FALSE;
    fill_mode(d, MODES[n / 2].w, MODES[n / 2].h, n % 2 ? 32 : 16);
    return TRUE;
}
static LONG WINAPI my_ChangeDisplaySettingsA(DEVMODEA *d, DWORD fl)
{
    rh_log("ChangeDisplaySettingsA(%s%lux%lux%lu, flags %lx): not applied (frame %u)\n", d ? "" : "reset ",
           d ? d->dmPelsWidth : 0, d ? d->dmPelsHeight : 0, d ? d->dmBitsPerPel : 0, (unsigned long)fl, g_frame);
    return DISP_CHANGE_SUCCESSFUL;
}
static int WINAPI my_GetDeviceCaps(HDC dc, int i)
{
    HDC real = (HDC)rh_gdi_real(dc);
    if (GetObjectType(real) == OBJ_DC) {
        switch (i) {
        case HORZRES: case DESKTOPHORZRES: return (int)O.screen_w;
        case VERTRES: case DESKTOPVERTRES: return (int)O.screen_h;
        case BITSPIXEL: return 32;
        case PLANES: return 1;
        case VREFRESH: return 60;
        case LOGPIXELSX: case LOGPIXELSY: return 96;
        }
    }
    return GetDeviceCaps(real, i);
}
static BOOL WINAPI my_SystemParametersInfoA(UINT a, UINT ui, PVOID pv, UINT wini)
{
    switch (a) {
    case SPI_GETWORKAREA: SetRect((RECT *)pv, 0, 0, (int)O.screen_w, (int)O.screen_h); return TRUE;
    case SPI_GETSCREENSAVETIMEOUT: *(UINT *)pv = 600; return TRUE;
    case SPI_GETSCREENSAVEACTIVE: *(BOOL *)pv = FALSE; return TRUE;
    case SPI_GETLOWPOWERTIMEOUT: case SPI_GETPOWEROFFTIMEOUT: *(UINT *)pv = 0; return TRUE;
    case SPI_GETLOWPOWERACTIVE: case SPI_GETPOWEROFFACTIVE: *(BOOL *)pv = FALSE; return TRUE;
    case SPI_GETSTICKYKEYS: { STICKYKEYS *s = pv; UINT c = s->cbSize; memset(s, 0, c); s->cbSize = c; return TRUE; }
    case SPI_GETTOGGLEKEYS: { TOGGLEKEYS *s = pv; UINT c = s->cbSize; memset(s, 0, c); s->cbSize = c; return TRUE; }
    case SPI_GETFILTERKEYS: { FILTERKEYS *s = pv; UINT c = s->cbSize; memset(s, 0, c); s->cbSize = c; return TRUE; }
    case SPI_GETMOUSESPEED: *(int *)pv = 10; return TRUE;
    case SPI_GETMOUSE: { int *m = pv; m[0] = 6; m[1] = 10; m[2] = 1; return TRUE; }
    case SPI_GETKEYBOARDDELAY: *(int *)pv = 1; return TRUE;
    case SPI_GETKEYBOARDSPEED: *(DWORD *)pv = 31; return TRUE;
    case SPI_GETDRAGFULLWINDOWS: *(BOOL *)pv = TRUE; return TRUE;
    }
    static const UINT SETS[] = { SPI_SETBEEP, SPI_SETMOUSE, SPI_SETBORDER, SPI_SETKEYBOARDSPEED, SPI_SETSCREENSAVETIMEOUT,
                                 SPI_SETSCREENSAVEACTIVE, SPI_SETDESKWALLPAPER, SPI_SETLOWPOWERTIMEOUT, SPI_SETPOWEROFFTIMEOUT,
                                 SPI_SETLOWPOWERACTIVE, SPI_SETPOWEROFFACTIVE, SPI_SETSTICKYKEYS, SPI_SETTOGGLEKEYS,
                                 SPI_SETFILTERKEYS, SPI_SETMOUSESPEED, SPI_SETCURSORS, SPI_SETWORKAREA, SPI_SETSCREENSAVERRUNNING };
    int set = wini != 0;
    for (size_t k = 0; k < sizeof SETS / sizeof *SETS; k++) if (a == SETS[k]) set = 1;
    if (set) {   /* a setting retail would change system-wide (and restore at exit): never applied */
        rh_log("SystemParametersInfoA(SET %#x, %u): not applied (frame %u)\n", a, ui, g_frame);
        return TRUE;
    }
    if (O.log_win) rh_log("SystemParametersInfoA(%#x) passed through (frame %u)\n", a, g_frame);
    return SystemParametersInfoA(a, ui, pv, wini);
}

/* ---- the wrapper's sandbox ---- */
static HHOOK WINAPI wr_SetWindowsHookExA(int id, HOOKPROC fn, HINSTANCE mod, DWORD tid)
{
    if (id == WH_KEYBOARD_LL || id == WH_MOUSE_LL || !tid) {
        rh_log("wrapper: SetWindowsHookExA(%d, global) refused\n", id);
        return (HHOOK)(uintptr_t)0x7c000001u;
    }
    /* the wrapper's handler for retail's own SetWindowsHookExA (it patched the exe's import) lands here with
     * retail's fixed thread id (MFC's GetCurrentThreadId) */
    if (rh_mod_is_retail((HMODULE)(uintptr_t)fn)) fn = (HOOKPROC)rh_scrub_reverse((void *)fn);   /* MFC's, forwarded */
    HHOOK h = SetWindowsHookExA(id, fn, mod, rh_real_tid(tid));
    rh_handle_note((uint32_t)(uintptr_t)h);
    if (O.log_win || !h) rh_log("wrapper: SetWindowsHookExA(%d, thread %lx) = %p\n", id, (unsigned long)tid, (void *)h);
    return h;
}
static BOOL WINAPI wr_UnhookWindowsHookEx(HHOOK h) { return h == (HHOOK)(uintptr_t)0x7c000001u ? TRUE : UnhookWindowsHookEx(h); }
static LONG WINAPI wr_SetWindowLongA(HWND h, int idx, LONG v)
{
    if (idx == GWL_STYLE || idx == GWL_EXSTYLE) {
        if (O.log_win) rh_log("wrapper: SetWindowLongA(%p, %d, %08lx) ignored\n", (void *)h, idx, (unsigned long)v);
        return GetWindowLongA(h, idx);
    }
    LONG old = my_SetWindowLongA(h, idx, v);
    /* the wrapper subclasses the game window and later calls the old procedure itself (CallWindowProcA from its own
     * proc, 0x18044100): hand it the retail-stack thunk, so retail's message handling never runs on the system stack
     * (loan-default: a letter window copied a system-heap byte out of an unwritten stack slot). Only the wrapper's
     * OWN subclass (the new proc in its module): retail's SetWindowLongA calls pass through the wrapper's handler too,
     * and MFC must keep the raw values it stores. */
    rh_mod_t *nm = rh_mod_by_addr((uint32_t)v);
    if (idx == GWL_WNDPROC && nm && nm->wrapper) {
        LONG r = (LONG)(uintptr_t)retail_proc((WNDPROC)(uintptr_t)old);
        if (O.log_win) rh_log("wrapper: subclass %08lx, old proc %08lx handed as %08lx (frame %u)\n", (unsigned long)v, (unsigned long)old, (unsigned long)r, g_frame);
        return r;
    }
    return old;
}
/* rh_ddraw.c (--own-ddraw) puts its emulation of the wrapper's window procedure in front of retail's, as the wrapper
 * does (wr_SetWindowLongA above): the old procedure comes back as its retail-stack thunk */
LONG rh_display_own_subclass(HWND h, WNDPROC front)
{
    LONG old = my_SetWindowLongA(h, GWL_WNDPROC, (LONG)(uintptr_t)front);
    LONG r = (LONG)(uintptr_t)retail_proc((WNDPROC)(uintptr_t)old);
    rh_log("own-ddraw: subclass %p, old proc %08lx handed as %08lx (frame %u)\n", (void *)front, (unsigned long)old, (unsigned long)r, g_frame);
    return r;
}
static BOOL WINAPI wr_SetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT fl)
{
    if (O.log_win) rh_log("wrapper: SetWindowPos(%p, %d,%d %dx%d, %x) ignored\n", (void *)h, x, y, cx, cy, fl);
    (void)after;
    return TRUE;
}
static BOOL WINAPI wr_MoveWindow(HWND h, int x, int y, int cx, int cy, BOOL rp)
{ if (O.log_win) rh_log("wrapper: MoveWindow(%p, %d,%d %dx%d) ignored\n", (void *)h, x, y, cx, cy); (void)rp; return TRUE; }
static BOOL WINAPI wr_ShowWindow(HWND h, int cmd) { if (O.log_win) rh_log("wrapper: ShowWindow(%p, %d) ignored\n", (void *)h, cmd); return IsWindowVisible(h); }
static HWND WINAPI wr_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID lp)
{
    if (!(st & WS_CHILD)) { ex |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW; x = OFFX; y = OFFY; st &= ~WS_VISIBLE; if (O.headless && !p) p = HWND_MESSAGE; }
    HWND r = CreateWindowExA(ex, cls, name, st, x, y, w, h, p, m, i, lp);
    rh_log("wrapper: CreateWindowExA('%s') -> %p (hidden)\n", HIWORD((uintptr_t)cls) ? cls : "#", (void *)r);
    return r;
}
static HWND WINAPI wr_CreateWindowExW(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID lp)
{
    if (!(st & WS_CHILD)) { ex |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW; x = OFFX; y = OFFY; st &= ~WS_VISIBLE; if (O.headless && !p) p = HWND_MESSAGE; }
    HWND r = CreateWindowExW(ex, cls, name, st, x, y, w, h, p, m, i, lp);
    rh_log("wrapper: CreateWindowExW -> %p (hidden)\n", (void *)r);
    return r;
}


/* ---- --d3d-census: every real D3D9 method the wrapper calls, counted (a thunk per vtable slot:
 * inc [count]; jmp [orig]). Tells rh_dev9.c (the --headless fake) what it must implement. ---- */
typedef struct { const char *iface; void **vt; int n; uint32_t *cnt; void **orig; } census_t;
static census_t g_cen[12]; static int g_ncen;
static void patch_slot(void **vt, int i, void *fn, void **old);
static void census_vtable(const char *iface, void *obj, int n)
{
    if (!O.d3d_census || !obj) return;
    void **vt = *(void ***)obj;
    for (int i = 0; i < g_ncen; i++) if (g_cen[i].vt == vt) return;
    if (g_ncen == 12) return;
    census_t *c = &g_cen[g_ncen++];
    c->iface = iface; c->vt = vt; c->n = n;
    c->cnt = calloc(n, 4); c->orig = calloc(n, sizeof(void *));
    uint8_t *code = VirtualAlloc(NULL, (size_t)n * 16, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    DWORD o; VirtualProtect(vt, (size_t)n * 4, PAGE_EXECUTE_READWRITE, &o);
    for (int i = 0; i < n; i++) {
        uint8_t *t = code + i * 16;
        c->orig[i] = vt[i];
        t[0] = 0xFF; t[1] = 0x05; *(uint32_t *)(t + 2) = (uint32_t)(uintptr_t)&c->cnt[i];     /* inc dword [cnt+i] */
        t[6] = 0xFF; t[7] = 0x25; *(uint32_t *)(t + 8) = (uint32_t)(uintptr_t)&c->orig[i];    /* jmp [orig+i] */
        vt[i] = t;
    }
    VirtualProtect(vt, (size_t)n * 4, o, &o);
    rh_log("d3d-census: %s vtable %p (%d slots)\n", iface, (void *)vt, n);
}
void rh_d3d_census_report(void)
{
    for (int k = 0; k < g_ncen; k++)
        for (int i = 0; i < g_cen[k].n; i++)
            if (g_cen[k].cnt[i]) rh_log("d3d-census %s %d %u\n", g_cen[k].iface, i, g_cen[k].cnt[i]);
}

/* ---- --d3d-census also records the adapter answers (d3dref lines → gen_dev9_ref.py → rh_dev9_ref.h): the
 * --headless fake repeats the reference machine's display modes / format checks / caps exactly ---- */
typedef UINT (WINAPI *gamc_t)(IDirect3D9 *, UINT, D3DFORMAT);
typedef HRESULT (WINAPI *eam_t)(IDirect3D9 *, UINT, D3DFORMAT, UINT, D3DDISPLAYMODE *);
typedef HRESULT (WINAPI *cdf_t)(IDirect3D9 *, UINT, D3DDEVTYPE, D3DFORMAT, DWORD, D3DRESOURCETYPE, D3DFORMAT);
typedef HRESULT (WINAPI *gdc_t)(IDirect3D9 *, UINT, D3DDEVTYPE, D3DCAPS9 *);
typedef HRESULT (WINAPI *dgdc_t)(IDirect3DDevice9 *, D3DCAPS9 *);
typedef HRESULT (WINAPI *dgdm_t)(IDirect3DDevice9 *, UINT, D3DDISPLAYMODE *);
typedef void (WINAPI *dggr_t)(IDirect3DDevice9 *, UINT, D3DGAMMARAMP *);
static gamc_t p_gamc; static eam_t p_eam; static cdf_t p_cdf; static gdc_t p_gdc; static dgdc_t p_dgdc; static dgdm_t p_dgdm; static dggr_t p_dggr;
static void hexlog(const char *tag, const void *p, size_t n)
{
    char *h = malloc(n * 2 + 1);
    for (size_t i = 0; i < n; i++) snprintf(h + i * 2, 3, "%02x", ((const uint8_t *)p)[i]);
    rh_log("d3dref %s %u %s\n", tag, (unsigned)n, h);
    free(h);
}
static UINT WINAPI pr_gamc(IDirect3D9 *d, UINT a, D3DFORMAT f) { UINT r = p_gamc(d, a, f); rh_log("d3dref gamc %u %u %u\n", a, (unsigned)f, r); return r; }
static HRESULT WINAPI pr_eam(IDirect3D9 *d, UINT a, D3DFORMAT f, UINT i, D3DDISPLAYMODE *m)
{ HRESULT r = p_eam(d, a, f, i, m); rh_log("d3dref eam %u %u %u %08lx %u %u %u %u\n", a, (unsigned)f, i, (unsigned long)r, m->Width, m->Height, m->RefreshRate, (unsigned)m->Format); return r; }
static HRESULT WINAPI pr_cdf(IDirect3D9 *d, UINT a, D3DDEVTYPE t, D3DFORMAT af, DWORD u, D3DRESOURCETYPE rt, D3DFORMAT f)
{ HRESULT r = p_cdf(d, a, t, af, u, rt, f); rh_log("d3dref cdf %u %u %u %lx %u %u %08lx\n", a, (unsigned)t, (unsigned)af, (unsigned long)u, (unsigned)rt, (unsigned)f, (unsigned long)r); return r; }
static HRESULT WINAPI pr_gdc(IDirect3D9 *d, UINT a, D3DDEVTYPE t, D3DCAPS9 *c)
{ HRESULT r = p_gdc(d, a, t, c); char tag[32]; snprintf(tag, sizeof tag, "caps %u %u %08lx", a, (unsigned)t, (unsigned long)r); hexlog(tag, c, sizeof *c); return r; }
static HRESULT WINAPI pr_dgdc(IDirect3DDevice9 *d, D3DCAPS9 *c) { HRESULT r = p_dgdc(d, c); char tag[32]; snprintf(tag, sizeof tag, "devcaps %08lx", (unsigned long)r); hexlog(tag, c, sizeof *c); return r; }
static HRESULT WINAPI pr_dgdm(IDirect3DDevice9 *d, UINT sc, D3DDISPLAYMODE *m)
{ HRESULT r = p_dgdm(d, sc, m); rh_log("d3dref devmode %u %08lx %u %u %u %u\n", sc, (unsigned long)r, m->Width, m->Height, m->RefreshRate, (unsigned)m->Format); return r; }
static void WINAPI pr_dggr(IDirect3DDevice9 *d, UINT sc, D3DGAMMARAMP *g) { p_dggr(d, sc, g); hexlog("gamma", g, sizeof *g); }
typedef HRESULT (WINAPI *ctex_t)(IDirect3DDevice9 *, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9 **, HANDLE *);
typedef HRESULT (WINAPI *crt_t)(IDirect3DDevice9 *, UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9 **, HANDLE *);
typedef HRESULT (WINAPI *cops_t)(IDirect3DDevice9 *, UINT, UINT, D3DFORMAT, D3DPOOL, IDirect3DSurface9 **, HANDLE *);
typedef HRESULT (WINAPI *slock_t)(IDirect3DSurface9 *, D3DLOCKED_RECT *, const RECT *, DWORD);
typedef HRESULT (WINAPI *tlock_t)(IDirect3DTexture9 *, UINT, D3DLOCKED_RECT *, const RECT *, DWORD);
static ctex_t p_ctex; static crt_t p_crt; static cops_t p_cops; static slock_t p_slock; static tlock_t p_tlock;
static void **g_slock_vt[8]; static slock_t g_slock_orig[8]; static int g_nslock;
static HRESULT WINAPI pr_slock(IDirect3DSurface9 *s, D3DLOCKED_RECT *lr, const RECT *rc, DWORD fl);
static HRESULT WINAPI pr_ctex(IDirect3DDevice9 *d, UINT w, UINT h, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DTexture9 **o, HANDLE *sh)
{ HRESULT r = p_ctex(d, w, h, l, u, f, p, o, sh); rh_log("d3dref ctex %u %u %u %lx %u %u %08lx\n", w, h, l, (unsigned long)u, (unsigned)f, (unsigned)p, (unsigned long)r); return r; }
static HRESULT WINAPI pr_crt(IDirect3DDevice9 *d, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, DWORD q, BOOL lk, IDirect3DSurface9 **o, HANDLE *sh)
{ HRESULT r = p_crt(d, w, h, f, ms, q, lk, o, sh); rh_log("d3dref crt %u %u %u %u %lu %d %08lx\n", w, h, (unsigned)f, (unsigned)ms, (unsigned long)q, lk, (unsigned long)r); return r; }
static HRESULT WINAPI pr_cops(IDirect3DDevice9 *d, UINT w, UINT h, D3DFORMAT f, D3DPOOL p, IDirect3DSurface9 **o, HANDLE *sh)
{
    HRESULT r = p_cops(d, w, h, f, p, o, sh); rh_log("d3dref cops %u %u %u %u %08lx\n", w, h, (unsigned)f, (unsigned)p, (unsigned long)r);
    if (r == D3D_OK && *o) {
        void **vt = *(void ***)*o; int seen = 0;
        for (int i = 0; i < g_nslock; i++) seen |= g_slock_vt[i] == vt;
        if (!seen && g_nslock < 8 && vt[13] != (void *)pr_slock) { g_slock_vt[g_nslock] = vt; g_slock_orig[g_nslock++] = (slock_t)vt[13]; patch_slot(vt, 13, (void *)pr_slock, NULL); }
    }
    return r;
}
static int g_nlocklog;
static HRESULT WINAPI pr_slock(IDirect3DSurface9 *s, D3DLOCKED_RECT *lr, const RECT *rc, DWORD fl)
{
    slock_t orig = p_slock;
    for (int i = 0; i < g_nslock; i++) if (g_slock_vt[i] == *(void ***)s) orig = g_slock_orig[i];
    HRESULT r = orig(s, lr, rc, fl);
    if (g_nlocklog < 64) {
        D3DSURFACE_DESC d; memset(&d, 0, sizeof d); IDirect3DSurface9_GetDesc(s, &d); g_nlocklog++;
        rh_log("d3dref slock %u %u %u %u %u %lx rect=%d pitch %d %08lx\n", d.Width, d.Height, (unsigned)d.Format, (unsigned)d.Pool, (unsigned)d.Type,
               (unsigned long)d.Usage, rc != NULL, (int)lr->Pitch, (unsigned long)r);
    }
    return r;
}
static HRESULT WINAPI pr_tlock(IDirect3DTexture9 *t, UINT lv, D3DLOCKED_RECT *lr, const RECT *rc, DWORD fl)
{ HRESULT r = p_tlock(t, lv, lr, rc, fl); rh_log("d3dref tlock %u rect=%d pitch %d %08lx\n", lv, rc != NULL, (int)lr->Pitch, (unsigned long)r); return r; }
static void census_device(IDirect3DDevice9 *dev)
{
    if (!O.d3d_census) return;
    void **dv = *(void ***)dev;
    patch_slot(dv, 7, (void *)pr_dgdc, (void **)&p_dgdc); patch_slot(dv, 8, (void *)pr_dgdm, (void **)&p_dgdm); patch_slot(dv, 22, (void *)pr_dggr, (void **)&p_dggr);
    patch_slot(dv, 23, (void *)pr_ctex, (void **)&p_ctex); patch_slot(dv, 28, (void *)pr_crt, (void **)&p_crt); patch_slot(dv, 36, (void *)pr_cops, (void **)&p_cops);
    census_vtable("IDirect3DDevice9", dev, 119);
    IDirect3DSurface9 *s = NULL; IDirect3DTexture9 *t = NULL; IDirect3DSwapChain9 *sc = NULL;
    IDirect3DVertexBuffer9 *vb = NULL; IDirect3DIndexBuffer9 *ib = NULL;
    if (IDirect3DDevice9_GetSwapChain(dev, 0, &sc) == D3D_OK) { census_vtable("IDirect3DSwapChain9", sc, 10); IDirect3DSwapChain9_Release(sc); }
    if (IDirect3DDevice9_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &s) == D3D_OK) { patch_slot(*(void ***)s, 13, (void *)pr_slock, (void **)&p_slock); census_vtable("IDirect3DSurface9", s, 17); IDirect3DSurface9_Release(s); }
    if (IDirect3DDevice9_CreateTexture(dev, 4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t, NULL) == D3D_OK) { patch_slot(*(void ***)t, 19, (void *)pr_tlock, (void **)&p_tlock); census_vtable("IDirect3DTexture9", t, 22); IDirect3DTexture9_Release(t); }
    if (IDirect3DDevice9_CreateVertexBuffer(dev, 64, 0, 0, D3DPOOL_MANAGED, &vb, NULL) == D3D_OK) { census_vtable("IDirect3DVertexBuffer9", vb, 14); IDirect3DVertexBuffer9_Release(vb); }
    if (IDirect3DDevice9_CreateIndexBuffer(dev, 64, 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib, NULL) == D3D_OK) { census_vtable("IDirect3DIndexBuffer9", ib, 14); IDirect3DIndexBuffer9_Release(ib); }
}

/* D3D9: CreateDevice (IDirect3D9 slot 16) and Reset (IDirect3DDevice9 slot 16) always windowed */
typedef HRESULT (WINAPI *cd_t)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
typedef HRESULT (WINAPI *rs_t)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static cd_t p_CreateDevice; static rs_t p_Reset;
static void windowed(D3DPRESENT_PARAMETERS *pp, const char *what)
{
    rh_log("d3d9 %s: %ux%u fmt %d windowed %d hwnd %p -> windowed\n", what, pp->BackBufferWidth, pp->BackBufferHeight,
           (int)pp->BackBufferFormat, pp->Windowed, (void *)pp->hDeviceWindow);
    if (!pp->Windowed) { pp->Windowed = TRUE; pp->FullScreen_RefreshRateInHz = 0; pp->BackBufferFormat = D3DFMT_UNKNOWN; }
    pp->PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
}
static HRESULT WINAPI my_Reset(IDirect3DDevice9 *d, D3DPRESENT_PARAMETERS *pp) { windowed(pp, "Reset"); return p_Reset(d, pp); }
static void patch_slot(void **vt, int i, void *fn, void **old)
{
    DWORD o; VirtualProtect(&vt[i], 4, PAGE_EXECUTE_READWRITE, &o);
    if (vt[i] != fn) { if (old && !*old) *old = vt[i]; vt[i] = fn; }
    VirtualProtect(&vt[i], 4, o, &o);
}
static HRESULT WINAPI my_CreateDevice(IDirect3D9 *d3, UINT ad, D3DDEVTYPE t, HWND focus, DWORD fl, D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out)
{
    windowed(pp, "CreateDevice");
    HRESULT hr = p_CreateDevice(d3, ad, t, focus, fl, pp, out);
    rh_log("d3d9 CreateDevice -> %08lx\n", (unsigned long)hr);
    if (hr == D3D_OK && *out) patch_slot(*(void ***)*out, 16, (void *)my_Reset, (void **)&p_Reset);
    if (hr == D3D_OK && *out) census_device(*out);
    return hr;
}
static IDirect3D9 *WINAPI wr_Direct3DCreate9(UINT v)
{
    typedef IDirect3D9 *(WINAPI *c9_t)(UINT);
    if (O.headless) return (IDirect3D9 *)rh_dev9_create(v);
    c9_t real = (c9_t)(void *)GetProcAddress(GetModuleHandleA("d3d9.dll"), "Direct3DCreate9");
    IDirect3D9 *d = real ? real(v) : NULL;
    if (d) patch_slot(*(void ***)d, 16, (void *)my_CreateDevice, (void **)&p_CreateDevice);
    if (d && O.d3d_census) { void **v = *(void ***)d; patch_slot(v, 6, (void *)pr_gamc, (void **)&p_gamc); patch_slot(v, 7, (void *)pr_eam, (void **)&p_eam);
        patch_slot(v, 10, (void *)pr_cdf, (void **)&p_cdf); patch_slot(v, 14, (void *)pr_gdc, (void **)&p_gdc); }
    if (d) census_vtable("IDirect3D9", d, 17);
    rh_log("wrapper: Direct3DCreate9(%u) -> %p (CreateDevice forced windowed)\n", v, (void *)d);
    return d;
}

/* the wrapper's module lookups see retail's world: NULL = the mapped Patrician3.exe (whose user32 imports
 * it patches at attach), "ddraw_dll.dll" = the mapped SGL while loaded */
static HMODULE WINAPI wr_GetModuleHandleA(LPCSTR n) { return rh_GetModuleHandleA(n); }
static HMODULE WINAPI wr_GetModuleHandleW(LPCWSTR n)
{
    if (!n) return rh_GetModuleHandleA(NULL);
    char a[MAX_PATH]; WideCharToMultiByte(CP_ACP, 0, n, -1, a, sizeof a, NULL, NULL);
    return rh_GetModuleHandleA(a);
}
static DWORD WINAPI wr_GetModuleFileNameA(HMODULE h, LPSTR b, DWORD n) { return rh_GetModuleFileNameA(h, b, n); }
static DWORD WINAPI wr_GetModuleFileNameW(HMODULE h, LPWSTR b, DWORD n)
{
    char a[MAX_PATH]; DWORD r = rh_GetModuleFileNameA(h, a, sizeof a);
    if (!r) return 0;
    return (DWORD)MultiByteToWideChar(CP_ACP, 0, a, -1, b, (int)n) - 1;
}
/* its named shared memory (written with the window geometry) would be shared by parallel runs: anonymous */
static HANDLE WINAPI wr_CreateFileMappingA(HANDLE f, LPSECURITY_ATTRIBUTES sa, DWORD prot, DWORD hi, DWORD lo, LPCSTR name)
{ if (O.log_win) rh_log("wrapper: CreateFileMappingA(%s) made anonymous\n", name ? name : "(null)"); return CreateFileMappingA(f, sa, prot, hi, lo, NULL); }
static HANDLE WINAPI wr_OpenFileMappingA(DWORD acc, BOOL inh, LPCSTR name)
{ (void)acc; (void)inh; if (O.log_win) rh_log("wrapper: OpenFileMappingA(%s) -> not found\n", name ? name : ""); SetLastError(ERROR_FILE_NOT_FOUND); return NULL; }

void *rh_display_wrapper_import(const char *name, void *real)
{
    static const struct { const char *name; void *fn; } T[] = {
        { "SetWindowLongA", (void *)wr_SetWindowLongA }, { "SetWindowPos", (void *)wr_SetWindowPos },
        { "MoveWindow", (void *)wr_MoveWindow }, { "ShowWindow", (void *)wr_ShowWindow },
        { "CreateWindowExA", (void *)wr_CreateWindowExA }, { "CreateWindowExW", (void *)wr_CreateWindowExW },
        { "ClipCursor", (void *)my_ClipCursor }, { "SetForegroundWindow", (void *)my_SetForegroundWindow },
        { "SetFocus", (void *)my_SetFocus }, { "GetFocus", (void *)my_GetFocus }, { "SetCapture", (void *)my_SetCapture },
        { "GetForegroundWindow", (void *)my_GetForegroundWindow }, { "GetActiveWindow", (void *)my_GetActiveWindow },
        { "SystemParametersInfoA", (void *)my_SystemParametersInfoA }, { "EnumDisplaySettingsA", (void *)my_EnumDisplaySettingsA },
        { "SetWindowsHookExA", (void *)wr_SetWindowsHookExA }, { "UnhookWindowsHookEx", (void *)wr_UnhookWindowsHookEx },
        { "Direct3DCreate9", (void *)wr_Direct3DCreate9 },
        { "GetModuleHandleA", (void *)wr_GetModuleHandleA }, { "GetModuleHandleW", (void *)wr_GetModuleHandleW },
        { "GetModuleFileNameA", (void *)wr_GetModuleFileNameA }, { "GetModuleFileNameW", (void *)wr_GetModuleFileNameW },
        { "CreateFileMappingA", (void *)wr_CreateFileMappingA }, { "OpenFileMappingA", (void *)wr_OpenFileMappingA },
        { "SetCursorPos", NULL }, { "GetCursorPos", NULL },   /* rh_input's virtual cursor, like retail's */
    };
    void *hl = rh_dev9_wrapper_import(name);
    if (hl) return hl;
    for (size_t k = 0; k < sizeof T / sizeof *T; k++) if (!strcmp(name, T[k].name)) {
        void *fn = T[k].fn ? T[k].fn : iat_lookup(name);
        return fn ? fn : real;
    }
    return real;
}

void rh_display_frame(void) { }

void rh_display_install(void)
{
    rh_snap_register("display.w", g_w, sizeof g_w); rh_snap_register("display.nw", &g_nw, sizeof g_nw);
    rh_snap_register("display.act", &g_activated, sizeof g_activated);
    iat_override("RegisterClassA", my_RegisterClassA);
    iat_override("LoadCursorA", h_LoadCursorA);
    iat_override("LoadIconA", h_LoadIconA);
    iat_override("LoadImageA", h_LoadImageA);
    iat_override("LoadMenuA", h_LoadMenuA);
    iat_override("GetSubMenu", h_GetSubMenu);
    iat_override("GetMenu", h_GetMenu);
    iat_override("GetSystemMenu", h_GetSystemMenu);
    iat_override("CreateMenu", h_CreateMenu);
    iat_override("CreatePopupMenu", h_CreatePopupMenu);
    iat_override("LoadAcceleratorsA", h_LoadAcceleratorsA);
    iat_override("LoadBitmapA", h_LoadBitmapA);
    iat_override("GetDC", h_GetDC);
    iat_override("GetWindowDC", h_GetWindowDC);
    iat_override("BeginPaint", h_BeginPaint);
    iat_override("GetStockObject", h_GetStockObject);
    iat_override("GetSysColorBrush", h_GetSysColorBrush);
    iat_override("CreateBitmap", h_CreateBitmap);
    iat_override("CreateCompatibleDC", h_CreateCompatibleDC);
    iat_override("CreateFontIndirectA", h_CreateFontIndirectA);
    iat_override("CreateFontA", h_CreateFontA);
    iat_override("SelectObject", h_SelectObject);
    iat_override("CreateWindowExA", my_CreateWindowExA);
    iat_override("SetWindowLongA", my_SetWindowLongA);
    iat_override("GetWindowLongA", my_GetWindowLongA);
    iat_override("CallWindowProcA", my_CallWindowProcA);
    iat_override("CallWindowProcW", my_CallWindowProcW);
    iat_override("SetWindowPos", my_SetWindowPos);
    iat_override("MoveWindow", my_MoveWindow);
    iat_override("ShowWindow", my_ShowWindow);
    iat_override("GetWindowRect", my_GetWindowRect);
    iat_override("ClientToScreen", my_ClientToScreen);
    iat_override("ScreenToClient", my_ScreenToClient);
    iat_override("MapWindowPoints", my_MapWindowPoints);
    iat_override("GetWindowPlacement", my_GetWindowPlacement);
    iat_override("GetSystemMetrics", my_GetSystemMetrics);
    iat_override("EnumDisplaySettingsA", my_EnumDisplaySettingsA);
    iat_override("ChangeDisplaySettingsA", my_ChangeDisplaySettingsA);
    iat_override("GetDeviceCaps", my_GetDeviceCaps);
    iat_override("SystemParametersInfoA", my_SystemParametersInfoA);
    iat_override("ClipCursor", my_ClipCursor);
    if (O.quiet) {
        iat_override("GetForegroundWindow", my_GetForegroundWindow);
        iat_override("GetActiveWindow", my_GetActiveWindow);
        iat_override("GetFocus", my_GetFocus);
        iat_override("SetForegroundWindow", my_SetForegroundWindow);
        iat_override("SetActiveWindow", my_SetActiveWindow);
        iat_override("SetFocus", my_SetFocus);
        iat_override("BringWindowToTop", my_BringWindowToTop);
        iat_override("SetCapture", my_SetCapture);
        iat_override("ReleaseCapture", my_ReleaseCapture);
        iat_override("GetCapture", my_GetCapture);
    }
}
