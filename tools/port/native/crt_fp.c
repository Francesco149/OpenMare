// The runtime's floating point part: retail's machine code and manual/crt_fp.c on the same argument, under several control words.  Equal must be: all
// 80 bits of st0, errno, the control word afterwards and the exception flags of the status word; for the integer functions eax and what they write.
// images: p3 sgl archiver aim vto
// ports: crt_fp.c
#include "nrt.h"

typedef union { double d; uint32_t u[2]; uint64_t q; } bits;
static int32_t errno_cell;
static int bad, shown;

static void patch_errno(uint32_t va) { uint8_t *p = (uint8_t *)va; p[0] = 0xb8; *(uint32_t *)(p + 1) = (uint32_t)&errno_cell; p[5] = 0xc3; }

typedef struct { uint8_t st[10]; int32_t err; uint16_t cw, sw; uint32_t eax; } result;

/* calls f with n dwords of arguments; fp: a result in st0; st: the argument goes in in st0 */
static void call(void *f, const uint32_t *arg, int n, int fp, const uint8_t *st, uint16_t cw, result *r)
{
    static uint32_t save_sp, fn; static uint16_t back = 0x27f; static uint8_t st_in[10];
    static uint32_t eax, stk[16]; static uint16_t cwo, swo; static uint8_t sto[10];
    memset(r, 0, sizeof *r);
    fn = (uint32_t)f;
    for (int i = 0; i < 16; i++) stk[i] = i < n ? arg[i] : 0xcdcdcdcdu;
    memset(sto, 0, 10);
    errno_cell = -1;
    if (st) memcpy(st_in, st, 10);
    __asm__ volatile("fninit; fldcw %0" : : "m"(cw));
    if (st) __asm__ volatile("fldt %0" : : "m"(st_in) : "st");
    __asm__ volatile("pusha; mov %%esp, %0; sub $64, %%esp; mov %%esp, %%edi; mov $16, %%ecx; mov %1, %%esi; rep movsl; call *%2; mov %%eax, %3; mov %0, %%esp; popa"
                     : "+m"(save_sp) : "i"(stk), "m"(fn), "m"(eax) : "memory", "cc", "st");
    __asm__ volatile("fnstsw %0; fnstcw %1" : "=m"(swo), "=m"(cwo));
    if (fp) __asm__ volatile("fstpt %0" : "=m"(sto) : : "st");
    __asm__ volatile("fninit; fldcw %0" : : "m"(back));
    memcpy(r->st, sto, 10); r->err = errno_cell; r->cw = cwo; r->sw = swo & 0x383d; r->eax = eax;      /* exceptions (but for "denormal operand": moving a double through st0 or not) and the stack pointer */
}

static uint32_t n_calls;
static void compare(const char *name, uint32_t va, void *port, const uint32_t *arg, int n, int fp, const uint8_t *st, uint16_t cw, int eax_too)
{
    result a, b;
    call((void *)va, arg, n, fp, st, cw, &a);
    call(port, arg, n, fp, st, cw, &b);
    n_calls++;
    if (!eax_too) a.eax = b.eax = 0;
    if (!memcmp(&a, &b, sizeof a)) return;
    bad++;
    if (shown++ < 25) {
        uint32_t *x = (uint32_t *)a.st, *y = (uint32_t *)b.st;
        out("DIFF %s(%x %x) cw=%x: retail %x%x%x errno %d cw %x sw %x eax %x | port %x%x%x errno %d cw %x sw %x eax %x\n", name, arg ? arg[1] : ((uint32_t *)st)[1], arg ? arg[0] : ((uint32_t *)st)[0], cw,
            *(uint16_t *)(a.st + 8), x[1], x[0], a.err, a.cw, a.sw, a.eax, *(uint16_t *)(b.st + 8), y[1], y[0], b.err, b.cw, b.sw, b.eax);
    }
}

#define EACH(X) X(sqrt, 0x63aae4, 0x63aad0) X(acos, 0x63b2c4, 0x63b2b0) X(asin, 0x63c3c4, 0x63c3b0) X(cos, 0x63c264, 0x63c250) X(sin, 0x63c314, 0x63c300) X(log, 0x63c654, 0x63c640)
#define DECL(f, a, b) extern void crt_##f(void); extern void crt_CI##f(void);
EACH(DECL)
extern void crt_fabs(void), crt_floor(void), crt_ceil(void), crt_frnd(void), crt_ctrlfp(void), crt_statfp(void), crt_clrfp(void), crt_set_statfp(void), crt_handle_exc(void), crt_except1(void);
extern void crt_handle_qnan1(void), crt_umatherr(void);
#define COPIES(X) X(6453e7, 64541c, 645432, 6454c4, 645a0c, 6459b0) X(503a25e, 503a293, 503a2d4, 503a366, 503aacd, 503aa71) X(510dcc5, 510dcfa, 510dd10, 510dda2, 510e424, 510e3c8) \
    X(5156078, 51560ad, 51560c3, 5156155, 515684c, 51567f0) X(5189107, 518913c, 5189152, 51891e4, 5189866, 518980a)
