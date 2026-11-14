/*
 * trade_op.c — the buy/sell trade transaction. See trade_op.h for the
 * faithful boundary and docs/findings/trade-window.md §"The transaction
 * path" for the RE. Ports FUN_00537340 (sell) and FUN_00537450 (buy).
 */
#include "trade_op.h"
#include "x87.h"

static ship_t *tw_ship(const trade_world_t *w, uint16_t id)
{
    return (id < w->ships->ships_size) ? &w->ships->ships[id] : NULL;
}

/* round `x` DOWN to a whole trade unit for `good` (200 barrel / 2000 load) —
 * the reciprocal-multiply the retail handlers all inline (0x51eb851f / 0x10624dd3). */
static int round_down_unit(uint16_t good, int x)
{
    int unit = econ_barrel_flag[good] ? 200 : 2000;
    return (x / unit) * unit;
}

/* embargo gate: only merchant owners (owner < merchant_count) can be
 * embargoed — fleet/neutral owners bypass it (retail: the check is guarded
 * by `owner < DAT_006de4aa`). */
static int tw_embargoed(const trade_world_t *w, const ship_t *ship,
                        uint16_t town_id)
{
    if (ship->owner >= w->merchant_count)
        return 0;
    return (w->merchants[ship->owner].embargo & (1u << (town_id & 0x1f))) != 0;
}

int trade_op_sell(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                  int amount, uint16_t town_id)
{
    int32_t a = amount;
    return trade_op_sell_op(w, ship_id, good, &a, town_id);
}

int trade_op_sell_op(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                     int32_t *op_amount, uint16_t town_id)
{
    ship_t *ship = tw_ship(w, ship_id);
    econ_town_t *town;
    int32_t *cargo;
    int gold, amount = *op_amount;

    if (!ship || town_id >= w->town_count || good >= ECON_NGOODS)
        return 0;                        /* DEVIATION: bound-check the ids */
    if (ship->owner >= w->merchant_count)
        return 0;                        /* only merchant-owned ships trade;
                                          * retail credits merchant[owner]
                                          * unconditionally (OOB for fleets,
                                          * which never reach the window) */
    if (tw_embargoed(w, ship, town_id))
        return 0;

    town = &w->towns[town_id];

    /* clamp the requested amount to what the ship actually carries */
    cargo = &ship->wares[good];
    if (*cargo < amount) {
        amount = *cargo;
        *op_amount = amount;             /* retail: op+4 := the cargo (0 too) */
        *cargo = 0;
    } else {
        *cargo -= amount;
    }
    ship_reweigh(w->ships, ship_id);
    ship_mark_dirty(w->ships, ship_id, 4);

    /* price on PRE-sale stock, credit the owner, THEN raise town stock */
    gold = econ_price_sell(good, town, amount, w->sell_scarcity);
    w->merchants[ship->owner].gold += gold;
    if (w->record_sale)
        w->record_sale(w->book_ctx, ship->owner, town_id, good, gold, amount);
    town->stock[good] += amount;
    return amount;
}

int trade_op_buy(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                 int amount, uint16_t town_id)
{
    int32_t a = amount;
    return trade_op_buy_op(w, ship_id, good, &a, town_id);
}

int trade_op_buy_op(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                    int32_t *op_amount, uint16_t town_id)
{
    ship_t *ship = tw_ship(w, ship_id);
    econ_town_t *town;
    trade_merchant_t *merch;
    int free_hold, avail, cost, amount = *op_amount;

    if (!ship || town_id >= w->town_count || good >= ECON_NGOODS)
        return 0;
    if (ship->town != town_id)           /* the ship must be docked here */
        return 0;
    if (ship->owner >= w->merchant_count)
        return 0;
    if (tw_embargoed(w, ship, town_id))
        return 0;

    town  = &w->towns[town_id];
    merch = &w->merchants[ship->owner];

    /* clamp to free hold and to the town's stock (both PRE-buy) */
    free_hold = ship_reweigh(w->ships, ship_id);
    avail = free_hold;
    if (town->stock[good] < avail)
        avail = town->stock[good];
    if (avail < amount) {
        if (avail < 0)                   /* over capacity: nothing fits */
            return 0;
        amount = round_down_unit(good, avail);   /* whole barrel / load */
        *op_amount = amount;             /* retail: op+4 := the clamp (0 too) */
    }

    /* price; if short of gold, solve for the largest amount that fits */
    cost = econ_price_buy(good, town, amount);
    if (merch->gold < cost) {
        econ_solve_affordable(good, town, merch->gold, &cost, &amount);
        *op_amount = amount;             /* retail solves in place on op+4: 0 when nothing fits */
    }

    if (amount > 0) {
        merch->gold -= cost;
        ship_add_cargo(w->ships, ship_id, good, amount, cost);
        ship_reweigh(w->ships, ship_id);
        town->stock[good] -= amount;
        if (w->record_purchase)
            w->record_purchase(w->book_ctx, ship->owner, town_id, good, cost, amount);
        return amount;
    }
    return 0;
}

