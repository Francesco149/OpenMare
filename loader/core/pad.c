/* pad.c: a gamepad by XInput (Xbox pads on Windows; under Proton the one that Steam makes of the Steam Deck's controls when its layout is a gamepad's), and
 * keys and mouse buttons pressed for the player: with SendInput, so that the game, its films and the other mods see them as they see his own. */
#include "om.h"
#include <xinput.h>
#include <math.h>

static DWORD (WINAPI *get_state)(DWORD, XINPUT_STATE *);
static volatile LONG g_slot = -1;
static HANDLE g_thread, g_end;

/* To ask for a pad that is not there takes Windows milliseconds, and Wine's first answer half a second: a thread looks for one, the game's thread only reads the one that was found */
static DWORD WINAPI look(void *u)
{
    static const char *const dll[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    (void)u;
    for (int i = 0; i < 3 && !get_state; i++) {
        HMODULE m = LoadLibraryA(dll[i]);
        if (m) *(void **)&get_state = (void *)GetProcAddress(m, "XInputGetState");
    }
    if (!get_state) { om_log("gamepad: this system has no XInput"); return 0; }
    do for (int i = 0; i < 4 && g_slot < 0; i++) {
        XINPUT_STATE s;
        if (!get_state(i, &s)) { om_log("gamepad: number %d", i + 1); InterlockedExchange(&g_slot, i); }
    } while (WaitForSingleObject(g_end, 2000) == WAIT_TIMEOUT);
    return 0;
}
void om_pad_stop(void)                                  /* before the process ends: a thread killed in the middle of LoadLibrary can keep it from ending */
{
    if (!g_thread) return;
    SetEvent(g_end);
    WaitForSingleObject(g_thread, 3000);
}
int om_pad(XINPUT_GAMEPAD *p)                           /* the game's thread; -1 = none, else its number */
{
    XINPUT_STATE s;
    if (!g_thread) g_end = CreateEventA(NULL, TRUE, FALSE, NULL), g_thread = CreateThread(NULL, 0, look, NULL, 0, NULL);
    const LONG i = g_slot;
    if (i < 0) return -1;
    if (get_state(i, &s)) { om_log("gamepad: number %ld is gone", i + 1); InterlockedExchange(&g_slot, -1); return -1; }
    *p = s.Gamepad;
    return i;
}

void om_press(int key, int down)                        /* 1, 2, 4: the mouse's buttons */
{
    INPUT in = { 0 };
    if (key == VK_LBUTTON || key == VK_RBUTTON || key == VK_MBUTTON) {
        if (GetSystemMetrics(SM_SWAPBUTTON) && key != VK_MBUTTON) key = 3 - key;                /* SendInput means the button of the hand, the game gets the swapped one */
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = key == VK_LBUTTON ? down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP : key == VK_RBUTTON ? down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP : down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
    } else {
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = key; in.ki.wScan = MapVirtualKeyA(key, 0);
        in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | ((key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    SendInput(1, &in, sizeof in);
}
void om_wheel(int notches)
{
    INPUT in = { .type = INPUT_MOUSE };
    in.mi.dwFlags = MOUSEEVENTF_WHEEL; in.mi.mouseData = (DWORD)(notches * WHEEL_DELTA);
    SendInput(1, &in, sizeof in);
}
void om_nudge(double dx, double dy)                     /* the pointer, by pixels of the screen; fractions are kept for the next time */
{
    static double x, y; POINT p;
    x += dx; y += dy;
    const int a = (int)x, b = (int)y;
    if ((!a && !b) || !GetCursorPos(&p)) return;
    x -= a; y -= b;
    SetCursorPos(p.x + a, p.y + b);
}
