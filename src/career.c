/* career — see career.h. */
#include "career.h"
#include <string.h>
#include <math.h>
#include "x87.h"
#include "economy.h"   /* econ_base_price, econ_barrel_flag (the trial's goods fine) */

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

/* FUN_004dc1f0 — asm 0x4dc1f0..0x4dc693. */
int career_hanse_day(uint8_t *r, uint8_t *slot, const gameworld_t *gw, uint8_t alderman_town, const hanse_day_env_t *env)
{
    uint32_t due = (uint32_t)rd32(r), phase = due & 0xffu;
    uint32_t ntowns = gw->town_count, nm = gw->merchant_count;
    if (phase == 0) {
        uint8_t off = r[9];
        if (off < ntowns && (gw->towns[off * GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS] & 0x40) == 0x40) return 0;
        uint32_t votes = 0, n = 0;
        r[22] = 0;
        for (uint32_t mi = 0; mi < nm; mi++) {
            const uint8_t *m = gw->merchants + mi * GAMEWORLD_MERCHANT_STRIDE;
            uint16_t ai;
            memcpy(&ai, m + MERCH_AI, 2);
            if (ai) continue;
            uint8_t rank = m[MERCH_HOME_RANK + m[MERCH_HOME]];
            if (rank < 4) continue;
            r[22] |= (uint8_t)(1u << (n & 31));   /* shl dl, cl: 0 from the 9th human on */
            env->notice(env->ctx, (uint8_t)mi, alderman_town);
            n++;
            votes += rank < 6 ? 1 : rank == 6 ? 2 : 3;
        }
        if (n) env->letter(env->ctx, alderman_town);
        r[15] = 0;
        int32_t sum = 0;
        for (uint32_t t = 0; t < ntowns; t++) {
            const uint8_t *tw = gw->towns + t * GAMEWORLD_TOWN_STRIDE;
            for (int k = 0; k < 4; k++)
                if (tw[TOWN_SEATS + k] < nm) r[15]++;
        }
        for (uint32_t t = 0; t < ntowns; t++) sum += rd32(gw->towns + t * GAMEWORLD_TOWN_STRIDE + 4);
        uint32_t h = votes + r[15];
        int32_t v = h >= 28 ? 10 : 38 - (int32_t)h;
        int32_t k = 2 * r[11] - 2 * r[14] + sum % 5 + 7;
        if (k > 16) k = 16;
        uint8_t no = (uint8_t)((uint32_t)(k * v) >> 4);
        r[17] = no;
        r[16] = (uint8_t)(v - no);
        r[18] = r[19] = r[20] = r[21] = 0;
        due += 10;
    } else if (phase < 0xe8) {
        uint32_t b = phase & 1;
        int32_t thr = rd32(gw->towns + 4 + 4 * (phase & 15)) & (int32_t)(232 - phase);
        if ((int32_t)r[16 + b] > thr) { r[18 + b]++; r[16 + b]--; }
        if (r[21]) { r[20]++; r[21]--; }
        due += 1;
    } else if (phase == 0xe8) {
        r[19] += r[17];
        r[18] += r[16];
        r[20] += r[21];
        due += 1;
    } else {
        uint16_t w[4] = { r[9], (uint16_t)(r[10] + (r[14] << 8)), r[18], r[19] };
        env->chronicle(env->ctx, 11, r[8], w);
        if (r[18] <= r[19]) return 0;
        uint8_t off = r[9];
        uint32_t fine;
        switch (r[14]) {
        case 0: case 1: case 2: {
            uint32_t d = (uint32_t)rd32(slot) + 0x100u;
            memcpy(slot, &d, 4);
            uint16_t type = r[14] == 0 ? 52 : r[14] == 1 ? 36 : 35;
            uint8_t who = r[14] == 0 ? alderman_town : off;   /* r may be slot: read before the memset */
            memcpy(slot + 6, &type, 2);
            slot[20] = who;
            memset(slot + 8, 0xff, 8);
            memset(slot + 16, 0, 4);
            slot[21] = 0;
            slot[22] = slot[23] = 0xff;
            return 1;
        }
        case 3: fine = 160000; break;
        case 4: fine = 120000; break;
        case 5: fine = 80000; break;
        default: return 0;
        }
        uint8_t *ot = gw->towns + (uint32_t)off * GAMEWORLD_TOWN_STRIDE;
        uint32_t coffers = (uint32_t)rd32(ot + TOWN_COFFERS);
        if (fine > coffers) fine = coffers;
        env->ledger(env->ctx, ot, fine, 10);
        int32_t left = (int32_t)ntowns;
        for (uint32_t t = 0; t < gw->town_count; t++) {
            if (t == off) continue;
            left--;
            uint32_t q = (fine + (uint32_t)(left >> 1)) / (uint32_t)left;
            env->ledger(env->ctx, gw->towns + t * GAMEWORLD_TOWN_STRIDE, q, 4);
            fine -= q;
        }
        return 0;
    }
    memcpy(r, &due, 4);
    return 1;
}

/* FUN_004dbbd0 — asm 0x4dbbd0..0x4dc1e6. */
void career_diet(uint8_t *r, const gameworld_t *gw, uint8_t *alderman, uint8_t *alderman_town, uint32_t local_player,
                 const diet_env_t *env)
{
    static const uint8_t k200 = 200;   /* byte_6737b9 */
    uint32_t due = (uint32_t)rd32(r), phase = due & 0xffu;
    uint32_t ntowns = gw->town_count, nm = gw->merchant_count;
    if (phase == 0) {
        r[23] = *alderman_town;
        r[20] = 0;
        uint8_t out[24];
        career_diet_candidates(gw, *alderman, *alderman_town, out);
        for (int k = 0; k < 4; k++) {
            uint8_t m = out[20 + k];
            r[8 + k] = m <= nm ? (uint8_t)(m | 0x80) : out[k];
            r[12 + k] = 0;
            r[16 + k] = 0;
        }
        r[22] = 0;
        for (uint32_t t = 0; t < ntowns; t++)
            for (int k = 0; k < 4; k++)
                if (gw->towns[t * GAMEWORLD_TOWN_STRIDE + TOWN_SEATS + k] < nm) r[22]++;
        int32_t h = r[22];
        for (uint32_t mi = 0, n = 0; mi < nm; mi++) {
            const uint8_t *m = gw->merchants + mi * GAMEWORLD_MERCHANT_STRIDE;
            uint16_t ai;
            memcpy(&ai, m + MERCH_AI, 2);
            if (ai) continue;
            int32_t rank = m[MERCH_HOME_RANK + m[MERCH_HOME]];
            if (rank >= 4) {
                r[20] |= (uint8_t)(1u << (n & 31));
                h += rank < 6 ? 1 : rank == 6 ? 2 : 3;
                env->notice(env->ctx, (uint8_t)mi, *alderman_town, 0x0d, *alderman_town);
            }
            n++;
        }
        int32_t ai_votes;
        if (h < 38) { r[21] = r[22]; ai_votes = 38 - h; }
        else { r[21] = (uint8_t)(r[22] - (uint8_t)h + 38); ai_votes = 0; }
        int32_t mx = 0, mn = 0x0fffffff;
        for (int k = 0; k < 4; k++) {
            if (r[8 + k] & 0x80) continue;
            const uint8_t *t = gw->towns + (uint32_t)r[8 + k] * GAMEWORLD_TOWN_STRIDE;
            if (t[TOWN_MAYOR] < nm) continue;
            int32_t pop = rd32(t + TOWN_POPULATION);
            if (mx < pop) mx = pop;
            if (mn > pop) mn = pop;
        }
        if (mx < 64) mx = 64;
        int32_t base = mn + 1 >= mx ? (mx >> 1) - 1 : mn >= 32 ? mn >> 1 : 16;
        int32_t w[4], sum = 0;
        for (int k = 0; k < 4; k++) {
            if (r[8 + k] & 0x80) {
                w[k] = (int16_t)career_hanse_score(gw->merchants + (uint32_t)(r[8 + k] & 0x7f) * GAMEWORLD_MERCHANT_STRIDE, gw);
            } else {
                const uint8_t *t = gw->towns + (uint32_t)r[8 + k] * GAMEWORLD_TOWN_STRIDE;
                if (t[TOWN_MAYOR] < nm) w[k] = k200 >> 2;
                else w[k] = (rd32(t + TOWN_POPULATION) - base) * k200 / (mx - base);
            }
            sum += w[k];
        }
        for (int k = 0; k < 4; k++) r[16 + k] = (uint8_t)(w[k] * ai_votes / sum);
        due += 10;
        memcpy(r, &due, 4);
        return;
    }
    if (phase < 0xfc) {
        uint32_t i = phase & 3;
        if (phase < 0xc0)
            for (int j = 0; j < 4; j++)
                if (r[16 + i] < r[16 + j]) { due += 1; memcpy(r, &due, 4); return; }
        if (r[16 + i]) { r[12 + i]++; r[16 + i]--; }
        due += 1;
        memcpy(r, &due, 4);
        return;
    }
    for (int k = 0; k < 4; k++) r[12 + k] += r[16 + k];
    for (uint32_t t = 0; t < ntowns; t++) memset(gw->towns + t * GAMEWORLD_TOWN_STRIDE + TOWN_SEATS, 0xff, 4);
    int win = 0;
    for (int k = 0; k < 4; k++) if (r[12 + win] < r[12 + k]) win = k;
    uint8_t slot = r[8 + win];
    uint32_t who;
    if (slot & 0x80) {
        who = slot & 0x7f;
        *alderman_town = gw->merchants[who * GAMEWORLD_MERCHANT_STRIDE + MERCH_HOME];
    } else {
        *alderman_town = slot;
        uint8_t mayor = gw->towns[(uint32_t)slot * GAMEWORLD_TOWN_STRIDE + TOWN_MAYOR];
        who = mayor < nm ? *alderman : mayor;
    }
    if (who < nm) {
        uint16_t ai;
        memcpy(&ai, gw->merchants + who * GAMEWORLD_MERCHANT_STRIDE + MERCH_AI, 2);
        if (!ai) {
            env->notice(env->ctx, (uint8_t)who, r[23], 0x11, (uint16_t)who);
            if (who == local_player) {
                env->letter(env->ctx, 37, (uint16_t)who, *alderman_town);
                env->player_elected(env->ctx);
            } else {
                env->letter(env->ctx, 6, (uint16_t)who, *alderman_town);
            }
        }
    }
    uint8_t old = *alderman;
    *alderman = (uint8_t)who;
    if (old < nm)
        for (uint32_t t = 0; t < ntowns; t++) env->rank_review(env->ctx, old, (uint8_t)t);
    if ((uint8_t)who < nm) env->rank_review(env->ctx, (uint8_t)who, 0);
    for (uint32_t t = 0; t < ntowns; t++)
        career_town_placeholder_ranks(gw->towns + t * GAMEWORLD_TOWN_STRIDE, (uint16_t)nm, *alderman, *alderman_town);
    env->result_text(env->ctx, r + 8, r + 12, r[23], *alderman_town);
    due = (uint32_t)rd32(r) + 0x16d00u;
    memcpy(r, &due, 4);
    r[23] = *alderman_town;
    r[0] = 0;
}

/* ---- the Alderman missions: FUN_004eafe4 + FUN_004ec354 ---- */

static uint8_t *merch(const gameworld_t *gw, uint32_t i) { return gw->merchants + i * GAMEWORLD_MERCHANT_STRIDE; }
static uint8_t *town_at(const gameworld_t *gw, uint32_t i) { return gw->towns + i * GAMEWORLD_TOWN_STRIDE; }
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static void wr16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static int is_human(const uint8_t *m) { return rd16(m + MERCH_AI) == 0; }

/* the chronicle head both 0x4eafe4 (code 112) and 0x4ec354 (code 111) build: +4 code, +5 the Alderman's town, +8
 * kind, +9 title | home rank << 5, +10 / +11 the taker's name bytes, +12 / +13 the Alderman's (a citizen Alderman's
 * from the town's placeholder slot 3 − (byte & 3)) */
static void chron_head(uint8_t rec[16], uint8_t code, const uint8_t *r, const uint8_t *m, const gameworld_t *gw,
                       uint8_t alderman, uint8_t alderman_town)
{
    memset(rec, 0, 16);
    rec[4] = code;
    rec[5] = alderman_town;
    rec[8] = r[12];
    rec[9] = (uint8_t)(career_merchant_title(m) + (m[MERCH_HOME_RANK + m[MERCH_HOME]] << 5));
    rec[10] = m[0x1c];
    rec[11] = m[0x1d];
    if (alderman < gw->merchant_count) {
        const uint8_t *a = merch(gw, alderman);
        rec[12] = a[0x1c];
        rec[13] = a[0x1d];
    } else {
        const uint8_t *t = town_at(gw, alderman_town) + (3u - (alderman & 3u));
        rec[12] = t[0x6d4];
        rec[13] = t[0x6d8];
    }
}

/* FUN_004ec354 — asm 0x4ec354..0x4ec5de. */
static void mission_success(uint8_t *r, const gameworld_t *gw, uint8_t alderman, uint8_t alderman_town,
                            uint32_t local_player, const mission_env_t *env)
{
    uint8_t *m = merch(gw, r[13]);
    uint8_t rec[16];
    m[MERCH_CANDIDATE]++;
    chron_head(rec, 111, r, m, gw, alderman, alderman_town);
    if (m[MERCH_CANDIDATE] == 4) rec[8] |= 0x80;
    uint16_t code = 0;
    switch (r[12]) {
    case 0:
        rec[14] = r[22]; rec[15] = 0;
        if (++m[MERCH_CANDIDATE] == 4) rec[8] |= 0x80;
        code = 31;
        break;
    case 1: code = 32; rec[14] = r[16]; rec[15] = r[17]; break;
    case 2: code = 33; rec[14] = r[18]; rec[15] = r[20]; break;
    case 3: code = 34; rec[14] = r[17]; rec[15] = 0; break;
    case 4: code = 35; rec[14] = r[18]; rec[15] = 0; break;
    default: break;
    }
    env->chronicle(env->ctx, -2, rec);
    if (!is_human(m)) return;
    env->chronicle(env->ctx, r[13], rec);
    env->notice(env->ctx, r[13], alderman_town, 0x1f);
    if (r[13] != local_player) return;
    env->letter(env->ctx, code, r[12], (uint16_t)(rec[15] + (rec[14] << 8)), 3);
    env->office_refresh(env->ctx);
}

/* the failure notice + letter 36 (cases 2 / 3: strings 1 / 2) */
static void mission_failed(const uint8_t *r, const gameworld_t *gw, uint8_t alderman_town, uint32_t local_player,
                           int strings, const mission_env_t *env)
{
    if (!is_human(merch(gw, r[13]))) return;
    env->notice(env->ctx, r[13], alderman_town, 0x1e);
    if (r[13] == local_player) env->letter(env->ctx, 36, (uint16_t)local_player, 1, strings);
}

/* does the town hold a building of type 0x27 (a barn)? the list +0x764 → 0x51f1f0 entries (8 bytes at +0x75c: +3
 * type, +4 next), ended by an index ≥ the count +0x776 */
static int town_has_barn(const uint8_t *t)
{
    const uint8_t *arr;
    memcpy(&arr, t + 0x75c, sizeof arr);
    uint16_t n = rd16(t + 0x776);
    for (uint32_t i = rd16(t + 0x764); i < n; i = rd16(arr + 8 * i + 4))
        if (arr[8 * i + 3] == 0x27) return 1;
    return 0;
}

static int32_t site_d2(const uint8_t *ship, const uint8_t *sites, uint8_t site)
{
    int32_t dx = (int16_t)rd16(ship + 0x1e) - rd32(sites + 52u * site);
    int32_t dy = (int16_t)rd16(ship + 0x22) - rd32(sites + 52u * site + 4);
    return dy * dy + dx * dx;
}

/* the fleet slot +16 still holds the fleet for site +17 */
static uint8_t *hideout_fleet(const uint8_t *r, const ships_ref_t *sh)
{
    if (r[16] >= 5) return 0;
    uint8_t *f = sh->fleets[r[16]];
    return f && f[0xe] == r[17] ? f : 0;
}

/* FUN_004eafe4 — asm 0x4eafe4..0x4ebf23. */
int career_alderman_mission(const sched_ref_t *s, const gameworld_t *gw, const ships_ref_t *sh, uint8_t alderman,
                            uint8_t alderman_town, uint32_t local_player, const mission_env_t *env)
{
    static const uint8_t need[4] = { 3, 4, 1, 2 };   /* dword_672bf0 */
    uint16_t idx = *s->head;
    uint8_t *r = *s->pool + (uint32_t)idx * SCHED_REC;
    uint32_t nm = gw->merchant_count;
    uint32_t due = (uint32_t)rd32(r), deadline = (uint32_t)rd32(r + 8);

    if (r[13] >= nm) {                                   /* an open offer */
        if (r[12] >= 5 || !env->offer_valid(env->ctx, idx)) return 0;
        if (r[14] < 0x3f) { r[14] += 2; wr32(r, due + 0x200); return 1; }
        for (uint32_t i = nm; i-- > 0;) {
            const uint8_t *m = merch(gw, i);
            if (is_human(m)) continue;
            uint8_t c = m[MERCH_CANDIDATE];
            if (c && c < 4 && (int16_t)career_hanse_score(m, gw) > 0) r[13] = (uint8_t)i;
        }
        r[15] = 0;
        wr32(r, (uint32_t)rd32(r) + (gw->clockword & 0xffffu) + 0x300u);
        return r[13] < nm;
    }
    if (r[15] == 0) {                                    /* taken, not set up */
        *s->lock = 0;
        env->accept_setup(env->ctx, idx);
        *s->lock = 1;
        r = *s->pool + (uint32_t)*s->head * SCHED_REC;
        wr32(r, (uint32_t)rd32(r) + 0x100u);
        return 1;
    }
    if (due >= deadline) {                               /* the deadline passed */
        uint8_t *m = merch(gw, r[13]);
        for (uint32_t t = gw->town_count; t-- > 0;)     /* FUN_004f9170 */
            if (town_at(gw, t)[TOWN_FLAGS] & 0xC0) {
                long double v = (long double)rf(m, MERCH_TOWN_STABLE + MERCH_TOWN_STRIDE * t) - 1.0L;
                float f = spill32(v);
                memcpy(m + MERCH_TOWN_STABLE + MERCH_TOWN_STRIDE * t, &f, 4);
            }
        if (is_human(m)) {
            uint8_t rec[16];
            chron_head(rec, 112, r, m, gw, alderman, alderman_town);
            switch (r[12]) {
            case 0: rec[14] = r[22]; rec[15] = 0; break;
            case 1: {
                rec[14] = r[16]; rec[15] = r[17];
                *s->lock = 0;
                uint8_t *n = env->sched_alloc(env->ctx, (uint32_t)rd32(r) + 1);
                *s->lock = 1;
                r = *s->pool + (uint32_t)*s->head * SCHED_REC;
                wr16(n + 6, rd16(r + 6));
                n[12] = 1;
                wr32(n + 8, (uint32_t)rd32(r) + 0xba00u);
                n[13] = r[16]; n[14] = r[14]; n[15] = r[15]; n[16] = r[16]; n[17] = r[17]; n[18] = r[18];
                n[19] = 0xff;
                wr32(n + 20, 0xffffffffu);
                break;
            }
            case 2: rec[14] = r[18]; rec[15] = r[20]; break;
            case 3: rec[14] = r[17]; rec[15] = 0; merch(gw, r[13])[MERCH_SITE] = 0xff; break;
            case 4: rec[14] = r[18]; rec[15] = 0; break;
            default: break;
            }
            env->chronicle(env->ctx, r[13], rec);
            env->notice(env->ctx, r[13], alderman_town, 0x1e);
            if (r[13] == local_player) env->letter(env->ctx, 36, (uint16_t)local_player, 0, 0);
        }
        r[12] = 5;
        uint32_t d = gw->tick + 0x1c00u;
        wr32(r, d);
        wr32(r + 8, d + 1);
        return 1;
    }

    switch (r[12]) {
    case 0:
        if (rd32(town_at(gw, r[22]) + TOWN_BUILD_FLAGS) & 0x100) break;   /* → the success */
        wr32(r, due + 0x200);
        return 1;

    case 1: {
        if (r[16] >= gw->town_count || r[17] >= gw->town_count) return 0;
        if (r[18]) {
            wr32(r, due + 0x180);
            for (int i = 0; i < 4; i++)
                if ((int32_t)(r[20 + i] + (((r[19] >> (2 * i)) & 3u) << 8)) < need[i]) return 1;
            for (int i = 0; i < 4; i++) {
                int32_t v = (int32_t)(((r[19] >> (2 * i)) & 3u) << 8) - need[i] + r[20 + i];
                r[20 + i] = (uint8_t)v;
                r[19] = (uint8_t)((r[19] & ~(3u << (2 * i))) | ((v & 0x300) >> (8 - 2 * i)));
            }
            if (--r[18] == 0) {
                env->place_barn(env->ctx, town_at(gw, r[16]));
                env->place_barn(env->ctx, town_at(gw, r[17]));
            }
            due = (uint32_t)rd32(r);
            if (due >= (uint32_t)rd32(r + 8)) {
                for (int i = 0; i < 4; i++)
                    if ((int32_t)(r[20 + i] + (((r[19] >> (2 * i)) & 3u) << 8)) < (int32_t)need[i] * r[18]) return 1;
                wr32(r + 8, due + 0x200);
            }
            return 1;
        }
        wr32(r, due + 0x200);
        if (due + 0x200 >= deadline) wr32(r + 8, due + 0x201);
        if (!town_has_barn(town_at(gw, r[16])) || !town_has_barn(town_at(gw, r[17]))) return 1;
        break;
    }

    case 2:
        if (r[22] == 0) {
            uint16_t ship = rd16(r + 16);
            int ok = 0;
            if (ship < *sh->ship_count) {
                const uint8_t *p = *sh->ships + (uint32_t)ship * SHIP_REC_SIZE;
                uint16_t cap = rd16(p + SHIP_CAPTAIN);
                if (rd16(p + 0x134) == 0x12 && cap < *sh->side_count) {
                    const uint8_t *c = *sh->side + 16u * cap;
                    ok = c[2] == rd16(r + 18) && c[3] == rd16(r + 20);
                }
            }
            if (!ok) r[22] = 2;
            wr32(r, due + 0x400);
            return 1;
        }
        if (r[22] == 1) break;
        mission_failed(r, gw, alderman_town, local_player, 1, env);
        return 0;

    case 3:
        if (r[18] == 0) {                                /* searching */
            uint8_t *f = hideout_fleet(r, sh);
            if (!f) { r[18] = 3; wr32(r, due + 0x100); return 1; }
            int32_t step = 64;
            for (uint32_t i = rd16(merch(gw, r[13]) + MERCH_SHIP_HEAD); i < *sh->ship_count;) {
                const uint8_t *p = *sh->ships + i * SHIP_REC_SIZE;
                i = rd16(p + 4);
                int32_t d2 = site_d2(p, sh->sites, r[17]);
                if (d2 < 200) {
                    r[18] = 1;
                    merch(gw, r[13])[MERCH_SITE] = r[17];
                    for (int k = 0; k < 5; k++)
                        if (sh->fleets[k]) env->fleet_top_up(env->ctx, sh->fleets[k], r[17]);
                } else if (d2 < 0x1000) {
                    int32_t v = d2 > 0x400 ? 22 : d2 > 0x200 ? 12 : 2 + 4 * (d2 > 0x100);
                    if (v < step) step = v;
                }
            }
            wr32(r, (uint32_t)rd32(r) + (uint32_t)step);
            return 1;
        }
        if (r[18] == 1) {                                /* found: wait for a ship at the site */
            if (!hideout_fleet(r, sh)) { r[18] = 3; wr32(r, due + 1); return 1; }
            uint16_t bs = rd16(r + 20);
            if (bs < *sh->ship_count) {
                const uint8_t *p = *sh->ships + (uint32_t)bs * SHIP_REC_SIZE;
                const uint8_t *st = sh->sites + 52u * r[17];
                if ((int16_t)rd16(p + 0x1e) != rd32(st) || (int16_t)rd16(p + 0x22) != rd32(st + 4)) wr16(r + 20, 0xffff);
            }
            int32_t step = 31;
            for (uint32_t i = rd16(merch(gw, r[13]) + MERCH_SHIP_HEAD); i < *sh->ship_count;) {
                uint8_t *p = *sh->ships + i * SHIP_REC_SIZE;
                uint32_t ship = i;
                i = rd16(p + 4);
                if (ship == rd16(r + 20) || rd16(p + 0x134) != 0xf) continue;
                int32_t d2 = site_d2(p, sh->sites, r[17]);
                if (d2 != 0) {
                    if (d2 < 64) step = 1;
                    else if (d2 < 225) step &= 3;
                    else if (d2 < 1600) step &= 7;
                    continue;
                }
                uint16_t conv = rd16(p + 8);
                if (conv < *sh->convoy_count) {
                    if (!env->convoy_ready(env->ctx, conv)) continue;
                    uint8_t *c = *sh->convoys + 60u * conv;
                    wr16(c + 0x12, 0x14);
                    wr32(c + 0x18, (uint32_t)rd32(c + 0x18) | 0x20);
                    for (uint32_t k = rd16(c + 0xa); k < *sh->ship_count;) {
                        uint8_t *q = *sh->ships + k * SHIP_REC_SIZE;
                        k = rd16(q + 6);
                        wr16(q + 0x3c, rd16(q + 0x3c) | 0x20);
                        wr16(q + 0x134, 0x14);
                    }
                    env->order_unlink(env->ctx, rd16(c + 0x10));
                } else {
                    if (!env->ship_ready(env->ctx, (uint16_t)ship)) continue;
                    p[0x3c] |= 0x20;
                    wr16(p + 0x134, 0x14);
                    env->order_unlink(env->ctx, (uint16_t)ship);
                    conv = env->convoy_wrap(env->ctx, (uint16_t)ship);
                    wr16(*sh->convoys + 60u * conv + 0x14, 0x12);
                }
                env->convoy_target(env->ctx, conv, r[17]);
                uint8_t side = (uint8_t)(0xfe - r[16]);
                uint8_t b = 0xff;
                if (env->fleet_ready(env->ctx, sh->fleets[r[16]]))
                    b = env->battle_find(env->ctx, side, (*sh->convoys)[60u * conv]);
                if (b != 0xff) {
                    env->battle_join(env->ctx, b, rd16(*sh->convoys + 60u * conv + 0x10));
                } else {
                    wr16(r + 20, (uint16_t)ship);
                    env->fleet_deploy(env->ctx, sh->fleets[r[16]]);
                    b = env->battle_new(env->ctx);
                    env->battle_start(env->ctx, b, rd16(*sh->convoys + 60u * conv + 0x10), side);
                }
                wr32(r, (uint32_t)rd32(r) + 64);
                return 1;
            }
            wr32(r, (uint32_t)rd32(r) + (uint32_t)step);
            return 1;
        }
        merch(gw, r[13])[MERCH_SITE] = 0xff;
        if (r[18] == 2) break;
        mission_failed(r, gw, alderman_town, local_player, 2, env);
        return 0;

    case 4:
        if (rd32(town_at(gw, r[18]) + TOWN_POPULATION) >= (int32_t)rd16(r + 16)) break;
        if (due + 0x700 <= deadline) { wr32(r, due + 0x700); return 1; }
        wr32(r, due + 1);
        if (due + 1 < deadline) wr32(r, deadline - 1);
        return 1;

    case 5:
        env->office_redraw(env->ctx);
        return 0;

    default:
        return 0;
    }
    mission_success(r, gw, alderman, alderman_town, local_player, env);
    return 0;
}

