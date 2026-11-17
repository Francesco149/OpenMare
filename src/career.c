/* career — see career.h. */
#include "career.h"
#include <string.h>
#include "x87.h"

static float rf(const uint8_t *p, uint32_t off) { float f; memcpy(&f, p + off, 4); return f; }

/* FUN_004f73d0 — asm 0x4f73d0..0x4f747d: fld/fsub/fstp per term (m32 spill at [esp]), the doubling, then the town loop
 * i = count-1 .. 0: += favour[i]; if town[i]+0x2c8 & 0xC0: += stable[i], += social[i]; fld + __ftol. The count is the
 * dword GAME_WORLD+0x10 (`jle`: signed, ≤ 0 skips the loop). */
int32_t career_hanse_score(const uint8_t *m, const gameworld_t *gw)
{
    float s = spill32((long double)rf(m, MERCH_REP0) - rf(m, MERCH_TOWN_STABLE));
    s = spill32((long double)s - rf(m, MERCH_TOWN_FAVOUR));
    s = spill32((long double)s - rf(m, MERCH_TOWN_SOCIAL));
    s = spill32((long double)s + s);
    for (int32_t i = (int32_t)gw->town_count - 1; i >= 0; i--) {
        const uint8_t *t = m + (uint32_t)i * MERCH_TOWN_STRIDE;
        uint32_t flags;
        memcpy(&flags, gw->towns + (uint32_t)i * GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS, 4);
        s = spill32((long double)s + rf(t, MERCH_TOWN_FAVOUR));
        if (flags & 0xC0u) {
            s = spill32((long double)s + rf(t, MERCH_TOWN_STABLE));
            s = spill32((long double)s + rf(t, MERCH_TOWN_SOCIAL));
        }
    }
    return x87_ftol((long double)s);
}

/* FUN_004ec694 — asm 0x4ec694..0x4ec6f6: merchant (a dword) unsigned-compared with the count; `+0x37 > 0`; then
 * i = head while i < size: type == 50 && byte +13 == merchant → i; else i = next. */
uint16_t career_held_mission(const sched_view_t *s, const gameworld_t *gw, uint32_t merchant)
{
    if (merchant >= gw->merchant_count) return 0xffff;
    if (gw->merchants[merchant * GAMEWORLD_MERCHANT_STRIDE + MERCH_CANDIDATE] == 0) return 0xffff;
    for (uint32_t i = s->head; i < s->size; ) {
        const uint8_t *r = s->pool + i * SCHED_REC;
        uint16_t type, next;
        memcpy(&type, r + 6, 2);
        if (type == SCHED_TYPE_ALDERMAN_MISSION && r[13] == merchant) return (uint16_t)i;
        memcpy(&next, r + 4, 2);
        i = next;
    }
    return 0xffff;
}

/* FUN_004ec864 — asm 0x4ec864..0x4ec928. The walk compares +16 (zero-extended) with the ship dword, the taker byte
 * (zero-extended) with the victor dword; the captain index u16 against the side count u16 (unsigned); the side
 * record's bytes +2 / +3, zero-extended to 16 bits, with the record's u16 +18 / +20. */
void career_pirate_defeated(sched_view_t *s, const gameworld_t *gw, const uint8_t *ships, const uint8_t *side,
                            uint16_t side_count, uint32_t ship, uint32_t victor)
{
    for (uint32_t i = s->head; i < s->size; ) {
        uint8_t *r = s->pool + i * SCHED_REC;
        uint16_t type, next, target;
        memcpy(&type, r + 6, 2);
        memcpy(&target, r + 16, 2);
        if (type == SCHED_TYPE_ALDERMAN_MISSION && r[12] == 2 && target == ship) {
            if (r[13] >= gw->merchant_count) { r[12] = 5; return; }
            uint16_t cap, b2, b3;
            memcpy(&b2, r + 18, 2); memcpy(&b3, r + 20, 2);
            int ok = 0;
            if (r[13] == victor) {
                memcpy(&cap, ships + ship * SHIP_REC_SIZE + SHIP_CAPTAIN, 2);
                if (cap < side_count) {
                    const uint8_t *p = side + (uint32_t)cap * 16u;
                    ok = p[2] == b2 && p[3] == b3;
                }
            }
            r[22] = ok ? 1 : 2;
            return;
        }
        memcpy(&next, r + 4, 2);
        i = next;
    }
}

/* FUN_004f9430 — asm 0x4f9430..0x4f954d. The value division is `imul 0x68DB8BAD; sar 14; + sign` = int32 / 40000
 * (truncating). The compare is fcompp with ST0 = b/120, ST1 = a/200: C3|C0 (ST0 ≤ ST1) → the a ladder. */
uint8_t career_merchant_title(const uint8_t *m)
{
    static const double k120 = 120.0, k200 = 200.0;   /* dbl_672f48 / dbl_672f50 */
    int32_t value, a = m[MERCH_TITLE_A], b = m[MERCH_TITLE_B];
    memcpy(&value, m + MERCH_VALUE, 4);
    if (value >= 40000) a += value / 40000;
    /* a and b are exact in m32; b/120 ≤ a/200 ⇔ 5b ≤ 3a, and no rounding of either quotient can flip it (equal
     * rationals round alike; unequal ones differ by ≫ an ulp), so the precision of the division does not matter */
    long double x = (long double)spill32((long double)a) / k200;
    long double y = (long double)spill32((long double)b) / k120;
    if (y <= x) {
        if (a < 10) return 0;
        if (a < 20) return 1;
        if (a < 30) return 2;
        if (a < 50) return 3;
        if (a < 100) return 4;
        if (a < 150) return 5;
        return a >= 200 ? 7 : 6;
    }
    if (b < 5) return 0;
    if (b < 10) return 8;
    if (b < 20) return 9;
    if (b < 35) return 10;
    if (b < 65) return 11;
    if (b < 90) return 12;
    return b >= 120 ? 14 : 13;
}

