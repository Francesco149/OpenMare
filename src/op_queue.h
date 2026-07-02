/*
 * op_queue.h — the synced-Operation queue: the transport that carries a
 * gameplay action from the UI (a trade-window click, an AI decision, a
 * network peer) to the handler that mutates the world. This is the seam
 * between "the player pressed buy" and the ported trade transaction in
 * trade_op.c.
 *
 * Retail shape (docs/findings/trade-window.md §"The transaction path",
 * game-world-tick.md):
 *   - Every action is a fixed 0x14-byte (20-byte / 5-dword) record whose
 *     first dword is an OPCODE. The window builds one on the stack and
 *     submits it via FUN_0054aa70.
 *   - FUN_0054aa70 is a thin multiplayer-lockstep wrapper: `container[0] &
 *     0xc` ("networked game") spins on a sync flag, but single-player is a
 *     lock-free append into the queue sub-object at container+0x48 via the
 *     real insert FUN_00543f10 (a block list, 0x34 records/block, next block
 *     at +0x420).
 *   - Once per world step the Operations manager FUN_00546870 swaps the
 *     submit buffer to a drain buffer and walks it: for each record, opcode
 *     < 0xc1 -> FUN_00535760 (the gameplay-action dispatcher, a 0x0..0xc0
 *     switch); opcodes 0xc1..0xd4 are engine/network control (the world tick
 *     is opcode 0xc4 -> FUN_00530e80).
 *
 * What this port covers: the record layout + its typed field accessors (the
 * window<->handler contract), a FIFO transport (submit/drain), and the
 * dispatch switch FUN_00535760 with the SIX trade opcodes wired to the
 * ported handlers in trade_op.c. Every other opcode is a documented seam:
 * op_dispatch recognises it as unported and no-ops. `op_is_ported` reports
 * coverage.
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE: the 0x14-byte record + exact field offsets (good@8, partner@0xa,
 *     owner@0xc, town@0xe), FIFO submission order, the single-player
 *     lock-free append, per-frame drain-then-clear with re-entrant submits
 *     deferred to the next drain, and the trade-opcode routing.
 *   NOT here: the multiplayer lockstep sync (the `& 0xc` spin, the double-
 *     buffer swap FUN_00544040 / FUN_00543dd0 — single-player is a plain
 *     FIFO); the ~40 non-trade handlers (seams); the engine/network control
 *     opcodes 0xc1..0xd4 (they live in the Operations manager, not this
 *     dispatcher); the block-list storage detail (a growable array here,
 *     same observable FIFO).
 */
#ifndef OPENMARE_OP_QUEUE_H
#define OPENMARE_OP_QUEUE_H

#include <stdint.h>

#include "trade_op.h"

/*
 * One synced-Operation record. Retail packs it as five dwords indexed off
 * ECX (the handlers read `in_ECX[0]` = opcode, `*(u16*)(in_ECX+8)` = good,
 * ...); this mirrors that exact memory layout so the accessors below map to
 * the retail offsets 1:1.
 *
 *   w[0]        opcode                       op+0x00
 *   w[1]        amount (signed, int units)   op+0x04
 *   w[2] lo/hi  good / partner               op+0x08 / op+0x0a
 *   w[3] lo/hi  owner / town                 op+0x0c / op+0x0e
 *   w[4]        aux (opcode-specific)        op+0x10   (unused by the trade family)
 */
typedef struct {
    uint32_t w[5];
} op_t;

/* The record is a hard ABI: 0x14 bytes, the stride FUN_00543f10 copies and
 * FUN_00546870 walks (`in_ECX + i*5`). */
_Static_assert(sizeof(op_t) == 0x14, "op_t must be the retail 20-byte record");

/* Typed field accessors — read the sub-fields exactly as the handlers do. */
static inline uint32_t op_opcode(const op_t *o)  { return o->w[0]; }
static inline int32_t  op_amount(const op_t *o)  { return (int32_t)o->w[1]; }
static inline uint16_t op_good(const op_t *o)    { return (uint16_t)o->w[2]; }
static inline uint16_t op_partner(const op_t *o) { return (uint16_t)(o->w[2] >> 16); }
static inline uint16_t op_owner(const op_t *o)   { return (uint16_t)o->w[3]; }
static inline uint16_t op_town(const op_t *o)    { return (uint16_t)(o->w[3] >> 16); }

/* Second-family (warehouse transfer) accessors — the SAME 5 dwords read with
 * the re-purposed meanings (partner@+8, good@+0xa, owner@+0xc, dir@+0xe byte);
 * amount is still op_amount(). */
static inline uint16_t op_xfer_partner(const op_t *o) { return (uint16_t)o->w[2]; }
static inline uint16_t op_xfer_good(const op_t *o)    { return (uint16_t)(o->w[2] >> 16); }
static inline uint16_t op_xfer_owner(const op_t *o)   { return (uint16_t)o->w[3]; }
static inline uint8_t  op_xfer_dir(const op_t *o)     { return (uint8_t)(o->w[3] >> 16); }

/* Outfitting (opcode 0x09) accessors — the FOURTH interpretation of the 5
 * dwords (quirk #85): town in the low byte of w[2] with the DIRECTION in bit 31
 * (set = remove ship->office), the ship at w[3], the count at w[4]; the fitting
 * TYPE / aux-mode selector is still op_amount() (w[1]). Read via op_make_outfit. */
static inline uint16_t op_outfit_town(const op_t *o)   { return (uint16_t)(o->w[2] & 0xffu); }
static inline int      op_outfit_remove(const op_t *o) { return (o->w[2] & 0x80000000u) != 0; }
static inline uint16_t op_outfit_ship(const op_t *o)   { return (uint16_t)o->w[3]; }
static inline uint32_t op_outfit_count(const op_t *o)  { return o->w[4]; }

