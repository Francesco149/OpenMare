/*
 * worldsave.c — the GAME_WORLD save-state deserializer (towns/economy
 * block). See worldsave.h for the function tree and the byte-image
 * representation; docs/findings/save-game-format.md for the full RE.
 *
 * Transcription conventions:
 *   - every retail FUN_ is one static function here, same walk order;
 *   - `r` is the record byte image (retail `this`), `cur` the save cursor;
 *   - retail never bounds-checks the cursor (it trusts the archive); this
 *     port threads `end` through and fails instead of over-reading — the
 *     happy path is byte-identical (deviation, house style);
 *   - the CRT calls in the originals map as: FUN_0063a790 = memcpy,
 *     FUN_0064f7b9/FUN_0064f7e2 = operator new/delete, FUN_00639da8/
 *     FUN_00639e9c = the eh vector dtor/ctor iterators (alloc bookkeeping).
 */
#include <stdlib.h>

#include "worldsave.h"
#include "economy.h"   /* econ_barrel_flag = the 0x672c14 ware-unit table */
#include "ships.h"     /* ship_base_crew / fitting tables (the reweigh) */
#include "x87.h"       /* the reweigh's spill + __ftol */

/* ── cursor helpers (defensive; retail reads unchecked) ─────────────────── */

static int rd(uint8_t *dst, size_t off, const uint8_t **cur,
              const uint8_t *end, size_t n)
{
    if ((size_t)(end - *cur) < n) return 0;
    memcpy(dst + off, *cur, n);
    *cur += n;
    return 1;
}

static int have(const uint8_t *cur, const uint8_t *end, size_t n)
{
    return (size_t)(end - cur) >= n;
}

static void wr_i32(uint8_t *p, size_t off, int32_t v) { memcpy(p + off, &v, 4); }
static void wr_u16(uint8_t *p, size_t off, uint16_t v) { memcpy(p + off, &v, 2); }

/*
 * ── FUN_00528070 @ 0x528070 — the post-load price-threshold recompute ──
 *
 * Called at the end of town block A (FUN_00527ac0) with
 * loaded = (T0[good 0] > 1). The thresholds T[0..3] per good (+0x4f0,
 * 4 x i32 x 24 slots — goods 0..19 tradeable, 20..23 the civic supply
 * slots) are DERIVED data: on load they are recomputed from the town's
 * status flags (+0x2c8), the consumption/production tables, the population
 * (+0x968) and the market-size divisor (+0x2d4), NOT trusted from the save.
 * `gw1` is GAME_WORLD byte +0x1 (a scenario/start-level selector; modes
 * 8..0xb scale grain/wine T1).
 *
 * The DAT_006df270 branch (a per-town side-array bonus via FUN_00636920)
 * is dead on the load path — FUN_0052fb60 frees and NULLs DAT_006df270
 * BEFORE the towns loop, so it is deliberately not transcribed here; when
 * the recompute gains a live-sim caller this needs a have_townext param.
 */
static void town_price_recompute(uint8_t *r, int loaded, uint8_t gw1)
{
    int g, k;

    if (!loaded) {
        /* virgin thresholds {1,2,3,4}, goods 0..18 */
        for (g = 0; g < 19; g++)
            for (k = 0; k < 4; k++)
                wr_i32(r, 0x4f0 + (size_t)g * 16 + (size_t)k * 4, k + 1);
        return;
    }

    /* base T0/T1 from the status-flag mask (goods 0..18) */
    {
        uint32_t flags = ws_u32(r, 0x2c8);
        uint32_t mask;
        int32_t  base;
        int32_t  mult = 1;

        if ((flags & 0x4000a10u) == 0) {
            if ((int8_t)(flags >> 8) < 0)      mask = 0x8ff;
            else if (flags & 0x1000)           mask = 0xff;
            else if (flags & 8)                mask = 0x7f;
            else                               mask = 0;
            base = 0xe;
        } else {
            mask = 0x8ff;
            base = 0x1c;
            mult = 2;
        }

        for (g = 0; g < 19; g++) {
            int32_t t0 = ((mask & 1) ? 7 : 0) + 7;
            wr_i32(r, 0x4f0 + (size_t)g * 16 + 0, t0);
            wr_i32(r, 0x4f0 + (size_t)g * 16 + 4, t0 + base);
            mask >>= 1;
        }

        /* slots 19..23: T0 = T1 = 0 */
        for (g = 19; g < 24; g++) {
            wr_i32(r, 0x4f0 + (size_t)g * 16 + 0, 0);
            wr_i32(r, 0x4f0 + (size_t)g * 16 + 4, 0);
        }

        /* (DAT_006df270 bonus branch: dead on load, see header comment) */

        /* T1[grain] += base, then T0/T1 *= (business + citizen consumption
         * + 1) for goods 0..19 */
        wr_i32(r, 0x4f4, ws_i32(r, 0x4f4) + base);
        for (g = 0; g < 20; g++) {
            int32_t f = ws_i32(r, 0x064 + (size_t)g * 4)
                      + ws_i32(r, 0x310 + (size_t)g * 4) + 1;
            wr_i32(r, 0x4f0 + (size_t)g * 16 + 0,
                   ws_i32(r, 0x4f0 + (size_t)g * 16 + 0) * f);
            wr_i32(r, 0x4f0 + (size_t)g * 16 + 4,
                   ws_i32(r, 0x4f0 + (size_t)g * 16 + 4) * f);
        }

        /* scenario modes 8..0xb: grain (good 0) and wine (good 7) T1 scale
         * +15% / +30% / +20% / +10% (retail's signed-div idioms truncate
         * toward zero; values are positive, plain C division matches) */
        if (gw1 >= 8 && gw1 <= 0xb) {
            int32_t t1g = ws_i32(r, 0x4f4);   /* grain T1 */
            int32_t t1w = ws_i32(r, 0x564);   /* wine T1  */
            switch (gw1) {
            case 8:   wr_i32(r, 0x4f4, t1g + t1g * 3 / 20);
                      wr_i32(r, 0x564, t1w + t1w * 3 / 20); break;
            case 9:   wr_i32(r, 0x4f4, t1g + t1g * 3 / 10);
                      wr_i32(r, 0x564, t1w + t1w * 3 / 10); break;
            case 10:  wr_i32(r, 0x4f4, t1g + t1g / 5);
                      wr_i32(r, 0x564, t1w + t1w / 5); break;
            default:  wr_i32(r, 0x4f4, t1g + t1g / 10);
                      wr_i32(r, 0x564, t1w + t1w / 10); break;
            }
        }

        /* fixed civic bumps (good 15 T0/T1, bricks(19) T0/T1, 11, 17, 12 —
         * the mult=2 flag path doubles the scaled ones) */
        wr_i32(r, 0x5e0, ws_i32(r, 0x5e0) + 0x708);
        wr_i32(r, 0x620, ws_i32(r, 0x620) + mult * 80000);
        wr_i32(r, 0x5a0, ws_i32(r, 0x5a0) + 42000);
        wr_i32(r, 0x5a4, ws_i32(r, 0x5a4) + 84000);
        wr_i32(r, 0x624, ws_i32(r, 0x624) + mult * 160000);
        wr_i32(r, 0x5e4, ws_i32(r, 0x5e4) + 0xe10);
        wr_i32(r, 0x600, ws_i32(r, 0x600) + mult * 5000);
        wr_i32(r, 0x604, ws_i32(r, 0x604) + mult * 10000);
        wr_i32(r, 0x5b0, ws_i32(r, 0x5b0) + mult * 2000);
        wr_i32(r, 0x5b4, ws_i32(r, 0x5b4) + mult * 4000);
    }

    /* civic supply slots 20..23: thresholds from citizen consumption x7,
     * the market-size term m = (+0x2d4 * 10)/200 (doubled under flags
     * 0x810), and the slot's production */
    {
        int32_t m = ws_i32(r, 0x2d4) * 10 / 200;
        if (ws_u32(r, 0x2c8) & 0x810) m *= 2;

        for (g = 0; g < 4; g++) {
            size_t  t = 0x630 + (size_t)g * 16;              /* slot 20+g T0 */
            int32_t c7 = ws_i32(r, 0x360 + (size_t)g * 4) * 7;
            int32_t t1;
            if (c7 < 10) c7 = 10;
            wr_i32(r, t + 0, c7 + m);
            t1 = c7 + m + c7 * 2 + m;
            if (t1 < 0x32) t1 = 0x32;
            wr_i32(r, t + 4, t1);
            wr_i32(r, t + 8, t1 + (ws_i32(r, 0x114 + (size_t)g * 4) + 1) * 10);
            wr_i32(r, t + 12, ws_i32(r, t + 8) + c7 + m);
        }
    }

    /* goods 0..19: T2 = T1 + production*10, T3 = T0 + T2 */
    for (g = 0; g < 20; g++) {
        size_t  t = 0x4f0 + (size_t)g * 16;
        int32_t t2 = ws_i32(r, t + 4) + ws_i32(r, 0x490 + (size_t)g * 4) * 10;
        wr_i32(r, t + 8, t2);
        wr_i32(r, t + 12, ws_i32(r, t + 0) + t2);
    }

    if (ws_i32(r, 0x100) > 0)                     /* production good 15 */
        wr_i32(r, 0x5ec, ws_i32(r, 0x5ec) + 0xe10);
    if (ws_i32(r, 0x110) > 0)                     /* production good 19 */
        wr_i32(r, 0x62c, ws_i32(r, 0x62c) + 160000);

    /* cloth (good 8) T0..T3 += 400/800/800/1600 */
    wr_i32(r, 0x570, ws_i32(r, 0x570) + 400);
    wr_i32(r, 0x574, ws_i32(r, 0x574) + 800);
    wr_i32(r, 0x578, ws_i32(r, 0x578) + 800);
    wr_i32(r, 0x57c, ws_i32(r, 0x57c) + 0x640);

    /* bricks (good 19) upper-band shape by population (+0x968) */
    if (ws_u16(r, 0x968) < 0x12d) {
        int32_t t = ws_i32(r, 0x624) * 2;
        if (t < ws_i32(r, 0x628)) {
            wr_i32(r, 0x628, t);
            wr_i32(r, 0x62c, ws_i32(r, 0x624) * 3);
        }
    } else {
        int32_t t = ws_i32(r, 0x4dc) + ws_i32(r, 0x624);   /* prod19 + T1 */
        wr_i32(r, 0x628, t);
        wr_i32(r, 0x62c, t + ws_i32(r, 0x4dc));
    }

    /* absolute floors: barrel-goods 1000, load-goods 10000, monotone bands */
    for (g = 0; g < 20; g++) {
        size_t  t = 0x4f0 + (size_t)g * 16;
        int32_t step = econ_barrel_flag[g] ? 1000 : 10000;
        int32_t acc  = step;
        if (ws_i32(r, t) < acc) wr_i32(r, t, acc);
        for (k = 0; k < 3; k++) {
            acc += step;
            if (ws_i32(r, t + 4 * (size_t)(k + 1)) < acc)
                wr_i32(r, t + 4 * (size_t)(k + 1), acc);
            if (ws_i32(r, t + 4 * (size_t)(k + 1)) <= ws_i32(r, t + 4 * (size_t)k))
                wr_i32(r, t + 4 * (size_t)(k + 1),
                       ws_i32(r, t + 4 * (size_t)k) + step);
        }
    }
}

/*
 * ── FUN_0052df20 @ 0x52df20 — the 0x2c0-byte storage struct ──
 * (shared by towns at +0 and offices at +0: stocks +0x4, business
 * consumption +0x64, production +0xc4, ship weapons +0x124, the 0x180
 * region +0x13c, cutlasses +0x2bc)
 */
static const uint8_t *storage_read(uint8_t *r, const uint8_t *cur,
                                   const uint8_t *end, unsigned ver)
{
    if (!rd(r, 0x000, &cur, end, 4)) return NULL;
    if (!rd(r, 0x004, &cur, end, 0x60)) return NULL;
    if (!rd(r, 0x064, &cur, end, 0x60)) return NULL;
    if (!rd(r, 0x0c4, &cur, end, 0x60)) return NULL;
    if (ver < 0x5b) {
        memset(r + 0x124, 0, 0x18);
        if (!have(cur, end, 0xc)) return NULL;
        cur += 0xc;                       /* retail: cursor += 0x130-0x124 */
    } else {
        if (!rd(r, 0x124, &cur, end, 0x18)) return NULL;
    }
    if (!rd(r, 0x13c, &cur, end, 0x180)) return NULL;
    if (ver < 100) {
        wr_i32(r, 0x2bc, 0);
    } else {
        if (!rd(r, 0x2bc, &cur, end, 4)) return NULL;
    }
    return cur;
}

/*
 * ── FUN_00527ac0 @ 0x527ac0 — town block A: storage + economy core ──
 * gw is the GAME_WORLD image: retail updates the two 40-entry per-slot
 * tables DAT_006de4b8/DAT_006de4e0 — which are literally GAME_WORLD+0x18 /
 * +0x40 (0x6de4a0+0x18/+0x40) — from the town's +0x2c0/+0x2c1/+0x2c2 bytes.
 */
static const uint8_t *town_block_a(uint8_t *r, uint8_t *gw, const uint8_t *cur,
                                   const uint8_t *end, unsigned ver)
{
    const uint8_t *base;

    cur = storage_read(r, cur, end, ver);
    if (!cur) return NULL;
    base = cur;

    if (!have(cur, end, 0x410)) return NULL;
    r[0x2c0] = base[0];
    r[0x2c1] = base[1];
    r[0x2c2] = base[2];
    r[0x2c3] = base[3];
    /* retail indexes the two 40-entry tables with the raw slot byte,
     * unguarded; the port bounds it (defensive — never fires on a
     * well-formed save, whose slots are < town_count <= 40) */
    if (r[0x2c0] < 0x28) {
        gw[0x18 + r[0x2c0]] = r[0x2c1];
        gw[0x40 + r[0x2c0]] = r[0x2c2];
    }
    memcpy(r + 0x2c4, base + 0x04, 2);
    memcpy(r + 0x2c6, base + 0x06, 2);
    memcpy(r + 0x2c8, base + 0x08, 4);
    memcpy(r + 0x2cc, base + 0x0c, 4);
    memcpy(r + 0x2d0, base + 0x10, 4);
    memcpy(r + 0x2d4, base + 0x14, 4);
    memcpy(r + 0x2d8, base + 0x18, 0x10);
    memcpy(r + 0x2e8, base + 0x28, 0x10);
    memcpy(r + 0x2f8, base + 0x38, 8);
    memcpy(r + 0x300, base + 0x40, 8);
    memcpy(r + 0x308, base + 0x48, 8);
    memcpy(r + 0x310, base + 0x50, 0x60);
    memcpy(r + 0x370, base + 0xb0, 0x60);
    memcpy(r + 0x3d0, base + 0x110, 0x60);
    memcpy(r + 0x430, base + 0x170, 0x60);
    memcpy(r + 0x490, base + 0x1d0, 0x60);
    memcpy(r + 0x4f0, base + 0x230, 0x180);
    memcpy(r + 0x670, base + 0x3b0, 0x60);

    if (ver < 0x5b) {
        if (!have(base, end, 0x428)) return NULL;
        wr_i32(r, 0x6d0, 0);
        cur = base + 0x428;
    } else if (ver < 0x65) {
        if (!have(base, end, 0x420)) return NULL;
        wr_i32(r, 0x6d0, 0);
        cur = base + 0x420;
    } else {
        if (!have(base, end, 0x414)) return NULL;
        memcpy(r + 0x6d0, base + 0x410, 4);
        cur = base + 0x414;
    }

    town_price_recompute(r, ws_i32(r, 0x4f0) > 1, gw[1]);
    return cur;
}

/* ── FUN_00525e30 @ 0x525e30 — town block B (+0x82c..+0x83f, 0x14 B) ── */
static const uint8_t *town_block_b(uint8_t *r, const uint8_t *cur,
                                   const uint8_t *end)
{
    if (!have(cur, end, 0x14)) return NULL;
    r[0x82c] = cur[0];
    r[0x82d] = cur[1];
    memcpy(r + 0x82e, cur + 2, 2);
    memcpy(r + 0x830, cur + 4, 4);
    r[0x834] = cur[8];
    r[0x835] = cur[9];
    memcpy(r + 0x836, cur + 10, 2);
    memcpy(r + 0x838, cur + 0xc, 4);
    r[0x83c] = cur[0x10];
    r[0x83d] = cur[0x11];
    r[0x83e] = cur[0x12];
    r[0x83f] = cur[0x13];
    return cur + 0x14;
}

/* ── FUN_0052a2b0 @ 0x52a2b0 — shipyard (+0x810..+0x82b, 0x1a B) ── */
static const uint8_t *town_shipyard_read(uint8_t *r, const uint8_t *cur,
                                         const uint8_t *end)
{
    if (!have(cur, end, 0x1a)) return NULL;
    memcpy(r + 0x810, cur + 0x00, 4);
    memcpy(r + 0x814, cur + 0x04, 4);
    memcpy(r + 0x818, cur + 0x08, 4);
    memcpy(r + 0x81c, cur + 0x0c, 2);
    memcpy(r + 0x81e, cur + 0x0e, 2);
    memcpy(r + 0x820, cur + 0x10, 2);
    memcpy(r + 0x824, cur + 0x12, 4);
    memcpy(r + 0x828, cur + 0x16, 4);
    return cur + 0x1a;
}

/* ── FUN_00528870 @ 0x528870 — civic block (+0x6d4..+0x75b) ── */
static const uint8_t *town_block_c(uint8_t *r, const uint8_t *cur,
                                   const uint8_t *end, unsigned ver)
{
    if (!rd(r, 0x6d4, &cur, end, 0x14)) return NULL;
    if (!rd(r, 0x6e8, &cur, end, 8)) return NULL;
    if (!have(cur, end, 4)) return NULL;
    r[0x6f0] = cur[0];
    r[0x6f1] = cur[1];
    r[0x6f2] = cur[2];
    r[0x6f3] = cur[3];
    cur += 4;
    if (ver < 0x77) wr_i32(r, 0x6f4, 0);
    else if (!rd(r, 0x6f4, &cur, end, 4)) return NULL;
    if (!rd(r, 0x6f8, &cur, end, 4)) return NULL;
    if (ver < 0x76) wr_i32(r, 0x6fc, 0);
    else if (!rd(r, 0x6fc, &cur, end, 4)) return NULL;
    if (!rd(r, 0x700, &cur, end, 4)) return NULL;
    if (ver < 0x6a) {
        if (!rd(r, 0x704, &cur, end, 0x28)) return NULL;
        wr_i32(r, 0x72c, 0);
        if (!rd(r, 0x730, &cur, end, 0x28)) return NULL;
        wr_i32(r, 0x758, 0);
    } else {
        if (!rd(r, 0x704, &cur, end, 0x2c)) return NULL;
        if (!rd(r, 0x730, &cur, end, 0x2c)) return NULL;
    }
    return cur;
}

