/* engine.c — the emulator side of tools/port/lockstep.py (which builds it, feeds it and reads its answers; see its docstring).
 *
 * One 4 GB host mapping is the whole address space of one Unicorn x86-32 machine.  A 64-byte line gets its contents on first touch as a
 * function of (seed, address), so memory is total and a new run costs one counter increment.  A function is run twice from the same
 * state: retail's code (records an event list: calls with their arguments, the memory written since the last call, the return), then
 * the port's (compared event by event while it runs).  A second machine on the same memory has a hook on every instruction: it traces
 * where the operands of a compare came from, to solve branches the random states do not take.
 *
 * stdin: one function address per line (hex), stdout: one JSON object per line. */
#include <unicorn/unicorn.h>
#include <capstone/capstone.h>
#include <sys/mman.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t i32;
#define DIE(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); exit(2); } while (0)
#define CK(x) do { uc_err e_ = (x); if (e_) DIE("%s: %s", #x, uc_strerror(e_)); } while (0)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* ---------------------------------------------------------------- address space */
static u32 IMG_LO = 0x400000;
static u32 TEXT_LO, TEXT_HI, DATA_LO, DATA_HI, IMG_HI;
#define STUB    0x6f7b1000u          /* exec: `fld tbyte [STUB+0x40]`; RET is where the function under test returns to */
#define RET     (STUB + 0x100)
#define IMPBASE 0x73c50000u          /* fake addresses of the imports */
#define STK_LO  0x7a000000u
#define STK_SZ  0x00100000u
#define ESP0    0x7a0f0000u
#define TEB     0x7ffd0000u
#define GDT     (TEB + 0x800)
#define ARENA   0x10000000u          /* objects: 4096 pages; an object starts at a page */
#define APAGES  4096u
#define PARENA  0x18000000u          /* arrays of pointers to objects: 256 of 64 K entries */
#define PSIZE   (256u << 18)
static u32 PORT_LO = 0x6b3d0000u, PORT_HI;

static u8 *M;                        /* the 4 GB */
static u32 *ltag;                    /* per 64-byte line: the epoch it was filled in */
static u8 *pristine;                 /* .data as the exe has it */
static u32 epoch = 1, newlines_;
static u32 *sinit;                   /* per stack byte: the epoch it was last written in */
static u8 *text_;                    /* per .data dword: a literal text, never invented */
static u8 *tclass;                   /* per .text byte: 1 = runs for real, on both sides: compiler helpers, the CRT's string and block functions */
static uc_engine *UF, *UT;           /* fast, tracing */
static uc_context *CF, *CT;
static csh CS;

static inline u32 rd32(u32 a) { u32 v; memcpy(&v, M + a, 4); return v; }
static inline void wr32(u32 a, u32 v) { memcpy(M + a, &v, 4); }
static inline int isframe(u32 v) { return v - STK_LO < STK_SZ; }

/* ---------------------------------------------------------------- the database (from lockstep.py) */
typedef struct { char k, pk, b; u16 sz; u32 psz, obj; } Par;       /* k: i f p s; pk: what a pointer points at (c i f p s v) */
typedef struct { u8 cc, np, special; int pop; Par ret; Par *p; } Proto;
typedef struct { u32 va, port, psize; int nch; u32 ch[24]; Proto pr; char name[64]; } Func;
typedef struct { u32 ea; Proto pr; } Site;
typedef struct { u32 va; int n; short o[64], z[64]; } Var;   /* the frame of a function as the decompiler sees it: offsets from the return address */
static Var *V; static int nV;
static Func *F; static int nF; static Site *S; static int nS;
typedef struct { u32 slot; Proto pr; char name[64]; } Imp;
static Imp *I; static int nI;
typedef struct { u32 k; u32 v; } KV;
static KV *thunk; static int nT; static KV *gk; static int nG;
static KV *garr; static int nA;        /* arrays among the globals: address, size */
static KV *keepr; static int nK;       /* call sites whose callee leaves ecx (1), edx (2) alone */
static u32 pecx[4000], hopa[4000]; static int npe, nho;
static u32 *p2va; static u32 p2n;    /* port entry offset -> va */

static int cmpF(const void *a, const void *b) { u32 x = *(u32 *)a, y = *(u32 *)b; return x < y ? -1 : x > y; }
static void *bfind(void *a, int n, size_t sz, u32 k)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; u32 v = *(u32 *)((u8 *)a + m * sz); if (v == k) return (u8 *)a + m * sz; if (v < k) lo = m + 1; else hi = m - 1; }
    return NULL;
}
static u32 randva;                   /* the CRT's rand: 0 .. 7FFFh */
static Func *func(u32 va) { return bfind(F, nF, sizeof *F, va); }

static Par parpar(char *t)           /* i4  f8  s12  p4:s120  …@objsize */
{
    Par p = {0};
    char *at = strchr(t, '@'), *co = strchr(t, ':');
    if (at) { p.obj = strtoul(at + 1, 0, 10); *at = 0; }
    p.k = t[0]; p.sz = atoi(t + 1); if (p.k == 'b') p.k = 'i', p.b = 1;       /* 0 or 1 */
    if (p.k == 'p') { p.sz = 4; p.pk = co ? co[1] : 'v'; p.psz = co ? atoi(co + 2) : 0; }
    return p;
}
static Proto parproto(char **s)      /* cc pop ret n params */
{
    Proto r = {0};
    r.cc = strtoul(strsep(s, " "), 0, 16); r.pop = atoi(strsep(s, " ")); r.ret = parpar(strsep(s, " ")); r.np = atoi(strsep(s, " "));
    r.special = r.cc == 0xd0 || r.cc == 0xe0 || r.cc == 0xf0 || r.cc == 0x20;
    r.p = calloc(r.np + 1, sizeof(Par));
    for (int i = 0; i < r.np; i++) r.p[i] = parpar(strsep(s, " "));
    return r;
}
static void load(const char *dir)
{
    char pn[512]; snprintf(pn, sizeof pn, "%s/meta.txt", dir);
    FILE *f = fopen(pn, "r"); if (!f) DIE("no %s", pn);
    char *l = NULL; size_t cap = 0;
    F = calloc(20000, sizeof *F); S = calloc(120000, sizeof *S); I = calloc(2000, sizeof *I); thunk = calloc(4000, sizeof(KV)); keepr = calloc(4000, sizeof(KV)); garr = calloc(20000, sizeof(KV));
    V = calloc(12000, sizeof *V); gk = calloc(40000, sizeof(KV));
    while (getline(&l, &cap, f) > 0) {
        l[strcspn(l, "\n")] = 0;
        char *s = l, *t = strsep(&s, " ");
        if (*t == 'X') { TEXT_LO = strtoul(strsep(&s, " "), 0, 16); TEXT_HI = strtoul(strsep(&s, " "), 0, 16); DATA_LO = strtoul(strsep(&s, " "), 0, 16);
            DATA_HI = strtoul(strsep(&s, " "), 0, 16); IMG_HI = strtoul(strsep(&s, " "), 0, 16); if (s) IMG_LO = strtoul(s, 0, 16); tclass = calloc(1, IMG_HI - IMG_LO); }
        else if (*t == 'F') { Func *q = &F[nF++]; q->va = strtoul(strsep(&s, " "), 0, 16); q->nch = atoi(strsep(&s, " "));
            for (int i = 0; i < q->nch; i++) { u32 a = strtoul(strsep(&s, " "), 0, 16), b = strtoul(strsep(&s, " "), 0, 16); if (i < 12) q->ch[2 * i] = a, q->ch[2 * i + 1] = b; }
            if (q->nch > 12) q->nch = 12;
            q->pr = parproto(&s); snprintf(q->name, sizeof q->name, "%s", s); if (!strcmp(q->name, "_rand")) randva = q->va; }
        else if (*t == 'S') { Site *q = &S[nS++]; q->ea = strtoul(strsep(&s, " "), 0, 16); q->pr = parproto(&s); }
        else if (*t == 'I') { Imp *q = &I[nI++]; q->slot = strtoul(strsep(&s, " "), 0, 16); q->pr = parproto(&s); snprintf(q->name, sizeof q->name, "%s", s); }
        else if (*t == 'T') { thunk[nT].k = strtoul(strsep(&s, " "), 0, 16); thunk[nT++].v = strtoul(s, 0, 16); }
        else if (*t == 'A') { if (nA < 20000) { garr[nA].k = strtoul(strsep(&s, " "), 0, 16); garr[nA++].v = strtoul(s, 0, 16); } }
        else if (*t == 'Z') { u32 a = strtoul(strsep(&s, " "), 0, 16), n = strtoul(s, 0, 16); if (!text_) text_ = calloc(1, (DATA_HI - DATA_LO) / 4 + 2); if (a - DATA_LO < DATA_HI - DATA_LO && n < DATA_HI - a) for (u32 q = a & ~3u; q < a + n; q += 4) text_[(q - DATA_LO) / 4] = 1; }
        else if (*t == 'K') { if (nK < 4000) { keepr[nK].k = strtoul(strsep(&s, " "), 0, 16); keepr[nK++].v = atoi(s); } }
        else if (*t == 'N') { u32 a = strtoul(strsep(&s, " "), 0, 16), b = strtoul(s, 0, 16); memset(tclass + a - IMG_LO, 1, b - a); }
        else if (*t == 'V') { Var *q = &V[nV++]; q->va = strtoul(strsep(&s, " "), 0, 16); while (s && *s && q->n < 64) { q->o[q->n] = atoi(strsep(&s, " ")); q->z[q->n++] = atoi(strsep(&s, " ")); } }
        else if (*t == 'H') { if (nho < 4000) hopa[nho++] = strtoul(s, 0, 16); }
        else if (*t == 'P') { if (npe < 4000) pecx[npe++] = strtoul(s, 0, 16); }
        else if (*t == 'G') { gk[nG].k = strtoul(strsep(&s, " "), 0, 16); gk[nG++].v = s[0] == 'p' ? 1 : s[0] == 'f' ? (s[1] == '4' ? 2 : 3) : 0; }
    }
    fclose(f);
    qsort(F, nF, sizeof *F, cmpF); qsort(S, nS, sizeof *S, cmpF); qsort(V, nV, sizeof *V, cmpF); qsort(thunk, nT, sizeof *thunk, cmpF); qsort(gk, nG, sizeof *gk, cmpF); qsort(keepr, nK, sizeof *keepr, cmpF); qsort(garr, nA, sizeof *garr, cmpF);
}
static size_t slurp(const char *p, void *d, size_t cap)
{
    FILE *f = fopen(p, "rb"); if (!f) DIE("no %s", p);
    size_t n = fread(d, 1, cap, f); fclose(f); return n;
}
static struct { u32 a, n; u8 *b; } priv[64]; static int npriv;      /* the port's own variables and what they start with */
static void load_port(const char *img)
{
    char p[600];
    size_t n = slurp(img, M + PORT_LO, 0x4000000);
    PORT_HI = PORT_LO + ((n + 0xfff) & ~0xfffu);
    p2n = PORT_HI - PORT_LO; p2va = calloc(p2n, 4);
    snprintf(p, sizeof p, "%s.map", img);
    FILE *f = fopen(p, "r"); if (!f) DIE("no %s", p);
    u32 va, a, sz;
    while (fscanf(f, "%x %x %u", &va, &a, &sz) == 3) {
        if (!va) { if (npriv < 64) { priv[npriv].a = a; priv[npriv].n = sz; memcpy(priv[npriv++].b = malloc(sz), M + a, sz); } continue; }
        p2va[a - PORT_LO] = va; Func *q = func(va); if (q) q->port = a, q->psize = sz; }
    fclose(f);
}
static u32 canon(u32 a)              /* the retail address behind a code address of either side */
{
    if (a - PORT_LO < p2n && p2va[a - PORT_LO]) a = p2va[a - PORT_LO];
    for (int i = 0; i < 4; i++) { KV *t = bfind(thunk, nT, sizeof *thunk, a); if (!t) break; a = t->v; }
    return a;
}

/* ---------------------------------------------------------------- values */
static inline u32 mix(u32 a, u32 b)
{
    u64 x = ((u64)a << 32 | b) * 0x9e3779b97f4a7c15ull; x ^= x >> 29; x *= 0xbf58476d1ce4e5b9ull; x ^= x >> 32; x *= 0x94d049bb133111ebull; return (u32)(x >> 32);
}
/* a key names one generated dword: memory cell, call result, callee effect, entry register */
#define K_RET 0x100000000ull
#define K_EFF 0x200000000ull
#define K_REG 0x300000000ull
#define K_FLD 0x800000000ull
#define K_POKE 0x400000000ull       /* a cell the function wrote itself: every call from then on puts this value there (another thread, a callback) */
enum { GEN, PTR, F4, F8L, F8H, IDX, B1, PARR };
typedef struct { u64 key; u32 val, mask; } Ov;
#define NOV 60
typedef struct { u32 seed; u8 n, lng; u32 prio, noise; Ov ov[NOV]; } Input;
typedef struct { u64 key; u8 kind, nk, obj; u32 k[6]; } Learn;       /* obj: used as a pointer to a record */
#define LN 4096
static Learn learn[2][LN];           /* [0] frozen, used by gen(); [1] growing */
/* noise: a state again with other contents in every byte that steered no branch and no address in the traced run.  What did is pinned */
#define PINS 2048
typedef struct { u64 key; u32 mask; } Pin;
static Pin pins[PINS], fpins[PINS];
static Pin *held;                    /* a state with noise: its pins stay as they were */
static void pin(u64 key, u32 mask)
{
    if (held) return;
    u32 h = (u32)(key * 0x9e3779b97f4a7c15ull >> 40) & (PINS - 1);
    for (int i = 0; i < 64; i++, h = (h + 1) & (PINS - 1)) { if (!pins[h].key) pins[h].key = key + 1; if (pins[h].key == key + 1) { pins[h].mask |= mask; return; } }
}
static u32 pinned(u64 key)
{
    u32 h = (u32)(key * 0x9e3779b97f4a7c15ull >> 40) & (PINS - 1);
    for (int i = 0; i < 64 && pins[h].key; i++, h = (h + 1) & (PINS - 1)) if (pins[h].key == key + 1) return pins[h].mask;
    return 0;
}
typedef struct { u64 key; u32 sz; } OutSz;
static OutSz osz[2][256]; static int nosz[2];
static u32 fk[256]; static int nfk;  /* constants the function compares with */
static u32 fg[256]; static int nfg;  /* globals it reads */
#define BUD(i) ((i)->lng || (i)->seed % 8 == 5 ? 30000 : 4000)        /* blocks */
static const Input *cur;
static Ov ovh[256]; static u32 seed; static int nov;

static Learn *lfind(int g, u64 key, int add)
{
    u32 h = mix(key >> 32, (u32)key) & (LN - 1);
    for (int i = 0; i < 64; i++, h = (h + 1) & (LN - 1)) {
        if (learn[g][h].key == key + 1) return &learn[g][h];
        if (!learn[g][h].key) { if (!add) return NULL; learn[g][h].key = key + 1; return &learn[g][h]; }
    }
    return NULL;
}
static u64 lkey(u64 k)               /* what is learnt about a cell holds for that field of every object */
{
    if (k < 0x100000000ull && (u32)k - PARENA < PSIZE) return K_FLD | 0x2000;
    if (k < 0x100000000ull) return (u32)k - ARENA < APAGES * 4096 ? K_FLD | (k & 0xffc) : k;
    if ((k & 0xf00000000ull) == K_RET || (k & 0xf00000000ull) == K_EFF) return k & ~0xf0ull;      /* any occurrence */
    return k;
}
static float pickf(u32 h, u32 h2)
{
    switch (h % 16) {
    case 0: return 0; case 1: return 1; case 2: return -1; case 3: return 0.5f; case 4: case 5: return h2 % 100; case 6: case 7: case 8: case 9: return (i32)(h2 % 2000000) / 1000.0f - 1000;
    case 10: return (h2 & 0xffffff) / 16777216.0f; case 11: return h2 % 100000; case 12: return h2 % 256; case 13: return (h2 & 0xffff) * 1e-7f; case 14: return -(float)(h2 % 50); default: return h2;
    }
}
static u32 f2b(float f) { u32 v; memcpy(&v, &f, 4); return v; }
static u64 d2b(double f) { u64 v; memcpy(&v, &f, 8); return v; }
static u32 aptr(u32 h) { return ARENA + (h % APAGES) * 4096 + ((h >> 24) < 24 ? ((h >> 16) & 15) * 4 : 0); }
static u32 generic(u32 h, u32 h2)
{
    u32 x = h % 100, prof = mix(seed, 0x55) % 8;
    if (prof == 0 && (h >> 8) % 100 < 75) return 0;
    if (prof == 1 && (h >> 8) % 100 < 70) return h2 & 3;
    if (x < 18) return 0;
    if (x < 30) return 1 + h2 % 4;
    if (x < 38) return h2 % 32;
    if (x < 44) return h2 % 256;
    if (x < 48) return ~0u;
    if (x < 62) return nfk ? fk[h2 % nfk] + ((h2 >> 16) % 4 == 0) - ((h2 >> 18) % 4 == 0) : h2 % 8;
    if (x < 78) return aptr(h2);
    if (x < 85) return (h2 & 0x03030303) ^ ((h2 >> 28) == 3 ? 0x80 : 0);
    if (x < 89) return f2b(pickf(h >> 8, h2));
    if (x < 94) return h2 & 0x001f003f;
    if (x < 97) return h2;
    return (u32[]){0x80000000, 0x7fffffff, 0x8000, 0x80, 0xffff, 0xff, 0x7fff, 0x10000}[h2 & 7];
}
static int infn(u32 a);
static u32 gen(u64 key, u64 lk, int hint)
{
    u32 h = mix(seed ^ (u32)(key >> 32) * 0x1234567u, (u32)key), h2 = mix(h, 0x7777), v;
    const Learn *L = key < 0x100000000ull && (u32)key - PARENA < PSIZE ? NULL : lfind(0, lk, 0);
    int kind = L && L->kind ? L->kind : hint;
    if (key < 0x100000000ull && (u32)key - ARENA < APAGES * 4096 && (key & 0xfff) == 0xff8 && (h % 100 < 85 || seed % 4 != 3)) v = h2 % 12;       /* in front of an object: the length of a CString */
    else if (L && L->nk && h % 100 < (kind == PTR ? 6 : 45)) { v = L->k[h2 % L->nk]; if (kind != F4 && kind != F8H) v += ((h2 >> 8) % 4 == 0) - ((h2 >> 10) % 4 == 0); }
    else switch (kind) {
    case PARR: v = PARENA + ((h2 % 256) << 18); break;
    case PTR: if ((u32)key - PARENA < PSIZE && key < 0x100000000ull) { v = mix(seed ^ 0x70, (u32)key >> 18) & 3 || h % 8 ? aptr(h2) : 0; break; }
              v = h % 100 < 93 || seed % 4 == 3 ? aptr(h2) : 0; break;
    case F4: v = f2b(pickf(h, h2)); break;
    case F8L: v = (u32)d2b(pickf(h, h2) * ((h >> 8) & 1 ? 1.0 : 1.1)); break;
    case F8H: { u32 g = mix(seed ^ (u32)((key - 4) >> 32) * 0x1234567u, (u32)(key - 4)); v = d2b(pickf(g, mix(g, 0x7777)) * ((g >> 8) & 1 ? 1.0 : 1.1)) >> 32; break; }
    case IDX: v = h % 100 < 90 ? h2 % 6 : generic(h2, h); break;
    default: v = generic(h, h2);
    }
    if (cur && cur->noise && !(L && (L->kind == PTR || L->kind == IDX || L->kind == PARR)) && hint != PTR) {
        u32 pm = pinned(key), n = mix(h2 ^ cur->noise * 0x3779, (u32)key), w = kind == F4 ? f2b(pickf(n, mix(n, 1))) : kind == F8L || kind == F8H ? v : n & 1 ? n >> 3 : generic(n, mix(n, 2));
        v = (v & pm) | (w & ~pm);
    }
    if (nov) for (u32 q = mix((u32)key, key >> 32) & 255; ovh[q].key; q = (q + 1) & 255) if (ovh[q].key == key + 1) { v = (v & ~ovh[q].mask) | (ovh[q].val & ovh[q].mask); break; }
    if (v - PORT_LO < 0x20000000u && kind != F4 && kind != F8L && kind != F8H) v ^= 0x40000000;       /* never the harness's own addresses: port code, stack, imports */
    if (v - TEXT_LO < TEXT_HI - TEXT_LO && infn(v)) v ^= 0x40000000;          /* no pointer into the middle of the function under test */
    return v;
}
static int ghint(u32 a) { KV *g = bfind(gk, nG, sizeof *gk, a); return !g ? GEN : (int[]){GEN, PTR, F4, F8L}[g->v]; }
static u32 salt;
static u32 garb(u32 x) { return salt == 0x51a7 ? ~mix(0x6a5b, x) : mix(0x6a5b ^ salt, x); }
static u64 work_;
static u32 init_dword(u32 a)         /* the initial contents of an aligned dword outside the constant regions */
{
    if (isframe(a)) return garb(a);
    if (a - DATA_LO < DATA_HI - DATA_LO) {
        u32 r; memcpy(&r, pristine + a - DATA_LO, 4); if (text_ && text_[(a - DATA_LO) / 4]) return r;
        u32 h = mix(seed ^ 0x99, a) % 100;
        int real = mix(seed, 0x33) % 5 == 0 || h < (r ? 60u : 15u); const Learn *L = lfind(0, a, 0);
        if (!r && L && L->kind == PTR) real = 0;
        if (text_ && r - DATA_LO < DATA_HI - DATA_LO && text_[(r - DATA_LO) / 4] && seed % 16 != 7) real = 1;        /* a table of texts stays one */
        if (real) { u32 v = r; if (nov) { u32 g = gen(a, a, GEN); for (int i = 0; i < cur->n; i++) if (cur->ov[i].key == a) v = (v & ~cur->ov[i].mask) | (g & cur->ov[i].mask); } return v; }
        return gen(a, a, ghint(a));
    }
    return gen(a, lkey(a), a - PARENA < PSIZE ? PTR : GEN);
}
static inline int isconst(u32 a) { return a - IMG_LO < IMG_HI - IMG_LO && a - DATA_LO >= DATA_HI - DATA_LO || a - PORT_LO < p2n || a - STUB < 0x1000 || a - TEB < 0x1000; }
static void fill(u32 a)
{
    u32 l = a >> 6;
    if (!ltag[l]) newlines_++;
    ltag[l] = epoch;
    a &= ~63u;
    for (int i = 0; i < 16; i++) wr32(a + 4 * i, init_dword(a + 4 * i));
}
static inline void touch(u32 a) { if (ltag[a >> 6] != epoch && !isconst(a)) fill(a); }
static inline void touchn(u32 a, int n) { touch(a); if (((a + n - 1) ^ a) >> 6) touch(a + n - 1); }

