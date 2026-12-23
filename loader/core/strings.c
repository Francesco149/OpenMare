/* strings.c: [dev] check_strings = on: who releases a text that is already free?
 *
 * The game's texts are CStrings: a count of owners in front of the letters.  A freed one becomes part of a list, and the link to the next free one lies
 * where the count was.  One release too many makes that link one smaller: nothing happens until, much later and somewhere else, the list is followed
 * to nowhere.  All counting goes through two imports, so the mistake can be seen when it is made.  The log then names both: who freed it, who came after. */
#include "om.h"

#define SEEN 65536
typedef struct { const LONG *p; uint32_t from[12]; } last;
static last *g_free;                                    /* by address: who released it the last time that made it free */
static LONG (WINAPI *real_dec)(LONG *), (WINAPI *real_inc)(LONG *);
static int g_told;

static int from_a_call(uint32_t a)                      /* is this number on the stack a return address into the game? */
{
    const uint8_t *p = (void *)(uintptr_t)a;
    return a > 0x401010 && a < 0x6692c5 && (p[-5] == 0xe8 || (p[-6] == 0xff && p[-5] == 0x15) || (p[-2] == 0xff && (p[-1] & 0x38) == 0x10) || (p[-3] == 0xff && (p[-2] & 0xf8) == 0x50) || (p[-6] == 0xff && (p[-5] & 0xf8) == 0x90));
}
static void stack(uint32_t *out, const uint32_t *sp)
{
    int n = 0;
    const uint32_t *end = (const uint32_t *)((NT_TIB *)NtCurrentTeb())->StackBase;
    for (int i = 0; i < 400 && sp + i < end && n < 12; i++) if (from_a_call(sp[i])) out[n++] = sp[i];
    while (n < 12) out[n++] = 0;
}
static void line(const char *what, const uint32_t *a)
{
    om_log("  %s %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx", what, (long)a[0], (long)a[1], (long)a[2], (long)a[3], (long)a[4], (long)a[5], (long)a[6], (long)a[7], (long)a[8], (long)a[9], (long)a[10], (long)a[11]);
}
static last *seen(const LONG *p) { return &g_free[((uint32_t)(uintptr_t)p >> 2) * 2654435761u >> 16]; }
static void check(const LONG *p, const char *what, const uint32_t *sp)
{
    uint32_t now[12];
    if ((*p >= -1 && *p != 0 && *p < 0x10000) || g_told >= 40) return;
    g_told++;
    last *l = seen(p);
    stack(now, sp);
    om_log("STRINGS: %s a text that is free: %p, count %08lx, frame %u: \"%.40s\"", what, (void *)p, *p, om_frame, (const char *)(p + 3));
    line("now:", now);
    if (l->p == p) line("freed by:", l->from);
}
static LONG WINAPI my_dec(LONG *p)
{
    uint32_t from = (uint32_t)(uintptr_t)__builtin_return_address(0), *sp = (uint32_t *)__builtin_frame_address(0);
    if (from == 0x64f1a4 || from == 0x64f1cf || from == 0x64f26d) {
        check(p, "release of", sp);
        LONG r = real_dec(p);
        if (r <= 0) { last *l = seen(p); l->p = p; stack(l->from, sp); }
        return r;
    }
    return real_dec(p);
}
static LONG WINAPI my_inc(LONG *p)
{
    uint32_t from = (uint32_t)(uintptr_t)__builtin_return_address(0), *sp = (uint32_t *)__builtin_frame_address(0);
    if (from == 0x64efe3 || from == 0x64f389) check(p, "a new owner for", sp);
    return real_inc(p);
}
void om_strings_init(void)
{
    HMODULE exe = GetModuleHandleW(NULL);
    if (!om_get_int("dev", "check_strings", 0) || !(g_free = VirtualAlloc(NULL, SEEN * sizeof *g_free, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))) return;
    real_inc = om_import_set(exe, "KERNEL32.dll", "InterlockedIncrement", (void *)my_inc);
    real_dec = om_import_set(exe, "KERNEL32.dll", "InterlockedDecrement", (void *)my_dec);
    om_log("strings: every release of a text is checked");
}
