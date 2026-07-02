/*
 * outfitting.c — the ship OUTFITTING transfer (opcode 0x09, FUN_00538210).
 * See outfitting.h for the faithful boundary and docs/findings/trade-window.md
 * §"Two op families" for the RE. Moves ship fittings (equipment[24]) and
 * auxiliary units (aux_hold) to/from the office's fitting inventory with no
 * gold and no price curve.
 */
#include "outfitting.h"

/*
 * Retail clamps a requested count against a divided capacity with an UNSIGNED
 * compare (jbe/jae) of a SIGNED division (idiv) — so a NEGATIVE capacity (an
 * over-full ship, free hold < 0) reinterprets as a huge unsigned and does NOT
 * clamp the count down (quirk #86). This helper reproduces that exactly:
 * `cap`/`divisor` is the signed idiv, and the min is unsigned.
 */
static uint32_t clamp_by_div(uint32_t count, int32_t cap, int32_t divisor)
{
    uint32_t q = (uint32_t)(cap / divisor);   /* signed idiv, then reinterpret */
    return count < q ? count : q;             /* unsigned min */
}

int outfit_transfer(const trade_world_t *w, uint16_t ship_id, uint16_t town,
                    int amount, int strip, int count)
{
    ships_t        *s = w->ships;
    ship_t         *ship;
    trade_office_t *office;
    uint32_t        cnt = (uint32_t)count;
    int             moved = 0;
    int             i;

    /* gates (FUN_00538210 prologue) */
    if (town >= w->town_count)
        return 0;
    if (ship_id >= s->ships_size)
        return 0;
    ship = &s->ships[ship_id];
    if (ship->status >= 4)                     /* must be in port */
        return 0;
    if (town != ship->town)                    /* op's town byte must match ship's */
        return 0;
    if (!w->resolve_office)
        return 0;
    office = w->resolve_office(w->office_ctx, ship->owner, ship->town);
    if (!office)
        return 0;

    if (!strip) {
        /* ================= INSTALL: office -> ship ================= */
        if ((uint32_t)amount >= OUTFIT_NFITTINGS) {
            /* auxiliary: n = min(count, free_hold/10, office aux pool). Each aux
             * unit costs 10 hold; the pool is a plain count. */
            int32_t  free = ship_reweigh(s, ship_id);
            uint32_t n    = clamp_by_div(cnt, free, 10);
            if ((uint32_t)office->aux_pool < n)
                n = (uint32_t)office->aux_pool;
            ship->aux_hold   = (uint16_t)(ship->aux_hold + (uint16_t)n);
            office->aux_pool -= (int32_t)(n & 0xffffu);   /* retail masks 16 bits */
            moved = (int)n;
        } else {
            /* fitting install, `amount` is the fitting type 0..5 */
            int32_t weight = ship_fitting_weight[amount];
            int32_t free;
            /* clamp to what the office stocks, then to what the hold can bear */
            cnt  = clamp_by_div(cnt, office->fitting_stock[amount], weight);
            free = ship_reweigh(s, ship_id);
            cnt  = clamp_by_div(cnt, free, weight);

            if (weight < 2000) {
                /* LIGHT: pass 1 fills even slots whose odd partner is the
                 * light-mount marker 7 (the 7 is left in place); pass 2 fills
                 * any remaining empty (0xff) slot. */
                for (i = 0; i < 24 && cnt; i += 2) {
                    if (ship->equipment[i] == 0xff && ship->equipment[i + 1] == 7) {
                        office->fitting_stock[amount] -= weight;
                        ship->equipment[i] = (uint8_t)amount;
                        cnt--; moved++;
                    }
                }
                for (i = 0; i < 24 && cnt; i++) {
                    if (ship->equipment[i] == 0xff) {
                        office->fitting_stock[amount] -= weight;
                        ship->equipment[i] = (uint8_t)amount;
                        cnt--; moved++;
                    }
                }
            } else {
                /* HEAVY: claim a fully-free even+odd PAIR, writing the type into
                 * the even half and the paired-occupied sentinel 6 into the odd. */
                for (i = 0; i < 24 && cnt; i += 2) {
                    if (ship->equipment[i] == 0xff && ship->equipment[i + 1] == 0xff) {
                        office->fitting_stock[amount] -= weight;
                        ship->equipment[i]     = (uint8_t)amount;
                        ship->equipment[i + 1] = 6;
                        cnt--; moved++;
                    }
                }
            }
        }
    } else {
        /* ================= REMOVE: ship -> office ================= */
        /* convoy-integrity gate: the leader of a valid convoy can't be stripped
         * unless the convoy is flagged all-same-owner (flags & 2). */
        uint16_t cv = ship->convoy;
        if (cv < s->convoys_size && s->convoys[cv].leader == ship_id &&
            (s->convoys[cv].flags & 2) == 0)
            return 0;

        if ((uint32_t)amount >= OUTFIT_NFITTINGS) {
            /* auxiliary remove: return min(count, aux) to the office pool */
            uint16_t aux = ship->aux_hold;
            if (cnt < (uint32_t)aux) {
                ship->aux_hold    = (uint16_t)(aux - (uint16_t)cnt);
                office->aux_pool += (int32_t)cnt;
                moved = (int)cnt;
            } else {
                office->aux_pool += aux;
                ship->aux_hold    = 0;
                moved = aux;
            }
        } else {
            int32_t weight = ship_fitting_weight[amount];
            if (weight >= 2000) {
                /* HEAVY remove: scan high->low, clear the even slot AND its
                 * paired odd half, return the weight to the office. */
                for (i = 23; i >= 0 && cnt; i--) {
                    if (ship->equipment[i] == amount) {
                        ship->equipment[i] = 0xff;
                        if (i + 1 < 24)              /* DEVIATION: bound-guard the
                                                     * pair (heavy types only live
                                                     * in even slots, so i+1<24 in
                                                     * all reachable states) */
                            ship->equipment[i + 1] = 0xff;
                        office->fitting_stock[amount] += weight;
                        cnt--; moved++;
                    }
                }
            } else {
                /* LIGHT remove: scan high->low, skipping an even slot that is
                 * the primary half of a heavy mount (odd partner == 6). Retail
                 * runs a SECOND, identical pass here that provably removes
                 * nothing pass A didn't (pass A clears every removable match
                 * before it can run) — omitted. */
                for (i = 23; i >= 0 && cnt; i--) {
                    if (ship->equipment[i] == amount &&
                        ((i & 1) || ship->equipment[i | 1] != 6)) {
                        ship->equipment[i] = 0xff;
                        office->fitting_stock[amount] += weight;
                        cnt--; moved++;
                    }
                }
            }
        }
    }

    ship_mark_dirty(s, ship_id, 0x10);         /* FUN_00517770(0x10) */
    ship_reweigh(s, ship_id);                  /* FUN_005182b0 tail */
    return moved;
}
