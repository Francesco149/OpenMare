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

/* FUN_004eafe4 (thiscall the scheduler) — the Alderman mission (scheduler type 50), the dispatcher's case 0x32; the
 * record is the due-list head. Returns 1 (keep, re-sorted) or 0 (free). Record: +0 due, +8 deadline, +12 kind (0
 * found a town, 1 overland route, 2 pirate hunt, 3 pirate hideout, 4 prosperity, 5 withdrawn), +13 taker (≥ the
 * merchant count = an open offer), +14 age, +15 set up, +16.. per kind.
 *  open offer: kind ≥ 5 or not valid (0x532c50) → 0. age < 63 → age += 2, due += 0x200. Else the LOWEST AI merchant
 *    (+8 ≠ 0) with 0 < +0x37 < 4 and (int16) score > 0 takes it (+13), +15 := 0, due += (clockword & 0xffff) + 0x300,
 *    → +13 < the count.
 *  taken, +15 == 0: the scheduler's +4 := 0, the accept set-up 0x4ebf54(idx), +4 := 1, due += 0x100 → 1.
 *  due ≥ deadline: the taker's stable −1.0 in every town with +0x2c8 & 0xC0 (0x4f9170); a human taker: the chronicle
 *    (code 112, to him: kind, title | home rank << 5, his name bytes +0x1c / +0x1d, the Alderman's name bytes, two
 *    kind bytes), kind 1 also re-offers the route as a new record (due + 1, deadline due + 0xBA00, +13 := the first
 *    town), kind 3 clears his +0xe1; the notice 0x1e and, for the local player, letter 36 (him, 0). Then kind := 5,
 *    due := now + 0x1c00, deadline := due + 1 → 1.
 *  else by kind:
 *   0: the new town (+22) has +0x76c & 0x100 → the success; else due += 0x200.
 *   1: a town index ≥ the town count → 0. Rounds left (+18): due += 0x180; the stock (+20..+23, 2 high bits each in
 *      +19) covers one round of `0x672bf0` (3 / 4 / 1 / 2) → take it, +18--; at 0 a barn (type 0x27) in both towns;
 *      then due ≥ deadline and the stock covers every remaining round → deadline := due + 0x200. No rounds: due +=
 *      0x200 (deadline := due + 1 when passed); both towns hold a type-0x27 building → the success, → 0.
 *   2: +22 == 0: the pirate ship (+16) still status 0x12 with the captain bytes +18 / +20, else +22 := 2; due += 0x400.
 *      +22 == 1 → the success, 0. Else a human taker: the notice 0x1e + letter 36 (local, 1), → 0.
 *   3: +18 == 0 (searching): the fleet slot +16 (< 5, set, fleet +0xe == the site +17) else +18 := 3, due += 0x100.
 *      Each taker ship within distance² < 200 of the site → +18 := 1, his +0xe1 := site, every fleet tops up its
 *      reserve (0x5144a0); otherwise the step min(64, 22 / 12 / 6 / 2 by distance² < 4096 / ≤ 1024 / ≤ 512 / ≤ 256).
 *      +18 == 1 (found): the slot check fails → +18 := 3, due += 1. +20 (the battling ship) moved off the site → 0xffff.
 *      A sailing (status 0xf) taker ship ≠ +20 AT the site → the battle (its convoy or a new one; 0x50e280, join a
 *      battle of the fleet or start one with +20 := the ship), due += 64. Else due += the step (31, & 3 / & 7 or 1 by
 *      distance² < 225 / < 1600 / < 64). +18 == 2 → +0xe1 := 0xff, the success. ≥ 3 → +0xe1 := 0xff, the failure
 *      notice + letter 36 (local, 1) for a human, → 0.
 *   4: town +18's population ≥ +16 u16 → the success; else due += 0x700 capped at deadline − 1.
 *   5: the office redraw (0x6e558c) → 0.
 * The success (FUN_004ec354): the taker's +0x37 += 1 (twice for kind 0; the chronicle's kind byte | 0x80 when it
 * reaches 4); the chronicle (code 111) to all (−2), and for a human to him + the notice 0x1f; the local player gets the
 * letter 31 + kind (kind, the two kind bytes) and the office refresh 0x5e94b0. */
typedef struct {
    uint8_t *const *pool;        /* scheduler +0 (re-read after the seams that can move it) */
    int32_t *lock;               /* scheduler +4 */
    const uint16_t *head;        /* scheduler +8: the record */
} sched_ref_t;
typedef struct {
    uint8_t *const *side;        /* SHIPS+0: 16-byte side records */
    uint8_t *const *ships;       /* SHIPS+4: 0x180-byte ships */
    uint8_t *const *convoys;     /* SHIPS+8: 60-byte convoys */
    uint8_t *const *fleets;      /* SHIPS+0xc: the five pirate-fleet objects (NULL = none) */
    const uint16_t *side_count, *ship_count, *convoy_count;   /* SHIPS+0xf2 / +0xf4 / +0xf6 */
    const uint8_t *sites;        /* 0x6ddbb0: 52-byte sites, i32 x +0, y +4 */
} ships_ref_t;
typedef struct {
    void *ctx;
    int (*offer_valid)(void *ctx, uint16_t idx);                          /* 0x532c50(GAME_WORLD, idx) */
    void (*accept_setup)(void *ctx, uint16_t idx);                        /* 0x4ebf54(sched, idx) */
    uint8_t *(*sched_alloc)(void *ctx, uint32_t due);                     /* 0x4d8cf0(sched, due) */
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);      /* bytes 4, 5, 8..15 over 0x51a850; 0x4d6530 */
    void (*notice)(void *ctx, uint8_t merchant, uint16_t town, uint16_t code);   /* 0x548ca0(m, 0, 0, town, code, m) */
    void (*letter)(void *ctx, uint16_t code, uint16_t a, uint16_t b, int strings); /* strings: 0x6dd77e + 2·n */
    void (*office_refresh)(void *ctx);                                    /* 0x5e94b0([0x6e558c]) when open */
    void (*office_redraw)(void *ctx);                                     /* kind 5: the same rect via the vtable */
    void (*place_barn)(void *ctx, uint8_t *town);                         /* 0x4f9c80(town+0x7a4, ..) + 0x521900 */
    void (*fleet_top_up)(void *ctx, uint8_t *fleet, uint16_t site);       /* 0x5144a0 */
    int (*convoy_ready)(void *ctx, uint16_t convoy);                      /* 0x50a4e0 */
    int (*ship_ready)(void *ctx, uint16_t ship);                          /* 0x505b60 */
    void (*order_unlink)(void *ctx, uint16_t ship);                       /* 0x50d040 */
    uint16_t (*convoy_wrap)(void *ctx, uint16_t ship);                    /* 0x5062f0 */
    void (*convoy_target)(void *ctx, uint16_t convoy, uint8_t site);      /* 0x50e280 */
    int (*fleet_ready)(void *ctx, uint8_t *fleet);                        /* 0x515d00 */
    uint8_t (*battle_find)(void *ctx, uint8_t side, uint8_t owner);       /* 0x6130b0(0x6e55d0, ..): 0xff = none */
    void (*battle_join)(void *ctx, uint8_t battle, uint16_t lead);        /* 0x60234c */
    void (*fleet_deploy)(void *ctx, uint8_t *fleet);                      /* 0x514530 */
    uint8_t (*battle_new)(void *ctx);                                     /* 0x611d80(0x6e55d0) */
    void (*battle_start)(void *ctx, uint8_t battle, uint16_t lead, uint8_t side); /* 0x5fbfe0 */
} mission_env_t;
#define MERCH_SITE         0xe1u    /* u8: the hideout site found (0xff = none) */
#define MERCH_SHIP_HEAD    0x0eu    /* u16: the merchant's ship list (ship +4 links) */
#define TOWN_BUILD_FLAGS   0x76cu   /* u32 */
/* `alderman` / `alderman_town` = GAME_WORLD+0x8d / +0x8e; `local_player` = 0x6dfc14; gw->tick = now, gw->clockword. */
int career_alderman_mission(const sched_ref_t *s, const gameworld_t *gw, const ships_ref_t *sh, uint8_t alderman,
                            uint8_t alderman_town, uint32_t local_player, const mission_env_t *env);

/* FUN_004ebf54 (thiscall the scheduler, u16 idx; retn 4) — the Accept set-up of an Alderman mission. Callers: the
 * mission handler 0x4eafe4 (an AI taker) and the Accept op 0x53b440 (a human; +13 := him first). Only when +15 == 0:
 * +15 := 1, then by kind:
 *  0 found a town: +22 := the town count; 0x531d50(GAME_WORLD, {0, +16 dword, 0, +20, +21, count, 0}) wakes the town;
 *    the new town's founder +0x6f1 := the taker; the scheduler's +4 := 0, alloc(now + 0x100), +4 := 1, the new
 *    record: type 57, +8 = the town.
 *  1 overland route: both towns +0x76c |= 0x8000; deadline := now + ((d >> 1) + d + 20) << 8, d = the days of the
 *    route between the two towns' rows (GAME_WORLD+0x18) in the table 0x672bf8 (either order; else now + 0x26c00);
 *    the chronicle 0x80 to the taker: the Alderman's name (0x5333c0), the towns, the taker, the deadline's day and
 *    month + 12·year − 1.
 *  2 pirate hunt: deadline := (now + 0x1e00) | 0xff.
 *  3 pirate hideout: the same deadline, +20 := 0xffff; the chronicle 110 (+12 / +14 = the site's x / y as u16) and
 *    0x84 (title, home rank, name bytes swapped, the deadline's day, month − 1, year) to the taker.
 *  4 prosperity: deadline := (now + 0x16d00) | 0xff; +16 := (u16)(population + 2000) / 100 · 100. */
typedef struct {
    void *ctx;
    void (*found_town)(void *ctx, uint8_t arg[16]);                      /* 0x531d50(GAME_WORLD, arg); reads arg[14] after */
    uint8_t *(*sched_alloc)(void *ctx, uint32_t due);                    /* 0x4d8cf0(0x6dd73c, due) */
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* as mission_env_t's */
} accept_env_t;
#define TOWN_FOUNDER            0x6f1u  /* u8: the founding merchant of a founded town */
#define SCHED_TYPE_TOWN_FOUNDED 57u
/* `towns` = &GAME_WORLD+0x68 (re-read: the founding reallocates it); `town_rows` = GAME_WORLD+0x18; `sites` = 0x6ddbb0;
 * gw->town_count = the count before a founding. */
void career_accept_setup(const sched_ref_t *s, uint16_t idx, const gameworld_t *gw, uint8_t *const *towns,
                         const uint8_t *town_rows, const uint8_t *sites, uint8_t alderman, uint8_t alderman_town,
                         const accept_env_t *env);

/* FUN_00532c50 (thiscall GAME_WORLD, idx; retn 4; the caller tests al) — is an open Alderman offer still valid?
 * Callers: the handler 0x4eafe4, the op dispatcher 0x535760. 1 when idx ≥ the scheduler count (+0xc), the record is
 * not type 50, or it is taken (+13 ≤ the merchant count). Else by kind: 0 no town on the site's row (+20 vs
 * GAME_WORLD+0x18[town]) and no pirate fleet there (fleet +0xe); 1 town +16 < the town count and neither town's
 * +0x76c has 0x8000; 2 ship +16 exists, status 0x12, its side (+0x42) exists with bytes +2 / +3 == the u16s +18 / +20;
 * 3 fleet slot +16 < 5 holds a fleet at site +17; 4 town +18 exists with population (i32) < (u16 +16) / 2 (signed);
 * other kinds 1. */
