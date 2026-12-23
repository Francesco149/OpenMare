/* p3rt.h — what the generated port code (tools/port/emit.py) stands on: fixed-width types, retail's calling conventions,
 * the few operations C has no operator for.  No system header: every Windows type the engine uses comes from its own
 * syntax tree (types.gen.h), every import is called through the engine's import slot (globals.h). */
#pragma once
#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>

#define THISCALL __attribute__((thiscall))
#define STDCALL  __attribute__((stdcall))
#define FASTCALL __attribute__((fastcall))
#define CDECL    __attribute__((cdecl))
#define PACKED   __attribute__((packed))
#define FNPTR(name, va)   ((__typeof__(&name))(va))   /* a function's address stored or compared: always its retail address */
#define PORT_MANUAL(va)   /* a hand-written function: emit.py skips this address */

/* four bytes of retail's stack that a battle function reads without having set them: tools/port/fixes.py 0x608f70 */
__attribute__((selectany)) uint8_t p3_battle_stale[4] = { 0 };
__attribute__((selectany)) int32_t p3_battle_deep = 0;
__attribute__((selectany)) int32_t p3_battle_board = 0;      /* battle_unit_wants_boarding was called by: 0 battle_collide, 2 battle_try_boarding */
__attribute__((selectany)) int32_t p3_battle_capture = -1;   /* the slot that battle_unit_will_capture's deepest push lands in, -1: in none */

/* float → integer as a bare `fistp m32` does it (inline assembly of the SGL): to the nearest, ties to even */
static inline int32_t F2IR(long double x)
{
    int32_t r;
    __asm__ volatile("fistpl %0" : "=m"(r) : "t"(x) : "st");
    return r;
}
/* float → integer as MSVC6's __ftol does it: truncate to 64 bits, keep the low part */
static inline int64_t F2I(long double x)
{
    int64_t r;
    uint16_t cw, t;
    __asm__("fnstcw %0" : "=m"(cw));
    t = cw | 0x0c00;
    __asm__ volatile("fldcw %2\n\tfistpll %0\n\tfldcw %3" : "=m"(r) : "t"(x), "m"(t), "m"(cw) : "st");
    return r;
}

/* the same bits read as another type */
static inline float    COERCE_FLOAT(uint32_t v)           { float f; __builtin_memcpy(&f, &v, 4); return f; }
static inline double   COERCE_DOUBLE(uint64_t v)          { double f; __builtin_memcpy(&f, &v, 8); return f; }
static inline uint32_t COERCE_UNSIGNED_INT(float v)       { uint32_t r; __builtin_memcpy(&r, &v, 4); return r; }
static inline int32_t  COERCE_INT(float v)                { int32_t r; __builtin_memcpy(&r, &v, 4); return r; }
static inline uint64_t COERCE_UNSIGNED_INT64(double v)    { uint64_t r; __builtin_memcpy(&r, &v, 8); return r; }
#define F2BITS(x) COERCE_UNSIGNED_INT((float)(x))         /* a float pushed where the callee's prototype says integer */
#define I2BITS(x) COERCE_FLOAT((uint32_t)(x))

/* a narrower value in a wider place (movss / movd into a register): the rest is 0 */
#define BITCAST(T, x)     ({ __typeof__((x)) a_ = (x); T b_; if (sizeof b_ > sizeof a_) __builtin_memset(&b_, 0, sizeof b_); \
                             __builtin_memcpy(&b_, &a_, sizeof b_ < sizeof a_ ? sizeof b_ : sizeof a_); b_; })
static inline void *NtCurrentTeb(void) { void *p; __asm__("movl %%fs:0x18, %0" : "=r"(p)); return p; }

#define __PAIR64__(h, l)  (((uint64_t)(uint32_t)(h) << 32) | (uint32_t)(l))
#define __SPAIR64__(h, l) ((int64_t)__PAIR64__(h, l))
#define __PAIR32__(h, l)  (((uint32_t)(uint16_t)(h) << 16) | (uint16_t)(l))
#define abs32(x)          ({ int32_t a_ = (x); a_ < 0 ? -a_ : a_; })
#define __OFSUB__(a, b)   ({ __typeof__((a)) r_; __builtin_sub_overflow((a), (__typeof__(a))(b), &r_); })
#define __OFADD__(a, b)   ({ __typeof__((a)) r_; __builtin_add_overflow((a), (__typeof__(a))(b), &r_); })
#define __CFADD__(a, b)   ({ uint32_t r_; __builtin_add_overflow((uint32_t)(a), (uint32_t)(b), &r_); })
#define __SETP__(a, b)    (!(__builtin_popcount((uint8_t)((a) - (b))) & 1))   /* the parity flag of a compare (fnstsw; test ah) */
#define X87_SW(c0, c2, c3) ((uint16_t)((c0) << 8 | (c2) << 10 | (c3) << 14))   /* the condition flags where `fnstsw` puts them */
#define VA_START(v, last) __builtin_va_start(*(__builtin_va_list *)&(v), last)
#define VA_ARG(v, T)      __builtin_va_arg(*(__builtin_va_list *)&(v), T)
#define VA_COPY(d, s)     ({ __typeof__(s) s_ = (s); __builtin_va_copy(*(__builtin_va_list *)&(d), *(__builtin_va_list *)&s_); })
#define __ROL4__(v, n)    ({ uint32_t v_ = (v), n_ = (n) & 31; v_ << n_ | v_ >> (-n_ & 31); })
#define __ROR4__(v, n)    ({ uint32_t v_ = (v), n_ = (n) & 31; v_ >> n_ | v_ << (-n_ & 31); })
#define __ROL2__(v, n)    ({ uint16_t v_ = (v); uint32_t n_ = (n) & 15; (uint16_t)(v_ << n_ | v_ >> (-n_ & 15)); })
#define __ROR2__(v, n)    ({ uint16_t v_ = (v); uint32_t n_ = (n) & 15; (uint16_t)(v_ >> n_ | v_ << (-n_ & 15)); })
#define __ROL1__(v, n)    ({ uint8_t v_ = (v); uint32_t n_ = (n) & 7; (uint8_t)(v_ << n_ | v_ >> (-n_ & 7)); })
#define __ROR1__(v, n)    ({ uint8_t v_ = (v); uint32_t n_ = (n) & 7; (uint8_t)(v_ >> n_ | v_ << (-n_ & 7)); })
#define _byteswap_ulong(v) __builtin_bswap32(v)
#define bswap32(v)        __builtin_bswap32(v)
#define abs64(v)          __builtin_llabs(v)
#define __CFSUB__(a, b)   ((uint32_t)(a) < (uint32_t)(b))

