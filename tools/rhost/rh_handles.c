/* rh_handles.c — deterministic kernel handle values + file-mapping addresses for retail.
 *
 * Kernel handle numbers depend on everything else the process opened first (driver/DLL
 * threads, our own host), so the values retail stores (CRT __pioinfo osfhnd for open files,
 * the archiver's file + mapping handles, event handles) differ run-to-run (openrecet
 * measurement). Every handle-RETURNING retail import yields a fake, sequence-numbered handle;
 * every handle-CONSUMING retail import translates it back. Handles retail never received from
 * us (pseudo handles, NULL, INVALID_HANDLE_VALUE) pass through unchanged.
 *
 * Views: Archiver.dll / AIM.dll map the CPR archives (p2arch0_eng.cpr is 248 MB) and keep the
 * view pointers. MapViewOfFile places a view wherever the address space has room, so the
 * pointers moved run to run; here every retail view lands at the next address of a reserved
 * window VIEW_LO..VIEW_HI (a bump pointer: a pure function of retail's map sequence). The window
 * is reserved in 16 MB blocks; a map releases the blocks it covers, maps at the bump address and
 * re-reserves the rest of the last block. Views are file content, not state: rh_state does not
 * hash them (rh_is_det_addr still counts them deterministic).
 * Installed AFTER rh_files and rh_thread so it wraps their overrides. (openrecet origin, via OpenSummoners.) */
#include "rhost.h"

#define FAKE_BASE 0x7E000000u
#define FAKE_MAX  8192
static HANDLE g_real[FAKE_MAX];
static uint32_t g_next;                  /* next fake index (monotonic: never reused) */
static CRITICAL_SECTION g_lk;
static long g_live;

HANDLE rh_handle_fake(HANDLE real)
{
    if (real == NULL || real == INVALID_HANDLE_VALUE) return real;
    EnterCriticalSection(&g_lk);
    if (g_next >= FAKE_MAX) { LeaveCriticalSection(&g_lk); rh_fatal("rh_handles: more than %d handles", FAKE_MAX); }
    uint32_t k = g_next++;
    g_real[k] = real; g_live++;
    LeaveCriticalSection(&g_lk);
    return (HANDLE)(uintptr_t)(FAKE_BASE + 4u * k);
}
HANDLE rh_handle_real(HANDLE h)
{
    uint32_t v = (uint32_t)(uintptr_t)h;
    if (v < FAKE_BASE || v >= FAKE_BASE + 4u * FAKE_MAX || (v & 3)) return h;
    HANDLE r = g_real[(v - FAKE_BASE) >> 2];
    return r ? r : INVALID_HANDLE_VALUE;
}
static void forget(HANDLE h)
{
    uint32_t v = (uint32_t)(uintptr_t)h;
    if (v < FAKE_BASE || v >= FAKE_BASE + 4u * FAKE_MAX || (v & 3)) return;
    EnterCriticalSection(&g_lk); g_real[(v - FAKE_BASE) >> 2] = NULL; g_live--; LeaveCriticalSection(&g_lk);
}
#define F(h) rh_handle_fake(h)
#define RL(h) rh_handle_real(h)

