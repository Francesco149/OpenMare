/* text_format.c — sprintf with %1$s style numbered arguments (0x64d410).  By hand: the decompiler drops the steps of the argument pointer. */
#include "../p3rt.h"
PORT_MANUAL(0x64d410)

#define OUT      (*(uint8_t **)0x6d84d8)       /* write position in FMT */
#define FMT      ((char *)0x6d84e0)            /* the format without its numbers */
#define ARG_AT   ((char **)0x6d8ce0)           /* where the n-th conversion's arguments begin, one more for the end */
#define SORTED   ((char *)0x6d8d60)            /* the arguments in the order the conversions want them */
#define WANTS    ((uint8_t *)0x6d9560)         /* which argument the n-th conversion takes */
#define mbclen      ((uint32_t (*)(const uint8_t *))0x63b895)
#define mbsinc      ((uint8_t *(*)(const uint8_t *))0x63b48c)
#define ismbcdigit  ((int32_t (*)(uint32_t))0x63b806)
#define atoi_       ((int32_t (*)(const uint8_t *))0x639cda)
#define mbsnbcmp    ((int32_t (*)(const uint8_t *, const void *, uint32_t))0x63b717)
#define vsprintf_   ((int32_t (*)(char *, const char *, char *))0x63b6a9)

static void put(uint8_t c) { *OUT = c; OUT = mbsinc(OUT); }
static int digit(uint8_t c) { return c && ismbcdigit((uint32_t)(int32_t)(int8_t)c); }

int32_t text_format(char *buf, const uint8_t *format, ...)
{
    char *first = (char *)(&format + 1), *va = first;
    const uint8_t *p = format;
    int32_t n = 0;

    OUT = (uint8_t *)FMT;
    for (; *p; p = mbsinc(p)) {
        if (*p != '%') {
            uint32_t k = mbclen(p);
            for (uint32_t i = 0; i < k; i++) *OUT++ = p[i];
            continue;
        }
        p = mbsinc(p);
        if (*p == '%') { *OUT++ = '%'; *OUT++ = '%'; continue; }
        ARG_AT[n] = va;
        put(p[-1]);
        if (*p == '$') {
            p = mbsinc(p);
            WANTS[n++] = (uint8_t)(atoi_(p) - 1);
            while (*p != '$' && digit(*p)) p = mbsinc(p);
            if (*p == '$') p = mbsinc(p);
        } else {
            WANTS[n] = (uint8_t)n;
            n++;
        }

        int32_t width = 0;                       /* flags; the first other character is copied too, and again below if it is a digit */
        while (*p) {
            put(*p);
            if (*p == '*') { width = *(int32_t *)va; va += 4; }
            else if (*p != '#' && *p != '-' && *p != '+' && *p != '0' && *p != ' ') break;
            p = mbsinc(p);
        }
        if (!width)
            for (; digit(*p); p = mbsinc(p)) put(*p);
        if (*p == '.') {
            p = mbsinc(p);
            put(*p);
            if (*p == '*') { va += 4; p = mbsinc(p); put(*p); }
            else while (digit(*p)) { p = mbsinc(p); put(*p); }
        }

        uint32_t size = 0;
        if (!mbsnbcmp(p, (void *)0x6badf4, 3)) { p += 3; size = 0x40000; }      /* "I64" */
        else if (*p == 'F' || *p == 'L' || *p == 'N' || *p == 'h' || *p == 'l') {
            size = *p == 'h' ? 0x10000 : *p == 'l' ? 0x20000 : 0;
            p = mbsinc(p);
            put(*p);
        }
        switch (size == 0x40000 ? 0 : *p) {      /* characters and strings: with every size but I64 */
        case 'c': case 'C': case 's': case 'S': va += 4; continue;
        }
        switch (*p) {
        case 'd': case 'i': case 'o': case 'u': case 'x': case 'X': va += size == 0x40000 ? 8 : 4; break;
        case 'n': case 'p': va += 4; break;
        case 'e': case 'f': case 'g': case 'G': va += 8; break;
        }
    }
    *OUT = 0;
    ARG_AT[n] = va;
    if (n > 1) {
        char *d = SORTED;
        for (int32_t i = 0; i < n; i++)
            for (const char *s = ARG_AT[WANTS[i]], *e = ARG_AT[WANTS[i] + 1]; s != e; s++) *d++ = *s;
        vsprintf_(buf, FMT, SORTED);
    } else vsprintf_(buf, (const char *)format, first);
    return 1;
}