/* ---- FUN_004ebf54: the Accept set-up ---- */

/* FUN_005311d0 (stdcall tick, &day, &month, &year): retail's calendar — the month 1-based, the day subtracting the LOW
 * BYTE of the previous month's cumulative days (byte_672D76[2·m]: Oct–Dec days come out +256, truncated) */
static void calendar(uint32_t tick, uint8_t *day, uint8_t *month, uint16_t *year)
{
    static const uint16_t cum[13] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 };
    int32_t days = (int32_t)tick >> 8;
    uint16_t y = (uint16_t)(days / 365);
    int32_t v = days - 365 * (int32_t)y;
    uint8_t m = 0;
    *year = y;
    if (v >= 0)
        do m++; while (m < 13 && cum[m] <= v);
    *month = m;
    *day = (uint8_t)(v - (m ? (cum[m - 1] & 0xff) : 0) + 1);
}

/* FUN_005333c0 (thiscall GAME_WORLD): the Alderman's name bytes — a merchant's +0x1c / +0x1d; a citizen Alderman's
 * from his town's placeholder slot (3 − (byte & 3)) only while the town's founder +0x6f1 is no merchant, else slot 0 */
static void alderman_name(const gameworld_t *gw, uint8_t *const *towns, uint8_t alderman, uint8_t alderman_town,
                          uint8_t *a, uint8_t *b)
{
    if (alderman < gw->merchant_count) {
        const uint8_t *m = merch(gw, alderman);
        *a = m[0x1c];
        *b = m[0x1d];
        return;
    }
    const uint8_t *t = *towns + (uint32_t)alderman_town * GAMEWORLD_TOWN_STRIDE;
    uint32_t k = t[TOWN_FOUNDER] >= gw->merchant_count ? 3u - (alderman & 3u) : 0u;
    *a = t[0x6d4 + k];
    *b = t[0x6d8 + k];
}

void career_accept_setup(const sched_ref_t *s, uint16_t idx, const gameworld_t *gw, uint8_t *const *towns,
                         const uint8_t *town_rows, const uint8_t *sites, uint8_t alderman, uint8_t alderman_town,
                         const accept_env_t *env)
{
    uint8_t *r = *s->pool + (uint32_t)idx * SCHED_REC;
    uint8_t rec[16];
    if (r[15] != 0) return;
    r[15] = 1;
    memset(rec, 0, sizeof rec);
    switch (r[12]) {
    case 0: {                                   /* found a town: 0x531d50 wakes it, its founder := the taker */
        uint8_t arg[16] = { 0 };
        memcpy(arg + 4, r + 16, 4);
        arg[12] = r[20];
        arg[13] = r[21];
        arg[14] = (uint8_t)gw->town_count;
        r[22] = (uint8_t)gw->town_count;
        env->found_town(env->ctx, arg);
        (*towns + (uint32_t)arg[14] * GAMEWORLD_TOWN_STRIDE)[TOWN_FOUNDER] = (*s->pool + (uint32_t)idx * SCHED_REC)[13];
        *s->lock = 0;
        uint8_t *n = env->sched_alloc(env->ctx, gw->tick + 0x100);
        *s->lock = 1;
        wr16(n + 6, SCHED_TYPE_TOWN_FOUNDED);
        n[8] = arg[14];
        break;
    }
    case 1: {                                   /* overland route: both towns flagged, the deadline by the route table */
        static const uint8_t routes[7][4] = {   /* 0x672bf8: town rows a, b, days */
            { 3, 4, 80, 0x20 }, { 9, 10, 130, 0x34 }, { 11, 13, 30, 0x0c }, { 12, 14, 40, 0x10 },
            { 28, 31, 120, 0x30 }, { 36, 37, 60, 0x18 }, { 38, 39, 90, 0x24 } };
        uint8_t *ta = *towns + (uint32_t)r[16] * GAMEWORLD_TOWN_STRIDE, *tb = *towns + (uint32_t)r[17] * GAMEWORLD_TOWN_STRIDE;
        wr32(ta + TOWN_BUILD_FLAGS, (uint32_t)rd32(ta + TOWN_BUILD_FLAGS) | 0x8000u);
        wr32(tb + TOWN_BUILD_FLAGS, (uint32_t)rd32(tb + TOWN_BUILD_FLAGS) | 0x8000u);
        uint8_t ra = town_rows[r[16]], rb = town_rows[r[17]];
        int found = 0;
        for (unsigned i = 0; i < 7 && !found; i++) {
            if ((routes[i][0] == ra && routes[i][1] == rb) || (routes[i][0] == rb && routes[i][1] == ra)) {
                uint32_t d = routes[i][2];
                wr32(r + 8, gw->tick + (((d >> 1) + d + 20) << 8));
                found = 1;
            }
        }
        if (!found) wr32(r + 8, gw->tick + 0x26c00u);
        rec[4] = 0x80;
        rec[5] = alderman_town;
        alderman_name(gw, towns, alderman, alderman_town, &rec[8], &rec[9]);
        rec[10] = r[16];
        rec[11] = r[17];
        rec[12] = r[13];
        uint8_t month; uint16_t year;
        calendar((uint32_t)rd32(r + 8), &rec[13], &month, &year);
        wr16(rec + 14, (uint16_t)(month + 12u * year - 1u));
        env->chronicle(env->ctx, r[13], rec);
        break;
    }
    case 2:                                     /* pirate hunt */
        wr32(r + 8, (gw->tick + 0x1e00u) | 0xffu);
        break;
    case 3: {                                   /* pirate hideout: the site's position, then the taker + the deadline */
        const uint8_t *m = merch(gw, r[13]);
        wr32(r + 8, (gw->tick + 0x1e00u) | 0xffu);
        wr16(r + 20, 0xffff);
        rec[4] = 110;
        rec[5] = alderman_town;
        wr16(rec + 8, 0);
        wr16(rec + 10, 0xffff);
        wr16(rec + 12, (uint16_t)rd32(sites + 52u * r[17]));
        wr16(rec + 14, (uint16_t)rd32(sites + 52u * r[17] + 4));
        env->chronicle(env->ctx, r[13], rec);
        rec[4] = 0x84;
        rec[5] = alderman_town;
        rec[8] = career_merchant_title(m);
        rec[9] = m[MERCH_HOME_RANK + m[MERCH_HOME]];
        rec[10] = m[0x1d];
        rec[11] = m[0x1c];
        uint16_t year;
        calendar((uint32_t)rd32(r + 8), &rec[12], &rec[13], &year);
        wr16(rec + 14, year);
        rec[13]--;
        env->chronicle(env->ctx, r[13], rec);
        break;
    }
    case 4: {                                   /* prosperity: the target = the population + 2000, in hundreds */
        wr32(r + 8, (gw->tick + 0x16d00u) | 0xffu);
        uint16_t p = (uint16_t)(rd16(*towns + (uint32_t)r[18] * GAMEWORLD_TOWN_STRIDE + TOWN_POPULATION) + 2000u);
        wr16(r + 16, (uint16_t)(p / 100u * 100u));
        break;
    }
    default:
        break;
    }
}

/* FUN_00532c50 — asm 0x532c50..0x532e14. */
int career_offer_valid(uint8_t *const *pool, uint16_t sched_count, uint32_t idx, const gameworld_t *gw,
                       const uint8_t *town_rows, const ships_ref_t *sh)
{
    if (idx >= sched_count) return 1;
    const uint8_t *r = *pool + idx * SCHED_REC;
    if (rd16(r + 6) != SCHED_TYPE_ALDERMAN_MISSION || r[13] <= gw->merchant_count) return 1;
    switch (r[12]) {
    case 0:                                     /* the site is free: no town on its row, no pirate fleet there */
        for (uint32_t i = 0; i < gw->town_count; i++)
            if (town_rows[i] == r[20]) return 0;
        for (unsigned f = 0; f < 5; f++)
            if (sh->fleets[f] && sh->fleets[f][0xe] == r[20]) return 0;
        return 1;
    case 1:                                     /* neither town already on a route */
        if (r[16] >= gw->town_count) return 0;
        if (rd32(gw->towns + (uint32_t)r[16] * GAMEWORLD_TOWN_STRIDE + TOWN_BUILD_FLAGS) & 0x8000) return 0;
        return !(rd32(gw->towns + (uint32_t)r[17] * GAMEWORLD_TOWN_STRIDE + TOWN_BUILD_FLAGS) & 0x8000);
    case 2: {                                   /* the pirate ship still a pirate (0x12) under the same captain bytes */
        uint16_t s = rd16(r + 16);
        if (s >= *sh->ship_count) return 0;
        const uint8_t *ship = *sh->ships + (uint32_t)s * SHIP_REC_SIZE;
        if (rd16(ship + 0x134) != 0x12) return 0;
        uint16_t sd = rd16(ship + 0x42);
        if (sd >= *sh->side_count) return 0;
        const uint8_t *side = *sh->side + 16u * sd;
        return side[2] == rd16(r + 18) && side[3] == rd16(r + 20);
    }
    case 3:                                     /* the fleet slot still holds a fleet at the site */
        if (r[16] >= 5) return 0;
        return sh->fleets[r[16]] && sh->fleets[r[16]][0xe] == r[17];
    case 4:                                     /* the town still under half the target */
        if (r[18] >= gw->town_count) return 0;
        return rd32(gw->towns + (uint32_t)r[18] * GAMEWORLD_TOWN_STRIDE + TOWN_POPULATION) < (int32_t)(rd16(r + 16) >> 1);
    default:
        return 1;
    }
}

/* FUN_004d7ac0 — asm 0x4d7ac0..0x4d7b05: i from head while i < size (u16 compare): kind +4 == 95 && u16 +10 == level. */
int career_has_rank_letter(const uint8_t *letters, uint16_t letters_size, uint32_t head, uint32_t level)
{
    for (uint32_t i = head; i < letters_size; i = rd16(letters + i * 16u + 6)) {
        const uint8_t *r = letters + i * 16u;
        if (r[4] == 95 && rd16(r + 10) == level) return 1;
    }
    return 0;
}

/* FUN_004f7510 — asm 0x4f7510..0x4f75eb; one record, +4 rewritten between the two sends. */
static void rank_letter(const uint8_t *m, uint8_t self, uint32_t town, uint16_t level, const uint8_t *letters,
                        uint16_t letters_size, const rank_env_t *env)
{
    if (town != m[MERCH_HOME] || !is_human(m)) return;
    if (career_has_rank_letter(letters, letters_size, rd16(m + MERCH_LETTER_HEAD), level)) return;
    uint8_t rec[16];
    memset(rec, 0, 16);
    rec[5] = m[MERCH_HOME];
    wr16(rec + 8, self);
    wr16(rec + 10, level);
    wr16(rec + 12, m[0x1c]);
    wr16(rec + 14, m[0x1d]);
    rec[4] = 94;
    env->chronicle(env->ctx, self, rec);
    rec[4] = 95;
    env->chronicle(env->ctx, self, rec);
}

/* FUN_004f75f0 — asm 0x4f75f0..0x4f7b4b. The town compares are the full dword; the bit is `1 << cl`. The rep tests are
 * fcomp m32 + `test ah, 1` (C0): skipped when rep < c or unordered. The value tests are signed (`jl`). The score gate
 * is `cmp cx, ax; jg` with cx the zero-extended byte 0x6737b8 (.rdata 120). */
void career_rank_review(uint8_t *m, uint32_t town, const gameworld_t *gw, uint8_t alderman, uint8_t alderman_town,
                        const uint8_t *letters, uint16_t letters_size, uint32_t offers_gate, const rank_env_t *env)
{
    uint16_t oi = rd16(m + MERCH_OFFICE_HEAD);
    uint8_t self = oi < gw->offices_count ? gw->offices[oi * GAMEWORLD_OFFICE_STRIDE + OFFICE_OWNER] : 0;
    uint8_t *rank = m + MERCH_HOME_RANK;
    if (alderman == self) {
        for (uint32_t i = 0; i < gw->town_count; i++) rank[i] = 7;
        return;
    }
    if (town_at(gw, town)[TOWN_MAYOR] == self) {
        rank[town] = 6;
        if (m[MERCH_CANDIDATE] != 0) return;
        if ((int16_t)career_hanse_score(m, gw) < 120) return;
        m[MERCH_CANDIDATE] = 1;
        if (offers_gate == 0) env->offers(env->ctx);
        if (!is_human(m)) return;
        uint8_t rec[16];
        memset(rec, 0, 16);
        rec[4] = 109;
        rec[5] = alderman_town;
        if (alderman >= gw->merchant_count) {
            const uint8_t *t = town_at(gw, alderman_town) + (3u - (alderman & 3u));
            rec[8] = 4;
            rec[9] = t[0x6d4];
            rec[10] = t[0x6d8];
        }
        rec[11] = career_merchant_title(m);
        rec[12] = m[0x1c];
        rec[13] = m[0x1d];
        env->chronicle(env->ctx, self, rec);
        return;
    }
    uint32_t flags;
    memcpy(&flags, m + MERCH_RANK_TOWNS, 4);
    int bit = (flags & (1u << (town & 31u))) != 0;
    float rep = rf(m, MERCH_REP + 4u * town);
    int32_t value;
    memcpy(&value, m + MERCH_VALUE, 4);
    static const float need_rep[5] = { 7.0f, 12.0f, 20.0f, 40.0f, 60.0f };
    static const int32_t need_value[5] = { 100000, 200000, 300000, 500000, 900000 };
    uint8_t r = rank[town];
    switch (r) {
    case 0: case 1: case 2: case 3: case 4:
        if (r >= 2 && !bit) return;
        if (!(rep >= need_rep[r])) return;
        if (value < need_value[r]) { rank_letter(m, self, town, (uint16_t)(r + 1), letters, letters_size, env); return; }
        rank[town] = (uint8_t)(r + 1);
        if (r != 0 || town == m[MERCH_HOME] || !is_human(m)) return;
        m[0x24]++;
        {
            uint8_t rec[16];
            memset(rec, 0, 16);
            rec[4] = 0x82;
            rec[5] = (uint8_t)town;
            wr16(rec + 8, career_merchant_title(m));
            wr16(rec + 10, rank[m[MERCH_HOME]]);
            wr16(rec + 12, m[0x1c]);
            wr16(rec + 14, m[0x1d]);
            env->chronicle(env->ctx, self, rec);
        }
        return;
    case 6: rank[town] = 5; return;
    case 7: rank[town] = bit ? 5 : 2; return;
    default: return;
    }
}

/* ---- FUN_004e09d4 the follow-ups of a passed Hanse Day (types 35 / 36 / 52) ---- */

