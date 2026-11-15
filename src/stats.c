/* stats.c — the daily statistics roll (FUN_0054de90 and callees). See stats.h. */
#include "stats.h"
#include "x87.h"
#include <string.h>

static inline uint32_t r32(const uint8_t *p, unsigned o) { uint32_t v; memcpy(&v, p + o, 4); return v; }
static inline uint16_t r16(const uint8_t *p, unsigned o) { uint16_t v; memcpy(&v, p + o, 2); return v; }
static inline float    rf(const uint8_t *p, unsigned o)  { float v; memcpy(&v, p + o, 4); return v; }
static inline void     w32(uint8_t *p, unsigned o, uint32_t v) { memcpy(p + o, &v, 4); }
static inline void     w16(uint8_t *p, unsigned o, uint16_t v) { memcpy(p + o, &v, 2); }
static inline void     wf(uint8_t *p, unsigned o, float v) { memcpy(p + o, &v, 4); }

/* retail .rdata 0x673a18: the per-good weight FUN_0054c520 multiplies production by — as retail's BIT PATTERNS
 * (a decimal literal for 0.0275 rounds one ulp below retail's 0x3ce147af) */
static const uint32_t stats_good_weight_bits[24] = {
    0x3d6147afu, 0x3ef50482u, 0x3e6154cau, 0x3e322d0eu, 0x3e11eb85u, 0x3f0ccccdu, 0x3fb33333u, 0x3f8ccccdu,
    0x3f845a1du, 0x40587ae1u, 0x3ed33333u, 0x3ce147afu, 0x3fa39581u, 0x3f8f5c29u, 0x3ee147afu, 0x3e8e5604u,
    0x3ee147afu, 0x3e6147afu, 0x3f5ae147u, 0x3d236e30u, 0x41200000u, 0x41000000u, 0x41400000u, 0x41600000u
};
static float stats_good_weight(unsigned g) { float f; memcpy(&f, &stats_good_weight_bits[g], 4); return f; }
/* retail .rdata 0x672d92: indexed by the 0-based month, the PREVIOUS month's day count ([0] unused: 31) */
static const uint16_t stats_prev_month_days[13] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static uint8_t *M(const stats_env_t *env, uint32_t a) { return a ? env->mem(env->ctx, a) : NULL; }

/* ===== the 112-byte merchant history entry ===================================================== */

