/*
 * test_tow.c — the town-square layout parser (src/tow.c, the FUN_004f9770
 * data path). Drives tow_square_parse against the real extracted
 * stadtplatz00.tow (the version-0x85 `.tow` format: 128×226 grid, 100-byte
 * header) plus synthetic buffers for the edges the real fixture can't reach:
 * the version ladder (< 0x69 / 0x7c / >= 0x7d header sizes + the memset
 * defaults for the older partial blobs), the tail1 dual source, the W*H grid
 * bound check, the consumed-byte return (chained-record alignment), and the
 * member-path formatter.
 *
 * Pure host build under ASan/UBSan; the only I/O is slurping the fixture via
 * OPENMARE_ROOT. Mirrors test_navmap.c's EXPECT/main shape.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tow.h"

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

/* ── fixture slurp (same as test_navmap.c) ── */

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

/* ── real stadtplatz00.tow ── */

static void test_real_tow(void)
{
    const char *path = OPENMARE_ROOT "/tests/fixtures/tow/stadtplatz00.tow";
    size_t len = 0;
    unsigned char *buf = slurp(path, &len);
    if (!buf) {
        printf("  SKIP real stadtplatz00.tow (absent; `make -C tests fixtures`)\n");
        return;
    }

    tow_square_t sq;
    size_t used = tow_square_parse(&sq, buf, len, TOW_VERSION_TOW);
    EXPECT(used == len, "consumed %zu != filelen %zu", used, len);
    EXPECT(sq.valid == 1, "valid=%u", sq.valid);
    EXPECT(sq.width == 128 && sq.height == 226,
           "dims %ux%u", sq.width, sq.height);

    /* opaque header blobs — spot bytes straight from the real file */
    EXPECT(sq.hdr0[0] == 0x34 && sq.hdr0[7] == 0xff,
           "hdr0=%02x..%02x", sq.hdr0[0], sq.hdr0[7]);
    EXPECT(sq.hdr1[0] == 0x1b, "hdr1[0]=%02x", sq.hdr1[0]);
    EXPECT(sq.hdr2[0] == 0x56 && sq.hdr2[9] == 0x47 && sq.hdr2[10] == 0xff,
           "hdr2=%02x,%02x,%02x", sq.hdr2[0], sq.hdr2[9], sq.hdr2[10]);
    EXPECT(sq.hdr3[0] == 0x40 && sq.hdr3[19] == 0x4b && sq.hdr3[20] == 0xff,
           "hdr3=%02x,%02x,%02x", sq.hdr3[0], sq.hdr3[19], sq.hdr3[20]);
    EXPECT(sq.hdr4[0] == 0x07 && sq.hdr4[9] == 0x00 && sq.hdr4[10] == 0xff,
           "hdr4=%02x,%02x,%02x", sq.hdr4[0], sq.hdr4[9], sq.hdr4[10]);
    EXPECT(sq.tail0[0] == 0x43 && sq.tail0[7] == 0x54,
           "tail0=%02x..%02x", sq.tail0[0], sq.tail0[7]);
    EXPECT(sq.tail1[0] == 0x54 && sq.tail1[3] == 0x38,
           "tail1=%02x..%02x", sq.tail1[0], sq.tail1[3]);

    /* grid: W*H cell bytes */
    EXPECT(sq.grid != NULL, "grid not allocated");
    if (sq.grid) {
        EXPECT(sq.grid[0] == 0x06, "grid[0]=%02x", sq.grid[0]);
        EXPECT(sq.grid[14000] == 0x10, "grid[14000]=%02x", sq.grid[14000]);
        EXPECT(sq.grid[(size_t)128 * 226 - 1] == 0x06,
               "grid[last]=%02x", sq.grid[(size_t)128 * 226 - 1]);
    }

    tow_square_free(&sq);
    /* free zeroes — safe to free again */
    EXPECT(sq.grid == NULL && sq.width == 0, "free did not zero");
    tow_square_free(&sq);
    free(buf);
    printf("  real stadtplatz00.tow: checks done\n");
}

/* ── synthetic: the version-0x85 (>= 0x7d) layout, exact-fit + grid ── */

