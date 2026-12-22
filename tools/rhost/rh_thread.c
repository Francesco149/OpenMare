/* rh_thread.c — retail's threads as fibers on the main thread; sleeps and waits deterministic.
 *
 * Patrician 3 has ONE live worker thread: the music fade-out (0x442090, AfxBeginThread from
 * 0x4429d0 — the load-game / new-game / mission-load paths). It busy-polls timeGetTime for
 * 5000 ms ramping AIL_set_stream_volume down, then pauses + closes the stream and clears the
 * music object's stream / thread fields (+0x08, +0x120). With a real thread, WHEN those fields
 * clear relative to the main thread's frames is OS scheduling. (The network threads 0x54a980 /
 * 0x54b230 run only in multiplayer; the SGL's thread code is dead MFC. VTO.dll's MFC thread 0x10003c64
 * does run in play: rh-trade-1 starts one at f37789 that lives ~86 frames.)
 *
 * Here CreateThread makes a Win32 FIBER. The VC6 CRT (_getptd: errno, the rand seed) and MFC
 * (_AFX_THREAD_STATE) keep per-thread state in TLS, which fibers share — so every TLS index a
 * retail module TlsAlloc()s is swapped on each fiber switch (each fiber starts with all NULL,
 * like a fresh thread). The schedule is a pure function of the main thread's progress:
 *   - main's Sleep(ms): the virtual clock advances by ms, then every runnable fiber runs once
 *     (until it yields) — the limiter 0x4bd180 sleeps once per frame;
 *   - a fiber yields on Sleep, on SuspendThread(itself), on a wait for an unsignaled object, on
 *     ExitThread (dead), and when it reads the clock twice without time passing (a spin);
 *   - main's WaitForSingleObject on an unsignaled object runs the fibers until it signals
 *     (MFC's CWinThread::CreateThread waits for its new thread's startup event 0x65444b).
 * Fake thread ids: main 0x1000, fibers 0x1001.. (the CRT stores them in its per-thread data).
 * --no-fiber: real threads (nondeterministic; for comparison). */
#include "rhost.h"

#define MAXTLS 64
typedef struct {
    HANDLE ev;                     /* the real handle retail gets (manual-reset event, set on exit) */
    LPVOID fiber;
    LPTHREAD_START_ROUTINE fn; LPVOID arg;
    int suspend, dead;
    DWORD code, tid;
    uint32_t runs, yields, last_t;
    void *tls[MAXTLS];
} rthread_t;
/* every thread ever created keeps its slot (its event handle must stay unique, see rh_thread_owns); a popup's
 * event video starts one, so a long game makes dozens (rd-year-1: the 9th killed the run at the old cap of 8) */
#define MAXT 256
static rthread_t g_th[MAXT]; static int g_nth;
static rthread_t g_main;           /* the main thread's TLS values while a fiber runs */
static LPVOID g_main_fiber;
static rthread_t *g_cur;           /* the retail fiber running now, NULL = main */
static DWORD g_tls_idx[MAXTLS]; static int g_ntls;
static long g_sleeps_main, g_sleeps_fiber, g_waits_run;
static uint32_t g_calls_since_sleep;

int rh_in_fiber(void) { return g_cur != NULL; }

static rthread_t *find(HANDLE h)
{
    for (int i = 0; i < g_nth; i++) if (g_th[i].ev == h) return &g_th[i];
    return NULL;
}
/* a fiber is known by its REAL event handle, so that value must never be reused: retail's CloseHandle of a
 * thread handle retires only the fake (rh_handles.c), the event stays open for the run. (Closing it let the
 * kernel hand the same value to MFC's next CreateEvent — the startup event CWinThread::CreateThread waits on —
 * find() then took it for the dead music fiber, the wait returned at once, and VTO.dll's new thread ran later
 * on a dead stack frame: AV in _AfxThreadEntry, rh-trade-1 f37790, depending on the process's handle history.) */
int rh_thread_owns(HANDLE real) { return find(real) != NULL; }
static void tls_out(rthread_t *t) { for (int i = 0; i < g_ntls; i++) t->tls[i] = TlsGetValue(g_tls_idx[i]); }
static void tls_in(rthread_t *t) { for (int i = 0; i < g_ntls; i++) TlsSetValue(g_tls_idx[i], t->tls[i]); }

