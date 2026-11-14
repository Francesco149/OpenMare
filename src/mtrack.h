/*
 * mtrack.h — the daily MERCHANT OFFICE-PRESENCE TRACKER: the case-0
 * ("once per day") tick callee FUN_00535450 and its saturation helper
 * FUN_00535630.
 *
 * This is the third fully-RE'd callee of the daily quartet the tick
 * dispatcher (FUN_00530e80 case 0) fires — after FUN_005310d0 (date,
 * gameworld_date_from_tick) and FUN_005315c0 (the economy, src/econ_tick.c).
 * The fourth, FUN_0054de90 (the merchant news/logbook walk), is still a
 * black box (its per-merchant callees are unRE'd), so with this port every
 * daily callee whose behavior is fully known is now ported.
 *
 * What it does — a per-player "days since this merchant last had an office
 * in each town" tracker, plus a per-town rolling history:
 *
 *   FUN_00535450  driver (this = GAME_WORLD+0xe8 "SUBOBJ", param = tick)
 *     ├─ Part 1: refresh each town's slot in a 40-town x 16-day ring buffer
 *     │          from town+0x2c8 (with a bit-sanitize), day = (tick>>8)&0xf
 *     ├─ Part 2: for each of up to 8 tracked merchants, age every town's
 *     │          "days absent" byte by 1, then zero the towns where the
 *     │          merchant currently has an office, then
 *     │     └─ FUN_00535630  proximity-decay + 15-ceiling saturation, reading
 *     │                      the GAME_WORLD+0x6c town-distance byte matrix via
 *     │                      FUN_00531b70
 *     └─ Final: assign any active, untracked merchant to a free slot (seed
 *               its buffer to 0x0f — the same value FUN_00535630 saturates to)
 *
 * The SUBOBJ (GAME_WORLD+0xe8), the 8 per-slot 0x28-byte buffers, and the
 * +0x6c town-distance matrix are all LOADED from the .pat save
 * (worldsave.c: gwblob_read writes gw[0xe8..0xaf0]; the buffers go to
 * wsv.blk28[]; the matrix to wsv.town_dist) and copied into mtrack_t by the
 * worldstate adapter — so this runs over real loaded state, not a
 * speculative fresh model (the boundary quirk #64/#65 flagged is resolved by
 * the pm108-110 save-load work, same as quirk #96's econ tick).
 *
 * Faithful boundary: retail holds the 8 slot buffers as heap pointers at
 * SUBOBJ+0xa08 and malloc/free's them; the port inlines them as
 * slot_buf[8][0x28] and treats slot_index[i] == 0xff (or >= merchant_count)
 * as "free". A freed-then-reclaimed slot is memset to 0x0f on reclaim in
 * both, so no stale content leaks — behavior-identical.
 *
 * Provenance: docs/decompiled/by-address/{535450,535630,531b70,530400}.c +
 * byte-level r2 (`af @ 0x535450; pdf @ 0x535450`, constants 0xa00/0xa08/
 * 0x2c8/0x2c6/0x9f8/0x28/0x7c0000/0x600000/0xfffdffff all literal).
 * docs/findings/game-world-tick.md §FUN_00535450/§FUN_00535630, quirks
 * #64/#65 (the RE) + this session's port quirk. Every GAME_WORLD offset it
 * touches is cross-confirmed against /opt/src/ref/p3-lib except +0x6c
 * (matrix) / +0x2c8 (town field) / +0x2c6 (office town), which p3-lib does
 * not independently name.
 */
#ifndef OPENMARE_MTRACK_H
#define OPENMARE_MTRACK_H

#include <stdint.h>
#include "worldtick.h"   /* gameworld_t, GAMEWORLD_*_STRIDE */

