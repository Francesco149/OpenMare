/* crt.c — the parts of MSVC6's C runtime that no syntax tree gives (assembler with jumps into other functions, __try / __finally), by hand.
 * The exe and each game DLL link their own copy of the same runtime: one body here, a row per copy (crt_rows.inc).
 * What only retail's machine code calls has no place here: __ftol, __alloca_probe, __allshl, __EH_prolog, __CI*. */
#include "../p3rt.h"

PORT_MANUAL(0x63a790)   /* crt_memcpy */
PORT_MANUAL(0x63aec0)   /* crt_memcpy */
PORT_MANUAL(0x5030ec0)   /* crt_memcpy */
PORT_MANUAL(0x5031d90)   /* crt_memcpy */
PORT_MANUAL(0x5107ae0)   /* crt_memcpy */
PORT_MANUAL(0x5107eb0)   /* crt_memcpy */
PORT_MANUAL(0x51552c0)   /* crt_memcpy */
PORT_MANUAL(0x5155690)   /* crt_memcpy */
PORT_MANUAL(0x5182e20)   /* crt_memcpy */
PORT_MANUAL(0x51832a0)   /* crt_memcpy */
PORT_MANUAL(0x5204b10)   /* crt_memcpy */
PORT_MANUAL(0x520c050)   /* crt_memcpy */
PORT_MANUAL(0x63add0)   /* crt_strcpy */
PORT_MANUAL(0x5038ad0)   /* crt_strcpy */
PORT_MANUAL(0x510d480)   /* crt_strcpy */
PORT_MANUAL(0x5155a90)   /* crt_strcpy */
PORT_MANUAL(0x5188ee0)   /* crt_strcpy */
PORT_MANUAL(0x520f870)   /* crt_strcpy */
PORT_MANUAL(0x63ad50)   /* crt_strstr */
PORT_MANUAL(0x503c1b0)   /* crt_strstr */
PORT_MANUAL(0x510c1f0)   /* crt_strstr */
PORT_MANUAL(0x5186ba0)   /* crt_strstr */
PORT_MANUAL(0x5217ac0)   /* crt_strstr */
PORT_MANUAL(0x639e9c)   /* crt_vector_ctor */
PORT_MANUAL(0x5031805)   /* crt_vector_ctor */
PORT_MANUAL(0x639da8)   /* crt_vector_dtor */
PORT_MANUAL(0x5031887)   /* crt_vector_dtor */
PORT_MANUAL(0x515120d)   /* crt_vector_dtor */
PORT_MANUAL(0x63e410)   /* crt_msize_p3 */
PORT_MANUAL(0x50314bc)   /* crt_msize_sgl */
PORT_MANUAL(0x510866c)   /* crt_msize_archiver */
PORT_MANUAL(0x5183d6c)   /* crt_msize_vto */
PORT_MANUAL(0x63e093)   /* crt_threadstartex */
PORT_MANUAL(0x63aac5)   /* crt_purecall */
PORT_MANUAL(0x520f730)   /* crt_terminate_schnell */

/* memcpy and memmove are one routine in this runtime: overlapping blocks are copied as if through a buffer */
void *crt_memcpy(void *d, const void *s, uint32_t n) { return __builtin_memmove(d, s, n); }

char *crt_strcpy(char *d, const char *s)
{
    char *p = d;
    while ((*p++ = *s++)) ;
    return d;
}

char *crt_strstr(const char *s, const char *f)
{
    for (; *f; s++) {
        uint32_t i = 0;
        while (f[i] && s[i] == f[i]) i++;
        if (!f[i]) break;
        if (!s[i]) return 0;
    }
    return (char *)s;
}

/* `vector constructor / destructor iterator`.  Retail destroys what was made when a constructor throws; no constructor of the engine does */
typedef void THISCALL (*xtor_t)(void *);
static inline void crt_vector_ctor(char *p, uint32_t size, int32_t n, xtor_t ctor, xtor_t dtor)
{
    (void)dtor;
    for (int32_t i = 0; i < n; i++, p += size) ctor(p);
}
static inline void crt_vector_dtor(char *p, uint32_t size, int32_t n, xtor_t dtor)
{
    p += size * (uint32_t)n;
    while (--n >= 0) dtor(p -= size);
}

#define AT(T, va) (*(__typeof__(T) *)(va))
typedef void lock_t(int32_t);