static void test_version_85(void)
{
    /* header 0x64 = 100 bytes; 2×3 grid = 6 → 106-byte buffer */
    unsigned char b[106];
    for (int i = 0; i < 100; i++) b[i] = (unsigned char)i;
    b[0x00] = 2; b[0x01] = b[0x02] = b[0x03] = 0;   /* W = 2 */
    b[0x04] = 3; b[0x05] = b[0x06] = b[0x07] = 0;   /* H = 3 */
    for (int i = 0; i < 6; i++) b[100 + i] = (unsigned char)(0xa0 + i);

    tow_square_t sq;
    size_t used = tow_square_parse(&sq, b, sizeof b, 0x85);
    EXPECT(used == 106, "v85 consumed %zu != 106", used);
    EXPECT(sq.width == 2 && sq.height == 3, "v85 dims %ux%u", sq.width, sq.height);
    /* full blobs: hdr3 = buf[0x28..0x48], hdr4 = buf[0x48..0x58],
     * tail0 = buf[0x58..0x60], tail1 = buf[0x60..0x64] */
    EXPECT(sq.hdr3[0] == 0x28 && sq.hdr3[31] == 0x47, "v85 hdr3 wrong");
    EXPECT(sq.hdr4[0] == 0x48 && sq.hdr4[15] == 0x57, "v85 hdr4 wrong");
    EXPECT(sq.tail0[0] == 0x58 && sq.tail0[7] == 0x5f, "v85 tail0 wrong");
    EXPECT(sq.tail1[0] == 0x60 && sq.tail1[3] == 0x63, "v85 tail1 wrong");
    EXPECT(sq.grid && sq.grid[0] == 0xa0 && sq.grid[5] == 0xa5, "v85 grid wrong");
    tow_square_free(&sq);
}

/* ── synthetic: the < 0x7d partial blobs (memset defaults) ── */

static void test_version_partial(void)
{
    /* version 0x70: not < 0x69, < 0x7d, != 0x7c, > 0x68.
     * header = 0x28 + 0x10(hdr3 16) + 8(tail0) + 4(tail1) = 0x44 = 68.
     * hdr3 reads 16 bytes; upper 16 stay 0xff. hdr4 stays all 0. */
    unsigned char b[68 + 1];                 /* +1 grid cell (W=1,H=1) */
    for (int i = 0; i < 68; i++) b[i] = 0x11;
    b[0x00] = 1; b[0x01] = b[0x02] = b[0x03] = 0;   /* W = 1 */
    b[0x04] = 1; b[0x05] = b[0x06] = b[0x07] = 0;   /* H = 1 */
    b[68] = 0xcc;                                    /* grid[0] */

    tow_square_t sq;
    size_t used = tow_square_parse(&sq, b, sizeof b, 0x70);
    EXPECT(used == 69, "v70 consumed %zu != 69", used);
    EXPECT(sq.hdr3[0] == 0x11 && sq.hdr3[15] == 0x11, "v70 hdr3 head not read");
    EXPECT(sq.hdr3[16] == 0xff && sq.hdr3[31] == 0xff, "v70 hdr3 tail not 0xff");
    EXPECT(sq.hdr4[0] == 0x00 && sq.hdr4[15] == 0x00, "v70 hdr4 not zeroed");
    EXPECT(sq.grid && sq.grid[0] == 0xcc, "v70 grid wrong");
    tow_square_free(&sq);

    /* version 0x7c: hdr4 reads 8 bytes; header = 0x28+0x10+8(hdr4)+8+4 = 0x4c. */
    unsigned char c[0x4c];
    memset(c, 0x22, sizeof c);
    memset(c + 0x00, 0, 8);                          /* W=H=0 → no grid */
    tow_square_t sq2;
    size_t u2 = tow_square_parse(&sq2, c, sizeof c, 0x7c);
    EXPECT(u2 == 0x4c, "v7c consumed %zu != 0x4c", u2);
    EXPECT(sq2.hdr4[0] == 0x22 && sq2.hdr4[7] == 0x22, "v7c hdr4 head not read");
    EXPECT(sq2.hdr4[8] == 0x00 && sq2.hdr4[15] == 0x00, "v7c hdr4 tail not 0");
    EXPECT(sq2.grid == NULL, "v7c W=0 should leave grid NULL");
    tow_square_free(&sq2);
}

