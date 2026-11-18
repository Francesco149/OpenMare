/*
 * career — the merchant's political career past Lord Mayor: the Hanse standing score, the Alderman candidate
 * counter, the Alderman missions (scheduler type 50) and the Diet (scheduler type 32).
 * Spec: docs/findings/economy-records.md §"Toward Alderman", §"The Diet = the Alderman election",
 * §"Alderman missions"; quirk #111 (the score's base term is town 0's).
 *
 * Records are retail byte images: a merchant = GAMEWORLD_MERCHANT_STRIDE bytes, a town = GAMEWORLD_TOWN_STRIDE.
 */
#ifndef OPENMARE_CAREER_H
#define OPENMARE_CAREER_H

#include <stdint.h>
#include "worldtick.h"   /* gameworld_t */

/* merchant fields the score reads (per-town triples at +0x11c + 12·town) */
#define MERCH_TOWN_STABLE   0x11cu  /* f32 */
#define MERCH_TOWN_SOCIAL   0x120u  /* f32 */
#define MERCH_TOWN_FAVOUR   0x124u  /* f32 */
#define MERCH_TOWN_STRIDE   12u
#define MERCH_REP0          0x2fcu  /* f32: town 0's reputation (the base term reads town 0, quirk #111) */
#define TOWN_FLAGS          0x2c8u  /* u32; & 0xC0 = the towns whose stable + social count */

/* FUN_004f73d0 (thiscall merchant) — the Hanse standing score S:
 *   2·(rep[0] − stable[0] − favour[0] − social[0]) + Σ_towns favour[i] + Σ_{towns with +0x2c8 & 0xC0} (stable[i] + social[i])
 * summed from the last town down, every step an m32 spill, then __ftol. The letter gate (0x4f75f0) compares it with
 * 120, the Diet's picker (0x529700) with the seated candidates' scores (a citizen mayor's town = 200).
 * Retail returns __ftol's edx:eax; every caller reads eax. */
int32_t career_hanse_score(const uint8_t *merchant, const gameworld_t *gw);

/* The scheduler pool (singleton 0x6dd73c; game-world-tick.md quirk #73): +0 the record array, +8 the due-list head
 * u16, +0xa the free head u16, +0xc the slot count u16 (indices ≥ it end a list). A record = 24 bytes: +0 due tick,
 * +4 next u16, +6 type u16, +8.. payload. */
#define SCHED_REC          24u
#define SCHED_TYPE_ALDERMAN_MISSION 50u
typedef struct {
    uint8_t *pool;      /* +0 */
    uint16_t head;      /* +8 */
    uint16_t free_head; /* +0xa */
    uint16_t size;      /* +0xc */
} sched_view_t;

#define MERCH_CANDIDATE    0x37u   /* u8: the Alderman-candidate counter (the Hanse letter sets 1; +1 per mission) */

/* FUN_004ec694 (thiscall the scheduler, merchant) — the index of the Alderman mission (type 50) the merchant holds
 * (record +13 == merchant), walking the due list; 0xffff when none, when merchant ≥ the merchant count
 * (GAME_WORLD+0xa) or while his +0x37 is 0. Gates the Alderman's office and the Accept op (one mission at a time). */
uint16_t career_held_mission(const sched_view_t *s, const gameworld_t *gw, uint32_t merchant);

/* FUN_004ec864 (thiscall the scheduler, ship, victor) — a status-0x12 (pirate) ship was beaten: called by the boarding
 * handler 0x540520 (a capture) and the sinking path 0x50bfd0. The first type-50 record of kind 2 (pirate hunt, +12)
 * whose +16 u16 == ship: an untaken offer (+13 ≥ the merchant count) → kind := 5 (withdrawn); taken, and victor ==
 * the taker and the ship's captain (ship +0x42 → the side pool, 16-byte records) still has bytes +2 / +3 == the
 * record's +18 / +20 u16 → +22 := 1 (success, read by 0x4eafe4 case 2); otherwise +22 := 2 (failure). No match:
 * nothing. Retail's eax is a leftover every caller overwrites.
 * `ships` = the SHIPS ship array (SHIPS+4, 0x180-byte records), `side` = SHIPS+0, `side_count` = SHIPS+0xf2. */
#define SHIP_REC_SIZE      0x180u
#define SHIP_CAPTAIN       0x42u    /* u16: the captain's side-pool index */
void career_pirate_defeated(sched_view_t *s, const gameworld_t *gw, const uint8_t *ships, const uint8_t *side,
                            uint16_t side_count, uint32_t ship, uint32_t victor);

/* FUN_004f9430 (thiscall merchant) — the merchant's title byte. a = +0x15 (u8) + (company value +0x46c ≥ 40000 ?
 * value / 40000 : 0), b = +0x1b (u8); if b/120 ≤ a/200 (each int spilled to m32, divided by an m64 constant):
 * a < 10 → 0, < 20 → 1, < 30 → 2, < 50 → 3, < 100 → 4, < 150 → 5, < 200 → 6, else 7; otherwise b < 5 → 0, < 10 → 8,
 * < 20 → 9, < 35 → 10, < 65 → 11, < 90 → 12, < 120 → 13, else 14. */