/* ── FUN_00510070 @ 0x510070 — one 0x10-byte facility ── */
static const uint8_t *town_facility_read(uint8_t *f, const uint8_t *cur,
                                         const uint8_t *end)
{
    if (!have(cur, end, 0x10)) return NULL;
    memcpy(f + 0x0, cur + 0x0, 4);
    memcpy(f + 0x4, cur + 0x4, 2);
    f[0x6] = cur[0x6];
    f[0x7] = cur[0x7];
    memcpy(f + 0x8, cur + 0x8, 2);
    memcpy(f + 0xa, cur + 0xa, 2);
    memcpy(f + 0xc, cur + 0xc, 4);
    return cur + 0x10;
}

/* ── FUN_004fe240 @ 0x4fe240 — map header (this = town+0x794, 0x10 B) ── */
static const uint8_t *town_map_hdr_read(uint8_t *r, const uint8_t *cur,
                                        const uint8_t *end, unsigned ver)
{
    if (!rd(r, 0x794, &cur, end, 4)) return NULL;
    if (!rd(r, 0x798, &cur, end, 4)) return NULL;
    if (!rd(r, 0x79c, &cur, end, 4)) return NULL;
    if (ver > 0xb && ver < 0x31) {          /* ancient-format 4-byte skip */
        if (!have(cur, end, 4)) return NULL;
        cur += 4;
    }
    if (!have(cur, end, 4)) return NULL;
    r[0x7a0] = cur[0];
    r[0x7a1] = cur[1];
    r[0x7a2] = cur[2];
    r[0x7a3] = cur[3];
    return cur + 4;
}

/*
 * ── FUN_004f9770 @ 0x4f9770 — a 0x6c map object + its tile grid ──
 * Two instances exist: the town's (this = town+0x7a4) and the owned-fleet
 * controllers' (a standalone 0x6c heap object, FUN_005138b0). `m` is the
 * 0x6c image: m[0] forced 1, W at +0x4 x H at +0x8, the map centre
 * row/col at +0x5c/+0x5d (town+0x800/+0x801, save-load.md), the grid heap
 * pointer slot +0x68 kept zero (native side `*grid`).
 */
static const uint8_t *map_obj_read(uint8_t *m, uint8_t **grid,
                                   const uint8_t *cur, const uint8_t *end,
                                   unsigned ver)
{
    int32_t w, h;

    wr_i32(m, 0x00, 1);
    if (!rd(m, 0x04, &cur, end, 4)) return NULL;
    if (!rd(m, 0x08, &cur, end, 4)) return NULL;
    if (!rd(m, 0x0c, &cur, end, 8)) return NULL;
    if (!rd(m, 0x14, &cur, end, 8)) return NULL;
    if (!rd(m, 0x1c, &cur, end, 0x10)) return NULL;

    if (ver < 0x69) {
        /* legacy: a 2-byte read into +0x64 then a byte shuffle, cursor
         * +0xc in total (retail: param+0x28 -> param+0x34) */
        if (!rd(m, 0x64, &cur, end, 2)) return NULL;
        m[0x66] = m[0x64];
        m[0x67] = m[0x65];
        if (!have(cur, end, 0xa)) return NULL;
        cur += 0xa;
    }

    if (ver < 0x7d) {
        memset(m + 0x2c, 0xff, 0x20);
        memset(m + 0x4c, 0, 0x10);
        if (!rd(m, 0x2c, &cur, end, 0x10)) return NULL;
        if (ver == 0x7c) {
            if (!rd(m, 0x4c, &cur, end, 8)) return NULL;
        }
    } else {
        if (!rd(m, 0x2c, &cur, end, 0x20)) return NULL;
        if (!rd(m, 0x4c, &cur, end, 0x10)) return NULL;
    }

    if (!have(cur, end, 8)) return NULL;
    memcpy(m + 0x5c, cur, 8);                /* +0x5c/+0x5d = centre row/col */
    cur += 8;
    if (ver > 0x68) {
        if (!have(cur, end, 4)) return NULL;
        memcpy(m + 0x64, cur, 4);
        cur += 4;
    }

    w = ws_i32(m, 0x04);
    h = ws_i32(m, 0x08);
    free(*grid);
    *grid = NULL;
    if (w > 0 && h > 0) {
        size_t n = (size_t)w * (size_t)h;
        if (!have(cur, end, n)) return NULL;
        *grid = malloc(n);
        if (!*grid) return NULL;             /* retail zeroes dims + skips */
        memcpy(*grid, cur, n);
        cur += n;
    }
    return cur;
}

static const uint8_t *town_grid_read(ws_town_t *t, const uint8_t *cur,
                                     const uint8_t *end, unsigned ver)
{
    return map_obj_read(t->raw + 0x7a4, &t->grid, cur, end, ver);
}

/*
 * ── FUN_0051f100 @ 0x51f100 — buildings-array free-slot pop (grows the
 * array by 0x80 entries when the free list is exhausted). Returns the
 * popped entry index, or -1 on malloc failure (port-only path).
 */
static int town_bld_alloc(ws_town_t *t)
{
    uint8_t *r = t->raw;
    uint16_t cap = ws_u16(r, 0x776);
    uint16_t freehead = ws_u16(r, 0x760);
    uint16_t idx;

    if (freehead == cap) {
        uint16_t newcap = (uint16_t)(cap + 0x80);
        uint8_t *nb = malloc((size_t)newcap * WS_BLD_ENTRY);
        uint16_t i;
        if (!nb) return -1;
        memset(nb + (size_t)freehead * WS_BLD_ENTRY, 0xff,
               ((size_t)newcap - freehead) * WS_BLD_ENTRY);
        if (t->bld) memcpy(nb, t->bld, (size_t)freehead * WS_BLD_ENTRY);
        free(t->bld);
        t->bld = nb;
        wr_u16(r, 0x776, newcap);
        for (i = newcap; i > freehead + 1;) {
            i--;
            wr_u16(t->bld, (size_t)(i - 1) * WS_BLD_ENTRY + 4, i);
        }
    }
    idx = ws_u16(r, 0x760);
    if (idx >= ws_u16(r, 0x776)) return -1;  /* corrupt free head (defensive) */
    wr_u16(r, 0x760, ws_u16(t->bld, (size_t)idx * WS_BLD_ENTRY + 4));
    wr_u16(t->bld, (size_t)idx * WS_BLD_ENTRY + 4, 0xffff);
    return idx;
}

/*
 * ── FUN_0051ec10 @ 0x51ec10 — town map + buildings list ──
 * Fields +0x75c..+0x792 (+0x784 = the office-directory chain head), the
 * capacity x 8-byte buildings array, the map header + grid, the legacy
 * building-id remaps, the free-chain invalidation walk, and the synthetic
 * market ('-', 0x2d) building at the map centre when flag +0x76c bit 0 is
 * set and no '-' entry exists in the used chain.
 */
static const uint8_t *town_map_read(ws_town_t *t, const uint8_t *cur,
                                    const uint8_t *end, unsigned ver)
{
    uint8_t *r = t->raw;
    uint16_t cap, u;

    if (!rd(r, 0x776, &cur, end, 2)) return NULL;   /* buildings capacity */
    if (!rd(r, 0x760, &cur, end, 2)) return NULL;   /* free-list head */
    if (!rd(r, 0x762, &cur, end, 2)) return NULL;
    if (!rd(r, 0x764, &cur, end, 2)) return NULL;   /* used-list head */
    if (!rd(r, 0x76a, &cur, end, 2)) return NULL;
    if (!rd(r, 0x768, &cur, end, 2)) return NULL;
    if (!rd(r, 0x766, &cur, end, 2)) return NULL;
    if (!have(cur, end, 2)) return NULL;
    r[0x774] = cur[0];
    r[0x771] = cur[1];
    cur += 2;
    if (ver < 0x7b) {
        r[0x770] = r[0x771];
    } else {
        if (!have(cur, end, 1)) return NULL;
        r[0x770] = cur[0];
        cur += 1;
    }
    if (ver < 0x68) {
        if (!have(cur, end, 2)) return NULL;
        wr_i32(r, 0x76c, ws_u16(cur, 0));
        cur += 2;
    } else {
        if (!rd(r, 0x76c, &cur, end, 4)) return NULL;
    }

    if (!rd(r, 0x784, &cur, end, 2)) return NULL;   /* office chain head */
    if (!have(cur, end, 2)) return NULL;
    r[0x773] = cur[0];
    if (ver < 0x7b) {
        r[0x772] = cur[0];
        cur += 1;
    } else {
        r[0x772] = cur[1];
        cur += 2;
    }

    if (!have(cur, end, 0xd)) return NULL;
    r[0x789] = cur[0];
    r[0x788] = cur[1];
    r[0x78a] = cur[2];
    memcpy(r + 0x78c, cur + 3, 2);
    memcpy(r + 0x78e, cur + 5, 2);
    memcpy(r + 0x786, cur + 7, 2);
    memcpy(r + 0x790, cur + 9, 2);
    memcpy(r + 0x792, cur + 0xb, 2);
    cur += 0xd;
    if (ver < 0x7b) {
        r[0x78b] = 0;
        r[0x775] = 0;
    } else {
        if (!have(cur, end, 2)) return NULL;
        r[0x775] = cur[0];
        r[0x78b] = cur[1];
        cur += 2;
    }

    if (!rd(r, 0x778, &cur, end, 6)) return NULL;
    if (ver < 0x68) {
        memcpy(r + 0x77e, r + 0x778, 6);
    } else {
        if (!rd(r, 0x77e, &cur, end, 6)) return NULL;
    }

    cur = town_map_hdr_read(r, cur, end, ver);
    if (!cur) return NULL;

    /* the buildings array: capacity x 8-byte entries, verbatim */
    free(t->bld);
    t->bld = NULL;
    cap = ws_u16(r, 0x776);
    if (cap != 0) {
        size_t n = (size_t)cap * WS_BLD_ENTRY;
        uint32_t i;
        if (!have(cur, end, n)) return NULL;
        t->bld = malloc(n);
        if (!t->bld) return NULL;
        memcpy(t->bld, cur, n);
        cur += n;

        /* legacy building-id remaps (entry byte 3 = building type) */
        if (ver < 0x59)
            for (i = 0; i < cap; i++) {
                uint8_t *b = t->bld + (size_t)i * WS_BLD_ENTRY;
                if (b[3] > 0x29 && b[3] < 0xfa) b[3] = (uint8_t)(b[3] + 2);
            }
        if (ver < 0x67)
            for (i = 0; i < cap; i++) {
                uint8_t *b = t->bld + (size_t)i * WS_BLD_ENTRY;
                if (b[3] > 0x30 && b[3] < 0xfa) b[3] = (uint8_t)(b[3] + 2);
            }
        if (ver < 0x69)
            for (i = 0; i < cap; i++) {
                uint8_t *b = t->bld + (size_t)i * WS_BLD_ENTRY;
                if (b[3] > 0x2d && b[3] < 0xfa) b[3] = (uint8_t)(b[3] + 1);
            }

        /* invalidate the free chain's coords (bytes 0/1 = 0xff); the step
         * bound is defensive — a malformed cyclic chain would hang retail */
        {
            uint32_t steps = 0;
            for (u = ws_u16(r, 0x760); u < cap && steps++ <= cap;
                 u = ws_u16(t->bld, (size_t)u * WS_BLD_ENTRY + 4)) {
                t->bld[(size_t)u * WS_BLD_ENTRY + 0] = 0xff;
                t->bld[(size_t)u * WS_BLD_ENTRY + 1] = 0xff;
            }
        }
    }

    if (ver < 0x58) {
        if (!have(cur, end, 0xc)) return NULL;
        cur += 0xc;
    }

    cur = town_grid_read(t, cur, end, ver);
    if (!cur) return NULL;

    /* used-chain walk: an existing market ('-') entry keeps the list as-is
     * (step bound defensive as above) */
    cap = ws_u16(r, 0x776);
    {
        uint32_t steps = 0;
        for (u = ws_u16(r, 0x764); u < cap && steps++ <= cap;
             u = ws_u16(t->bld, (size_t)u * WS_BLD_ENTRY + 4)) {
            if (t->bld[(size_t)u * WS_BLD_ENTRY + 3] == 0x2d)
                return cur;
        }
    }

    if ((ws_u32(r, 0x76c) & 1) == 1) {
        int idx = town_bld_alloc(t);
        uint8_t *b;
        if (idx < 0) return NULL;            /* port-only malloc-fail path */
        b = t->bld + (size_t)idx * WS_BLD_ENTRY;
        b[0] = r[0x800];                     /* map centre row/col */
        b[1] = r[0x801];
        b[2] = 0xff;
        b[3] = 0x2d;
        wr_u16(b, 4, ws_u16(r, 0x764));
        b[6] = 0;
        b[7] = 0;
        wr_u16(r, 0x764, (uint16_t)idx);
    }
    return cur;
}

/* ── FUN_0050fd40 @ 0x50fd40 — one 0x14-byte list node (+0x9b4 list).
 * The +0xc..+0x13 payload is BIG-endian in the save (quirk: the only
 * big-endian fields in the format so far). ── */
static const uint8_t *town_node_read(ws_townnode_t *n, const uint8_t *cur,
                                     const uint8_t *end, unsigned ver)
{
    const uint8_t *b;

    memset(n, 0, sizeof(*n));                /* FUN_0050fca0 defaults... */
    n->b10 = 0xff;
    n->b11 = 0xff;                           /* ...(+0x10/+0x11 = 0xff) */

    if (!have(cur, end, 4)) return NULL;
    memcpy(&n->f04, cur, 4);
    cur += 4;
    if (ver >= 0x80) {
        if (!have(cur, end, 4)) return NULL;
        memcpy(&n->f08, cur, 4);
        cur += 4;
    } else {
        n->f08 = 0;
    }
    if (!have(cur, end, 8)) return NULL;
    b = cur;
    n->be0c = (uint16_t)((b[0] << 8) | b[1]);
    n->be0e = (uint16_t)((b[2] << 8) | b[3]);
    n->b10  = b[4];
    n->b11  = b[5];
    n->be12 = (int16_t)(((int8_t)b[6] * 0x100) + b[7]);
    return cur + 8;
}

/*
 * ── FUN_0051b520 @ 0x51b520 — one town record ──
 * Each of the five sub-blocks (and the record itself) is preceded by ONE
 * tag byte the walk skips (observed 0x7f in the shipped saves; retail
 * never reads it), plus one more between block C and the facilities.
 */
static const uint8_t *town_read(ws_town_t *t, uint8_t *gw, const uint8_t *cur,
                                const uint8_t *end, unsigned ver)
{
    uint8_t *r = t->raw;
    int      i;
    uint16_t nnodes;

    if (!have(cur, end, 1)) return NULL;
    cur = town_block_a(r, gw, cur + 1, end, ver);
    if (!cur || !have(cur, end, 1)) return NULL;
    cur = town_block_b(r, cur + 1, end);
    if (!cur || !have(cur, end, 1)) return NULL;
    cur = town_map_read(t, cur + 1, end, ver);
    if (!cur || !have(cur, end, 1)) return NULL;
    cur = town_shipyard_read(r, cur + 1, end);
    if (!cur || !have(cur, end, 1)) return NULL;
    cur = town_block_c(r, cur + 1, end, ver);
    if (!cur || !have(cur, end, 1)) return NULL;
    cur += 1;

    for (i = 0; i < WS_FACILITY_COUNT; i++) {
        cur = town_facility_read(r + 0x840 + (size_t)i * 0x10, cur, end);
        if (!cur) return NULL;
    }

    if (!rd(r, 0x9a4, &cur, end, 0x10)) return NULL;
    if (!rd(r, 0x990, &cur, end, 4)) return NULL;
    if (!rd(r, 0x994, &cur, end, 2)) return NULL;
    if (!rd(r, 0x996, &cur, end, 2)) return NULL;
    if (!have(cur, end, 8)) return NULL;
    for (i = 0; i < 4; i++) {                /* interleaved byte pairs */
        r[0x998 + i] = cur[2 * i];
        r[0x99c + i] = cur[2 * i + 1];
    }
    cur += 8;
    if (!rd(r, 0x9a0, &cur, end, 2)) return NULL;
    if (!rd(r, 0x9a2, &cur, end, 2)) return NULL;

    /* harbor-ice block (weather-season.md) */
    if (ver < 0x6c) {
        if (!have(cur, end, 4)) return NULL;
        cur += 4;                            /* read into +0x9c0, then... */
        wr_i32(r, 0x9b8, 0);                 /* ...all four force-zeroed */
        r[0x9bd] = 0;
        r[0x9bc] = 0;
        wr_i32(r, 0x9c0, 0);
    } else {
        if (!have(cur, end, 10)) return NULL;
        memcpy(r + 0x9b8, cur, 4);
        r[0x9bc] = cur[4];
        r[0x9bd] = cur[5];
        memcpy(r + 0x9c0, cur + 6, 4);
        cur += 10;
    }
    if (ver < 0x6f) {
        r[0x9c4] = 0;
    } else {
        if (!have(cur, end, 1)) return NULL;
        r[0x9c4] = cur[0];
        cur += 1;
    }

    if (!rd(r, 0x9c6, &cur, end, 0x12)) return NULL;
    if (!rd(r, 0x9d8, &cur, end, 0x12)) return NULL;

    if (!have(cur, end, 2)) return NULL;
    nnodes = ws_u16(cur, 0);
    cur += 2;

    free(t->nodes);
    t->nodes = NULL;
    t->node_count = 0;
    if (nnodes != 0) {
        uint16_t k;
        t->nodes = calloc(nnodes, sizeof(ws_townnode_t));
        if (!t->nodes) return NULL;
        for (k = 0; k < nnodes; k++) {       /* file order; retail's list
                                              * head order is the reverse */
            cur = town_node_read(&t->nodes[k], cur, end, ver);
            if (!cur) { free(t->nodes); t->nodes = NULL; return NULL; }
        }
        t->node_count = nnodes;
    }
    return cur;
}

/* FUN_0051f1f0 — a town's building entry (8 B: +0 x, +1 y, +2 owner code,
 * +3 type, +4 u16 next, +6 flag), NULL past the capacity u16 +0x776 */
static const uint8_t *town_bld(const ws_town_t *t, uint32_t i)
{
    if (i >= ws_u16(t->raw, 0x776) || !t->bld) return NULL;
    return t->bld + (size_t)i * WS_BLD_ENTRY;
}

/* FUN_004fcfe0 on the town map object (+0x7a4): slot a's two bytes
 * (+0x7b0 + 2a) inside the grid's w (+0x7a8) / h (+0x7ac) */
static int town_map_ok(const ws_town_t *t, unsigned a)
{
    if (a > 3) return 0;
    return (int32_t)t->raw[0x7b0 + 2 * a] < (int32_t)ws_u32(t->raw, 0x7a8) &&
           (int32_t)t->raw[0x7b1 + 2 * a] < (int32_t)ws_u32(t->raw, 0x7ac);
}

/* FUN_005252f0 — a town's code for the walk: with the head +0x766 inside
 * the list, 1 when the chain from +0x768 reaches a 0xfe-owned entry, else 0
 * (and 0 when the head entry is >= 0xfe); otherwise from the map slots:
 * 2 / 1 / 0, or 0xff */