#define MTRACK_SLOTS      8       /* concurrently-tracked merchants (1 human + 7 AI) */
#define MTRACK_SLOT_BUF   0x28    /* 40 bytes: one "days absent" counter per town */
#define MTRACK_MAX_TOWNS  40      /* the fixed roster cap (GAME_WORLD's raw_town_ids[40]);
                                   * every town-indexed buffer here is sized to it */
#define MTRACK_DAYS       16      /* the history ring depth (day = (tick>>8) & 0xf) */
#define MTRACK_HIST_ROW   0x40    /* per-town history row: 16 days x 4 bytes */
#define MTRACK_HISTORY    (MTRACK_MAX_TOWNS * MTRACK_HIST_ROW)  /* 0xa00 */

/*
 * The tracker state — GAME_WORLD's embedded SUBOBJ (+0xe8) plus the +0x6c
 * town-distance matrix, mapped out of the save. `history` + `slot_index`
 * are the contiguous SUBOBJ image bytes (gw[0xe8..0xaf0]); `slot_buf`
 * replaces retail's 8 heap pointers at SUBOBJ+0xa08.
 */
typedef struct {
    uint8_t  history[MTRACK_HISTORY];           /* SUBOBJ+0x0: [town*0x40 + day*4] dwords */
    uint8_t  slot_index[MTRACK_SLOTS];          /* SUBOBJ+0xa00: tracked merchant id, or 0xff */
    uint8_t  slot_buf[MTRACK_SLOTS][MTRACK_SLOT_BUF]; /* SUBOBJ+0xa08 heap bufs, inlined */
    uint8_t *town_dist;                         /* GAME_WORLD+0x6c: [tc*tc] bytes (owned), or NULL */
    /* a newly assigned slot's buffer (retail: operator new(0x28) at SUBOBJ+0xa08+4*slot, the old one
     * leaked; a failed allocation leaves the slot free). NULL = the inline buffer, always succeeds. */
    int    (*slot_alloc)(void *ctx, unsigned slot);
    void    *alloc_ctx;
} mtrack_t;

/*
 * FUN_00535450 — one daily pass. `gw` provides the towns/offices/merchants
 * arrays + counts (retail's GAME_WORLD globals); `mt` holds the SUBOBJ +
 * buffers + matrix; `tick` = gw->tick (retail's param_1). No-op-safe on an
 * empty world (town_count/merchant_count == 0).
 */
void mtrack_daily(gameworld_t *gw, mtrack_t *mt, uint32_t tick);

/*
 * FUN_00535630 — the proximity-decay + saturation pass over one slot's
 * per-town buffer (exposed for host testing). For each town `a` with
 * buf[a]==0 (an office is present there), every town `b` gets its counter
 * pulled down to min(buf[b], (dist[a][b]>>4)+1); towns with no presence get
 * clamped to 15. `town_dist` may be NULL (every lookup then reads 0xff, so
 * decayed==16 never wins — the buffer is only clamped to 15).
 */
void mtrack_saturate(const uint8_t *town_dist, uint32_t town_count, uint8_t *buf);

/* FUN_00531b70 — the town-distance matrix accessor (exposed for testing):
 * town_dist[tc*a + b] if in range, else 0xff. */
uint8_t mtrack_dist(const uint8_t *town_dist, uint32_t town_count,
                    uint32_t a, uint32_t b);

void mtrack_free(mtrack_t *mt);

/*
 * Hook wiring — the tick dispatcher's fn_00535450 slot is a bare
 * void(*)(uint32_t tick) (retail's this = GAME_WORLD+0xe8 is a fixed
 * global). mtrack_bind() records the live gameworld_t + mtrack_t (the same
 * pair the loaded world owns); mtrack_hook_00535450() is installed into
 * worldtick_hooks_t.fn_00535450. Unbound (NULL either) => a safe no-op.
 */
void mtrack_bind(gameworld_t *gw, mtrack_t *mt);
void mtrack_hook_00535450(uint32_t tick);

#endif /* OPENMARE_MTRACK_H */
