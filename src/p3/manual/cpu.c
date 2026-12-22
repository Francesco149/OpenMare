/* cpu.c — what the processor can do, asked by the SGL and by AIM with one function each (the same source).
 * Retail runs cpuid and, when SSE is reported, one SSE addition under an exception handler: an operating system that does not save the SSE registers
 * (Windows 95) made it fault, and the SSE bit was taken back.  Every system the port runs on saves them, so the test is gone. */
#include "../p3rt.h"

PORT_MANUAL(0x502ee40)   /* cpu_features_sgl */
PORT_MANUAL(0x51508c0)   /* cpu_features_aim */

/* the feature bits of cpuid leaf 1, edx: 0x800000 MMX, 0x2000000 SSE */
uint32_t cpu_features_sgl(void)
{
    uint32_t a = 1, b, c, d;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    return d;
}
extern uint32_t cpu_features_aim(void) __attribute__((alias("cpu_features_sgl")));
