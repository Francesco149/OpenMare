/*
 * OpenMare — drop-in replacement for Patrician3.exe (skeleton).
 *
 * Boots, registers a window class, opens a fixed-size 800x600 window,
 * runs the same 50 FPS PeekMessage / DispatchMessage / frame-limiter loop
 * the retail engine uses, exits cleanly on WM_QUIT. No SGL renderer yet,
 * no MFC, no gl.cfg parser — those land in subsequent slices.
 *
 * Crossrefs (docs/findings/winmain-and-bootstrap.md):
 *   FUN_0064be10  @ 0x0064be10  — retail WinMain (thunks to AfxWinMain)
 *   FUN_00463240  @ 0x00463240  — CYourApp::InitInstance
 *   FUN_004c0a20  @ 0x004c0a20  — main-window creation
 *   FUN_004b8a40  @ 0x004b8a40  — main_loop_body (PeekMessage + dispatch + limiter)
 *   FUN_004bd180  @ 0x004bd180  — frame_limiter (50 FPS, 0x14 ms gate)
 *
 * Deliberate deviations from retail (per PLAN.md §3, drop-in defaults memory):
 *   - No MFC. Retail uses CWinApp/AfxWinMain; we use a plain Win32 WinMain.
 *     Behaviorally identical for the game-state code that follows. If we
 *     hit an MFC-dependent dialog path later, we'll link mfc42 then.
 *   - Window class name is our own "OpenMareMain" placeholder. MFC
 *     generates class names like "Afx:0xHHHHHHHH:..." at runtime; we'll
 *     match that once a live dump confirms the exact string.
 *
 * Build: `make -C src` from inside `nix develop`.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define OPENMARE_CLASS  "OpenMareMain"
#define OPENMARE_TITLE  "Patrician III"

/* Retail's mode-fail error string is "The resolution 800x600x16 couldn't…"
 * so 800x600 is the engine's baked-in default surface size. */
#define DEFAULT_WIDTH   800
#define DEFAULT_HEIGHT  600

/* Frame limiter target: 50 FPS = 20 ms per frame. The retail constant is
 * 0x14 (20). See FUN_004bd180 in winmain-and-bootstrap.md §"frame limiter". */
#define FRAME_PERIOD_MS  0x14

static HINSTANCE g_hInstance;
static HWND      g_hwnd;
static int       g_hide_window;     /* --hide-window: skip ShowWindow */
static int       g_shutdown;        /* port of DAT_006da846 */

/* Frame-limiter state — ports of DAT_006dccec/f0/f4/f8/fc. */
static uint32_t  g_frame_counter;   /* DAT_006dccec */
static uint32_t  g_last_elapsed_ms; /* DAT_006dccf0 */
static uint32_t  g_frame_delta_ms;  /* DAT_006dccf4 */
static uint32_t  g_total_ms;        /* DAT_006dccf8 */
static uint32_t  g_base_time_ms;    /* DAT_006dccfc */

static LRESULT CALLBACK wndproc(HWND, UINT, WPARAM, LPARAM);
static int  register_window_class(void);
static int  create_main_window(void);
static void parse_cmdline(LPSTR);
static void frame_limiter(void);
static void main_loop_body(void);
static void log_line(const char *fmt, ...);

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nCmdShow)
{
    (void)hPrev; (void)nCmdShow;
    g_hInstance = hInst;

    parse_cmdline(lpCmdLine);

    log_line("OpenMare skeleton starting (hide_window=%d)", g_hide_window);

    /* Matches CYourApp::InitInstance — bump scheduler resolution to 1 ms
     * so the frame_limiter's Sleep(N) gate hits at ~1 ms granularity. */
    timeBeginPeriod(1);

    if (!register_window_class()) {
        log_line("RegisterClassA failed: %lu", GetLastError());
        return 1;
    }

    if (!create_main_window()) {
        log_line("CreateWindowExA failed: %lu", GetLastError());
        timeEndPeriod(1);
        return 1;
    }

    if (!g_hide_window) {
        ShowWindow(g_hwnd, SW_SHOW);
        UpdateWindow(g_hwnd);
    }
    /* Retail does ShowCursor(0) post-create; we leave the cursor visible
     * during skeleton bring-up so an interactive close-via-X works
     * normally. Restore once we have keyboard quit wired. */

    g_base_time_ms = timeGetTime();

    while (!g_shutdown) {
        main_loop_body();
    }

    log_line("OpenMare skeleton exiting after %u frames (%u ms wall)",
             g_frame_counter, g_total_ms);

    timeEndPeriod(1);
    return 0;
}

