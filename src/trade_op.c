/*
 * trade_op.c — the buy/sell trade transaction. See trade_op.h for the
 * faithful boundary and docs/findings/trade-window.md §"The transaction
 * path" for the RE. Ports FUN_00537340 (sell) and FUN_00537450 (buy).
 */
#include "trade_op.h"

static ship_t *tw_ship(const trade_world_t *w, uint16_t id)
{
    return (id < w->ships->ships_size) ? &w->ships->ships[id] : NULL;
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
    ship_t *ship = tw_ship(w, ship_id);
    econ_town_t *town;
    int32_t *cargo;
    int gold;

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
        w->record_sale(w->book_ctx, town_id, good, gold, amount);
    town->stock[good] += amount;
    return amount;
}

int trade_op_buy(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                 int amount, uint16_t town_id)
{
    ship_t *ship = tw_ship(w, ship_id);
    econ_town_t *town;
    trade_merchant_t *merch;
    int free_hold, avail, cost;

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
        int unit;
        if (avail < 0)                   /* over capacity: nothing fits */
            return 0;
        unit = econ_barrel_flag[good] ? 200 : 2000;  /* whole barrel / load */
        avail = (avail / unit) * unit;
        amount = avail;
    }

    /* price; if short of gold, solve for the largest amount that fits */
    cost = econ_price_buy(good, town, amount);
    if (merch->gold < cost)
        econ_solve_affordable(good, town, merch->gold, &cost, &amount);

    if (amount > 0) {
        merch->gold -= cost;
        ship_add_cargo(w->ships, ship_id, good, amount, cost);
        ship_reweigh(w->ships, ship_id);
        town->stock[good] -= amount;
        if (w->record_purchase)
            w->record_purchase(w->book_ctx, town_id, good, cost, amount);
        return amount;
    }
    return 0;
}