#define MERCH_TITLE_A      0x15u   /* u8 */
#define MERCH_TITLE_B      0x1bu   /* u8 */
#define MERCH_VALUE        0x46cu  /* i32: company value */
uint8_t career_merchant_title(const uint8_t *merchant);

/* FUN_00529700 (cdecl out) — the Diet's four candidates into out[0..23] (6 rows × 4 slots): towns, titles, ranks, two
 * name bytes, merchants (0xff = a town's citizen mayor). Slot 0 = the Alderman's town (score 200 for a citizen
 * Alderman, else his own score); then Hanse towns (+0x2c8 & 0x40, not the Alderman's town) with a citizen mayor
 * (+0x6f1 ≥ the merchant count) at 200, ranked by population +0x2d4 (a tie on 200 goes to the larger); then merchants
 * (not the Alderman) whose home has 0x40 and +0x37 ≥ 4, inserted when their (int16) score beats a slot's.
 * A town row: title = +0x6e0[i], rank = 6 + (alderman_town == the merchant loop's last home town — quirk #112, a
 * stale register), names +0x6d4[i] / +0x6d8[i], i = 3 − (mayor & 3) (the Alderman's byte when the mayor is a
 * merchant). An empty slot (town 0xff) reads town 255's bytes like retail (past the array: only meaningful in place).
 * `alderman` / `alderman_town` = GAME_WORLD+0x8d / +0x8e (0x6de52c+1 / +2). Returns retail's al (the last name byte). */
#define TOWN_POPULATION    0x2d4u  /* i32 */
#define TOWN_MAYOR         0x6f1u  /* u8: < the merchant count = a merchant */
#define MERCH_HOME         0x19u   /* u8 */
#define MERCH_HOME_RANK    0x39cu  /* u8 [town]: the rank byte per town */
uint8_t career_diet_candidates(const gameworld_t *gw, uint8_t alderman, uint8_t alderman_town, uint8_t out[24]);

/* FUN_00529f20 (thiscall town) — after a Diet, per town: the four citizen placeholders' rank bytes +0x6e4..+0x6e7 :=
 * 5, 5, 4, 4; when the mayor (+0x6f1) is a citizen (≥ merchant_count) his slot i = 3 − (mayor & 3) := 6, or 7 when
 * the town is the Alderman's (+0x2c0 = the town's own index) AND the RAW Alderman byte == i — never for a citizen
 * Alderman (0xfc..0xff), quirk #113. Retail's al is unused by its one caller (the Diet 0x4dbbd0). */
#define TOWN_INDEX         0x2c0u  /* u8: the town's own index */
#define TOWN_PLACEHOLDER_RANK 0x6e4u /* u8 [4] */
void career_town_placeholder_ranks(uint8_t *town, uint16_t merchant_count, uint8_t alderman, uint8_t alderman_town);

/* FUN_004dc1f0 (thiscall the scheduler, idx) — the Hanse Day (scheduler type 33), the dispatcher's case 0x21. The
 * phase is the LOW BYTE of the record's due tick (+0): the call bumps the due tick and returns 1 (keep) or 0 (free).
 *  phase 0: the offender (+9) is a Hanse town (< the town count, +0x2c8 & 0x40) → 0. Else every human merchant (+8 u16
 *    == 0) of home rank ≥ 4 is noticed (0x548ca0(m, 0, 0, alderman_town, 0x0d, alderman_town)), sets bit n of +22 (n
 *    = the n-th such merchant, an 8-bit shl) and holds 1 / 2 / 3 votes (rank 4–5 / 6 / ≥ 7); any → the letter (code
 *    30, alderman_town). +15 := the towns' seats +0x6dc[0..3] held by merchants (< the merchant count); with h = +15
 *    + the human votes, the AI votes v = h ≥ 28 ? 10 : 38 − h; the "no" share k = min(16, 2·+11 − 2·+14 + Σtown+4 %
 *    5 + 7) (signed sum, signed remainder); +17 := (u32)(v·k) >> 4, +16 := v − +17, +18..+21 := 0; due += 10.
 *  phase 1..0xe7: b = phase & 1; when +16[b] > (town 0's dword +4[phase & 15] & (232 − phase)): +18[b]++, +16[b]--;
 *    when +21: +20++, +21--. due += 1.
 *  phase 0xe8: +18 += +16, +19 += +17, +20 += +21; due += 1.
 *  phase ≥ 0xe9: the chronicle (to all) kind 11: town +8, w8 = +9, w10 = +10 | +14 << 8, w12 = +18, w14 = +19. When
 *    +18 > +19, by the measure +14: 0 / 1 / 2 → `slot` (the record at the idx argument) becomes type 52 / 36 / 35, due
 *    += 0x100, +8..+15 := 0xff, +16 dword := 0, +20 := alderman_town (52) or the offender, +21 := 0, +22 u16 := 0xffff,
 *    → 1. 3 / 4 / 5: a fine of 160k / 120k / 80k capped at the offender's +0x700, its ledger cat 10, then shared out
 *    over the other towns, cat 4: each (rest + (left >> 1)) / left with left counting down. → 0.
 * Seams: `notice` 0x548ca0, `letter` 0x469380 + 0x469af0, `chronicle` 0x51a850 + 0x4d6530(0x6dd730, -1, rec), `ledger`
 * 0x529f90(town, amount, cat). */