int career_offer_valid(uint8_t *const *pool, uint16_t sched_count, uint32_t idx, const gameworld_t *gw,
                       const uint8_t *town_rows, const ships_ref_t *sh);

/* FUN_004f75f0 (thiscall merchant, town; retn 4) — the rank review: the merchant's rank byte +0x39c[town]. Callers:
 * the Diet 0x4dbbd0, 0x4f7bb0, the mayor election 0x528e60, 0x53a810. `self` = the owner byte (+0x2c4) of the office
 * at the merchant's office head +0xc (0 when that index ≥ the office count) — his own index in practice.
 *  self == the Alderman: every town's rank := 7.
 *  self == town +0x6f1 (the mayor): rank := 6; while +0x37 == 0 and (int16) score 0x4f73d0 ≥ 120 (u8 0x6737b8):
 *    +0x37 := 1, the offers 0x5326e0(GAME_WORLD) when 0x6df31c == 0, and for a human the chronicle 109 to self (+5
 *    the Alderman's town; a citizen Alderman: +8 = 4, +9 / +10 his town's name bytes +0x6d4 / +0x6d8 [3 − (a & 3)];
 *    +11 title, +12 / +13 the name bytes +0x1c / +0x1d).
 *  else by the rank r, b = +0x468 bit town, rep = +0x2fc[town] (f32):
 *    0: rep ≥ 7: value +0x46c ≥ 100000 → 1, and for a town ≠ home and a human: +0x24++, the chronicle 0x82 to self
 *       (+5 town, w8 title, w10 home rank, w12 / w14 the name bytes); else the rank letter 1.
 *    1: rep ≥ 12, value ≥ 200000 → 2, else letter 2.  2: b, rep ≥ 20, 300000 → 3 / letter 3.
 *    3: b, rep ≥ 40, 500000 → 4 / letter 4.  4: b, rep ≥ 60, 900000 → 5 / letter 5.  5: nothing.  6: → 5.
 *    7: → b ? 5 : 2.  > 7: nothing.
 *  The rank letter n (FUN_004f7510): town == home, a human, and no kind-95 letter with w10 == n in his letter list
 *  (FUN_004d7ac0: 16-byte records of 0x6dd730 from merchant +0xa, +6 next) → the chronicles 94 then 95 to self (+5
 *  home, w8 self, w10 n, w12 / w14 the name bytes).
 * `letters` / `letters_size` = 0x6dd730's +0 / +6; `offers_gate` = 0x6df31c. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* as mission_env_t's */
    void (*offers)(void *ctx);                                           /* 0x5326e0(GAME_WORLD) */
} rank_env_t;
#define MERCH_OFFICE_HEAD   0x0cu   /* u16 */
#define MERCH_LETTER_HEAD   0x0au   /* u16: the head of his letters in 0x6dd730 */
#define MERCH_REP           0x2fcu  /* f32 [town] */
#define MERCH_RANK_TOWNS    0x468u  /* u32: bit town */
#define OFFICE_OWNER        0x2c4u  /* u8 */
int career_has_rank_letter(const uint8_t *letters, uint16_t letters_size, uint32_t head, uint32_t level);
void career_rank_review(uint8_t *merchant, uint32_t town, const gameworld_t *gw, uint8_t alderman, uint8_t alderman_town,
                        const uint8_t *letters, uint16_t letters_size, uint32_t offers_gate, const rank_env_t *env);

/* FUN_004e09d4 (thiscall the scheduler) — the follow-ups of a passed Hanse Day: scheduler types 35 (boycott), 36
 * (blockade), 52 (the pirate fleet); the dispatcher's cases 0x23 / 0x24 / 0x34. The record is the due-list head; +20
 * the town (the offender; for 52 the Alderman's town), +21 the phase, +22 a convoy. Returns 1 (keep, re-sorted) or 0
 * (free). Every phase first: +20 ≥ the town count → 0.
 *  0: phase 1, due := (due + 0x100) & ~0xff. Per human merchant m: n = his ready-ship score (FUN_004f92b0: his ships
 *     with hull +0x18 > 0, status +0x134 < 4 / 15 / 16, no (town +0x2c8 & 1) << 1 bit in +0xe, and for 36 / 52 fit to
 *     lead (0x519c40); count / 5); n ≤ 1 → n entries (m, n) (0 drops him), else when his +0x478 > 10 two entries (m, n)
 *     and (m, +0x478 >> 1), else none. Entries 1.. are bubble-sorted by value descending (entry 0 never moves: the
 *     passes stop at pair (i, i+1)); the first 2 (35) or 8 → +8.., the rest 0xff. The chronicle 72 (+5 the Alderman's
 *     town, +11 = 2 for 52 else type − 35, +12 town; 52: +14 / +15 = the side bytes +2 / +3 of the first pirate-fleet
 *     ship that has a side record) to every human, +8 his home rank, +9 / +10 his name bytes, +13 his slots; a
 *     boycott keeps only his first slot (the others := 0xff).
 *  1: not 52 → town +0x2c8 |= 0x400. 36 → the notice 0x2a (the local player, or every human in a multiplayer game
 *     0x6dfc18) + the letter 23 (town). +22 := the convoy 0x50ac40(town, idx, type ≠ 35, type == 52); phase 2, due +=
 *     0x900.
 *  2: the chronicle 76 per slot +8+j (< the merchant count; his later duplicate slots := 0xff and +13 counts them):
 *     each slot costs the merchant FUN_004f8ca0(0xff) (3.0 off +0x120[town] in every Hanse town, +0x22 −= 60, +0x1e
 *     −− when set). Every slot := 0xff. 52: dword +8 := 0, +14 := 0, +12 / +13 = the fleet's side bytes (as phase
 *     0), phase 7, due += 1. 36: town +0x2c8 |= 0x200, phase 4, due += 0xa00. 35: phase 3, due += 0x40, +16 := now +
 *     0xa00.
 *  3 (35): town +0x2c8 |= 0x400; every human's first ship (his list +0xe) in the town (+0x39) with status 3 → the op
 *     {0x81, m, 1, 0x100, town} (0x54aa70, when 0x6df31c == 0). due += 0x45, rounded up to the next day when any.
 *     due > +16 and phase ≠ 6 → phase 6, +16 := due + 0x1c00.
 *  4 (36): town +0x304 (int16) ≥ −20 → due += 0x100. Else town +0x6f0 := 0xff, phase 5, due += 1.
 *  5: the convoy +22 not in the convoy list (+0xec walk) → due += 32 (still at sea). Else the chronicle 92 to every
 *     human (+12 u16 town | 0x100 when +0x2c8 & 0x200, w8 / w10 his name bytes, w14 his ships in the convoy); town
 *     +0x2c8 &= ~0x600; each ship of the convoy (+0xa list) → the port list (+0xe8), status 0, +0x3c |= 0x60 | 0x20,
 *     +0x138 := 0x20 → 0.
 *  6 (35): +16 ≥ due and town +0x304 ≥ −10 → as 3. Else town +0x6f0 := 0xff, phase 5, due += 5.
 *  7 (52): the convoy's +0x12 ≠ 11 → 11, +0x18 |= 0x20, +0x16 := 0, w = +0xc >> 1 (else +0x16++, ≥ 64 → phase 8, w
 *     = 1); each member: +0x138 := +0x16, a new status → +0x3c |= 0xa0, +0x134 := it, +0x30 := w. due += 1.
 *  8 (52): convoy +0x1e := +0x1c, +0x1c u16 := 0xff, +0x16 := 0, +0x12 := 22, +0x18 |= 0x20; the lead (+0x10) at the
 *     town's site (0x6ddbb0[row]) x / y << 16, +0x30 := 0; the order splice (lead, +0xea); each member takes the
 *     lead's +0x1c / +0x20 / +0x30, status 22, +0x39 := 0xff, +0x138 := 0, +0x3c |= 0x20a8; lead +0x3a := 0xffff;
 *     phase 9, +16 := due + 0x1f00 + 75·+22, then as 9.
 *  9 (52): +16 < now → phase 10, due += 1. The convoy status 20 → due += 64. Not in the convoy list → phase 10, due
 *     += 1. The lead's target +0x3a: a ship ≠ status 18 or out of convoy → none; none and now < +16 → the first
 *     pirate-fleet ship (fleets 0..4, list +4) that is its convoy's lead with company (+0xa / +0xc). A target: sail
 *     the lead (0x5172a0, 0xff) at its position (+0x1e / +0x22, or its path point (now & 7) when +0x24's count is
 *     above it); due += clamp(dx + 1, ≤ 107) when dx = target x − lead x > 0, else min(1 − dx, 70). None: sail
 *     home (town) and due += 32.
 * 10 (52): not in the convoy list → due += 64. Convoy status ≠ 22 → 0. The lead's target := none, sail home; d =
 *     (|site x − lead x| + |site y − lead y|) >> 1: > 70 → due += 70; > 10 → due += d − 7. Else the report (8-byte
 *     object, 0x4f3980 / 0x4f3ad0(0xff, 0xff, 0, 0)) to every human (0x4f3af0: +12 / +13 / +14), freed; the convoy
 *     +0x12 := 15, +0x18 |= 0x20, members in status 22 → 15 (+0x3c |= 0x20) → 0.
 * A convoy index ≥ the convoy count in 7..10 → 0 (freeing a report object left in +8). */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* as mission_env_t's */
    void (*notice)(void *ctx, uint16_t merchant, int32_t flag, uint8_t town);   /* 0x548ca0(m, flag, 0, town, 0x2a, town) */
    void (*letter)(void *ctx, uint8_t town);                             /* 0x469380 + 0x469af0(23, town, 0) */
    uint16_t (*convoy_build)(void *ctx, uint8_t town, uint16_t idx, int not_boycott, int pirate); /* 0x50ac40 */
    int (*ship_fit)(void *ctx, uint16_t ship);                           /* 0x519c40 */
    void (*op_submit)(void *ctx, const uint32_t op[5]);                  /* 0x54aa70(0x6df2f0, op) */
    void (*ship_sail)(void *ctx, uint16_t ship, uint32_t dest, int16_t x, int16_t y, uint16_t lead); /* 0x5172a0 */
    void (*order_splice)(void *ctx, uint16_t ship, uint16_t after);      /* 0x50ce50 */
    uint32_t (*report_new)(void *ctx);                                   /* new(8), 0x4f3980, 0x4f3ad0 */
    void (*report_send)(void *ctx, uint32_t obj, uint8_t merchant, uint8_t a, uint8_t b, uint8_t c); /* 0x4f3af0 */
    void (*report_free)(void *ctx, uint32_t obj);                        /* 0x4f39a0 + delete */
} followup_env_t;
#define SCHED_TYPE_BOYCOTT      35u
#define SCHED_TYPE_BLOCKADE     36u
#define SCHED_TYPE_PIRATE_FLEET 52u
#define MERCH_STANDING          0x120u  /* f32 [town][3] */
#define MERCH_FLEET_SIZE        0x478u  /* u16 */
#define TOWN_MOOD               0x304u  /* i16 */
/* `lists` = SHIPS+0xe8 (u16: the port list, the sea list (the splice anchor), the convoy list); `town_rows` =
 * GAME_WORLD+0x18; gw->tick = now; `multiplayer` = 0x6dfc18; `ops_gate` = 0x6df31c; `local_player` = 0x6dfc14. */
