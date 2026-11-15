/*
 * test_worldwrite — the save writer (src/worldwrite.c) on the host.
 *
 * 1. Synthetic: hand-built retail-layout records for the writers with non-trivial encodings (the town node list's
 *    byte swaps, the opcode-52 chain's sign byte, the gw+0xe4 list, the .pst lists / chains, the sizers' mutations).
 * 2. Round trip, read -> write: a save retail 1.51 wrote is parsed by the worldsave.c readers; the ADAPTER below
 *    rebuilds retail's memory layout from those ws_* images (an arena that maps retail addresses: retail's globals
 *    at their own addresses, heap records in a fake heap), the writer serializes it, and the result must equal the
 *    decompressed file byte for byte, except the bytes the readers deliberately drop (heap pointer values written
 *    verbatim into the file, the AI registration entries' padding — masked below, each one named).
 *    Inputs: every <name>.pat / <name>.pst in $OPENMARE_WW_SAVES (default tests/fixtures/savegame/ww/, filled by
 *    `make fixtures` from the scenario corpus's save disks — user data, gitignored). Skipped when there are none.
 */
#include "worldwrite.h"
#include "worldsave.h"
#include "savegame.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, total;
#define EXPECT(cond, fmt, ...) do { total++; if (!(cond)) { failures++; \
    fprintf(stderr, "  FAIL " #cond " — " fmt "\n", ##__VA_ARGS__); } } while (0)

/* ===== the arena: retail globals at their addresses + a fake heap ===== */
#define GLO 0x6c0000u
#define GHI 0x700000u
#define HBASE 0x10000000u
typedef struct { uint8_t glob[GHI - GLO]; uint8_t *heap; uint32_t top, cap; int bad; } arena_t;

static uint8_t *a_mem(void *c, uint32_t a)
{
    arena_t *A = c;
    if (a >= GLO && a < GHI) return A->glob + (a - GLO);
    if (a >= HBASE && a - HBASE < A->top) return A->heap + (a - HBASE);
    A->bad++;
    static uint8_t junk[0x10000];
    memset(junk, 0, sizeof junk);
    return junk;
}
static uint32_t a_alloc(arena_t *A, uint32_t n)
{
    uint32_t at = (A->top + 15) & ~15u;
    if (at + n + 16 > A->cap) {
        uint32_t nc = A->cap ? A->cap : 1u << 20;
        while (at + n + 16 > nc) nc *= 2;
        A->heap = realloc(A->heap, nc);
        memset(A->heap + A->cap, 0, nc - A->cap);
        A->cap = nc;
    }
    A->top = at + (n ? n : 1);
    return HBASE + at;
}
static uint32_t a_dup(arena_t *A, const void *src, uint32_t n)
{
    uint32_t a = a_alloc(A, n);
    if (n && src) memcpy(a_mem(A, a), src, n);
    return a;
}
static void a_free(void *c, uint32_t a) { (void)c; (void)a; }
static void w32(arena_t *A, uint32_t a, uint32_t v) { memcpy(a_mem(A, a), &v, 4); }
static void w16(arena_t *A, uint32_t a, uint16_t v) { memcpy(a_mem(A, a), &v, 2); }
static uint32_t r32(arena_t *A, uint32_t a) { uint32_t v; memcpy(&v, a_mem(A, a), 4); return v; }
static ww_env_t env_of(arena_t *A) { ww_env_t e = { 0 }; e.ctx = A; e.mem = a_mem; e.free = a_free; return e; }
static arena_t *arena_new(void) { return calloc(1, sizeof(arena_t)); }
static void arena_free(arena_t *A) { free(A->heap); free(A); }

/* ===== 1. synthetic ===== */
static void test_synthetic(void)
{
    arena_t *A = arena_new();
    ww_env_t e = env_of(A);
    uint8_t out[256], *d;

    /* the opcode-52 chain: per node {+4, +5, sign(+6), +6}, 0x7f between, 0 at the end */
    uint32_t n2 = a_alloc(A, 8), n1 = a_alloc(A, 8);
    w32(A, n1, n2); uint8_t *p = a_mem(A, n1); p[4] = 1; p[5] = 2; p[6] = 0x85;
    p = a_mem(A, n2); p[4] = 3; p[5] = 4; p[6] = 0x05;
    uint32_t recs = a_alloc(A, 24);
    w16(A, recs + 6, 52); a_mem(A, recs)[21] = 7; w32(A, recs + 8, n1);
    w32(A, WW_SCHED, recs); w16(A, WW_SCHED + 8, 0x11); w16(A, WW_SCHED + 10, 0x22); w16(A, WW_SCHED + 12, 1);
    d = ww_sched(&e, WW_SCHED, out);
    static const uint8_t chain[] = { 1, 2, 0xff, 0x85, 0x7f, 3, 4, 0, 5, 0 };
    EXPECT(d - out == 6 + 24 + 10, "sched length %ld", (long)(d - out));
    EXPECT(!memcmp(out + 30, chain, sizeof chain), "opcode-52 chain bytes");
    EXPECT(ww_sched_size(&e, WW_SCHED) == 6 + 24 + 10, "sched size %u", ww_sched_size(&e, WW_SCHED));

    /* the .pst: the sizer recounts the record count / chain counts; a 2-segment list; one record with 2 extras */
    uint32_t o = WW_PST;
    uint32_t seg2 = a_alloc(A, 12), seg1 = a_alloc(A, 12);
    w32(A, seg1, 1); w32(A, seg1 + 4, a_alloc(A, 516)); w32(A, seg1 + 8, seg2);
    w32(A, seg2, 2); w32(A, seg2 + 4, a_alloc(A, 1032));
    w32(A, o + 0x10, seg1);
    uint32_t rec = a_alloc(A, 0x2310), x1 = a_alloc(A, 0x70), x2 = a_alloc(A, 0x70);
    w32(A, rec + 0x2308, x1); w32(A, x1 + 0x6c, x2);
    a_mem(A, x2)[0] = 0xab;
    w32(A, o + 0x1c, rec);
    w16(A, o + 10, 7);                                   /* stale: the sizer recounts it */
    uint32_t psz = ww_pst_size(&e, o);
    uint32_t want = 36 + 1 + (5 + 516) + (5 + 1032) + 1 + 1 + 1 + (82 * 108 + 8);
    EXPECT(psz == want, "pst size %u want %u", psz, want);
    EXPECT(a_mem(A, o + 10)[0] == 1 && a_mem(A, rec + 6)[0] == 2, "pst sizer recounts");
    uint8_t *big = calloc(1, psz + 64);
    d = ww_pst(&e, o, big);
    EXPECT((uint32_t)(d - big) == psz, "pst writer length %ld, sizer %u (no third list: no extra byte)", (long)(d - big), psz);
    EXPECT(big[16] == 0 && big[21] == 1, "pst list flags");
    EXPECT(big[22] == 1 && big[26 + 516] == 1 && big[26 + 516 + 1] == 2, "pst segment chain");
    EXPECT(big[d - big - 4 - 0x6c] == 0xab, "pst record extra chain order");
    free(big);
    EXPECT(!A->bad, "arena misses %d", A->bad);
    arena_free(A);
}

/* ===== 2. the adapter: ws_* images -> retail memory ===== */
typedef struct { worldsave_t ws; ws_ships_t sh; ws_pendops_t po; ws_blk4_t b4; ws_timerops_t to; ws_aiplayers_t ap;
                 ws_names_t nm; } pat_t;

static void put_gw(arena_t *A, const worldsave_t *w)
{
    uint32_t g = WW_GW, nt = ws_town_count(w);
    memcpy(a_mem(A, g), w->gw, WS_GW_IMAGE);
    uint32_t towns = a_alloc(A, nt * WS_TOWN_STRIDE);
    w32(A, g + 0x68, towns);
    for (uint32_t i = 0; i < nt; i++) {
        const ws_town_t *t = &w->towns[i];
        uint32_t ta = towns + i * WS_TOWN_STRIDE;
        memcpy(a_mem(A, ta), t->raw, WS_TOWN_STRIDE);
        w32(A, ta + 0x75c, a_dup(A, t->bld, 8u * ws_u16(t->raw, 0x776)));
        int32_t gn = ws_i32(t->raw, 0x7a8) * ws_i32(t->raw, 0x7ac);
        w32(A, ta + 0x80c, a_dup(A, t->grid, gn > 0 ? (uint32_t)gn : 0));
        uint32_t prev = ta + 0x9b4;                      /* FILE order = list order */
        w32(A, prev, 0);
        for (unsigned k = 0; k < t->node_count; k++) {
            const ws_townnode_t *n = &t->nodes[k];
            uint32_t na = a_alloc(A, 0x14);
            w32(A, na + 4, n->f04); w32(A, na + 8, n->f08);
            w16(A, na + 0xc, n->be0c); w16(A, na + 0xe, n->be0e);
            a_mem(A, na)[0x10] = n->b10; a_mem(A, na)[0x11] = n->b11; w16(A, na + 0x12, (uint16_t)n->be12);
            w32(A, prev, na); prev = na;
        }
    }
    w32(A, g + 0x6c, a_dup(A, w->town_dist, nt * nt));
    uint32_t tx = a_alloc(A, nt * WS_TOWNEXT_STRIDE);
    w32(A, WW_TOWNEXT_P, tx);
    for (uint32_t i = 0; i < nt; i++) {
        const ws_townext_t *x = &w->townext[i];
        uint32_t xa = tx + i * WS_TOWNEXT_STRIDE;
        memcpy(a_mem(A, xa), x->raw, WS_TOWNEXT_STRIDE);
        uint32_t prev = xa + 0x101c;
        w32(A, prev, 0);
        for (unsigned k = 0; k < x->list1_count; k++) { uint32_t na = a_alloc(A, 12); memcpy(a_mem(A, na), x->list1[k], 8); w32(A, prev, na); prev = na + 8; }
        prev = xa + 0x1020;
        w32(A, prev, 0);
        for (unsigned k = 0; k < x->list2_count; k++) { uint32_t na = a_alloc(A, 0x14); memcpy(a_mem(A, na), x->list2[k], 16); w32(A, prev, na); prev = na + 16; }
        w32(A, xa + 8, x->ai_present ? a_dup(A, x->ai, WS_MERCHANT_STRIDE) : 0);
    }
    w32(A, g + 0x70, a_dup(A, w->gw70, 0x14u * ws_u16(w->gw, 6)));
    w32(A, g + 0x74, a_dup(A, w->offices, (uint32_t)WS_OFFICE_STRIDE * ws_office_capacity(w)));
    uint32_t nm = ws_merchant_count(w), ms = a_alloc(A, nm * WS_MERCHANT_STRIDE);
    w32(A, g + 0x78, ms);
    for (uint32_t i = 0; i < nm; i++) {
        uint32_t ma = ms + i * WS_MERCHANT_STRIDE;
        memcpy(a_mem(A, ma), w->merchants[i].raw, WS_MERCHANT_STRIDE);
        for (int k = 0; k < 10; k++)
            w32(A, ma + 0x624 + 4 * k, a_dup(A, w->merchants[i].route[k], 2u * (ws_u16(w->merchants[i].raw, 0x60c + 2 * k) & 0x7fffu)));
    }
    for (int i = 0; i < 8; i++)
        w32(A, g + 0xaf0 + 4 * i, w->gw[0xae8 + i] != 0xff ? a_dup(A, w->blk28[i], 0x28) : 0);
    for (int i = 0; i < 16; i++) {
        uint32_t s = g + 0xb10 + 0x2c * i, head = a_alloc(A, 8), prev = head;
        uint16_t n = ws_u16(w->gw, 0xb10 + 0x2c * i + 0x1c);
        for (unsigned k = 0; k < n; k++) { uint32_t na = a_alloc(A, 0x18); memcpy(a_mem(A, na + 8), w->slot16[i][k], 16); w32(A, prev, na); prev = na; }
        w32(A, prev, head);
        w32(A, s + 0x24, head);
    }
    uint32_t prev = g + 0xe4;
    w32(A, prev, 0);
    for (unsigned k = 0; k < w->enode_count; k++) {
        const ws_gwnode_t *n = &w->enodes[k];
        uint32_t na = a_alloc(A, 0x14);
        w32(A, na + 4, n->f04); w32(A, na + 8, n->f08); memcpy(a_mem(A, na + 0xc), n->b0c, 4); w32(A, na + 0x10, n->f10);
        w32(A, prev, na); prev = na;
    }
}

static void put_ships(arena_t *A, const ws_ships_t *sh)
{
    uint32_t c = WW_SHIPS;
    memcpy(a_mem(A, c), sh->img, WS_SHIPS_IMAGE);
    w32(A, c, a_dup(A, sh->siderecs, WS_SIDEREC_STRIDE * ws_u16(sh->img, 0xf2)));
    uint16_t ns = ws_u16(sh->img, 0xf4);
    uint32_t ships = a_alloc(A, ns * WS_SHIP_STRIDE);
    w32(A, c + 4, ships);
    for (unsigned i = 0; i < ns; i++) {
        const ws_ship_t *s = &sh->ships[i];
        uint32_t sa = ships + i * WS_SHIP_STRIDE;
        memcpy(a_mem(A, sa), s->raw, WS_SHIP_STRIDE);
        if (s->route || s->route_shared) {               /* {u32 points, u32 count} */
            uint32_t r = a_alloc(A, 8);
            w32(A, r, a_dup(A, s->route, 4u * s->route_len));
            w32(A, r + 4, s->route_len);
            w32(A, sa + 0x24, r);
        }
    }
    w32(A, c + 8, a_dup(A, sh->convoys, WS_CONVOY_STRIDE * ws_u16(sh->img, 0xf6)));
    for (int i = 0; i < 5; i++) {
        const ws_fleet_t *f = &sh->fleets[i];
        if (!f->present) { w32(A, c + 0xc + 4 * i, 0); continue; }
        uint32_t fa = a_dup(A, f->head, 0x18);
        uint16_t n = ws_u16(f->head, 8);
        w32(A, fa + 4, a_dup(A, f->entries, 8u * n));
        uint32_t map = ws_u32(f->head, 0);
        if (map || f->map_grid) {
            uint32_t ma = a_dup(A, f->map, 0x6c);
            int32_t gn = ws_i32(f->map, 4) * ws_i32(f->map, 8);
            w32(A, ma + 0x68, a_dup(A, f->map_grid, gn > 0 ? (uint32_t)gn : 0));
            w32(A, fa, ma);
        } else w32(A, fa, 0);
        w32(A, c + 0xc + 4 * i, fa);
    }
}

static void put_rest(arena_t *A, const pat_t *P)
{
    /* pending ops */
    memcpy(a_mem(A, WW_PENDOPS), P->po.img, 0x10);
    uint16_t no = ws_u16(P->po.img, 6);
    uint32_t ops = a_alloc(A, 16u * no);
    w32(A, WW_PENDOPS, ops);
    for (unsigned i = 0; i < no; i++) {
        const ws_pendop_t *op = &P->po.ops[i];
        uint32_t oa = ops + 16 * i;
        memcpy(a_mem(A, oa), op->raw, 16);
        uint8_t k = op->raw[4];
        if (k == 41 || k == 71 || k == 99 || k == 0x83) w32(A, oa + 8, a_dup(A, op->blob, op->blob_len));
        else if ((k >= 0x3c && k <= 0x40) || k == 113) {
            w32(A, oa + 8, a_dup(A, op->blob, 16));
            w32(A, oa + 12, a_dup(A, op->blob + 16, op->blob_len - 16));
        }
    }
    /* the ring */
    memcpy(a_mem(A, WW_RING), P->b4.img, 4);
    w32(A, WW_RING + 4, a_dup(A, P->b4.recs, 0xdcu * ws_u16(P->b4.img, 2)));
    /* the scheduler: opcode 27 keeps the save's 4-byte waypoints at +0xc, 52 rebuilds its node chain at +0x8 */
    memcpy(a_mem(A, WW_SCHED), P->to.img, 0x10);
    uint16_t nr = ws_u16(P->to.img, 0xc);
    uint32_t recs = a_alloc(A, 24u * nr);
    w32(A, WW_SCHED, recs);
    for (unsigned i = 0; i < nr; i++) {
        const ws_timerop_t *t = &P->to.recs[i];
        uint32_t ra = recs + 24 * i;
        memcpy(a_mem(A, ra), t->raw, 24);
        int16_t op = (int16_t)ws_u16(t->raw, 6);
        if (op == 27 && t->blob) w32(A, ra + 12, a_dup(A, t->blob, t->blob_len));
        else if (op == 52 && t->blob) {
            const uint8_t *b = t->blob;
            uint32_t prev = ra + 8;
            for (;;) {
                uint32_t na = a_alloc(A, 8);
                uint8_t *n = a_mem(A, na);
                n[4] = b[0]; n[5] = b[1]; n[6] = b[3];
                w32(A, prev, na); prev = na;
                b += 4;
                if (*b != 0x7f) break;
                b++;
            }
        }
    }
    /* the AI-player manager */
    uint32_t m = WW_AIMGR;
    memcpy(a_mem(A, m), P->ap.img, 0xc48);
    for (unsigned i = 0; i < ws_aip_count(&P->ap); i++) {
        const ws_aiplayer_t *p = &P->ap.players[i];
        uint32_t sz = p->is_ai ? WS_AIP_AI : WS_AIP_BASE, pa = a_dup(A, p->raw, sz);
        w32(A, pa, p->is_ai ? WW_VT_AIP_X : WW_VT_AIP);
        uint16_t na = ws_aip_nall(p);
        uint32_t ut = a_alloc(A, 4u * na);
        for (unsigned u = 0; u < na; u++) if (p->units[u].present) w32(A, ut + 4 * u, a_dup(A, p->units[u].raw, WS_AIUNIT));
        w32(A, pa + 4, ut);
        w32(A, pa + 8, a_dup(A, p->tbl2, 2u * na));
        w32(A, pa + 0xc, a_dup(A, p->next, 2u * na));
        uint16_t words = ws_u16(p->raw, 0xace);
        w32(A, pa + 0x664, a_dup(A, p->routemask, 4u * words));
        uint32_t rt = a_alloc(A, 4u * 32 * words);
        for (unsigned r = 0; r < 32u * words; r++) if (p->routes[r].present) w32(A, rt + 4 * r, a_dup(A, p->routes[r].raw, WS_AIROUTE));
        w32(A, pa + 0x668, rt);
        w32(A, m + 4 * i, pa);
    }
    uint32_t tbl = a_alloc(A, 12u * P->ap.reg_count);
    for (unsigned k = 0; k < P->ap.reg_count; k++) {
        const ws_aireg_t *rg = &P->ap.regs[k];
        uint32_t ea = a_alloc(A, 8u * rg->count);
        for (unsigned j = 0; j < rg->count; j++) { w32(A, ea + 8 * j, rg->e[j].value); a_mem(A, ea + 8 * j)[4] = rg->e[j].flag; }
        w32(A, tbl + 12 * k, ea); w32(A, tbl + 12 * k + 8, rg->count);
    }
    w32(A, m + 0xc30, tbl); w32(A, m + 0xc34, P->ap.reg_count);
    /* names: the three lists from start index 0, the extra pool */
    for (int l = 0; l < 3; l++) {
        unsigned n = P->nm.list_count[l], tot = 0;
        for (unsigned k = 0; k < n; k++) tot += (unsigned)strlen(P->nm.lists[l][k]) + 1;
        uint32_t pool = a_alloc(A, tot + 1), offs = a_alloc(A, 2u * (n + 1));
        unsigned at = 0;
        for (unsigned k = 0; k < n; k++) {
            w16(A, offs + 2 * k, (uint16_t)at);
            unsigned len = (unsigned)strlen(P->nm.lists[l][k]) + 1;
            memcpy(a_mem(A, pool + at), P->nm.lists[l][k], len);
            at += len;
        }
        w16(A, offs + 2 * n, (uint16_t)at);
        w32(A, WW_NAMES + 0xa8 + 4 * l, pool); w32(A, WW_NAMES + 0xbc + 4 * l, offs);
    }
    w16(A, WW_NAMES + 0xd8, 0); w16(A, WW_NAMES + 0xda, P->nm.extra_count);
    w32(A, WW_NAMES + 0xb8, a_dup(A, P->nm.pool, P->nm.pool_size));
    w32(A, WW_NAMES + 0xcc, a_dup(A, P->nm.offsets, 2u * (P->nm.extra_count + 1u)));
}

/* the header: the settings record from the file, the player merchant + its town name found from it */
static uint32_t put_header(arena_t *A, const uint8_t *buf)
{
    uint32_t S = a_dup(A, buf + 4, 0x60), self = a_alloc(A, 0x8e0);
    w32(A, WW_SETTINGS_P, S);
    memcpy(a_mem(A, self + 0x8d4), buf + 0x50, 12);
    const uint8_t *fs = buf + 4;
    uint32_t ms = r32(A, WW_GW + 0x78), nm = a_mem(A, WW_GW + 0xa)[0] | a_mem(A, WW_GW + 0xb)[0] << 8, cur = 0;
    for (uint32_t i = 0; i < nm; i++) {
        uint8_t *mr = a_mem(A, ms + 0x650 * i);
        uint8_t f3b = (uint8_t)((uint8_t)(mr[0x1a] << 7) | mr[mr[0x19] + 0x39c]);
        if (f3b == fs[0x3b] && (fs[0x1e] == mr[0x19] || fs[0x1e] == 0)) { cur = i; break; }
    }
    w32(A, WW_CUR_MERCHANT, cur);
    uint8_t *mr = a_mem(A, ms + 0x650 * cur);
    if (fs[0x1e] == 0 && mr[0x19] != 0) a_mem(A, self)[0] = 0xc;
    char name[0x15] = { 0 };
    memcpy(name, fs + 0x27, 0x14);
    w32(A, WW_TOWN_NAMES + 4u * mr[0x19], a_dup(A, name, (uint32_t)strlen(name) + 1));
    return self;
}

/* ---- the masks: file bytes the readers drop ---- */
typedef struct { uint32_t off, len; const char *why; } mask_t;
static mask_t g_mask[4096]; static int g_nmask;
static void mask(uint32_t off, uint32_t len, const char *why) { if (g_nmask < 4096) g_mask[g_nmask++] = (mask_t){ off, len, why }; }
static const char *masked(uint32_t o)
{
    for (int i = 0; i < g_nmask; i++) if (o >= g_mask[i].off && o < g_mask[i].off + g_mask[i].len) return g_mask[i].why;
    return NULL;
}
/* walk the written stream (its structure = the file's) to place the masks */
static void masks_ships(const uint8_t *b, uint32_t at)
{
    const uint8_t *p = b + at;
    uint16_t nside = ws_u16(p, 18), nship = ws_u16(p, 20);
    p += 34 + 16u * nside;
    for (unsigned i = 0; i < nship; i++) {
        uint16_t st = ws_u16(p, 0);
        if (st >= 0x17) { p += 5; continue; }
        mask((uint32_t)(p - b) + 2 + 36, 4, "ship +0x24 route pointer");
        const uint8_t *c = p + 2;
        p = c + 84;
        if (c[54]) p += 2 + 4u * ws_u16(c, 84);
        /* the loader's reweigh (FUN_005182b0) rounds every cargo DOWN to whole units and recomputes +0x114 */
        mask((uint32_t)(p - b), 0x60, "ship cargo (rounded to whole units on load)");
        mask((uint32_t)(p - b) + 0x60 + 0x60, 4, "ship +0x114 cargo value (re-derived on load)");
        p += 286;
    }
    p += 58u * ws_u16(b + at, 22);                       /* the convoys */
    for (unsigned i = 0; i < 16; i++) mask((uint32_t)(p - b) + 12 * i + 10, 2, "storm registry entry +0xa (zeroed on load)");
}
static void masks_pendops(const uint8_t *b, uint32_t at)
{
    const uint8_t *p = b + at;
    uint16_t n = ws_u16(p, 4);
    p += 12;
    for (unsigned i = 0; i < n; i++) {
        uint8_t k = p[4];
        if (k == 41 || k == 71 || k == 99 || k == 0x83) { mask((uint32_t)(p - b) + 8, 4, "pending-op blob pointer"); p += 16 + ws_u32(p, 12); }
        else if ((k >= 0x3c && k <= 0x40) || k == 113) p += 24 + ws_u32(p, 8);
        else p += 16;
    }
}
static void masks_sched(const uint8_t *b, uint32_t at)
{
    const uint8_t *p = b + at;
    uint16_t n = ws_u16(p, 4);
    p += 6;
    for (unsigned i = 0; i < n; i++) {
        const uint8_t *r = p + 24 * i;
        int16_t op = (int16_t)ws_u16(r, 6);
        if (op == 27) mask((uint32_t)(r - b) + 8, 8, "scheduler opcode-27 pointers");
        else if (op == 52 && r[21] >= 7 && ws_u32(r, 8)) mask((uint32_t)(r - b) + 8, 4, "scheduler opcode-52 chain pointer");
    }
}
/* the registration tail ends the block: {u32 live, per live key {u32 key, u32 n, n x {u32 value, u8 flag, 3 pad}}} */
static void masks_aimgr(const ws_aiplayers_t *ap, uint32_t end)
{
    uint32_t tsz = 4;
    for (unsigned k = 0; k < ap->reg_count; k++) if (ap->regs[k].count) tsz += 8 + 8 * ap->regs[k].count;
    uint32_t p = end - tsz + 4;
    for (unsigned k = 0; k < ap->reg_count; k++) {
        if (!ap->regs[k].count) continue;
        p += 8;
        for (unsigned j = 0; j < ap->regs[k].count; j++, p += 8) mask(p + 5, 3, "AI registration entry padding");
    }
}

static int g_files_equal, g_pst_files_equal;

static int roundtrip_one(const char *dir, const char *name)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.pat", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long rl = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *raw = malloc((size_t)rl);
    if (fread(raw, 1, (size_t)rl, f) != (size_t)rl) { fclose(f); free(raw); return 0; }
    fclose(f);
    uint8_t *buf; size_t len;
    if (!savegame_decompress(raw, (size_t)rl, &buf, &len)) { free(raw); EXPECT(0, "%s: decompress", name); return 1; }
    uint8_t *rawkeep = raw;
    size_t rawlen = (size_t)rl;
    unsigned ver = buf[2] | buf[3] << 8;
    if (ver != 0x85) { printf("  %s: version %#x (the writer writes 0x85) — skipped\n", name, ver); free(buf); free(rawkeep); return 1; }
    pat_t *P = calloc(1, sizeof *P);
    const uint8_t *e = buf + len, *c1, *c2, *c3, *c4, *c5, *c6, *c7;
    int ok = worldsave_gw_read(&P->ws, buf + 0x60, e, ver, &c1)
          && worldsave_ships_read(&P->sh, &P->ws, c1 + 4, e, &c2)
          && worldsave_pendops_read(&P->po, c2 + 4, e, &c3)
          && worldsave_blk4_read(&P->b4, c3 + 4, e, &c4)
          && worldsave_timerops_read(&P->to, c4 + 4, e, &c5)
          && worldsave_aiplayers_read(&P->ap, &P->sh, c5 + 4, e, ver, &c6)
          && worldsave_names_read(&P->nm, c6 + 4, e, &c7);
    EXPECT(ok, "%s: the reader chain", name);
    if (ok) {
        arena_t *A = arena_new();
        put_gw(A, &P->ws);
        put_ships(A, &P->sh);
        put_rest(A, P);
        uint32_t self = put_header(A, buf);
        ww_env_t en = env_of(A);
        uint32_t sz = ww_pat_size(&en);
        uint8_t *out = calloc(1, (size_t)sz + len + 0x10000);
        uint8_t *oe = ww_pat(&en, self, out);
        uint32_t on = (uint32_t)(oe - out);
        EXPECT(on == len, "%s: written 0x%x bytes, the file 0x%zx", name, on, len);
        EXPECT(on <= sz, "%s: written 0x%x > sizer 0x%x", name, on, sz);
        EXPECT(!A->bad && !en.err, "%s: arena misses %d, err %d", name, A->bad, en.err);
        /* the block boundaries (the reader's cursors) */
        uint32_t bs[8] = { 0x60, (uint32_t)(c1 - buf), (uint32_t)(c2 - buf), (uint32_t)(c3 - buf), (uint32_t)(c4 - buf),
                           (uint32_t)(c5 - buf), (uint32_t)(c6 - buf), (uint32_t)(c7 - buf) };
        static const char *bn[7] = { "gw", "ships", "pendops", "ring", "sched", "aiplayers", "names" };
        g_nmask = 0;
        if (on == len) {
            /* the town price thresholds +0x4f0..+0x670: the reader recomputes them after the load (FUN_00528070,
             * as retail's loader does), so its image holds the derived values, not the file's */
            static uint8_t tb[1 << 22];
            uint32_t at = 0x60 + 198;
            for (uint32_t ti = 0; ti < ws_town_count(&P->ws); ti++) {
                mask(at + 1 + 0x4f0, 0x180, "town price thresholds (re-derived on load)");
                /* the loader blanks the free building slots' coords (bytes 0/1 := 0xff, FUN_0051ec10's walk) */
                const uint8_t *tm = out + at + 1 + 0x6d4 + 1 + 20 + 1;
                uint16_t cap = ws_u16(tm, 0), steps = 0;
                for (uint16_t u = ws_u16(tm, 2); u < cap && steps++ <= cap; u = ws_u16(tm, 68 + 8u * u + 4))
                    mask((uint32_t)(tm - out) + 68 + 8u * u, 2, "free building slot coords (blanked on load)");
                at += (uint32_t)(ww_town(&en, r32(A, WW_GW + 0x68) + ti * WS_TOWN_STRIDE, tb) - tb);
            }
            masks_ships(out, bs[1] + 4);
            masks_pendops(out, bs[2] + 4);
            masks_sched(out, bs[4] + 4);
            masks_aimgr(&P->ap, bs[6]);
        }
        uint32_t n = on < len ? on : (uint32_t)len, nd = 0, nm = 0, shown = 0;
        for (uint32_t o = 0; o < n; o++) {
            if (out[o] == buf[o]) continue;
            const char *why = masked(o);
            if (why) { nm++; continue; }
            nd++;
            if (shown++ < 8) {
                int bi = 0;
                while (bi < 7 && o >= bs[bi + 1]) bi++;
                if (bi == 1) {   /* which ship record, and where in it */
                    static uint8_t sb[4096];
                    uint32_t at = bs[1] + 4 + 34 + 16u * ws_u16(P->sh.img, 0xf2);
                    for (uint32_t si = 0; si < ws_u16(P->sh.img, 0xf4); si++) {
                        uint32_t sl = (uint32_t)(ww_ship(&en, r32(A, WW_SHIPS + 4) + si * WS_SHIP_STRIDE, sb) - sb);
                        if (o < at + sl) { fprintf(stderr, "    ship %u +0x%x of 0x%x (state %u)\n", si, o - at, sl, ws_u16(P->sh.ships[si].raw, 0x134)); break; }
                        at += sl;
                    }
                }
                if (bi == 0) {   /* which town record, and where in it */
                    static uint8_t tb[1 << 22];
                    uint32_t at = 0x60 + 198, nt = ws_town_count(&P->ws);
                    for (uint32_t ti = 0; ti < nt; ti++) {
                        uint32_t tl = (uint32_t)(ww_town(&en, r32(A, WW_GW + 0x68) + ti * WS_TOWN_STRIDE, tb) - tb);
                        if (o < at + tl) { fprintf(stderr, "    town %u +0x%x of 0x%x (tail starts at +0x%x)\n", ti, o - at, tl, tl - 85 - 16u * P->ws.towns[ti].node_count); break; }
                        at += tl;
                    }
                }
                fprintf(stderr, "  %s: +0x%x (block %s +0x%x) file %02x written %02x\n", name, o, bi < 7 ? bn[bi] : "tail",
                        o - (bi < 7 ? bs[bi] : bs[7]), buf[o], out[o]);
            }
        }
        EXPECT(nd == 0, "%s: %u bytes differ (%u masked)", name, nd, nm);
        if (!nd && on == len) printf("  %s: .pat round trip 0x%zx bytes equal (%u masked bytes)\n", name, len, nm);
        if (!nd && !nm && on == len) {
            /* nothing the loader re-derives differs: the port's whole FILE (writer + the compressor FUN_006381e0)
             * must be retail's file byte for byte */
            uint8_t *pk = malloc((size_t)on + 4);
            size_t pl = savegame_compress(out, on, pk);
            EXPECT(pl == rawlen && !memcmp(pk, rawkeep, pl), "%s.pat: the port's file differs from retail's", name);
            g_files_equal += pl == rawlen && !memcmp(pk, rawkeep, pl);
            free(pk);
        }
        free(out);
        arena_free(A);
    }
    if (ok) {
        worldsave_names_free(&P->nm); worldsave_aiplayers_free(&P->ap); worldsave_timerops_free(&P->to);
        worldsave_blk4_free(&P->b4); worldsave_pendops_free(&P->po); worldsave_ships_free(&P->sh); worldsave_free(&P->ws);
    }
    free(P);
    free(buf);
    free(rawkeep);
    return 1;
}

