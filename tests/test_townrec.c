/*
 * test_townrec.c — the `.spawn` / `.nodes` town record-list parsers
 * (src/townrec.c, the FUN_0058eb30 inner-loop ports). Drives the two
 * byte-verified formats against the real extracted `iso\towns\0.spawn`
 * (528 B, flat) and `iso\towns\0.nodes` (2704 B, nested) plus synthetic
 * buffers for the edge cases the real fixtures can't exercise: empty
 * files, zero-count records, and every truncation point.
 *
 * Pure host build under ASan/UBSan; the only I/O is slurping the fixtures
 * via OPENMARE_ROOT. Mirrors test_town.c's EXPECT/main shape. The expected
 * record values were dumped straight from the real files (see
 * tools/extract + the dump in save-load.md).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "townrec.h"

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

/* ── fixture slurp (same as test_town.c) ── */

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

/* ── tiny growable byte buffer for synthetic record lists ── */

typedef struct { unsigned char *p; size_t n, cap; } buf_t;

static void put_i32(buf_t *b, int32_t v)
{
    if (b->n + 4 > b->cap) {
        b->cap = b->cap ? b->cap * 2 : 64;
        b->p   = realloc(b->p, b->cap);
    }
    memcpy(b->p + b->n, &v, 4);
    b->n += 4;
}

/* ── the real 0.spawn (flat) ── */

static void test_real_spawn(void)
{
    const char *path = OPENMARE_ROOT "/tests/fixtures/town/0.spawn";
    size_t len = 0;
    unsigned char *buf = slurp(path, &len);
    if (!buf) {
        printf("  SKIP real 0.spawn fixture (absent; `make -C tests "
               "fixtures` to extract from vendor/original)\n");
        return;
    }
    EXPECT(len == 528, "fixture len = %zu (expected 528)", len);

    spawn_t s;
    int ok = spawn_parse(buf, len, &s);
    EXPECT(ok == 1, "spawn_parse(0.spawn) failed");
    if (ok) {
        EXPECT(s.n_groups == 5, "n_groups = %u (expected 5)", s.n_groups);
        /* ids dense 0..4, counts 17,15,1,10,18 */
        const int32_t  ids[5]    = {0, 1, 2, 3, 4};
        const uint32_t counts[5] = {17, 15, 1, 10, 18};
        for (uint32_t g = 0; g < s.n_groups && g < 5; g++) {
            EXPECT(s.groups[g].id == ids[g],
                   "group %u id = %d (expected %d)", g, s.groups[g].id, ids[g]);
            EXPECT(s.groups[g].count == counts[g],
                   "group %u count = %u (expected %u)",
                   g, s.groups[g].count, counts[g]);
        }
        /* spot-check first/last pairs of a few buckets (dumped values) */
        EXPECT(s.groups[0].pairs[0].a == 32 && s.groups[0].pairs[0].b == 45,
               "g0 first pair = (%d,%d) (expected (32,45))",
               s.groups[0].pairs[0].a, s.groups[0].pairs[0].b);
        EXPECT(s.groups[0].pairs[16].a == 76 && s.groups[0].pairs[16].b == 206,
               "g0 last pair = (%d,%d) (expected (76,206))",
               s.groups[0].pairs[16].a, s.groups[0].pairs[16].b);
        EXPECT(s.groups[2].count == 1 &&
               s.groups[2].pairs[0].a == 62 && s.groups[2].pairs[0].b == 84,
               "g2 single pair wrong");
        EXPECT(s.groups[4].pairs[0].a == 5 && s.groups[4].pairs[0].b == 74 &&
               s.groups[4].pairs[17].a == 120 && s.groups[4].pairs[17].b == 208,
               "g4 first/last pair wrong");
        spawn_free(&s);
    }
    free(buf);
}

/* ── the real 0.nodes (nested) ── */

