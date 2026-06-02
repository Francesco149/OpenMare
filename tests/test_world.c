/*
 * test_world.c — the per-town world-load core (src/world.c, the FUN_0058eb30
 * data path). Drives world_load_town against the real extracted town-0
 * triplet (0.town 128×226 / 0.spawn / 0.nodes) plus synthetic buffers for
 * the cases the real fixtures can't reach: the member-path format, a
 * town-only load (no spawn/nodes), out-of-range ids, the id-4 flag array
 * (present / absent / zero-node), and a malformed .town.
 *
 * Pure host build under ASan/UBSan; the only I/O is slurping the fixtures
 * via OPENMARE_ROOT. Mirrors test_townrec.c's EXPECT/main shape. ASan also
 * proves the fail paths free cleanly (no partial-alloc leaks).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "world.h"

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

/* ── fixture slurp (same as test_townrec.c) ── */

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
static void put_i32(buf_t *b, int32_t v)  { put_bytes(b, &v, 4); }
static void put_u16(buf_t *b, uint16_t v) { put_bytes(b, &v, 2); }

/* Build a minimal valid .town: tag, W, H, two W*H*4 layers, 16-byte
 * trailer. Cells are filled with a recognisable pattern so a future render
 * test could check them; world_load_town only cares about dims here. */
static void build_town(buf_t *b, int32_t W, int32_t H,
                       int32_t ta, int32_t tb, int32_t tc, int32_t td)
{
    put_u16(b, 0x0100);
    put_i32(b, W);
    put_i32(b, H);
    for (int layer = 0; layer < 2; layer++)
        for (int32_t i = 0; i < W * H; i++)
            put_i32(b, (layer << 16) | i);
    put_i32(b, ta); put_i32(b, tb); put_i32(b, tc); put_i32(b, td);
}

/* ── world_member_path (pure) ── */

static void test_member_path(void)
{
    char out[64];
    int n;

    n = world_member_path(out, sizeof out, "iso/towns", 0, "town");
    EXPECT(n == 16 && strcmp(out, "iso/towns/0.town") == 0,
           "got n=%d \"%s\"", n, out);

    n = world_member_path(out, sizeof out, "iso/towns", 12, "spawn");
    EXPECT(strcmp(out, "iso/towns/12.spawn") == 0, "got \"%s\"", out);

    n = world_member_path(out, sizeof out, "iso/towns", 7, "nodes");
    EXPECT(strcmp(out, "iso/towns/7.nodes") == 0, "got \"%s\"", out);

    /* forward slash, never backslash (quirk-checked vs the EXE string) */
    EXPECT(strchr(out, '\\') == NULL, "stray backslash in \"%s\"", out);

    /* truncation → -1 and a valid empty string */
    char tiny[8];
    n = world_member_path(tiny, sizeof tiny, "iso/towns", 0, "town");
    EXPECT(n == -1 && tiny[0] == '\0', "expected truncation, got n=%d", n);

    printf("  member_path: checks done\n");
}

/* ── real town-0 triplet ── */

static void test_real_world(void)
{
    const char *base = OPENMARE_ROOT "/tests/fixtures/town";
    char tpath[256], spath[256], npath[256];
    snprintf(tpath, sizeof tpath, "%s/0.town", base);
    snprintf(spath, sizeof spath, "%s/0.spawn", base);
    snprintf(npath, sizeof npath, "%s/0.nodes", base);

    size_t tl = 0, sl = 0, nl = 0;
    unsigned char *tb = slurp(tpath, &tl);
    unsigned char *sb = slurp(spath, &sl);
    unsigned char *nb = slurp(npath, &nl);
    if (!tb || !sb || !nb) {
        printf("  SKIP real town-0 triplet (absent; `make -C tests fixtures`)\n");
        free(tb); free(sb); free(nb);
        return;
    }

    world_t w;
    int ok = world_load_town(&w, 0, tb, tl, sb, sl, nb, nl);
    EXPECT(ok, "world_load_town(0) failed");
    if (ok) {
        EXPECT(w.width == 128 && w.height == 226,
               "dims %dx%d", w.width, w.height);
        EXPECT(w.overlay != NULL, "overlay not allocated");
        /* overlay is zeroed scratch */
        int zeroed = 1;
        for (size_t i = 0; i < (size_t)w.width * w.height; i++)
            if (w.overlay[i] != 0) { zeroed = 0; break; }
        EXPECT(zeroed, "overlay not zeroed");

        /* spawn buckets ids 0..4, counts 17,15,1,10,18 */
        static const uint32_t exp_spawn[5] = {17, 15, 1, 10, 18};
        for (int id = 0; id < 5; id++) {
            EXPECT(w.spawn_by_id[id] != NULL, "spawn id %d missing", id);
            if (w.spawn_by_id[id]) {
                EXPECT(w.spawn_by_id[id]->id == id, "spawn slot %d tags id %d",
                       id, w.spawn_by_id[id]->id);
                EXPECT(w.spawn_by_id[id]->count == exp_spawn[id],
                       "spawn id %d count %u != %u", id,
                       w.spawn_by_id[id]->count, exp_spawn[id]);
            }
        }

        /* nodes groups ids 0..4, node_counts 24,3,3,1,29 */
        static const uint32_t exp_nodes[5] = {24, 3, 3, 1, 29};
        for (int id = 0; id < 5; id++) {
            EXPECT(w.nodes_by_id[id] != NULL, "nodes id %d missing", id);
            if (w.nodes_by_id[id])
                EXPECT(w.nodes_by_id[id]->n_nodes == exp_nodes[id],
                       "nodes id %d n_nodes %u != %u", id,
                       w.nodes_by_id[id]->n_nodes, exp_nodes[id]);
        }
        EXPECT(w.nodes_by_id[5] == NULL, "nodes id-5 slot should be empty");

        /* id-4 flag array: 29 bytes, all 1 */
        EXPECT(w.node4_flags != NULL, "node4_flags not allocated");
        if (w.node4_flags && w.nodes_by_id[4]) {
            int all_one = 1;
            for (uint32_t i = 0; i < w.nodes_by_id[4]->n_nodes; i++)
                if (w.node4_flags[i] != 1) { all_one = 0; break; }
            EXPECT(all_one, "node4_flags not all 1");
        }
    }
    world_free(&w);
    /* world_free zeroes; a second call must be a safe no-op */
    world_free(&w);
    EXPECT(w.overlay == NULL && w.town.width == 0, "world_free didn't zero");

    free(tb); free(sb); free(nb);
    printf("  real town-0: checks done\n");
}

