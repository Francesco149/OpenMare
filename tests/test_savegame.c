/*
 * test_savegame.c — the save/.rou container codec (src/savegame.c, the
 * FUN_006387e0 port). Drives savegame_decompress against the real extracted
 * mission-save members (`missav\1.pat` main state + `missav\Tut0.pst` second
 * half — both compressed) by size + FNV-1a + spot bytes, plus hand-built
 * synthetic streams for the forms the real fixtures don't exercise (empty,
 * stored/negative-length, literal-only, an overlapping back-reference, a
 * varlen count run) and the defensive error paths (short input, truncated
 * stream, underflowing back-ref).
 *
 * The synthetic streams are emitted + cross-checked by a reference encoder in
 * scratch (verified against the same reference decompressor that decodes the
 * real fixtures); see docs/findings/save-game-format.md. Pure host build under
 * ASan/UBSan; the only I/O is slurping the fixtures via OPENMARE_ROOT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dirent.h>

#include "savegame.h"

static int failures = 0;
static int total    = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

static uint64_t fnv1a64(const uint8_t *b, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= b[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

static unsigned char *slurp(const char *path, size_t *len_out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    unsigned char *buf = malloc((size_t)n ? (size_t)n : 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    if (got != (size_t)n) { free(buf); return NULL; }
    *len_out = (size_t)n;
    return buf;
}

/* ── real compressed save members ── */

static void test_real_member(const char *rel, size_t exp_len, uint64_t exp_fnv,
                             const uint8_t first8[8],
                             size_t spot_off, const uint8_t spot8[8])
{
    char path[512];
    snprintf(path, sizeof path, "%s/tests/fixtures/savegame/%s",
             OPENMARE_ROOT, rel);
    size_t clen = 0;
    unsigned char *comp = slurp(path, &clen);
    if (!comp) {
        printf("  SKIP real %s (absent; `make -C tests fixtures`)\n", rel);
        return;
    }

    uint8_t *out = NULL;
    size_t   olen = 0;
    int ok = savegame_decompress(comp, clen, &out, &olen);
    EXPECT(ok == 1, "%s: decompress failed", rel);
    if (ok) {
        EXPECT(olen == exp_len, "%s: len %zu != %zu", rel, olen, exp_len);
        EXPECT(fnv1a64(out, olen) == exp_fnv,
               "%s: fnv 0x%016llx != 0x%016llx", rel,
               (unsigned long long)fnv1a64(out, olen),
               (unsigned long long)exp_fnv);
        EXPECT(olen >= 8 && memcmp(out, first8, 8) == 0, "%s: first8", rel);
        EXPECT(olen >= spot_off + 8 && memcmp(out + spot_off, spot8, 8) == 0,
               "%s: spot@%zu", rel, spot_off);
    }
    free(out);
    free(comp);
}

/* ── synthetic vectors (encoder-emitted, reference-verified) ── */

static void expect_decode(const char *name, const uint8_t *in, size_t inlen,
                          const uint8_t *exp, size_t explen)
{
    uint8_t *out = NULL;
    size_t   olen = 0;
    int ok = savegame_decompress(in, inlen, &out, &olen);
    EXPECT(ok == 1, "%s: decompress returned 0", name);
    if (ok) {
        EXPECT(olen == explen, "%s: len %zu != %zu", name, olen, explen);
        EXPECT(out != NULL, "%s: null out on success", name);
        EXPECT(olen == 0 || memcmp(out, exp, explen) == 0, "%s: bytes", name);
    }
    free(out);
}