static uint8_t town_bld_code(const ws_town_t *t)
{
    uint16_t n = ws_u16(t->raw, 0x776), i;
    if (ws_u16(t->raw, 0x766) < n) {
        if (t->bld[(size_t)ws_u16(t->raw, 0x766) * WS_BLD_ENTRY + 2] >= 0xfe) return 0;
        i = ws_u16(t->raw, 0x768);
        if (i >= n) return 0;
        while (t->bld[(size_t)i * WS_BLD_ENTRY + 2] != 0xfe) {
            i = ws_u16(t->bld + (size_t)i * WS_BLD_ENTRY, 4);
            if (i >= n) return 0;
        }
        return 1;
    }
    if (!town_map_ok(t, 2)) return 2;
    if (!town_map_ok(t, 1)) return 1;
    return (uint8_t)-town_map_ok(t, 0);
}

/* FUN_00632780 — the anchor tiles from the selected building (+0x244 +
 * 4*ai[0x6d]): +0x8..+0xe, +0x5a2..+0x5a8, +0x5ca..+0x5d2. 16-bit stores. */
static int ai_anchor(uint8_t *ai, const ws_town_t *t)
{
    uint32_t bi = ws_u32(ai, 0x244 + 4u * ai[0x6d]);
    const uint8_t *b = town_bld(t, bi);
    uint8_t x, y, ty;
    uint16_t v4, cell_x;
    int32_t gi;
    if (!b) return 1;
    x = b[0]; y = b[1]; ty = b[3];
    v4 = (uint16_t)(y - 3);
    wr_u16(ai, 0x0a, v4);
    if ((ty == 55 || ty == 52) && (v4 & 1) == 0)      wr_u16(ai, 0x08, (uint16_t)(x + 1));
    else if ((ty == 56 || ty == 53) && (v4 & 1) == 1) wr_u16(ai, 0x08, (uint16_t)(x - 1));
    else                                               wr_u16(ai, 0x08, x);
    wr_u16(ai, 0x5a2, (uint16_t)((ty == 55 || ty == 52) ? x + 2 : x - 2));
    wr_u16(ai, 0x5a4, (uint16_t)(y - 4));
    wr_u16(ai, 0x5a6, x);
    wr_u16(ai, 0x5a8, y);
    wr_u16(ai, 0x0c, x);
    wr_u16(ai, 0x0e, (uint16_t)(y - 4));
    /* the grid byte at column +0xc (u16), row y-4 (signed), stride h */
    cell_x = ws_u16(ai, 0x0c);
    gi = (int32_t)cell_x * (int32_t)ws_u32(t->raw, 0x7ac) + ((int32_t)y - 4);
    if (!t->grid || gi < 0 ||
        gi >= (int32_t)ws_u32(t->raw, 0x7a8) * (int32_t)ws_u32(t->raw, 0x7ac))
        return 0;                    /* DEVIATION: retail reads outside the grid */
    if (t->grid[gi] & 0x80) {
        int r = (ty == 55 || ty == 52);
        ai[0x5d2] = r ? 0xe0 : 0x20;
        wr_u16(ai, 0x5ca, (uint16_t)(r ? x + 1 : x - 1));
        wr_u16(ai, 0x5cc, (uint16_t)(r ? x + 3 : x - 3));
        wr_u16(ai, 0x5ce, y);
        wr_u16(ai, 0x5d0, (uint16_t)(y - 4));
    } else {
        int r = (ty == 55 || ty == 52);
        uint16_t v11 = ws_u16(ai, 0x08);
        wr_u16(ai, 0x0e, (uint16_t)(ws_u16(ai, 0x0e) + 3));
        wr_u16(ai, 0x0c, (uint16_t)(r ? v11 + 1 : v11 - 1));
        ai[0x5d2] = r ? 0x60 : 0xa0;
        wr_u16(ai, 0x5cc, (uint16_t)(r ? v11 + 1 : v11 - 1));
        wr_u16(ai, 0x5ca, (uint16_t)(r ? v11 - 1 : v11 + 1));
        wr_u16(ai, 0x5ce, ws_u16(ai, 0x0a));
        wr_u16(ai, 0x5d0, (uint16_t)(ws_u16(ai, 0x0a) - 4));
    }
    return 1;
}

/* FUN_0062b2b0 — when u16 ai+0x242 != 0, rebuild the +0x250 list: every
 * free (+6 == 0) type-50/51 building of the used chain (+0x768) within
 * (2dx)^2 + (dy-2)^2 <= 72 of the selected building; the count becomes the
 * number found. (Retail reallocs to the SAVED count and appends past it if
 * more match — a heap overrun; the port sizes by the matches.) */
static int ai_near_rebuild(uint8_t *ai, ws_townext_t *tx, const ws_town_t *t)
{
    uint16_t n = ws_u16(t->raw, 0x776), found = 0;
    uint32_t i;
    const uint8_t *sel;
    free(tx->ai_near);
    tx->ai_near = NULL;
    if (ws_u16(ai, 0x242) == 0) return 1;
    i = ws_u16(t->raw, 0x768);
    if (i >= n) { wr_u16(ai, 0x242, 0); return 1; }
    sel = town_bld(t, ws_u32(ai, 0x244 + 4u * ai[0x6d]));
    do {
        const uint8_t *b = town_bld(t, i);
        if (b[6] == 0 && (b[3] == 50 || b[3] == 51)) {
            int dx, dy;
            if (!sel) return 0;      /* retail dereferences NULL */
            dx = 2 * ((int)sel[0] - (int)b[0]);
            dy = (int)sel[1] - (int)b[1] - 2;
            if (dx * dx + dy * dy <= 72) {
                void *q = realloc(tx->ai_near, (size_t)(found + 1) * 12);
                if (!q) return 0;
                tx->ai_near = q;
                memset(tx->ai_near[found], 0, 12);
                tx->ai_near[found][0] = (uint8_t)found;
                memcpy(tx->ai_near[found] + 8, &i, 4);
                found++;
            }
        }
        i = ws_u16(b, 4);
    } while (i < n);
    wr_u16(ai, 0x242, found);
    return 1;
}

/* FUN_0062e810 — pick ai+0x6c from the +0x250 list: (town u32 +0x2e0) mod
 * the number of free type-50 entries (else type-51), advanced past every
 * entry of the other kind up to it */
static int ai_near_pick(uint8_t *ai, const ws_townext_t *tx, const ws_town_t *t)
{
    uint16_t cnt = ws_u16(ai, 0x242), k;
    uint32_t n50 = 0, n51 = 0, j;
    uint8_t want;
    if (!cnt) return 1;
    for (k = 0; k < cnt; k++) {
        const uint8_t *b = town_bld(t, ws_u32(tx->ai_near[k], 8));
        if (!b) return 0;
        if (b[6] == 0) { if (b[3] == 50) n50++; else n51++; }
    }
    want = n50 ? 50 : 51;
    if (!(n50 ? n50 : n51)) return 0;        /* retail divides by zero */
    ai[0x6c] = (uint8_t)((int32_t)ws_u32(t->raw, 0x2e0) % (int32_t)(n50 ? n50 : n51));
    for (j = 0; j <= ai[0x6c]; j++) {
        const uint8_t *b;
        if (j >= cnt) return 0;      /* retail reads past the list */
        b = town_bld(t, ws_u32(tx->ai_near[j], 8));
        if (!b) return 0;
        if (b[6] != 0 || b[3] != want) ai[0x6c]++;
    }
    return 1;
}

/* FUN_00627ad0's building walk: three building indices (+0x244/+0x248/
 * +0x24c), each walk stopping at a type 52/53/55/56 building owned by
 * code 255 - town_bld_code, then the anchors and the near list. */
static int ai_bldwalk(uint8_t *ai, ws_townext_t *tx, const ws_town_t *t)
{
    uint8_t code = town_bld_code(t), wrapped = 0, k;
    uint16_t n = ws_u16(t->raw, 0x776);
    const uint8_t *e = NULL;
    if (code == 0xff) {
        wr_u16(ai, 0x08, 0xffff);
    } else {
        wr_i32(ai, 0x244, ws_u16(t->raw, 0x768));
        for (k = 0; k < 3; k++) {
            uint32_t cur = ws_u32(ai, 0x244 + 4u * k);
            while (cur < n) {
                uint8_t ty;
                e = town_bld(t, cur);
                ty = e[3];
                if ((ty == 55 || ty == 56 || ty == 52 || ty == 53) && e[2] == (uint8_t)(255 - code))
                    break;
                if (wrapped || ws_u16(e, 4) < n) cur = ws_u16(e, 4);
                else { wrapped = 1; cur = ws_u16(t->raw, 0x762); }
                wr_i32(ai, 0x244 + 4u * k, (int32_t)cur);
            }
            if (k != 2) {
                uint32_t nx;
                if (!e) return 0;    /* DEVIATION: retail reads a stale pointer */
                if (wrapped || ws_u16(e, 4) < n) nx = ws_u16(e, 4);
                else { wrapped = 1; nx = ws_u16(t->raw, 0x762); }
                wr_i32(ai, 0x248 + 4u * k, (int32_t)nx);
            }
        }
        if (!ai_anchor(ai, t)) return 0;
    }
    if (!ai_near_rebuild(ai, tx, t)) return 0;
    return ai_near_pick(ai, tx, t);
}

/*
 * ── FUN_00627ad0 @ 0x627ad0 — the townext AI-trader object (0x650) ──
 * Byte walk, the post-load building walk (ai_bldwalk) and the tail flag
 * derivation. `tx` is the owning townext record (the
 * ver<0x57 legacy frames and the tail timestamp gate read it);
 * `tick` = gw+0x14 (retail reads the absolute DAT_006de4b4).
 */
static const uint8_t *ai_read(uint8_t *ai, ws_townext_t *tx, uint32_t tick,
                              const uint8_t *cur, const uint8_t *end,
                              unsigned ver, const ws_town_t *towns, unsigned ntowns)
{
    uint8_t lo, hi;

    /* (FUN_00627f70 reset: frees embedded lists + zeroes scalars — the
     * calloc'd image is already in that state) */
    if (!have(cur, end, 0x10)) return NULL;
    memcpy(ai + 0x004, cur, 4);
    memcpy(ai + 0x000, cur + 4, 4);
    memcpy(ai + 0x57c, cur + 8, 4);
    memcpy(ai + 0x580, cur + 0xc, 4);
    cur += 0x10;
    if (ver < 0x57) {
        if (!rd(tx->raw, 0x000, &cur, end, 4)) return NULL;
    }
    if (!have(cur, end, 0x14)) return NULL;
    memcpy(ai + 0x584, cur, 4);
    memcpy(ai + 0x042, cur + 0x4, 2);
    memcpy(ai + 0x066, cur + 0x6, 2);
    memcpy(ai + 0x03c, cur + 0x8, 2);
    memcpy(ai + 0x068, cur + 0xa, 2);
    memcpy(ai + 0x03a, cur + 0xc, 2);
    memcpy(ai + 0x06a, cur + 0xe, 2);
    memcpy(ai + 0x044, cur + 0x10, 2);
    ai[0x78] = cur[0x12];
    ai[0x6d] = cur[0x13];
    cur += 0x14;
    if (ver < 0x4b) ai[0x5d4] = 2;
    else {
        if (!have(cur, end, 1)) return NULL;
        ai[0x5d4] = cur[0];
        cur += 1;
    }
    if (ver < 0x56) {
        wr_u16(tx->raw, 0x1018, 0x3fff);
        tx->raw[0x101a] = 2;
        ai[0x61c] = 1;
    } else {
        if (ver < 0x57) {
            if (!have(cur, end, 3)) return NULL;
            memcpy(tx->raw + 0x1018, cur, 2);
            tx->raw[0x101a] = cur[2];
            cur += 3;
        }
        if (!have(cur, end, 1)) return NULL;
        ai[0x61c] = cur[0];
        cur += 1;
    }
    if (ver < 0x60) ai[0x62c] = 0xff;
    else {
        if (!have(cur, end, 1)) return NULL;
        ai[0x62c] = cur[0];
        cur += 1;
    }

    /* five interleaved dword pairs: (+0x21c,+0x230) .. (+0x22c,+0x240) */
    if (!have(cur, end, 0x28)) return NULL;
    {
        int i;
        for (i = 0; i < 5; i++) {
            memcpy(ai + 0x21c + (size_t)i * 4, cur + (size_t)i * 8, 4);
            memcpy(ai + 0x230 + (size_t)i * 4, cur + (size_t)i * 8 + 4, 4);
        }
    }
    cur += 0x28;

    /* the +0x254 8-byte entry span [lo, hi) (0xff lo = none) */
    if (!have(cur, end, 2)) return NULL;
    hi = cur[0];                             /* ai+0x6e */
    lo = cur[1];                             /* ai+0x6f */
    ai[0x6e] = hi;
    ai[0x6f] = lo;
    cur += 2;
    if (lo != 0xff && lo < hi) {
        uint8_t b;
        if (hi > 0x7f) return NULL;          /* would overrun the 0x650
                                              * record (defensive; retail
                                              * trusts the save) */
        for (b = lo; b < hi; b++) {
            if (!rd(ai, 0x254 + (size_t)b * 8, &cur, end, 8)) return NULL;
        }
    }

    /* the post-load building walk (gated on +0x3a / +0x21e) */
    if (ws_u16(ai, 0x3a) != 0 || ws_u16(ai, 0x21e) != 0) {
        if (ai[0x5d3] >= ntowns || !towns) return NULL;  /* retail: any slot */
        if (!ai_bldwalk(ai, tx, &towns[ai[0x5d3]])) return NULL;
    }

    /* tail flag derivation (+0x78/+0x79/+0x578); the timestamp gate reads
     * townext+0x0 (+0x1e00) vs the sim tick (DAT_006de4b4 == gw+0x14) */
    if (ws_u16(ai, 0x3c) == 0 && ws_u16(ai, 0x3a) == 0) {
        ai[0x78] = 0;
        ai[0x79] = 0;
        ai[0x578] = 0xff;
        return cur;
    }
    ai[0x78] = 1;
    if (ws_u16(ai, 0x3c) == 0 && ws_u32(tx->raw, 0) + 0x1e00u <= tick) {
        ai[0x79] = 0;
        ai[0x578] = 0xff;
        return cur;
    }
    ai[0x79] = 1;
    ai[0x578] = 0xff;
    return cur;
}

/*
 * ── FUN_00633730 @ 0x633730 — one per-town 0x1024 side record ──
 * (the DAT_006df270 array; ctor FUN_006334b0 / reset FUN_006339c0 are
 * zero-inits the calloc'd record already satisfies)
 */
static const uint8_t *townext_read(ws_townext_t *tx, uint32_t tick,
                                   const uint8_t *cur, const uint8_t *end,
                                   unsigned ver, const ws_town_t *towns, unsigned ntowns)
{
    uint8_t *r = tx->raw;
    int i;
    uint8_t n;

    if (ver < 0x57) {
        /* legacy: the record is only the embedded AI object */
        tx->ai_present = 1;
        tx->ai[0x5d3] = r[4];
        return ai_read(tx->ai, tx, tick, cur, end, ver, towns, ntowns);
    }

    if (!rd(r, 0x0000, &cur, end, 4)) return NULL;
    if (!rd(r, 0x0004, &cur, end, 1)) return NULL;
    if (!rd(r, 0x1018, &cur, end, 2)) return NULL;
    if (!rd(r, 0x101a, &cur, end, 1)) return NULL;
    if (!rd(r, 0x101b, &cur, end, 1)) return NULL;
    if (!have(cur, end, 8)) return NULL;
    for (i = 0; i < 4; i++) {                /* interleaved byte pairs */
        r[0x1010 + i] = cur[2 * i];
        r[0x1014 + i] = cur[2 * i + 1];
    }
    cur += 8;

    /* list 1 (+0x101c chain, 8-B payloads) */
    free(tx->list1);
    tx->list1 = NULL;
    tx->list1_count = 0;
    if (!have(cur, end, 1)) return NULL;
    n = cur[0];
    cur += 1;
    if (n) {
        if (!have(cur, end, (size_t)n * 8)) return NULL;
        tx->list1 = malloc((size_t)n * 8);
        if (!tx->list1) return NULL;
        memcpy(tx->list1, cur, (size_t)n * 8);
        cur += (size_t)n * 8;
        tx->list1_count = n;
    }

    /* list 2 (+0x1020 chain, 0x10-B payloads) */
    free(tx->list2);
    tx->list2 = NULL;
    tx->list2_count = 0;
    if (!have(cur, end, 1)) return NULL;
    n = cur[0];
    cur += 1;
    if (n) {
        if (!have(cur, end, (size_t)n * 0x10)) return NULL;
        tx->list2 = malloc((size_t)n * 0x10);
        if (!tx->list2) return NULL;
        memcpy(tx->list2, cur, (size_t)n * 0x10);
        cur += (size_t)n * 0x10;
        tx->list2_count = n;
    }

    /* optional embedded AI trader */
    if (!have(cur, end, 1)) return NULL;
    n = cur[0];
    cur += 1;
    if (n == 0) return cur;
    tx->ai_present = 1;
    tx->ai[0x5d3] = r[4];                    /* obj+0x5d3 = the slot byte */
    return ai_read(tx->ai, tx, tick, cur, end, ver, towns, ntowns);
}

/* ── FUN_004d32f0 @ 0x4d32f0 — one gw+0x70 record (0x14 B verbatim) ── */
static const uint8_t *gw70_read(uint8_t *r, const uint8_t *cur,
                                const uint8_t *end)
{
    if (!have(cur, end, 0x14)) return NULL;
    memcpy(r, cur, 0x14);                    /* nine contiguous field reads */
    return cur + 0x14;
}

/* ── FUN_004febd0(0) @ 0x4febd0 — office ctor defaults. Free slots keep
 * these post-load (their save form is a 6-byte stub), so they are ported;
 * only the non-zero writes matter on a calloc'd image. ── */
static void office_ctor_defaults(uint8_t *r)
{
    wr_u16(r, 0x2c4, 0xffff);
    wr_u16(r, 0x2c8, 0xffff);
    r[0x2c6] = 0xff;
    wr_u16(r, 0x2ca, 0xffff);
    wr_u16(r, 0x2cc, 0xffff);
    wr_u16(r, 0x2ce, 0xffff);
    wr_u16(r, 0x2d0, 0xffff);
    memset(r + 0x2e4, 2, 4);
    wr_u16(r, 0x2ec, 0x32);
    wr_u16(r, 0x2f2, 0xffff);
}

