/*
 * econ_tick.c — the daily/weekly/monthly town+office economic tick.
 * See econ_tick.h for the provenance map (FUN_005315c0 + cluster, quirk #96).
 *
 * Every arithmetic step is transcribed to match retail's 32-bit x86
 * semantics: multiplies/adds wrap mod 2^32 (computed in uint32_t so C gives
 * defined wraparound, then stored back into the i32 record fields), and the
 * one division (the weekly-average /100) uses C unsigned division, which is
 * floor — exactly what retail's 0x51eb851f magic-divide computes over the
 * full 32-bit range.
 */
#include "econ_tick.h"
#include "x87.h"
#include <string.h>

/* --- little-endian record accessors over the loaded byte images ---------
 * The records are retail byte images (little-endian). memcpy keeps this
 * alignment-safe and host-endianness-explicit; the compiler lowers each to a
 * single mov on x86. */
static inline int32_t  r_i32(const uint8_t *p, unsigned o){ int32_t v; memcpy(&v, p + o, 4); return v; }
static inline uint32_t r_u32(const uint8_t *p, unsigned o){ uint32_t v; memcpy(&v, p + o, 4); return v; }
static inline uint16_t r_u16(const uint8_t *p, unsigned o){ uint16_t v; memcpy(&v, p + o, 2); return v; }
static inline uint8_t  r_u8 (const uint8_t *p, unsigned o){ return p[o]; }
static inline float    r_f32(const uint8_t *p, unsigned o){ float v; memcpy(&v, p + o, 4); return v; }
static inline void     w_i32(uint8_t *p, unsigned o, int32_t v){ memcpy(p + o, &v, 4); }
static inline void     w_u32(uint8_t *p, unsigned o, uint32_t v){ memcpy(p + o, &v, 4); }
static inline void     w_u16(uint8_t *p, unsigned o, uint16_t v){ memcpy(p + o, &v, 2); }
static inline void     w_f32(uint8_t *p, unsigned o, float v){ memcpy(p + o, &v, 4); }

/* add `d` (an accumulated, possibly-wrapping value) to an i32 record field
 * with defined 2's-complement wraparound (retail: `add`). */
static inline void acc_i32(uint8_t *p, unsigned o, uint32_t d)
{
    w_i32(p, o, (int32_t)((uint32_t)r_i32(p, o) + d));
}

/* FUN_005303c0 — merchant[id] = *(GAME_WORLD+0x78) + id*0x650. Retail does
 * not bounds-check; callers pass ids already gated valid (a town-chain
 * office's owner, or a town's special merchant checked < merchant_count).
 * The port guards only the NULL base (never NULL in a loaded world). */
static uint8_t *merchant_at(const gameworld_t *gw, unsigned id)
{
    if (!gw->merchants) return NULL;
    return gw->merchants + (size_t)id * GAMEWORLD_MERCHANT_STRIDE;
}

static uint8_t *town_at(const gameworld_t *gw, unsigned idx)
{
    return gw->towns + (size_t)idx * GAMEWORLD_TOWN_STRIDE;
}

/* ===== FUN_004f9220 — per-(merchant,town) favour decay ================== */
static const float econ_k_favour_cap = 10.0f;       /* 0x66dcd8 (m32) */
static const float econ_k_favour_rate = 0.0001f;    /* 0x672f30 (m32): 9.99999974e-05, not 1e-4 */
void econ_merchant_favour_decay(uint8_t *merchant, uint8_t slot, uint32_t amount)
{
    unsigned off = 0x120u + (unsigned)slot * 0xcu;   /* (slot*3 + 0x48)*4 */
    /* retail, mirrored per x87.h (rhost shadow-verified):
     *   >= 1e6: fld m32 f; fsub m32 10.0f; fstp m32
     *   else:   fild amount; fstp m32 (the amount rounds to float32); fld; fmul m32 0.0001f;
     *           fsubr m32 f; fstp m32
     * (was `f -= amount * 0.0001` in double: the double constant, not retail's float32 one) */
    long double f = r_f32(merchant, off);
    if (amount >= 1000000u)          /* retail: cmp edx, 0xf4240; jb else */
        w_f32(merchant, off, spill32(f - econ_k_favour_cap));
    else
        w_f32(merchant, off, spill32(f - (long double)spill32((long double)amount) * econ_k_favour_rate));
}

