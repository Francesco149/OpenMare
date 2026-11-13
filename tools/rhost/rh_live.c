/* rh_live.c — --live PORT: drive retail Patrician 3 interactively, at main-loop boundaries, over a socket.
 * Ported from openrecet tools/rhost/rh_live.c (2026-11-13); the input model is P3's: window messages, not a pad.
 *
 * rhost becomes a server on 127.0.0.1:PORT (0 = any free port → <run>\live.port). One text line in, one line out
 * ("ok ..." / "err ..."). The client (tools/drive/drive.py, `rd`) is stateless; this process is its warm cache —
 * everything it holds can be rebuilt by replaying the movie. A TICK = one main-loop iteration (main_loop_body
 * 0x4b8a40, rhost.c rh_step); a FRAME = a present (one per tick, except loading screens: several).
 *
 *   ping                                   frame / iter / rng / epoch
 *   run OPS [u=P] [a=P] [s=P,P..] [e=K]    OPS, comma-separated, in order:
 *                                            w:N           run N ticks
 *                                            mv:X:Y ld:X:Y lu:X:Y rd:X:Y ru:X:Y   mouse move / left / right down / up at
 *                                                          window-client (X, Y) of the 1280x1024 desktop (X / Y may be
 *                                                          pID: a program's value — input that reads state)
 *                                            kd:VK ku:VK ch:C   key down / up / WM_CHAR;  raw:MSG:WP:LP (hex)
 *                                          messages go into the fake queue at once (the next pump takes them); stop
 *                                          after any tick where program u holds ("until") or a holds ("avoid");
 *                                          sample the s programs every K ticks (default: at the end)
 *   r VA LEN / w VA HEX                    read / poke memory (a poke is not in the movie: `poked` is set)
 *   prog ID tok tok ..                     define RPN program ID (0..255); eval ID,ID..
 *   anchor | snap | restore ID | free ID   savestates (rh_snap.c); an anchor invalidates every id (epoch+1)
 *   diff ID [max=N] [lo=VA] [hi=VA]        dwords that differ from savestate ID (mark → act → diff)
 *   text [all]                             the strings drawn (x:y:font:mode:hex) — since the last run started (all:
 *                                          the last tick only otherwise... see below)
 *   shot PATH                              the back buffer now → PNG (headless pictures are the real frame)
 *   hash | stats | movie | dump PATH       state hashes / counters / the input movie since boot / .rhs dump
 *   explore g=P c=P,P.. [a=P] acts=A|A|.. [t=MS] [refine=MS] [seed=N] [maxlen=N] [sticky=PCT] [apply=1]
 *           [score=P] [greed=G] [hold=N [hacts=A|A..] [hgoal=0]]
 *                                          exploration on savestates (openrecet / Kirby v2): an action A = OPS
 *                                          joined with '+' (e.g. mv:400:300+ld:400:300+w:1+lu:400:300+w:10)
 *   quit                                   end the run (RESULT line, exit)
 *
 * Programs are postfix: numbers (dec / 0x hex / float), `frame`, `rng`, memory reads that pop an address (r8 r16
 * r32 s8 s16 s32 f32 f64), and + - * / // % & | ^ << >> ~ < <= > >= == != and or not neg abs min max sel(c a b)
 * sqrt sin cos atan2 hypot pow. Values are doubles. The driver compiles infix + names to this.
 *
 * The movie: every message the game was given since boot (the replayed trace's and the live ones), a persistent
 * list whose head is part of each savestate — a restore rewinds the movie with the state. `movie` returns it as
 * (frame, msg, wparam, lparam) — a flat rhost trace that replays to this state in a fresh process.
 *
 * Screen text: every string the SGL draws goes through sub_500EEE0(x, y, rect, str, len) (sgl_DrawText,
 * sgl_DrawText_Rect); its call sites in the SGL are redirected to a thunk that notes the arguments (on a private
 * stack: no retail memory written — a live session's state stays a plain replay's) and jumps on. Coordinates are
 * the SGL's (800x600 in the menus, 1280x1024 in game; the driver maps them to window-client pixels). */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include "rhost.h"
#include <math.h>
#include <stddef.h>

/* ---------------- string builder ---------------- */
typedef struct { char *p; size_t n, cap; } sb_t;
static void sb_put(sb_t *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2 + 256; b->p = realloc(b->p, b->cap); }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void sb_f(sb_t *b, const char *fmt, ...)
{
    char t[512]; va_list ap; va_start(ap, fmt); int n = vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
    if (n > 0) sb_put(b, t, (size_t)(n < (int)sizeof t ? n : (int)sizeof t - 1));
}

/* ---------------- the movie ---------------- */
typedef struct mnode { struct mnode *parent; uint32_t frame, iter, m, w, l; } mnode_t;
static mnode_t *g_mhead;
static mnode_t *g_mchunk; static uint32_t g_mleft; static uint64_t g_mnodes;
static int g_poked; static uint32_t g_epoch = 1;
void rh_live_note(uint32_t frame, UINT m, WPARAM w, LPARAM l)
{
    if (!g_mleft) { g_mchunk = malloc(65536 * sizeof(mnode_t)); g_mleft = 65536; if (!g_mchunk) rh_fatal("movie: out of memory"); }
    mnode_t *n = g_mchunk++; g_mleft--; g_mnodes++;
    n->parent = g_mhead; n->frame = frame; n->iter = g_iter; n->m = m; n->w = (uint32_t)w; n->l = (uint32_t)l;
    g_mhead = n;
}
static mnode_t **movie_list(mnode_t *head, mnode_t *stop, size_t *n)
{
    size_t k = 0;
    for (mnode_t *m = head; m && m != stop; m = m->parent) k++;
    mnode_t **v = malloc((k ? k : 1) * sizeof *v);
    size_t i = k;
    for (mnode_t *m = head; m && m != stop; m = m->parent) v[--i] = m;
    *n = k;
    return v;
}