#define CDECL6(a, b, c, d, e, f) extern void crt_control87_##a(void), crt_controlfp_##b(void), crt_abstract_cw_##c(void), crt_hw_cw_##d(void), crt_dtold_##e(void), crt_fltout2_##f(void);
COPIES(CDECL6)
extern void crt_statusfp(void), crt_clearfp(void);

static double pick(uint32_t r)
{
    static const uint32_t HI[] = { 0, 0x80000000, 0x7ff00000, 0xfff00000, 0x7ff80000, 0xfff80000, 0x7ff00001, 0xfff40000, 0x3ff00000, 0xbff00000, 0x3fefffff, 0xbfefffff, 0x43e00000, 0xc3e00000,
                                   0x43dfffff, 0x7fefffff, 0xffefffff, 0x00100000, 0x80100000, 0x000fffff, 0x800fffff, 0x3ff921fb, 0x400921fb, 0x401921fb, 0x3fe00000, 0xbfe00000, 1, 0x80000001, 0x43300000, 0x44000000 };
    static const uint32_t LO[] = { 0, 1, 0xffffffff, 0x54442d18, 0x80000000 };
    bits b;
    if (r < 150) { b.u[1] = HI[r / 5]; b.u[0] = LO[r % 5]; return b.d; }
    b.u[0] = rnd(); b.u[1] = rnd();
    switch (rnd_below(6)) {
    case 0: break;                                                              /* any bits */
    case 1: b.u[1] = (b.u[1] & 0x800fffff) | (0x3ff - rnd_below(30)) << 20; break;      /* inside -1..1 */
    case 2: b.u[1] = (b.u[1] & 0x800fffff) | (0x3f8 + rnd_below(80)) << 20; break;      /* up to 2^72 */
    case 3: b.u[1] &= 0x800fffff; break;                                        /* denormal */
    case 4: b.d = (double)(int32_t)b.u[0] / 256.0; break;                       /* what the game has */
    default: b.u[1] = (b.u[1] & 0x800fffff) | (0x3fe + rnd_below(3)) << 20; if (!rnd_below(8)) b.u[0] = 0;
    }
    return b.d;
}