/* ---- fixed-address views ---- */
#define VIEW_LO 0x80000000u
#define VIEW_HI 0xb0000000u
#define VBLOCK  0x01000000u
static uint32_t g_vtop = VIEW_LO;
static struct { uint32_t lo, hi; } g_views[256]; static int g_nviews;
int rh_view_in(uint32_t v) { return v >= VIEW_LO && v < VIEW_HI; }
int rh_views_reserve(void)
{
    for (uint32_t a = VIEW_LO; a < VIEW_HI; a += VBLOCK)
        if (VirtualAlloc((void *)(uintptr_t)a, VBLOCK, MEM_RESERVE, PAGE_NOACCESS) != (void *)(uintptr_t)a) return -1;
    return 0;
}
/* release every reservation inside [lo, hi) (whole blocks or remainders re-reserved earlier) */
static void release_range(uint32_t lo, uint32_t hi)
{
    for (uint32_t a = lo; a < hi; ) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi)) break;
        uint32_t ab = (uint32_t)(uintptr_t)mi.AllocationBase, end = (uint32_t)(uintptr_t)mi.BaseAddress + (uint32_t)mi.RegionSize;
        if (mi.State == MEM_RESERVE && ab >= VIEW_LO) VirtualFree((void *)(uintptr_t)ab, 0, MEM_RELEASE);
        a = end > a ? end : a + 0x10000;
    }
}
static void rereserve(uint32_t lo, uint32_t hi)
{
    while (lo < hi) {
        uint32_t e = (lo / VBLOCK + 1) * VBLOCK; if (e > hi) e = hi;
        VirtualAlloc((void *)(uintptr_t)lo, e - lo, MEM_RESERVE, PAGE_NOACCESS);
        lo = e;
    }
}
static LPVOID WINAPI h_MapViewOfFile(HANDLE m, DWORD acc, DWORD hi, DWORD lo, SIZE_T n)
{
    HANDLE rm = RL(m);
    SIZE_T len = n;
    if (!len) {   /* whole mapping from the offset: ask the section (via a probe view) */
        void *probe = MapViewOfFile(rm, acc, hi, lo, 0);
        if (!probe) return NULL;
        MEMORY_BASIC_INFORMATION mi; VirtualQuery(probe, &mi, sizeof mi);
        uint32_t ab = (uint32_t)(uintptr_t)mi.AllocationBase; len = 0;
        for (uint32_t a = ab; ; ) {
            if (!VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi) || (uint32_t)(uintptr_t)mi.AllocationBase != ab) break;
            len += mi.RegionSize; a += (uint32_t)mi.RegionSize;
        }
        UnmapViewOfFile(probe);
    }
    uint32_t sz = ((uint32_t)len + 0xffffu) & ~0xffffu, at = g_vtop;
    if (at + sz > VIEW_HI || at + sz < at) rh_fatal("rh_handles: view window exhausted (%08x + %x)", at, sz);
    uint32_t blk_end = ((at + sz + VBLOCK - 1) / VBLOCK) * VBLOCK;
    release_range(at, blk_end);
    void *p = MapViewOfFileEx(rm, acc, hi, lo, n, (void *)(uintptr_t)at);
    if (p != (void *)(uintptr_t)at) {
        DWORD e = GetLastError();
        rereserve(at, blk_end);
        rh_fatal("rh_handles: MapViewOfFileEx at %08x (+%x) failed (err %lu)", at, sz, e);
    }
    rereserve(at + sz, blk_end);
    g_vtop = at + sz;
    if (g_nviews < 256) { g_views[g_nviews].lo = at; g_views[g_nviews++].hi = at + sz; }
    if (O.log_files) rh_log("view %08x +%x (f%u)\n", at, sz, g_frame);
    return p;
}
static BOOL WINAPI h_UnmapViewOfFile(LPCVOID p)
{
    uint32_t a = (uint32_t)(uintptr_t)p;
    if (!rh_view_in(a)) return UnmapViewOfFile(p);
    BOOL r = UnmapViewOfFile(p);
    for (int i = 0; i < g_nviews; i++) if (g_views[i].lo == a) {
        rereserve(g_views[i].lo, g_views[i].hi);   /* addresses are never reused (bump) */
        g_views[i] = g_views[--g_nviews];
        break;
    }
    return r;
}

