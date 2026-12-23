/* rhost — run retail Patrician 3 inside this process, deterministically and HIDDEN.
 * Ported from openrecet's tools/rhost (2026-10-13), OpenSummoners and DioramaEngine to
 * Patrician3.exe (MSVC6 + static MFC/CRT, the SGL renderer DLL on DirectDraw7/D3D7 through GOG's
 * D3D9 wrapper, Miles audio, window-message input, one worker thread, timeGetTime-paced).
 *
 *   rhost.exe --exe <game>\Patrician3.exe --game <gamedir> --run <rundir> [options]
 *
 * Determinism (always on unless noted):
 *   modules  the exe + every game DLL at fixed slots inside rhost's image (rh_load.c)
 *   clock    timeGetTime = virtual; time passes only in Sleep(ms) (the limiter 0x4bd180 sleeps
 *            each frame up to its 20 ms slice ⇒ exactly 50 frames per virtual second); after
 *            --creep-after reads without a Sleep it creeps 1 ms/read (busy-wait breaker; a pure
 *            function of the call sequence). Local time / time zone from the same clock (UTC).
 *   threads  the music fade-out thread runs as a fiber at main's Sleeps (rh_thread.c)
 *   arena    retail heaps = fixed-address deterministic allocator (rh_heap.c)  [--no-arena]
 *   overlay  game dir read-only; writes copy-on-write to <rundir>\disk (rh_files.c)  [--no-overlay]
 *   handles  kernel handles sequence-numbered, file views at fixed addresses (rh_handles.c)
 *   audio    Miles replaced by a silent virtual-time model (rh_miles.c)
 *   display  hidden: fake fixed desktop, off-screen windows, D3D9 windowed (rh_display.c) [--show]
 *   input    scripted window messages, virtual cursor / keys (rh_input.c)
 *   process  fixed command line / environment / startup info / OS version / registry (empty,
 *            in memory); binkplay.exe (the intro videos) is a process that ends at once;
 *            FindWindowA finds nothing (a parallel run, or the owner's real game, is invisible)
 *   seed     srand(timeGetTime()) — the virtual clock makes it fixed; --seed S pins it instead
 * Options:
 *   --frames N        stop after N presents (default: trace end + --tail, else 3000)
 *   --trace F         input trace .jsonl (rh_input.c)
 *   --record F        HUMAN PLAY: visible, realtime 50 Hz, real mouse/keyboard → flat trace F
 *   --dump-at F[,F]   state dump(s) <rundir>\state_fNNNNNN.rhs (also "end")
 *   --shot-at F[,F]   back-buffer PNG(s) <rundir>\shot_fNNNNNN.png; --shot-every N
 *   --shot-range A:B:N[,..]  the same for every Nth frame from A to B inclusive (clips)
 *   --hash-every N    log the state hash every N frames;  --fb-hash  chain a back-buffer hash per present
 *   --hook SPEC       shadow:/replace: + name, comma-separated, or @file (rh_hooks.c)
 *   --port SPEC       src/p3's port functions: replace:all, shadow:all, names, VAs, ranges, @file, !exclusions (rh_port.c);
 *                     default: <rundir>\port.txt when it exists
 *   --standalone      the exe's code is INT3 but for the replaced rows; reaching retail code is reported and ends the run (rh_sa.c)
 *   --standalone-all  the game DLLs' code too; --sa-keep VA,A-B,..: what stays retail's all the same (a list a run passes with is complete)
 *   --standalone-survey [--survey-cap N]   every unported function reached, with its callers → survey.txt
 *   --coverage F      first-hit coverage over the hex VAs in F → <rundir>\coverage.txt
 *   --watch VA[,VA]   dwords appended to each status line
 *   --watch-write VA[@F][,..]   hardware write watchpoints (≤4), armed at frame F
 *   --watch-ext                 with --watch-write: only writes made outside the retail modules (a busy stack slot)
 *   --trap-mem ADDR             with --trap: 16 dwords at ADDR (hex) per hit
 *   --probe VA/LEN:OFF[,OFF]    per call of VA: the dwords at esp+OFF (decimal, may be negative), read from a stack of its own: a --trap overwrites what
 *                     lies below esp. LEN = bytes of whole instructions at VA (>= 5, no relative ones); lines "probe" in probe.txt
 *   --trap VA[,VA]    log registers at an instruction (INT3; --trap-max N, --trap-frames A-B)
 *   --screen WxH      the desktop retail sees (default 1280x1024)
 *   --game-size WxH   the game's 1280x1024 mode becomes WxH (rh_gamesize.c; off by default)
 *   --oracle NAME[:N] at frame 2 (retail booted, its CW set) call retail's function directly on N crafted
 *                     inputs vs the port's (rh_hooks.c ORACLES), log oracle-result, finish
 *   --show / --show-at X,Y   a visible window (top centre of the real screen / at X,Y) for a human;
 *                     retail sees exactly what a hidden run sees (record ≡ replay)
 * Output: <rundir>\rhost.log; last line "RESULT ..." (key=value, parsed by rhost.py). */
#include "rhost.h"

rh_opts_t O;
volatile uint32_t g_frame;
FILE *g_log;
static FILE *g_logf;
static char g_gamedir_abs[MAX_PATH];
static int g_finished;
uint32_t RT_TEXT_LO, RT_TEXT_SZ, RT_DATA_LO, RT_DATA_HI, RT_IMG_HI;

void rh_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt); vfprintf(stdout, fmt, ap); va_end(ap); fflush(stdout);
    if (g_logf) { va_start(ap, fmt); vfprintf(g_logf, fmt, ap); va_end(ap); fflush(g_logf); }
}
void rh_fatal(const char *fmt, ...)
{
    char b[512]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    rh_log("FATAL %s\nRESULT status=fatal frame=%u\n", b, g_frame);
    ExitProcess(3);
}

/* ---- call-site patching (the exe's .text) ---- */
static uint8_t *g_stub_top;
#define STUB_LO 0x5f000000u
int redirect_calls(uint32_t va, void *hook) { return redirect_calls_in(RT_TEXT_LO, RT_TEXT_LO + RT_TEXT_SZ, va, hook); }
int redirect_calls_in(uint32_t lo, uint32_t hi, uint32_t va, void *hook)
{
    int n = 0;
    for (uint8_t *p = (uint8_t *)(uintptr_t)lo, *e = (uint8_t *)(uintptr_t)hi - 5; p < e; p++) {
        if (*p != 0xE8) continue;
        uint32_t tgt = (uint32_t)(uintptr_t)p + 5 + *(int32_t *)(p + 1);
        if (tgt != va) continue;
        *(int32_t *)(p + 1) = (int32_t)((uint32_t)(uintptr_t)hook - ((uint32_t)(uintptr_t)p + 5));
        n++;
    }
    return n;
}
static uint8_t *stub_page(void)
{
    if (!g_stub_top) {
        g_stub_top = VirtualAlloc((void *)(uintptr_t)STUB_LO, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        if (g_stub_top != (uint8_t *)(uintptr_t)STUB_LO) rh_fatal("cannot map the stub page at %08x", STUB_LO);
    }
    return g_stub_top;
}
/* a 5-byte jmp over a retail function's entry: every caller lands in `to` — retail call sites, port code (its absolute
 * symbols are retail's VAs), pointers, tables. NOPs up to `len` (whole instructions). */
void rh_entry_jmp(uint32_t va, const void *to, int len)
{
    uint8_t *p = (uint8_t *)(uintptr_t)va;
    *p = 0xE9; *(int32_t *)(p + 1) = (int32_t)((uint32_t)(uintptr_t)to - (va + 5));
    for (int i = 5; i < len; i++) p[i] = 0x90;
}
/* retail's body behind an entry jmp: its first `len` bytes (whole instructions, position-independent) + jmp back */
static void *make_trampoline(uint32_t va, int len)
{
    uint8_t *s = stub_page(), *p = s;
    memcpy(p, (void *)(uintptr_t)va, (size_t)len); p += len;
    *p++ = 0xE9; *(int32_t *)p = (int32_t)(va + (uint32_t)len - ((uint32_t)(uintptr_t)p + 4)); p += 4;
    g_stub_top = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
    return s;
}
/* [pushad; pushfd; call pre; popfd; popad] jmp [slot] — at a fixed VA (retail .text holds rel32s to it) */
static void *make_stub(void (*pre)(void), uint32_t slot)
{
    uint8_t *s = stub_page(), *p = s;
    *p++ = 0x60; *p++ = 0x9C; *p++ = 0xE8;
    *(int32_t *)p = (int32_t)((uint32_t)(uintptr_t)pre - ((uint32_t)(uintptr_t)p + 4)); p += 4;
    *p++ = 0x9D; *p++ = 0x61;
    *p++ = 0xFF; *p++ = 0x25; *(uint32_t *)p = slot; p += 4;
    g_stub_top = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
    return s;
}

/* ---- fixed-address host objects (fake COM / Miles handles, command line, environment) ---- */
#define FIXED_LO 0x5f080000u
#define FIXED_SZ 0x20000u
static uint8_t *g_fixed_top;
void *rh_fixed_alloc(size_t n)
{
    if (!g_fixed_top) {
        g_fixed_top = VirtualAlloc((void *)(uintptr_t)FIXED_LO, FIXED_SZ, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (g_fixed_top != (uint8_t *)(uintptr_t)FIXED_LO) rh_fatal("cannot map the fixed object page at %08x", FIXED_LO);
    }
    uint8_t *p = g_fixed_top;
    g_fixed_top += (n + 15) & ~(size_t)15;
    if (g_fixed_top > (uint8_t *)(uintptr_t)(FIXED_LO + FIXED_SZ)) rh_fatal("fixed object page exhausted");
    return memset(p, 0, n);
}
int rh_fixed_ranges(uint32_t (*out)[2], int max)
{
    if (!g_fixed_top || max < 1) return 0;
    out[0][0] = FIXED_LO; out[0][1] = ((uint32_t)(uintptr_t)g_fixed_top + 0xfffu) & ~0xfffu;
    return 1;
}
int rh_fixed_in(uint32_t v) { return (v >= FIXED_LO && v < FIXED_LO + FIXED_SZ) || (v >= STUB_LO && v < STUB_LO + 0x10000u) ||
                                       (v >= 0x5e000000u && v < 0x5e400000u) /* rh_scrub thunks */ || rh_port_stub_in(v); }

/* ---- fixed-address main stack (retail stores stack addresses in globals: CRT) ---- */
#define MAIN_STACK_LO RH_MAIN_STACK_LO
#define MAIN_STACK_HI RH_MAIN_STACK_HI
#define STACK_GUARD   0x10000u
static void stacks_init(void)
{
    if (VirtualAlloc((void *)(uintptr_t)MAIN_STACK_LO, MAIN_STACK_HI - MAIN_STACK_LO, MEM_RESERVE, PAGE_READWRITE) != (void *)(uintptr_t)MAIN_STACK_LO)
        rh_fatal("cannot reserve the fixed stack at %08x (err %lu)", MAIN_STACK_LO, GetLastError());
    if (!VirtualAlloc((void *)(uintptr_t)(MAIN_STACK_LO + STACK_GUARD), MAIN_STACK_HI - MAIN_STACK_LO - STACK_GUARD, MEM_COMMIT, PAGE_READWRITE))
        rh_fatal("cannot commit the fixed stack (err %lu)", GetLastError());
}
static uint32_t __attribute__((noinline)) call_on_stack(void *fn, void *arg, uint32_t lo, uint32_t top)
{
    NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
    void *ob = tib->StackBase, *ol = tib->StackLimit; struct _EXCEPTION_REGISTRATION_RECORD *oe = tib->ExceptionList;
    tib->StackBase = (void *)(uintptr_t)MAIN_STACK_HI; tib->StackLimit = (void *)(uintptr_t)(lo + STACK_GUARD);
    tib->ExceptionList = (void *)(uintptr_t)0xffffffffu;
    uint32_t r;
    __asm__ volatile(
        "movl %%esp, %%esi\n\t"
        "movl %3, %%esp\n\t"
        "pushl %2\n\t"
        "call *%1\n\t"
        "movl %%esi, %%esp\n\t"
        : "=a"(r) : "r"(fn), "r"(arg), "r"(top - 64) : "esi", "ecx", "edx", "memory", "cc");
    tib->StackBase = ob; tib->StackLimit = ol; tib->ExceptionList = oe;
    return r;
}

/* ---- virtual time ---- */
#define VCLOCK_BASE 1000000u
static uint32_t g_vclock = VCLOCK_BASE, g_creep_total;
uint32_t rh_vnow(void) { return g_vclock; }
void rh_vadvance(uint32_t ms) { g_vclock += ms; }
void rh_clock_save(uint32_t s[3]) { s[0] = g_vclock; s[1] = g_creep_total; s[2] = 0; }
void rh_clock_restore(const uint32_t s[3]) { g_vclock = s[0]; g_creep_total = s[1]; }
static DWORD WINAPI my_timeGetTime(void)
{
    if (rh_thread_on_time_query(g_vclock)) g_creep_total++;
    return g_vclock;
}
static MMRESULT WINAPI my_timeBeginPeriod(UINT p) { (void)p; return TIMERR_NOERROR; }
static MMRESULT WINAPI my_timeEndPeriod(UINT p) { (void)p; return TIMERR_NOERROR; }
static DWORD WINAPI my_GetTickCount(void) { return my_timeGetTime(); }
static BOOL WINAPI my_QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000000; return TRUE; }
static BOOL WINAPI my_QueryPerformanceCounter(LARGE_INTEGER *c) { c->QuadPart = (LONGLONG)my_timeGetTime() * 1000; return TRUE; }
/* 2003-09-02 12:00:00 (the exe's build week) + the virtual clock since boot */
static void vtime(SYSTEMTIME *t)
{
    uint64_t ft = 0x01C37149BC2B2000ull + (uint64_t)(g_vclock - VCLOCK_BASE) * 10000ull;
    FILETIME f = { (DWORD)ft, (DWORD)(ft >> 32) };
    FileTimeToSystemTime(&f, t);
}
static void WINAPI my_GetLocalTime(SYSTEMTIME *t) { vtime(t); }
static void WINAPI my_GetSystemTime(SYSTEMTIME *t) { vtime(t); }
static DWORD WINAPI my_GetTimeZoneInformation(TIME_ZONE_INFORMATION *z) { memset(z, 0, sizeof *z); return TIME_ZONE_ID_UNKNOWN; }

/* ---- process identity the CRT / MFC copy into retail memory ---- */
static char *g_cmdline, *g_envA;
static WCHAR *g_envW;
static LPSTR WINAPI my_GetCommandLineA(void) { return g_cmdline; }
static LPCH WINAPI my_GetEnvironmentStrings(void) { return g_envA; }
static LPWCH WINAPI my_GetEnvironmentStringsW(void) { return g_envW; }
static BOOL WINAPI my_FreeEnvironmentStringsA(LPCH p) { (void)p; return TRUE; }
static BOOL WINAPI my_FreeEnvironmentStringsW(LPWCH p) { (void)p; return TRUE; }
static DWORD WINAPI my_GetEnvironmentVariableA(LPCSTR n, LPSTR b, DWORD sz) { (void)n; (void)b; (void)sz; SetLastError(ERROR_ENVVAR_NOT_FOUND); return 0; }
static VOID WINAPI my_GetStartupInfoA(LPSTARTUPINFOA si) { memset(si, 0, sizeof *si); si->cb = sizeof *si; si->wShowWindow = SW_SHOWNORMAL; }
static HANDLE WINAPI my_GetStdHandle(DWORD n) { (void)n; return INVALID_HANDLE_VALUE; }
/* Windows XP SP3 (5.1.2600): what the game was built for; never the host's own version */
static DWORD WINAPI my_GetVersion(void) { return 0x0A280105u; }
static BOOL WINAPI my_GetVersionExA(LPOSVERSIONINFOA v)
{
    DWORD sz = v->dwOSVersionInfoSize;
    memset(v, 0, sz); v->dwOSVersionInfoSize = sz;
    v->dwMajorVersion = 5; v->dwMinorVersion = 1; v->dwBuildNumber = 2600; v->dwPlatformId = VER_PLATFORM_WIN32_NT;
    snprintf(v->szCSDVersion, sizeof v->szCSDVersion, "Service Pack 3");
    return TRUE;
}
/* the CRT keeps the PREVIOUS top-level filter (rhost's own: moves with every rebuild): retail gets NULL */
static LPTOP_LEVEL_EXCEPTION_FILTER WINAPI my_SetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER f)
{ SetUnhandledExceptionFilter(f); return NULL; }
static int WINAPI my_MessageBoxA(HWND h, LPCSTR text, LPCSTR cap, UINT t)
{ (void)h; (void)t; rh_log("MessageBoxA [%s] %s (frame %u)\n", cap ? cap : "", text ? text : "", g_frame); return IDOK; }
static BOOL WINAPI my_WinHelpA(HWND h, LPCSTR f, UINT c, ULONG_PTR d) { (void)h; (void)f; (void)c; (void)d; return TRUE; }
static HINSTANCE WINAPI my_ShellExecuteA(HWND h, LPCSTR op, LPCSTR f, LPCSTR p, LPCSTR d, INT s)
{ (void)h; (void)d; (void)s; rh_log("ShellExecuteA(%s, %s, %s): not run (frame %u)\n", op ? op : "", f ? f : "", p ? p : "", g_frame); return (HINSTANCE)42; }
static HWND WINAPI my_FindWindowA(LPCSTR cls, LPCSTR name)
{ if (O.log_win) rh_log("FindWindowA(%s, %s) -> NULL\n", HIWORD((uintptr_t)cls) ? cls : "#", name ? name : ""); return NULL; }
/* registered message ids are session-global numbers: fixed ones per name, in first-use order */
static char g_regmsg[32][64]; static int g_nregmsg;
static UINT WINAPI my_RegisterWindowMessageA(LPCSTR s)
{
    for (int i = 0; i < g_nregmsg; i++) if (!strcmp(g_regmsg[i], s)) return 0xC100u + (UINT)i;
    if (g_nregmsg == 32) rh_fatal("more than 32 registered window messages");
    snprintf(g_regmsg[g_nregmsg], 64, "%s", s);
    return 0xC100u + (UINT)g_nregmsg++;
}
/* binkplay.exe (InitInstance 0x463240 plays Intro_1..3.bik and waits): a process that is over at once */
static BOOL WINAPI my_CreateProcessA(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inh,
                                     DWORD fl, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
    (void)app; (void)pa; (void)ta; (void)inh; (void)fl; (void)env; (void)dir; (void)si;
    rh_log("CreateProcessA(%s): not run — reported as finished (frame %u)\n", cmd ? cmd : app ? app : "", g_frame);
    memset(pi, 0, sizeof *pi);
    pi->hProcess = rh_handle_fake(CreateEventA(NULL, TRUE, TRUE, NULL));
    pi->hThread = rh_handle_fake(CreateEventA(NULL, TRUE, TRUE, NULL));
    pi->dwProcessId = 0x3000; pi->dwThreadId = 0x3004;
    return TRUE;
}