/* ---------------- screen text ---------------- */
#define VA_SGL_TEXT   0x0500eee0u   /* sub_500EEE0(x, y, rect*, str, len): every SGL text draw */
#define VA_SGL_FONT   0x05080a88u   /* the current font (dword_5080A88) */
#define VA_SGL_TMODE  0x05099534u   /* sgl_SetTextMode: 2 right, 3 centred */
typedef struct { int32_t x, y, w; uint32_t font, mode, iter; uint16_t len; char s[200]; } trow_t;
#define MAX_TROW 2048
static trow_t g_trow[MAX_TROW]; static int g_ntrow, g_trow_since;
uint32_t g_txt_esp, g_txt_stack;
__attribute__((used)) void __cdecl text_record(void)
{
    const uint32_t *a = (const uint32_t *)(uintptr_t)g_txt_esp;      /* [0] ret, [1] x, [2] y, [3] rect, [4] str, [5] len */
    const char *str = (const char *)(uintptr_t)a[4];
    if (!str || (uint32_t)(uintptr_t)str < 0x10000u) return;
    int len = 0; while (len < (int)sizeof g_trow[0].s - 1 && str[len]) len++;   /* a[5] is the pixel width (sgl_StrLen), not a length */
    for (int i = 0; i < g_ntrow; i++)                                /* one row per position: the newest string wins */
        if (g_trow[i].x == (int32_t)a[1] && g_trow[i].y == (int32_t)a[2] && g_trow[i].font == G32(VA_SGL_FONT)) {
            g_trow[i].iter = g_iter; g_trow[i].w = (int32_t)a[5]; g_trow[i].mode = G32(VA_SGL_TMODE);
            memcpy(g_trow[i].s, str, (size_t)len); g_trow[i].s[len] = 0; g_trow[i].len = (uint16_t)len;
            return;
        }
    if (g_ntrow >= MAX_TROW) {                                         /* full: drop the oldest */
        int o = 0; for (int i = 1; i < g_ntrow; i++) if (g_trow[i].iter < g_trow[o].iter) o = i;
        g_trow[o] = g_trow[--g_ntrow];
    }
    trow_t *t = &g_trow[g_ntrow++];
    t->x = (int32_t)a[1]; t->y = (int32_t)a[2]; t->w = (int32_t)a[5]; t->font = G32(VA_SGL_FONT); t->mode = G32(VA_SGL_TMODE); t->iter = g_iter;
    memcpy(t->s, str, (size_t)len); t->s[len] = 0; t->len = (uint16_t)len;
}
__attribute__((naked)) static void text_thunk(void)
{
    __asm__("movl %esp, _g_txt_esp\n\t movl _g_txt_stack, %esp\n\t pushfl\n\t pushal\n\t call _text_record\n\t popal\n\t popfl\n\t"
            "movl _g_txt_esp, %esp\n\t pushl $0x500eee0\n\t ret");
}
void rh_text_begin(void) { }
static void text_clear(void) { g_ntrow = 0; g_trow_since = 0; }
void rh_live_on_map(const rh_mod_t *m)
{
    if (!O.live || _stricmp(m->name, "ddraw_Dll.dll")) return;
    if (!g_txt_stack) { uint8_t *st = VirtualAlloc(NULL, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); g_txt_stack = (uint32_t)(uintptr_t)st + 0x10000 - 64; }
    int n = redirect_calls_in(m->text_lo, m->text_hi, VA_SGL_TEXT, (void *)text_thunk);
    rh_log("live: screen text from %d SGL draw call sites\n", n);
}
void *rh_text_snap(void)
{
    size_t n = 2 * sizeof(int);
    for (int i = 0; i < g_ntrow; i++) n += offsetof(trow_t, s) + g_trow[i].len;
    uint8_t *b = malloc(n), *p = b;
    memcpy(p, &g_ntrow, sizeof(int)); p += sizeof(int); memcpy(p, &g_trow_since, sizeof(int)); p += sizeof(int);
    for (int i = 0; i < g_ntrow; i++) { size_t l = offsetof(trow_t, s) + g_trow[i].len; memcpy(p, &g_trow[i], l); p += l; }
    return b;
}
void rh_text_unsnap(void *blob)
{
    if (!blob) return;
    const uint8_t *p = blob;
    memcpy(&g_ntrow, p, sizeof(int)); p += sizeof(int); memcpy(&g_trow_since, p, sizeof(int)); p += sizeof(int);
    for (int i = 0; i < g_ntrow; i++) {
        memcpy(&g_trow[i], p, offsetof(trow_t, s)); p += offsetof(trow_t, s);
        memcpy(g_trow[i].s, p, g_trow[i].len); g_trow[i].s[g_trow[i].len] = 0; p += g_trow[i].len;
    }
}

/* ---------------- programs (postfix) ---------------- */
enum { OP_NUM, OP_R8, OP_R16, OP_R32, OP_S8, OP_S16, OP_S32, OP_F32, OP_F64, OP_FRAME, OP_RNG, OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_FDIV,
       OP_MOD, OP_AND, OP_OR, OP_XOR, OP_SHL, OP_SHR, OP_INV, OP_LT, OP_LE, OP_GT, OP_GE, OP_EQ, OP_NE, OP_LAND, OP_LOR, OP_LNOT,
       OP_NEG, OP_ABS, OP_MIN, OP_MAX, OP_SEL, OP_SQRT, OP_SIN, OP_COS, OP_ATAN2, OP_HYPOT, OP_POW };
static const char *const OPN[] = { "", "r8", "r16", "r32", "s8", "s16", "s32", "f32", "f64", "frame", "rng", "+", "-", "*", "/", "//", "%",
                                   "&", "|", "^", "<<", ">>", "~", "<", "<=", ">", ">=", "==", "!=", "and", "or", "not", "neg", "abs",
                                   "min", "max", "sel", "sqrt", "sin", "cos", "atan2", "hypot", "pow" };
typedef struct { uint8_t op; double v; } ins_t;
typedef struct { int n; ins_t *c; } prog_t;
#define NPROG 256
static prog_t g_prog[NPROG];
static long g_bad_reads;

