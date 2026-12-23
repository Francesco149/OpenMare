/* Superseded by loader/display/scroll.c.
 * shift.c: can the town's view stand between two cells?  The original's drawing code, with the view's origin X, Y pixels further (docs/plans/gpu-renderer.md, "By the pixel on the CPU").
 *
 *   rhost --attach shift.dll         reads shift.ini beside itself:  X Y [TURN]   (0 <= X < 34, 0 <= Y < 22)
 *                                    with TURN: from that turn of the view on it moves there by a pixel a turn, as scrolling would
 *
 * A test program, not part of winmm.dll. Two kinds of code draw the view: what goes by map points subtracts the origin (+0xc650, +0xc654); what walks over the
 * cells begins at the view's own corner (+0x14, +0x18). The first gets the new origin; the second, for as long as it runs, the old origin and a view that begins
 * X, Y earlier and is as much larger, which is the same place. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "MinHook.h"

static int g_x, g_y, g_to_x, g_to_y, g_from;
static char g_dir[MAX_PATH];
typedef int (__fastcall *member)(int *view, int edx);

static void place(int *v)
{
    v[12692] = v[324] * (v[12689] + 1) - v[308] + g_x;
    v[12693] = v[325] + (v[325] + 1) * (int)((unsigned)v[12688] >> 1) - v[309] + g_y;
}
static void move(int *v, int x, int y) { v[5] -= x; v[6] -= y; v[11] += x; v[12] += y; v[12692] -= x; v[12693] -= y; }
#define CELLS(name) static member name##_was; static int __fastcall name(int *v, int edx) { move(v, g_x, g_y); const int r = name##_was(v, edx); move(v, -g_x, -g_y); return r; }
CELLS(terrain) CELLS(objects) CELLS(shadows) CELLS(grid) CELLS(animate)

typedef char (__fastcall *draw_fn)(int *view, int edx, int a, int b, int c, int d);
static draw_fn draw_was;
static char __fastcall draw(int *v, int edx, int a, int b, int c, int d) { place(v); return draw_was(v, edx, a, b, c, d); }

/* town_view_handle_mouse moves what is on the screen, the scroll buffer and the ripples by the cells scrolled since the last turn times the size of a cell. Here a
 * cell is one pixel and the place is the origin, for this one call. */
static member moved_was;
static int __fastcall moved(int *v, int edx)
{
    static int turn, last_x, last_y;
    if (g_from && ++turn > g_from && (g_x < g_to_x || g_y < g_to_y)) {
        g_x += g_x < g_to_x; g_y += g_y < g_to_y;
        int all[4] = { v[5], v[6], v[5] + v[11], v[6] + v[12] };
        ((void (__stdcall *)(int *))0x4b9650)(all);                  /* the view is to be drawn again, as in town_view_scroll_step; the call below takes out what only moves */
    }
    place(v);
    const int row = v[12688], col = v[12689], w = v[324], h = v[309];
    v[324] = v[309] = 1; v[12688] = v[12693]; v[12689] = v[12692]; v[12690] = last_y; v[12691] = last_x;
    last_x = v[12692]; last_y = v[12693];
    const int r = moved_was(v, edx);
    v[324] = w; v[309] = h; v[12688] = row; v[12689] = col;
    return r;
}

void Start(void)
{
    char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\shift.ini", g_dir);
    FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%d %d %d", &g_x, &g_y, &g_from) < 2) g_x = g_y = 0; fclose(f); }
    if (g_from) g_to_x = g_x, g_to_y = g_y, g_x = g_y = 0;
    static const struct { uint32_t va; void *fn, **was; } h[] = {
        { 0x590f30, terrain, (void **)&terrain_was }, { 0x591440, objects, (void **)&objects_was }, { 0x591c50, shadows, (void **)&shadows_was },
        { 0x590e20, grid, (void **)&grid_was }, { 0x592000, animate, (void **)&animate_was }, { 0x588880, draw, (void **)&draw_was },
        { 0x592e60, moved, (void **)&moved_was } };
    MH_Initialize();
    for (unsigned i = 0; i < sizeof h / sizeof *h; i++) if (MH_CreateHook((void *)(uintptr_t)h[i].va, h[i].fn, h[i].was) || MH_EnableHook((void *)(uintptr_t)h[i].va)) MessageBeep(0);
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) { GetModuleFileNameA(h, g_dir, MAX_PATH); *strrchr(g_dir, '\\') = 0; }
    return TRUE;
}