/* ===== FUN_00529f90 — categorized town-ledger accumulator (this=town) === */
void econ_tick_town_stat(uint8_t *town, int32_t amount, uint32_t cat,
                         uint32_t tick)
{
    if (cat >= 0xbu) return;
    acc_i32(town, 0x704u + cat * 4u, (uint32_t)amount);
    if (cat < 5u) {
        acc_i32(town, 0x700u, (uint32_t)amount);
        if (cat == 2u) {
            uint32_t stamp = r_u32(town, 0x6f8u);
            /* retail: cmp tick, stamp+0x5400; jbe -> accumulate, else reset.
             * (the +0x5400 add wraps in 32-bit; the compare is unsigned.) */
            if (tick > stamp + 0x5400u)
                w_i32(town, 0x6f4u, amount);          /* window expired: reset */
            else
                acc_i32(town, 0x6f4u, (uint32_t)amount);
            /* re-stamp: high 3 bytes = current day-resolution tick, low byte
             * = the preserved weekly-average weight. */
            w_u32(town, 0x6f8u, (tick & 0xffffff00u) | (stamp & 0xffu));
        }
    } else {
        /* cat 5..10: town+0x700 -= amount (defined unsigned two's-complement) */
        w_i32(town, 0x700u,
              (int32_t)((uint32_t)r_i32(town, 0x700u) - (uint32_t)amount));
    }
}

/* ===== FUN_00500820 — daily per-office ================================== */
void econ_tick_office_daily(gameworld_t *gw, uint8_t *office)
{
    uint8_t *merch  = merchant_at(gw, r_u16(office, 0x2c4u));      /* owner */
    uint8_t *town   = town_at(gw, r_u8(office, 0x2c6u));           /* office's town */
    uint32_t W      = r_u16(town, 0x2c6u);                         /* town per-unit rate */
    uint32_t A      = r_u16(office, 0x2d2u);
    uint32_t B      = r_u16(office, 0x2d4u);
    uint32_t inc    = (A + B + 1u) * W;                            /* imul, low 32 */

    if (merch) {
        acc_i32(merch, 0x4a4u, inc);
        acc_i32(merch, 0x4a8u, inc);
    }
    acc_i32(office, 0x438u, inc);                                  /* office weekly window */
    if (merch)
        acc_i32(merch, 0x4d4u, B * W);
}

/* ===== FUN_005006f0 — weekly per-office ================================= */
void econ_tick_office_weekly(gameworld_t *gw, uint8_t *office)
{
    /* shift this-week -> last-week (dst = src+4 for the dwords, +2 for the
     * u16 pair). No aliasing among the pairs, so order is irrelevant. */
    w_i32(office, 0x41cu, r_i32(office, 0x418u));
    w_i32(office, 0x42cu, r_i32(office, 0x428u));
    w_i32(office, 0x434u, r_i32(office, 0x430u));
    w_u16(office, 0x002u, r_u16(office, 0x000u));
    w_i32(office, 0x43cu, r_i32(office, 0x438u));
    w_i32(office, 0x424u, r_i32(office, 0x420u));
    w_i32(office, 0x444u, r_i32(office, 0x440u));

    int32_t half = r_i32(office, 0x438u) / 2;   /* retail cdq/sub/sar = trunc toward 0 */
    if (half > 0) {
        uint8_t *town = town_at(gw, r_u8(office, 0x2c6u));
        econ_tick_town_stat(town, half, 0u, gw->tick);
    }
    /* zero the this-week slots (retail stores `half` into +0x438 first, then
     * zeroes it — equivalent, no observer between). */
    w_i32(office, 0x418u, 0);
    w_i32(office, 0x420u, 0);
    w_i32(office, 0x428u, 0);
    w_i32(office, 0x430u, 0);
    w_i32(office, 0x438u, 0);
    w_i32(office, 0x440u, 0);
    w_u16(office, 0x000u, 0);
}

