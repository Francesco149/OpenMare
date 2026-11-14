/* rh_wscheck.c — the save LOADER vs retail: compare-after hooks (shadow only) on the `.pat` main-state reader
 * FUN_00549f40, its seven sub-block readers, and the `.pst` reader FUN_0054da60 (src/worldsave.c ports them).
 *
 * Retail deserializes into its singletons as always. When a sub-reader returns, the port's reader parses the
 * SAME stream bytes into its host images and the hook compares
 *   1. the cursor both land on (the block's whole byte walk, every version gate taken), and
 *   2. every record image against retail's live record, byte for byte, except the pointer slots the port keeps
 *      zero (worldsave.h's byte-image convention) — their POINTEES are compared instead: the town buildings /
 *      tile grid / node list, the per-town side lists + AI-trader object, the merchant route arrays, the slot
 *      std::lists, ship routes, fleet maps, pending-op and timer blobs, AI-player tables and units, the .pst
 *      lists and record chain.
 * The port's chain state is carried from block to block as worldstate_from_pat does: the ships reader recounts
 * the port's merchants (merchant+0x47c), the AI-player reader classifies against the port's ships. Each
 * difference is a `ws-diff HOOK what[i]+0xOFF retail .. port ..` line in rhost.log (capped), the first one the
 * hook result. A seam the port documents (worldsave.h "NOT here") is masked only where named below.
 * No replace: the port builds host images, not retail's heap objects (vtables, new[] arrays, the pointer
 * graph), so it cannot stand in for retail's loader.
 *
 * The hooks are stack-TRANSPARENT (THUNK below): retail reads uninitialized stack (quirk #98), so the first
 * version (C wrappers, the port parsing on retail's stack) changed rh-trade-1's and rh-campaign-church's end
 * state while reporting 0 differences. Now retail's stack holds exactly what a pure run leaves there. */
#include "rhost.h"
#include "rh_hooks.h"
#include "worldsave.h"

#define GAME_WORLD 0x6de4a0u
#define SHIPS      0x6dd7a0u
#define TOWNEXT_P  0x6df270u    /* DAT_006df270 -> the per-town 0x1024 side array */
#define BLK4       0x6dd728u
#define PENDOPS    0x6dd730u
#define TIMEROPS   0x6dd73cu
#define AIMGR      0x6e55d0u    /* the Class11 manager (AI players / pirates) */
#define PST        0x6dfc90u    /* the logbook singleton */
#define LOG_MAX    300

#define P32(p) (*(const uint32_t *)(const void *)(p))
#define P16(p) (*(const uint16_t *)(const void *)(p))

/* ---- the diff primitive: byte runs outside the masks, each one a note ---- */
typedef struct { uint16_t off, len; } msk_t;
typedef struct { hook_t *h; long n; unsigned long bytes, walked; char first[220]; } chk_t;