/* FUN_0054c520 — capture merchant `m`'s day into `e` (its accumulators are zeroed as they are read) */
void stats_entry_capture(uint8_t *e, gameworld_t *gw, const stats_env_t *env, uint16_t m)
{
    uint8_t *mr = gw->merchants + (size_t)m * GAMEWORLD_MERCHANT_STRIDE;
    float acc = 0.0f;
    int32_t cash = (int32_t)r32(mr, 0);
    /* (field, merchant offset) pairs copied as raw dwords, each source zeroed after the copy, in retail's order */
    static const uint16_t raw[][2] = {
        { 0x0c, 0x494 }, { 0x1c, 0x4a4 }, { 0x20, 0x48c }, { 0x24, 0x4ac }, { 0x28, 0x4c0 }, { 0x2c, 0x4c4 },
        { 0x30, 0x4c8 }, { 0x34, 0x4b8 }, { 0x38, 0x4bc }, { 0x3c, 0x4b0 }, { 0x40, 0x4b4 }, { 0x44, 0x4cc },
    };

    wf(e, 0x00, spill32((long double)(int32_t)r32(mr, 0x46c)));
    wf(e, 0x04, cash <= 0 ? 0.0f : spill32((long double)cash));
    w32(e, 0x08, r32(mr, 0x484));                       /* a float copied as its bits */
    w32(mr, 0x484, 0);
    wf(e, 0x10, spill32((long double)(int32_t)r32(mr, 0x498)));   /* +0x498 is NOT zeroed (retail) */
    wf(e, 0x18, spill32((long double)(int32_t)r32(mr, 0x4a0)));
    wf(e, 0x14, spill32((long double)(int32_t)r32(mr, 0x49c)));
    for (unsigned k = 0; k < sizeof raw / sizeof *raw; k++) {
        w32(e, raw[k][0], r32(mr, raw[k][1]));
        w32(mr, raw[k][1], 0);
    }
    w32(mr, 0x4a0, 0);
    w32(mr, 0x49c, 0);
    wf(e, 0x48, 0.0f);
    w32(e, 0x5c, 0);
    w16(e, 0x56, 0); w16(e, 0x58, 0); w16(e, 0x5a, 0);

    for (uint16_t oi = r16(mr, 0x0c); oi < gw->offices_count; ) {
        const uint8_t *o = gw->offices + (size_t)oi * GAMEWORLD_OFFICE_STRIDE;
        uint16_t next = r16(o, 0x2c8);
        w16(e, 0x5a, (uint16_t)(r16(e, 0x5a) + 1));
        for (unsigned g = 0; g < 24; g++) {
            int32_t p = (int32_t)r32(o, 0xc4 + 4 * g);
            if (p > 0) {
                wf(e, 0x48, spill32((long double)spill32((long double)p) + (long double)rf(e, 0x48)));
                acc = spill32((long double)spill32((long double)p) * (long double)stats_good_weight(g) + (long double)acc);
            }
        }
        uint32_t cap = r16(o, 0x2ec);
        if (r16(o, 0x2f0) == 0)
            cap -= 50;                                  /* unsigned: may wrap (retail) */
        cap /= 200u;
        if (cap < r16(o, 0x2d2))
            w16(e, 0x56, (uint16_t)(r16(e, 0x56) + r16(o, 0x2d2) - cap));
        w16(e, 0x58, (uint16_t)(r16(e, 0x58) + r16(o, 0x2d4)));
        if (r16(o, 0x2f2) < env->side_count)
            w32(e, 0x5c, r32(e, 0x5c) + 1);
        w32(e, 0x5c, r32(e, 0x5c) + o[0x2c7]);
        for (uint16_t k = r16(o, 0x2cc); k < env->pool20_count; ) {
            const uint8_t *rec = env->pool20 + (size_t)k * 20u;
            k = r16(rec, 8);
            w32(e, 0x5c, r32(e, 0x5c) + r16(rec, 4));
        }
        if (next >= gw->offices_count)
            break;
        oi = next;
    }
    wf(e, 0x4c, acc);
    w32(e, 0x60, r32(mr, 0x474));                       /* float bits */
    w16(e, 0x54, r16(mr, 0x478));
    w32(e, 0x50, r32(mr, 0x470));                       /* float bits */
    wf(e, 0x64, spill32((long double)(int32_t)(env->merchant_4f9580 ? env->merchant_4f9580(env->ctx, (uint8_t)m, mr[0x19]) : 0)));
    wf(e, 0x68, spill32((long double)(int32_t)(env->merchant_4f73d0 ? env->merchant_4f73d0(env->ctx, (uint8_t)m) : 0)));
}

/* FUN_0054c810 — e += src (the float fields as m32 sums, the rest as integers — +0x08 / +0x50 / +0x60 hold float
 * BITS and are summed as integers, retail; +0x14 / +0x18 are float sums the average never divides) */
void stats_entry_add(uint8_t *e, const uint8_t *s)
{
    static const uint8_t fl[] = { 0x00, 0x04, 0x10, 0x14, 0x18, 0x48, 0x4c, 0x64, 0x68 };
    static const uint8_t in[] = { 0x08, 0x0c, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c, 0x40, 0x44,
                                  0x50, 0x5c, 0x60 };
    static const uint8_t sh[] = { 0x54, 0x56, 0x58, 0x5a };
    for (unsigned k = 0; k < sizeof fl; k++)
        wf(e, fl[k], spill32((long double)rf(s, fl[k]) + (long double)rf(e, fl[k])));
    for (unsigned k = 0; k < sizeof in; k++)
        w32(e, in[k], r32(e, in[k]) + r32(s, in[k]));
    for (unsigned k = 0; k < sizeof sh; k++)
        w16(e, sh[k], (uint16_t)(r16(e, sh[k]) + r16(s, sh[k])));
}

