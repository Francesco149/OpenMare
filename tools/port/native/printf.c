// The exe's printf engines (narrow 0x642234, wide 0x642cb1) and its scanf engine (0x63f485), as emitted, against retail's: random format specifications with numbers, strings and floats.
// The trees lost the end of the float cases (tools/port/fixes.py float_text).  Compared: the text and the returned length.
// images: p3
// ports: ../lib_crt.c
#include "nrt.h"
typedef struct { char *ptr; int cnt; char *base; int flag, file, charbuf, bufsiz; char *tmp; } stream;
extern int narrow(stream *, const char *, void *) __asm__("__output");
extern int wide(stream *, const uint16_t *, void *) __asm__("__woutput");
extern int scan(stream *, const char *, void *) __asm__("__input");
typedef int (*narrow_t)(stream *, const char *, void *);
typedef int (*wide_t)(stream *, const uint16_t *, void *);

static double number(void)
{
    static const double fixed[] = { 0, -0.0, 1, -1, 0.5, 100, 1e10, -12345.678, 0.05, 1e-7, 999.9995, 1e100 };
    const uint32_t k = rnd_below(4);
    if (!k) return fixed[rnd_below(12)];
    double d = (double)(int32_t)rnd();
    return k == 1 ? d / 1000 : k == 2 ? d * 1e-12 : d;
}

/* mbtowc and wctomb count their readers through two imports */
static __attribute__((stdcall)) int32_t count(int32_t *p) { return 0; }

/* (`%n` never comes first: the engine then looks at a character it has not read, whatever the stack holds)
 * a text of numbers and words read with a matching format; the input begins and ends inside the buffer, so that nothing is asked of a file */
static int scanning(uint32_t rounds)
{
    static const char *words[] = { "12", "-7", "+3.25", "1e3", "-0.001E-2", "ff", "0x1F", "abc", ".5", "7.", "99999999999" }, *kinds[] = { "%d", "%f", "%lf", "%s", "%x", "%i", "%3c", "%n", "%[a-f]", "%*d", "%hd", "%u", "%2d" };
    int bad = 0;
    for (uint32_t r = 0; r < rounds && bad < 6; r++) {
        char t[128], f[64]; uint32_t n = 0, m = 0; double got[2][6][2]; void *args[8]; int k[2];
        for (int i = 0; i < 4; i++) {
            for (const char *w = words[rnd_below(11)]; *w; w++) t[n++] = *w;
            t[n++] = ' ';
            for (const char *w = kinds[i ? rnd_below(13) : rnd_below(7)]; *w; w++) f[m++] = *w;
            if (rnd() & 1) f[m++] = ' ';
        }
        t[n] = f[m] = 0;
        memset(got, 0, sizeof got);
        for (int side = 0; side < 2; side++) {
            for (int i = 0; i < 6; i++) args[i] = got[side][i];
            stream s = { t, (int)n, t, 0x49 };
            k[side] = (side ? scan : (narrow_t)0x63f485)(&s, f, args);
        }
        if (k[0] != k[1] || memcmp(got[0], got[1], sizeof got[0])) bad++, out("DIFF scanf \"%s\" of \"%s\": retail %d port %d\n", f, t, k[0], k[1]);
    }
    out("scanf: %u texts, %d differences\n", rounds, bad);
    return bad;
}

static int oracle(uint32_t rounds, int argc, char **argv)
{
    static char text[3][2048]; static const char kinds[] = "diuxXoceEfgGs%p";
    int bad = 0; uint32_t floats = 0;
    *(void **)0x66a0dc = *(void **)0x66a0e0 = count;             /* InterlockedIncrement, InterlockedDecrement */
    ((void (*)(void))0x639bbe)();                                /* fills the table of the float formatter */
    for (uint32_t r = 0; r < rounds && bad < 12; r++) {
        char f[64]; uint16_t wf[64]; uint32_t args[16], n = 0, a = 0; const int is_wide = rnd() & 1;
        for (uint32_t parts = 1 + rnd_below(3); parts; parts--) {
            f[n++] = 'a'; f[n++] = '%';
            for (const char *p = "-+ #0"; *p; p++) if (!rnd_below(4)) f[n++] = *p;
            if (rnd() & 1) f[n++] = '1' + rnd_below(9);
            if (rnd() & 1) { f[n++] = '.'; if (rnd_below(4)) f[n++] = '0' + rnd_below(9); }
            char k = kinds[rnd_below(sizeof kinds - 1)];
            f[n++] = k;
            if ((k | 32) >= 'e' && (k | 32) <= 'g') { double d = number(); memcpy(args + a, &d, 8); a += 2; floats++; }
            else if (k == 's') args[a++] = is_wide ? (uint32_t)u"wide" : (uint32_t)"text";
            else if (k == 'c') args[a++] = 'A' + rnd_below(26);
            else if (k != '%') args[a++] = rnd() & 1 ? rnd() : rnd_below(100);
        }
        f[n] = 0;
        for (uint32_t i = 0; i <= n; i++) wf[i] = (uint8_t)f[i];
        int len[2];
        for (int side = 0; side < 2; side++) {
            memset(text[side], 0x55, sizeof text[side]);
            stream s = { text[side], 2000, text[side], 0x42 };
            if (is_wide) len[side] = side ? wide(&s, wf, args) : ((wide_t)0x642cb1)(&s, wf, args);
            else len[side] = side ? narrow(&s, f, args) : ((narrow_t)0x642234)(&s, f, args);
        }
        if (len[0] != len[1] || memcmp(text[0], text[1], sizeof text[0])) {
            bad++; text[0][60] = text[1][60] = 0;
            out("DIFF %s \"%s\": retail %d \"%s\", port %d \"%s\"\n", is_wide ? "wide" : "narrow", f, len[0], text[0], len[1], text[1]);
        }
    }
    out("printf: %u formats, %u floats, %d differences\n", rounds, floats, bad);
    return bad + scanning(rounds);
}
