/* crt_fp.c — the floating point part of MSVC6's C runtime that no syntax tree gives: functions that hand values over in st0, read the x87 status or
 * set its control word.  The exe holds the mathematics; the control word functions and the first step of printf's %f exist once per module.
 *
 * What a caller sees of retail's mathematics and is kept here:
 *   - results are not rounded to double: st0 carries all 64 bits of an fsin; only a result that went through the error handling was stored as a double;
 *   - the instruction runs under the engine's control word (53 bits, 0x27f) or, for sqrt / asin / acos, under the caller's precision; the caller's comes back;
 *   - an argument that is not a number, or lies outside the domain, sets errno (EDOM 33, ERANGE 34) through __87except. */
#include "../p3rt.h"

PORT_MANUAL(0x63aae4)   /* crt_sqrt */
PORT_MANUAL(0x63aad0)   /* crt_CIsqrt */
PORT_MANUAL(0x63aaed)   /* the body of sqrt, shared by the two entries; likewise below */
PORT_MANUAL(0x63aac5)   /* bytes in front of _CIsqrt: a call to _amsg_exit, never reached */
PORT_MANUAL(0x63b2c4)   /* crt_acos */
PORT_MANUAL(0x63b2b0)   /* crt_CIacos */
PORT_MANUAL(0x63b2cd)
PORT_MANUAL(0x63c3c4)   /* crt_asin */
PORT_MANUAL(0x63c3b0)   /* crt_CIasin */
PORT_MANUAL(0x63c3cd)
PORT_MANUAL(0x63c264)   /* crt_cos */
PORT_MANUAL(0x63c250)   /* crt_CIcos */
PORT_MANUAL(0x63c26d)
PORT_MANUAL(0x63c314)   /* crt_sin */
PORT_MANUAL(0x63c300)   /* crt_CIsin */
PORT_MANUAL(0x63c31d)
PORT_MANUAL(0x63c654)   /* crt_log */
PORT_MANUAL(0x63c640)   /* crt_CIlog */
PORT_MANUAL(0x63c65d)
PORT_MANUAL(0x63b1f5)   /* crt_fabs */
PORT_MANUAL(0x63c70c)   /* crt_floor */
PORT_MANUAL(0x63a5ce)   /* crt_ceil */
PORT_MANUAL(0x641ce3)   /* crt_ctrlfp */
PORT_MANUAL(0x641cc6)   /* crt_statfp */
PORT_MANUAL(0x641cd4)   /* crt_clrfp */
PORT_MANUAL(0x641d06)   /* crt_set_statfp */
PORT_MANUAL(0x641b70)   /* crt_frnd */
PORT_MANUAL(0x6414b8)   /* crt_handle_qnan1 */
PORT_MANUAL(0x64150c)   /* crt_except1 */
PORT_MANUAL(0x641857)   /* crt_handle_exc */
PORT_MANUAL(0x641a6e)   /* crt_umatherr */
PORT_MANUAL(0x645cd9)   /* crt_87except */
PORT_MANUAL(0x6453e7)   /* crt_control87 */
PORT_MANUAL(0x64541c)   /* crt_controlfp */
PORT_MANUAL(0x645432)   /* crt_abstract_cw */
PORT_MANUAL(0x6454c4)   /* crt_hw_cw */
PORT_MANUAL(0x645a0c)   /* crt_dtold */
PORT_MANUAL(0x6459b0)   /* crt_fltout2 */
PORT_MANUAL(0x503a25e)   /* crt_control87 */
PORT_MANUAL(0x503a293)   /* crt_controlfp */
PORT_MANUAL(0x503a2d4)   /* crt_abstract_cw */
PORT_MANUAL(0x503a366)   /* crt_hw_cw */
PORT_MANUAL(0x503aacd)   /* crt_dtold */
PORT_MANUAL(0x503aa71)   /* crt_fltout2 */
PORT_MANUAL(0x510dcc5)   /* crt_control87 */
PORT_MANUAL(0x510dcfa)   /* crt_controlfp */
PORT_MANUAL(0x510dd10)   /* crt_abstract_cw */
PORT_MANUAL(0x510dda2)   /* crt_hw_cw */
PORT_MANUAL(0x510e424)   /* crt_dtold */
PORT_MANUAL(0x510e3c8)   /* crt_fltout2 */
PORT_MANUAL(0x5156078)   /* crt_control87 */
PORT_MANUAL(0x51560ad)   /* crt_controlfp */
PORT_MANUAL(0x51560c3)   /* crt_abstract_cw */
PORT_MANUAL(0x5156155)   /* crt_hw_cw */
PORT_MANUAL(0x515684c)   /* crt_dtold */
PORT_MANUAL(0x51567f0)   /* crt_fltout2 */
PORT_MANUAL(0x5189107)   /* crt_control87 */
PORT_MANUAL(0x518913c)   /* crt_controlfp */
PORT_MANUAL(0x5189152)   /* crt_abstract_cw */
PORT_MANUAL(0x51891e4)   /* crt_hw_cw */
PORT_MANUAL(0x5189866)   /* crt_dtold */
PORT_MANUAL(0x518980a)   /* crt_fltout2 */
PORT_MANUAL(0x5218a60)   /* crt_control87 */
PORT_MANUAL(0x5218ab0)   /* crt_controlfp */
PORT_MANUAL(0x5218b30)   /* crt_abstract_cw */
PORT_MANUAL(0x5218cb0)   /* crt_hw_cw */
PORT_MANUAL(0x503a237)   /* crt_statusfp */
PORT_MANUAL(0x503a24a)   /* crt_clearfp */
PORT_MANUAL(0x641f47)   /* __startOneArgErrorHandling: math_fail() */
PORT_MANUAL(0x641fa5)   /* __load_CW: enter_math() */
PORT_MANUAL(0x641fbc)   /* __convertTOStoQNaN: special_nan() */
PORT_MANUAL(0x641fd5)   /* __fload_withFB: load_arg() */
PORT_MANUAL(0x642018)   /* __checkTOS_withFB: the CI() entries */