static int mem_ok(uint32_t a, uint32_t n)
{
    if (a + n < a) return 0;     /* wraps past 4 GB (e.g. an overflowed strtoul = 0xffffffff): the walk below never ends */
    if (a >= RT_IMG_LO && a + n <= RT_IMG_HI && a + n >= a) return 1;
    MEMORY_BASIC_INFORMATION mi;
    for (uint32_t p = a & ~0xfffu; p < a + n; ) {
        if (!VirtualQuery((void *)(uintptr_t)p, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
        uint32_t hi = (uint32_t)(uintptr_t)mi.BaseAddress + (uint32_t)mi.RegionSize;
        if (hi <= p) return 0;
        p = hi;
    }
    return 1;
}
static double vm_eval(const prog_t *p)
{
    double st[64]; int sp = 0;
    for (int i = 0; i < p->n; i++) {
        const ins_t *x = &p->c[i];
        #define A st[sp - 2]
        #define B st[sp - 1]
        #define BIN(expr) do { if (sp < 2) return 0; double r_ = (expr); sp--; st[sp - 1] = r_; } while (0)
        #define I64(v) ((int64_t)(v))
        switch (x->op) {
        case OP_NUM: if (sp < 64) st[sp++] = x->v; break;
        case OP_FRAME: if (sp < 64) st[sp++] = g_frame; break;
        case OP_RNG: if (sp < 64) st[sp++] = rh_retail_rng(); break;
        case OP_R8: case OP_R16: case OP_R32: case OP_S8: case OP_S16: case OP_S32: case OP_F32: case OP_F64: {
            if (sp < 1) return 0;
            uint32_t a = (uint32_t)(int64_t)st[sp - 1], n = x->op == OP_F64 ? 8 : (x->op == OP_R8 || x->op == OP_S8) ? 1 : (x->op == OP_R16 || x->op == OP_S16) ? 2 : 4;
            if (!mem_ok(a, n)) { g_bad_reads++; st[sp - 1] = 0; break; }
            const void *q = (const void *)(uintptr_t)a;
            st[sp - 1] = x->op == OP_R8 ? *(const uint8_t *)q : x->op == OP_S8 ? *(const int8_t *)q : x->op == OP_R16 ? *(const uint16_t *)q :
                         x->op == OP_S16 ? *(const int16_t *)q : x->op == OP_R32 ? *(const uint32_t *)q : x->op == OP_S32 ? *(const int32_t *)q :
                         x->op == OP_F32 ? (double)*(const float *)q : *(const double *)q;
            break;
        }
        case OP_ADD: BIN(A + B); break;
        case OP_SUB: BIN(A - B); break;
        case OP_MUL: BIN(A * B); break;
        case OP_DIV: BIN(B != 0 ? A / B : 0); break;
        case OP_FDIV: BIN(B != 0 ? floor(A / B) : 0); break;
        case OP_MOD: BIN(B != 0 ? A - floor(A / B) * B : 0); break;
        case OP_AND: BIN((double)(I64(A) & I64(B))); break;
        case OP_OR: BIN((double)(I64(A) | I64(B))); break;
        case OP_XOR: BIN((double)(I64(A) ^ I64(B))); break;
        case OP_SHL: BIN((double)(I64(A) << (I64(B) & 63))); break;
        case OP_SHR: BIN((double)(I64(A) >> (I64(B) & 63))); break;
        case OP_LT: BIN(A < B); break;
        case OP_LE: BIN(A <= B); break;
        case OP_GT: BIN(A > B); break;
        case OP_GE: BIN(A >= B); break;
        case OP_EQ: BIN(A == B); break;
        case OP_NE: BIN(A != B); break;
        case OP_LAND: BIN(A != 0 && B != 0); break;
        case OP_LOR: BIN(A != 0 || B != 0); break;
        case OP_MIN: BIN(A < B ? A : B); break;
        case OP_MAX: BIN(A > B ? A : B); break;
        case OP_INV: if (sp < 1) return 0; st[sp - 1] = (double)(uint32_t)~(uint32_t)I64(st[sp - 1]); break;
        case OP_LNOT: if (sp < 1) return 0; st[sp - 1] = st[sp - 1] == 0; break;
        case OP_NEG: if (sp < 1) return 0; st[sp - 1] = -st[sp - 1]; break;
        case OP_ABS: if (sp < 1) return 0; st[sp - 1] = fabs(st[sp - 1]); break;
        case OP_SQRT: if (sp < 1) return 0; st[sp - 1] = st[sp - 1] > 0 ? sqrt(st[sp - 1]) : 0; break;
        case OP_SIN: if (sp < 1) return 0; st[sp - 1] = sin(st[sp - 1]); break;
        case OP_COS: if (sp < 1) return 0; st[sp - 1] = cos(st[sp - 1]); break;
        case OP_ATAN2: BIN(atan2(A, B)); break;
        case OP_HYPOT: BIN(sqrt(A * A + B * B)); break;
        case OP_POW: BIN((A < 0 && B != floor(B)) || (A == 0 && B < 0) ? 0 : pow(A, B)); break;
        case OP_SEL: if (sp < 3) return 0; { double r = st[sp - 3] != 0 ? st[sp - 2] : st[sp - 1]; sp -= 2; st[sp - 1] = r; } break;
        }
        #undef A
        #undef B
        #undef BIN
        #undef I64
    }
    return sp ? st[sp - 1] : 0;
}
static int prog_define(int id, char **tok, int ntok, sb_t *err)
{
    ins_t *c = malloc((ntok ? ntok : 1) * sizeof *c);
    for (int i = 0; i < ntok; i++) {
        int op = -1;
        for (int k = 1; k < (int)(sizeof OPN / sizeof OPN[0]); k++) if (!strcmp(tok[i], OPN[k])) { op = k; break; }
        if (op < 0) {
            char *e; double v = (tok[i][0] == '0' && (tok[i][1] == 'x' || tok[i][1] == 'X')) ? (double)strtoull(tok[i], &e, 16) : strtod(tok[i], &e);
            if (*e || e == tok[i]) { sb_f(err, "bad token '%s'", tok[i]); free(c); return -1; }
            c[i].op = OP_NUM; c[i].v = v;
        } else { c[i].op = (uint8_t)op; c[i].v = 0; }
    }
    free(g_prog[id].c); g_prog[id].c = c; g_prog[id].n = ntok;
    return 0;
}
static int pid_of(const char *s) { char *e; long v = strtol(s, &e, 10); return (*e || e == s || v < 0 || v >= NPROG || !g_prog[v].c) ? -1 : (int)v; }
static int pid_list(const char *s, int *out, int max)
{
    int n = 0; char b[512]; snprintf(b, sizeof b, "%s", s);
    for (char *t = strtok(b, ","); t; t = strtok(NULL, ",")) { if (n == max) return -1; int p = pid_of(t); if (p < 0) return -1; out[n++] = p; }
    return n;
}

/* ---------------- ops ---------------- */
enum { K_WAIT, K_MOVE, K_LD, K_LU, K_RD, K_RU, K_KD, K_KU, K_CH, K_RAW };
typedef struct { uint8_t kind; int16_t px, py; uint32_t a, b, c; } op_t;   /* px / py >= 0: X / Y = that program's value */
static int parse_ops(const char *s, op_t **out, char sep)
{
    int n = 0, cap = 16; op_t *v = malloc(cap * sizeof *v);
    char buf[4096]; snprintf(buf, sizeof buf, "%s", s);
    char sepstr[2] = { sep, 0 };
    char *save = NULL;
    for (char *t = strtok_r(buf, sepstr, &save); t; t = strtok_r(NULL, sepstr, &save)) {
        char *f[4] = { 0 }; int nf = 0;
        for (char *q = t; nf < 4; ) { f[nf++] = q; q = strchr(q, ':'); if (!q) break; *q++ = 0; }
        static const char *K[] = { "w", "mv", "ld", "lu", "rd", "ru", "kd", "ku", "ch", "raw" };
        int k = -1; for (int i = 0; i < 10; i++) if (!strcmp(f[0], K[i])) k = i;
        if (k < 0) { free(v); return -1; }
        op_t o = { (uint8_t)k, -1, -1, 0, 0, 0 };
        if (k >= K_MOVE && k <= K_RU) {
            if (nf != 3) { free(v); return -1; }
            for (int j = 1; j <= 2; j++) {
                if (f[j][0] == 'p') { int pid = atoi(f[j] + 1); if (pid < 0 || pid >= NPROG || !g_prog[pid].c) { free(v); return -1; } if (j == 1) o.px = (int16_t)pid; else o.py = (int16_t)pid; }
                else if (j == 1) o.a = (uint32_t)strtol(f[j], 0, 10); else o.b = (uint32_t)strtol(f[j], 0, 10);
            }
        } else if (k == K_RAW) {
            if (nf != 4) { free(v); return -1; }
            o.a = (uint32_t)strtoul(f[1], 0, 16); o.b = (uint32_t)strtoul(f[2], 0, 16); o.c = (uint32_t)strtoul(f[3], 0, 16);
        } else {
            if (nf != 2) { free(v); return -1; }
            o.a = (uint32_t)strtoul(f[1], 0, 0);
        }
        if (n == cap) { cap *= 2; v = realloc(v, cap * sizeof *v); }
        v[n++] = o;
    }
    *out = v;
    return n;
}
static double now_ms(void)
{
    static LARGE_INTEGER f; LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}
/* one non-wait op: its message(s) into the fake queue (mouse sugar: rh_input computes the button state) */
static void do_event(const op_t *o)
{
    int32_t x = o->px >= 0 ? (int32_t)lround(vm_eval(&g_prog[o->px])) : (int32_t)o->a, y = o->py >= 0 ? (int32_t)lround(vm_eval(&g_prog[o->py])) : (int32_t)o->b;
    LPARAM xy = MAKELPARAM((WORD)(int16_t)x, (WORD)(int16_t)y);
    switch (o->kind) {
    case K_MOVE: rh_input_inject(WM_MOUSEMOVE, 0, xy); break;
    case K_LD: rh_input_inject(WM_MOUSEMOVE, 0, xy); rh_input_inject(WM_LBUTTONDOWN, 0, xy); break;
    case K_LU: rh_input_inject(WM_MOUSEMOVE, 0, xy); rh_input_inject(WM_LBUTTONUP, 0, xy); break;
    case K_RD: rh_input_inject(WM_MOUSEMOVE, 0, xy); rh_input_inject(WM_RBUTTONDOWN, 0, xy); break;
    case K_RU: rh_input_inject(WM_MOUSEMOVE, 0, xy); rh_input_inject(WM_RBUTTONUP, 0, xy); break;
    case K_KD: rh_input_inject(WM_KEYDOWN, o->a, 1); break;
    case K_KU: rh_input_inject(WM_KEYUP, o->a, 0xC0000001u); break;
    case K_CH: rh_input_inject(WM_CHAR, o->a, 1); break;
    case K_RAW: rh_input_inject(o->a, o->b, (LPARAM)o->c); break;
    }
}
static uint32_t ops_ticks(const op_t *v, int n) { uint32_t t = 0; for (int i = 0; i < n; i++) if (v[i].kind == K_WAIT) t += v[i].a; return t; }

/* ---------------- explore ---------------- */
typedef struct { uint64_t key; int snap; uint32_t frames, chosen, born; mnode_t *head; double v[6], score; } cell_t;
static uint64_t g_xs;
static uint32_t xrand(void) { g_xs ^= g_xs << 13; g_xs ^= g_xs >> 7; g_xs ^= g_xs << 17; return (uint32_t)(g_xs >> 16); }
static double xunit(void) { return xrand() / 4294967296.0; }
static uint64_t cell_key(const int *cp, int nc, double *vals)
{
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < nc; i++) {
        double v = vm_eval(&g_prog[cp[i]]); if (i < 6) vals[i] = v;
        uint64_t u; memcpy(&u, &v, 8); if (v == 0) u = 0;
        h ^= u; h *= 1099511628211ull; h ^= h >> 29;
    }
    return h ? h : 1;
}
/* the path from the root (iteration root_iter) to head, `ticks` long, as OPS: the exact messages, with waits */
static void path_ops(mnode_t *head, mnode_t *root_head, uint32_t root_iter, uint32_t ticks, sb_t *out)
{
    size_t n; mnode_t **v = movie_list(head, root_head, &n);
    uint32_t at = root_iter; int first = 1;
    for (size_t i = 0; i < n; i++) {
        if (v[i]->iter > at) { sb_f(out, "%sw:%u", first ? "" : ",", v[i]->iter - at); first = 0; at = v[i]->iter; }
        sb_f(out, "%sraw:%x:%x:%x", first ? "" : ",", v[i]->m, v[i]->w, v[i]->l); first = 0;
    }
    if (root_iter + ticks > at) sb_f(out, "%sw:%u", first ? "" : ",", root_iter + ticks - at);
    free(v);
}
static long evict_cells(cell_t *cells, int n, const cell_t *keep)
{
    uint64_t sum = 0; int live = 0; long ev = 0;
    for (int i = 1; i < n; i++) if (cells[i].snap) { sum += cells[i].chosen; live++; }
    uint32_t thr = live ? (uint32_t)(sum / (uint64_t)live) : 0;
    for (int i = 1; i < n; i++) if (cells[i].snap && cells[i].chosen >= thr && &cells[i] != keep) { rh_snap_free(cells[i].snap); cells[i].snap = 0; ev++; }
    return ev;
}
typedef struct { int n, goal, avoid, need_goal, nact; op_t **acts; const int *alen; } hold_t;
/* run one action from its start, checking goal / avoid after each tick; returns 1 goal, -1 avoid, 0 neither */
typedef struct { const op_t *v; int n, i; uint32_t left; } runner_t;
static int runner_tick(runner_t *r)        /* events up to the next wait, then one tick; 0 = the action is done */
{
    while (r->i < r->n && (r->v[r->i].kind != K_WAIT || (r->left == 0 && r->v[r->i].a == 0))) {
        if (r->v[r->i].kind != K_WAIT) do_event(&r->v[r->i]);
        r->i++;
    }
    if (r->i >= r->n) return 0;
    if (!r->left) r->left = r->v[r->i].a;
    rh_step(); r->left--;
    if (!r->left) r->i++;
    return 1;
}
static int hold_try(const hold_t *h, int which, uint64_t *ticks)
{
    runner_t r = { h->acts[which], h->alen[which], 0, 0 };
    for (int k = 0; k < h->n; k++) {
        if (!runner_tick(&r)) { r.i = 0; r.left = 0; if (!runner_tick(&r)) return 0; }   /* cycled */
        (*ticks)++;
        if (h->avoid >= 0 && vm_eval(&g_prog[h->avoid]) != 0) return 0;
    }
    return !h->need_goal || vm_eval(&g_prog[h->goal]) != 0;
}
static void do_explore(int goal, int avoid, const int *cp, int nc, op_t **acts, const int *alen, int nact, double tlimit, double refine,
                       int maxlen, double sticky, int apply, int score, double greed, const hold_t *hold, sb_t *out)
{
    if (!rh_snap_anchored() || rh_snap_dirty() > 12000) { int r = rh_snap_anchor(); if (r) { sb_f(out, r == -2 ? "err busy (a retail worker thread is alive: step on and retry)" : "err anchor failed"); return; } g_epoch++; }
    int root = rh_snap_take();
    if (!root) { sb_f(out, "err no savestate (busy, or pool exhausted)"); return; }
    mnode_t *root_head = g_mhead; uint32_t root_iter = g_iter;
    int cap = 4096, n = 0, mapcap = 16384; cell_t *cells = malloc(cap * sizeof *cells); int *map = calloc(mapcap, sizeof *map);
    #define FIND(k, slot) do { slot = (uint32_t)((k) * 11400714819323198485ull >> 40) % (uint32_t)mapcap; \
                               while (map[slot] && cells[map[slot] - 1].key != (k)) slot = (slot + 1) % (uint32_t)mapcap; } while (0)
    double vals[6] = { 0 }; uint64_t k0 = cell_key(cp, nc, vals); uint32_t s0; FIND(k0, s0);
    double sc0 = score >= 0 ? vm_eval(&g_prog[score]) : 0, smin = sc0, smax = sc0;
    cells[0] = (cell_t){ k0, root, 0, 0, 0, root_head, { vals[0], vals[1], vals[2], vals[3], vals[4], vals[5] }, sc0 }; map[s0] = 1; n = 1;
    #define WEIGHT(i) ((1.0 / sqrt(1.0 + cells[i].chosen)) * (it - cells[i].born <= 2 ? 3.0 : 1.0) * \
                       (score >= 0 && smax > smin ? exp(greed * (cells[i].score - smin) / (smax - smin)) : 1.0))
    double t0 = now_ms(), tbest = 0; uint32_t best = 0, it = 0; uint64_t ticks = 0; mnode_t *best_head = NULL; long pruned = 0, evicted = 0, rejected = 0, held = 0, busy = 0; int best_tail = -1;
    uint32_t hn = hold && hold->n > 0 ? (uint32_t)hold->n : 0;
    while (1) {
        double now = now_ms();
        if (!best && now - t0 > tlimit) break;
        if (best && now - tbest > refine) break;
        it++;
        double tw = 0;
        for (int i = 0; i < n; i++) { if (!cells[i].snap || (best && cells[i].frames + 1 >= best)) continue; tw += WEIGHT(i); }
        if (tw <= 0) break;
        double pick = xunit() * tw; int ei = -1;
        for (int i = 0; i < n; i++) { if (!cells[i].snap || (best && cells[i].frames + 1 >= best)) continue; ei = i; pick -= WEIGHT(i); if (pick <= 0) break; }
        cells[ei].chosen++;
        rh_snap_restore(cells[ei].snap);
        uint32_t f = cells[ei].frames; int a = (int)(xrand() % (uint32_t)nact), len = 1 + (int)(xrand() % (uint32_t)maxlen), stop = 0;
        for (int k = 0; k < len && !stop; k++) {
            if (k && xunit() > sticky) a = (int)(xrand() % (uint32_t)nact);
            runner_t r = { acts[a], alen[a], 0, 0 };
            while (!stop && runner_tick(&r)) {
                f++; ticks++;
                if (vm_eval(&g_prog[goal]) != 0) {
                    stop = 1;
                    if (best && f >= best) break;
                    int tail = -1;
                    if (hn) {
                        int hs = rh_snap_take();
                        if (!hs) { evicted += evict_cells(cells, n, &cells[ei]); hs = rh_snap_take(); }
                        if (!hs) { rejected++; break; }
                        for (int t = 0; t < hold->nact && tail < 0; t++) { if (t) rh_snap_restore(hs); if (hold_try(hold, t, &ticks)) tail = t; }
                        rh_snap_free(hs);
                        if (tail < 0) { rejected++; break; }
                        held++;
                    }
                    best = f; best_head = g_mhead; best_tail = tail; tbest = now_ms();
                }
                else if (avoid >= 0 && vm_eval(&g_prog[avoid]) != 0) { pruned++; stop = 1; }
                else if (best && f + 1 >= best) stop = 1;
            }
            if (stop) break;
            uint64_t key = cell_key(cp, nc, vals); uint32_t slot; FIND(key, slot);
            cell_t *c = map[slot] ? &cells[map[slot] - 1] : NULL;
            double sc = score >= 0 ? vm_eval(&g_prog[score]) : 0;
            if (c && c->snap && !(sc > c->score || (sc == c->score && f < c->frames))) continue;
            if (rh_thread_busy()) { busy++; continue; }            /* a worker fiber is alive here: no savestate, explore on */
            int id = rh_snap_take();
            if (!id) { evicted += evict_cells(cells, n, c); id = rh_snap_take(); if (!id) continue; }
            if (c) { if (c->snap && c->snap != root) rh_snap_free(c->snap); c->chosen /= 2; }
            else {
                if (n == cap) { cap *= 2; cells = realloc(cells, cap * sizeof *cells); }
                if ((n + 1) * 2 > mapcap) {
                    mapcap *= 2; free(map); map = calloc(mapcap, sizeof *map);
                    for (int i = 0; i < n; i++) { uint32_t s2; FIND(cells[i].key, s2); map[s2] = i + 1; }
                    FIND(key, slot);
                }
                c = &cells[n++]; map[slot] = n; c->key = key; c->chosen = 0;
                for (int i = 0; i < 6; i++) c->v[i] = vals[i];
            }
            c->snap = id; c->frames = f; c->born = it; c->head = g_mhead; c->score = sc;
            if (sc < smin) smin = sc;
            if (sc > smax) smax = sc;
        }
    }
    double ms = now_ms() - t0;
    rh_snap_restore(root);
    sb_f(out, "ok found=%d ticks_to_goal=%u cells=%d iters=%u ticks=%llu ms=%.0f pruned=%ld evicted=%ld busy=%ld dirty=%u epoch=%u", best != 0, best ? best + hn : 0, n, it,
         (unsigned long long)ticks, ms, pruned, evicted, busy, rh_snap_dirty(), g_epoch);
    if (hn) sb_f(out, " hold=%u held=%ld rejected=%ld", hn, held, rejected);
    if (best && hn) sb_f(out, " arrive=%u tail=%d", best, best_tail);
    if (best) {
        sb_t path = { 0 }; path_ops(best_head, root_head, root_iter, best + hn, &path);
        sb_f(out, " path="); sb_put(out, path.p ? path.p : "", path.n);
        if (apply) {
            op_t *pv; int np = parse_ops(path.p ? path.p : "", &pv, ',');
            if (np >= 0) { runner_t r = { pv, np, 0, 0 }; while (runner_tick(&r)) {} free(pv); }
            sb_f(out, " applied=1 holds=%d avoid=%d frame=%u", vm_eval(&g_prog[goal]) != 0, avoid >= 0 && vm_eval(&g_prog[avoid]) != 0, g_frame);
        }
        free(path.p);
    } else {
        sb_f(out, " newest=");
        int shown = 0;
        for (int i = n - 1; i >= 0 && shown < 8; i--, shown++) {
            sb_f(out, "%s%u@", shown ? ";" : "", cells[i].frames);
            for (int k = 0; k < nc && k < 6; k++) sb_f(out, "%s%.6g", k ? "/" : "", cells[i].v[k]);
        }
        if (score >= 0) {
            int bi = 0;
            for (int i = 1; i < n; i++) if (cells[i].score > cells[bi].score || (cells[i].score == cells[bi].score && cells[i].frames < cells[bi].frames)) bi = i;
            sb_f(out, " score0=%.9g bscore=%.9g bframes=%u", sc0, cells[bi].score, cells[bi].frames);
            if (cells[bi].frames) { sb_t path = { 0 }; path_ops(cells[bi].head, root_head, root_iter, cells[bi].frames, &path); sb_f(out, " bpath="); sb_put(out, path.p ? path.p : "", path.n); free(path.p); }
        }
    }
    for (int i = 0; i < n; i++) if (cells[i].snap && cells[i].snap != root) rh_snap_free(cells[i].snap);
    rh_snap_free(root);
    free(cells); free(map);
    #undef FIND
    #undef WEIGHT
}