/* ---------------------------------------------------------------- the event log of the reference run */
typedef struct { u32 addr, val, pc; u8 undef; } D;
typedef struct { u8 frame, arg, sz, soft, had; u32 off, val; u32 key; } Fx;       /* a callee's write: through argument `arg`, or at `off` */
typedef struct {
    u32 target, site, sp; const Proto *pr; u8 nd, isret, fret;
    u32 d[40]; u32 m[40]; Par *t[40];  /* argument dwords, defined bits, type */
    int s0;                             /* snapshots of frame objects behind pointer arguments */
    u32 eax, edx, ecx, siteidx; double st0;
    int d0, d1, f0, f1;
} Ev;
#define NEV 3000
static Ev ev[NEV]; static int nev;
#define ND 200000
static D dl[ND]; static int nd_;
#define NFX 40000
static Fx fx[NFX]; static int nfx_;
#define NSN 400000
static u8 snb[NSN], sni[NSN]; static int nsn;
typedef struct { int ev, arg, at, n, room; } Snap;
static Snap snap[8000]; static int nsnap;

typedef struct { int kind; int ev; u32 addr, r, p, rpc, ppc; char txt[200]; } MM;
enum { MM_NONE, MM_TARGET, MM_ARG, MM_MEM, MM_EXTRA, MM_MISSING, MM_RET, MM_ESP, MM_SAVED, MM_X87, MM_FAULT, MM_HANG, MM_POINTEE, MM_UNINIT, MM_RETMEM, MM_PROTO };
static const char *MMN[] = {"none", "call-target", "call-arg", "memory", "extra-call", "missing-call", "return-value", "stack-pop", "saved-register", "x87-state", "fault", "hang", "frame-object",
                            "frame-uninit", "memory-at-return", "prototype"};
static MM mm;

/* ---------------------------------------------------------------- run state */
enum { ST_NONE, ST_CALL, ST_BUDGET, ST_WILD, ST_LOG, ST_SMASH, ST_MM, ST_FAULT, ST_UNSUP, ST_OK, ST_PROTO };
static Func *fn; static u32 entry;
static int marked;                   /* values retail itself does not define */
static int side, cmpmode /* 1 compare; 2 retail again with other garbage: mark what changes as undefined */, stopr, tracing, verbose; static u32 stoppc; static u64 nblk, budget; static u32 nmem; static u32 curpc, lastown;
static u32 wl[ND], wlpc[ND]; static int nwl;           /* dword addresses written since the last event */
static char unsup[200]; static int chkoob, plain;
static u32 argtop, protoat;
typedef struct { u32 k, gen, v, pc; u8 undef; } Sh;
#define SHN (1 << 18)
static Sh *sh; static u32 shgen;     /* the reference's memory, on top of the initial contents */
typedef struct { u32 k, gen; } Hs;
static Hs *hs; static u32 hsgen;
static u32 occ[4096];

/* static view of the retail function */
typedef struct { u32 a; u8 len; u16 id; u8 nop, leader, isjcc, isjmp, iscall, seen, bt, bw, fpop; u32 tgt; cs_x86_op op[3]; char *txt; } In;
static In in[40000]; static int nin; static int *inidx;        /* per .text byte: instruction + 1 */
static u32 blk[20000]; static int nblkS; static u8 *cov, *covrun;            /* per .text byte: block leader reached (campaign, this run) */
static int ncov;
static u8 *covx;                     /* 1 explored in this round, 2 ever */
static u32 jt[256], jtn[256]; static int njt;

static Sh *shget(u32 a, int add)
{
    for (u32 h = mix(1, a) & (SHN - 1);; h = (h + 1) & (SHN - 1)) {
        if (sh[h].gen != shgen) { if (!add) return NULL; sh[h].gen = shgen; sh[h].k = a; return &sh[h]; }
        if (sh[h].k == a) return &sh[h];
    }
}
static int hsadd(u32 a)
{
    for (u32 h = mix(2, a) & (SHN - 1);; h = (h + 1) & (SHN - 1)) { if (hs[h].gen != hsgen) { hs[h].gen = hsgen; hs[h].k = a; return 1; } if (hs[h].k == a) return 0; }
}
static int infn(u32 a) { for (int i = 0; i < fn->nch; i++) if (a - fn->ch[2 * i] < fn->ch[2 * i + 1] - fn->ch[2 * i]) return 1; return 0; }

static u32 bytesame(u32 a, u32 b) { u32 x = a ^ b, m = 0; for (int i = 0; i < 32; i += 8) if (!(x >> i & 0xff)) m |= 0xffu << i; return m; }
static int eqv(u32 r, u32 p)         /* the same value as far as the program can tell */
{
    if (r == p) return 1;
    if (isframe(r) && isframe(p)) return 1;
    if (p - PORT_LO < p2n && p2va[p - PORT_LO] == r) return 1;
    if ((r ^ p) == 0x00400000 && (r & 0x7f800000) == 0x7f800000) return 1;       /* a signalling NaN made quiet by a load */
    if ((r ^ p) == 0x00080000 && (r & 0x7ff00000) == 0x7ff00000) return 1;
    return 0;
}
static void vsay(const char *f, ...) { if (!verbose) return; va_list a; va_start(a, f); printf(side == 0 ? "R " : "P "); vprintf(f, a); va_end(a); putchar('\n'); }
static const char *vname(u32 va) { Func *q = func(va); if (q) return q->name; if (va - IMPBASE < 0x10000) { int i = (va - IMPBASE) / 16; if (i < nI) return I[i].name; } return "?"; }
static void setmm(int kind, int e, u32 addr, u32 r, u32 p, const char *f, ...)
{
    if (mm.kind) return;
    mm.kind = kind; mm.ev = e; mm.addr = addr; mm.r = r; mm.p = p;
    va_list a; va_start(a, f); vsnprintf(mm.txt, sizeof mm.txt, f, a); va_end(a);
}

/* ---------------------------------------------------------------- hooks */
static struct { u32 eax, edx, esp, ebx, ebp, esi, edi; u8 st0[10]; u16 sw, cw, tag; u32 fk; } out;
/* the store that is refused still happens (the emulator stops behind it): taken back, or it would stay in the port's code and in the constants for every function to come */
static struct { u32 a, n; u8 b[16]; } undo[4096]; static int nundo;
static void takeback(void) { while (nundo) { nundo--; memcpy(M + undo[nundo].a, undo[nundo].b, undo[nundo].n); } }
static void h_mem(uc_engine *u, uc_mem_type t, u64 a64, int n, int64_t val, void *d)
{
    u32 a = (u32)a64;
    if (!tracing && (a < 0x10000 || a >= 0x80000000u)) { stopr = ST_FAULT; stoppc = a; out.fk = 1001; uc_emu_stop(u); return; }
    touchn(a, n);
    if (++nmem > 150000) { stopr = ST_BUDGET; uc_emu_stop(u); return; }        /* rep movs / scas over half the address space */
    if (t == UC_MEM_WRITE) {
        if (isframe(a)) {
            if (verbose > 1) vsay("%08x    local%d [%+d] = %llx", curpc, n * 8, (int)(a - ESP0), (unsigned long long)(n < 8 ? val & ((1ull << (8 * n)) - 1) : (u64)val));
            for (int i = 0; i < n; i++) sinit[a - STK_LO + i] = epoch;
            if (side == 0 && a >= argtop && a < ESP0 + 128 && nblk) { protoat = a - ESP0; stopr = ST_PROTO; uc_emu_stop(u); return; }
            if (a + n > ESP0 && nblk) { if (a < ESP0 + 4 || a + n > argtop) { stopr = ST_SMASH; uc_emu_stop(u); } }
            return;
        }
        if (a - TEB < 0x1000) return;
        if (side && a - PORT_LO < p2n) for (int i = 0; i < npriv; i++) if (a - priv[i].a < priv[i].n) return;
        if (isconst(a)) { stopr = ST_WILD; stoppc = a; if (nundo < 4096) { undo[nundo].a = a; undo[nundo].n = MIN(n, 16); memcpy(undo[nundo++].b, M + a, MIN(n, 16)); } uc_emu_stop(u); return; }
        if (nwl > ND - 4) { stopr = ST_LOG; uc_emu_stop(u); return; }
        u32 w = a & ~3u, e = (a + n - 1) & ~3u;
        for (;; w += 4) { if (!nwl || wl[nwl - 1] != w) { wlpc[nwl] = curpc; wl[nwl++] = w; } else wlpc[nwl - 1] = curpc; if (w == e) break; }
        if (verbose) vsay("%08x  write%d [%08x] = %llx", curpc, n * 8, a, (unsigned long long)(n < 8 ? val & ((1ull << (8 * n)) - 1) : (u64)val));
    } else if (side == 0 && a >= argtop && a < ESP0 + 128) { if (!tracing && !chkoob) { protoat = a - ESP0; stopr = ST_PROTO; uc_emu_stop(u); }
    } else if (side == 0 && isframe(a) && a < ESP0) {
        int un = 0;
        for (int i = 0; i < n; i++) un |= sinit[a - STK_LO + i] != epoch;
        if (un) {                    /* what a callee was expected to fill: remember how much for the next states */
            u32 best = 0, bk = 0; int ba = 0;
            for (int i = nev - 1; i >= 0 && i > nev - 400; i--) for (int k = 0; k < ev[i].nd; k++) {
                u32 q = ev[i].d[k];
                if (isframe(q) && q <= a && a - q < 1024 && q > best) best = q, bk = ev[i].siteidx, ba = k;
            }
            if (best) {
                u64 key = (u64)bk << 8 | ba; int i;
                for (i = 0; i < nosz[1]; i++) if (osz[1][i].key == key) break;
                if (i < 256) { if (i == nosz[1]) nosz[1]++, osz[1][i].key = key, osz[1][i].sz = 0; osz[1][i].sz = MAX(osz[1][i].sz, a + n - best); }
            }
        }
    }
}
static void h_block(uc_engine *u, u64 a64, u32 size, void *d)
{
    u32 a = (u32)a64;
    if (++nblk > budget) { stopr = ST_BUDGET; uc_emu_stop(u); return; }
    if (a - STUB < 0x1000) return;
    if (!side && a - PORT_LO < p2n) { stopr = ST_FAULT; stoppc = a; out.fk = 1002; uc_emu_stop(u); return; }        /* retail called a pointer that happens to lie in the port */
    if (side == 0) {
        if (a - TEXT_LO < TEXT_HI - TEXT_LO) {
            if (infn(a)) {
                if (a == entry && nblk > 1) { u32 sp; uc_reg_read(u, UC_X86_REG_ESP, &sp); if (sp < ESP0 - 3 && rd32(sp) - TEXT_LO < TEXT_HI - TEXT_LO && inidx[rd32(sp) - TEXT_LO] && in[inidx[rd32(sp) - TEXT_LO] - 1].a == rd32(sp)) goto call; }
                lastown = a;
                for (u32 q = a; q < a + size; q++) if (covrun[q - TEXT_LO] == 1) covrun[q - TEXT_LO] = 2;
                return;
            }
            if (tclass[a - IMG_LO]) return;
        }
    } else {
        if (a - PORT_LO < p2n) {
            u32 va = p2va[a - PORT_LO];
            if (!va || nblk == 1) return;
            if (va == fn->va) { u32 sp; uc_reg_read(u, UC_X86_REG_ESP, &sp); if (sp >= ESP0 - 3) return; }
        } else if (a - TEXT_LO < TEXT_HI - TEXT_LO && tclass[a - IMG_LO]) return;
    }
call:
    stopr = ST_CALL; stoppc = a; uc_emu_stop(u);
}
static bool h_inv(uc_engine *u, uc_mem_type t, u64 a, int n, int64_t v, void *d) { return false; }

/* ---------------------------------------------------------------- sync points */
static void sync_ref(Ev *e)
{
    e->d0 = nd_;
    hsgen++;
    for (int i = nwl - 1; i >= 0; i--) if (hsadd(wl[i]) && nd_ < ND) dl[nd_++] = (D){wl[i], rd32(wl[i]), wlpc[i], 0};
    e->d1 = nd_; nwl = 0;
    if (nd_ >= ND) stopr = ST_LOG;
}
static int stray;                    /* retail writes to another place when the garbage is another: the state says nothing */
static void sync_cmp(Ev *e, int k)
{
    int kind = e->isret ? MM_RETMEM : MM_MEM;
    for (int i = e->d0; i < e->d1; i++) { Sh *s = shget(dl[i].addr, 1); s->v = dl[i].val; s->pc = dl[i].pc; s->undef = dl[i].undef; }
    /* in address order of the reference's first difference: the earliest write that differs is reported */
    for (int i = e->d1 - 1; i >= e->d0 && !mm.kind; i--) {
        touch(dl[i].addr);
        u32 p = rd32(dl[i].addr);
        if (dl[i].undef) continue;
        if (!eqv(dl[i].val, p)) {
            if (cmpmode == 2) { dl[i].undef = 1; marked++; continue; }
            setmm(kind, k, dl[i].addr, dl[i].val, p, "[%08x] retail %08x port %08x", dl[i].addr, dl[i].val, p); mm.rpc = dl[i].pc;
            for (int j = nwl - 1; j >= 0; j--) if (wl[j] == dl[i].addr) { mm.ppc = wlpc[j]; break; }
        }
    }
    hsgen++;
    for (int i = 0; i < nwl && !mm.kind; i++) if (hsadd(wl[i])) {
        Sh *s = shget(wl[i], 0); u32 r = s ? s->v : init_dword(wl[i]), p = rd32(wl[i]);
        if (s && s->undef) continue;
        if (cmpmode == 2) { if (!s && !eqv(r, p)) stray = 1; continue; }
        if (!eqv(r, p)) { setmm(kind, k, wl[i], r, p, "[%08x] retail %08x port %08x (written by the port only)", wl[i], r, p); mm.ppc = wlpc[i]; if (s) mm.rpc = s->pc; }
    }
    nwl = 0;
}