static void yield(void)
{
    rthread_t *t = g_cur;
    if (g_shx_phase) rh_shx_effect("a worker's yield");
    t->yields++;
    tls_out(t); tls_in(&g_main);
    g_cur = NULL;
    SwitchToFiber(g_main_fiber);
}
static void run(rthread_t *t)
{
    if (t->dead || t->suspend > 0 || g_cur) return;
    tls_out(&g_main); tls_in(t);
    g_cur = t;
    t->runs++;
    SwitchToFiber(t->fiber);
    g_cur = NULL;               /* tls_in(&g_main) was done by the fiber's yield / exit */
}
static void run_all(void) { for (int i = 0; i < g_nth; i++) run(&g_th[i]); }

static VOID WINAPI my_ExitThread(DWORD code);
static VOID CALLBACK fiber_entry(LPVOID p)
{
    rthread_t *t = p;
    if (O.log_thread) rh_log("thread: fiber %lx starts fn %p (frame %u)\n", (unsigned long)t->tid, (void *)t->fn, g_frame);
    my_ExitThread(t->fn(t->arg));
}

/* a dead fiber's stack (1 MB reserved each) is freed from the main fiber: 256 of them would not fit */
static void reap(void)
{
    for (int i = 0; i < g_nth; i++)
        if (g_th[i].dead && g_th[i].fiber && &g_th[i] != g_cur) { DeleteFiber(g_th[i].fiber); g_th[i].fiber = NULL; }
}
static HANDLE WINAPI my_CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD fl, LPDWORD tid)
{
    (void)sa;
    if (!g_cur) reap();
    if (g_nth >= MAXT) rh_fatal("rh_thread: more than %d retail threads", MAXT);
    if (!g_main_fiber) {
        g_main_fiber = ConvertThreadToFiber(NULL);
        if (!g_main_fiber) g_main_fiber = GetCurrentFiber();
    }
    rthread_t *t = &g_th[g_nth++];
    memset(t, 0, sizeof *t);
    t->fn = fn; t->arg = arg;
    t->tid = 0x1000u + (DWORD)g_nth;
    t->suspend = (fl & CREATE_SUSPENDED) ? 1 : 0;
    t->ev = CreateEventA(NULL, TRUE, FALSE, NULL);
    t->fiber = CreateFiber(stack ? stack : 0x100000, fiber_entry, t);
    if (!t->fiber) rh_fatal("rh_thread: CreateFiber failed (%lu)", GetLastError());
    if (tid) *tid = t->tid;
    rh_log("thread: CreateThread(fn %p, arg %p, flags %lx) -> fiber %lx (frame %u)\n", (void *)fn, arg, (unsigned long)fl, (unsigned long)t->tid, g_frame);
    return t->ev;
}
/* the shadow rewinds the threads a shadowed call created with memory (rh_state.c rh_shadow_ex): the retail phase's
 * fibers are dropped (their objects were rolled back), so the port phase's CreateThread gets the same slot + tid
 * instead of a second fiber on the same object (rd-alderman-powers f9873: a letter's VTO.dll video thread twice —
 * the survivor ran on a freed object, AV f10195). Their events stay open (rh_thread_owns: never reused). */