int career_hanse_followup(uint8_t *rec, uint16_t idx, const gameworld_t *gw, const ships_ref_t *sh, uint16_t *lists,
                          const uint8_t *town_rows, uint8_t alderman_town, uint32_t local_player, uint32_t multiplayer,
                          uint32_t ops_gate, const followup_env_t *env);

/* FUN_004d9fc0 (thiscall the scheduler, &due, town; retn 8) — a free day for a Hanse Day / council meeting: due's low
 * byte := 0, lo / hi = due ∓ 0x100 (unsigned, fixed at entry); walking the due list from the head, a Diet (type 32),
 * a Hanse Day (33) with +8 == town or a meeting (46) with +12 == town whose due d is in [lo, hi] (unsigned) sets due
 * := (d & ~0xff) + 0x200; any other type with d > hi ends the walk (33 / 46 of another town never end it). Returns
 * the new due (retail writes it through the pointer; eax is junk). */
uint32_t career_sched_slot(const uint8_t *pool, uint16_t head, uint16_t size, uint32_t due, uint32_t town);

/* FUN_004ea594 (thiscall the scheduler) — a town event (scheduler type 48), the dispatcher's case 0x30; the record is
 * the due-list head. Returns 1 (keep, re-sorted) or 0 (free). Record: +8 the event tick (0 → 0: a Hanse Day was
 * called on it), +12 the advice (0 pirate fleet .. 6 no action), +18 the offender, +19 the kind, +20 / +21 per kind.
 * A human Alderman (< the merchant count, +8 u16 == 0):
 *   due < +8 + 0xa00: due := +8 + 0xa00; the chronicle 119 (+5 = the Alderman's town, +8 = offender, +9 = kind, +14
 *     = 0; by kind: 0 → +10 = +20; 2 → +20 %= 5, an empty pirate-fleet slot moves +20 to the first live one (0..4),
 *     +10 = 25 when it is live, else +10 from 0x515ae0(NULL, ..) (retail calls it on a NULL fleet); 5 / 6 → +10 / +11
 *     = +20 / +21, +12 / +13 = the Alderman's name bytes +0x1c / +0x1d, to the Alderman only and no notice; 7 → the
 *     same bytes, to all) to all (−1) and the notice 0x548ca0(Alderman, 0, 0, town, 0x21, offender) → 1.
 *   due < +8 + 0x1400: unless advice 6 or kind 5 / 6, the chronicle 119 (+14 = 1) to the Alderman; due := +8 +
 *     0x1500, low byte 0 → 1.
 *   else: unless advice 6 or kind 5 / 6, the chronicle 119 (+14 = 2) to the Alderman and his standing (+0x120 +
 *     12·town, f32) −1.5 in every town with +0x2c8 & 0xC0 (FUN_004f91c0, inline) → 0.
 * An AI or citizen Alderman: kind ≥ 5 → 0. due < +8 + 0x100: the chronicle 119 (+8 / +9 as above, +10 = +20 for kind
 *   0, from 0x515ae0(fleet[+20], ..) for kind 2) to all, due := +8 + 0x100 → 1. Else the Alderman calls the Hanse
 *   Day: a type-33 record (scheduler +4 := 0 around the allocation) due career_sched_slot(now + 0xa00, town): +8 the
 *   Alderman's town, +9 = advice ? offender : 0xff, +10 kind, +11 advice, +12 / +13 = +20 / +21, +14 measure =
 *   advice, +15..+22 := 0; the chronicle 120 to all (+13 title / +14 / +15 name bytes of the Alderman — a citizen's
 *   from his town's placeholder slot (~town+0x6f1) & 3: +0x6e0 / +0x6d4 / +0x6d8 —, +8 / +9 the day / month of the
 *   new due (0x5311d0), +10 = +9, +11 = (+14 << 4) + kind, +12 = +12 when kind 0) → 0. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* as mission_env_t's */
    void (*notice)(void *ctx, uint8_t merchant, uint16_t town, uint16_t code, uint16_t arg); /* 0x548ca0(m, 0, 0, town, code, arg) */
    void (*fleet_where)(void *ctx, uint8_t *fleet, uint8_t *a, uint8_t *b);   /* 0x515ae0 (thiscall fleet, &a, &b) */
    uint8_t *(*sched_alloc)(void *ctx, uint32_t due);                    /* 0x4d8cf0(sched, due) */
} town_event_env_t;
#define SCHED_TYPE_TOWN_EVENT 48u
/* `fleets` = 0x6dd7ac (the five pirate-fleet objects); `size` = scheduler +0xc; gw->tick = now. */
int career_town_event(const sched_ref_t *s, uint16_t size, const gameworld_t *gw, uint8_t alderman,
                      uint8_t alderman_town, uint8_t *const *fleets, const town_event_env_t *env);

/* FUN_004eab94 (thiscall the scheduler) — the extra tax on rich merchants (scheduler type 49, written by a passed
 * council motion), the dispatcher's case 0x31 (the record is freed after). Record: +8 the tax T, +12 the town.
 * Nothing when the town ≥ the town count or it has no office (town +0x784 → office +0x2ca list). Else the town's
 * ledger cat 2 += T (0x529f90); W = Σ (office +0x2d2 + +0x2d4 + 1), n offices; each office's owner (+0x2c4) pays
 * x = (T >> 1) / n + (T >> 1)·w / W (u32: the product truncates): merchant +0x4bc += x; money (+0, i32) > 0 pays up
 * to x (money > x → money −= x; else x −= money, money := 0); a rest becomes forced loans: type-1 records due now +
 * 0x700 (scheduler +4 := 0 around each allocation), +8 = min(rest, 250,000), +12 = now & ~0xff, +16 0xff, +17 owner,
 * +20 = town +0x2c0, +18 / +19 / +21..+23 = 0 — the chronicle's +8 then carries x | 0x80000000. The chronicle 108
 * (+5 town, +8 x, +12 T) to the owner. An owner from elsewhere (home +0x19 ≠ the town) who is not the town's mayor
 * (+0x6f1) while the town has +0x76c & 0x100 marks the tax; marked and the town not Hanse (+0x2c8 & 0x40 clear) → a
 * type-48 event due now + 0x100: +8 now, +18 = town +0x2c0, +19 kind 1, +20 0xff, +21 0, +12 the advice = T / 50,000
 * < 5 ? 5 − that : 1; the advisor = the first Hanse town whose mayor is no human: +13 / +14 name bytes, +15 that town,
 * +16 title, +17 rank (a citizen: the placeholder slot k = (~mayor) & 3: +0x6d4 / +0x6d8 / +0x6e0 / +0x6e4 [k]; an AI
 * merchant: +0x1c / +0x1d, 0x4f9430, +0x39c[home]); none → those stay as allocated. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* as mission_env_t's */
    void (*ledger)(void *ctx, uint8_t *town, uint32_t amount, uint32_t cat);   /* 0x529f90 */
    uint8_t *(*sched_alloc)(void *ctx, uint32_t due);                    /* 0x4d8cf0(sched, due) */
} extra_tax_env_t;
#define SCHED_TYPE_EXTRA_TAX 49u
void career_extra_tax(const sched_ref_t *s, const gameworld_t *gw, const extra_tax_env_t *env);

/* FUN_004e5b84 (thiscall the scheduler, rec) — a trial (scheduler type 5: a merchant caught at a crime), the
 * dispatcher's case 5; rec = the due-list head. Returns 1 (keep, re-sorted) or 0 (free). Record: +8 the accused
 * merchant, +9 the town of the crime, +10 a second merchant (crime 3), +11 the court town, +16 the crime (0..15),
 * +17 the stage, +18 / +20 u16 two rolls, +22 u16 an amount. Nothing (→ 0) unless +11 and +9 < the town count and +8 <
 * the merchant count.
 *  +17 == 0: +17 := 1; the chronicle 25 (10 for crimes 5..8) by crime (name bytes +0x1c / +0x1d of the accused, the
 *    crime, +9, +11, +22; crime 3 also the name of +10 — or of merchant +9 when +10 ≥ the count) to the accused when
 *    human, + the notice 0x548ca0(m, 1, 0, +11, 0x1b, +11); +18 / +20 := rand(), rand() — in a network game
 *    (0x6df2f0 & 0xc) both 0xffff and the op 128 {idx, rand, rand} unless ops_gate; due += ((due & 7) + 8) << 8,
 *    low byte |= 0x80. Crimes > 15 → 0. → 1.
 *  else: the seats of town +11 (+0x6dc[0..3]) held by the accused := 0xff, counting; unless that made 2, town +9's
 *    too. Acquitted (count ≥ 2, or 1 with +18 ≤ 20,000): the chronicle 74 to a human accused → 0. Convicted: the
 *    term t by crime (+20 % 11 + 10, % 21 + 30, % 7 + 2, % 21 + 60, (+20 & 7) + 10 for 15 which sets +17 := 3), the
 *    standing hit (FUN_004f8f10 inline: −2 / −4 / −1 / −6 / −8 by crime at +0x120 + 12·town) in up to two towns;
 *    fine F = 500·(max(value +0x46c, 5000)·t / 500,000 + 1) (i64 math), ≤ 32,750,000. +17 == 1 and the accused's
 *    home has +0x2c8 & 0x20000: good k = (flags >> 18) & 31, his office in the court town (0x5308a0) pays x =
 *    ftol(f32(F) / base_price[k]) rounded down to the unit (200 barrel / 2000) from its stock +4 + 4k when it can:
 *    +17 := 2, F := x / unit. A human accused gets the chronicle 75 + the notice 0x1c. Then +17 == 1 → the record
 *    becomes a type-1 debt (due += 0x1400, +8 F & 0x7fffffff, +12 now & ~0xff, +16 0xff, +17 accused, +20 court town,
 *    the rest 0) → 1; +17 == 3 → jail: the accused +0x608 |= 1 << +9, type 55, +8 dword = +9, +12 dword = +8, due +=
 *    0x700·t → 1; else → 0. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* as mission_env_t's */
    void (*notice)(void *ctx, uint8_t merchant, int32_t flag, uint16_t town, uint16_t code, uint16_t arg); /* 0x548ca0(m, flag, 0, town, code, arg) */
    void (*op_submit)(void *ctx, const uint32_t op[5]);                  /* 0x54aa70(0x6df2f0, op) */
    int32_t (*rand)(void *ctx);                                          /* the CRT's _rand 0x639c03 */
    uint8_t *(*office)(void *ctx, uint16_t merchant, uint16_t town);     /* 0x5308a0(GAME_WORLD, merchant, town, 0) */
} trial_env_t;
#define SCHED_TYPE_TRIAL 5u
#define SCHED_TYPE_JAIL  55u
#define MERCH_VALUE      0x46cu  /* i32: the company value */
#define MERCH_JAILED     0x608u  /* u32: bit n = jailed in town n */
/* `net` = dword 0x6df2f0 (the network-game bits), `ops_gate` = 0x6df31c, `idx` = the record's index (scheduler +8). */
int career_trial(uint8_t *rec, uint16_t idx, const gameworld_t *gw, uint32_t net, uint32_t ops_gate, const trial_env_t *env);