static void test_synthetic(void)
{
    /* empty: header 0 → 0 bytes (still a valid free-able allocation) */
    static const uint8_t sv_empty[] = { 0x00, 0x00, 0x00, 0x00 };
    expect_decode("empty", sv_empty, sizeof sv_empty, NULL, 0);

    /* stored: header -5 then 5 raw bytes "ABCDE" */
    static const uint8_t sv_stored[] = {
        0xfb, 0xff, 0xff, 0xff, 0x41, 0x42, 0x43, 0x44, 0x45,
    };
    static const uint8_t exp_stored[] = { 0x41, 0x42, 0x43, 0x44, 0x45 };
    expect_decode("stored", sv_stored, sizeof sv_stored,
                  exp_stored, sizeof exp_stored);

    /* literal-only: "Hello" */
    static const uint8_t sv_lit[] = {
        0x05, 0x00, 0x00, 0x00, 0x90, 0x94, 0x61, 0xc3, 0xe6, 0x0d, 0x00, 0x00,
    };
    static const uint8_t exp_lit[] = { 0x48, 0x65, 0x6c, 0x6c, 0x6f };
    expect_decode("literals", sv_lit, sizeof sv_lit, exp_lit, sizeof exp_lit);

    /* overlapping back-ref: "ab" then copy(dist 2, count 3) → "ababa" */
    static const uint8_t sv_ovl[] = {
        0x05, 0x00, 0x00, 0x00, 0xc2, 0x88, 0xc5, 0x00,
    };
    static const uint8_t exp_ovl[] = { 0x61, 0x62, 0x61, 0x62, 0x61 };
    expect_decode("overlap", sv_ovl, sizeof sv_ovl, exp_ovl, sizeof exp_ovl);

    /* varlen count run: "x" then copy(dist 1, count 10) → 11×'x' */
    static const uint8_t sv_rle[] = {
        0x0b, 0x00, 0x00, 0x00, 0xf0, 0xc2, 0x05, 0x00,
    };
    static const uint8_t exp_rle[] = {
        0x78, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78, 0x78,
    };
    expect_decode("rle", sv_rle, sizeof sv_rle, exp_rle, sizeof exp_rle);
}

/* ── error paths (defensive rejections retail omits) ── */