/* the previous IAT targets (possibly rhost's own overlay wrappers) */
typedef HANDLE (WINAPI *cfa_t)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE (WINAPI *ct_t)(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
typedef BOOL (WINAPI *gft_t)(HANDLE, LPFILETIME, LPFILETIME, LPFILETIME);
static cfa_t p_CreateFileA; static ct_t p_CreateThread; static gft_t p_GetFileTime;

static HANDLE WINAPI h_CreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t)
{
    if (rh_port_wants_shadow()) s |= FILE_SHARE_READ | FILE_SHARE_WRITE;   /* the port's run opens what retail's run holds open */
    return F(p_CreateFileA(p, a, s, sa, d, f, RL(t)));
}
static HANDLE WINAPI h_CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T st, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD fl, LPDWORD tid)
{ return F(p_CreateThread(sa, st, fn, arg, fl, tid)); }
static HANDLE WINAPI h_CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL man, BOOL init, LPCSTR name)
{ (void)name; HANDLE h = F(CreateEventA(sa, man, init, NULL)); SetLastError(0); return h; }   /* unnamed: parallel runs never meet */
static HANDLE WINAPI h_CreateMutexA(LPSECURITY_ATTRIBUTES sa, BOOL own, LPCSTR name)
{ (void)name; HANDLE h = F(CreateMutexA(sa, own, NULL)); SetLastError(0); return h; }
static BOOL WINAPI h_ReleaseMutex(HANDLE h) { return ReleaseMutex(RL(h)); }
static BOOL WINAPI h_SetEvent(HANDLE h) { return SetEvent(RL(h)); }
static BOOL WINAPI h_ResetEvent(HANDLE h) { return ResetEvent(RL(h)); }
/* thread / wait calls chain to the previous target (rh_thread.c's fibers, which see REAL handles) */
typedef DWORD (WINAPI *h1_t)(HANDLE);
typedef BOOL (WINAPI *stp_t)(HANDLE, int);
typedef int (WINAPI *gtp_t)(HANDLE);
typedef BOOL (WINAPI *tt_t)(HANDLE, DWORD);
typedef BOOL (WINAPI *gec_t)(HANDLE, LPDWORD);
typedef DWORD (WINAPI *wfso_t)(HANDLE, DWORD);
static h1_t p_ResumeThread, p_SuspendThread; static stp_t p_SetThreadPriority; static gtp_t p_GetThreadPriority;
static tt_t p_TerminateThread; static gec_t p_GetExitCodeThread; static wfso_t p_WaitForSingleObject;
static DWORD WINAPI h_ResumeThread(HANDLE h) { return p_ResumeThread(RL(h)); }
static DWORD WINAPI h_SuspendThread(HANDLE h) { return p_SuspendThread(RL(h)); }
static BOOL WINAPI h_SetThreadPriority(HANDLE h, int p) { return p_SetThreadPriority(RL(h), p); }
static int WINAPI h_GetThreadPriority(HANDLE h) { return p_GetThreadPriority(RL(h)); }
static BOOL WINAPI h_TerminateThread(HANDLE h, DWORD c) { return p_TerminateThread(RL(h), c); }
static BOOL WINAPI h_GetExitCodeThread(HANDLE h, LPDWORD c) { return p_GetExitCodeThread(RL(h), c); }
static DWORD WINAPI h_WaitForSingleObject(HANDLE h, DWORD ms) { return p_WaitForSingleObject(RL(h), ms); }
static DWORD WINAPI h_WaitForMultipleObjects(DWORD n, const HANDLE *hs, BOOL all, DWORD ms)
{
    HANDLE r[MAXIMUM_WAIT_OBJECTS];
    if (n > MAXIMUM_WAIT_OBJECTS) n = MAXIMUM_WAIT_OBJECTS;
    for (DWORD i = 0; i < n; i++) r[i] = RL(hs[i]);
    return WaitForMultipleObjects(n, r, all, ms);
}
static BOOL WINAPI h_DuplicateHandle(HANDLE sp, HANDLE s, HANDLE tp, LPHANDLE out, DWORD acc, BOOL inh, DWORD opt)
{
    HANDLE r = NULL;
    BOOL ok = DuplicateHandle(RL(sp), RL(s), RL(tp), &r, acc, inh, opt);
    if (ok && out) *out = F(r);
    if (opt & DUPLICATE_CLOSE_SOURCE) forget(s);
    return ok;
}
static HANDLE WINAPI h_CreateFileMappingA(HANDLE f, LPSECURITY_ATTRIBUTES sa, DWORD prot, DWORD hi, DWORD lo, LPCSTR name)
{ (void)name; return F(CreateFileMappingA(RL(f), sa, prot, hi, lo, NULL)); }
static BOOL WINAPI h_CloseHandle(HANDLE h)
{
    HANDLE r = RL(h);
    BOOL ok = rh_thread_owns(r) ? TRUE : CloseHandle(r);   /* a fiber's event stays open (rh_thread.c find) */
    forget(h);
    return ok;
}
static BOOL WINAPI h_ReadFile(HANDLE h, LPVOID b, DWORD n, LPDWORD got, LPOVERLAPPED o) { return ReadFile(RL(h), b, n, got, o); }
static BOOL WINAPI h_WriteFile(HANDLE h, LPCVOID b, DWORD n, LPDWORD put, LPOVERLAPPED o) { return WriteFile(RL(h), b, n, put, o); }
static DWORD WINAPI h_SetFilePointer(HANDLE h, LONG lo, PLONG hi, DWORD m) { return SetFilePointer(RL(h), lo, hi, m); }
static DWORD WINAPI h_GetFileSize(HANDLE h, LPDWORD hi) { return GetFileSize(RL(h), hi); }
static DWORD WINAPI h_GetFileType(HANDLE h) { return GetFileType(RL(h)); }
static BOOL WINAPI h_GetFileTime(HANDLE h, LPFILETIME c, LPFILETIME a, LPFILETIME w) { return p_GetFileTime(RL(h), c, a, w); }
static BOOL WINAPI h_FlushFileBuffers(HANDLE h) { return FlushFileBuffers(RL(h)); }
static BOOL WINAPI h_SetEndOfFile(HANDLE h) { return SetEndOfFile(RL(h)); }
static BOOL WINAPI h_LockFile(HANDLE h, DWORD a, DWORD b, DWORD c, DWORD d) { return LockFile(RL(h), a, b, c, d); }
static BOOL WINAPI h_UnlockFile(HANDLE h, DWORD a, DWORD b, DWORD c, DWORD d) { return UnlockFile(RL(h), a, b, c, d); }
static BOOL WINAPI h_SetStdHandle(DWORD n, HANDLE h) { (void)n; (void)h; return TRUE; }   /* never touch the host's std handles */