/* FUN_004db4e0 (thiscall the scheduler, rec) — a loan / debt (scheduler type 1), the dispatcher's case 1. Returns 1
 * (keep: due += 0xa00, ten days) or 0 (free). Record: +8 the amount, +12 dword the date, +16 the lender (≥ the
 * merchant count = the town / nobody), +17 the borrower (≥ the count = a citizen: our loan to him), +18 a reminder
 * flag, +19, +20 the town, +21 / +23 the letter bytes. +8 == 0, or both +16 and +17 0xff → 0.
 *  +18 ≠ 0: a merchant borrower — the chronicle 18 to him when human (+5 town, +8 u16 amount, +10 year / +12 month /
 *    +14 day of +12 via 0x5311d0); +18 := 0 → 1. A citizen borrower, the lender L = +16: +12's byte 0 (repaid) → the
 *    chronicle 38 (same layout) to L when human, L's money += +8 → 0; else an AI L → +18 := 0 → 1; a human L → the
 *    chronicle 121 (+8 amount, +10 the record index, +12 = +21 | ((+8 >> 10) & 0xc0), +13 = +23, +14 / +15 L's name
 *    bytes) → +18 := 0 → 1.
 *  +18 == 0, a merchant borrower B (else → 0): +19 := 0; the collection (FUN_004f6570, inline) in town +20, then in his
 *    home when that differs and 10·rest > 9·+8: money first (all of it when it covers the rest; a partial payment shows
 *    only the money's LOW WORD in the chronicle), else his office in the town (0x5308a0) — every good 23..0 with stock
 *    sold to the town (0x52e1d0 at the stock's size, the stock moved into the town's) while a rest remains; an
 *    overpayment is refunded to his money; else the cargo of his first ship docked there (+0x39 == town, status
 *    +0x134 < 12) whose seizure keeps the total < 65,000 (unsigned), the ship redrawn (0x517770 4, 0x5182b0). The
 *    chronicle 19 (+5 town, +8 the ship's +0x15e, +10 the source 0 money / 1 office / 2 ship, +11 paid in full, +12
 *    dword the sum) to B — the money and ship cases always, office / nothing-but-money only when B is human, with the
 *    notice 0x15 (flag 0 office / 1 nothing seized). Then a lender merchant gets +8 and gives back the rest (rest ≤ 0
 *    → 0); a town lender with an AI borrower → 0. A rest > 0 → +8 := rest → 1; else → 0. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* as mission_env_t's */
    void (*notice)(void *ctx, uint8_t merchant, int32_t flag, uint16_t town, uint16_t code, uint16_t arg); /* as trial_env_t's */
    uint8_t *(*office)(void *ctx, uint16_t merchant, uint16_t town);     /* 0x5308a0(GAME_WORLD, merchant, town, 0) */
    int32_t (*price_sell)(void *ctx, uint32_t good, uint32_t town, int32_t amount); /* 0x52e1d0([0x6de3d8], ..) */
    void (*ship_seized)(void *ctx, uint8_t *ship);                       /* 0x517770(ship, 4) + 0x5182b0(ship) */
} debt_env_t;
#define SCHED_TYPE_DEBT 1u
/* `ships` = SHIPS+4 (the 0x180-byte records), `ship_count` = SHIPS+0xf4; `idx` = the record's index. */
int career_debt(uint8_t *rec, uint16_t idx, const gameworld_t *gw, uint8_t *ships, uint16_t ship_count, const debt_env_t *env);

/* FUN_004db330 (stdcall rec; retn 4) — immigrants (scheduler type 0), the dispatcher's case 0. Returns 1 (keep) or 0
 * (free). Record: +8 the next due, +12 the number of people, +16 the town. +16 < the town count: town +0x996 u16
 * (arrivals) += 1, town +0x1c += +12. ops_gate → 0. Then +12 := 40·Σ town +0x328 − Σ town +0x1c (i32 sums; 0 when not
 * positive), +8 := due + 0xa00 + (rand & 0x3ff), and +16 := one of the 4 towns whose site (0x6ddbb0[row]) is nearest
 * the point (0, 1500) — d = x² + (1500 − y)² (u32), towns walked from the last, a strict-less insertion — picked by rand
 * & 3 (4 slots start as town 0 at distance 0xffffffff). A network game (net & 0xc): the op 131 {+8, +12, +16} → 0;
 * else due := +8 → 1. */
typedef struct {
    void *ctx;
    int32_t (*rand)(void *ctx);                                          /* the CRT's _rand 0x639c03 */
    void (*op_submit)(void *ctx, const uint32_t op[5]);                  /* 0x54aa70(0x6df2f0, op) */
} immigrants_env_t;
#define SCHED_TYPE_IMMIGRANTS 0u
/* `town_rows` = GAME_WORLD+0x18 (the town → site row bytes), `sites` = 0x6ddbb0 (52-byte entries: i32 x +0, y +4). */
int career_immigrants(uint8_t *rec, const gameworld_t *gw, const uint8_t *town_rows, const uint8_t *sites, uint32_t net,
                      uint32_t ops_gate, const immigrants_env_t *env);

/* FUN_004dbb00 (thiscall the scheduler) — a town's yearly mayor election (scheduler type 2, the dispatcher's case 2;
 * the record is always re-sorted). Record: +8 u16 the election's day of the year, +14 the town, +15 / +16 the day /
 * month. +8 ≥ 365 → +8 := (due >> 8) % 365 and +15 / +16 from the calendar (0x5311d0). Then by today's day of the year
 * (GAME_WORLD+4, u16) vs +8: earlier → this year; equal → the election 0x528e60(town +14) runs (scheduler +4 := 0
 * around it) and next year; later → next year. due := ((+8 + 365·year) << 8) | 0xfa, year = GAME_WORLD+2 (u16). */
typedef struct {
    void *ctx;
    void (*election)(void *ctx, uint8_t *town);                          /* 0x528e60 (thiscall town) */
} election_env_t;
#define SCHED_TYPE_ELECTION 2u
void career_election_sched(const sched_ref_t *s, uint16_t day_of_year, uint16_t year, const gameworld_t *gw,
                           const election_env_t *env);

/* FUN_004dfc94 (thiscall the scheduler, u16 idx) — an AI merchant's turn (scheduler type 4; the dispatcher holds
 * scheduler +4 at 0 around it). Record +8 u16 the merchant: ≥ the count → 0. An AI merchant (+8 u16 ≠ 0): flag 8 →
 * 0x4f42b0(m); due += 0x4f4940(m, day of the year, idx) (the AI's own think). A human: due += 0x1f00. due ≤ now →
 * now + 1. → 1. */
typedef struct {
    void *ctx;
    void (*prepare)(void *ctx, uint8_t *merchant);                       /* 0x4f42b0 (thiscall merchant) */
    int32_t (*think)(void *ctx, uint8_t *merchant, uint16_t day, uint16_t idx); /* 0x4f4940 (thiscall merchant, day, idx) */
} ai_turn_env_t;
#define SCHED_TYPE_AI_TURN 4u
int career_ai_turn(uint8_t *const *pool, uint16_t idx, uint16_t day_of_year, const gameworld_t *gw, const ai_turn_env_t *env);

/* FUN_004e37f4 (stdcall rec) — an AI merchant's repeated offer in its towns (scheduler type 11). Record: +8 u16 the
 * merchant, +10 a byte for the try, +12 dword a town mask, +16 i16 the tries left, +18 u16 the period. The merchant
 * < the count with money ≥ 33,000: due += +18 + 1; from his home town round the towns once, each town in the mask
 * gets 0x52a360(town, merchant, +10, 0) — a success → 0. None: +16 −= 1, → 1 while it was > 0, else 0. Poorer or
 * no merchant → 0. */
typedef struct {
    void *ctx;
    int (*try_town)(void *ctx, uint8_t *town, uint8_t merchant, uint8_t arg); /* 0x52a360 (thiscall town, m, arg, 0): al */
} ai_offer_env_t;
#define SCHED_TYPE_AI_OFFER 11u
int career_ai_offer(uint8_t *rec, const gameworld_t *gw, const ai_offer_env_t *env);

/* FUN_004e7bb4 (stdcall rec) — a reminder notice to a human merchant (scheduler type 20; the dispatcher keeps the
 * record only in a network game). Record: +8 dword the last time, +12 u16 the merchant: > the count (sic: >) or an AI
 * → 0. +8 + 0x100 < due: the notice 0x548ca0(m, −1, 0, home, 2, 0), +8 := due, due += 0x100 (+ rand & 0xf when its
 * low byte < 0xf0); else due := +8 + 0x100 + (rand & 0xf). → 1. */
typedef struct {
    void *ctx;
    void (*notice)(void *ctx, uint8_t merchant, int32_t flag, uint16_t town, uint16_t code, uint16_t arg); /* as trial_env_t's */
    int32_t (*rand)(void *ctx);
} reminder_env_t;
#define SCHED_TYPE_REMINDER 20u
int career_reminder(uint8_t *rec, const gameworld_t *gw, const reminder_env_t *env);

/* FUN_004dda40 (thiscall the scheduler) — the 10-day world tick (scheduler type 3; the dispatcher adds 2560 ticks
 * after and re-sorts). n = the merchant count (GAME_WORLD+0xa), today = the day of the year (GAME_WORLD+4, u16):
 * n ≠ 0 → the chronicle trim 0x4d6780(today % n); the record's +8 counter := +1, wrapping 3 → 0; 0x504970(SHIPS);
 * 0x4dcea0(sched). Unless ops_gate, and only while n > the town count: not the one-player flag (GAME_WORLD+0x8a ≠ 1)
 * → 0x4dc800, 0x4dc6b0, 0x4dcd90 (sched) and 0x5316e0 (GAME_WORLD); counter 0 → 0x4dca90, 1 → 0x4dcbf0 (sched);
 * today < 10 → 0x4dd400 (sched). A network game: the flag ≠ 0 → stop, else the op 184. Flag 0: 0x4dd530, 0x4dd790
 * (sched), then the child lottery: m = rand() % n, tries k = rand() & 7 .. < 10, each 0x4f69b0(merchant m, m) — a
 * child ends it — m := (m + 1) % n. */
typedef struct {
    void *ctx;
    void (*call)(void *ctx, uint32_t va, uint32_t arg);     /* one of the step functions above, by VA (arg: 0x4d6780 only) */
    int (*child)(void *ctx, uint8_t *merchant, uint8_t m);  /* 0x4f69b0 (thiscall merchant, m): al */
    int32_t (*rand)(void *ctx);
    void (*op_submit)(void *ctx, const uint32_t op[5]);
} world10_env_t;
#define SCHED_TYPE_WORLD10 3u
void career_world_tick10(uint8_t *const *pool, uint16_t head, uint16_t day_of_year, uint8_t solo_flag, const gameworld_t *gw,
                         uint32_t net, uint32_t ops_gate, const world10_env_t *env);

/* FUN_004e23a4 (stdcall rec; retn 4) — a feast (scheduler type 7; the dispatcher frees the record after). Record: +8
 * dword the host merchant, +12 dword the town, +16 dword the invitation flag (u16 into the chronicle). No office of the
 * host in the town (0x5308a0) → nothing. An AI host: town +0x2d0 := now. A human: pct = clamp(rep + 39, 0, 99) (rep =
 * (int16) 0x4f9580(m, town)), guests = pct·population (+0x2d4) / 100; served = the goods g 0..7 with a per-guest need
 * byte_6734E8[g] = {3,2,2,2,0,1,0,2} ≠ 0 and need·guests ≤ the office stock +4 + 4g (signed); s = clamp(pct·served /
 * 6, 2, 99), eaten = max(5, population·s / 100) → 0x5004c0(office, eaten); served > 1 → town +0x2d0 := now; the
 * reputation 0x4f8eb0(m, town, served >> 1); the chronicle 36 (+5 town, +8 = +16, +10 eaten, +12 served >> 1) to the
 * host; served ≥ 2 and +16 ≠ 0 → the notice 0x548ca0(m, 0, 0, town, 0x1a, 0) and, for the local player or in a
 * network game, the letter 9 (town, m). */