/* FUN_0054c940 — the average over n entries: inv = m32(1 / m32(n)), floats *= inv; +0x50 rounded signed,
 * +0x5c / +0x60 unsigned, the u16 counters as ints */
void stats_entry_average(uint8_t *e, uint16_t n)
{
    static const uint8_t fl[] = { 0x00, 0x04, 0x10, 0x48, 0x4c, 0x64, 0x68 };
    static const uint8_t sh[] = { 0x54, 0x56, 0x58, 0x5a };
    uint32_t half = n >> 1;
    float inv = spill32(1.0L / (long double)spill32((long double)n));
    w32(e, 0x50, (uint32_t)((int32_t)(r32(e, 0x50) + half) / (int32_t)n));
    for (unsigned k = 0; k < sizeof fl; k++)
        wf(e, fl[k], spill32((long double)inv * (long double)rf(e, fl[k])));
    w32(e, 0x5c, (r32(e, 0x5c) + half) / n);
    w32(e, 0x60, (r32(e, 0x60) + half) / n);
    for (unsigned k = 0; k < sizeof sh; k++)
        w16(e, sh[k], (uint16_t)((int32_t)(r16(e, sh[k]) + half) / (int32_t)n));
}

/* ===== town snapshot nodes ======================================================================== */

/* FUN_0054d710 — free a node chain from `a` (its successors first) */
static void node_free_chain(const stats_env_t *env, uint32_t a, int self)
{
    uint8_t *n = M(env, a);
    if (r32(n, 8))
        node_free_chain(env, r32(n, 8), 1);
    if (r32(n, 4))
        env->free(env->ctx, r32(n, 4));
    if (self)
        env->free(env->ctx, a);
}
/* FUN_0054d6c0 — node->next := head (the node's own old successor chain freed first) */
static void node_push(const stats_env_t *env, uint32_t a, uint32_t head)
{
    uint8_t *n = M(env, a);
    uint32_t old = r32(n, 8);
    if (old)
        node_free_chain(env, old, 1);
    w32(n, 8, head);
}
/* FUN_0054d660 — keep `a` and `keep` successors, free the rest */
static void node_cut(const stats_env_t *env, uint32_t a, unsigned keep)
{
    uint32_t cur = a, nx = r32(M(env, a), 8);
    if (!nx)
        return;
    while (keep) {
        cur = nx;
        keep--;
        nx = r32(M(env, nx), 8);
        if (!nx)
            return;
    }
    node_free_chain(env, nx, 1);
    w32(M(env, cur), 8, 0);
}
/* a fresh node (operator new(0xc) + FUN_0054d010) */
static uint32_t node_new(const stats_env_t *env)
{
    uint32_t a = env->alloc(env->ctx, STATS_NODE);
    if (a)
        memset(M(env, a), 0, STATS_NODE);
    return a;
}