/* ---------------- the server ---------------- */
static SOCKET g_ls = INVALID_SOCKET, g_cs = INVALID_SOCKET;
static char g_in[1 << 16]; static int g_in_n;
void rh_live_install(void)
{
    WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) rh_fatal("live: WSAStartup failed");
    g_ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((u_short)O.live_port);
    int one = 1; setsockopt(g_ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
    if (g_ls == INVALID_SOCKET || bind(g_ls, (struct sockaddr *)&a, sizeof a) || listen(g_ls, 4))
        rh_fatal("live: cannot listen on 127.0.0.1:%d (err %d)", O.live_port, WSAGetLastError());
    int al = sizeof a; getsockname(g_ls, (struct sockaddr *)&a, &al);
    O.live_port = ntohs(a.sin_port);
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\live.port.tmp", O.rundir);
    char q[MAX_PATH]; snprintf(q, sizeof q, "%s\\live.port", O.rundir);
    FILE *f = fopen(p, "w"); if (f) { fprintf(f, "%d %lu\n", O.live_port, (unsigned long)GetCurrentProcessId()); fclose(f); MoveFileExA(p, q, MOVEFILE_REPLACE_EXISTING); }
    rh_snap_register("movie.head", &g_mhead, sizeof g_mhead);
    g_xs = 0x9E3779B97F4A7C15ull;
    rh_log("live: serving on 127.0.0.1:%d\n", O.live_port);
}
/* a session nobody talks to for --live-idle seconds (default 1800) ends itself: it holds
 * ~0.5 GB, and its whole state can be rebuilt from the movie */