/* ---- HMMIO (winmm) ----
 * Vto.dll's SKDN_InitVideo (an event video, e.g. "snaikka finished") opens the video with mmioOpenA and keeps
 * the HMMIO in its record (+0x34, arena memory): winmm's handle is a pointer into winmm's own heap, a different
 * value every run (rd-shipyard: the record at 0x212351f0, 3 semantic hashes in 3 det runs). The same scheme as the
 * kernel handles, in its own range (CloseHandle must never see one): sequence-numbered tokens, translated back on
 * every mmio call. The numbering is part of the savestate. */
#define MMIO_BASE 0x7D000000u
#define MMIO_MAX  1024
static HMMIO g_mmio[MMIO_MAX];
static uint32_t g_mmio_next;
static HMMIO mm_real(HMMIO h)
{
    uint32_t v = (uint32_t)(uintptr_t)h;
    if (v < MMIO_BASE || v >= MMIO_BASE + 4u * MMIO_MAX || (v & 3)) return h;
    return g_mmio[(v - MMIO_BASE) >> 2];
}
typedef HMMIO (WINAPI *mmo_t)(LPSTR, LPMMIOINFO, DWORD);
typedef MMRESULT (WINAPI *mmc_t)(HMMIO, UINT);
typedef LONG (WINAPI *mmr_t)(HMMIO, HPSTR, LONG);
typedef LONG (WINAPI *mms_t)(HMMIO, LONG, int);
static mmo_t p_mmioOpenA; static mmc_t p_mmioClose; static mmr_t p_mmioRead; static mms_t p_mmioSeek;
static HMMIO WINAPI h_mmioOpenA(LPSTR f, LPMMIOINFO i, DWORD fl)
{
    HMMIO r = p_mmioOpenA(f, i, fl);
    if (!r) return r;
    if (g_mmio_next >= MMIO_MAX) rh_fatal("rh_handles: more than %d mmio opens", MMIO_MAX);
    g_mmio[g_mmio_next] = r;
    return (HMMIO)(uintptr_t)(MMIO_BASE + 4u * g_mmio_next++);
}
static MMRESULT WINAPI h_mmioClose(HMMIO h, UINT fl)
{
    HMMIO r = mm_real(h);
    uint32_t v = (uint32_t)(uintptr_t)h;
    if (r != h) g_mmio[(v - MMIO_BASE) >> 2] = NULL;
    return p_mmioClose(r, fl);
}
static LONG WINAPI h_mmioRead(HMMIO h, HPSTR b, LONG n) { return p_mmioRead(mm_real(h), b, n); }
static LONG WINAPI h_mmioSeek(HMMIO h, LONG o, int w) { return p_mmioSeek(mm_real(h), o, w); }
/* the shadow (rh_state.c rh_shadow_ex) rewinds both fake sequences with memory: the port phase must get the values
 * retail's phase got (retail stores them: CWinThread's handle, VTO's HMMIO at its record +0x34 — rd-alderman-powers
 * f9873, a letter's event video), so the real handles behind them are the port phase's (the retail phase's leak) */