/* inline string / block instructions (rep movs, rep stos, repne scas) */
#define P3_memset(d, v, n)   __builtin_memset((void *)(d), (int)(v), (n))
#define P3_qmemcpy(d, s, n)  p3_movs((void *)(d), (const void *)(s), (n))
#define P3_memcpy(d, s, n)   p3_movs((void *)(d), (const void *)(s), (n))
#define P3_strlen(s)         p3_strlen((const char *)(s))
#define P3_strcpy(d, s)      __builtin_strcpy((char *)(d), (const char *)(s))
#define P3_strcat(d, s)      __builtin_strcat((char *)(d), (const char *)(s))
#define P3_strcmp(a, b)      __builtin_strcmp((const char *)(a), (const char *)(b))
#define P3_memcmp(a, b, n)   __builtin_memcmp((const void *)(a), (const void *)(b), (n))
#define P3_memset32(d, v, n) p3_stosd((uint32_t *)(d), (uint32_t)(v), (n))
static inline uint32_t p3_strlen(const char *s)
{
    const char *p = s;
    while (*p) { p++; __asm__ volatile("" ::: "memory"); }      /* (kept a loop: no C library under the port) */
    return (uint32_t)(p - s);
}
static inline void *p3_movs(void *d, const void *s, uint32_t n)      /* forward copy: overlapping runs replicate as `rep movs` does */
{
    uint32_t *a = (uint32_t *)d; const uint32_t *b = (const uint32_t *)s;
    for (uint32_t i = n >> 2; i; i--) { *a++ = *b++; __asm__ volatile("" ::: "memory"); }
    uint8_t *c = (uint8_t *)a; const uint8_t *e = (const uint8_t *)b;
    for (n &= 3; n; n--) { *c++ = *e++; __asm__ volatile("" ::: "memory"); }
    return d;
}
static inline void p3_stosd(uint32_t *d, uint32_t v, uint32_t n) { while (n--) *d++ = v; }

#include "p3simd.h"

/* C++ exceptions (tools/port/rt/eh.c, tools/port/eh.py): a function with objects to destroy or a catch block keeps its frame at retail's offsets, with
 * the registration node Windows walks through in it.  EH_BP = where retail's ebp would point (behind the node) */
struct eh_node { struct eh_node *prev; int32_t (CDECL *on)(void *, void *, void *, void *); volatile int32_t state; };
struct eh_top { void *jump[5]; int32_t block; uint32_t code, flags; int32_t object, thrown; uint32_t spare[2]; };      /* behind the frame of a function that catches */
#define EH_M(T, a) (*(T *)(uintptr_t)(a))
#define EH_BP ((int32_t)(uintptr_t)(eh_n + 1))
#define EH_SHADOW_(va, k, bp) EH_M(int32_t, (bp) + EH_OWN_##va + 4 * (k))      /* a word for the unwind steps alone, behind the frame */
#define EH_SHADOW(va, k) EH_SHADOW_(va, k, EH_BP)
#define EH_ENTER(fr, bp, on_) \
    struct eh_node *const eh_n __attribute__((cleanup(eh_leave))) = (struct eh_node *)((char *)(fr) + (bp)) - 1; eh_enter(eh_n, on_)
static inline void eh_enter(struct eh_node *n, int32_t (CDECL *on)(void *, void *, void *, void *))
{
    n->state = -1; n->on = on;
    __asm__ volatile("movl %%fs:0, %%eax\n\tmovl %%eax, (%0)\n\tmovl %0, %%fs:0" : : "r"(n) : "eax", "memory");
}
static inline void eh_leave(struct eh_node *const *n)
{
    __asm__ volatile("movl %0, %%fs:0" : : "r"((*n)->prev) : "memory");
}
#define EH_LANDED(top) __builtin_setjmp(((struct eh_top *)(uintptr_t)(top))->jump)
int32_t eh_frame(void *rec, void *node, uint32_t info, int32_t (*block)(int32_t at, int32_t ebp), int32_t top);
void eh_again(int32_t top) __attribute__((noreturn));       /* `throw;` in a catch block */
void eh_lost(void) __attribute__((noreturn));