/* ── FUN_004feff0 @ 0x4feff0 — one office record (0x44c) ── */
static const uint8_t *office_read(uint8_t *r, const uint8_t *cur,
                                  const uint8_t *end, unsigned ver)
{
    if (!rd(r, 0x2c4, &cur, end, 2)) return NULL;   /* owner */
    if (ws_u16(r, 0x2c4) == 0xffff) {               /* free slot: 6-B stub */
        if (!rd(r, 0x2c8, &cur, end, 2)) return NULL;
        if (!rd(r, 0x2ca, &cur, end, 2)) return NULL;
        return cur;
    }
    cur = storage_read(r, cur, end, ver);           /* storage at office+0 */
    if (!cur) return NULL;
    if (!have(cur, end, 0x1e)) return NULL;
    memcpy(r + 0x2c0, cur, 4);
    memcpy(r + 0x2c8, cur + 0x4, 2);
    r[0x2c6] = cur[0x6];                            /* town */
    r[0x2c7] = cur[0x7];
    memcpy(r + 0x2ca, cur + 0x8, 2);                /* chain next */
    memcpy(r + 0x2cc, cur + 0xa, 2);
    memcpy(r + 0x2d2, cur + 0xc, 2);
    memcpy(r + 0x2d4, cur + 0xe, 2);
    memcpy(r + 0x2ce, cur + 0x10, 2);
    memcpy(r + 0x2de, cur + 0x12, 6);
    memcpy(r + 0x2d8, cur + 0x18, 6);
    cur += 0x1e;
    if (ver < 0x68) memset(r + 0x2e4, 2, 4);
    else if (!rd(r, 0x2e4, &cur, end, 4)) return NULL;
    if (!have(cur, end, 0x12c)) return NULL;
    memcpy(r + 0x2d0, cur, 2);
    memcpy(r + 0x2d6, cur + 0x2, 2);
    memcpy(r + 0x2ec, cur + 0x4, 2);                /* capacity */
    memcpy(r + 0x2ee, cur + 0x6, 2);
    memcpy(r + 0x2f0, cur + 0x8, 2);
    memcpy(r + 0x2f2, cur + 0xa, 2);
    memcpy(r + 0x2f4, cur + 0xc, 0x60);
    memcpy(r + 0x354, cur + 0x6c, 0x60);
    memcpy(r + 0x3b8, cur + 0xcc, 0x60);            /* avg purchase prices */
    cur += 0x12c;
    if (ver > 0x81) {
        if (!rd(r, 0x3b4, &cur, end, 4)) return NULL;
    }
    if (!rd(r, 0x418, &cur, end, 8)) return NULL;
    if (!rd(r, 0x420, &cur, end, 8)) return NULL;
    if (!rd(r, 0x428, &cur, end, 8)) return NULL;
    if (ver < 0x78) {
        wr_i32(r, 0x430, 0);
        wr_i32(r, 0x434, 0);
    } else if (!rd(r, 0x430, &cur, end, 8)) return NULL;
    if (!rd(r, 0x438, &cur, end, 8)) return NULL;
    if (!rd(r, 0x440, &cur, end, 8)) return NULL;
    if (!rd(r, 0x448, &cur, end, 2)) return NULL;
    if (!rd(r, 0x44a, &cur, end, 2)) return NULL;
    if (ver > 0x65) {
        if (!rd(r, 0x2e8, &cur, end, 4)) return NULL;
    }
    return cur;
}

/* ── FUN_004f6240 @ 0x4f6240 — the merchant base record (+0x0..+0xe3,
 * +0xf0): one contiguous 0x10c-byte save image scattered field-wise; the
 * only reshuffles are the byte swaps at +0x33..+0x37 and the two
 * big-endian u16 assemblies at +0x22 and +0xe2. ── */
static const uint8_t *merchant_base_read(uint8_t *r, const uint8_t *cur,
                                         const uint8_t *end)
{
    if (!have(cur, end, 0x10c)) return NULL;
    memcpy(r + 0x00, cur, 4);                       /* gold */
    memcpy(r + 0x04, cur + 0x04, 4);
    memcpy(r + 0x08, cur + 0x08, 2);
    memcpy(r + 0x0a, cur + 0x0a, 2);
    memcpy(r + 0x0c, cur + 0x0c, 2);
    memcpy(r + 0x0e, cur + 0x0e, 2);
    memcpy(r + 0x10, cur + 0x10, 4);
    memcpy(r + 0x14, cur + 0x14, 2);
    memcpy(r + 0x16, cur + 0x16, 2);
    memcpy(r + 0x18, cur + 0x18, 10);               /* +0x18..+0x21 bytes */
    wr_u16(r, 0x22, (uint16_t)((cur[0x22] << 8) | cur[0x23]));  /* BE */
    r[0x24] = cur[0x24];
    r[0x25] = (cur[0x25] != 0);
    r[0x26] = cur[0x26];
    r[0x27] = cur[0x27];
    memcpy(r + 0x28, cur + 0x28, 4);
    memcpy(r + 0x2c, cur + 0x2c, 4);
    r[0x30] = cur[0x30];
    r[0x31] = cur[0x31];
    r[0x32] = cur[0x32];
    r[0x37] = cur[0x33];                            /* the +0x33..+0x37 swap */
    r[0x33] = cur[0x34];
    r[0x36] = cur[0x35];
    memcpy(r + 0x34, cur + 0x36, 2);
    memcpy(r + 0x38, cur + 0x38, 8);
    memcpy(r + 0xf0, cur + 0x40, 0x28);
    memcpy(r + 0x40, cur + 0x68, 0xa0);
    r[0xe0] = cur[0x108];
    r[0xe1] = cur[0x109];
    wr_u16(r, 0xe2, (uint16_t)(cur[0x10a] + (cur[0x10b] << 8)));
    return cur + 0x10c;
}

/* ── FUN_00534830 @ 0x534830 — the merchant +0x4d8 sub-object ── */
static const uint8_t *merchant_sub_read(uint8_t *r, const uint8_t *cur,
                                        const uint8_t *end, unsigned ver)
{
    /* r = merchant + 0x4d8 in retail; fields +0x60, +0x0(0x30), +0x30 */
    if (!rd(r, 0x60, &cur, end, 4)) return NULL;
    if (!rd(r, 0x00, &cur, end, 0x30)) return NULL;
    if (ver < 0x74) {
        memset(r + 0x30, 0, 0x30);
        return cur;
    }
    if (!rd(r, 0x30, &cur, end, 0x30)) return NULL;
    return cur;
}

/* ── FUN_004f6fa0 @ 0x4f6fa0 — the merchant core (base + tables +
 * turnover fields + the +0x4d8 sub-object) ── */
static const uint8_t *merchant_core_read(uint8_t *r, const uint8_t *cur,
                                         const uint8_t *end, unsigned ver)
{
    cur = merchant_base_read(r, cur, end);
    if (!cur) return NULL;
    if (!rd(r, 0x118, &cur, end, 4)) return NULL;
    if (ver < 0x5d) {
        memset(r + 0x11c, 0, 0x1e0);
        memset(r + 0x2fc, 0, 0xa0);
        if (!have(cur, end, 0x3c0)) return NULL;    /* 0x3c4 total - the 4 */
        cur += 0x3c0;
    } else {
        if (!rd(r, 0x11c, &cur, end, 0x1e0)) return NULL;
        if (!rd(r, 0x2fc, &cur, end, 0xa0)) return NULL;
    }
    if (ver < 0x6e) memcpy(r + 0x3c4, r + 0x2fc, 0xa0);
    else if (!rd(r, 0x3c4, &cur, end, 0xa0)) return NULL;
    if (ver < 0x5e) wr_i32(r, 0x464, 0x3f800000);   /* 1.0f favour scale */
    else if (!rd(r, 0x464, &cur, end, 4)) return NULL;
    if (!rd(r, 0x39c, &cur, end, 0x28)) return NULL;
    /* the turnover block: 4 dwords, TWO u16s (+0x478/+0x47a — the record
     * hole at +0x47c is never written), then 22 dwords +0x480..+0x4d4;
     * the save span is 0x6c contiguous bytes */
    if (!have(cur, end, 0x6c)) return NULL;
    memcpy(r + 0x468, cur, 0x10);
    memcpy(r + 0x478, cur + 0x10, 2);
    memcpy(r + 0x47a, cur + 0x12, 2);
    memcpy(r + 0x480, cur + 0x14, 0x58);
    cur += 0x6c;
    return merchant_sub_read(r + 0x4d8, cur, end, ver);
}

/* ── FUN_004f4100 @ 0x4f4100 — one merchant record + route arrays ── */
static const uint8_t *merchant_read(ws_merchant_t *m, const uint8_t *cur,
                                    const uint8_t *end, unsigned ver)
{
    uint8_t *r = m->raw;
    int i;

    cur = merchant_core_read(r, cur, end, ver);
    if (!cur) return NULL;
    if (!have(cur, end, 0xc)) return NULL;
    memcpy(r + 0x53c, cur, 4);
    memcpy(r + 0x540, cur + 4, 4);
    memcpy(r + 0x544, cur + 8, 2);
    r[0x546] = cur[0xa];
    r[0x547] = cur[0xb];
    cur += 0xc;
    if (ver < 0x6b) {
        /* legacy: +0x548 pairs filled from an x87 __ftol chain the
         * decompile does not expose the source of — nothing below ver
         * 0x82 validates end-to-end anyway (campaign gap); refuse rather
         * than guess */
        return NULL;
    }
    if (!rd(r, 0x608, &cur, end, 4)) return NULL;
    if (!rd(r, 0x548, &cur, end, 0x60)) return NULL;
    if (ver < 0x7e) memcpy(r + 0x5a8, r + 0x548, 0x60);
    else if (!rd(r, 0x5a8, &cur, end, 0x60)) return NULL;
    wr_u16(r, 0x620, 0);
    if (!rd(r, 0x60c, &cur, end, 0x14)) return NULL;
    for (i = 0; i < 10; i++) {
        uint16_t len = (uint16_t)(ws_u16(r, 0x60c + (size_t)i * 2) & 0x7fff);
        free(m->route[i]);
        m->route[i] = NULL;
        if (len != 0) {
            size_t n = (size_t)len * 2;
            if (!have(cur, end, n)) return NULL;
            m->route[i] = malloc(n);
            if (!m->route[i]) return NULL;
            memcpy(m->route[i], cur, n);
            /* legacy (<0x7b) copies n bytes but advances only 4 (!) */
            if (ver < 0x7b) {
                if (!have(cur, end, 4)) return NULL;
                cur += 4;
            } else {
                cur += n;
            }
        }
    }
    return cur;
}

/* ── FUN_005351d0 @ 0x5351d0 — the GAME_WORLD +0xe8 blob (this=gw+0xe8):
 * 0xa00 bytes verbatim + 8 slot bytes + one 0x28 block per non-0xff slot ── */
static const uint8_t *gwblob_read(worldsave_t *ws, const uint8_t *cur,
                                  const uint8_t *end)
{
    int i;
    if (!rd(ws->gw, 0xe8, &cur, end, 0xa00)) return NULL;
    if (!rd(ws->gw, 0xae8, &cur, end, 8)) return NULL;
    for (i = 0; i < 8; i++) {
        if (ws->gw[0xae8 + i] != 0xff) {
            if (!have(cur, end, 0x28)) return NULL;
            memcpy(ws->blk28[i], cur, 0x28);
            cur += 0x28;
        }
    }
    return cur;
}

/* ── FUN_0052bbe0 @ 0x52bbe0 — one gw+0xb10 slot object (0x2c): 0x1c-B
 * head + (ver>=0x72) u16 count + count x 0x10-B ring entries. `entries`
 * may be NULL for the ver<0x81 discard reads (cursor-only). ── */
static const uint8_t *slot16_read(uint8_t *head, uint8_t (**entries)[0x10],
                                  const uint8_t *cur, const uint8_t *end,
                                  unsigned ver)
{
    uint16_t n;

    if (!have(cur, end, 0x1c)) return NULL;
    if (head) memcpy(head, cur, 0x1c);       /* 8 bytes + 4 + 8 + 8 */
    cur += 0x1c;
    if (ver < 0x72) {
        if (head) wr_u16(head, 0x1c, 0);     /* old lists emptied */
        return cur;
    }
    if (!have(cur, end, 2)) return NULL;
    n = ws_u16(cur, 0);
    cur += 2;
    if (head) wr_u16(head, 0x1c, n);
    if (entries) {
        free(*entries);
        *entries = NULL;
    }
    if (n != 0) {
        if (!have(cur, end, (size_t)n * 0x10)) return NULL;
        if (entries) {
            *entries = malloc((size_t)n * 0x10);
            if (!*entries) return NULL;
            memcpy(*entries, cur, (size_t)n * 0x10);
        }
        cur += (size_t)n * 0x10;
    }
    return cur;
}

/* ── FUN_00533da0 @ 0x533da0 — the gw+0xe4 node list (recursive in
 * retail; iterative here). Each node: 0x11 B of fields, a u16-length blob
 * retail reads PAST but never stores, then the has-next flag. ── */
static const uint8_t *enodes_read(worldsave_t *ws, const uint8_t *cur,
                                  const uint8_t *end)
{
    uint16_t cap = 0, n = 0;
    ws_gwnode_t *arr = NULL;

    for (;;) {
        uint16_t bloblen;
        if (n == cap) {
            ws_gwnode_t *na;
            cap = cap ? (uint16_t)(cap * 2) : 8;
            na = realloc(arr, (size_t)cap * sizeof(*arr));
            if (!na) { free(arr); return NULL; }
            arr = na;
        }
        if (!have(cur, end, 0x12)) { free(arr); return NULL; }
        memcpy(&arr[n].f04, cur, 4);
        memcpy(&arr[n].f08, cur + 4, 4);
        memcpy(arr[n].b0c, cur + 8, 4);
        memcpy(&arr[n].f10, cur + 0xc, 4);
        bloblen = ws_u16(cur, 0x10);
        cur += 0x12;
        if (!have(cur, end, (size_t)bloblen + 1)) { free(arr); return NULL; }
        cur += bloblen;                      /* skipped, never stored */
        n++;
        if (*cur++ == 0) break;              /* has-next flag */
    }
    ws->enodes = arr;
    ws->enode_count = n;
    return cur;
}

/*
 * ════ the SHIPS block (FUN_00504230 + subtree) ════
 */

/* ── FUN_004fdeb0 @ 0x4fdeb0 — one 0x10 side record ── */
static const uint8_t *siderec_read(uint8_t *r, const uint8_t *cur,
                                   const uint8_t *end, unsigned ver)
{
    if (!rd(r, 0x0, &cur, end, 2)) return NULL;
    if (!have(cur, end, ver < 0x78 ? 0x10 : 0xe)) return NULL;
    r[0x2] = cur[0];
    r[0x3] = cur[1];
    memcpy(r + 0x4, cur + 2, 4);
    memcpy(r + 0xc, cur + 6, 2);
    cur += 8;
    if (ver < 0x78) cur += 2;                /* legacy 2-byte skip */
    r[0x8] = cur[0];
    r[0x9] = cur[1];
    r[0xa] = cur[2];
    r[0xb] = cur[3];
    cur += 4;
    if (ver < 0x78) cur += 2;                /* second legacy skip */
    r[0xe] = (cur[0] != 0);
    r[0xf] = cur[1];
    return cur + 2;
}

/*
 * FUN_005182b0 (ship_reweigh, ports in src/ships.c) transcribed onto the
 * ship byte image — retail runs it at the end of every live-ship load to
 * recompute the DERIVED cargo fields: per-ware unit rounding, cargo value
 * (+0x114), quantized load (+0x118), hold penalty (+0x11c), crew need
 * (+0x120). Field offsets per ships.h; tables shared with ships.c. The
 * cargo value is retail's arithmetic, as in ships.c (x87.h): `amt` spilled
 * to m32, the product through __ftol (quirk #106), the sum wrapping mod
 * 2^32 — oracle-verified on raw records (rh_hooks.c ws_ship_reweigh).
 */
void worldsave_ship_reweigh(uint8_t *r)
{
    uint32_t value = 0, load = 0;
    int32_t penalty, crew_need = 0, load_bodies;
    int k;

    for (k = 0; k < 24; k++) {
        int32_t unit = (k >= ECON_NGOODS) ? 10
                     : econ_barrel_flag[k] ? 200 : 2000;
        int32_t amt = ws_i32(r, 0x54 + (size_t)k * 4);
        float   avg;
        amt -= amt % unit;
        wr_i32(r, 0x54 + (size_t)k * 4, amt);
        load += (uint32_t)amt;
        memcpy(&avg, r + 0xb4 + (size_t)k * 4, 4);
        /* retail 0x518317: fild amt; fstp m32; fld; fmul m32 avg; __ftol */
        value += (uint32_t)x87_ftol((long double)spill32((long double)amt) * avg);
    }
    wr_i32(r, 0x114, (int32_t)value);
    load_bodies = (int32_t)load + (int32_t)r[0x156] * 2000;      /* pax */

    if (ship_base_crew[r[0xe] & 3] < ws_u16(r, 0x40))
        penalty = (int32_t)(ws_u16(r, 0x40) - ship_base_crew[r[0xe] & 3]) * 400;
    else
        penalty = 0;
    for (k = 0; k < 24; k++) {
        uint8_t slot = r[0x13c + k];
        if (slot < 6) {
            penalty   += ship_fitting_weight[slot];
            crew_need += ship_fitting_crew[slot];
        }
    }
    penalty += (int32_t)ws_u16(r, 0x154) * 10;          /* aux hold */
    wr_i32(r, 0x11c, penalty);
    wr_i32(r, 0x120, crew_need);
    wr_i32(r, 0x118, ((load_bodies + 199) / 200) * 200);
}

/*
 * ── FUN_00516520 @ 0x516520 — the ship core (0x54 B of fields + route) ──
 * BE u16s at +0x2 (signed) and +0x3a. A loaded route pointer (+0x24) with
 * needs_free(+0x36) set streams count + count x 4-B waypoints; with
 * needs_free clear retail re-SOLVES the shared town route via
 * FUN_00445010 over the 0x6ddbb0 town-coordinate table (indexed through
 * the gw+0x18 slot->id table!) — seam here (route_shared), no cursor use.
 */
static const uint8_t *ship_core_read(ws_ship_t *sp, const uint8_t *cur,
                                     const uint8_t *end)
{
    uint8_t *r = sp->raw;
    uint32_t saved_route;

    if (!have(cur, end, 0x54)) return NULL;
    memcpy(r + 0x04, cur, 2);
    r[0x0] = cur[2];
    r[0xe] = cur[3];
    r[0xf] = cur[4];
    r[0x1] = cur[5];
    wr_u16(r, 0x02, (uint16_t)(((int8_t)cur[6] * 0x100) + cur[7]));  /* BE */
    memcpy(r + 0x10, cur + 0x08, 4);
    memcpy(r + 0x14, cur + 0x0c, 4);
    memcpy(r + 0x06, cur + 0x10, 2);
    memcpy(r + 0x08, cur + 0x12, 2);
    memcpy(r + 0x0a, cur + 0x14, 2);
    memcpy(r + 0x0c, cur + 0x16, 2);
    memcpy(r + 0x18, cur + 0x18, 4);
    memcpy(r + 0x1c, cur + 0x1c, 4);
    memcpy(r + 0x20, cur + 0x20, 4);
    memcpy(&saved_route, cur + 0x24, 4);     /* the stale route POINTER */
    memcpy(r + 0x28, cur + 0x28, 4);
    memcpy(r + 0x2c, cur + 0x2c, 4);
    memcpy(r + 0x30, cur + 0x30, 4);
    memcpy(r + 0x34, cur + 0x34, 2);
    r[0x36] = cur[0x36];
    r[0x37] = cur[0x37];
    r[0x38] = cur[0x38];
    r[0x39] = cur[0x39];
    wr_u16(r, 0x3a, (uint16_t)((cur[0x3a] << 8) | cur[0x3b]));       /* BE */
    memcpy(r + 0x3c, cur + 0x3c, 2);
    memcpy(r + 0x3e, cur + 0x3e, 2);
    memcpy(r + 0x40, cur + 0x40, 2);
    memcpy(r + 0x42, cur + 0x42, 2);
    memcpy(r + 0x44, cur + 0x44, 4);
    memcpy(r + 0x48, cur + 0x48, 4);
    memcpy(r + 0x4c, cur + 0x4c, 4);
    memcpy(r + 0x50, cur + 0x50, 4);
    cur += 0x54;

    if (saved_route != 0) {
        if (r[0x36] != 0) {                  /* owned route: count + points */
            uint16_t n;
            if (!have(cur, end, 2)) return NULL;
            n = ws_u16(cur, 0);
            cur += 2;
            free(sp->route);
            sp->route = NULL;
            sp->route_len = 0;
            if (n != 0) {
                if (!have(cur, end, (size_t)n * 4)) return NULL;
                sp->route = malloc((size_t)n * 4);
                if (!sp->route) return NULL;
                memcpy(sp->route, cur, (size_t)n * 4);
                cur += (size_t)n * 4;
                sp->route_len = n;
            }
        } else {
            sp->route_shared = 1;            /* re-solved by retail (seam) */
        }
    }
    return cur;
}