static int hole(u32 a) { return rd32(a) == a + 4; }        /* room, not a value: see the patched `push ecx` */
static u32 parmask(const Par *p, int dw)
{
    if ((p->k == 'i' || p->k == 's') && p->sz < 4 * (dw + 1)) { int b = p->sz - 4 * dw; return b >= 4 ? ~0u : b <= 0 ? 0 : (1u << (8 * b)) - 1; }
    return ~0u;
}
static void collect(Ev *e, const Proto *pr, u32 sp, u32 ecx, u32 edx, int special)
{
    e->nd = 0;
    if (special) return;
    int nreg = pr->cc == 0x80 ? 1 : pr->cc == 0x70 ? 2 : 0; u32 at = sp + 4;
    for (int i = 0; i < pr->np && e->nd < 38; i++) {
        Par *p = &pr->p[i];
        if (i < nreg) { e->d[e->nd] = i ? edx : ecx; e->m[e->nd] = parmask(p, 0); e->t[e->nd++] = p; continue; }
        int n = MAX(1, (p->sz + 3) / 4);
        for (int q = 0; q < n && e->nd < 40; q++, at += 4) { touch(at); e->d[e->nd] = rd32(at); e->m[e->nd] = !cmpmode && hole(at) ? 0 : parmask(p, q); e->t[e->nd++] = p; }
    }
}
static u32 outsize(u32 siteidx, int arg) { u64 key = (u64)siteidx << 8 | arg; for (int i = 0; i < nosz[0]; i++) if (osz[0][i].key == key) return osz[0][i].sz; return 0; }
static int lastvar;                  /* where the function's last local ends, from the return address */
static u32 save0[4];
static u32 savedat(u32 p)            /* the first saved register at or behind p: nobody's object goes over it (a pushed argument lies in front of them) */
{
    for (u32 a = (p + 3) & ~3u; a < ESP0; a += 4) { u32 v = rd32(a); if (sinit[a - STK_LO] == epoch && (v == save0[0] || v == save0[1] || v == save0[2] || v == save0[3])) return a; }
    return ESP0;
}
static u32 framend(u32 p) { return p < ESP0 ? MIN(savedat(p), (p - ESP0 < (u32)lastvar ? ESP0 + lastvar : ESP0)) : argtop; }        /* where the locals end, or the arguments: a function uses its own arguments as locals */
static u32 objsize(const Ev *e, int k)       /* how much of the frame object behind pointer argument k is the callee's business */
{
    const Par *p = e->t[k];
    u32 n = MAX(p->obj, p->k == 'p' && p->pk != 'v' ? p->psz : 0);
    return MIN(MIN(n, 1024u), framend(e->d[k]) - e->d[k]);
}
static int allinit(u32 a, int n) { for (int i = 0; i < n; i++) if (sinit[a - STK_LO + i] != epoch) return 0; return 1; }

static void trace_call(Ev *e);
static void poke(u32 a, u32 v, int n) { for (int i = 0; i < n; i++) { touch(a + i); M[a + i] = v >> (8 * i); if (isframe(a)) sinit[a - STK_LO + i] = epoch; } }

static int frameptr(u32 p, u32 n) { for (u32 a = p & ~3u; a < p + n; a += 4) if (isframe(rd32(a)) || rd32(a) == garb(102)) return 1; return 0; }        /* or room a prologue made: the patched `push ecx` */
static void effects(Ev *e)           /* invent what the callee does to memory */
{
    e->f0 = nfx_;
    u32 h = mix(seed ^ 0xfeed, e->siteidx * 64 + occ[e->siteidx & 4095]);
    int on = mix(seed, 0xeff) % 10 < 6, w = 0;
    u32 kb = (e->siteidx & 0x3ffff) << 12;
#define PUT(fr, ar, of, va_, n) do { if (nfx_ < NFX) fx[nfx_++] = (Fx){fr, ar, n, 0, 0, of, va_, kb | (w << 4 & 0xff00) | MIN(occ[e->siteidx & 4095], 15u) << 4 | (w & 15)}; w++; } while (0)
#define EKEY() (K_EFF | kb | MIN(occ[e->siteidx & 4095], 15u) << 4 | (w & 15) | (w >> 4 & 15) << 8)
    for (int k = 0; k < e->nd; k++) {
        u32 p = e->d[k]; const Par *t = e->t[k];
        if (e->m[k] != ~0u) continue;
        if (isframe(p) && (p < ESP0 || p >= ESP0 + 4 && p < argtop)) {
            u32 n = objsize(e, k), n0 = n, x = MIN(outsize(e->siteidx, k), framend(p) - p); int keep = n && allinit(p, n) && (mix(h, k) & 1) && !frameptr(p, n0) && !(k == 0 && n <= 4 && savedat(p) < ESP0);        /* a slot used before for a pointer: a byte of an address of the frame would leak */
            n = MAX(n, x); if (!n) continue;
            if (t->pk == 'c' && n0 >= 8 && !x) {
                if (keep) continue;
                u32 len = mix(h, k + 77) % MIN(n - 1, 10u);
                for (u32 i = 0; i <= len; i++) PUT(1, k, i, i == len ? 0 : "ab1 _x.Z"[mix(h, i) & 7], 1);
                continue;
            }
            for (u32 o = keep ? (n0 + 3) & ~3u : 0; o < n; o += 4) { int f8 = t->pk == 'f' && t->psz == 8; PUT(1, k, o, gen(EKEY(), lkey(EKEY()), t->pk == 'p' ? PTR : t->pk == 'f' ? (f8 ? (o & 4 ? F8H : F8L) : F4) : GEN), MIN(4u, n - o)); if (o >= n0) fx[nfx_ - 1].soft = 1; }
        } else if (on && !isconst(p) && p - ARENA < APAGES * 4096 && t->k != 'f' && !(mix(h, k + 5) % 3)) {
            u32 n = t->k == 'p' && t->pk != 'v' ? MAX(4u, MIN(t->psz, 256u)) : 32;
            if (t->pk == 'i' && t->psz == 4 && k == 0) n = 256;            /* an object nobody gave a type yet */
            for (int q = 0; q < 1 + (int)(mix(h, k + 9) % 3); q++) { u32 a = p + (mix(h, k * 16 + q + 1000) % ((n + 3) / 4)) * 4; PUT(0, 0, a, gen(EKEY(), lkey(a & ~3u), GEN), MIN(4u, n)); }
        }
    }
    if (on && nfg && mix(h, 3) % 3 == 0) { u32 a = fg[mix(h, 4) % nfg]; PUT(0, 0, a, gen(EKEY(), a & ~3u, ghint(a)), 4); }
    if (on && !fn->pr.special && fn->pr.cc == 0x80 && mix(h, 6) % 3 == 0) { u32 a = ev[0].ecx; (void)a; }
    e->f1 = nfx_;
}
static int nosoft, usedsoft, argsalt;        /* argsalt: the bytes above a narrow argument belong to the garbage */
static void apply_fx(const Ev *e, const Ev *here)
{
    if (!cmpmode) for (int i = e->f0; i < e->f1; i++) if (fx[i].frame && fx[i].soft && isframe(here->d[fx[i].arg])) { fx[i].had = 0; for (int j = 0; j < fx[i].sz; j++) fx[i].had |= (sinit[here->d[fx[i].arg] + fx[i].off + j - STK_LO] == epoch) << j; usedsoft |= fx[i].had != (1 << fx[i].sz) - 1; }
    for (int i = e->f0; i < e->f1; i++) {
        Fx *x = &fx[i];
        if (x->soft && nosoft) continue;
        if (verbose > 1) vsay("            callee writes%d %s%d%+d = %x%s", x->sz * 8, x->frame ? "behind argument " : "at ", x->frame ? x->arg : 0, x->off, x->val, x->soft ? " (guessed)" : "");
        if (x->frame) { u32 b = here->d[x->arg]; if (isframe(b)) for (int j = 0; j < x->sz; j++) if (cmpmode == 1 && side == 1 ? !x->soft || !(x->had >> j & 1) : !x->soft || sinit[b + x->off + j - STK_LO] != epoch) poke(b + x->off + j, x->val >> 8 * j, 1); }
        else { poke(x->off, x->val, x->sz); if (cmpmode) for (u32 w = x->off & ~3u; w < x->off + x->sz; w += 4) { Sh *s = shget(w, 1); s->v = rd32(w); s->pc = 0; s->undef = 0; } }
    }
}

static void pokes(void)
{
    for (int i = 0; i < cur->n; i++) if ((cur->ov[i].key & 0xf00000000ull) == K_POKE) {
        u32 a = (u32)cur->ov[i].key, v; touch(a); v = (rd32(a) & ~cur->ov[i].mask) | (cur->ov[i].val & cur->ov[i].mask);
        poke(a, v, 4); if (cmpmode) { Sh *s = shget(a, 1); s->v = v; s->pc = 0; s->undef = 0; }
    }
}
static int regs[] = {UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ESP, UC_X86_REG_EBP, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EIP};
static void getregs(uc_engine *u, u32 *r) { void *p[9]; for (int i = 0; i < 9; i++) p[i] = &r[i]; uc_reg_read_batch(u, regs, p, 9); }

static void frame_objects(Ev *e, int k, int cmp)       /* what pointer arguments into the frame point at */
{
    for (int a = 0; a < e->nd; a++) {
        if (!isframe(e->d[a]) || e->d[a] >= argtop || e->m[a] != ~0u) continue;
        if (!cmp) {
            u32 n = MIN(objsize(e, a), 256u);
            if (!n || nsnap >= 8000 || nsn + n >= NSN) continue;
            touchn(e->d[a], 1);
            for (u32 i = 0; i < n; i++) { touch(e->d[a] + i); snb[nsn + i] = M[e->d[a] + i]; sni[nsn + i] = sinit[e->d[a] - STK_LO + i] == epoch; }
            for (u32 i = 0; i + 4 <= n; i += 4) if (hole(e->d[a] + i)) memset(sni + nsn + i, 0, 4);
            snap[nsnap++] = (Snap){k, a, nsn, n, a == 0 && n <= 4 && savedat(e->d[a]) < ESP0}; nsn += n;        /* room: an object made in the place of a pushed argument; what an earlier call left there is no value */
        }
    }
    if (cmp) for (int s = 0; s < nsnap; s++) if (snap[s].ev == k) {
        u32 p = e->d[snap[s].arg]; const Par *t = ev[k].t[snap[s].arg]; int str = t->pk == 'c';
        if (!isframe(p)) continue;
        for (int i = 0; i < snap[s].n && !mm.kind; i++) {
            int at = snap[s].at + i;
            touch(p + i);
            if (!sni[at]) { if (str) break; continue; }
            if (sni[at] == 2 && str) break;
            if (sni[at] == 2) continue;
            int pi = sinit[p - STK_LO + i] == epoch;
            if (snap[s].room && (!pi || snb[at] != M[p + i])) break;
            if (!pi) { setmm(MM_UNINIT, k, i, snb[at], M[p + i], "argument %d points at a local whose byte +%d retail has set (%02x) and the port has not", snap[s].arg, i, snb[at]); break; }
            if (sni[at] == 2) continue;
            if (snb[at] != M[p + i]) {
                int o = i & ~3; u32 r = 0, q = 0;
                if (o + 4 <= snap[s].n) { memcpy(&r, snb + snap[s].at + o, 4); q = rd32(p + o); if (eqv(r, q)) { i = o + 3; continue; } }
                if (cmpmode == 2) { sni[at] = 2; marked++; continue; }
                setmm(MM_POINTEE, k, i, r, q, "argument %d points at a local that differs at +%d: retail %08x port %08x (byte %02x, %02x)", snap[s].arg, o, r, q, snb[at], M[p + i]);
            }
            if (str && !snb[at]) break;
        }
    }
}

static const Proto *proto_of(u32 target, u32 retaddr, u32 *siteea, int *pop, int *special)
{
    u32 ea = 0;
    if (retaddr == RET) {            /* a tail jump */
        int i = lastown ? inidx[lastown - TEXT_LO] - 1 : -1;
        while (i >= 0 && !in[i].isjmp) i = inidx[in[i].a + in[i].len - TEXT_LO] - 1;
        if (i >= 0) ea = in[i].a;
    } else for (int l = 2; l < 8; l++) { u32 q = retaddr - l; if (q - TEXT_LO < TEXT_HI - TEXT_LO && inidx[q - TEXT_LO] && in[inidx[q - TEXT_LO] - 1].iscall && in[inidx[q - TEXT_LO] - 1].len == l) { ea = q; break; } }
    *siteea = ea;
    Site *s = bfind(S, nS, sizeof *S, ea);
    Func *q = func(target); int ii = ea ? inidx[ea - TEXT_LO] - 1 : -1;
    if (q && !(s && ii >= 0 && in[ii].nop && in[ii].op[0].type != X86_OP_IMM)) {
        *pop = q->pr.pop; *special = q->pr.special;
        return s && s->pr.np >= q->pr.np && !q->pr.special ? &s->pr : &q->pr;
    }
    *special = 0;
    if (target - IMPBASE < 0x10000u && (target - IMPBASE) / 16 < (u32)nI) { Imp *im = &I[(target - IMPBASE) / 16]; if (s) { *pop = s->pr.pop; *special = s->pr.special; return &s->pr; } *pop = im->pr.pop; if (im->pr.cc) return &im->pr; }
    if (!s) return NULL;
    *pop = s->pr.pop; *special = s->pr.special;
    return &s->pr;
}
static int stackbytes(const Proto *p)
{
    int nreg = p->cc == 0x80 ? 1 : p->cc == 0x70 ? 2 : 0, n = 0;
    for (int i = nreg; i < p->np; i++) n += MAX(1, (p->p[i].sz + 3) / 4) * 4;
    return n;
}
static int popof(const Proto *p) { return p->cc == 0x80 || p->cc == 0x50 || p->cc == 0x70 || p->cc == 0x60 ? stackbytes(p) : 0; }

/* a call leaves the function under test: log or compare it, then answer for the callee.  Returns the address to go on at, 0 = stop */
static u32 do_call(uc_engine *u, u32 *r)
{
    u32 sp = r[4], tgt = canon(stoppc), ra;
    touchn(sp, 4); ra = rd32(sp);
    if (nev >= NEV - 1 && !cmpmode) { stopr = ST_LOG; return 0; }
    extern int cmpk; int k = cmpmode ? cmpk : nev;
    Ev tmp, *e = cmpmode ? &tmp : &ev[nev], *ref = &ev[k];
    int pop, special; u32 ea;
    if (!cmpmode) {
        const Proto *pr = proto_of(tgt, ra, &ea, &pop, &special);
        if (!pr) { stopr = ST_UNSUP; snprintf(unsup, sizeof unsup, "no prototype for the call at %x (target %x)", ea, tgt); return 0; }
        e->pr = pr; e->isret = 0; e->target = tgt; e->site = ea; e->siteidx = ea ? ea - TEXT_LO : 0; e->sp = special << 16 | (pop & 0xffff); e->fret = 0;
    } else {
        if (cmpmode == 2 && k >= nev) { stopr = ST_BUDGET; return 0; }        /* the end of the log of a run that was cut off: nothing to compare with */
        if (k >= nev || ref->isret) { setmm(MM_EXTRA, k, 0, 0, tgt, "the port calls %s (%x) where retail calls nothing more", vname(tgt), tgt); mm.ppc = ra; stopr = ST_MM; return 0; }
        if (ref->target != tgt) { setmm(MM_TARGET, k, 0, ref->target, tgt, "retail calls %s (%x), the port %s (%x)", vname(ref->target), ref->target, vname(tgt), tgt); mm.rpc = ref->site; mm.ppc = ra; stopr = ST_MM; return 0; }
        *e = *ref; e->ecx = garb(seed ^ (e->siteidx + k) * 77); special = ref->sp >> 16; pop = side == 0 ? (int)(ref->sp & 0xffff) : special ? 0 : popof(ref->pr);
    }
    collect(e, e->pr, sp, r[1], r[2], special);
    if (verbose) {
        char b[900]; int n = snprintf(b, sizeof b, "%08x  call %s (%x)", ra, vname(tgt), tgt);
        for (int i = 0; i < e->nd && n < 800; i++) n += snprintf(b + n, sizeof b - n, "%s %x", i ? "," : ":", e->d[i] & e->m[i]);
        vsay("%s", b);
    }
    if (!cmpmode) { frame_objects(e, k, 0); sync_ref(e); if (stopr == ST_LOG) return 0; }
    else {
        sync_cmp(ref, k);
        if (mm.kind) { stopr = ST_MM; if (!mm.rpc) mm.rpc = ref->site; if (!mm.ppc) mm.ppc = ra; return 0; }
        for (int i = 0; i < e->nd; i++) if (!eqv(ref->d[i] & ref->m[i], e->d[i] & ref->m[i]) && !(isframe(ref->d[i]) && isframe(e->d[i]))) {
            if (cmpmode == 2) { ref->m[i] &= bytesame(ref->d[i], e->d[i]); if (isframe(ref->d[i]) != isframe(e->d[i])) ref->m[i] = 0; marked++;
                if (ref->t[i]->k == 'f') { ref->m[i] = 0; if (i && ref->t[i - 1] == ref->t[i]) ref->m[i - 1] = 0; if (i + 1 < e->nd && ref->t[i + 1] == ref->t[i]) ref->m[i + 1] = 0; }      /* no part of a number is defined when another is not */
                continue; }
            setmm(MM_ARG, k, i, ref->d[i] & ref->m[i], e->d[i] & ref->m[i], "call %d to %s (%x), argument dword %d (%c%d): retail %x port %x", k, vname(tgt), tgt, i, ref->t[i]->k, ref->t[i]->sz, ref->d[i] & ref->m[i], e->d[i] & ref->m[i]);
            break;
        }
        if (!mm.kind) frame_objects(e, k, 1);
        if (mm.kind) { mm.rpc = ref->site; mm.ppc = ra; stopr = ST_MM; return 0; }
    }
    if (!cmpmode) {
        u32 oc = occ[e->siteidx & 4095]; u64 key = K_RET | (u64)(e->siteidx & 0x3fffff) << 8 | MIN(oc, 15u) << 4;
        const Par *t = &e->pr->ret; Func *cf = func(tgt); if (cf) t = &cf->pr.ret;
        int hint = t->k == 'p' ? PTR : GEN;
        e->eax = gen(key, lkey(key), hint); if (tgt == randva) e->eax &= 0x7fff; e->edx = gen(key | 1, lkey(key | 1), GEN);
        if (t->b) e->eax = (e->eax >> 8 ^ e->eax) & 1;
        if (t->k == 'i' && t->sz < 4) e->eax = (e->eax & ((1u << 8 * t->sz) - 1)) | mix(e->eax, seed) << 8 * t->sz;
        e->fret = t->k == 'f';
        if (e->fret) { u64 b = (u64)gen(key | 3, lkey(key | 2), F8H) << 32 | gen(key | 2, lkey(key | 2), F8L); memcpy(&e->st0, &b, 8); if (t->sz == 4) e->st0 = (float)e->st0; }
        e->ecx = garb(seed ^ (e->siteidx + k) * 77);
        effects(e);
        apply_fx(e, e); pokes();
        if (tracing) trace_call(e);
        occ[e->siteidx & 4095]++; nev++;
    } else { apply_fx(ref, e); pokes(); cmpk++; }
    u32 ax = e->eax; { const Par *t = &e->pr->ret; Func *cf = func(tgt); if (cf) t = &cf->pr.ret; u32 g = garb(seed ^ (e->siteidx * 3 + 7 + k) * 131); if (t->k == 'v' || t->k == 'f') ax = g; else if (t->k == 'i' && t->sz < 4) ax = (ax & ((1u << 8 * t->sz) - 1)) | g << 8 * t->sz; }
    /* the argument area is dead now */
    u32 nsp = sp + 4 + pop;
    for (u32 q = nsp - 256; q < nsp; q++) sinit[q - STK_LO] = 0;
    u32 edx = (e->pr->ret.k == 'i' && e->pr->ret.sz == 8) || (e->pr->ret.k == 's' && e->pr->ret.sz == 8) ? e->edx : garb(e->siteidx * 5 + k);
    if (!side) { KV *q = bfind(keepr, nK, sizeof *keepr, cmpmode ? ref->site : e->site); if (q && q->v & 1) e->ecx = r[1]; if (q && q->v & 2) edx = r[2]; }
    int rr[] = {UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP}; void *vp[] = {&ax, &e->ecx, &edx, &nsp};
    uc_reg_write_batch(u, rr, vp, 4);
    if (e->fret) { long double x = e->st0; memset(M + STUB + 0x40, 0, 16); memcpy(M + STUB + 0x40, &x, 10); uc_emu_start(u, STUB, STUB + 6, 0, 0); }
    return ra;
}
int cmpk;