/* ===== FUN_0052a020 — monthly per-town ================================= */
void econ_tick_town_monthly(gameworld_t *gw, uint8_t *town)
{
    uint8_t special = r_u8(town, 0x6f1u);       /* town's special-standing merchant */
    if (special < gw->merchant_count) {
        int32_t bal = r_i32(town, 0x754u) - r_i32(town, 0x73cu)
                    - r_i32(town, 0x710u) + r_i32(town, 0x728u);
        if (bal > 0) {                          /* signed */
            uint8_t  slot  = r_u8(town, 0x2c0u);          /* town canonical index */
            uint32_t amt   = (uint32_t)bal >> 1;          /* balance/2 */
            uint8_t *merch = merchant_at(gw, special);
            if (merch) econ_merchant_favour_decay(merch, slot, amt);
        }
    }
    /* roll the 11-dword this-month ledger (town+0x704..) into last-month
     * (town+0x730.., i.e. +0x2c ahead), zeroing the source. NB town+0x728
     * (read above for `bal`) rolls to town+0x754 — but only after `bal` is
     * already computed, matching retail's order. */
    for (unsigned k = 0; k < 0xbu; k++) {
        unsigned o = 0x704u + k * 4u;
        int32_t v = r_i32(town, o);
        w_i32(town, o, 0);
        w_i32(town, o + 0x2cu, v);
    }
}

/* ===== FUN_005315c0 — the driver (this=GAME_WORLD) ====================== */
void econ_tick_case0(gameworld_t *gw, int is_new_week)
{
    if (!gw || !gw->towns || gw->town_count == 0)
        return;
    uint32_t tc = gw->town_count;

    /* Block A — monthly, gated on day-of-month == 1. Retail reads
     * GAME_WORLD+0x0 (packed clock day byte, recomputed from tick by
     * FUN_005310d0 immediately before this callee); we derive it from the
     * tick — byte-identical. */
    if (gameworld_date_from_tick(gw->tick).day == 1) {
        for (uint32_t i = 0; i < tc; i++)
            econ_tick_town_monthly(gw, town_at(gw, i));
    }

    /* Block B — every day; the office loop + a weekly per-town stat. */
    for (uint32_t i = 0; i < tc; i++) {
        uint8_t *town = town_at(gw, i);
        uint32_t oi = r_u16(town, 0x784u);              /* first office in town */
        while (oi < gw->offices_count) {
            uint8_t *office = gw->offices + (size_t)oi * GAMEWORLD_OFFICE_STRIDE;
            econ_tick_office_daily(gw, office);
            if (is_new_week)
                econ_tick_office_weekly(gw, office);
            oi = r_u16(office, 0x2cau);                  /* next office in town */
        }
        if (is_new_week) {
            /* weekly per-town stat, category 1:
             * avg = ((3*t0x2d8 + 2*t0x2dc + t0x2e0) * t0x6f8_lowbyte * 10) / 100
             * (all 32-bit; the *10 wraps, the /100 is floor). */
            uint32_t S  = (uint32_t)r_i32(town, 0x2d8u) * 3u
                        + (uint32_t)r_i32(town, 0x2dcu) * 2u
                        + (uint32_t)r_i32(town, 0x2e0u);
            uint32_t W  = r_u8(town, 0x6f8u);            /* low byte = the weight */
            uint32_t avg = (S * W * 10u) / 100u;
            econ_tick_town_stat(town, (int32_t)avg, 1u, gw->tick);
        }
    }
}

/* ===== hook wiring ===================================================== */
static gameworld_t *g_econ_world;

void econ_tick_bind(gameworld_t *gw) { g_econ_world = gw; }

void econ_tick_hook_005315c0(int is_new_week)
{
    if (g_econ_world)
        econ_tick_case0(g_econ_world, is_new_week);
}