int rh_thread_mark(void) { return g_nth; }
void rh_thread_rewind(int n)
{
    if (g_cur || n > g_nth) return;
    for (int i = n; i < g_nth; i++) {
        if (g_th[i].fiber) DeleteFiber(g_th[i].fiber);
        g_th[i].fiber = NULL; g_th[i].dead = 1; g_th[i].ev = NULL;
    }
    if (n < g_nth) rh_log("thread: shadow rewind drops %d fiber(s) (frame %u)\n", g_nth - n, g_frame);
    g_nth = n;
}
static VOID WINAPI my_ExitThread(DWORD code)
{
    rthread_t *t = g_cur;
    if (!t) { rh_log("thread: main ExitThread(%lu) at frame %u\n", (unsigned long)code, g_frame); rh_finish("game-exit"); }
    t->dead = 1; t->code = code;
    SetEvent(t->ev);
    rh_log("thread: fiber %lx exits (%lu) at frame %u\n", (unsigned long)t->tid, (unsigned long)code, g_frame);
    tls_out(t); tls_in(&g_main);
    g_cur = NULL;
    SwitchToFiber(g_main_fiber);
    rh_fatal("rh_thread: a dead fiber was resumed");
}
static DWORD WINAPI my_SuspendThread(HANDLE h)
{
    rthread_t *t = find(h);
    if (!t) return SuspendThread(h);
    DWORD prev = (DWORD)t->suspend++;
    if (g_cur == t) yield();
    return prev;
}
static DWORD WINAPI my_ResumeThread(HANDLE h)
{
    rthread_t *t = find(h);
    if (!t) return ResumeThread(h);
    DWORD prev = (DWORD)t->suspend;
    if (t->suspend > 0) t->suspend--;
    return prev;
}
static BOOL WINAPI my_TerminateThread(HANDLE h, DWORD code)
{
    rthread_t *t = find(h);
    if (!t) return TerminateThread(h, code);
    t->dead = 1; t->code = code; SetEvent(t->ev);
    return TRUE;
}
static BOOL WINAPI my_GetExitCodeThread(HANDLE h, LPDWORD c)
{
    rthread_t *t = find(h);
    if (!t) return GetExitCodeThread(h, c);
    *c = t->dead ? t->code : STILL_ACTIVE;
    return TRUE;
}
static int signaled(HANDLE h)
{
    rthread_t *t = find(h);
    if (t) return t->dead;
    return WaitForSingleObject(h, 0) == WAIT_OBJECT_0;
}
static DWORD WINAPI my_WaitForSingleObject(HANDLE h, DWORD ms)
{
    if (g_cur) {                                   /* a fiber waits: yield until it signals */
        while (!signaled(h)) {
            if (ms != INFINITE) { yield(); return signaled(h) ? WAIT_OBJECT_0 : WAIT_TIMEOUT; }
            yield();
        }
        return WAIT_OBJECT_0;
    }
    for (int round = 0; round < 100000; round++) {   /* main: the fibers run until it signals */
        if (signaled(h)) return WAIT_OBJECT_0;
        int any = 0;
        for (int i = 0; i < g_nth; i++) if (!g_th[i].dead && g_th[i].suspend <= 0) { run(&g_th[i]); any = 1; }
        g_waits_run++;
        if (!any) break;
    }
    if (signaled(h)) return WAIT_OBJECT_0;
    if (ms == INFINITE) rh_fatal("rh_thread: main waits forever on %p (no runnable fiber can signal it)", (void *)h);
    return WAIT_TIMEOUT;
}
static BOOL WINAPI my_SetThreadPriority(HANDLE h, int p) { return find(h) ? TRUE : SetThreadPriority(h, p); }
static int WINAPI my_GetThreadPriority(HANDLE h) { return find(h) ? THREAD_PRIORITY_NORMAL : GetThreadPriority(h); }
static DWORD WINAPI my_GetCurrentThreadId(void) { return g_cur ? g_cur->tid : 0x1000u; }
/* the fixed ids are retail's view; APIs that take a thread id get the real one (every fiber runs on
 * the main OS thread): MFC's AfxHookWindowCreate SetWindowsHookEx(WH_CBT, .., GetCurrentThreadId()) */
DWORD rh_real_tid(DWORD t) { return (t == 0x1000u || (t > 0x1000u && t <= 0x1000u + MAXT)) ? GetCurrentThreadId() : t; }
#define real_tid rh_real_tid
static HHOOK WINAPI my_SetWindowsHookExA(int id, HOOKPROC fn, HINSTANCE mod, DWORD tid)
{
    HHOOK h = SetWindowsHookExA(id, (HOOKPROC)rh_scrub_reverse((void *)fn), mod, real_tid(tid));   /* MFC's hooks: retail stack */
    rh_handle_note((uint32_t)(uintptr_t)h);   /* MFC keeps it in its thread state (AfxInitThread 0x65435c) */
    return h;
}
static BOOL WINAPI my_PostThreadMessageA(DWORD tid, UINT m, WPARAM w, LPARAM l) { return PostThreadMessageA(real_tid(tid), m, w, l); }
static DWORD WINAPI my_GetCurrentProcessId(void) { return 0x2000u; }