static int dirty;       /* 1: returned with a saved register changed; 2: hand-written code that never keeps them: not compared */

static int run(uc_engine *u, uc_context *c, int sd, int cmp, const Input *in_, u32 slt, u64 bud)
{
    if (newlines_ > 20000) { madvise(M, 1ull << 32, 0); newlines_ = 0; /* drop everything that is not constant */
        for (u64 a = 0; a < 1ull << 32; ) {
            u64 b = a < IMG_LO ? IMG_LO : a < IMG_HI ? 0 : a < PORT_LO ? PORT_LO : a < PORT_HI ? 0 : a < STUB ? STUB : a < STUB + 0x1000 ? 0 : a < TEB ? TEB : a < TEB + 0x1000 ? 0 : 1ull << 32;
            if (b) { madvise(M + a, b - a, MADV_DONTNEED); a = b; }
            else a = a < IMG_HI ? IMG_HI : a < PORT_HI ? PORT_HI : a < STUB + 0x1000 ? STUB + 0x1000 : TEB + 0x1000;
        }
        madvise(ltag, (1ull << 26) * 4, MADV_DONTNEED); }
    work_ += nblk + nmem + 200;
    epoch++; cur = in_; seed = in_->seed; salt = slt; side = sd; cmpmode = cmp; budget = bud; nblk = 0; nmem = 0; stopr = ST_NONE; nwl = 0; lastown = 0; curpc = 0;
    nov = in_->n; memset(ovh, 0, sizeof ovh);
    for (int i = 0; i < nov; i++) { u32 q = mix((u32)in_->ov[i].key, in_->ov[i].key >> 32) & 255; while (ovh[q].key) q = (q + 1) & 255; ovh[q] = in_->ov[i]; ovh[q].key++; }
    if (sd) for (int i = 0; i < npriv; i++) memcpy(M + priv[i].a, priv[i].b, priv[i].n);
    mm.kind = 0; mm.rpc = mm.ppc = 0; cmpk = 0;
    if (!cmp) { nev = nd_ = nfx_ = nsn = nsnap = 0; memset(occ, 0, sizeof occ); } else shgen++;
    /* the frame above the function: return address, arguments, then the caller's */
    for (u32 a = ESP0 - 64; a < ESP0 + 512; a += 64) fill(a);
    wr32(ESP0, RET);
    const Proto *pr = &fn->pr; int nreg = pr->cc == 0x80 ? 1 : pr->cc == 0x70 ? 2 : 0; u32 at = ESP0 + 4, rv[2]; int seen = 0;
    rv[0] = garb(101); rv[1] = garb(102);
    for (int i = 0; i < pr->np; i++) {
        const Par *p = &pr->p[i]; int hint = p->k == 'p' ? PTR : p->k == 'f' ? (p->sz == 4 ? F4 : F8L) : GEN;
        if (i < nreg) { u64 k = K_REG | i; rv[i] = i == 0 && pr->cc == 0x80 ? gen(k, k, PTR) : gen(k, k, hint); if (i == 0 && pr->cc == 0x80 && rv[0] < 0x10000 && !nov) rv[0] = aptr(mix(seed, 5)); seen++; continue; }
        for (int q = 0; q < MAX(1, (p->sz + 3) / 4); q++, at += 4) { u32 v = gen(at, at, hint == F8L && q ? F8H : hint); if (p->b) v &= 1; if (p->k == 'i' && p->sz < 4 && !lfind(0, at, 0)) v = (v & ((1u << 8 * p->sz) - 1)) | mix(seed, at) << 8 * p->sz; if (argsalt && salt && p->k == 'i' && p->sz < 4) { u32 am = (1u << 8 * p->sz) - 1; v = (v & am) | (garb(at) & ~am); } wr32(at, v); }
    }
    argtop = MAX(at, ESP0 + 4 + MAX(pr->pop, 0));
    for (u32 a = ESP0; a < argtop; a++) sinit[a - STK_LO] = epoch;
    wr32(TEB, garb(104)); wr32(TEB + 0x18, TEB);
    uc_context_restore(u, c);
    u32 sp = ESP0, eax = garb(103); for (int i = 0; i < 4; i++) save0[i] = garb(200 + i);
    int rr[] = {UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ESP, UC_X86_REG_EBP, UC_X86_REG_ESI, UC_X86_REG_EDI};
    void *vp[] = {&eax, &rv[0], &rv[1], &save0[0], &sp, &save0[1], &save0[2], &save0[3]};
    uc_reg_write_batch(u, rr, vp, 8);
    u32 pc = sd == 0 ? fn->va : fn->port; entry = pc;
    if (verbose) vsay("---- seed %x overrides %d ecx %x edx %x args %x %x %x %x", seed, nov, rv[0], rv[1], rd32(ESP0 + 4), rd32(ESP0 + 8), rd32(ESP0 + 12), rd32(ESP0 + 16));
    u32 r[9];
    for (;;) {
        stopr = ST_NONE;
        uc_err e = uc_emu_start(u, pc, RET, 0, 0);
        takeback();
        getregs(u, r);
        if (getenv("LS_DBG")) fprintf(stderr, "side %d start %x: err %d stop %d eip %x esp %x nblk %d stoppc %x\n", sd, pc, e, stopr, r[8], r[4], (int)nblk, stoppc);
        if (stopr == ST_NONE && e == UC_ERR_OK && r[8] == RET) break;
        if (stopr == ST_NONE && e) {
            u32 q = r[8]; int own = sd == 0 ? infn(q) || q - TEXT_LO < TEXT_HI - TEXT_LO && tclass[q - IMG_LO] : q - PORT_LO < p2n;
            if (e == UC_ERR_FETCH_PROT || e == UC_ERR_FETCH_UNMAPPED || !own) {
                if (r[4] >= ESP0 + 4 || !isframe(r[4])) { stopr = ST_SMASH; return stopr; }     /* returned to nowhere */
                stopr = ST_CALL; stoppc = q;
                if (sd == 0 && r[4] < ESP0) { u32 ra = rd32(r[4]); int ok = 0; for (int l = 2; l < 8; l++) { u32 z = ra - l; if (z - TEXT_LO < TEXT_HI - TEXT_LO && inidx[z - TEXT_LO] && in[inidx[z - TEXT_LO] - 1].iscall) ok = 1; } if (!ok) { stopr = ST_SMASH; return stopr; } }
            } else { out.fk = e; stoppc = q; stopr = ST_FAULT; }
        }
        if (stopr == ST_FAULT || stopr == ST_WILD) {
            if (cmp) { if (cmpk < nev) setmm(MM_FAULT, cmpk, 0, 0, stoppc, "the port faults (%s at %x), retail does not", stopr == ST_WILD ? "write to constant memory" : out.fk == 1001 ? "bad address" : uc_strerror(out.fk), stoppc); mm.ppc = r[8]; }
            else out.fk = stopr == ST_WILD ? 1000 : out.fk, out.eax = r[8];
            return stopr;
        }
        if (stopr != ST_CALL) return stopr ? stopr : ST_FAULT;
        pc = do_call(u, r);
        if (!pc) return stopr;
        if (pc == RET) { getregs(u, r); break; }
    }
    /* the return */
    out.eax = r[0]; out.edx = r[2]; out.esp = r[4]; out.ebx = r[3]; out.ebp = r[5]; out.esi = r[6]; out.edi = r[7];
    uc_reg_read(u, UC_X86_REG_FPSW, &out.sw); uc_reg_read(u, UC_X86_REG_FPCW, &out.cw); uc_reg_read(u, UC_X86_REG_ST0, out.st0);
    static u32 reax, redx, rmask, dmask; static int rfund; static u8 rst[10]; static u16 rcw; static int rtop;
    int top = (8 - (out.sw >> 11 & 7)) & 7;
    if (verbose) vsay("return eax %x edx %x esp %+d x87 depth %d", r[0], r[2], (int)(r[4] - ESP0 - 4), top);
    if (dirty == 2) r[3] = save0[0], r[5] = save0[1], r[6] = save0[2], r[7] = save0[3];
    if (!cmp) {
        if (r[4] == ESP0 + 4 + MAX(pr->pop, 0) && (r[3] != save0[0] || r[5] != save0[1] || r[6] != save0[2] || r[7] != save0[3])) dirty = 1;
        Ev *e = &ev[nev]; memset(e, 0, sizeof *e); e->isret = 1; sync_ref(e); e->f0 = e->f1 = nfx_; nev++;
        reax = r[0]; redx = r[2]; memcpy(rst, out.st0, 10); rcw = out.cw; rtop = top; rmask = dmask = ~0u; rfund = 0;
        if (r[4] != ESP0 + 4 + MAX(pr->pop, 0) && r[4] >= ESP0 + 4 && r[4] <= ESP0 + 68 && !(r[4] & 3) && r[3] == save0[0] && r[5] == save0[1] && r[6] == save0[2] && r[7] == save0[3]) { protoat = r[4]; return stopr = ST_PROTO; }
        if (r[4] != ESP0 + 4 + MAX(pr->pop, 0) || r[3] != save0[0] || r[5] != save0[1] || r[6] != save0[2] || r[7] != save0[3]) { snprintf(unsup, sizeof unsup, "retail returns with esp %+d (expected %d) / changed saved registers%s%s%s%s", (int)(r[4] - ESP0 - 4), pr->pop, r[3] != save0[0] ? " ebx" : "", r[5] != save0[1] ? " ebp" : "", r[6] != save0[2] ? " esi" : "", r[7] != save0[3] ? " edi" : ""); return stopr = ST_UNSUP; }
        return ST_OK;
    }
    Ev *e = &ev[cmpk];
    if (!e->isret) { setmm(MM_MISSING, cmpk, 0, e->target, 0, "the port returns, retail goes on to call %s (%x)", vname(e->target), e->target); mm.rpc = e->site; return ST_MM; }
    sync_cmp(e, cmpk);
    if (cmp == 2) { rmask &= bytesame(reax, r[0]); dmask &= bytesame(redx, r[2]); if (isframe(reax) != isframe(r[0])) rmask = 0; rfund |= !!memcmp(rst, out.st0, 10); marked += rmask != ~0u; return mm.kind ? ST_MM : ST_OK; }
    int want = sd == 0 ? pr->pop : popof(pr);
    if (!mm.kind && sd == 1 && want != MAX(pr->pop, 0) ) setmm(MM_ESP, cmpk, 0, pr->pop, want, "retail pops %d bytes, the port %d", pr->pop, want);
    if (!mm.kind && r[4] != ESP0 + 4 + MAX(want, 0)) setmm(MM_ESP, cmpk, 0, pr->pop, r[4] - ESP0 - 4, "retail pops %d bytes, the port %d", pr->pop, (int)(r[4] - ESP0 - 4));
    if (!mm.kind && (r[3] != save0[0] || r[5] != save0[1] || r[6] != save0[2] || r[7] != save0[3])) setmm(MM_SAVED, cmpk, 0, 0, 0, "a callee-saved register changed");
    if (!mm.kind && rcw != out.cw) setmm(MM_X87, cmpk, 0, rcw, out.cw, "control word retail %x port %x", rcw, out.cw);
    if (!mm.kind && rtop != top) setmm(MM_X87, cmpk, 0, rtop, top, "x87 stack depth retail %d port %d", rtop, top);
    if (!mm.kind) switch (pr->ret.k) {
    case 'f': if (!rfund && memcmp(rst, out.st0, 10)) { long double a = 0, b = 0; memcpy(&a, rst, 10); memcpy(&b, out.st0, 10); if (!(a != a && b != b)) setmm(MM_RET, cmpk, 0, 0, 0, "st0 retail %.20Lg port %.20Lg", a, b); } break;
    case 'v': break;
    default: {
        int n = pr->ret.sz; u32 m = rmask & (n == 1 ? 0xff : n == 2 ? 0xffff : ~0u);
        if (pr->ret.k == 's' && n != 1 && n != 2 && n != 4 && n != 8) break;
        if (!eqv(reax & m, r[0] & m)) setmm(MM_RET, cmpk, 0, reax & m, r[0] & m, "retail returns %x, the port %x (%d bytes)", reax & m, r[0] & m, n);
        else if (n == 8 && !eqv(redx & dmask, r[2] & dmask)) setmm(MM_RET, cmpk, 4, redx, r[2], "retail returns %x in edx, the port %x", redx, r[2]);
    } }
    return mm.kind ? ST_MM : ST_OK;
}

/* ---------------------------------------------------------------- static analysis of the retail function */
static void addk(u32 v) { if (nfk < 256) { for (int i = 0; i < nfk; i++) if (fk[i] == v) return; fk[nfk++] = v; } }
static void addg(u32 a) { a &= ~3u; if (a - DATA_LO < DATA_HI - DATA_LO && nfg < 256 && !(text_ && text_[(a - DATA_LO) / 4])) { for (int i = 0; i < nfg; i++) if (fg[i] == a) return; fg[nfg++] = a; } }
static u32 (*chunkidx)[2]; static int nci;
static void adopt(u32 t)             /* a jump into the middle of another function: its code from there on belongs to this one too */
{
    if (infn(t) || t - TEXT_LO >= TEXT_HI - TEXT_LO || tclass[t - IMG_LO] || func(t) || fn->nch >= 11) return;
    if (!chunkidx) { chunkidx = calloc(nF * 12, 8); for (int i = 0; i < nF; i++) for (int k = 0; k < F[i].nch; k++) { chunkidx[nci][0] = F[i].ch[2 * k]; chunkidx[nci++][1] = F[i].ch[2 * k + 1]; } }
    for (int i = 0; i < nci; i++) if (t - chunkidx[i][0] < chunkidx[i][1] - chunkidx[i][0]) { fn->ch[2 * fn->nch] = t; fn->ch[2 * fn->nch + 1] = chunkidx[i][1]; fn->nch++; return; }
}
static void analyse(void)
{
    static u32 work[40000]; int nw = 0; cs_insn *ci = cs_malloc(CS);
    for (int i = 0; i < nin; i++) { inidx[in[i].a - TEXT_LO] = 0; free(in[i].txt); in[i].txt = NULL; }
    for (int i = 0; i < nblkS; i++) cov[blk[i] - TEXT_LO] = covx[blk[i] - TEXT_LO] = covrun[blk[i] - TEXT_LO] = 0;
    nin = nblkS = njt = nfk = nfg = ncov = 0;
#define LEAD(x) do { u32 q_ = (x); if (infn(q_) && !covrun[q_ - TEXT_LO] && nblkS < 20000) { covrun[q_ - TEXT_LO] = 1; blk[nblkS++] = q_; work[nw++] = q_; } } while (0)
    LEAD(fn->va);
    while (nw) {
        u32 a = work[--nw];
        while (infn(a) && !inidx[a - TEXT_LO] && nin < 40000) {
            const u8 *code = M + a; size_t left = 16; u64 ad = a;
            if (!cs_disasm_iter(CS, &code, &left, &ad, ci)) break;
            In *n = &in[nin]; memset(n, 0, sizeof *n); inidx[a - TEXT_LO] = ++nin;
            n->a = a; n->len = ci->size; n->id = ci->id; cs_x86 *x = &ci->detail->x86; n->nop = MIN(x->op_count, 3); memcpy(n->op, x->operands, n->nop * sizeof(cs_x86_op));
            char b[220]; snprintf(b, sizeof b, "%s %s", ci->mnemonic, ci->op_str); n->txt = strdup(b);
            int jmp = cs_insn_group(CS, ci, X86_GRP_JUMP), call = cs_insn_group(CS, ci, X86_GRP_CALL), ret = cs_insn_group(CS, ci, X86_GRP_RET);
            n->iscall = call; n->fpop = n->id == X86_INS_FADD && !strcmp(ci->mnemonic, "faddp");
            for (int i = 0; i < n->nop; i++) {
                cs_x86_op *o = &n->op[i];
                if (o->type == X86_OP_IMM && !jmp && !call && (n->id == X86_INS_CMP || n->id == X86_INS_SUB || n->id == X86_INS_AND || n->id == X86_INS_TEST || n->id == X86_INS_ADD || n->id == X86_INS_PUSH || n->id == X86_INS_MOV)) {
                    u32 v = (u32)o->imm; if (n->id != X86_INS_ADD && n->id != X86_INS_PUSH && n->id != X86_INS_MOV || v < 0x10000) addk(n->id == X86_INS_ADD ? -v : v); }
                if (o->type == X86_OP_MEM && !o->mem.base && !o->mem.index) addg((u32)o->mem.disp);
            }
            u32 next = a + ci->size;
            if (jmp) {
                if (n->op[0].type == X86_OP_IMM) { n->tgt = (u32)n->op[0].imm; adopt(n->tgt); LEAD(n->tgt); }
                else if (n->op[0].type == X86_OP_MEM && n->op[0].mem.scale == 4 && njt < 256) {
                    u32 t = (u32)n->op[0].mem.disp; int k = 0; jt[njt] = t;
                    while (k < 1024 && t + 4 * k - TEXT_LO < TEXT_HI - TEXT_LO && infn(rd32(t + 4 * k)) && !inidx[t + 4 * k - TEXT_LO]) { LEAD(rd32(t + 4 * k)); k++; }
                    jtn[njt++] = k; n->tgt = njt;
                }
                if (n->id == X86_INS_JMP) { n->isjmp = 1; break; }
                n->isjcc = 1; LEAD(next);
            }
            if (ret || n->id == X86_INS_INT3 || n->id == X86_INS_HLT) break;
            a = next;
        }
    }
    cs_free(ci, 1);
}

/* ---------------------------------------------------------------- tracing: where do the operands of a compare come from */
typedef struct { u8 n; u16 s[5]; } Tn;
typedef struct { u64 key; u32 v; u8 sz, off, flt; u16 via; } Src;       /* via: where the array came from it was read out of (+ 1) */
static Src src[4096]; static int nsrc;
static Tn rt[8], ft[24], z0; static int ftop;
typedef struct { u32 k, gen; int seq; Tn t; } Mt;
static Mt *mt; static u32 mtgen;
static struct { Tn a, b; u32 va, vb; long double fa, fb; u8 sz, op, fp; } fl, fpc;     /* op: 0 cmp, 1 test */
static int axfp;
/* loops: for every conditional jump of a traced run, since when it goes one way, and what it compared then */
static struct { u32 len, at; int dir; Tn a, b, fa, fb; u32 va, vb; long double xa, xb; u8 sz, op, fp; } *streak, pend; static int pendi;
static void branched(u32 next)
{
    if (!pendi) return;
    int i = pendi - 1; pendi = 0; int d = next == in[i].tgt;
    if (streak[i].len && streak[i].dir == d) { streak[i].len++; return; }
    streak[i] = pend; streak[i].dir = d; streak[i].len = 1; streak[i].at = nblk;
}
static Input *kids; static int nkids; static Input base;
#define NKIDS 6000
static u32 *kidh; static u32 kidgen; static int mending;
static struct { u64 key; } dedup[1 << 15];

