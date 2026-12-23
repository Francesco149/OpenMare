/* product.c — start, messages, the exception handlers (docs/standalone.md).
 *
 *   openmare-standalone.exe [--game DIR] [--system-ddraw] [--debug-window] [--no-box] [--check] [the game's own arguments]
 * The game is looked for beside this program, then where GOG's installer put it.  --debug-window: the developers' debug window beside a
 * running game (debugwin.c); Ctrl+Shift+D brings it back. */
#include "product.h"

#define PORT_ROW(va, sym, n, k)      extern void rhp_##sym(void);
#define PORT_ROW_C(va, sym, n, k)    extern void rhp_##sym(void);
#define PORT_ROW_TEST(va, sym, n, k)
#include "product_rows.inc"
#undef PORT_ROW
#undef PORT_ROW_C
#define PORT_ROW(va, sym, n, k)      { va, rhp_##sym, #sym },
#define PORT_ROW_C(va, sym, n, k)    { va, rhp_##sym, #sym },
const row_t g_rows[] = {
#include "product_rows.inc"
};
const int g_nrows = sizeof g_rows / sizeof *g_rows;

int g_quiet, g_system_ddraw;
char g_game[MAX_PATH], g_logdir[MAX_PATH], *g_cmdline;
static FILE *g_logf;
static CRITICAL_SECTION g_logcs;
#define TITLE "OpenMare: Patrician III"