typedef struct {
    void *ctx;
    void (*notice)(void *ctx, uint8_t merchant, uint16_t town);
    void (*letter)(void *ctx, uint16_t town);
    void (*chronicle)(void *ctx, uint8_t kind, uint8_t town, const uint16_t w[4]);
    void (*ledger)(void *ctx, uint8_t *town, uint32_t amount, uint32_t cat);
} hanse_day_env_t;
#define SCHED_TYPE_HANSE_DAY 33u
#define TOWN_SEATS          0x6dcu  /* u8 [4]: the council seats' holders (< the merchant count = a merchant) */
#define TOWN_COFFERS        0x700u  /* u32 */
#define MERCH_AI            0x8u    /* u16: 0 = a human player */
int career_hanse_day(uint8_t *rec, uint8_t *slot, const gameworld_t *gw, uint8_t alderman_town, const hanse_day_env_t *env);

/* FUN_004dbbd0 (thiscall the scheduler) — the Diet (scheduler type 32), the record at the due-list head; the
 * dispatcher's case 0x20 re-sorts it after (the return is a leftover). Phase = the due tick's low byte:
 *  phase 0: +23 := the Alderman's town, +20 := 0; the candidates (0x529700): slot k (+8+k) = merchant | 0x80 when the
 *    candidate merchant ≤ the merchant count (≤: retail's jbe), else the town; +12+k / +16+k := 0. +22 := the seats
 *    held by merchants (all towns' +0x6dc[4]). Every human merchant takes bit n of +20 (n counts the humans) when home
 *    rank ≥ 4, + 1 / 2 / 3 votes and a notice (0x548ca0 code 0x0d, the Alderman's town). h = +22 + votes: h < 38 →
 *    +21 := +22, AI = 38 − h; else +21 := +22 − h + 38, AI = 0. Weights w[k]: a merchant slot = (int16) his score;
 *    a town slot with a merchant mayor = 200 >> 2; a citizen-mayor town = (pop − base)·200 / (max − base) with max =
 *    max(64, the citizen-mayor slots' max population), base = min + 1 ≥ max ? (max >> 1) − 1 : min ≥ 32 ? min >> 1
 *    : 16. +16+k := w[k]·AI / Σw (signed). due += 10.
 *  phase 1..0xbf: i = phase & 3; while some +16+j > +16+i, only due += 1. Else, and phase 0xc0..0xfb: +16+i > 0 →
 *    +12+i++, +16+i--. due += 1.
 *  phase ≥ 0xfc: +12+k += +16+k; every town's seats +0x6dc := 0xffffffff; the winner = the first slot with the most
 *    +12. A merchant slot: the Alderman's town := his home, w := him. A town slot: the Alderman's town := it, w := its
 *    mayor when a citizen, else the old Alderman byte. A human w (< the count, +8 == 0): notice 0x11 (old town +23, w)
 *    and the letter 37 (w, town) + 0x5499f0 when w is the local player (0x6dfc14), else letter 6. Alderman byte := w;
 *    the old Alderman (a merchant) gets the rank review 0x4f75f0 for every town, the new one (a merchant) for town 0;
 *    each town's placeholder ranks (0x529f20); the result text 0x5299f0(+8, +12, +23, town). due += 0x16d00, +23 :=
 *    the Alderman's town, phase := 0. */
typedef struct {
    void *ctx;
    void (*notice)(void *ctx, uint8_t merchant, uint16_t town, uint16_t code, uint16_t arg);
    void (*letter)(void *ctx, uint16_t code, uint16_t merchant, uint16_t town);   /* 0x469380 + 0x469af0 */
    void (*player_elected)(void *ctx);                                           /* 0x5499f0(0x6df2f0) */
    void (*rank_review)(void *ctx, uint8_t merchant, uint8_t town);              /* 0x4f75f0 */
    void (*result_text)(void *ctx, uint8_t *slots, uint8_t *cast, uint8_t old_town, uint8_t town); /* 0x5299f0 */
} diet_env_t;
#define SCHED_TYPE_DIET 32u
#define TOWN_SEATS_ALL  0x6dcu
/* `alderman` / `alderman_town` point at GAME_WORLD+0x8d / +0x8e (written in place: the seams read them).
 * `local_player` = 0x6dfc14. */
void career_diet(uint8_t *rec, const gameworld_t *gw, uint8_t *alderman, uint8_t *alderman_town, uint32_t local_player,
                 const diet_env_t *env);

#endif
