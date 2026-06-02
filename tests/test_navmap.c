/*
 * test_navmap.c — the sea-navigation map loader (src/navmap.c, the
 * FUN_00444d30 data path). Drives navmap_load against the real extracted
 * navdata triplet (nav_matrix.dat 640×472 / nav_vec.dat N=350 /
 * matrix_int.dat 350²) plus synthetic buffers for the edge cases the real
 * fixtures can't reach: short/zero/mismatched headers, the discarded second
 * nav_vec u16, the N==0 empty map, the 8-byte-slot / 6-byte-read cell decode
 * (incl. zeroed pad), and the navmap_load fail-paths (which ASan also proves
 * free cleanly — no partial-alloc leaks).
 *
 * Pure host build under ASan/UBSan; the only I/O is slurping the fixtures via
 * OPENMARE_ROOT. Mirrors test_world.c's EXPECT/main shape.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "navmap.h"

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

/* ── fixture slurp (same as test_world.c) ── */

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

/* ── tiny growable byte buffer for synthetic files ── */

typedef struct { unsigned char *p; size_t n, cap; } buf_t;

static void put_bytes(buf_t *b, const void *src, size_t k)
{
    if (b->n + k > b->cap) {
        b->cap = b->cap ? b->cap : 64;
        while (b->n + k > b->cap) b->cap *= 2;
        b->p = realloc(b->p, b->cap);
    }
    memcpy(b->p + b->n, src, k);
    b->n += k;
}
static void put_u16(buf_t *b, uint16_t v) { put_bytes(b, &v, 2); }
static void put_u32(buf_t *b, uint32_t v) { put_bytes(b, &v, 4); }

/* ── real navdata triplet ── */

static void test_real_navmap(void)
{
    const char *base = OPENMARE_ROOT "/tests/fixtures/navmap";
    char mpath[256], vpath[256], ipath[256];
    snprintf(mpath, sizeof mpath, "%s/nav_matrix.dat", base);
    snprintf(vpath, sizeof vpath, "%s/nav_vec.dat",    base);
    snprintf(ipath, sizeof ipath, "%s/matrix_int.dat", base);

    size_t ml = 0, vl = 0, il = 0;
    unsigned char *mb = slurp(mpath, &ml);
    unsigned char *vb = slurp(vpath, &vl);
    unsigned char *ib = slurp(ipath, &il);
    if (!mb || !vb || !ib) {
        printf("  SKIP real navdata triplet (absent; `make -C tests fixtures`)\n");
        free(mb); free(vb); free(ib);
        return;
    }

    navmap_t nm;
    int ok = navmap_load(&nm, mb, ml, vb, vl, ib, il);
    EXPECT(ok, "navmap_load failed");
    if (ok) {
        EXPECT(nm.ready == 1, "ready flag not set");
        EXPECT(nm.width == 640 && nm.height == 472,
               "nav_matrix dims %ux%u", nm.width, nm.height);
        EXPECT(nm.n_points == 350, "n_points %u != 350", nm.n_points);

        /* grid: byte region map (spot bytes from the real file) */
        EXPECT(nm.grid != NULL, "grid not allocated");
        if (nm.grid) {
            EXPECT(nm.grid[0] == 0 && nm.grid[100] == 0,
                   "grid[0]=%u grid[100]=%u", nm.grid[0], nm.grid[100]);
            EXPECT(nm.grid[(size_t)640 * 472 - 1] == 1,
                   "grid[last]=%u != 1", nm.grid[(size_t)640 * 472 - 1]);
        }

        /* vec: N packed u32 nav-point cells */
        EXPECT(nm.vec != NULL, "vec not allocated");
        if (nm.vec) {
            EXPECT(nm.vec[0] == 131698u, "vec[0]=%u", nm.vec[0]);
            EXPECT(nm.vec[1] == 197037u, "vec[1]=%u", nm.vec[1]);
            EXPECT(nm.vec[349] == 29491240u, "vec[349]=%u", nm.vec[349]);
        }

        /* matrix: N×N 8-byte cells, 6 disk bytes split a(u32)/b(u16) */
        EXPECT(nm.matrix != NULL, "matrix not allocated");
        if (nm.matrix) {
            EXPECT(nm.matrix[0][0].a == 0 && nm.matrix[0][0].b == 0,
                   "cell[0][0]=(%u,%u)", nm.matrix[0][0].a, nm.matrix[0][0].b);
            EXPECT(nm.matrix[1][0].a == 19134248u && nm.matrix[1][0].b == 27,
                   "cell[1][0]=(%u,%u)", nm.matrix[1][0].a, nm.matrix[1][0].b);
            EXPECT(nm.matrix[0][1].a == 19134248u && nm.matrix[0][1].b == 9,
                   "cell[0][1]=(%u,%u)", nm.matrix[0][1].a, nm.matrix[0][1].b);
            EXPECT(nm.matrix[349][349].a == 0 && nm.matrix[349][349].b == 349,
                   "cell[349][349]=(%u,%u)",
                   nm.matrix[349][349].a, nm.matrix[349][349].b);
            /* pad bytes are zeroed */
            EXPECT(nm.matrix[1][0]._pad[0] == 0 && nm.matrix[1][0]._pad[1] == 0,
                   "pad not zeroed");
        }
    }
    navmap_free(&nm);
    /* navmap_free zeroes; a second call must be a safe no-op */
    navmap_free(&nm);
    EXPECT(nm.grid == NULL && nm.vec == NULL && nm.matrix == NULL
           && nm.n_points == 0, "navmap_free didn't zero");

    free(mb); free(vb); free(ib);
    printf("  real navdata: checks done\n");
}

