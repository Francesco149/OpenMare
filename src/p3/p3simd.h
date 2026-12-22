/* p3simd.h — helpers the generated code calls where retail used an instruction C has no operator for: x87 functions, bit tests, interlocked
 * operations, MMX / SSE.  The packed ones work element by element on the decompiler's own unions (types.gen.h): one float operation rounded to
 * float is what the packed instruction does, and the port keeps building with -mno-sse.  rcpps / rsqrtps are approximations defined by the
 * processor's table, so those two execute the instruction itself (through memory: the compiler uses no xmm register here). */
#pragma once

#define P3_X87(name, insn) static inline long double name(long double x) { __asm__(insn : "+t"(x)); return x; }
P3_X87(P3_sin, "fsin")
P3_X87(P3_cos, "fcos")
P3_X87(P3_sqrt, "fsqrt")
P3_X87(P3_fabs, "fabs")
P3_X87(P3_rint, "frndint")

#define _InterlockedIncrement(p)      ((int32_t)__sync_add_and_fetch((volatile int32_t *)(p), 1))
#define _InterlockedDecrement(p)      ((int32_t)__sync_sub_and_fetch((volatile int32_t *)(p), 1))
#define _InterlockedExchange(p, v)    ((int32_t)__atomic_exchange_n((volatile int32_t *)(p), (int32_t)(v), __ATOMIC_SEQ_CST))
#define _InterlockedExchangeAdd(p, v) ((int32_t)__sync_fetch_and_add((volatile int32_t *)(p), (int32_t)(v)))

/* bt / bts on memory: the bit number reaches beyond the first dword */
#define _bittest(p, b)       ({ const int32_t *p_ = (const int32_t *)(p); int32_t b_ = (int32_t)(b); (uint8_t)((uint32_t)p_[b_ >> 5] >> (b_ & 31) & 1); })
#define _bittestandset(p, b) ({ int32_t *p_ = (int32_t *)(p); int32_t b_ = (int32_t)(b); uint8_t r_ = (uint32_t)p_[b_ >> 5] >> (b_ & 31) & 1; \
                                p_[b_ >> 5] |= 1u << (b_ & 31); r_; })

/* an operand as the decompiler writes it: the union, or a plain integer (0, -1LL) in its place */
#define P3_BITS(T, x)   ({ __typeof__(x) x_ = (x); T t_; __builtin_memset(&t_, 0, sizeof t_); \
                           __builtin_memcpy(&t_, &x_, sizeof x_ < sizeof t_ ? sizeof x_ : sizeof t_); t_; })
#define P3_M128(x)      P3_BITS(union __m128, x)
#define P3_U64(x)       P3_BITS(uint64_t, x)
#define P3_M64(v)       ({ union __m64 r_; r_.m64_u64 = (v); r_; })

#define P3_PS2(a, b, expr)    ({ union __m128 a_ = P3_M128(a), b_ = P3_M128(b); for (int i_ = 0; i_ < 4; i_++) expr; a_; })
#define _mm_add_ps(a, b)      P3_PS2(a, b, a_.m128_f32[i_] = a_.m128_f32[i_] + b_.m128_f32[i_])
#define _mm_sub_ps(a, b)      P3_PS2(a, b, a_.m128_f32[i_] = a_.m128_f32[i_] - b_.m128_f32[i_])
#define _mm_mul_ps(a, b)      P3_PS2(a, b, a_.m128_f32[i_] = a_.m128_f32[i_] * b_.m128_f32[i_])
#define _mm_xor_ps(a, b)      P3_PS2(a, b, a_.m128_u32[i_] ^= b_.m128_u32[i_])
#define _mm_and_ps(a, b)      P3_PS2(a, b, a_.m128_u32[i_] &= b_.m128_u32[i_])
#define _mm_andnot_ps(a, b)   P3_PS2(a, b, a_.m128_u32[i_] = ~a_.m128_u32[i_] & b_.m128_u32[i_])
#define _mm_cmplt_ps(a, b)    P3_PS2(a, b, a_.m128_u32[i_] = a_.m128_f32[i_] < b_.m128_f32[i_] ? 0xffffffffu : 0)
#define P3_PICK(a, b, i, j, k, l) ({ union __m128 a_ = P3_M128(a), b_ = P3_M128(b), r_; r_.m128_u32[0] = a_.m128_u32[i]; r_.m128_u32[1] = j; \
                                     r_.m128_u32[2] = k; r_.m128_u32[3] = b_.m128_u32[l]; r_; })