typedef struct {
    void *ctx;
    uint8_t *(*office)(void *ctx, uint16_t merchant, uint16_t town);     /* 0x5308a0 */
    int16_t (*rep)(void *ctx, uint8_t *merchant, uint32_t town);         /* 0x4f9580 (thiscall merchant, town): ax */
    void (*eat)(void *ctx, uint8_t *office, uint16_t amount);            /* 0x5004c0 (thiscall office, amount) */
    void (*rep_gain)(void *ctx, uint8_t *merchant, uint32_t town, uint32_t n); /* 0x4f8eb0 (thiscall merchant, town, n) */
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);
    void (*notice)(void *ctx, uint8_t merchant, int32_t flag, uint16_t town, uint16_t code, uint16_t arg);
    void (*letter)(void *ctx, uint16_t town, uint16_t merchant);         /* 0x469380 + 0x469af0(9, town, m) */
} feast_env_t;
#define SCHED_TYPE_FEAST 7u
void career_feast(uint8_t *rec, const gameworld_t *gw, uint32_t local_player, uint32_t multiplayer, const feast_env_t *env);

/* FUN_004e7a14 (stdcall rec; retn 4) — a pending agreement between two merchants (scheduler type 19). Record: +8
 * dword the key, +16 dword merchant A, +20 dword merchant B. Finds A's chronicle entry of kind 30 and B's of kind 31
 * (each merchant's list from its +10 u16 through the 16-byte pool 0x6dd730 / count 0x6dd736: +4 kind, +6 next, +8 key,
 * +12 A, +14 B) and the agreement in the list [0x6de584] (0x534090(list, key, A, B), al; none when the list is NULL).
 * All three → due += 64 → 1. Else the entries found are removed (0x4d6a50(A, e30), (B, e31)), the agreement too
 * (0x5340d0(&0x6de584, key, A, B)) → 0. */
typedef struct {
    void *ctx;
    void (*entry_remove)(void *ctx, uint32_t merchant, uint32_t entry);          /* 0x4d6a50(0x6dd730, m, e) */
    int (*deal_find)(void *ctx, uint32_t key, uint32_t a, uint32_t b);           /* 0x534090([0x6de584], ..): al */
    void (*deal_remove)(void *ctx, uint32_t key, uint32_t a, uint32_t b);        /* 0x5340d0(&0x6de584, ..) */
} agreement_env_t;
#define SCHED_TYPE_AGREEMENT 19u
int career_agreement(uint8_t *rec, const gameworld_t *gw, const uint8_t *chron, uint16_t chron_count, uint32_t deal_list,
                     const agreement_env_t *env);

/* FUN_004e2bc4 (thiscall the scheduler) — an AI bidder at an auction (scheduler type 45). Record: +8 dword the
 * bidder's limit, +12 u16 the auction record (type 10 or 54), +14 u16 the item, +16 the bidder, +17 the auction's
 * key. → 0 (free) unless the auction is that record (type 10 / 54, +21 == our +17, not yet due, its phase +20 ≤ 7)
 * and the bidder < the merchant count. Phase ≤ 3: due := the auction's due + 1. Another item (+8 u16 ≠ ours): due +=
 * 3. Else the next bid +14 + +16 (u16s) above the limit (signed) → 0; the auction's high bidder (+23) is someone else
 * and the phase ≠ 7 → it takes the bid: +14 := the bid, +23 := us, phase 4, +18 := 0; due += 1 → 1. */
#define SCHED_TYPE_AI_BID 45u
int career_ai_bid(uint8_t *pool, uint16_t head, uint16_t size, const gameworld_t *gw);

/* FUN_004e4984 (thiscall the scheduler, rec; retn 4) — the daily weather / season step (scheduler type 13; the dispatcher
 * re-sorts it). d = the day of the year (GAME_WORLD+4, u16): 0x3b ≤ d < 0x14d → 0x4f34a4, else 0x4e45c4; d % 4 == 0 →
 * 0x4f3354; unless ops_gate: 0x5a ≤ d < 0x14e → 0x4e3f44 on d % 3 == 0, else 0x4e43e4 on (d + 2) % 3 == 0; then
 * 0x4f3264 (all thiscall the scheduler). due += 0x100, +8 += 1. */
typedef struct {
    void *ctx;
    void (*call)(void *ctx, uint32_t va);                    /* a step, thiscall the scheduler */
} daily13_env_t;
#define SCHED_TYPE_DAILY13 13u
void career_daily13(uint8_t *rec, uint16_t day_of_year, uint32_t ops_gate, const daily13_env_t *env);

/* FUN_004e2144 (no args) — the shipyards' monthly experience (scheduler type 6; the dispatcher adds 0x700 after). Per
 * town: w = Σ ship +0x10 over the yard's list (+0x81c, ship +6 links); a = +0x814 (then 0); +0x810 += a; the average
 * +0x818 (f32) := f32(w / 2000 + a / 19,600) / 26 + +0x818 · 0.96153843 (fild, fstp m32, fdiv m32, fmul m32, fstp m32);
 * each of the 4 levels +0x824[k] (i8) rises by one while +0x810 > 2,800 · word_673818[4k + level + 1] (unsigned, level
 * + 1 < 4); the yard's first level-3 step from −1 (k == 3) posts the chronicle 0x81 (+5 the town) to all when the
 * town's +0x2c8 == 0 and +0x76c & 0x20000. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);
} yards_env_t;
#define SCHED_TYPE_YARDS 6u
void career_yards_monthly(const gameworld_t *gw, const uint8_t *ships, uint16_t ship_count, const yards_env_t *env);

/* FUN_004e2634 (stdcall rec; retn 4) — the pirate spawner (scheduler type 8; the dispatcher re-sorts it). Record:
 * +8 / +12 a town cursor and its step, +16 / +20 another cursor and step. Per town (flags[40], 0xff past the count):
 * bit 0 = 0x5269a0(town, (int16) merchant count) < the side count (SHIPS+0xf2) — counted as i; bit 1 = the side count
 * ≥ 0x5261d0(town) — counted as k. k < 3: step +20 := (+20 + 3) % 23 + 1, the cursor +16 := (+16 + step) % 37 until a
 * town without bit 1 (≤ 40 tries) → 0x526a50(town, 1). i < 8: the ships (FUN_00509930 inline: per owner class h = AI
 * (merchant +8 ≠ 0), all ships with status +0x134 ≠ 17 → n[h], those with +0x42 < the side count → c[h]); i >
 * n[1]/5 + ((n[0] + 1) >> 1) − c[1] − c[0] (signed) and i > 1 → due += 0x400; else the cursor +8 := +8 % the town
 * count, its step +12 := (+12 + 3) % 29 (0 → 3, 20 → 2), +8 := (+8 + step) % 37 until a town without bit 0 (no bound,
 * as retail) → 0x526a50(town, 0), due += 0x200. i ≥ 8: due += 0x700. */
typedef struct {
    void *ctx;
    uint16_t (*captain_a)(void *ctx, uint8_t *town, int16_t count);      /* 0x5269a0 (thiscall town, count) */
    uint16_t (*captain_b)(void *ctx, uint8_t *town);                     /* 0x5261d0 (thiscall town) */
    void (*spawn)(void *ctx, uint8_t *town, int kind);                   /* 0x526a50 (thiscall town, kind) */
} pirates_env_t;
#define SCHED_TYPE_PIRATES 8u
void career_pirate_spawn(uint8_t *rec, const gameworld_t *gw, const ships_ref_t *sh, const pirates_env_t *env);

/* FUN_004dea20 (thiscall the scheduler) — the pacing record's rescale (scheduler type 44; the dispatcher calls it
 * every 0x5d00 ticks, then 0x4deba0, then due += +12). w = max over the human merchants of +0x474 + Σ the u16 +4 of
 * the items (20-byte entries at GAME_WORLD+0x70, next +8, count GAME_WORLD+6) on each of his offices' lists (office
 * +0x2cc head; offices linked by +0x2c8 from merchant +0xc). +12 := 110,592,000 / (1 + Σ town population +0x2d4); v =
 * (w << 10) / (+8 + 1) + 102·(GAME_WORLD+0x8c); +8 := w; v > 0x400 → +12 := (+12 << 10) / v when v ≤ 0x600, else
 * ((+12 << 10) · 0xaaaaaaab >> 32) >> 10 (u32 math throughout). */
void career_time_scale(uint8_t *rec, const gameworld_t *gw, const uint8_t *items, uint16_t item_count, uint8_t level);

/* FUN_004de790 (thiscall the scheduler) — an AI merchant short of ships orders one (scheduler type 43; the dispatcher
 * re-sorts it). P = Σ town +0x2d4 (population, u32 wrap); per merchant (from the last down): flags +8 == 0 or & 4 →
 * n = +0x478 (u16); else n = its ships (the +0xe list, ship +4 links) and the first strict minimum below 1000 is the
 * candidate. S = Σ n. 400·S ≥ P (u32) or no candidate → due += 0x1500. Else due += 0x2400 and, unless ops_gate
 * (0x6df31c): kind = 1 if money +0 < 40,000 (signed) or home (+0x19) town +0x2c8 & 1, else 3; kind −= 1 unless
 * 0x52b0d0(home, kind) (kind ≤ 3, not (+0x2c8 & 1 and kind & 2), i8 town +0x824[kind] ≥ 0); from the home town
 * cycling up (mod the town count) until back at home: 0x52b2c0(town, buf, kind, candidate) ≠ 0 → submit the op
 * {44, kind, candidate, town, 1} (0x54aa70) and stop. */
typedef struct {
    void *ctx;
    int (*yard_pick)(void *ctx, uint8_t *town, uint8_t kind, uint32_t merchant);   /* 0x52b2c0(town, buf, kind, m) */
    void (*op_submit)(void *ctx, const uint32_t op[5]);                            /* 0x54aa70(0x6df2f0, op) */
} ai_fleet_env_t;
#define SCHED_TYPE_AI_FLEET 43u
void career_ai_fleet(uint8_t *rec, const gameworld_t *gw, const uint8_t *ships, uint16_t ship_count, uint32_t ops_gate,
                     const ai_fleet_env_t *env);

/* FUN_004de4f0 (thiscall the scheduler) — an AI merchant founds an office (scheduler type 42; the dispatcher re-sorts
 * it). The founder: per merchant from the last down, money +0 ≥ v (u32; v starts at 40,000 and becomes the best
 * ratio), AI (+8 ≠ 0, not & 4), fewer than 6 offices (+0xc list, office +0x2c8 links): r = money / offices (money when
 * none); r > v → the founder, v := r. None → due += 0x1500. Else the town: per town with +0x76c & 0x100, over its
 * offices (+0x784 list, office +0x2ca links; o = their count): for an AI owner (+0x2c4) Σ items (+0x2cc list, 20-byte
 * GAME_WORLD+0x70 entries, next +8) +4 → a, +0xc → b; b == 0 or a / 7 ≥ b / 10 → w = 1000 · #{18 wares: u16 town
 * +0x878 + 16k > 1000} (÷ o when o ≠ 0); the first strict maximum (from 0) wins. None → due += 0x2400; else
 * 0x5308a0(GAME_WORLD, founder, town, 1) and due += 72 · (town + founder + 120). */
