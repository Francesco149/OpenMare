/*
 * xcheck.c — the PORT's prediction for a single trade Operation, computed by
 * the real src/trade_op.c over a live-read pre-trade state. Feed it the exact
 * numbers read from retail before a submit_op trade, and it prints the deltas
 * src/trade_op.c would produce — so a live submit can be cross-checked field
 * by field against the ported handler (the pm117 trade-wrapper live cross-check
 * of src/trade_op.c vs retail; findings/engine-actions.md). Driven by xtrade.py.
 *
 * Only the fields the office/ship trade handlers read are modeled; a single
 * town (index 0) + single merchant (index 0) + one office/ship suffice because
 * each op touches exactly one of each.
 *
 *   build (from tools/xcheck/): gcc -std=c11 -I ../../src xcheck.c \
 *              ../../src/economy.c ../../src/trade_op.c ../../src/ships.c \
 *              -o xcheck -lm
 *   run:   ./xcheck op=office_buy good=3 amount=200 town_stock=5000 \
 *              thr0=.. thr1=.. thr2=.. thr3=.. specialty=-1 flags=0x100 \
 *              office_stock=0 office_avg=0 gold=30000 scarcity=2.0
 *
 * Output: one JSON object {amount, cost, d_gold, d_town_stock, d_office_stock}.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "trade_op.h"

/* ── tiny key=value argv reader ─────────────────────────────────────────── */
static const char *argval(int argc, char **argv, const char *key)
{
    size_t klen = strlen(key);
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], key, klen) == 0 && argv[i][klen] == '=')
            return argv[i] + klen + 1;
    }
    return NULL;
}
static long argl(int argc, char **argv, const char *key, long dflt)
{
    const char *v = argval(argc, argv, key);
    return v ? strtol(v, NULL, 0) : dflt;
}
static double argf(int argc, char **argv, const char *key, double dflt)
{
    const char *v = argval(argc, argv, key);
    return v ? strtod(v, NULL) : dflt;
}

#define NTOWN 64
#define NMERCH 64

