/*
 * test_town.c — the `.town` iso terrain-grid parser (src/town.c, the
 * FUN_0058e8c0 port). Drives the byte-verified format against a real
 * extracted `iso\towns\0.town` (128×226, dumped to tests/fixtures/town/)
 * plus synthetic buffers for the edge cases that the single real fixture
 * can't exercise: the town-index>0xC0 field gate, a short 8-byte trailer,
 * and malformed/too-short inputs.
 *
 * Pure host build under ASan/UBSan; the only I/O is slurping the fixture
 * via OPENMARE_ROOT. Mirrors test_view.c's EXPECT/main shape.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "town.h"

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

/* ── fixture slurp ── */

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

/* ── synthetic .town builder ──
 * tag/W/H header + two W*H verbatim cell layers + a `trailer_i32s`-long
 * i32 trailer. Caller frees. */
static unsigned char *mk_town(uint16_t tag, int32_t W, int32_t H,
                              const uint32_t *layer0, const uint32_t *layer1,
                              const int32_t *trailer, int trailer_i32s,
                              size_t *len_out)
{
    size_t cells = (size_t)W * (size_t)H;
    size_t lb    = cells * 4;
    size_t len   = 10 + lb * 2 + (size_t)trailer_i32s * 4;
    unsigned char *b = calloc(len ? len : 1, 1);
    memcpy(b + 0, &tag, 2);
    memcpy(b + 2, &W,   4);
    memcpy(b + 6, &H,   4);
    memcpy(b + 10,      layer0, lb);
    memcpy(b + 10 + lb, layer1, lb);
    memcpy(b + 10 + lb * 2, trailer, (size_t)trailer_i32s * 4);
    *len_out = len;
    return b;
}

/* ── the real 0.town (128×226) ── */

static void test_real_fixture(void)
{
    const char *path = OPENMARE_ROOT "/tests/fixtures/town/0.town";
    size_t len = 0;
    unsigned char *buf = slurp(path, &len);
    if (!buf) {
        /* The fixture is extracted game data (gitignored). Skip — don't
         * fail — when it isn't present; the synthetic tests still cover the
         * parser logic. Regenerate with: make -C tests fixtures */
        printf("  SKIP real 0.town fixture (absent; `make -C tests fixtures` "
               "to extract from vendor/original)\n");
        return;
    }
    EXPECT(len == 231450, "fixture len = %zu (expected 231450)", len);

    town_t t;
    int ok = town_parse(buf, len, /*town_index=*/0, &t);
    EXPECT(ok == 1, "town_parse(0.town) failed");
    if (ok) {
        EXPECT(t.tag == 0x0100, "tag = 0x%04x (expected 0x0100)", t.tag);
        EXPECT(t.width  == 128, "width = %d (expected 128)",  t.width);
        EXPECT(t.height == 226, "height = %d (expected 226)", t.height);
        EXPECT(t.field_a == 67, "field_a = %d (expected 67)", t.field_a);
        EXPECT(t.field_b == 74, "field_b = %d (expected 74)", t.field_b);
        EXPECT(t.field_c == 0,  "field_c = %d (expected 0)",  t.field_c);
        EXPECT(t.field_d == 0,  "field_d = %d (expected 0)",  t.field_d);

        /* Spot-check known cells (see the hex dump in save-load.md). */
        EXPECT(t.layer[0][0] == 0x00000142,
               "layer0[0] = 0x%08x (expected 0x00000142)", t.layer[0][0]);
        EXPECT(town_cell_tile(t.layer[0][0]) == 0x0142,
               "layer0[0] tile = 0x%04x", town_cell_tile(t.layer[0][0]));
        EXPECT(t.layer[1][3] == 0x01000000,
               "layer1[3] = 0x%08x (expected 0x01000000)", t.layer[1][3]);
        EXPECT(town_cell_flags(t.layer[1][3]) == 1,
               "layer1[3] flags = %u (expected 1)",
               town_cell_flags(t.layer[1][3]));
        town_free(&t);
    }
    free(buf);
}

/* ── town index > 0xC0 zeroes field_c/_d ── */