static void tu(Tn *d, const Tn *s) { for (int i = 0; i < s->n; i++) { int j; for (j = 0; j < d->n; j++) if (d->s[j] == s->s[i]) break; if (j == d->n && d->n < 5) d->s[d->n++] = s->s[i]; } }
static Mt *mtget(u32 a, int add)
{
    a &= ~3u;
    for (u32 h = mix(3, a) & (SHN - 1);; h = (h + 1) & (SHN - 1)) { if (mt[h].gen != mtgen) { if (!add) return NULL; mt[h].gen = mtgen; mt[h].k = a; mt[h].seq = nev; return &mt[h]; } if (mt[h].k == a) { if (add) mt[h].seq = nev; return &mt[h]; } }
}
static Tn mksrc(u64 key, u32 v, int sz, int off, int flt)
{
    Tn t = {0};
    for (int i = MAX(0, nsrc - 200); i < nsrc; i++) if (src[i].key == key && src[i].off == off && src[i].sz == sz && src[i].flt == flt) { t.n = 1; t.s[0] = i; return t; }
    if (nsrc < 4096) { src[nsrc] = (Src){key, v, sz, off, flt, 0}; t.n = 1; t.s[0] = nsrc++; }
    return t;
}
static int regno(int r, int *off, int *sz)
{
    *off = 0;
    switch (r) {
#define G(n, e, w, l, h) case X86_REG_##e: *sz = 4; return n; case X86_REG_##w: *sz = 2; return n; case X86_REG_##l: *sz = 1; return n; case X86_REG_##h: *sz = 1; *off = 1; return n;
    G(0, EAX, AX, AL, AH) G(1, ECX, CX, CL, CH) G(2, EDX, DX, DL, DH) G(3, EBX, BX, BL, BH)
    case X86_REG_ESP: *sz = 4; return 4; case X86_REG_EBP: *sz = 4; return 5; case X86_REG_ESI: *sz = 4; return 6; case X86_REG_EDI: *sz = 4; return 7;
    case X86_REG_BP: *sz = 2; return 5; case X86_REG_SI: *sz = 2; return 6; case X86_REG_DI: *sz = 2; return 7;
    }
    *sz = 4; return -1;
}
static void learnk(u64 key, int kind) { if ((key & 0xf00000000ull) == K_REG || key >= 0xc00000000ull) return; Learn *l = lfind(1, lkey(key), 1); if (l && !l->kind) l->kind = kind; }
static void learnarr(const Src *q)   /* what came out of an array is a pointer */
{
    if (!q->via || (src[q->via - 1].key & 0xf00000000ull) == K_REG) return;
    Learn *l = lfind(1, lkey(src[q->via - 1].key), 1); if (l && !l->obj && (!l->kind || l->kind == PTR || l->kind == GEN)) l->kind = PARR;
}
static void learnobj(u64 key) { if ((key & 0xf00000000ull) == K_REG || key >= 0xc00000000ull) return; Learn *l = lfind(1, lkey(key), 1); if (l) { l->obj = 1; if (l->kind == PARR) l->kind = PTR; } }
static void learnc(u64 key, u32 v) { if (key == K_REG && fn->pr.cc == 0x80) return; Learn *l = lfind(1, lkey(key), 1); if (!l) return; for (int i = 0; i < l->nk; i++) if (l->k[i] == v) return; if (l->nk < 6) l->k[l->nk++] = v; }
/* `setl al; and ecx, eax; .. test ecx, edx`: a condition kept in a register is a source of its own (flt = 3), so that all of them can be made true at once */
static struct { Tn a, b; u32 va, vb; u8 sz, test; u16 id; } conds[512]; static int nconds;
static int holds(int k)
{
    int n = conds[k].sz >= 4 || !conds[k].sz ? 0 : 32 - 8 * conds[k].sz; u32 a = conds[k].va << n, b = conds[k].vb << n; if (conds[k].test) a &= b, b = 0;
    switch (conds[k].id) {
    case X86_INS_SETE: return a == b; case X86_INS_SETNE: return a != b; case X86_INS_SETL: return (i32)a < (i32)b; case X86_INS_SETLE: return (i32)a <= (i32)b; case X86_INS_SETG: return (i32)a > (i32)b;
    case X86_INS_SETGE: return (i32)a >= (i32)b; case X86_INS_SETB: return a < b; case X86_INS_SETBE: return a <= b; case X86_INS_SETA: return a > b; case X86_INS_SETAE: return a >= b; case X86_INS_SETS: return (i32)(a - b) < 0; case X86_INS_SETNS: return (i32)(a - b) >= 0;
    } return 1;
}
static void pint(const Tn *t) { for (int i = 0; i < t->n; i++) { const Src *q = &src[t->s[i]]; if (q->flt == 3) { Tn c[2] = {conds[q->v].a, conds[q->v].b}; for (int w = 0; w < 2; w++) for (int k = 0; k < c[w].n; k++) if (src[c[w].s[k]].flt != 3) pin(src[c[w].s[k]].key, ~0u); continue; } pin(q->key, q->sz >= 4 ? ~0u : ((1u << 8 * q->sz) - 1) << 8 * q->off); if (q->flt == 2) pin(q->key + 4, ~0u); } }
static u32 effaddr(const cs_x86_op *o, const u32 *r)
{
    int f, s; u32 a = (u32)o->mem.disp;
    if (o->mem.segment == X86_REG_FS) a += TEB;
    if (o->mem.base) a += r[regno(o->mem.base, &f, &s) & 7];
    if (o->mem.index) a += r[regno(o->mem.index, &f, &s) & 7] * o->mem.scale;
    return a;
}
static Tn rdmem(u32 a, int sz, int flt)
{
    touchn(a, sz);
    if (isframe(a) || mtget(a, 0)) { Mt *m = mtget(a, 0); if (m && !isframe(a) && !isconst(a) && !m->t.n && m->seq < nev && flt == 0) return mksrc(K_POKE | (a & ~3u), rd32(a & ~3u), MIN(sz, 4), a & 3, 0);
        if (m) return m->t; if (a < ESP0 || a >= argtop) return z0; }
    if (isconst(a)) return z0;
    if (flt == 1) { learnk(a & ~3u, F4); return mksrc(a & ~3u, rd32(a & ~3u), 4, a & 3, 1); }
    if (flt == 2) { learnk(a, F8L); learnk(a + 4, F8H); return mksrc(a, rd32(a), 8, 0, 2); }
    return mksrc(a & ~3u, rd32(a & ~3u), MIN(sz, 4), a & 3, 0);
}
static Tn optaint(const cs_x86_op *o, const u32 *r, u32 *v, int flt)
{
    int f, s;
    if (o->type == X86_OP_IMM) { if (v) *v = (u32)o->imm; return z0; }
    if (o->type == X86_OP_REG) { int n = regno(o->reg, &f, &s); if (n < 0) { if (v) *v = 0; return z0; } if (v) *v = r[n] >> (8 * f); return rt[n]; }
    u32 a = effaddr(o, r); Tn t = rdmem(a, o->size, flt);
    if (v) *v = rd32(a);
    if (t.n == 1 && o->size == 4 && !o->mem.disp && o->mem.base && !src[t.s[0]].via) {
        int b = regno(o->mem.base, &f, &s), x = o->mem.index ? regno(o->mem.index, &f, &s) : -1;
        if (b >= 0 && b != 4 && rt[b].n == 1 && (x >= 0 ? o->mem.scale == 4 : r[b] != src[rt[b].s[0]].v && r[b] - src[rt[b].s[0]].v < 0x40000 && !((r[b] - src[rt[b].s[0]].v) & 3)) && rt[b].s[0] != t.s[0]) src[t.s[0]].via = rt[b].s[0] + 1;
    }
    if (isconst(a)) { int b; if (o->mem.base && (b = regno(o->mem.base, &f, &s)) >= 0) tu(&t, &rt[b]); if (o->mem.index && (b = regno(o->mem.index, &f, &s)) >= 0) tu(&t, &rt[b]); }
    return t;
}
static void setop(const cs_x86_op *o, const u32 *r, Tn t)
{
    int f, s;
    if (o->type == X86_OP_REG) { int n = regno(o->reg, &f, &s); if (n >= 0) { if (s < 4) tu(&rt[n], &t), (void)0; if (s == 4 || s == 1 && !f && t.n) rt[n] = t; } }
    else if (o->type == X86_OP_MEM) { u32 a = effaddr(o, r); if (o->mem.segment != X86_REG_FS) { mtget(a, 1)->t = t; if (o->size == 8) mtget(a + 4, 1)->t = t; } }
}
static void addkid(u64 key, u32 val, u32 mask, u64 key2, u32 val2, int prio)
{
    if (nkids >= NKIDS || !mask || mending) return;
    u32 h = mix(mix(base.seed, (u32)key ^ (u32)(key >> 32)), mix(val & mask, mask ^ val2));
    if (dedup[h & 32767].key == ((u64)kidgen << 32 | h)) return;
    dedup[h & 32767].key = (u64)kidgen << 32 | h;
    Input *k = &kids[nkids]; *k = base; k->prio = prio;
    for (int q = 0; q < 2; q++) {
        u64 ky = q ? key2 : key; u32 v = q ? val2 : val, m = q ? ~0u : mask;
        if (!ky) break;
        int i; for (i = 0; i < k->n; i++) if (k->ov[i].key == ky) break;
        if (i == k->n) { if (k->n >= NOV) return; k->n++; k->ov[i] = (Ov){ky, 0, 0}; }
        k->ov[i].val = (k->ov[i].val & ~m) | (v & m); k->ov[i].mask |= m;
    }
    nkids++;
}
static void kidf(const Src *s, long double v)
{
    if (s->flt == 1) addkid(s->key, f2b((float)v), ~0u, 0, 0, 1);
    else if (s->flt == 2) { u64 b = d2b((double)v); addkid(s->key, (u32)b, ~0u, s->key + 4, b >> 32, 1); }
    else addkid(s->key, (u32)(i32)v, s->sz == 2 ? 0xffffu << 8 * s->off : ~0u, 0, 0, 1);
}
static void kidi(const Src *s, u32 nv, int prio)          /* give the source the value nv (of its own width) */
{
    u32 m = s->sz >= 4 ? ~0u : ((1u << 8 * s->sz) - 1) << 8 * s->off;
    addkid(s->key, nv << 8 * (s->sz >= 4 ? 0 : s->off), m, 0, 0, prio);
}
static void alltrue(void);
static u32 srcv(const Src *s) { return s->sz >= 4 ? s->v : (s->v >> 8 * s->off) & ((1u << 8 * s->sz) - 1); }
static u32 wantk[8]; static int nwant;       /* what a counter is compared with where nobody has been: loops are made to run that long */
static void solve(In *n, int uncovered)
{
    if (mending) return;
    if (uncovered && !fl.fp && n->bt < 24) alltrue();
    if (uncovered && !fl.fp && !fl.op && !fl.a.n && !fl.b.n && fl.vb > 1 && fl.vb < 5000 && nwant < 8) { int k = 0; while (k < nwant && wantk[k] != fl.vb) k++; if (k == nwant) wantk[nwant++] = fl.vb; }
    if (nwant && !fl.fp && !fl.op && n->tgt <= n->a && n->bw < 12) {
        n->bw++;
        for (int w = 0; w < 2; w++) { Tn *t = w ? &fl.b : &fl.a; for (int i = 0; i < t->n && i < 2; i++) { Src *s = &src[t->s[i]]; if (s->flt || srcv(s) > 0x100000) continue; for (int k = 0; k < nwant; k++) kidi(s, wantk[k] + 1, 2), kidi(s, wantk[k] * 2 + 3, 2); } }
    }
    if (fl.fp) pint(&fpc.a), pint(&fpc.b); else pint(&fl.a), pint(&fl.b);
    static u32 dj; static int djs; if (!djs) djs = 1, dj = getenv("LS_JCC") ? strtoul(getenv("LS_JCC"), 0, 16) : 0;        /* debugging: what a jump compares and where it comes from */
    if (dj == n->a) { fprintf(stderr, "%x bt %d unc %d op %d sz %d a %x (", n->a, n->bt, uncovered, fl.op, fl.sz, fl.va); for (int i = 0; i < fl.a.n; i++) fprintf(stderr, " %llx:%d+%d=%x", (unsigned long long)src[fl.a.s[i]].key, src[fl.a.s[i]].sz, src[fl.a.s[i]].off, src[fl.a.s[i]].v); fprintf(stderr, ") b %x (", fl.vb); for (int i = 0; i < fl.b.n; i++) fprintf(stderr, " %llx:%d+%d=%x", (unsigned long long)src[fl.b.s[i]].key, src[fl.b.s[i]].sz, src[fl.b.s[i]].off, src[fl.b.s[i]].v); fprintf(stderr, ") overrides %d\n", base.n); }
    int first = n->bt < 5; if (!first && !uncovered) return;      /* the edges of a compare in a few contexts: in one alone another condition may hide them */
    if (n->bt < 200) n->bt++;
    if (n->bt > 24) return;
    int pr = uncovered ? 3 : 1;
    if (fl.fp) {
        for (int w = 0; w < 2; w++) { Tn *t = w ? &fpc.b : &fpc.a; long double x = w ? fpc.fb : fpc.fa, y = w ? fpc.fa : fpc.fb;
            for (int i = 0; i < t->n && i < 3; i++) { Src *s = &src[t->s[i]]; if (s->flt == 3) continue; long double cv = 0; if (s->flt == 1) { float q; memcpy(&q, &s->v, 4); cv = q; } else if (!s->flt) cv = (i32)srcv(s); else cv = x;
                kidf(s, y); kidf(s, y + 1); kidf(s, y - 1); kidf(s, cv + y - x); kidf(s, cv + y - x + 1); kidf(s, cv + y - x - 1); if (x != 0) kidf(s, cv * y / x); if (uncovered) kidf(s, 0), kidf(s, 1e9), kidf(s, -1e9); } }
        return;
    }
    u32 m = fl.sz >= 4 || !fl.sz ? ~0u : (1u << 8 * fl.sz) - 1, a = fl.va & m, b = fl.vb & m;
    for (int w = 0; w < 2; w++) { Tn *t = w ? &fl.b : &fl.a; u32 x = w ? b : a, y = w ? a : b;
        for (int i = 0; i < t->n && i < 4; i++) {
            Src *s = &src[t->s[i]]; u32 v = srcv(s);
            if (s->flt == 3) continue;
            if (s->flt) { kidf(s, 0); kidf(s, 1); kidf(s, -1); continue; }
            if (fl.op == 1) { kidi(s, v | y, pr); kidi(s, v & ~y, pr); kidi(s, v ^ y, pr); kidi(s, 0, pr); kidi(s, ~0u, pr); for (u32 bit = 1, c = 0; bit && c < 4; bit <<= 1) if (y & bit) kidi(s, v ^ bit, pr), c++; continue; }
            u32 d = y - x, step = x - 0x100000 < 0x7ff00000u && y - 0x100000 < 0x7ff00000u && !((x | y) & 3) ? 4 : 1;        /* two pointers: the next element, not a crooked address */
            if (t->n == 1) learnc(s->key, s->sz >= 4 ? v + d : (s->v & ~(((1u << 8 * s->sz) - 1) << 8 * s->off)) | ((v + d) & ((1u << 8 * s->sz) - 1)) << 8 * s->off);
            kidi(s, v + d, pr); kidi(s, v + d + step, pr); kidi(s, v + d - step, pr);
            kidi(s, fl.sz == 1 ? 0x80 : fl.sz == 2 ? 0x8000 : 0x80000000, 1); kidi(s, ~0u, 1);
            if (uncovered) { kidi(s, y, pr); kidi(s, 0, pr); if (d) { kidi(s, v + (i32)d / 4, 2); kidi(s, v + (i32)d / 2, 2); if ((i32)d > 0) kidi(s, v + d / 8 + 1, 2); kidi(s, v - d, 2); } kidi(s, 1, 2); }
        } }
}
static void alltrue(void)            /* the conditions behind this jump, all of them, by a value of one side or the other each */
{
    int c[10], n = 0;
    for (int w = 0; w < 2; w++) { Tn *t = w ? &fl.b : &fl.a; for (int i = 0; i < t->n; i++) if (src[t->s[i]].flt == 3) c[n++] = src[t->s[i]].v; }
    if (!n || mending) return;
    for (u32 z = 0; z < 24; z++) {
        Input keep = base; int done = 1, set = 0;
        for (int i = 0; i < n; i++) {
            int k = c[i]; if (z < 16 ? holds(k) : holds(k) ^ (z - 16 == i)) continue;
            u32 h = mix(z * 64 + i, base.seed), m = conds[k].sz >= 4 || !conds[k].sz ? ~0u : (1u << 8 * conds[k].sz) - 1, va = conds[k].va & m, vb = conds[k].vb & m; int w = h & 1; Tn *t = w ? &conds[k].b : &conds[k].a; if (!t->n) t = (w ^= 1) ? &conds[k].b : &conds[k].a;
            if (!t->n) { done = 0; break; }
            const Src *s = &src[t->s[(h >> 1) % t->n]]; if (s->flt) { done = 0; break; }
            int id = conds[k].id, less = id == X86_INS_SETL || id == X86_INS_SETB || id == X86_INS_SETS, more = id == X86_INS_SETG || id == X86_INS_SETA || id == X86_INS_SETNE; if (z >= 16 && holds(k)) less = id == X86_INS_SETGE || id == X86_INS_SETAE || id == X86_INS_SETNS, more = !less;
            i32 far = (h >> 8 & 3) == 0 ? 1 + (h >> 12 & 63) : 1, off = less ? -far : more ? far : 0; u32 nv = w ? srcv(s) + (va - off - vb) : srcv(s) + (vb + off - va);
            if (conds[k].test) nv = w ? srcv(s) : id == X86_INS_SETE ? srcv(s) & ~vb : srcv(s) | (vb & -vb);
            u32 sm = s->sz >= 4 ? ~0u : ((1u << 8 * s->sz) - 1) << 8 * s->off, v = nv << 8 * (s->sz >= 4 ? 0 : s->off); int q;
            for (q = 0; q < base.n; q++) if (base.ov[q].key == s->key) break;
            if (q == base.n) { if (base.n >= NOV - 1) { done = 0; break; } base.ov[base.n++] = (Ov){s->key, 0, 0}; }
            base.ov[q].val = (base.ov[q].val & ~sm) | (v & sm); base.ov[q].mask |= sm; set++;
        }
        if (done && set && nkids < NKIDS) { kids[nkids] = base; kids[nkids++].prio = 3; }
        base = keep;
    }
}
static int uncov(u32 a) { return a - TEXT_LO < TEXT_HI - TEXT_LO && covrun[a - TEXT_LO] && !cov[a - TEXT_LO]; }
static long double fpval(const cs_x86_op *o, const u32 *r, int isint)
{
    u32 a = effaddr(o, r); touchn(a, 8);
    if (isint) return o->size == 2 ? *(int16_t *)(M + a) : o->size == 8 ? *(int64_t *)(M + a) : *(i32 *)(M + a);
    if (o->size == 4) { float f; memcpy(&f, M + a, 4); return f; } double d; memcpy(&d, M + a, 8); return d;
}
#define FT(i) ft[(ftop - 1 - (i)) & 15]
static void fpush(Tn t) { ftop++; FT(0) = t; }
/* an index that leaves its array in the frame reads what the compiler happened to put there: not a state to compare */
static int oob; static Var *fnv;
static int varat(int o) { for (int i = 0; fnv && i < fnv->n; i++) if (o >= fnv->o[i] && o < fnv->o[i] + fnv->z[i]) return i; return -1; }
static void checkoob(const In *n, const u32 *r)
{
    int f, s;
    if (n->id == X86_INS_FCOM || n->id == X86_INS_FCOMP || n->id == X86_INS_FCOMPP || n->id == X86_INS_FUCOM || n->id == X86_INS_FUCOMP || n->id == X86_INS_FUCOMPP || n->id == X86_INS_FTST) {
        long double x = 0, y = 0; uc_reg_read(UT, UC_X86_REG_ST0, &x);          /* the game compares no NaN; the tree has no word for the outcome */
        if (n->nop && n->op[0].type == X86_OP_MEM) { u32 a = effaddr(&n->op[0], r); touchn(a, 8); if (n->op[0].size == 4) { float q; memcpy(&q, M + a, 4); y = q; } else { double q; memcpy(&q, M + a, 8); y = q; } }
        else uc_reg_read(UT, UC_X86_REG_ST0 + 1, &y);
        if (x != x || y != y) { oob = 1; return; }
    }
    if (n->id == X86_INS_LEA && fnv && n->op[1].mem.base && n->op[1].mem.index) {         /* the address of an element far behind its array */
        const cs_x86_op *o = &n->op[1]; u32 b = r[regno(o->mem.base, &f, &s) & 7], x = r[regno(o->mem.index, &f, &s) & 7] * o->mem.scale, d = (u32)o->mem.disp;
        int fb = isframe(b), v = fb ? varat((int)(b + d - ESP0)) : isframe(x) && o->mem.scale == 1 ? varat((int)(x + d - ESP0)) : -1; i32 e = (i32)(b + x + d - ESP0);
        if (v >= 0 && (e < fnv->o[v] - 64 || e > fnv->o[v] + fnv->z[v] + 64)) { oob = 1; return; }
    }
    for (int i = 0; i < n->nop; i++) {
        const cs_x86_op *o = &n->op[i];
        if (o->type == X86_OP_MEM && n->id != X86_INS_LEA && !o->mem.index && (o->mem.base == X86_REG_ESP || o->mem.base == X86_REG_EBP)) { u32 a = effaddr(o, r); if (a >= argtop && a < ESP0 + 128) plain = a - ESP0; }
        if (o->type == X86_OP_MEM && n->id != X86_INS_LEA && !!o->mem.base + !!o->mem.index == 1) {       /* the same for an array among the globals */
            KV *g = bfind(garr, nA, sizeof *garr, (u32)o->mem.disp); if (g && effaddr(o, r) - g->k >= g->v) { oob = 1; return; }
        }
        if (o->type != X86_OP_MEM || !o->mem.base || !o->mem.index || n->id == X86_INS_LEA) continue;
        u32 b = r[regno(o->mem.base, &f, &s) & 7], x = r[regno(o->mem.index, &f, &s) & 7] * o->mem.scale, d = (u32)o->mem.disp, v0, ea = b + x + d;
        if (isframe(b)) v0 = b + d; else if (isframe(x) && o->mem.scale == 1) v0 = x + d; else continue;
        if (ea - r[4] >= ESP0 - r[4]) { if (ea < argtop && ea >= ESP0 + 4 && v0 >= ESP0 + 4) continue; oob = 1; return; }
        if (!fnv) continue;
        int e = varat((int)(ea - ESP0)), v = varat((int)(v0 - ESP0));
        if (e >= 0 && e == v || e < 0 && v < 0) continue;
        if (e >= 0 && fnv->z[e] > 4 && abs(fnv->o[e] - (int)(v0 - ESP0)) <= 32) continue;
        oob = 1; return;
    }
}
/* the first access of a traced run that no program survives: the cell the pointer or the index came from, and a value that would do */
static struct { int on; u64 key; u32 val, mask; } bad;
static void badaccess(const cs_x86_op *o, const u32 *r)
{
    int f, s; u32 a = effaddr(o, r);
    if (bad.on || o->mem.segment == X86_REG_FS || a >= 0x10000 && a < 0x80000000u) return;
    int b = o->mem.base ? regno(o->mem.base, &f, &s) : -1, x = o->mem.index ? regno(o->mem.index, &f, &s) : -1;
    const Src *best = NULL; int ptr = 0, havep = 0;
    for (int w = 0; w < 2; w++) { int g = w ? x : b; if (g < 0) continue; if (r[g] - 0x10000 < 0x7fff0000u && r[g] > 0x100000) havep = 1; }
    if ((u32)o->mem.disp - IMG_LO < IMG_HI - IMG_LO) havep = 1;
    for (int w = 0; w < 2; w++) {
        int g = w ? x : b; if (g < 0 || !rt[g].n) continue;
        if (r[g] - 0x100000 < 0x7ff00000u && !(rt[g].n > 1)) continue;             /* this one is fine */
        for (int k = 0; k < rt[g].n; k++) { const Src *q = &src[rt[g].s[k]]; if (q->flt) continue;
            if (rt[g].n > 1 && q->sz >= 4 && q->v - 0x100000 < 0x7ff00000u) { havep = 1; continue; }
            if (!best || q->sz > best->sz || q->sz == best->sz && q->v > best->v) best = q; }
    }
    if (!best) { bad.on = -1; return; }
    ptr = !havep && best->sz >= 4;
    u32 m = best->sz >= 4 ? ~0u : ((1u << 8 * best->sz) - 1) << 8 * best->off, h = mix((u32)best->key ^ base.seed, (u32)(best->key >> 32));
    bad.on = 1; bad.key = best->key; bad.mask = m; bad.val = ptr ? ARENA + (h % APAGES) * 4096 : (h % 4) << (best->sz >= 4 ? 0 : 8 * best->off);
}
static void h_code(uc_engine *u, u64 a64, u32 size, void *d)
{
    u32 a = (u32)a64; curpc = a;
    if (chkoob && !side && a - TEXT_LO < TEXT_HI - TEXT_LO && inidx[a - TEXT_LO]) { u32 r[9]; getregs(u, r); checkoob(&in[inidx[a - TEXT_LO] - 1], r); return; }
    if (!tracing || side || a - TEXT_LO >= TEXT_HI - TEXT_LO || !inidx[a - TEXT_LO]) return;
    In *n = &in[inidx[a - TEXT_LO] - 1]; if (n->a != a) return;
    branched(a);
    u32 r[9]; getregs(u, r);
    cs_x86_op *o = n->op; Tn t, q; u32 v0 = 0, v1 = 0; int f, s;
    /* memory operands: what a pointer or an index is made of */
    for (int i = 0; i < n->nop; i++) if (o[i].type == X86_OP_MEM && n->id != X86_INS_LEA) {
        int b = o[i].mem.base ? regno(o[i].mem.base, &f, &s) : -1, x = o[i].mem.index ? regno(o[i].mem.index, &f, &s) : -1;
        badaccess(&o[i], r);
        int glob = (u32)o[i].mem.disp - IMG_LO < IMG_HI - IMG_LO;
        if (b >= 0) pint(&rt[b]); if (x >= 0) pint(&rt[x]);
        if (b >= 0 && b != 4 && rt[b].n == 1 && x < 0) { if (r[b] > 0x10000) learnarr(&src[rt[b].s[0]]); if (o[i].mem.disp >= 8 && !glob && r[b] == src[rt[b].s[0]].v && !src[rt[b].s[0]].via) learnobj(src[rt[b].s[0]].key); }
        if (b >= 0 && b != 4 && rt[b].n == 1) learnk(src[rt[b].s[0]].key, glob || (x >= 0 && r[b] < 0x10000 && r[x] > 0x10000) ? IDX : PTR);
        if (x >= 0 && rt[x].n == 1) learnk(src[rt[x].s[0]].key, o[i].mem.scale == 1 && !glob && r[x] > 0x10000 ? PTR : IDX);
        if (x >= 0 && rt[x].n == 2 && glob) for (int k = 0; k < 2; k++) learnk(src[rt[x].s[k]].key, IDX);
    }
    switch (n->id) {
    case X86_INS_MOV: case X86_INS_MOVZX: case X86_INS_MOVSX: setop(&o[0], r, optaint(&o[1], r, NULL, 0)); if (n->id == X86_INS_MOVZX || n->id == X86_INS_MOVSX) { int k = regno(o[0].reg, &f, &s); if (k >= 0) rt[k] = optaint(&o[1], r, NULL, 0); } break;
    case X86_INS_LEA: t = z0; if (o[1].mem.base && (f = regno(o[1].mem.base, &f, &s)) >= 0) tu(&t, &rt[f]); if (o[1].mem.index && (f = regno(o[1].mem.index, &f, &s)) >= 0) tu(&t, &rt[f]); setop(&o[0], r, t); break;
    case X86_INS_PUSH: t = optaint(&o[0], r, NULL, 0); mtget(r[4] - 4, 1)->t = t; break;
    case X86_INS_POP: { Mt *m = mtget(r[4], 0); setop(&o[0], r, m ? m->t : z0); break; }
    case X86_INS_XCHG: t = optaint(&o[0], r, NULL, 0); q = optaint(&o[1], r, NULL, 0); setop(&o[0], r, q); setop(&o[1], r, t); break;
    case X86_INS_CDQ: rt[2] = rt[0]; break;
    case X86_INS_CMP: case X86_INS_TEST: case X86_INS_SUB: case X86_INS_ADD: case X86_INS_AND: case X86_INS_OR: case X86_INS_XOR: case X86_INS_SBB: case X86_INS_ADC:
    case X86_INS_INC: case X86_INS_DEC: case X86_INS_NEG: case X86_INS_NOT: case X86_INS_SHL: case X86_INS_SHR: case X86_INS_SAR: case X86_INS_IMUL: case X86_INS_ROL: case X86_INS_ROR: {
        t = optaint(&o[0], r, &v0, 0); q = n->nop > 1 ? optaint(&o[1], r, &v1, 0) : z0;
        int same = n->nop > 1 && o[0].type == X86_OP_REG && o[1].type == X86_OP_REG && o[0].reg == o[1].reg;
        if (n->id == X86_INS_TEST && o[0].type == X86_OP_REG && o[0].reg == X86_REG_AH && axfp || n->id == X86_INS_AND && axfp && o[0].type == X86_OP_REG && o[0].reg == X86_REG_AH) { fl.fp = 1; break; }
        int setf = n->id != X86_INS_NOT && n->id != X86_INS_IMUL && n->id != X86_INS_SBB && n->id != X86_INS_ADC;
        if (setf) {
            fl.fp = 0; fl.a = t; fl.b = same ? z0 : q; fl.va = v0; fl.vb = v1; fl.sz = o[0].size; fl.op = 0;
            if (n->id == X86_INS_TEST || n->id == X86_INS_AND || n->id == X86_INS_OR) { if (same) fl.vb = 0; else if (n->id == X86_INS_OR) fl.vb = 0; else fl.op = 1; }
            if (n->id == X86_INS_DEC) fl.vb = 1; if (n->id == X86_INS_INC) fl.vb = ~0u; if (n->id == X86_INS_ADD) fl.vb = -v1;
            if (n->id == X86_INS_NEG || n->id == X86_INS_SHL || n->id == X86_INS_SHR || n->id == X86_INS_SAR) fl.vb = 0, fl.b = z0;
        }
        if (n->id == X86_INS_CMP || n->id == X86_INS_TEST) {
            /* the bound of a switch: every case */
            int nx = inidx[a - TEXT_LO + n->len] - 1;
            if (n->id == X86_INS_CMP && njt && nx >= 0 && in[nx].id == X86_INS_JA && v1 < 256 && o[1].type == X86_OP_IMM && !in[nx].seen && !mending) { in[nx].seen = 1; for (int k = 0; k < t.n && k < 2; k++) for (u32 c = 0; c <= v1; c++) kidi(&src[t.s[k]], srcv(&src[t.s[k]]) + c - (v0 & (o[0].size == 1 ? 0xff : o[0].size == 2 ? 0xffff : ~0u)), 3); }
            break;
        }
        if (n->nop == 3) t = q;
        if (same && (n->id == X86_INS_XOR || n->id == X86_INS_SUB)) t = z0; else if (n->id == X86_INS_SBB && same) t = fl.a; else tu(&t, &q);
        if (n->id == X86_INS_IMUL && n->nop == 1) { tu(&t, &rt[0]); rt[0] = rt[2] = t; break; }
        if (n->id == X86_INS_AND && o[1].type == X86_OP_IMM && !v1) t = z0;
        { int k; if (o[0].type == X86_OP_REG && (k = regno(o[0].reg, &f, &s)) >= 0) rt[k] = t; else setop(&o[0], r, t); }
        break; }
    case X86_INS_MUL: case X86_INS_DIV: case X86_INS_IDIV: t = optaint(&o[0], r, NULL, 0); tu(&t, &rt[0]); rt[0] = rt[2] = t; break;
    case X86_INS_REPNE: break;
    case X86_INS_SCASB: case X86_INS_CMPSB: case X86_INS_CMPSD: case X86_INS_SCASD: case X86_INS_SCASW: {
        int cmps = n->id == X86_INS_CMPSB || n->id == X86_INS_CMPSD, sz = n->id == X86_INS_SCASB || n->id == X86_INS_CMPSB ? 1 : n->id == X86_INS_SCASW ? 2 : 4;
        fl.fp = 0; fl.sz = sz; fl.op = 0; touchn(r[7], 4); fl.b = rdmem(r[7], sz, 0); fl.vb = rd32(r[7]); if (cmps) { touchn(r[6], 4); fl.a = rdmem(r[6], sz, 0); fl.va = rd32(r[6]); } else fl.a = rt[0], fl.va = r[0];
        if (fl.a.n) learnk(src[fl.a.s[0]].key, GEN); break; }
    case X86_INS_MOVSD: case X86_INS_MOVSB: case X86_INS_MOVSW: t = rdmem(r[6], 4, 0); mtget(r[7], 1)->t = t; break;
    case X86_INS_STOSD: case X86_INS_STOSB: case X86_INS_STOSW: mtget(r[7], 1)->t = rt[0]; break;
    case X86_INS_FLD: if (o[0].type == X86_OP_MEM) { u32 m = effaddr(&o[0], r); fpush(o[0].size > 8 ? z0 : rdmem(m, o[0].size, o[0].size == 4 ? 1 : 2)); } else fpush(FT((o[0].reg - X86_REG_ST0) & 7)); break;
    case X86_INS_FILD: fpush(rdmem(effaddr(&o[0], r), o[0].size, 0)); break;
    case X86_INS_FLD1: case X86_INS_FLDZ: case X86_INS_FLDPI: case X86_INS_FLDL2E: case X86_INS_FLDL2T: case X86_INS_FLDLG2: case X86_INS_FLDLN2: fpush(z0); break;
    case X86_INS_FST: case X86_INS_FIST: if (o[0].type == X86_OP_MEM) setop(&o[0], r, FT(0)); else FT((o[0].reg - X86_REG_ST0) & 7) = FT(0); break;
    case X86_INS_FSTP: case X86_INS_FISTP: if (o[0].type == X86_OP_MEM) setop(&o[0], r, FT(0)); else FT((o[0].reg - X86_REG_ST0) & 7) = FT(0); ftop--; break;
    case X86_INS_FXCH: { int i = n->nop ? (o[n->nop - 1].reg - X86_REG_ST0) & 7 : 1; t = FT(0); FT(0) = FT(i); FT(i) = t; break; }
    case X86_INS_FADD: case X86_INS_FSUB: case X86_INS_FSUBR: case X86_INS_FMUL: case X86_INS_FDIV: case X86_INS_FDIVR: case X86_INS_FIADD: case X86_INS_FISUB: case X86_INS_FISUBR: case X86_INS_FIMUL: case X86_INS_FIDIV: case X86_INS_FIDIVR:
        if (n->fpop) goto faddp;
        if (n->nop && o[0].type == X86_OP_MEM) { int ii = n->id == X86_INS_FIADD || n->id == X86_INS_FISUB || n->id == X86_INS_FISUBR || n->id == X86_INS_FIMUL || n->id == X86_INS_FIDIV || n->id == X86_INS_FIDIVR; t = rdmem(effaddr(&o[0], r), o[0].size, ii ? 0 : o[0].size == 4 ? 1 : 2); tu(&FT(0), &t); }
        else if (n->nop == 2) { int i = (o[0].reg - X86_REG_ST0) & 7, j = (o[1].reg - X86_REG_ST0) & 7; t = FT(j); tu(&FT(i), &t); }
        else if (n->nop == 1) { t = FT((o[0].reg - X86_REG_ST0) & 7); tu(&FT(0), &t); }
        break;
    faddp: case X86_INS_FSUBP: case X86_INS_FSUBRP: case X86_INS_FMULP: case X86_INS_FDIVP: case X86_INS_FDIVRP: { int i = n->nop ? (o[0].reg - X86_REG_ST0) & 7 : 1; t = FT(0); tu(&FT(i), &t); ftop--; break; }
    case X86_INS_FCOM: case X86_INS_FCOMP: case X86_INS_FCOMPP: case X86_INS_FUCOM: case X86_INS_FUCOMP: case X86_INS_FUCOMPP: case X86_INS_FICOM: case X86_INS_FICOMP: case X86_INS_FTST: {
        u8 st[16] = {0}; uc_reg_read(u, UC_X86_REG_ST0, st); memcpy(&fpc.fa, st, 10); fpc.a = FT(0); fpc.fb = 0; fpc.b = z0;
        int ii = n->id == X86_INS_FICOM || n->id == X86_INS_FICOMP;
        if (n->nop && o[0].type == X86_OP_MEM) { fpc.fb = fpval(&o[0], r, ii); fpc.b = rdmem(effaddr(&o[0], r), o[0].size, ii ? 0 : o[0].size == 4 ? 1 : 2); }
        else if (n->id != X86_INS_FTST) { int i = n->nop ? (o[n->nop - 1].reg - X86_REG_ST0) & 7 : 1; uc_reg_read(u, UC_X86_REG_ST0 + i, st); memcpy(&fpc.fb, st, 10); fpc.b = FT(i); }
        if (n->id == X86_INS_FCOMP || n->id == X86_INS_FUCOMP || n->id == X86_INS_FICOMP) ftop--; if (n->id == X86_INS_FCOMPP || n->id == X86_INS_FUCOMPP) ftop -= 2;
        break; }
    case X86_INS_FNSTSW: axfp = 1; rt[0] = z0; return;
    case X86_INS_SAHF: fl.fp = 1; break;
    default:
        if (n->isjcc) { pendi = n - in + 1; pend.a = fl.a; pend.b = fl.b; pend.va = fl.va; pend.vb = fl.vb; pend.sz = fl.sz; pend.op = fl.op; pend.fp = fl.fp; pend.fa = fpc.a; pend.fb = fpc.b; pend.xa = fpc.fa; pend.xb = fpc.fb;
            solve(n, uncov(n->tgt) || uncov(a + n->len)); return; }
        if (n->isjmp && n->tgt && n->op[0].type == X86_OP_MEM) {
            int x = regno(o[0].mem.index, &f, &s), T = n->tgt - 1;
            if (x >= 0 && rt[x].n && !n->seen && !mending) { n->seen = 1; for (u32 c = 0; c < jtn[T] && c < 256; c++) if (uncov(rd32(jt[T] + 4 * c))) kidi(&src[rt[x].s[0]], srcv(&src[rt[x].s[0]]) + c - r[x], 3); }
            return;
        }
        if (n->id >= X86_INS_SETAE && n->id <= X86_INS_SETS) { solve(n, 0); t = fl.fp ? fpc.a : fl.a; if (!fl.fp && nconds < 512) { conds[nconds].a = fl.a; conds[nconds].b = fl.b; conds[nconds].va = fl.va; conds[nconds].vb = fl.vb; conds[nconds].sz = fl.sz; conds[nconds].test = fl.op == 1; conds[nconds].id = n->id; t = mksrc(0xc00000000ull | nconds, nconds, 4, 0, 3); nconds++; } if (o[0].type == X86_OP_REG) { int k = regno(o[0].reg, &f, &s); if (k >= 0) rt[k] = t; } }
    }
    if (n->id != X86_INS_FNSTSW && n->nop && o[0].type == X86_OP_REG && regno(o[0].reg, &f, &s) == 0 && n->id != X86_INS_TEST && n->id != X86_INS_CMP) axfp = 0;
}
static void trace_call(Ev *e)
{
    u64 key = K_RET | (u64)(e->siteidx & 0x3fffff) << 8 | MIN(occ[e->siteidx & 4095], 15u) << 4;
    rt[1] = z0; rt[2] = z0; rt[0] = e->fret ? z0 : mksrc(key, gen(key, lkey(key), e->pr->ret.k == 'p' ? PTR : GEN) & (e->target == randva ? 0x7fff : ~0u), e->pr->ret.k == 'i' ? MIN(4, e->pr->ret.sz) : 4, 0, 0); axfp = 0;
    if (e->fret) fpush(mksrc(key | 2, 0, 8, 0, 2));
    for (int i = e->f0; i < e->f1; i++) { Fx *x = &fx[i]; if (x->sz < 4) continue; u32 a = x->frame ? e->d[x->arg] + x->off : x->off; int w = i - e->f0;
        u64 k = K_EFF | (e->siteidx & 0x3ffff) << 12 | MIN(occ[e->siteidx & 4095], 15u) << 4 | (w & 15) | (w >> 4 & 15) << 8; mtget(a, 1)->t = mksrc(k, x->val, 4, 0, 0); }
}
static int trace(const Input *i)
{
    base = *i; nsrc = nconds = 0; mtgen++; ftop = 8; axfp = 0; memset(&fl, 0, sizeof fl); memset(&fpc, 0, sizeof fpc); for (int k = 0; k < 8; k++) rt[k] = z0; memset(ft, 0, sizeof ft);
    if (!held) memset(pins, 0, sizeof pins);
    bad.on = 0; pendi = 0; for (int k = 0; k < nin; k++) streak[k].len = 0;
    tracing = 1; const Proto *pr = &fn->pr;
    for (int k = 0; k < 2; k++) if (pr->cc == 0x80 && !k || pr->cc == 0x70) { cur = i; seed = i->seed; rt[1 + k] = mksrc(K_REG | k, 0, 4, 0, 0); src[rt[1 + k].s[0]].v = 0x100; }
    int r = run(UT, CT, 0, 0, i, 0, BUD(i));
    tracing = 0;
    return r;
}