/*
 * The ported gameplay opcodes (the trade-transaction family; FUN_00535760
 * cases). `partner` is the ship id (ship ops), convoy id (convoy ops), or
 * the office-owning merchant id (office ops); `owner` is the acting merchant
 * for convoy ops; office ops resolve the record via w->resolve_office.
 */
enum {
    OP_SHIP_SELL   = 0x01,   /* FUN_00537340 -> trade_op_sell           */
    OP_SHIP_BUY    = 0x02,   /* FUN_00537450 -> trade_op_buy            */
    OP_CONVOY_SELL = 0x19,   /* FUN_00539300(1) -> trade_op_convoy sell */
    OP_CONVOY_BUY  = 0x1a,   /* FUN_00539300(0) -> trade_op_convoy buy  */
    OP_OFFICE_SELL = 0x58,   /* FUN_0053d2b0 -> trade_op_office_sell    */
    OP_OFFICE_BUY  = 0x59,   /* FUN_0053d3c0 -> trade_op_office_buy     */
};

/*
 * The SECOND op family — the warehouse (ship/convoy <-> office) cargo
 * transfer (quirk #84). These RE-PURPOSE the record fields (partner@+8 /
 * good@+0xa / owner@+0xc / dir@+0xe byte — read via the op_xfer_* accessors,
 * NOT op_good/op_partner/op_town), so a record can only be decoded once its
 * opcode picks the family. Built by op_make_transfer, dispatched to
 * warehouse.c. Opcode 0x09 is the ship OUTFITTING transfer (fittings + aux) —
 * a THIRD, distinct thing that is NOT a goods transfer (quirk #85): it uses a
 * FOURTH record layout (op_make_outfit / op_outfit_*) and dispatches to
 * outfitting.c, so its record must never be decoded with the op_xfer_* fields.
 */
enum {
    OP_XFER_SHIP   = 0x08,   /* FUN_00538100 -> warehouse_transfer_ship   */
    OP_XFER_FIT    = 0x09,   /* FUN_00538210 -> outfit_transfer           */
    OP_XFER_CONVOY = 0x1b,   /* FUN_005396b0 -> warehouse_transfer_convoy */
};

/* Opcodes below this go to the gameplay dispatcher (op_dispatch); >= this is
 * an engine/network control op handled by the Operations manager, not here. */
#define OP_SYNCED_MAX 0xc1

/*
 * Build a trade op record. Packs the fields at their retail offsets so the
 * accessors and op_dispatch see exactly what the window's FUN_004a8cf0 would
 * have submitted. `owner` matters only for convoy ops; `partner`'s meaning
 * follows the opcode (ship / convoy / office-merchant id).
 */
op_t op_make_trade(uint32_t opcode, int32_t amount, uint16_t good,
                   uint16_t partner, uint16_t owner, uint16_t town);

/*
 * Build a SECOND-family (warehouse transfer) op record. Packs partner (ship
 * or convoy idx) @+8, good @+0xa, owner @+0xc, dir @+0xe (byte: 0 = to office,
 * nonzero = to ship) — the layout the op_xfer_* accessors and warehouse.c
 * read. `owner` matters only for convoy ops.
 */
op_t op_make_transfer(uint32_t opcode, int32_t amount, uint16_t partner,
                      uint16_t good, uint16_t owner, uint8_t dir);

/*
 * Build an OUTFITTING (opcode 0x09) op record — the fourth field layout (quirk
 * #85): `amount` is the fitting TYPE (0..5) or >= OUTFIT_NFITTINGS for aux;
 * `town` goes in the low byte of w[2] with `strip` (nonzero = remove
 * ship->office) in bit 31; `ship` at w[3]; `count` at w[4]. Read by the
 * op_outfit_* accessors + op_amount, dispatched to outfitting.c.
 */
op_t op_make_outfit(int32_t amount, uint16_t ship, uint16_t town, int strip,
                    uint32_t count);

/* 1 if `opcode` has a ported handler in op_dispatch, 0 if it is a seam. */
int op_is_ported(uint32_t opcode);

/*
 * Dispatch one op (FUN_00535760). The six trade opcodes unpack their fields
 * and run the ported trade_op.c handler over `w`, mutating the world
 * (ship/convoy cargo, office stock, town stock, merchant gold) in place and
 * returning the internal units moved. Every other opcode is a seam: no world
 * change, returns 0. Office ops return 0 when w->resolve_office is NULL or
 * the lookup misses.
 */
int op_dispatch(const op_t *op, const trade_world_t *w);

/*
 * The queue itself: a FIFO of records (retail: the block list at
 * container+0x48, drained per world step). Grows by OPQ_BLOCK, mirroring the
 * retail per-block capacity.
 */
#define OPQ_BLOCK 0x34   /* records per block in retail (FUN_00543f10 cap) */

typedef struct {
    op_t *ops;
    int   count;
    int   cap;
} opq_t;

void opq_init(opq_t *q);
void opq_free(opq_t *q);

/*
 * Submit an op (FUN_0054aa70, single-player lock-free path -> FUN_00543f10
 * append). Copies the record by value onto the tail. A submit that can't
 * grow the buffer is dropped (retail returns without inserting on alloc
 * failure).
 */
void opq_submit(opq_t *q, const op_t *op);

/*
 * Drain the queue (the FUN_00546870 inner loop over opcodes < 0xc1):
 * dispatch every op present at entry, in FIFO order, then remove them.
 * Ops submitted by a handler during the drain are deferred to the next
 * drain (the count is snapshotted first), matching retail's submit-buffer /
 * drain-buffer split. Returns the number of ops dispatched.
 */
int opq_drain(opq_t *q, const trade_world_t *w);

#endif /* OPENMARE_OP_QUEUE_H */