/* ---- registry: empty, in memory (MFC's profile, the SGL's settings, ijl11's CPU probe) ---- */
typedef struct { char key[160], name[64]; DWORD type, len; uint8_t data[512]; } regval_t;
static regval_t g_reg[128]; static int g_nreg;
static char g_rkeys[64][160]; static int g_nrkeys;
#define RKEY_BASE 0x7C100000u
static int rkey_of(HKEY h)
{
    uint32_t v = (uint32_t)(uintptr_t)h;
    return v >= RKEY_BASE && v < RKEY_BASE + 4u * 64 ? (int)((v - RKEY_BASE) / 4) : -1;
}
static void rkey_path(HKEY parent, LPCSTR sub, char *out, size_t n)
{
    int k = rkey_of(parent);
    const char *root = k >= 0 ? g_rkeys[k] : parent == HKEY_CURRENT_USER ? "HKCU" : parent == HKEY_LOCAL_MACHINE ? "HKLM" :
                       parent == HKEY_CLASSES_ROOT ? "HKCR" : "HK?";
    snprintf(out, n, "%s%s%s", root, sub && *sub ? "\\" : "", sub ? sub : "");
}
static HKEY rkey_new(const char *path)
{
    for (int i = 0; i < g_nrkeys; i++) if (!_stricmp(g_rkeys[i], path)) return (HKEY)(uintptr_t)(RKEY_BASE + 4u * i);
    if (g_nrkeys == 64) rh_fatal("fake registry: more than 64 keys");
    snprintf(g_rkeys[g_nrkeys], sizeof g_rkeys[0], "%s", path);
    return (HKEY)(uintptr_t)(RKEY_BASE + 4u * g_nrkeys++);
}
static int rkey_exists(const char *path)
{
    for (int i = 0; i < g_nrkeys; i++) if (!_stricmp(g_rkeys[i], path)) return 1;
    return 0;
}
static LONG WINAPI my_RegOpenKeyExA(HKEY h, LPCSTR sub, DWORD o, REGSAM s, PHKEY out)
{
    (void)o; (void)s;
    char p[160]; rkey_path(h, sub, p, sizeof p);
    if (!rkey_exists(p)) { if (O.log_win) rh_log("registry open %s: missing\n", p); return ERROR_FILE_NOT_FOUND; }
    *out = rkey_new(p);
    return ERROR_SUCCESS;
}
static LONG WINAPI my_RegOpenKeyA(HKEY h, LPCSTR sub, PHKEY out) { return my_RegOpenKeyExA(h, sub, 0, KEY_READ, out); }
static LONG WINAPI my_RegCreateKeyExA(HKEY h, LPCSTR sub, DWORD r, LPSTR c, DWORD o, REGSAM s, LPSECURITY_ATTRIBUTES sa, PHKEY out, LPDWORD disp)
{
    (void)r; (void)c; (void)o; (void)s; (void)sa;
    char p[160]; rkey_path(h, sub, p, sizeof p);
    int had = rkey_exists(p);
    *out = rkey_new(p);
    if (disp) *disp = had ? REG_OPENED_EXISTING_KEY : REG_CREATED_NEW_KEY;
    return ERROR_SUCCESS;
}
static LONG WINAPI my_RegCreateKeyA(HKEY h, LPCSTR sub, PHKEY out) { return my_RegCreateKeyExA(h, sub, 0, NULL, 0, KEY_ALL_ACCESS, NULL, out, NULL); }
static LONG WINAPI my_RegCloseKey(HKEY h) { (void)h; return ERROR_SUCCESS; }
static regval_t *rval(HKEY h, LPCSTR name, int create)
{
    int k = rkey_of(h);
    if (k < 0) return NULL;
    const char *nm = name ? name : "";
    for (int i = 0; i < g_nreg; i++) if (!_stricmp(g_reg[i].key, g_rkeys[k]) && !_stricmp(g_reg[i].name, nm)) return &g_reg[i];
    if (!create || g_nreg == 128) return NULL;
    regval_t *v = &g_reg[g_nreg++]; memset(v, 0, sizeof *v);
    snprintf(v->key, sizeof v->key, "%s", g_rkeys[k]); snprintf(v->name, sizeof v->name, "%s", nm);
    return v;
}
static LONG WINAPI my_RegSetValueExA(HKEY h, LPCSTR name, DWORD r, DWORD type, const BYTE *d, DWORD n)
{
    (void)r;
    regval_t *v = rval(h, name, 1);
    if (!v) return ERROR_INVALID_HANDLE;
    v->type = type; v->len = n > sizeof v->data ? sizeof v->data : n; memcpy(v->data, d, v->len);
    return ERROR_SUCCESS;
}
static LONG WINAPI my_RegQueryValueExA(HKEY h, LPCSTR name, LPDWORD r, LPDWORD type, LPBYTE d, LPDWORD n)
{
    (void)r;
    regval_t *v = rval(h, name, 0);
    if (!v) return ERROR_FILE_NOT_FOUND;
    if (type) *type = v->type;
    if (d && n && *n < v->len) { *n = v->len; return ERROR_MORE_DATA; }
    if (d) memcpy(d, v->data, v->len);
    if (n) *n = v->len;
    return ERROR_SUCCESS;
}
static LONG WINAPI my_RegDeleteValueA(HKEY h, LPCSTR name) { regval_t *v = rval(h, name, 0); if (v) v->name[0] = 0, v->key[0] = 0; return ERROR_SUCCESS; }
static LONG WINAPI my_RegDeleteKeyA(HKEY h, LPCSTR sub) { (void)h; (void)sub; return ERROR_SUCCESS; }
static LONG WINAPI my_RegEnumKeyA(HKEY h, DWORD i, LPSTR n, DWORD sz) { (void)h; (void)i; (void)n; (void)sz; return ERROR_NO_MORE_ITEMS; }
static LONG WINAPI my_RegEnumKeyExA(HKEY h, DWORD i, LPSTR n, LPDWORD sz, LPDWORD r, LPSTR c, LPDWORD cs, PFILETIME t)
{ (void)h; (void)i; (void)n; (void)sz; (void)r; (void)c; (void)cs; (void)t; return ERROR_NO_MORE_ITEMS; }
static LONG WINAPI my_RegSetValueA(HKEY h, LPCSTR sub, DWORD type, LPCSTR d, DWORD n)
{ HKEY k; my_RegCreateKeyA(h, sub, &k); return my_RegSetValueExA(k, NULL, 0, type, (const BYTE *)d, n); }
static LONG WINAPI my_RegQueryValueA(HKEY h, LPCSTR sub, LPSTR d, PLONG n)
{
    HKEY k; if (my_RegOpenKeyExA(h, sub, 0, KEY_READ, &k)) return ERROR_FILE_NOT_FOUND;
    DWORD l = n ? (DWORD)*n : 0; LONG r = my_RegQueryValueExA(k, NULL, NULL, NULL, (LPBYTE)d, &l); if (n) *n = (LONG)l; return r;
}