/* FUN_00539300 — a convoy trades with its moored town, distributing across
 * member ships owned by `owner`. See trade_op.h for the SELL-once /
 * BUY-per-member split and quirk #83 (the buy's 32-bit inline shrink). */
int trade_op_convoy(const trade_world_t *w, uint16_t convoy_id, uint8_t owner,
                    uint16_t good, int amount, uint16_t town_id, int sell)
{
    ships_t     *s = w->ships;
    ship_t      *ships = s->ships;
    convoy_t    *cv;
    econ_town_t *town;
    uint16_t     m;
    int          moved = 0;

    if (convoy_id >= s->convoys_size || good >= ECON_NGOODS ||
        owner >= w->merchant_count)
        return 0;
    if (town_id >= w->town_count)        /* DEVIATION: bound the town index */
        return 0;
    cv = &s->convoys[convoy_id];
    if (cv->town != town_id)             /* the convoy must be moored here */
        return 0;
    town = &w->towns[town_id];

    if (sell) {
        /* dump `amount` across members in list order, whole hold at a time */
        int remaining = amount, gold;
        m = cv->members;
        while (m < s->ships_size) {
            if (remaining < 1)
                break;
            if (ships[m].owner == owner) {
                int avail = ships[m].wares[good], sold;
                if (remaining < avail) {
                    ships[m].wares[good] = avail - remaining;
                    sold = remaining;
                    remaining = 0;
                } else {
                    ships[m].wares[good] = 0;
                    sold = avail;
                    remaining -= avail;
                }
                moved += sold;
                ship_reweigh(s, m);
                ships[m].dirty |= 4u;    /* cargo-changed; convoy dirtied once below */
            }
            m = ships[m].next;
        }
        /* price the whole quantity through the curve ONCE (retail runs this
         * unconditionally — moved==0 just prices 0 and books a 0) */
        gold = econ_price_sell(good, town, moved, w->sell_scarcity);
        w->merchants[owner].gold += gold;
        if (w->record_sale)
            w->record_sale(w->book_ctx, owner, town_id, good, gold, moved);
        town->stock[good] += moved;
        cv->flags32 |= 4u;
        return moved;
    } else {
        trade_merchant_t *merch = &w->merchants[owner];
        int budget, total_hold = 0, keep_going = 1;

        if (merch->gold <= 0)
            return 0;

        /* pass 1: total free hold across the owner's members */
        for (m = cv->members; m < s->ships_size; m = ships[m].next) {
            int fh;
            if (ships[m].owner != owner)
                continue;
            fh = ship_reweigh(s, m);
            if (fh > 0)
                total_hold += fh;
        }
        budget = amount;
        if (total_hold < budget)      budget = total_hold;
        if (town->stock[good] < budget) budget = town->stock[good];

        /* pass 2: buy per member until the budget or the money runs out */
        m = cv->members;
        while (m < s->ships_size) {
            if (ships[m].owner == owner) {
                int chunk = ship_reweigh(s, m);   /* this member's free hold */
                int cost;
                if (budget < chunk) { keep_going = 0; chunk = budget; }
                if (chunk > 0) {
                    cost = econ_price_buy(good, town, chunk);
                    if (merch->gold < cost) {     /* inline 32-bit shrink (quirk #83) */
                        keep_going = 0;
                        do {
                            int32_t prod = (int32_t)((uint32_t)merch->gold *
                                                     (uint32_t)chunk);
                            chunk = round_down_unit(good, prod / cost);
                            cost  = econ_price_buy(good, town, chunk);
                        } while (merch->gold < cost);
                    }
                    chunk = round_down_unit(good, chunk);
                    if (chunk > 0 && cost >= 0) {
                        if (w->record_purchase)
                            w->record_purchase(w->book_ctx, owner, town_id, good, cost, chunk);
                        merch->gold      -= cost;
                        town->stock[good] -= chunk;
                        ship_add_cargo(s, m, good, chunk, cost);
                        budget -= chunk;
                        moved  += chunk;
                        ship_reweigh(s, m);
                        cv->flags32 |= 4u;
                    }
                }
            }
            if (!keep_going)
                break;
            m = ships[m].next;
        }
        return moved;
    }
}