#define AT(T, va) (*(__typeof__(T) *)(va))
#define ALL 0xffff                              /* a mask: the whole control word */
#define CW_ENGINE 0x27f                         /* 53 bits, to nearest, nothing raised */
#define HIGH_EXPONENT 0x7ff00000u               /* the exponent in the high dword of a double */
#define HIGH_MANTISSA 0x000fffffu
#define HIGH_QUIET 0x00080000u
#define HIGH_SIGN 0x80000000u

enum { FP_INVALID = 1, FP_ZERODIVIDE = 4, FP_OVERFLOW = 8, FP_UNDERFLOW = 16, FP_INEXACT = 32 };          /* bits of the control and status words */
enum { EX_INEXACT = 16, EX_INVALID = 8, EX_ZERODIVIDE = 4, EX_UNDERFLOW = 2, EX_OVERFLOW = 1 };           /* what the runtime's handlers are told */
enum { M_DOMAIN = 1, M_SING = 2, M_OVERFLOW = 3, M_UNDERFLOW = 4, M_TLOSS = 5, M_QNAN = 7, M_INEXACT = 8 };     /* _exception.type */
enum { OP_SQRT = 5, OP_FLOOR = 11, OP_CEIL = 12, OP_ACOS = 13, OP_ASIN = 14, OP_POW10 = 16, OP_COS = 18, OP_FABS = 21, OP_FMOD = 22, OP_LOG = 26, OP_SIN = 30, OP_POW = 29 };

typedef struct { int32_t type; const char *name; double arg1, arg2, retval; } math_exception;             /* struct _exception of math.h */
typedef union { double d; uint32_t u[2]; uint16_t w[4]; } dbits;

#define g_fast_math     AT(int32_t, 0x6f0100)       /* set: no error handling (always 0 in the game) */
#define g_no_matherr    AT(int32_t, 0x6cb250)       /* not 0 in the game: _matherr is not asked */
#define set_errno       ((int32_t (*)(int32_t))0x641af6)                     /* 1 → EDOM, 2 and 3 → ERANGE */
#define errno_ptr       ((int32_t *(*)(void))0x63cd28)
#define matherr         ((int32_t (*)(math_exception *))0x645cd6)
#define op_name         ((const char *(*)(int32_t))0x641b1e)
#define errcode         ((int32_t (*)(uint32_t))0x641b43)
#define fp_class        ((int32_t (*)(double))0x641bab)                      /* 1 +inf, 2 -inf, 3 quiet NaN, 4 signalling NaN, 0 a number */
#define split_exponent  ((double (*)(double, int32_t *))0x641c05)
#define raise_exc       ((void (*)(uint32_t *, uint32_t *, uint32_t, int32_t, double *, double *))0x6415a4)