static DWORD WINAPI my_TlsAlloc(void)
{
    DWORD i = TlsAlloc();
    if (i != TLS_OUT_OF_INDEXES) {
        if (g_ntls == MAXTLS) rh_fatal("rh_thread: more than %d retail TLS indices", MAXTLS);
        g_tls_idx[g_ntls++] = i;
    }
    return i;
}
static BOOL WINAPI my_TlsFree(DWORD i)
{
    for (int k = 0; k < g_ntls; k++) if (g_tls_idx[k] == i) {   /* keep the slot positions of the others */
        g_tls_idx[k] = g_tls_idx[--g_ntls];
        g_main.tls[k] = g_main.tls[g_ntls];
        for (int j = 0; j < g_nth; j++) g_th[j].tls[k] = g_th[j].tls[g_ntls];
        break;
    }
    return TlsFree(i);
}

/* ---- time: Sleep is where time passes ---- */
static VOID WINAPI my_Sleep(DWORD ms)
{
    if (g_cur) { g_sleeps_fiber++; yield(); return; }
    g_sleeps_main++;
    g_calls_since_sleep = 0;
    rh_vadvance(ms);
    if (O.realtime && ms) Sleep(ms > 20 ? 20 : ms);
    run_all();
}
/* the clock read (rhost.c my_timeGetTime): a fiber reading the same time twice is spinning → yield;
 * main reading it creep_after times without a Sleep → +1 ms (a pure function of the call sequence) */
int rh_thread_on_time_query(uint32_t now)
{
    if (g_cur) {
        rthread_t *t = g_cur;
        if (t->runs && now == t->last_t) { yield(); now = rh_vnow(); }
        t->last_t = now;
        return 0;
    }
    if (++g_calls_since_sleep > O.creep_after) { rh_vadvance(1); return 1; }
    return 0;
}

void rh_thread_frame(void) { g_calls_since_sleep = 0; }

void rh_thread_report(void)
{
    for (int i = 0; i < g_nth; i++)
        rh_log("thread: fiber %lx fn %p runs=%u yields=%u suspend=%d dead=%d\n", (unsigned long)g_th[i].tid,
               (void *)g_th[i].fn, g_th[i].runs, g_th[i].yields, g_th[i].suspend, g_th[i].dead);
    rh_log("thread: sleeps main=%ld fiber=%ld waits-run=%ld tls=%d\n", g_sleeps_main, g_sleeps_fiber, g_waits_run, g_ntls);
}

void rh_thread_install(void)
{
    iat_override("TlsAlloc", my_TlsAlloc);
    iat_override("TlsFree", my_TlsFree);
    iat_override("GetCurrentThreadId", my_GetCurrentThreadId);
    iat_override("GetCurrentProcessId", my_GetCurrentProcessId);
    iat_override("SetWindowsHookExA", my_SetWindowsHookExA);
    iat_override("PostThreadMessageA", my_PostThreadMessageA);
    iat_override("Sleep", my_Sleep);
    if (O.no_fiber) return;
    iat_override("CreateThread", my_CreateThread);
    iat_override("ExitThread", my_ExitThread);
    iat_override("SuspendThread", my_SuspendThread);
    iat_override("ResumeThread", my_ResumeThread);
    iat_override("TerminateThread", my_TerminateThread);
    iat_override("GetExitCodeThread", my_GetExitCodeThread);
    iat_override("WaitForSingleObject", my_WaitForSingleObject);
    iat_override("SetThreadPriority", my_SetThreadPriority);
    iat_override("GetThreadPriority", my_GetThreadPriority);
}

/* savestates: refused while a retail fiber is alive (its stack and context live outside the tracked regions); the
 * tables are host state (a restore to before a fiber's creation forgets it; its real event stays open, unused) */
int rh_thread_busy(void)
{
    for (int i = 0; i < g_nth; i++) if (!g_th[i].dead) return 1;
    return g_cur != NULL;
}
void rh_thread_snap_register(void)
{
    rh_snap_register("thread.th", g_th, sizeof g_th); rh_snap_register("thread.nth", &g_nth, sizeof g_nth);
    rh_snap_register("thread.sleeps", &g_sleeps_main, sizeof g_sleeps_main); rh_snap_register("thread.fsleeps", &g_sleeps_fiber, sizeof g_sleeps_fiber);
    rh_snap_register("thread.waits", &g_waits_run, sizeof g_waits_run); rh_snap_register("thread.since", &g_calls_since_sleep, sizeof g_calls_since_sleep);
}