/* FUN_0054d1d0 — today's per-town snapshot */
static void node_snapshot(const stats_env_t *env, gameworld_t *gw, uint32_t a)
{
    uint8_t *n = M(env, a);
    if (r32(n, 4))
        env->free(env->ctx, r32(n, 4));
    uint32_t tc = gw->town_count;
    w32(n, 0, tc);
    uint32_t d = env->alloc(env->ctx, 4u * (tc + (tc << 7)));
    n = M(env, a);
    w32(n, 4, d);
    if (!d) {
        w32(n, 0, 0);
        return;
    }
    for (uint32_t t = 0; t < tc; t++) {
        uint8_t *tw = gw->towns + (size_t)t * GAMEWORLD_TOWN_STRIDE;
        uint8_t *r = M(env, d) + (size_t)t * STATS_TOWN_REC;
        w32(r, 0x1fc, r16(tw, 0x996));
        w16(tw, 0x996, 0);
        for (unsigned g = 0; g < 24; g++) {
            w32(r, 4 * g, r32(tw, 0x64 + 4 * g) + r32(tw, 0x310 + 4 * g));
            w32(r, 4 * (24 + g), r32(tw, 0xc4 + 4 * g));
            w32(r, 4 * (48 + g), r32(tw, 0x04 + 4 * g));
            w32(r, 4 * (96 + g), r32(tw, 0x430 + 4 * g));
            w32(r, 4 * (72 + g), r32(tw, 0x370 + 4 * g));
            w32(tw, 0x370 + 4 * g, 0);
        }
        for (uint32_t oi = r16(tw, 0x784); oi < gw->offices_count; ) {
            const uint8_t *o = gw->offices + (size_t)oi * GAMEWORLD_OFFICE_STRIDE;
            oi = r16(o, 0x2ca);
            for (unsigned g = 0; g < 24; g++) {
                w32(r, 4 * g, r32(r, 4 * g) + r32(o, 0x64 + 4 * g));
                w32(r, 4 * (24 + g), r32(r, 4 * (24 + g)) + r32(o, 0xc4 + 4 * g));
            }
        }
        w32(r, 0x200, r32(tw, 0x2c8));
        for (unsigned k = 0; k < 4; k++)
            w32(r, 0x1e0 + 4 * k, r32(tw, 0x2d8 + 4 * k));
        for (unsigned k = 0; k < 3; k++) {
            w16(r, 0x1f0 + 2 * k, r16(tw, 0x300 + 2 * k));
            w16(r, 0x1f6 + 2 * k, r16(tw, 0x308 + 2 * k));
        }
    }
}

/* FUN_0054d390 — `a` := the average of the first `count` nodes of the list at `head` */
static void node_average(const stats_env_t *env, uint32_t a, uint32_t head, int count)
{
    uint8_t *n = M(env, a);
    int used = 0;
    if (!head || !count)
        return;
    if (!r32(n, 4)) {
        uint32_t hn = r32(M(env, head), 0);
        uint32_t d = env->alloc(env->ctx, STATS_TOWN_REC * hn);
        n = M(env, a);
        w32(n, 4, d);
        if (!d) {
            w32(n, 0, 0);
            return;
        }
        memset(M(env, d), 0, (size_t)STATS_TOWN_REC * hn);
        w32(n, 0, hn);
    }
    for (uint32_t s = head; s; s = r32(M(env, s), 8)) {
        if (count-- == 0)
            break;
        const uint8_t *sn = M(env, s);
        uint32_t k = r32(n, 0) > r32(sn, 0) ? r32(sn, 0) : r32(n, 0);
        while (k > 0) {
            k--;
            uint8_t *dr = M(env, r32(n, 4)) + (size_t)k * STATS_TOWN_REC;
            const uint8_t *sr = M(env, r32(sn, 4)) + (size_t)k * STATS_TOWN_REC;
            for (unsigned i = 0; i < 120; i++)
                w32(dr, 4 * i, r32(dr, 4 * i) + r32(sr, 4 * i));
            w32(dr, 0x200, r32(dr, 0x200) | r32(sr, 0x200));
            for (unsigned i = 0; i < 4; i++)
                w32(dr, 0x1e0 + 4 * i, r32(dr, 0x1e0 + 4 * i) + r32(sr, 0x1e0 + 4 * i));
            for (unsigned i = 0; i < 3; i++) {
                w16(dr, 0x1f0 + 2 * i, (uint16_t)(r16(dr, 0x1f0 + 2 * i) + r16(sr, 0x1f0 + 2 * i)));
                w16(dr, 0x1f6 + 2 * i, (uint16_t)(r16(dr, 0x1f6 + 2 * i) + r16(sr, 0x1f6 + 2 * i)));
            }
            w32(dr, 0x1fc, r32(dr, 0x1fc) + r32(sr, 0x1fc));
        }
        used++;
    }
    for (uint32_t t = 0; t < r32(n, 0); t++) {
        uint8_t *dr = M(env, r32(n, 4)) + (size_t)t * STATS_TOWN_REC;
        for (unsigned i = 0; i < 120; i++)
            w32(dr, 4 * i, (uint32_t)((int32_t)r32(dr, 4 * i) / used));
        w32(dr, 0x200, r32(dr, 0x200) & 0xfbfffff9u);
        for (unsigned i = 0; i < 4; i++)
            w32(dr, 0x1e0 + 4 * i, r32(dr, 0x1e0 + 4 * i) / (uint32_t)used);
        for (unsigned i = 0; i < 3; i++) {
            w16(dr, 0x1f0 + 2 * i, (uint16_t)((int16_t)r16(dr, 0x1f0 + 2 * i) / used));
            w16(dr, 0x1f6 + 2 * i, (uint16_t)((int16_t)r16(dr, 0x1f6 + 2 * i) / used));
        }
    }
}