static void test_errors(void)
{
    uint8_t *out = (uint8_t *)0x1;   /* must be nulled on failure */
    size_t   olen = 99;

    EXPECT(savegame_decompress(NULL, 8, &out, &olen) == 0, "null src");
    EXPECT(out == NULL && olen == 0, "null src did not zero outputs");

    static const uint8_t tiny[] = { 0x01, 0x00 };
    EXPECT(savegame_decompress(tiny, sizeof tiny, &out, &olen) == 0,
           "srclen < 4 accepted");

    /* header claims 5 stored bytes but only 2 follow */
    static const uint8_t short_stored[] = { 0xfb, 0xff, 0xff, 0xff, 0x41, 0x42 };
    EXPECT(savegame_decompress(short_stored, sizeof short_stored,
                               &out, &olen) == 0, "short stored accepted");

    /* header claims 100 compressed bytes but the stream runs out (all-literal
     * tokens exhaust the 4 stream bytes before 100 output bytes) */
    static const uint8_t truncated[] = {
        0x64, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    EXPECT(savegame_decompress(truncated, sizeof truncated, &out, &olen) == 0,
           "truncated stream accepted");
    EXPECT(out == NULL, "truncated left a dangling allocation reference");

    /* first token is a back-ref at output offset 0 → source underflow */
    static const uint8_t underflow[] = {
        0x05, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
    };
    EXPECT(savegame_decompress(underflow, sizeof underflow, &out, &olen) == 0,
           "underflowing back-ref accepted");

    /* NULL out/outlen pointers are rejected, not dereferenced */
    static const uint8_t ok_in[] = { 0x00, 0x00, 0x00, 0x00 };
    EXPECT(savegame_decompress(ok_in, sizeof ok_in, NULL, &olen) == 0,
           "null out accepted");
    EXPECT(savegame_decompress(ok_in, sizeof ok_in, &out, NULL) == 0,
           "null outlen accepted");
}

/* ── the compressor (FUN_006381e0): retail's own files re-packed byte for byte ── */

static int recompress_one(const char *path)
{
    size_t clen = 0;
    uint8_t *raw = slurp(path, &clen);
    if (!raw) return 0;
    uint8_t *plain = NULL;
    size_t plen = 0;
    int ok = savegame_decompress(raw, clen, &plain, &plen);
    EXPECT(ok == 1, "%s: decompress", path);
    if (ok) {
        uint8_t *re = malloc(plen + 4);
        size_t rl = savegame_compress(plain, plen, re);
        size_t at = 0;
        while (at < rl && at < clen && re[at] == raw[at]) at++;
        EXPECT(rl == clen && at == clen, "%s: recompressed %zu bytes vs retail's %zu, first difference at %zu",
               path, rl, clen, at);
        free(re);
        free(plain);
    }
    free(raw);
    return 1;
}

static void test_recompress(void)
{
    char path[1024];
    int n = 0;
    snprintf(path, sizeof path, "%s/tests/fixtures/savegame/1.pat", OPENMARE_ROOT);
    n += recompress_one(path);
    snprintf(path, sizeof path, "%s/tests/fixtures/savegame/Tut0.pst", OPENMARE_ROOT);
    n += recompress_one(path);
    /* every in-game save of the scenario corpus (`make ww-fixtures`), written by retail's FUN_005472f0 */
    char def[600];
    snprintf(def, sizeof def, "%s/tests/fixtures/savegame/ww", OPENMARE_ROOT);
    const char *dir = getenv("OPENMARE_WW_SAVES") ? getenv("OPENMARE_WW_SAVES") : def;
    DIR *dp = opendir(dir);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp))) {
            size_t l = strlen(de->d_name);
            if (l < 5 || (strcmp(de->d_name + l - 4, ".pat") && strcmp(de->d_name + l - 4, ".pst"))) continue;
            snprintf(path, sizeof path, "%s/%s", dir, de->d_name);
            n += recompress_one(path);
        }
        closedir(dp);
    }
    printf("  recompress: %d retail streams\n", n);

    /* the stored forms: short input, incompressible input; and a synthetic round trip */
    uint8_t small[15], out[1 << 16];
    for (int i = 0; i < 15; i++) small[i] = (uint8_t)i;
    EXPECT(savegame_compress(small, 15, out) == 19 && out[0] == 0xf1 && out[3] == 0xff && out[4] == 0,
           "len < 16 → stored");
    static uint8_t noise[4096], back[4096 + 4];
    uint32_t x = 12345;
    for (int i = 0; i < 4096; i++) { x = x * 1103515245u + 12345u; noise[i] = (uint8_t)(x >> 16); }
    size_t nl = savegame_compress(noise, sizeof noise, back);
    EXPECT(nl == sizeof noise + 4 && (int32_t)(back[0] | back[1] << 8 | back[2] << 16 | (uint32_t)back[3] << 24) == -4096,
           "incompressible → stored (%zu)", nl);
    static uint8_t mix[20000];
    for (int i = 0; i < 20000; i++) mix[i] = (i % 1000 < 600) ? 0 : (i % 7 < 3 ? (uint8_t)(i * 31) : (uint8_t)"Luebeck"[i % 7]);
    static uint8_t packed[20004];
    size_t ml = savegame_compress(mix, sizeof mix, packed);
    uint8_t *dec = NULL;
    size_t dl = 0;
    EXPECT(ml > 0 && ml < sizeof mix && savegame_decompress(packed, ml, &dec, &dl) == 1 && dl == sizeof mix &&
           memcmp(dec, mix, sizeof mix) == 0, "synthetic round trip (%zu → %zu)", sizeof mix, ml);
    free(dec);
}

int main(void)
{
    printf("test_savegame: container codec (FUN_006387e0)\n");

    /* 1.pat: single mission-1 main state; starts fe af 82 00 … (Lübeck) */
    static const uint8_t pat_first8[8] = {
        0xfe, 0xaf, 0x82, 0x00, 0x14, 0x05, 0x00, 0x00,
    };
    static const uint8_t pat_spot8[8] = {
        0x33, 0x00, 0x00, 0xe0, 0x63, 0x3e, 0xff, 0x36,
    };
    test_real_member("1.pat", 955484, 0xc7b92169a9369f87ULL,
                     pat_first8, 100000, pat_spot8);

    /* Tut0.pst: tutorial-0 second half; pure binary record arrays */
    static const uint8_t pst_first8[8] = {
        0x08, 0x00, 0xfe, 0xaf, 0x20, 0x00, 0x18, 0x06,
    };
    static const uint8_t pst_spot8[8] = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    test_real_member("Tut0.pst", 1099328, 0xd5f315b4f3b694f4ULL,
                     pst_first8, 100000, pst_spot8);

    test_synthetic();
    test_errors();
    test_recompress();

    printf("test_savegame: %d/%d checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