static void wf(uint8_t *p, float f) { memcpy(p, &f, 4); }
static uint32_t rd32u(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint8_t *ship_p(const ships_ref_t *sh, uint32_t i) { return *sh->ships + i * SHIP_REC_SIZE; }
static uint8_t *convoy_p(const ships_ref_t *sh, uint32_t i) { return *sh->convoys + i * 60u; }

/* FUN_004f8ca0 (thiscall merchant, town) — asm 0x4f8ca0..0x4f8d17: fld m32, fsub m32 3.0, fstp m32. */
static void merchant_penalty(uint8_t *m, uint32_t town, const gameworld_t *gw)
{
    static const float k3 = 3.0f;
    if (town >= gw->town_count) {
        for (uint32_t t = 0; t < gw->town_count; t++)
            if (town_at(gw, t)[TOWN_FLAGS] & 0x40)
                wf(m + MERCH_STANDING + 12u * t, spill32((long double)rf(m, MERCH_STANDING + 12u * t) - k3));
    } else
        wf(m + MERCH_STANDING + 12u * town, spill32((long double)rf(m, MERCH_STANDING + 12u * town) - k3));
    wr16(m + 0x22, (uint16_t)(rd16(m + 0x22) - 60));
    if (m[0x1e]) m[0x1e]--;
}

/* FUN_004f92b0 (thiscall merchant, town, fit) — asm 0x4f92b0..0x4f935f: his ships fit for a Hanse measure / 5. */
static uint16_t merchant_ready_ships(const uint8_t *m, uint8_t town, int fit, const gameworld_t *gw,
                                     const ships_ref_t *sh, const followup_env_t *env)
{
    uint16_t n = 0;
    uint8_t bit = (uint8_t)((town_at(gw, town)[TOWN_FLAGS] & 1) << 1);
    for (uint32_t s = rd16(m + MERCH_SHIP_HEAD); s < *sh->ship_count; s = rd16(ship_p(sh, s) + 4)) {
        const uint8_t *p = ship_p(sh, s);
        if (rd32(p + 0x18) <= 0) continue;
        uint16_t st = rd16(p + 0x134);
        if ((st < 4 || st == 15 || st == 16) && !(bit & p[0xe]) && (!fit || env->ship_fit(env->ctx, (uint16_t)s)))
            n++;
    }
    return (uint16_t)(n / 5);
}

/* the side bytes +2 / +3 of the first pirate-fleet ship (fleets 0..4, ship list +4 from fleet +0xc) with a side
 * record — asm 0x4e0bdb (phase 0) / 0x4e0f8f (phase 2) */
static int fleet_side(const ships_ref_t *sh, uint8_t out[2])
{
    for (uint32_t f = 0; f < 5; f++) {
        const uint8_t *fl = sh->fleets[f];
        if (!fl) continue;
        for (uint32_t s = rd16(fl + 0xc); s < *sh->ship_count;) {
            const uint8_t *p = ship_p(sh, s);
            uint16_t side = rd16(p + SHIP_CAPTAIN);
            if (side < *sh->side_count) {
                const uint8_t *sd = *sh->side + 16u * side;
                out[0] = sd[2];
                out[1] = sd[3];
                return 1;
            }
            s = rd16(p + 4);
        }
    }
    return 0;
}

/* is convoy `c` on the convoy list (SHIPS+0xec, +8 links)? — the walks at 0x4e123d / 0x4e16fc / 0x4e1930 */
static int convoy_listed(const ships_ref_t *sh, const uint16_t *lists, uint16_t c)
{
    uint32_t i = lists[2];
    if (i == c) return 1;
    for (;;) {
        if (i >= *sh->convoy_count) return 0;
        i = rd16(convoy_p(sh, i) + 8);
        if (i == c) return 1;
    }
}

/* asm 0x4e1b18: free a report object left in +8 → 0 */
static int followup_drop(uint8_t *r, const followup_env_t *env)
{
    uint32_t obj = rd32u(r + 8);
    if (obj) {
        env->report_free(env->ctx, obj);
        wr32(r + 8, 0);
    }
    return 0;
}

/* phases 3 and 6 (the boycott's watch) — asm 0x4e10b6..0x4e11e7 */
static int boycott_watch(uint8_t *r, uint8_t *t, const gameworld_t *gw, const ships_ref_t *sh, uint32_t ops_gate,
                         const followup_env_t *env)
{
    int hit = 0;
    wr32(t + TOWN_FLAGS, rd32u(t + TOWN_FLAGS) | 0x400);
    for (uint32_t i = 0; i < gw->merchant_count; i++) {
        if (!is_human(merch(gw, i))) continue;
        for (uint32_t s = rd16(merch(gw, i) + MERCH_SHIP_HEAD); s < *sh->ship_count;) {
            const uint8_t *p = ship_p(sh, s);
            if (p[0x39] == r[20] && rd16(p + 0x134) == 3) {
                if (ops_gate == 0) {
                    uint32_t op[5] = { 0x81, i, 1, 0x100, r[20] };
                    env->op_submit(env->ctx, op);
                }
                hit = 1;
                break;
            }
            s = rd16(p + 4);
        }
    }
    uint32_t due = rd32u(r) + 0x45;
    if (hit) due = (due | 0xff) + 1;
    wr32(r, due);
    if (due > rd32u(r + 16) && r[21] != 6) {
        r[21] = 6;
        wr32(r + 16, due + 0x1c00);
    }
    return 1;
}

/* the pirate fleet's chase (phases 8 / 9) — asm 0x4e1683..0x4e18ea */
static int fleet_chase(uint8_t *r, const gameworld_t *gw, const ships_ref_t *sh, const uint16_t *lists,
                       const followup_env_t *env)
{
    uint32_t until = rd32u(r + 16);
    if (until < gw->tick) goto done;
    uint16_t ci = rd16(r + 22);
    if (ci >= *sh->convoy_count) return followup_drop(r, env);
    uint8_t *c = convoy_p(sh, ci);
    uint8_t *lead = ship_p(sh, rd16(c + 0x10));
    if (rd16(c + 0x12) == 20) { wr32(r, rd32u(r) + 0x40); return 1; }
    if (!convoy_listed(sh, lists, ci)) goto done;
    const uint8_t *tg = NULL;
    uint16_t t = rd16(lead + 0x3a);
    if (t < *sh->ship_count) {
        tg = ship_p(sh, t);
        if (rd16(tg + 0x134) != 0x12 || rd16(tg + 8) >= *sh->convoy_count) wr16(lead + 0x3a, 0xffff);
    } else if (gw->tick < until) {
        for (uint32_t f = 0; f < 5; f++) {
            const uint8_t *fl = sh->fleets[f];
            if (!fl) continue;
            for (uint32_t s = rd16(fl + 0xc); s < *sh->ship_count;) {
                const uint8_t *p = ship_p(sh, s);
                uint16_t pc = rd16(p + 8);
                if (pc < *sh->convoy_count && (rd16(p + 0xa) < *sh->ship_count || rd16(p + 0xc) < *sh->ship_count) &&
                    rd16(convoy_p(sh, pc) + 0x10) == s) {
                    wr16(lead + 0x3a, (uint16_t)s);
                    tg = p;
                    f = 5;
                    break;
                }
                s = rd16(p + 4);
            }
        }
    }
    if (rd16(lead + 0x3a) >= *sh->ship_count) {
        env->ship_sail(env->ctx, rd16(c + 0x10), r[20], 0, 0, rd16(c + 0x10));
        wr32(r, rd32u(r) + 32);
        return 1;
    }
    int16_t x = (int16_t)rd16(tg + 0x1e), y = (int16_t)rd16(tg + 0x22);
    const uint8_t *path = (const uint8_t *)(uintptr_t)rd32u(tg + 0x24);
    if (path) {
        int32_t k = (int32_t)(gw->tick & 7);
        if (k < rd32(path + 4)) {
            const uint8_t *pt = (const uint8_t *)(uintptr_t)rd32u(path) + 4u * (uint32_t)k;
            x = (int16_t)rd16(pt);
            y = (int16_t)rd16(pt + 2);
        }
    }
    env->ship_sail(env->ctx, rd16(c + 0x10), 0xff, x, y, rd16(c + 0x10));
    int32_t dx = (int32_t)(int16_t)rd16(tg + 0x1e) - (int16_t)rd16(lead + 0x1e);
    uint32_t due = rd32u(r);
    if (dx > 0) due += dx > 107 ? 107u : (uint32_t)(dx + 1);
    else due += dx < -70 ? 70u : (uint32_t)(1 - dx);
    wr32(r, due);
    return 1;
done:
    r[21] = 10;
    wr32(r, rd32u(r) + 1);
    return 1;
}

int career_hanse_followup(uint8_t *r, uint16_t idx, const gameworld_t *gw, const ships_ref_t *sh, uint16_t *lists,
                          const uint8_t *town_rows, uint8_t alderman_town, uint32_t local_player, uint32_t multiplayer,
                          uint32_t ops_gate, const followup_env_t *env)
{
    uint8_t town = r[20];
    if (town >= gw->town_count) return 0;
    uint8_t *t = town_at(gw, town);
    uint16_t type = rd16(r + 6);
    uint8_t rec[16];
    switch (r[21]) {
    case 0: {                                                    /* asm 0x4e0a3b */
        r[21] = 1;
        wr32(r, (rd32u(r) + 0x100) & ~0xffu);
        uint32_t em[16], ev[16], n = 0;
        for (uint32_t i = 0; i < gw->merchant_count; i++) {
            const uint8_t *m = merch(gw, i);
            if (!is_human(m)) continue;
            em[n] = i & 0xff;
            uint32_t v = merchant_ready_ships(m, town, type != SCHED_TYPE_BOYCOTT, gw, sh, env);
            ev[n] = v;
            if (v <= 1) n += v;
            else if (rd16(m + MERCH_FLEET_SIZE) > 10) {
                n++;
                em[n] = i & 0xff;
                ev[n] = (uint32_t)rd16(m + MERCH_FLEET_SIZE) >> 1;
                n++;
            }
        }
        for (uint32_t i = 1; i < n; i++) {               /* asm 0x4e0b19: pairs (k-1, k) for k = n-1 .. i+1 */
            uint32_t sw = 0xffffff;
            if (n - 1 > i) {
                for (uint32_t k = n - 1; k > i; k--)
                    if (ev[k - 1] < ev[k]) {
                        uint32_t a = ev[k - 1], b = em[k - 1];
                        ev[k - 1] = ev[k]; em[k - 1] = em[k];
                        ev[k] = a; em[k] = b;
                        sw = b;
                    }
                if (sw != 0xffffff) continue;
            }
            i = n;
        }
        uint32_t take = type != SCHED_TYPE_BOYCOTT ? 8 : 2;
        if (take > n) take = n;
        uint32_t j = 0;
        for (; j < take; j++) r[8 + j] = (uint8_t)em[j];
        for (; j < 8; j++) r[8 + j] = 0xff;
        memset(rec, 0, 16);
        rec[4] = 72;
        rec[5] = alderman_town;
        if (type == SCHED_TYPE_PIRATE_FLEET) {
            rec[11] = 2;
            fleet_side(sh, rec + 14);
        } else
            rec[11] = (uint8_t)(type - 35);
        rec[12] = town;
        for (uint32_t i = 0; i < gw->merchant_count; i++) {
            const uint8_t *m = merch(gw, i);
            if (!is_human(m)) continue;
            rec[8] = m[MERCH_HOME_RANK + m[MERCH_HOME]];
            rec[9] = m[0x1c];
            rec[10] = m[0x1d];
            uint8_t cnt = 0;
            for (uint32_t k = 0; k < 8; k++)
                if (r[8 + k] == i) {
                    if (rec[11] || !cnt) cnt++;
                    else r[8 + k] = 0xff;
                }
            rec[13] = cnt;
            env->chronicle(env->ctx, (int32_t)i, rec);
        }
        return 1;
    }
    case 1:                                                      /* asm 0x4e0d23 */
        if (type != SCHED_TYPE_PIRATE_FLEET) wr32(t + TOWN_FLAGS, rd32u(t + TOWN_FLAGS) | 0x400);
        if (type == SCHED_TYPE_BLOCKADE) {
            if (multiplayer) {
                for (uint32_t i = 0; i < gw->merchant_count; i++)
                    if (is_human(merch(gw, i))) env->notice(env->ctx, 0, -1, town);
            } else
                env->notice(env->ctx, (uint16_t)local_player, 1, town);
            env->letter(env->ctx, town);
        }
        wr16(r + 22, env->convoy_build(env->ctx, town, idx, type != SCHED_TYPE_BOYCOTT, type == SCHED_TYPE_PIRATE_FLEET));
        r[21] = 2;
        wr32(r, rd32u(r) + 0x900);
        return 1;
    case 2: {                                                    /* asm 0x4e0e57 */
        memset(rec, 0, 16);
        rec[4] = 76;
        rec[5] = alderman_town;
        rec[11] = type == SCHED_TYPE_PIRATE_FLEET ? 2 : (uint8_t)(type - 35);
        rec[12] = town;
        for (uint32_t j = 0; j < 8; j++) {
            uint8_t s = r[8 + j];
            if (s < gw->merchant_count) {
                uint8_t *m = merch(gw, s);
                merchant_penalty(m, 0xff, gw);
                rec[8] = m[MERCH_HOME_RANK + m[MERCH_HOME]];
                rec[9] = m[0x1c];
                rec[10] = m[0x1d];
                rec[13] = 1;
                for (uint32_t k = j + 1; k < 8; k++)
                    if (r[8 + k] == s) {
                        rec[13]++;
                        r[8 + k] = 0xff;
                        merchant_penalty(m, 0xff, gw);
                    }
                env->chronicle(env->ctx, s, rec);
            }
            r[8 + j] = 0xff;
        }
        if (type == SCHED_TYPE_PIRATE_FLEET) {
            wr32(r, rd32u(r) + 1);
            wr32(r + 8, 0);
            r[14] = 0;                                           /* byte_672859 */
            r[21] = 7;
            fleet_side(sh, r + 12);
        } else if (type == SCHED_TYPE_BLOCKADE) {
            wr32(t + TOWN_FLAGS, rd32u(t + TOWN_FLAGS) | 0x200);
            wr32(r, rd32u(r) + 0xa00);
            r[21] = 4;
        } else {
            r[21] = 3;
            wr32(r, rd32u(r) + 0x40);
            wr32(r + 16, gw->tick + 0xa00);
        }
        return 1;
    }
    case 6:                                                      /* asm 0x4e1080 */
        if (!(rd32u(r + 16) >= rd32u(r) && (int16_t)rd16(t + TOWN_MOOD) >= -10)) {
            t[0x6f0] = 0xff;
            wr32(r, rd32u(r) + 5);
            r[21] = 5;
            return 1;
        }
        /* fall through */
    case 3:
        return boycott_watch(r, t, gw, sh, ops_gate, env);
    case 4:                                                      /* asm 0x4e11ec */
        if ((int16_t)rd16(t + TOWN_MOOD) >= -20) { wr32(r, rd32u(r) + 0x100); return 1; }
        t[0x6f0] = 0xff;
        wr32(r, rd32u(r) + 1);
        r[21] = 5;
        return 1;
    case 5: {                                                    /* asm 0x4e122b */
        uint16_t ci = rd16(r + 22);
        if (ci < *sh->convoy_count && lists[2] != ci) {
            /* asm 0x4e124a: the first link is read from the head before any range check. DEVIATION: a head past
             * the convoy count (an empty list) counts as "not listed" instead of reading past the pool. */
            uint32_t i = lists[2];
            if (i >= *sh->convoy_count) { wr32(r, rd32u(r) + 32); return 1; }
            for (;;) {
                i = rd16(convoy_p(sh, i) + 8);
                if (i >= *sh->convoy_count) { wr32(r, rd32u(r) + 32); return 1; }
                if (i == ci) break;
            }
        }
        memset(rec, 0, 16);
        rec[4] = 92;
        rec[5] = alderman_town;
        uint32_t fl = rd32u(t + TOWN_FLAGS);
        wr16(rec + 12, (uint16_t)(town + ((fl & 0x200) ? 0x100 : 0)));
        wr32(t + TOWN_FLAGS, fl & ~0x600u);
        for (uint32_t i = 0; i < gw->merchant_count; i++) {
            const uint8_t *m = merch(gw, i);
            if (!is_human(m)) continue;
            wr16(rec + 8, m[0x1c]);
            wr16(rec + 10, m[0x1d]);
            uint16_t k = 0;
            if (ci < *sh->convoy_count)
                for (uint32_t s = rd16(convoy_p(sh, ci) + 0xa); s < *sh->ship_count; s = rd16(ship_p(sh, s) + 6))
                    if (ship_p(sh, s)[0] == i) k++;
            wr16(rec + 14, k);
            env->chronicle(env->ctx, (int32_t)i, rec);
        }
        if (ci >= *sh->convoy_count) return 0;
        uint8_t *c = convoy_p(sh, ci);
        for (uint16_t s = rd16(c + 0xa); s < *sh->ship_count; s = rd16(c + 0xa)) {
            uint8_t *p = ship_p(sh, s);
            wr16(c + 0xa, rd16(p + 6));
            p[0x3c] |= 0x60;
            wr16(p + 6, 0xffff);
            wr16(p + 8, 0xffff);
            wr16(p + 0x134, 3);
            if (rd16(p + 6) == 0xffff) {
                wr16(p + 0x134, 0);
                wr16(p + 0x3c, rd16(p + 0x3c) | 0x20);
                wr16(p + 6, lists[0]);
                lists[0] = s;
            }
            wr16(p + 0x138, 0x20);
        }
        return 0;
    }
    case 7: {                                                    /* asm 0x4e1472 */
        uint16_t ci = rd16(r + 22);
        if (ci >= *sh->convoy_count) return followup_drop(r, env);
        uint8_t *c = convoy_p(sh, ci);
        uint32_t w = 1;
        uint16_t s = rd16(c + 0xa);
        if (rd16(c + 0x12) == 11) {
            wr16(c + 0x16, (uint16_t)(rd16(c + 0x16) + 1));
            if (rd16(c + 0x16) >= 0x40) r[21] = 8;
        } else {
            w = rd32u(c + 0xc) >> 1;
            wr32(c + 0x18, rd32u(c + 0x18) | 0x20);
            wr16(c + 0x12, 11);
            wr16(c + 0x16, 0);
        }
        while (s < *sh->ship_count) {
            uint8_t *p = ship_p(sh, s);
            s = rd16(p + 6);
            wr16(p + 0x138, rd16(c + 0x16));
            uint16_t st = rd16(c + 0x12);
            if (rd16(p + 0x134) != st) {
                wr16(p + 0x3c, rd16(p + 0x3c) | 0xa0);
                wr16(p + 0x134, st);
                wr32(p + 0x30, w);
            }
        }
        wr32(r, rd32u(r) + 1);
        return 1;
    }
    case 8: {                                                    /* asm 0x4e153c */
        uint16_t ci = rd16(r + 22);
        if (ci >= *sh->convoy_count) return followup_drop(r, env);
        uint8_t *c = convoy_p(sh, ci);
        c[0x1e] = c[0x1c];
        wr32(c + 0x18, rd32u(c + 0x18) | 0x20);
        uint16_t li = rd16(c + 0x10);
        wr16(c + 0x1c, 0xff);
        wr16(c + 0x16, 0);
        wr16(c + 0x12, 22);
        uint8_t *lead = ship_p(sh, li);
        uint16_t s = rd16(c + 0xa);
        const uint8_t *site = sh->sites + 52u * town_rows[town];
        wr16(lead + 0x1e, rd16(site));
        wr16(lead + 0x1c, 0);
        wr16(lead + 0x22, rd16(site + 4));
        wr16(lead + 0x20, 0);
        wr32(lead + 0x30, 0);
        env->order_splice(env->ctx, rd16(c + 0x10), lists[1]);
        while (s < *sh->ship_count) {
            uint8_t *p = ship_p(sh, s);
            wr16(p + 0x138, 0);
            wr32(p + 0x1c, rd32u(lead + 0x1c));
            s = rd16(p + 6);
            wr32(p + 0x20, rd32u(lead + 0x20));
            wr16(p + 0x3c, rd16(p + 0x3c) | 0x20a8);
            wr16(p + 0x134, rd16(c + 0x12));
            wr32(p + 0x30, rd32u(lead + 0x30));
            p[0x39] = c[0x1c];
        }
        r[21] = 9;
        wr16(lead + 0x3a, 0xffff);
        wr32(r + 16, 75u * rd16(r + 22) + rd32u(r) + 0x1f00);
        return fleet_chase(r, gw, sh, lists, env);
    }
    case 9:
        return fleet_chase(r, gw, sh, lists, env);
    case 10: {                                                   /* asm 0x4e18ef */
        uint16_t ci = rd16(r + 22);
        if (ci >= *sh->convoy_count) return followup_drop(r, env);
        uint8_t *c = convoy_p(sh, ci);
        uint8_t *lead = ship_p(sh, rd16(c + 0x10));
        if (!convoy_listed(sh, lists, ci)) { wr32(r, rd32u(r) + 0x40); return 1; }
        if (rd16(c + 0x12) != 22) return followup_drop(r, env);
        wr16(lead + 0x3a, 0xffff);
        env->ship_sail(env->ctx, rd16(c + 0x10), town, 0, 0, rd16(c + 0x10));
        const uint8_t *site = sh->sites + 52u * town_rows[town];
        int32_t d = rd32(site) - (int16_t)rd16(lead + 0x1e);
        if (d < 0) d = -d;
        int32_t ly = (int16_t)rd16(lead + 0x22), sy = rd32(site + 4);
        d += sy > ly ? sy - ly : ly - sy;
        d >>= 1;
        if (d > 70) { wr32(r, rd32u(r) + 70); return 1; }
        if (d > 10) { wr32(r, rd32u(r) + (uint32_t)(d - 7)); return 1; }
        if (rd32u(r + 8) == 0) wr32(r + 8, env->report_new(env->ctx));
        for (uint32_t i = 0; i < gw->merchant_count; i++)   /* retail's counter is a byte (bl) */
            if (is_human(merch(gw, i)))
                env->report_send(env->ctx, rd32u(r + 8), (uint8_t)i, r[12], r[13], r[14]);
        uint32_t obj = rd32u(r + 8);
        if (obj) env->report_free(env->ctx, obj);
        wr32(r + 8, 0);
        wr16(c + 0x12, 15);
        wr32(c + 0x18, rd32u(c + 0x18) | 0x20);
        for (uint16_t s = rd16(c + 0xa); s < *sh->ship_count;) {
            uint8_t *p = ship_p(sh, s);
            if (rd16(p + 0x134) == 22) {
                wr16(p + 0x3c, rd16(p + 0x3c) | 0x20);
                wr16(p + 0x134, 15);
            }
            s = rd16(p + 6);
        }
        return 0;
    }
    default:
        return 0;
    }
}

/* ---- FUN_004d9fc0 the free day for a Hanse Day / meeting; FUN_004ea594 the town event (type 48) ---- */

uint32_t career_sched_slot(const uint8_t *pool, uint16_t head, uint16_t size, uint32_t due, uint32_t town)
{
    due &= ~0xffu;
    uint32_t lo = due - 0x100u, hi = due + 0x100u;
    for (uint32_t i = head; i < size; i = rd16(pool + i * SCHED_REC + 4)) {
        const uint8_t *r = pool + i * SCHED_REC;
        uint16_t type = rd16(r + 6);
        uint32_t d = rd32u(r);
        if (type == SCHED_TYPE_DIET || (type == SCHED_TYPE_HANSE_DAY && r[8] == town) || (type == 46 && r[12] == town)) {
            if (lo <= d && hi >= d) due = (d & ~0xffu) + 0x200u;
        } else if (type != SCHED_TYPE_HANSE_DAY && type != 46 && d > hi)
            break;
    }
    return due;
}

/* FUN_004f91c0 (thiscall merchant) — asm 0x4f91ec..0x4f91f8: fld m32, fsub m32 1.5 (flt_672F28), fstp m32. */
static void standing_drop(uint8_t *m, const gameworld_t *gw)
{
    static const float k15 = 1.5f;
    for (uint32_t t = 0; t < gw->town_count; t++)
        if (town_at(gw, t)[TOWN_FLAGS] & 0xc0)
            wf(m + MERCH_STANDING + 12u * t, spill32((long double)rf(m, MERCH_STANDING + 12u * t) - k15));
}

int career_town_event(const sched_ref_t *s, uint16_t size, const gameworld_t *gw, uint8_t alderman,
                      uint8_t alderman_town, uint8_t *const *fleets, const town_event_env_t *env)
{
    uint16_t head = *s->head;
    uint8_t *r = *s->pool + head * SCHED_REC;
    uint32_t t8 = rd32u(r + 8), due = rd32u(r);
    uint8_t c[16];
    if (t8 == 0) return 0;
    if (alderman < gw->merchant_count && is_human(merch(gw, alderman))) {
        uint8_t *m = merch(gw, alderman);
        int quiet = r[12] == 6 || r[19] == 5 || r[19] == 6;
        memset(c, 0, sizeof c);
        c[4] = 119; c[5] = alderman_town;
        if (due < t8 + 0xa00u) {
            int32_t to = -1;
            int notice = 1;
            wr32(r, t8 + 0xa00u);
            c[8] = r[18]; c[9] = r[19];
            switch (r[19]) {
            case 0: c[10] = r[20]; break;
            case 2: {
                r[20] = (uint8_t)(r[20] % 5);
                if (!fleets[r[20]])
                    for (uint8_t i = 0; i < 5; i++)
                        if (fleets[i]) { r[20] = i; i = 5; }   /* retail: al := 5, then ++ ends the loop */
                if (fleets[r[20]]) c[10] = 25;
                else { uint8_t junk; env->fleet_where(env->ctx, NULL, &junk, &c[10]); }
                break;
            }
            case 5: case 6:
                to = alderman; notice = 0;
                /* fall through */
            case 7:
                c[10] = r[20]; c[11] = r[21]; c[12] = m[0x1c]; c[13] = m[0x1d];
                break;
            default: break;
            }
            env->chronicle(env->ctx, to, c);
            if (notice) env->notice(env->ctx, alderman, alderman_town, 0x21, r[18]);
            return 1;
        }
        if (due < t8 + 0x1400u) {
            if (!quiet) { c[14] = 1; env->chronicle(env->ctx, alderman, c); }
            wr32(r, (t8 + 0x1500u) & ~0xffu);
            return 1;
        }
        if (!quiet) {
            c[14] = 2;
            env->chronicle(env->ctx, alderman, c);
            standing_drop(m, gw);
        }
        return 0;
    }
    if (r[19] >= 5) return 0;
    if (due < t8 + 0x100u) {
        memset(c, 0, sizeof c);
        c[4] = 119; c[5] = alderman_town; c[8] = r[18]; c[9] = r[19];
        if (r[19] == 0) c[10] = r[20];
        else if (r[19] == 2) { uint8_t junk; env->fleet_where(env->ctx, fleets[r[20]], &junk, &c[10]); }
        env->chronicle(env->ctx, -1, c);
        wr32(r, t8 + 0x100u);
        return 1;
    }
    uint32_t nd = career_sched_slot(*s->pool, head, size, gw->tick + 0xa00u, alderman_town);
    *s->lock = 0;
    uint8_t *n = env->sched_alloc(env->ctx, nd);
    *s->lock = 1;
    r = *s->pool + *s->head * SCHED_REC;
    wr16(n + 6, SCHED_TYPE_HANSE_DAY);
    n[8] = alderman_town;
    n[9] = r[12] ? r[18] : 0xff;
    n[10] = r[19]; n[11] = r[12]; n[12] = r[20]; n[13] = r[21]; n[14] = r[12];
    memset(n + 15, 0, 8);
    memset(c, 0, sizeof c);
    c[4] = 120; c[5] = alderman_town;
    if (alderman < gw->merchant_count) {
        const uint8_t *m = merch(gw, alderman);
        c[14] = m[0x1c]; c[15] = m[0x1d];
        c[13] = career_merchant_title(m);
    } else {
        const uint8_t *t = town_at(gw, alderman_town);
        uint8_t k = (uint8_t)(~t[TOWN_MAYOR] & 3);
        c[14] = t[0x6d4 + k]; c[15] = t[0x6d8 + k]; c[13] = t[0x6e0 + k];
    }
    uint16_t year;
    calendar(rd32u(n), &c[8], &c[9], &year);
    c[10] = n[9];
    c[11] = (uint8_t)((n[14] << 4) + n[10]);
    if (n[10] == 0) c[12] = n[12];
    env->chronicle(env->ctx, -1, c);
    return 0;
}

/* ---- FUN_004eab94 the extra tax on rich merchants (type 49) ---- */

static uint8_t *office_p(const gameworld_t *gw, uint32_t i) { return gw->offices + i * GAMEWORLD_OFFICE_STRIDE; }

void career_extra_tax(const sched_ref_t *s, const gameworld_t *gw, const extra_tax_env_t *env)
{
    const uint8_t *r = *s->pool + *s->head * SCHED_REC;
    uint32_t town = r[12];
    if (town >= gw->town_count) return;
    uint8_t *t = town_at(gw, town);
    uint32_t n = 0, wsum = 0;
    for (uint16_t o = rd16(t + 0x784); o < gw->offices_count;) {
        const uint8_t *op = office_p(gw, o);
        o = rd16(op + 0x2ca);
        n++;
        wsum += (uint32_t)rd16(op + 0x2d2) + rd16(op + 0x2d4) + 1;
    }
    if (n == 0) return;
    uint32_t tax = rd32u(r + 8);
    env->ledger(env->ctx, t, tax, 2);
    uint8_t c[16];
    memset(c, 0, sizeof c);
    c[4] = 108; c[5] = (uint8_t)town;
    wr32(c + 12, tax);
    uint32_t half = tax >> 1, base = half / n;
    int marked = 0;
    for (uint16_t o = rd16(t + 0x784); o < gw->offices_count;) {
        const uint8_t *op = office_p(gw, o);
        uint16_t next = rd16(op + 0x2ca), owner = rd16(op + 0x2c4);
        uint32_t x = base + half * ((uint32_t)rd16(op + 0x2d4) + rd16(op + 0x2d2) + 1) / wsum;
        uint8_t *m = merch(gw, owner);
        wr32(m + 0x4bc, rd32u(m + 0x4bc) + x);
        uint32_t shown = x;
        int32_t money = rd32(m);
        if (money > 0) {
            if ((uint32_t)money > x) { wr32(m, (uint32_t)money - x); x = 0; goto paid; }
            x -= (uint32_t)money;
            wr32(m, 0);
        }
        while (x) {
            shown |= 0x80000000u;
            *s->lock = 0;
            uint8_t *l = env->sched_alloc(env->ctx, gw->tick + 0x700u);
            *s->lock = 1;
            wr16(l + 6, 1);
            l[18] = 0; l[21] = 0; l[22] = 0; l[23] = 0;
            if (x > 250000u) { wr32(l + 8, 250000u); x -= 250000u; }
            else { wr32(l + 8, x); x = 0; }
            l[19] = 0; l[16] = 0xff; l[17] = op[0x2c4];
            wr32(l + 12, gw->tick); l[12] = 0;
            l[20] = t[0x2c0];
        }
    paid:
        wr32(c + 8, shown);
        env->chronicle(env->ctx, owner, c);
        if (m[0x19] != town && owner != t[TOWN_MAYOR] && (rd32u(t + TOWN_BUILD_FLAGS) & 0x100))
            marked = 1;
        o = next;
    }
    if (!marked || (t[TOWN_FLAGS] & 0x40)) return;
    *s->lock = 0;
    uint8_t *e = env->sched_alloc(env->ctx, gw->tick + 0x100u);
    *s->lock = 1;
    wr16(e + 6, SCHED_TYPE_TOWN_EVENT);
    wr32(e + 8, gw->tick);
    e[18] = t[0x2c0]; e[19] = 1; e[20] = 0xff; e[21] = 0;
    uint32_t q = tax / 50000u;
    e[12] = (uint8_t)(q < 5 ? 5 - q : 1);
    for (uint32_t i = 0; i < gw->town_count; i++) {
        const uint8_t *h = town_at(gw, i);
        if (!(h[TOWN_FLAGS] & 0x40)) continue;
        uint8_t may = h[TOWN_MAYOR];
        if (may >= gw->merchant_count) {
            uint8_t k = (uint8_t)(~may & 3);
            e[13] = h[0x6d4 + k]; e[14] = h[0x6d8 + k]; e[15] = (uint8_t)i; e[16] = h[0x6e0 + k]; e[17] = h[0x6e4 + k];
            return;
        }
        const uint8_t *am = merch(gw, may);
        if (is_human(am)) continue;
        e[13] = am[0x1c]; e[14] = am[0x1d]; e[15] = (uint8_t)i; e[16] = career_merchant_title(am); e[17] = am[0x39c + am[0x19]];
        return;
    }
}

/* ---- FUN_004e5b84 a trial (type 5) ---- */

/* FUN_004f8f10 (thiscall merchant, town, crime) — asm 0x4f8f34..0x4f8fa4: fld m32, fsub m32 K, fstp m32. */
static void crime_standing_hit(uint8_t *m, uint32_t town, uint32_t crime)
{
    static const float k1 = 1.0f, k2 = 2.0f, k4 = 4.0f, k6 = 6.0f, k8 = 8.0f;
    const float *k;
    switch (crime) {
    case 0: case 9: case 10: case 13: k = &k2; break;
    case 1: case 11: k = &k4; break;
    case 2: k = &k1; break;
    case 3: case 4: case 12: case 14: k = &k6; break;
    case 15: k = &k8; break;
    default: return;
    }
    wf(m + MERCH_STANDING + 12u * town, spill32((long double)rf(m, MERCH_STANDING + 12u * town) - *k));
}

static void put16(uint8_t *p, uint16_t v) { wr16(p, v); }

int career_trial(uint8_t *rec, uint16_t idx, const gameworld_t *gw, uint32_t net, uint32_t ops_gate, const trial_env_t *env)
{
    uint8_t c[16];
    memset(c, 0, sizeof c);
    if (rec[11] >= gw->town_count || rec[9] >= gw->town_count || rec[8] >= gw->merchant_count) return 0;
    uint8_t *m = merch(gw, rec[8]);
    uint8_t crime = rec[16];
    if (rec[17] == 0) {
        rec[17] = 1;
        c[5] = rec[11];
        switch (crime) {
        case 0: case 1: case 4:
            c[4] = 25; c[8] = m[0x1c]; c[9] = m[0x1d]; c[10] = crime; c[11] = rec[9];
            break;
        case 2: case 9: case 10: case 11: case 12:
            c[4] = 25; c[8] = m[0x1c]; c[9] = m[0x1d]; c[10] = crime; c[11] = rec[11]; memcpy(c + 12, rec + 22, 2);
            break;
        case 3: {
            c[4] = 25; c[8] = m[0x1c]; c[9] = m[0x1d]; c[10] = crime; c[11] = rec[9];
            const uint8_t *o = merch(gw, rec[10] < gw->merchant_count ? rec[10] : rec[9]);
            c[12] = o[0x1c]; c[13] = o[0x1d];
            break;
        }
        case 5: case 6: case 7: case 8:
            c[4] = 10; put16(c + 8, m[0x1c]); put16(c + 10, m[0x1d]); put16(c + 12, crime);
            break;
        case 13: case 14: case 15:
            c[4] = 25; c[8] = m[0x1c]; c[9] = m[0x1d]; memcpy(c + 12, rec + 22, 2); c[10] = crime; c[11] = rec[9];
            break;
        default:
            return 0;
        }
        if (is_human(m)) {
            env->chronicle(env->ctx, rec[8], c);
            env->notice(env->ctx, rec[8], 1, rec[11], 0x1b, rec[11]);
        }
        if (net & 0xc) {
            if (ops_gate == 0) {
                uint32_t op[5] = { 128, idx, 0, 0, 0 };
                op[2] = (uint32_t)env->rand(env->ctx);
                op[3] = (uint32_t)env->rand(env->ctx);
                env->op_submit(env->ctx, op);
            }
            wr16(rec + 18, 0xffff); wr16(rec + 20, 0xffff);
        } else {
            wr16(rec + 18, (uint16_t)env->rand(env->ctx));
            wr16(rec + 20, (uint16_t)env->rand(env->ctx));
        }
        uint32_t due = rd32u(rec);
        wr32(rec, (due + (((due & 7) + 8) << 8)) | 0x80u);
        return 1;
    }
    /* the councillors' seats held by the accused */
    int held = 0;
    uint8_t *t = town_at(gw, rec[11]);
    for (int i = 0; i < 8; i++) {
        if (i == 4) {
            t = town_at(gw, rec[9]);
            if (held >= 2) break;
        }
        if (t[TOWN_SEATS + (i & 3)] == rec[8]) { t[TOWN_SEATS + (i & 3)] = 0xff; held++; }
    }
    if (held >= 2 || (held == 1 && rd16(rec + 18) <= 20000)) {
        if (!is_human(m)) return 0;
        c[4] = 74; c[5] = rec[11];
        put16(c + 8, (uint16_t)((m[0x1c] << 8) + m[0x1d]));
        if (crime == 3) {
            const uint8_t *o = merch(gw, rec[10]);
            put16(c + 10, (uint16_t)((o[0x1c] << 8) + o[0x1d]));
        }
        put16(c + 12, rec[9]);
        put16(c + 14, crime < 9 ? crime : 2);
        env->chronicle(env->ctx, rec[8], c);
        return 0;
    }
    /* convicted */
    uint32_t r20 = rd16(rec + 20), a = 0xff, b = 0xff;   /* a: first town (ebp), b: second (edi) */
    int32_t term;
    switch (crime) {
    case 0: case 13: term = (int32_t)(r20 % 11) + 10; b = rec[9]; a = rec[11]; break;
    case 1: case 11: term = (int32_t)(r20 % 21) + 30; a = rec[11]; break;
    case 2: term = (int32_t)(r20 % 7) + 2; a = rec[11]; break;
    case 3: case 14: term = (int32_t)(r20 % 21) + 60; b = rec[9]; a = rec[11]; break;
    case 4: case 12: term = (int32_t)(r20 % 21) + 60; a = rec[11]; break;
    case 5: case 6: case 7: term = (int32_t)(r20 % 7) + 2; break;
    case 8: term = (int32_t)(r20 % 21) + 30; b = m[0x19]; a = rec[11]; break;
    case 9: case 10: term = (int32_t)(r20 % 11) + 10; a = rec[11]; break;
    case 15: rec[17] = 3; term = (rec[20] & 7) + 10; b = rec[9]; a = rec[11]; break;
    default: return 0;
    }
    if (a < gw->town_count) crime_standing_hit(m, a, crime);
    if (b < gw->town_count) crime_standing_hit(m, b, rec[16]);
    int32_t value = rd32(m + MERCH_VALUE);
    int64_t prod = value >= 5000 ? (int64_t)value * term : (int64_t)5000 * term;
    int32_t fine = (int32_t)(((uint32_t)(int32_t)(prod / 500000) + 1u) * 500u);
    if (fine > 32750000) fine = 32750000;
    uint32_t good = 0;
    if (rec[17] == 1) {
        uint32_t fl = rd32u(town_at(gw, m[0x19]) + TOWN_FLAGS);
        if (fl & 0x20000) {
            good = ((int32_t)fl >> 18) & 0x1f;
            uint8_t *o = env->office(env->ctx, rec[8], (uint16_t)a);
            uint32_t unit = econ_barrel_flag[good] ? 200u : 2000u;
            uint32_t x = (uint32_t)x87_ftol((long double)spill32((long double)fine) / econ_base_price[good]);
            x -= x % unit;
            if (o && rd32u(o + 4 + 4 * good) >= x) {
                rec[17] = 2;
                wr32(o + 4 + 4 * good, rd32u(o + 4 + 4 * good) - x);
                fine = (int32_t)(x / unit);
            }
        }
    }
    if (is_human(m)) {
        c[4] = 75; c[5] = rec[11]; c[8] = (uint8_t)(rec[17] - 1);
        switch (rec[17]) {
        case 1: put16(c + 10, (uint16_t)(fine / 500)); break;
        case 2: c[10] = (uint8_t)good; c[11] = (uint8_t)fine; break;
        case 3: c[10] = rec[9]; c[11] = (uint8_t)term; break;
        default: break;
        }
        c[12] = rec[16]; c[13] = m[0x1c]; c[14] = m[0x1d];
        if (rec[16] < 2) c[15] = rec[9];
        else if (rec[16] == 3) {
            const uint8_t *o = merch(gw, rec[10] < gw->merchant_count ? rec[10] : rec[9]);
            c[9] = o[0x1c]; c[15] = o[0x1d];
        }
        env->chronicle(env->ctx, rec[8], c);
        env->notice(env->ctx, rec[8], 1, rec[11], 0x1c, rec[11]);
    }
    if (rec[17] == 1) {
        uint8_t acc = rec[8], court = rec[11];
        wr32(rec, rd32u(rec) + 0x1400u);
        wr16(rec + 6, 1);
        wr32(rec + 8, (uint32_t)fine & 0x7fffffffu);
        wr32(rec + 12, gw->tick); rec[12] = 0;
        rec[16] = 0xff;
        wr16(rec + 17, acc); rec[19] = 0;
        wr16(rec + 20, court); rec[22] = 0; rec[23] = 0;
        return 1;
    }
    if (rec[17] != 3) return 0;
    uint8_t acc = rec[8], town = rec[9];
    wr32(m + MERCH_JAILED, rd32u(m + MERCH_JAILED) | (1u << town));
    wr16(rec + 6, SCHED_TYPE_JAIL);
    wr32(rec + 8, town);
    wr32(rec + 12, acc);
    wr32(rec, rd32u(rec) + 0x700u * (uint32_t)term);
    return 1;
}

/* ---- FUN_004db4e0 a loan / debt (type 1) + FUN_004f6570 the collection ---- */

static void debt_collect(uint8_t *m, int32_t *rest, uint8_t mi, uint8_t town, const gameworld_t *gw, uint8_t *ships,
                         uint16_t ship_count, const debt_env_t *env)
{
    uint8_t *t = town_at(gw, town), c[16];
    memset(c, 0, sizeof c);
    if (*rest <= 0) return;
    int32_t money = rd32(m);
    uint32_t sum = 0;
    c[4] = 19; c[5] = town;
    if (money > 0) {
        if (money >= *rest) {
            c[10] = 0;
            wr32(m, (uint32_t)(money - *rest));
            sum = (uint32_t)*rest; *rest = 0;
            c[11] = 1;
            wr32(c + 12, sum);
            env->chronicle(env->ctx, mi, c);
            return;
        }
        *rest -= money;
        sum = rd16(m);                    /* retail: the LOW WORD of the money paid */
        wr32(m, 0);
    }
    uint8_t *o = env->office(env->ctx, mi, town);
    if (o) {
        for (int g = 23; g >= 0 && *rest > 0; g--) {
            int32_t st = rd32(o + 4 + 4 * (uint32_t)g);
            if (st > 0) {
                int32_t p = env->price_sell(env->ctx, (uint32_t)g, town, st);
                wr32(t + 4 + 4 * (uint32_t)g, (uint32_t)(rd32(t + 4 + 4 * (uint32_t)g) + st));
                wr32(o + 4 + 4 * (uint32_t)g, 0);
                *rest -= p; sum += (uint32_t)p; c[10] = 1;
            }
        }
        if (c[10] == 1) {
            if (*rest <= 0) {
                wr32(m, (uint32_t)(rd32(m) - *rest));
                c[11] = 1; sum += (uint32_t)*rest; *rest = 0;
            }
            wr32(c + 12, sum);
            if (is_human(m)) {
                env->chronicle(env->ctx, mi, c);
                env->notice(env->ctx, mi, 0, town, 0x15, town);
            }
            return;
        }
    }
    for (uint16_t s = rd16(m + MERCH_SHIP_HEAD); s < ship_count;) {
        uint8_t *sp = ships + (uint32_t)s * SHIP_REC_SIZE;
        if (sp[0x39] == town && rd16(sp + 0x134) < 12) {
            for (int g = 23; g >= 0 && *rest > 0; g--) {
                int32_t cg = rd32(sp + 0x54 + 4 * (uint32_t)g);
                if (cg > 0) {
                    int32_t p = env->price_sell(env->ctx, (uint32_t)g, town, cg);
                    if (sum + (uint32_t)p < 65000u) {
                        sum += (uint32_t)p; c[10] = 2; *rest -= p;
                        wr32(t + 4 + 4 * (uint32_t)g, (uint32_t)(rd32(t + 4 + 4 * (uint32_t)g) + cg));
                        wr32(sp + 0x54 + 4 * (uint32_t)g, 0);
                    }
                }
            }
            if (c[10] == 2) {
                if (*rest <= 0) {
                    c[11] = 1; sum += (uint32_t)*rest;
                    wr32(m, (uint32_t)(rd32(m) - *rest)); *rest = 0;
                }
                memcpy(c + 8, sp + 0x15e, 2);
                wr32(c + 12, sum);
                env->chronicle(env->ctx, mi, c);
                env->ship_seized(env->ctx, sp);
                return;
            }
        }
        s = rd16(sp + 4);
    }
    if (sum != 0 && is_human(m)) {
        wr32(c + 12, sum);
        env->chronicle(env->ctx, mi, c);
        env->notice(env->ctx, mi, 1, town, 0x15, town);
    }
}

static void debt_date(uint8_t c[16], uint32_t tick)
{
    uint16_t year;
    calendar(tick, &c[14], &c[12], &year);
    wr16(c + 10, year);
}

int career_debt(uint8_t *rec, uint16_t idx, const gameworld_t *gw, uint8_t *ships, uint16_t ship_count, const debt_env_t *env)
{
    uint8_t c[16];
    memset(c, 0, sizeof c);
    if (rd32u(rec + 8) == 0 || (rec[16] == 0xff && rec[17] == 0xff)) return 0;
    if (rec[18] != 0) {
        if (rec[17] < gw->merchant_count) {
            if (is_human(merch(gw, rec[17]))) {
                c[4] = 18; c[5] = rec[20]; memcpy(c + 8, rec + 8, 2);
                debt_date(c, rd32u(rec + 12));
                env->chronicle(env->ctx, rec[17], c);
            }
        } else {
            uint8_t *l = merch(gw, rec[16]);
            if (rec[12] == 0) {
                c[4] = 38; c[5] = rec[20]; memcpy(c + 8, rec + 8, 2);
                debt_date(c, rd32u(rec + 12));
                if (is_human(l)) env->chronicle(env->ctx, rec[16], c);
                wr32(l, rd32u(l) + rd32u(rec + 8));
                return 0;
            }
            if (is_human(l)) {
                c[4] = 121; c[5] = rec[20]; memcpy(c + 8, rec + 8, 2);
                wr16(c + 10, idx);
                c[12] = (uint8_t)(rec[21] | (((int32_t)rd32u(rec + 8) >> 10) & 0xc0));
                c[13] = rec[23]; c[14] = l[0x1c]; c[15] = l[0x1d];
                env->chronicle(env->ctx, rec[16], c);
            }
        }
        rec[18] = 0;
        wr32(rec, rd32u(rec) + 0xa00u);
        return 1;
    }
    if (rec[17] >= gw->merchant_count) return 0;
    uint8_t *b = merch(gw, rec[17]);
    int32_t rest = rd32(rec + 8);
    rec[19] = 0;
    debt_collect(b, &rest, rec[17], rec[20], gw, ships, ship_count, env);
    if (rec[20] != b[0x19] && (int32_t)((uint32_t)rest * 10u) > (int32_t)(rd32u(rec + 8) * 9u))   /* lea: wraps */
        debt_collect(b, &rest, rec[17], b[0x19], gw, ships, ship_count, env);
    if (rec[16] < gw->merchant_count) {
        uint8_t *l = merch(gw, rec[16]);
        int32_t lm = rd32(l) + rd32(rec + 8);
        wr32(l, (uint32_t)lm);
        if (rest <= 0) return 0;
        wr32(l, (uint32_t)(lm - rest));
    } else if (!is_human(b))
        return 0;
    if (rest <= 0) return 0;
    wr32(rec + 8, (uint32_t)rest);
    wr32(rec, rd32u(rec) + 0xa00u);
    return 1;
}

/* ---- FUN_004db330 immigrants (type 0) ---- */

int career_immigrants(uint8_t *rec, const gameworld_t *gw, const uint8_t *town_rows, const uint8_t *sites, uint32_t net,
                      uint32_t ops_gate, const immigrants_env_t *env)
{
    uint32_t n = gw->town_count;
    if (rec[16] < n) {
        uint8_t *t = town_at(gw, rec[16]);
        wr16(t + 0x996, (uint16_t)(rd16(t + 0x996) + 1));
        wr32(t + 0x1c, rd32u(t + 0x1c) + rd32u(rec + 12));
    }
    if (ops_gate) return 0;
    uint32_t pop = 0, base = 0;
    for (uint32_t i = n; (int32_t)i > 0; i--) {
        pop += rd32u(town_at(gw, i - 1) + 0x1c);
        base += rd32u(town_at(gw, i - 1) + 0x328);
    }
    int32_t want = (int32_t)(base * 40u);
    wr32(rec + 12, want > (int32_t)pop ? (uint32_t)want - pop : 0);
    wr32(rec + 8, rd32u(rec) + 0xa00u);
    wr32(rec + 8, rd32u(rec + 8) + ((uint32_t)env->rand(env->ctx) & 0x3ff));
    uint32_t dist[5] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0 }, idx[5] = { 0, 0, 0, 0, 0 };
    for (int32_t i = (int32_t)n; i > 0;) {
        i--;
        const uint8_t *site = sites + 52u * town_rows[i];
        uint32_t dy = 1500u - rd32u(site + 4), x = rd32u(site);
        uint32_t d = x * x + dy * dy;
        for (int k = 3; k >= 0; k--)
            if (dist[k] > d) {
                dist[k + 1] = dist[k]; idx[k + 1] = idx[k];
                idx[k] = (uint32_t)i; dist[k] = d;
            }
    }
    rec[16] = (uint8_t)idx[env->rand(env->ctx) & 3];
    if (net & 0xc) {
        uint32_t op[5] = { 131, rd32u(rec + 8), rd32u(rec + 12), rec[16], 0 };
        env->op_submit(env->ctx, op);
        return 0;
    }
    wr32(rec, rd32u(rec + 8));
    return 1;
}