/* ── FUN_00517990 @ 0x517990 — one ship record ── */
static const uint8_t *ship_read(ws_ship_t *sp, const uint8_t *cur,
                                const uint8_t *end, unsigned ver)
{
    uint8_t *r = sp->raw;
    uint16_t state;

    if (!rd(r, 0x134, &cur, end, 2)) return NULL;
    state = ws_u16(r, 0x134);
    if (ver < 0x70 && state > 9 && state < 0xff)
        wr_u16(r, 0x134, ++state);           /* legacy state-id inserts */
    if (ver < 0x71 && state > 10 && state < 0xff)
        wr_u16(r, 0x134, ++state);

    if (state > 0x16) {                      /* dead/free slot */
        if (!rd(r, 0x006, &cur, end, 2)) return NULL;
        if (ver < 0x83) {
            r[0x137] = 0;
        } else {
            if (!have(cur, end, 1)) return NULL;
            r[0x137] = cur[0];
            cur += 1;
        }
        r[0x0] = 0xff;
        wr_u16(r, 0x04, 0xffff);
        wr_i32(r, 0x24, 0);
        r[0x36] = 0;
        wr_u16(r, 0x0c, 0xffff);
        wr_u16(r, 0x0a, 0xffff);
        return cur;
    }

    cur = ship_core_read(sp, cur, end);
    if (!cur) return NULL;
    if (!rd(r, 0x054, &cur, end, 0x60)) return NULL;    /* cargo */
    if (!rd(r, 0x0b4, &cur, end, 0x60)) return NULL;    /* avg prices */
    if (!rd(r, 0x114, &cur, end, 4)) return NULL;
    if (!rd(r, 0x124, &cur, end, 4)) return NULL;
    if (!rd(r, 0x128, &cur, end, 4)) return NULL;
    if (!rd(r, 0x12c, &cur, end, 4)) return NULL;
    if (!rd(r, 0x130, &cur, end, 2)) return NULL;
    if (!rd(r, 0x132, &cur, end, 2)) return NULL;
    if (!have(cur, end, 2)) return NULL;
    r[0x136] = cur[0];
    r[0x137] = cur[1];
    cur += 2;
    if (!rd(r, 0x13a, &cur, end, 1)) return NULL;
    if (!rd(r, 0x13b, &cur, end, 1)) return NULL;
    if (!rd(r, 0x138, &cur, end, 2)) return NULL;
    if (!rd(r, 0x13c, &cur, end, 0x18)) return NULL;    /* equipment */
    if (!rd(r, 0x154, &cur, end, 2)) return NULL;
    if (!have(cur, end, 2)) return NULL;
    r[0x156] = cur[0];                                  /* pax */
    r[0x157] = cur[1];
    cur += 2;
    if (ver < 0x79) {
        r[0x158] = 0;
        r[0x159] = 0xff;
        wr_u16(r, 0x15a, 0);
    } else {
        if (!have(cur, end, 4)) return NULL;
        r[0x158] = cur[0];
        r[0x159] = cur[1];
        memcpy(r + 0x15a, cur + 2, 2);
        cur += 4;
    }
    if (!have(cur, end, 0x24)) return NULL;
    r[0x15c] = (cur[0] != 0);
    r[0x15d] = cur[1];
    wr_u16(r, 0x15e, (uint16_t)((cur[2] << 8) | cur[3]));            /* BE */
    memcpy(r + 0x160, cur + 4, 0x20);                   /* the name */
    cur += 0x24;
    worldsave_ship_reweigh(r);                          /* FUN_005182b0 */
    return cur;
}

/* ── FUN_005014e0 @ 0x5014e0 — one 0x3c convoy record ── */
static const uint8_t *convoy_read(uint8_t *r, const uint8_t *cur,
                                  const uint8_t *end, unsigned ver)
{
    uint16_t state;

    if (!have(cur, end, 0x20)) return NULL;
    r[0x0] = cur[0];
    r[0x1] = cur[1];
    memcpy(r + 0x02, cur + 0x02, 2);
    memcpy(r + 0x04, cur + 0x04, 4);
    memcpy(r + 0x08, cur + 0x08, 2);
    memcpy(r + 0x0a, cur + 0x0a, 2);
    memcpy(r + 0x0c, cur + 0x0c, 4);
    memcpy(r + 0x10, cur + 0x10, 2);
    memcpy(r + 0x12, cur + 0x12, 2);
    state = ws_u16(r, 0x12);
    if (ver < 0x70 && state > 9 && state < 0xff)
        wr_u16(r, 0x12, ++state);
    if (ver < 0x71 && state > 10 && state < 0xff)
        wr_u16(r, 0x12, ++state);
    memcpy(r + 0x14, cur + 0x14, 2);
    memcpy(r + 0x16, cur + 0x16, 2);
    memcpy(r + 0x18, cur + 0x18, 4);
    memcpy(r + 0x1c, cur + 0x1c, 2);
    r[0x1e] = cur[0x1e];
    r[0x1f] = cur[0x1f];
    cur += 0x20;
    if (ver < 0x73) {
        if (!rd(r, 0x02, &cur, end, 2)) return NULL;    /* re-read +0x2 */
        if (!have(cur, end, 6)) return NULL;
        cur += 6;                                       /* to param+0x28 */
    }
    if (!rd(r, 0x20, &cur, end, 4)) return NULL;
    if (ver < 0x73) {
        memset(r + 0x24, 0xff, 0x10);
        memset(r + 0x34, 0xff, 4);
        wr_u16(r, 0x38, 0xffff);
        return cur;
    }
    if (!rd(r, 0x24, &cur, end, 0x10)) return NULL;
    if (!rd(r, 0x34, &cur, end, 4)) return NULL;
    if (!rd(r, 0x38, &cur, end, 2)) return NULL;
    return cur;
}

/* ── FUN_005138b0 @ 0x5138b0 — one owned-fleet controller payload ──
 * (ctor FUN_00513720 defaults applied by the caller; ver<0x7f routes to
 * the legacy FUN_00513a40 — not ported, nothing below 0x7f validates) */
static const uint8_t *fleet_read(ws_fleet_t *f, const uint8_t *cur,
                                 const uint8_t *end, unsigned ver)
{
    uint8_t *h = f->head;
    uint16_t n;

    if (ver < 0x7f) return NULL;             /* FUN_00513a40 legacy payload */
    if (!have(cur, end, 0x11)) return NULL;
    memcpy(h + 0x08, cur, 2);                /* entry count */
    memcpy(h + 0x0a, cur + 0x2, 2);
    memcpy(h + 0x0c, cur + 0x4, 2);
    h[0x0e] = cur[0x6];
    h[0x0f] = cur[0x7];
    memcpy(h + 0x10, cur + 0x8, 2);
    memcpy(h + 0x12, cur + 0xa, 2);
    h[0x14] = cur[0xc];
    h[0x15] = (cur[0xd] != 0);
    memcpy(h + 0x16, cur + 0xe, 2);
    n = ws_u16(h, 0x08);
    {
        uint8_t has_map = cur[0x10];
        cur += 0x11;
        if (has_map) {
            cur = map_obj_read(f->map, &f->map_grid, cur, end, ver);
            if (!cur) return NULL;
        }
    }
    free(f->entries);
    f->entries = NULL;
    if (n != 0) {
        if (!have(cur, end, (size_t)n * 8)) return NULL;
        f->entries = malloc((size_t)n * 8);
        if (!f->entries) return NULL;
        memcpy(f->entries, cur, (size_t)n * 8);
        cur += (size_t)n * 8;
    }
    return cur;
}

/* FUN_00513720 — fleet-controller ctor defaults (nonzero ones only) */
static void fleet_ctor_defaults(uint8_t *h)
{
    wr_u16(h, 0x0c, 0xffff);
    h[0x0e] = 0xff;
    h[0x0f] = 0xff;
    wr_u16(h, 0x10, 0xffff);
    wr_u16(h, 0x12, 0xffff);
    h[0x14] = 0xff;
}

void worldsave_ships_free(ws_ships_t *sh)
{
    uint16_t i, n = ws_u16(sh->img, 0xf4);
    int k;

    free(sh->siderecs);
    if (sh->ships) {
        for (i = 0; i < n; i++)
            free(sh->ships[i].route);
        free(sh->ships);
    }
    free(sh->convoys);
    for (k = 0; k < 5; k++) {
        free(sh->fleets[k].map_grid);
        free(sh->fleets[k].entries);
    }
    memset(sh, 0, sizeof(*sh));
}

int worldsave_ships_read(ws_ships_t *sh, worldsave_t *ws, const uint8_t *cur,
                         const uint8_t *end, const uint8_t **cursor_out)
{
    uint8_t *img = sh->img;
    uint16_t n, i;
    unsigned ver;
    int k;

    memset(sh, 0, sizeof(*sh));

    /* the container header: the block's own version u16, then 16 u16s in
     * retail's (non-monotone) write order */
    if (!have(cur, end, 0x22)) goto fail;
    ver = ws_u16(cur, 0);
    sh->ver = ver;
    memcpy(img + 0xe0, cur + 0x02, 2);
    memcpy(img + 0xe2, cur + 0x04, 2);
    memcpy(img + 0xe4, cur + 0x06, 2);
    memcpy(img + 0xe8, cur + 0x08, 2);
    memcpy(img + 0xea, cur + 0x0a, 2);
    memcpy(img + 0xec, cur + 0x0c, 2);
    memcpy(img + 0xee, cur + 0x0e, 2);
    memcpy(img + 0xf0, cur + 0x10, 2);
    memcpy(img + 0xf2, cur + 0x12, 2);       /* side-record count */
    memcpy(img + 0xf4, cur + 0x14, 2);       /* ship count */
    memcpy(img + 0xf6, cur + 0x16, 2);       /* convoy count */
    memcpy(img + 0xe6, cur + 0x18, 2);       /* segregated free head */
    memcpy(img + 0xfa, cur + 0x1a, 2);
    memcpy(img + 0xfc, cur + 0x1c, 2);
    memcpy(img + 0xfe, cur + 0x1e, 2);
    memcpy(img + 0xf8, cur + 0x20, 2);
    cur += 0x22;

    /* side records (container+0x0) */
    n = ws_u16(img, 0xf2);
    if (n != 0) {
        sh->siderecs = calloc(n, WS_SIDEREC_STRIDE);
        if (!sh->siderecs) goto fail;
        for (i = 0; i < n; i++) {
            cur = siderec_read(sh->siderecs[i], cur, end, ver);
            if (!cur) goto fail;
        }
    }

    /* ships (container+0x4 = DAT_006dd7a4). (The DAT_006cbdd8-gated
     * FUN_0045bf80 call after the loop is a global-manager notify — no
     * cursor use, not ported.) */
    n = ws_u16(img, 0xf4);
    if (n != 0) {
        sh->ships = calloc(n, sizeof(ws_ship_t));
        if (!sh->ships) goto fail;
        for (i = 0; i < n; i++) {
            cur = ship_read(&sh->ships[i], cur, end, ver);
            if (!cur) goto fail;
        }
    }

    /* convoys (container+0x8) */
    n = ws_u16(img, 0xf6);
    if (n != 0) {
        sh->convoys = calloc(n, WS_CONVOY_STRIDE);
        if (!sh->convoys) goto fail;
        for (i = 0; i < n; i++) {
            cur = convoy_read(sh->convoys[i], cur, end, ver);
            if (!cur) goto fail;
        }
    }

    /* the storm registry +0x20 (16 x 0xc verbatim), each entry's +0xa u16
     * zeroed after the copy */
    if (!rd(img, 0x20, &cur, end, 0xc0)) goto fail;
    for (k = 0; k < 16; k++)
        wr_u16(img, 0x2a + (size_t)k * 0xc, 0);

    /* the five owned-fleet controllers (container+0xc). ver<0x63 uses a
     * count-driven legacy loop (first img+0xf8 slots); both route into
     * fleet_read, which rejects the pre-0x7f payload format. */
    if (ver < 0x63) {
        uint16_t cnt = ws_u16(img, 0xf8);
        for (k = 0; k < 5; k++) {
            if ((uint16_t)k >= cnt) continue;
            fleet_ctor_defaults(sh->fleets[k].head);
            sh->fleets[k].present = 1;
            cur = fleet_read(&sh->fleets[k], cur, end, ver);
            if (!cur) goto fail;
        }
    } else {
        for (k = 0; k < 5; k++) {
            uint8_t flag;
            if (!have(cur, end, 1)) goto fail;
            flag = *cur++;
            if (!flag) continue;
            fleet_ctor_defaults(sh->fleets[k].head);
            sh->fleets[k].present = 1;
            cur = fleet_read(&sh->fleets[k], cur, end, ver);
            if (!cur) goto fail;
        }
    }

    /* post-load fixup 1: recount every merchant's ships (merchant+0x47c —
     * derived, never in the save: quirk #92) by walking its +0xe chain
     * through ship+0x4 links */
    if (ws && ws->merchants) {
        uint16_t mc = ws_merchant_count(ws);
        uint16_t sc = ws_u16(img, 0xf4);
        for (i = mc; i-- > 0;) {
            uint8_t *m = ws->merchants[i].raw;
            int32_t cnt = 0;
            uint16_t s = ws_u16(m, 0xe);
            uint32_t steps = 0;
            while (s < sc && steps++ <= sc) {
                cnt++;
                s = ws_u16(sh->ships[s].raw, 0x4);
            }
            wr_i32(m, 0x47c, cnt);
        }
    }

    /* post-load fixup 2: state-0xf ships (in convoy) with +0x50/+0x52
     * companion refs pointing at ships that are neither state 0xf nor
     * 0x12 get the ref cleared (dangling after a lossy save) */
    n = ws_u16(img, 0xf4);
    for (i = 0; i < n; i++) {
        if (ws_u16(sh->ships[i].raw, 0x134) != 0xf) continue;
        for (k = 0; k < 2; k++) {
            uint16_t ref = ws_u16(sh->ships[i].raw, 0x50 + (size_t)k * 2);
            if (ref < n) {
                uint16_t st = ws_u16(sh->ships[ref].raw, 0x134);
                if (st != 0xf && st != 0x12)
                    wr_u16(sh->ships[i].raw, 0x50 + (size_t)k * 2, 0xffff);
            }
        }
    }

    *cursor_out = cur;
    return 1;

fail:
    worldsave_ships_free(sh);
    *cursor_out = NULL;
    return 0;
}

/*
 * ════ the PENDING-OPERATIONS block (FUN_004d6350) + block 4 ════
 */

/* ── FUN_0051a9b0 @ 0x51a9b0 — one 0x10 pending-operation record ──
 * (array ctor FUN_0051a850 / dtor FUN_0051aab0 = alloc bookkeeping) */
static const uint8_t *pendop_read(ws_pendop_t *op, const uint8_t *cur,
                                  const uint8_t *end)
{
    uint8_t *r = op->raw;
    uint8_t  opc;

    if (!have(cur, end, 8)) return NULL;
    r[0x0] = cur[0];
    r[0x1] = cur[1];
    memcpy(r + 0x2, cur + 2, 2);
    r[0x4] = cur[4];                         /* the opcode */
    r[0x5] = cur[5];
    memcpy(r + 0x6, cur + 6, 2);
    cur += 8;
    opc = r[0x4];

    if (opc == 0x29 || opc == 0x47 || opc == 0x63 || opc == 0x83) {
        /* 8-byte head into +0x8..+0xf (the +0xc dword sizes a heap blob
         * that REPLACES the +0x8 slot after the alloc) */
        uint32_t n;
        if (!have(cur, end, 8)) return NULL;
        memcpy(r + 0x8, cur, 8);
        cur += 8;
        n = ws_u32(r, 0xc);
        wr_i32(r, 0x8, 0);                   /* ptr slot stays zero */
        if (n != 0) {
            if (n > 0x100000 || !have(cur, end, n)) return NULL;
            op->blob = malloc(n);
            if (!op->blob) return NULL;
            memcpy(op->blob, cur, n);
            op->blob_len = n;
            cur += n;
        }
        return cur;
    }
    if ((opc >= 0x3c && opc <= 0x40) || opc == 0x71) {
        /* a 0x10-byte heap head whose FIRST dword sizes a second blob;
         * the port keeps head+blob concatenated in op->blob */
        uint32_t n;
        if (!have(cur, end, 0x10)) return NULL;
        memcpy(&n, cur, 4);
        if (n > 0x100000 || !have(cur, end, 0x10 + (size_t)n)) return NULL;
        op->blob = malloc(0x10 + (size_t)n);
        if (!op->blob) return NULL;
        memcpy(op->blob, cur, 0x10 + (size_t)n);
        op->blob_len = 0x10 + n;
        cur += 0x10 + (size_t)n;
        return cur;
    }
    /* plain payload: 8 inline bytes at +0x8 */
    if (!rd(r, 0x8, &cur, end, 8)) return NULL;
    return cur;
}

/* ── FUN_004d6350 @ 0x4d6350 — the pending-operations container ── */
int worldsave_pendops_read(ws_pendops_t *po, const uint8_t *cur,
                           const uint8_t *end, const uint8_t **cursor_out)
{
    uint16_t n, i;

    memset(po, 0, sizeof(*po));
    if (!have(cur, end, 10)) goto fail;
    po->ver = ws_u32(cur, 0) & 0xffff;       /* own version dword; the
                                              * shipped saves carry 0xAFFE
                                              * in the high half */
    memcpy(po->img + 0x6, cur + 4, 2);       /* count */
    memcpy(po->img + 0x4, cur + 6, 2);
    memcpy(po->img + 0x8, cur + 8, 2);
    cur += 10;
    if (po->ver < 2) {
        wr_u16(po->img, 0xa, 0);
    } else {
        if (!have(cur, end, 2)) goto fail;
        memcpy(po->img + 0xa, cur, 2);
        cur += 2;
    }
    n = ws_u16(po->img, 0x6);
    if (n != 0) {
        po->ops = calloc(n, sizeof(ws_pendop_t));
        if (!po->ops) goto fail;
        for (i = 0; i < n; i++) {
            cur = pendop_read(&po->ops[i], cur, end);
            if (!cur) goto fail;
        }
    }
    *cursor_out = cur;
    return 1;
fail:
    worldsave_pendops_free(po);
    *cursor_out = NULL;
    return 0;
}

