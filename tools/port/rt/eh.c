/* eh.c — C++ exceptions for the port (docs/findings/exceptions.md).
 * The functions register real frames on fs:0 (tools/port/eh.py), so Windows walks through them as through retail's, and retail's own code can
 * stand between them (rhost's hybrid runs).  This is __CxxFrameHandler over the compiler's tables, which lie in the module's data: who catches
 * is looked up there; the unwind steps and the catch blocks are the port's C, named by their retail addresses.
 * One difference to retail: a catch block runs in its function, after the frames above are gone.  The game throws pointers only (the listing:
 * tools/analyze/eh_tables.py), and the pointer is copied first. */
#include "p3rt.h"

STDCALL void RtlUnwind(void *frame, void *ip, void *rec, void *value);
STDCALL void RaiseException(uint32_t code, uint32_t flags, uint32_t n, const uintptr_t *args);

typedef struct { uint32_t code, flags; void *next, *at; uint32_t n; uintptr_t arg[15]; } rec_t;
typedef struct { int32_t to; uint32_t step; } unwind_t;
typedef struct { uint32_t adj; const char *type; int32_t disp; uint32_t block; } handler_t;
typedef struct { int32_t lo, hi, chi, n; const handler_t *h; } try_t;
typedef struct { uint32_t magic; int32_t states; const unwind_t *unwind; int32_t ntries; const try_t *tries; } info_t;
typedef struct { uint32_t simple; const char *type; int32_t mdisp, pdisp, vdisp, size; void *copy; } catchable_t;
typedef struct { uint32_t attr; void *dtor, *compat; const struct { int32_t n; const catchable_t *t[]; } *types; } throw_t;

#define CXX 0xE06D7363u
#define UNWINDING 6u

static int same(const char *a, const char *b)
{
    if (a == b) return 1;
    for (a += 8, b += 8; *a && *a == *b; a++, b++) ;
    return *a == *b;
}
/* destroys what was built since the state `to` */
static void unwind(struct eh_node *n, const info_t *f, int32_t (*block)(int32_t, int32_t), int32_t to)
{
    while (n->state != to && n->state >= 0 && n->state < f->states) {
        const unwind_t *u = &f->unwind[n->state];
        n->state = u->to;
        if (u->step) block((int32_t)u->step, (int32_t)(uintptr_t)(n + 1));
    }
}
static __attribute__((noinline)) void unwind_above(struct eh_node *n, rec_t *r)
{
    /* RtlUnwind gives back no register but ebp and esp */
    __asm__ volatile("pushl %%ebx\n\tpushl %%esi\n\tpushl %%edi\n\tpushl %%ebp\n\t"
                     "pushl $0\n\tpushl %1\n\tpushl $1f\n\tpushl %0\n\tcall _RtlUnwind@16\n"
                     "1:\tpopl %%ebp\n\tpopl %%edi\n\tpopl %%esi\n\tpopl %%ebx"
                     : : "a"(n), "d"(r) : "ecx", "memory", "cc");
    r->flags &= ~UNWINDING;
}
int32_t eh_frame(void *rec, void *node, uint32_t info, int32_t (*block)(int32_t at, int32_t ebp), int32_t top)
{
    rec_t *r = rec; struct eh_node *n = node; const info_t *f = (const info_t *)(uintptr_t)info;
    int32_t bp = (int32_t)(uintptr_t)(n + 1);
    __asm__ volatile("cld");
    if (r->flags & UNWINDING) { unwind(n, f, block, -1); return 1; }
    if (!top) return 1;
    int cxx = r->code == CXX && r->n >= 3 && r->arg[2];
    for (int i = 0; i < f->ntries; i++) {
        const try_t *t = &f->tries[i];
        if (n->state < t->lo || n->state > t->hi) continue;
        for (int j = 0; j < t->n; j++) {
            const handler_t *h = &t->h[j];
            const catchable_t *c = 0;
            if (h->type && h->type[8]) {
                if (!cxx) continue;
                const throw_t *w = (const throw_t *)r->arg[2];
                for (int k = 0; k < w->types->n && !c; k++) if (same(w->types->t[k]->type, h->type)) c = w->types->t[k];
                if (!c) continue;
            }
            struct eh_top *e = (struct eh_top *)(uintptr_t)(bp + top);
            e->code = r->code; e->flags = r->flags;
            e->object = cxx && r->arg[1] ? *(int32_t *)r->arg[1] : 0;
            e->thrown = cxx ? (int32_t)r->arg[2] : 0;
            int32_t p = e->object;
            if (c && p) {
                if (c->pdisp >= 0) p += c->pdisp + *(int32_t *)(*(int32_t *)(p + c->pdisp) + c->vdisp);
                p += c->mdisp;
            }
            if (c && h->disp) EH_M(int32_t, bp + h->disp) = p;
            unwind_above(n, r);
            unwind(n, f, block, t->lo);
            n->state = t->hi + 1;
            e->block = (int32_t)h->block;
            __asm__ volatile("emms");
            __builtin_longjmp(e->jump, 1);
        }
    }
    return 1;
}
void eh_again(int32_t top)
{
    struct eh_top *e = (struct eh_top *)(uintptr_t)top;
    uintptr_t a[3] = { 0x19930520, (uintptr_t)&e->object, (uintptr_t)e->thrown };
    RaiseException(e->code, e->code == CXX ? 1 : e->flags, e->code == CXX ? 3 : 0, a);
    eh_lost();
}
void eh_lost(void) { for (;;) RaiseException(0xC0000025u, 1, 0, 0); }