/* ---- small scheduler cases: FUN_004dbb00 (2), FUN_004dfc94 (4), FUN_004e37f4 (11), FUN_004e7bb4 (20) ---- */

void career_election_sched(const sched_ref_t *s, uint16_t day_of_year, uint16_t year, const gameworld_t *gw,
                           const election_env_t *env)
{
    uint8_t *r = *s->pool + *s->head * SCHED_REC;
    if (rd16(r + 8) >= 365) {
        uint16_t y;
        wr16(r + 8, (uint16_t)((rd32u(r) >> 8) % 365u));
        calendar(rd32u(r), &r[15], &r[16], &y);
    }
    uint32_t yr;
    if (day_of_year < rd16(r + 8))
        yr = year;
    else {
        if (day_of_year == rd16(r + 8)) {
            *s->lock = 0;
            env->election(env->ctx, town_at(gw, r[14]));
            *s->lock = 1;
            r = *s->pool + *s->head * SCHED_REC;
        }
        yr = (uint32_t)year + 1;
    }
    wr32(r, (((uint32_t)rd16(r + 8) + 365u * yr) << 8) | 0xfau);
}

int career_ai_turn(uint8_t *const *pool, uint16_t idx, uint16_t day_of_year, const gameworld_t *gw, const ai_turn_env_t *env)
{
    uint16_t mi = rd16(*pool + idx * SCHED_REC + 8);
    if (mi >= gw->merchant_count) return 0;
    uint8_t *m = merch(gw, mi);
    uint16_t fl = rd16(m + MERCH_AI);
    if (fl) {
        if ((fl & 8) == 8) env->prepare(env->ctx, m);
        int32_t add = env->think(env->ctx, m, day_of_year, idx);
        uint8_t *r = *pool + idx * SCHED_REC;              /* re-read: the think may move the pool */
        wr32(r, rd32u(r) + (uint32_t)add);
    } else {
        uint8_t *r = *pool + idx * SCHED_REC;
        wr32(r, rd32u(r) + 0x1f00u);
    }
    uint8_t *r = *pool + idx * SCHED_REC;
    if (rd32u(r) <= gw->tick) wr32(r, gw->tick + 1);
    return 1;
}

