/* test_career.c — the Hanse standing score (FUN_004f73d0) and the held Alderman mission (FUN_004ec694), src/career.c,
 * on a synthetic world. Retail parity is the rhost shadow's job; this pins the shape (terms, flags, the walk). */
#include "career.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define EXPECT(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s — ", #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t towns[3 * GAMEWORLD_TOWN_STRIDE], merchants[2 * GAMEWORLD_MERCHANT_STRIDE], pool[8 * SCHED_REC];
static void wf(uint8_t *p, unsigned o, float v) { memcpy(p + o, &v, 4); }
static void w32(uint8_t *p, unsigned o, uint32_t v) { memcpy(p + o, &v, 4); }
static void w16(uint8_t *p, unsigned o, uint16_t v) { memcpy(p + o, &v, 2); }
static void rec(unsigned i, uint16_t next, uint16_t type, uint8_t taker) { w16(pool + i * SCHED_REC, 4, next); w16(pool + i * SCHED_REC, 6, type); pool[i * SCHED_REC + 13] = taker; }

int main(void)
{
    printf("test_career: the Hanse score (FUN_004f73d0), the held mission (FUN_004ec694)\n");
    gameworld_t gw = { 0 };
    gw.towns = towns; gw.merchants = merchants; gw.town_count = 3; gw.merchant_count = 2;
    uint8_t *m = merchants + GAMEWORLD_MERCHANT_STRIDE;   /* merchant 1 */
    wf(m, MERCH_REP0, 50.0f);
    for (unsigned t = 0; t < 3; t++) {
        wf(m, MERCH_TOWN_STABLE + 12 * t, 1.0f + t);   /* 1 2 3 */
        wf(m, MERCH_TOWN_SOCIAL + 12 * t, 0.5f);
        wf(m, MERCH_TOWN_FAVOUR + 12 * t, 10.0f * (t + 1)); /* 10 20 30 */
    }
    w32(towns + 2 * GAMEWORLD_TOWN_STRIDE, TOWN_FLAGS, 0x40);  /* only town 2 counts its stable + social */
    /* 2·(50 − 1 − 10 − 0.5) = 77; + 10 + 20 + 30 = 137; + town 2's 3 + 0.5 = 140.5 → 140 */
    EXPECT(career_hanse_score(m, &gw) == 140, "score %d", career_hanse_score(m, &gw));
    w32(towns, TOWN_FLAGS, 0x80);                              /* town 0 flagged too: + 1.5 → 142 */
    EXPECT(career_hanse_score(m, &gw) == 142, "score %d", career_hanse_score(m, &gw));
    wf(m, MERCH_REP0, -100.0f);                                /* negative: __ftol truncates toward zero */
    EXPECT(career_hanse_score(m, &gw) == -158, "score %d", career_hanse_score(m, &gw));   /* 2·(−111.5) + 60 + 1.5 + 3.5 = −158 */

    /* due list 3 → 5 → 1 → end(8); record 1 = a type-50 held by merchant 1, record 5 type 50 held by 0 */
    sched_view_t s = { pool, 3, 0xffff, 8 };
    rec(3, 5, 2, 1); rec(5, 1, 50, 0); rec(1, 8, 50, 1);
    EXPECT(career_held_mission(&s, &gw, 1) == 0xffff, "+0x37 == 0 → none");
    m[MERCH_CANDIDATE] = 2;
    EXPECT(career_held_mission(&s, &gw, 1) == 1, "held %u", career_held_mission(&s, &gw, 1));
    EXPECT(career_held_mission(&s, &gw, 2) == 0xffff, "merchant ≥ count → none");
    merchants[MERCH_CANDIDATE] = 1;
    EXPECT(career_held_mission(&s, &gw, 0) == 5, "held %u", career_held_mission(&s, &gw, 0));
    s.head = 8;
    EXPECT(career_held_mission(&s, &gw, 0) == 0xffff, "empty list → none");

    /* the pirate hunt: record 6 = kind 2 for ship 3, taken by merchant 1, captain bytes 7 / 9 */
    static uint8_t ships[4 * SHIP_REC_SIZE], side[4 * 16];
    s.head = 6; rec(6, 8, 50, 1); pool[6 * SCHED_REC + 12] = 2; w16(pool + 6 * SCHED_REC, 16, 3);
    w16(pool + 6 * SCHED_REC, 18, 7); w16(pool + 6 * SCHED_REC, 20, 9);
    w16(ships + 3 * SHIP_REC_SIZE, SHIP_CAPTAIN, 2); side[2 * 16 + 2] = 7; side[2 * 16 + 3] = 9;
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 22] == 1, "captured by the taker → success, +22 = %u", pool[6 * SCHED_REC + 22]);
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 0);
    EXPECT(pool[6 * SCHED_REC + 22] == 2, "beaten by another → failure, +22 = %u", pool[6 * SCHED_REC + 22]);
    side[2 * 16 + 3] = 8; pool[6 * SCHED_REC + 22] = 0;
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 22] == 2, "a different captain → failure");
    pool[6 * SCHED_REC + 22] = 0;
    career_pirate_defeated(&s, &gw, ships, side, 2, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 22] == 2, "captain index ≥ side count → failure");
    pool[6 * SCHED_REC + 13] = 0xff;
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 12] == 5, "an untaken offer is withdrawn, kind = %u", pool[6 * SCHED_REC + 12]);
    pool[6 * SCHED_REC + 12] = 2; pool[6 * SCHED_REC + 22] = 0;
    career_pirate_defeated(&s, &gw, ships, side, 4, 2, 1);
    EXPECT(pool[6 * SCHED_REC + 12] == 2 && pool[6 * SCHED_REC + 22] == 0, "another ship → nothing");

    /* the title ladder */
    static uint8_t t[GAMEWORLD_MERCHANT_STRIDE];
    t[MERCH_TITLE_A] = 30; t[MERCH_TITLE_B] = 18;          /* 18/120 = .15 = 30/200 → the a ladder: 30 → 3 */
    EXPECT(career_merchant_title(t) == 3, "title %u", career_merchant_title(t));
    t[MERCH_TITLE_B] = 19;                                  /* .158 > .15 → the b ladder: 19 → 9 */
    EXPECT(career_merchant_title(t) == 9, "title %u", career_merchant_title(t));
    w32(t, MERCH_VALUE, 1000000);                           /* a = 30 + 25 = 55 → .275 ≥ .158 → 4 */
    EXPECT(career_merchant_title(t) == 4, "title %u", career_merchant_title(t));
    w32(t, MERCH_VALUE, 39999); t[MERCH_TITLE_A] = 0; t[MERCH_TITLE_B] = 0;
    EXPECT(career_merchant_title(t) == 0, "title %u", career_merchant_title(t));
    t[MERCH_TITLE_B] = 200;
    EXPECT(career_merchant_title(t) == 14, "title %u", career_merchant_title(t));

    /* the Diet's candidates: 6 towns; Hanse towns 0..4 (0x40), citizen mayors except town 3; Alderman = citizen of
     * town 1; merchant 1 (home 2, +0x37 = 4, score 260) beats the 200s; merchant 0 (+0x37 = 3) is not admitted */
    static uint8_t T[6 * GAMEWORLD_TOWN_STRIDE], M[2 * GAMEWORLD_MERCHANT_STRIDE];
    gameworld_t g = { 0 };
    g.towns = T; g.merchants = M; g.town_count = 6; g.merchant_count = 2;
    for (unsigned i = 0; i < 6; i++) {
        uint8_t *ti = T + i * GAMEWORLD_TOWN_STRIDE;
        w32(ti, TOWN_FLAGS, i < 5 ? 0x40 : 0);
        w32(ti, TOWN_POPULATION, 1000 * (i + 1));
        ti[TOWN_MAYOR] = i == 3 ? 1 : 0xfc;
        for (unsigned j = 0; j < 4; j++) { ti[0x6e0 + j] = (uint8_t)(0x10 * i + j); ti[0x6d4 + j] = (uint8_t)(0x20 + j); ti[0x6d8 + j] = (uint8_t)(0x30 + j); }
    }
    uint8_t *m1 = M + GAMEWORLD_MERCHANT_STRIDE;
    m1[MERCH_HOME] = 2; m1[MERCH_CANDIDATE] = 4; wf(m1, MERCH_REP0, 130.0f);   /* 2·130 = 260 */
    m1[MERCH_HOME_RANK + 2] = 6; m1[0x1c] = 0x41; m1[0x1d] = 0x42;
    M[MERCH_HOME] = 4; M[MERCH_CANDIDATE] = 3; wf(M, MERCH_REP0, 500.0f);
    uint8_t out[24];
    uint8_t al = career_diet_candidates(&g, 0xfc, 1, out);
    /* slot order: merchant 1 (260) > town 1 (incumbent, 200, pop 0xffffff) > town 4 (pop 5000) > town 2 (3000) */
    EXPECT(out[0] == 2 && out[1] == 1 && out[2] == 4 && out[3] == 2, "towns %u %u %u %u", out[0], out[1], out[2], out[3]);
    EXPECT(out[20] == 1 && out[21] == 0xff && out[22] == 0xff && out[23] == 0xff, "merchants %x %x %x %x", out[20], out[21], out[22], out[23]);
    EXPECT(out[8] == 6 && out[12] == 0x41 && out[16] == 0x42, "the merchant row: rank %u names %x %x", out[8], out[12], out[16]);
    /* town rows: i = 3 − (0xfc & 3) = 3; the rank byte = 6 + (1 == last merchant home 2) = 6 (quirk #112) */
    EXPECT(out[5] == 0x13 && out[13] == 0x23 && out[17] == 0x33 && out[9] == 6, "town 1 row %x %x %x rank %u", out[5], out[13], out[17], out[9]);
    EXPECT(al == 0x33, "al %x", al);
    m1[MERCH_HOME] = 1;                                    /* the last merchant considered (1) now lives in town 1 */
    career_diet_candidates(&g, 0xfc, 1, out);
    EXPECT(out[9] == 7 && out[10] == 7 && out[11] == 7, "stale edi = 1 = the Alderman's town → rank 7 on every town row: %u %u %u", out[9], out[10], out[11]);

    /* placeholder ranks after a Diet */
    uint8_t *tw = T + 3 * GAMEWORLD_TOWN_STRIDE;
    tw[TOWN_INDEX] = 3; tw[TOWN_MAYOR] = 0xfd;              /* citizen mayor, slot 3 − 1 = 2 */
    career_town_placeholder_ranks(tw, 2, 0xfd, 3);
    EXPECT(tw[0x6e4] == 5 && tw[0x6e5] == 5 && tw[0x6e6] == 6 && tw[0x6e7] == 4, "a citizen Alderman's town: the mayor stays 6 (quirk #113)");
    career_town_placeholder_ranks(tw, 2, 2, 3);
    EXPECT(tw[0x6e6] == 7, "raw Alderman byte == the slot → 7");
    tw[TOWN_MAYOR] = 1;
    career_town_placeholder_ranks(tw, 2, 2, 3);
    EXPECT(tw[0x6e4] == 5 && tw[0x6e5] == 5 && tw[0x6e6] == 4 && tw[0x6e7] == 4, "a merchant mayor: 5 5 4 4");

    printf("test_career: %d/%d checks passed\n", checks - fails, checks);
    return fails != 0;
}