/* _msize: the two small-block heaps (version 6: __active_heap 3, version 5: 2), else the system's */
#define MSIZE(m, ACTIVE, LOCK, UNLOCK, FIND6, FIND5, HEAP, HEAPSIZE)                                                           \
    uint32_t crt_msize_##m(char *p)                                                                                           \
    {                                                                                                                         \
        int32_t hit; uint32_t n = 0;                                                                                          \
        if (AT(int32_t, ACTIVE) == 3) {                                                                                       \
            ((lock_t *)LOCK)(9);                                                                                              \
            hit = ((int32_t (*)(void *))FIND6)(p);                                                                            \
            if (hit) n = ((uint32_t *)p)[-1] - 9;                                                                             \
            ((lock_t *)UNLOCK)(9);                                                                                            \
            if (hit) return n;                                                                                                \
        } else if (AT(int32_t, ACTIVE) == 2) {                                                                                \
            int32_t region, page;                                                                                             \
            ((lock_t *)LOCK)(9);                                                                                              \
            uint8_t *units = ((uint8_t *(*)(void *, int32_t *, int32_t *))FIND5)(p, &region, &page);                          \
            if (units) n = *units * 16u;                                                                                      \
            ((lock_t *)UNLOCK)(9);                                                                                            \
            if (units) return n;                                                                                              \
        }                                                                                                                     \
        return AT(uint32_t (STDCALL *)(int32_t, uint32_t, void *), HEAPSIZE)(AT(int32_t, HEAP), 0, p);                         \
    }
MSIZE(p3,  0x6f1a84, 0x641427, 0x641488, 0x640232, 0x640f8d, 0x6f1a80, 0x66a228)
MSIZE(sgl, 0x508adc4, 0x5035e85, 0x5035ee6, 0x50372a1, 0x503841e, 0x508adc0, 0x5050200)
MSIZE(archiver, 0x51225ac, 0x510b313, 0x510b374, 0x510a0b2, 0x510ae0d, 0x51225a8, 0x51160a0)
MSIZE(vto, 0x519f02c, 0x5186796, 0x51867f7, 0x5187887, 0x51885e2, 0x519f028, 0x51920b0)

/* the start of every thread _beginthreadex makes */
void STDCALL crt_threadstartex(uint32_t *ptd)
{
    if (!AT(int32_t (STDCALL *)(uint32_t, void *), 0x66a1cc)(AT(uint32_t, 0x6c8740), ptd)) ((void (*)(int32_t))0x63ca4f)(16);
    ptd[0] = AT(uint32_t (STDCALL *)(void), 0x66a11c)();
    if (AT(uint32_t, 0x6c8374)) AT(void (*)(void), 0x6c8374)();
    ((void (*)(uint32_t))0x63e12f)(((uint32_t (STDCALL *)(uint32_t))ptd[18])(ptd[19]));
}

/* the copies: one symbol per row */
#define COPY_CTOR(va) void STDCALL crt_vector_ctor_##va(char *p, uint32_t size, int32_t n, xtor_t c, xtor_t d) { crt_vector_ctor(p, size, n, c, d); }
#define COPY_DTOR(va) void STDCALL crt_vector_dtor_##va(char *p, uint32_t size, int32_t n, xtor_t d) { crt_vector_dtor(p, size, n, d); }
#define COPY(fn, va) extern __typeof__(fn) fn##_##va __attribute__((alias(#fn)));
COPY(crt_memcpy, 63a790)
COPY(crt_memcpy, 63aec0)
COPY(crt_memcpy, 5030ec0)
COPY(crt_memcpy, 5031d90)
COPY(crt_memcpy, 5107ae0)
COPY(crt_memcpy, 5107eb0)
COPY(crt_memcpy, 51552c0)
COPY(crt_memcpy, 5155690)
COPY(crt_memcpy, 5182e20)
COPY(crt_memcpy, 51832a0)
COPY(crt_memcpy, 5204b10)
COPY(crt_memcpy, 520c050)
COPY(crt_strcpy, 63add0)
COPY(crt_strcpy, 5038ad0)
COPY(crt_strcpy, 510d480)
COPY(crt_strcpy, 5155a90)
COPY(crt_strcpy, 5188ee0)
COPY(crt_strcpy, 520f870)
COPY(crt_strstr, 63ad50)
COPY(crt_strstr, 503c1b0)
COPY(crt_strstr, 510c1f0)
COPY(crt_strstr, 5186ba0)
COPY(crt_strstr, 5217ac0)
COPY_CTOR(639e9c)
COPY_CTOR(5031805)
COPY_DTOR(639da8)
COPY_DTOR(5031887)
COPY_DTOR(515120d)

/* _purecall, in the empty slots of the exe's abstract classes: runtime error R6025 */
void crt_purecall(void) { ((void (*)(int32_t))0x63ca4f)(25); }

/* terminate(): the handler set for this thread, then abort().  Retail's __try around the handler only swallows what goes wrong in it, before the same abort() */
void crt_terminate_schnell(void)
{
    void (*h)(void) = AT(void (*)(void), ((int32_t (*)(void))0x520d240)() + 0x60);
    if (h) h();
    ((void (*)(void))0x5217e70)();
}