void worldsave_pendops_free(ws_pendops_t *po)
{
    uint16_t i, n = ws_u16(po->img, 0x6);
    if (po->ops) {
        for (i = 0; i < n; i++)
            free(po->ops[i].blob);
        free(po->ops);
    }
    memset(po, 0, sizeof(*po));
}

/* ── FUN_004d4bc0 @ 0x4d4bc0 — block 4: a u16 + count x 0xdc verbatim ── */
int worldsave_blk4_read(ws_blk4_t *b4, const uint8_t *cur,
                        const uint8_t *end, const uint8_t **cursor_out)
{
    uint16_t n;

    memset(b4, 0, sizeof(*b4));
    if (!have(cur, end, 4)) goto fail;
    memcpy(b4->img + 0x0, cur, 2);
    memcpy(b4->img + 0x2, cur + 2, 2);
    cur += 4;
    n = ws_u16(b4->img, 0x2);
    if (n != 0) {
        if (!have(cur, end, (size_t)n * 0xdc)) goto fail;
        b4->recs = malloc((size_t)n * 0xdc);
        if (!b4->recs) goto fail;
        memcpy(b4->recs, cur, (size_t)n * 0xdc);
        cur += (size_t)n * 0xdc;
    }
    *cursor_out = cur;
    return 1;
fail:
    worldsave_blk4_free(b4);
    *cursor_out = NULL;
    return 0;
}

void worldsave_blk4_free(ws_blk4_t *b4)
{
    free(b4->recs);
    memset(b4, 0, sizeof(*b4));
}

/*
 * ════ the TIMER-WHEEL block (FUN_004d81e0) ════
 */

/* FUN_005311d0 (stdcall tick, &day, &month, &year): the calendar of a
 * tick with retail's month table DAT_00672d78 — the month comes out 1-based
 * and the day subtracts the LOW BYTE of the previous month's cumulative days
 * (byte_672D76[2·m]), so Oct–Dec days are off by 256 (truncated to a byte). */
static void timer_calendar(uint32_t tick, uint8_t *day, uint8_t *month, uint16_t *year)
{
    static const uint16_t cum[13] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 };
    int32_t days = (int32_t)tick >> 8;
    uint16_t y = (uint16_t)(days / 365);
    int32_t v = days - 365 * y;
    uint8_t m = 0;
    *year = y;
    if (v >= 0) {
        do
            m++;
        while (m < 13 && cum[m] <= v);
    }
    *month = m;
    *day = (uint8_t)(v - (m ? (cum[m - 1] & 0xff) : 0) + 1);
}

/* FUN_004d8dd0: the head record sifts down the tick-sorted active list. */
static void timer_sift_head(ws_timerops_t *to)
{
    uint16_t n = ws_u16(to->img, 0xc), h = ws_u16(to->img, 0x8), nx, link_owner;
    uint8_t *hr, *pr;
    if (h >= n) return;
    hr = to->recs[h].raw;
    nx = ws_u16(hr, 0x4);
    if (nx >= n || ws_u32(hr, 0) < ws_u32(to->recs[nx].raw, 0))
        return;
    memcpy(to->img + 0x8, &nx, 2);                 /* the head moves on */
    link_owner = nx;
    for (;;) {
        pr = to->recs[link_owner].raw;
        nx = ws_u16(pr, 0x4);
        if (nx >= n) {                             /* to the tail */
            uint16_t ff = 0xffff;
            memcpy(hr + 0x4, &ff, 2);
            memcpy(pr + 0x4, &h, 2);
            return;
        }
        if (ws_u32(hr, 0) < ws_u32(to->recs[nx].raw, 0)) {
            memcpy(hr + 0x4, &nx, 2);
            memcpy(pr + 0x4, &h, 2);
            return;
        }
        link_owner = nx;
    }
}

/* The opcode-2 rebase (FUN_004d81e0's tail): a year-anchored event (opcode
 * 2, tick >= 0x42d56000) is unlinked, its day-of-year (+0x8 mod 365) is put
 * into the head's year + 250, pushed a year at a time past the head's tick,
 * its calendar (+0xf day, +0x10 month) refreshed, pushed on the head and
 * sifted into place. The walk resumes at the unlinked record's old link. */
static void timerops_rebase(ws_timerops_t *to)
{
    uint16_t n = ws_u16(to->img, 0xc), cur;
    uint8_t *link = to->img + 0x8;                 /* the link that leads to cur */
    if (!to->recs) return;
    cur = ws_u16(link, 0);
    while (cur < n) {
        uint8_t *r = to->recs[cur].raw;
        if (ws_u16(r, 0x6) == 2 && ws_u32(r, 0) >= 0x42d56000u) {
            uint16_t head, doy, yr;
            uint32_t ht, t;
            memcpy(link, r + 0x4, 2);              /* unlink */
            doy = (uint16_t)(ws_u16(r, 0x8) % 365);
            memcpy(r + 0x8, &doy, 2);
            head = ws_u16(to->img, 0x8);
            ht = head < n ? ws_u32(to->recs[head].raw, 0) : 0;   /* DEVIATION: retail reads past */
            t = ((uint32_t)(doy + 365u * (ht / 0x16d00u)) << 8) + 250u;
            while (t <= ht)
                t += 93440u;
            wr_i32(r, 0, (int32_t)t);
            timer_calendar(t, r + 0xf, r + 0x10, &yr);
            memcpy(r + 0x4, &head, 2);              /* push on the head */
            memcpy(to->img + 0x8, &cur, 2);
            timer_sift_head(to);
        } else {
            link = r + 0x4;
        }
        cur = ws_u16(link, 0);
    }
}

int worldsave_timerops_read(ws_timerops_t *to, const uint8_t *cur,
                            const uint8_t *end, const uint8_t **cursor_out)
{
    uint16_t n, i;

    memset(to, 0, sizeof(*to));
    if (!have(cur, end, 6)) goto fail;
    memcpy(to->img + 0x8, cur, 2);           /* active-list head */
    memcpy(to->img + 0xa, cur + 2, 2);
    memcpy(to->img + 0xc, cur + 4, 2);       /* record count */
    cur += 6;

    n = ws_u16(to->img, 0xc);
    if (n != 0) {
        to->recs = calloc(n, sizeof(ws_timerop_t));
        if (!to->recs) goto fail;
        /* the whole record array is ONE verbatim copy... */
        for (i = 0; i < n; i++) {
            if (!rd(to->recs[i].raw, 0, &cur, end, 0x18)) goto fail;
        }
        /* (retail creates the DAT_006dd8b4 singleton + FUN_00511270(0)
         * here — global-manager state, no cursor use, not ported) */

        /* ...then the per-opcode extras in a second pass */
        for (i = 0; i < n; i++) {
            uint8_t *r = to->recs[i].raw;
            int16_t  opc = (int16_t)ws_u16(r, 0x6);
            if (opc == 0x1b) {
                /* rec+0x8 <- FUN_00511690(rec+0x10) resolve: seamed;
                 * the waypoint stream is n x 4 B (expanded to n x 0x10
                 * in retail's heap array at rec+0xc — derived) */
                uint16_t wn = ws_u16(r, 0x12);
                wr_i32(r, 0x8, 0);
                wr_i32(r, 0xc, 0);
                if (wn != 0) {
                    if (!have(cur, end, (size_t)wn * 4)) goto fail;
                    to->recs[i].blob = malloc((size_t)wn * 4);
                    if (!to->recs[i].blob) goto fail;
                    memcpy(to->recs[i].blob, cur, (size_t)wn * 4);
                    to->recs[i].blob_len = (uint32_t)wn * 4;
                    cur += (size_t)wn * 4;
                }
            } else if (opc == 0x34 && r[0x15] > 6 && ws_u32(r, 0x8) != 0) {
                /* FUN_004f3a40: 3 head bytes + 1 pad, then 0x7f-tagged
                 * 4-byte chain links, then one terminator byte — kept
                 * verbatim (retail builds an 8-B node chain) */
                const uint8_t *b = cur;
                if (!have(cur, end, 5)) goto fail;
                b += 4;
                while (*b == 0x7f) {
                    b += 5;
                    if (!have(b, end, 1)) goto fail;
                }
                b += 1;
                to->recs[i].blob = malloc((size_t)(b - cur));
                if (!to->recs[i].blob) goto fail;
                memcpy(to->recs[i].blob, cur, (size_t)(b - cur));
                to->recs[i].blob_len = (uint32_t)(b - cur);
                wr_i32(r, 0x8, 0);
                cur = b;
            }
        }
    }

    timerops_rebase(to);
    /* (FUN_005c6c80 notify of the DAT_006e5558 singleton: not ported) */

    *cursor_out = cur;
    return 1;
fail:
    worldsave_timerops_free(to);
    *cursor_out = NULL;
    return 0;
}

void worldsave_timerops_free(ws_timerops_t *to)
{
    uint16_t i, n = ws_u16(to->img, 0xc);
    if (to->recs) {
        for (i = 0; i < n; i++)
            free(to->recs[i].blob);
        free(to->recs);
    }
    memset(to, 0, sizeof(*to));
}

/* ── FUN_0052fb60 @ 0x52fb60 — the GAME_WORLD block (header + towns) ── */

int worldsave_gw_read(worldsave_t *ws, const uint8_t *cur, const uint8_t *end,
                      unsigned ver, const uint8_t **cursor_out)
{
    uint8_t *gw = ws->gw;
    uint32_t n, i;

    memset(ws, 0, sizeof(*ws));

    /* world header scalars */
    if (!rd(gw, 0x00, &cur, end, 1)) goto fail;
    if (!rd(gw, 0x01, &cur, end, 1)) goto fail;
    if (!rd(gw, 0x02, &cur, end, 2)) goto fail;
    if (!rd(gw, 0x04, &cur, end, 2)) goto fail;
    if (!rd(gw, 0x10, &cur, end, 4)) goto fail;   /* town count */
    if (!rd(gw, 0x06, &cur, end, 2)) goto fail;
    if (!rd(gw, 0x08, &cur, end, 2)) goto fail;   /* office capacity/sentinel */
    if (!rd(gw, 0x0a, &cur, end, 2)) goto fail;   /* merchant count */

    if (ver < 0x5e) {                             /* legacy 4-byte skip */
        if (!have(cur, end, 4)) goto fail;
        cur += 4;
    }

    if (!have(cur, end, 0xb6)) goto fail;
    gw[0x89] = (cur[0] != 0);
    gw[0x8c] = cur[1];
    gw[0x8a] = (cur[2] == 0x7f);
    gw[0x8b] = cur[3];
    memcpy(gw + 0x0c, cur + 4, 4);
    memcpy(gw + 0x14, cur + 8, 4);                /* the sim tick */
    memcpy(gw + 0x7c, cur + 0xc, 2);
    memcpy(gw + 0x7e, cur + 0xe, 2);              /* office free-list head */
    memcpy(gw + 0x18, cur + 0x10, 0x28);          /* slot -> town id table */
    memcpy(gw + 0x40, cur + 0x38, 0x28);          /* slot -> class table */
    gw[0x8d] = cur[0x60];
    gw[0x8e] = cur[0x61];
    memcpy(gw + 0x90, cur + 0x62, 7 * 0xc);       /* seven 12-byte records */
    cur += 0xb6;

    /* (retail frees the previous towns array + DAT_006df270 here; the port
     * starts from a zeroed ws so there is nothing to free) */

    /* the towns array (gw+0x68), stride 0x9f8, ctor FUN_0051b100 — the
     * port calloc-zeroes instead; every field the ver>=0x6f read path
     * leaves unwritten is ctor-zeroed in retail too, except a handful of
     * 0xffff index defaults the deserializer always overwrites */
    n = ws_town_count(ws);
    if (n != 0) {
        if (n > 0x1000) goto fail;                /* sanity (defensive) */
        ws->towns = calloc(n, sizeof(ws_town_t));
        if (!ws->towns) goto fail;
        for (i = 0; i < n; i++) {
            cur = town_read(&ws->towns[i], gw, cur, end, ver);
            if (!cur) goto fail;
            ws->towns[i].raw[0x2c0] = (uint8_t)i; /* slot = array index */
        }
    }

    /* (DAT_006cbdc8 singleton bring-up + FUN_004482c0: no cursor use,
     * global-manager state — deliberately not ported, see worldsave.h) */

    /* the town-distance byte matrix (gw+0x6c), n x n */
    if (n != 0) {
        ws->town_dist = malloc((size_t)n * n);
        if (!ws->town_dist) goto fail;
        if ((size_t)(end - cur) < (size_t)n * n) goto fail;
        memcpy(ws->town_dist, cur, (size_t)n * n);
        cur += (size_t)n * n;
    }
    if (ver > 0x59) {
        if (!have(cur, end, 4)) goto fail;
        cur += 4;
    }

    /* the DAT_006df270 per-town side array (stride 0x1024; ctor
     * FUN_006334b0 zero-inits — calloc covers it). Retail sets each
     * record's slot byte (+0x4) to the index BEFORE deserializing (the
     * save then overwrites it on the modern path). */
    if (n != 0) {
        ws->townext = calloc(n, sizeof(ws_townext_t));
        if (!ws->townext) goto fail;
        for (i = 0; i < n; i++) {
            ws->townext[i].raw[4] = (uint8_t)i;
            cur = townext_read(&ws->townext[i], ws_tick(ws), cur, end, ver, ws->towns, n);
            if (!cur) goto fail;
        }
    }

    /* the gw+0x70 records (count = gw+0x6 u16, 0x14 B each) */
    {
        uint16_t c = ws_u16(gw, 0x06);
        if (c != 0) {
            uint16_t k;
            ws->gw70 = calloc(c, 0x14);
            if (!ws->gw70) goto fail;
            for (k = 0; k < c; k++) {
                cur = gw70_read(ws->gw70[k], cur, end);
                if (!cur) goto fail;
            }
        }
    }

    /* the offices (count = gw+0x8 u16 = the capacity/sentinel; ctor
     * FUN_004febb0 per slot — free slots keep its defaults) */
    {
        uint16_t c = ws_u16(gw, 0x08);
        if (c != 0) {
            uint16_t k;
            ws->offices = calloc(c, WS_OFFICE_STRIDE);
            if (!ws->offices) goto fail;
            for (k = 0; k < c; k++)
                office_ctor_defaults(ws->offices[k]);
            for (k = 0; k < c; k++) {
                cur = office_read(ws->offices[k], cur, end, ver);
                if (!cur) goto fail;
            }
        }
    }

    /* the merchants (count = gw+0xa u16), then gw+0x80 = the count */
    {
        uint16_t c = ws_u16(gw, 0x0a);
        if (c != 0) {
            uint16_t k;
            ws->merchants = calloc(c, sizeof(ws_merchant_t));
            if (!ws->merchants) goto fail;
            memcpy(gw + 0x80, gw + 0x0a, 2);
            for (k = 0; k < c; k++) {
                cur = merchant_read(&ws->merchants[k], cur, end, ver);
                if (!cur) goto fail;
            }
        }
    }

    /* the gw+0xe8 blob (FUN_005351d0) */
    cur = gwblob_read(ws, cur, end);
    if (!cur) goto fail;

    /* the gw+0xb10 16 x 0x2c slot objects (FUN_0052bbe0): 16 for
     * ver<0x76, else 15 + (ver<0x81) THREE discard reads into a stack
     * temp retail immediately frees (cursor-only here) */
    {
        int k, nslots = (ver < 0x76) ? 16 : 15;
        for (k = 0; k < nslots; k++) {
            cur = slot16_read(gw + 0xb10 + (size_t)k * 0x2c,
                              &ws->slot16[k], cur, end, ver);
            if (!cur) goto fail;
        }
        if (ver >= 0x76 && ver < 0x81) {
            for (k = 0; k < 3; k++) {
                cur = slot16_read(NULL, NULL, cur, end, ver);
                if (!cur) goto fail;
            }
        }
    }

    /* the gw+0xe4 node list (flag byte + FUN_00533da0 recursion; the
     * pointer slot stays zero in the image, nodes in ws->enodes) */
    if (!have(cur, end, 1)) goto fail;
    if (*cur++ != 0) {
        cur = enodes_read(ws, cur, end);
        if (!cur) goto fail;
    }

    if (ver > 0x6c) {
        if (!have(cur, end, 1)) goto fail;
        gw[0x8f] = *cur++;
    }

    /* === end of FUN_0052fb60: in the shipped .pats the next dword is the
     * 0xAFFE marker FUN_00549f40 reads before FUN_00504230's block === */
    *cursor_out = cur;
    return 1;

fail:
    worldsave_free(ws);
    *cursor_out = NULL;
    return 0;
}

void worldsave_free(worldsave_t *ws)
{
    uint32_t i, n = ws_town_count(ws);
    uint16_t m = ws_merchant_count(ws);
    if (ws->towns) {
        for (i = 0; i < n; i++) {
            free(ws->towns[i].bld);
            free(ws->towns[i].grid);
            free(ws->towns[i].nodes);
        }
        free(ws->towns);
    }
    free(ws->town_dist);
    if (ws->townext) {
        for (i = 0; i < n; i++) {
            free(ws->townext[i].list1);
            free(ws->townext[i].list2);
            free(ws->townext[i].ai_near);
        }
        free(ws->townext);
    }
    free(ws->gw70);
    free(ws->offices);
    if (ws->merchants) {
        for (i = 0; i < m; i++) {
            int k;
            for (k = 0; k < 10; k++)
                free(ws->merchants[i].route[k]);
        }
        free(ws->merchants);
    }
    for (i = 0; i < 16; i++)
        free(ws->slot16[i]);
    free(ws->enodes);
    memset(ws, 0, sizeof(*ws));
}

/* ══ the AI-PLAYER / PIRATE block (FUN_00611ae0, the sixth sub-block) —
 * the Class11 manager singleton @ 0x6e55d0 (worldsave.h has the class
 * tree + the pirate identification; game-world-tick.md quirk #67 has the
 * every-tick consumer FUN_006127c0) ══ */

/* the armament-classification weight tables: DAT_00672cd0, the inline
 * "  MM`:" string constant, DAT_00672ce4 (bytes dumped from the exe) */
static const uint8_t  aiw_a[6] = {0x3c, 0x50, 0x3c, 0x50, 0x5a, 0x5a};
static const uint8_t  aiw_b[6] = {0x20, 0x20, 0x4d, 0x4d, 0x60, 0x3a};
static const uint16_t aiw_c[6] = {0x1e0, 0xa0, 0x1e0, 0xa0, 0x78, 0x78};

/* FUN_0061a4e0 ctor defaults — only the fields that survive the load are
 * transcribed; the ctor's ship-index-0 peeks (+0x140/+0x144, the +0x13c
 * classification) are overwritten by the ver>0x21/0x23 reads resp. the
 * post-unit reclassification below (for ver <= 0x21/0x23 retail would
 * keep the ship-0 garbage — legacy, left zero here) */
