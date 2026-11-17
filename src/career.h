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

#endif