/* --- single instructions; volatile, so that they stay in order with the changes of the control word --- */

static inline uint16_t get_cw(void) { uint16_t c; __asm__ volatile("fnstcw %0" : "=m"(c)); return c; }
static inline void set_cw(uint16_t c) { __asm__ volatile("fldcw %0" : : "m"(c)); }
static inline uint16_t get_sw(void) { uint16_t s; __asm__ volatile("fnstsw %0" : "=m"(s)); return s; }
static inline long double load80(const void *p) { long double r; __asm__ volatile("fldt %1" : "=t"(r) : "m"(*(const char (*)[10])p)); return r; }
static inline long double load64(const double *p) { long double r; __asm__ volatile("fldl %1" : "=t"(r) : "m"(*p)); return r; }
static inline void store64(double *p, long double x) { __asm__ volatile("fstpl %0" : "=m"(*p) : "t"(x) : "st"); }
static inline long double fsqrt(long double x) { __asm__ volatile("fsqrt" : "+t"(x)); return x; }
static inline long double fpatan(long double y, long double x) { long double r; __asm__ volatile("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
static inline long double fchs(long double x) { __asm__ volatile("fchs" : "+t"(x)); return x; }
static inline long double fldpi(void) { long double r; __asm__ volatile("fldpi" : "=t"(r)); return r; }
static inline long double ln2_log2(long double x) { long double r; __asm__ volatile("fldln2; fxch; fyl2x" : "=t"(r) : "0"(x)); return r; }
static inline long double cos_of_asin(long double x)     /* sqrt((1 + x) (1 - x)), each step in the caller's precision */
{
    long double r, same;
    __asm__ volatile("fld1; fadd %%st(1), %%st; fld1; fsub %%st(2), %%st; fmulp; fsqrt" : "=t"(r), "=u"(same) : "0"(x));
    return r;
}

/* fsin / fcos; an argument of 2^63 and more is taken modulo 2 pi first (tbyte 0x67d5da) */
#define TRIG(NAME, INSN)                                                                                                                 \
    static inline long double NAME(long double x)                                                                                        \
    {                                                                                                                                    \
        long double r, two_pi;                                                                                                           \
        uint16_t sw;                                                                                                                     \
        __asm__ volatile(INSN "; fnstsw %1" : "=t"(r), "=a"(sw) : "0"(x));                                                               \
        if (!(sw & 0x400)) return r;                                                                                                     \
        two_pi = load80((void *)0x67d5da);                                                                                               \
        __asm__ volatile("1: fprem1; fnstsw %%ax; testb $4, %%ah; jnz 1b; fstp %%st(1); " INSN : "=t"(r) : "0"(r), "u"(two_pi) : "ax", "st(1)", "cc"); \
        return r;                                                                                                                        \
    }
TRIG(fsin, "fsin")
TRIG(fcos, "fcos")

/* --- the control and status words --- */

int32_t crt_ctrlfp(uint32_t value, uint32_t mask)               /* sets the bits of mask, returns the old word */
{
    uint16_t old = get_cw();
    set_cw((uint16_t)((old & ~mask) | (value & mask)));
    return (int16_t)old;
}
int32_t crt_statfp(void) { uint16_t s; __asm__ volatile("fstsw %0" : "=m"(s)); return (int16_t)s; }
int32_t crt_clrfp(void) { uint16_t s; __asm__ volatile("fnstsw %0; fnclex" : "=m"(s)); return (int16_t)s; }

/* raises exceptions by computing something that has them (an unmasked one traps at the fwait) */
void crt_set_statfp(uint32_t flags)
{
    double sink; int32_t isink;
    if (flags & FP_INVALID) __asm__ volatile("fldt 0x6cab70; fistpl %0; fwait" : "=m"(isink) : : "st");                /* 2^1025 as an integer */
    if (flags & FP_OVERFLOW) __asm__ volatile("fldt 0x6cab70; fstpl %0; fwait" : "=m"(sink) : : "st");                /* 2^1025 as a double */
    if (flags & FP_UNDERFLOW) __asm__ volatile("fldt 0x6cab7c; fstpl %0; fwait" : "=m"(sink) : : "st");               /* 2^-4095 as a double */
    if (flags & FP_ZERODIVIDE) __asm__ volatile("fldz; fld1; fdivp; fstp %%st(0); fwait" : : : "st", "st(1)");
    if (flags & FP_INEXACT) __asm__ volatile("fldpi; fstpl %0; fwait" : "=m"(sink) : : "st");
}

/* _control87's own bits: exceptions masked (_EM_), rounding (_RC_), precision (_PC_), infinity (_IC_) */
static const struct { uint16_t mask, hw; uint32_t abstract; } CW_FIELDS[] = {
    { 0x001, 0x001, 0x10 }, { 0x004, 0x004, 0x08 }, { 0x008, 0x008, 0x04 }, { 0x010, 0x010, 0x02 }, { 0x020, 0x020, 0x01 }, { 0x002, 0x002, 0x80000 },
    { 0xc00, 0x400, 0x100 }, { 0xc00, 0x800, 0x200 }, { 0xc00, 0xc00, 0x300 },
    { 0x300, 0x000, 0x20000 }, { 0x300, 0x200, 0x10000 },                    /* 24 and 53 bits; 64 is 0 */
    { 0x1000, 0x1000, 0x40000 },
};
static const struct { uint32_t mask, abstract; uint16_t hw; } HW_FIELDS[] = {
    { 0x10, 0x10, 0x001 }, { 0x08, 0x08, 0x004 }, { 0x04, 0x04, 0x008 }, { 0x02, 0x02, 0x010 }, { 0x01, 0x01, 0x020 }, { 0x80000, 0x80000, 0x002 },
    { 0x300, 0x100, 0x400 }, { 0x300, 0x200, 0x800 }, { 0x300, 0x300, 0xc00 },
    { 0x30000, 0x00000, 0x300 }, { 0x30000, 0x10000, 0x200 },
    { 0x40000, 0x40000, 0x1000 },
};
#define N_OF(a) (sizeof(a) / sizeof *(a))
uint32_t crt_abstract_cw(uint32_t hw)
{
    uint32_t r = 0;
    for (uint32_t i = 0; i < N_OF(CW_FIELDS); i++) if ((hw & CW_FIELDS[i].mask) == CW_FIELDS[i].hw) r |= CW_FIELDS[i].abstract;
    return r;
}
uint32_t crt_hw_cw(uint32_t abstract)
{
    uint32_t r = 0;
    for (uint32_t i = 0; i < N_OF(HW_FIELDS); i++) if ((abstract & HW_FIELDS[i].mask) == HW_FIELDS[i].abstract) r |= HW_FIELDS[i].hw;
    return r;
}
uint32_t crt_control87(uint32_t value, uint32_t mask)
{
    uint32_t r = (crt_abstract_cw(get_cw()) & ~mask) | (value & mask);
    set_cw((uint16_t)crt_hw_cw(r));
    return r;
}
uint32_t crt_controlfp(uint32_t value, uint32_t mask) { return crt_control87(value, mask & ~0x80000u); }      /* all but the denormal mask */

/* --- error handling --- */

/* does what the hardware would have done with a masked exception: raises its flag and puts the default result in *res.
 * True when nothing is left for a trap handler. */
int32_t crt_handle_exc(uint32_t what, double *res, uint32_t cw)
{
    uint32_t left = what & 31;
    if ((what & EX_INVALID) && (cw & FP_INVALID)) {
        crt_set_statfp(FP_INVALID);
        left &= ~EX_INVALID;
    } else if ((what & EX_ZERODIVIDE) && (cw & FP_ZERODIVIDE)) {
        crt_set_statfp(FP_ZERODIVIDE);
        left &= ~EX_ZERODIVIDE;
    } else if ((what & EX_OVERFLOW) && (cw & FP_OVERFLOW)) {            /* infinity or the largest number, as the rounding says */
        double huge = AT(double, 0x6cab48), largest = AT(double, 0x6cab58);
        int positive = *res > 0.0;
        crt_set_statfp(FP_OVERFLOW);
        switch (cw & 0xc00) {
        case 0x000: *res = positive ? huge : -huge; break;
        case 0x400: *res = positive ? largest : -huge; break;
        case 0x800: *res = positive ? huge : -largest; break;
        default:    *res = positive ? largest : -largest;
        }
        left &= ~EX_OVERFLOW;
    } else if ((what & EX_UNDERFLOW) && (cw & FP_UNDERFLOW)) {          /* the result's exponent is 0x600 too large: make it a denormal */
        int inexact = (what & EX_INEXACT) != 0;
        if (*res < 0.0 || *res > 0.0) {                                 /* (a NaN counts as 0) */
            int32_t e;
            dbits m = { .d = split_exponent(*res, &e) };
            e -= 0x600;
            if (e < -0x432) {
                m.d = 0.0;
                inexact = 1;
            } else {
                int negative = m.d < 0.0;
                m.w[3] = (m.w[3] & 15) | 16;
                for (; e < -0x3fd; e++) {
                    if (m.u[0] & 1) inexact = 1;
                    m.u[0] = m.u[0] >> 1 | m.u[1] << 31;
                    m.u[1] >>= 1;
                }
                if (negative) m.d = -m.d;
            }
            *res = m.d;
        } else inexact = 1;
        if (inexact) crt_set_statfp(FP_UNDERFLOW);
        left &= ~EX_UNDERFLOW;
    }
    if ((what & EX_INEXACT) && (cw & FP_INEXACT)) {
        crt_set_statfp(FP_INEXACT);
        left &= ~EX_INEXACT;
    }
    return left == 0;
}

double crt_umatherr(int32_t type, int32_t op, double arg1, double arg2, double res, uint32_t cw)
{
    math_exception e = { type, op_name(op), arg1, arg2, res };
    crt_ctrlfp(cw, ALL);
    if (e.name && matherr(&e)) return e.retval;
    set_errno(type);
    return e.retval;
}

/* a quiet NaN goes through, errno = EDOM */
double crt_handle_qnan1(int32_t op, double x, uint32_t cw)
{
    if (!g_no_matherr) return crt_umatherr(M_DOMAIN, op, x, 0.0, x, cw);
    *errno_ptr() = 33;
    crt_ctrlfp(cw, ALL);
    return x;
}

/* the end of a function of one argument that met an exception */
double crt_except1(uint32_t what, int32_t op, double arg, double res, uint32_t cw)
{
    if (!crt_handle_exc(what, &res, cw)) {
        uint32_t record[22];                                            /* _FPIEEE_RECORD */
        record[14] &= ~1u;                                              /* no second operand */
        raise_exc(record, &cw, what, op, &arg, &res);
    }
    int32_t type = errcode(what);
    if (!g_no_matherr && type) return crt_umatherr(type, op, arg, 0.0, res, cw);
    set_errno(type);
    crt_ctrlfp(cw, ALL);
    return res;
}

/* the same for the functions with an x87 instruction of their own: e holds the result and gets the final one */
void crt_87except(int32_t op, math_exception *e, uint16_t *caller_cw)
{
    static const uint8_t WHAT[9] = { 0, EX_INVALID, EX_ZERODIVIDE, EX_OVERFLOW | EX_INEXACT, EX_UNDERFLOW | EX_INEXACT, EX_INVALID, 0, 0, EX_INEXACT };
    uint32_t cw = *caller_cw, what = (uint32_t)e->type < 9 ? WHAT[e->type] : 0;
    if (e->type == M_QNAN) e->type = M_DOMAIN;
    if (what && !crt_handle_exc(what, &e->retval, cw)) {
        uint32_t record[22];
        if (op == OP_POW10 || op == OP_FMOD || op == OP_POW) {          /* two operands */
            __builtin_memcpy(&record[10], &e->arg2, 8);
            record[14] = (record[14] & ~0x1cu) | 3;
        } else record[14] &= ~1u;
        raise_exc(record, &cw, what, op, &e->arg1, &e->retval);
    }
    crt_ctrlfp(cw, ALL);
    if (e->type != M_INEXACT && !g_no_matherr && matherr(e)) return;
    set_errno(e->type);
}

/* --- the mathematics --- */

typedef struct { int32_t op; const char *name; dbits x; uint16_t cw; } math_call;       /* what the error handling must know of a call; cw = the caller's */

static __attribute__((noinline)) long double math_fail(const math_call *c, int32_t type, long double r)
{
    math_exception e;
    if (g_fast_math) {
        if (c->cw != CW_ENGINE) set_cw(c->cw);
        return r;
    }
    e.type = type; e.name = c->name;
    ((dbits *)&e.arg1)->u[0] = c->x.u[0]; ((dbits *)&e.arg1)->u[1] = c->x.u[1];
    e.arg2 = 0.0;
    store64(&e.retval, r);
    uint16_t cw = c->cw;
    crt_87except(c->op, &e, &cw);
    r = load64(&e.retval);
    if (cw != CW_ENGINE) set_cw(cw);
    return r;
}

/* the regular way out: the caller's control word again.  Under any word but the engine's, an inexact result takes the way of the errors: it is
 * rounded to a double there, errno stays */
static inline long double math_exit(const math_call *c, long double r)
{
    if (c->cw == CW_ENGINE) return r;
    if (!g_fast_math && (c->cw & FP_INEXACT) && (get_sw() & FP_INEXACT)) return math_fail(c, M_INEXACT, r);
    set_cw(c->cw);
    return r;
}

static inline int is_special(const dbits *x) { return (x->u[1] & HIGH_EXPONENT) == HIGH_EXPONENT; }       /* infinite or not a number */
static inline int has_mantissa(const dbits *x) { return (x->u[1] & HIGH_MANTISSA) || x->u[0]; }

/* the argument in st0; NaNs are put together by hand, because fld of a signalling double would make it quiet */
static inline long double load_arg(const dbits *x)
{
    if (!is_special(x)) return load64(&x->d);
    struct { uint32_t lo, hi; uint16_t exp; } t = { x->u[0] << 11, x->u[1] << 11 | x->u[0] >> 21 | 0x80000000u, (uint16_t)(x->u[1] >> 16 | 0x7fff) };
    return load80(&t);
}

static long double special_nan(const math_call *c, long double v)       /* quiet: itself; signalling: made quiet, a domain error */
{
    if (c->x.u[1] & HIGH_QUIET) return math_fail(c, M_QNAN, v);
    __asm__ volatile("fadds %1" : "+t"(v) : "m"((const float){ 1.0f }));
    return math_fail(c, M_DOMAIN, v);
}
static long double domain_error(const math_call *c) { return math_fail(c, M_DOMAIN, load80((void *)0x6cab90)); }     /* the default NaN */

/* the precision of the caller, to nearest, nothing raised */
static inline void enter_math(const math_call *c) { if (c->cw != CW_ENGINE) set_cw((c->cw & 0x300) | 0x7f); }
/* 53 bits */
static inline void enter_math53(const math_call *c) { if (c->cw != CW_ENGINE) set_cw(CW_ENGINE); }

/* Each body takes the value as it is in st0 and as a double: the tests look at the double, the instruction works on st0. */

static long double sqrt_body(math_call *c, long double v)
{
    const dbits *x = &c->x;
    if (is_special(x)) {
        if (has_mantissa(x)) return special_nan(c, v);
        return x->u[1] & HIGH_SIGN ? domain_error(c) : math_exit(c, v);
    }
    enter_math(c);
    if (!(x->u[1] & HIGH_SIGN)) return math_exit(c, fsqrt(v));
    if ((x->u[1] & HIGH_EXPONENT) || has_mantissa(x)) return domain_error(c);
    return math_exit(c, v);                                             /* -0 */
}

static long double arc_body(math_call *c, long double v, int is_acos)
{
    const dbits *x = &c->x;
    uint32_t exponent = x->u[1] & HIGH_EXPONENT;
    if (is_special(x)) return has_mantissa(x) ? special_nan(c, v) : domain_error(c);
    enter_math(c);
    if (exponent < 0x3ff00000u) {
        long double other = cos_of_asin(v);
        return math_exit(c, is_acos ? fpatan(other, v) : fpatan(v, other));
    }
    if (exponent > 0x3ff00000u || has_mantissa(x)) return domain_error(c);
    int negative = (x->u[1] & HIGH_SIGN) != 0;                          /* exactly 1 or -1 */
    if (is_acos) return math_exit(c, negative ? fldpi() : 0.0L);
    long double half_pi = load80((void *)0x6cab9a);
    return math_exit(c, negative ? fchs(half_pi) : half_pi);
}

static long double trig_body(math_call *c, long double v, int is_cos)
{
    if (is_special(&c->x)) return has_mantissa(&c->x) ? special_nan(c, v) : domain_error(c);
    enter_math53(c);
    return math_exit(c, is_cos ? fcos(v) : fsin(v));
}

static long double log_body(math_call *c, long double v)
{
    const dbits *x = &c->x;
    if (is_special(x)) {
        if (has_mantissa(x)) return special_nan(c, v);
        return x->u[1] & HIGH_SIGN ? domain_error(c) : math_exit(c, v);
    }
    enter_math53(c);
    if (x->u[1] & HIGH_EXPONENT) {
        if (x->u[1] & HIGH_SIGN) return domain_error(c);
    } else if (!has_mantissa(x)) return math_fail(c, M_SING, load80((void *)0x6caf6a));       /* -infinity */
    return math_exit(c, ln2_log2(v));                                   /* a negative denormal gets here too: a NaN, but no errno */
}

/* two entries each: NAME takes a double on the stack; CI##NAME takes st0 (what the compiler calls for an intrinsic under /Oi-) */
#define MATH(NAME, OP, BODY, ...)                                                                                          \
    long double crt_##NAME(double arg)                                                                                     \
    {                                                                                                                      \
        math_call c = { OP, #NAME, { .u = { ((uint32_t *)&arg)[0], ((uint32_t *)&arg)[1] } }, get_cw() };                   \
        return BODY(&c, load_arg(&c.x), ##__VA_ARGS__);                                                                    \
    }                                                                                                                      \
    static long double NAME##_of_st0(dbits x, long double v)                                                               \
    {                                                                                                                      \
        math_call c = { OP, #NAME, x, get_cw() };                                                                          \
        return BODY(&c, load80(&v), ##__VA_ARGS__);                                                                        \
    }                                                                                                                      \
    __attribute__((naked)) void crt_CI##NAME(void)                                                                         \
    {                                                                                                                      \
        __asm__("subl $20, %%esp; fstl (%%esp); fstpt 8(%%esp); call %P0; addl $20, %%esp; ret" :: "i"(NAME##_of_st0));    \
    }
MATH(sqrt, OP_SQRT, sqrt_body)
MATH(acos, OP_ACOS, arc_body, 1)
MATH(asin, OP_ASIN, arc_body, 0)
MATH(cos, OP_COS, trig_body, 1)
MATH(sin, OP_SIN, trig_body, 0)
MATH(log, OP_LOG, log_body)

double crt_frnd(double x) { double r; __asm__ volatile("fldl %1; frndint; fstpl %0" : "=m"(r) : "m"(x) : "st"); return r; }

double crt_fabs(double x)
{
    dbits b = { .u = { ((uint32_t *)&x)[0], ((uint32_t *)&x)[1] } };
    if (is_special(&b)) {
        uint32_t cw = (uint32_t)crt_ctrlfp(0x133f, ALL);
        switch (fp_class(x)) {
        case 1: crt_ctrlfp(cw, ALL); return x;
        case 2: crt_ctrlfp(cw, ALL); return -x;
        case 3: return crt_handle_qnan1(OP_FABS, x, cw);
        default: return crt_except1(EX_INVALID, OP_FABS, x, x + 1.0, cw);
        }
    }
    b.u[1] &= ~HIGH_SIGN;
    return b.d;
}

/* frndint under a control word that rounds down or up; a caller that wants to hear of inexact results does */
static inline double round_to(double x, int32_t op, uint32_t rounding_cw)
{
    uint32_t cw = (uint32_t)crt_ctrlfp(rounding_cw, ALL);
    if ((((uint16_t *)&x)[3] & 0x7ff0) == 0x7ff0) {
        int32_t k = fp_class(x);
        if (k == 1 || k == 2) { crt_ctrlfp(cw, ALL); return x; }
        if (k == 3) return crt_handle_qnan1(op, x, cw);
        return crt_except1(EX_INVALID, op, x, x + 1.0, cw);
    }
    double r = crt_frnd(x);
    if (r != x && !(cw & FP_INEXACT)) return crt_except1(EX_INEXACT, op, x, r, cw);
    crt_ctrlfp(cw, ALL);
    return r;
}
double crt_floor(double x) { return round_to(x, OP_FLOOR, AT(uint32_t, 0x6c8404)); }
double crt_ceil(double x) { return round_to(x, OP_CEIL, AT(uint32_t, 0x6c8380)); }

/* --- the first step of printf's %e %f %g --- */

typedef struct { uint32_t lo, hi; uint16_t exp; } ld80;                                   /* an 80-bit number in memory */
typedef struct { int32_t sign, point, valid; char *digits; } fltout;                      /* struct _strflt */
typedef struct { int16_t point; int8_t sign, length; char digits[24]; } ten_digits;       /* what $I10_OUTPUT fills in */

ld80 *crt_dtold(ld80 *to, const uint32_t *from)                                           /* double → 80 bits, with integers only */
{
    uint32_t exp = from[1] >> 20 & 0x7ff, lo = from[0], hi = from[1] & HIGH_MANTISSA, one = 0x80000000u;
    if (exp == 0x7ff) exp = 0x7fff;
    else if (exp) exp += 0x3c00;
    else {
        if (!hi && !lo) {                                                                 /* 0 loses its sign */
            to->lo = to->hi = 0; to->exp = 0;
            return to;
        }
        exp = 0x3c01;
        one = 0;
    }
    hi = hi << 11 | lo >> 21 | one;
    lo <<= 11;
    for (; !(hi & 0x80000000u); exp--) {
        hi = hi << 1 | lo >> 31;
        lo <<= 1;
    }
    to->lo = lo; to->hi = hi;
    to->exp = (uint16_t)((from[1] >> 16 & 0x8000) | exp);
    return to;
}

typedef int32_t i10_output_t(ld80 x, int32_t digits, int32_t flags, ten_digits *out);
/* (a macro: gcc 16 makes "unreachable" of a call that passes a struct through a function pointer which inlining turns into a constant) */
#define FLTOUT2(NAME, I10_OUTPUT, STRCPY)                                                                                   \
    fltout *NAME(double x, fltout *out, char *digits)                                                                      \
    {                                                                                                                      \
        ld80 v;                                                                                                            \
        ten_digits t;                                                                                                      \
        crt_dtold(&v, (const uint32_t *)&x);                                                                               \
        out->valid = ((i10_output_t *)I10_OUTPUT)(v, 17, 0, &t);                                                            \
        out->sign = t.sign;                                                                                                \
        out->point = t.point;                                                                                              \
        ((char *(*)(char *, const char *))STRCPY)(digits, t.digits);                                                       \
        out->digits = digits;                                                                                              \
        return out;                                                                                                        \
    }

/* --- the copies --- */

#define COPY(fn, va) extern __typeof__(fn) fn##_##va __attribute__((alias(#fn)));
/* module: _control87, _controlfp, __abstract_cw, __hw_cw, __dtold, __fltout2, $I10_OUTPUT, strcpy */
#define MODULE(C87, CFP, ABS, HW, DTOLD, FLT, I10, CPY)                                                                    \
    COPY(crt_control87, C87) COPY(crt_controlfp, CFP) COPY(crt_abstract_cw, ABS) COPY(crt_hw_cw, HW) COPY(crt_dtold, DTOLD) \
    FLTOUT2(crt_fltout2_##FLT, 0x##I10, 0x##CPY)
MODULE(6453e7, 64541c, 645432, 6454c4, 645a0c, 6459b0, 648653, 63add0)
MODULE(503a25e, 503a293, 503a2d4, 503a366, 503aacd, 503aa71, 503e428, 5038ad0)
MODULE(510dcc5, 510dcfa, 510dd10, 510dda2, 510e424, 510e3c8, 510f007, 510d480)
MODULE(5156078, 51560ad, 51560c3, 5156155, 515684c, 51567f0, 51574d4, 5155a90)
MODULE(5189107, 518913c, 5189152, 51891e4, 5189866, 518980a, 518aac6, 5188ee0)
/* SchnellTransfer (a debug runtime): only what touches the control word; the rest has good trees */
COPY(crt_control87, 5218a60) COPY(crt_controlfp, 5218ab0) COPY(crt_abstract_cw, 5218b30) COPY(crt_hw_cw, 5218cb0)

/* the SGL alone: the status word in _control87's bits (its __abstract_sw needs no hand) */
#define abstract_sw ((uint32_t (*)(uint32_t))0x503a3ef)
uint32_t crt_statusfp(void) { return abstract_sw((uint32_t)crt_statfp()); }
uint32_t crt_clearfp(void) { return abstract_sw((uint32_t)crt_clrfp()); }