typedef struct {
    void *ctx;
    void (*found)(void *ctx, uint16_t merchant, uint16_t town);   /* 0x5308a0(GAME_WORLD, merchant, town, 1) */
} ai_office_env_t;
#define SCHED_TYPE_AI_OFFICE 42u
void career_ai_office(uint8_t *rec, const gameworld_t *gw, const uint8_t *items, uint16_t item_count,
                      const ai_office_env_t *env);

/* FUN_004e8e24 (stdcall rec; retn 4) — the loan desks' offers (scheduler type 25; the dispatcher re-sorts it). q =
 * 52 − the pending-op count (u16 0x6df346: the op-queue room). n = the non-zero u16 slots over every town's 3 offers
 * (+0x9ca + 6k) and 3 applicants (+0x9dc + 6k). n > 90: due += n + 256, q ≤ 12; n > 60: due += n + 192, q ≤ 8; else
 * due += n + 144, q ≤ 120 − n. Only when the merchant count > the town count: ops_gate → +8 := 0; else unless
 * GAME_WORLD+0x8a: while q > 0, the cursor +8 (u8) steps (wraps at the town count) and that town gets op 123
 * {123, roll(12 bytes), sel} (0x54aa70; q−1 each): n > 60 → sel = town + ((rand % 1536) & 0x700); else sel = town +
 * (k << 8) for its first empty offer slot k, and then town + ((k + 3) << 8) for its first empty applicant slot.
 * The roll (FUN_004e8ca4 inline, on town +0x2d8): b1 = rand % a, b2 = rand % b (a = u16 0x6ddb70, b = u16 0x6ddb76);
 * w = min(u16(+0x2d8 + (i32 +0x2dc >> 1)), 2000); by sel >> 8: 0 → w += (rand & 0x3ff) + 2000, b3 = (rand & 3) + 6;
 * 1 → 2w + (rand & 0x7ff) + 4000, (rand & 7) + 12; 2 → 4w + (rand & 0xfff) + 8000, (rand & 0xf) + 24; 3–5 → w +=
 * rand & 0x1000, += (rand & 0x3fff) + 2000, (rand & 0x1f) + 6; else 0, 0 (u16 w at +4); b0 = clamp(w / 5000 + rand % 5
 * − 2, 0, 7). */
typedef struct {
    void *ctx;
    int32_t (*rand)(void *ctx);                                          /* CRT rand 0x639c03 */
    void (*op_submit)(void *ctx, const uint32_t op[5]);                  /* 0x54aa70(0x6df2f0, op) */
} loan_offers_env_t;
#define SCHED_TYPE_LOAN_OFFERS 25u
void career_loan_offers(uint8_t *rec, const gameworld_t *gw, uint16_t pending_ops, uint32_t ops_gate, uint8_t gw_8a,
                        uint16_t names_a, uint16_t names_b, const loan_offers_env_t *env);

/* FUN_004e63e4 (thiscall the scheduler, rec) — a ship's delivery job (scheduler type 16; returns 1 = keep / re-sort,
 * 0 = free). Record: +8 the ship, +10 a code for the chronicle, +11 the destination town, +12 the pay (u16), +16 the
 * deadline tick. Ship ≥ the ship count → 0. At sea (+0x39 ≥ the town count): status +0x134 17 / 18 / ≥ 23 → finish;
 * else due += 32, 1. At the destination: status 2 / 3 → due += 64 − u16 +0x138 (when > 0, else 1), 1; else the
 * chronicle 24 (+5 the town, +8 = 0 on time / 1 within 4 days late (k = ((now − deadline) >> 8) + 1: +0xa = (5 − k) ·
 * pay / 5) / 2 later (+0xa = 0), +0xa the pay, +0xc = +10); an owner (+0) < the merchant count gets money +0 and +0x4b8
 * += +0xa (u16) and the chronicle → finish. Elsewhere: not yet due (deadline ≥ now) → due += 256, 1; else the
 * chronicle 24 {+5 the ship's town, +8 = 2, +0xa = 0} to the owner (unchecked) → finish. Finish: another type-16
 * record with the same +8 after the head in the due list → 0; else ship +0x157 −= 1 (floor 0), 0x517770(ship, 4)
 * (ship +0x3c |= 4; its convoy +8 < the convoy count → convoy +24 |= 4), 0. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* 0x51a850 + bytes 4, 5, 8..15; 0x4d6530 */
} delivery_env_t;
#define SCHED_TYPE_DELIVERY 16u
int career_delivery(const uint8_t *pool, uint16_t head, uint16_t size, uint8_t *rec, const gameworld_t *gw,
                    const ships_ref_t *sh, const delivery_env_t *env);

/* FUN_004db7c0 (thiscall the scheduler) — the towns' shortages (scheduler type 34; the dispatcher re-sorts it). Fills
 * the 7 twelve-byte entries at GAME_WORLD+0x90 (first cleared: +0 / +1 := 0xff): up to 23 rounds, each steps the
 * record's town cursor +8 := (+8 + +12) % 53 until < the town count, then takes that town's first ware w of {0, 3, 2,
 * 11, 14, 1, 7, 8} whose bit is set in u8 +0x2c4 with i32 +4 + 4w == 0, +0xc4 + 4w == 0 and +0x4f0 + 4w > 10,000
 * (barrel goods; 20,000 loads). Entry i: +0 town, +1 w, +2 = (u8)(+0x310 & 3) < (u8)((town + GAME_WORLD+4) & 3),
 * +8 = max(1, ftol(f32(u · (w & 3 + (+0x2d4 & 15) + (+0x314 & 15) + (+0x310 & 7) + 180)) · base[w] · 0.01f)) (u = 200
 * barrels / 2000 loads), +3 = s / u (s = (i32 +0x4f0 + 16w >> 1) + itself; entries 5 / 6: s = 4 · it and +8 = 170 ·
 * +8 / 220 unsigned), > 250 → 250; +4 = now + ((((town + w) & 3) + (round & 3) + 9) << 8). Then every town's +0x2c4
 * (u16) := bit k set when i32 +4 + 4·list[k] ≤ 0. due += ((town 0 +0x2d4 & 3) + 7) << 8. */
#define SCHED_TYPE_SHORTAGES 34u
void career_shortages(uint8_t *rec, const gameworld_t *gw, uint32_t clockword, uint8_t needs[84]);

/* FUN_004e8234 (stdcall rec; retn 4) — the marriage broker (scheduler type 22; the dispatcher re-sorts it). Per
 * merchant m: skip unless +0x31 ≥ the town count (single), now < +0x2c and now < +0x28; v = min(+0x46c / 10,000
 * (signed), 30) (< 1 → skip) + min(0x4f73d0 the Hanse score (i16), 30) — < 20 → skip; s = i8 +0x17: > 20 or == 20 →
 * skip, 10..19 → v −= s, else v += 10. AI merchants: nothing (retail's society-news branch is dead: it tests the
 * ADDRESS of 0x4f3690, never null). A human with v ≥ the four nibbles (towns +0x20c8, +0x48e4, u8 +0x5cbc, +0x14,
 * each & 15): his letters (+0xa list, 16-byte letters, next +6, < the letter count) — a 33 (offer) with now ≤ (365 ·
 * +2 + cum[+1 & 15] + +0 + 42) << 8 → due += 0x6400 and stop; a 34 (candidate) with now ≤ (+15 + 365 · +2 + cum[..] +
 * +0 + 18) << 8 → due += 0x5000 and stop; else (none pending) the offer: k = +14 + 1 (> 8 → 1); the chronicle 33 to m
 * {+5 = k · u16 +8 % the town count, +8 = k · +10 % a, +0xa = k · +12 % b, +0xc = 1000 · ((+8 · (now & 7)) % 6 + 3),
 * +0xe = GAME_WORLD+4 + 14} (a, b = the LOW u16s of 0x6ddb70 / 0x6ddb74). After all: Y = 93,440 · u16 GAME_WORLD+2 (`year`);
 * due := Y when Y > due, else due += 0x5a00. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* 0x51a850 + bytes 4, 5, 8..15; 0x4d6530 */
} broker_env_t;
#define SCHED_TYPE_BROKER 22u
void career_marriage_broker(uint8_t *rec, const gameworld_t *gw, const uint8_t *letters, uint16_t letter_count,
                            uint16_t names_a, uint16_t names_b, uint16_t year, const broker_env_t *env);

/* FUN_004dfd44 (stdcall rec; retn 4) — a town's siege (scheduler type 30; returns 1 = keep, 0 = free). Record: +8 /
 * +12 two deadlines, +16 the stage, +17 the town, +18 a u16, +20 an i8 counter, +21 a count, +22 a byte, +23 a level.
 * First: town +0x2c8 & 0x600 → +20 −= 1; on = +12 > now or (+8 > now and Σ i16 town +0x300..+0x304 > −30 and +20 > 0).
 * Stage 0 / 1: on → due += 0x300, 1. Else (0: town +0x6f0 := 0xff; 1: +0x2c8 &= ~0x2000000, +0x2c6 := +18), then
 * +0x2c8 & 0x600 with i16 +0x308 / +0x30a / +0x30c all > −10 → stage 4, due += 5, 1; else 0.
 * Stage 2: off → 0. due += 0x80; per merchant from the last down, a human's ships (+0xe list) with status 15 within
 * dist² < (u16 0x6dd89c) << 6 of the town's site (signed): stage 3, +22 := the SHIP index (low byte), +18 := ship
 * +0x15e, 0x5063c0(SHIPS, ship, 1), due += 0x200, +21 −= 1, return old +21 > 1. None → 1.
 * Stage 3: due += 0x129; m = +22 (used as a MERCHANT index — a retail quirk); m ≥ the merchant count → 0. +18 ≠
 * 0xffff → the chronicle 65 {m +0x19, +8 the town, +0xa +18, +0xc m +0x1c, +0xe m +0x1d} to m, +18 := 0xffff, +23 :=
 * m +0x1b. +23 + 4 ≤ m +0x1b → the chronicle 66 {.., +0xa 4000, ..}, m money and +0x4c8 += 4000, 0. Else m's first
 * ship in range with status 15 → 0x5063c0(SHIPS, ship, 0); return on.
 * Stage 4: +12 := 0; per office in the town (+0x784 list, +0x2ca links, < the office count) of a human owner (+0x2c4):
 * its 24 ware stocks (+4..) and 6 dwords (+0x124..) move into the town's; when ware 23 held ≥ 200 (retail tests the
 * last ware only): the chronicle 67 {owner +0x19, +8 the town} to the owner, +21 −= 1 (old < 2 → on := 0), +8 :=
 * min(+8, now + 0x700). Return on. Other stages → 0. */
typedef struct {
    void *ctx;
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);     /* 0x51a850 + bytes 4, 5, 8..15; 0x4d6530 */
    void (*ship_join)(void *ctx, uint16_t ship, int flag);                /* 0x5063c0(SHIPS, ship, flag) */
} siege_env_t;
#define SCHED_TYPE_SIEGE 30u
int career_siege(uint8_t *rec, const gameworld_t *gw, const ships_ref_t *sh, const uint8_t *site_of_town,
                 uint16_t range, const siege_env_t *env);