static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }

/* FUN_00529700 — asm 0x529700..0x5299eb. Arrays (5 dwords each): town [esp+28h], score [3Ch], pop [50h], merchant
 * [14h]; the inserts shift slot i to i+1 (slot 4 is scratch). edi = the town loop index, then each considered
 * merchant's home town — still live in the output loop (quirk #112). */
uint8_t career_diet_candidates(const gameworld_t *gw, uint8_t alderman, uint8_t alderman_town, uint8_t out[24])
{
    int32_t town[5], score[5], pop[5], merch[5];
    uint32_t ntowns = gw->town_count, nm = gw->merchant_count;
    int k = 0;
    if (alderman_town < ntowns) {
        town[0] = alderman_town;
        if (alderman < nm) {
            score[0] = (int16_t)career_hanse_score(gw->merchants + (uint32_t)alderman * GAMEWORLD_MERCHANT_STRIDE, gw);
            merch[0] = alderman;
        } else {
            score[0] = 200;
            merch[0] = 0xff;
        }
        pop[0] = 0xffffff;
        k = 1;
    }
    for (; k < 5; k++) { town[k] = 0xff; score[k] = 0; pop[k] = 0; merch[k] = 0xff; }

    uint32_t edi = 0;
    for (edi = 0; edi < ntowns; edi++) {
        const uint8_t *t = gw->towns + edi * GAMEWORLD_TOWN_STRIDE;
        if ((t[TOWN_FLAGS] & 0x40) != 0x40 || edi == alderman_town || t[TOWN_MAYOR] < nm) continue;
        int32_t p = rd32(t + TOWN_POPULATION);
        for (int i = 3; i >= 0; i--) {
            if (!(score[i] < 200 || (score[i] == 200 && p > pop[i]))) break;
            score[i + 1] = score[i]; town[i + 1] = town[i]; pop[i + 1] = pop[i]; merch[i + 1] = merch[i];
            town[i] = (int32_t)edi; score[i] = 200; pop[i] = p; merch[i] = 0xff;
        }
    }
    for (uint32_t mi = 0; mi < nm; mi++) {
        if (mi == alderman) continue;
        const uint8_t *m = gw->merchants + mi * GAMEWORLD_MERCHANT_STRIDE;
        edi = m[MERCH_HOME];
        if ((gw->towns[edi * GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS] & 0x40) != 0x40 || m[MERCH_CANDIDATE] < 4) continue;
        int32_t sc = (int16_t)career_hanse_score(m, gw);
        for (int j = 3; j >= 0; j--) {
            if (sc <= score[j]) break;
            score[j + 1] = score[j]; town[j + 1] = town[j]; pop[j + 1] = pop[j]; merch[j + 1] = merch[j];
            town[j] = (int32_t)edi; score[j] = sc; pop[j] = 0; merch[j] = (int32_t)mi;
        }
    }

    uint8_t al = 0;
    for (k = 0; k < 4; k++) {
        out[k] = (uint8_t)town[k];
        if (merch[k] < (int32_t)nm) {
            const uint8_t *m = gw->merchants + (uint32_t)merch[k] * GAMEWORLD_MERCHANT_STRIDE;
            out[4 + k] = career_merchant_title(m);
            out[8 + k] = m[MERCH_HOME_RANK + m[MERCH_HOME]];
            out[12 + k] = m[0x1c];
            al = m[0x1d];
        } else {
            const uint8_t *t = gw->towns + (uint32_t)town[k] * GAMEWORLD_TOWN_STRIDE;
            uint8_t who = t[TOWN_MAYOR];
            if (who < nm) who = alderman;
            uint32_t i = 3u - (who & 3u);
            out[4 + k] = t[0x6e0 + i];
            out[8 + k] = (uint8_t)(6 + (alderman_town == edi));
            out[12 + k] = t[0x6d4 + i];
            al = t[0x6d8 + i];
        }
        out[16 + k] = al;
        out[20 + k] = (uint8_t)merch[k];
    }
    return al;
}

/* FUN_00529f20 — asm 0x529f20..0x529f87. */
void career_town_placeholder_ranks(uint8_t *t, uint16_t merchant_count, uint8_t alderman, uint8_t alderman_town)
{
    uint8_t mayor = t[TOWN_MAYOR];
    t[TOWN_PLACEHOLDER_RANK + 0] = 5; t[TOWN_PLACEHOLDER_RANK + 1] = 5;
    t[TOWN_PLACEHOLDER_RANK + 2] = 4; t[TOWN_PLACEHOLDER_RANK + 3] = 4;
    if (mayor < merchant_count) return;
    uint32_t i = 3u - (mayor & 3u);
    t[TOWN_PLACEHOLDER_RANK + i] = (alderman_town == t[TOWN_INDEX] && alderman == i) ? 7 : 6;
}
