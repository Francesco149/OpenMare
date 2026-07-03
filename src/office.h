/*
 * office.h — the office (Kontor) directory: the per-town office-chain lookup.
 *
 * Read-path port of FUN_005308a0 (the office manager's find/allocate method)
 * with alloc_flag == 0 — the form ALL six trade Operations call to resolve the
 * office a merchant holds in a town: retail's
 *
 *     office = FUN_005308a0(GAME_WORLD, town, merchant, 0)
 *
 * (this = GAME_WORLD @ 0x6de4a0). The offices are NOT a flat id-keyed array —
 * they are a pool of 0x44c-byte records organised as ONE singly-linked chain
 * per town, so an office is found by (town, owning-merchant). Each town's
 * chain HEAD is a u16 office index stored in the town record (town+0x784);
 * each office's chain NEXT is a u16 index in the office record (office+0x2ca);
 * the owning merchant is office+0x2c4. A "null index" sentinel (GAME_WORLD+0x8)
 * marks the end of a chain (any index >= sentinel terminates). At most one
 * office per merchant per town.
 *
 * Full RE + the GAME_WORLD entity-array model (towns@+0x68 / offices@+0x74 /
 * merchants@+0x78, strides 0x9f8 / 0x44c / 0x650): docs/findings/
 * economy-records.md. Quirk #89.
 *
 * This closes trade_op.h's `resolve_office` seam (the office trade ops
 * currently no-op because it is NULL): once a world-load deserializer builds
 * the office array + gathers the per-town heads, wire office_find as the
 * concrete resolver (return &office_records[office_find(...)]).
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE (host-tested): the read-path chain walk — bounds gates (town <
 *     town_count, merchant < merchant_count), the town-head → owner-match →
 *     chain-next loop, and the sentinel terminator, transcribed verbatim.
 *   NOT here: the alloc path (alloc_flag != 0) — the lazy grow-and-insert
 *     allocator. It reallocs the office block, threads the free list
 *     (GAME_WORLD+0x7e, office+0x2c8), and fires local-player minimap
 *     office-marker draws (FUN_00590680/FUN_005891c0) + a global side-table
 *     poke — UI/state-entangled and only reached on a sim event (a merchant
 *     first opening an office in a town), never by the trade Op read path.
 */
#ifndef OPENMARE_OFFICE_H
#define OPENMARE_OFFICE_H

#include <stdint.h>

/* Returned by office_find when the merchant has no office in the town (or the
 * ids are out of range). 0xffff is always >= any real sentinel, so it can
 * never collide with a valid office index. Mirrors retail's NULL return. */
#define OFFICE_NONE 0xFFFFu

/*
 * The two office-record fields the directory walk reads — a minimal VIEW onto
 * the retail 0x44c office record (like econ_town_t / trade_merchant_t). A
 * world-load deserializer builds this array in parallel with the office trade
 * records (trade_op.h trade_office_t):
 *   owner   office+0x2c4   owning merchant id (0xffff marks a free slot)
 *   next    office+0x2ca   next office index in the SAME town's chain
 */
typedef struct {
    uint16_t owner;
    uint16_t next;
} office_link_t;

/*
 * Resolve the office owned by `merchant` in `town`.
 *
 *   offices            the office directory, indexed by office id; must hold
 *                      at least `sentinel` entries (retail sizes it to the
 *                      office capacity).
 *   sentinel           GAME_WORLD+0x8 — the "null index" terminator; a chain
 *                      link >= sentinel ends the walk. In retail this equals
 *                      the office capacity, so every valid index is < sentinel.
 *   town_office_head   per-town chain heads (the town+0x784 u16), indexed by
 *                      town; must hold at least `town_count` entries.
 *   town_count         GAME_WORLD+0x10.
 *   merchant_count     GAME_WORLD+0xa.
 *   town, merchant     the lookup key.
 *
 * Returns the office index (into `offices`), or OFFICE_NONE when the merchant
 * has no office in the town or town/merchant are out of range.
 *
 * Faithful to retail's u16 arithmetic. Defensive deviation (house style):
 * the walk is bounded to `sentinel` hops so malformed (cyclic) data returns
 * OFFICE_NONE instead of spinning — a well-formed acyclic chain visits each
 * office at most once and terminates naturally, so the guard never fires in
 * practice.
 */
uint16_t office_find(const office_link_t *offices, uint16_t sentinel,
                     const uint16_t *town_office_head,
                     uint16_t town_count, uint16_t merchant_count,
                     uint16_t town, uint16_t merchant);

#endif /* OPENMARE_OFFICE_H */