static void test_high_index_gate(void)
{
    uint32_t l0[4] = {1, 2, 3, 4}, l1[4] = {5, 6, 7, 8};
    int32_t  tr[4] = {11, 22, 33, 44};
    size_t len = 0;
    unsigned char *b = mk_town(0x0100, 2, 2, l0, l1, tr, 4, &len);

    town_t t;
    /* index 0 → all four fields preserved */
    EXPECT(town_parse(b, len, 0, &t) == 1, "parse(idx 0) failed");
    EXPECT(t.field_a == 11 && t.field_b == 22, "field_a/_b lost");
    EXPECT(t.field_c == 33 && t.field_d == 44,
           "field_c/_d = %d/%d (expected 33/44)", t.field_c, t.field_d);
    EXPECT(t.layer[0][0] == 1 && t.layer[1][3] == 8, "layer cells wrong");
    town_free(&t);

    /* index 0xC1 (>0xC0) → field_c/_d forced to 0, a/b kept */
    EXPECT(town_parse(b, len, 0xC1, &t) == 1, "parse(idx 0xC1) failed");
    EXPECT(t.field_a == 11 && t.field_b == 22, "field_a/_b gated off");
    EXPECT(t.field_c == 0 && t.field_d == 0,
           "field_c/_d = %d/%d (expected 0/0 for idx>0xC0)",
           t.field_c, t.field_d);
    town_free(&t);

    /* boundary: index == 0xC0 is NOT > 0xC0, so fields survive */
    EXPECT(town_parse(b, len, 0xC0, &t) == 1, "parse(idx 0xC0) failed");
    EXPECT(t.field_c == 33 && t.field_d == 44,
           "idx 0xC0 should keep field_c/_d (got %d/%d)",
           t.field_c, t.field_d);
    town_free(&t);

    free(b);
}

/* ── short 8-byte trailer: field_c/_d stay 0 ── */

static void test_short_trailer(void)
{
    uint32_t l0[1] = {0xdeadbeef}, l1[1] = {0xcafef00d};
    int32_t  tr[2] = {7, 9};
    size_t len = 0;
    unsigned char *b = mk_town(0x0100, 1, 1, l0, l1, tr, 2, &len);

    town_t t;
    EXPECT(town_parse(b, len, 0, &t) == 1, "parse(short trailer) failed");
    EXPECT(t.field_a == 7 && t.field_b == 9, "mandatory fields lost");
    EXPECT(t.field_c == 0 && t.field_d == 0,
           "absent field_c/_d should default 0 (got %d/%d)",
           t.field_c, t.field_d);
    EXPECT(t.layer[0][0] == 0xdeadbeef && t.layer[1][0] == 0xcafef00d,
           "verbatim cell copy wrong");
    town_free(&t);
    free(b);
}

/* ── malformed / too-short inputs fail cleanly ── */

static void test_malformed(void)
{
    town_t t;

    EXPECT(town_parse(NULL, 0, 0, &t) == 0, "NULL buf should fail");
    EXPECT(t.layer[0] == NULL && t.layer[1] == NULL, "failed parse left allocs");

    unsigned char tiny[5] = {0};
    EXPECT(town_parse(tiny, sizeof tiny, 0, &t) == 0,
           "sub-header buffer should fail");

    /* header present but body truncated (claims 4×4 grid, no data) */
    unsigned char hdr[10] = {0};
    int32_t W = 4, H = 4;
    memcpy(hdr + 2, &W, 4);
    memcpy(hdr + 6, &H, 4);
    EXPECT(town_parse(hdr, sizeof hdr, 0, &t) == 0,
           "truncated body should fail");

    /* zero / negative dims rejected */
    unsigned char bad[64] = {0};
    W = 0; memcpy(bad + 2, &W, 4); H = 4; memcpy(bad + 6, &H, 4);
    EXPECT(town_parse(bad, sizeof bad, 0, &t) == 0, "W=0 should fail");
    W = 4; memcpy(bad + 2, &W, 4); H = -1; memcpy(bad + 6, &H, 4);
    EXPECT(town_parse(bad, sizeof bad, 0, &t) == 0, "H<0 should fail");
}

int main(void)
{
    printf("test_town: .town terrain-grid parser (FUN_0058e8c0)\n");
    test_real_fixture();
    test_high_index_gate();
    test_short_trailer();
    test_malformed();

    printf("  %d/%d checks passed\n", total - failures, total);
    if (failures) {
        fprintf(stderr, "test_town: %d FAILURE(S)\n", failures);
        return 1;
    }
    return 0;
}