/* the .pst: the logbook object at 0x6dfc90 from the reader's image; the file may carry one byte of slack past the
 * stream (retail compresses sizer-many bytes and its sizer counts the third list one byte large) */
static void roundtrip_pst(const char *dir, const char *name)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.pst", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END); long rl = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *raw = malloc((size_t)rl);
    size_t got = fread(raw, 1, (size_t)rl, f);
    fclose(f);
    uint8_t *buf; size_t len;
    if (got != (size_t)rl || !savegame_decompress(raw, (size_t)rl, &buf, &len)) { free(raw); EXPECT(0, "%s.pst: decompress", name); return; }
    uint8_t *rawkeep = raw;
    size_t rawlen = (size_t)rl;
    ws_pst_t ps;
    const uint8_t *ce;
    int ok = worldsave_pst_read(&ps, buf, buf + len, &ce);
    EXPECT(ok, "%s.pst: read", name);
    if (ok && ps.ver != 0xb) { worldsave_pst_free(&ps); free(buf); free(rawkeep); return; }
    if (ok) {
        arena_t *A = arena_new();
        uint32_t o = WW_PST;
        memcpy(a_mem(A, o), ps.hdr, 12);
        for (int l = 0; l < 4; l++) {
            uint32_t prev = o + 0xc + 4 * l;
            w32(A, prev, 0);
            if (!ps.list_present[l]) continue;
            for (unsigned s = 0; s < ps.seg_count[l]; s++) {
                uint32_t na = a_alloc(A, 12);
                w32(A, na, ps.lists[l][s].count);
                w32(A, na + 4, a_dup(A, ps.lists[l][s].recs, 516u * ps.lists[l][s].count));
                w32(A, prev, na); prev = na + 8;
            }
        }
        uint32_t prev = o + 0x1c;
        for (unsigned i = 0; i < ws_pst_count(&ps); i++) {
            const ws_pstrec_t *r = &ps.recs[i];
            uint32_t ra = a_dup(A, r->raw, 0x2310), xp = ra + 0x2308;
            w32(A, xp, 0); w32(A, ra + 0x230c, 0);
            for (unsigned k = 0; k < ws_u16(r->raw, 6); k++) {
                uint32_t xa = a_alloc(A, 0x70);
                memcpy(a_mem(A, xa), r->extras[k], 0x6c);
                w32(A, xp, xa); xp = xa + 0x6c;
            }
            w32(A, prev, ra); prev = ra + 0x230c;
        }
        ww_env_t en = env_of(A);
        uint32_t sz = ww_pst_size(&en, o);
        uint8_t *out = calloc(1, (size_t)sz + 64);
        uint32_t on = (uint32_t)(ww_pst(&en, o, out) - out);
        EXPECT(on == sz || on + 1 == sz, "%s.pst: written 0x%x, sizer 0x%x", name, on, sz);
        EXPECT(len == sz, "%s.pst: the file 0x%zx = the sizer 0x%x", name, len, sz);
        EXPECT(on <= len && !memcmp(out, buf, on), "%s.pst: written bytes differ from the file", name);
        if (on <= len && len <= (size_t)sz && !memcmp(out, buf, on)) {
            /* the whole file: retail packs sizer-many bytes, the slack byte past the stream is its uninitialized
             * malloc byte (taken from the file here) */
            memcpy(out + on, buf + on, len - on);
            uint8_t *pk = malloc(len + 4);
            size_t pl = savegame_compress(out, len, pk);
            EXPECT(pl == rawlen && !memcmp(pk, rawkeep, pl), "%s.pst: the port's file differs from retail's", name);
            g_pst_files_equal += pl == rawlen && !memcmp(pk, rawkeep, pl);
            free(pk);
        }
        EXPECT(!A->bad, "%s.pst: arena misses %d", name, A->bad);
        free(out);
        arena_free(A);
        worldsave_pst_free(&ps);
    }
    free(buf);
    free(rawkeep);
}

static void test_roundtrip(void)
{
    const char *root = getenv("OPENMARE_ROOT");
    char def[600];
    snprintf(def, sizeof def, "%s/tests/fixtures/savegame/ww", root ? root : "..");
    const char *dir = getenv("OPENMARE_WW_SAVES") ? getenv("OPENMARE_WW_SAVES") : def;
    DIR *dp = opendir(dir);
    int n = 0;
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp))) {
            size_t l = strlen(de->d_name);
            if (l < 5 || strcmp(de->d_name + l - 4, ".pat")) continue;
            char nm[512];
            snprintf(nm, sizeof nm, "%.*s", (int)(l - 4), de->d_name);
            n += roundtrip_one(dir, nm);
            roundtrip_pst(dir, nm);
        }
        closedir(dp);
    }
    if (n) printf("  whole files written by the port equal to retail's: %d .pat (those with no loader-re-derived byte), %d .pst\n",
                  g_files_equal, g_pst_files_equal);
    if (!n) printf("  (no saves in %s — round trip skipped; `make fixtures` copies some from the scenario corpus)\n", dir);
}

int main(void)
{
    test_synthetic();
    test_roundtrip();
    printf("test_worldwrite: %d/%d checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