static int wait_readable(SOCKET s)
{
    fd_set f; FD_ZERO(&f); FD_SET(s, &f);
    struct timeval tv = { (long)(O.live_idle ? O.live_idle : 1800), 0 };
    return select(0, &f, NULL, NULL, &tv) > 0;
}
static int read_line(char *out, int cap)             /* blocking; -1 = the client went away */
{
    for (;;) {
        for (int i = 0; i < g_in_n; i++)
            if (g_in[i] == '\n') {
                int n = i < cap - 1 ? i : cap - 1;
                memcpy(out, g_in, (size_t)n); out[n] = 0;
                if (n && out[n - 1] == '\r') out[n - 1] = 0;
                memmove(g_in, g_in + i + 1, (size_t)(g_in_n - i - 1)); g_in_n -= i + 1;
                return n;
            }
        if (g_in_n == (int)sizeof g_in) g_in_n = 0;   /* an over-long line: drop it */
        if (!wait_readable(g_cs)) rh_finish("live-idle");
        int r = recv(g_cs, g_in + g_in_n, (int)sizeof g_in - g_in_n, 0);
        if (r <= 0) return -1;
        g_in_n += r;
    }
}
static void send_all(const char *p, size_t n)
{
    while (n) { int r = send(g_cs, p, (int)(n > (1 << 20) ? (1 << 20) : n), 0); if (r <= 0) return; p += r; n -= (size_t)r; }
}
static const char *opt(char **tok, int ntok, const char *key)
{
    size_t kl = strlen(key);
    for (int i = 1; i < ntok; i++) if (!strncmp(tok[i], key, kl) && tok[i][kl] == '=') return tok[i] + kl + 1;
    return NULL;
}
static void status(sb_t *o)
{
    sb_f(o, "frame=%u iter=%u rng=%08x mouse=%d,%d epoch=%u poked=%d busy=%d", g_frame, g_iter, rh_retail_rng(),
         (int)G32(VA_MOUSE_X), (int)G32(VA_MOUSE_Y), g_epoch, g_poked, rh_thread_busy());
}
static void hexs(sb_t *o, const char *s, int n) { static const char X[] = "0123456789abcdef"; for (int k = 0; k < n; k++) { uint8_t b = (uint8_t)s[k]; char h[2] = { X[b >> 4], X[b & 15] }; sb_put(o, h, 2); } }