#define _mm_unpacklo_ps(a, b)   P3_PICK(a, b, 0, b_.m128_u32[0], a_.m128_u32[1], 1)
#define _mm_shuffle_ps(a, b, k) P3_PICK(a, b, (k) & 3, a_.m128_u32[(k) >> 2 & 3], b_.m128_u32[(k) >> 4 & 3], (k) >> 6 & 3)
#define P3_PS1(a, insn)       ({ union __m128 a_ = P3_M128(a), r_; __asm__("movups %1, %%xmm0\n\t" insn " %%xmm0, %%xmm0\n\tmovups %%xmm0, %0" : "=m"(r_) : "m"(a_)); r_; })
#define _mm_rcp_ps(a)         P3_PS1(a, "rcpps")
#define _mm_rsqrt_ps(a)       P3_PS1(a, "rsqrtps")
/* cvtpi2ps: two integers into the low half; with one operand the high half is a register nobody set */
#define P3_CVTPI(a, m, ...)   ({ union __m128 a_ = P3_M128(a); int64_t m_ = P3_U64(m); a_.m128_f32[0] = (float)(int32_t)m_; a_.m128_f32[1] = (float)(int32_t)(m_ >> 32); a_; })
#define P3_CVTPI1(m)          P3_CVTPI(0, m)
#define P3_ARG3(a, b, c, ...) c
#define _mm_cvt_pi32ps(...)   P3_ARG3(__VA_ARGS__, P3_CVTPI, P3_CVTPI1)(__VA_ARGS__)

/* MMX: lanes of a 64-bit integer */
#define P3_LANES(name, T, n, expr) static inline uint64_t name(uint64_t a, uint64_t b) { T x[n], y[n], r[n]; uint64_t o; __builtin_memcpy(x, &a, 8); \
    __builtin_memcpy(y, &b, 8); for (int i = 0; i < (n); i++) r[i] = (T)(expr); __builtin_memcpy(&o, r, 8); return o; }