/* ---------------------------------------------------------------- one function: the campaign */
static int noob, nundefp, nruns, nseeds, npass, nundef, nbud, nsmash, nfault, nmm, nportundef;
static int MAXRUN = 40000, MAXTR = 800, PAIRS = 24; static u64 MAXWORK = 800000000;     /* blocks + memory accesses of one campaign: ends by work, not time, so it repeats exactly */
static Learn flearn[LN]; static OutSz fosz[256]; static int fnosz;       /* what was known when it happened: part of the state */
static MM first; static Input firstin; static int fdiag;
static void covclear(void);
/* give every pointer that would fault an object, one after the other: the state goes on where it would have ended */
static int mend(Input *i)
{
    int n = 0;
    for (; n < 24; n++) {
        mending = 1; trace(i); mending = 0; covclear();
        if (bad.on != 1 || i->n >= NOV - 4) break;
        int k; for (k = 0; k < i->n; k++) if (i->ov[k].key == bad.key) break;
        if (k < i->n && (i->ov[k].val & bad.mask) == bad.val) break;
        if (k == i->n) i->ov[i->n++] = (Ov){bad.key, 0, 0};
        i->ov[k].val = (i->ov[k].val & ~bad.mask) | bad.val; i->ov[k].mask |= bad.mask;
    }
    return n;
}
/* a state that runs until its budget is gone: the jumps that go one way to the very end, the most frequent first, are turned where that began, one
   loop after the other (a list of garbage has no end of its own) */
