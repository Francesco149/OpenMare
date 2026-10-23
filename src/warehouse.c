/*
 * warehouse.c — the ship/convoy <-> office (Kontor) cargo transfer. See
 * warehouse.h for the faithful boundary and docs/findings/trade-window.md
 * §"Two op families" for the RE. Ports FUN_00538100 (ship) and FUN_005396b0
 * (convoy). No gold, no price curve — goods keep their running-average
 * valuation as they move.
 */
#include "warehouse.h"
#include "x87.h"

/* round `x` DOWN to a whole trade unit for `good`: 200 barrel / 2000 load, or
 * 10 for the ware SUPPLY slots 20..23 (mirrors ships.c's ship_ware_unit). The
 * supply slots ARE window-built for a warehouse op after all — block A of the
 * trade-window handler (trade_window.c trade_window_build_office_goods_op)
 * builds opcode-8 transfers for goods 20..23 in the ×10 unit, correcting the
 * earlier assumption that only goods 0..19 reach here (quirk #87). */
static int wh_unit(uint16_t good)
{
    if (good >= ECON_NGOODS)             /* supply slots 20..23: the ×10 unit */
        return 10;
    return econ_barrel_flag[good] ? 200 : 2000;
}

/* FUN_004ff6f0 — the office's per-UNIT add-cargo: fold the incoming units at
 * `unit_price` into the office's running average for `good`. The SIBLING of
 * trade_op.c's office_add_cargo (FUN_005007a0), which folds a total cost; this
 * one takes a per-unit price (the sender already tracks one) and, like it,
 * neither re-rounds the stock nor marks anything dirty (the office isn't a
 * ship). No-op on a non-positive amount (retail's `if (0 < amount)`). */
void office_stow_cargo(trade_office_t *o, uint16_t good, int amount,
                       float unit_price)
{
    int old = o->stock[good];

    if (amount <= 0)
        return;
    if (old > 0) {
        int total = old + amount;
        o->stock[good] = total;
        /* retail (x87.h): fild old; fstp m64; fld m32 avg; fmul m64; fstp m64; fild amount; fstp m32
         * (the amount rounds to float32); fld; fmul m32 unit; fadd m64; fstp m64; fild total; fstp m64;
         * fld; fdiv m64; fstp m32 (oracle-verified, rhost.py oracle office_stow_cargo) */
        long double t = spill64((long double)o->avg_price[good] * old);
        t = spill64((long double)spill32(amount) * unit_price + t);
        o->avg_price[good] = spill32(t / total);
    } else {
        o->stock[good]     = amount;
        o->avg_price[good] = unit_price;
    }
}

int warehouse_transfer_ship(const trade_world_t *w, uint16_t ship_id,
                            uint16_t good, int amount, int office_to_ship)
{
    ships_t        *s = w->ships;
    ship_t         *ship;
    trade_office_t *office;
    int             moved;

    if (ship_id >= s->ships_size || good >= TRADE_NWARES)   /* retail: good < 0x18 */
        return 0;
    ship = &s->ships[ship_id];
    if (ship->status >= 4)               /* must be in port */
        return 0;
    if (!w->resolve_office)              /* seam unwired */
        return 0;
    office = w->resolve_office(w->office_ctx, ship->owner, ship->town);
    if (!office)
        return 0;

    amount = amount < 0 ? -amount : amount;   /* retail negates a negative */

    if (!office_to_ship) {               /* ship -> office (deposit) */
        int have = ship->wares[good];
        if (amount > have)               /* clamp to what the ship holds */
            amount = have;
        ship->wares[good] = have - amount;
        office_stow_cargo(office, good, amount, ship->avg_price[good]);
    } else {                             /* office -> ship (withdraw) */
        int free_hold = ship_reweigh(s, ship_id);
        int stock;
        if (amount > free_hold)          /* clamp to free hold (floored at 0) */
            amount = free_hold > 0 ? free_hold : 0;
        stock = office->stock[good];
        if (amount >= stock)             /* clamp to office stock */
            amount = stock;
        ship_stow_cargo(s, ship_id, good, amount, office->avg_price[good]);
        office->stock[good] -= amount;
    }
    moved = amount;

    ship_reweigh(s, ship_id);
    ship_mark_dirty(s, ship_id, 4);
    return moved;
}

int warehouse_transfer_convoy(const trade_world_t *w, uint16_t convoy_id,
                              uint8_t owner, uint16_t good, int amount,
                              int office_to_ship)
{
    ships_t        *s     = w->ships;
    ship_t         *ships = s->ships;
    convoy_t       *cv;
    trade_office_t *office;
    int             remaining, moved = 0;
    uint16_t        m;

    if (convoy_id >= s->convoys_size || good >= TRADE_NWARES ||
        owner >= w->merchant_count)      /* retail gates the full-u16 owner */
        return 0;
    cv = &s->convoys[convoy_id];
    if (!w->resolve_office)
        return 0;
    office = w->resolve_office(w->office_ctx, owner, cv->town);
    if (!office)
        return 0;

    remaining = amount < 0 ? -amount : amount;

    if (!office_to_ship) {               /* members -> office (deposit) */
        for (m = cv->members; m < s->ships_size; m = ships[m].next) {
            int have;
            if (ships[m].owner != owner)
                continue;
            have = ships[m].wares[good];
            if (have >= remaining) {     /* last member: give exactly the rest */
                ships[m].wares[good] = have - remaining;
                office_stow_cargo(office, good, remaining, ships[m].avg_price[good]);
                ship_reweigh(s, m);
                ships[m].dirty |= 4u;
                moved += remaining;
                return moved;
            }
            /* dump this member's whole hold, carry on */
            office_stow_cargo(office, good, have, ships[m].avg_price[good]);
            ships[m].wares[good] = 0;
            ship_reweigh(s, m);
            ships[m].dirty |= 4u;
            remaining -= have;
            moved     += have;
        }
        return moved;
    } else {                             /* office -> members (withdraw) */
        int stock = office->stock[good];
        int unit  = wh_unit(good);
        if (stock == 0)
            return 0;
        if (remaining > stock)           /* clamp to office stock up front */
            remaining = stock;
        for (m = cv->members; m < s->ships_size; m = ships[m].next) {
            int free_hold, fill;
            if (ships[m].owner != owner)
                continue;
            free_hold = ship_reweigh(s, m);
            if (free_hold < 0)
                free_hold = 0;
            if (free_hold < unit)        /* can't fit even one whole unit */
                continue;
            if (free_hold >= remaining) {   /* last member: give the rest whole */
                ship_stow_cargo(s, m, good, remaining, office->avg_price[good]);
                ship_reweigh(s, m);
                ships[m].dirty |= 4u;
                office->stock[good] -= remaining;
                moved += remaining;
                return moved;
            }
            fill = (free_hold / unit) * unit;   /* whole-unit fill */
            ship_stow_cargo(s, m, good, fill, office->avg_price[good]);
            ship_reweigh(s, m);
            ships[m].dirty |= 4u;
            office->stock[good] -= fill;
            remaining -= fill;
            moved     += fill;
        }
        return moved;
    }
}
