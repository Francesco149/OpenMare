/*
 * mtrack.c — the daily merchant office-presence tracker.
 * See mtrack.h for the provenance map (FUN_00535450 + FUN_00535630).
 *
 * Transcribed byte-for-byte from the decompile + r2 disassembly. The one
 * arithmetic subtlety worth restating: the history bit-sanitize
 * (`if ((v & 0x7c0000) >= 0x600000) v &= ~0x20000`) is exactly retail's
 * `and ebx,0x7c0000 / cmp ebx,0x600000 / jb / and eax,0xfffdffff`.
 */
#include "mtrack.h"
#include <stdlib.h>
#include <string.h>

/* little-endian record accessors over the loaded byte images (as econ_tick.c) */
static inline uint32_t r_u32(const uint8_t *p, unsigned o){ uint32_t v; memcpy(&v, p + o, 4); return v; }
static inline uint16_t r_u16(const uint8_t *p, unsigned o){ uint16_t v; memcpy(&v, p + o, 2); return v; }
static inline void     w_u32(uint8_t *p, unsigned o, uint32_t v){ memcpy(p + o, &v, 4); }

/* FUN_00530400 — the bounds-checked offices accessor: offices[idx], or NULL
 * when idx >= offices_count (the u16 sentinel that terminates an office
 * chain). this = GAME_WORLD. */
static uint8_t *office_at(const gameworld_t *gw, unsigned idx)
{
    if (idx < gw->offices_count && gw->offices)
        return gw->offices + (size_t)idx * GAMEWORLD_OFFICE_STRIDE;
    return NULL;
}

/* FUN_00531b70 — the town-distance matrix byte at [a][b], row-major over
 * town_count; 0xff when the matrix is absent or an index is out of range. */
uint8_t mtrack_dist(const uint8_t *town_dist, uint32_t town_count,
                    uint32_t a, uint32_t b)
{
    if (town_dist && a < town_count && b < town_count)
        return town_dist[(size_t)town_count * a + b];
    return 0xff;
}

/* ===== FUN_00535630 — proximity-decay + 15-ceiling saturation =========== */
void mtrack_saturate(const uint8_t *town_dist, uint32_t town_count, uint8_t *buf)
{
    uint32_t a, b;
    for (a = 0; a < town_count; a++) {
        if (buf[a] == 0) {
            /* town a has an office -> pull every town's counter toward the
             * distance-decayed floor (1..16); self-distance bottoms at 1. */
            for (b = 0; b < town_count; b++) {
                uint8_t decayed = (uint8_t)((mtrack_dist(town_dist, town_count, a, b) >> 4) + 1);
                if (decayed < buf[b])
                    buf[b] = decayed;
            }
        } else if (buf[a] > 15) {
            buf[a] = 15;                 /* no presence: clamp the aged counter */
        }
    }
}

/* ===== FUN_00535450 — the daily tracker pass (this = GAME_WORLD+0xe8) ==== */
void mtrack_daily(gameworld_t *gw, mtrack_t *mt, uint32_t tick)
{
    uint32_t tc = gw->town_count;
    uint32_t mc = gw->merchant_count;
    uint32_t t, m;
    unsigned i;

    /* every town-indexed buffer here is MTRACK_MAX_TOWNS wide; retail relies
     * on GAME_WORLD's 40-town roster cap, so clamp defensively (a no-op for
     * every real world — missav has 24 towns). */
    if (tc > MTRACK_MAX_TOWNS) tc = MTRACK_MAX_TOWNS;

    /* Part 1 — refresh each town's day-slot in the 16-day history ring from
     * town+0x2c8, sanitizing bit 0x20000 when the 5-bit field 0x7c0000 is
     * >= 0x600000. day = (tick>>8) & 0xf. */
    if (tc != 0) {
        unsigned day = (tick >> 8) & 0xf;
        for (t = 0; t < tc; t++) {
            const uint8_t *town = gw->towns + (size_t)t * GAMEWORLD_TOWN_STRIDE;
            uint32_t v = r_u32(town, 0x2c8);
            if ((v & 0x7c0000u) >= 0x600000u)
                v &= 0xfffdffffu;
            w_u32(mt->history + t * MTRACK_HIST_ROW + day * 4u, 0, v);
        }
    }

    /* Part 2 — age each of the up-to-8 tracked-merchant slots. */
    for (i = 0; i < MTRACK_SLOTS; i++) {
        uint8_t idx = mt->slot_index[i];
        uint8_t *merch, *buf, *office;
        uint32_t oi;
        if (idx >= mc)                              /* empty (0xff) or stale slot */
            continue;
        merch = gw->merchants + (size_t)idx * GAMEWORLD_MERCHANT_STRIDE;
        if (r_u16(merch, 8) != 0) {                 /* inactive -> release the slot */
            mt->slot_index[i] = 0xff;
            continue;
        }
        /* active: age every town's "days absent" counter... */
        buf = mt->slot_buf[i];
        for (t = 0; t < tc; t++)
            buf[t] = (uint8_t)(buf[t] + 1);
        /* ...then zero it for every town where this merchant has an office
         * (walk merchant+0xc -> office+0x2c8 chain; office+0x2c6 = its town). */
        oi = r_u16(merch, 0xc);
        while ((office = office_at(gw, oi)) != NULL) {
            uint8_t otown = office[0x2c6];
            if (otown < MTRACK_SLOT_BUF)            /* roster-cap invariant; guard vs OOB */
                buf[otown] = 0;
            oi = r_u16(office, 0x2c8);
        }
        mtrack_saturate(mt->town_dist, tc, buf);
    }

    /* Final pass — give any active, untracked merchant the first free slot. */
    for (m = 0; m < mc; m++) {
        uint8_t *merch = gw->merchants + (size_t)m * GAMEWORLD_MERCHANT_STRIDE;
        int tracked = 0;
        if (r_u16(merch, 8) != 0)                   /* inactive */
            continue;
        for (i = 0; i < MTRACK_SLOTS; i++)
            if (mt->slot_index[i] == m) { tracked = 1; break; }
        if (tracked)
            continue;
        for (i = 0; i < MTRACK_SLOTS; i++) {
            if (mt->slot_index[i] >= mc) {          /* free slot (0xff or stale) */
                if (!mt->slot_alloc || mt->slot_alloc(mt->alloc_ctx, i)) {
                    mt->slot_index[i] = (uint8_t)m;
                    memset(mt->slot_buf[i], 0x0f, MTRACK_SLOT_BUF);
                }
                break;
            }
        }
    }
}

/* ===== ownership + hook wiring ========================================== */
void mtrack_free(mtrack_t *mt)
{
    free(mt->town_dist);
    mt->town_dist = NULL;
}

static gameworld_t *g_mt_world;
static mtrack_t    *g_mt_state;

void mtrack_bind(gameworld_t *gw, mtrack_t *mt) { g_mt_world = gw; g_mt_state = mt; }

void mtrack_hook_00535450(uint32_t tick)
{
    if (g_mt_world && g_mt_state)
        mtrack_daily(g_mt_world, g_mt_state, tick);
}