/* FUN_004e0334 (thiscall the scheduler, idx; retn 4) — a siege's start (scheduler type 31; returns 0 = free, 1 = keep).
 * Record: +8..+15 eight candidate towns, +16..+23 a byte each. Day of year (u16 GAME_WORLD+4) < 0x3b → due := 148, 1.
 * The candidates in order: ≥ the town count → counts as empty when its +16 byte is 0; a town flagged +0x2c8 & 0x40 →
 * dropped (0xff); the first other town is the pick (slot c). Day ≥ 0x130, no pick or > 1 empty → unless ops_gate, op
 * 126 {rand ×4}; 0. The cause k (−1 none), a, b: the town's i16 +0x300 / +0x302 / +0x304 / +0x308 all < −20, +0x30a
 * < −22 and +0x30c < −24 → k = 4; else +0x300 > 10, +0x302 and +0x304 > 20 → the first pirate fleet (SHIPS+0xc, 5
 * slots) with u16 +0x16 > 500: k = 2, a = its slot, b = 0xff. Then wares j = 4..20 with u16 +0x848 + 16j > 950: over
 * every item (GAME_WORLD+0x70, last first) of ware +6 == j: s += +4, those of owner +7 == town +0x2c0: o += +4; o > 150
 * and 20·o > s → k = 1, town +0x6f0 := a := 25 (the .rdata byte 0x682c13), b = 0; stop. Then the wares {1, 5, 7, 9,
 * 12, 14, 18} (slot i) with i32 +0x430 + 4w > 0: A = N · (T(i) +0xc4 + 4w + its offices' +0xc4 + 4w), B = N · (T(i)
 * +0x64 + 4w + +0x310 + 4w + its offices' +0x64 + 4w) — T(i) = the town whose INDEX is i and N = the town count (a retail
 * quirk: the town loop never advances); 20 · +0xc4 + 4w > A and 20 · +0x430 + 4w > B (signed) → k = 0, +0x6f0 := a :=
 * w, b = 0; stop. k ≥ 0: a new type-30 record (0x4d8cf0, lock dropped around it) due +16+c + now + 0x100: +16 k, +17
 * the town, +12 / +8 = its due + 0x1500 / 0x4300, +18 = town +0x2c6 when k == 1 else 0xffff, +20 = (x & 7) + ((x >>
 * 3) & 3) + 5 (x = +16+c), +21 = (+23 & 7) + 2, +22 0xff, +23 0; unless ops_gate, op 132 {due now + ((rand & 7) + 5)
 * << 8; town, k, a, b, (rand & 3) + 2, then from town t = rand % N onward (wrapping, flag 0x40): its +0x6f1 ≥ the
 * merchant count → {+0x6d4 / +0x6d8 + s, t, +0x6e0 / +0x6e4 + s} (s = ~+0x6f1 & 3), an AI merchant → {m +0x1c, +0x1d, t,
 * 0x4f9430(m), m +0x39c + m +0x19}} (rand order: the town, the (rand & 3), the due); c < 6 → +9+c := 0xff, due +=
 * 0x1e00; c < 5 → +10+c := 0xff, due += 0x1e00. Always: +8+c := 0xff, due += ((x & 7) + 20) << 8 + x; k ≥ 0 → +16+c
 * := 0. 1. */
typedef struct {
    void *ctx;
    int32_t (*rand)(void *ctx);                                          /* CRT rand 0x639c03 */
    void (*op_submit)(void *ctx, const uint32_t op[5]);                  /* 0x54aa70(0x6df2f0, op) */
    uint8_t *(*sched_alloc)(void *ctx, uint32_t due);                    /* 0x4d8cf0(sched, due) */
} siege_start_env_t;
#define SCHED_TYPE_SIEGE_START 31u
int career_siege_start(const sched_ref_t *s, uint16_t idx, const gameworld_t *gw, uint8_t *const *fleets,
                       const uint8_t *items, uint16_t item_count, uint32_t ops_gate, const siege_start_env_t *env);

/* FUN_004e9a94 (thiscall the scheduler) — a town council's vote on a measure (scheduler type 46; 0 = free, 1 = keep).
 * Head record: +8 a u32 (the sum), +12 the town, +13 the measure, +14 / +15 i8 undecided pools, +16 / +17 the yes /
 * no votes, +19 a voter mask, +20 a level, +21 a flag, +22 the proposer. Town ≥ the town count → 0. h = the tick's low
 * byte. h ≠ 0 (a vote step): +15 ≠ 0 and +14 ≠ 0 → the side with the lower +16 + 3·+14 vs +17 + 3·+15 … (≤ → +15−1,
 * +17+1, else +14−1, +16+1); +15 ≠ 0 alone → +15−1, +17+1; else +14 > 0 → +14−1, +16+1; due += 1 when h ≥ 220 else 4.
 * h == 0 (the day's setup): +14 = +16 = +17 = +18 = +19 = 0, +15 = 22 − the seats taken (town +0x6dc..+0x6df < the
 * merchant count); each human with rank m +0x39c + town ≥ 4: the notice 0x548ca0(m, 0, 0, town, 0x20, town), +15 −=
 * 1 / 2 / 3 (rank 4 / 5 / more), +19 |= 1 << (his human ordinal); +15 < 4 → 4. Then by measure (v = +15, signed):
 * 0: S = +8 (+ town +0x6f4 while now < (town +0x6f8 & ~0xff) + 0x5400); p = clamp(90 − (S − ftol(sqrt(f64 pop
 * +0x2d4) · 100.0)) / 1500, 10, 90); y = p·v / 100.  1: +21 → y = 9v / 10; u16 +0x766 < +0x776 → y = v >> 4; u16
 * +0x78c < +0x78e → y = 4v / 5; else y = (u32)(v · (100 − 0x4fac70(town +0x7a4))) / 100.  2: P = pop (·2 when
 * +0x2c8 & 0x10); q = 512 − 203·u16 +0x9a0 + P: < 100 → y = v / 10, ≤ 920 → y = (q·v) >> 10, else 9v / 10.  3: +20 ≥
 * u8 town +0x6f8 → y = 10·(25 − +20)·(+0x6f8 − +20 + 50)·v / 10000, else 9v / 10.  Other measures → 0. +14 := y, +15
 * := v − y, due += 4. Then: (u8) due > h → 1. Else the result: town +0x6f1 or +22 < the merchant count → the
 * chronicle 107 {+5 the town, +8 = +8 (measure 3: u16 +20 + (+0x6f8 << 8)), +0xc = +17 + (+16 << 8), +0xe = the
 * measure} to +0x6f1 and to +22 (when different). +16 > +17 (passed): 0 → a type-49 record due + 0x100 (lock dropped)
 * {+8 = +8, +12 = the town}; 1 → 0x522b20(town, 1) when 0x4fcfe0(+0x7a4, 1), else (.., 2) when (.., 2); 2 → u16 +0x9a0
 * += 10 when < 0x8000; 3 → 0x52a150(town, +20); other → 0. Returns 0. */
typedef struct {
    void *ctx;
    void (*notice)(void *ctx, uint8_t merchant, uint8_t town);           /* 0x548ca0(0x6df2f0, m, 0, 0, town*, 0x20, town) */
    uint32_t (*wall_pct)(void *ctx, uint8_t *town);                      /* 0x4fac70(town + 0x7a4) */
    void (*wall_build)(void *ctx, uint8_t *town, uint32_t kind);         /* 0x522b20(town, kind) */
    void (*measure3)(void *ctx, uint8_t *town, uint8_t level);           /* 0x52a150(town, level) */
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);
    uint8_t *(*sched_alloc)(void *ctx, uint32_t due);                    /* 0x4d8cf0(sched, due) */
} vote_env_t;
#define SCHED_TYPE_VOTE 46u
int career_council_vote(const sched_ref_t *s, const gameworld_t *gw, const vote_env_t *env);

/* FUN_004e5664 (thiscall the scheduler) — a hired raid on a rival's office (scheduler type 15; the record is freed
 * after). Head record: +8 u16 (& 0x3ff the strength; its high byte = +9), +10 the client, +11 the town, +12 the target.
 * Only when town < the town count, target < the merchant count and target ≠ client: town +0x83c := 0; o = the target's
 * office there (0x5308a0(.., 0)); p = o ? (u32)(g − 1) · (+8 & 0x3ff) / (g + o +0x2c7) with g = (i16)((u16 o +0x2ec −
 * 50) / 200 + 1) (signed; an AI target with g ≤ 1 unsigned → 2) : 410. A client ≥ the merchant count → client := 0 and
 * p ≤ 0x66 → the failure letter. A real client with p ≤ 0x66 → caught: a type-5 trial due + 16 · (p + 32) {+8 client,
 * +9 town, +10 target, +11 the client's home, +12 the record's due, +16 crime 3, +17 0, +18 = (u16)(+8 << 8) + +9, +20 =
 * (u16)(+8 · due), +22 0xffff} and the chronicle 116 to the target {+5 town, +8 = target +0x1c << 8 | +0x1d, +0xa =
 * target rank in his home (| 0x100 when o +0x2c7), +0xc = client +0x1c << 8 | +0x1d, +0xe = 0x4f9430(client) << 8 |
 * client rank}. p ≤ 0x19a → the chronicle 22 {+5 town, +8 / +0xa target +0x1c / +0x1d} to the client. Else success:
 * target money > 100 → t = min(money · min((p & 7) + 3, 8) / 100, 50,000): target money −= t, +0x4bc += t; client
 * money and +0x4b8 += t >> 1; then a tick-seeded LCG (0x46c320 / 0x46c340 / 0x46c350: s := 2718281827 − 1153374643 ·
 * tick, x = s >> 1 | (~(u8)(1153374643·tick) & 1) << 31) — per ware k < 16 with office stock v ≥ 200: n = v / 100 ·
 * ((x & 31) + 15) / 200 (barrel goods; else 10 · (… / 2000)), ≤ 1000; n > 0 → stock −= 200n, +0xa |= 1 << k, +0xc +=
 * n; x >>= 2. Letters: 32 {+5 town, +8 target name, +0xa the ware mask, +0xc the units, +0xe t} to the target, then 21
 * (+0xe = t >> 1) to the client. */
typedef struct {
    void *ctx;
    uint8_t *(*office)(void *ctx, uint16_t merchant, uint16_t town);     /* 0x5308a0(GAME_WORLD, m, town, 0) */
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);
    uint8_t *(*sched_alloc)(void *ctx, uint32_t due);                    /* 0x4d8cf0(sched, due) */
} raid_env_t;
#define SCHED_TYPE_RAID 15u
void career_office_raid(const sched_ref_t *s, const gameworld_t *gw, const raid_env_t *env);