/* ── nav_matrix_parse edge cases ── */

static void test_nav_matrix(void)
{
    navmap_t nm = {0};

    /* valid 3×2: header + 6 region bytes */
    {
        buf_t b = {0};
        put_u16(&b, 3); put_u16(&b, 2);
        for (int i = 0; i < 6; i++) put_bytes(&b, (unsigned char[]){ (unsigned char)(i + 10) }, 1);
        EXPECT(nav_matrix_parse(b.p, b.n, &nm), "valid 3x2 rejected");
        EXPECT(nm.width == 3 && nm.height == 2, "dims %ux%u", nm.width, nm.height);
        EXPECT(nm.grid && nm.grid[0] == 10 && nm.grid[5] == 15, "grid contents");
        free(nm.grid); nm.grid = NULL;
        free(b.p);
    }
    /* too short (< 4-byte header) */
    {
        unsigned char tiny[3] = {1, 0, 2};
        EXPECT(!nav_matrix_parse(tiny, sizeof tiny, &nm), "short header accepted");
        EXPECT(nm.grid == NULL, "grid set on failure");
    }
    /* W==0 / H==0 */
    {
        buf_t b = {0};
        put_u16(&b, 0); put_u16(&b, 2);
        EXPECT(!nav_matrix_parse(b.p, b.n, &nm), "W==0 accepted");
        free(b.p);
        buf_t b2 = {0};
        put_u16(&b2, 2); put_u16(&b2, 0);
        EXPECT(!nav_matrix_parse(b2.p, b2.n, &nm), "H==0 accepted");
        free(b2.p);
    }
    /* payload length mismatch (W*H != len-4) */
    {
        buf_t b = {0};
        put_u16(&b, 3); put_u16(&b, 3);     /* expects 9 bytes */
        for (int i = 0; i < 5; i++) put_bytes(&b, (unsigned char[]){0}, 1);
        EXPECT(!nav_matrix_parse(b.p, b.n, &nm), "short payload accepted");
        free(b.p);
    }
    /* NULL buffer */
    EXPECT(!nav_matrix_parse(NULL, 0, &nm), "NULL accepted");
    printf("  nav_matrix: checks done\n");
}

/* ── nav_vec_parse edge cases ── */

static void test_nav_vec(void)
{
    navmap_t nm = {0};

    /* valid N=2; the second header u16 is non-zero and must be ignored */
    {
        buf_t b = {0};
        put_u16(&b, 2); put_u16(&b, 0xBEEF);
        put_u32(&b, 0x11223344); put_u32(&b, 0x55667788);
        EXPECT(nav_vec_parse(b.p, b.n, &nm), "valid N=2 rejected");
        EXPECT(nm.n_points == 2, "n_points %u", nm.n_points);
        EXPECT(nm.vec && nm.vec[0] == 0x11223344u && nm.vec[1] == 0x55667788u,
               "vec contents");
        free(nm.vec); nm.vec = NULL;
        free(b.p);
    }
    /* N==0: empty map, vec is a non-NULL stub */
    {
        buf_t b = {0};
        put_u16(&b, 0); put_u16(&b, 0);
        EXPECT(nav_vec_parse(b.p, b.n, &nm), "N==0 rejected");
        EXPECT(nm.n_points == 0 && nm.vec != NULL, "N==0 vec stub");
        free(nm.vec); nm.vec = NULL;
        free(b.p);
    }
    /* too short / mismatch */
    {
        unsigned char tiny[3] = {2, 0, 0};
        EXPECT(!nav_vec_parse(tiny, sizeof tiny, &nm), "short header accepted");
        buf_t b = {0};
        put_u16(&b, 2); put_u16(&b, 0);
        put_u32(&b, 1);                       /* only 1 of 2 cells */
        EXPECT(!nav_vec_parse(b.p, b.n, &nm), "short payload accepted");
        free(b.p);
    }
    EXPECT(!nav_vec_parse(NULL, 0, &nm), "NULL accepted");
    printf("  nav_vec: checks done\n");
}

/* ── matrix_int_parse edge cases ── */

