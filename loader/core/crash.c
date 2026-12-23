/* crash.c: a crash leaves a report in the log: the address as module + offset, registers, the way there.
 *
 * A vectored handler, because the game's runtime installs its own top-level filter later.  It only writes; what happens to the exception stays as it was. */
#include "om.h"

static int where(uint32_t a, char *out)                 /* "module+offset" */
{
    HMODULE m; char p[MAX_PATH], *b = p;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)a, &m)) { lstrcpyA(out, "?"); return 0; }
    GetModuleFileNameA(m, p, sizeof p);
    for (char *q = p; *q; q++) if (*q == '\\') b = q + 1;
    if ((uintptr_t)m == 0x400000) wsprintfA(out, "game %x", a);     /* as in kb/ */
    else wsprintfA(out, "%.60s+%x", b, a - (uint32_t)(uintptr_t)m);
    return 1;
}

static LONG CALLBACK on_exception(EXCEPTION_POINTERS *x)
{
    static uint32_t seen[32]; static volatile LONG n;
    const EXCEPTION_RECORD *r = x->ExceptionRecord; const CONTEXT *c = x->ContextRecord;
    uint32_t at = (uint32_t)(uintptr_t)r->ExceptionAddress;
    char s[100];
    if ((r->ExceptionCode & 0xf0000000) != 0xc0000000) return EXCEPTION_CONTINUE_SEARCH;       /* only errors; C++ exceptions and messages to a debugger have other codes */
    for (int i = 0; i < n && i < 32; i++) if (seen[i] == at) return EXCEPTION_CONTINUE_SEARCH;
    if (n >= 32) return EXCEPTION_CONTINUE_SEARCH;
    seen[InterlockedIncrement(&n) - 1] = at;
    where(at, s);
    om_log("CRASH? exception %08lx at %s, thread %lu%s, frame %u", r->ExceptionCode, s, GetCurrentThreadId(), GetCurrentThreadId() == om_thread ? " (the game's)" : "", om_frame);
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) om_log("  %s %08lx", r->ExceptionInformation[0] == 1 ? "writing" : r->ExceptionInformation[0] == 8 ? "running" : "reading", (unsigned long)r->ExceptionInformation[1]);
    om_log("  eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    const uint32_t *sp = (const uint32_t *)(uintptr_t)c->Esp;
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(sp, &mi, sizeof mi) || mi.State != MEM_COMMIT) return EXCEPTION_CONTINUE_SEARCH;
    const uint32_t *end = (const uint32_t *)((uint8_t *)mi.BaseAddress + mi.RegionSize);
    for (int k = 0; sp < end && k < 24; sp++) {         /* everything on the stack that points behind a call */
        MEMORY_BASIC_INFORMATION q;
        if (*sp < 0x10000 || !VirtualQuery((void *)(uintptr_t)(*sp - 6), &q, sizeof q) || q.State != MEM_COMMIT || !(q.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) continue;
        const uint8_t *b = (const uint8_t *)(uintptr_t)*sp;
        if (b[-5] != 0xe8 && b[-6] != 0xff && b[-3] != 0xff && b[-2] != 0xff) continue;
        where(*sp, s);
        om_log("  called from %s", s);
        k++;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void om_crash_init(void) { AddVectoredExceptionHandler(0, on_exception); }