int main(int argc, char **argv)
{
    const char *op = argval(argc, argv, "op");
    if (!op) { fprintf(stderr, "need op=office_buy|office_sell|ship_buy|ship_sell\n"); return 2; }

    int   good     = (int)argl(argc, argv, "good", 0);
    int   amount   = (int)argl(argc, argv, "amount", 0);
    int   gold     = (int)argl(argc, argv, "gold", 0);
    float scarcity = (float)argf(argc, argv, "scarcity", ECON_SELL_SCARCITY_DEFAULT);

    /* one town, only good's row populated */
    static econ_town_t towns[NTOWN];
    memset(towns, 0, sizeof towns);
    towns[0].stock[good]  = (int)argl(argc, argv, "town_stock", 0);
    towns[0].thr[good][0] = (int)argl(argc, argv, "thr0", 0);
    towns[0].thr[good][1] = (int)argl(argc, argv, "thr1", 0);
    towns[0].thr[good][2] = (int)argl(argc, argv, "thr2", 0);
    towns[0].thr[good][3] = (int)argl(argc, argv, "thr3", 0);
    towns[0].specialty    = (uint8_t)argl(argc, argv, "specialty", 0xff);
    towns[0].flags        = (uint32_t)argl(argc, argv, "flags", ECON_TOWN_TRADES);

    static trade_merchant_t merchants[NMERCH];
    memset(merchants, 0, sizeof merchants);
    merchants[0].gold    = gold;
    merchants[0].embargo = (uint32_t)argl(argc, argv, "embargo", 0);

    trade_world_t w;
    memset(&w, 0, sizeof w);
    w.towns          = towns;
    w.town_count     = NTOWN;
    w.merchants      = merchants;
    w.merchant_count = NMERCH;
    w.sell_scarcity  = scarcity;
    w.ships          = NULL;    /* office ops never touch ships */

    int pre_town   = towns[0].stock[good];
    int pre_gold   = merchants[0].gold;
    int result_amt = 0, pre_hold = 0;

    if (strcmp(op, "office_buy") == 0 || strcmp(op, "office_sell") == 0) {
        trade_office_t office;
        memset(&office, 0, sizeof office);
        office.owner            = 0;
        office.town             = 0;
        office.stock[good]      = (int)argl(argc, argv, "office_stock", 0);
        office.avg_price[good]  = (float)argf(argc, argv, "office_avg", 0);
        pre_hold = office.stock[good];

        if (strcmp(op, "office_buy") == 0)
            result_amt = trade_op_office_buy(&w, &office, (uint16_t)good, amount);
        else
            result_amt = trade_op_office_sell(&w, &office, (uint16_t)good, amount);

        int d_gold   = merchants[0].gold - pre_gold;
        int d_town   = towns[0].stock[good] - pre_town;
        int d_office = office.stock[good] - pre_hold;
        printf("{\"amount\":%d,\"cost\":%d,\"d_gold\":%d,\"d_town_stock\":%d,"
               "\"d_office_stock\":%d,\"office_avg_after\":%.6f}\n",
               result_amt, -d_gold, d_gold, d_town, d_office,
               office.avg_price[good]);
        return 0;
    }

    if (strcmp(op, "ship_buy") == 0 || strcmp(op, "ship_sell") == 0) {
        /* one ship (index used = 0); the harness sets capacity + a single
         * cargo row so ship_reweigh's free-hold clamp is exercised. */
        static ship_t ships_arr[1];
        static convoy_t convoys_arr[1];
        memset(ships_arr, 0, sizeof ships_arr);
        memset(convoys_arr, 0, sizeof convoys_arr);
        ships_t s;
        memset(&s, 0, sizeof s);
        s.ships        = ships_arr;
        s.ships_size   = 1;
        s.convoys      = convoys_arr;
        s.convoys_size = 1;
        w.ships = &s;

        ships_arr[0].owner    = 0;
        ships_arr[0].town     = (uint8_t)argl(argc, argv, "ship_town", 0);
        ships_arr[0].capacity = (uint32_t)argl(argc, argv, "ship_cap", 0);
        ships_arr[0].wares[good] = (int)argl(argc, argv, "ship_wares", 0);
        pre_hold = ships_arr[0].wares[good];

        if (strcmp(op, "ship_buy") == 0)
            result_amt = trade_op_buy(&w, 0, (uint16_t)good, amount, 0);
        else
            result_amt = trade_op_sell(&w, 0, (uint16_t)good, amount, 0);

        int d_gold = merchants[0].gold - pre_gold;
        int d_town = towns[0].stock[good] - pre_town;
        int d_ship = ships_arr[0].wares[good] - pre_hold;
        printf("{\"amount\":%d,\"cost\":%d,\"d_gold\":%d,\"d_town_stock\":%d,"
               "\"d_ship_wares\":%d}\n",
               result_amt, -d_gold, d_gold, d_town, d_ship);
        return 0;
    }

    if (strcmp(op, "convoy_buy") == 0 || strcmp(op, "convoy_sell") == 0) {
        /* one convoy (id 0) with a single member ship (index 0) owned by
         * owner 0 — mirroring the live single-ship player convoy. The trade
         * handler distributes across members; a 1-member convoy exercises the
         * per-member buy/sell + the price-once-per-quantity split. As with the
         * ship case, a spacious modeled hold keeps a whole-unit BUY off the
         * free-hold clamp (so the ship model's exactness doesn't matter); a
         * SELL preloads the live hold and dumps it (clamp IS the test). */
        static ship_t   ships_arr[1];
        static convoy_t convoys_arr[1];
        memset(ships_arr, 0, sizeof ships_arr);
        memset(convoys_arr, 0, sizeof convoys_arr);
        ships_t s;
        memset(&s, 0, sizeof s);
        s.ships        = ships_arr;
        s.ships_size   = 1;
        s.convoys      = convoys_arr;
        s.convoys_size = 1;
        w.ships = &s;

        ships_arr[0].owner       = 0;
        ships_arr[0].next        = SHIPS_NONE;  /* terminates the 1-member list */
        ships_arr[0].capacity    = (uint32_t)argl(argc, argv, "ship_cap", 0);
        ships_arr[0].wares[good] = (int)argl(argc, argv, "ship_wares", 0);
        pre_hold = ships_arr[0].wares[good];

        convoys_arr[0].owner   = 0;
        convoys_arr[0].members = 0;    /* member list head = ship 0 */
        convoys_arr[0].town    = 0;    /* moored at town 0 (== the op's town) */

        int sell = (strcmp(op, "convoy_sell") == 0);
        result_amt = trade_op_convoy(&w, 0, 0, (uint16_t)good, amount, 0, sell);

        int d_gold = merchants[0].gold - pre_gold;
        int d_town = towns[0].stock[good] - pre_town;
        int d_ship = ships_arr[0].wares[good] - pre_hold;
        printf("{\"amount\":%d,\"cost\":%d,\"d_gold\":%d,\"d_town_stock\":%d,"
               "\"d_ship_wares\":%d}\n",
               result_amt, -d_gold, d_gold, d_town, d_ship);
        return 0;
    }

    fprintf(stderr, "unknown op=%s\n", op);
    return 2;
}
