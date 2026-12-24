/* pace.c: how many turns the main loop makes per second.  The facts: docs/findings/frame-rate.md.
 *
 * [display] fps = 50 | 60 .. 360 | auto.  50 is the original: its own limiter runs and every hook in here passes straight through.
 *
 * The game reckons in milliseconds, so more turns do not make it faster, with four kinds of exceptions, which are the hooks below:
 *   - steps "at the next turn after N ms" come up to 20 ms late at 50 turns and only up to 7 at 144: they run on the SLICE CLOCK, the time in steps of 20 ms;
 *   - things that happen once per turn whatever the time is: only in turns that begin a slice, which are 50 a second;
 *   - "one chance in a hundred per turn": the dice are thrown in those turns only;
 *   - pixels per turn, rounded down: the rest is carried to the next turn.
 * And two things move in smaller steps than the original's: ships in a sea battle, whose rules run 25 times a second, and the town when it scrolls. */
#include "om.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif

#define FRAME_COUNT AT(uint32_t, 0x6dccec)
#define NOW   AT(uint32_t, 0x6dccf0)                    /* time of this turn */
#define DELTA AT(uint32_t, 0x6dccf4)                    /* length of the last turn */
#define TOTAL AT(uint32_t, 0x6dccf8)                    /* sum of the lengths */
#define BASE  AT(uint32_t, 0x6dccfc)                    /* timeGetTime that counts as 0; moves on during a screenshot */
#define SLICE 20
#define THIS __attribute__((thiscall))

static int g_hz = 50, g_auto, g_log;
static int g_between;                                   /* this turn lies between two slices */
static uint32_t g_slice, g_slice_ms = SLICE;            /* TOTAL at the last slice; the time between the last two */

static int clamp(int hz) { return hz < 50 ? 50 : hz > 360 ? 360 : hz; }
static int g_monitor = 50, g_hooked;
static void set_hz(int hz) { static int told; if (hz != g_hz && hz != told) om_log("pace: %d turns per second", told = hz); g_hz = hz; }
int  om_pace_probe(int hz) { if (g_hooked && g_auto) g_hz = clamp(hz); return g_hooked && g_auto; }     /* for a moment; 0 = the player has chosen a number */
void om_pace_set_auto(int hz) { g_monitor = clamp(hz); if (g_auto) set_hz(g_monitor); }
int om_pace_set(const char *v)
{
    if (!g_hooked) return 0;
    g_auto = !_stricmp(v, "auto");
    set_hz(g_auto ? g_monitor : clamp(atoi(v)));
    return 1;
}

