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
 *   - Auto-CD into $OPENMARE_GAME_DIR at startup so the renderer DLL
 *     resolves no matter where the .exe was invoked from. The .exe is
 *     a drop-in for retail's Patrician3.exe so it'll be sitting in the
 *     game dir anyway in production; this flag matters only for dev.
 *
 * Build: `make -C src` from inside `nix develop`.
 */

#define WIN32_LEAN_AND_MEAN
#include <ctype.h>
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "sgl.h"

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
static int       g_skip_sgl;        /* --no-sgl: don't try to load ddraw_dll.dll */
static int       g_skip_cd;         /* --no-cd: skip auto-cd to OPENMARE_GAME_DIR */
static int       g_allow_multi;     /* --allow-multi: skip single-instance mutex */
static unsigned  g_max_frames;      /* --frames N: voluntary exit after N frames (0 = forever) */
static int       g_shutdown;        /* port of DAT_006da846 */
static HANDLE    g_singleton_mutex; /* held for the whole process lifetime */

/* Name of the single-instance mutex.  Session-scoped (no Global\ prefix)
 * so concurrent runs under different WSL/desktop sessions don't collide;
 * within one session this catches stray .exes from a previous broken
 * dev-loop run. */
#define SINGLETON_MUTEX_NAME  "OpenMare-SingleInstance"

/* Default renderer DLL. Retail reads this from gl.cfg's [Renderer]
 * section; we'll port that parser in the next slice and replace this
 * hardcode. The retail GOG install ships "ddraw_Dll.dll" (Windows is
 * case-insensitive so the lowercase form matches just as well). */