int career_ai_offer(uint8_t *rec, const gameworld_t *gw, const ai_offer_env_t *env)
{
    if (rd16(rec + 8) >= gw->merchant_count) return 0;
    const uint8_t *m = merch(gw, rd16(rec + 8));
    if (rd32(m) < 33000) return 0;
    wr32(rec, rd32u(rec) + rd16(rec + 18) + 1u);
    uint32_t t = m[0x19];
    if (t < gw->town_count) {
        do {
            if (rd32u(rec + 12) & (1u << t))
                if (env->try_town(env->ctx, town_at(gw, t), rec[8], rec[10])) return 0;
            if (++t >= gw->town_count) t = 0;
        } while (t != m[0x19]);
    }
    int16_t left = (int16_t)rd16(rec + 16);
    wr16(rec + 16, (uint16_t)(left - 1));
    return left > 0;
}

int career_reminder(uint8_t *rec, const gameworld_t *gw, const reminder_env_t *env)
{
    uint16_t mi = rd16(rec + 12);
    if (mi > gw->merchant_count) return 0;
    const uint8_t *m = merch(gw, mi);
    if (!is_human(m)) return 0;
    if (rd32u(rec + 8) + 0x100u < rd32u(rec)) {
        env->notice(env->ctx, (uint8_t)mi, -1, m[0x19], 2, 0);
        uint32_t due = rd32u(rec);
        wr32(rec + 8, due);
        due += 0x100u;
        wr32(rec, due);
        if ((due & 0xff) < 0xf0) wr32(rec, due + ((uint32_t)env->rand(env->ctx) & 0xf));
        return 1;
    }
    wr32(rec, ((uint32_t)env->rand(env->ctx) & 0xf) + rd32u(rec + 8) + 0x100u);
    return 1;
}

/* ---- FUN_004dda40 the 10-day world tick (type 3) ---- */

void career_world_tick10(uint8_t *const *pool, uint16_t head, uint16_t day_of_year, uint8_t solo_flag, const gameworld_t *gw,
                         uint32_t net, uint32_t ops_gate, const world10_env_t *env)
{
    uint32_t n = gw->merchant_count;
    if (n) env->call(env->ctx, 0x4d6780u, (uint32_t)day_of_year % n);
    uint8_t *r = *pool + head * SCHED_REC;
    wr32(r + 8, rd32u(r + 8) + 1);
    r = *pool + head * SCHED_REC;
    if (rd32u(r + 8) > 2) wr32(r + 8, 0);
    env->call(env->ctx, 0x504970u, 0);
    env->call(env->ctx, 0x4dcea0u, 0);
    if (ops_gate || n <= gw->town_count) return;
    if (solo_flag != 1) {
        env->call(env->ctx, 0x4dc800u, 0);
        env->call(env->ctx, 0x4dc6b0u, 0);
        env->call(env->ctx, 0x4dcd90u, 0);
        env->call(env->ctx, 0x5316e0u, 0);
    }
    uint32_t k = rd32u(*pool + head * SCHED_REC + 8);
    if (k == 0) env->call(env->ctx, 0x4dca90u, 0);
    else if (k == 1) env->call(env->ctx, 0x4dcbf0u, 0);
    if (day_of_year < 10) env->call(env->ctx, 0x4dd400u, 0);
    if (net & 0xc) {
        if (solo_flag != 0) return;
        uint32_t op[5] = { 184, 0, 0, 0, 0 };
        env->op_submit(env->ctx, op);
    }
    if (solo_flag != 0) return;
    env->call(env->ctx, 0x4dd530u, 0);
    env->call(env->ctx, 0x4dd790u, 0);
    if (n == 0) return;
    uint8_t m = (uint8_t)(env->rand(env->ctx) % (int32_t)n);
    uint8_t tries = (uint8_t)(env->rand(env->ctx) & 7);
    while (tries < 10) {
        tries++;
        if (env->child(env->ctx, merch(gw, m), m)) return;
        m = (uint8_t)((m + 1u) % n);
    }
}

/* ---- FUN_004e23a4 a feast (type 7) ---- */

void career_feast(uint8_t *rec, const gameworld_t *gw, uint32_t local_player, uint32_t multiplayer, const feast_env_t *env)
{
    static const uint8_t need[8] = { 3, 2, 2, 2, 0, 1, 0, 2 };   /* byte_6734E8 */
    uint32_t mi = rd32u(rec + 8), town = rd32u(rec + 12);
    uint8_t *o = env->office(env->ctx, (uint16_t)mi, (uint16_t)town);
    if (!o) return;
    uint8_t *m = merch(gw, mi), *t = town_at(gw, town);
    if (!is_human(m)) { wr32(t + 0x2d0, gw->tick); return; }
    int32_t pct = (int32_t)env->rep(env->ctx, m, town) + 39;
    if (pct < 0) pct = 0; else if (pct > 99) pct = 99;
    int32_t pop = rd32(t + 0x2d4), guests = (int32_t)((uint32_t)pop * (uint32_t)pct) / 100;
    uint32_t served = 0;
    for (int g = 0; g < 8; g++)
        if (need[g] && (int32_t)((uint32_t)need[g] * (uint32_t)guests) <= rd32(o + 4 + 4 * (uint32_t)g)) served++;
    int32_t s = (int32_t)(served * (uint32_t)pct) / 6;
    if (s > 99) s = 99; else if (s < 2) s = 2;
    int32_t eaten = (int32_t)((uint32_t)pop * (uint32_t)s) / 100;
    if (eaten < 5) eaten = 5;
    env->eat(env->ctx, o, (uint16_t)eaten);
    if (served > 1) wr32(t + 0x2d0, gw->tick);
    env->rep_gain(env->ctx, m, town, served >> 1);
    uint8_t c[16];
    memset(c, 0, sizeof c);
    c[4] = 36; c[5] = rec[12];
    memcpy(c + 8, rec + 16, 2);
    wr16(c + 10, (uint16_t)eaten);
    wr16(c + 12, (uint16_t)(served >> 1));
    env->chronicle(env->ctx, (int32_t)mi, c);
    if (served >= 2 && rd32u(rec + 16) != 0) {
        env->notice(env->ctx, (uint8_t)mi, 0, (uint16_t)town, 0x1a, 0);
        if (mi == local_player || multiplayer) env->letter(env->ctx, (uint16_t)town, (uint16_t)mi);
    }
}

/* ---- FUN_004e7a14 a pending agreement (type 19) ---- */

static uint32_t agreement_entry(const uint8_t *chron, uint16_t count, uint16_t head, uint8_t kind, const uint8_t *rec)
{
    for (uint16_t e = head; e < count;) {
        const uint8_t *p = chron + 16u * e;
        if (p[4] == kind && rd16(p + 12) == rd32u(rec + 16) && rd16(p + 14) == rd32u(rec + 20) && rd32u(p + 8) == rd32u(rec + 8))
            return e;
        e = rd16(p + 6);
    }
    return 0xffffffffu;
}

int career_agreement(uint8_t *rec, const gameworld_t *gw, const uint8_t *chron, uint16_t chron_count, uint32_t deal_list,
                     const agreement_env_t *env)
{
    uint32_t a = rd32u(rec + 16), b = rd32u(rec + 20), ea = 0xffffffffu, eb = 0xffffffffu;
    if (a < gw->merchant_count) ea = agreement_entry(chron, chron_count, rd16(merch(gw, a) + 10), 30, rec);
    if (b < gw->merchant_count) eb = agreement_entry(chron, chron_count, rd16(merch(gw, b) + 10), 31, rec);
    int deal = deal_list ? env->deal_find(env->ctx, rd32u(rec + 8), a, b) : 0;
    if (ea < 0xffff && eb < 0xffff && deal) {
        wr32(rec, rd32u(rec) + 64);
        return 1;
    }
    if (ea != 0xffffffffu) env->entry_remove(env->ctx, a, ea);
    if (eb != 0xffffffffu) env->entry_remove(env->ctx, b, eb);
    if (deal) env->deal_remove(env->ctx, rd32u(rec + 8), a, b);
    return 0;
}

/* ---- FUN_004e2bc4 an AI bidder (type 45) ---- */

int career_ai_bid(uint8_t *pool, uint16_t head, uint16_t size, const gameworld_t *gw)
{
    uint8_t *r = pool + head * SCHED_REC;
    uint16_t ai = rd16(r + 12);
    if (ai >= size) return 0;
    uint8_t *a = pool + ai * SCHED_REC;
    uint16_t type = rd16(a + 6);
    if (type != 10 && type != 54) return 0;
    if (a[21] != r[17]) return 0;
    if (rd32u(a) < gw->tick) return 0;
    uint8_t phase = a[20];
    if (phase > 7 || r[16] >= gw->merchant_count) return 0;
    if (phase <= 3) { wr32(r, rd32u(a) + 1); return 1; }
    if (rd16(a + 8) != rd16(r + 14)) { wr32(r, rd32u(r) + 3); return 1; }
    int32_t bid = (int32_t)rd16(a + 16) + (int32_t)rd16(a + 14);
    if (bid > rd32(r + 8)) return 0;
    if (a[23] != r[16] && phase != 7) {
        wr16(a + 14, (uint16_t)bid);
        a[23] = r[16];
        a[20] = 4;
        wr16(a + 18, 0);
    }
    wr32(r, rd32u(r) + 1);
    return 1;
}

/* ---- FUN_004e4984 the daily weather / season step (type 13), FUN_004e2144 the yards' monthly experience (type 6) ---- */

void career_daily13(uint8_t *rec, uint16_t d, uint32_t ops_gate, const daily13_env_t *env)
{
    if (d > 0x3a && d < 0x14d) env->call(env->ctx, 0x4f34a4u);
    else env->call(env->ctx, 0x4e45c4u);
    if ((d & 3) == 0) env->call(env->ctx, 0x4f3354u);
    if (!ops_gate) {
        if (d >= 0x5a && d < 0x14e) { if (d % 3 == 0) env->call(env->ctx, 0x4e3f44u); }
        else if ((d + 2) % 3 == 0) env->call(env->ctx, 0x4e43e4u);
    }
    env->call(env->ctx, 0x4f3264u);
    wr32(rec, rd32u(rec) + 0x100u);
    wr32(rec + 8, rd32u(rec + 8) + 1);
}

void career_yards_monthly(const gameworld_t *gw, const uint8_t *ships, uint16_t ship_count, const yards_env_t *env)
{
    static const uint16_t steps[16] = { 0, 100, 300, 1050, 0, 100, 600, 900, 0, 200, 400, 800, 300, 500, 600, 1200 }; /* word_673818 */
    static const float k26 = 26.0f, kdecay = 0.96153843f;
    for (uint32_t ti = 0; ti < gw->town_count; ti++) {
        uint8_t *t = town_at(gw, ti);
        int32_t w = 0;
        for (uint16_t s = rd16(t + 0x81c); s < ship_count;) {
            const uint8_t *sp = ships + (uint32_t)s * SHIP_REC_SIZE;
            s = rd16(sp + 6);
            w += rd32(sp + 0x10);
        }
        uint32_t a = rd32u(t + 0x814);
        int32_t iv = w / 2000 + (int32_t)(a / 19600u);
        wr32(t + 0x814, 0);
        wr32(t + 0x810, rd32u(t + 0x810) + a);
        long double x = (long double)spill32((long double)iv) / k26;
        wf(t + 0x818, spill32(x + (long double)rf(t, 0x818) * kdecay));
        for (uint32_t k = 0; k < 4; k++) {
            int8_t lv = (int8_t)t[0x824 + k];
            int32_t nx = lv + 1;
            if (nx < 4 && rd32u(t + 0x810) > 2800u * steps[4 * k + (uint32_t)nx]) {
                if (lv < 0 && k == 3) {
                    if (rd32u(t + TOWN_FLAGS) == 0 && (rd32u(t + TOWN_BUILD_FLAGS) & 0x20000)) {
                        uint8_t c[16];
                        memset(c, 0, sizeof c);
                        c[4] = 0x81; c[5] = (uint8_t)ti;
                        env->chronicle(env->ctx, -1, c);
                    }
                }
                t[0x824 + k] = (uint8_t)nx;
            }
        }
    }
}

/* ---- FUN_004e2634 the pirate spawner (type 8) ---- */

void career_pirate_spawn(uint8_t *rec, const gameworld_t *gw, const ships_ref_t *sh, const pirates_env_t *env)
{
    uint8_t flags[40];
    uint32_t n = gw->town_count;
    int32_t i = 0, k = 0;
    for (uint32_t t = 0; t < n; t++) {
        uint8_t *tp = town_at(gw, t);
        if (env->captain_a(env->ctx, tp, (int16_t)gw->merchant_count) >= *sh->side_count) flags[t] = 0;
        else { flags[t] = 1; i++; }
        if (*sh->side_count >= env->captain_b(env->ctx, tp)) { k++; flags[t] |= 2; }
    }
    if (n < 40) memset(flags + n, 0xff, 40 - n);
    if (k < 3) {
        uint32_t step = (rd32u(rec + 20) + 3) % 23u + 1, c = 0;
        wr32(rec + 20, step);
        for (uint32_t tries = 0; tries < 40; tries++) {
            c = (step + rd32u(rec + 16)) % 37u;
            wr32(rec + 16, c);
            if (!(flags[c] & 2)) break;
        }
        env->spawn(env->ctx, town_at(gw, c), 1);
    }
    if (i >= 8) { wr32(rec, rd32u(rec) + 0x700u); return; }
    int32_t nn[2] = { 0, 0 }, cc[2] = { 0, 0 };
    for (uint32_t m = gw->merchant_count; m > 0;) {
        const uint8_t *mp = merch(gw, --m);
        int h = rd16(mp + MERCH_AI) != 0;
        for (uint16_t s = rd16(mp + MERCH_SHIP_HEAD); s < *sh->ship_count;) {
            const uint8_t *sp = ship_p(sh, s);
            if (rd16(sp + 0x134) != 17) {
                nn[h]++;
                if (rd16(sp + SHIP_CAPTAIN) < *sh->side_count) cc[h]++;
            }
            s = rd16(sp + 4);
        }
    }
    int32_t lim = nn[1] / 5 + ((nn[0] + 1) >> 1) - cc[1] - cc[0];
    if (i > lim && i > 1) { wr32(rec, rd32u(rec) + 0x400u); return; }
    uint32_t c = rd32u(rec + 8) % n;
    uint32_t step = (rd32u(rec + 12) + 3) % 29u;
    wr32(rec + 12, step);
    if (step == 0) wr32(rec + 12, 3); else if (step == 20) wr32(rec + 12, 2);
    do c = (rd32u(rec + 12) + c) % 37u; while (flags[c] & 1);
    wr32(rec + 8, c);
    env->spawn(env->ctx, town_at(gw, c), 0);
    wr32(rec, rd32u(rec) + 0x200u);
}

/* ---- FUN_004dea20 the pacing record's rescale (type 44) ---- */