static inline int32_t p3_sat(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
P3_LANES(p3_punpcklbw, uint8_t, 8, i & 1 ? y[i / 2] : x[i / 2])
P3_LANES(p3_punpcklwd, uint16_t, 4, i & 1 ? y[i / 2] : x[i / 2])
P3_LANES(p3_punpckhwd, uint16_t, 4, i & 1 ? y[2 + i / 2] : x[2 + i / 2])
P3_LANES(p3_punpckhdq, uint32_t, 2, i ? y[1] : x[1])
P3_LANES(p3_pmullw, uint16_t, 4, (uint32_t)x[i] * y[i])
P3_LANES(p3_pmulhw, int16_t, 4, ((int32_t)x[i] * y[i]) >> 16)
P3_LANES(p3_paddw, uint16_t, 4, x[i] + y[i])
P3_LANES(p3_psubw, uint16_t, 4, x[i] - y[i])
P3_LANES(p3_psubb, uint8_t, 8, x[i] - y[i])
P3_LANES(p3_paddusb, uint8_t, 8, p3_sat(x[i] + y[i], 0, 255))
P3_LANES(p3_paddusw, uint16_t, 4, p3_sat(x[i] + y[i], 0, 65535))
P3_LANES(p3_pcmpeqd, uint32_t, 2, x[i] == y[i] ? 0xffffffffu : 0)
static inline uint64_t p3_packuswb(uint64_t a, uint64_t b)
{
    uint64_t r = 0;
    for (int i = 0; i < 8; i++)
        r |= (uint64_t)p3_sat((int16_t)((i < 4 ? a : b) >> 16 * (i & 3)), 0, 255) << 8 * i;
    return r;
}
static inline uint64_t p3_psrlw(uint64_t a, uint32_t n)
{
    uint64_t r = 0;
    for (int i = 0; i < 4 && n < 16; i++)
        r |= (uint64_t)((uint16_t)(a >> 16 * i) >> n) << 16 * i;
    return r;
}
static inline uint64_t p3_psraw(uint64_t a, uint32_t n)
{
    uint64_t r = 0;
    for (int i = 0; i < 4; i++)
        r |= (uint64_t)(uint16_t)((int16_t)(a >> 16 * i) >> (n > 15 ? 15 : n)) << 16 * i;
    return r;
}
static inline void p3_maskmovq(uint64_t v, uint64_t m, uint8_t *p)
{
    for (int i = 0; i < 8; i++)
        if (m >> (8 * i + 7) & 1)
            p[i] = (uint8_t)(v >> 8 * i);
}
#define P3_MM2(f, a, b)       P3_M64(f(P3_U64(a), P3_U64(b)))
#define _m_punpcklbw(a, b)    P3_MM2(p3_punpcklbw, a, b)
#define _m_punpcklwd(a, b)    P3_MM2(p3_punpcklwd, a, b)
#define _m_punpckhwd(a, b)    P3_MM2(p3_punpckhwd, a, b)
#define _m_punpckhdq(a, b)    P3_MM2(p3_punpckhdq, a, b)
#define _m_pmullw(a, b)       P3_MM2(p3_pmullw, a, b)
#define _m_pmulhw(a, b)       P3_MM2(p3_pmulhw, a, b)
#define _m_paddw(a, b)        P3_MM2(p3_paddw, a, b)
#define _m_psubw(a, b)        P3_MM2(p3_psubw, a, b)
#define _m_psubb(a, b)        P3_MM2(p3_psubb, a, b)
#define _m_paddusb(a, b)      P3_MM2(p3_paddusb, a, b)
#define _m_paddusw(a, b)      P3_MM2(p3_paddusw, a, b)
#define _m_pcmpeqd(a, b)      P3_MM2(p3_pcmpeqd, a, b)
#define _m_packuswb(a, b)     P3_MM2(p3_packuswb, a, b)
#define _m_psrlwi(a, n)       P3_M64(p3_psrlw(P3_U64(a), (n)))
#define _m_psrawi(a, n)       P3_M64(p3_psraw(P3_U64(a), (n)))
#define _m_psllqi(a, n)       P3_M64((uint32_t)(n) > 63 ? 0 : P3_U64(a) << (n))
#define _m_por(a, b)          P3_M64(P3_U64(a) | P3_U64(b))
#define _m_pand(a, b)         P3_M64(P3_U64(a) & P3_U64(b))
#define _m_pxor(a, b)         P3_M64(P3_U64(a) ^ P3_U64(b))
#define _m_maskmovq(v, m, p)  p3_maskmovq(P3_U64(v), P3_U64(m), (uint8_t *)(p))
#define _mm_cvtsi32_si64(v)   P3_M64((uint32_t)(v))
#define _mm_cvtsi64_si32(m)   ((int32_t)P3_U64(m))
#define _mm_stream_pi(p, m)   ((void)(*(uint64_t *)(p) = P3_U64(m)))
#define _mm_prefetch(p, h)    ((void)(p))
#ifndef __rdtsc
#define __rdtsc()             __builtin_ia32_rdtsc()
#endif
#define __debugbreak()        __asm__ volatile("int3")
#define _mm_sfence()          ((void)0)
#define _m_empty()            ((void)0)