#define DEFAULT_SGL_DLL  "ddraw_dll.dll"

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
static void cd_to_game_dir(void);
static int  acquire_singleton(void);
static void release_singleton(void);
static void frame_limiter(void);
static void main_loop_body(void);
static void log_line(const char *fmt, ...);

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nCmdShow)
{
    (void)hPrev; (void)nCmdShow;
    g_hInstance = hInst;

    parse_cmdline(lpCmdLine);

    /* Single-instance enforcement before any other setup.  This catches
     * the dev-loop foot-gun of accidentally leaving a stray .exe alive
     * from a previous SIGKILL'd run — without this, the second invocation
     * silently shadows the first, and you spend an hour wondering why
     * your changes didn't take effect.  See PROGRESS.md 2026-05-24 SGL. */
    if (!g_allow_multi && !acquire_singleton()) {
        return 2;
    }

    /* Auto-CD into the game directory so CWD-relative LoadLibraryA(
     * "ddraw_dll.dll") and the eventual data-file opens Just Work no
     * matter where the .exe is invoked from. Reads OPENMARE_GAME_DIR
     * from the env; the nix dev shell exports it and adds it to WSLENV
     * with the `/p` flag, so /mnt/X/... gets translated to X:\... by
     * WSL itself when the .exe is launched. We also do client-side
     * /mnt/X/... → X:\... translation as a fallback for runs that
     * don't go through `nix develop`. Skipped if --no-cd or unset. */
    if (!g_skip_cd) cd_to_game_dir();

    log_line("OpenMare starting (hide_window=%d, max_frames=%u)",
             g_hide_window, g_max_frames);

    timeBeginPeriod(1);

    if (!register_window_class()) {
        log_line("RegisterClassA failed: %lu", GetLastError());
        timeEndPeriod(1);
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

    /* Renderer DLL — runtime-resolved out of CWD, same way retail does.
     * Fail-soft: window-only skeleton still works without it. */
    if (!g_skip_sgl) {
        if (!sgl_load(DEFAULT_SGL_DLL)) {
            log_line("sgl_load failed — continuing as window-only skeleton");
        }
    }

    g_base_time_ms = timeGetTime();

    /* g_max_frames=0 means "run forever"; non-zero is the harness/smoke
     * pattern that lets us exit voluntarily so stderr flushes cleanly. */
    while (!g_shutdown && (g_max_frames == 0 || g_frame_counter < g_max_frames)) {
        main_loop_body();
    }

    log_line("OpenMare exiting after %u frames (%u ms wall)",
             g_frame_counter, g_total_ms);

    sgl_unload();
    timeEndPeriod(1);
    release_singleton();
    return 0;
}

/* Acquire a session-scoped named mutex so only one openmare-*.exe runs
 * at a time.  On failure (i.e. another instance is alive), print a loud,
 * actionable error and return 0 — the caller exits.  This is gated by
 * --allow-multi, which is the escape hatch for the rare case of running
 * two instances on purpose. */
static int acquire_singleton(void)
{
    g_singleton_mutex = CreateMutexA(NULL, TRUE, SINGLETON_MUTEX_NAME);
    DWORD err = GetLastError();
    if (!g_singleton_mutex) {
        log_line("FATAL: CreateMutexA(\"%s\") failed: %lu",
                 SINGLETON_MUTEX_NAME, err);
        return 0;
    }
    if (err == ERROR_ALREADY_EXISTS) {
        log_line("FATAL: another OpenMare instance is already running.");
        log_line("  mutex \"%s\" is held — usually a stray .exe from a",
                 SINGLETON_MUTEX_NAME);
        log_line("  previous broken dev-loop run (SIGKILL leaves Windows");
        log_line("  processes orphaned via WSLInterop).");
        log_line("  find it:   tasklist.exe /v | grep -i openmare");
        log_line("  kill it:   taskkill.exe /F /IM openmare-debug.exe");
        log_line("             taskkill.exe /F /IM openmare.exe");
        log_line("             taskkill.exe /F /PID <pid>");
        log_line("  override:  pass --allow-multi (only if you really want");
        log_line("             two copies running at once).");
        CloseHandle(g_singleton_mutex);
        g_singleton_mutex = NULL;
        return 0;
    }
    return 1;
}

static void release_singleton(void)
{
    if (g_singleton_mutex) {
        ReleaseMutex(g_singleton_mutex);
        CloseHandle(g_singleton_mutex);
        g_singleton_mutex = NULL;
    }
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

/* Translate a possibly-WSL-style path (/mnt/X/...) into a Windows-style
 * path (X:\...) in-place into `out` (size `out_sz`). If `src` already
 * looks Windows-style (no leading `/mnt/`), it's copied verbatim. */
static void translate_wsl_path(const char *src, char *out, size_t out_sz)
{
    if (out_sz == 0) return;
    if (strncmp(src, "/mnt/", 5) == 0 && src[5] && src[6] == '/') {
        char drive = (char)toupper((unsigned char)src[5]);
        snprintf(out, out_sz, "%c:\\%s", drive, src + 7);
        for (char *p = out; *p; ++p) if (*p == '/') *p = '\\';
    } else {
        snprintf(out, out_sz, "%s", src);
    }
}

/* Read OPENMARE_GAME_DIR, translate WSL → Windows, SetCurrentDirectoryA.
 * Quiet no-op if env var is unset. Logs failure but doesn't fatal —
 * caller may still be running from a path where SGL load works. */
static void cd_to_game_dir(void)
{
    const char *env = getenv("OPENMARE_GAME_DIR");
    if (!env || !env[0]) {
        log_line("OPENMARE_GAME_DIR not set; using CWD as-is");
        return;
    }
    char winpath[MAX_PATH];
    translate_wsl_path(env, winpath, sizeof(winpath));
    if (!SetCurrentDirectoryA(winpath)) {
        log_line("SetCurrentDirectoryA(\"%s\") failed: %lu (env was \"%s\")",
                 winpath, GetLastError(), env);
        return;
    }
    log_line("cwd → \"%s\"", winpath);
}

static void parse_cmdline(LPSTR lpCmdLine)
{
    if (!lpCmdLine) return;

    if (strstr(lpCmdLine, "--help") || strstr(lpCmdLine, "-h ")) {
        MessageBoxA(NULL,
            "OpenMare\n\n"
            "Flags:\n"
            "  --hide-window     Don't ShowWindow (harness mode).\n"
            "  --no-sgl          Skip LoadLibraryA(ddraw_dll.dll).\n"
            "  --no-cd           Skip auto-cd to OPENMARE_GAME_DIR.\n"
            "  --allow-multi     Skip the single-instance mutex check.\n"
            "  --frames N        Exit after N frames (default: run forever).\n"
            "\n"
            "By default, OpenMare reads OPENMARE_GAME_DIR from the\n"
            "environment and SetCurrentDirectoryA into it before loading\n"
            "the renderer DLL. /mnt/X/... WSL paths are translated to\n"
            "Windows X:\\... paths automatically.\n"
            "\n"
            "By default, OpenMare refuses to start if another instance is\n"
            "already running (session-scoped named mutex). This catches\n"
            "stray .exes left over from a SIGKILL'd dev-loop run.",
            "OpenMare", MB_OK | MB_ICONINFORMATION);
        ExitProcess(0);
    }
    if (strstr(lpCmdLine, "--hide-window")) g_hide_window = 1;
    if (strstr(lpCmdLine, "--no-sgl"))      g_skip_sgl    = 1;
    if (strstr(lpCmdLine, "--no-cd"))       g_skip_cd     = 1;
    if (strstr(lpCmdLine, "--allow-multi")) g_allow_multi = 1;

    const char *p = strstr(lpCmdLine, "--frames ");
    if (p) g_max_frames = (unsigned)strtoul(p + 9, NULL, 10);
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