/* ---- coverage: one-shot INT3 at listed entries ---- */
static uint32_t *g_cov_va; static uint8_t *g_cov_orig; static uint32_t *g_cov_hit; static int g_cov_n;
static int cov_find(uint32_t va)
{ int lo = 0, hi = g_cov_n - 1; while (lo <= hi) { int m = (lo + hi) / 2; if (g_cov_va[m] == va) return m; if (g_cov_va[m] < va) lo = m + 1; else hi = m - 1; } return -1; }
/* a listed `call r/m32` (FF /2) also records where it goes: up to 6 targets over its first 200 hits, the call itself emulated so
 * the INT3 can stay → coverage.txt "site frame > target target ..".  The truth about pointer calls (tools/port/icalls.py). */
#define ICT 6
static uint32_t (*g_ict)[ICT + 1];
static int icall_hit(int i, uint32_t a, CONTEXT *c)
{
    const uint8_t *p = (const uint8_t *)(uintptr_t)a + 1;
    uint32_t r[8] = { c->Eax, c->Ecx, c->Edx, c->Ebx, c->Esp, c->Ebp, c->Esi, c->Edi };
    int mod = *p >> 6, rm = *p & 7; p++;
    uint32_t t;
    if (mod == 3) t = r[rm];
    else {
        uint32_t ea = 0;
        if (rm == 4) {
            int sc = *p >> 6, ix = (*p >> 3) & 7, b = *p & 7; p++;
            if (b == 5 && mod == 0) { memcpy(&ea, p, 4); p += 4; } else ea = r[b];
            if (ix != 4) ea += r[ix] << sc;
        } else if (rm == 5 && mod == 0) { memcpy(&ea, p, 4); p += 4; }
        else ea = r[rm];
        if (mod == 1) ea += (int8_t)*p++;
        else if (mod == 2) { uint32_t d; memcpy(&d, p, 4); ea += d; p += 4; }
        t = G32(ea);
    }
    if (!g_ict) return 0;
    uint32_t *q = g_ict[i];
    int k = 1; while (k <= ICT && q[k] && q[k] != t) k++;
    if (k <= ICT) q[k] = t;
    if (++q[0] >= 200) return 0;   /* enough: restore the byte, run it natively from here on */
    c->Esp -= 4; G32(c->Esp) = (uint32_t)(uintptr_t)p; c->Eip = t;
    return 1;
}
static LONG CALLBACK cov_veh(EXCEPTION_POINTERS *e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT) return EXCEPTION_CONTINUE_SEARCH;
    uint32_t a = (uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress;
    int i = cov_find(a);
    if (i < 0) return EXCEPTION_CONTINUE_SEARCH;
    if (!g_cov_hit[i]) g_cov_hit[i] = g_frame + 1;
    if (g_cov_orig[i] == 0xFF && ((G8(a + 1) >> 3) & 7) == 2 && icall_hit(i, a, e->ContextRecord)) return EXCEPTION_CONTINUE_EXECUTION;
    *(volatile uint8_t *)(uintptr_t)a = g_cov_orig[i];
    e->ContextRecord->Eip = a;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static int cmpu(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return x < y ? -1 : x > y; }
static void cov_install(void)
{
    FILE *f = fopen(O.coverage, "r"); if (!f) rh_fatal("cannot read %s", O.coverage);
    unsigned v; int cap = 4096; g_cov_va = malloc(cap * 4);
    while (fscanf(f, "%x", &v) == 1) {
        rh_mod_t *m = rh_mod_by_addr(v);
        if (m && (v < m->text_lo || v >= m->text_hi)) continue;
        if (!m && !(v >= 0x05000000u && v < 0x050a8000u)) continue;   /* only the SGL maps later */
        if (g_cov_n == cap) { cap *= 2; g_cov_va = realloc(g_cov_va, cap * 4); }
        g_cov_va[g_cov_n++] = v;
    }
    fclose(f);
    qsort(g_cov_va, g_cov_n, 4, cmpu);
    g_cov_orig = malloc(g_cov_n); g_cov_hit = calloc(g_cov_n, 4); g_ict = calloc(g_cov_n, sizeof *g_ict);
    AddVectoredExceptionHandler(1, cov_veh);
    int armed = 0;
    for (int i = 0; i < g_cov_n; i++) {
        rh_mod_t *m = rh_mod_by_addr(g_cov_va[i]);
        if (!m || m->unloaded) continue;
        g_cov_orig[i] = *(uint8_t *)(uintptr_t)g_cov_va[i]; *(uint8_t *)(uintptr_t)g_cov_va[i] = 0xCC; armed++;
    }
    rh_log("coverage: %d of %d entries armed (the rest when their module maps)\n", armed, g_cov_n);
}
/* a module mapped (or re-mapped fresh) at run time: arm its entries not yet hit */
void rh_cov_on_map(uint32_t lo, uint32_t hi)
{
    for (int i = 0; i < g_cov_n; i++)
        if (g_cov_va[i] >= lo && g_cov_va[i] < hi && !g_cov_hit[i]) {
            g_cov_orig[i] = *(uint8_t *)(uintptr_t)g_cov_va[i]; *(uint8_t *)(uintptr_t)g_cov_va[i] = 0xCC;
        }
}
static void cov_dump(void)
{
    if (!g_cov_n) return;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\coverage.txt", O.rundir);
    FILE *f = fopen(p, "w"); if (!f) return;
    int hits = 0;
    for (int i = 0; i < g_cov_n; i++) if (g_cov_hit[i]) {
        fprintf(f, "%08x %u", g_cov_va[i], g_cov_hit[i] - 1); hits++;
        if (g_ict[i][0]) { fprintf(f, " >"); for (int k = 1; k <= ICT && g_ict[i][k]; k++) fprintf(f, " %08x", g_ict[i][k]); }
        fputc('\n', f);
    }
    fclose(f);
    rh_log("coverage: %d/%d hit\n", hits, g_cov_n);
}

/* ---- --watch-write VA@FRAME: hardware write watchpoints (DR0..DR3), armed at a frame ---- */
static uint32_t g_wva[4], g_wfr[4], g_wlast[4]; static int g_nw, g_warmed; static long g_whits[4];
#define WATCH_ARM_CODE 0xE0551001u
/* code addresses (retail modules' .text) found scanning up from esp: the likely return chain. `deep` scans 8192
 * dwords for up to 24 entries and marks each with its stack slot (for --trap: which stack, which frame) */
static void stack_chain_ex(char *b, size_t n, uint32_t esp, int deep)
{
    int k = 0, kmax = deep ? 160 : 6, imax = deep ? 16384 : 512; size_t o = 0; b[0] = 0;
    for (int i = 0; i < imax && k < kmax && o + 24 < n; i++) {
        uint32_t a = esp + 4u * (uint32_t)i;
        if (a >= RH_MAIN_STACK_HI) break;
        uint32_t v = *(uint32_t *)(uintptr_t)a;
        rh_mod_t *m = rh_mod_by_addr(v);
        if (m && v >= m->text_lo && v < m->text_hi) {
            o += deep ? snprintf(b + o, n - o, "%s%x@%x", k ? "<" : "", v, a) : snprintf(b + o, n - o, "%s%x", k ? "<" : "", v);
            k++;
        } else if (deep && v >= 0x01000000u && (v >> 28) != 5) {   /* a system DLL's code (named): where external code called in */
            HMODULE hm = NULL; char nm[64];
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)v, &hm) && hm &&
                hm != GetModuleHandleA(NULL) && GetModuleFileNameA(hm, nm, sizeof nm)) {
                const char *bn = strrchr(nm, '\\'); bn = bn ? bn + 1 : nm;
                o += snprintf(b + o, n - o, "%s%s+%x@%x", k ? "<" : "", bn, v - (uint32_t)(uintptr_t)hm, a);
                k++;
            }
        }
    }
}
static void stack_chain(char *b, size_t n, uint32_t esp) { stack_chain_ex(b, n, esp, 0); }
static LONG CALLBACK watch_veh(EXCEPTION_POINTERS *e)
{
    CONTEXT *c = e->ContextRecord;
    if (e->ExceptionRecord->ExceptionCode == WATCH_ARM_CODE) {
        uint32_t dr7 = 0;
        for (int i = 0; i < g_nw; i++) if (g_warmed & (1 << i)) {
            (&c->Dr0)[i] = g_wva[i];
            dr7 |= (1u << (2 * i)) | (1u << (16 + 4 * i)) | (3u << (18 + 4 * i));
        }
        c->Dr7 = dr7;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    uint32_t dr6 = c->Dr6;
    int hit = 0;
    for (int i = 0; i < g_nw; i++) if (dr6 & (1u << i)) {
        hit = 1;
        uint32_t nv = G32(g_wva[i]);
        int changed = nv != g_wlast[i]; g_wlast[i] = nv;
        if (O.watch_ext) {   /* a busy stack slot: only the writes external code makes (system / host code on the retail stack) */
            rh_mod_t *m = rh_mod_by_addr((uint32_t)c->Eip);
            if (m && !m->wrapper) continue;
            if (g_whits[i]++ < 2000) {
                char st[512]; stack_chain_ex(st, sizeof st, c->Esp, 1);
                rh_log("watch-ext %08x f%u eip=%08lx val=%08x esp=%08lx [%s]\n", g_wva[i], g_frame, c->Eip, nv, c->Esp, st);
            }
            continue;
        }
        if (g_whits[i]++ < 40 || (changed && g_whits[i] < 1000000)) {
            char st[128]; stack_chain(st, sizeof st, c->Esp);
            rh_log("watch %08x f%u eip=%08lx val=%08x [%s]\n", g_wva[i], g_frame, c->Eip, G32(g_wva[i]), st);
        }
    }
    if (!hit) return EXCEPTION_CONTINUE_SEARCH;
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void watch_arm_due(void)
{
    int arm = 0;
    for (int i = 0; i < g_nw; i++) if (!(g_warmed & (1 << i)) && g_wfr[i] == g_frame) { g_warmed |= 1 << i; arm = 1; }
    if (arm) { RaiseException(WATCH_ARM_CODE, 0, 0, NULL); rh_log("watch: armed at frame %u\n", g_frame); }
}
/* ---- --trap VA: INT3 at an instruction, registers per hit, re-armed by single-stepping ---- */
static uint32_t g_tva[8]; static int g_ntrap; static uint8_t g_torig[8]; static long g_thits[8]; static int g_trearm = -1;
static LONG CALLBACK trap_veh(EXCEPTION_POINTERS *e)
{
    CONTEXT *c = e->ContextRecord;
    uint32_t a = (uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress;
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT) {
        for (int i = 0; i < g_ntrap; i++) if (g_tva[i] == a) {
            int inwin = !O.trap_f1 || (g_frame >= O.trap_f0 && g_frame <= O.trap_f1);
            if (inwin && g_thits[i]++ < O.trap_max) {
                const uint32_t *sp = (const uint32_t *)(uintptr_t)c->Esp;
                rh_log("trap %08x f%u ret=%08x eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx"
                       " args %08x %08x %08x %08x %08x %08x\n", a, g_frame, sp[0], c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi,
                       c->Edi, c->Ebp, c->Esp, sp[1], sp[2], sp[3], sp[4], sp[5], sp[6]);
                static char st[8192]; stack_chain_ex(st, sizeof st, c->Esp, 1);
                rh_log("trap %08x chain %s\n", a, st);
                { char sd[1024]; rh_scrub_describe(sd, sizeof sd); rh_log("trap %08x scrub %s\n", a, sd); }
                if (O.trap_mem) {   /* --trap-mem ADDR: 16 dwords there (a stack struct's garbage) */
                    char mb[200]; int o = 0;
                    for (int k = 0; k < 16; k++) o += snprintf(mb + o, sizeof mb - o, " %08x", ((volatile uint32_t *)(uintptr_t)O.trap_mem)[k]);
                    rh_log("trap %08x mem %08x:%s\n", a, O.trap_mem, mb);
                }
            }
            *(volatile uint8_t *)(uintptr_t)a = g_torig[i];
            c->Eip = a; c->EFlags |= 0x100; g_trearm = i;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_SINGLE_STEP && g_trearm >= 0 && !(c->Dr6 & 0xf)) {
        *(volatile uint8_t *)(uintptr_t)g_tva[g_trearm] = 0xCC; g_trearm = -1;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
/* every access violation: where, the registers, the ebp chain (first 8; retail's own handling continues) */
/* an MSVC C++ throw (0xE06D7363): the thrown type's name from its ThrowInfo (MFC's CException family) */
static const char *cxx_type(const EXCEPTION_RECORD *r)
{
    if (r->NumberParameters < 3) return "?";
    const uint32_t *ti = (const uint32_t *)(uintptr_t)r->ExceptionInformation[2];
    if (!ti || IsBadReadPtr(ti, 16)) return "?";
    const uint32_t *cta = (const uint32_t *)(uintptr_t)ti[3];          /* ThrowInfo.pCatchableTypeArray */
    if (!cta || IsBadReadPtr(cta, 8) || !cta[0]) return "?";
    const uint32_t *ct = (const uint32_t *)(uintptr_t)cta[1];          /* first CatchableType */
    if (!ct || IsBadReadPtr(ct, 8)) return "?";
    const char *td = (const char *)(uintptr_t)ct[1];                   /* TypeDescriptor: vfptr, spare, name */
    return td && !IsBadReadPtr(td, 12) ? td + 8 : "?";
}
static LONG CALLBACK snap_veh(EXCEPTION_POINTERS *e) { return rh_snap_fault(e) ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH; }
static LONG CALLBACK crash_veh(EXCEPTION_POINTERS *e)
{
    static int n, ncxx;
    if (e->ExceptionRecord->ExceptionCode == 0xE06D7363u && ncxx++ < 16) {
        char b[160]; int o = 0; uint32_t *fp = (uint32_t *)(uintptr_t)e->ContextRecord->Ebp;
        for (int i = 0; i < 8 && fp && !IsBadReadPtr(fp, 8); i++, fp = (uint32_t *)(uintptr_t)fp[0]) o += snprintf(b + o, sizeof b - o, " %08x", fp[1]);
        rh_log("C++ throw f%u %s at %08x callers%s\n", g_frame, cxx_type(e->ExceptionRecord),
               (unsigned)(uintptr_t)e->ExceptionRecord->ExceptionAddress, b);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    DWORD xc = e->ExceptionRecord->ExceptionCode;   /* AV + the faults that otherwise end a run with no trace */
    if ((xc != EXCEPTION_ACCESS_VIOLATION && xc != EXCEPTION_ILLEGAL_INSTRUCTION && xc != EXCEPTION_PRIV_INSTRUCTION &&
         xc != EXCEPTION_STACK_OVERFLOW) || n++ >= 8) return EXCEPTION_CONTINUE_SEARCH;
    if (xc != EXCEPTION_ACCESS_VIOLATION) rh_log("fault %08lx f%u at %08x (below: its registers)\n", (unsigned long)xc, g_frame,
                                                  (unsigned)(uintptr_t)e->ExceptionRecord->ExceptionAddress);
    CONTEXT *c = e->ContextRecord;
    char b[160]; int o = 0; uint32_t *fp = (uint32_t *)(uintptr_t)c->Ebp;
    uintptr_t lo = c->Esp, hi = c->Esp + 0x100000;
    for (int i = 0; i < 8 && (uintptr_t)fp >= lo && (uintptr_t)fp + 8 <= hi && !((uintptr_t)fp & 3); i++, fp = (uint32_t *)(uintptr_t)fp[0])
        o += snprintf(b + o, sizeof b - o, " %08x", fp[1]);
    uint32_t ret = !IsBadReadPtr((void *)(uintptr_t)c->Esp, 4) ? *(uint32_t *)(uintptr_t)c->Esp : 0;
    rh_log("AV f%u at %08x [esp]=%08x (%s %08lx) eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx esp=%08lx ebp=%08lx callers%s\n",
           g_frame, (unsigned)(uintptr_t)e->ExceptionRecord->ExceptionAddress, ret,
           e->ExceptionRecord->ExceptionInformation[0] ? "write" : "read", (unsigned long)e->ExceptionRecord->ExceptionInformation[1],
           c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Esp, c->Ebp, b);
    /* the top of the stack: code addresses (retail modules, or rhost's own .text) marked '*' */
    char sb[640]; int so = 0;
    for (int i = 0; i < 32 && !IsBadReadPtr((void *)(uintptr_t)(c->Esp + 4 * i), 4); i++) {
        uint32_t v = *(uint32_t *)(uintptr_t)(c->Esp + 4 * i);
        rh_mod_t *m = rh_mod_by_addr(v);
        int code = (m && v >= m->text_lo && v < m->text_hi) || (v >= 0x05400000u && v < 0x07200000u);
        so += snprintf(sb + so, sizeof sb - so, " %08x%s", v, code ? "*" : "");
    }
    rh_log("  stack:%s\n", sb);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ---- the MFC handle maps hash by handle VALUE (CMapPtrToPtr: bucket = (key >> 4) % size at 0x64ee68 /
 * 0x64eea2 / 0x64ef25 — GetAssocAt, GetValueAt, RemoveKey): HWND / HMENU / HDC values are numbered by the
 * window session, so the buckets (and the chains' order) differed run to run. The three sites hash a
 * deterministic sequence number per distinct key instead (first-seen order: a pure function of retail's
 * calls); the chains still compare the real key, so every lookup is unchanged — only bucket placement
 * (and so iteration order) moves. --no-mfc-hash-fix keeps retail's hash. */
#define KEYSEQ_N 65536
static uint32_t g_keyseq_k[KEYSEQ_N], g_keyseq_v[KEYSEQ_N], g_nkeyseq;
static uint32_t __cdecl key_seq(uint32_t key)
{
    uint32_t h = (key * 2654435761u) >> 16;
    for (uint32_t i = 0; i < KEYSEQ_N; i++) {
        uint32_t k = (h + i) & (KEYSEQ_N - 1);
        if (g_keyseq_v[k] && g_keyseq_k[k] == key) return g_keyseq_v[k];
        if (!g_keyseq_v[k]) {
            if (g_nkeyseq >= KEYSEQ_N - 1024) rh_fatal("mfc-hash-fix: key table full");
            g_keyseq_k[k] = key; g_keyseq_v[k] = ++g_nkeyseq;
            return g_keyseq_v[k];
        }
    }
    return 0;
}
/* ---- uninit-fix (quirk #105; OpenSummoners' site D, its quirk #130): retail reads UNINITIALIZED HEAP ----
 * The building-interior scene object (`new`ed at game start, 0x5c94f0 runs it per frame) never initializes its
 * mode +0x1d30: a fresh building screen reads whatever the heap left there. The owner's Windows heap leaves
 * <= 0 (nothing happens); rhost's arena reused a block whose previous owner (0x54f442, frame 332) stored a heap
 * pointer there, so the tavern-animation path ran without its frame array (0x46b710 never allocated it) and
 * wrote through NULL at 0x46b49d — the first recording crashed on its first building click. Zero every block
 * retail is handed: rh_heap's arena (HeapAlloc: > the SBH threshold) and every module's MSVC6
 * ___sbh_alloc_block (each links its own CRT), through a fixed-VA asm stub (no host frames on retail's
 * stack). --no-uninit-fix = raw. */
static const struct { const char *mod; uint32_t ida_base, va; } SBH_ALLOC[] = {   /* IDA export VAs */
    { "Patrician3.exe", 0x00400000u, 0x00640586u }, { "ddraw_Dll.dll", 0x05000000u, 0x050375f5u },
    { "Archiver.dll", 0x10000000u, 0x1000a406u }, { "AIM.dll", 0x10000000u, 0x10014991u }, { "VTO.dll", 0x10000000u, 0x10007bdbu },
};
static int g_uninit_on;
static void __cdecl sbh_note(uint32_t size, uint32_t ptr)
{
    const uint32_t *sp = &size;
    __asm__("" : "+r"(sp));
    rh_alloc_note('s', size, ptr, sp + 10);          /* past size, ptr and the pushad: the stub's return address */
}
void rh_uninit_on_map(const rh_mod_t *m)
{
    if (!g_uninit_on || m->wrapper) return;
    for (size_t i = 0; i < sizeof SBH_ALLOC / sizeof *SBH_ALLOC; i++) {
        if (_stricmp(m->name, SBH_ALLOC[i].mod)) continue;
        uint32_t va = m->base + (SBH_ALLOC[i].va - SBH_ALLOC[i].ida_base);
        static const uint8_t pro[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14 };   /* push ebp; mov ebp,esp; sub esp,14h */
        if (va < m->text_lo || va >= m->text_hi || memcmp((void *)(uintptr_t)va, pro, sizeof pro)) {
            rh_log("uninit-fix: %s ___sbh_alloc_block %08x: not the expected prologue, not hooked\n", m->name, va);
            return;
        }
        void *body = make_trampoline(va, sizeof pro);
        /* stub: push [esp+4]; call sbh (its body); add esp,4; test eax,eax; jz done; push edi; push ecx; mov edi,eax;
         *       mov ecx,[esp+12]; push eax; xor eax,eax; test ecx,ecx; jle skip; rep stosb; skip: pop eax;
         *       pop ecx; pop edi; done: ret */
        uint8_t *s = g_stub_top, *p = s;
        *p++ = 0xFF; *p++ = 0x74; *p++ = 0x24; *p++ = 0x04;
        *p++ = 0xE8; *(int32_t *)p = (int32_t)((uint32_t)(uintptr_t)body - ((uint32_t)(uintptr_t)p + 4)); p += 4;
        *p++ = 0x83; *p++ = 0xC4; *p++ = 0x04;
        if (O.alloc_log) {                          /* pushad; push eax; push [esp+40]; call sbh_note; add esp,8; popad */
            *p++ = 0x60; *p++ = 0x50; *p++ = 0xFF; *p++ = 0x74; *p++ = 0x24; *p++ = 0x28;
            *p++ = 0xE8; *(int32_t *)p = (int32_t)((uint32_t)(uintptr_t)sbh_note - ((uint32_t)(uintptr_t)p + 4)); p += 4;
            *p++ = 0x83; *p++ = 0xC4; *p++ = 0x08; *p++ = 0x61;
        }
        *p++ = 0x85; *p++ = 0xC0;
        *p++ = 0x74; *p++ = 20;
        *p++ = 0x57; *p++ = 0x51; *p++ = 0x89; *p++ = 0xC7;
        *p++ = 0x8B; *p++ = 0x4C; *p++ = 0x24; *p++ = 0x0C;
        *p++ = 0x50; *p++ = 0x31; *p++ = 0xC0;
        *p++ = 0x85; *p++ = 0xC9; *p++ = 0x7E; *p++ = 0x02;
        *p++ = 0xF3; *p++ = 0xAA;
        *p++ = 0x58; *p++ = 0x59; *p++ = 0x5F;
        *p++ = 0xC3;
        g_stub_top = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
        rh_entry_jmp(va, s, sizeof pro);
        rh_log("uninit-fix: %s ___sbh_alloc_block %08x zeroes its blocks (entry patch, stub %08x)\n", m->name, va, (uint32_t)(uintptr_t)s);
        return;
    }
}
static void uninit_fix_install(void)
{
    rh_heap_zero_alloc = 1;
    g_uninit_on = 1;
    for (int i = 0; i < g_nmods; i++) if (!g_mods[i].unloaded) rh_uninit_on_map(&g_mods[i]);
}
static int mfc_hash_fix_install(void)
{
    static const struct { uint32_t va; uint8_t reg; } SITES[] = { { 0x64ee64u, 0xC6 /* esi */ }, { 0x64ee9eu, 0xC7 /* edi */ }, { 0x64ef21u, 0xC7 } };
    int n = 0;
    for (size_t i = 0; i < sizeof SITES / sizeof *SITES; i++) {
        uint8_t *q = (uint8_t *)(uintptr_t)SITES[i].va;
        int a = q[0] == 0x8B && q[1] == SITES[i].reg && q[2] == 0x33 && q[3] == 0xD2;            /* mov eax,reg; xor edx,edx */
        int b = q[0] == 0x33 && q[1] == 0xD2 && q[2] == 0x8B && q[3] == SITES[i].reg;            /* xor edx,edx; mov eax,reg */
        if ((!a && !b) || q[4] != 0xC1 || q[5] != 0xE8 || q[6] != 0x04) { rh_log("mfc-hash-fix: site %08x mismatch\n", SITES[i].va); continue; }
        /* stub: mov eax,reg; push ecx; push edx; push eax; call key_seq; add esp,4; pop edx; pop ecx; xor edx,edx; ret */
        uint8_t *c = stub_page(), *o = c;
        *o++ = 0x8B; *o++ = SITES[i].reg;
        *o++ = 0x51; *o++ = 0x52; *o++ = 0x50;
        *o++ = 0xE8; *(int32_t *)o = (int32_t)((uint32_t)(uintptr_t)key_seq - ((uint32_t)(uintptr_t)o + 4)); o += 4;
        *o++ = 0x83; *o++ = 0xC4; *o++ = 0x04;
        *o++ = 0x5A; *o++ = 0x59;
        *o++ = 0x33; *o++ = 0xD2;
        *o++ = 0xC3;
        g_stub_top = (uint8_t *)(((uintptr_t)o + 15) & ~(uintptr_t)15);
        q[0] = 0xE8; *(int32_t *)(q + 1) = (int32_t)((uint32_t)(uintptr_t)c - (SITES[i].va + 5)); q[5] = 0x90; q[6] = 0x90;
        n++;
    }
    return n;
}

/* ---- engine hooks ---- */
static void __cdecl pre_present(void);
static uint32_t g_getptd;            /* the CRT's _getptd (srand's first instruction calls it) */
static void __cdecl my_srand(unsigned s)
{
    rh_log("srand(%08x)%s (frame %u)\n", s, O.has_seed ? " -> pinned" : "", g_frame);
    ((uint32_t *(__cdecl *)(void))(uintptr_t)g_getptd)()[5] = O.has_seed ? O.seed : s;      /* _holdrand = ptd+0x14 */
}
/* rhost's takeovers of engine functions: entry patches, so port code gets them too. The expected bytes are checked. */
static void engine_entry(uint32_t va, const uint8_t *want, int len, const char *what)
{
    if (memcmp((void *)(uintptr_t)va, want, (size_t)len)) rh_fatal("%s: %08x does not start as expected", what, va);
}
static void engine_hooks_install(void)
{
    static const uint8_t present[6] = { 0xFF, 0x25, 0xE8, 0xA9, 0x6D, 0x00 };   /* jmp [0x6da9e8] */
    engine_entry(VA_SWAP_THUNK, present, 6, "present");
    rh_entry_jmp(VA_SWAP_THUNK, make_stub(pre_present, 0x6da9e8u), 6);
    static const uint8_t srnd[1] = { 0xE8 };                                    /* call _getptd */
    engine_entry(VA_SRAND, srnd, 1, "srand");
    g_getptd = VA_SRAND + 5 + G32(VA_SRAND + 1);
    rh_entry_jmp(VA_SRAND, (void *)my_srand, 5);
    rh_log("hooks: present, srand at their entries\n");
}
/* --turn-ms N: the limiter's 20 ms become N, so the same time takes more turns.  --sim-rng: the world's ticks draw from a random stream of their own, so that
 * more turns (more draws by the pictures) leave them alone.  --attach DLL: the mod loader inside this run (docs/findings/frame-rate.md); without it,
 * <rundir>\loader\winmm.dll is attached when it is there (rhost.py --attach stages it: the command line stays the same) */
static uint32_t g_sim_rand = 0x1234567;
static int (__attribute__((thiscall)) *g_advance)(void *, uint32_t, uint32_t);
static int __attribute__((thiscall)) sim_advance(void *w, uint32_t a, uint32_t b)
{
    uint32_t *r = ((uint32_t *(__cdecl *)(void))(uintptr_t)g_getptd)() + 5, pictures = *r;
    *r = g_sim_rand;
    int v = g_advance(w, a, b);
    g_sim_rand = *r; *r = pictures;
    return v;
}
static void pace_install(void)
{
    if (O.turn_ms) {
        static const uint8_t cmp[3] = { 0x83, 0xF9, 20 }, add[3] = { 0x83, 0xC0, 20 };
        engine_entry(0x4bd1a9u, cmp, 3, "turn-ms"); engine_entry(0x4bd1b0u, add, 3, "turn-ms");
        *(uint8_t *)0x4bd1ab = *(uint8_t *)0x4bd1b2 = (uint8_t)O.turn_ms;
    }
    if (O.sim_rng) {
        static const uint8_t adv[6] = { 0x8B, 0x44, 0x24, 0x04, 0x53, 0x55 };
        engine_entry(0x530e80u, adv, 6, "sim-rng");
        uint8_t *c = stub_page();
        memcpy(c, adv, 6); c[6] = 0xE9; *(int32_t *)(c + 7) = (int32_t)(0x530e86u - ((uint32_t)(uintptr_t)c + 11));
        g_stub_top = c + 16;
        g_advance = (void *)c;
        rh_entry_jmp(0x530e80u, (void *)sim_advance, 6);
    }
}
static int g_probe_len = 5;
/* --rng-log: "kind frame state-before < who < who .." per draw, in order.  c = the CRT's rand, g = rng_next (a generator object),
 * b = battle_rand.  Goes in front of whatever stands at the entry (retail's code or the jmp to a port), so both runs log alike;
 * rhost.py rngdiff reads two of them */
static void __cdecl rng_note(int kind, uint32_t ecx, const uint32_t *esp)
{
    static FILE *f; static long n; static int busy;
    if (busy || rh_in_fiber() || (uint32_t)(uintptr_t)esp < RH_MAIN_STACK_LO || (uint32_t)(uintptr_t)esp >= RH_MAIN_STACK_HI) return;
    busy = 1;
    if (!f) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\rng.txt", O.rundir); f = fopen(p, "w"); setvbuf(f, NULL, _IOFBF, 1 << 16); }
    uint32_t s = kind == 'c' ? rh_retail_rng() : kind == 'g' ? G32(ecx) : G32(ecx + 0xadc);
    if (n >= 6000000) {                                 /* a GB of text: from here on one hash per 100,000 draws */
        static uint32_t h = 2166136261u;
        h = (h ^ (uint32_t)kind) * 16777619u; h = (h ^ g_frame) * 16777619u; h = (h ^ s) * 16777619u;
        if (++n % 100000 == 0) fprintf(f, "h f%u %08x\n", g_frame, h);
        busy = 0;
        return;
    }
    char b[1100];
    rh_who(b, sizeof b, esp, 5);
    fprintf(f, "%c f%u %08x%s\n", kind, g_frame, s, b); n++;
    busy = 0;
}
static void rng_log_install(void)
{
    static const struct { uint32_t va; int len; char kind; uint8_t want; } R[] = {
        { 0x639c03u, 5, 'c', 0xE8 }, { 0x46c350u, 7, 'g', 0x8B }, { 0x60d259u, 6, 'b', 0x8B } };
    for (size_t i = 0; i < sizeof R / sizeof *R; i++) {
        uint8_t *q = (uint8_t *)(uintptr_t)R[i].va;
        uint32_t next = R[i].va + 5 + G32(R[i].va + 1);                     /* of an E8 / E9 */
        if (q[0] != 0xE9 && q[0] != R[i].want) rh_fatal("rng-log: %08x does not start as expected", R[i].va);
        uint8_t *body = q[0] == 0x8B ? make_trampoline(R[i].va, R[i].len) : NULL, *s = stub_page(), *p = s;
        /* pushfd; pushad; lea eax,[esp+36]; push eax; push ecx; push kind; call rng_note; add esp,12; popad; popfd */
        *p++ = 0x9C; *p++ = 0x60; *p++ = 0x8D; *p++ = 0x44; *p++ = 0x24; *p++ = 0x24; *p++ = 0x50; *p++ = 0x51;
        *p++ = 0x6A; *p++ = (uint8_t)R[i].kind;
        *p++ = 0xE8; *(int32_t *)p = (int32_t)((uint32_t)(uintptr_t)rng_note - ((uint32_t)(uintptr_t)p + 4)); p += 4;
        *p++ = 0x83; *p++ = 0xC4; *p++ = 0x0C; *p++ = 0x61; *p++ = 0x9D;
        uint32_t to = q[0] == 0xE9 ? next : (uint32_t)(uintptr_t)body;
        if (q[0] == 0xE8) {                                                 /* rand: call _getptd, then its second instruction */
            *p++ = 0xE8; *(int32_t *)p = (int32_t)(next - ((uint32_t)(uintptr_t)p + 4)); p += 4;
            to = R[i].va + 5;
        }
        *p++ = 0xE9; *(int32_t *)p = (int32_t)(to - ((uint32_t)(uintptr_t)p + 4)); p += 4;
        g_stub_top = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
        rh_entry_jmp(R[i].va, s, 5);
    }
    rh_log("rng-log: rand, rng_next, battle_rand\n");
}
static uint32_t g_probe_esp;
static uint8_t g_probe_stk[65536] __attribute__((aligned(16)));
static void __cdecl probe_note(void)
{
    static FILE *f;
    if (!f) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\probe.txt", O.rundir); f = fopen(p, "w"); }
    fprintf(f, "probe f%u esp=%08x", g_frame, g_probe_esp);
    for (uint32_t i = 0; i < O.probe_n; i++) fprintf(f, " %08x", G32(g_probe_esp + (uint32_t)O.probe_off[i]));
    fputc('\n', f);
}
static void probe_install(uint32_t va, int len)
{
    uint8_t *q = (uint8_t *)(uintptr_t)va;
    uint32_t to = q[0] == 0xE9 ? va + 5 + G32(va + 1) : (uint32_t)(uintptr_t)make_trampoline(va, len);
    uint8_t *s = stub_page(), *p = s;
    *p++ = 0x89; *p++ = 0x25; *(uint32_t *)p = (uint32_t)(uintptr_t)&g_probe_esp; p += 4;                    /* mov [g_probe_esp], esp */
    *p++ = 0xBC; *(uint32_t *)p = (uint32_t)(uintptr_t)(g_probe_stk + sizeof g_probe_stk - 64); p += 4;      /* mov esp, our stack */
    *p++ = 0x9C; *p++ = 0x60;
    *p++ = 0xE8; *(int32_t *)p = (int32_t)((uint32_t)(uintptr_t)probe_note - ((uint32_t)(uintptr_t)p + 4)); p += 4;
    *p++ = 0x61; *p++ = 0x9D;
    *p++ = 0x8B; *p++ = 0x25; *(uint32_t *)p = (uint32_t)(uintptr_t)&g_probe_esp; p += 4;
    *p++ = 0xE9; *(int32_t *)p = (int32_t)(to - ((uint32_t)(uintptr_t)p + 4)); p += 4;
    g_stub_top = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
    rh_entry_jmp(va, s, len);
}
uint32_t rh_retail_rng(void)
{
    uint32_t idx = G32(VA_TLSINDEX);
    if (!idx || idx >= 1088 || rh_in_fiber()) return 0;
    uint32_t ptd = (uint32_t)(uintptr_t)TlsGetValue(idx);
    return ptd ? G32(ptd + 0x14) : 0;
}

static void finish(const char *why);
void rh_finish(const char *why) { finish(why); }
static LARGE_INTEGER g_t0, g_qf;
static int is_dump_frame(uint32_t f) { for (int i = 0; i < O.n_dump; i++) if (O.dump_at[i] == f) return 1; return 0; }
static void dump_now(const char *tag) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\state_%s.rhs", O.rundir, tag); rh_state_dump(p); }
static uint64_t g_fb_chain = 0xcbf29ce484222325ull; static uint32_t g_fb_n;
static void watch_str(char *wb, size_t n)
{
    size_t wo = 0; wb[0] = 0;
    for (int i = 0; i < O.n_watch; i++) wo += snprintf(wb + wo, n - wo, " %x=%d", O.watch[i], (int)G32(O.watch[i]));
}

/* --fb-log: fb.txt, a line per frame: its number, the hash of the picture, the one without the rectangles of --fb-mask (two runs that differ only there
 * show it) and the picture's size */
static void fb_log_frame(void)
{
    static FILE *f;
    uint64_t all, masked;
    if (!f) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\fb.txt", O.rundir); f = fopen(p, "w"); }
    uint32_t size;
    if (f && rh_fb_hash_masked(&all, &masked, O.fb_mask, O.n_fb_mask, &size))
        fprintf(f, "%u %016llx %016llx %ux%u\n", g_frame, (unsigned long long)all, (unsigned long long)masked, size >> 16, size & 0xffff);
    if (f) fflush(f);
}

/* runs at the call of sgl_SwapBuffer (the frame's back buffer is complete): frame g_frame ends */
static void __cdecl pre_present(void)
{
    if (g_finished) return;
    if (g_shx_phase) rh_shx_effect("the present");
    if (g_nw) watch_arm_due();
    char t[32]; snprintf(t, sizeof t, "f%06u", g_frame);
    if (is_dump_frame(g_frame)) dump_now(t);
    for (int i = 0; i < O.n_shot; i++) if (O.shot_at[i] == g_frame) rh_shot(t);
    if (O.shot_every && g_frame % O.shot_every == 0) rh_shot(t);
    for (int i = 0; i < O.n_range; i++)
        if (g_frame >= O.shot_range[i].a && g_frame <= O.shot_range[i].b && (g_frame - O.shot_range[i].a) % O.shot_range[i].n == 0) { rh_shot(t); break; }
    if (O.log_every && g_frame % O.log_every == 0) {
        uint16_t cw; __asm__ volatile("fnstcw %0" : "=m"(cw));
        char wb[256]; watch_str(wb, sizeof wb);
        rh_log("frame %u vclock=%u rng=%08x cw=%04x creep=%u kh=%u/%ld mouse=%d,%d%s\n", g_frame, g_vclock, rh_retail_rng(), cw,
               g_creep_total, rh_handles_issued(), rh_handles_live(), (int)G32(VA_MOUSE_X), (int)G32(VA_MOUSE_Y), wb);
    }
    rh_ddraw_census_frame();
    if (O.fb_hash) { uint64_t fh; if (rh_fb_hash(&fh)) { g_fb_chain = (g_fb_chain ^ fh) * 0x100000001b3ull; g_fb_n++; } }
    if (O.fb_log) fb_log_frame();
    if (O.hash_every && g_frame % O.hash_every == 0) {
        rh_hash_t h; rh_state_hash(&h);
        char fb[48] = "";
        if (O.fb_hash) snprintf(fb, sizeof fb, " fb=%016llx", (unsigned long long)g_fb_chain);
        rh_log("hash f%u full=%016llx sem=%016llx cmp=%016llx masked=%u%s\n", g_frame, (unsigned long long)h.full,
               (unsigned long long)h.semantic, (unsigned long long)h.cmp, h.masked, fb);
    }
    if (O.oracle && g_frame == 2) { rh_oracle_run(O.oracle); finish("oracle"); return; }
    if (g_frame >= O.frames) finish("frames");
    g_frame++; rh_port_frame(g_frame);
    rh_thread_frame();
    rh_input_frame(g_frame);
    if (O.realtime) {
        LARGE_INTEGER q; QueryPerformanceCounter(&q);
        double due = g_frame * 20.0, now = (q.QuadPart - g_t0.QuadPart) * 1000.0 / g_qf.QuadPart;
        if (due > now + 1) Sleep((DWORD)(due - now));
    }
    rh_scrub_iat();      /* imports (re)patched since (the wrapper at SetCooperativeLevel, a fresh SGL map) */
    rh_scrub_here();     /* this hook ran host code on the retail stack */
}


/* ---- the main-loop coroutine: host work at iteration boundaries on its own stack ----
 * main_loop_driver (0x4b70c0) is `do ret = main_loop_body(); while (ret == -1); return ret` with ONE call site
 * (0x4b70c5, ecx = 0x6da5f0). It is entered from CWinApp::Run AND, re-entrantly, from inside main_loop_body by every
 * modal screen (the new-game / load screens, menu scenes, mission loads: 0x430570, 0x43c090, 0x43c5f0, 0x43d030,
 * 0x498760) — a nested loop. Its call of the body lands in hook_loop_entry; the host is a coroutine on its own stack
 * that calls the body itself, on the game stack with ESP exactly where the unhooked call puts it, once per rh_step().
 * A stack of game contexts (one per nesting level) tells where each level's driver is:
 *   enter_body(d)    call the body at level d → it returns (EV_RETURN, g_loop_ret), or a modal screen enters a
 *                    nested driver first (EV_ENTER: level d+1 pushed — the level-d iteration is suspended in it);
 *   resume_caller(d) the level-d driver returns g_loop_ret to its caller (a modal screen closing; -3 at the top level:
 *                    a scene switch) → the caller enters a driver again (EV_ENTER: level d anew), or level d-1's body
 *                    returns (EV_RETURN for d-1).
 * Between two body calls of level d nothing of retail's is live but the frames of the level-d driver and above: a
 * savestate (rh_snap.c) saves [gesp, top) + the context stack, and restores only at the same level / stack. The
 * per-frame work stays in the present hook (pre_present). (openrecet's tick coroutine, made re-entrant for P3.) */
static void attach_loader(void)                             /* once */
{
    static char staged[MAX_PATH];
    if (!O.attach) {
        snprintf(staged, sizeof staged, "%s\\loader\\winmm.dll", O.rundir);
        if (GetFileAttributesA(staged) == INVALID_FILE_ATTRIBUTES) return;
        O.attach = staged;
    }
    HMODULE m = LoadLibraryA(O.attach);
    void (*go)(void) = m ? (void (*)(void))GetProcAddress(m, (LPCSTR)1000) : NULL;
    if (!go) rh_fatal("--attach %s: error %lu", O.attach, GetLastError());
    go();
    rh_log("attached: %s\n", O.attach);
}
#define VA_LOOP_BODY 0x004b8a40u    /* its entry carries the jmp to hook_loop_entry: retail's driver and a ported one alike */
uint32_t g_loop_body;                /* what enter_body calls: retail's body behind its entry patch, or the port's (rh_port.c) */
void rh_loop_set_body(const void *fn) { g_loop_body = (uint32_t)(uintptr_t)fn; }
#define HOST_STACK_SZ 0x200000u
#define MAX_LEVELS 16
typedef struct { uint32_t gesp, gret, gregs[4], gseh; } gctx_t;
static gctx_t g_ctx[MAX_LEVELS]; static int g_depth = -1;          /* the current level (in savestates) */
uint32_t g_new_gesp, g_new_gret, g_new_gregs[4];                   /* hook_loop_entry fills these */
uint32_t g_cur_gesp, g_cur_gret, g_cur_gregs[4];                   /* the context the next switch enters */
uint32_t g_how, g_loop_ret, g_hesp, g_iter;
#define EV_ENTER 1
#define EV_RETURN 2
static uint32_t g_hstack_lo, g_hstack_hi, g_hseh = 0xffffffffu, g_glimit;
void rh_game_stack(uint32_t *lo, uint32_t *n) { *lo = g_ctx[g_depth].gesp; *n = MAIN_STACK_HI - g_ctx[g_depth].gesp; }
int rh_loop_depth(void) { return g_depth; }
static uint32_t tib_seh(void) { return (uint32_t)(uintptr_t)((NT_TIB *)NtCurrentTeb())->ExceptionList; }
static void tib_set(uint32_t lo, uint32_t hi, uint32_t seh)
{
    NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
    tib->StackBase = (void *)(uintptr_t)hi; tib->StackLimit = (void *)(uintptr_t)lo; tib->ExceptionList = (void *)(uintptr_t)seh;
}
void __cdecl loop_entry_effect(void) { rh_shx_effect("a nested main loop"); }
__attribute__((naked)) static void hook_loop_entry(void)
{
    __asm__("cmpl $0, _g_shx_phase\n\t je 1f\n\t"           /* inside a shadowed call (rh_shx.c): a nested main loop ends its compare */
            "pushal\n\t call _loop_entry_effect\n\t popal\n\t"
            "1: popl _g_new_gret\n\t"
            "movl %ebx, _g_new_gregs\n\t movl %esi, _g_new_gregs+4\n\t movl %edi, _g_new_gregs+8\n\t movl %ebp, _g_new_gregs+12\n\t"
            "movl %esp, _g_new_gesp\n\t"
            "movl $1, _g_how\n\t"
            "movl _g_hesp, %esp\n\t"
            "popl %ebp\n\t popl %edi\n\t popl %esi\n\t popl %ebx\n\t"
            "ret");                                     /* into host_main (first time) / out of enter_body / resume_caller */
}
__attribute__((naked)) static void enter_body(void)    /* host → main_loop_body at g_cur_* → host (EV_RETURN or EV_ENTER) */
{
    __asm__("pushl %ebx\n\t pushl %esi\n\t pushl %edi\n\t pushl %ebp\n\t"
            "movl %esp, _g_hesp\n\t"
            "movl _g_cur_gesp, %esp\n\t"
            "movl _g_cur_gregs, %ebx\n\t movl _g_cur_gregs+4, %esi\n\t movl _g_cur_gregs+8, %edi\n\t movl _g_cur_gregs+12, %ebp\n\t"
            "movl $0x6da5f0, %ecx\n\t"
            "movl _g_loop_body, %eax\n\t"
            "call *%eax\n\t"
            "movl %eax, _g_loop_ret\n\t"                /* a body returned: whichever host switch is pending gets it */
            "movl $2, _g_how\n\t"
            "movl _g_hesp, %esp\n\t"
            "popl %ebp\n\t popl %edi\n\t popl %esi\n\t popl %ebx\n\t"
            "ret");
}
__attribute__((naked)) static void resume_caller(void) /* host → the driver at g_cur_* returns g_loop_ret → host */
{
    __asm__("pushl %ebx\n\t pushl %esi\n\t pushl %edi\n\t pushl %ebp\n\t"
            "movl %esp, _g_hesp\n\t"
            "movl _g_cur_gesp, %esp\n\t"
            "movl _g_cur_gregs, %ebx\n\t movl _g_cur_gregs+4, %esi\n\t movl _g_cur_gregs+8, %edi\n\t movl _g_cur_gregs+12, %ebp\n\t"
            "movl _g_loop_ret, %eax\n\t"
            "jmp *_g_cur_gret");
}
static void ctx_load(int d) { g_cur_gesp = g_ctx[d].gesp; g_cur_gret = g_ctx[d].gret; memcpy(g_cur_gregs, g_ctx[d].gregs, sizeof g_cur_gregs); }
static void ctx_push_new(int d, uint32_t seh)
{
    if (d >= MAX_LEVELS) rh_fatal("main loop nested deeper than %d", MAX_LEVELS);
    g_ctx[d].gesp = g_new_gesp; g_ctx[d].gret = g_new_gret; memcpy(g_ctx[d].gregs, g_new_gregs, sizeof g_new_gregs); g_ctx[d].gseh = seh;
    g_depth = d;
}
/* back on the host after a switch: EV_ENTER pushes the new level (at depth `d_enter`); EV_RETURN is the body result */
static void came_back(int d_enter)
{
    uint32_t seh = tib_seh();
    tib_set(g_hstack_lo, g_hstack_hi, g_hseh);
    if (g_how == EV_ENTER) ctx_push_new(d_enter, seh);
}
static void boundary(void)
{
    rh_snap_selftest();                                 /* --snap-test (rh_live.c) */
}
/* one main-loop iteration at the current level: boundary to boundary (the next one may be one level deeper: a modal
 * screen opened — or shallower: it closed) */
void rh_step(void)
{
    if (O.live) rh_text_begin();
    int d = g_depth;
    ctx_load(d);
    tib_set(g_glimit, MAIN_STACK_HI, g_ctx[d].gseh); enter_body(); came_back(d + 1);
    g_iter++;
    while (g_how == EV_RETURN && g_loop_ret != 0xffffffffu) {   /* level d's driver returns to its caller */
        if (O.log_every) rh_log("main loop level %d returns %d at frame %u (iter %u)\n", d, (int)g_loop_ret, g_frame, g_iter);
        ctx_load(d);
        tib_set(g_glimit, MAIN_STACK_HI, g_ctx[d].gseh); resume_caller(); came_back(d);   /* EV_ENTER: level d anew */
        if (g_how == EV_RETURN) d--;                    /* level d-1's body returned: its iteration ends */
        if (d < 0) rh_fatal("main loop: the top level's body returned");
        g_depth = d;
    }
    boundary();
}
static void host_main(void)
{
    came_back(0);                                       /* the first entry (from CWinApp::Run): level 0 */
    boundary();
    if (O.live) rh_live_main();                         /* serves commands; calls rh_step() itself; never returns */
    for (;;) rh_step();
}
static void host_stack_init(void)
{
    uint8_t *st = VirtualAlloc(NULL, HOST_STACK_SZ, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!st) rh_fatal("cannot allocate the host stack");
    g_hstack_lo = (uint32_t)(uintptr_t)st; g_hstack_hi = g_hstack_lo + HOST_STACK_SZ;
    g_glimit = MAIN_STACK_LO + STACK_GUARD;
    uint32_t *sp = (uint32_t *)(uintptr_t)(g_hstack_hi - 64);
    *--sp = 0;                                          /* host_main's (never used) return address */
    *--sp = (uint32_t)(uintptr_t)host_main;             /* hook_loop_entry's first `ret` */
    sp -= 4;                                            /* ebx esi edi ebp */
    g_hesp = (uint32_t)(uintptr_t)sp;
    rh_handles_mmio_snap_register();
    rh_snap_register("loop.ctx", g_ctx, sizeof g_ctx); rh_snap_register("loop.depth", &g_depth, sizeof g_depth);
    rh_snap_register("loop.result", &g_loop_ret, sizeof g_loop_ret);
    rh_snap_register("loop.iter", &g_iter, sizeof g_iter);
    rh_snap_register("frame", (void *)&g_frame, sizeof g_frame);
    rh_snap_register("vclock", &g_vclock, sizeof g_vclock); rh_snap_register("creep", &g_creep_total, sizeof g_creep_total);
    rh_snap_register("fb.chain", &g_fb_chain, sizeof g_fb_chain); rh_snap_register("fb.n", &g_fb_n, sizeof g_fb_n);
    rh_snap_register("keyseq.k", g_keyseq_k, sizeof g_keyseq_k); rh_snap_register("keyseq.v", g_keyseq_v, sizeof g_keyseq_v);
    rh_snap_register("keyseq.n", &g_nkeyseq, sizeof g_nkeyseq);
    rh_snap_register("reg", g_reg, sizeof g_reg); rh_snap_register("reg.n", &g_nreg, sizeof g_nreg);
    rh_snap_register("reg.keys", g_rkeys, sizeof g_rkeys); rh_snap_register("reg.nkeys", &g_nrkeys, sizeof g_nrkeys);
    rh_snap_register("regmsg", g_regmsg, sizeof g_regmsg); rh_snap_register("regmsg.n", &g_nregmsg, sizeof g_nregmsg);
    static const uint8_t body[5] = { 0xA0, 0x46, 0xA8, 0x6D, 0x00 };                    /* mov al,[0x6da846] */
    /* The loader goes BEFORE our hook: it hooks retail's body (or the port's, behind a jmp for that long) as it does in the game, and the host's turns
     * call its hook.  Behind ours it would run only when a level of the loop is entered, a few times in a game */
    if (g_loop_body) rh_entry_jmp(VA_LOOP_BODY, (void *)(uintptr_t)g_loop_body, 5);
    else engine_entry(VA_LOOP_BODY, body, 5, "main_loop_body");
    attach_loader();
    uint8_t *at = (uint8_t *)VA_LOOP_BODY;
    if (*at == 0xE9) g_loop_body = VA_LOOP_BODY + 5 + G32(VA_LOOP_BODY + 1);
    else g_loop_body = (uint32_t)(uintptr_t)make_trampoline(VA_LOOP_BODY, 5);
    rh_entry_jmp(VA_LOOP_BODY, (void *)hook_loop_entry, 5);
}

static void finish(const char *why)
{
    if (g_finished) return;
    g_finished = 1;
    rh_input_finish();
    cov_dump();
    rh_hooks_report();
    { void rh_shadow_ex_report(void); rh_shadow_ex_report(); }
    rh_port_report();
    rh_sa_report();
    for (int i = 0; i < g_ntrap; i++) rh_log("trap-count %08x hits=%ld\n", g_tva[i], g_thits[i]);
    rh_thread_report();
    rh_miles_report();
    rh_d3d_census_report();
    rh_dev9_report();
    rh_ddraw_report();
    rh_log("scrub: %ld thunks, %llu dirty retail-stack pages zeroed\n", rh_scrub_thunks(), (unsigned long long)rh_scrub_pages());
    if (is_dump_frame(0xffffffffu)) dump_now("end");
    for (int i = 0; i < O.n_shot; i++) if (O.shot_at[i] == 0xffffffffu) rh_shot("end");
    char hs[256]; rh_heap_stats(hs, sizeof hs);
    rh_log("%s\n", hs);
    if (O.log_ext) rh_state_ext_report();
    rh_hash_t h; rh_state_hash(&h);
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    double ms = (q.QuadPart - g_t0.QuadPart) * 1000.0 / g_qf.QuadPart;
    char fb[64] = "";
    if (O.fb_hash) snprintf(fb, sizeof fb, " fb=%016llx fb_frames=%u", (unsigned long long)g_fb_chain, g_fb_n);
    if (rh_snap_anchored()) { char ss[320]; rh_snap_stats(ss, sizeof ss); rh_log("%s\n", ss); }
    rh_log("RESULT status=%s reason=%s frame=%u vclock=%u rng=%08x state_full=%016llx state_sem=%016llx state_cmp=%016llx masked=%u state_bytes=%u wall_ms=%.0f fps=%.0f creep=%u %s%s%s iter=%u\n",
           !strcmp(why, "fatal") ? "fatal" : !strcmp(why, "game-exit") ? "exit" : "ok", why, g_frame, g_vclock, rh_retail_rng(),
           (unsigned long long)h.full, (unsigned long long)h.semantic, (unsigned long long)h.cmp, h.masked, h.bytes, ms, ms > 0 ? g_frame * 1000.0 / ms : 0.0,
           g_creep_total, rh_input_status(), fb, rh_snap_test_status(), g_iter);
    if (g_logf) fclose(g_logf);
    ExitProcess(0);
}
static VOID WINAPI my_ExitProcess(UINT code) { if (!g_finished) { rh_log("retail ExitProcess(%u) at frame %u\n", code, g_frame); finish("game-exit"); } ExitProcess(code); }
static BOOL WINAPI my_TerminateProcess(HANDLE h, UINT code)
{
    if (h == GetCurrentProcess()) { rh_log("retail TerminateProcess(self, %u) at frame %u\n", code, g_frame); finish("game-exit"); }
    return TerminateProcess(h, code);
}

/* ---- CLI ---- */
static void usage(void)
{
    fprintf(stderr, "usage: rhost --exe RETAIL --game DIR --run DIR [--frames N] [--seed S] [--trace F] [--record F]\n"
                    "  [--realtime] [--dump-at F[,F|end]] [--shot-at F[,F|end]] [--shot-every N] [--shot-range A:B:N,..] [--hash-every N] [--fb-hash]\n"
                    "  [--log-every N] [--hook SPEC] [--coverage F] [--tail N] [--watch VA,..] [--watch-write VA@F,..] [--watch-ext]\n"
                    "  [--trap VA,..] [--trap-max N] [--trap-frames A-B] [--creep-after N] [--screen WxH] [--show] [--show-at X,Y] [--oracle NAME[:N]]\n"
                    "  [--no-arena] [--no-overlay] [--no-fiber] [--no-scrub] [--no-mfc-hash-fix] [--no-uninit-fix] [--log-files|heap|ext|load|input|miles|thread|win]\n");
    ExitProcess(2);
}
static void parse_list(const char *s, uint32_t *out, int *n, int max)
{
    char b[1024]; snprintf(b, sizeof b, "%s", s);
    for (char *t = strtok(b, ","); t && *n < max; t = strtok(NULL, ","))
        out[(*n)++] = !strcmp(t, "end") ? 0xffffffffu : strtoul(t, 0, 0);
}
static void parse_ranges(const char *s)
{
    char b[1024]; snprintf(b, sizeof b, "%s", s);
    for (char *t = strtok(b, ","); t; t = strtok(NULL, ",")) {
        unsigned a, z, n;
        if (O.n_range >= 16 || sscanf(t, "%u:%u:%u", &a, &z, &n) != 3 || !n || z < a) usage();
        O.shot_range[O.n_range].a = a; O.shot_range[O.n_range].b = z; O.shot_range[O.n_range++].n = n;
    }
}
static void parse(int argc, char **argv)
{
    O.tail = 150; O.log_every = 500; O.quiet = 1; O.creep_after = 5000; O.stall_wall_ms = 60000; O.trap_max = 50;
    O.screen_w = 1280; O.screen_h = 1024;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *val = NULL;
        char opt[64];
        if (!strncmp(a, "--", 2) && strchr(a, '=') && strchr(a, '=') - a < (long)sizeof opt) {    /* --opt=value */
            val = strchr(a, '=') + 1;
            snprintf(opt, sizeof opt, "%.*s", (int)(val - 1 - a), a); a = opt;
        }
        #define ARG() (val ? (char *)val : i + 1 < argc ? argv[++i] : (usage(), (char *)0))
        if (!strcmp(a, "--exe")) O.exe = ARG();
        else if (!strcmp(a, "--game")) O.gamedir = ARG();
        else if (!strcmp(a, "--run")) O.rundir = ARG();
        else if (!strcmp(a, "--frames")) O.frames = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--seed")) { O.seed = strtoul(ARG(), 0, 0); O.has_seed = 1; }
        else if (!strcmp(a, "--trace")) O.trace = ARG();
        else if (!strcmp(a, "--record")) { O.record = ARG(); O.realtime = 1; O.quiet = 0; }
        else if (!strcmp(a, "--realtime")) O.realtime = 1;
        else if (!strcmp(a, "--dump-at")) parse_list(ARG(), O.dump_at, &O.n_dump, 128);
        else if (!strcmp(a, "--shot-at")) parse_list(ARG(), O.shot_at, &O.n_shot, 64);
        else if (!strcmp(a, "--shot-every")) O.shot_every = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--shot-range")) parse_ranges(ARG());
        else if (!strcmp(a, "--fb-hash")) O.fb_hash = 1;
        else if (!strcmp(a, "--fb-log")) O.fb_log = 1;
        else if (!strcmp(a, "--fb-mask")) {
            RECT *r = O.n_fb_mask < 8 ? &O.fb_mask[O.n_fb_mask++] : NULL; int w, h;
            if (!r || sscanf(ARG(), "%ld,%ld,%d,%d", &r->left, &r->top, &w, &h) != 4) rh_fatal("--fb-mask X,Y,W,H (8 at most)");
            r->right = r->left + w; r->bottom = r->top + h;
        }
        else if (!strcmp(a, "--hash-every")) O.hash_every = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--shadow-from")) O.shadow_from = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--shadow-dev")) O.shadow_dev = 1;
        else if (!strcmp(a, "--log-every")) O.log_every = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--tail")) O.tail = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--hook")) O.hooks = ARG();
        else if (!strcmp(a, "--port")) O.port = ARG();
        else if (!strcmp(a, "--standalone")) O.standalone |= 1;
        else if (!strcmp(a, "--standalone-all")) O.standalone |= 2;
        else if (!strcmp(a, "--standalone-survey")) O.survey = 1;
        else if (!strcmp(a, "--sa-keep")) O.sa_keep = ARG();
        else if (!strcmp(a, "--survey-cap")) O.survey_cap = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--oracle")) O.oracle = ARG();
        else if (!strcmp(a, "--coverage")) O.coverage = ARG();
        else if (!strcmp(a, "--creep-after")) O.creep_after = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--stall-wall")) O.stall_wall_ms = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--screen")) { const char *v = ARG(); O.screen_w = strtoul(v, 0, 0); const char *x = strchr(v, 'x'); O.screen_h = x ? strtoul(x + 1, 0, 0) : O.screen_h; }
        else if (!strcmp(a, "--game-size")) { if (sscanf(ARG(), "%ux%u", &O.game_w, &O.game_h) != 2) rh_fatal("--game-size WxH"); }
        else if (!strcmp(a, "--show")) O.quiet = 0;
        else if (!strcmp(a, "--show-at")) { O.quiet = 0; O.show_at = 1; if (sscanf(ARG(), "%d,%d", &O.show_x, &O.show_y) != 2) rh_fatal("--show-at X,Y"); }
        else if (!strcmp(a, "--quiet")) O.quiet = 1;
        else if (!strcmp(a, "--turn-ms")) O.turn_ms = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--sim-rng")) O.sim_rng = 1;
        else if (!strcmp(a, "--attach")) O.attach = ARG();
        else if (!strcmp(a, "--no-arena")) O.no_arena = 1;
        else if (!strcmp(a, "--no-overlay")) O.no_overlay = 1;
        else if (!strcmp(a, "--no-fiber")) O.no_fiber = 1;
        else if (!strcmp(a, "--no-scrub")) O.no_scrub = 1;
        else if (!strcmp(a, "--no-mfc-hash-fix")) O.no_mfc_hash_fix = 1;
        else if (!strcmp(a, "--no-uninit-fix")) O.no_uninit_fix = 1;
        else if (!strcmp(a, "--log-files")) O.log_files = 1;
        else if (!strcmp(a, "--log-heap")) O.log_heap = 1;
        else if (!strcmp(a, "--alloc-log")) O.alloc_log = 1;
        else if (!strcmp(a, "--rng-log")) O.rng_log = 1;
        else if (!strcmp(a, "--probe")) {
            char *t = (char *)ARG(); O.probe_va = strtoul(t, &t, 16);
            if (*t == '/') g_probe_len = strtol(t + 1, &t, 10);
            while (*t && O.probe_n < 8) O.probe_off[O.probe_n++] = strtol(t + 1, &t, 10);
        }
        else if (!strcmp(a, "--log-ext")) O.log_ext = 1;
        else if (!strcmp(a, "--log-load")) O.log_load = 1;
        else if (!strcmp(a, "--log-input")) O.log_input = 1;
        else if (!strcmp(a, "--log-miles")) O.log_miles = 1;
        else if (!strcmp(a, "--log-thread")) O.log_thread = 1;
        else if (!strcmp(a, "--log-win")) O.log_win = 1;
        else if (!strcmp(a, "--d3d-census")) O.d3d_census = 1;
        else if (!strcmp(a, "--headless")) O.headless = 1;
        else if (!strcmp(a, "--ddraw-census")) O.ddraw_census = 1;
        else if (!strcmp(a, "--own-ddraw")) O.own_ddraw = O.headless = 1;
        else if (!strcmp(a, "--live")) { O.live = 1; O.live_port = (int)strtol(ARG(), 0, 0); }
        else if (!strcmp(a, "--live-idle")) O.live_idle = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--live-until")) { O.live_until = strtoul(ARG(), 0, 0); O.has_live_until = 1; }
        else if (!strcmp(a, "--live-keep-trace")) O.live_keep_trace = 1;
        else if (!strcmp(a, "--snap-test")) O.snap_test = ARG();
        else if (!strcmp(a, "--trap-max")) O.trap_max = strtoul(ARG(), 0, 0);
        else if (!strcmp(a, "--watch-ext")) O.watch_ext = 1;
        else if (!strcmp(a, "--trap-mem")) O.trap_mem = strtoul(ARG(), 0, 16);
        else if (!strcmp(a, "--heap-trace")) { const char *v = ARG(); O.htrace_f0 = strtoul(v, 0, 0); const char *d = strchr(v, '-'); O.htrace_f1 = d ? strtoul(d + 1, 0, 0) : O.htrace_f0; }
        else if (!strcmp(a, "--trap-frames")) { const char *v = ARG(); O.trap_f0 = strtoul(v, 0, 0); const char *d = strchr(v, '-'); O.trap_f1 = d ? strtoul(d + 1, 0, 0) : O.trap_f0; }
        else if (!strcmp(a, "--trap")) {
            char b[256]; snprintf(b, sizeof b, "%s", ARG());
            for (char *t = strtok(b, ","); t && g_ntrap < 8; t = strtok(NULL, ",")) g_tva[g_ntrap++] = strtoul(t, 0, 16);
        }
        else if (!strcmp(a, "--watch-write")) {
            char b[256]; snprintf(b, sizeof b, "%s", ARG());
            for (char *t = strtok(b, ","); t && g_nw < 4; t = strtok(NULL, ",")) {
                char *at = strchr(t, '@'); g_wfr[g_nw] = at ? strtoul(at + 1, 0, 0) : 0; if (at) *at = 0;
                g_wva[g_nw++] = strtoul(t, 0, 16) & ~3u;
            }
        }
        else if (!strcmp(a, "--watch")) {
            char b[256]; snprintf(b, sizeof b, "%s", ARG());
            for (char *t = strtok(b, ","); t && O.n_watch < 16; t = strtok(NULL, ",")) O.watch[O.n_watch++] = strtoul(t, 0, 16);
        }
        else { fprintf(stderr, "unknown option %s\n", a); usage(); }
        #undef ARG
    }
    if (!O.exe || !O.gamedir || !O.rundir) usage();
    static char rec_abs[MAX_PATH];
    if (O.record && !strchr(O.record, ':') && O.record[0] != '\\') { snprintf(rec_abs, sizeof rec_abs, "%s\\%s", O.rundir, O.record); O.record = rec_abs; }
    if (!O.frames) O.frames = O.record ? 0xfffffff0u : O.trace ? 0 : 3000u;
}

static void load_volatile(void)
{
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\volatile.txt", O.rundir);
    FILE *f = fopen(p, "r"); if (!f) return;
    char line[256]; unsigned v; int n = 0;
    while (fgets(line, sizeof line, f)) if (sscanf(line, "%x", &v) == 1) { rh_state_volatile_add(v); n++; }
    fclose(f);
    rh_log("volatile: %d masked addresses\n", n);
}

static void layout_from_pe(void)
{
    IMAGE_NT_HEADERS32 *nt = (void *)(0x400000 + ((IMAGE_DOS_HEADER *)0x400000)->e_lfanew);
    RT_IMG_HI = 0x400000u + nt->OptionalHeader.SizeOfImage;
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        uint32_t lo = 0x400000u + s[i].VirtualAddress;
        if (!memcmp(s[i].Name, ".text", 6)) { RT_TEXT_LO = lo; RT_TEXT_SZ = s[i].Misc.VirtualSize; }
        if (!memcmp(s[i].Name, ".data", 6)) { RT_DATA_LO = lo; RT_DATA_HI = (lo + s[i].Misc.VirtualSize + 3u) & ~3u; }
    }
    if (nt->OptionalHeader.SizeOfImage != 0x2f9000u || 0x400000u + nt->OptionalHeader.AddressOfEntryPoint != VA_ENTRY)
        rh_fatal("not the GOG Patrician3.exe (SizeOfImage %08x entry %08x): engine VAs would be wrong",
                 nt->OptionalHeader.SizeOfImage, 0x400000u + nt->OptionalHeader.AddressOfEntryPoint);
}