static void aiunit_ctor(ws_aiunit_t *u, uint16_t id, int is_ai)
{
    uint8_t *r = u->raw;
    r[0x10] = 0x80;
    wr_u16(r, 0x128, 0xffff);
    wr_u16(r, 0x138, id);
    r[0x26]  = 4;
    r[0x148] = 4;
    r[0x14a] = 1;
    wr_i32(r, 0x14c, -1);
    r[0x154] = 0xff;
    r[0x161] = 12;
    /* +0x12c = the owning player (a pointer: left zero) */
    /* the 0x1168 extended-unit alloc path resets +0x127 post-ctor */
    r[0x127] = is_ai ? 0 : 1;
}

/* FUN_006263d0 — the embedded ship-controller record (this = unit+0x4;
 * +0x4 is the controlled SHIP index, the rest movement/order scalars) */
static const uint8_t *aiunit_core_read(uint8_t *r, const uint8_t *cur,
                                       const uint8_t *end)
{
    if (!rd(r, 0x04, &cur, end, 4)) return NULL;
    if (!rd(r, 0x08, &cur, end, 2)) return NULL;
    if (!rd(r, 0x0a, &cur, end, 2)) return NULL;
    if (!rd(r, 0x0c, &cur, end, 2)) return NULL;
    if (!rd(r, 0x0e, &cur, end, 2)) return NULL;
    if (!rd(r, 0x10, &cur, end, 1)) return NULL;
    if (!rd(r, 0x11, &cur, end, 1)) return NULL;
    if (!rd(r, 0x14, &cur, end, 4)) return NULL;
    if (!rd(r, 0x18, &cur, end, 4)) return NULL;
    if (!rd(r, 0x1c, &cur, end, 4)) return NULL;
    if (!rd(r, 0x24, &cur, end, 2)) return NULL;
    if (!rd(r, 0x26, &cur, end, 1)) return NULL;
    return cur;
}

/* FUN_0061a880 — one AI unit (per-ship controller) */
static const uint8_t *aiunit_read(ws_aiunit_t *u, const uint8_t *cur,
                                  const uint8_t *end, unsigned ver,
                                  uint16_t id, int is_ai)
{
    uint8_t *r = u->raw;
    aiunit_ctor(u, id, is_ai);
    u->present = 1;
    if (ver < 0x5c) {
        uint8_t v;
        if (!rd(&v, 0, &cur, end, 1)) return NULL;
        wr_u16(r, 0x128, v == 0xff ? 0xffff : v);
    } else {
        if (!rd(r, 0x128, &cur, end, 2)) return NULL;
    }
    if (!rd(r, 0x12a, &cur, end, 1)) return NULL;
    if (!rd(r, 0x130, &cur, end, 1)) return NULL;
    if (!rd(r, 0x131, &cur, end, 1)) return NULL;
    if (!rd(r, 0x132, &cur, end, 1)) return NULL;
    if (!rd(r, 0x13a, &cur, end, 2)) return NULL;
    if (!rd(r, 0x13d, &cur, end, 1)) return NULL;
    if (ver > 0x21) {
        if (!rd(r, 0x13e, &cur, end, 1)) return NULL;
        if (!rd(r, 0x140, &cur, end, 2)) return NULL;
    }
    if (ver > 0x23) {
        if (!rd(r, 0x142, &cur, end, 1)) return NULL;
        if (!rd(r, 0x144, &cur, end, 4)) return NULL;
    }
    if (ver > 0x56) {
        if (!rd(r, 0x162, &cur, end, 1)) return NULL;
    }
    cur = aiunit_core_read(r, cur, end);
    if (!cur) return NULL;
    r[0x161] = 0;
    r[0x148] = r[0x26];
    return cur;
}

/* the post-unit armament classification (inline in FUN_00604600): weigh
 * the controlled ship's 0x18 armament slots (ship+0x13c, types < 6) and
 * set unit+0x13c = "melee-heavy" — derived; skipped when sh == NULL */
static void aiunit_classify(ws_aiunit_t *u, const ws_ships_t *sh)
{
    uint32_t ship = ws_aiunit_ship(u);
    int sum1 = 0, sum2 = 0, j;
    if (!sh || ship >= ws_u16(sh->img, 0xf4)) return;
    for (j = 0; j < 0x18; j++) {
        uint8_t b = sh->ships[ship].raw[0x13c + j];
        if (b < 6) {
            int w = (int)aiw_a[b] * (int)aiw_b[b];
            sum1 += w;
            sum2 += w + (w * -0x1e0) / ((int)aiw_c[b] * 6);
        }
    }
    u->raw[0x13c] = (sum2 * 0x25d < sum1 * 0x12d) ? 1 : 0;
}

/* FUN_00602ef0 — one auto-route record (0x38 B; ctor FUN_00602a90 called
 * with (i,1,0,0,0,0,0xc,player,0,0xff,8) — only the surviving fields are
 * transcribed, its movement math is overwritten by the reads below).
 * UNEXERCISED by the shipped fixtures (zero route words everywhere). */
static const uint8_t *airoute_read(ws_airoute_t *rt, const uint8_t *cur,
                                   const uint8_t *end, unsigned ver,
                                   uint16_t idx)
{
    uint8_t *r = rt->raw;
    wr_u16(r, 0x2c, idx);
    wr_u16(r, 0x34, 8);
    wr_u16(r, 0x24, 0xff);
    rt->present = 1;
    if (!rd(r, 0x00, &cur, end, 2)) return NULL;
    if (!rd(r, 0x02, &cur, end, 2)) return NULL;
    if (!rd(r, 0x04, &cur, end, 2)) return NULL;
    if (!rd(r, 0x06, &cur, end, 2)) return NULL;
    if (!rd(r, 0x08, &cur, end, 2)) return NULL;
    if (!rd(r, 0x0a, &cur, end, 2)) return NULL;
    if (!rd(r, 0x0c, &cur, end, 4)) return NULL;
    if (!rd(r, 0x10, &cur, end, 4)) return NULL;
    if (!rd(r, 0x14, &cur, end, 4)) return NULL;
    if (!rd(r, 0x18, &cur, end, 1)) return NULL;
    if (!rd(r, 0x1c, &cur, end, 4)) return NULL;
    if (ver < 0x55) {
        wr_u16(r, 0x24, 0xffff);
    } else if (ver < 0x5c) {
        uint8_t v;
        if (!rd(&v, 0, &cur, end, 1)) return NULL;
        wr_u16(r, 0x24, v == 0xff ? 0xffff : v);
    } else {
        if (!rd(r, 0x24, &cur, end, 2)) return NULL;
    }
    /* +0x30 (the 0x67aae0 atan-table heading) and, for ver >= 0x5c,
     * +0x32 (a _rand()-scaled respawn counter) — derived, seamed */
    if (ver < 0x5c) {
        uint8_t n = r[0x18], j;
        for (j = 0; j < n; j++)
            if (!rd(r, 0x32, &cur, end, 2)) return NULL;  /* legacy: last wins */
    }
    return cur;
}

/* FUN_0061a1d0 — take a node slot off the free list, growing every array
 * by 32 nodes (64 half-node slots) and adding a layer when it is empty.
 * Returns 0 when the slot capacity is exhausted (retail goes on with 0xffff). */
static int aigraph_grow(ws_aiplayer_t *p)
{
    uint8_t *r = p->raw;
    ws_aigraph_t *g = &p->graph;
    uint16_t cap0, cap, ecap, i;
    if (ws_u16(r, 0x20) != 0xffff) return 1;
    ecap = ws_u16(r, 0x58);
    if (ecap >= 0xffbf) return 0;
    cap0 = ws_u16(r, 0x56);
    cap = (uint16_t)(cap0 + 32);
    ecap = (uint16_t)(ecap + 64);
    wr_u16(r, 0x20, cap0);
    wr_u16(r, 0x56, cap);
    wr_u16(r, 0x5a, (uint16_t)(ws_u16(r, 0x5a) + 1));
    wr_u16(r, 0x58, ecap);
#define GROW(f, n) do { void *q_ = realloc(g->f, (size_t)(n) * sizeof *g->f); if (!q_) return 0; g->f = q_; } while (0)
    GROW(type, cap); GROW(owner, cap); GROW(freenext, cap);
    GROW(boxa, ecap); GROW(la1, ecap); GROW(la2, ecap);
    GROW(boxb, ecap); GROW(lb1, ecap); GROW(lb2, ecap);
#undef GROW
    /* retail leaves the new tails uninitialized (never read before written) */
    memset(g->type + cap0, 0, 32);
    memset(g->owner + cap0, 0, 64); memset(g->freenext + cap0, 0, 64);
    memset(g->boxa + 2 * cap0, 0, 128); memset(g->la1 + 2 * cap0, 0, 128); memset(g->la2 + 2 * cap0, 0, 128);
    memset(g->boxb + 2 * cap0, 0, 128); memset(g->lb1 + 2 * cap0, 0, 128); memset(g->lb2 + 2 * cap0, 0, 128);
    for (i = cap0; i < cap - 1; i++) g->freenext[i] = (uint16_t)(i + 1);
    g->freenext[cap - 1] = 0xffff;
    return 1;
}

/* push half-node pair (2n, 2n+1) on the list (l1, l2, head at raw+hoff) */
static void aigraph_link(uint8_t *r, uint16_t *l1, uint16_t *l2, unsigned hoff, uint16_t n)
{
    uint16_t head = ws_u16(r, hoff), a = (uint16_t)(2 * n), b = (uint16_t)(2 * n + 1);
    l1[b] = head;
    l2[b] = a;
    if (head != 0xffff) l2[head] = b;
    l1[a] = b;
    l2[a] = 0xffff;
    wr_u16(r, hoff, a);
}

/* FUN_00619450 — add a node: type, owner (an u8 argument), pairs
 * (a4, a6) at +0x28 and (a5, a7) at +0x38 */
static uint16_t aigraph_add(ws_aiplayer_t *p, uint8_t type, uint8_t owner,
                            uint16_t a4, uint16_t a5, uint16_t a6, uint16_t a7)
{
    uint8_t *r = p->raw;
    ws_aigraph_t *g = &p->graph;
    uint16_t n;
    if (!aigraph_grow(p)) return 0xffff;
    n = ws_u16(r, 0x20);
    wr_u16(r, 0x20, g->freenext[n]);
    g->type[n] = type;
    g->owner[n] = owner;
    g->boxa[2 * n] = a4; g->boxa[2 * n + 1] = a6;
    g->boxb[2 * n] = a5; g->boxb[2 * n + 1] = a7;
    aigraph_link(r, g->la1, g->la2, 0x34, n);
    aigraph_link(r, g->lb1, g->lb2, 0x44, n);
    if (n >= ws_u16(r, 0x54)) wr_u16(r, 0x54, (uint16_t)(n + 1));
    return n;
}

/* the two nodes FUN_00604600 adds for a live slot (w0 != 0xffff) of a
 * 0x40 x 8-B table: a box from the slot (types 3 / 2), then that box grown
 * by 200 (types 5 / 4). 16-bit arithmetic, as retail stores it. */
static void aigraph_slot(ws_aiplayer_t *p, const uint8_t *s, uint8_t t1, uint8_t t2, uint8_t idx)
{
    const ws_aigraph_t *g = &p->graph;
    uint16_t w0 = ws_u16(s, 0), w1 = ws_u16(s, 2), w2 = ws_u16(s, 4), w3 = ws_u16(s, 6), n;
    if (w0 == 0xffff) return;
    n = aigraph_add(p, t1, idx,
                    (uint16_t)(17 * ((w1 & 1) + 2 * w0 - w2 + 1)), (uint16_t)(17 * (w1 - w2 - w3 + 1)),
                    (uint16_t)(17 * ((w1 & 1) + 2 * w0 + w3 + 1)), (uint16_t)(17 * (w1 + 1)));
    if (n == 0xffff) return;
    aigraph_add(p, t2, idx, (uint16_t)(g->boxa[2 * n] - 200), (uint16_t)(g->boxb[2 * n] - 200),
                (uint16_t)(g->boxa[2 * n + 1] + 200), (uint16_t)(g->boxb[2 * n + 1] + 200));
}

/* FUN_00604600 — the base per-player deserialize (vtbl+0x10 of the
 * 0x1e98 class; the 0x2f24 class prefixes it via aiplayer_ai_read) */
static const uint8_t *aiplayer_base_read(ws_aiplayer_t *p, const uint8_t *cur,
                                         const uint8_t *end, unsigned ver,
                                         const ws_ships_t *sh)
{
    uint8_t *r = p->raw;
    uint16_t n_all, words, bits;
    uint32_t i;
    uint8_t count;

    r[0x5c] = 0;
    if (!rd(r, 0x558, &cur, end, 1)) return NULL;   /* group count */
    count = r[0x558];
    if (ver < 0x5c) {
        uint8_t v[5];
        if (!rd(v, 0, &cur, end, 5)) return NULL;
        wr_u16(r, 0x658, v[0]);
        wr_u16(r, 0x65a, v[1]);
        wr_u16(r, 0x10, v[2] == 0xff ? 0xffff : v[2]);
        wr_u16(r, 0x65c, v[3] == 0xff ? 0xffff : v[3]);
        /* v[4] is read and discarded by retail */
    } else {
        if (!rd(r, 0x658, &cur, end, 2)) return NULL;  /* chain-1 count */
        if (!rd(r, 0x65a, &cur, end, 2)) return NULL;  /* chain-2 count */
        if (!rd(r, 0x010, &cur, end, 2)) return NULL;  /* chain-1 head */
        if (!rd(r, 0x65c, &cur, end, 2)) return NULL;  /* chain-2 head */
    }
    wr_u16(r, 0x12, 0xffff);
    if (!rd(r, 0x65e, &cur, end, 2)) return NULL;
    if (!rd(r, 0x660, &cur, end, 2)) return NULL;
    if (!rd(r, 0xad4, &cur, end, 2)) return NULL;
    if (!rd(r, 0xad6, &cur, end, 2)) return NULL;
    if (!rd(r, 0xad8, &cur, end, 2)) return NULL;
    if (!rd(r, 0xada, &cur, end, 2)) return NULL;
    if (!rd(r, 0xadc, &cur, end, 4)) return NULL;
    if (ver < 0x23) r[0x12e8] = 0;
    else if (!rd(r, 0x12e8, &cur, end, 1)) return NULL;
    if (ver < 0x28) {
        wr_u16(r, 0x130c, 0);
        r[0x130e] = 1;
    } else {
        if (!rd(r, 0x130c, &cur, end, 2)) return NULL;
        if (!rd(r, 0x130e, &cur, end, 1)) return NULL;
    }
    for (i = 0; i < count; i++)
        wr_u16(r, 0x15c + i * 2, 0);
    if (ver < 0x2a) {
        r[0x5c] = 1;
    } else {
        if (!rd(r, 0x5c, &cur, end, 1)) return NULL;
        if (r[0x5c]) wr_u16(r, 0x15c, 1);
    }
    if (ver < 0x31) {
        r[0x670] = 0x40;
        r[0x671] = 5;
    } else {
        if (!rd(r, 0x670, &cur, end, 1)) return NULL;
        if (!rd(r, 0x671, &cur, end, 1)) return NULL;
    }
    if (ver > 0x49) {
        if (!rd(r, 0x1e90, &cur, end, 1)) return NULL;
        if (!rd(r, 0x1e91, &cur, end, 1)) return NULL;
    }
    if (ver > 0x56) {
        if (!rd(r, 0xaca, &cur, end, 1)) return NULL;
        if (!rd(r, 0xacb, &cur, end, 1)) return NULL;
    }
    if (ver < 0x5d) {
        wr_u16(r, 0x1e94, 0x800);
        r[0xad2] = (uint8_t)((ws_u16(r, 0x35a) != 0xff) + 1);
    } else {
        if (!rd(r, 0x1e94, &cur, end, 2)) return NULL;
        if (!rd(r, 0xad2, &cur, end, 1)) return NULL;
    }
    n_all = (uint16_t)(ws_u16(r, 0x658) + ws_u16(r, 0x65a));
    wr_u16(r, 0x14, n_all);
    if (n_all) {
        p->units = calloc(n_all, sizeof(ws_aiunit_t));
        p->tbl2  = calloc(n_all, sizeof(uint16_t));
        p->next  = calloc(n_all, sizeof(uint16_t));
        p->unode0 = calloc(n_all, sizeof(uint16_t));
        p->unode6 = calloc(n_all, sizeof(uint16_t));
        if (!p->units || !p->tbl2 || !p->next || !p->unode0 || !p->unode6) return NULL;
    }
    /* the per-group table: convoy id (+0x35a), two flag bytes; groups 0/1
     * carry a u32 at +0xa84 (ver >= 0x21) */
    r[0xac8] = 1;
    for (i = 0; i < count; i++) {
        if (!rd(r, 0x35a + i * 2, &cur, end, 2)) return NULL;
        if (!rd(r, 0x5d + i, &cur, end, 1)) return NULL;
        if (!rd(r, 0x559 + i, &cur, end, 1)) return NULL;
        if (i < 2) {
            if (ver < 0x21) wr_i32(r, 0xa84 + i * 4, -1);
            else if (!rd(r, 0xa84 + i * 4, &cur, end, 4)) return NULL;
        }
        if (r[0x5d + i] == 0) r[0xac8] = 0;
    }
    /* (ver <= 0x49: retail re-derives +0x1e90/+0x1e91 from the group-0/1
     * convoy's lead ship through the side-record array — legacy-only,
     * cursor-neutral, seamed) */
    if (ver < 0x5c) wr_u16(r, 0xace, 8);
    else if (!rd(r, 0xace, &cur, end, 2)) return NULL;
    words = ws_u16(r, 0xace);
    bits = (uint16_t)(words << 5);
    wr_u16(r, 0xacc, bits);
    if (words) {
        p->routemask = calloc(words, sizeof(uint32_t));
        p->routes    = calloc(bits, sizeof(ws_airoute_t));
        if (!p->routemask || !p->routes) return NULL;
        for (i = 0; i < words; i++)
            if (!rd((uint8_t *)&p->routemask[i], 0, &cur, end, 4)) return NULL;
    }
    /* the two n_all u16 tables (ver < 0x5c: 0xff u8 slots each, values
     * >= n_all -> 0xffff, extras discarded) */
    if (ver < 0x5c) {
        for (i = 0; i < 0xff; i++) {
            uint8_t v;
            if (!rd(&v, 0, &cur, end, 1)) return NULL;
            if (i < n_all) p->next[i] = (v < n_all) ? v : 0xffff;
        }
        for (i = 0; i < 0xff; i++) {
            uint8_t v;
            if (!rd(&v, 0, &cur, end, 1)) return NULL;
            if (i < n_all) p->tbl2[i] = (v < n_all) ? v : 0xffff;
        }
    } else {
        for (i = 0; i < n_all; i++)
            if (!rd((uint8_t *)&p->next[i], 0, &cur, end, 2)) return NULL;
        for (i = 0; i < n_all; i++)
            if (!rd((uint8_t *)&p->tbl2[i], 0, &cur, end, 2)) return NULL;
    }
    /* the two 0x40 x 8-B slot tables; slots >= lim get the 0xffff
     * sentinel; each live slot adds two graph nodes (aigraph_slot) */
    {
        uint32_t lim = (ver > 0x46) ? 0x40 : 0x20;
        for (i = 0; i < 0x40; i++) {
            if (i < lim) {
                if (!rd(r, 0x672 + i * 8, &cur, end, 8)) return NULL;
            } else {
                wr_u16(r, 0x672 + i * 8, 0xffff);
            }
            aigraph_slot(p, r + 0x672 + i * 8, 3, 5, (uint8_t)i);
        }
        for (i = 0; i < 0x40; i++) {
            if (i < lim) {
                if (!rd(r, 0x872 + i * 8, &cur, end, 8)) return NULL;
            } else {
                wr_u16(r, 0x872 + i * 8, 0xffff);
            }
            aigraph_slot(p, r + 0x872 + i * 8, 2, 4, (uint8_t)i);
        }
    }
    /* the two unit chains (defensive: retail would loop forever on a
     * cyclic next table; we fail) */
    {
        int c;
        for (c = 0; c < 2; c++) {
            uint16_t idx = ws_u16(r, c ? 0x65c : 0x10);
            uint32_t steps = 0;
            while (idx != 0xffff) {
                if (idx >= n_all || steps++ > n_all) return NULL;
                cur = aiunit_read(&p->units[idx], cur, end, ver, idx,
                                  p->is_ai);
                if (!cur) return NULL;
                p->unode0[idx] = aigraph_add(p, 0, (uint8_t)idx, 0, 0, 0, 0);
                p->unode6[idx] = aigraph_add(p, 6, (uint8_t)idx, 0, 0, 0, 0);
                aiunit_classify(&p->units[idx], sh);
                idx = p->next[idx];
            }
        }
    }
    for (i = 0; i < bits; i++) {
        if (p->routemask[i >> 5] & (1u << (i & 31))) {
            /* FUN_00602a90(k, 1, 0, 0, 0, 0, 12, ...) before the read: the
             * start point (1,0)->(0,0) moved 30 along it = (30, 0); a type-1
             * node of half-size 80 (raw+0xac8 set) or 5, its id at +0x2e */
            uint16_t hs = r[0xac8] ? 80 : 5;
            wr_u16(p->routes[i].raw, 0x2e,
                   aigraph_add(p, 1, (uint8_t)i, (uint16_t)(30 - hs), (uint16_t)(0 - hs),
                               (uint16_t)(30 + hs), (uint16_t)(0 + hs)));
            cur = airoute_read(&p->routes[i], cur, end, ver, (uint16_t)i);
            if (!cur) return NULL;
        }
    }
    r[0x1e92] = 1;
    r[0xab0] = 1;
    r[0xab1] = (ws_u16(r, 0x35c) == 0xff && ws_u16(r, 0x35a) == 0xfe) ? 2 : 1;
    return cur;
}