/* ── synthetic edge cases ── */

static void test_synthetic(void)
{
    buf_t town = {0};
    build_town(&town, 2, 2, 67, 74, 0, 0);

    /* town-only load: no spawn/nodes → empty sets, overlay present */
    {
        world_t w;
        int ok = world_load_town(&w, 0, town.p, town.n, NULL, 0, NULL, 0);
        EXPECT(ok, "town-only load failed");
        EXPECT(w.width == 2 && w.height == 2, "dims %dx%d", w.width, w.height);
        EXPECT(w.overlay != NULL, "overlay missing on town-only");
        EXPECT(w.spawn.n_groups == 0 && w.nodes.n_groups == 0,
               "expected empty spawn/nodes");
        EXPECT(w.node4_flags == NULL, "node4_flags should be NULL (no nodes)");
        for (int i = 0; i < WORLD_SPAWN_IDS; i++)
            EXPECT(w.spawn_by_id[i] == NULL, "spawn slot %d should be NULL", i);
        world_free(&w);
    }

    /* spawn id out of range (5 ≥ WORLD_SPAWN_IDS) → fail + zeroed */
    {
        buf_t s = {0};
        put_i32(&s, 5); put_i32(&s, 0);   /* id=5, count=0 */
        world_t w;
        int ok = world_load_town(&w, 0, town.p, town.n, s.p, s.n, NULL, 0);
        EXPECT(!ok, "spawn id-5 should be rejected");
        EXPECT(w.width == 0 && w.overlay == NULL, "world not zeroed after fail");
        world_free(&w);
        free(s.p);
    }

    /* nodes id out of range (6 ≥ WORLD_NODE_IDS) → fail */
    {
        buf_t n = {0};
        put_i32(&n, 6); put_i32(&n, 0);   /* id=6, node_count=0 */
        world_t w;
        int ok = world_load_town(&w, 0, town.p, town.n, NULL, 0, n.p, n.n);
        EXPECT(!ok, "nodes id-6 should be rejected");
        world_free(&w);
        free(n.p);
    }

    /* id-4 with zero nodes → no flag array */
    {
        buf_t n = {0};
        put_i32(&n, 4); put_i32(&n, 0);   /* id=4, node_count=0 */
        world_t w;
        int ok = world_load_town(&w, 0, town.p, town.n, NULL, 0, n.p, n.n);
        EXPECT(ok, "id-4 zero-node load failed");
        EXPECT(w.nodes_by_id[4] != NULL, "id-4 group missing");
        EXPECT(w.node4_flags == NULL, "id-4 zero-node should have no flags");
        world_free(&w);
        free(n.p);
    }

    /* id-4 with two empty nodes → 2-byte flag array, both 1 */
    {
        buf_t n = {0};
        put_i32(&n, 4); put_i32(&n, 2);   /* id=4, node_count=2 */
        put_i32(&n, 0);                   /* node 0: pair_count=0 */
        put_i32(&n, 0);                   /* node 1: pair_count=0 */
        world_t w;
        int ok = world_load_town(&w, 0, town.p, town.n, NULL, 0, n.p, n.n);
        EXPECT(ok, "id-4 two-node load failed");
        EXPECT(w.node4_flags != NULL, "id-4 flags missing");
        if (w.node4_flags && w.nodes_by_id[4]) {
            EXPECT(w.nodes_by_id[4]->n_nodes == 2, "expected 2 nodes");
            EXPECT(w.node4_flags[0] == 1 && w.node4_flags[1] == 1,
                   "flags not both 1");
        }
        world_free(&w);
        free(n.p);
    }

    /* a non-id-4 group leaves node4_flags NULL */
    {
        buf_t n = {0};
        put_i32(&n, 2); put_i32(&n, 1);   /* id=2, node_count=1 */
        put_i32(&n, 0);                   /* node 0: pair_count=0 */
        world_t w;
        int ok = world_load_town(&w, 0, town.p, town.n, NULL, 0, n.p, n.n);
        EXPECT(ok, "id-2 load failed");
        EXPECT(w.node4_flags == NULL, "id-2 should not allocate flags");
        EXPECT(w.nodes_by_id[2] != NULL && w.nodes_by_id[4] == NULL,
               "id table misrouted");
        world_free(&w);
        free(n.p);
    }

    /* malformed .town (truncated header) → fail */
    {
        world_t w;
        unsigned char bad[4] = {0};
        int ok = world_load_town(&w, 0, bad, sizeof bad, NULL, 0, NULL, 0);
        EXPECT(!ok, "malformed .town should fail");
        world_free(&w);
    }

    free(town.p);
    printf("  synthetic: checks done\n");
}

int main(void)
{
    printf("test_world: per-town world-load core (FUN_0058eb30)\n");
    test_member_path();
    test_real_world();
    test_synthetic();
    printf("  %d/%d checks passed (%d failed)\n",
           total - failures, total, failures);
    return failures ? 1 : 0;
}