static HANDLE g_mark_real[FAKE_MAX];
static HMMIO g_mark_mmio[MMIO_MAX];
static uint32_t g_mark_mmio_next;
uint32_t rh_handle_mark(void)
{
    EnterCriticalSection(&g_lk); uint32_t n = g_next; memcpy(g_mark_real, g_real, n * sizeof *g_real); LeaveCriticalSection(&g_lk);
    g_mark_mmio_next = g_mmio_next;
    memcpy(g_mark_mmio, g_mmio, g_mmio_next * sizeof *g_mmio);
    return n;
}
void rh_handle_rewind(uint32_t n)
{
    EnterCriticalSection(&g_lk);
    memcpy(g_real, g_mark_real, n * sizeof *g_real);
    for (uint32_t k = n; k < g_next; k++) g_real[k] = NULL;
    g_next = n;
    LeaveCriticalSection(&g_lk);
    memcpy(g_mmio, g_mark_mmio, g_mark_mmio_next * sizeof *g_mmio);
    for (uint32_t k = g_mark_mmio_next; k < g_mmio_next; k++) g_mmio[k] = NULL;
    g_mmio_next = g_mark_mmio_next;
}
void rh_handles_mmio_snap_register(void)
{
    rh_snap_register("handles.mmio", g_mmio, sizeof g_mmio);
    rh_snap_register("handles.mmio_next", &g_mmio_next, sizeof g_mmio_next);
}

void rh_handles_install(void)
{
    InitializeCriticalSection(&g_lk);
    p_CreateFileA = (cfa_t)iat_lookup("CreateFileA");
    p_CreateThread = (ct_t)iat_lookup("CreateThread");
    p_GetFileTime = (gft_t)iat_lookup("GetFileTime");
    p_ResumeThread = (h1_t)iat_lookup("ResumeThread");
    p_SuspendThread = (h1_t)iat_lookup("SuspendThread");
    p_SetThreadPriority = (stp_t)iat_lookup("SetThreadPriority");
    p_GetThreadPriority = (gtp_t)iat_lookup("GetThreadPriority");
    p_TerminateThread = (tt_t)iat_lookup("TerminateThread");
    p_GetExitCodeThread = (gec_t)iat_lookup("GetExitCodeThread");
    p_WaitForSingleObject = (wfso_t)iat_lookup("WaitForSingleObject");
    iat_override("CreateFileA", h_CreateFileA);
    iat_override("CreateThread", h_CreateThread);
    iat_override("CreateEventA", h_CreateEventA);
    iat_override("CreateMutexA", h_CreateMutexA);
    iat_override("ReleaseMutex", h_ReleaseMutex);
    iat_override("SetEvent", h_SetEvent);
    iat_override("ResetEvent", h_ResetEvent);
    iat_override("ResumeThread", h_ResumeThread);
    iat_override("SuspendThread", h_SuspendThread);
    iat_override("SetThreadPriority", h_SetThreadPriority);
    iat_override("GetThreadPriority", h_GetThreadPriority);
    iat_override("TerminateThread", h_TerminateThread);
    iat_override("GetExitCodeThread", h_GetExitCodeThread);
    iat_override("WaitForSingleObject", h_WaitForSingleObject);
    iat_override("WaitForMultipleObjects", h_WaitForMultipleObjects);
    iat_override("DuplicateHandle", h_DuplicateHandle);
    iat_override("CreateFileMappingA", h_CreateFileMappingA);
    iat_override("MapViewOfFile", h_MapViewOfFile);
    iat_override("UnmapViewOfFile", h_UnmapViewOfFile);
    iat_override("CloseHandle", h_CloseHandle);
    iat_override("ReadFile", h_ReadFile);
    iat_override("WriteFile", h_WriteFile);
    iat_override("SetFilePointer", h_SetFilePointer);
    iat_override("GetFileSize", h_GetFileSize);
    iat_override("GetFileType", h_GetFileType);
    iat_override("GetFileTime", h_GetFileTime);
    iat_override("FlushFileBuffers", h_FlushFileBuffers);
    iat_override("SetEndOfFile", h_SetEndOfFile);
    iat_override("LockFile", h_LockFile);
    iat_override("UnlockFile", h_UnlockFile);
    iat_override("SetStdHandle", h_SetStdHandle);
    p_mmioOpenA = (mmo_t)iat_lookup("mmioOpenA"); p_mmioClose = (mmc_t)iat_lookup("mmioClose");
    p_mmioRead = (mmr_t)iat_lookup("mmioRead"); p_mmioSeek = (mms_t)iat_lookup("mmioSeek");
    if (p_mmioOpenA && p_mmioClose && p_mmioRead && p_mmioSeek) {
        iat_override("mmioOpenA", h_mmioOpenA); iat_override("mmioClose", h_mmioClose);
        iat_override("mmioRead", h_mmioRead); iat_override("mmioSeek", h_mmioSeek);
    }
}