static void command(char *line, sb_t *o)
{
    char *tok[600]; int nt = 0;
    for (char *t = strtok(line, " \t"); t && nt < 600; t = strtok(NULL, " \t")) tok[nt++] = t;
    if (!nt) { sb_f(o, "err empty"); return; }
    const char *c = tok[0];
    if (!strcmp(c, "ping")) { sb_f(o, "ok "); status(o); }
    else if (!strcmp(c, "run")) {
        if (nt < 2) { sb_f(o, "err run OPS"); return; }
        op_t *v; int nv = parse_ops(tok[1], &v, ',');
        if (nv < 0) { sb_f(o, "err bad ops"); return; }
        const char *su = opt(tok, nt, "u"), *sa = opt(tok, nt, "a"), *ss = opt(tok, nt, "s"), *se = opt(tok, nt, "e");
        int u = su ? pid_of(su) : -1, a = sa ? pid_of(sa) : -1, sp[32], nsp = ss ? pid_list(ss, sp, 32) : 0;
        if ((su && u < 0) || (sa && a < 0) || nsp < 0) { free(v); sb_f(o, "err undefined program"); return; }
        uint32_t every = se ? (uint32_t)strtoul(se, 0, 10) : 0, ran = 0;
        const char *why = "end"; sb_t smp = { 0 };
        runner_t r = { v, nv, 0, 0 };
        while (runner_tick(&r)) {
            ran++;
            if (every && ran % every == 0) {
                sb_f(&smp, "%s%u", smp.n ? ";" : "", g_frame);
                for (int k = 0; k < nsp; k++) sb_f(&smp, ":%.9g", vm_eval(&g_prog[sp[k]]));
            }
            if (u >= 0 && vm_eval(&g_prog[u]) != 0) { why = "until"; break; }
            if (a >= 0 && vm_eval(&g_prog[a]) != 0) { why = "avoid"; break; }
        }
        if (why[0] == 'e') while (r.i < r.n) { if (r.v[r.i].kind != K_WAIT) do_event(&r.v[r.i]); r.i++; }   /* trailing events */
        free(v);
        sb_f(o, "ok ran=%u stop=%s ", ran, why); status(o);
        if (nsp) {
            sb_f(o, " now=");
            for (int k = 0; k < nsp; k++) sb_f(o, "%s%.9g", k ? ":" : "", vm_eval(&g_prog[sp[k]]));
            if (every) { sb_f(o, " samples="); sb_put(o, smp.p ? smp.p : "", smp.n); }
        }
        free(smp.p);
    }
    else if (!strcmp(c, "prog")) {
        int id = nt >= 2 ? atoi(tok[1]) : -1;
        if (id < 0 || id >= NPROG) { sb_f(o, "err prog ID(0..%d) tokens", NPROG - 1); return; }
        sb_t e = { 0 };
        if (prog_define(id, tok + 2, nt - 2, &e)) { sb_f(o, "err %s", e.p); free(e.p); return; }
        sb_f(o, "ok id=%d n=%d", id, nt - 2);
    }
    else if (!strcmp(c, "eval")) {
        int ids[64], n = nt >= 2 ? pid_list(tok[1], ids, 64) : -1;
        if (n < 0) { sb_f(o, "err undefined program"); return; }
        long bad0 = g_bad_reads;
        sb_f(o, "ok v=");
        for (int i = 0; i < n; i++) sb_f(o, "%s%.17g", i ? ":" : "", vm_eval(&g_prog[ids[i]]));
        sb_f(o, " badreads=%ld frame=%u", g_bad_reads - bad0, g_frame);
    }
    else if (!strcmp(c, "r")) {
        uint32_t a = nt >= 3 ? (uint32_t)strtoul(tok[1], 0, 16) : 0, n = nt >= 3 ? (uint32_t)strtoul(tok[2], 0, 0) : 0;
        if (!n || n > (4u << 20) || !mem_ok(a, n)) { sb_f(o, "err unreadable %08x+%u", a, n); return; }
        sb_f(o, "ok ");
        hexs(o, (const char *)(uintptr_t)a, (int)n);
    }
    else if (!strcmp(c, "w")) {
        uint32_t a = nt >= 3 ? (uint32_t)strtoul(tok[1], 0, 16) : 0; size_t hl = nt >= 3 ? strlen(tok[2]) : 0;
        if (!hl || (hl & 1) || !mem_ok(a, (uint32_t)(hl / 2))) { sb_f(o, "err w VA HEX"); return; }
        for (size_t i = 0; i < hl / 2; i++) { unsigned b; sscanf(tok[2] + i * 2, "%2x", &b); *(volatile uint8_t *)(uintptr_t)(a + i) = (uint8_t)b; }
        g_poked = 1;
        sb_f(o, "ok poked=%u", (unsigned)(hl / 2));
    }
    else if (!strcmp(c, "anchor")) { int r = rh_snap_anchor(); if (r) sb_f(o, r == -2 ? "err busy (a retail worker thread is alive)" : "err anchor failed (see rhost.log)"); else { g_epoch++; sb_f(o, "ok epoch=%u", g_epoch); } }
    else if (!strcmp(c, "snap")) {
        if (!rh_snap_anchored()) { int r = rh_snap_anchor(); if (r) { sb_f(o, r == -2 ? "err busy (a retail worker thread is alive)" : "err anchor failed"); return; } g_epoch++; }
        int id = rh_snap_take();
        if (!id) sb_f(o, rh_thread_busy() ? "err busy (a retail worker thread is alive)" : "err savestate pool exhausted");
        else sb_f(o, "ok id=%d frame=%u iter=%u epoch=%u dirty=%u", id, g_frame, g_iter, g_epoch, rh_snap_dirty());
    }
    else if (!strcmp(c, "restore")) {
        int id = nt >= 2 ? atoi(tok[1]) : 0;
        if (rh_snap_restore(id)) sb_f(o, "err no savestate %d (epoch %u)", id, g_epoch); else { sb_f(o, "ok "); status(o); }
    }
    else if (!strcmp(c, "free")) { for (int i = 1; i < nt; i++) rh_snap_free(atoi(tok[i])); sb_f(o, "ok"); }
    else if (!strcmp(c, "diff")) {
        int id = nt >= 2 ? atoi(tok[1]) : 0;
        const char *sm = opt(tok, nt, "max"), *slo = opt(tok, nt, "lo"), *shi = opt(tok, nt, "hi");
        struct dctx { sb_t *o; long left; } dc = { o, sm ? atol(sm) : 400 };
        void cb(uint32_t va, uint32_t was, uint32_t now, void *u) { struct dctx *d = u; if (d->left-- > 0) sb_f(d->o, "%s%x:%x:%x", d->o->p[d->o->n - 1] == '=' ? "" : ",", va, was, now); }
        sb_f(o, "ok d=");
        long n = rh_snap_diff(id, slo ? (uint32_t)strtoul(slo, 0, 16) : 0, shi ? (uint32_t)strtoul(shi, 0, 16) : 0xffffffffu, cb, &dc);
        if (n < 0) { o->n = 0; sb_f(o, "err no savestate %d", id); return; }
        sb_f(o, " n=%ld frame=%u", n, g_frame);
    }
    else if (!strcmp(c, "hash")) {
        rh_hash_t h; rh_state_hash(&h);
        sb_f(o, "ok full=%016llx sem=%016llx bytes=%u ", (unsigned long long)h.full, (unsigned long long)h.semantic, h.bytes); status(o);
    }
    else if (!strcmp(c, "stats")) { char b[320]; rh_snap_stats(b, sizeof b); sb_f(o, "ok %s movie_nodes=%llu badreads=%ld handles=%ld", b, (unsigned long long)g_mnodes, g_bad_reads, rh_handles_live()); }
    else if (!strcmp(c, "movie")) {
        size_t n; mnode_t **v = movie_list(g_mhead, NULL, &n);
        sb_f(o, "ok frame=%u iter=%u n=%u poked=%d ops=", g_frame, g_iter, (unsigned)n, g_poked);
        for (size_t i = 0; i < n; i++) sb_f(o, "%s%u:%x:%x:%x", i ? "," : "", v[i]->frame, v[i]->m, v[i]->w, v[i]->l);
        free(v);
    }
    else if (!strcmp(c, "text")) {
        uint32_t age = nt >= 2 ? (uint32_t)strtoul(tok[1], 0, 10) : 0;   /* text AGE: rows drawn in the last AGE ticks (0 = all) */
        sb_f(o, "ok frame=%u iter=%u n=%d rows=", g_frame, g_iter, g_ntrow);   /* x:y:w:font:mode:iter:hex */
        int first = 1;
        for (int i = 0; i < g_ntrow; i++) {
            const trow_t *t = &g_trow[i];
            if (age && t->iter + age < g_iter) continue;
            sb_f(o, "%s%d:%d:%d:%x:%u:%u:", first ? "" : ";", t->x, t->y, t->w, t->font, t->mode, t->iter); first = 0;
            hexs(o, t->s, t->len);
        }
    }
    else if (!strcmp(c, "shot")) { if (nt < 2) { sb_f(o, "err shot PATH"); return; } rh_shot_to(tok[1]); sb_f(o, "ok frame=%u", g_frame); }
    else if (!strcmp(c, "dump")) { if (nt < 2 || rh_state_dump(tok[1])) sb_f(o, "err dump PATH"); else sb_f(o, "ok"); }
    else if (!strcmp(c, "explore")) {
        const char *sg = opt(tok, nt, "g"), *sc = opt(tok, nt, "c"), *sa = opt(tok, nt, "a"), *sacts = opt(tok, nt, "acts");
        int g = sg ? pid_of(sg) : -1, a = sa ? pid_of(sa) : -1, cp[16], nc = sc ? pid_list(sc, cp, 16) : -1;
        if (g < 0 || nc <= 0 || (sa && a < 0) || !sacts) { sb_f(o, "err explore g=P c=P,.. acts=A|A.. (undefined program?)"); return; }
        op_t *acts[64]; int alen[64], nact = 0; char b[8192]; snprintf(b, sizeof b, "%s", sacts);
        char *save = NULL;
        for (char *t = strtok_r(b, "|", &save); t && nact < 64; t = strtok_r(NULL, "|", &save)) {
            alen[nact] = parse_ops(t, &acts[nact], '+');
            if (alen[nact] <= 0 || !ops_ticks(acts[nact], alen[nact])) { sb_f(o, "err bad action '%s' (ops joined by '+', with at least one w:N)", t); for (int i = 0; i < nact; i++) free(acts[i]); return; }
            nact++;
        }
        if (!nact) { sb_f(o, "err no actions"); return; }
        const char *shn = opt(tok, nt, "hold"), *sha = opt(tok, nt, "hacts"), *shg = opt(tok, nt, "hgoal");
        op_t *hacts[64]; int hlen[64], nh = 0;
        hold_t hold = { shn ? atoi(shn) : 0, g, a, shg ? atoi(shg) != 0 : 1, 0, hacts, hlen };
        if (hold.n > 0) {
            char hb[4096]; snprintf(hb, sizeof hb, "%s", sha ? sha : "w:1");
            char *hs = NULL;
            for (char *t = strtok_r(hb, "|", &hs); t && nh < 64; t = strtok_r(NULL, "|", &hs)) {
                hlen[nh] = parse_ops(t, &hacts[nh], '+');
                if (hlen[nh] <= 0 || !ops_ticks(hacts[nh], hlen[nh])) { sb_f(o, "err bad hold action '%s'", t); for (int i = 0; i < nh; i++) free(hacts[i]); for (int i = 0; i < nact; i++) free(acts[i]); return; }
                nh++;
            }
            hold.nact = nh;
        }
        const char *st = opt(tok, nt, "t"), *sr = opt(tok, nt, "refine"), *ssd = opt(tok, nt, "seed"), *sm = opt(tok, nt, "maxlen"), *sk = opt(tok, nt, "sticky"), *sap = opt(tok, nt, "apply");
        if (ssd) { g_xs = 0x9E3779B97F4A7C15ull ^ ((uint64_t)strtoull(ssd, 0, 10) * 0xD1B54A32D192ED03ull); if (!g_xs) g_xs = 1; }
        int maxlen = sm ? atoi(sm) : 6; if (maxlen < 1) maxlen = 1;
        const char *ssc = opt(tok, nt, "score"), *sgr = opt(tok, nt, "greed");
        int scp = ssc ? pid_of(ssc) : -1;
        if (ssc && scp < 0) { sb_f(o, "err explore score=P (undefined program)"); for (int i = 0; i < nact; i++) free(acts[i]); return; }
        text_clear();
        do_explore(g, a, cp, nc, acts, alen, nact, st ? atof(st) : 60000, sr ? atof(sr) : 8000, maxlen, sk ? atof(sk) / 100.0 : 0.6, sap && atoi(sap),
                   scp, sgr ? atof(sgr) : 3.0, &hold, o);
        for (int i = 0; i < nact; i++) free(acts[i]);
        for (int i = 0; i < nh; i++) free(hacts[i]);
    }
    else if (!strcmp(c, "quit")) { sb_f(o, "ok bye"); send_all(o->p, o->n); send_all("\n", 1); rh_finish("live-quit"); }
    else sb_f(o, "err unknown command '%s'", c);
}