/* ── synthetic: the oldest < 0x69 layout (early 2-byte tail1 field) ── */

static void test_version_old(void)
{
    /* version 0x60: < 0x69 (2-byte field at +0x64, dup), < 0x7d, != 0x7c.
     * header = 0x28 + 0x0c + 0x10 + 8 = 0x4c (no tail1, version <= 0x68). */
    unsigned char b[0x4c];
    memset(b, 0, sizeof b);
    b[0x00] = 4; b[0x04] = 0;                        /* W=4, H=0 → no grid */
    b[0x28] = 0xde; b[0x29] = 0xad;                  /* the 2-byte field */

    tow_square_t sq;
    size_t used = tow_square_parse(&sq, b, sizeof b, 0x60);
    EXPECT(used == 0x4c, "v60 consumed %zu != 0x4c", used);
    /* tail1 = {b[0x28], b[0x29], b[0x28], b[0x29]} */
    EXPECT(sq.tail1[0] == 0xde && sq.tail1[1] == 0xad &&
           sq.tail1[2] == 0xde && sq.tail1[3] == 0xad, "v60 tail1 dup wrong");
    EXPECT(sq.grid == NULL, "v60 H=0 should leave grid NULL");
    tow_square_free(&sq);
}

/* ── synthetic: bound checks / rejects ── */

static void test_rejects(void)
{
    unsigned char b[200];
    memset(b, 0, sizeof b);

    tow_square_t sq;
    /* NULL buffer */
    EXPECT(tow_square_parse(&sq, NULL, 200, 0x85) == 0, "NULL accepted");
    EXPECT(sq.grid == NULL && sq.valid == 0, "NULL not cleaned");
    /* too short for the version-0x85 header (needs 100) */
    EXPECT(tow_square_parse(&sq, b, 99, 0x85) == 0, "short header accepted");
    /* header fits but the declared grid overruns: W*H = 50, but only 10
     * bytes remain after the 100-byte header */
    b[0x00] = 50; b[0x04] = 1;                       /* W=50, H=1 → 50 cells */
    EXPECT(tow_square_parse(&sq, b, 110, 0x85) == 0, "grid overrun accepted");
    EXPECT(sq.grid == NULL && sq.valid == 0, "overrun not cleaned");
    /* exact fit: 100 header + 50 grid = 150 */
    size_t used = tow_square_parse(&sq, b, 150, 0x85);
    EXPECT(used == 150, "exact-fit grid consumed %zu != 150", used);
    EXPECT(sq.grid != NULL, "exact-fit grid not allocated");
    tow_square_free(&sq);
    printf("  reject paths: checks done\n");
}

/* ── member-path formatter ── */

static void test_member_path(void)
{
    char p[64];
    EXPECT(tow_member_path(p, sizeof p, 0) && !strcmp(p, "iso/towns/stadtplatz00.tow"),
           "path(0) = '%s'", p);
    EXPECT(tow_member_path(p, sizeof p, 7) && !strcmp(p, "iso/towns/stadtplatz07.tow"),
           "path(7) = '%s'", p);
    EXPECT(tow_member_path(p, sizeof p, 24) && !strcmp(p, "iso/towns/stadtplatz24.tow"),
           "path(24) = '%s'", p);
    /* %.2u is a *minimum* width — 3-digit indices pass through (stadtplatz251) */
    EXPECT(tow_member_path(p, sizeof p, 251) && !strcmp(p, "iso/towns/stadtplatz251.tow"),
           "path(251) = '%s'", p);
    /* truncation → 0 */
    char small[10];
    EXPECT(!tow_member_path(small, sizeof small, 0), "truncation not rejected");
}

int main(void)
{
    printf("== test_tow ==\n");
    test_real_tow();
    test_version_85();
    test_version_partial();
    test_version_old();
    test_rejects();
    test_member_path();

    printf("\n%d/%d checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
