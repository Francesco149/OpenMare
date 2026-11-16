/*
 * x87.h — flag-independent x87 precision primitives for retail-exact float code.
 *
 * Retail (MSVC6) runs with x87 CW 0x027F (53-bit; measured in rhost, every frame). It keeps
 * intermediates in ST0 and rounds ONLY where it spills to memory (fstp m32 / fstp m64); its
 * constants are m32 (or m64) operands; `fild` loads ints exactly; __ftol truncates the unrounded
 * ST0. GCC on x87 matches neither way by default:
 *   -std=c11   (-fexcess-precision=standard): `0.6f` / `0.0001` literals evaluate as long double;
 *              every float assignment / cast / parameter rounds;
 *   -std=gnu11 (=fast, the port's flag since 2026-10-23): literals keep their own value, but float
 *              casts and assignments may NOT round (kept in registers).
 * (Audit: docs/findings/x87-float-semantics.md; tools/analyze/cstd_diff.py lists the functions whose
 * code depends on the flag.)
 *
 * Rule when porting float math: read the retail DISASSEMBLY (`tools/ida/show.py VA --asm`, not the
 * pseudocode) and mirror it:
 *   ST0 chain        → a long double expression
 *   fstp m32 / m64   → spill32() / spill64()  (a volatile round-trip: rounds under any flag)
 *   fmul/fadd m32 K  → a `static const float` K (an object: always the m32 value, never a widened literal)
 *   __ftol           → x87_ftol() of the long double value
 * Code written this way computes the same under c11 and gnu11; at CW 0x027F it is retail's
 * arithmetic. Verify with an rhost shadow hook (tools/rhost/rh_hooks.c).
 * (Same primitives as openrecet's src/x87.h.)
 */
#ifndef OPENMARE_X87_H
#define OPENMARE_X87_H
#include <stdint.h>

/* __ftol (retail 0x639c28): fistp QWORD under a truncating CW, return eax — the LOW dword of the 64-bit
 * truncation. Out of int32 range it wraps mod 2^32 (quirk #106: neither saturation nor 0x80000000);
 * past int64 range / NaN the int64 "indefinite" 0x8000000000000000 gives 0. */
static inline int32_t x87_ftol(long double v) { return (int32_t)(uint32_t)(uint64_t)(int64_t)v; }
static inline float  spill32(long double x) { volatile float  v = (float)x;  return v; }  /* fstp m32 */
static inline double spill64(long double x) { volatile double v = (double)x; return v; }  /* fstp m64 */

/* The x87 control word. Retail's MSVC6 CRT starts every thread at 0x027F (53-bit precision, round to nearest, all
 * exceptions masked) and rhost measured that value every frame; mingw's startup leaves 0x037F (64-bit), so the port
 * sets retail's word itself (WinMain) and re-asserts it each frame — a D3D device created without
 * D3DCREATE_FPU_PRESERVE (or any DLL) may change it under us. */
#define X87_RETAIL_CW 0x027Fu
#if defined(__i386__) || defined(__x86_64__)
static inline uint16_t x87_get_cw(void) { uint16_t cw; __asm__ volatile ("fnstcw %0" : "=m"(cw)); return cw; }
static inline void     x87_set_cw(uint16_t cw) { __asm__ volatile ("fldcw %0" : : "m"(cw)); }
#else
static inline uint16_t x87_get_cw(void) { return X87_RETAIL_CW; }
static inline void     x87_set_cw(uint16_t cw) { (void)cw; }
#endif

#endif
