/*
 * worldstate.h — the save-state → runtime-model ADAPTER: populates the
 * ported runtime views (gameworld_t, ships_t, econ_town_t,
 * trade_merchant_t, the packed GAME_WORLD arrays) from a decompressed
 * `.pat` main state.
 *
 * This is the bridge the trade loop was waiting for: worldsave.{c,h}
 * deserializes the retail byte images (blocks 1-7, quirks #90-#95), and
 * this module maps them field-wise onto the idiomatic structs the
 * ported systems read (economy.c's price oracle, trade_op.c's
 * transactions, ships.c's cargo/load core, worldtick.c's date/clamp) —
 * turning the deterministic missav\ scenarios into playable state.
 *
 * In retail there is no such step: the deserializers write the live
 * records directly. The port keeps worldsave's byte images as the
 * ground-truth layer (byte-exact, 0xAFFE-oracle-validated) and converts
 * here, so a mapping bug stays isolated from a parsing bug. (Not
 * worldload.{c,h} — that is the M2 CPR-container → terrain-decoder
 * glue, a different layer.)
 *
 * What is mapped today (the economy slice):
 *   - gameworld_t: tick / clockword / counts / cooldown + the packed
 *     towns / merchants / offices raw arrays (retail strides; embedded
 *     pointer slots stay zero);
 *   - econ_town_t[town_count]: stock / thresholds / specialty / flags;
 *   - trade_merchant_t[merchant_count]: gold / embargo;
 *   - ships_t: the full container — every ship_t field with a retail
 *     offset in ships.h's map, the convoys, the storm registry, the
 *     list heads; owned routes become ship_route_t. Shared town-to-town
 *     routes stay NULL (retail re-solves them from the nav mesh — the
 *     documented worldsave_ships_read seam), matching ships.c's "route
 *     == NULL means none" convention.
 * NOT mapped yet: the townext/AI-trader records, the pending-op queue
 * and timer wheel, the AI players, the names block, office CONTENTS
 * beyond the packed raws — all still parsed (the chain must validate
 * end-to-end) and freed; wire them when a ported system reads them.
 */
#ifndef OPENMARE_WORLDSTATE_H
#define OPENMARE_WORLDSTATE_H

#include "worldsave.h"
#include "worldtick.h"
#include "economy.h"
#include "trade_op.h"
#include "ships.h"
#include "mtrack.h"

typedef struct {
    unsigned          ver;            /* .pat version (0x82 missions,
                                       * 0x85 retail autosaves) */

    gameworld_t       gw;             /* .towns/.merchants/.offices point
                                       * at the packed arrays below */
    uint8_t          *towns_raw;      /* [town_count][0x9f8] */
    uint8_t          *merchants_raw;  /* [merchant_count][0x650] */
    uint8_t          *offices_raw;    /* [office capacity][0x44c] */

    econ_town_t      *econ;           /* [town_count] */
    trade_merchant_t *tmerch;         /* [merchant_count] */

    ships_t           ships;
    ship_route_t     *routes;         /* [ships_size] backing store for
                                       * ship->route */

    mtrack_t          mtrack;         /* the daily merchant office-presence
                                       * tracker state (GAME_WORLD+0xe8 SUBOBJ
                                       * + the +0x6c town-distance matrix);
                                       * consumed by mtrack.c (FUN_00535450) */
} worldstate_t;

/*
 * Populate *ws from a DECOMPRESSED `.pat` stream (savegame_decompress
 * output; `dec`/`len` the whole member). Runs the complete worldsave
 * block chain internally — the stream must parse end-to-end (all 12
 * shipped missav fixtures and the retail autosave do). Returns 1 on
 * success; on failure returns 0 with *ws freed/zeroed. Free with
 * worldstate_free.
 */
int worldstate_from_pat(worldstate_t *ws, const uint8_t *dec, size_t len);
void worldstate_free(worldstate_t *ws);

/*
 * Build the trade_world_t slice over a loaded world (the bookkeeping
 * and office seams left NULL — wire trade_book.c / office.c on top as
 * their tests do). `sell_scarcity` is the difficulty scale (1.0 =
 * normal). The returned struct borrows *ws — keep ws alive.
 */
trade_world_t worldstate_trade_world(worldstate_t *ws, float sell_scarcity);

#endif /* OPENMARE_WORLDSTATE_H */