/* FUN_005007a0 — the office's add-cargo: fold `cost` into the running average
 * purchase price for `good`. Unlike the ship's, it does NOT re-round the hold
 * (the office buy rounds the amount before calling). */
void office_add_cargo(trade_office_t *o, uint16_t good, int amount, int cost)
{
    int old   = o->stock[good];
    int total = old + amount;
    o->stock[good] = total;
    if (total > 0) {
        /* retail (x87.h): fld m32 avg; fstp m64; fild old; fstp m64; fld; fmul m64; fstp m64; fild cost;
         * fstp m64; fld; fadd m64; fstp m64; fild total; fstp m64; fld; fdiv m64; fstp m32 — double
         * intermediates (oracle-verified, rhost.py oracle office_add_cargo) */
        long double t = spill64((long double)old * o->avg_price[good]);
        t = spill64((long double)cost + t);
        o->avg_price[good] = spill32(t / total);
    }
}

/* FUN_0053d2b0 — the office sells its own stock into its town's market.
 * Retail reads two towns: the op's town (op+14) prices the sale and books it; the office's own town
 * (office+0x2c6) is where the stock lands (equal in normal use: the op is built for the office's town).
 * The holdings clamp is stored back into the op record (op+4) — `*op_amount`. */
int trade_op_office_sell_op(const trade_world_t *w, trade_office_t *office,
                            uint16_t good, int32_t *op_amount, uint16_t town_id)
{
    int amount = *op_amount, avail;

    if (good >= ECON_NGOODS || amount <= 0)
        return 0;
    avail = office->stock[good];
    if (avail < amount)                  /* clamp to holdings (retail: no rounding) */
        *op_amount = amount = avail;
    if (office->town >= w->town_count)    /* nothing moves without a valid town */
        return 0;

    /* gold credit + sale bookkeeping only for a real-merchant owner; retail
     * moves the stock regardless (a fleet-owned office just isn't paid) */
    if (office->owner < w->merchant_count) {
        if (town_id >= w->town_count)    /* DEVIATION: retail trusts the op's town */
            return 0;
        int gold = econ_price_sell(good, &w->towns[town_id], amount, w->sell_scarcity);
        w->merchants[office->owner].gold += gold;
        if (w->record_sale)
            w->record_sale(w->book_ctx, office->owner, town_id, good, gold, amount);
    }
    office->stock[good] -= amount;
    w->towns[office->town].stock[good] += amount;
    return amount > 0 ? amount : 0;
}

int trade_op_office_sell(const trade_world_t *w, trade_office_t *office,
                         uint16_t good, int amount)
{
    int32_t a = amount;
    return trade_op_office_sell_op(w, office, good, &a, office->town);
}

/* FUN_0053d3c0 — the office buys from its town's market into its warehouse. The op's town (op+14)
 * gives the stock clamp, the price and the solve; the office's town (office+0x2c6) loses the stock and
 * books the purchase. The clamp and the solver store into the op record (op+4) — `*op_amount`. */
int trade_op_office_buy_op(const trade_world_t *w, trade_office_t *office,
                           uint16_t good, int32_t *op_amount, uint16_t town_id)
{
    econ_town_t      *town;
    trade_merchant_t *merch;
    int stock, cost, amount = *op_amount;

    if (good >= ECON_NGOODS || amount <= 0)
        return 0;
    if (town_id >= w->town_count || office->town >= w->town_count ||   /* DEVIATION: bound the  */
        office->owner >= w->merchant_count)                             /* indices retail trusts */
        return 0;
    town  = &w->towns[town_id];
    merch = &w->merchants[office->owner];

    stock = town->stock[good];
    if (stock < amount)                        /* clamp to town stock (whole units) */
        *op_amount = amount = round_down_unit(good, stock);

    cost = econ_price_buy(good, town, amount);
    if (merch->gold < cost) {                  /* retail solves in place on op+4 */
        econ_solve_affordable(good, town, merch->gold, &cost, &amount);
        *op_amount = amount;
        if (amount <= 0)
            return 0;
    }
    /* affordable as-is commits even when amount == 0 (a faithful no-op) */
    office_add_cargo(office, good, amount, cost);
    w->towns[office->town].stock[good] -= amount;
    merch->gold -= cost;
    if (w->record_purchase)
        w->record_purchase(w->book_ctx, office->owner, office->town, good, cost, amount);
    return amount > 0 ? amount : 0;
}

int trade_op_office_buy(const trade_world_t *w, trade_office_t *office,
                        uint16_t good, int amount)
{
    int32_t a = amount;
    return trade_op_office_buy_op(w, office, good, &a, office->town);
}