/* ---- the clock.  The game's timeGetTime and Sleep are taken from its import table, so that a host with a clock of its own (tools/rhost) works too ---- */
typedef DWORD (WINAPI *clock_fn)(void);
typedef void (WINAPI *sleep_fn)(DWORD);
static DWORD ms_clock(void)      { return AT(clock_fn, 0x66a574)(); }
static void  ms_sleep(DWORD ms)  { AT(sleep_fn, 0x66a2bc)(ms); }
static HANDLE g_timer;                                  /* NULL: ms_clock and ms_sleep alone */
static LONGLONG g_qpf;
static LONGLONG qpc(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

static void clock_init(void)
{
    LARGE_INTEGER f;
    if (!_stricmp(om_get("display", "pace_clock", ""), "game")) return;
    QueryPerformanceFrequency(&f); g_qpf = f.QuadPart;
    /* the high-resolution timer (Windows 10 1803) wakes within half a millisecond; the old one keeps to the 1 ms the game has asked for */
    HANDLE (WINAPI *create)(void *, LPCWSTR, DWORD, DWORD) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateWaitableTimerExW");
    if (create) g_timer = create(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!g_timer) g_timer = CreateWaitableTimerW(NULL, FALSE, NULL);
}

/* The turns stand on a grid of exact 1/hz seconds, and the game is told the grid's time, not the moment the thread woke up: 7, 7, 7, 6 ms.. at 144.
 * Returns the program time of this turn. */
static double g_turn = SLICE;                           /* length of the turn on that grid */
int om_town_smooth;
double om_pace_period(void) { return 1000.0 / g_hz; }
double om_turn_ms(void) { return g_hooked && g_hz != 50 ? g_turn : DELTA; }
static uint32_t wait_turn(void)
{
    static double at;                                   /* the grid, in program time (ms) */
    static LONGLONG q0; static double p0;               /* qpc and program time of one moment */
    static int hz; static double last;
    double step = 1000.0 / g_hz, now, real = ms_clock() - BASE;
    if (g_timer) {
        now = p0 + (double)(qpc() - q0) * 1000.0 / g_qpf;
        if (fabs(now - real) > 2.5) { q0 = qpc(); p0 = now = real; at = 0; }    /* start, screenshot (BASE moved), standby, or the clocks have drifted apart */
    } else now = real;
    if (hz != g_hz || at < now - 4 * step - 20 || at > now + step) { hz = g_hz; at = now; }     /* far off: a new grid from here */
    at += step;
    g_turn = max(at, now) - last; last = max(at, now);
    if (g_turn < 0 || g_turn > 250) g_turn = step;
    if (at > now) {
        double ms = at - now;
        if (g_timer) {
            LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(ms * 10000);
            if (due.QuadPart && SetWaitableTimer(g_timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(g_timer, 100);
        } else if (floor(at) > now) ms_sleep((DWORD)(floor(at) - now));
        return (uint32_t)floor(at);
    }
    SwitchToThread();                                   /* late: no sleep, the grid stays, so that a short hitch is made up for */
    return (uint32_t)floor(now);
}

static LONGLONG g_woke; static double g_work, g_work_max;   /* pace_log: ticks from the end of one wait to the beginning of the next */
static void tell(uint32_t ms)                           /* [display] pace_log = on: what the pace really is, every 10 seconds */
{
    static int n, slices, longest; static uint32_t from, hist[5]; static double sum, sq; static LONGLONG last;
    LARGE_INTEGER f; QueryPerformanceFrequency(&f);
    LONGLONG t = qpc();
    double real = last ? (double)(t - last) * 1000 / f.QuadPart : 0, want = 1000.0 / g_hz;
    last = t;
    if (!n) from = NOW;
    n++; slices += !g_between; sum += real; sq += (real - want) * (real - want); if (real > longest) longest = (int)real;
    hist[ms < 5 ? 0 : ms < 6 ? 1 : ms < 8 ? 2 : ms < 16 ? 3 : 4]++;
    if (NOW - from < 10000) return;
    om_log("pace: %d turns in %u ms of the game, %.0f real; %d slices; off the grid by %.2f ms rms, longest %d; work %.2f ms a turn, most %.1f; game ms < 5: %u, 5: %u, 6-7: %u, 8-15: %u, more: %u",
           n, NOW - from, sum, slices, sqrt(sq / n), longest, g_work * 1000 / f.QuadPart / n, g_work_max * 1000 / f.QuadPart, hist[0], hist[1], hist[2], hist[3], hist[4]);
    n = slices = longest = 0; sum = sq = g_work = g_work_max = 0; memset(hist, 0, sizeof hist);
}

/* frame_limiter@0x4bd180: waits for the next turn and sets the clocks */
static uint32_t (WINAPI *real_limiter)(void);
static uint32_t WINAPI my_limiter(void)
{
    uint32_t ms;
    if (g_hz == 50) {
        ms = real_limiter();
        g_between = 0; g_slice = TOTAL; g_slice_ms = ms;
    } else {
        FRAME_COUNT++;
        if (g_log && g_woke) { double w = (double)(qpc() - g_woke); g_work += w; g_work_max = max(g_work_max, w); }
        uint32_t now = wait_turn();
        if (g_log) g_woke = qpc();
        if ((int32_t)(now - NOW) < 1) now = NOW + 1;    /* never back and never 0, as in the original */
        ms = now - NOW;
        NOW = now; DELTA = ms; TOTAL += ms;
        uint32_t since = TOTAL - g_slice;
        g_between = since < SLICE;
        if (!g_between) { g_slice_ms = since < 2 * SLICE ? SLICE : since; g_slice += g_slice_ms; }
    }
    if (g_log) tell(ms);
    return ms;
}

/* ---- the slice clock: functions that step "when N ms have passed" see the time of the last slice, and so keep the original's beat ---- */
typedef struct { uint32_t total, now, delta; } clocks;
static clocks slice_in(void)
{
    clocks c = { TOTAL, NOW, DELTA };
    uint32_t back = TOTAL - g_slice;
    TOTAL -= back; NOW -= back; DELTA = g_slice_ms;
    return c;
}
static void slice_out(clocks c) { TOTAL = c.total; NOW = c.now; DELTA = c.delta; }

#define ON_SLICE_CLOCK(R, name, PAR, ARG) \
    static R (THIS *real_##name) PAR; \
    static R THIS my_##name PAR { clocks c = slice_in(); R r = real_##name ARG; slice_out(c); return r; }
#define ONCE_PER_SLICE(name) \
    static void (THIS *real_##name)(void *); \
    static void THIS my_##name(void *o) { if (g_between) return; clocks c = slice_in(); real_##name(o); slice_out(c); }

ON_SLICE_CLOCK(int, creature_anim, (void *o, int a, int b, int c4), (o, a, b, c4))      /* steps of people, animals, smoke */
ON_SLICE_CLOCK(int, tiles,         (void *o), (o))                      /* buildings, trees, building sites */
ON_SLICE_CLOCK(int, flag,          (void *o), (o))
ON_SLICE_CLOCK(int, sign,          (void *o), (o))
ON_SLICE_CLOCK(int, interior,      (void *o, int a, int b, int c4), (o, a, b, c4))      /* bath house, tavern */
ON_SLICE_CLOCK(int, waves,         (void *o), (o))                      /* sea map */
ON_SLICE_CLOCK(int, clouds,        (void *o), (o))
ON_SLICE_CLOCK(int, storms,        (void *o), (o))
ON_SLICE_CLOCK(int, button,        (void *o), (o))                      /* a button held down fires again and again */
ONCE_PER_SLICE(anim_button)                                             /* without a period of its own it steps once per turn */
ONCE_PER_SLICE(scrollbar)                                               /* its countdown starts anew at each step and drops the rest */

/* sprite_cliff_scroll_surf@0x581890 (cdecl): the surf's steps */
static int (*real_surf)(int, int);
static int my_surf(int dx, int dy) { clocks c = slice_in(); int r = real_surf(dx, dy); slice_out(c); return r; }

/* ---- the dice: `rand() / 32768.0 > 0.99` once per turn starts a figure in a town's rooms or an animal at sea.  The return addresses of those calls;
 *      between two slices they get 0.5, which fails each of these tests, and the generator is left alone ---- */
static const uint32_t g_dice[] = {
    0x4581ec, 0x4585ec, 0x458870, 0x458b65,             /* ui_nav_map_tick_animals: < 0.01, > 0.9, > 0.9, < 0.01 */
    0x5a07a5,                                           /* bath house: > 0.995 */
    0x5a3062, 0x5a30c9,                                 /* money lender: > 0.99, as all that follow unless noted */
    0x5a3e08, 0x5a3e77, 0x5a3ee6, 0x5a3f55,             /* guild */
    0x5a4cce, 0x5a4d32,                                 /* office */
    0x5a6a35, 0x5a6a83, 0x5a6ad1, 0x5a6b6b, 0x5a6bd5, 0x5a6c5e, 0x5a6ce0, 0x5a6d4c,     /* tavern; the 5th > 0.995, the last > 0.9 */
    0x5a94ff, 0x5a9566, 0x5a95cf, 0x5a961d,             /* town hall; the 3rd > 0.5 */
    0x5acdd1, 0x5ace3a, 0x5acea3,                       /* market hall */
};
static int (*real_rand)(void);
static int my_rand(void)
{
    if (g_between) {
        uint32_t from = (uint32_t)(uintptr_t)__builtin_return_address(0);
        if (from >= 0x4581ec && from <= 0x5acea3)
            for (unsigned i = 0; i < sizeof g_dice / sizeof *g_dice; i++) if (g_dice[i] == from) return 16384;
    }
    return real_rand();
}

/* ---- ui_nav_map_tick@0x44dce0: the sea map scrolls by (int)(ms / 1500.0 * 2400) pixels a turn (1800 up and down).  The part behind the point is lost: nothing at
 *      20 ms, 2 % (up and down 5) at 144 turns, 5 % (13) at 240.  So it is given a time that makes the whole pixels which are due ---- */
static void (THIS *real_sea)(uint8_t *);
static void THIS my_sea(uint8_t *o)
{
    uint32_t *last = (uint32_t *)(o + 10508); int32_t *div = (int32_t *)(o + 10520);
    static double due; static int grid = 2400;          /* scrolling still to be done; its smallest step: a pixel across, or one up and down */
    uint32_t ms = NOW - *last, was = *last;
    int d = *div;
    if (g_hz == 50 || !ms || ms > 100 || d <= 0) { real_sea(o); return; }
    due += (double)ms / d;
    double k = floor(due * grid + 1e-6), u = (k + 0.1) / grid;
    due -= k / grid;
    int16_t x = *(int16_t *)(o + 10724), y = *(int16_t *)(o + 10726);
    uint32_t fed = NOW - (uint32_t)(u * 1000000);
    *last = fed; *div = 1000000;
    real_sea(o);
    *div = d;
    if (*last == fed) *last = was;
    int dx = x != *(int16_t *)(o + 10724), dy = y != *(int16_t *)(o + 10726);
    if (dx || dy) grid = dx && dy ? 600 : dx ? 2400 : 1800;     /* slantwise: 4 pixels by 3, the smallest step that is whole both ways */
}

/* ---- a sea battle runs at 25 ticks a second.  A ship is drawn between its last two places, up to one tick (40 ms) behind its real one; the rules never see it ---- */
static int (THIS *real_unit)(uint8_t *);
static int THIS my_unit(uint8_t *u)
{
    static struct { uint8_t *u; int32_t x, y, px, py; uint32_t at, seen; } s[64], *p;
    if (g_hz == 50 || AT(uint8_t, 0x6e59cc) == 0xff) return real_unit(u);  /* no battle on screen: the harbour view does this itself */
    int32_t *x = (int32_t *)(u + 8), *y = (int32_t *)(u + 12), rx = *x, ry = *y;
    p = &s[0];
    for (int i = 0; i < 64; i++) { if (s[i].u == u) { p = &s[i]; break; } if (s[i].seen < p->seen) p = &s[i]; }
    if (p->u != u || TOTAL - p->seen > 200) { p->u = u; p->x = p->px = rx; p->y = p->py = ry; p->at = TOTAL; }
    double f = (TOTAL - p->at) / 40.0; if (f > 1) f = 1;
    if (rx != p->x || ry != p->y) {                     /* a new tick: on from where the ship is drawn now */
        p->px += (int32_t)((p->x - p->px) * f); p->py += (int32_t)((p->y - p->py) * f);
        p->x = rx; p->y = ry; p->at = TOTAL; f = 0;
        if (abs((rx >> 16) - (p->px >> 16)) > 64 || abs((ry >> 16) - (p->py >> 16)) > 64) { p->px = rx; p->py = ry; }   /* a jump is a jump */
    }
    p->seen = TOTAL;
    *x = p->px + (int32_t)((rx - p->px) * f); *y = p->py + (int32_t)((ry - p->py) * f);
    int32_t gx = *x, gy = *y;
    int r = real_unit(u);
    if (*x == gx) *x = rx;
    if (*y == gy) *y = ry;
    return r;
}

/* ---- the town scrolls by whole tiles, 68 x 42 pixels every 25 ms, as two steps of a tile each in one turn (town_view_tick@0x58b7f0 counts one too many).  The second
 *      is made 12 ms later: 80 small steps a second instead of 40 big ones, over the same way ---- */
static uint32_t (THIS *real_step)(int32_t *, int);
static void (THIS *real_town)(int32_t *);
static struct { int in, n, did[4]; int8_t dir[4]; int32_t col, row; uint32_t due; } g_later;
static uint32_t THIS my_step(int32_t *o, int dir)
{
    int8_t d = (int8_t)dir;
    if (g_later.in && !om_town_smooth) {
        int i = (uint8_t)d >> 6;
        if (g_later.did[i]++ == 1 && g_later.n < 4) { g_later.dir[g_later.n++] = d; return 0; }     /* the same way again in this turn */
    }
    return real_step(o, dir);
}
static void THIS my_town(int32_t *o)
{
    if (om_town_smooth) { g_later.n = 0; real_town(o); return; }
    int32_t *row = o + 12688, *col = o + 12689;
    if (g_later.n && (g_hz == 50 || TOTAL >= g_later.due || (uint32_t)o[313] <= TOTAL)) {           /* due, or the next pair comes now */
        int n = g_later.n; g_later.n = 0;
        if (*row == g_later.row && *col == g_later.col) for (int i = 0; i < n; i++) real_step(o, g_later.dir[i]);   /* else something else has moved the view */
    }
    memset(g_later.did, 0, sizeof g_later.did);
    int had = g_later.n;
    g_later.in = g_hz != 50 && !had;
    real_town(o);
    g_later.in = 0;
    if (g_later.n > had) { g_later.row = *row; g_later.col = *col; g_later.due = TOTAL + 12; }
}

void om_pace_init(void)
{
    const char *v = om_get("display", "fps", "auto");
    g_auto = !_stricmp(v, "auto");
    if (!g_auto) g_hz = clamp(atoi(v));
    g_log = om_get_int("display", "pace_log", 0);
    if (!g_auto && g_hz == 50) { om_log("pace: the original's 50 turns per second"); if (!g_log) return; }
    clock_init();
    static const struct { uint32_t va; void *fn, **real; } H[] = {
#define H1(va, n) { va, (void *)my_##n, (void **)&real_##n }
        H1(0x4bd180, limiter), H1(0x557340, creature_anim), H1(0x592000, tiles), H1(0x568ea0, flag), H1(0x57feb0, sign), H1(0x46b530, interior),
        H1(0x44b630, waves), H1(0x44b970, clouds), H1(0x459380, storms), H1(0x4c78b0, button), H1(0x4af600, anim_button), H1(0x4b9dd0, scrollbar),
        H1(0x581890, surf), H1(0x639c03, rand), H1(0x44dce0, sea), H1(0x62018b, unit),
        H1(0x58e440, step), H1(0x58b7f0, town),
    };
    int n = 0;
    g_hooked = 1;
    for (unsigned i = 0; i < sizeof H / sizeof *H; i++) n += om_hook(H[i].va, H[i].fn, H[i].real);
    om_log("pace: %s%d turns per second, %s, %d hooks", g_auto ? "auto, now " : "", g_hz, g_timer ? "exact timer" : "the game's clock", n);
}