/* ===== merchant history records ==================================================================== */

/* entry `i` of the ring at byte `base` */
#define ENTRY(rec, base, i) ((rec) + (base) + (size_t)(i) * STATS_ENTRY)

/* FUN_0054ca20 — a record for merchant m at `a` (the rings seeded from one capture, field 0 cleared after it) */
static void mrec_init(const stats_env_t *env, gameworld_t *gw, uint32_t a, uint16_t m)
{
    uint8_t *r = M(env, a);
    static const struct { uint16_t base; uint8_t n; } ring[3] = { { 8, 32 }, { 0xe08, 24 }, { 0x1888, 24 } };
    w16(r, 0, m); w16(r, 2, 0); r[4] = 0; r[5] = 0; w16(r, 6, 0);
    w32(r, 0x2308, 0); w32(r, 0x230c, 0);
    uint8_t *e0 = ENTRY(r, 8, 0);
    memset(e0, 0, STATS_ENTRY_DATA);
    stats_entry_capture(e0, gw, env, m);
    for (unsigned k = 0; k < 3; k++) {
        uint8_t *first = ENTRY(r, ring[k].base, 0);
        if (k) {                                        /* the ring's first entry: a copy, field 0 kept */
            memset(first, 0, STATS_ENTRY_DATA);
            stats_entry_add(first, e0);
        }
        w32(first, 0x6c, a + ring[k].base + (uint32_t)(ring[k].n - 1) * STATS_ENTRY);
        for (unsigned i = 1; i < ring[k].n; i++) {
            uint8_t *e = ENTRY(r, ring[k].base, i);
            memset(e, 0, STATS_ENTRY_DATA);
            stats_entry_add(e, e0);
            w32(e, 0, 0);
            w32(e, 0x6c, a + ring[k].base + (uint32_t)(i - 1) * STATS_ENTRY);
        }
    }
}

/* FUN_0054ce20 — the record's day: capture, then the week / month / year averages */
static void mrec_step(const stats_env_t *env, gameworld_t *gw, uint32_t a, int week, int month, int year,
                      uint16_t month_days)
{
    uint8_t *r = M(env, a);
    uint16_t m = r16(r, 0);
    uint16_t day = (uint16_t)((r[2] + 1) & 0x1f);
    w16(r, 2, day);
    stats_entry_capture(ENTRY(r, 8, day), gw, env, m);
    if (week) {
        r[4] = (uint8_t)(r[4] + 1);
        if (r[4] > 23) r[4] = 0;
        uint8_t *w = ENTRY(r, 0xe08, r[4]);
        uint32_t src = a + 8 + (uint32_t)r16(r, 2) * STATS_ENTRY;
        memset(w, 0, STATS_ENTRY_DATA);
        for (int i = 0; i < 7; i++) {
            stats_entry_add(w, M(env, src));
            src = r32(M(env, src), 0x6c);
        }
        stats_entry_average(w, 7);
    }
    if (month) {
        r[5] = (uint8_t)(r[5] + 1);
        if (r[5] > 23) r[5] = 0;
        uint8_t *mo = ENTRY(r, 0x1888, r[5]);
        uint32_t src = a + 8 + (uint32_t)r16(r, 2) * STATS_ENTRY;
        memset(mo, 0, STATS_ENTRY_DATA);
        for (int i = 0; i < month_days; i++) {
            stats_entry_add(mo, M(env, src));
            src = r32(M(env, src), 0x6c);
        }
        stats_entry_average(mo, month_days);
    }
    if (year) {
        uint32_t y = env->alloc(env->ctx, STATS_ENTRY);
        r = M(env, a);
        if (y) {
            w16(r, 6, (uint16_t)(r16(r, 6) + 1));
            uint8_t *ye = M(env, y);
            memset(ye, 0, STATS_ENTRY_DATA);
            uint32_t src = a + 0x1888 + (uint32_t)r[5] * STATS_ENTRY;
            for (int i = 0; i < 12; i++) {
                stats_entry_add(ye, M(env, src));
                src = r32(M(env, src), 0x6c);
            }
            stats_entry_average(ye, 12);
            w32(ye, 0x6c, r32(r, 0x2308));
            w32(r, 0x2308, y);
        }
    }
}