/* wall-clock watchdog (host thread; reads g_frame only): no present for --stall-wall ms → stalled */
static DWORD WINAPI watchdog(LPVOID p)
{
    (void)p;
    uint32_t last = 0xffffffffu; DWORD since = GetTickCount();
    for (;;) {
        Sleep(500);
        if (g_finished) return 0;
        rh_shx_watch();
        if (g_frame + rh_shx_progress() != last) { last = g_frame + rh_shx_progress(); since = GetTickCount(); continue; }
        if (GetTickCount() - since > O.stall_wall_ms) {
            rh_shx_stalled();
            rh_log("STALL: no present for %u ms wall at frame %u (vclock %u)\nRESULT status=stalled reason=wall frame=%u vclock=%u\n",
                   O.stall_wall_ms, g_frame, g_vclock, g_frame, g_vclock);
            if (g_logf) fflush(g_logf);
            ExitProcess(4);
        }
    }
}

/* host-only overrides that never enter a system DLL: not worth a thunk (hot paths) */
void *rh_scrub_skip[] = { (void *)my_timeGetTime, NULL };

/* the retail process start: game DLLs attach (their CRT/MFC init), then the exe's CRT entry */
static uint32_t __cdecl retail_main(void *arg)
{
    (void)arg;
    if (g_nw) watch_arm_due();   /* @0 watchpoints: from the very start (DLL attach, CRT init, InitInstance) */
    rh_attach_all();
    rh_ddraw_attach();           /* --own-ddraw: what the wrapper's DllMain does to the exe's imports */
    rh_scrub_iat();              /* the wrapper's attach spliced its handlers into the exe's user32 imports */
    rh_log("rhost: entering WinMainCRTStartup %08x (frame %u)\n", VA_ENTRY, g_frame);
    ((void (__cdecl *)(void))(uintptr_t)VA_ENTRY)();
    return 0;
}