static int nunl;
static int turned(Input *i, const Src *s, u32 nv)
{
    u32 m = s->sz >= 4 ? ~0u : ((1u << 8 * s->sz) - 1) << 8 * s->off, v = nv << 8 * (s->sz >= 4 ? 0 : s->off); int k;
    for (k = 0; k < i->n; k++) if (i->ov[k].key == s->key) break;
    if (k == i->n) { if (i->n >= NOV - 4) return 0; i->ov[i->n++] = (Ov){s->key, 0, 0}; } else if ((i->ov[k].mask & m) == m && (i->ov[k].val & m) == (v & m)) return 0;
    i->ov[k].val = (i->ov[k].val & ~m) | (v & m); i->ov[k].mask |= m; return 1;
}
static int unloop(Input *i)
{
    int steps = 0, r;
    mending = 1; r = trace(i); covclear();
    for (; r == ST_BUDGET && steps < 40 && nunl < 4000; steps++) {
        struct { int k; u32 at, len; Tn a, b; u32 va, vb; u8 sz, op; Src src[10]; } c[8]; int nc = 0;
        for (int k = 0; k < nin; k++) if (streak[k].len > 7 && !streak[k].fp && streak[k].a.n + streak[k].b.n) {
            int full = nc == 8, p = full ? 7 : nc++; if (full && c[7].len >= streak[k].len) continue;
            while (p > 0 && c[p - 1].len < streak[k].len) { if (p < 8) c[p] = c[p - 1]; p--; }
            c[p].k = k; c[p].at = streak[k].at; c[p].len = streak[k].len; c[p].a = streak[k].a; c[p].b = streak[k].b; c[p].va = streak[k].va; c[p].vb = streak[k].vb; c[p].sz = streak[k].sz; c[p].op = streak[k].op;
            for (int z = 0; z < c[p].a.n; z++) c[p].src[z] = src[c[p].a.s[z]]; for (int z = 0; z < c[p].b.n; z++) c[p].src[5 + z] = src[c[p].b.s[z]];
        }
        if (getenv("LS_UNLOOP")) { fprintf(stderr, "unloop %d:", steps); for (int x = 0; x < nc; x++) fprintf(stderr, " %x x%u from %u (%x, %x)", in[c[x].k].a, c[x].len, c[x].at, c[x].va, c[x].vb); fprintf(stderr, "\n"); }        /* debugging */
        int moved = 0;
        for (int x = 0; x < nc && !moved; x++) {
            u32 m = c[x].sz >= 4 || !c[x].sz ? ~0u : (1u << 8 * c[x].sz) - 1, a = c[x].va & m, b = c[x].vb & m;
            for (int w = 0; w < 2 && !moved; w++) for (int z = 0; z < (w ? c[x].b.n : c[x].a.n) && z < 3 && !moved; z++) {
                const Src *s = &c[x].src[5 * w + z]; if (s->flt) continue;
                u32 v = srcv(s), y = w ? a : b, d = y - (w ? b : a), step = a - 0x100000 < 0x7ff00000u && b - 0x100000 < 0x7ff00000u && !((a | b) & 3) ? 4 : 1, nv[4] = {v + d, v + d + step, v + d - step, 0};
                if (c[x].op == 1) nv[0] = v & ~y, nv[1] = v | y, nv[2] = v ^ y;
                for (int q = 0; q < 4 && !moved && nunl < 4000; q++) {
                    Input t = *i; if (!turned(&t, s, nv[q])) continue;
                    nunl++; r = trace(&t); covclear();
                    if (r != ST_BUDGET || streak[c[x].k].len && streak[c[x].k].at > c[x].at) *i = t, moved = 1;
                }
            }
        }
        if (!moved) break;
    }
    mending = 0;
    return steps && r != ST_BUDGET;
}
/* what kid b changed in the state both come from, on top of kid a: two conditions that hold only together (a < n && b >= n) */
static void both(Input *a, const Input *b, const Input *from)
{
    for (int i = 0; i < b->n; i++) {
        int k; for (k = 0; k < from->n; k++) if (from->ov[k].key == b->ov[i].key) break;
        u32 m = k == from->n ? b->ov[i].mask : (b->ov[i].val ^ from->ov[k].val) | (b->ov[i].mask ^ from->ov[k].mask); if (!m) continue;
        for (k = 0; k < a->n; k++) if (a->ov[k].key == b->ov[i].key) break;
        if (k == a->n) { if (a->n >= NOV) return; a->ov[a->n++] = (Ov){b->ov[i].key, 0, 0}; }
        a->ov[k].val = (a->ov[k].val & ~m) | (b->ov[i].val & m); a->ov[k].mask |= m;
    }
}
typedef struct { Input i; int traced, endless; Pin *pins; } Q; static Q *q; static int nq;
static Pin *keepp[400]; static int nkeep;
static u32 pcs[2][20];

static int covmerge(int commit)      /* blocks this run reached; commit: into the campaign's */
{
    int n = 0;
    for (int i = 0; i < nblkS; i++) { u32 o = blk[i] - TEXT_LO; if (covrun[o] == 2) { if (!cov[o]) { n++; if (commit) cov[o] = 1, ncov++; } covrun[o] = 1; } }
    return n;
}
static void covclear(void) { for (int i = 0; i < nblkS; i++) if (covrun[blk[i] - TEXT_LO] == 2) covrun[blk[i] - TEXT_LO] = 1; }
static int bend[20000]; static u8 nfront[20000];        /* per block: the conditional jump at its end + 1; how many states were taken up for it in this round */
#define NFRONT 6
static int fresh, endless;           /* blocks any state came to, proven or not: one that ends in a fault, in an endless loop or in garbage may stand in front of new code all the same */
static void explored(void)
{
    fresh = 0;
    for (int i = 0; i < nblkS; i++) {
        u32 o = blk[i] - TEXT_LO; if (covrun[o] != 2) continue;
        if (!(covx[o] & 1)) covx[o] |= 3, fresh = 1;
        if (bend[i] && nfront[i] < NFRONT) { In *n = &in[bend[i] - 1]; if (!((cov[n->tgt - TEXT_LO] || !infn(n->tgt)) && cov[n->a + n->len - TEXT_LO])) nfront[i]++, fresh = 1; }        /* a jump one side of which nobody has seen: a few states that come here, not the first alone */
    }
}
static int saywhy;                   /* debugging (LS_AT): why a state that comes there is not judged */
static int judge(const Input *i, int r, int *newcov)
{
    MM keep = mm; int retonly = mm.kind == MM_RET;       /* everything else agrees: may the result carry what lay above a narrow argument? */
    /* does retail itself depend on what nobody defined?  run it again with other garbage and leave out what changes */
    run(UF, CF, 0, 0, i, 0, BUD(i)); covclear(); marked = stray = 0; argsalt = retonly;
    int d = run(UF, CF, 0, 2, i, 0x51a7, 2 * BUD(i)); argsalt = 0;
    if (d == ST_MM || d == ST_SMASH || r == ST_OK && d != ST_OK) { if (saywhy) fprintf(stderr, "undefined: port: %s; retail with other garbage: %s\n", keep.txt, mm.kind ? mm.txt : "ends otherwise"); nundef++; return 0; }
    /* a byte may agree by chance, and a branch may go the same way by chance */
    static const u32 salts[] = {0x9c3b, 0x2d17, 0x7e55, 0x4a01, 0x1b6f, 0x63c9, 0x3f92, 0x5503, 0xa1c8, 0xe07d};
    argsalt = retonly;
    for (int k = 0; k < 10; k++) { d = run(UF, CF, 0, 2, i, salts[k], 2 * BUD(i)); if (d == ST_MM || d == ST_SMASH || r == ST_OK && d != ST_OK) { argsalt = 0; nundef++; return 0; } }
    argsalt = 0;
    if (stray) { nundef++; return 0; }
    if (marked) {
        int c = run(UF, CF, 1, 1, i, 0, 100000);
        if (c == ST_OK) { npass++; nundefp++; covclear(); run(UF, CF, 0, 0, i, 0, BUD(i)); *newcov = covmerge(1); return 1; }
        if (r != ST_OK && (mm.kind == MM_EXTRA || mm.kind == MM_MISSING || mm.kind == MM_RET || mm.kind == MM_RETMEM || mm.ev >= nev)) mm.kind = 0;   /* past the end of the log */
        if (mm.kind) keep = mm; else { nundef++; return 0; }
    }
    chkoob = 1; oob = 0; run(UT, CT, 0, 0, i, 0, BUD(i) + 2000); chkoob = 0;
    if (oob) { nundef++; noob++; return 0; }
    if (!nosoft) {                   /* does it need the bytes a callee was only guessed to write? */
        usedsoft = 0; run(UF, CF, 0, 0, i, 0, BUD(i));
        if (usedsoft) {
            nosoft = 1; int r2 = run(UF, CF, 0, 0, i, 0, BUD(i)), v, c2 = run(UF, CF, 1, 1, i, 0, 100000);
            if (r2 == ST_OK && c2 == ST_OK) { npass++; covclear(); run(UF, CF, 0, 0, i, 0, BUD(i)); *newcov = covmerge(1); nosoft = 0; return 1; }       /* the guess was wrong, not the port */
            if (!mm.kind || r2 != ST_OK && (mm.kind == MM_EXTRA || mm.kind == MM_MISSING || mm.kind == MM_RET || mm.kind == MM_RETMEM || mm.ev >= nev)) nundef++, v = 0; else v = judge(i, r2, newcov);
            nosoft = 0; return v;
        }
    }
    int pu;
    { Input t = *i; run(UF, CF, 1, 1, &t, 0x51a7, 100000); pu = mm.kind != keep.kind || mm.ev != keep.ev || mm.p != keep.p; }
    if (pu) nportundef++;
    nmm++;
    if (!first.kind || (first.kind == MM_UNINIT && keep.kind != MM_UNINIT)) { first = keep; firstin = *i; fdiag = pu; memcpy(flearn, learn[0], sizeof flearn); memcpy(fosz, osz[0], sizeof fosz); fnosz = nosz[0]; memcpy(fpins, pins, sizeof pins); }
    return -1;
}
static int relearn(void)             /* more is known about the size of what callees fill than this state was made with */
{
    int n = 0;
    for (int i = 0; i < nosz[1]; i++) { int k; for (k = 0; k < nosz[0]; k++) if (osz[0][k].key == osz[1][i].key) break; if (k == nosz[0]) { osz[0][nosz[0]++] = osz[1][i]; n++; } else if (osz[0][k].sz < osz[1][i].sz) osz[0][k].sz = osz[1][i].sz, n++; }
    return n;
}
/* 1 = pass, 0 = nothing learnt, -1 = mismatch */
static int one(const Input *i, int *newcov)
{
    *newcov = 0; nruns++;
    covclear();
    int r = run(UF, CF, 0, 0, i, 0, BUD(i));
    explored(); endless = r == ST_BUDGET;
    static u32 at; static int asked; if (!asked) asked = 1, at = getenv("LS_AT") ? strtoul(getenv("LS_AT"), 0, 16) : 0;      /* debugging: how do the states end that come to this block? */
    saywhy = at && covrun[at - TEXT_LO] == 2;
    if (saywhy) fprintf(stderr, "%x: %s %s at %x after %d events, %d overrides\n", at, r == ST_UNSUP ? unsup : "", r == ST_OK ? "returns" : r == ST_FAULT ? "fault" : r == ST_WILD ? "wild write" : r == ST_BUDGET ? "endless" : r == ST_SMASH ? "frame smashed" : r == ST_LOG ? "log full" : r == ST_UNSUP ? "registers" : "prototype", r == ST_FAULT || r == ST_WILD ? out.eax : 0, nev, i->n);
    if (at && covrun[at - TEXT_LO] == 2 && r != ST_OK && getenv("LS_AT_LOG")) { verbose = 2; run(UT, CT, 0, 0, i, 0, BUD(i)); fflush(stdout); exit(0); }
    if (r == ST_UNSUP) {
        if (nev && ev[nev - 1].isret) { nsmash++; return 0; }        /* an index gone too far, or an invented write, has hit the saved registers.  (No state without it: unsupported, and says so) */
        return -2;
    }
    if (r == ST_PROTO) {
        mm.kind = 0;
        if (protoat < 0x10000) { chkoob = 1; plain = 0; run(UT, CT, 0, 0, i, 0, BUD(i) + 2000); chkoob = 0; if (!plain) { nsmash++; return 0; } protoat = plain; }      /* an array index gone too far is no argument */
        if (protoat > 0x10000) setmm(MM_PROTO, 0, 0, protoat - ESP0 - 4, fn->pr.pop, "retail pops %d bytes, its prototype %d", protoat - ESP0 - 4, fn->pr.pop);
        else setmm(MM_PROTO, 0, protoat, 0, 0, "retail uses argument bytes at +%d, its prototype ends at +%d", protoat - 4, argtop - ESP0 - 4);
        if (!first.kind) { first = mm; firstin = *i; memcpy(flearn, learn[0], sizeof flearn); fnosz = 0; }
        nmm++; return -1;
    }
    if (r == ST_SMASH || r == ST_LOG) { nsmash++; return 0; }
    if (r == ST_BUDGET) {            /* both must be busy: compare what came before */
        nbud++;
        int c = run(UF, CF, 1, 1, i, 0, 15 * BUD(i));
        if (c == ST_MM && mm.kind != MM_EXTRA && mm.kind != MM_RET && mm.kind != MM_MISSING && mm.ev < nev) goto bad;
        return 0;
    }
    if (r == ST_FAULT || r == ST_WILD) {
        nfault++; int k = nev; u32 fkind = out.fk; Ev *e = &ev[nev]; memset(e, 0, sizeof *e); (void)fkind;
        int c = run(UF, CF, 1, 1, i, 0, 15 * BUD(i));
        if (c == ST_FAULT || c == ST_WILD) { if (cmpk >= k) { *newcov = covmerge(1); return 1; } if (mm.kind && mm.ev < k) goto bad; return 0; }
        if (c == ST_MM && mm.kind != MM_EXTRA && mm.kind != MM_MISSING && mm.kind != MM_RETMEM && mm.kind != MM_RET && mm.ev < nev) goto bad;
        return 0;
    }
    {
        int c = run(UF, CF, 1, 1, i, 0, 40 * nblk + 20000);
        if (c == ST_OK) { npass++; *newcov = covmerge(1); return 1; }
        if (c == ST_BUDGET || c == ST_LOG) { mm.kind = 0; setmm(MM_HANG, cmpk, 0, 0, 0, "the port does not return"); }
        else if (c == ST_SMASH) { mm.kind = 0; setmm(MM_FAULT, cmpk, 0, 0, 0, "the port overwrites its caller's frame"); }
        else if (!mm.kind) setmm(MM_FAULT, cmpk, 0, 0, 0, "the port stops (%d)", c);
    }
bad:
    if (relearn()) { nruns--; return one(i, newcov); }        /* retail read what a callee should have filled: now it does */
    return judge(i, r, newcov);
}
/* a state that came to something new and was cut off gets the long budget: texts are put together byte by byte */
static int once(Input *i, int *newcov)
{
    int r = one(i, newcov);
    if (r != 0 || !endless || !fresh || i->lng || i->seed % 8 == 5) return r;
    i->lng = 1; r = one(i, newcov);
    if (endless) i->lng = 0;
    fresh = 1; return r;
}
static void jstr(const char *s) { putchar('"'); for (; *s; s++) if (*s == '"' || *s == '\\') printf("\\%c", *s); else if (*s >= 32) putchar(*s); putchar('"'); }