/* FUN_004e9094 (thiscall the scheduler) — a plague in a town (scheduler type 28; 0 = free, 1 = keep). Head record: +8..+11
 * four step sizes, +12 the end tick, +16 / +18 u16 the deaths / the day's quota, +22 the town. ph = now & 3; s = +8 +
 * (due & 3): due += s + 1; the low byte wrapping (a new day) → +16 := 0, +18 := pop +0x2d4 / 200. q = ((+18 >> 2) + 4) &
 * 0x7ffc, capped at +18 − +16. Town +0x2e4 < 4 → q += 4, +0x2e4 += 4, and +16 −= 4 (when ≥ 4; else +18 += 4). While q >
 * 3, per office of the town (+0x784 list, +0x2ca links): its items (+0x2cc list) whose NEXT index & 3 == ph, with u16
 * +4 > 1 and i32 town +0x2e0 > 4: q −= 4, +4 −= 1, +16 += 4, +0x2e0 −= 4; and when ((u8)next office ^ (u8)now) & 0x7f == 0
 * with u16 office +0x2f2 < u16 0x6dd892: 0x5098b0(SHIPS, office + 0x2f2), office +0x2d6 &= 0xfc. Then for i = ph + 1;
 * i < 21; i += (+8+ph & 1) + 1, while q > 3: u16 town +0x844 + 16i > 1 → (+0x2e0 ≤ 4 stops) q −= 4, that −= 1, +16 += 4,
 * +0x2e0 −= 4. q > 0: q ≥ +0x2e4 → +16 += +0x2e4 − 1, +0x2e4 := 1; else +0x2e4 −= q, +16 += q. pop +0x2d4 := Σ
 * +0x2d8..+0x2e4. due > +12 → town +0x2c8 &= ~8 (low byte), 0. First day (+0x2c8 & 8 clear): the chronicle 88 {+5 = +8 =
 * town +0x2c0} to all (−2); every human m, when the town == the LOCAL player's home (+0x19): the notice 0x548ca0(m, 1, 0,
 * town*, 0x13, town), and for the local player the popup (0x469380 / 0x469af0 18); +0x2c8 |= 8. 1. */
typedef struct {
    void *ctx;
    void (*fleet_free)(void *ctx, uint8_t *slot);                        /* 0x5098b0(SHIPS, office + 0x2f2) */
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);
    void (*notice)(void *ctx, uint8_t merchant, uint8_t town);           /* 0x548ca0(0x6df2f0, m, 1, 0, town*, 0x13, town) */
    void (*popup)(void *ctx, uint8_t town);                              /* 0x469380 + 0x469af0(.., 18, town, 0, "", "") */
} plague_env_t;
#define SCHED_TYPE_PLAGUE 28u
int career_plague(uint8_t *rec, const gameworld_t *gw, const uint8_t *items, uint16_t item_count, uint16_t side_count,
                  uint32_t local_player, const plague_env_t *env);

/* FUN_004e1b84 (thiscall the scheduler) — a building being torn down (scheduler type 37; 0 = free, 1 = keep). Head
 * record: +8 the building, +10 i16 the progress, +12 / +14 its tile x / y, +16 the town, +17 a first-call flag. A
 * "town" ≥ the town count: 254 − t < 5 → the pirate fleet SHIPS+0xc[254 − t] and 0x515c00(fleet, t, x, y) ≠ 0 → due
 * += 1, 1; else 0. First call (+17): +17 := 0, +10 := 100, +8 := 0xffff; the town's idle list (+0x768, 8-byte buildings
 * at +0x75c, next +4, < u16 +0x776) — the one at (x, y) moves to the busy list (+0x76a), +8 := it, and a damaged one
 * (+6 ≠ 0) starts at +10 += −50 · +6 / hp[+3] (byte table 0x672bb4); none → 0. The town view (0x6e51ac) on this town
 * (+0xc324 & 0x7f) → 0x5891c0(view, x, y, +10, 50, 1). +10 > 0 → −1 (≤ 50) or −51, the building's +6 := it, due += 5,
 * 1. Else unlink it from the busy list (absent → 0): type +3 50 / 51 → +3 := 54, +6 := 0, back to the idle list, and a
 * view on the town (+0xc324 == town) → 0x599040(view, b0, b1), 0x590680(view, b0, b1, 46, b7, b2); other types → the
 * view's 0x599040(x, y), +4 := 0xffff, 0x521240(town, building). 0. */
typedef struct {
    void *ctx;
    int (*fleet_tile)(void *ctx, uint8_t *fleet, uint8_t t, uint16_t x, uint16_t y);   /* 0x515c00 */
    int (*view)(void *ctx, uint32_t *town);                              /* 0x6e51ac ≠ 0 → its +0xc324 */
    void (*view_progress)(void *ctx, uint16_t x, uint16_t y, int16_t v); /* 0x5891c0(view, x, y, v, 50, 1) */
    void (*view_clear)(void *ctx, uint16_t x, uint16_t y);               /* 0x599040(view, x, y) */
    void (*view_place)(void *ctx, uint8_t x, uint8_t y, uint8_t b7, uint8_t b2);   /* 0x590680(view, x, y, 46, b7, b2) */
    void (*bld_free)(void *ctx, uint8_t *town, int16_t idx);             /* 0x521240(town, idx) */
} demolish_env_t;
#define SCHED_TYPE_DEMOLISH 37u
int career_demolish(uint8_t *r, const gameworld_t *gw, uint8_t *const *fleets, const uint8_t *type_hp,
                    const demolish_env_t *env);

/* FUN_004e1e54 (thiscall the scheduler) — a building torn down by its owner (scheduler type 38; 0 = free, 1 = keep).
 * Head record: +8 the building, +10 i16 the progress, +12 / +14 its tile, +16 the town, +17 a first-call flag. Town ≥
 * the town count → 0. First call: +17 := 0, +10 := 100; building types 40 / 50 / 51 → 0; +12 / +14 := its x / y;
 * 0x4db100(sched, town, building); its link is searched in the town's list +0x764 (owner +2 ≥ the merchant count or
 * type 41) or in the owner's office there (0x5308a0(.., 0); none → 0) lists +0x2ce then +0x2d0 (not found → 0), then
 * moved to the busy list +0x76a; a damaged one (+6) starts at +10 += −50 · +6 / hp[+3]. Town +0x2c8 & 0x8000 → 0. The
 * town view on the town → 0x5891c0(x, y, +10, 50, 1). +10 ≤ 0 → the view's 0x599040(x, y); unlink it from the busy
 * list, +4 := 0xffff, 0x521240(town, building); 0. Else −1 (≤ 50) or −51, +6 := it, due += 5, 1. */
typedef struct {
    void *ctx;
    void (*records_drop)(void *ctx, uint8_t town, uint16_t building);    /* 0x4db100(sched, town, building) */
    uint8_t *(*office)(void *ctx, uint16_t merchant, uint16_t town);     /* 0x5308a0(GAME_WORLD, m, town, 0) */
    int (*view)(void *ctx, uint32_t *town);
    void (*view_progress)(void *ctx, uint16_t x, uint16_t y, int16_t v);
    void (*view_clear)(void *ctx, uint16_t x, uint16_t y);
    void (*bld_free)(void *ctx, uint8_t *town, int16_t idx);
} teardown_env_t;
#define SCHED_TYPE_TEARDOWN 38u
int career_teardown(uint8_t *r, const gameworld_t *gw, const uint8_t *type_hp, const teardown_env_t *env);

/* FUN_004e2cd4 (thiscall the scheduler, rec; retn 4) — an auction (scheduler types 10 = a ship, 54 = a building; 0 =
 * free, 1 = keep). Record: +8 / +10 / +12 three lots (ships, or buildings | 0x8000), +14 the price, +16 the step, +18 a
 * round counter, +20 the phase, +21 the town, +22 the invited humans (one bit per human in order), +23 the leader.
 * 0: a new ship lot (0x507d60(SHIPS, +8, town, 2); kind tick & 1 / & 3 by town +0x2c8 & 1 → 0x52a8d0; 0x5181d0,
 * 0x5182b0; +0x3d |= 4, owner 0xff, +4 0xffff, +24 := +20 · (((tick + (tick >> 8)) & 0x7f) + 129) >> 8; 0x509a50),
 * +14 := 0xe00, phase 1, due + 1. 1: due += +14, its low byte := 0, +14 := 0, phase 2. 2: no lot left (promoting +10 /
 * +12) → 0; the town busy with another auction (town +0x9a2 < the scheduler size) → due + 0x100 (low byte 0); else
 * town +0x9a2 := this record, the invitations (a notice in a network game, else "An auction begins in %s tomorrow."),
 * phase 3, due + 0x100 (low byte 0), the auction window opened. 3: +18 := 0, due + 1, +23 := the town, phase 4, the
 * start price (0x4da860 / 0x4daf10), step +16 = 100 · (p / 5000 + 1) grown ×2, ×2.5, ×2 … (the ×2.5 only after a ×2
 * that stayed < 20,000) to ≥ p / 25. 4 (window refresh), 5, 6: the wanted bid w = +14 + +16; from merchant due % M
 * (due += 1) over (+18 >> 1) + phase − 64 + 1 merchants: one other than the leader valuing the lot ≥ w (0x4f4400 /
 * 0x4f4550) leads (+14 := w, +23, +18 := 0, phase 4); none → +18 += 1, > 16 → 0 and the next phase. 7: the sale
 * (letters 46 / 44 / 45 / 93 for ships, 126 / 125 / 118 / 127 for buildings; 0x509250 / 0x5256f0 at 9/10 of the
 * price), the window log 0x5c6740; the next lot → phase 3, due + 25; none → phase 8, due's low byte 0xff. 8: town
 * +0x9a2 := 0xffff when it is this record, the window closed, 0. */
typedef struct {
    void *ctx;
    uint8_t *(*ship_new)(void *ctx, uint8_t *slot, uint8_t town);               /* 0x507d60(SHIPS, slot, town, 2) */
    void (*ship_setup)(void *ctx, uint8_t *town, uint8_t *ship, uint32_t kind);  /* 0x52a8d0 */
    void (*ship_prepare)(void *ctx, uint8_t *ship);                             /* 0x5181d0, 0x5182b0 */
    void (*ship_register)(void *ctx, uint8_t *ship);                            /* 0x509a50(SHIPS, ship) */
    void (*invite)(void *ctx, uint8_t m, uint8_t town);
    void (*window)(void *ctx, int what);                                        /* 0 open 0x5c6c80, 1 0x5c6ba0, 2 0x5c6bf0 */
    void (*window_log)(void *ctx, uint8_t buyer, uint16_t lot, uint16_t price, uint8_t town, int kind);  /* 0x5c6740 */
    uint16_t (*price_ship)(void *ctx, uint16_t ship);                           /* 0x4da860(sched, ship) */
    uint16_t (*price_bld)(void *ctx, uint8_t town, uint16_t b, int high);       /* 0x4daf10(sched, town, b, high) */
    int32_t (*bid_ship)(void *ctx, uint16_t m, uint16_t ship, uint8_t town);    /* 0x4f4400(merchant, ship, town) */
    int32_t (*bid_bld)(void *ctx, uint16_t m, uint16_t b, uint8_t town);        /* 0x4f4550(merchant, b, town, m) */
    void (*ship_sell)(void *ctx, uint16_t ship, uint8_t buyer, int32_t net, uint16_t price, uint8_t town);  /* 0x509250 */
    void (*bld_sell)(void *ctx, uint8_t *town, uint16_t lot, uint32_t buyer, uint16_t price, int32_t net); /* 0x5256f0 */
    void (*chronicle)(void *ctx, int32_t to, const uint8_t rec[16]);
} auction_env_t;
#define SCHED_TYPE_AUCTION_SHIP 10u
#define SCHED_TYPE_AUCTION_BLD 54u
int career_auction(uint16_t head, uint16_t sched_size, uint8_t *r, const gameworld_t *gw, const ships_ref_t *sh,
                   const auction_env_t *env);

#endif