/* Port of FUN_004b8a40's PeekMessage/Dispatch/limiter section. The retail
 * function additionally calls into the scene vtable for render; that gets
 * filled in as subsystems land. */
static void main_loop_body(void)
{
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_shutdown = 1;
            return;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    frame_limiter();
}

/* Verbatim port of FUN_004bd180. Increments the frame counter, computes
 * elapsed-since-base, sleeps to the next 20 ms slot if we're ahead of
 * schedule, Sleep(1) on the fast path. The dual-bump (+1 here AND +1 in
 * end_of_frame at retail's 0x004b8ff0) is intentional — we'll restore it
 * once end_of_frame lands. For now there's no end_of_frame, so the
 * frame counter ticks once per loop iteration instead of twice. */
static void frame_limiter(void)
{
    g_frame_counter += 1;

    uint32_t now = timeGetTime();
    uint32_t elapsed = now - g_base_time_ms;

    /* "<20 ms ahead of the previous frame's slot" = sleep to catch up. */
    if ((uint32_t)(elapsed - g_last_elapsed_ms) < FRAME_PERIOD_MS) {
        Sleep((g_last_elapsed_ms - elapsed) + FRAME_PERIOD_MS);
        now = timeGetTime();
        elapsed = now - g_base_time_ms;
    } else {
        Sleep(1);
    }

    uint32_t prev = g_last_elapsed_ms;
    g_last_elapsed_ms = elapsed;
    g_frame_delta_ms  = elapsed - prev;
    g_total_ms       += elapsed - prev;
}

static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

static int register_window_class(void)
{
    WNDCLASSA wc = {0};
    wc.style         = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc   = wndproc;
    wc.hInstance     = g_hInstance;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = OPENMARE_CLASS;
    return RegisterClassA(&wc) != 0;
}

/* Approximation of FUN_004c0a20: center an 800x600 client area on the
 * primary monitor, WS_CAPTION | WS_SYSMENU (= 0xc00000) for the fixed-
 * size window style. */
static int create_main_window(void)
{
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);

    /* AdjustWindowRect for caption + frame insets so client area is 800x600. */
    RECT rc = {0, 0, DEFAULT_WIDTH, DEFAULT_HEIGHT};
    AdjustWindowRect(&rc, WS_CAPTION | WS_SYSMENU, FALSE);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    g_hwnd = CreateWindowExA(
        0,
        OPENMARE_CLASS,
        OPENMARE_TITLE,
        WS_CAPTION | WS_SYSMENU,
        (sw - w) / 2, (sh - h) / 2,
        w, h,
        NULL, NULL, g_hInstance, NULL);
    return g_hwnd != NULL;
}

static void parse_cmdline(LPSTR lpCmdLine)
{
    if (!lpCmdLine) return;

    if (strstr(lpCmdLine, "--help") || strstr(lpCmdLine, "-h ")) {
        MessageBoxA(NULL,
            "OpenMare skeleton\n\n"
            "Flags:\n"
            "  --hide-window   Don't ShowWindow (harness mode).",
            "OpenMare", MB_OK | MB_ICONINFORMATION);
        ExitProcess(0);
    }
    if (strstr(lpCmdLine, "--hide-window")) g_hide_window = 1;
}

/* Goes to stderr in the -debug build (console subsystem); silently drops
 * in the GUI build. OutputDebugString gets it either way for DbgView. */
static void log_line(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    fprintf(stderr, "[openmare] %s\n", buf);
    fflush(stderr);

    char dbg[600];
    snprintf(dbg, sizeof(dbg), "[openmare] %s\n", buf);
    OutputDebugStringA(dbg);
}