void rh_live_main(void)
{
    /* with --trace: replay it first (its messages go into the movie), to its end or --live-until */
    if (O.trace) {
        uint32_t until = O.has_live_until ? O.live_until : rh_input_last_frame();
        while (g_frame < until) rh_step();
        if (!O.live_keep_trace) rh_input_trace_stop();   /* rd check / scan keep it: the movie replays while they step */
        rh_log("live: replayed to frame %u (iter %u, %s)\n", g_frame, g_iter, rh_input_status());
    }
    fflush(g_log);
    static char line[1 << 16];
    for (;;) {
        if (g_cs == INVALID_SOCKET) {
            if (!wait_readable(g_ls)) rh_finish("live-idle");
            g_cs = accept(g_ls, NULL, NULL);
            if (g_cs == INVALID_SOCKET) rh_fatal("live: accept failed (err %d)", WSAGetLastError());
            int one = 1; setsockopt(g_cs, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
            g_in_n = 0;
        }
        if (read_line(line, sizeof line) < 0) { closesocket(g_cs); g_cs = INVALID_SOCKET; continue; }
        sb_t o = { 0 };
        command(line, &o);
        sb_put(&o, "\n", 1);
        send_all(o.p, o.n);
        free(o.p);
    }
}

/* ---------------- --snap-test A:B[:K] (plain replay, --headless) ----------------
 * At boundary A: anchor + savestate. At boundary B: hash; restore the savestate; the replay
 * runs A..B again (the trace cursor is part of the state); hash again — K times. Every pass
 * must give the first pass's hashes, and the run's end state the plain replay's
 * (`rhost.py snap-check`).
 * RESIDUE = the restored passes agree with each other (and in device memory + RNG with the
 * first) but not with the first pass's game-state hash: the first pass ran under write
 * tracking — a first write to a page faults, the exception frame lands on the game stack
 * below ESP, and retail code that reads an uninitialised stack slot there sees it
 * (docs/findings/headless-savestates.md §3). snap-check then compares the restored passes
 * with an untracked replay. */
static uint32_t g_st_a, g_st_b; static int g_st_k = 2, g_st_pass, g_st_id, g_st_fail, g_st_on, g_st_res;
static uint64_t g_st_sem, g_st_dev, g_st_rsem; static uint32_t g_st_rng;
static char g_st_status[160];
void rh_snap_selftest(void)
{
    if (!O.snap_test) return;
    if (!g_st_on) {
        unsigned a = 0, b = 0; int k = 2;
        if (sscanf(O.snap_test, "%u:%u:%d", &a, &b, &k) < 2 || b <= a) rh_fatal("--snap-test A:B[:K]");
        g_st_a = a; g_st_b = b; g_st_k = k; g_st_on = 1;
    }
    if (g_frame == g_st_a && !g_st_id) {
        if (rh_snap_anchor() || !(g_st_id = rh_snap_take())) rh_fatal("snap-test: no savestate at f%u", g_frame);
        rh_log("snap-test: savestate %d at f%u\n", g_st_id, g_frame);
    } else if (g_frame == g_st_b && g_st_id && g_st_pass <= g_st_k) {
        rh_hash_t h; rh_state_hash(&h);
        uint64_t dev = 0;
        if (!g_st_pass) { g_st_sem = h.semantic; g_st_dev = dev; g_st_rng = rh_retail_rng(); }
        else if (h.semantic != g_st_sem || dev != g_st_dev || rh_retail_rng() != g_st_rng) {
            int residue = dev == g_st_dev && rh_retail_rng() == g_st_rng && (!g_st_res || h.semantic == g_st_rsem);
            if (residue) { g_st_res++; g_st_rsem = h.semantic; } else g_st_fail++;
            rh_log("snap-test: pass %d DIFFERS at f%u: sem %016llx/%016llx dev %016llx/%016llx rng %08x/%08x%s\n", g_st_pass, g_frame,
                   (unsigned long long)h.semantic, (unsigned long long)g_st_sem, (unsigned long long)dev, (unsigned long long)g_st_dev, rh_retail_rng(), g_st_rng,
                   residue ? " (game state only: tracking residue in the first pass?)" : "");
        } else if (g_st_res) g_st_fail++;                    /* one restored pass like the first, another not */
        if (g_st_pass < g_st_k) {
            g_st_pass++;
            rh_snap_take();                                  /* a second savestate in between: exercises parent sharing */
            if (rh_snap_restore(g_st_id)) rh_fatal("snap-test: restore failed");
        } else g_st_pass++;
    }
}
const char *rh_snap_test_status(void)
{
    if (!O.snap_test) return "";
    int n = snprintf(g_st_status, sizeof g_st_status, " snap_test=%s passes=%d", g_st_fail ? "FAIL" : g_st_pass <= g_st_k ? "INCOMPLETE" : g_st_res ? "RESIDUE" : "PASS",
                     g_st_pass > g_st_k ? g_st_k : g_st_pass);
    if (g_st_res && !g_st_fail) snprintf(g_st_status + n, sizeof g_st_status - (size_t)n, " snap_at=%u snap_sem=%016llx", g_st_b, (unsigned long long)g_st_rsem);
    return g_st_status;
}