static void note(chk_t *c, const char *fmt, ...)
{
    char b[240];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    c->n++;
    if (!c->first[0]) snprintf(c->first, sizeof c->first, "%s", b);
    if (c->h->logged++ < LOG_MAX) rh_log("ws-diff %s f%u %s\n", c->h->name, g_frame, b);
}
static int masked(unsigned o, const msk_t *m, int nm)
{
    for (int i = 0; i < nm; i++) if (o >= m[i].off && o < (unsigned)m[i].off + m[i].len) return 1;
    return 0;
}
static void hexs(char *o, const uint8_t *b, unsigned n) { for (unsigned i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", b[i]); }
static void diffb(chk_t *c, const char *what, int idx, const void *retail, const void *port, unsigned len, const msk_t *m, int nm)
{
    const uint8_t *r = retail, *p = port;
    c->bytes += len;
    for (unsigned o = 0; o < len; o++) {
        if (r[o] == p[o] || masked(o, m, nm)) continue;
        unsigned e = o + 1;
        while (e < len && e - o < 8 && r[e] != p[e] && !masked(e, m, nm)) e++;
        char hr[17], hp[17];
        hexs(hr, r + o, e - o); hexs(hp, p + o, e - o);
        note(c, "%s[%d]+0x%x retail %s port %s", what, idx, o, hr, hp);
        o = e - 1;
    }
}
/* a retail heap pointer: 0, or inside the deterministic arena */
static const uint8_t *RP(chk_t *c, uint32_t a, const char *what, int idx)
{
    if (!a) return NULL;
    if (!rh_is_det_addr(a)) { note(c, "%s[%d]: retail pointer %08x outside the arena", what, idx, a); return NULL; }
    return (const uint8_t *)(uintptr_t)a;
}
/* retail's pointee vs the port's side copy; a NULL against data is a difference */
static void diffp(chk_t *c, const char *what, int idx, uint32_t rptr, const void *port, unsigned len)
{
    if (!len) return;
    const uint8_t *r = RP(c, rptr, what, idx);
    if (!r || !port) { note(c, "%s[%d]: retail %08x port %s (%u bytes)", what, idx, rptr, port ? "data" : "NULL", len); return; }
    diffb(c, what, idx, r, port, len, NULL, 0);
}
static void cursor(chk_t *c, const uint8_t *cur, const uint8_t *r, int ok, const uint8_t *pc)
{
    c->walked = (unsigned long)(r - cur);
    if (!ok) note(c, "port parse failed (retail walked 0x%x bytes)", (unsigned)(r - cur));
    else if (pc != r) note(c, "cursor: retail +0x%x port +0x%x", (unsigned)(r - cur), (unsigned)(pc - cur));
}
static void done(chk_t *c)
{
    rh_log("ws-check %s f%u: walked 0x%lx stream bytes, compared %lu record bytes, %ld differences\n", c->h->name, g_frame,
           c->walked, c->bytes, c->n);
    if (c->n) rh_hook_diverged(c->h, "%ld differences, first: %s", c->n, c->first);
}
static hook_t *HK(hook_t **cache, const char *name) { if (!*cache) *cache = rh_hook_find(name); return *cache; }
#define HOOK(name) static hook_t *hc_; hook_t *h = HK(&hc_, name); h->calls++; chk_t c = { h, 0, 0, 0, "" }

/* ---- the port's chain state across one FUN_00549f40 call ---- */
static const uint8_t *g_end, *g_gw_at;   /* the decompressed .pat buffer's end; where the GW block must start */
static worldsave_t g_wsv; static int g_have_wsv;
static ws_ships_t g_shv; static int g_have_shv;
static void port_reset(void)
{
    if (g_have_shv) worldsave_ships_free(&g_shv);
    if (g_have_wsv) worldsave_free(&g_wsv);
    g_have_shv = g_have_wsv = 0;
}

/* ---- stack-transparent call thunks ----
 * The call site reaches THUNK's entry, which saves the return address, ecx and two argument dwords in the
 * hook's slot, runs the pre-check on the SYSTEM stack (rh_scrub.c's region, below its live top), plants the
 * post label as the return address and JUMPS to retail at the caller's ESP: retail's frame lands exactly where
 * a pure run puts it. On retail's `retn N` the post label stores eax, puts the original return address back
 * in its stack slot, runs the post-check on the system stack and jumps to the caller with retail's eax. ecx /
 * edx are clobbered as any call may; ebx / esi / edi / ebp survive (cdecl). DISP = 4 + the bytes retail pops. */
typedef struct { uint32_t va, ret, ecx, a0, a1, eax, esp, pad; } ts_t;   /* 32 bytes: the asm's offsets */
enum { T_PAT, T_GW, T_SHIPS, T_PENDOPS, T_BLK4, T_TIMEROPS, T_AIP, T_NAMES, T_PST, T_N };
ts_t rh_wsc_ts[T_N] = { { 0x549f40u }, { 0x52fb60u }, { 0x504230u }, { 0x4d6350u }, { 0x4d4bc0u },
                        { 0x4d81e0u }, { 0x611ae0u }, { 0x511e30u }, { 0x54da60u } };
void rh_wsc_pre(ts_t *t);
void rh_wsc_post(ts_t *t);
#define TS(I, OFF) "_rh_wsc_ts+(" #I "*32+" #OFF ")"
#define ON_SYS_STACK(I, FN) "  movl _rh_scrub_systop_p, %eax\n  movl (%eax), %esp\n  subl $64, %esp\n" \
    "  pushl $" TS(I, 0) "\n  call _" #FN "\n"
#define THUNK(NAME, I, DISP) __asm__(".text\n.globl _" #NAME "\n_" #NAME ":\n" \
    "  movl %ecx, " TS(I, 8) "\n" \
    "  movl (%esp), %eax\n  movl %eax, " TS(I, 4) "\n" \
    "  movl 4(%esp), %eax\n  movl %eax, " TS(I, 12) "\n" \
    "  movl 8(%esp), %eax\n  movl %eax, " TS(I, 16) "\n" \
    "  movl %esp, " TS(I, 24) "\n" ON_SYS_STACK(I, rh_wsc_pre) \
    "  movl " TS(I, 24) ", %esp\n  movl " TS(I, 8) ", %ecx\n" \
    "  movl $_" #NAME "_post, (%esp)\n  jmp *" TS(I, 0) "\n" \
    "_" #NAME "_post:\n" \
    "  movl %eax, " TS(I, 20) "\n" \
    "  movl " TS(I, 4) ", %eax\n  movl %eax, -" #DISP "(%esp)\n" \
    "  movl %esp, " TS(I, 24) "\n" ON_SYS_STACK(I, rh_wsc_post) \
    "  movl " TS(I, 24) ", %esp\n  movl " TS(I, 20) ", %eax\n" \
    "  jmp *" TS(I, 4) "\n");
THUNK(rh_ws_pat, 0, 12)
THUNK(rh_ws_gw, 1, 12)
THUNK(rh_ws_ships, 2, 8)
THUNK(rh_ws_pendops, 3, 8)
THUNK(rh_ws_blk4, 4, 8)
THUNK(rh_ws_timerops, 5, 12)
THUNK(rh_ws_aiplayers, 6, 12)
THUNK(rh_ws_names, 7, 12)
THUNK(rh_ws_pst, 8, 8)
#define CUR(t) ((const uint8_t *)(uintptr_t)(t)->a0)
#define RET(t) ((const uint8_t *)(uintptr_t)(t)->eax)

/* ---- FUN_00549f40: the buffer bounds + the global-state header ladder (where the GW block starts) ---- */
static void pre_pat(const ts_t *t)
{
    static hook_t *hc_; hook_t *h = HK(&hc_, "ws_pat");
    h->calls++;
    const uint8_t *src = CUR(t);
    uint32_t sz = rh_arena_size(src);
    unsigned ver = src[2] | src[3] << 8;
    port_reset();
    g_end = sz ? src + sz : NULL;
    g_gw_at = src + 4 + (ver < 0x76 ? 0x28u : ver < 0x7a ? 0x3cu : 0x4cu) + 8 + (ver < 0x5f ? 0 : 4) + 4;
    if (!sz) { h->skipped++; rh_log("ws_pat f%u: buffer %p not an arena block — sub-block checks skipped\n", g_frame, (const void *)src); }
}
static void post_pat(const ts_t *t)
{
    (void)t;
    static hook_t *hc_; hook_t *h = HK(&hc_, "ws_pat");
    chk_t c = { h, 0, 0, 0, "" };
    port_reset();
    g_end = g_gw_at = NULL;
    done(&c);
}

/* ---- FUN_0052fb60: GAME_WORLD — header image, towns, the distance matrix, townext, gw70, offices,
 * merchants, the +0xe8 blob blocks, the 16 slot lists, the +0xe4 node list ---- */
static void cmp_merchants(chk_t *c, const worldsave_t *w)
{
    unsigned n = ws_merchant_count(w);
    const uint8_t *arr = RP(c, G32(GAME_WORLD + 0x78), "merchants", 0);
    if (!n) return;
    if (!arr) { note(c, "merchants: retail array NULL (%u)", n); return; }
    /* +0xe4/+0xe8: the two name-pool pointers (the ctor's defaults now; the names block re-derives them,
     * FUN_004f6450 / FUN_004f6420 — a port seam); +0x624: the 10 route-array pointers */
    static const msk_t M[] = { { 0xe4, 8 }, { 0x624, 0x28 } };
    for (unsigned i = 0; i < n; i++) {
        const uint8_t *r = arr + i * WS_MERCHANT_STRIDE;
        diffb(c, "merchant", i, r, w->merchants[i].raw, WS_MERCHANT_STRIDE, M, 2);
        for (int k = 0; k < 10; k++) {
            unsigned len = (ws_u16(w->merchants[i].raw, 0x60c + k * 2) & 0x7fffu) * 2u;
            diffp(c, "merchant.route", (int)i * 10 + k, P32(r + 0x624 + k * 4), w->merchants[i].route[k], len);
        }
    }
}
static void cmp_towns(chk_t *c, const worldsave_t *w)
{
    unsigned n = ws_town_count(w);
    const uint8_t *arr = RP(c, G32(GAME_WORLD + 0x68), "towns", 0);
    if (!n) return;
    if (!arr) { note(c, "towns: retail array NULL (%u)", n); return; }
    static const msk_t M[] = { { 0x75c, 4 }, { 0x80c, 4 }, { 0x9b4, 4 } };   /* buildings / tile grid / node list */
    static const msk_t NM[] = { { 0, 4 } };                                   /* node+0x0 next */
    for (unsigned i = 0; i < n; i++) {
        const ws_town_t *t = &w->towns[i];
        const uint8_t *r = arr + i * WS_TOWN_STRIDE;
        diffb(c, "town", i, r, t->raw, WS_TOWN_STRIDE, M, 3);
        diffp(c, "town.bld", i, P32(r + 0x75c), t->bld, ws_u16(t->raw, 0x776) * (unsigned)WS_BLD_ENTRY);
        diffp(c, "town.grid", i, P32(r + 0x80c), t->grid, (unsigned)(ws_i32(t->raw, 0x7a8) * ws_i32(t->raw, 0x7ac)));
        /* retail pushes each loaded node on the head: runtime order = reverse file order */
        const uint8_t *nd = RP(c, P32(r + 0x9b4), "town.nodes", i);
        unsigned k = t->node_count;
        for (; nd && k; nd = RP(c, P32(nd), "town.nodes", i)) {
            const ws_townnode_t *p = &t->nodes[--k];
            uint8_t pi[0x14] = { 0 };
            memcpy(pi + 4, &p->f04, 4); memcpy(pi + 8, &p->f08, 4); memcpy(pi + 0xc, &p->be0c, 2); memcpy(pi + 0xe, &p->be0e, 2);
            pi[0x10] = p->b10; pi[0x11] = p->b11; memcpy(pi + 0x12, &p->be12, 2);
            diffb(c, "town.node", (int)(i << 8 | k), nd, pi, 0x14, NM, 1);
        }
        if (nd || k) note(c, "town.nodes[%u]: list lengths differ (port %u, %s left over)", i, t->node_count, nd ? "retail" : "port");
    }
}
static void cmp_townext(chk_t *c, const worldsave_t *w)
{
    unsigned n = ws_town_count(w);
    const uint8_t *arr = RP(c, G32(TOWNEXT_P), "townext", 0);
    if (!n) return;
    if (!arr) { note(c, "townext: retail array NULL (%u)", n); return; }
    static const msk_t M[] = { { 0x8, 4 }, { 0x101c, 4 }, { 0x1020, 4 } };  /* AI-trader object / list 1 / list 2 */
    for (unsigned i = 0; i < n; i++) {
        const ws_townext_t *x = &w->townext[i];
        const uint8_t *r = arr + i * WS_TOWNEXT_STRIDE;
        diffb(c, "townext", i, r, x->raw, WS_TOWNEXT_STRIDE, M, 3);
        uint32_t ai = P32(r + 0x8);
        if (!ai != !x->ai_present) note(c, "townext[%u].ai: retail %08x port %s", i, ai, x->ai_present ? "present" : "absent");
        else if (ai && RP(c, ai, "townext.ai", i)) {
            /* +0x250 = the near list (FUN_0062b2b0): pointer masked, entries compared without the f32 frame clock */
            static const msk_t AM[] = { { 0x250, 4 } };
            const uint8_t *ra = (const uint8_t *)(uintptr_t)ai;
            diffb(c, "townext.ai", i, ra, x->ai, WS_MERCHANT_STRIDE, AM, 1);
            unsigned nn = ws_u16(x->ai, 0x242);
            const uint8_t *nl = nn ? RP(c, P32(ra + 0x250), "townext.ai.near", i) : NULL;
            static const msk_t NM[] = { { 4, 4 } };
            for (unsigned k2 = 0; nl && k2 < nn; k2++) diffb(c, "townext.ai.near", (int)(i << 8 | k2), nl + k2 * 12, x->ai_near[k2], 12, NM, 1);
        }
        /* the two chains, appended at the tail (file order): {8-B payload, next +0x8} / {0x10-B payload, next +0x10} */
        const uint8_t *nd = RP(c, P32(r + 0x101c), "townext.list1", i);
        unsigned k = 0;
        for (; nd && k < x->list1_count; k++, nd = RP(c, P32(nd + 8), "townext.list1", i)) diffb(c, "townext.list1", (int)(i << 8 | k), nd, x->list1[k], 8, NULL, 0);
        if (nd || k != x->list1_count) note(c, "townext[%u].list1: lengths differ (port %u)", i, x->list1_count);
        nd = RP(c, P32(r + 0x1020), "townext.list2", i);
        for (k = 0; nd && k < x->list2_count; k++, nd = RP(c, P32(nd + 0x10), "townext.list2", i)) diffb(c, "townext.list2", (int)(i << 8 | k), nd, x->list2[k], 0x10, NULL, 0);
        if (nd || k != x->list2_count) note(c, "townext[%u].list2: lengths differ (port %u)", i, x->list2_count);
    }
}
static void cmp_gw(chk_t *c, const worldsave_t *w, unsigned ver)
{
    const uint8_t *G = (const uint8_t *)(uintptr_t)GAME_WORLD;
    msk_t M[4 + 16] = { { 0x68, 0x14 },   /* towns / distance matrix / gw70 / offices / merchants pointers */
                        { 0x88, 1 },      /* the ctor's 0xff (FUN_0052f550): neither the reset FUN_00530230 nor the walk writes it */
                        { 0xe4, 4 },      /* the node-list head */
                        { 0xaf0, 0x20 } };/* the 8 blob-block pointers */
    int nm = 4, nslots = ver < 0x76 ? 16 : 15;
    /* each slot's std::list (allocator byte, sentinel, size; compared below) — all 16 exist, ver >= 0x76 loads 15 */
    for (int k = 0; k < 16; k++) M[nm++] = (msk_t){ (uint16_t)(0xb10 + k * 0x2c + 0x20), 0xc };
    diffb(c, "gw", 0, G, w->gw, WS_GW_IMAGE, M, nm);
    unsigned n = ws_town_count(w);
    cmp_towns(c, w);
    diffp(c, "town_dist", 0, G32(GAME_WORLD + 0x6c), w->town_dist, n * n);
    cmp_townext(c, w);
    unsigned n70 = ws_u16(w->gw, 0x06), no = ws_office_capacity(w);
    diffp(c, "gw70", 0, G32(GAME_WORLD + 0x70), w->gw70, n70 * 0x14u);
    const uint8_t *off = RP(c, G32(GAME_WORLD + 0x74), "offices", 0);
    if (no && !off) note(c, "offices: retail array NULL (%u)", no);
    for (unsigned i = 0; off && i < no; i++) diffb(c, "office", i, off + i * WS_OFFICE_STRIDE, w->offices[i], WS_OFFICE_STRIDE, NULL, 0);
    cmp_merchants(c, w);
    for (int i = 0; i < 8; i++)
        if (w->gw[0xae8 + i] != 0xff) diffp(c, "blk28", i, G32(GAME_WORLD + 0xaf0 + i * 4), w->blk28[i], 0x28);
    for (int k = 0; k < nslots; k++) {
        const uint8_t *s = G + 0xb10 + k * 0x2c;
        unsigned cnt = ws_u16(w->gw, 0xb10 + k * 0x2c + 0x1c);
        if (P32(s + 0x28) != cnt) note(c, "slot16[%d]: retail list size %u port %u", k, P32(s + 0x28), cnt);
        const uint8_t *head = RP(c, P32(s + 0x24), "slot16", k), *nd = head ? RP(c, P32(head), "slot16", k) : NULL;
        for (unsigned j = 0; nd && nd != head && j < cnt; j++, nd = RP(c, P32(nd), "slot16", k))
            diffb(c, "slot16.entry", k << 8 | (int)j, nd + 8, w->slot16[k][j], 0x10, NULL, 0);
    }
    /* the +0xe4 list: node {next, +0x4, +0x8, +0xc..+0xf, +0x10} (FUN_00533da0 recursion: file order) */
    const uint8_t *nd = RP(c, G32(GAME_WORLD + 0xe4), "enodes", 0);
    static const msk_t NM[] = { { 0, 4 } };
    unsigned k = 0;
    for (; nd && k < w->enode_count; k++, nd = RP(c, P32(nd), "enodes", 0)) {
        const ws_gwnode_t *p = &w->enodes[k];
        uint8_t pi[0x14] = { 0 };
        memcpy(pi + 4, &p->f04, 4); memcpy(pi + 8, &p->f08, 4); memcpy(pi + 0xc, p->b0c, 4); memcpy(pi + 0x10, &p->f10, 4);
        diffb(c, "enode", (int)k, nd, pi, 0x14, NM, 1);
    }
    if (nd || k != w->enode_count) note(c, "enodes: lengths differ (port %u)", w->enode_count);
}
static void post_gw(const ts_t *t)
{
    HOOK("ws_gw");
    const uint8_t *cur = CUR(t), *r = RET(t);
    int ver = (int)t->a1;
    if (!g_end) { h->skipped++; return; }
    if (cur != g_gw_at) note(&c, "header ladder: retail starts the block at %p, the port at %p", (const void *)cur, (const void *)g_gw_at);
    const uint8_t *pc = NULL;
    int ok = worldsave_gw_read(&g_wsv, cur, g_end, (unsigned)ver, &pc);
    g_have_wsv = ok;
    cursor(&c, cur, r, ok, pc);
    if (ok) cmp_gw(&c, &g_wsv, (unsigned)ver);
    done(&c);
}

/* ---- FUN_00504230: the SHIPS container — header image, side records, ships (+ routes), convoys, fleets;
 * then the merchants again (the ship-count recount, merchant+0x47c) ---- */
static void cmp_ships(chk_t *c, const ws_ships_t *s)
{
    const uint8_t *C = (const uint8_t *)(uintptr_t)SHIPS;
    static const msk_t CM[] = { { 0x0, 0x20 } };           /* side records / ships / convoys / 5 fleet pointers */
    diffb(c, "ships.img", 0, C, s->img, WS_SHIPS_IMAGE, CM, 1);
    unsigned nside = ws_u16(s->img, 0xf2), ns = ws_u16(s->img, 0xf4), nc = ws_u16(s->img, 0xf6);
    diffp(c, "siderecs", 0, P32(C + 0x0), s->siderecs, nside * (unsigned)WS_SIDEREC_STRIDE);
    const uint8_t *sa = RP(c, P32(C + 0x4), "ships", 0);
    if (ns && !sa) note(c, "ships: retail array NULL (%u)", ns);
    for (unsigned i = 0; sa && i < ns; i++) {
        const ws_ship_t *sp = &s->ships[i];
        const uint8_t *r = sa + i * WS_SHIP_STRIDE;
        /* +0x24 the route pointer; a shared route (needs_free 0 in the save) is re-solved by retail from the nav
         * mesh (FUN_00445010, a port seam), which also stores its result in +0x36 */
        msk_t M[2] = { { 0x24, 4 }, { 0x36, 1 } };
        diffb(c, "ship", i, r, sp->raw, WS_SHIP_STRIDE, M, sp->route_shared ? 2 : 1);
        if (sp->route_len) {
            const uint8_t *rt = RP(c, P32(r + 0x24), "ship.route", i);
            if (!rt) note(c, "ship[%u].route: retail none, port %u points", i, sp->route_len);
            else {
                if (P32(rt + 4) != sp->route_len) note(c, "ship[%u].route: retail %u points port %u", i, P32(rt + 4), sp->route_len);
                else diffp(c, "ship.route", i, P32(rt), sp->route, sp->route_len * 4u);
            }
        } else if (!sp->route_shared) {
            const uint8_t *rt = RP(c, P32(r + 0x24), "ship.route", i);
            if (rt && P32(rt + 4)) note(c, "ship[%u].route: retail %u points, port none", i, P32(rt + 4));
        }
    }
    diffp(c, "convoys", 0, P32(C + 0x8), s->convoys, nc * (unsigned)WS_CONVOY_STRIDE);
    /* a fleet controller: +0x0 the 0x6c map object, +0x4 the entries, the head fields +0x8..+0x17 */
    static const msk_t FM[] = { { 0, 8 } }, MM[] = { { 0x68, 4 } };   /* map object: +0x68 the tile grid */
    for (int k = 0; k < 5; k++) {
        const ws_fleet_t *f = &s->fleets[k];
        const uint8_t *fp = RP(c, P32(C + 0xc + k * 4), "fleet", k);
        if (!fp != !f->present) { note(c, "fleet[%d]: retail %p port %s", k, (const void *)fp, f->present ? "present" : "absent"); continue; }
        if (!fp) continue;
        diffb(c, "fleet", k, fp, f->head, 0x18, FM, 1);
        const uint8_t *mp = RP(c, P32(fp), "fleet.map", k);
        int pm = f->map_grid != NULL || memcmp(f->map, (uint8_t[0x6c]){ 0 }, 0x6c);
        if (!mp != !pm) note(c, "fleet[%d].map: retail %p port %s", k, (const void *)mp, pm ? "present" : "absent");
        else if (mp) {
            diffb(c, "fleet.map", k, mp, f->map, 0x6c, MM, 1);
            diffp(c, "fleet.grid", k, P32(mp + 0x68), f->map_grid, (unsigned)(ws_i32(f->map, 0x4) * ws_i32(f->map, 0x8)));
        }
        diffp(c, "fleet.entries", k, P32(fp + 4), f->entries, ws_u16(f->head, 0x8) * 8u);
    }
}
static void post_ships(const ts_t *t)
{
    HOOK("ws_ships");
    const uint8_t *cur = CUR(t), *r = RET(t);
    if (!g_end) { h->skipped++; return; }
    const uint8_t *pc = NULL;
    int ok = worldsave_ships_read(&g_shv, g_have_wsv ? &g_wsv : NULL, cur, g_end, &pc);
    g_have_shv = ok;
    cursor(&c, cur, r, ok, pc);
    if (ok) cmp_ships(&c, &g_shv);
    if (ok && g_have_wsv) cmp_merchants(&c, &g_wsv);
    done(&c);
}

/* ---- FUN_004d6350: pending operations — {0x29,0x47,0x63,0x83}: +0x8 -> a blob sized by +0xc;
 * {0x3c..0x40,0x71}: +0x8 -> a 0x10 head whose first dword sizes the +0xc blob ---- */
static void post_pendops(const ts_t *t)
{
    HOOK("ws_pendops");
    const uint8_t *cur = CUR(t), *r = RET(t);
    if (!g_end) { h->skipped++; return; }
    ws_pendops_t po; const uint8_t *pc = NULL;
    int ok = worldsave_pendops_read(&po, cur, g_end, &pc);
    cursor(&c, cur, r, ok, pc);
    if (ok) {
        static const msk_t IM[] = { { 0, 4 } }, BM[] = { { 8, 4 } }, HM[] = { { 8, 8 } };
        diffb(&c, "pendops.img", 0, (const void *)(uintptr_t)PENDOPS, po.img, 0x10, IM, 1);
        unsigned n = ws_u16(po.img, 0x6);
        const uint8_t *arr = RP(&c, G32(PENDOPS), "pendops", 0);
        if (n && !arr) note(&c, "pendops: retail array NULL (%u)", n);
        for (unsigned i = 0; arr && i < n; i++) {
            const ws_pendop_t *op = &po.ops[i];
            const uint8_t *rr = arr + i * 0x10;
            uint8_t opc = op->raw[4];
            if (opc == 0x29 || opc == 0x47 || opc == 0x63 || opc == 0x83) {
                diffb(&c, "pendop", i, rr, op->raw, 0x10, BM, 1);
                diffp(&c, "pendop.blob", i, P32(rr + 8), op->blob, op->blob_len);
            } else if ((opc >= 0x3c && opc <= 0x40) || opc == 0x71) {
                diffb(&c, "pendop", i, rr, op->raw, 0x10, HM, 1);
                diffp(&c, "pendop.head", i, P32(rr + 8), op->blob, 0x10);
                diffp(&c, "pendop.blob", i, P32(rr + 0xc), op->blob + 0x10, op->blob_len - 0x10);
            } else diffb(&c, "pendop", i, rr, op->raw, 0x10, NULL, 0);
        }
        worldsave_pendops_free(&po);
    }
    done(&c);
}

/* ---- FUN_004d4bc0: block 4 — a u16, a count, +0x4 -> count x 0xdc ---- */
static void post_blk4(const ts_t *t)
{
    HOOK("ws_blk4");
    const uint8_t *cur = CUR(t), *r = RET(t);
    if (!g_end) { h->skipped++; return; }
    ws_blk4_t b; const uint8_t *pc = NULL;
    int ok = worldsave_blk4_read(&b, cur, g_end, &pc);
    cursor(&c, cur, r, ok, pc);
    if (ok) {
        static const msk_t IM[] = { { 4, 4 } };
        diffb(&c, "blk4.img", 0, (const void *)(uintptr_t)BLK4, b.img, 8, IM, 1);
        diffp(&c, "blk4.recs", 0, G32(BLK4 + 4), b.recs, ws_u16(b.img, 0x2) * 0xdcu);
        worldsave_blk4_free(&b);
    }
    done(&c);
}

/* ---- FUN_004d81e0: the timer wheel — +0x0 -> count x 0x18. Opcode 0x1b: +0x8 = FUN_00511690's resolve,
 * +0xc = the waypoint stream expanded to n x 0x10 (both derived: port seams); opcode 0x34 with a chain: +0x8 ->
 * the 8-B node chain (kept in save form by the port) ---- */
static void post_timerops(const ts_t *t)
{
    HOOK("ws_timerops");
    const uint8_t *cur = CUR(t), *r = RET(t);
    if (!g_end) { h->skipped++; return; }
    ws_timerops_t to; const uint8_t *pc = NULL;
    int ok = worldsave_timerops_read(&to, cur, g_end, &pc);
    cursor(&c, cur, r, ok, pc);
    if (ok) {
        static const msk_t IM[] = { { 0, 4 } }, WM[] = { { 8, 8 } }, CM[] = { { 8, 4 } };
        diffb(&c, "timerops.img", 0, (const void *)(uintptr_t)TIMEROPS, to.img, 0x10, IM, 1);
        unsigned n = ws_u16(to.img, 0xc);
        const uint8_t *arr = RP(&c, G32(TIMEROPS), "timerops", 0);
        if (n && !arr) note(&c, "timerops: retail array NULL (%u)", n);
        for (unsigned i = 0; arr && i < n; i++) {
            const uint8_t *pr = to.recs[i].raw;
            int16_t opc = (int16_t)ws_u16(pr, 0x6);
            int chain = opc == 0x34 && to.recs[i].blob;
            diffb(&c, "timerop", i, arr + i * 0x18, pr, 0x18, opc == 0x1b ? WM : CM, opc == 0x1b || chain ? 1 : 0);
        }
        worldsave_timerops_free(&to);
    }
    done(&c);
}

/* the player's node graph (ws_aigraph_t): each array over the high-water mark (the written nodes), every layer
 * table all zero over its capacity */
static void post_aigraph(chk_t *c, unsigned i, const uint8_t *pp, const ws_aiplayer_t *p)
{
    const ws_aigraph_t *g = &p->graph;
    unsigned hw = ws_u16(p->raw, 0x54), cap = ws_u16(p->raw, 0x56), layers = ws_u16(p->raw, 0x5a);
    if (!hw) return;
    diffp(c, "aigraph.type", i, P32(pp + 0x18), g->type, hw);
    diffp(c, "aigraph.owner", i, P32(pp + 0x1c), g->owner, hw * 2);
    diffp(c, "aigraph.freenext", i, P32(pp + 0x24), g->freenext, hw * 2);
    diffp(c, "aigraph.boxa", i, P32(pp + 0x28), g->boxa, hw * 4);
    diffp(c, "aigraph.la1", i, P32(pp + 0x2c), g->la1, hw * 4);
    diffp(c, "aigraph.la2", i, P32(pp + 0x30), g->la2, hw * 4);
    diffp(c, "aigraph.boxb", i, P32(pp + 0x38), g->boxb, hw * 4);
    diffp(c, "aigraph.lb1", i, P32(pp + 0x3c), g->lb1, hw * 4);
    diffp(c, "aigraph.lb2", i, P32(pp + 0x40), g->lb2, hw * 4);
    void *z = calloc(cap ? cap : 1, 4);
    if (!z) return;
    for (unsigned t = 0; t < 3; t++) {
        const uint8_t *tab = RP(c, P32(pp + 0x48 + t * 4), "aigraph.layers", (int)i);
        for (unsigned l = 0; tab && l < layers; l++) diffp(c, "aigraph.layer", (int)(i << 8 | t << 4 | l), P32(tab + l * 4), z, cap * 4);
    }
    free(z);
}

/* ---- FUN_00611ae0: the AI-player manager — its image, each player (vtable +0x0, the unit / +0x8 / +0xc /
 * +0x664 tables), the units ---- */
static void post_aiplayers(const ts_t *t)
{
    HOOK("ws_aiplayers");
    const uint8_t *cur = CUR(t), *r = RET(t);
    int ver = (int)t->a1;
    if (!g_end) { h->skipped++; return; }
    ws_aiplayers_t ap; const uint8_t *pc = NULL;
    int ok = worldsave_aiplayers_read(&ap, g_have_shv ? &g_shv : NULL, cur, g_end, (unsigned)ver, &pc);
    cursor(&c, cur, r, ok, pc);
    if (ok) {
        const uint8_t *M = (const uint8_t *)(uintptr_t)AIMGR;
        /* the 0xff player pointers; the +0xc30 registration table + capacity (compared below); +0xc44 = the
         * runtime clock DAT_006dccf8 (port seam) */
        static const msk_t IM[] = { { 0, 0x3fc }, { 0xc30, 8 }, { 0xc44, 4 } };
        diffb(&c, "aimgr", 0, M, ap.img, sizeof ap.img, IM, 3);
        if (P32(M + 0xc34) != ap.reg_count) note(&c, "aimgr.regs: retail capacity %u port %u", P32(M + 0xc34), ap.reg_count);
        /* player: vtable + table pointers (+0x0..+0xf), the graph's array pointers (+0x18/+0x1c, +0x24..+0x30,
         * +0x38..+0x40, +0x48..+0x50), the routemask / route-table pointers (+0x664 / +0x668), the unit-node
         * tables (+0xa74 / +0xa78); unit: vtable, the owning player (+0x12c) */
        static const msk_t PM[] = { { 0, 0x10 }, { 0x18, 8 }, { 0x24, 0x10 }, { 0x38, 0xc }, { 0x48, 0xc },
                                    { 0x664, 8 }, { 0xa74, 8 } },
                           UM[] = { { 0, 4 }, { 0x12c, 4 } };
        for (unsigned i = 0; i < ws_aip_count(&ap); i++) {
            const ws_aiplayer_t *p = &ap.players[i];
            const uint8_t *pp = RP(&c, P32(M + i * 4), "aiplayer", i);
            if (!pp) { note(&c, "aiplayer[%u]: retail NULL", i); continue; }
            diffb(&c, "aiplayer", i, pp, p->raw, p->is_ai ? WS_AIP_AI : WS_AIP_BASE, PM, 7);
            post_aigraph(&c, i, pp, p);
            unsigned nall = ws_aip_nall(p);
            diffp(&c, "aiplayer.tbl2", i, P32(pp + 8), p->tbl2, nall * 2);
            diffp(&c, "aiplayer.next", i, P32(pp + 0xc), p->next, nall * 2);
            diffp(&c, "aiplayer.routemask", i, P32(pp + 0x664), p->routemask, ws_u16(p->raw, 0xace) * 4u);
            const uint8_t *ut = RP(&c, P32(pp + 4), "aiplayer.units", i);
            for (unsigned u = 0; ut && u < nall; u++) {
                const uint8_t *up = RP(&c, P32(ut + u * 4), "aiunit", (int)(i << 8 | u));
                if (!up != !p->units[u].present) note(&c, "aiunit[%u.%u]: retail %p port %s", i, u, (const void *)up, p->units[u].present ? "present" : "absent");
                else if (up) {
                    diffb(&c, "aiunit", (int)(i << 8 | u), up, p->units[u].raw, WS_AIUNIT, UM, 2);
                    if (P32(up + 0x12c) != P32(M + i * 4)) note(&c, "aiunit[%u.%u]+0x12c: retail %08x, not its player %08x", i, u, P32(up + 0x12c), P32(M + i * 4));
                    const uint8_t *n0 = RP(&c, P32(pp + 0xa74), "aiplayer.unode0", i), *n6 = RP(&c, P32(pp + 0xa78), "aiplayer.unode6", i);
                    if (n0 && ws_u16(n0, u * 2) != p->unode0[u]) note(&c, "aiplayer[%u].unode0[%u]: retail %u port %u", i, u, ws_u16(n0, u * 2), p->unode0[u]);
                    if (n6 && ws_u16(n6, u * 2) != p->unode6[u]) note(&c, "aiplayer[%u].unode6[%u]: retail %u port %u", i, u, ws_u16(n6, u * 2), p->unode6[u]);
                }
            }
        }
        worldsave_aiplayers_free(&ap);
    }
    done(&c);
}

/* ---- FUN_00511e30: the names block — the cursor (the custom-name lists + the extra-names pool walk) ---- */
static void post_names(const ts_t *t)
{
    HOOK("ws_names");
    const uint8_t *cur = CUR(t), *r = RET(t);
    if (!g_end) { h->skipped++; return; }
    ws_names_t nm; const uint8_t *pc = NULL;
    int ok = worldsave_names_read(&nm, cur, g_end, &pc);
    cursor(&c, cur, r, ok, pc);
    if (ok) worldsave_names_free(&nm);
    done(&c);
}

/* ---- FUN_0054da60: the .pst logbook singleton — header +0x0..+0xb, the 4 lists (+0xc.. -> 0xc-B nodes
 * {count, blob, next}), the record chain (+0x1c -> 0x2310 records, next +0x230c; each slot's +0x6c and the
 * record's +0x2308 extras head are pointers) ---- */
static void post_pst(const ts_t *t)
{
    HOOK("ws_pst");
    const uint8_t *src = CUR(t), *r = RET(t);
    uint32_t sz = rh_arena_size(src);
    if (!sz) { h->skipped++; return; }
    ws_pst_t ps; const uint8_t *pc = NULL;
    int ok = worldsave_pst_read(&ps, src, src + sz, &pc);
    cursor(&c, src, r, ok, pc);
    if (ok) {
        const uint8_t *S = (const uint8_t *)(uintptr_t)PST;
        diffb(&c, "pst.hdr", 0, S, ps.hdr, 0xc, NULL, 0);
        for (int l = 0; l < 4; l++) {
            const uint8_t *nd = RP(&c, P32(S + 0xc + l * 4), "pst.list", l);
            if (!nd != !ps.list_present[l]) { note(&c, "pst.list[%d]: retail %p port %s", l, (const void *)nd, ps.list_present[l] ? "present" : "absent"); continue; }
            unsigned k = 0;
            for (; nd && k < ps.seg_count[l]; k++, nd = RP(&c, P32(nd + 8), "pst.list", l)) {
                if (P32(nd) != ps.lists[l][k].count) { note(&c, "pst.list[%d] seg %u: retail %u entries port %u", l, k, P32(nd), ps.lists[l][k].count); continue; }
                diffp(&c, "pst.seg", l << 8 | (int)k, P32(nd + 4), ps.lists[l][k].recs, ps.lists[l][k].count * 0x204u);
            }
            if (nd || k != ps.seg_count[l]) note(&c, "pst.list[%d]: segment counts differ (port %u)", l, ps.seg_count[l]);
        }
        static msk_t RM[0x50 + 1];
        if (!RM[0].len) { for (int k = 0; k < 0x50; k++) RM[k] = (msk_t){ (uint16_t)(8 + k * 0x70 + 0x6c), 4 }; RM[0x50] = (msk_t){ 0x2308, 8 }; }
        const uint8_t *rec = RP(&c, P32(S + 0x1c), "pst.rec", 0);
        unsigned k = 0, n = ws_pst_count(&ps);
        for (; rec && k < n; k++, rec = RP(&c, P32(rec + 0x230c), "pst.rec", (int)k)) diffb(&c, "pst.rec", (int)k, rec, ps.recs[k].raw, 0x2310, RM, 0x51);
        if (ps.ver == 0xb && (rec || k != n)) note(&c, "pst.recs: chain lengths differ (port %u)", n);
        worldsave_pst_free(&ps);
    }
    done(&c);
}

/* ---- the thunks' C side (on the system stack) ---- */
void rh_wsc_pre(ts_t *t) { if (t == &rh_wsc_ts[T_PAT]) pre_pat(t); }
void rh_wsc_post(ts_t *t)
{
    static void (*const POST[T_N])(const ts_t *) = { post_pat, post_gw, post_ships, post_pendops, post_blk4,
                                                    post_timerops, post_aiplayers, post_names, post_pst };
    POST[t - rh_wsc_ts](t);
}