void say(const char *fmt, ...)
{
    if (!g_logf) return;
    va_list a; va_start(a, fmt);
    EnterCriticalSection(&g_logcs);
    vfprintf(g_logf, fmt, a); fflush(g_logf);
    LeaveCriticalSection(&g_logcs);
    va_end(a);
}
void stop(const char *fmt, ...)
{
    char b[2048];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    say("STOP %s\n", b);
    if (!g_quiet) {
        while (ShowCursor(TRUE) < 0) ;
        ClipCursor(NULL);
        MessageBoxA(NULL, b, TITLE, MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
    }
    TerminateProcess(GetCurrentProcess(), 3);
    for (;;) ;
}

/* ---- where are we ---- */
uint32_t g_text_lo, g_text_hi;
static void own_text(void)
{
    const uint8_t *b = (const uint8_t *)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS32 *nt = (const void *)(b + ((const IMAGE_DOS_HEADER *)b)->e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (!memcmp(s[i].Name, ".text", 6)) { g_text_lo = (uint32_t)(uintptr_t)b + s[i].VirtualAddress; g_text_hi = g_text_lo + s[i].Misc.VirtualSize; }
}
static const char *place(uint32_t a, char *b, size_t n)
{
    const row_t *best = NULL;
    const mod_t *m = mod_by_addr(a);
    if (m) { best = row_below(a); snprintf(b, n, "%s %08x (%s)", m->file, a, best && mod_by_addr(best->va) == m ? best->name : "?"); return b; }
    if (a >= g_text_lo && a < g_text_hi) {
        for (int i = 0; i < g_nrows; i++) if ((uint32_t)(uintptr_t)g_rows[i].fn <= a && (!best || g_rows[i].fn > best->fn)) best = &g_rows[i];
        if (best) snprintf(b, n, "port of %08x (%s) +%x", best->va, best->name, a - (uint32_t)(uintptr_t)best->fn); else snprintf(b, n, "host");
        return b;
    }
    HMODULE h = NULL; char p[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)a, &h)) GetModuleFileNameA(h, p, sizeof p);
    snprintf(b, n, "%s+%x", strrchr(p, '\\') ? strrchr(p, '\\') + 1 : p, a - (uint32_t)(uintptr_t)h);
    return b;
}
static void say_state(const EXCEPTION_POINTERS *e)
{
    const CONTEXT *c = e->ContextRecord; char b[400];
    say("  code %08lx at %s\n", e->ExceptionRecord->ExceptionCode, place((uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress, b, sizeof b));
    for (DWORD i = 0; i < e->ExceptionRecord->NumberParameters && i < 4; i++) say("  parameter %lu: %08lx\n", i, (unsigned long)e->ExceptionRecord->ExceptionInformation[i]);
    say("  eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx\n", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    uint32_t hi = (uint32_t)(uintptr_t)((NT_TIB *)NtCurrentTeb())->StackBase, bp = c->Ebp;
    say("  [esp] %s\n", c->Esp < hi ? place(*(uint32_t *)(uintptr_t)c->Esp, b, sizeof b) : "?");
    for (int i = 0; i < 24 && bp > c->Esp - 64 && bp + 8 <= hi && !(bp & 3); i++) {         /* the ports keep ebp frames */
        const uint32_t *f = (const uint32_t *)(uintptr_t)bp;
        say("  called from %s\n", place(f[1], b, sizeof b));
        if (f[0] <= bp) break;
        bp = f[0];
    }
}
/* what the player should see for an exception inside the game */
static LONG CALLBACK first_chance(EXCEPTION_POINTERS *e)
{
    const EXCEPTION_RECORD *r = e->ExceptionRecord;
    uint32_t at = (uint32_t)(uintptr_t)r->ExceptionAddress; char b[400];
    int step = r->ExceptionCode == EXCEPTION_BREAKPOINT, run = r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && at == e->ContextRecord->Eip && r->ExceptionInformation[1] == at;
    if (r->ExceptionCode == 0xE06D7363u) { say("a C++ exception is thrown:\n"); say_state(e); return EXCEPTION_CONTINUE_SEARCH; }
    if ((!step && !run) || !mod_by_addr(at)) return EXCEPTION_CONTINUE_SEARCH;
    int i = row_first(at);
    if (i < g_nrows && g_rows[i].va == at) {            /* an entry with no room for a jump */
        static long n;
        if (InterlockedIncrement(&n) <= 20) say("entry without a jump: %08x (%s)\n", at, g_rows[i].name);
        e->ContextRecord->Eip = (uint32_t)(uintptr_t)g_rows[i].fn;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    say("REACHED %08x, which is not part of the port:\n", at);
    say_state(e);
    stop("The game reached a part of the original program that this version does not contain yet:\n\n%s\n\nPlease report this address together with the file openmare.log in\n%s",
         place(at, b, sizeof b), g_logdir);
}
static LONG WINAPI last_chance(EXCEPTION_POINTERS *e)
{
    char b[400];
    uint32_t at = (uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress, hi = (uint32_t)(uintptr_t)((NT_TIB *)NtCurrentTeb())->StackBase, bp = e->ContextRecord->Ebp;
    int load = 0;
    say("CRASH:\n"); say_state(e);
    for (int i = 0; i < 64 && bp > e->ContextRecord->Esp - 64 && bp + 8 <= hi && !(bp & 3); i++) {
        const uint32_t *f = (const uint32_t *)(uintptr_t)bp;
        place(f[1], b, sizeof b);
        if (!strncmp(b, "port of ", 8)) {
            uint32_t va = strtoul(b + 8, NULL, 16);
            if (at < g_text_lo || at >= g_text_hi) at = f[1];           /* in a library: the game's function that called it */
            load |= va == 0x5476e0 || va == 0x547be0;                   /* reads a save game, its header */
        }
        if (f[0] <= bp) break;
        bp = f[0];
    }
    stop("The game stopped with an error (%08lx) in\n\n%s\n\n%sDetails are in the file openmare.log in\n%s", e->ExceptionRecord->ExceptionCode, place(at, b, sizeof b),
         load ? "It was reading a saved game: that file is probably damaged. (The original game stops there, too.)\n\n" : "", g_logdir);
}

/* ---- is data really not executable? ---- */
static volatile LONG g_nx;
static LONG CALLBACK nx_probe(EXCEPTION_POINTERS *e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || e->ContextRecord->Eip != (DWORD)g_nx) return EXCEPTION_CONTINUE_SEARCH;
    e->ContextRecord->Eip = *(DWORD *)(uintptr_t)e->ContextRecord->Esp;       /* back to the caller, as `ret` would */
    e->ContextRecord->Esp += 4;
    e->ContextRecord->Eax = 1;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void dep_state(BOOL set, DWORD err)
{
    DWORD flags = 0; BOOL perm = 0, asked = 0;
    BOOL (WINAPI *get)(HANDLE, DWORD *, BOOL *) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetProcessDEPPolicy");
    if (get) asked = get(GetCurrentProcess(), &flags, &perm);
    uint8_t *p = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    int faults = -1;
    if (p) {                                            /* `xor eax, eax; ret` of our own in a data page */
        p[0] = 0x31; p[1] = 0xc0; p[2] = 0xc3;
        g_nx = (LONG)(uintptr_t)p;
        void *h = AddVectoredExceptionHandler(1, nx_probe);
        faults = ((int (*)(void))(uintptr_t)p)();
        RemoveVectoredExceptionHandler(h);
        VirtualFree(p, 0, MEM_RELEASE);
    }
    say("DEP: SetProcessDEPPolicy %s", set ? "accepted" : "refused");
    if (!set) say(" (error %lu; Windows refuses when the exe's own mark has already made it permanent)", err);
    if (asked) say("; policy %s%s", flags & 1 ? "on" : "off", perm ? ", permanent" : "");
    say("; code in a data page %s\n", faults == 1 ? "faults: data cannot be executed" : faults == 0 ? "RUNS: data can be executed on this system" : "was not tried");
    audit_dep(faults == 1);
}

/* ---- start ---- */
static int has_game(const char *dir)
{
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\Patrician3.exe", dir);
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}
static void find_game(const char *given)
{
    char own[MAX_PATH]; GetModuleFileNameA(NULL, own, sizeof own);
    if (strrchr(own, '\\')) *strrchr(own, '\\') = 0;
    if (given) GetFullPathNameA(given, sizeof g_game, g_game, NULL);
    else {
        snprintf(g_game, sizeof g_game, "%s", own);
        HKEY k; DWORD n = sizeof g_game; char p[MAX_PATH] = "";
        if (!has_game(g_game) && !RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\GOG.com\\Games\\1207658706", 0, KEY_READ | KEY_WOW64_32KEY, &k)) {
            if (!RegQueryValueExA(k, "path", NULL, NULL, (BYTE *)p, &n) && has_game(p)) snprintf(g_game, sizeof g_game, "%s", p);
            RegCloseKey(k);
        }
    }
    for (size_t l = strlen(g_game); l > 3 && g_game[l - 1] == '\\'; ) g_game[--l] = 0;
    snprintf(g_logdir, sizeof g_logdir, "%s\\openmare-standalone", has_game(g_game) ? g_game : own);
    CreateDirectoryA(g_logdir, NULL);
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\openmare.log", g_logdir);
    if (!(g_logf = fopen(p, "w"))) {                    /* a folder this user may not write */
        snprintf(g_logdir, sizeof g_logdir, "%s\\openmare-standalone", getenv("LOCALAPPDATA") ? getenv("LOCALAPPDATA") : ".");
        CreateDirectoryA(g_logdir, NULL);
        snprintf(p, sizeof p, "%s\\openmare.log", g_logdir);
        g_logf = fopen(p, "w");
    }
    if (!has_game(g_game))
        stop("Patrician3.exe was not found in\n%s\n\nPut this program into the folder of your installed Patrician III, or start it with\n    openmare-standalone.exe --game \"C:\\GOG Games\\Patrician 3\"", g_game);
}

int main(int argc, char **argv)
{
    const char *given = NULL; int check = 0, debug = 0;
    static char rest[1024];
    InitializeCriticalSection(&g_logcs);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--game") && i + 1 < argc) given = argv[++i];
        else if (!strcmp(argv[i], "--system-ddraw")) g_system_ddraw = 1;
        else if (!strcmp(argv[i], "--debug-window")) debug = 1;
        else if (!strcmp(argv[i], "--no-box")) g_quiet = 1;
        else if (!strcmp(argv[i], "--check")) check = 1;
        else if (!strcmp(argv[i], "--tight")) for (uint32_t a = 0x10000000u; a < 0x7ff00000u; a += 0x10000000u) VirtualAlloc((void *)(uintptr_t)a, 0x10000, MEM_RESERVE, PAGE_NOACCESS);     /* tests: no room for a big block */
        else { strncat(rest, " ", sizeof rest - strlen(rest) - 1); strncat(rest, argv[i], sizeof rest - strlen(rest) - 1); }
    }
    own_text();
    find_game(given);
    SetCurrentDirectoryA(g_game);
    g_cmdline = malloc(MAX_PATH + sizeof rest + 32);
    sprintf(g_cmdline, "\"%s\\Patrician3.exe\"%s", g_game, rest);
    OSVERSIONINFOA v = { sizeof v }; GetVersionExA(&v);
    say("openmare-standalone, %d port functions; Windows %lu.%lu.%lu; game: %s\n", g_nrows, v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, g_game);
    BOOL (WINAPI *dep)(DWORD) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessDEPPolicy");
    BOOL dep_ok = dep && dep(1); DWORD dep_err = dep_ok ? 0 : GetLastError();
    AddVectoredExceptionHandler(1, first_chance);
    SetUnhandledExceptionFilter(last_chance);
    map_check_files();
    map_all();                                          /* audits each module when it is in place */
    dep_state(dep_ok, dep_err);
    audit_process("before the start");
    if (check) {
        char b[MAX_PATH + 200];
        snprintf(b, sizeof b, "Everything is in order: the files are the known edition, and no code of the original game is in memory.\n\nThe details are in\n%s\\standalone_audit.txt", g_logdir);
        say("CHECK OK\n");
        if (!g_quiet) MessageBoxA(NULL, b, TITLE, MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    if (debug) debugwin_init();
    map_attach_all();
    unsigned short cw = 0x27f; __asm__ volatile("fldcw %0" : : "m"(cw));     /* what Windows starts a process with: 53 bits; this program's runtime set 64 */
    say("the game starts\n");
    ((void (__cdecl *)(void))(uintptr_t)g_mods[0].entry)();
    return 0;
}