static void test_real_nodes(void)
{
    const char *path = OPENMARE_ROOT "/tests/fixtures/town/0.nodes";
    size_t len = 0;
    unsigned char *buf = slurp(path, &len);
    if (!buf) {
        printf("  SKIP real 0.nodes fixture (absent; `make -C tests "
               "fixtures` to extract from vendor/original)\n");
        return;
    }
    EXPECT(len == 2704, "fixture len = %zu (expected 2704)", len);

    nodes_t nd;
    int ok = nodes_parse(buf, len, &nd);
    EXPECT(ok == 1, "nodes_parse(0.nodes) failed");
    if (ok) {
        EXPECT(nd.n_groups == 5, "n_groups = %u (expected 5)", nd.n_groups);
        const int32_t  ids[5]    = {0, 1, 2, 3, 4};
        const uint32_t nnodes[5] = {24, 3, 3, 1, 29};
        for (uint32_t g = 0; g < nd.n_groups && g < 5; g++) {
            EXPECT(nd.groups[g].id == ids[g],
                   "group %u id = %d (expected %d)",
                   g, nd.groups[g].id, ids[g]);
            EXPECT(nd.groups[g].n_nodes == nnodes[g],
                   "group %u n_nodes = %u (expected %u)",
                   g, nd.groups[g].n_nodes, nnodes[g]);
        }
        /* g0 node0: 6 pairs, first (2193,10), last (2363,516) */
        node_t *n0 = &nd.groups[0].nodes[0];
        EXPECT(n0->count == 6, "g0n0 count = %u (expected 6)", n0->count);
        EXPECT(n0->pairs[0].a == 2193 && n0->pairs[0].b == 10,
               "g0n0 first = (%d,%d) (expected (2193,10))",
               n0->pairs[0].a, n0->pairs[0].b);
        EXPECT(n0->pairs[5].a == 2363 && n0->pairs[5].b == 516,
               "g0n0 last = (%d,%d) (expected (2363,516))",
               n0->pairs[5].a, n0->pairs[5].b);
        /* g0 last node (idx 23): 3 pairs, first (561,10) */
        node_t *n0last = &nd.groups[0].nodes[23];
        EXPECT(n0last->count == 3 &&
               n0last->pairs[0].a == 561 && n0last->pairs[0].b == 10,
               "g0 last node wrong (count=%u first=(%d,%d))",
               n0last->count, n0last->pairs[0].a, n0last->pairs[0].b);
        /* g3 (id=3): single node, 4 pairs, first (2533,648) */
        EXPECT(nd.groups[3].n_nodes == 1 &&
               nd.groups[3].nodes[0].count == 4 &&
               nd.groups[3].nodes[0].pairs[0].a == 2533 &&
               nd.groups[3].nodes[0].pairs[0].b == 648,
               "g3 single node wrong");
        /* g4 (id=4 — the runtime-flag bucket): 29 nodes, node0 5 pairs,
         * first (3774,263); last node 2 pairs, first (4199,384) */
        EXPECT(nd.groups[4].n_nodes == 29, "g4 n_nodes = %u (expected 29)",
               nd.groups[4].n_nodes);
        EXPECT(nd.groups[4].nodes[0].count == 5 &&
               nd.groups[4].nodes[0].pairs[0].a == 3774 &&
               nd.groups[4].nodes[0].pairs[0].b == 263,
               "g4 node0 wrong");
        EXPECT(nd.groups[4].nodes[28].count == 2 &&
               nd.groups[4].nodes[28].pairs[0].a == 4199 &&
               nd.groups[4].nodes[28].pairs[0].b == 384,
               "g4 last node wrong");
        nodes_free(&nd);
    }
    free(buf);
}

/* ── spawn: synthetic order + zero-count + empty ── */

static void test_spawn_synthetic(void)
{
    spawn_t s;

    /* empty file → 0 groups, success (retail skips a zero-length file) */
    EXPECT(spawn_parse("", 0, &s) == 1, "empty spawn should succeed");
    EXPECT(s.n_groups == 0 && s.groups == NULL, "empty spawn not empty");
    spawn_free(&s);

    /* two groups, second with count 0; verify file order + the zero
     * bucket has a NULL pair array */
    buf_t b = {0};
    put_i32(&b, 7);  put_i32(&b, 2);            /* id 7, 2 pairs */
    put_i32(&b, 10); put_i32(&b, 11);
    put_i32(&b, 12); put_i32(&b, 13);
    put_i32(&b, 9);  put_i32(&b, 0);            /* id 9, 0 pairs */
    EXPECT(spawn_parse(b.p, b.n, &s) == 1, "2-group spawn failed");
    EXPECT(s.n_groups == 2, "n_groups = %u (expected 2)", s.n_groups);
    EXPECT(s.groups[0].id == 7 && s.groups[0].count == 2,
           "g0 header wrong");
    EXPECT(s.groups[0].pairs[0].a == 10 && s.groups[0].pairs[0].b == 11 &&
           s.groups[0].pairs[1].a == 12 && s.groups[0].pairs[1].b == 13,
           "g0 pairs wrong");
    EXPECT(s.groups[1].id == 9 && s.groups[1].count == 0 &&
           s.groups[1].pairs == NULL, "zero-count group should hold NULL");
    spawn_free(&s);
    free(b.p);
}

/* ── spawn: truncation points fail cleanly ── */