static int oracle(uint32_t rounds, int argc, char **argv)
{
    static const uint16_t CW[] = { 0x27f, 0x37f, 0x07f, 0xa7f, 0x67f, 0xe7f, 0x133f, 0x127f, 0xf7f, 0x23f };
    (void)argc; (void)argv;
    patch_errno(0x63cd28);
    for (uint32_t r = 0; r < rounds && bad < 200; r++) {
        for (uint32_t ci = 0; ci < (r < 150 ? 10u : 1u); ci++) {
            uint16_t cw = CW[r < 150 ? ci : rnd_below(2) ? 0 : rnd_below(10)];
            bits a, b; uint8_t st[10];
            a.d = pick(r); b.d = pick(r + 1);
            /* st0 for the _CI entries: a double, or 11 bits more than one; the infinities and NaNs as retail builds them */
            { uint64_t m = a.q << 11 | (a.q >> 52 & 0x7ff ? 0x8000000000000000ull : 0); uint32_t e = (uint32_t)(a.q >> 52) & 0x7ff, s = a.u[1] >> 16 & 0x8000;
              if (e == 0x7ff) e = 0x7fff; else if (e) { e += 0x3c00; if (rnd() & 1) m |= rnd_below(2048); } else { m = 0; e = 0; }
              memcpy(st, &m, 8); *(uint16_t *)(st + 8) = (uint16_t)(e | s); }
#define TWO(f, va, ci_va) compare(#f, va, crt_##f, a.u, 2, 1, 0, cw, 0); compare("_CI" #f, ci_va, crt_CI##f, 0, 0, 1, st, cw, 0);
            EACH(TWO)
            compare("fabs", 0x63b1f5, crt_fabs, a.u, 2, 1, 0, cw, 0);
            compare("floor", 0x63c70c, crt_floor, a.u, 2, 1, 0, cw, 0);
            compare("ceil", 0x63a5ce, crt_ceil, a.u, 2, 1, 0, cw, 0);
            compare("frnd", 0x641b70, crt_frnd, a.u, 2, 1, 0, cw, 0);
            uint32_t v[10] = { rnd(), rnd_below(2) ? 0xffff : rnd() };
            v[0] |= 0x3f;                                                       /* nothing unmasked: this program has no trap handler */
            compare("ctrlfp", 0x641ce3, crt_ctrlfp, v, 2, 0, 0, cw, 1);
            compare("statfp", 0x641cc6, crt_statfp, 0, 0, 0, st, cw, 1);
            compare("clrfp", 0x641cd4, crt_clrfp, 0, 0, 0, st, cw, 1);
            v[0] = rnd();
            compare("set_statfp", 0x641d06, crt_set_statfp, v, 1, 0, 0, cw, 0);
            { static double res[1]; double r1, r2; uint32_t h[3] = { rnd_below(32), (uint32_t)res, rnd() | 0x3f };
              bits z = b; if (rnd_below(2)) z.u[1] = (z.u[1] & 0x800fffff) | (0x600 - 52 + rnd_below(60)) << 20;                 /* results that underflowed */
              if (h[0] & 1 && z.d != z.d) z.d = 1.0;       /* no overflowed result is a NaN (retail's compare would raise "invalid" too) */
              res[0] = z.d; result p, q;
              call((void *)0x641857, h, 3, 0, 0, cw, &p); r1 = res[0]; res[0] = z.d; call(crt_handle_exc, h, 3, 0, 0, cw, &q); r2 = res[0]; n_calls++;
              if (memcmp(&p, &q, sizeof p) || memcmp(&r1, &r2, 8)) { bad++; if (shown++ < 25) out("DIFF handle_exc %x res %x%x cw %x: eax %x %x sw %x %x\n", h[0], z.u[1], z.u[0], h[2], p.eax, q.eax, p.sw, q.sw); } }
            if (b.d != b.d) b.d = 1.0;
            { static const uint8_t WHAT[] = { 8, 4, 1, 2, 16, 17, 18 };       /* what is left over would go to RaiseException, an import */
              uint32_t x1[7] = { WHAT[rnd_below(7)], 11, a.u[0], a.u[1], b.u[0], b.u[1], 0x27f }; compare("except1", 0x64150c, crt_except1, x1, 7, 1, 0, cw, 0);
              uint32_t x2[4] = { 11, a.u[0], a.u[1], cw }; compare("handle_qnan1", 0x6414b8, crt_handle_qnan1, x2, 4, 1, 0, 0x27f, 0);
              uint32_t x3[9] = { 1 + rnd_below(3), rnd_below(40), a.u[0], a.u[1], b.u[0], b.u[1], a.u[0], a.u[1], cw }; compare("umatherr", 0x641a6e, crt_umatherr, x3, 9, 1, 0, 0x27f, 0); }
            compare("statusfp", 0x503a237, crt_statusfp, 0, 0, 0, st, cw, 1);
            compare("clearfp", 0x503a24a, crt_clearfp, 0, 0, 0, st, cw, 1);
#define MOD(C87, CFP, ABS, HW, DTOLD, FLT)                                                                                        \
            { uint32_t k[2] = { rnd() & ~0x1fu | 0x1f, rnd_below(2) ? 0xfffff : rnd() };                                          \
              compare("control87", 0x##C87, crt_control87_##C87, k, 2, 0, 0, cw, 1);                                               \
              compare("controlfp", 0x##CFP, crt_controlfp_##CFP, k, 2, 0, 0, cw, 1);                                               \
              k[0] = rnd(); compare("abstract_cw", 0x##ABS, crt_abstract_cw_##ABS, k, 1, 0, 0, cw, 1);                             \
              compare("hw_cw", 0x##HW, crt_hw_cw_##HW, k, 1, 0, 0, cw, 1);                                                         \
              static uint8_t o1[64], o2[64]; uint32_t d[4] = { a.u[0], a.u[1], (uint32_t)o1, (uint32_t)(o1 + 20) }, l[2] = { (uint32_t)o1, (uint32_t)a.u }; \
              memset(o1, 0xcd, 64); compare("dtold", 0x##DTOLD, (void *)0x##DTOLD, l, 2, 0, 0, cw, 1); memcpy(o2, o1, 64); memset(o1, 0xcd, 64);         \
              compare("dtold", 0x##DTOLD, crt_dtold_##DTOLD, l, 2, 0, 0, cw, 1);                                                   \
              if (memcmp(o1, o2, 64)) { bad++; if (shown++ < 25) out("DIFF dtold %x%x\n", a.u[1], a.u[0]); }                      \
              memset(o1, 0xcd, 64); result p, q; call((void *)0x##FLT, d, 4, 0, 0, cw, &p); memcpy(o2, o1, 64); memset(o1, 0xcd, 64);                    \
              call(crt_fltout2_##FLT, d, 4, 0, 0, cw, &q); n_calls++;                                                              \
              if (memcmp(o1, o2, 64) || p.eax != q.eax || p.cw != q.cw) { bad++; if (shown++ < 25) out("DIFF fltout2 %x%x\n", a.u[1], a.u[0]); } }
            COPIES(MOD)
        }
    }
    out("crt_fp: %u compares, %d differences\n", n_calls, bad);
    return bad;
}