/* ===== FUN_0054de90 =============================================================================== */
int stats_daily(uint8_t *obj, gameworld_t *gw, const stats_env_t *env)
{
    gameworld_date_t date = gameworld_date_from_tick(gw->tick);
    int dow = (int)((gw->tick >> 8) % 7);
    int month = 0, year = 0;
    uint16_t days = date.month ? stats_prev_month_days[date.month] : 31;
    uint32_t a;

    if ((a = node_new(env))) {                          /* the daily snapshot */
        node_snapshot(env, gw, a);
        node_push(env, a, r32(obj, 0x0c));
        w32(obj, 0x0c, a);
        node_cut(env, a, 31);
    }
    if (date.day == 1) {
        month = 1;
        if ((a = node_new(env))) {
            node_average(env, a, r32(obj, 0x0c), days);
            node_push(env, a, r32(obj, 0x14));
            w32(obj, 0x14, a);
            node_cut(env, a, 24);
            if ((uint16_t)gw->clockword == 0) {         /* 1 Jan */
                year = 1;
                if ((a = node_new(env))) {
                    node_average(env, a, r32(obj, 0x14), 12);
                    node_push(env, a, r32(obj, 0x18));
                    w16(obj, 8, (uint16_t)(r16(obj, 8) + 1));
                    w32(obj, 0x18, a);
                }
            }
        }
        if (r16(obj, 4) < 24)
            w16(obj, 4, (uint16_t)(r16(obj, 4) + 1));
    }
    if (dow == 6) {
        if ((a = node_new(env))) {
            node_average(env, a, r32(obj, 0x0c), 7);
            node_push(env, a, r32(obj, 0x10));
            w32(obj, 0x10, a);
            node_cut(env, a, 24);
        }
        if (r16(obj, 2) < 24)
            w16(obj, 2, (uint16_t)(r16(obj, 2) + 1));
    }
    if (r32(obj, 0x1c) == 0) {                          /* the merchant records, built once */
        for (uint32_t m = gw->merchant_count; m > 0; ) {
            m--;
            const uint8_t *mr = gw->merchants + (size_t)m * GAMEWORLD_MERCHANT_STRIDE;
            if (mr[8] & 4)
                continue;
            uint32_t p = r32(obj, 0x1c);
            while (p && r16(M(env, p), 0) != (uint16_t)m)
                p = r32(M(env, p), 0x230c);
            if (p)
                continue;
            uint32_t rec = env->alloc(env->ctx, STATS_MREC);
            if (rec) {
                mrec_init(env, gw, rec, (uint16_t)m);
                w32(M(env, rec), 0x230c, r32(obj, 0x1c));
                w32(obj, 0x1c, rec);
            }
        }
    }
    for (uint32_t p = r32(obj, 0x1c); p; p = r32(M(env, p), 0x230c))
        mrec_step(env, gw, p, dow == 0, month, year, days);
    obj[0x21] |= (uint8_t)(dow == 0);
    obj[0x20] = 1;
    obj[0x22] |= (uint8_t)month;
    obj[0x23] |= (uint8_t)year;
    w16(obj, 0, (uint16_t)((r16(obj, 0) + 1) & 0xfff));
    return year;
}