void career_time_scale(uint8_t *rec, const gameworld_t *gw, const uint8_t *items, uint16_t item_count, uint8_t level)
{
    uint32_t w = 0;
    for (uint32_t i = 0; i < gw->merchant_count; i++) {
        const uint8_t *m = merch(gw, i);
        if (!is_human(m)) continue;
        uint32_t v = rd32u(m + 0x474);
        for (uint16_t o = rd16(m + 0xc); o < gw->offices_count;) {
            const uint8_t *op = office_p(gw, o);
            o = rd16(op + 0x2c8);
            for (uint16_t j = rd16(op + 0x2cc); j < item_count;) {
                const uint8_t *it = items + 20u * j;
                j = rd16(it + 8);
                v += rd16(it + 4);
            }
        }
        if (v > w) w = v;
    }
    uint32_t pop = 1;
    for (uint32_t t = 0; t < gw->town_count; t++) pop += rd32u(town_at(gw, t) + 0x2d4);
    uint32_t per = 110592000u / pop;
    wr32(rec + 12, per);
    uint32_t v = (w << 10) / (rd32u(rec + 8) + 1) + 102u * level;
    wr32(rec + 8, w);
    if (v > 0x400) {
        uint32_t x = per << 10;
        wr32(rec + 12, v <= 0x600 ? x / v : (uint32_t)(((uint64_t)x * 0xaaaaaaabu) >> 32) >> 10);
    }
}

/* ---- FUN_004de790 an AI merchant short of ships orders one (type 43) ---- */

void career_ai_fleet(uint8_t *rec, const gameworld_t *gw, const uint8_t *ships, uint16_t ship_count, uint32_t ops_gate,
                     const ai_fleet_env_t *env)
{
    uint32_t pop = 0, sum = 0, best = 0xffff, bestn = 1000;
    for (uint32_t t = 0; t < gw->town_count; t++) pop += rd32u(town_at(gw, t) + 0x2d4);
    for (uint32_t m = gw->merchant_count; m > 0;) {
        const uint8_t *mp = merch(gw, --m);
        uint16_t fl = rd16(mp + 8);
        uint32_t n;
        if (fl == 0 || (fl & 4)) n = rd16(mp + 0x478);
        else {
            n = 0;
            for (uint32_t s = rd16(mp + 0xe); s < ship_count; s = rd16(ships + s * 0x180u + 4)) n++;
            if (n < bestn) { best = m; bestn = n; }
        }
        sum += n;
    }
    if (400u * sum >= pop || best >= gw->merchant_count) { wr32(rec, rd32u(rec) + 0x1500u); return; }
    wr32(rec, rd32u(rec) + 0x2400u);
    if (ops_gate) return;
    const uint8_t *mp = merch(gw, best);
    uint8_t home = mp[0x19];
    uint8_t *ht = town_at(gw, home);
    uint32_t kind = ((int32_t)rd32u(mp) < 40000 || (ht[0x2c8] & 1)) ? 1u : 3u;
    int ok = !((ht[0x2c8] & 1) && (kind & 2) == 2) && (int8_t)ht[0x824 + kind] >= 0;   /* 0x52b0d0 inline */
    if (!ok) kind--;
    uint32_t t = home;
    while (!env->yard_pick(env->ctx, town_at(gw, t), (uint8_t)kind, best)) {
        if (++t >= gw->town_count) t = 0;
        if (t == home) return;
    }
    uint32_t op[5] = { 44, kind, best, t, 1 };
    env->op_submit(env->ctx, op);
}

/* ---- FUN_004de4f0 an AI merchant founds an office (type 42) ---- */

void career_ai_office(uint8_t *rec, const gameworld_t *gw, const uint8_t *items, uint16_t item_count,
                      const ai_office_env_t *env)
{
    uint32_t v = 40000, founder = 0xffff;
    for (uint32_t m = gw->merchant_count; m > 0;) {
        const uint8_t *mp = merch(gw, --m);
        uint32_t money = rd32u(mp);
        uint16_t fl = rd16(mp + 8);
        if (money < v || fl == 0 || (fl & 4)) continue;
        uint32_t n = 0;
        for (uint16_t o = rd16(mp + 0xc); o < gw->offices_count; o = rd16(office_p(gw, o) + 0x2c8)) n++;
        if (n >= 6) continue;
        uint32_t r = n ? money / n : money;
        if (r > v) { v = r; founder = m; }
    }
    if (founder >= gw->merchant_count) { wr32(rec, rd32u(rec) + 0x1500u); return; }
    uint32_t best = 0, town = 0xffff;
    for (uint32_t t = 0; t < gw->town_count; t++) {
        const uint8_t *tp = town_at(gw, t);
        if (!(rd32u(tp + 0x76c) & 0x100)) continue;
        uint32_t a = 0, b = 0, o = 0;
        for (uint16_t f = rd16(tp + 0x784); f < gw->offices_count;) {
            const uint8_t *fp = office_p(gw, f);
            if (rd16(merch(gw, rd16(fp + 0x2c4)) + 8) != 0)
                for (uint16_t i = rd16(fp + 0x2cc); i < item_count;) {
                    const uint8_t *ip = items + i * 20u;
                    i = rd16(ip + 8);
                    a += rd16(ip + 4);
                    b += rd16(ip + 0xc);
                }
            o++;
            f = rd16(fp + 0x2ca);
        }
        if (b != 0 && a / 7 < b / 10) continue;
        uint32_t w = 0;
        for (int k = 0; k < 18; k++) if (rd16(tp + 0x878 + 16 * k) > 1000) w += 1000;
        if (o) w /= o;
        if (best < w) { best = w; town = t; }
    }
    if (town >= gw->town_count) { wr32(rec, rd32u(rec) + 0x2400u); return; }
    env->found(env->ctx, (uint16_t)founder, (uint16_t)town);
    wr32(rec, rd32u(rec) + 72u * (town + founder + 120u));
}

/* ---- FUN_004e8e24 the loan desks' offers (type 25) + the roll FUN_004e8ca4 ---- */

static void loan_roll(uint8_t *op, const uint8_t *tp, uint16_t names_a, uint16_t names_b, const loan_offers_env_t *env)
{
    uint8_t *a = op + 4;
    a[1] = (uint8_t)(env->rand(env->ctx) % (int32_t)names_a);
    a[2] = (uint8_t)(env->rand(env->ctx) % (int32_t)names_b);
    uint16_t w = (uint16_t)(rd16(tp + 0x2d8) + ((int32_t)rd32u(tp + 0x2dc) >> 1));
    if (w > 2000) w = 2000;
    switch (rd32u(op + 16) >> 8) {
    case 0: w = (uint16_t)(w + (env->rand(env->ctx) & 0x3ff) + 2000); a[3] = (uint8_t)((env->rand(env->ctx) & 3) + 6); break;
    case 1: w = (uint16_t)(w * 2); w = (uint16_t)(w + (env->rand(env->ctx) & 0x7ff) + 4000);
            a[3] = (uint8_t)((env->rand(env->ctx) & 7) + 12); break;
    case 2: w = (uint16_t)(w * 4); w = (uint16_t)(w + (env->rand(env->ctx) & 0xfff) + 8000);
            a[3] = (uint8_t)((env->rand(env->ctx) & 0xf) + 24); break;
    case 3: case 4: case 5:
            w = (uint16_t)(w + (env->rand(env->ctx) & 0x1000)); w = (uint16_t)(w + (env->rand(env->ctx) & 0x3fff) + 2000);
            a[3] = (uint8_t)((env->rand(env->ctx) & 0x1f) + 6); break;
    default: w = 0; a[3] = 0; break;
    }
    wr16(a + 4, w);
    int32_t r = w / 5000 + env->rand(env->ctx) % 5 - 2;
    a[0] = r < 1 ? 0 : r < 8 ? (uint8_t)r : 7;
}

void career_loan_offers(uint8_t *rec, const gameworld_t *gw, uint16_t pending_ops, uint32_t ops_gate, uint8_t gw_8a,
                        uint16_t names_a, uint16_t names_b, const loan_offers_env_t *env)
{
    int32_t q = 52 - (int32_t)pending_ops, n = 0;
    uint32_t due = rd32u(rec) + 128;
    for (uint32_t t = 0; t < gw->town_count; t++) {
        const uint8_t *tp = town_at(gw, t);
        for (int k = 0; k < 3; k++) { n += rd16(tp + 0x9ca + 6 * k) != 0; n += rd16(tp + 0x9dc + 6 * k) != 0; }
    }
    if (n > 90) { wr32(rec, due + n + 128); if (q > 12) q = 12; }
    else if (n > 60) { wr32(rec, due + n + 64); if (q > 8) q = 8; }
    else { wr32(rec, due + n + 16); if (q > 120 - n) q = 120 - n; }
    if (!(gw->merchant_count > gw->town_count)) return;
    if (ops_gate) { rec[8] = 0; return; }
    if (gw_8a) return;
    uint32_t op[5] = { 123, 0, 0, 0, 0 };
    while (q > 0) {
        uint8_t c = (uint8_t)(rec[8] + 1);
        rec[8] = c;
        if (c >= gw->town_count) rec[8] = 0;
        uint32_t t = rec[8];
        const uint8_t *tp = town_at(gw, t);
        if (n > 60) {
            q--;
            op[4] = t + ((uint32_t)(env->rand(env->ctx) % 1536) & 0x700);
            loan_roll((uint8_t *)op, tp, names_a, names_b, env);
            env->op_submit(env->ctx, op);
            continue;
        }
        int k = 0;
        while (k < 3 && rd16(tp + 0x9ca + 6 * k) != 0) k++;
        if (k < 3) {
            op[4] = t + ((uint32_t)k << 8);
            q--;
            loan_roll((uint8_t *)op, tp, names_a, names_b, env);
            env->op_submit(env->ctx, op);
        }
        k = 0;
        while (k < 3 && rd16(tp + 0x9dc + 6 * k) != 0) k++;
        if (k < 3) {
            q--;
            op[4] = t + ((uint32_t)(k + 3) << 8);
            loan_roll((uint8_t *)op, tp, names_a, names_b, env);
            env->op_submit(env->ctx, op);
        }
    }
}

/* ---- FUN_004e63e4 a ship's delivery job (type 16) ---- */

static int delivery_finish(const uint8_t *pool, uint16_t head, uint16_t size, uint8_t *ship, const ships_ref_t *sh)
{
    const uint8_t *h = pool + head * SCHED_REC;
    for (uint16_t i = rd16(h + 4); i < size;) {
        const uint8_t *r = pool + i * SCHED_REC;
        if (rd16(r + 6) == 16 && rd16(r + 8) == rd16(h + 8)) return 0;
        i = rd16(r + 4);
    }
    ship[0x157] = ship[0x157] <= 1 ? 0 : (uint8_t)(ship[0x157] - 1);
    wr16(ship + 0x3c, rd16(ship + 0x3c) | 4);                                   /* 0x517770(ship, 4) */
    uint16_t cv = rd16(ship + 8);
    if (cv < *sh->convoy_count) { uint8_t *c = *sh->convoys + cv * 60u + 24; wr32(c, rd32u(c) | 4); }
    return 0;
}

int career_delivery(const uint8_t *pool, uint16_t head, uint16_t size, uint8_t *rec, const gameworld_t *gw,
                    const ships_ref_t *sh, const delivery_env_t *env)
{
    uint16_t si = rd16(rec + 8);
    if (si >= *sh->ship_count) return 0;
    uint8_t *ship = *sh->ships + si * SHIP_REC_SIZE;
    uint16_t st = rd16(ship + 0x134);
    uint8_t ch[16] = { 0 };
    if (ship[0x39] >= gw->town_count) {
        if (st == 17 || st == 18 || st >= 23) return delivery_finish(pool, head, size, ship, sh);
        wr32(rec, rd32u(rec) + 32);
        return 1;
    }
    uint32_t now = gw->tick, dl = rd32u(rec + 16);
    if (ship[0x39] == rec[11]) {
        if (st == 3 || st == 2) {
            int32_t d = 64 - (int32_t)rd16(ship + 0x138);
            wr32(rec, rd32u(rec) + (d <= 0 ? 1u : (uint32_t)d));
            return 1;
        }
        ch[4] = 24; ch[5] = ship[0x39]; wr16(ch + 0xc, rec[10]);
        uint16_t pay = rd16(rec + 12);
        if (dl < now) {
            uint32_t k = ((now - dl) >> 8) + 1;
            if (k <= 4) { wr16(ch + 8, 1); wr16(ch + 0xa, (uint16_t)((int32_t)((5 - k) * pay) / 5)); }
            else { wr16(ch + 8, 2); wr16(ch + 0xa, 0); }
        } else { wr16(ch + 8, 0); wr16(ch + 0xa, pay); }
        if (ship[0] < gw->merchant_count) {
            uint8_t *m = merch(gw, ship[0]);
            uint32_t v = rd16(ch + 0xa);
            wr32(m, rd32u(m) + v);
            wr32(m + 0x4b8, rd32u(m + 0x4b8) + v);
            env->chronicle(env->ctx, ship[0], ch);
        }
    } else {
        if (dl >= now) { wr32(rec, rd32u(rec) + 256); return 1; }
        ch[4] = 24; ch[5] = ship[0x39]; wr16(ch + 8, 2); wr16(ch + 0xa, 0); wr16(ch + 0xc, rec[10]);
        env->chronicle(env->ctx, ship[0], ch);
    }
    return delivery_finish(pool, head, size, ship, sh);
}

/* ---- FUN_004db7c0 the towns' shortages (type 34) ---- */

void career_shortages(uint8_t *rec, const gameworld_t *gw, uint32_t clockword, uint8_t needs[84])
{
    static const uint8_t list[8] = { 0, 3, 2, 11, 14, 1, 7, 8 };
    static const float k001 = 0.0099999998f;                                    /* flt_672838 */
    for (int i = 0; i < 7; i++) needs[12 * i] = needs[12 * i + 1] = 0xff;
    int32_t n = 0;
    for (int32_t round = 0; round < 23; round++) {
        uint32_t t;
        do { t = (rd32u(rec + 8) + rd32u(rec + 12)) % 0x35u; wr32(rec + 8, t); } while (t >= gw->town_count);
        uint8_t *tp = town_at(gw, t);
        uint8_t mask = tp[0x2c4];
        for (int k = 0; k < 8; k++) {
            if (!((1 << k) & mask)) continue;
            uint32_t w = list[k];
            if (rd32u(tp + 4 + 4 * w) != 0 || rd32u(tp + 0xc4 + 4 * w) != 0) continue;
            int barrel = econ_barrel_flag[w] != 0;
            if ((int32_t)rd32u(tp + 0x4f0 + 4 * w) <= (barrel ? 10000 : 20000)) continue;
            uint8_t *e = needs + 12 * n;
            e[0] = (uint8_t)t; e[1] = (uint8_t)w;
            e[2] = (uint8_t)(rd32u(tp + 0x310) & 3) < (uint8_t)((t + clockword) & 3);
            int32_t sum = (int32_t)((w & 3) + (rd32u(tp + 0x2d4) & 15) + (rd32u(tp + 0x314) & 15) + (rd32u(tp + 0x310) & 7) + 180);
            int32_t iv = (barrel ? 200 : 2000) * sum;
            long double x = (long double)spill32((long double)iv) * (long double)econ_base_price[w] * (long double)k001;
            int32_t p = x87_ftol(x);
            if (p < 1) p = 1;
            wr32(e + 8, (uint32_t)p);
            int32_t s0 = (int32_t)rd32u(tp + 0x4f0 + 16 * w), s;
            if (n <= 4) s = (s0 >> 1) + s0;
            else { s = 4 * s0; wr32(e + 8, (uint32_t)(170 * p) / 0xdcu); }
            int32_t v = barrel ? s / 200 : s / 2000;
            e[3] = v > 250 ? 250 : (uint8_t)v;
            wr32(e + 4, gw->tick + (((((uint8_t)t + w) & 3) + ((uint32_t)round & 3) + 9) << 8));
            n++;
            if (n >= 7) round = 100;
            break;
        }
    }
    for (uint32_t t = 0; t < gw->town_count; t++) {
        uint8_t *tp = town_at(gw, t);
        uint8_t m = 0;
        for (int k = 0; k < 8; k++) if ((int32_t)rd32u(tp + 4 + 4 * list[k]) <= 0) m |= (uint8_t)(1 << k);
        wr16(tp + 0x2c4, m);
    }
    wr32(rec, rd32u(rec) + (((rd32u(town_at(gw, 0) + 0x2d4) & 3) + 7) << 8));
}

/* ---- FUN_004e8234 the marriage broker (type 22) ---- */

void career_marriage_broker(uint8_t *rec, const gameworld_t *gw, const uint8_t *letters, uint16_t letter_count,
                            uint16_t names_a, uint16_t names_b, uint16_t year, const broker_env_t *env)
{
    static const uint16_t cum[16] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365, 0, 31, 28 };  /* 0x672d78 */
    uint32_t now = gw->tick;
    const uint8_t *tw = gw->towns;
    for (uint32_t mi = 0; mi < gw->merchant_count; mi++) {
        const uint8_t *m = merch(gw, mi);
        if (gw->town_count > m[0x31] || now >= rd32u(m + 0x2c) || now >= rd32u(m + 0x28)) continue;
        int32_t v = (int32_t)rd32u(m + 0x46c) / 10000;
        if (v > 30) v = 30; else if (v < 1) continue;
        int16_t hs = (int16_t)career_hanse_score(m, gw);
        v += hs <= 30 ? hs : 30;
        if (v < 20) continue;
        int8_t sx = (int8_t)m[0x17];
        if (sx > 20 || sx == 20) continue;
        if (sx >= 10 && sx < 20) v -= sx; else v += 10;
        if (rd16(m + 8) != 0) continue;                                          /* the dead AI branch */
        int32_t need = (int32_t)((rd32u(tw + 0x20c8) & 15) + (rd32u(tw + 0x48e4) & 15) + (tw[0x5cbc] & 15) + (rd32u(tw + 0x14) & 15));
        if (v < need) continue;
        for (uint32_t li = rd16(m + 0xa); li < letter_count;) {
            const uint8_t *l = letters + li * 16u;
            uint32_t base = 365u * rd16(l + 2) + cum[l[1] & 15] + l[0];
            if (l[4] == 33) { if (now <= (base + 42) << 8) { wr32(rec, rd32u(rec) + 0x6400u); return; } break; }
            if (l[4] == 34) { if (now <= (l[15] + base + 18) << 8) { wr32(rec, rd32u(rec) + 0x5000u); return; } break; }
            li = rd16(l + 6);
        }
        uint8_t k = (uint8_t)(rec[14] + 1);
        rec[14] = k;
        if (k > 8) rec[14] = k = 1;
        uint8_t ch[16] = { 0 };
        ch[4] = 33;
        ch[5] = (uint8_t)((uint32_t)k * rd16(rec + 8) % gw->town_count);
        wr16(ch + 8, (uint16_t)((uint32_t)k * rd16(rec + 10) % names_a));
        wr16(ch + 0xa, (uint16_t)((uint32_t)k * rd16(rec + 12) % names_b));
        wr16(ch + 0xc, (uint16_t)(1000u * ((rd16(rec + 8) * (now & 7u)) % 6u + 3u)));
        wr16(ch + 0xe, (uint16_t)(gw->clockword + 14));
        env->chronicle(env->ctx, (int32_t)mi, ch);
    }
    uint32_t y = 93440u * year;
    if (y > rd32u(rec)) wr32(rec, y); else wr32(rec, rd32u(rec) + 0x5a00u);
}

/* ---- FUN_004dfd44 a town's siege (type 30) ---- */

static int siege_in_range(const uint8_t *ship, int32_t x, int32_t y, uint16_t range)
{
    int32_t dx = x - (int16_t)rd16(ship + 0x1e), dy = y - (int16_t)rd16(ship + 0x22);
    return dy * dy + dx * dx < (int32_t)((uint32_t)range << 6);
}