static void ends(void)
{
    for (int i = 0; i < nblkS; i++) {
        bend[i] = 0; nfront[i] = 0;
        for (int k = inidx[blk[i] - TEXT_LO] - 1; k >= 0;) {
            u32 e = in[k].a + in[k].len;
            if (in[k].isjcc) { bend[i] = k + 1; break; }
            if (in[k].isjmp || in[k].id == X86_INS_RET || !infn(e) || covrun[e - TEXT_LO]) break;
            k = inidx[e - TEXT_LO] - 1;
        }
    }
}
static void campaign(u32 va, int show)
{
    fn = func(va);
    noob = nundefp = nruns = nseeds = npass = nundef = nbud = nsmash = nfault = nmm = nportundef = 0; first.kind = 0; unsup[0] = 0; nunl = nwant = 0; kidgen++; nq = 0; work_ = 0;
    if (!fn) { printf("{\"va\":%u,\"verdict\":\"unsupported\",\"why\":\"not in the database\"}\n", va); fflush(stdout); return; }
    analyse(); ends(); fnv = bfind(V, nV, sizeof *V, va);
    lastvar = 0; if (fnv && fnv->n < 64) { int m = -0x7fffffff; for (int i = 0; i < fnv->n; i++) if (fnv->o[i] < 0 && fnv->o[i] + fnv->z[i] <= 0) m = MAX(m, fnv->o[i] + fnv->z[i]); if (m > -0x7fffffff) lastvar = m; }
    if (!memcmp(M + va, "\x6a\xff\x68", 3) || !memcmp(M + va, "\x64\xa1\0\0\0\0\x6a\xff\x68", 9)) lastvar = MIN(lastvar, -12);        /* the exception record: state, handler, chain */
    memset(learn, 0, sizeof learn); nosz[0] = nosz[1] = 0;
    const char *verdict = NULL; dirty = 0;
again:
    if (!fn->port) { verdict = "unsupported"; snprintf(unsup, sizeof unsup, "no port code"); }
    else if (fn->pr.special) { verdict = "unsupported"; snprintf(unsup, sizeof unsup, "register calling convention"); }
    int ntr = 0, idle = 0;
    for (int g = 0; g < 8 && !verdict && nruns < MAXRUN && work_ < MAXWORK; g++) {
        /* learn from a few states, then freeze what is known about fields while a campaign runs */
        for (int s = 0; s < 6; s++) { Input i = {.seed = g * 1000 + 500 + s}; trace(&i); covclear(); ntr++; }
        for (int s = 0; s < nq && s < 10; s++) { trace(&q[s].i); covclear(); }
        memcpy(learn[0], learn[1], sizeof learn[0]); memcpy(osz[0], osz[1], sizeof osz[0]); nosz[0] = nosz[1];
        for (int i = 0; i < nblkS; i++) covx[blk[i] - TEXT_LO] = covx[blk[i] - TEXT_LO] & 2 | cov[blk[i] - TEXT_LO], nfront[i] = 0;
        held = 0; while (nkeep) free(keepp[--nkeep]);
        nq = 0; nkids = 0; int stale = 0, nc, before = ncov, base0 = nruns, lim = g == 7 ? MAXRUN : nruns + (MAXRUN - nruns) / 2;
        for (int i = 0; i < nin; i++) in[i].seen = in[i].bt = in[i].bw = 0;
        kidgen++;
        int minr = ncov == nblkS ? 60 : 200;
        for (int s = 0; nruns < lim && work_ < MAXWORK && nmm < 4; s++) {
            Input i = {.seed = g << 20 | s}; nseeds++;
            int r = once(&i, &nc);
            if (r == -2) { verdict = "unsupported"; break; }
            stale = nc ? 0 : stale + 1;
            if ((nc || fresh || s < 4) && nq < 400) q[nq++] = (Q){i, 0, endless, 0};
            /* trace what reached something new, run what the trace proposes */
            for (int turn = 0; ntr < MAXTR * (g + 1) && nruns < lim && work_ < MAXWORK && nmm < 4; turn++) {
                int k = -1;          /* the newest first: it stands where new code begins; now and then the oldest */
                if (turn % 4 == 3) { for (int z = 0; z < nq; z++) if (!q[z].traced) { k = z; break; } } else for (int z = nq - 1; z >= 0; z--) if (!q[z].traced) { k = z; break; }
                if (k < 0) break;
                q[k].traced = 1; ntr++; nkids = 0; held = q[k].pins; if (held) memcpy(pins, held, sizeof pins);
                if (q[k].endless && unloop(&q[k].i)) { r = once(&q[k].i, &nc); if (nc) stale = 0; }
                if (mend(&q[k].i)) { r = once(&q[k].i, &nc); if (nc) stale = 0; }
                nkids = 0; trace(&q[k].i); covclear();
                int kn = nkids; if (kn > 1200) kn = 1200;
                Pin *mine = 0; for (u32 z = 1; z <= 10 && !q[k].pins && nkeep < 400 && nruns < lim && work_ < MAXWORK && nmm < 4; z++) { Input c = q[k].i; c.noise = z; r = once(&c, &nc); if (r == -2) { verdict = "unsupported"; break; } if (nc) stale = 0; if ((nc || fresh) && nq < 400) { if (!mine) mine = malloc(sizeof pins), memcpy(mine, pins, sizeof pins), keepp[nkeep++] = mine; q[nq++] = (Q){c, 0, endless, mine}; } }
                int open = 0; for (int z = 0; z < kn; z++) open += kids[z].prio == 3;       /* some branch of this state leads to new code */
                for (int w = 0; w < 2; w++) for (int z = 0; z < kn && nruns < lim && work_ < MAXWORK && nmm < 4; z++) { if ((kids[z].prio >= 2) == w) continue; Input c = kids[z]; r = once(&c, &nc); if (r == -2) { verdict = "unsupported"; break; } if (nc) stale = 0; if ((nc || fresh) && nq < 400) q[nq++] = (Q){c, 0, endless, q[k].pins}; }
                for (int z = 0; z < PAIRS && open && kn > 1 && ncov < nblkS && !verdict && nruns < lim && work_ < MAXWORK && nmm < 4; z++) {
                    u32 h = mix(q[k].i.seed ^ z * 0x9e3779b9u, nruns); Input c = kids[h % kn], b0 = q[k].i;
                    for (int w = 0; w < 1 + (int)(h >> 28 & 1) + (int)(h >> 30 & 1); w++) both(&c, &kids[mix(h, w) % kn], &b0);
                    r = once(&c, &nc); if (nc) stale = 0; if ((nc || fresh) && nq < 400) q[nq++] = (Q){c, 0, endless, q[k].pins};
                }
            }
            if (verdict || s + 1 >= minr && (stale > 80 || ncov == nblkS && nkids == 0 || ncov == nblkS && s > 40)) break;
        }
        idle = ncov == before ? idle + 1 : 0;
        if (nmm >= 4 || ncov == nblkS && g >= 1 || g >= 2 && idle >= 2) break;
        (void)base0;
    }
    if (!verdict && !first.kind && !npass && dirty == 1) { dirty = 2; noob = nundefp = nruns = nseeds = nundef = nbud = nsmash = nfault = 0; work_ = 0; kidgen++; nq = 0; goto again; }
    if (!verdict) verdict = first.kind ? "mismatch" : npass == 0 ? (nundef ? "undefined-data" : "unsupported") : nundef > npass && npass < 40 ? "undefined-data" : "pass";
    if (!unsup[0] && !strcmp(verdict, "unsupported")) snprintf(unsup, sizeof unsup, "no state returned within the budget (budget %d, frame overflow %d)", nbud, nsmash);
    if (first.kind) { memcpy(pins, fpins, sizeof pins); memcpy(learn[0], flearn, sizeof flearn); memcpy(osz[0], fosz, sizeof fosz); nosz[0] = fnosz; }
    if (show && first.kind) {
        verbose = show; run(UT, CT, 0, 0, &firstin, 0, 15 * BUD(&firstin)); verbose = 0; run(UT, CT, 0, 2, &firstin, 0x51a7, 15 * BUD(&firstin)); run(UT, CT, 0, 2, &firstin, 0x9c3b, 15 * BUD(&firstin)); verbose = show; run(UT, CT, 1, 1, &firstin, 0, 15 * BUD(&firstin)); verbose = 0;
        printf("== %s: %s\n", MMN[first.kind], first.txt);
    }
    if (first.kind && strcmp(verdict, "unsupported")) {                /* once more with the program counter of every write */
        run(UT, CT, 0, 0, &firstin, 0, 15 * BUD(&firstin)); run(UT, CT, 0, 2, &firstin, 0x51a7, 15 * BUD(&firstin)); run(UT, CT, 0, 2, &firstin, 0x9c3b, 15 * BUD(&firstin)); run(UT, CT, 1, 1, &firstin, 0, 25 * BUD(&firstin));
        if (mm.kind == first.kind) { first.rpc = mm.rpc; first.ppc = mm.ppc; }
    }
    printf("{\"va\":%u,\"verdict\":\"%s\",\"runs\":%d,\"seeds\":%d,\"pass\":%d,\"undef\":%d,\"undefp\":%d,\"oob\":%d,\"budget\":%d,\"smash\":%d,\"fault\":%d,\"mm\":%d,\"hit\":%d,\"total\":%d", va, verdict, nruns, nseeds, npass, nundef, nundefp, noob, nbud, nsmash, nfault, nmm, ncov, nblkS);
    if (unsup[0] && !strcmp(verdict, "unsupported")) { printf(",\"why\":"); jstr(unsup); }
    if (first.kind) {
        printf(",\"kind\":\"%s\",\"seed\":%u,\"event\":%d,\"portundef\":%d,\"rpc\":%u,\"ppc\":%u,\"text\":", MMN[first.kind], firstin.seed, first.ev, fdiag, first.rpc, first.ppc); jstr(first.txt);
        int i = first.rpc - TEXT_LO < TEXT_HI - TEXT_LO ? inidx[first.rpc - TEXT_LO] - 1 : -1; if (i >= 0) { printf(",\"insn\":"); jstr(in[i].txt); }
    }
    printf(",\"seen\":["); for (int i = 0, c = 0; i < nblkS; i++) if (covx[blk[i] - TEXT_LO] & 2 && !cov[blk[i] - TEXT_LO]) printf("%s%u", c++ ? "," : "", blk[i]); printf("]");       /* a state came here, but none that proves it */
    printf(",\"miss\":["); int c = 0; u32 all = 0;               /* blocks never reached, or without a pass all of them: address, bytes */
    for (int i = 0; i < nblkS; i++) {
        u32 a = blk[i], e = a;
        for (int k = inidx[a - TEXT_LO] - 1; k >= 0;) { e = in[k].a + in[k].len; if (in[k].isjmp || in[k].isjcc || in[k].id == X86_INS_RET || !infn(e) || covrun[e - TEXT_LO]) break; k = inidx[e - TEXT_LO] - 1; }
        all += e - a;
        if (!cov[a - TEXT_LO] || strcmp(verdict, "pass")) printf("%s%u,%u", c++ ? "," : "", a, e - a);
    }
    printf("],\"bytes\":%u}\n", all); fflush(stdout);
}

static void mkengine(uc_engine **u, uc_context **c, int code)
{
    uc_hook h;
    CK(uc_open(UC_ARCH_X86, UC_MODE_32, u));
    CK(uc_ctl_set_tcg_buffer_size(*u, 48 << 20));          /* the default lets translated code grow past 1 GB */
    struct { u32 a; u64 e; int p; } m[] = {{0, IMG_LO, 3}, {IMG_LO, (TEXT_HI + 0xfff) & ~0xfffu, 5}, {(TEXT_HI + 0xfff) & ~0xfffu, PORT_LO, 3}, {PORT_LO, PORT_HI, 7}, {PORT_HI, STUB, 3},
        {STUB, STUB + 0x1000, 5}, {STUB + 0x1000, 1ull << 32, 3}};
    for (int i = 0; i < 7; i++) CK(uc_mem_map_ptr(*u, m[i].a, m[i].e - m[i].a, m[i].p, M + m[i].a));
    /* fs through a descriptor table of our own */
    u64 fl_ = 0x00cf92000000ffffull, cd = 0x00cf9a000000ffffull, fs = 0x0040920000000fffull | (u64)(TEB & 0xffffff) << 16 | (u64)(TEB >> 24) << 56;
    memcpy(M + GDT + 8, &cd, 8); memcpy(M + GDT + 16, &fl_, 8); memcpy(M + GDT + 24, &fs, 8);
    uc_x86_mmr g = {.base = GDT, .limit = 31}; CK(uc_reg_write(*u, UC_X86_REG_GDTR, &g));
    int s = 8, sg[] = {UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_GS}; CK(uc_reg_write(*u, UC_X86_REG_CS, &s));
    s = 16; for (int i = 0; i < 4; i++) CK(uc_reg_write(*u, sg[i], &s));
    s = 24; CK(uc_reg_write(*u, UC_X86_REG_FS, &s));
    u16 cw = 0x27f; CK(uc_reg_write(*u, UC_X86_REG_FPCW, &cw));
    CK(uc_hook_add(*u, &h, UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, h_mem, 0, 1, 0));
    CK(uc_hook_add(*u, &h, UC_HOOK_BLOCK, h_block, 0, 1, 0));
    CK(uc_hook_add(*u, &h, UC_HOOK_MEM_INVALID, h_inv, 0, 1, 0));
    if (code) CK(uc_hook_add(*u, &h, UC_HOOK_CODE, h_code, 0, 1, 0));
    CK(uc_context_alloc(*u, c)); CK(uc_context_save(*u, *c));
}
int main(int argc, char **argv)
{
    /* engine DATADIR PORTIMAGE [show] */
    if (argc < 3) DIE("engine DATADIR PORTIMAGE [show]");
    int show = argc > 3 ? atoi(argv[3]) : 0;
    if (getenv("LS_PAIRS")) PAIRS = atoi(getenv("LS_PAIRS"));
    if (getenv("LS_RUNS")) { MAXRUN = atoi(getenv("LS_RUNS")); if (MAXRUN > 6000) MAXTR = MAXRUN / 50, MAXWORK = 20000ull * MAXRUN; }
    M = mmap(0, 1ull << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    ltag = mmap(0, (1ull << 26) * 4, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (M == MAP_FAILED || ltag == MAP_FAILED) DIE("mmap");
    load(argv[1]);
    char p[600]; snprintf(p, sizeof p, "%s/retail.img", argv[1]); slurp(p, M + IMG_LO, IMG_HI - IMG_LO);
    for (int i = 0; i < npe; i++) M[pecx[i]] = 0x52;
    for (int i = 0; i < nho; i++) M[hopa[i]] = 0x54;
    pristine = malloc(DATA_HI - DATA_LO); memcpy(pristine, M + DATA_LO, DATA_HI - DATA_LO);
    for (int i = 0; i < nI; i++) wr32(I[i].slot, IMPBASE + 16 * i);
    load_port(argv[2]);
    sinit = calloc(STK_SZ, 4); sh = calloc(SHN, sizeof *sh); hs = calloc(SHN, sizeof *hs); mt = calloc(SHN, sizeof *mt);
    inidx = calloc(TEXT_HI - TEXT_LO + 32, sizeof *inidx); cov = calloc(1, TEXT_HI - TEXT_LO + 32); covrun = calloc(1, TEXT_HI - TEXT_LO + 32); covx = calloc(1, TEXT_HI - TEXT_LO + 32);
    streak = calloc(40000, sizeof *streak);
    kids = malloc(NKIDS * sizeof *kids); q = malloc(400 * sizeof *q);
    memcpy(M + STUB, "\xdb\x2d\x40\x10\x7b\x6f\xf4", 7); M[RET] = 0xf4;
    if (cs_open(CS_ARCH_X86, CS_MODE_32, &CS)) DIE("capstone"); cs_option(CS, CS_OPT_DETAIL, CS_OPT_ON);
    mkengine(&UF, &CF, 0); mkengine(&UT, &CT, 1);
    char l[64];
    while (fgets(l, sizeof l, stdin)) {
        campaign(strtoul(l, 0, 16), show);
        long vm, rss = 0; FILE *f = fopen("/proc/self/statm", "r"); if (f) { fscanf(f, "%ld %ld", &vm, &rss); fclose(f); }
        if (rss > (700 << 20) / 4096) return 0;       /* the driver starts a fresh one */
    }
    return 0;
}