RETAIL_HOLE_DEFINE

/* --headless under wine: the game window is message-only (rh_display.c), and wine lets it exist without a display driver only
 * if this thread knows the desktop's message parent. In a fresh wineserver explorer.exe makes the desktop window first and
 * that parent a moment later; a thread that asks in between caches "no parent" for good, its message-only window becomes an
 * ordinary one and CreateWindowEx returns NULL with error 0 (retail: "Error setting up the main window", ExitProcess(0) at
 * frame 0; 1 start in 100, more on a loaded host). So: make such a window before retail runs; on a failure SetThreadDesktop
 * drops the cached handles, and ask again. */
static void wine_desktop_wait(void)
{
    if (!GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")) return;
    for (int n = 0; ; n++) {
        HWND h = CreateWindowExA(0, "STATIC", "", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
        if (h) { DestroyWindow(h); if (n) rh_log("wine: the desktop had no message parent yet: %d retries\n", n); return; }
        if (n == 1000) rh_fatal("wine: no message-only window after %d tries (err %lu)", n, GetLastError());
        SetThreadDesktop(GetThreadDesktop(GetCurrentThreadId()));
        Sleep(10);
    }
}

int main(int argc, char **argv)
{
    parse(argc, argv);
    rh_dev9_reserve();                               /* --headless: the DEV region before rh_load maps retail's system DLLs */
    QueryPerformanceFrequency(&g_qf); QueryPerformanceCounter(&g_t0);
    CreateDirectoryA(O.rundir, NULL);
    char lp[MAX_PATH]; snprintf(lp, sizeof lp, "%s\\rhost.log", O.rundir);
    g_logf = fopen(lp, "w");
    g_log = stdout;
    if (O.headless) wine_desktop_wait();
    if (!O.no_arena && rh_heap_init()) rh_fatal("heap arena reservation failed");
    if (rh_views_reserve()) rh_fatal("cannot reserve the file-view window");
    stacks_init();
    GetFullPathNameA(O.gamedir, sizeof g_gamedir_abs, g_gamedir_abs, NULL);
    for (size_t l = strlen(g_gamedir_abs); l && g_gamedir_abs[l - 1] == '\\'; ) g_gamedir_abs[--l] = 0;
    if (!SetCurrentDirectoryA(g_gamedir_abs)) rh_fatal("cannot cd to %s", g_gamedir_abs);
    int unresolved = rh_load_retail(g_gamedir_abs);
    layout_from_pe();
    rh_log("rhost: mapped %s\\Patrician3.exe (%d module(s), %d unresolved imports) text=%08x+%x data=%08x..%08x\n",
           g_gamedir_abs, g_nmods, unresolved, RT_TEXT_LO, RT_TEXT_SZ, RT_DATA_LO, RT_DATA_HI);
    g_cmdline = rh_fixed_alloc(MAX_PATH + 8);
    snprintf(g_cmdline, MAX_PATH + 8, "\"%s\\Patrician3.exe\"", g_gamedir_abs);
    static const char envA[] = "SystemRoot=C:\\Windows\0\0";
    static const WCHAR envW[] = L"SystemRoot=C:\\Windows\0\0";
    g_envA = rh_fixed_alloc(sizeof envA); memcpy(g_envA, envA, sizeof envA);
    g_envW = rh_fixed_alloc(sizeof envW); memcpy(g_envW, envW, sizeof envW);
    iat_override("GetCommandLineA", my_GetCommandLineA);
    iat_override("GetEnvironmentStrings", my_GetEnvironmentStrings);
    iat_override("GetEnvironmentStringsA", my_GetEnvironmentStrings);
    iat_override("GetEnvironmentStringsW", my_GetEnvironmentStringsW);
    iat_override("FreeEnvironmentStringsA", my_FreeEnvironmentStringsA);
    iat_override("FreeEnvironmentStringsW", my_FreeEnvironmentStringsW);
    iat_override("GetEnvironmentVariableA", my_GetEnvironmentVariableA);
    iat_override("GetStartupInfoA", my_GetStartupInfoA);
    iat_override("GetStdHandle", my_GetStdHandle);
    iat_override("GetVersion", my_GetVersion);
    iat_override("GetVersionExA", my_GetVersionExA);
    iat_override("SetUnhandledExceptionFilter", my_SetUnhandledExceptionFilter);
    iat_override("timeGetTime", my_timeGetTime);
    iat_override("timeBeginPeriod", my_timeBeginPeriod);
    iat_override("timeEndPeriod", my_timeEndPeriod);
    iat_override("GetTickCount", my_GetTickCount);
    iat_override("QueryPerformanceCounter", my_QueryPerformanceCounter);
    iat_override("QueryPerformanceFrequency", my_QueryPerformanceFrequency);
    iat_override("GetLocalTime", my_GetLocalTime);
    iat_override("GetSystemTime", my_GetSystemTime);
    iat_override("GetTimeZoneInformation", my_GetTimeZoneInformation);
    iat_override("MessageBoxA", my_MessageBoxA);
    iat_override("WinHelpA", my_WinHelpA);
    iat_override("ShellExecuteA", my_ShellExecuteA);
    iat_override("FindWindowA", my_FindWindowA);
    iat_override("RegisterWindowMessageA", my_RegisterWindowMessageA);
    iat_override("ExitProcess", my_ExitProcess);
    iat_override("TerminateProcess", my_TerminateProcess);
    iat_override("RegOpenKeyExA", my_RegOpenKeyExA);
    iat_override("RegOpenKeyA", my_RegOpenKeyA);
    iat_override("RegCreateKeyExA", my_RegCreateKeyExA);
    iat_override("RegCreateKeyA", my_RegCreateKeyA);
    iat_override("RegCloseKey", my_RegCloseKey);
    iat_override("RegSetValueExA", my_RegSetValueExA);
    iat_override("RegQueryValueExA", my_RegQueryValueExA);
    iat_override("RegDeleteValueA", my_RegDeleteValueA);
    iat_override("RegDeleteKeyA", my_RegDeleteKeyA);
    iat_override("RegEnumKeyA", my_RegEnumKeyA);
    iat_override("RegEnumKeyExA", my_RegEnumKeyExA);
    iat_override("RegSetValueA", my_RegSetValueA);
    iat_override("RegQueryValueA", my_RegQueryValueA);
    if (!O.no_arena) rh_heap_install();
    if (!O.no_overlay) rh_files_install();
    rh_thread_install();
    rh_handles_install();                            /* after files + thread: wraps their overrides */
    iat_override("CreateProcessA", my_CreateProcessA);
    rh_display_install();
    rh_input_install();
    rh_snap_install();                               /* touch-before-write wrappers (no-ops until a savestate anchors) */
    rh_load_rebind_wrapper();
    rh_snap_wrap_wrapper();                          /* ... and the wrapper's own imports that write its (tracked) memory */
    rh_thread_snap_register();
    engine_hooks_install();
    pace_install();
    if (!O.no_mfc_hash_fix) rh_log("mfc-hash-fix: %d/3 CMapPtrToPtr hash sites hash a first-seen sequence number\n", mfc_hash_fix_install());
    if (!O.no_uninit_fix) uninit_fix_install();
    rh_gamesize_install();
    load_volatile();
    rh_hooks_install();
    rh_port_install();
    if (O.rng_log) rng_log_install();
    if (O.probe_va) probe_install(O.probe_va, g_probe_len);
    rh_hooks_install_defaults();
    host_stack_init();                               /* the main-loop coroutine (always: one code path for every run) */
    if (O.live) rh_live_install();
    if (O.coverage) cov_install();
    AddVectoredExceptionHandler(0, crash_veh);   /* last in line: the trap / watch handlers see theirs first */
    if (O.headless) AddVectoredExceptionHandler(1, snap_veh);   /* first: a savestate's write-track fault is not a crash */
    if (g_nw) AddVectoredExceptionHandler(1, watch_veh);
    if (g_ntrap) {
        AddVectoredExceptionHandler(1, trap_veh);
        for (int i = 0; i < g_ntrap; i++) {
            DWORD old; VirtualProtect((void *)(uintptr_t)g_tva[i], 1, PAGE_EXECUTE_READWRITE, &old);        /* a port function: rhost's own .text */
            g_torig[i] = G8(g_tva[i]); G8(g_tva[i]) = 0xCC;
        }
    }
    rh_ddraw_census_wrap();                          /* --ddraw-census: counting stubs first, the scrub thunks wrap them */
    rh_scrub_wrapper_vtables();
    rh_scrub_iat();                                  /* last: wraps every IAT slot incl. our overrides */
    rh_sa_install();                                 /* after everything that reads or patches retail's code */
    if (O.trace && !O.frames) O.frames = rh_input_last_frame() + O.tail;
    if (O.live) { O.frames = 0xffffffffu; O.stall_wall_ms = 0; }   /* a session runs until told (or idle); its waits are not stalls */
    rh_log("rhost: seed=%s%08x frames<=%u screen=%ux%u creep_after=%u realtime=%d quiet=%d arena=%d overlay=%d fiber=%d\n",
           O.has_seed ? "" : "virtual-clock/", O.seed, O.frames, O.screen_w, O.screen_h, O.creep_after, O.realtime, O.quiet,
           !O.no_arena, !O.no_overlay, !O.no_fiber);
    rh_input_frame(0);
    rh_shx_main_thread();
    if (!O.record && O.stall_wall_ms) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    call_on_stack((void *)retail_main, NULL, MAIN_STACK_LO, MAIN_STACK_HI - 192);   /* never returns */
    finish("entry-returned");
    return 0;
}