int career_siege(uint8_t *rec, const gameworld_t *gw, const ships_ref_t *sh, const uint8_t *site_of_town,
                 uint16_t range, const siege_env_t *env)
{
    uint32_t now = gw->tick;
    uint8_t town = rec[17];
    uint8_t *tp = town_at(gw, town);
    int32_t mood = 0;
    for (int i = 0; i < 3; i++) mood += (int16_t)rd16(tp + 0x300 + 2 * i);
    if (rd32u(tp + 0x2c8) & 0x600) rec[20]--;
    int on = rd32u(rec + 12) > now || (rd32u(rec + 8) > now && mood > -30 && (int8_t)rec[20] > 0);
    uint8_t ch[16] = { 0 };
    switch (rec[16]) {
    case 0: case 1:
        if (on) { wr32(rec, rd32u(rec) + 0x300); return 1; }
        if (rec[16] == 0) tp[0x6f0] = 0xff;
        else { wr16(tp + 0x2c6, rd16(rec + 18)); wr32(tp + 0x2c8, rd32u(tp + 0x2c8) & 0xfdffffffu); }
        if ((rd32u(tp + 0x2c8) & 0x600) && (int16_t)rd16(tp + 0x308) > -10 && (int16_t)rd16(tp + 0x30a) > -10 &&
            (int16_t)rd16(tp + 0x30c) > -10) {
            rec[16] = 4;
            wr32(rec, rd32u(rec) + 5);
            return 1;
        }
        return 0;
    case 2: {
        if (!on) return 0;
        const uint8_t *st = sh->sites + 52u * site_of_town[town];
        int32_t x = (int32_t)rd32u(st), y = (int32_t)rd32u(st + 4);
        wr32(rec, rd32u(rec) + 0x80);
        for (int32_t m = gw->merchant_count; m > 0;) {
            const uint8_t *mp = merch(gw, (uint32_t)--m);
            if (rd16(mp + 8) != 0) continue;
            for (uint32_t s = rd16(mp + 0xe); s < *sh->ship_count;) {
                const uint8_t *sp = *sh->ships + s * SHIP_REC_SIZE;
                if (rd16(sp + 0x134) == 15 && siege_in_range(sp, x, y, range)) {
                    rec[16] = 3;
                    rec[22] = (uint8_t)s;
                    wr16(rec + 18, rd16(sp + 0x15e));
                    env->ship_join(env->ctx, (uint16_t)s, 1);
                    uint8_t c = rec[21];
                    wr32(rec, rd32u(rec) + 0x200);
                    rec[21] = (uint8_t)(c - 1);
                    return c > 1;
                }
                s = rd16(sp + 4);
            }
        }
        return 1;
    }
    case 3: {
        wr32(rec, rd32u(rec) + 0x129);
        uint8_t mi = rec[22];
        if (mi >= gw->merchant_count) return 0;
        uint8_t *mp = merch(gw, mi);
        if (rd16(rec + 18) != 0xffff) {
            ch[4] = 65; ch[5] = mp[0x19]; wr16(ch + 8, town); wr16(ch + 0xa, rd16(rec + 18));
            wr16(ch + 0xc, mp[0x1c]); wr16(ch + 0xe, mp[0x1d]);
            env->chronicle(env->ctx, mi, ch);
            wr16(rec + 18, 0xffff);
            rec[23] = mp[0x1b];
        }
        if ((uint32_t)rec[23] + 4 <= mp[0x1b]) {
            ch[4] = 66; ch[5] = mp[0x19]; wr16(ch + 8, town); wr16(ch + 0xa, 4000);
            wr16(ch + 0xc, mp[0x1c]); wr16(ch + 0xe, mp[0x1d]);
            env->chronicle(env->ctx, mi, ch);
            wr32(mp, rd32u(mp) + 4000);
            wr32(mp + 0x4c8, rd32u(mp + 0x4c8) + 4000);
            return 0;
        }
        const uint8_t *st = sh->sites + 52u * site_of_town[town];
        int32_t x = (int32_t)rd32u(st), y = (int32_t)rd32u(st + 4);
        for (uint32_t s = rd16(mp + 0xe); s < *sh->ship_count;) {
            const uint8_t *sp = *sh->ships + s * SHIP_REC_SIZE;
            if (rd16(sp + 0x134) == 15 && siege_in_range(sp, x, y, range)) { env->ship_join(env->ctx, (uint16_t)s, 0); break; }
            s = rd16(sp + 4);
        }
        return on;
    }
    case 4:
        wr32(rec + 12, 0);
        for (uint32_t o = rd16(tp + 0x784); o < gw->offices_count;) {
            uint8_t *op = office_p(gw, o);
            uint16_t next = rd16(op + 0x2ca), owner = rd16(op + 0x2c4);
            if (rd16(merch(gw, owner) + 8) == 0) {
                int32_t last = 0;
                for (int k = 0; k < 24; k++) {
                    int32_t v = (int32_t)rd32u(op + 4 + 4 * k);
                    wr32(tp + 4 + 4 * k, rd32u(tp + 4 + 4 * k) + (uint32_t)v);
                    wr32(op + 4 + 4 * k, 0);
                    last = v;
                }
                for (int k = 0; k < 6; k++) {
                    wr32(tp + 0x124 + 4 * k, rd32u(tp + 0x124 + 4 * k) + rd32u(op + 0x124 + 4 * k));
                    wr32(op + 0x124 + 4 * k, 0);
                }
                if (last >= 200) {                                               /* byte_672c14[23] = 1 → 200 */
                    ch[4] = 67; ch[5] = merch(gw, owner)[0x19]; wr16(ch + 8, town);
                    env->chronicle(env->ctx, owner, ch);
                    uint8_t c = rec[21];
                    rec[21] = (uint8_t)(c - 1);
                    if (c < 2) on = 0;
                    if (now + 0x700 < rd32u(rec + 8)) wr32(rec + 8, now + 0x700);
                }
            }
            if (next >= gw->offices_count) break;
            o = next;
        }
        return on;
    default:
        return 0;
    }
}

/* ---- FUN_004e0334 a siege's start (type 31) ---- */

int career_siege_start(const sched_ref_t *s, uint16_t idx, const gameworld_t *gw, uint8_t *const *fleets,
                       const uint8_t *items, uint16_t item_count, uint32_t ops_gate, const siege_start_env_t *env)
{
    static const uint8_t wares[7] = { 1, 5, 7, 9, 12, 14, 18 };
    uint8_t *rec = *s->pool + idx * SCHED_REC;
    uint16_t day = (uint16_t)gw->clockword;
    if (day < 0x3b) { wr32(rec, 148); return 1; }
    uint32_t c = 0, empty = 0, N = gw->town_count;
    for (; c < 8; c++) {
        uint32_t t = rec[8 + c];
        if (t >= N) { if (rec[16 + c] == 0) empty++; }
        else { if ((town_at(gw, t)[0x2c8] & 0x40) != 0x40) break; rec[8 + c] = 0xff; }
    }
    if (day >= 0x130 || c >= 8 || empty > 1) {
        if (!ops_gate) {
            uint32_t op[5] = { 126, 0, 0, 0, 0 };
            for (int i = 0; i < 4; i++) op[1 + i] = (uint32_t)env->rand(env->ctx);
            env->op_submit(env->ctx, op);
        }
        return 0;
    }
    uint8_t town = rec[8 + c];
    uint8_t *tp = town_at(gw, town);
    int32_t k = -1;
    uint8_t a = 0, b = 0;
    int16_t m0 = (int16_t)rd16(tp + 0x300);
    if (m0 >= -20 || (int16_t)rd16(tp + 0x302) >= -20 || (int16_t)rd16(tp + 0x304) >= -20 || (int16_t)rd16(tp + 0x308) >= -20 ||
        (int16_t)rd16(tp + 0x30a) >= -22 || (int16_t)rd16(tp + 0x30c) >= -24) {
        if (m0 > 10 && (int16_t)rd16(tp + 0x302) > 20 && (int16_t)rd16(tp + 0x304) > 20) {
            uint8_t i = 0;
            do {
                const uint8_t *f = fleets[i];
                if (f && rd16(f + 0x16) > 500) { a = i; i = 0xfe; k = 2; }
                i++;
            } while (i < 5);
            b = i;
        }
    } else { k = 4; b = 0; a = 0; }
    if (item_count) {
        for (int32_t j = 4; j < 21; j++) {
            if (rd16(tp + 0x848 + 16 * j) <= 0x3b6) continue;
            int32_t sum = 0, own = 0;
            for (uint32_t n = item_count; n > 0;) {
                const uint8_t *it = items + 20u * --n;
                if (it[6] != j) continue;
                sum += rd16(it + 4);
                if (it[7] == tp[0x2c0]) own += rd16(it + 4);
            }
            if (own > 150 && 20 * own > sum) { j = 0xffff; k = 1; tp[0x6f0] = 25; a = 25; b = 0; }
        }
    }
    for (int i = 0; i < 7; i++) {
        uint32_t w = wares[i];
        if ((int32_t)rd32u(tp + 0x430 + 4 * w) <= 0) continue;
        int32_t A = 0, B = 0;
        const uint8_t *ti = town_at(gw, (uint32_t)i);                           /* the town whose index is the slot (quirk) */
        for (uint32_t n = 0; n < N; n++) {
            A += (int32_t)rd32u(ti + 0xc4 + 4 * w);
            B += (int32_t)(rd32u(ti + 0x64 + 4 * w) + rd32u(ti + 0x310 + 4 * w));
            for (uint32_t o = rd16(ti + 0x784); o < gw->offices_count;) {
                const uint8_t *op = office_p(gw, o);
                B += (int32_t)rd32u(op + 0x64 + 4 * w);
                A += (int32_t)rd32u(op + 0xc4 + 4 * w);
                o = rd16(op + 0x2ca);
            }
        }
        if (20 * (int32_t)rd32u(tp + 0xc4 + 4 * w) > A && 20 * (int32_t)rd32u(tp + 0x430 + 4 * w) > B) {
            tp[0x6f0] = (uint8_t)w; k = 0; a = (uint8_t)w; b = 0;
            break;
        }
    }
    if (k >= 0) {
        *s->lock = 0;
        uint8_t *nr = env->sched_alloc(env->ctx, rec[16 + c] + gw->tick + 0x100);
        *s->lock = 1;
        rec = *s->pool + idx * SCHED_REC;
        wr16(nr + 6, SCHED_TYPE_SIEGE);
        nr[16] = (uint8_t)k;
        nr[17] = rec[8 + c];
        wr32(nr + 12, rd32u(nr) + 0x1500);
        wr32(nr + 8, rd32u(nr) + 0x4300);
        wr16(nr + 18, k == 1 ? rd16(tp + 0x2c6) : 0xffff);
        uint8_t x = rec[16 + c];
        nr[20] = (uint8_t)((x & 7) + ((x >> 3) & 3) + 5);
        nr[22] = 0xff; nr[23] = 0;
        nr[21] = (uint8_t)((rec[23] & 7) + 2);
        if (!ops_gate) {
            uint8_t op[20] = { 0 };
            wr32(op, 132);
            uint32_t t = (uint32_t)env->rand(env->ctx) % N;
            const uint8_t *mp = 0;
            for (;;) {
                const uint8_t *tk = town_at(gw, t);
                if ((tk[0x2c8] & 0x40) == 0x40) {
                    if (tk[0x6f1] >= gw->merchant_count) {
                        uint32_t sl = (uint8_t)~tk[0x6f1] & 3u;
                        op[0xf] = (uint8_t)t;
                        op[0xd] = tk[0x6d4 + sl]; op[0xe] = tk[0x6d8 + sl]; op[0x10] = tk[0x6e0 + sl]; op[0x11] = tk[0x6e4 + sl];
                        break;
                    }
                    mp = merch(gw, tk[0x6f1]);
                    if (rd16(mp + 8) != 0) {
                        op[0xf] = (uint8_t)t;
                        op[0xd] = mp[0x1c]; op[0xe] = mp[0x1d];
                        op[0x10] = career_merchant_title(mp);
                        op[0x11] = mp[0x39c + mp[0x19]];
                        break;
                    }
                }
                if (++t >= N) t = 0;
            }
            op[0xc] = (uint8_t)((env->rand(env->ctx) & 3) + 2);
            op[8] = rec[8 + c]; op[9] = (uint8_t)k; op[0xa] = a; op[0xb] = b;
            wr32(op + 4, gw->tick + ((((uint32_t)env->rand(env->ctx) & 7) + 5) << 8));
            uint32_t o5[5];
            memcpy(o5, op, 20);
            env->op_submit(env->ctx, o5);
        }
        if (c < 6) { rec[9 + c] = 0xff; wr32(rec, rd32u(rec) + 0x1e00); }
        if (c < 5) { rec[10 + c] = 0xff; wr32(rec, rd32u(rec) + 0x1e00); }
    }
    uint8_t x = rec[16 + c];
    rec[8 + c] = 0xff;
    wr32(rec, rd32u(rec) + (((uint32_t)(x & 7) + 20) << 8));
    wr32(rec, rd32u(rec) + x);
    if (k >= 0) rec[16 + c] = 0;
    return 1;
}

/* ---- FUN_004e9a94 a town council's vote on a measure (type 46) ---- */

static int vote_wall_ok(const uint8_t *g, uint32_t k)                       /* 0x4fcfe0(town + 0x7a4, k) */
{
    if (k > 3) return 0;
    return (int32_t)g[12 + 2 * k] < (int32_t)rd32u(g + 4) && (int32_t)g[13 + 2 * k] < (int32_t)rd32u(g + 8);
}

int career_council_vote(const sched_ref_t *s, const gameworld_t *gw, const vote_env_t *env)
{
    static const double k100 = 100.0;                                         /* dbl_66DE48 */
    uint8_t *r = *s->pool + *s->head * SCHED_REC;
    uint32_t h = (uint8_t)gw->tick;
    uint8_t town = r[12];
    if (town >= gw->town_count) return 0;
    uint8_t *tp = town_at(gw, town);
    uint32_t due;
    if (h != 0) {
        int8_t a = (int8_t)r[15], b = (int8_t)r[14];
        if (a != 0) {
            if (b != 0) {
                if ((int32_t)r[16] + 3 * b <= (int32_t)r[17] + 3 * a) { r[15] = (uint8_t)(a - 1); r[17]++; }
                else { r[14]--; r[16]++; }
            } else { r[15] = (uint8_t)(a - 1); r[17]++; }
        } else if (b > 0) { r[14] = (uint8_t)(b - 1); r[16]++; }
        due = rd32u(r) + (h >= 220 ? 1 : 4);
    } else {
        r[16] = r[17] = r[18] = r[14] = 0; r[15] = 22; r[19] = 0;
        for (int i = 0; i < 4; i++) if (tp[0x6dc + i] < gw->merchant_count) r[15]--;
        uint8_t ord = 0;
        for (uint32_t m = 0; m < gw->merchant_count; m++) {
            const uint8_t *mp = merch(gw, m);
            if (rd16(mp + 8) != 0) continue;
            uint8_t rank = mp[0x39c + town];
            if (rank >= 4) {
                env->notice(env->ctx, (uint8_t)m, town);
                r[15] = (uint8_t)(r[15] - (rank == 4 ? 1 : rank == 5 ? 2 : 3));
                r[19] |= (uint8_t)(1u << ord);
            }
            ord++;
        }
        if ((int8_t)r[15] < 4) r[15] = 4;
        int32_t v = (int8_t)r[15], y;
        switch (r[13]) {
        case 0: {
            int32_t S = (int32_t)rd32u(r + 8);
            if (gw->tick < (rd32u(tp + 0x6f8) & ~0xffu) + 0x5400) S += (int32_t)rd32u(tp + 0x6f4);
            int32_t q = x87_ftol((long double)sqrt((double)(int32_t)rd32u(tp + 0x2d4)) * (long double)k100);
            int32_t p = 90 - (S - q) / 1500;
            if (p > 90) p = 90; else if (p < 10) p = 10;
            y = p * v / 100;
            break;
        }
        case 1:
            if (r[21] != 0) y = 9 * v / 10;
            else if (rd16(tp + 0x766) < rd16(tp + 0x776)) y = v >> 4;
            else if (rd16(tp + 0x78c) < rd16(tp + 0x78e)) y = 4 * v / 5;
            else y = (int32_t)((uint32_t)(v * (int32_t)(100 - env->wall_pct(env->ctx, tp))) / 100u);
            break;
        case 2: {
            int32_t P = (int32_t)rd32u(tp + 0x2d4);
            if ((tp[0x2c8] & 0x10) == 0x10) P *= 2;
            int32_t q = 512 - 203 * (int32_t)rd16(tp + 0x9a0) + P;
            if (q < 100) y = v / 10;
            else if (q <= 920) y = (q * v) >> 10;
            else y = 9 * v / 10;
            break;
        }
        case 3:
            if (r[20] >= tp[0x6f8]) y = 10 * (25 - (int32_t)r[20]) * ((int32_t)tp[0x6f8] - (int32_t)r[20] + 50) * v / 10000;
            else y = 9 * v / 10;
            break;
        default:
            return 0;
        }
        r[14] = (uint8_t)y;
        r[15] = (uint8_t)(v - (int8_t)(uint8_t)y);
        due = rd32u(r) + 4;
    }
    wr32(r, due);
    if (h < (uint8_t)due) return 1;
    if (tp[0x6f1] < gw->merchant_count || r[22] < gw->merchant_count) {
        uint8_t ch[16] = { 0 };
        ch[4] = 107; ch[5] = r[12];
        if (r[13] == 3) wr16(ch + 8, (uint16_t)(r[20] + (tp[0x6f8] << 8)));
        else wr32(ch + 8, rd32u(r + 8));
        wr16(ch + 0xc, (uint16_t)(r[17] + (r[16] << 8)));
        wr16(ch + 0xe, r[13]);
        if (tp[0x6f1] < gw->merchant_count) env->chronicle(env->ctx, tp[0x6f1], ch);
        if (r[22] < gw->merchant_count && r[22] != tp[0x6f1]) env->chronicle(env->ctx, r[22], ch);
    }
    if (r[16] > r[17]) {
        switch (r[13]) {
        case 0: {
            *s->lock = 0;
            uint8_t *nr = env->sched_alloc(env->ctx, rd32u(r) + 0x100);
            *s->lock = 1;
            r = *s->pool + *s->head * SCHED_REC;
            wr16(nr + 6, 49);
            wr32(nr + 8, rd32u(r + 8));
            nr[12] = r[12];
            break;
        }
        case 1:
            if (vote_wall_ok(tp + 0x7a4, 1)) env->wall_build(env->ctx, tp, 1);
            else if (vote_wall_ok(tp + 0x7a4, 2)) env->wall_build(env->ctx, tp, 2);
            break;
        case 2:
            if (rd16(tp + 0x9a0) < 0x8000) wr16(tp + 0x9a0, (uint16_t)(rd16(tp + 0x9a0) + 10));
            break;
        case 3:
            env->measure3(env->ctx, tp, r[20]);
            break;
        default:
            return 0;
        }
    }
    return 0;
}

/* ---- FUN_004e5664 a hired raid on a rival's office (type 15) ---- */

void career_office_raid(const sched_ref_t *s, const gameworld_t *gw, const raid_env_t *env)
{
    uint8_t *r = *s->pool + *s->head * SCHED_REC;
    uint8_t ch[16] = { 0 };
    uint8_t town = r[11], tgt = r[12];
    if (town >= gw->town_count || tgt >= gw->merchant_count || tgt == r[10]) return;
    town_at(gw, town)[0x83c] = 0;
    uint8_t *o = env->office(env->ctx, tgt, town);
    uint32_t p;
    if (o) {
        uint32_t g = (uint32_t)(int32_t)(int16_t)((int32_t)(rd16(o + 0x2ec) - 50) / 200 + 1);   /* bytes 0x6734e4 / e5 */
        if (rd16(merch(gw, tgt) + 8) != 0 && g <= 1) g = 2;
        p = (g - 1) * (rd16(r + 8) & 0x3ffu) / (g + o[0x2c7]);
    } else p = 410;
    int fail;
    if (r[10] >= gw->merchant_count) { r[10] = 0; fail = p <= 0x66 || p <= 0x19a; }
    else if (p <= 0x66) {
        const uint8_t *tm = merch(gw, tgt), *cm = merch(gw, r[10]);
        *s->lock = 0;
        uint8_t *nr = env->sched_alloc(env->ctx, rd32u(r) + 16 * (p + 32));
        *s->lock = 1;
        r = *s->pool + *s->head * SCHED_REC;
        wr16(nr + 6, 5);
        nr[8] = r[10]; nr[9] = r[11]; nr[10] = r[12]; nr[11] = cm[0x19];
        wr32(nr + 12, rd32u(r));
        nr[16] = 3; nr[17] = 0;
        wr16(nr + 18, (uint16_t)((uint16_t)(rd16(r + 8) << 8) + r[9]));
        wr16(nr + 20, (uint16_t)(rd16(r + 8) * rd16(r)));
        wr16(nr + 22, 0xffff);
        ch[4] = 116; ch[5] = r[11];
        wr16(ch + 8, (uint16_t)((tm[0x1c] << 8) + tm[0x1d]));
        wr16(ch + 0xa, tm[0x39c + tm[0x19]]);
        if (o[0x2c7]) ch[0xb] |= 1;
        wr16(ch + 0xc, (uint16_t)((cm[0x1c] << 8) + cm[0x1d]));
        uint8_t rk = cm[0x39c + cm[0x19]];
        wr16(ch + 0xe, (uint16_t)((career_merchant_title(cm) << 8) + rk));
        env->chronicle(env->ctx, r[12], ch);
        return;
    } else fail = p <= 0x19a;
    if (fail) {
        ch[4] = 22; ch[5] = r[11];
        const uint8_t *tm = merch(gw, r[12]);
        wr16(ch + 8, tm[0x1c]); wr16(ch + 0xa, tm[0x1d]);
        env->chronicle(env->ctx, r[10], ch);
        return;
    }
    uint8_t *tm = merch(gw, r[12]), *cm = merch(gw, r[10]);
    ch[5] = r[11];
    wr16(ch + 8, (uint16_t)((tm[0x1c] << 8) + tm[0x1d]));
    wr16(ch + 0xa, 0); wr16(ch + 0xc, 0);
    int32_t money = (int32_t)rd32u(tm);
    if (money > 100) {
        int32_t f = (int32_t)(p & 7) + 3;
        if (f > 8) f = 8;
        int32_t t = money * f / 100;
        if (t > 50000) t = 50000;
        wr32(tm, (uint32_t)(money - t));
        wr32(tm + 0x4bc, rd32u(tm + 0x4bc) + (uint32_t)t);
        wr16(ch + 0xe, (uint16_t)t);
        wr32(cm, rd32u(cm) + (uint32_t)(t >> 1));
        wr32(cm + 0x4b8, rd32u(cm + 0x4b8) + (uint32_t)(t >> 1));
    } else wr16(ch + 0xe, 0);
    uint32_t v1 = 1153374643u * gw->tick, st = 2718281827u - v1;                  /* 0x46c320 / 0x46c340 / 0x46c350 */
    uint32_t x = ((99u - (uint8_t)v1) & 1) ? (st >> 1) | 0x80000000u : st >> 1;
    for (int k = 0; k < 16; k++) {
        int32_t v = (int32_t)rd32u(o + 4 + 4 * k);
        if (v < 200) continue;
        int32_t q = v / 100 * (int32_t)((x & 0x1f) + 15);
        int32_t n = econ_barrel_flag[k] ? q / 200 : 10 * (q / 2000);
        if (n > 1000) n = 1000;
        if (n > 0) {
            wr32(o + 4 + 4 * k, (uint32_t)(v - 200 * n));
            wr16(ch + 0xa, (uint16_t)(rd16(ch + 0xa) | (1u << k)));
            wr16(ch + 0xc, (uint16_t)(rd16(ch + 0xc) + n));
        }
        x >>= 2;
    }
    ch[4] = 32;
    env->chronicle(env->ctx, r[12], ch);
    wr16(ch + 0xe, (uint16_t)(rd16(ch + 0xe) >> 1));
    ch[4] = 21;
    env->chronicle(env->ctx, r[10], ch);
}

/* ---- FUN_004e9094 a plague in a town (type 28) ---- */

