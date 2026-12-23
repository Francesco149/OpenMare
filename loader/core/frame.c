/* frame.c: the place between two frames.
 *
 * main_loop_body@0x4b8a40 is one turn of the game's loop: messages, the 20 ms limiter, the top screen's tick, drawing.  Menus, dialogs and waiting screens
 * run the same function in loops of their own, so its entry is always between two frames, and always on the game's thread.  There the game's state is
 * consistent, and there everything of ours that touches it has to run. */
#include "om.h"

unsigned om_frame; DWORD om_thread;
static om_fn g_fn[32]; static int g_n;

static int (__attribute__((thiscall)) *real_body)(void *);
static int __attribute__((thiscall)) my_body(void *list)
{
    static int inside;                                  /* a callback that opens a dialog of the game gets here again */
    if (GetCurrentThreadId() == om_thread && !inside) {
        inside = 1;
        if (!om_frame++) om_log("the first frame");
        for (int i = 0; i < g_n; i++) g_fn[i]();
        om_settings_tick(0);
        inside = 0;
    }
    return real_body(list);
}
void om_on_frame(om_fn fn) { if (g_n < 32) g_fn[g_n++] = fn; }
void om_frame_init(void) { om_hook(0x4b8a40, (void *)my_body, (void **)&real_body); }