static void test_spawn_malformed(void)
{
    spawn_t s;

    EXPECT(spawn_parse(NULL, 4, &s) == 0, "NULL buf (len>0) should fail");
    EXPECT(s.groups == NULL, "failed parse left allocs");

    /* header truncated (4 of 8 bytes) */
    buf_t b = {0};
    put_i32(&b, 3);
    EXPECT(spawn_parse(b.p, b.n, &s) == 0, "half header should fail");
    free(b.p); b = (buf_t){0};

    /* count says 3 pairs but only 1 present */
    put_i32(&b, 0); put_i32(&b, 3);
    put_i32(&b, 1); put_i32(&b, 2);
    EXPECT(spawn_parse(b.p, b.n, &s) == 0, "truncated payload should fail");
    EXPECT(s.groups == NULL && s.n_groups == 0,
           "failed parse left state");
    free(b.p);
}

/* ── nodes: synthetic nesting + zero counts + empty ── */

static void test_nodes_synthetic(void)
{
    nodes_t nd;

    EXPECT(nodes_parse("", 0, &nd) == 1, "empty nodes should succeed");
    EXPECT(nd.n_groups == 0 && nd.groups == NULL, "empty nodes not empty");
    nodes_free(&nd);

    /* group id 4, 2 nodes: node0 has 1 pair, node1 has 0 pairs; then a
     * second group id 0 with 0 nodes. */
    buf_t b = {0};
    put_i32(&b, 4);  put_i32(&b, 2);            /* id 4, 2 nodes */
    put_i32(&b, 1);  put_i32(&b, 100); put_i32(&b, 101);  /* node0: 1 pair */
    put_i32(&b, 0);                              /* node1: 0 pairs */
    put_i32(&b, 0);  put_i32(&b, 0);            /* id 0, 0 nodes */
    EXPECT(nodes_parse(b.p, b.n, &nd) == 1, "nested nodes failed");
    EXPECT(nd.n_groups == 2, "n_groups = %u (expected 2)", nd.n_groups);
    EXPECT(nd.groups[0].id == 4 && nd.groups[0].n_nodes == 2,
           "g0 header wrong");
    EXPECT(nd.groups[0].nodes[0].count == 1 &&
           nd.groups[0].nodes[0].pairs[0].a == 100 &&
           nd.groups[0].nodes[0].pairs[0].b == 101, "g0n0 wrong");
    EXPECT(nd.groups[0].nodes[1].count == 0 &&
           nd.groups[0].nodes[1].pairs == NULL,
           "g0n1 zero-pair node should hold NULL");
    EXPECT(nd.groups[1].id == 0 && nd.groups[1].n_nodes == 0 &&
           nd.groups[1].nodes == NULL, "g1 zero-node group wrong");
    nodes_free(&nd);
    free(b.p);
}

/* ── nodes: truncation points fail cleanly ── */

static void test_nodes_malformed(void)
{
    nodes_t nd;

    EXPECT(nodes_parse(NULL, 8, &nd) == 0, "NULL buf (len>0) should fail");
    EXPECT(nd.groups == NULL, "failed parse left allocs");

    /* group header truncated */
    buf_t b = {0};
    put_i32(&b, 1);
    EXPECT(nodes_parse(b.p, b.n, &nd) == 0, "half group header should fail");
    free(b.p); b = (buf_t){0};

    /* group claims 2 nodes; first node header missing */
    put_i32(&b, 0); put_i32(&b, 2);
    EXPECT(nodes_parse(b.p, b.n, &nd) == 0, "missing node header should fail");
    EXPECT(nd.groups == NULL, "failed parse left state");
    free(b.p); b = (buf_t){0};

    /* node claims 5 pairs but only 1 present */
    put_i32(&b, 0); put_i32(&b, 1);            /* 1 node */
    put_i32(&b, 5);                             /* node: 5 pairs… */
    put_i32(&b, 1); put_i32(&b, 2);            /* …only 1 here */
    EXPECT(nodes_parse(b.p, b.n, &nd) == 0, "truncated node payload should fail");
    EXPECT(nd.groups == NULL && nd.n_groups == 0, "failed parse left state");
    free(b.p);
}

int main(void)
{
    printf("test_townrec: .spawn/.nodes record-list parsers (FUN_0058eb30)\n");
    test_real_spawn();
    test_real_nodes();
    test_spawn_synthetic();
    test_spawn_malformed();
    test_nodes_synthetic();
    test_nodes_malformed();

    printf("  %d/%d checks passed\n", total - failures, total);
    if (failures) {
        fprintf(stderr, "test_townrec: %d FAILURE(S)\n", failures);
        return 1;
    }
    return 0;
}