int career_plague(uint8_t *r, const gameworld_t *gw, const uint8_t *items, uint16_t item_count, uint16_t side_count,
                  uint32_t local_player, const plague_env_t *env)
{
    uint32_t ph = gw->tick & 3;
    uint8_t town = r[22];
    if (town >= gw->town_count) return 0;
    uint8_t *tp = town_at(gw, town);
    uint8_t st = r[8 + (rd32u(r) & 3)];
    uint8_t v5 = (uint8_t)(st + 1 + r[0]);
    wr32(r, rd32u(r) + st + 1u);
    if (v5 < st) { wr16(r + 16, 0); wr16(r + 18, (uint16_t)((int32_t)rd32u(tp + 0x2d4) / 200)); }
    int32_t quota = rd16(r + 18), dead = rd16(r + 16);
    int32_t q = ((quota >> 2) + 4) & 0x7ffc;
    if (dead + q >= quota) q = quota - dead;
    if ((int32_t)rd32u(tp + 0x2e4) < 4) {
        q += 4;
        wr32(tp + 0x2e4, rd32u(tp + 0x2e4) + 4);
        if (rd16(r + 16) < 4) wr16(r + 18, (uint16_t)(rd16(r + 18) + 4));
        else wr16(r + 16, (uint16_t)(rd16(r + 16) - 4));
    }
    uint32_t o = rd16(tp + 0x784);
    if (o < gw->offices_count) {
        while (q > 3) {
            uint8_t *op = office_p(gw, o);
            uint32_t it = rd16(op + 0x2cc);
            uint16_t next = rd16(op + 0x2ca);
            while (it < item_count) {
                if (q <= 3) break;
                uint8_t *ip = (uint8_t *)items + it * 20u;
                it = rd16(ip + 8);
                if ((it & 3) == ph) {
                    uint16_t n = rd16(ip + 4);
                    if (n > 1 && (int32_t)rd32u(tp + 0x2e0) > 4) {
                        q -= 4;
                        wr16(ip + 4, (uint16_t)(n - 1));
                        wr16(r + 16, (uint16_t)(rd16(r + 16) + 4));
                        wr32(tp + 0x2e0, rd32u(tp + 0x2e0) - 4);
                    }
                }
            }
            if ((((uint8_t)next ^ (uint8_t)gw->tick) & 0x7f) == 0 && rd16(op + 0x2f2) < side_count) {
                env->fleet_free(env->ctx, op + 0x2f2);
                op[0x2d6] &= 0xfc;
            }
            if (next >= gw->offices_count) break;
            o = next;
        }
    }
    for (uint32_t i = ph + 1; i < 21; i += (r[8 + ph] & 1u) + 1) {
        if (q <= 3) break;
        uint16_t n = rd16(tp + 0x844 + 16 * i);
        if (n > 1) {
            if ((int32_t)rd32u(tp + 0x2e0) <= 4) break;
            q -= 4;
            wr16(tp + 0x844 + 16 * i, (uint16_t)(n - 1));
            wr16(r + 16, (uint16_t)(rd16(r + 16) + 4));
            wr32(tp + 0x2e0, rd32u(tp + 0x2e0) - 4);
        }
    }
    if (q > 0) {
        int32_t x = (int32_t)rd32u(tp + 0x2e4);
        if (q >= x) { wr16(r + 16, (uint16_t)(rd16(r + 16) + (uint16_t)x - 1)); wr32(tp + 0x2e4, 1); }
        else { wr32(tp + 0x2e4, (uint32_t)(x - q)); wr16(r + 16, (uint16_t)(rd16(r + 16) + q)); }
    }
    uint32_t pop = 0;
    for (int j = 0; j < 4; j++) pop += rd32u(tp + 0x2d8 + 4 * j);
    wr32(tp + 0x2d4, pop);
    if (rd32u(r) > rd32u(r + 12)) { tp[0x2c8] &= 0xf7; return 0; }
    if (!(tp[0x2c8] & 8)) {
        uint8_t ch[16] = { 0 };
        ch[4] = 88; ch[5] = tp[0x2c0]; wr16(ch + 8, tp[0x2c0]);
        env->chronicle(env->ctx, -2, ch);
        for (uint32_t m = 0; m < gw->merchant_count; m++) {
            if (rd16(merch(gw, m) + 8) != 0) continue;
            if (r[22] != merch(gw, local_player)[0x19]) continue;
            env->notice(env->ctx, (uint8_t)m, r[22]);
            if (local_player == m) env->popup(env->ctx, r[22]);
        }
        tp[0x2c8] |= 8;
    }
    return 1;
}

/* ---- FUN_004e1b84 a building being torn down (type 37) ---- */

static uint8_t *bld_at(const uint8_t *tp, uint32_t i)                          /* 0x51f1f0 */
{
    if (i >= rd16(tp + 0x776)) return 0;
    return (uint8_t *)(uintptr_t)rd32u(tp + 0x75c) + 8u * i;
}

int career_demolish(uint8_t *r, const gameworld_t *gw, uint8_t *const *fleets, const uint8_t *type_hp,
                    const demolish_env_t *env)
{
    uint32_t t = r[16];
    if (t >= gw->town_count) {
        if (254 - t < 5) {
            uint8_t *f = fleets[254 - t];
            if (f && env->fleet_tile(env->ctx, f, (uint8_t)t, rd16(r + 12), rd16(r + 14))) { wr32(r, rd32u(r) + 1); return 1; }
        }
        return 0;
    }
    uint8_t *tp = town_at(gw, t);
    uint16_t cnt = rd16(tp + 0x776);
    if (r[17]) {
        r[17] = 0; wr16(r + 10, 100); wr16(r + 8, 0xffff);
        uint8_t *link = tp + 0x768;
        for (uint16_t i = rd16(link); i < cnt;) {
            uint8_t *b = bld_at(tp, i);
            if (b[0] == rd16(r + 12) && b[1] == rd16(r + 14)) {
                wr16(r + 8, rd16(link));
                wr16(link, rd16(b + 4));
                wr16(b + 4, rd16(tp + 0x76a));
                wr16(tp + 0x76a, rd16(r + 8));
                if (b[6]) wr16(r + 10, (uint16_t)(rd16(r + 10) + -50 * b[6] / (int32_t)type_hp[b[3]]));
                break;
            }
            link = b + 4;
            i = rd16(b + 4);
        }
        if (rd16(r + 8) >= cnt) return 0;
    }
    uint32_t view;
    if (env->view(env->ctx, &view) && (uint8_t)(view & 0x7f) == r[16])
        env->view_progress(env->ctx, rd16(r + 12), rd16(r + 14), (int16_t)rd16(r + 10));
    int16_t v = (int16_t)rd16(r + 10);
    if (v > 0) {
        v = v <= 50 ? (int16_t)(v - 1) : (int16_t)(v - 51);
        wr16(r + 10, (uint16_t)v);
        bld_at(tp, rd16(r + 8))[6] = (uint8_t)v;
        wr32(r, rd32u(r) + 5);
        return 1;
    }
    uint8_t *link = tp + 0x76a, *b = 0;
    for (uint16_t i = rd16(link);;) {
        if (i >= cnt) return 0;
        b = bld_at(tp, i);
        if (rd16(link) == rd16(r + 8)) break;
        i = rd16(b + 4);
        link = b + 4;
    }
    wr16(link, rd16(b + 4));
    if (b[3] == 50 || b[3] == 51) {
        b[3] = 54; b[6] = 0;
        wr16(b + 4, rd16(tp + 0x768));
        wr16(tp + 0x768, rd16(r + 8));
        if (env->view(env->ctx, &view) && view == r[16]) {
            env->view_clear(env->ctx, b[0], b[1]);
            env->view_place(env->ctx, b[0], b[1], b[7], b[2]);
        }
        return 0;
    }
    if (env->view(env->ctx, &view) && view == r[16]) env->view_clear(env->ctx, rd16(r + 12), rd16(r + 14));
    wr16(b + 4, 0xffff);
    env->bld_free(env->ctx, tp, (int16_t)rd16(r + 8));
    return 0;
}

/* ---- FUN_004e1e54 a building torn down by its owner (type 38) ---- */

/* the do-while link search of 0x4e1e54: from list a's head, then once from list b's head; NULL = not found */
static uint8_t *bld_find_link(const uint8_t *tp, uint8_t *a, uint8_t *b, uint16_t want)
{
    uint8_t *link = a;
    int again = 1;
    uint16_t i = rd16(link);
    if (i == want) return link;
    do {
        if (i >= rd16(tp + 0x776)) { if (!again) return 0; link = b; again = 0; }
        else link = bld_at(tp, i) + 4;
        i = rd16(link);
    } while (rd16(link) != want);
    return link;
}

int career_teardown(uint8_t *r, const gameworld_t *gw, const uint8_t *type_hp, const teardown_env_t *env)
{
    uint8_t t = r[16];
    if (t >= gw->town_count) return 0;
    uint8_t *tp = town_at(gw, t);
    if (r[17]) {
        r[17] = 0;
        wr16(r + 10, 100);
        uint8_t *b = bld_at(tp, rd16(r + 8));
        if (b[3] == 40 || b[3] == 50 || b[3] == 51) return 0;
        uint16_t bi = rd16(r + 8);
        wr16(r + 12, b[0]); wr16(r + 14, b[1]);
        env->records_drop(env->ctx, r[16], bi);
        uint8_t *link;
        if (b[2] >= gw->merchant_count || b[3] == 41) link = bld_find_link(tp, tp + 0x764, tp + 0x764, rd16(r + 8));
        else {
            uint8_t *o = env->office(env->ctx, b[2], r[16]);
            if (!o) return 0;
            link = bld_find_link(tp, o + 0x2ce, o + 0x2d0, rd16(r + 8));
        }
        if (!link) return 0;
        wr16(link, rd16(b + 4));
        wr16(b + 4, rd16(tp + 0x76a));
        wr16(tp + 0x76a, rd16(r + 8));
        if (b[6]) wr16(r + 10, (uint16_t)(rd16(r + 10) + -50 * b[6] / (int32_t)type_hp[b[3]]));
    }
    if ((rd32u(tp + 0x2c8) & 0x8000) == 0x8000) return 0;
    uint32_t view;
    if (env->view(env->ctx, &view) && (uint8_t)(view & 0x7f) == r[16])
        env->view_progress(env->ctx, rd16(r + 12), rd16(r + 14), (int16_t)rd16(r + 10));
    int16_t v = (int16_t)rd16(r + 10);
    if (v <= 0) {
        if (env->view(env->ctx, &view) && (uint8_t)(view & 0x7f) == r[16]) env->view_clear(env->ctx, rd16(r + 12), rd16(r + 14));
        uint8_t *link = tp + 0x76a;
        uint16_t i = rd16(link), want = rd16(r + 8);
        if (i != want) {
            for (;;) {
                if (i >= rd16(tp + 0x776)) return 0;
                uint8_t *bb = bld_at(tp, i);
                i = rd16(bb + 4);
                link = bb + 4;
                if (i == want) break;
            }
        }
        uint8_t *b = bld_at(tp, want);
        wr16(link, rd16(b + 4));
        wr16(b + 4, 0xffff);
        env->bld_free(env->ctx, tp, (int16_t)want);
        return 0;
    }
    v = v <= 50 ? (int16_t)(v - 1) : (int16_t)(v - 51);
    wr16(r + 10, (uint16_t)v);
    bld_at(tp, rd16(r + 8))[6] = (uint8_t)v;
    wr32(r, rd32u(r) + 5);
    return 1;
}

/* ---- FUN_004e2cd4 an auction (types 10 / 54) ---- */

/* the lot promotion: +8 spent → the first of +10 / +12 still valid takes its place (and is cleared) */
static void auction_promote(uint8_t *r, uint16_t limit, uint16_t mask)
{
    if ((rd16(r + 8) & mask) < limit) return;
    if ((rd16(r + 10) & mask) < limit) { wr16(r + 8, rd16(r + 10)); wr16(r + 10, 0xffff); }
    else if ((rd16(r + 12) & mask) < limit) { wr16(r + 8, rd16(r + 12)); wr16(r + 12, 0xffff); }
}

int career_auction(uint16_t head, uint16_t sched_size, uint8_t *r, const gameworld_t *gw, const ships_ref_t *sh,
                   const auction_env_t *env)
{
    uint8_t ch[16] = { 0 };
    int ship_lot = rd16(r + 6) == 10;
    switch (r[20]) {
    case 0: {
        wr16(r + 14, 0xe00);
        r[20] = 1; r[22] = 0;
        if (r[21] >= gw->town_count) r[21] = (uint8_t)(rd16(r) % gw->town_count);
        uint8_t *ship = env->ship_new(env->ctx, r + 8, r[21]);
        wr16(r + 10, 0xffff); wr16(r + 12, 0xffff);
        uint8_t *tp = town_at(gw, r[21]);
        env->ship_setup(env->ctx, tp, ship, (tp[0x2c8] & 1) ? gw->tick & 1 : gw->tick & 3);
        env->ship_prepare(env->ctx, ship);
        ship[0x3d] |= 4; ship[0] = 0xff; wr16(ship + 4, 0xffff);
        wr32(ship + 24, (rd32u(ship + 20) * ((((uint32_t)gw->tick + ((int32_t)gw->tick >> 8)) & 0x7f) + 129)) >> 8);
        env->ship_register(env->ctx, ship);
        wr32(r, rd32u(r) + 1);
        return 1;
    }
    case 1: {
        uint16_t w = rd16(r + 14);
        wr16(r + 14, 0); r[20] = 2;
        wr32(r, rd32u(r) + w); r[0] = 0;
        return 1;
    }
    case 2: {
        if (ship_lot) {
            uint16_t sc = *sh->ship_count;
            if (rd16(r + 8) >= sc) { auction_promote(r, sc, 0xffff); if (rd16(r + 8) >= *sh->ship_count) return 0; }
        } else {
            uint16_t cnt = rd16(town_at(gw, r[21]) + 0x776);
            auction_promote(r, cnt, 0x7fff);
            if ((rd16(r + 8) & 0x7fffu) >= rd16(town_at(gw, r[21]) + 0x776)) return 0;
        }
        uint8_t *busy = town_at(gw, r[21]) + 0x9a2;
        if (rd16(busy) < sched_size) { wr32(r, rd32u(r) + 0x100); r[0] = 0; return 1; }
        wr16(busy, head);
        uint32_t bit = 1;
        for (uint16_t m = 0; m < gw->merchant_count; m++) {
            if (rd16(merch(gw, m) + 8) != 0) continue;
            if ((uint8_t)bit & r[22]) env->invite(env->ctx, (uint8_t)m, r[21]);
            bit *= 2;
        }
        r[20] = 3;
        wr32(r, rd32u(r) + 0x100); r[0] = 0;
        env->window(env->ctx, 0);
        return 1;
    }
    case 3: {
        wr16(r + 18, 0);
        wr32(r, rd32u(r) + 1);
        r[23] = r[21];
        r[20] = 4;
        uint16_t p = ship_lot ? env->price_ship(env->ctx, rd16(r + 8))
                              : env->price_bld(env->ctx, r[21], rd16(r + 8) & 0x7fff, (rd16(r + 8) & 0x8000) != 0);
        wr16(r + 14, p);
        int32_t step = 100 * (p / 5000 + 1), lim = p / 25, st = 0;
        wr16(r + 16, (uint16_t)step);
        if ((uint16_t)step < lim) {
            do {
                if (st == 0) { step *= 2; st = (uint16_t)step < 20000; }
                else if (st == 1) { step = ((uint16_t)step >> 1) + 2 * step; st = 2; }
                else { step *= 2; st = 0; }
            } while ((uint16_t)step < lim);
            wr16(r + 16, (uint16_t)step);
        }
        return 1;
    }
    case 4:
        env->window(env->ctx, 1);
        /* fall through */
    case 5: case 6: {
        int32_t want = rd16(r + 14) + rd16(r + 16);
        uint16_t M = gw->merchant_count;
        uint32_t d = rd32u(r);
        wr32(r, d + 1);
        uint32_t m = d % M;
        int32_t n = (rd16(r + 18) >> 1) + r[20] - 64, k;
        do {
            if (r[23] != (uint16_t)m) {
                int32_t v = ship_lot ? env->bid_ship(env->ctx, (uint16_t)m, rd16(r + 8), r[21])
                                     : env->bid_bld(env->ctx, (uint16_t)m, rd16(r + 8) & 0x7fff, r[21]);
                if (want <= v) {
                    wr16(r + 14, (uint16_t)want);
                    r[23] = (uint8_t)m;
                    wr16(r + 18, 0);
                    r[20] = 4;
                    env->window(env->ctx, 1);
                    return 1;
                }
            }
            m = (m & 0xffff0000u) | (uint16_t)(m + 1);
            if (M <= (uint16_t)m) m &= 0xffff0000u;
            k = n--;
        } while (k > 0);
        wr16(r + 18, (uint16_t)(rd16(r + 18) + 1));
        if (rd16(r + 18) > 0x10) { wr16(r + 18, 0); r[20]++; }
        return 1;
    }
    case 7: {
        uint16_t M = gw->merchant_count;
        if (ship_lot) {
            uint16_t lot = rd16(r + 8);
            if (lot < *sh->ship_count) {
                if (r[21] >= gw->town_count) r[21] = (uint8_t)(r[21] % gw->town_count);
                wr16(r + 8, 0xffff);
                uint8_t *ship = *sh->ships + lot * SHIP_REC_SIZE;
                if (r[23] >= M) {
                    const uint8_t *om = merch(gw, ship[0]);
                    ch[4] = 46; ch[5] = r[21];
                    wr16(ch + 8, om[0x1c]); wr16(ch + 0xa, om[0x1d]); wr16(ch + 0xc, rd16(ship + 0x15e));
                    env->chronicle(env->ctx, ship[0], ch);
                    ship[0x3c] |= 0x20;
                    wr16(ship + 0x134, 0);
                } else {
                    uint16_t nm;
                    if (ship[0] >= M) nm = (uint16_t)((gw->tick & 0x3f) + ((((uint16_t)gw->tick + lot) << 8) & 0x3f00));
                    else {
                        wr16(ch + 8, rd16(merch(gw, r[23]) + 0x1c));
                        const uint8_t *om = merch(gw, ship[0]);
                        ch[4] = (uint8_t)((ship[0] == r[23]) + 44);
                        ch[5] = r[21];
                        wr16(ch + 0xa, rd16(ship + 0x15e));
                        uint16_t pr = rd16(r + 14);
                        wr16(ch + 0xc, (uint16_t)(9 * pr / 10));
                        wr16(ch + 0xe, (uint16_t)(pr / 10));
                        if (rd16(om + 8) == 0) env->chronicle(env->ctx, ship[0], ch);
                        nm = (uint16_t)(om[0x1d] + (om[0x1c] << 8));
                    }
                    if (ship[0] != r[23]) {
                        ch[4] = 93; ch[5] = r[21];
                        wr16(ch + 8, nm); wr16(ch + 0xa, rd16(ship + 0x15e));
                        wr16(ch + 0xc, ship[14] & 3);
                        wr16(ch + 0xe, (uint16_t)(rd16(r + 14) / 10));
                        env->chronicle(env->ctx, r[23], ch);
                    }
                    uint16_t pr = rd16(r + 14);
                    env->ship_sell(env->ctx, lot, r[23], 9 * pr / 10, pr, r[21]);
                }
                env->window_log(env->ctx, r[23], lot, rd16(r + 14), r[21], 0);
                env->window(env->ctx, 1);
            }
            if (rd16(r + 8) >= *sh->ship_count) {
                auction_promote(r, *sh->ship_count, 0xffff);
                if (rd16(r + 8) >= *sh->ship_count) { r[20] = 8; wr32(r, rd32u(r) | 0xffu); return 1; }
            }
        } else {
            if (r[21] >= gw->town_count) r[21] = (uint8_t)(r[21] % gw->town_count);
            uint16_t lot = rd16(r + 8) & 0x7fff;
            uint8_t *tp = town_at(gw, r[21]);
            if (lot < rd16(tp + 0x776)) {
                wr16(r + 8, 0xffff);
                uint8_t *b = bld_at(tp, lot);
                if (r[23] >= M) {
                    if (b[2] < M) {
                        ch[4] = 126; ch[5] = r[21];
                        wr16(ch + 8, rd16(merch(gw, b[2]) + 0x1c));
                        env->chronicle(env->ctx, b[2], ch);
                    }
                } else {
                    if (b[2] < M) {
                        const uint8_t *om = merch(gw, b[2]);
                        ch[8] = om[0x1c]; ch[9] = om[0x1d];
                        if (b[2] == r[23]) ch[4] = 125;
                        else { ch[4] = 118; wr16(ch + 0xa, rd16(merch(gw, r[23]) + 0x1c)); }
                        ch[5] = r[21];
                        ch[0xd] = b[3];
                        wr16(ch + 0xe, (uint16_t)(rd16(r + 14) / 100));
                        env->chronicle(env->ctx, b[2], ch);
                    }
                    if (r[23] < M && b[2] != r[23]) {
                        ch[4] = 127; ch[5] = r[21];
                        ch[0xd] = b[3];
                        wr16(ch + 0xe, (uint16_t)(rd16(r + 14) / 100));
                        wr16(ch + 8, rd16(merch(gw, r[23]) + 0x1c));
                        const uint8_t *om = merch(gw, b[2]);
                        ch[0xa] = om[0x1c]; ch[0xb] = om[0x1d];
                        env->chronicle(env->ctx, r[23], ch);
                    }
                    uint16_t pr = rd16(r + 14);
                    env->bld_sell(env->ctx, tp, lot, (uint32_t)(pr & 0xff00u) | r[23], pr, 9 * pr / 10);
                }
                env->window_log(env->ctx, r[23], lot, rd16(r + 14), r[21], 1);
                env->window(env->ctx, 1);
            }
            uint16_t cnt = rd16(tp + 0x776);
            auction_promote(r, cnt, 0x7fff);
            if ((rd16(r + 8) & 0x7fffu) >= rd16(tp + 0x776)) { r[20] = 8; wr32(r, rd32u(r) | 0xffu); return 1; }
        }
        r[20] = 3;
        wr32(r, rd32u(r) + 25);
        return 1;
    }
    case 8: {
        uint8_t *busy = town_at(gw, r[21]) + 0x9a2;
        if (rd16(busy) == head) wr16(busy, 0xffff);
        env->window(env->ctx, 2);
        return 0;
    }
    default:
        return 0;
    }
}