static void test_matrix_int(void)
{
    /* valid 2×2: 4 cells × 6 disk bytes, decoded into 8-byte slots */
    {
        navmap_t nm = {0};
        nm.n_points = 2;
        buf_t b = {0};
        /* cell order row-major; a=u32, b=u16 */
        uint32_t a[4] = {0, 10, 20, 0};
        uint16_t bb[4] = {0, 1, 2, 3};
        for (int k = 0; k < 4; k++) { put_u32(&b, a[k]); put_u16(&b, bb[k]); }
        EXPECT(matrix_int_parse(b.p, b.n, &nm), "valid 2x2 rejected");
        EXPECT(nm.matrix != NULL, "matrix not allocated");
        if (nm.matrix) {
            EXPECT(nm.matrix[0][0].a == 0  && nm.matrix[0][0].b == 0, "c00");
            EXPECT(nm.matrix[0][1].a == 10 && nm.matrix[0][1].b == 1, "c01");
            EXPECT(nm.matrix[1][0].a == 20 && nm.matrix[1][0].b == 2, "c10");
            EXPECT(nm.matrix[1][1].a == 0  && nm.matrix[1][1].b == 3, "c11");
            EXPECT(nm.matrix[1][1]._pad[0] == 0 && nm.matrix[1][1]._pad[1] == 0,
                   "pad not zeroed");
        }
        navmap_free(&nm);
        free(b.p);
    }
    /* N==0: empty, len must be 0, matrix stays NULL */
    {
        navmap_t nm = {0};
        nm.n_points = 0;
        EXPECT(matrix_int_parse(NULL, 0, &nm), "N==0 len==0 rejected");
        EXPECT(nm.matrix == NULL, "N==0 matrix not NULL");
        navmap_free(&nm);
    }
    /* len mismatch (N²×6) */
    {
        navmap_t nm = {0};
        nm.n_points = 2;                      /* expects 24 bytes */
        unsigned char buf[20] = {0};
        EXPECT(!matrix_int_parse(buf, sizeof buf, &nm), "wrong len accepted");
        EXPECT(nm.matrix == NULL, "matrix set on failure");
        navmap_free(&nm);
    }
    printf("  matrix_int: checks done\n");
}

/* ── navmap_load fail-paths (ASan proves clean frees) ── */

static void build_matrix(buf_t *b, uint16_t W, uint16_t H)
{
    put_u16(b, W); put_u16(b, H);
    for (uint32_t i = 0; i < (uint32_t)W * H; i++)
        put_bytes(b, (unsigned char[]){ (unsigned char)i }, 1);
}
static void build_vec(buf_t *b, uint16_t N)
{
    put_u16(b, N); put_u16(b, 0);
    for (uint16_t i = 0; i < N; i++) put_u32(b, 0x1000 + i);
}
static void build_intmat(buf_t *b, uint16_t N)
{
    for (uint32_t k = 0; k < (uint32_t)N * N; k++) { put_u32(b, k); put_u16(b, (uint16_t)k); }
}

static void test_load_failpaths(void)
{
    buf_t m = {0}, v = {0}, im = {0};
    build_matrix(&m, 2, 2);
    build_vec(&v, 3);
    build_intmat(&im, 3);

    /* all good → success */
    {
        navmap_t nm;
        EXPECT(navmap_load(&nm, m.p, m.n, v.p, v.n, im.p, im.n), "good load failed");
        EXPECT(nm.width == 2 && nm.n_points == 3 && nm.ready, "good load fields");
        navmap_free(&nm);
    }
    /* bad matrix → 0, fully freed (matrix never reached) */
    {
        navmap_t nm;
        EXPECT(!navmap_load(&nm, m.p, m.n - 1, v.p, v.n, im.p, im.n),
               "bad matrix accepted");
        EXPECT(nm.grid == NULL && nm.ready == 0, "bad-matrix not cleaned");
    }
    /* bad vec → 0 (matrix parsed then freed) */
    {
        navmap_t nm;
        EXPECT(!navmap_load(&nm, m.p, m.n, v.p, v.n - 1, im.p, im.n),
               "bad vec accepted");
        EXPECT(nm.grid == NULL && nm.vec == NULL, "bad-vec not cleaned");
    }
    /* bad matrix_int (N mismatch) → 0 (matrix+vec parsed then freed) */
    {
        navmap_t nm;
        EXPECT(!navmap_load(&nm, m.p, m.n, v.p, v.n, im.p, im.n - 6),
               "bad matrix_int accepted");
        EXPECT(nm.grid == NULL && nm.vec == NULL && nm.matrix == NULL,
               "bad-matrix_int not cleaned");
    }

    free(m.p); free(v.p); free(im.p);
    printf("  load fail-paths: checks done\n");
}

int main(void)
{
    printf("== test_navmap ==\n");
    test_real_navmap();
    test_nav_matrix();
    test_nav_vec();
    test_matrix_int();
    test_load_failpaths();

    printf("\n%d/%d checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
