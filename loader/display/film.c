/* film.c: the films (intro, and the one for a new Alderman).
 *
 * The game starts binkplay.exe and waits for it.  binkplay is told to switch the monitor to 640x480, which leaves a small picture in a corner or a wrecked
 * desktop today.  Here it gets a window without a border exactly where the film belongs, above our window, which is black meanwhile; each film is a
 * process of its own, and any key, click or button of a gamepad ends it (Esc, B, Start: all of them).  Whatever goes wrong with the player, the game goes on. */
#include "display.h"
#include <xinput.h>
#include <stdio.h>

static HWND g_player;
static BOOL CALLBACK find_player(HWND h, LPARAM pid) { DWORD p; GetWindowThreadProcessId(h, &p); if (p != (DWORD)pid || !IsWindowVisible(h)) return TRUE; g_player = h; return FALSE; }

static int pressed(int start)                           /* 0 nothing, 1 a key or button, 2 Esc; only what goes down after the start counts */
{
    static uint8_t was[256]; int r = 0;
    for (int k = 1; k < 255; k++) {
        int now = GetAsyncKeyState(k) < 0, up = !was[k];
        was[k] = now;
        if (start || !now || !up || k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU || k == VK_TAB || (k >= VK_LWIN && k <= VK_APPS) || (k >= VK_LSHIFT && k <= VK_LAUNCH_APP2) || k == VK_SNAPSHOT) continue;
        r = max(r, k == VK_ESCAPE ? 2 : 1);
    }
    static WORD pad; XINPUT_GAMEPAD g = { 0 };
    om_pad(&g);
    if (!start && (g.wButtons & ~pad)) r = max(r, g.wButtons & (XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_START) ? 2 : 1);
    pad = g.wButtons;
    return r;
}

static int play(const char *player, const char *film, PROCESS_INFORMATION *pi)          /* 0 = did not start, 1 = seen or skipped, 2 = no more of them */
{
    char cmd[1024], old[256]; uint32_t head[7] = { 0 }; DWORD n = 0;
    HANDLE f = CreateFileA(film, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) { ReadFile(f, head, sizeof head, &n, NULL); CloseHandle(f); }
    if (n != sizeof head || (head[0] & 0xffffff) != 0x4b4942 || !head[5] || !head[6] || head[5] > 8192 || head[6] > 8192) { om_log("film: %s is not one", film); return 0; }
    RECT c; POINT o = { 0, 0 };
    GetClientRect(dp.hwnd, &c);
    ClientToScreen(dp.hwnd, &o);
    int keep = dp.filter;
    dp.filter = SHARP;                                  /* films fill the window whatever the filter is */
    RECT v = dp_view(c.right, c.bottom, head[5], head[6]);
    dp.filter = keep;
    /* b2: through GDI; k: read without a thread, as the game has it; c: no pointer; i2: no border; u7: no keys of its own */
    snprintf(cmd, sizeof cmd, "%s %s /b2 /k /c /z /i2 /x%ld /y%ld /w%ld /h%ld /e10000000 /u7", player, film, o.x + v.left, o.y + v.top, v.right - v.left, v.bottom - v.top);
    STARTUPINFOA si = { .cb = sizeof si };
    n = GetEnvironmentVariableA("__COMPAT_LAYER", old, sizeof old);
    SetEnvironmentVariableA("__COMPAT_LAYER", "HighDpiAware");          /* else a scaled desktop would scale its window again */
    BOOL ok = CreateProcessA(NULL, cmd, NULL, NULL, FALSE, NORMAL_PRIORITY_CLASS, NULL, NULL, &si, pi);
    SetEnvironmentVariableA("__COMPAT_LAYER", n && n < sizeof old ? old : NULL);
    if (!ok) { om_log("film: the player does not start (error %lu)", GetLastError()); return 0; }
    om_log("film: %s, %lu x %lu at %ld x %ld", film, (unsigned long)head[5], (unsigned long)head[6], v.right - v.left, v.bottom - v.top);
    int skip = 0; DWORD end = 0;
    g_player = NULL;
    pressed(1);
    while (MsgWaitForMultipleObjects(1, &pi->hProcess, FALSE, 20, QS_ALLINPUT) != WAIT_OBJECT_0) {
        MSG m;
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { PostQuitMessage((int)m.wParam); skip = 2; break; }
            DispatchMessageA(&m);
        }
        if (!g_player) { EnumWindows(find_player, pi->dwProcessId); if (g_player) SetForegroundWindow(g_player); }
        HWND front = GetForegroundWindow();
        if (g_player && front == dp.hwnd) SetForegroundWindow(g_player);       /* back from Alt+Tab: the film, not the black behind it */
        int p = pressed(0);
        if (!skip && p && (!front || front == dp.hwnd || front == g_player)) skip = p;
        if (skip && !end) { end = GetTickCount() | 1; if (g_player) PostMessageA(g_player, WM_CLOSE, 0, 0); }
        if (end && GetTickCount() - end > 400) { TerminateProcess(pi->hProcess, 0); WaitForSingleObject(pi->hProcess, 1000); break; }
    }
    return skip == 2 ? 2 : 1;
}

static BOOL WINAPI my_CreateProcessA(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES a, LPSECURITY_ATTRIBUTES b, BOOL inherit, DWORD flags, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
    char line[1024], *word[8]; int n = 0;
    if (app || !cmd || !strstr(cmd, "binkplay") || !dp.hwnd || lstrlenA(cmd) >= (int)sizeof line) return CreateProcessA(app, cmd, a, b, inherit, flags, env, dir, si, pi);
    lstrcpyA(line, cmd);                                /* PLAYER FILM .. /switches, or with the film last */
    for (char *w = strtok(line, " "); w && n < 8; w = strtok(NULL, " ")) if (*w != '/') word[n++] = w;
    dp_film = 1;
    dp_present_black(1);
    POINT was, now; RECT c;                             /* the player hides the pointer only in part: out of the way with it */
    GetCursorPos(&was);
    GetWindowRect(dp.hwnd, &c);
    SetCursorPos(c.right - 1, c.bottom - 1);
    memset(pi, 0, sizeof *pi);
    for (int i = 1, r = 1; i < n && r != 2; i++) {
        PROCESS_INFORMATION p = { 0 };
        r = play(word[0], word[i], &p);
        if (!p.hProcess) continue;
        if (pi->hProcess) { CloseHandle(pi->hProcess); CloseHandle(pi->hThread); }
        *pi = p;                                        /* the game waits for it: it is over */
    }
    dp_film = 0;
    if (GetCursorPos(&now) && now.x == c.right - 1 && now.y == c.bottom - 1) SetCursorPos(was.x, was.y);
    SetForegroundWindow(dp.hwnd);
    dp_present_black(0);
    return pi->hProcess != NULL;
}
void dp_film_init(void) { om_import_set(GetModuleHandleW(NULL), "KERNEL32.dll", "CreateProcessA", (void *)my_CreateProcessA); }
