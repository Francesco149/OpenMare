/*
 * test_office.c — the office (Kontor) directory chain lookup (src/office.c,
 * the read path of FUN_005308a0). See docs/findings/economy-records.md.
 *
 * Pure logic: no fixtures, no I/O. The directory below is a hand-built set of
 * per-town office chains threaded through a shared office array; every expected
 * index is derived from the chain topology. Mirrors test_worldcam.c's
 * EXPECT/main shape; runs under ASan/UBSan with the rest of the host suite.
 */
#include <stdio.h>

#include "office.h"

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

#define FREE 0xFFFFu   /* free slot: owner 0xffff, off every chain */

/*
 * 8 office slots (sentinel = 8), 3 towns, 5 merchants. Two chains:
 *   town 0 head=0:  office0{owner 2} -> office3{owner 4} -> end(8)
 *   town 1 head=1:  office1{owner 0} -> office5{owner 2} -> end(0xffff)
 *   town 2 head=8:  empty (head >= sentinel)
 * offices 2,4,6,7 are free (owner 0xffff, next 0xffff) — on no chain.
 * Merchant 2 holds an office in BOTH towns (indices 0 and 5) — the per-town
 * keying: same merchant, different office per town.
 */
enum { SENTINEL = 8, NTOWN = 3, NMERCH = 5 };

static const office_link_t OFFICES[SENTINEL] = {
    [0] = { .owner = 2, .next = 3 },       /* town 0, merchant 2 */
    [1] = { .owner = 0, .next = 5 },       /* town 1, merchant 0 */
    [2] = { .owner = FREE, .next = FREE },
    [3] = { .owner = 4, .next = SENTINEL },/* town 0, merchant 4; end == sentinel */
    [4] = { .owner = FREE, .next = FREE },
    [5] = { .owner = 2, .next = FREE },    /* town 1, merchant 2; end == 0xffff */
    [6] = { .owner = FREE, .next = FREE },
    [7] = { .owner = FREE, .next = FREE },
};

/* per-town chain heads (town+0x784). Town 2's head >= sentinel = empty. */
static const uint16_t HEADS[NTOWN] = { 0, 1, SENTINEL };

static uint16_t find(uint16_t town, uint16_t merchant)
{
    return office_find(OFFICES, SENTINEL, HEADS, NTOWN, NMERCH, town, merchant);
}

static void test_hits(void)
{
    /* town 0: merchant 2 is the head; merchant 4 is one hop down. */
    EXPECT(find(0, 2) == 0, "town0/merch2 head: got %u", find(0, 2));
    EXPECT(find(0, 4) == 3, "town0/merch4 hop:  got %u", find(0, 4));
    /* town 1: merchant 0 head, merchant 2 one hop down. */
    EXPECT(find(1, 0) == 1, "town1/merch0 head: got %u", find(1, 0));
    EXPECT(find(1, 2) == 5, "town1/merch2 hop:  got %u", find(1, 2));
}

static void test_per_town_keying(void)
{
    /* merchant 2 has an office in both towns — distinct records, keyed by the
     * town's own chain. */
    EXPECT(find(0, 2) == 0, "merch2@town0 == office0");
    EXPECT(find(1, 2) == 5, "merch2@town1 == office5");
    EXPECT(find(0, 2) != find(1, 2), "same merchant, different office per town");
}

static void test_misses(void)
{
    /* merchant present elsewhere but not in this town's chain. */
    EXPECT(find(0, 0) == OFFICE_NONE, "town0/merch0 absent");   /* merch0 is town1's */
    EXPECT(find(1, 4) == OFFICE_NONE, "town1/merch4 absent");   /* merch4 is town0's */
    /* merchant 1 & 3 hold no offices at all. */
    EXPECT(find(0, 1) == OFFICE_NONE, "merch1 has no office");
    EXPECT(find(1, 3) == OFFICE_NONE, "merch3 has no office");
    /* town 2's chain is empty (head >= sentinel). */
    EXPECT(find(2, 0) == OFFICE_NONE, "town2 empty chain");
    EXPECT(find(2, 2) == OFFICE_NONE, "town2 empty chain (merch2)");
}

static void test_bounds(void)
{
    /* town >= town_count and merchant >= merchant_count both bail to NONE
     * BEFORE any array access (retail 0x5308d1 / 0x5308df). */
    EXPECT(find(NTOWN, 0)      == OFFICE_NONE, "town == count OOB");
    EXPECT(find(NTOWN + 9, 0)  == OFFICE_NONE, "town >> count OOB");
    EXPECT(find(0, NMERCH)     == OFFICE_NONE, "merchant == count OOB");
    EXPECT(find(0, NMERCH + 9) == OFFICE_NONE, "merchant >> count OOB");
    /* a free slot's owner (0xffff) can never be a queried merchant (gated by
     * merchant_count), so free slots never match — verify no accidental hit. */
    EXPECT(find(0, 4) == 3 && OFFICES[2].owner == FREE, "free slots skipped");
}

static void test_cycle_guard(void)
{
    /* Malformed data: a 2-cycle 0 -> 1 -> 0 with owners that never match the
     * query. Retail would spin; the port's hop guard (<= sentinel) returns
     * NONE. sentinel = 4, both indices < sentinel so the walk stays "live". */
    const office_link_t cyc[4] = {
        [0] = { .owner = 3, .next = 1 },
        [1] = { .owner = 4, .next = 0 },   /* back to 0 — cycle */
        [2] = { .owner = FREE, .next = FREE },
        [3] = { .owner = FREE, .next = FREE },
    };
    const uint16_t heads[1] = { 0 };
    /* merchant 1 (< count 10) is not in the cycle → must terminate at NONE. */
    EXPECT(office_find(cyc, 4, heads, 1, 10, 0, 1) == OFFICE_NONE,
           "cycle terminates via hop guard");
    /* a merchant that IS in the cycle still resolves (guard doesn't block a
     * real early match). */
    EXPECT(office_find(cyc, 4, heads, 1, 10, 0, 3) == 0, "cycle head match");
    EXPECT(office_find(cyc, 4, heads, 1, 10, 0, 4) == 1, "cycle 2nd match");
}

static void test_single_and_boundary(void)
{
    /* single-office chain; head at the last valid index (sentinel-1). */
    office_link_t offs[4] = {
        [0] = { .owner = FREE, .next = FREE },
        [1] = { .owner = FREE, .next = FREE },
        [2] = { .owner = FREE, .next = FREE },
        [3] = { .owner = 7, .next = 4 },   /* only office; next == sentinel = end */
    };
    const uint16_t heads[1] = { 3 };       /* head at sentinel-1 boundary */
    EXPECT(office_find(offs, 4, heads, 1, 12, 0, 7) == 3, "boundary head hit");
    EXPECT(office_find(offs, 4, heads, 1, 12, 0, 6) == OFFICE_NONE, "boundary miss");
}

int main(void)
{
    test_hits();
    test_per_town_keying();
    test_misses();
    test_bounds();
    test_cycle_guard();
    test_single_and_boundary();

    if (failures) {
        fprintf(stderr, "test_office: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("test_office: all %d checks passed\n", total);
    return 0;
}