/* FUN_00603a70 (-> FUN_00618f10) ctor defaults, both classes — only the
 * non-zero presets (calloc covers the zeroing, incl. the 0xe0-dword wipe
 * at +0x1b10 and the vtable/heap-pointer slots) */
static void aiplayer_ctor(ws_aiplayer_t *p, uint8_t idx)
{
    uint8_t *r = p->raw;
    int i;
    wr_u16(r, 0x10, 0xffff);  wr_u16(r, 0x12, 0xffff);
    wr_u16(r, 0x20, 0xffff);  wr_u16(r, 0x34, 0xffff);
    wr_u16(r, 0x44, 0xffff);
    wr_u16(r, 0x15c, 0xffff);
    wr_u16(r, 0x662, idx);    /* player index (also keyed in the mgr array) */
    wr_u16(r, 0x65c, 0xffff);
    wr_u16(r, 0xac6, 0xffff);
    wr_u16(r, 0x130c, 0xffff);
    wr_i32(r, 0xa7c, 0x2200);
    wr_i32(r, 0xa80, 0x136c);
    wr_i32(r, 0xae0, -1);
    r[0xac4] = 0xff;
    wr_u16(r, 0x1e94, 0x800);
    for (i = 0; i < 0x40; i++) {
        wr_u16(r, 0x672 + i * 8, 0xffff);
        wr_u16(r, 0x872 + i * 8, 0xffff);
    }
}

/* FUN_005fbf30 — the 0x2f24 extended-class deserialize: a 29-byte
 * prefix (4 strategy slots), then the base walk. UNEXERCISED by the
 * shipped fixtures (every player there is class 0). */
static const uint8_t *aiplayer_ai_read(ws_aiplayer_t *p, const uint8_t *cur,
                                       const uint8_t *end, unsigned ver,
                                       const ws_ships_t *sh)
{
    uint8_t *r = p->raw;
    int j;
    if (!rd(r, 0x1e98, &cur, end, 1)) return NULL;
    r[0x2f1a] = 1;
    for (j = 0; j < 4; j++) {
        if (!rd(r, 0x1ec4 + j * 4, &cur, end, 4)) return NULL;
        if (!rd(r, 0x1eae + j, &cur, end, 1)) return NULL;
        if (!rd(r, 0x1eb2 + j, &cur, end, 1)) return NULL;
        if (!rd(r, 0x1ebe + j, &cur, end, 1)) return NULL;
        r[0x1e99 + j] = 10;
    }
    return aiplayer_base_read(p, cur, end, ver, sh);
}

void worldsave_aiplayers_free(ws_aiplayers_t *ap)
{
    uint8_t n = ws_aip_count(ap), i;
    uint32_t k;
    if (ap->players) {
        for (i = 0; i < n; i++) {
            free(ap->players[i].units);
            free(ap->players[i].tbl2);
            free(ap->players[i].next);
            free(ap->players[i].routemask);
            free(ap->players[i].routes);
            free(ap->players[i].unode0);
            free(ap->players[i].unode6);
            {
                ws_aigraph_t *g = &ap->players[i].graph;
                free(g->type); free(g->owner); free(g->freenext);
                free(g->boxa); free(g->la1); free(g->la2);
                free(g->boxb); free(g->lb1); free(g->lb2);
            }
        }
        free(ap->players);
    }
    if (ap->regs) {
        for (k = 0; k < ap->reg_count; k++) free(ap->regs[k].e);
        free(ap->regs);
    }
    memset(ap, 0, sizeof(*ap));
}

/* FUN_00612a20 — one registration onto the manager's +0xc30 growable
 * table: table grows to the key in 100-slot granules (mgr+0xc34); a
 * value already in list[key] only has its flag updated, else append
 * (retail grows the 8-B entry list by 10 slots; we realloc per entry) */
static int aireg_add(ws_aiplayers_t *ap, uint32_t key, uint32_t value,
                     uint8_t flag)
{
    ws_aireg_t *rg;
    uint32_t i;
    if (key >= ap->reg_count) {
        uint32_t grow = (key - ap->reg_count) + 100;
        uint32_t ncap = ap->reg_count + (grow - grow % 100);
        ws_aireg_t *nr = realloc(ap->regs, (size_t)ncap * sizeof(ws_aireg_t));
        if (!nr) return 0;
        memset(nr + ap->reg_count, 0,
               (size_t)(ncap - ap->reg_count) * sizeof(ws_aireg_t));
        ap->regs = nr;
        ap->reg_count = ncap;
    } else {
        rg = &ap->regs[key];
        for (i = 0; i < rg->count; i++)
            if (rg->e[i].value == value) { rg->e[i].flag = flag; return 1; }
    }
    rg = &ap->regs[key];
    {
        ws_aireg_entry_t *ne = realloc(rg->e, ((size_t)rg->count + 1)
                                              * sizeof(ws_aireg_entry_t));
        if (!ne) return 0;
        rg->e = ne;
    }
    rg->e[rg->count].value = value;
    rg->e[rg->count].flag  = flag;
    rg->count++;
    return 1;
}

int worldsave_aiplayers_read(ws_aiplayers_t *ap, const ws_ships_t *sh,
                             const uint8_t *cur, const uint8_t *end,
                             unsigned ver, const uint8_t **cursor_out)
{
    uint8_t count = 0, i;

    memset(ap, 0, sizeof(*ap));
    if (!rd(&count, 0, &cur, end, 1)) goto fail;
    if (count) {
        ap->players = calloc(count, sizeof(ws_aiplayer_t));
        if (!ap->players) goto fail;
        ap->img[0x404] = count;   /* early so the fail path frees every
                                   * player slot (retail writes it after
                                   * the loop; same value on success) */
        for (i = 0; i < count; i++) {
            ws_aiplayer_t *p = &ap->players[i];
            if (ver >= 0x46) {
                uint8_t cls;
                if (!rd(&cls, 0, &cur, end, 1)) goto fail;
                p->is_ai = cls != 0;
            }
            aiplayer_ctor(p, i);
            /* (the 0x2f24 alloc path also zeroes +0x2f1c/+0x2f20 — calloc) */
            cur = p->is_ai ? aiplayer_ai_read(p, cur, end, ver, sh)
                           : aiplayer_base_read(p, cur, end, ver, sh);
            if (!cur) goto fail;
            /* vtbl+0x18(0) post-load notify (FUN_00608230/FUN_00600660)
             * — cursor-neutral global bring-up, seamed */
        }
    }
    ap->img[0x404] = count;
    ap->img[0x3fc] = 0xff;
    ap->img[0x42c] = 0;
    ap->img[0x3fd] = 0;
    /* the ver > 0x32 registration tail — replayed through aireg_add
     * exactly as retail replays FUN_00612a20 */
    if (ver > 0x32) {
        uint32_t n_out, o;
        if (!rd((uint8_t *)&n_out, 0, &cur, end, 4)) goto fail;
        for (o = 0; o < n_out; o++) {
            uint32_t key, n_in, k;
            if (!rd((uint8_t *)&key, 0, &cur, end, 4)) goto fail;
            if (!rd((uint8_t *)&n_in, 0, &cur, end, 4)) goto fail;
            for (k = 0; k < n_in; k++) {
                uint32_t v[2];
                if (!rd((uint8_t *)v, 0, &cur, end, 8)) goto fail;
                if (!aireg_add(ap, key, v[0], (uint8_t)v[1])) goto fail;
            }
        }
    }
    /* mgr+0xc44 = DAT_006dccf8 (var_total_ms — runtime clock, seamed);
     * +0x408 = 0 */
    ap->img[0x3fe] = 1;
    *cursor_out = cur;
    return 1;
fail:
    worldsave_aiplayers_free(ap);
    *cursor_out = NULL;
    return 0;
}

/* ══ the NAMES block (FUN_00511e30, the seventh and LAST .pat sub-block)
 * — the custom-ship-name state of the name-table singleton @ 0x6ddaa0
 * (worldsave.h has the stream map; the asset-pool derivations and the
 * post-block FUN_005131b0 ship-name resolver are seamed there too) ══ */

void worldsave_names_free(ws_names_t *nm)
{
    int i;
    for (i = 0; i < 3; i++) free(nm->lists[i]);
    free(nm->pool);
    free(nm->offsets);
    memset(nm, 0, sizeof(*nm));
}

int worldsave_names_read(ws_names_t *nm, const uint8_t *cur,
                         const uint8_t *end, const uint8_t **cursor_out)
{
    int i, l;

    memset(nm, 0, sizeof(*nm));

    /* 1. the 0x28 town-name strings — read past, never stored (retail
     * re-derives the per-town name globals from the ASSET pool) */
    for (i = 0; i < 0x28; i++) {
        do {
            if (!have(cur, end, 1)) goto fail;
        } while (*cur++ != 0);
    }

    /* 2. the three '#'-terminated custom-name lists. Retail zeroes 20
     * pool slots from the asset start index, then copies each string
     * with the 0x17-char clamp (chars beyond it overwrite the last
     * cell, so the effective max is 0x16 + NUL) — reproduced per entry
     * into lists[l][k]. */
    for (l = 0; l < 3; l++) {
        if (!have(cur, end, 1)) goto fail;
        while (*cur != '#') {
            char e[0x18];
            char *d = e;
            int n = 1;
            memset(e, 0, sizeof(e));
            for (;;) {
                char c;
                if (!have(cur, end, 1)) goto fail;
                c = (char)*cur++;
                n++;
                *d = c;
                if (n < 0x18) d++;
                if (c == 0) break;
            }
            {
                char (*nl)[0x18] = realloc(nm->lists[l],
                        ((size_t)nm->list_count[l] + 1) * 0x18);
                if (!nl) goto fail;
                nm->lists[l] = nl;
                memcpy(nm->lists[l][nm->list_count[l]], e, 0x18);
                nm->list_count[l]++;
            }
            if (!have(cur, end, 1)) goto fail;
        }
        cur++;                              /* the '#' terminator */
    }

    /* 3. (retail: the per-merchant FUN_004f6420/FUN_004f6450 name-
     * pointer derivation runs here — asset lookups, cursor-neutral) */

    /* 4. the extra-names pool + the offsets rebuild */
    if (!rd((uint8_t *)&nm->extra_count, 0, &cur, end, 2)) goto fail;
    if (!rd((uint8_t *)&nm->pool_size, 0, &cur, end, 2)) goto fail;
    if (nm->pool_size) {
        nm->pool = malloc(nm->pool_size);
        if (!nm->pool) goto fail;
        if (!rd(nm->pool, 0, &cur, end, nm->pool_size)) goto fail;
    }
    nm->offsets = calloc((size_t)nm->extra_count + 1, sizeof(uint16_t));
    if (!nm->offsets) goto fail;
    for (i = 1; i < nm->extra_count; i++) {
        uint16_t o = nm->offsets[i - 1];
        while (o < nm->pool_size && nm->pool[o]) o++;
        /* retail's pool is rounded up + zero-padded, so its walk always
         * terminates; an unterminated save pool fails here instead */
        if (o >= nm->pool_size) goto fail;
        nm->offsets[i] = (uint16_t)(o + 1);
    }
    nm->offsets[nm->extra_count] = nm->pool_size;

    *cursor_out = cur;
    return 1;
fail:
    worldsave_names_free(nm);
    *cursor_out = NULL;
    return 0;
}

/* ══ the `.pst` second half (FUN_0054da60) — the daily-merchant-walk /
 * logbook singleton @ 0x6dfc90 (worldsave.h has the stream map; the
 * quirk-#61 tick consumer is FUN_0054de90) ══ */

void worldsave_pst_free(ws_pst_t *ps)
{
    int l;
    unsigned s;
    uint16_t i, n = ws_pst_count(ps);
    for (l = 0; l < 4; l++) {
        for (s = 0; s < ps->seg_count[l]; s++)
            free(ps->lists[l][s].recs);
        free(ps->lists[l]);
    }
    if (ps->recs) {
        for (i = 0; i < n; i++)
            free(ps->recs[i].extras);
        free(ps->recs);
    }
    memset(ps, 0, sizeof(*ps));
}

/* FUN_0054d100 — one optional list: segments of {u32 count, count x
 * 0x204 entries, u8 has-next} (retail chains 0xc-byte nodes) */
static const uint8_t *pst_list_read(ws_pst_t *ps, int l, const uint8_t *cur,
                                    const uint8_t *end)
{
    for (;;) {
        uint32_t n;
        uint8_t more;
        ws_pstseg_t *ns;
        if (!rd((uint8_t *)&n, 0, &cur, end, 4)) return NULL;
        ns = realloc(ps->lists[l],
                     ((size_t)ps->seg_count[l] + 1) * sizeof(ws_pstseg_t));
        if (!ns) return NULL;
        ps->lists[l] = ns;
        ns = &ps->lists[l][ps->seg_count[l]];
        ns->count = n;
        ns->recs = NULL;
        ps->seg_count[l]++;
        if (n) {
            if (!have(cur, end, (size_t)n * 0x204)) return NULL;
            ns->recs = malloc((size_t)n * 0x204);
            if (!ns->recs) return NULL;
            memcpy(ns->recs, cur, (size_t)n * 0x204);
            cur += (size_t)n * 0x204;
        }
        if (!rd(&more, 0, &cur, end, 1)) return NULL;
        if (!more) break;
    }
    return cur;
}

/* FUN_0054ccc0 — one 0x2310 record (ctor FUN_0054ca20 is a pure list
 * init — calloc covers it) */
static const uint8_t *pst_rec_read(ws_pstrec_t *r, const uint8_t *cur,
                                   const uint8_t *end)
{
    int i;
    uint16_t extras;
    if (!rd(r->raw, 0x0, &cur, end, 2)) return NULL;
    if (!rd(r->raw, 0x2, &cur, end, 2)) return NULL;
    if (!rd(r->raw, 0x4, &cur, end, 1)) return NULL;
    if (!rd(r->raw, 0x5, &cur, end, 1)) return NULL;
    if (!rd(r->raw, 0x6, &cur, end, 2)) return NULL;
    /* 0x50 FUN_0054c500 sub-reads: 0x6c stream bytes per 0x70 slot,
     * contiguous from +0x8 (retail's 0x20/0x18/0x18 group bases +0x8/
     * +0xe08/+0x1888 are the same slots) */
    for (i = 0; i < 0x50; i++)
        if (!rd(r->raw, 0x8 + (size_t)i * 0x70, &cur, end, 0x6c)) return NULL;
    extras = ws_u16(r->raw, 0x6);
    if (extras) {
        uint16_t k;
        r->extras = calloc(extras, 0x6c);
        if (!r->extras) return NULL;
        for (k = 0; k < extras; k++)
            if (!rd(r->extras[k], 0, &cur, end, 0x6c)) return NULL;
    }
    return cur;
}

int worldsave_pst_read(ws_pst_t *ps, const uint8_t *cur, const uint8_t *end,
                       const uint8_t **cursor_out)
{
    uint32_t ver;
    int l;
    uint16_t count, i;

    memset(ps, 0, sizeof(*ps));
    const uint8_t *start = cur;
    if (!rd((uint8_t *)&ver, 0, &cur, end, 4)) goto fail;
    ver += 0x50020000u;
    ps->ver = ver;
    if (ver != 0xb) {
        /* legacy: retail resets the singleton (FUN_0054ddf0) and never
         * touches the payload — the tutorials' v8 members land here; it
         * returns the cursor it was handed, version dword unread
         * (rd-missions-load-1's tutorial start) */
        *cursor_out = start;
        return 1;
    }
    if (!rd(ps->hdr, 0, &cur, end, 12)) goto fail;
    for (l = 0; l < 4; l++) {
        uint8_t flag, skip[4];
        if (!rd(&flag, 0, &cur, end, 1)) goto fail;
        ps->list_present[l] = flag;
        if (flag == 1) {
            cur = pst_list_read(ps, l, cur, end);
            if (!cur) goto fail;
        }
        /* the discarded marker dword (0xAFFEAFFE in the 1.51 autosave) */
        if (!rd(skip, 0, &cur, end, 4)) goto fail;
    }
    count = ws_pst_count(ps);
    if (count) {
        ps->recs = calloc(count, sizeof(ws_pstrec_t));
        if (!ps->recs) goto fail;
        for (i = 0; i < count; i++) {
            cur = pst_rec_read(&ps->recs[i], cur, end);
            if (!cur) goto fail;
        }
    }
    {
        uint8_t skip[4];   /* the final discarded marker */
        if (!rd(skip, 0, &cur, end, 4)) goto fail;
    }
    /* (FUN_0054cb40 post-load teardown of any pre-existing chain —
     * fresh object here, no-op) */
    *cursor_out = cur;
    return 1;
fail:
    worldsave_pst_free(ps);
    *cursor_out = NULL;
    return 0;
}
