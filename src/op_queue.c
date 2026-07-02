/*
 * op_queue.c — the synced-Operation queue + dispatcher. See op_queue.h for
 * the faithful boundary and docs/findings/trade-window.md §"The transaction
 * path" for the RE. Ports FUN_0054aa70/FUN_00543f10 (submit) and the trade
 * slice of FUN_00535760 (dispatch).
 */
#include "op_queue.h"
#include "warehouse.h"
#include "outfitting.h"

#include <stdlib.h>
#include <string.h>

op_t op_make_trade(uint32_t opcode, int32_t amount, uint16_t good,
                   uint16_t partner, uint16_t owner, uint16_t town)
{
    op_t o;
    o.w[0] = opcode;
    o.w[1] = (uint32_t)amount;
    o.w[2] = (uint32_t)good | ((uint32_t)partner << 16);   /* good@8, partner@0xa */
    o.w[3] = (uint32_t)owner | ((uint32_t)town << 16);     /* owner@0xc, town@0xe */
    o.w[4] = 0;
    return o;
}

op_t op_make_transfer(uint32_t opcode, int32_t amount, uint16_t partner,
                      uint16_t good, uint16_t owner, uint8_t dir)
{
    op_t o;
    o.w[0] = opcode;
    o.w[1] = (uint32_t)amount;
    o.w[2] = (uint32_t)partner | ((uint32_t)good << 16);   /* partner@8, good@0xa */
    o.w[3] = (uint32_t)owner | ((uint32_t)dir << 16);      /* owner@0xc, dir@0xe */
    o.w[4] = 0;
    return o;
}

op_t op_make_outfit(int32_t amount, uint16_t ship, uint16_t town, int strip,
                    uint32_t count)
{
    op_t o;
    o.w[0] = OP_XFER_FIT;
    o.w[1] = (uint32_t)amount;                             /* type / aux mode @4 */
    o.w[2] = (uint32_t)town | (strip ? 0x80000000u : 0u);  /* town@8 (byte), dir@bit31 */
    o.w[3] = ship;                                         /* ship @0xc (dword) */
    o.w[4] = count;                                        /* count @0x10 */
    return o;
}

int op_is_ported(uint32_t opcode)
{
    switch (opcode) {
    case OP_SHIP_SELL:
    case OP_SHIP_BUY:
    case OP_CONVOY_SELL:
    case OP_CONVOY_BUY:
    case OP_OFFICE_SELL:
    case OP_OFFICE_BUY:
    case OP_XFER_SHIP:
    case OP_XFER_FIT:
    case OP_XFER_CONVOY:
        return 1;
    default:
        return 0;
    }
}

int op_dispatch(const op_t *op, const trade_world_t *w)
{
    /* Retail dispatches these six cases straight to the handler with no
     * pre-check — each ported handler self-validates its ids/gates. */
    switch (op_opcode(op)) {
    case OP_SHIP_SELL:
        return trade_op_sell(w, op_partner(op), op_good(op), op_amount(op),
                             op_town(op));
    case OP_SHIP_BUY:
        return trade_op_buy(w, op_partner(op), op_good(op), op_amount(op),
                            op_town(op));
    case OP_CONVOY_SELL:
    case OP_CONVOY_BUY: {
        uint16_t owner = op_owner(op);
        /* retail gates the FULL u16 owner (`*(u16*)(op+0xc) < merchant_count`)
         * before use; guard here so the u8 narrowing below can't alias a high
         * owner onto a valid low merchant. */
        if (owner >= w->merchant_count)
            return 0;
        return trade_op_convoy(w, op_partner(op), (uint8_t)owner, op_good(op),
                               op_amount(op), op_town(op),
                               op_opcode(op) == OP_CONVOY_SELL);
    }
    case OP_OFFICE_SELL:
    case OP_OFFICE_BUY: {
        /* the office record lookup FUN_005308a0(merchant, town) is a seam;
         * partner carries the merchant id for office ops. */
        trade_office_t *office;
        if (!w->resolve_office)
            return 0;
        office = w->resolve_office(w->office_ctx, op_partner(op), op_town(op));
        if (!office)
            return 0;
        return (op_opcode(op) == OP_OFFICE_SELL)
                   ? trade_op_office_sell(w, office, op_good(op), op_amount(op))
                   : trade_op_office_buy(w, office, op_good(op), op_amount(op));
    }
    case OP_XFER_SHIP:
        /* second family: partner@+8, good@+0xa, dir@+0xe — the handler
         * resolves the ship's own office through w->resolve_office itself. */
        return warehouse_transfer_ship(w, op_xfer_partner(op), op_xfer_good(op),
                                       op_amount(op), op_xfer_dir(op));
    case OP_XFER_CONVOY: {
        uint16_t owner = op_xfer_owner(op);
        /* gate the FULL u16 owner before the u8 narrowing (as retail does),
         * so a high owner can't alias onto a valid low merchant. */
        if (owner >= w->merchant_count)
            return 0;
        return warehouse_transfer_convoy(w, op_xfer_partner(op), (uint8_t)owner,
                                         op_xfer_good(op), op_amount(op),
                                         op_xfer_dir(op));
    }
    case OP_XFER_FIT:
        /* the OUTFITTING transfer: a FOURTH record layout (op_outfit_*) — the
         * ship resolves its own office through w->resolve_office in the handler. */
        return outfit_transfer(w, op_outfit_ship(op), op_outfit_town(op),
                               op_amount(op), op_outfit_remove(op),
                               (int)op_outfit_count(op));
    default:
        return 0;   /* seam: every other 0x0..0xc0 handler is unported */
    }
}

void opq_init(opq_t *q)
{
    q->ops   = NULL;
    q->count = 0;
    q->cap   = 0;
}

void opq_free(opq_t *q)
{
    free(q->ops);
    q->ops   = NULL;
    q->count = 0;
    q->cap   = 0;
}

void opq_submit(opq_t *q, const op_t *op)
{
    if (q->count == q->cap) {
        int   ncap = q->cap + OPQ_BLOCK;
        op_t *n    = realloc(q->ops, (size_t)ncap * sizeof(op_t));
        if (!n)
            return;              /* alloc failed: drop the op (retail returns) */
        q->ops = n;
        q->cap = ncap;
    }
    q->ops[q->count++] = *op;
}

int opq_drain(opq_t *q, const trade_world_t *w)
{
    int n = q->count;   /* snapshot: handler-submitted ops defer to next drain */
    int i;

    for (i = 0; i < n; i++) {
        op_t op = q->ops[i];   /* copy out first — a re-entrant submit may
                                * realloc q->ops from under us */
        op_dispatch(&op, w);
    }

    /* remove the n we processed; keep anything a handler appended */
    if (q->count > n)
        memmove(q->ops, q->ops + n, (size_t)(q->count - n) * sizeof(op_t));
    q->count -= n;
    return n;
}
