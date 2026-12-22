/* nrt.h — what a native oracle (tools/port/native.py) stands on: a 32-bit Linux program without a C library that maps retail's own images at the
 * addresses rhost gives them, so that a hand-written port and the machine code it replaces run side by side on the same bytes, millions of times a
 * minute, with no wine and no game around them.  For leaf code only: nothing here fills an import table.
 *
 * argv: image files, each `path@hexbase` (made by native.py: sections laid out, relocated), then the number of rounds and the seed. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

static inline int32_t sys6(int32_t n, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f)
{
    int32_t r;
    uint32_t v[6] = { a, b, c, d, e, f };
    __asm__ volatile("push %%ebx; push %%ebp; push %%esi; push %%edi; mov 0(%1), %%ebx; mov 4(%1), %%ecx; mov 8(%1), %%edx; mov 16(%1), %%edi; mov 20(%1), %%ebp;"
                     "mov 12(%1), %%esi; int $0x80; pop %%edi; pop %%esi; pop %%ebp; pop %%ebx" : "=a"(r) : "S"(v), "a"(n) : "ecx", "edx", "memory", "cc");
    return r;
}
static inline __attribute__((noreturn)) void die(int rc) { for (;;) sys6(1, (uint32_t)rc, 0, 0, 0, 0, 0); }

static void out(const char *f, ...)            /* %s %d %u %x (8 digits) %c */
{
    char b[1024]; uint32_t n = 0; va_list v;
    va_start(v, f);
    for (; *f && n < sizeof b - 40; f++) {
        if (*f != '%') { b[n++] = *f; continue; }
        f++;
        if (*f == 's') { for (const char *s = va_arg(v, const char *); *s && n < sizeof b - 40;) b[n++] = *s++; }
        else if (*f == 'c') b[n++] = (char)va_arg(v, int);
        else if (*f == 'x') { uint32_t x = va_arg(v, uint32_t); for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[x >> i & 15]; }
        else {
            uint32_t x = va_arg(v, uint32_t); char t[12]; int k = 0;
            if (*f == 'd' && (int32_t)x < 0) { b[n++] = '-'; x = -x; }
            do t[k++] = (char)('0' + x % 10); while (x /= 10);
            while (k) b[n++] = t[--k];
        }
    }
    va_end(v);
    sys6(4, 1, (uint32_t)b, n, 0, 0, 0);
}

/* the compiler may call these */
__attribute__((used)) void *memset(void *d, int v, size_t n) { void *r = d; __asm__ volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(v) : "memory"); return r; }
__attribute__((used)) void *memcpy(void *d, const void *s, size_t n) { void *r = d; __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) :: "memory"); return r; }
__attribute__((used)) int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *p = a, *q = b;
    for (; n; n--, p++, q++) if (*p != *q) return *p - *q;
    return 0;
}

#define MAP_AT(a, n) map_at((uint32_t)(a), (n))
static void *map_at(uint32_t a, uint32_t n)    /* zeroed pages, read + write + execute; 0 = anywhere */
{
    int32_t r = sys6(192, a, n, 7, 0x22 | (a ? 0x100000 : 0), (uint32_t)-1, 0);     /* mmap2, MAP_PRIVATE | ANONYMOUS | FIXED_NOREPLACE */
    if (r < 0 && r > -4096) { out("mmap %x %x: errno %d\n", a, n, -r); die(2); }
    return (void *)r;
}
static int32_t file_open(const char *p) { return sys6(5, (uint32_t)p, 0, 0, 0, 0, 0); }
static uint32_t file_read(int32_t fd, void *d, uint32_t n)
{
    uint32_t got = 0; int32_t r;
    while (got < n && (r = sys6(3, (uint32_t)fd, (uint32_t)d + got, n - got, 0, 0, 0)) > 0) got += (uint32_t)r;
    return got;
}
static void file_close(int32_t fd) { sys6(6, (uint32_t)fd, 0, 0, 0, 0, 0); }
static uint64_t now_us(void) { uint32_t t[2]; sys6(265, 1, (uint32_t)t, 0, 0, 0, 0); return (uint64_t)t[0] * 1000000u + t[1] / 1000u * 1ull; }

static uint64_t rng_s = 0x9e3779b97f4a7c15ull;
static uint32_t rnd(void) { rng_s ^= rng_s << 13; rng_s ^= rng_s >> 7; rng_s ^= rng_s << 17; return (uint32_t)(rng_s >> 16); }
static uint32_t rnd_below(uint32_t n) { return (uint32_t)((uint64_t)rnd() * n >> 32); }

static uint32_t parse_u(const char *s, int base)
{
    uint32_t v = 0;
    for (; *s; s++) v = v * (uint32_t)base + (uint32_t)(*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
    return v;
}

static int oracle(uint32_t rounds, int argc, char **argv);      /* the test; argv = what follows the seed.  Returns the number of differences */

__attribute__((used)) static void start_c(uint32_t *sp)
{
    int argc = (int)sp[0]; char **argv = (char **)(sp + 1);
    int i = 1;
    static char path[512];
    for (; i < argc; i++) {
        uint32_t n = 0, at = 0;
        for (; argv[i][n]; n++) if (argv[i][n] == '@') at = n;
        if (!at) break;
        memcpy(path, argv[i], at); path[at] = 0;
        uint32_t base = parse_u(argv[i] + at + 1, 16);
        int32_t fd = file_open(path);
        uint32_t size = fd < 0 ? 0 : (uint32_t)sys6(19, (uint32_t)fd, 0, 2, 0, 0, 0);       /* lseek to the end */
        if (!size) { out("no image %s\n", path); die(2); }
        sys6(19, (uint32_t)fd, 0, 0, 0, 0, 0);
        MAP_AT(base, (size + 0xfff) & ~0xfffu);
        file_read(fd, (void *)base, size);
        file_close(fd);
    }
    uint32_t rounds = i < argc ? parse_u(argv[i++], 10) : 1;
    if (i < argc) rng_s ^= (uint64_t)parse_u(argv[i++], 10) * 0x2545f4914f6cdd1dull;
    uint16_t cw = 0x27f;                                         /* the engine's control word: 53 bits, round to nearest */
    __asm__ volatile("fninit; fldcw %0" : : "m"(cw));
    int bad = oracle(rounds, argc - i, argv + i);
    die(bad ? 1 : 0);
}
__asm__(".globl _start\n_start:\n\tmov %esp, %eax\n\tand $-16, %esp\n\tsub $12, %esp\n\tpush %eax\n\tcall start_c\n");
