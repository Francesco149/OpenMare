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
 * ── FUN_004f9770 @ 0x4f9770 — map object + tile grid (this = town+0x7a4) ──
 * this[0] (+0x7a4) is forced to 1; the W (+0x7a8) x H (+0x7ac) byte grid
 * (retail heap ptr this+0x68 = +0x80c) lands in t->grid. The 8-byte group
 * at +0x800 carries the map centre row/col (+0x800/+0x801, save-load.md).
 */
static const uint8_t *town_grid_read(ws_town_t *t, const uint8_t *cur,
                                     const uint8_t *end, unsigned ver)
{
    uint8_t *r = t->raw;
    int32_t  w, h;

    wr_i32(r, 0x7a4, 1);
    if (!rd(r, 0x7a8, &cur, end, 4)) return NULL;
    if (!rd(r, 0x7ac, &cur, end, 4)) return NULL;
    if (!rd(r, 0x7b0, &cur, end, 8)) return NULL;
    if (!rd(r, 0x7b8, &cur, end, 8)) return NULL;
    if (!rd(r, 0x7c0, &cur, end, 0x10)) return NULL;

    if (ver < 0x69) {
        /* legacy: a 2-byte read into +0x808 then a byte shuffle, cursor
         * +0xc in total (retail: param+0x28 -> param+0x34) */
        if (!rd(r, 0x808, &cur, end, 2)) return NULL;
        r[0x80a] = r[0x808];
        r[0x80b] = r[0x809];
        if (!have(cur, end, 0xa)) return NULL;
        cur += 0xa;
    }

    if (ver < 0x7d) {
        memset(r + 0x7d0, 0xff, 0x20);
        memset(r + 0x7f0, 0, 0x10);
        if (!rd(r, 0x7d0, &cur, end, 0x10)) return NULL;
        if (ver == 0x7c) {
            if (!rd(r, 0x7f0, &cur, end, 8)) return NULL;
        }
    } else {
        if (!rd(r, 0x7d0, &cur, end, 0x20)) return NULL;
        if (!rd(r, 0x7f0, &cur, end, 0x10)) return NULL;
    }

    if (!have(cur, end, 8)) return NULL;
    r[0x800] = cur[0];                       /* map centre row */
    r[0x801] = cur[1];                       /* map centre col */
    r[0x802] = cur[2];
    r[0x803] = cur[3];
    r[0x804] = cur[4];
    r[0x805] = cur[5];
    r[0x806] = cur[6];
    r[0x807] = cur[7];
    cur += 8;
    if (ver > 0x68) {
        if (!have(cur, end, 4)) return NULL;
        r[0x808] = cur[0];
        r[0x809] = cur[1];
        r[0x80a] = cur[2];
        r[0x80b] = cur[3];
        cur += 4;
    }

    w = ws_i32(r, 0x7a8);
    h = ws_i32(r, 0x7ac);
    free(t->grid);
    t->grid = NULL;
    if (w > 0 && h > 0) {
        size_t n = (size_t)w * (size_t)h;
        if (!have(cur, end, n)) return NULL;
        t->grid = malloc(n);
        if (!t->grid) return NULL;           /* retail zeroes dims + skips */
        memcpy(t->grid, cur, n);
        cur += n;
    }
    return cur;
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

/* ── FUN_0052fb60 @ 0x52fb60 — the GAME_WORLD block (header + towns) ── */

void worldsave_free(worldsave_t *ws)
{
    uint32_t i, n = ws_town_count(ws);
    if (ws->towns) {
        for (i = 0; i < n; i++) {
            free(ws->towns[i].bld);
            free(ws->towns[i].grid);
            free(ws->towns[i].nodes);
        }
        free(ws->towns);
    }
    free(ws->town_dist);
    memset(ws, 0, sizeof(*ws));
}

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

    /* === cursor now at the DAT_006df270 per-town 0x1024 sub-block ===
     * (FUN_00633730 et al. — the rest of FUN_0052fb60 is the next chip;
     * see worldsave.h "NOT here") */
    *cursor_out = cur;
    return 1;

fail:
    worldsave_free(ws);
    *cursor_out = NULL;
    return 0;
}