/* rh_shx.c: retail's handle table after its run, and back again: the port's own opens are closed, retail's live on */
static HANDLE g_shx_real[FAKE_MAX]; static uint32_t g_shx_next, g_shx_pos[2 * 64]; static int g_shx_npos; static long g_shx_live;
void rh_handles_shx_keep(void)
{
    g_shx_next = g_next; g_shx_live = g_live;
    memcpy(g_shx_real, g_real, g_next * sizeof *g_real);
    g_shx_npos = rh_handles_filepos(g_shx_pos, 64);
}
void rh_handles_shx_back(uint32_t mark)
{
    for (uint32_t k = mark; k < g_next; k++) if (g_real[k] && !rh_thread_owns(g_real[k])) CloseHandle(g_real[k]);
    memset(g_real, 0, (g_next > g_shx_next ? g_next : g_shx_next) * sizeof *g_real);
    memcpy(g_real, g_shx_real, g_shx_next * sizeof *g_real);
    g_next = g_shx_next; g_live = g_shx_live;
    rh_handles_filepos_restore(g_shx_pos, g_shx_npos);
}
void rh_handles_shx_drop(uint32_t mark)      /* only the port's run opened files: as before the call */
{
    for (uint32_t k = mark; k < g_next; k++) if (g_real[k] && !rh_thread_owns(g_real[k])) CloseHandle(g_real[k]);
    rh_handle_rewind(mark);
}
uint32_t rh_handle_index(uint32_t v)
{ return v < FAKE_BASE || v >= FAKE_BASE + 4u * FAKE_MAX || (v & 3) ? 0xffffffffu : (v - FAKE_BASE) >> 2; }
int rh_handles_filepos(uint32_t *out, int max)
{
    int n = 0;
    for (uint32_t k = 0; k < g_next && n < max; k++) {
        if (!g_real[k] || GetFileType(g_real[k]) != FILE_TYPE_DISK) continue;
        DWORD pos = SetFilePointer(g_real[k], 0, NULL, FILE_CURRENT);
        if (pos == INVALID_SET_FILE_POINTER) continue;
        out[2 * n] = k; out[2 * n + 1] = pos; n++;
    }
    return n;
}
void rh_handles_filepos_restore(const uint32_t *in, int n)
{ for (int i = 0; i < n; i++) if (g_real[in[2 * i]]) SetFilePointer(g_real[in[2 * i]], (LONG)in[2 * i + 1], NULL, FILE_BEGIN); }

long rh_handles_live(void) { return g_live; }
uint32_t rh_handles_issued(void) { return g_next; }

/* savestates (rh_snap.c): the numbering (g_next) must replay, so it is saved; of the table only the live entries.
 * A boundary normally has none open (loads finish inside their iteration). On restore, handles opened since are
 * closed; one that was open then and closed since cannot be reopened — it is dropped and logged. (openrecet) */
typedef struct { uint32_t next, n; long live; int nviews; struct { uint32_t k; HANDLE h; } e[]; } hsnap_t;
void *rh_handles_snap(void)
{
    uint32_t n = 0;
    for (uint32_t k = 0; k < g_next; k++) if (g_real[k]) n++;
    hsnap_t *s = malloc(sizeof *s + n * sizeof s->e[0]);
    s->next = g_next; s->live = g_live; s->n = 0; s->nviews = g_nviews;
    for (uint32_t k = 0; k < g_next; k++) if (g_real[k]) { s->e[s->n].k = k; s->e[s->n].h = g_real[k]; s->n++; }
    return s;
}
void rh_handles_unsnap(void *p)
{
    const hsnap_t *s = p;
    uint32_t i = 0;
    static int warned, vwarned;
    for (uint32_t k = 0; k < g_next; k++) {
        HANDLE want = (i < s->n && s->e[i].k == k) ? s->e[i++].h : NULL;
        if (g_real[k] && g_real[k] != want && !rh_thread_owns(g_real[k])) CloseHandle(g_real[k]);   /* opened after the savestate */
        if (want && g_real[k] != want && !warned++) rh_log("rh_handles: a handle open in the savestate was closed since (#%u) — dropped\n", k);
        g_real[k] = (g_real[k] == want) ? want : NULL;
    }
    g_next = s->next; g_live = s->live;
    if (g_nviews != s->nviews && !vwarned++) rh_log("rh_handles: file views mapped since the savestate stay mapped (%d -> %d)\n", s->nviews, g_nviews);
}
