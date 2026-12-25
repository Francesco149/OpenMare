/* host_test.c: the mod host without the game: a small program with functions to hook and a loop that stands for the game's.  tests/run.py builds and runs it. */
#include "om.h"
#include "../ui/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <process.h>
int om_town_place(int *x, int *y, int set) { (void)x; (void)y; (void)set; return 0; }     /* display/scroll.c: there is no town here */
int om_sea_place(int *x, int *y, int set) { (void)x; (void)y; (void)set; return 0; }
int om_pointer(double *x, double *y) { *x = 100.5; *y = 50.5; return 1; }
int om_point(double x, double y) { return x >= 0 && y >= 0; }
int om_town_places(om_place *to, int most, int battle, int people) { (void)to; (void)most; (void)battle; (void)people; return 0; }
int om_sea_places(om_place *to, int most) { (void)to; (void)most; return 0; }

const char *om_edition_name = "GOG";
unsigned om_frame; DWORD om_thread;
static om_fn g_fn[8]; static int g_n;
void om_on_frame(om_fn fn) { g_fn[g_n++] = fn; }

static const om_page *g_page[16]; static int g_pages;     /* stands for ui/ui.c */
void om_ui_add_page(const om_page *p) { if (g_pages < 16) g_page[g_pages++] = p; }
static void pages(void)                                 /* prints them, and turns the first number up as the screen would */
{
    for (int i = 0; i < g_pages; i++) for (int k = 0; k < g_page[i]->n; k++) {
        const om_row *r = &g_page[i]->rows[k];
        printf("row %s/%s kind %d [%s] %s = %s, %g..%g by %g, %s%s help %s\n", g_page[i]->title, r->label, r->kind, r->section, r->key, r->def, r->min, r->max, r->step,
               r->choices ? r->choices[1].name : "-", r->flags & OM_RESTART ? " restart" : "", r->help ? r->help : "-");
        if (!strcmp(r->section, "checks") && !strcmp(r->key, "speed")) { om_set(r->section, r->key, "7"); r->changed(r, "7"); }
    }
}

#define T __declspec(dllexport) __attribute__((noinline, noclone, aligned(16)))
int t_sink;
T int __cdecl t_twice(int x) { t_sink += x; return x * 2; }
T int __thiscall t_add(int *self, int a, int b) { t_sink++; return *self + a - b; }
T double __stdcall t_half(float f, double d) { t_sink++; return f / 2 + d; }
T void __cdecl t_nothing(void) { t_sink++; }
T int __stdcall t_pops(int a, int b, int c) { t_sink++; return a + b + c; }
T int __cdecl t_site(int x) { int r = t_twice(x + 1); t_sink++; return r; }
T int __cdecl t_site_pops(int x) { int r = t_pops(x, 10, 100); t_sink++; return r + t_sink * 0; }
T int __cdecl t_nested(int x) { int r = x > 0 ? t_nested(x - 1) + 1 : 0; t_sink++; return r; }
T const char *__cdecl t_name(void) { t_sink++; return "the game"; }

static unsigned __stdcall other_thread(void *u) { (void)u; int bad = 0; for (int i = 0; i < 200000; i++) bad += t_add(&i, 1, 1) != i || t_twice(i) != 2 * i; return bad; }

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 400;
    om_thread = GetCurrentThreadId();
    om_log_open(NULL); om_crash_init(); om_settings_load();
    int (*volatile twice)(int) = t_twice; int (__thiscall *volatile add)(int *, int, int) = t_add; double (__stdcall *volatile half)(float, double) = t_half;
    int (*volatile site)(int) = t_site, (*volatile site_pops)(int) = t_site_pops, (*volatile nested)(int) = t_nested; const char *(*volatile name)(void) = t_name;
    void (*volatile nothing)(void) = t_nothing;
    int hundred = 100;
    om_host_init();
    HANDLE th = NULL;
    for (int i = 0; i < frames; i++) {
        om_frame++;
        for (int k = 0; k < g_n; k++) g_fn[k]();
        om_settings_tick(0);
        if (i == 2) th = (HANDLE)_beginthreadex(NULL, 0, other_thread, NULL, 0, NULL);
        if (i == 5) { nothing(); printf("twice %d add %d half %g site %d pops %d nested %d name %s\n", twice(5), add(&hundred, 7, 2), half(3, 1), site(1), site_pops(1), nested(3), name()); }
        if (i == 8) pages();
        if (i > 20) Sleep(1);
    }
    DWORD bad = 99;
    WaitForSingleObject(th, 60000); GetExitCodeThread(th, &bad);
    printf("other thread: %lu wrong\n", bad);
    fflush(stdout);
    ExitProcess(argc > 2 ? atoi(argv[2]) : 0);
}
