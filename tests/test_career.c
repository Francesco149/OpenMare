/* test_career.c — the Hanse standing score (FUN_004f73d0) and the held Alderman mission (FUN_004ec694), src/career.c,
 * on a synthetic world. Retail parity is the rhost shadow's job; this pins the shape (terms, flags, the walk). */
#include "career.h"
#include "x87.h"
#include "economy.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define EXPECT(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s — ", #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t towns[3 * GAMEWORLD_TOWN_STRIDE], merchants[2 * GAMEWORLD_MERCHANT_STRIDE], pool[8 * SCHED_REC];
static void wf(uint8_t *p, unsigned o, float v) { memcpy(p + o, &v, 4); }
static void w32(uint8_t *p, unsigned o, uint32_t v) { memcpy(p + o, &v, 4); }
static void w16(uint8_t *p, unsigned o, uint16_t v) { memcpy(p + o, &v, 2); }
static uint32_t rd32t(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16t(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static void rec(unsigned i, uint16_t next, uint16_t type, uint8_t taker) { w16(pool + i * SCHED_REC, 4, next); w16(pool + i * SCHED_REC, 6, type); pool[i * SCHED_REC + 13] = taker; }

static int hd_notices, hd_letters, hd_chron; static uint16_t hd_w[4]; static uint32_t hd_amt[8]; static int hd_nl;
static void hd_notice(void *c, uint8_t m, uint16_t t) { (void)c; (void)m; (void)t; hd_notices++; }
static void hd_letter(void *c, uint16_t t) { (void)c; (void)t; hd_letters++; }
static void hd_chronicle(void *c, uint8_t k, uint8_t t, const uint16_t w[4]) { (void)c; (void)k; (void)t; hd_chron++; memcpy(hd_w, w, 8); }
static void hd_ledger(void *c, uint8_t *t, uint32_t a, uint32_t cat) { (void)c; (void)t; (void)cat; if (hd_nl < 8) hd_amt[hd_nl++] = a; }

static int dt_letter_code, dt_reviews, dt_texts, dt_elected;
static void dt_notice(void *c, uint8_t m, uint16_t t, uint16_t code, uint16_t a) { (void)c; (void)m; (void)t; (void)code; (void)a; }
static void dt_letter(void *c, uint16_t code, uint16_t m, uint16_t t) { (void)c; (void)m; (void)t; dt_letter_code = code; }
static void dt_elected_f(void *c) { (void)c; dt_elected++; }
static void dt_review(void *c, uint8_t m, uint8_t t) { (void)c; (void)m; (void)t; dt_reviews++; }
static void dt_text(void *c, uint8_t *s, uint8_t *k, uint8_t o, uint8_t t) { (void)c; (void)s; (void)k; (void)o; (void)t; dt_texts++; }

/* the Alderman mission seams: counters */
static int am_n[24]; static uint16_t am_lcode, am_lb; static int am_lstr; static uint8_t am_chr[16]; static int32_t am_chr_to;
static uint8_t am_alloc[SCHED_REC];
static int am_valid(void *c, uint16_t i) { (void)c; (void)i; am_n[0]++; return 1; }
static void am_accept(void *c, uint16_t i) { (void)c; (void)i; am_n[1]++; }
static uint8_t *am_al(void *c, uint32_t d) { (void)c; am_n[2]++; memset(am_alloc, 0, sizeof am_alloc); w32(am_alloc, 0, d); return am_alloc; }
static void am_chron(void *c, int32_t to, const uint8_t r[16]) { (void)c; am_n[3]++; am_chr_to = to; memcpy(am_chr, r, 16); }
static void am_note(void *c, uint8_t m, uint16_t t, uint16_t code) { (void)c; (void)m; (void)t; (void)code; am_n[4]++; }
static void am_let(void *c, uint16_t code, uint16_t a, uint16_t b, int st) { (void)c; (void)a; am_n[5]++; am_lcode = code; am_lb = b; am_lstr = st; }
static void am_ref(void *c) { (void)c; am_n[6]++; }
static void am_redraw(void *c) { (void)c; am_n[7]++; }
static void am_barn(void *c, uint8_t *t) { (void)c; (void)t; am_n[8]++; }
static void am_topup(void *c, uint8_t *f, uint16_t s) { (void)c; (void)f; (void)s; am_n[9]++; }
static int am_cready(void *c, uint16_t v) { (void)c; (void)v; return 1; }
static int am_sready(void *c, uint16_t v) { (void)c; (void)v; return 1; }
static void am_unlink(void *c, uint16_t v) { (void)c; (void)v; am_n[10]++; }
static uint16_t am_wrap(void *c, uint16_t v) { (void)c; (void)v; am_n[11]++; return 0; }
static void am_target(void *c, uint16_t v, uint8_t s) { (void)c; (void)v; (void)s; am_n[12]++; }
static int am_fready(void *c, uint8_t *f) { (void)c; (void)f; return 0; }
static uint8_t am_bfind(void *c, uint8_t s, uint8_t o) { (void)c; (void)s; (void)o; return 0xff; }
static void am_bjoin(void *c, uint8_t b, uint16_t l) { (void)c; (void)b; (void)l; am_n[13]++; }
static void am_deploy(void *c, uint8_t *f) { (void)c; (void)f; am_n[14]++; }
static uint8_t am_bnew(void *c) { (void)c; am_n[15]++; return 0; }
static uint8_t ac_arg[16];
static void ac_found(void *c, uint8_t a[16]) { (void)c; memcpy(ac_arg, a, 16); }
static void am_bstart(void *c, uint8_t b, uint16_t l, uint8_t s) { (void)c; (void)b; (void)l; (void)s; am_n[16]++; }

static int hf_n[12]; static uint32_t hf_op[5]; static uint8_t hf_chr[16]; static int32_t hf_chr_to; static int hf_fit = 1;
static int16_t hf_sx, hf_sy; static uint32_t hf_sdest;
static void hf_chron(void *c, int32_t to, const uint8_t r[16]) { (void)c; hf_n[0]++; hf_chr_to = to; memcpy(hf_chr, r, 16); }
static void hf_note(void *c, uint16_t m, int32_t f, uint8_t t) { (void)c; (void)m; (void)f; (void)t; hf_n[1]++; }
static void hf_let(void *c, uint8_t t) { (void)c; (void)t; hf_n[2]++; }
static uint16_t hf_build(void *c, uint8_t t, uint16_t i, int nb, int pf) { (void)c; (void)t; (void)i; (void)nb; (void)pf; hf_n[3]++; return 1; }
static int hf_fitf(void *c, uint16_t s) { (void)c; (void)s; return hf_fit; }
static void hf_opf(void *c, const uint32_t op[5]) { (void)c; hf_n[4]++; memcpy(hf_op, op, sizeof hf_op); }
static void hf_sail(void *c, uint16_t s, uint32_t d, int16_t x, int16_t y, uint16_t l) { (void)c; (void)s; (void)l; hf_n[5]++; hf_sdest = d; hf_sx = x; hf_sy = y; }
static void hf_splice(void *c, uint16_t s, uint16_t a) { (void)c; (void)s; (void)a; hf_n[6]++; }
static uint32_t hf_rnew(void *c) { (void)c; hf_n[7]++; return 0x1234; }
static void hf_rsend(void *c, uint32_t o, uint8_t m, uint8_t a, uint8_t b, uint8_t d) { (void)c; (void)o; (void)m; (void)a; (void)b; (void)d; hf_n[8]++; }
static void hf_rfree(void *c, uint32_t o) { (void)c; (void)o; hf_n[9]++; }

static int te_n[4]; static uint8_t te_chr[16]; static int32_t te_to; static uint16_t te_arg; static uint8_t te_alloc[SCHED_REC];
static void te_chron(void *c, int32_t to, const uint8_t r[16]) { (void)c; te_n[0]++; te_to = to; memcpy(te_chr, r, 16); }
static void te_note(void *c, uint8_t m, uint16_t t, uint16_t code, uint16_t a) { (void)c; (void)m; (void)t; (void)code; te_n[1]++; te_arg = a; }
static void te_where(void *c, uint8_t *f, uint8_t *a, uint8_t *b) { (void)c; (void)f; te_n[2]++; *a = 1; *b = 0x77; }
static uint8_t *te_al(void *c, uint32_t d) { (void)c; te_n[3]++; memset(te_alloc, 0, sizeof te_alloc); w32(te_alloc, 0, d); return te_alloc; }

static int xt_n[3]; static uint32_t xt_led; static uint8_t xt_chr[16]; static int32_t xt_to; static uint8_t xt_al[4][SCHED_REC]; static int xt_nal;
static void xt_chron(void *c, int32_t to, const uint8_t r[16]) { (void)c; xt_n[0]++; xt_to = to; memcpy(xt_chr, r, 16); }
static void xt_ledger(void *c, uint8_t *t, uint32_t a, uint32_t cat) { (void)c; (void)t; xt_n[1]++; xt_led = a + cat; }
static uint8_t *xt_alloc(void *c, uint32_t d) { (void)c; uint8_t *p = xt_al[xt_nal++ & 3]; memset(p, 0, SCHED_REC); w32(p, 0, d); return p; }

static int tr_n[4]; static uint8_t tr_chr[16]; static int32_t tr_rv; static uint8_t *tr_off;
static void tr_chron(void *c, int32_t to, const uint8_t r[16]) { (void)c; (void)to; tr_n[0]++; memcpy(tr_chr, r, 16); }
static void tr_note(void *c, uint8_t m, int32_t f, uint16_t t, uint16_t code, uint16_t a) { (void)c; (void)m; (void)f; (void)t; (void)code; (void)a; tr_n[1]++; }
static void tr_op(void *c, const uint32_t op[5]) { (void)c; (void)op; tr_n[2]++; }
static int32_t tr_rand(void *c) { (void)c; return tr_rv; }
static uint8_t *tr_office(void *c, uint16_t m, uint16_t t) { (void)c; (void)m; (void)t; tr_n[3]++; return tr_off; }

static int db_n[4]; static uint8_t db_chr[16]; static int32_t db_to; static uint8_t *db_off; static int32_t db_flag;
static void db_chron(void *c, int32_t to, const uint8_t r[16]) { (void)c; db_n[0]++; db_to = to; memcpy(db_chr, r, 16); }
static void db_note(void *c, uint8_t m, int32_t f, uint16_t t, uint16_t code, uint16_t a) { (void)c; (void)m; (void)t; (void)code; (void)a; db_n[1]++; db_flag = f; }
static uint8_t *db_office(void *c, uint16_t m, uint16_t t) { (void)c; (void)m; (void)t; return db_off; }
static int32_t db_price(void *c, uint32_t g, uint32_t t, int32_t a) { (void)c; (void)g; (void)t; return a * 10; }
static void db_seized(void *c, uint8_t *s) { (void)c; (void)s; db_n[2]++; }

static int32_t im_r[2]; static int im_ri, im_ops;
static int32_t im_rand(void *c) { (void)c; return im_r[im_ri++ & 1]; }
static void im_op(void *c, const uint32_t op[5]) { (void)c; (void)op; im_ops++; }

static int sm_n[4]; static int sm_try_ok;
static void sm_elect(void *c, uint8_t *t) { (void)c; (void)t; sm_n[0]++; }
static void sm_prep(void *c, uint8_t *m) { (void)c; (void)m; sm_n[1]++; }
static int32_t sm_think(void *c, uint8_t *m, uint16_t d, uint16_t i) { (void)c; (void)m; (void)d; (void)i; sm_n[2]++; return 0x300; }
static int sm_try(void *c, uint8_t *t, uint8_t m, uint8_t a) { (void)c; (void)t; (void)m; (void)a; sm_n[3]++; return sm_try_ok; }
static int32_t sm_rand(void *c) { (void)c; return 0x1235; }

static uint32_t w10_calls[16]; static int w10_n, w10_child_ok, w10_children;
static void w10_call(void *c, uint32_t va, uint32_t a) { (void)c; (void)a; if (w10_n < 16) w10_calls[w10_n++] = va; }
static int w10_child(void *c, uint8_t *m, uint8_t i) { (void)c; (void)m; (void)i; w10_children++; return w10_child_ok; }
static int32_t w10_rand(void *c) { (void)c; return 5; }

static int fe_n[4]; static uint16_t fe_eaten; static uint32_t fe_gain; static uint8_t *fe_off;
static uint8_t *fe_office(void *c, uint16_t m, uint16_t t) { (void)c; (void)m; (void)t; return fe_off; }
static int16_t fe_rep(void *c, uint8_t *m, uint32_t t) { (void)c; (void)m; (void)t; return 3; }
static void fe_eat(void *c, uint8_t *o, uint16_t a) { (void)c; (void)o; fe_eaten = a; fe_n[0]++; }
static void fe_gain_f(void *c, uint8_t *m, uint32_t t, uint32_t n) { (void)c; (void)m; (void)t; fe_gain = n; fe_n[1]++; }
static void fe_letter(void *c, uint16_t t, uint16_t m) { (void)c; (void)t; (void)m; fe_n[2]++; }

static int ag_n[3]; static int ag_found;
static void ag_rm(void *c, uint32_t m, uint32_t e) { (void)c; (void)m; (void)e; ag_n[0]++; }
static int ag_find(void *c, uint32_t k, uint32_t a, uint32_t b) { (void)c; (void)k; (void)a; (void)b; return ag_found; }
static void ag_drop(void *c, uint32_t k, uint32_t a, uint32_t b) { (void)c; (void)k; (void)a; (void)b; ag_n[2]++; }

static uint32_t d13_calls[8]; static int d13_n;
static void d13_call(void *c, uint32_t va) { (void)c; if (d13_n < 8) d13_calls[d13_n++] = va; }

static int ps_spawn_kind = -1, ps_spawns; static uint16_t ps_a = 99, ps_b = 99;
static uint16_t ps_capa(void *c, uint8_t *t, int16_t n) { (void)c; (void)t; (void)n; return ps_a; }
static uint16_t ps_capb(void *c, uint8_t *t) { (void)c; (void)t; return ps_b; }
static void ps_spawn(void *c, uint8_t *t, int k) { (void)c; (void)t; ps_spawn_kind = k; ps_spawns++; }

static int af_town, af_calls, af_ops; static uint32_t af_op[5];
static int af_pick(void *c, uint8_t *town, uint8_t kind, uint32_t m)
{ (void)c; (void)town; (void)kind; (void)m; return ++af_calls == af_town; }
static void af_submit(void *c, const uint32_t op[5]) { (void)c; memcpy(af_op, op, sizeof af_op); af_ops++; }

static uint32_t ao_m, ao_t;
static void ao_found(void *c, uint16_t m, uint16_t t) { (void)c; ao_m = m; ao_t = t; }

static int lo_n, lo_r; static uint32_t lo_ops[8][5];
static int32_t lo_rand(void *c) { (void)c; return ++lo_r; }
static void lo_submit(void *c, const uint32_t op[5]) { (void)c; if (lo_n < 8) memcpy(lo_ops[lo_n], op, 20); lo_n++; }

static int dv_n, dv_to; static uint8_t dv_rec[16];
static void dv_chron(void *c, int32_t to, const uint8_t r[16]) { (void)c; dv_to = to; memcpy(dv_rec, r, 16); dv_n++; }

static int sz_joins, sz_flag;
static void sz_join(void *c, uint16_t ship, int flag) { (void)c; (void)ship; sz_joins++; sz_flag = flag; }

static int ss_r, ss_ops, ss_allocs; static uint32_t ss_op[5]; static uint8_t *ss_pool;
static int32_t ss_rand(void *c) { (void)c; return ++ss_r; }
static void ss_submit(void *c, const uint32_t op[5]) { (void)c; memcpy(ss_op, op, 20); ss_ops++; }
static uint8_t *ss_alloc(void *c, uint32_t due) { (void)c; uint8_t *n = ss_pool + 24 * (1 + ss_allocs++); memset(n, 0, 24); memcpy(n, &due, 4); return n; }

static int cv_notices;
static void cv_notice(void *c, uint8_t m, uint8_t t) { (void)c; (void)m; (void)t; cv_notices++; }

static uint8_t *rd_off;
static uint8_t *rd_office(void *c, uint16_t m, uint16_t t) { (void)c; (void)m; (void)t; return rd_off; }

static int pl_popups;
static void pl_popup(void *c, uint8_t t) { (void)c; (void)t; pl_popups++; }

int main(void)
{
    printf("test_career: the Hanse score (FUN_004f73d0), the held mission (FUN_004ec694)\n");
    gameworld_t gw = { 0 };
    gw.towns = towns; gw.merchants = merchants; gw.town_count = 3; gw.merchant_count = 2;
    uint8_t *m = merchants + GAMEWORLD_MERCHANT_STRIDE;   /* merchant 1 */
    wf(m, MERCH_REP0, 50.0f);
    for (unsigned t = 0; t < 3; t++) {
        wf(m, MERCH_TOWN_STABLE + 12 * t, 1.0f + t);   /* 1 2 3 */
        wf(m, MERCH_TOWN_SOCIAL + 12 * t, 0.5f);
        wf(m, MERCH_TOWN_FAVOUR + 12 * t, 10.0f * (t + 1)); /* 10 20 30 */
    }
    w32(towns + 2 * GAMEWORLD_TOWN_STRIDE, TOWN_FLAGS, 0x40);  /* only town 2 counts its stable + social */
    /* 2·(50 − 1 − 10 − 0.5) = 77; + 10 + 20 + 30 = 137; + town 2's 3 + 0.5 = 140.5 → 140 */
    EXPECT(career_hanse_score(m, &gw) == 140, "score %d", career_hanse_score(m, &gw));
    w32(towns, TOWN_FLAGS, 0x80);                              /* town 0 flagged too: + 1.5 → 142 */
    EXPECT(career_hanse_score(m, &gw) == 142, "score %d", career_hanse_score(m, &gw));
    wf(m, MERCH_REP0, -100.0f);                                /* negative: __ftol truncates toward zero */
    EXPECT(career_hanse_score(m, &gw) == -158, "score %d", career_hanse_score(m, &gw));   /* 2·(−111.5) + 60 + 1.5 + 3.5 = −158 */

    /* due list 3 → 5 → 1 → end(8); record 1 = a type-50 held by merchant 1, record 5 type 50 held by 0 */
    sched_view_t s = { pool, 3, 0xffff, 8 };
    rec(3, 5, 2, 1); rec(5, 1, 50, 0); rec(1, 8, 50, 1);
    EXPECT(career_held_mission(&s, &gw, 1) == 0xffff, "+0x37 == 0 → none");
    m[MERCH_CANDIDATE] = 2;
    EXPECT(career_held_mission(&s, &gw, 1) == 1, "held %u", career_held_mission(&s, &gw, 1));
    EXPECT(career_held_mission(&s, &gw, 2) == 0xffff, "merchant ≥ count → none");
    merchants[MERCH_CANDIDATE] = 1;
    EXPECT(career_held_mission(&s, &gw, 0) == 5, "held %u", career_held_mission(&s, &gw, 0));
    s.head = 8;
    EXPECT(career_held_mission(&s, &gw, 0) == 0xffff, "empty list → none");

    /* the pirate hunt: record 6 = kind 2 for ship 3, taken by merchant 1, captain bytes 7 / 9 */
    static uint8_t ships[4 * SHIP_REC_SIZE], side[4 * 16];
    s.head = 6; rec(6, 8, 50, 1); pool[6 * SCHED_REC + 12] = 2; w16(pool + 6 * SCHED_REC, 16, 3);
    w16(pool + 6 * SCHED_REC, 18, 7); w16(pool + 6 * SCHED_REC, 20, 9);
    w16(ships + 3 * SHIP_REC_SIZE, SHIP_CAPTAIN, 2); side[2 * 16 + 2] = 7; side[2 * 16 + 3] = 9;
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 22] == 1, "captured by the taker → success, +22 = %u", pool[6 * SCHED_REC + 22]);
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 0);
    EXPECT(pool[6 * SCHED_REC + 22] == 2, "beaten by another → failure, +22 = %u", pool[6 * SCHED_REC + 22]);
    side[2 * 16 + 3] = 8; pool[6 * SCHED_REC + 22] = 0;
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 22] == 2, "a different captain → failure");
    pool[6 * SCHED_REC + 22] = 0;
    career_pirate_defeated(&s, &gw, ships, side, 2, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 22] == 2, "captain index ≥ side count → failure");
    pool[6 * SCHED_REC + 13] = 0xff;
    career_pirate_defeated(&s, &gw, ships, side, 4, 3, 1);
    EXPECT(pool[6 * SCHED_REC + 12] == 5, "an untaken offer is withdrawn, kind = %u", pool[6 * SCHED_REC + 12]);
    pool[6 * SCHED_REC + 12] = 2; pool[6 * SCHED_REC + 22] = 0;
    career_pirate_defeated(&s, &gw, ships, side, 4, 2, 1);
    EXPECT(pool[6 * SCHED_REC + 12] == 2 && pool[6 * SCHED_REC + 22] == 0, "another ship → nothing");

    /* the title ladder */
    static uint8_t t[GAMEWORLD_MERCHANT_STRIDE];
    t[MERCH_TITLE_A] = 30; t[MERCH_TITLE_B] = 18;          /* 18/120 = .15 = 30/200 → the a ladder: 30 → 3 */
    EXPECT(career_merchant_title(t) == 3, "title %u", career_merchant_title(t));
    t[MERCH_TITLE_B] = 19;                                  /* .158 > .15 → the b ladder: 19 → 9 */
    EXPECT(career_merchant_title(t) == 9, "title %u", career_merchant_title(t));
    w32(t, MERCH_VALUE, 1000000);                           /* a = 30 + 25 = 55 → .275 ≥ .158 → 4 */
    EXPECT(career_merchant_title(t) == 4, "title %u", career_merchant_title(t));
    w32(t, MERCH_VALUE, 39999); t[MERCH_TITLE_A] = 0; t[MERCH_TITLE_B] = 0;
    EXPECT(career_merchant_title(t) == 0, "title %u", career_merchant_title(t));
    t[MERCH_TITLE_B] = 200;
    EXPECT(career_merchant_title(t) == 14, "title %u", career_merchant_title(t));

    /* the Diet's candidates: 6 towns; Hanse towns 0..4 (0x40), citizen mayors except town 3; Alderman = citizen of
     * town 1; merchant 1 (home 2, +0x37 = 4, score 260) beats the 200s; merchant 0 (+0x37 = 3) is not admitted */
    static uint8_t T[6 * GAMEWORLD_TOWN_STRIDE], M[2 * GAMEWORLD_MERCHANT_STRIDE];
    gameworld_t g = { 0 };
    g.towns = T; g.merchants = M; g.town_count = 6; g.merchant_count = 2;
    for (unsigned i = 0; i < 6; i++) {
        uint8_t *ti = T + i * GAMEWORLD_TOWN_STRIDE;
        w32(ti, TOWN_FLAGS, i < 5 ? 0x40 : 0);
        w32(ti, TOWN_POPULATION, 1000 * (i + 1));
        ti[TOWN_MAYOR] = i == 3 ? 1 : 0xfc;
        for (unsigned j = 0; j < 4; j++) { ti[0x6e0 + j] = (uint8_t)(0x10 * i + j); ti[0x6d4 + j] = (uint8_t)(0x20 + j); ti[0x6d8 + j] = (uint8_t)(0x30 + j); }
    }
    uint8_t *m1 = M + GAMEWORLD_MERCHANT_STRIDE;
    m1[MERCH_HOME] = 2; m1[MERCH_CANDIDATE] = 4; wf(m1, MERCH_REP0, 130.0f);   /* 2·130 = 260 */
    m1[MERCH_HOME_RANK + 2] = 6; m1[0x1c] = 0x41; m1[0x1d] = 0x42;
    M[MERCH_HOME] = 4; M[MERCH_CANDIDATE] = 3; wf(M, MERCH_REP0, 500.0f);
    uint8_t out[24];
    uint8_t al = career_diet_candidates(&g, 0xfc, 1, out);
    /* slot order: merchant 1 (260) > town 1 (incumbent, 200, pop 0xffffff) > town 4 (pop 5000) > town 2 (3000) */
    EXPECT(out[0] == 2 && out[1] == 1 && out[2] == 4 && out[3] == 2, "towns %u %u %u %u", out[0], out[1], out[2], out[3]);
    EXPECT(out[20] == 1 && out[21] == 0xff && out[22] == 0xff && out[23] == 0xff, "merchants %x %x %x %x", out[20], out[21], out[22], out[23]);
    EXPECT(out[8] == 6 && out[12] == 0x41 && out[16] == 0x42, "the merchant row: rank %u names %x %x", out[8], out[12], out[16]);
    /* town rows: i = 3 − (0xfc & 3) = 3; the rank byte = 6 + (1 == last merchant home 2) = 6 (quirk #112) */
    EXPECT(out[5] == 0x13 && out[13] == 0x23 && out[17] == 0x33 && out[9] == 6, "town 1 row %x %x %x rank %u", out[5], out[13], out[17], out[9]);
    EXPECT(al == 0x33, "al %x", al);
    m1[MERCH_HOME] = 1;                                    /* the last merchant considered (1) now lives in town 1 */
    career_diet_candidates(&g, 0xfc, 1, out);
    EXPECT(out[9] == 7 && out[10] == 7 && out[11] == 7, "stale edi = 1 = the Alderman's town → rank 7 on every town row: %u %u %u", out[9], out[10], out[11]);

    /* placeholder ranks after a Diet */
    uint8_t *tw = T + 3 * GAMEWORLD_TOWN_STRIDE;
    tw[TOWN_INDEX] = 3; tw[TOWN_MAYOR] = 0xfd;              /* citizen mayor, slot 3 − 1 = 2 */
    career_town_placeholder_ranks(tw, 2, 0xfd, 3);
    EXPECT(tw[0x6e4] == 5 && tw[0x6e5] == 5 && tw[0x6e6] == 6 && tw[0x6e7] == 4, "a citizen Alderman's town: the mayor stays 6 (quirk #113)");
    career_town_placeholder_ranks(tw, 2, 2, 3);
    EXPECT(tw[0x6e6] == 7, "raw Alderman byte == the slot → 7");
    tw[TOWN_MAYOR] = 1;
    career_town_placeholder_ranks(tw, 2, 2, 3);
    EXPECT(tw[0x6e4] == 5 && tw[0x6e5] == 5 && tw[0x6e6] == 4 && tw[0x6e7] == 4, "a merchant mayor: 5 5 4 4");


    /* the Hanse Day 0x4dc1f0: 4 towns, 2 merchants (0 human rank 7 at home, 1 AI) */
    {
        static uint8_t HT[4 * GAMEWORLD_TOWN_STRIDE], HM[2 * GAMEWORLD_MERCHANT_STRIDE], R[SCHED_REC];
        gameworld_t hg = { 0 };
        hg.towns = HT; hg.merchants = HM; hg.town_count = 4; hg.merchant_count = 2;
        HM[MERCH_HOME] = 1; HM[MERCH_HOME_RANK + 1] = 7;
        w16(HM + GAMEWORLD_MERCHANT_STRIDE, MERCH_AI, 1); HM[GAMEWORLD_MERCHANT_STRIDE + MERCH_HOME_RANK] = 7;
        for (unsigned t = 0; t < 4; t++) memset(HT + t * GAMEWORLD_TOWN_STRIDE + TOWN_SEATS, 0xff, 4);
        HT[TOWN_SEATS] = 1; HT[2 * GAMEWORLD_TOWN_STRIDE + TOWN_SEATS + 3] = 0;   /* two merchant-held seats */
        w32(HT, 4, 3); w32(HT + GAMEWORLD_TOWN_STRIDE, 4, 1);                      /* Σ town+4 = 4 */
        w32(R, 0, 0x1200); R[8] = 1; R[9] = 3; R[10] = 2; R[11] = 6; R[14] = 5;
        hanse_day_env_t he = { 0, hd_notice, hd_letter, hd_chronicle, hd_ledger };
        EXPECT(career_hanse_day(R, R, &hg, 1, &he) == 1, "phase 0 keeps the record");
        /* h = 2 seats + 3 votes = 5 → v = 33; k = 12 − 10 + 4 + 7 = 13; no = 33·13 >> 4 = 26, yes = 7 */
        EXPECT(R[15] == 2 && R[17] == 26 && R[16] == 7 && R[22] == 1, "+15 %u +16 %u +17 %u +22 %u", R[15], R[16], R[17], R[22]);
        EXPECT(hd_notices == 1 && hd_letters == 1 && R[0] == 10, "notices %d letters %d phase %u", hd_notices, hd_letters, R[0]);
        R[0] = 0xe8; R[21] = 3;
        career_hanse_day(R, R, &hg, 1, &he);
        EXPECT(R[18] == 7 && R[19] == 26 && R[20] == 3 && R[0] == 0xe9, "the tally %u %u %u", R[18], R[19], R[20]);
        R[18] = 20; R[19] = 18;
        w32(HT + 3 * GAMEWORLD_TOWN_STRIDE, TOWN_COFFERS, 50000);
        EXPECT(career_hanse_day(R, R, &hg, 1, &he) == 0, "a fine frees the record");
        /* small fine 80k capped at 50,000; shared over towns 0..2: (50000+1)/3 = 16667, (33333+1)/2 = 16667, 16666 */
        EXPECT(hd_chron == 1 && hd_w[0] == 3 && hd_w[1] == 0x502 && hd_w[2] == 20 && hd_w[3] == 18, "chronicle %x %x", hd_w[1], hd_w[2]);
        EXPECT(hd_nl == 4 && hd_amt[0] == 50000 && hd_amt[1] == 16667 && hd_amt[2] == 16667 && hd_amt[3] == 16666,
               "ledger %u %u %u %u", hd_amt[0], hd_amt[1], hd_amt[2], hd_amt[3]);
        R[14] = 1; w32(R, 0, 0x12e9);
        EXPECT(career_hanse_day(R, R, &hg, 1, &he) == 1 && R[6] == 36 && R[20] == 3 && R[8] == 0xff && R[22] == 0xff
               && (uint32_t)(R[0] | R[1] << 8) == 0x13e9, "a boycott → type 36, offender %u", R[20]);
        HT[3 * GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS] = 0x40; R[9] = 3; w32(R, 0, 0x1300);
        EXPECT(career_hanse_day(R, R, &hg, 1, &he) == 0, "a Hanse offender → dropped at phase 0");
    }

    /* the Diet 0x4dbbd0: casting + the result (3 towns, merchant 0 human, local player) */
    {
        static uint8_t DT[3 * GAMEWORLD_TOWN_STRIDE], DM[2 * GAMEWORLD_MERCHANT_STRIDE], R[SCHED_REC];
        gameworld_t dg = { 0 };
        dg.towns = DT; dg.merchants = DM; dg.town_count = 3; dg.merchant_count = 2;
        DM[MERCH_HOME] = 2; DT[TOWN_MAYOR] = 0xfe; DT[GAMEWORLD_TOWN_STRIDE + TOWN_MAYOR] = 0xfd;
        uint8_t ald = 0xff, ald_town = 1;
        diet_env_t de = { 0, dt_notice, dt_letter, dt_elected_f, dt_review, dt_text };
        w32(R, 0, 0x2001); R[8] = 0x80; R[9] = 0; R[10] = 1; R[11] = 0xff;
        R[16] = 3; R[17] = 5; R[18] = 1; R[19] = 0;
        career_diet(R, &dg, &ald, &ald_town, 0, &de);      /* i = 1: the largest pending → casts */
        EXPECT(R[13] == 1 && R[17] == 4 && R[0] == 2, "cast %u pending %u phase %u", R[13], R[17], R[0]);
        career_diet(R, &dg, &ald, &ald_town, 0, &de);      /* i = 2: 1 < 4 pending elsewhere → waits */
        EXPECT(R[14] == 0 && R[18] == 1 && R[0] == 3, "waits: cast %u pending %u", R[14], R[18]);
        R[0] = 0xc2;
        career_diet(R, &dg, &ald, &ald_town, 0, &de);      /* ≥ 0xc0: casts regardless */
        EXPECT(R[14] == 1 && R[18] == 0, "late cast %u", R[14]);
        R[0] = 0xfc; R[12] = 10; R[16] = 2; R[13] = 9; R[17] = 0; R[23] = 1;
        career_diet(R, &dg, &ald, &ald_town, 0, &de);
        EXPECT(ald == 0 && ald_town == 2 && dt_letter_code == 37 && dt_elected == 1 && dt_texts == 1 && dt_reviews == 1,
               "merchant 0 elected: alderman %u town %u letter %d reviews %d", ald, ald_town, dt_letter_code, dt_reviews);
        EXPECT(R[0] == 0 && R[23] == 2 && DT[TOWN_SEATS] == 0xff && R[12] == 12, "phase %u +23 %u", R[0], R[23]);
        EXPECT(DT[2 * GAMEWORLD_TOWN_STRIDE + TOWN_PLACEHOLDER_RANK] == 5, "placeholder ranks rewritten");
        R[0] = 0xfc; R[12] = 0; R[13] = 7; R[16] = R[17] = 0;
        career_diet(R, &dg, &ald, &ald_town, 0, &de);      /* town 0 (citizen mayor 0xfe) wins */
        EXPECT(ald == 0xfe && ald_town == 0 && dt_reviews == 1 + 3, "a citizen Alderman: %x town %u reviews %d", ald, ald_town, dt_reviews);
    }

    /* the Alderman missions 0x4eafe4 / 0x4ec354 (3 towns, merchant 0 human + local, merchant 1 AI) */
    {
        static uint8_t AT[3 * GAMEWORLD_TOWN_STRIDE], AM[2 * GAMEWORLD_MERCHANT_STRIDE], P[2 * SCHED_REC];
        static uint8_t SHIPS[2 * SHIP_REC_SIZE], CONV[60], SIDE[16], FLEET[32], SITES[52 * 4], BUILD[16];
        gameworld_t ag = { 0 };
        ag.towns = AT; ag.merchants = AM; ag.town_count = 3; ag.merchant_count = 2; ag.tick = 0x10000; ag.clockword = 0x12345;
        uint8_t *pp = P, *sp = SHIPS, *cp = CONV, *sd = SIDE, *fl[5] = { FLEET, 0, 0, 0, 0 };
        uint16_t nside = 1, nships = 2, nconv = 1, head = 0;
        int32_t lock = 1;
        sched_ref_t sr = { &pp, &lock, &head };
        ships_ref_t sh = { &sd, &sp, &cp, fl, &nside, &nships, &nconv, SITES };
        mission_env_t ae = { 0, am_valid, am_accept, am_al, am_chron, am_note, am_let, am_ref, am_redraw, am_barn, am_topup,
                             am_cready, am_sready, am_unlink, am_wrap, am_target, am_fready, am_bfind, am_bjoin, am_deploy,
                             am_bnew, am_bstart };
        uint8_t *R = P, *M0 = AM, *M1 = AM + GAMEWORLD_MERCHANT_STRIDE;
        w16(M1, MERCH_AI, 1);
        /* an open offer ages, then an AI candidate with a positive score takes it */
        w32(R, 0, 0x1000); w32(R, 8, 0x9000); R[12] = 2; R[13] = 0xff; R[14] = 0x3d;
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && R[14] == 0x3f && rd32t(R) == 0x1200, "ages");
        M1[MERCH_CANDIDATE] = 2; wf(M1, MERCH_REP0, 10.0f);
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && R[13] == 1 && R[15] == 0
               && rd32t(R) == 0x1200 + 0x2345 + 0x300, "the AI takes it: taker %u due %x", R[13], rd32t(R));
        /* taken, not set up → the accept set-up with the lock dropped */
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && am_n[1] == 1 && lock == 1, "accept set-up");
        /* the deadline: a human taker (the local player), kind 2 → chronicle 112, letter 36, kind 5 */
        R[13] = 0; R[15] = 1; w32(R, 0, 0x9000); M0[MERCH_HOME] = 1;
        wf(M0, MERCH_TOWN_STABLE, 5.0f); AT[TOWN_FLAGS] = 0x40;
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && R[12] == 5 && rd32t(R) == 0x11c00
               && am_chr[4] == 112 && am_lcode == 36 && am_lb == 0 && am_lstr == 0, "deadline: kind %u code %u", R[12], am_chr[4]);
        { float f; memcpy(&f, M0 + MERCH_TOWN_STABLE, 4); EXPECT(f == 4.0f, "stable −1: %f", (double)f); }
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 0 && am_n[7] == 1, "kind 5 → redraw, freed");
        /* kind 1: one round taken from the stock; the last round places both barns */
        R[12] = 1; R[16] = 1; R[17] = 2; R[18] = 2; R[19] = 0x01; w32(R, 0, 0x2000); w32(R, 8, 0x8000);
        R[20] = 5; R[21] = 3; R[22] = 2; R[23] = 4;   /* timber 5 + 256 (high bits 01), bricks 3 < 4 */
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && R[18] == 2 && R[20] == 5 && rd32t(R) == 0x2180,
               "short of bricks → nothing taken: rounds %u", R[18]);
        R[21] = 8;
        career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae);
        EXPECT(R[18] == 1 && R[20] == 2 && R[19] == 0x01 && R[21] == 4 && R[22] == 1 && R[23] == 2 && am_n[8] == 0,
               "a round taken: rounds %u timber %u hi %x", R[18], R[20], R[19]);
        career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae);
        EXPECT(R[18] == 0 && R[20] == 255 && R[19] == 0 && R[21] == 0 && am_n[8] == 2 && rd32t(R) == 0x2480,
               "the last round: %u, timber %u hi %x barns %d", R[18], R[20], R[19], am_n[8]);
        /* rounds done: success when both towns have a barn */
        uint8_t *bp = BUILD; BUILD[3] = 0x27; w16(BUILD, 4, 9);
        for (int t = 1; t <= 2; t++) { uint8_t *tw = AT + t * GAMEWORLD_TOWN_STRIDE; memcpy(tw + 0x75c, &bp, sizeof bp); w16(tw, 0x776, 1); w16(tw, 0x764, 0); }
        M0[MERCH_CANDIDATE] = 3;
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 0 && M0[MERCH_CANDIDATE] == 4 && am_chr[4] == 111
               && (am_chr[8] & 0x80) && am_lcode == 32 && am_lstr == 3 && am_n[6] == 1, "the route's success: +0x37 %u code %u",
               M0[MERCH_CANDIDATE], am_lcode);
        /* kind 4: the deadline cap */
        R[12] = 4; R[18] = 2; w16(R, 16, 1000); w32(R, 0, 0x3000); w32(R, 8, 0x3500);
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && rd32t(R) == 0x34ff, "kind 4 capped: %x", rd32t(R));
        w32(AT + 2 * GAMEWORLD_TOWN_STRIDE, TOWN_POPULATION, 1000);
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 0 && am_lcode == 35, "kind 4 success");
        /* kind 3: a taker ship near the site is found, then a sailing one AT the site starts the battle */
        R[12] = 3; R[16] = 0; R[17] = 1; R[18] = 0; w32(R, 0, 0x4000); w32(R, 8, 0x9000);
        FLEET[0xe] = 1; w32(SITES, 52 + 0, 100); w32(SITES, 52 + 4, 200);
        w16(M0, MERCH_SHIP_HEAD, 0); w16(SHIPS, 4, 0xffff); w16(SHIPS, 0x1e, 110); w16(SHIPS, 0x22, 200);  /* d² 100 */
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && R[18] == 1 && M0[MERCH_SITE] == 1 && am_n[9] == 1
               && rd32t(R) == 0x4040, "found: +18 %u due %x", R[18], rd32t(R));
        w16(R, 20, 0xffff); w16(SHIPS, 0x1e, 100); w16(SHIPS, 0x134, 0xf); w16(SHIPS, 8, 0xffff);
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 1 && rd16t(R + 20) == 0 && am_n[11] == 1 && am_n[16] == 1
               && rd16t(SHIPS + 0x134) == 0x14 && rd16t(CONV + 0x14) == 0x12 && rd32t(R) == 0x4080, "battle: +20 %u", rd16t(R + 20));
        R[18] = 4;
        EXPECT(career_alderman_mission(&sr, &ag, &sh, 0xff, 1, 0, &ae) == 0 && M0[MERCH_SITE] == 0xff && am_lcode == 36 && am_lstr == 2
               && am_lb == 1, "hideout failed");
    }
    /* the Accept set-up 0x4ebf54 */
    {
        static uint8_t AT[3 * GAMEWORLD_TOWN_STRIDE], AM[2 * GAMEWORLD_MERCHANT_STRIDE], P[2 * SCHED_REC], SITES[52 * 4];
        static uint8_t rows[3] = { 0, 9, 10 };
        gameworld_t ag = { 0 };
        uint8_t *tp = AT;
        ag.towns = AT; ag.merchants = AM; ag.town_count = 3; ag.merchant_count = 2; ag.tick = 0x10000;
        uint8_t *pp = P; uint16_t head = 0; int32_t lock = 1;
        sched_ref_t sr = { &pp, &lock, &head };
        accept_env_t env = { 0, ac_found, am_al, am_chron };
        uint8_t *R = P, *M1 = AM + GAMEWORLD_MERCHANT_STRIDE;
        /* set up once only */
        R[12] = 2; R[15] = 1; w32(R, 8, 7);
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xff, 1, &env);
        EXPECT(rd32t(R + 8) == 7, "already set up: untouched");
        R[15] = 0;
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xff, 1, &env);
        EXPECT(R[15] == 1 && rd32t(R + 8) == 0x11eff, "kind 2 deadline %x", rd32t(R + 8));
        /* kind 1: rows 9 / 10 → 130 days: (65 + 130 + 20) << 8; the chronicle's month-year */
        R[12] = 1; R[13] = 1; R[15] = 0; R[16] = 2; R[17] = 1;
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xff, 1, &env);
        EXPECT(rd32t(R + 8) == 0x10000 + (215u << 8) && (rd32t(AT + GAMEWORLD_TOWN_STRIDE + TOWN_BUILD_FLAGS) & 0x8000)
               && am_chr[4] == 0x80 && am_chr[10] == 2 && am_chr[11] == 1 && am_chr[12] == 1 && am_chr_to == 1,
               "kind 1: deadline %x", rd32t(R + 8));
        {   /* day 256 + 215 = 471 → year 1, day-of-year 106 = 17 Apr → month 4 + 12 − 1 */
            EXPECT(am_chr[13] == 17 && rd16t(am_chr + 14) == 15, "kind 1 date: day %u my %u", am_chr[13], rd16t(am_chr + 14));
        }
        R[16] = 0; R[15] = 0;
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xff, 1, &env);
        EXPECT(rd32t(R + 8) == 0x10000 + 0x26c00, "kind 1, no route: %x", rd32t(R + 8));
        /* a citizen Alderman's name: slot 3 − (byte & 3) while the founder is no merchant, else slot 0 */
        AT[GAMEWORLD_TOWN_STRIDE + 0x6d4 + 2] = 0x41; AT[GAMEWORLD_TOWN_STRIDE + 0x6d4] = 0x40;
        AT[GAMEWORLD_TOWN_STRIDE + TOWN_FOUNDER] = 0xff; R[15] = 0;
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xfd, 1, &env);
        EXPECT(am_chr[8] == 0x41, "citizen Alderman name: %x", am_chr[8]);
        AT[GAMEWORLD_TOWN_STRIDE + TOWN_FOUNDER] = 0; R[15] = 0;
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xfd, 1, &env);
        EXPECT(am_chr[8] == 0x40, "founded-town Alderman name: %x", am_chr[8]);
        /* kind 3: two chronicles, the second with month − 1 */
        R[12] = 3; R[15] = 0; R[17] = 1; w32(SITES, 52, 300); w32(SITES, 56, 400); M1[0x1c] = 7; M1[0x1d] = 8;
        am_n[3] = 0;
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xff, 1, &env);
        EXPECT(am_n[3] == 2 && am_chr[4] == 0x84 && am_chr[10] == 8 && am_chr[11] == 7 && rd16t(R + 20) == 0xffff
               && rd32t(R + 8) == 0x11eff, "kind 3: %d chronicles", am_n[3]);
        /* kind 4: (1234 + 2000) / 100 · 100 */
        R[12] = 4; R[15] = 0; R[18] = 2; w32(AT + 2 * GAMEWORLD_TOWN_STRIDE, TOWN_POPULATION, 1234);
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xff, 1, &env);
        EXPECT(rd16t(R + 16) == 3200 && rd32t(R + 8) == 0x26dff, "kind 4: %u", rd16t(R + 16));
        /* kind 0: the town woken, its founder, the type-57 record */
        R[12] = 0; R[15] = 0; R[13] = 1; R[20] = 5; R[21] = 6; w32(R, 16, 0x92); lock = 1;
        career_accept_setup(&sr, 0, &ag, &tp, rows, SITES, 0xff, 1, &env);
        EXPECT(R[22] == 3 && ac_arg[14] == 3 && ac_arg[12] == 5 && rd32t(ac_arg + 4) == 0x92 && lock == 1
               && rd16t(am_alloc + 6) == SCHED_TYPE_TOWN_FOUNDED && am_alloc[8] == 3 && rd32t(am_alloc) == 0x10100,
               "kind 0: town %u", R[22]);
    }
    /* the offer validity 0x532c50 */
    {
        static uint8_t AT[3 * GAMEWORLD_TOWN_STRIDE], P[2 * SCHED_REC], SHIPS[2 * SHIP_REC_SIZE], SIDE[32], FLEET[32];
        static uint8_t rows[3] = { 4, 5, 6 };
        gameworld_t ag = { 0 };
        ag.towns = AT; ag.town_count = 3; ag.merchant_count = 2;
        uint8_t *pp = P, *sp = SHIPS, *sd = SIDE, *fl[5] = { 0, FLEET, 0, 0, 0 };
        uint16_t nside = 2, nships = 2, nconv = 0;
        ships_ref_t sh = { &sd, &sp, 0, fl, &nside, &nships, &nconv, 0 };
        uint8_t *R = P;
        w16(R, 6, 50); R[13] = 0xff;
        EXPECT(career_offer_valid(&pp, 2, 5, &ag, rows, &sh) == 1, "idx past the count");
        R[13] = 2;
        R[12] = 3; R[16] = 7;
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 1, "taken (taker == count) → valid");
        R[13] = 0xff;
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 0, "kind 3: slot ≥ 5");
        R[16] = 1; R[17] = 9; FLEET[0xe] = 9;
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 1, "kind 3: fleet at the site");
        R[12] = 0; R[20] = 5;
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 0, "kind 0: a town on the row");
        R[20] = 9;
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 0, "kind 0: a fleet on the site");
        R[20] = 10;
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 1, "kind 0: free");
        R[12] = 1; R[16] = 0; R[17] = 2; w32(AT + 2 * GAMEWORLD_TOWN_STRIDE, TOWN_BUILD_FLAGS, 0x8000);
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 0, "kind 1: a town on a route");
        R[16] = 3;
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 0, "kind 1: town ≥ count");
        R[12] = 2; w16(R, 16, 1); w16(SHIPS + SHIP_REC_SIZE, 0x134, 0x12); w16(SHIPS + SHIP_REC_SIZE, 0x42, 1);
        SIDE[16 + 2] = 3; SIDE[16 + 3] = 4; w16(R, 18, 3); w16(R, 20, 4);
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 1, "kind 2: the pirate still there");
        w16(R, 20, 0x104);
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 0, "kind 2: u16 compare");
        R[12] = 4; R[18] = 1; w16(R, 16, 3000); w32(AT + GAMEWORLD_TOWN_STRIDE, TOWN_POPULATION, 1499);
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 1, "kind 4: under half");
        w32(AT + GAMEWORLD_TOWN_STRIDE, TOWN_POPULATION, 1500);
        EXPECT(career_offer_valid(&pp, 2, 0, &ag, rows, &sh) == 0, "kind 4: half reached");
    }
    {   /* the rank review FUN_004f75f0 (+ the rank letter 0x4f7510, the letter lookup 0x4d7ac0) */
        static uint8_t RT[3 * GAMEWORLD_TOWN_STRIDE], RM[2 * GAMEWORLD_MERCHANT_STRIDE], OF[2 * GAMEWORLD_OFFICE_STRIDE];
        static uint8_t LT[4 * 16];
        gameworld_t rg = { 0 };
        rg.towns = RT; rg.town_count = 3; rg.merchant_count = 2; rg.merchants = RM; rg.offices = OF; rg.offices_count = 2;
        uint8_t *m = RM + GAMEWORLD_MERCHANT_STRIDE;
        w16(m, MERCH_OFFICE_HEAD, 1); OF[GAMEWORLD_OFFICE_STRIDE + OFFICE_OWNER] = 1;
        m[MERCH_HOME] = 0; m[0x1c] = 0x11; m[0x1d] = 0x22;
        for (int t = 0; t < 3; t++) RT[t * GAMEWORLD_TOWN_STRIDE + TOWN_MAYOR] = 0xfe;
        int offers = 0;
        rank_env_t env = { &offers, am_chron, 0 };
        memset(am_n, 0, sizeof am_n);
        uint8_t *rk = m + MERCH_HOME_RANK;
        career_rank_review(m, 0, &rg, 1, 2, LT, 4, 0, &env);
        EXPECT(rk[0] == 7 && rk[1] == 7 && rk[2] == 7, "Alderman: all 7");
        memset(rk, 0, 3);
        wf(m, MERCH_REP, 6.99f);
        career_rank_review(m, 0, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[0] == 0 && am_n[3] == 0, "rep < 7: nothing");
        wf(m, MERCH_REP, 7.0f); w32(m, MERCH_VALUE, 99999);
        for (int i = 0; i < 4; i++) w16(LT + i * 16, 6, 0xffff);
        w16(m, MERCH_LETTER_HEAD, 0xffff);
        career_rank_review(m, 0, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[0] == 0 && am_n[3] == 2 && am_chr[4] == 95 && rd16t(am_chr + 10) == 1 && rd16t(am_chr + 8) == 1 && am_chr_to == 1,
               "value short: the rank letter 94 + 95 (n %d, kind %u)", am_n[3], am_chr[4]);
        w16(m, MERCH_LETTER_HEAD, 2); LT[2 * 16 + 4] = 95; w16(LT + 2 * 16, 10, 1);
        career_rank_review(m, 0, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(am_n[3] == 2, "letter already held: none");
        w32(m, MERCH_VALUE, 100000);
        career_rank_review(m, 0, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[0] == 1 && am_n[3] == 2 && m[0x24] == 0, "home: rank 1, no chronicle");
        wf(m, MERCH_REP + 4, 7.0f);
        career_rank_review(m, 1, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[1] == 1 && m[0x24] == 1 && am_n[3] == 3 && am_chr[4] == 0x82 && am_chr[5] == 1 && rd16t(am_chr + 10) == 1,
               "away: rank 1 + the chronicle 0x82");
        rk[1] = 2; wf(m, MERCH_REP + 4, 99.0f); w32(m, MERCH_VALUE, 1000000);
        career_rank_review(m, 1, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[1] == 2, "rank 2 without the town bit: nothing");
        w32(m, MERCH_RANK_TOWNS, 2);
        career_rank_review(m, 1, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[1] == 3, "rank 2 → 3 with the bit");
        rk[1] = 7; career_rank_review(m, 1, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[1] == 5, "7 → 5 with the bit");
        rk[2] = 7; career_rank_review(m, 2, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[2] == 2, "7 → 2 without");
        rk[2] = 6; career_rank_review(m, 2, &rg, 0xfc, 2, LT, 4, 0, &env);
        EXPECT(rk[2] == 5, "6 → 5");
        /* the mayor: rank 6 + the Hanse letter gate (score from town 0's rep: 2·rep0 here, every flag clear) */
        RT[2 * GAMEWORLD_TOWN_STRIDE + TOWN_MAYOR] = 1; rk[2] = 0;
        wf(m, MERCH_REP, 59.9f);
        int n0 = am_n[3];
        career_rank_review(m, 2, &rg, 0xfc, 2, LT, 4, 1, &env);
        EXPECT(rk[2] == 6 && m[MERCH_CANDIDATE] == 0 && am_n[3] == n0, "mayor: 6, score 119 < 120");
        wf(m, MERCH_REP, 60.0f);
        RT[2 * GAMEWORLD_TOWN_STRIDE + 0x6d4 + 3] = 0x33; RT[2 * GAMEWORLD_TOWN_STRIDE + 0x6d8 + 3] = 0x44;
        career_rank_review(m, 2, &rg, 0xfc, 2, LT, 4, 1, &env);
        EXPECT(m[MERCH_CANDIDATE] == 1 && am_n[3] == n0 + 1 && am_chr[4] == 109 && am_chr[5] == 2 && am_chr[8] == 4
               && am_chr[9] == 0x33 && am_chr[10] == 0x44 && am_chr[12] == 0x11, "mayor: the Hanse letter 109");
    }

    {   /* FUN_004e09d4 the Hanse Day follow-ups (types 35 / 36 / 52) */
        static uint8_t FT[3 * GAMEWORLD_TOWN_STRIDE], FM[3 * GAMEWORLD_MERCHANT_STRIDE], FS[12 * SHIP_REC_SIZE], FC[3 * 60],
            FSD[4 * 16], SITES[3 * 52], R[SCHED_REC], ROWS[3] = { 0, 1, 2 };
        uint8_t *sd = FSD, *sp = FS, *cp = FC, *fl[5] = { 0 };
        uint16_t nside = 4, nships = 12, nconv = 3, lists[3] = { 0xffff, 0xffff, 0xffff };
        ships_ref_t sh = { &sd, &sp, &cp, fl, &nside, &nships, &nconv, SITES };
        gameworld_t fg = { 0 };
        fg.towns = FT; fg.merchants = FM; fg.town_count = 3; fg.merchant_count = 3; fg.tick = 0x10000;
        followup_env_t env = { 0, hf_chron, hf_note, hf_let, hf_build, hf_fitf, hf_opf, hf_sail, hf_splice, hf_rnew, hf_rsend, hf_rfree };
        uint8_t *M0 = FM, *M1 = FM + GAMEWORLD_MERCHANT_STRIDE, *M2 = FM + 2 * GAMEWORLD_MERCHANT_STRIDE;
        w16(M2, MERCH_AI, 1);                                  /* merchant 2 is AI */
        /* merchant 0: 10 fit ships (score 2), fleet size 30 → two entries (0, 2), (0, 15); merchant 1: 5 ships → (1, 1) */
        for (unsigned i = 0; i < 12; i++) {
            uint8_t *p = FS + i * SHIP_REC_SIZE;
            w16(p, 4, (uint16_t)(i + 1 == 10 || i + 1 == 12 ? 0xffff : i + 1)); w32(p, 0x18, 100); w16(p, 0x134, 1);
            w16(p, 6, 0xffff); w16(p, 8, 0xffff); w16(p, SHIP_CAPTAIN, 0xffff);
        }
        w16(M0, MERCH_SHIP_HEAD, 0); w16(M0, MERCH_FLEET_SIZE, 30);
        w16(M1, MERCH_SHIP_HEAD, 10); w16(M1, MERCH_FLEET_SIZE, 0);
        w16(FS + 10 * SHIP_REC_SIZE, 4, 11);                   /* merchant 1: ships 10, 11 — 2 ships: score 0 */
        M0[MERCH_HOME] = 0; M0[MERCH_HOME_RANK] = 7; M0[0x1c] = 0xa1; M0[0x1d] = 0xa2;
        memset(R, 0, sizeof R); w16(R, 6, SCHED_TYPE_PIRATE_FLEET); R[20] = 1; w16(R, 22, 0xffff); w32(R, 0, 0x5000);
        memset(hf_n, 0, sizeof hf_n);
        int rr = career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(rr == 1 && R[21] == 1 && rd32t(R) == 0x5100 && R[8] == 0 && R[9] == 0 && R[10] == 0xff && hf_n[0] == 2 &&
               hf_chr[4] == 72 && hf_chr[5] == 9 && hf_chr[11] == 2 && hf_chr[12] == 1 && hf_chr_to == 1 && hf_chr[13] == 0,
               "phase 0 (52): slots %02x %02x %02x, chron %d", R[8], R[9], R[10], hf_n[0]);
        /* entry 0 never moves in the sort: (0, 2) stays ahead of (0, 15) */
        w16(R, 6, SCHED_TYPE_BOYCOTT); R[21] = 0;
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(R[8] == 0 && R[9] == 0xff && R[10] == 0xff, "phase 0 (35): two slots, the boycott keeps one per merchant");
        /* phase 1: blockade → the town flag, notice + letter, the convoy */
        w16(R, 6, SCHED_TYPE_BLOCKADE);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(R[21] == 2 && rd16t(R + 22) == 1 && (rd32t(FT + GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS) & 0x400) && hf_n[1] == 1 &&
               hf_n[2] == 1 && hf_n[3] == 1, "phase 1 (36)");
        /* phase 2: blockade — merchant 0 in two slots: the penalty twice, +13 = 2 */
        R[8] = 0; R[9] = 0; R[10] = 2; R[11] = 0xff;
        w32(FT + 2 * GAMEWORLD_TOWN_STRIDE, TOWN_FLAGS, 0x40); wf(M0, MERCH_STANDING + 24, 10.0f); w16(M0, 0x22, 200); M0[0x1e] = 1;
        uint32_t due = rd32t(R); int c0 = hf_n[0];
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        float st; memcpy(&st, M0 + MERCH_STANDING + 24, 4);
        EXPECT(R[21] == 4 && rd32t(R) == due + 0xa00 && st == 4.0f && rd16t(M0 + 0x22) == 80 && M0[0x1e] == 0 &&
               hf_n[0] == c0 + 2 && R[8] == 0xff && R[9] == 0xff && (rd32t(FT + GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS) & 0x200),
               "phase 2 (36): standing %.1f, chron +%d", st, hf_n[0] - c0);
        /* phase 4: mood ≥ −20 waits a day; below → +0x6f0 := 0xff, phase 5 */
        due = rd32t(R); w16(FT + GAMEWORLD_TOWN_STRIDE, TOWN_MOOD, (uint16_t)-20);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(R[21] == 4 && rd32t(R) == due + 0x100, "phase 4 waits");
        w16(FT + GAMEWORLD_TOWN_STRIDE, TOWN_MOOD, (uint16_t)-21);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(R[21] == 5 && FT[GAMEWORLD_TOWN_STRIDE + 0x6f0] == 0xff, "phase 4 → 5");
        /* phase 5: convoy 1 not on the convoy list (0 → 2 → end) → wait 32; listed → disband into the port list */
        lists[2] = 0; w16(FC, 8, 2); w16(FC + 120, 8, 0xffff);
        due = rd32t(R);
        EXPECT(career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env) == 1 && rd32t(R) == due + 32, "phase 5 waits");
        w16(FC + 120, 8, 1); w16(FC + 60, 0xa, 4); w16(FS + 4 * SHIP_REC_SIZE, 6, 5); w16(FS + 5 * SHIP_REC_SIZE, 6, 0xffff);
        FS[4 * SHIP_REC_SIZE] = 0; FS[5 * SHIP_REC_SIZE] = 1;
        c0 = hf_n[0];
        rr = career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(rr == 0 && lists[0] == 5 && rd16t(FS + 5 * SHIP_REC_SIZE + 6) == 4 && rd16t(FS + 4 * SHIP_REC_SIZE + 0x134) == 0 &&
               rd16t(FS + 4 * SHIP_REC_SIZE + 0x138) == 0x20 && rd16t(FC + 60 + 0xa) == 0xffff && hf_n[0] == c0 + 2 &&
               hf_chr[4] == 92 && rd16t(hf_chr + 12) == 0x101 && rd16t(hf_chr + 14) == 1 &&
               !(rd32t(FT + GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS) & 0x600), "phase 5: the convoy disbanded");
        /* phase 3: a human ship docking (status 3) in the boycotted town → the op 0x81, due rounded to the day */
        memset(R, 0, sizeof R); w16(R, 6, SCHED_TYPE_BOYCOTT); R[20] = 1; R[21] = 3; w32(R, 0, 0x6010); w32(R, 16, 0x6100);
        FS[0x39] = 1; w16(FS, 0x134, 3);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(hf_n[4] == 1 && hf_op[0] == 0x81 && hf_op[1] == 0 && hf_op[4] == 1 && rd32t(R) == 0x6100 && R[21] == 3, "phase 3: op 0x81");
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 1, &env);
        EXPECT(hf_n[4] == 1 && rd32t(R) == 0x6200 && R[21] == 6 && rd32t(R + 16) == 0x6200 + 0x1c00, "phase 3 → 6, ops gated");
        w16(FT + GAMEWORLD_TOWN_STRIDE, TOWN_MOOD, (uint16_t)-11);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 1, &env);
        EXPECT(R[21] == 5 && rd32t(R) == 0x6205, "phase 6 → 5 (mood)");
        /* phase 7..10: the pirate fleet, convoy 1 (lead ship 6, members 6 → 7) */
        memset(R, 0, sizeof R); w16(R, 6, SCHED_TYPE_PIRATE_FLEET); R[20] = 2; R[21] = 7; w16(R, 22, 1); w32(R, 0, 0x7000);
        uint8_t *C1 = FC + 60;
        w16(C1, 0xa, 6); w16(C1, 0x10, 6); w32(C1, 0xc, 9); w16(C1, 0x12, 1); C1[0x1c] = 5;
        w16(FS + 6 * SHIP_REC_SIZE, 6, 7); w16(FS + 7 * SHIP_REC_SIZE, 6, 0xffff);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(rd16t(C1 + 0x12) == 11 && rd16t(FS + 7 * SHIP_REC_SIZE + 0x134) == 11 && rd32t(FS + 7 * SHIP_REC_SIZE + 0x30) == 4 &&
               rd32t(R) == 0x7001 && R[21] == 7, "phase 7: status 11");
        w16(C1, 0x16, 0x3f);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(R[21] == 8, "phase 7 → 8 at 64");
        w32(SITES + 104, 0, 300); w32(SITES + 104, 4, 400); lists[1] = 3; fg.tick = 0x7000;
        rr = career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);   /* → 9: no target → home, +32 */
        EXPECT(rr == 1 && R[21] == 9 && rd16t(C1 + 0x12) == 22 && rd16t(FS + 6 * SHIP_REC_SIZE + 0x1e) == 300 &&
               rd32t(FS + 7 * SHIP_REC_SIZE + 0x20) == (400u << 16) && FS[7 * SHIP_REC_SIZE + 0x39] == 0xff && hf_n[6] == 1 &&
               rd32t(R + 16) == 0x7002 + 0x1f00 + 75 && hf_sdest == 2 && rd32t(R) == 0x7002 + 32, "phase 8 → 9");
        /* phase 9: a pirate fleet lead (ship 8, convoy 2 led by it, a member 9) → chase */
        static uint8_t FL[16]; fl[1] = FL; w16(FL, 0xc, 8); w16(FS + 8 * SHIP_REC_SIZE, 8, 2); w16(FS + 8 * SHIP_REC_SIZE, 0xa, 9);
        w16(FC + 120, 0x10, 8); w16(FS + 8 * SHIP_REC_SIZE, 0x1e, 350); w16(FS + 8 * SHIP_REC_SIZE, 0x22, 380);
        w16(FS + 8 * SHIP_REC_SIZE, 0x134, 0x12);
        due = rd32t(R);
        career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(rd16t(FS + 6 * SHIP_REC_SIZE + 0x3a) == 8 && hf_sdest == 0xff && hf_sx == 350 && hf_sy == 380 && rd32t(R) == due + 51,
               "phase 9: chase (due +%u)", rd32t(R) - due);
        /* phase 10: arrived (|300-300|+|400-400| = 0) → the report to the 2 humans, the convoy status 15 → 0 */
        R[21] = 10; w16(FS + 6 * SHIP_REC_SIZE, 0x1e, 300); w16(FS + 6 * SHIP_REC_SIZE, 0x22, 400);
        memset(hf_n, 0, sizeof hf_n);
        rr = career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env);
        EXPECT(rr == 0 && hf_n[7] == 1 && hf_n[8] == 2 && hf_n[9] == 1 && rd32t(R + 8) == 0 && rd16t(C1 + 0x12) == 15 &&
               rd16t(FS + 7 * SHIP_REC_SIZE + 0x134) == 15 && rd16t(FS + 6 * SHIP_REC_SIZE + 0x3a) == 0xffff, "phase 10: report");
        /* far away: due += 70 */
        R[21] = 10; w16(C1, 0x12, 22); w16(FS + 6 * SHIP_REC_SIZE, 0x1e, 100); due = rd32t(R);
        EXPECT(career_hanse_followup(R, 3, &fg, &sh, lists, ROWS, 9, 0, 0, 0, &env) == 1 && rd32t(R) == due + 70, "phase 10: far");
        hf_fit = 1;
    }
    {   /* FUN_004d9fc0 the free day, FUN_004ea594 the town event (type 48) */
        static uint8_t P[6 * SCHED_REC], ET[3 * GAMEWORLD_TOWN_STRIDE], EM[2 * GAMEWORLD_MERCHANT_STRIDE];
        uint8_t *pp = P; int32_t lock = 1; uint16_t hd = 0;
        /* the walk: 0 (type 48, due 0x10000) → 1 (Diet 0x10a40) → 2 (Hanse Day town 5, 0x10c00) → 3 (type 10, 0x20000) */
        w32(P, 0, 0x10000); w16(P, 4, 1); w16(P, 6, 48);
        w32(P + SCHED_REC, 0, 0x10a40); w16(P + SCHED_REC, 4, 2); w16(P + SCHED_REC, 6, 32);
        w32(P + 2 * SCHED_REC, 0, 0x10c00); w16(P + 2 * SCHED_REC, 4, 3); w16(P + 2 * SCHED_REC, 6, 33); P[2 * SCHED_REC + 8] = 5;
        w32(P + 3 * SCHED_REC, 0, 0x20000); w16(P + 3 * SCHED_REC, 4, 6); w16(P + 3 * SCHED_REC, 6, 10);
        EXPECT(career_sched_slot(P, 0, 6, 0x10a10, 5) == 0x10c00, "slot: the Diet at 0x10a40 moves 0x10a00 → 0x10c00 (then the Hanse Day is outside the fixed window)");
        EXPECT(career_sched_slot(P, 0, 6, 0x10b10, 5) == 0x10e00, "slot: Hanse Day of town 5 matched last");
        EXPECT(career_sched_slot(P, 0, 6, 0x10b10, 4) == 0x10c00, "slot: another town's Hanse Day ignored");
        EXPECT(career_sched_slot(P, 0, 6, 0x30000, 4) == 0x30000, "slot: none near");

        gameworld_t eg = { 0 };
        eg.towns = ET; eg.merchants = EM; eg.town_count = 3; eg.merchant_count = 2; eg.tick = 0x12345;
        uint8_t *fl[5] = { 0, 0, (uint8_t *)ET, 0, 0 };
        sched_ref_t s = { &pp, &lock, &hd };
        town_event_env_t env = { 0, te_chron, te_note, te_where, te_al };
        uint8_t *R = P, *M = EM + GAMEWORLD_MERCHANT_STRIDE;
        M[0x1c] = 0x31; M[0x1d] = 0x32;
        memset(R + 8, 0, 16); w32(R, 0, 0x10000); w32(R, 8, 0x10000); R[12] = 2; R[18] = 7; R[19] = 2; R[20] = 6;
        /* human Alderman 1: stage 1, kind 2 → +20 = 6 % 5 = 1 (empty) → 2 (live) → +10 = 25 */
        memset(te_n, 0, sizeof te_n);
        int r = career_town_event(&s, 6, &eg, 1, 0, fl, &env);
        EXPECT(r == 1 && rd32t(R) == 0x10a00 && R[20] == 2 && te_n[0] == 1 && te_to == -1 && te_chr[4] == 119 && te_chr[8] == 7 &&
               te_chr[9] == 2 && te_chr[10] == 25 && te_n[1] == 1 && te_arg == 7 && te_n[2] == 0, "human stage 1 kind 2");
        /* stage 1, kind 6: to the Alderman, no notice, name bytes */
        w32(R, 0, 0x10000); R[19] = 6; R[21] = 9;
        r = career_town_event(&s, 6, &eg, 1, 0, fl, &env);
        EXPECT(r == 1 && te_to == 1 && te_n[1] == 1 && te_chr[10] == 2 && te_chr[11] == 9 && te_chr[12] == 0x31 && te_chr[13] == 0x32, "human stage 1 kind 6");
        /* stage 2 (due 0x10a00): advice 2 kind 2 → chronicle +14 = 1 to him, due 0x11500 */
        R[19] = 2; te_n[0] = 0;
        r = career_town_event(&s, 6, &eg, 1, 0, fl, &env);
        EXPECT(r == 1 && rd32t(R) == 0x11500 && te_n[0] == 1 && te_chr[14] == 1 && te_to == 1, "human stage 2");
        /* stage 3: +14 = 2, standing −1.5 in towns with & 0xC0 (town 1 only) → 0 */
        ET[GAMEWORLD_TOWN_STRIDE + TOWN_FLAGS] = 0x80;
        wf(M, MERCH_STANDING, 4.0f); wf(M, MERCH_STANDING + 12, 4.0f);
        r = career_town_event(&s, 6, &eg, 1, 0, fl, &env);
        float f0, f1; memcpy(&f0, M + MERCH_STANDING, 4); memcpy(&f1, M + MERCH_STANDING + 12, 4);
        EXPECT(r == 0 && te_chr[14] == 2 && f0 == 4.0f && f1 == 2.5f, "human stage 3: %g %g", f0, f1);
        /* advice 6: stage 3 silent */
        R[12] = 6; te_n[0] = 0;
        EXPECT(career_town_event(&s, 6, &eg, 1, 0, fl, &env) == 0 && te_n[0] == 0, "advice 6 silent");
        /* AI merchant 0 as Alderman: kind ≥ 5 → 0 */
        w16(EM, MERCH_AI, 1); EM[0x1c] = 0x41; EM[0x1d] = 0x42;
        R[19] = 5;
        EXPECT(career_town_event(&s, 6, &eg, 0, 0, fl, &env) == 0, "AI kind 5 → 0");
        /* AI, due < +8 + 0x100 → chronicle, due := +8 + 0x100 */
        R[19] = 2; R[12] = 0; w32(R, 0, 0x10000);
        memset(te_n, 0, sizeof te_n);
        r = career_town_event(&s, 6, &eg, 0, 0, fl, &env);
        EXPECT(r == 1 && rd32t(R) == 0x10100 && te_n[2] == 1 && te_chr[10] == 0x77, "AI early chronicle");
        /* AI calls the Hanse Day: advice 0 → offender 0xff, measure 0 */
        r = career_town_event(&s, 6, &eg, 0, 0, fl, &env);
        EXPECT(r == 0 && te_n[3] == 1 && rd16t(te_alloc + 6) == 33 && te_alloc[8] == 0 && te_alloc[9] == 0xff && te_alloc[10] == 2 &&
               te_alloc[11] == 0 && te_alloc[14] == 0 && lock == 1 && te_chr[4] == 120 && te_chr[14] == 0x41 && te_chr[15] == 0x42 &&
               te_chr[10] == 0xff && te_chr[11] == 2, "AI Hanse Day (advice 0)");
        /* the t8 == 0 record (a Hanse Day called on it) → 0 */
        w32(R, 8, 0);
        EXPECT(career_town_event(&s, 6, &eg, 1, 0, fl, &env) == 0, "+8 == 0 → 0");
    }
    {   /* FUN_004eab94 the extra tax (type 49) */
        static uint8_t XT[2 * GAMEWORLD_TOWN_STRIDE], XM[3 * GAMEWORLD_MERCHANT_STRIDE], XO[3 * GAMEWORLD_OFFICE_STRIDE], R[SCHED_REC];
        uint8_t *pp = R; int32_t lock = 1; uint16_t hd = 0;
        sched_ref_t s = { &pp, &lock, &hd };
        gameworld_t g = { 0 };
        g.towns = XT; g.merchants = XM; g.offices = XO; g.town_count = 2; g.merchant_count = 3; g.offices_count = 3; g.tick = 0x45678;
        extra_tax_env_t env = { 0, xt_chron, xt_ledger, xt_alloc };
        uint8_t *T1 = XT + GAMEWORLD_TOWN_STRIDE, *T0 = XT;
        /* town 1: offices 0 → 2 (owners 0 and 2, weights 1 and 3 → W = 4), office 1 unused */
        w16(T1, 0x784, 0); T1[0x2c0] = 1; T1[TOWN_MAYOR] = 0xfe; w32(T1, TOWN_BUILD_FLAGS, 0x100);
        w16(XO, 0x2ca, 2); w16(XO, 0x2c4, 0);
        w16(XO + 2 * GAMEWORLD_OFFICE_STRIDE, 0x2ca, 0xffff); w16(XO + 2 * GAMEWORLD_OFFICE_STRIDE, 0x2c4, 2);
        w16(XO + 2 * GAMEWORLD_OFFICE_STRIDE, 0x2d2, 1); w16(XO + 2 * GAMEWORLD_OFFICE_STRIDE, 0x2d4, 1);
        uint8_t *A = XM, *C = XM + 2 * GAMEWORLD_MERCHANT_STRIDE;
        A[0x19] = 1; w32(A, 0, 1000000);                       /* a local, rich */
        C[0x19] = 0; w32(C, 0, 100000); w16(C, MERCH_AI, 1);  /* an outsider, short */
        /* the advisor: town 0 is Hanse with an AI mayor (merchant 1) */
        T0[TOWN_FLAGS] = 0x40; T0[TOWN_MAYOR] = 1; uint8_t *B = XM + GAMEWORLD_MERCHANT_STRIDE;
        w16(B, MERCH_AI, 1); B[0x1c] = 0x51; B[0x1d] = 0x52; B[0x19] = 0; B[0x39c] = 4;
        w32(R, 8, 800000); R[12] = 1;
        memset(xt_n, 0, sizeof xt_n); xt_nal = 0;
        career_extra_tax(&s, &g, &env);
        /* half = 400000, base = 200000: A pays 200000 + 400000·1/4 = 300000; C 200000 + 400000·3/4 = 500000 */
        EXPECT(xt_led == 800002 && rd32t(A) == 700000 && rd32t(A + 0x4bc) == 300000 && rd32t(C) == 0 && rd32t(C + 0x4bc) == 500000,
               "extra tax: shares (A %u, C %u)", rd32t(A), rd32t(C));
        /* C's rest 400000 → loans 250000 + 150000, then the type-48 event (advice: 800000 / 50000 = 16 ≥ 5 → 1) */
        EXPECT(xt_nal == 3 && rd16t(xt_al[0] + 6) == 1 && rd32t(xt_al[0] + 8) == 250000 && rd32t(xt_al[1] + 8) == 150000 &&
               xt_al[0][17] == 2 && xt_al[0][20] == 1 && rd32t(xt_al[0]) == 0x45678 + 0x700 && rd32t(xt_al[0] + 12) == 0x45600 &&
               lock == 1, "extra tax: forced loans");
        EXPECT(xt_n[0] == 2 && xt_to == 2 && rd32t(xt_chr + 8) == (500000u | 0x80000000u) && rd32t(xt_chr + 12) == 800000 &&
               xt_chr[4] == 108 && xt_chr[5] == 1, "extra tax: the chronicle 108");
        uint8_t *E = xt_al[2];
        EXPECT(rd16t(E + 6) == 48 && E[12] == 1 && E[18] == 1 && E[19] == 1 && E[20] == 0xff && E[13] == 0x51 && E[14] == 0x52 &&
               E[15] == 0 && E[17] == 4 && rd32t(E + 8) == 0x45678, "extra tax: the town event");
        /* a Hanse town: no event; 120000 → advice 5 − 2 = 3 when not Hanse */
        T1[TOWN_FLAGS] = 0x40; xt_nal = 0; w32(C, 0, 10000000);
        career_extra_tax(&s, &g, &env);
        EXPECT(xt_nal == 0, "extra tax: Hanse town, no loans, no event");
        T1[TOWN_FLAGS] = 0; w32(R, 8, 120000); xt_nal = 0;
        career_extra_tax(&s, &g, &env);
        EXPECT(xt_nal == 1 && xt_al[0][12] == 3, "extra tax: advice 3");
    }
    {   /* FUN_004e5b84 a trial (type 5) */
        static uint8_t TT[3 * GAMEWORLD_TOWN_STRIDE], TM[2 * GAMEWORLD_MERCHANT_STRIDE], R[SCHED_REC], OFF[0x100];
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.town_count = 3; g.merchant_count = 2; g.tick = 0x22334;
        trial_env_t env = { 0, tr_chron, tr_note, tr_op, tr_rand, tr_office };
        uint8_t *M = TM + GAMEWORLD_MERCHANT_STRIDE;
        M[0x1c] = 0x61; M[0x1d] = 0x62; M[0x19] = 0; w32(M, MERCH_VALUE, 2000000);
        memset(R, 0, sizeof R); w32(R, 0, 0x30005); R[8] = 1; R[9] = 2; R[11] = 1; R[16] = 1;
        tr_rv = 30001; memset(tr_n, 0, sizeof tr_n);
        int r = career_trial(R, 4, &g, 0, 0, &env);
        EXPECT(r == 1 && R[17] == 1 && rd16t(R + 18) == 30001 && rd16t(R + 20) == 30001 && rd32t(R) == ((0x30005 + (13 << 8)) | 0x80) &&
               tr_n[0] == 1 && tr_n[1] == 1 && tr_chr[4] == 25 && tr_chr[8] == 0x61 && tr_chr[10] == 1 && tr_chr[11] == 2, "trial stage 0");
        /* network game: rolls 0xffff + the op */
        R[17] = 0; r = career_trial(R, 4, &g, 4, 0, &env);
        EXPECT(r == 1 && rd16t(R + 18) == 0xffff && tr_n[2] == 1, "trial stage 0, network");
        /* acquitted: two seats held (town 1 has two) */
        TT[GAMEWORLD_TOWN_STRIDE + TOWN_SEATS] = 1; TT[GAMEWORLD_TOWN_STRIDE + TOWN_SEATS + 2] = 1; tr_n[0] = 0;
        r = career_trial(R, 4, &g, 0, 0, &env);
        EXPECT(r == 0 && TT[GAMEWORLD_TOWN_STRIDE + TOWN_SEATS] == 0xff && tr_n[0] == 1 && tr_chr[4] == 74 && rd16t(tr_chr + 8) == 0x6162 &&
               rd16t(tr_chr + 14) == 1, "trial acquitted");
        /* convicted (no seat): crime 1, +20 = 30001 → term 30001 % 21 + 30 = 30 + 13 = 43; standing −4 in town 1;
         * fine = 500·(2,000,000·43 / 500,000 + 1) = 500·173 = 86,500 → a type-1 debt */
        w16(R, 20, 30001); wf(M, MERCH_STANDING + 12, 10.0f);
        r = career_trial(R, 4, &g, 0, 0, &env);
        float st; memcpy(&st, M + MERCH_STANDING + 12, 4);
        EXPECT(r == 1 && rd16t(R + 6) == 1 && rd32t(R + 8) == 86500 && R[17] == 1 && R[20] == 1 && R[16] == 0xff && st == 6.0f &&
               tr_chr[4] == 75 && rd16t(tr_chr + 10) == 173, "trial convicted: fine %u, standing %g", rd32t(R + 8), st);
        /* crime 15 → jail: term (+20 & 7) + 10 = (30001 & 7) + 10 = 11; +0x608 bit town 2; type 55 */
        memset(R, 0, sizeof R); w32(R, 0, 0x40000); R[8] = 1; R[9] = 2; R[11] = 1; R[16] = 15; R[17] = 1; w16(R, 18, 0); w16(R, 20, 30001);
        r = career_trial(R, 4, &g, 0, 0, &env);
        EXPECT(r == 1 && rd16t(R + 6) == 55 && rd32t(R + 8) == 2 && rd32t(R + 12) == 1 && (rd32t(M + MERCH_JAILED) & 4) &&
               rd32t(R) == 0x40000 + 0x700 * 11 && tr_chr[8] == 2 && tr_chr[10] == 2 && tr_chr[11] == 11, "trial jail");
        /* goods fine: home town 0 flags 0x20000 | good 3 (barrel) << 18, the office pays */
        memset(R, 0, sizeof R); w32(R, 0, 0x40000); R[8] = 1; R[9] = 2; R[11] = 1; R[16] = 2; R[17] = 1; w16(R, 20, 5);
        w32(TT, TOWN_FLAGS, 0x20000 | (3u << 18)); tr_off = OFF; w32(OFF, 4 + 12, 10000000);
        r = career_trial(R, 4, &g, 0, 0, &env);
        /* term 5 % 7 + 2 = 7; fine 500·(2,000,000·7/500,000 + 1) = 14,500; x = ftol(14500 / 0.174) = 83333 → −133 → 83200; F = 416 */
        EXPECT(r == 0 && R[17] == 2 && rd32t(OFF + 16) == 10000000 - 83200 && tr_chr[10] == 3 && tr_chr[11] == (uint8_t)416,
               "trial goods fine: stock %u", rd32t(OFF + 16));
    }
    {   /* FUN_004db4e0 a loan / debt (type 1) + FUN_004f6570 the collection */
        static uint8_t DT[2 * GAMEWORLD_TOWN_STRIDE], DM[3 * GAMEWORLD_MERCHANT_STRIDE], DS[2 * SHIP_REC_SIZE], DO[0x100], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = DT; g.merchants = DM; g.town_count = 2; g.merchant_count = 3;
        debt_env_t env = { 0, db_chron, db_note, db_office, db_price, db_seized };
        uint8_t *B = DM + GAMEWORLD_MERCHANT_STRIDE, *L = DM + 2 * GAMEWORLD_MERCHANT_STRIDE;
        /* the town as lender, B pays in full from money */
        memset(R, 0, sizeof R); w32(R, 0, 0x1000); w32(R, 8, 30000); R[16] = 0xff; R[17] = 1; R[20] = 1; B[0x19] = 1;
        w32(B, 0, 50000); w16(B, MERCH_SHIP_HEAD, 0xffff); memset(db_n, 0, sizeof db_n);
        int r = career_debt(R, 7, &g, DS, 2, &env);
        EXPECT(r == 0 && rd32t(B) == 20000 && db_n[0] == 1 && db_chr[4] == 19 && db_chr[11] == 1 && rd32t(db_chr + 12) == 30000, "debt: paid from money");
        /* money 70000 (low word 4464), the rest from the office: good 23 stock 500 → 5000 → overpaid; then a lender merchant */
        w32(R, 8, 72000); w32(B, 0, 70000); db_off = DO; w32(DO, 4 + 4 * 23, 500); w32(L, 0, 0); R[16] = 2;
        r = career_debt(R, 7, &g, DS, 2, &env);
        EXPECT(r == 0 && rd32t(DO + 4 + 92) == 0 && rd32t(DT + GAMEWORLD_TOWN_STRIDE + 4 + 92) == 500 && rd32t(B) == 3000 &&
               db_chr[10] == 1 && db_chr[11] == 1 && rd32t(db_chr + 12) == (70000u & 0xffff) + 5000 - 3000 && db_n[1] == 1 && db_flag == 0 &&
               rd32t(L) == 72000, "debt: office seized, overpay refunded (B %d, sum %u)", (int)rd32t(B), rd32t(db_chr + 12));
        /* nothing to seize, a human borrower, the town lender: the rest stays, due + 10 days */
        db_off = 0; w32(B, 0, 0); w32(R, 8, 1000); R[16] = 0xff; w32(R, 0, 0x1000); memset(db_n, 0, sizeof db_n);
        r = career_debt(R, 7, &g, DS, 2, &env);
        EXPECT(r == 1 && rd32t(R + 8) == 1000 && rd32t(R) == 0x1a00 && db_n[0] == 0, "debt: nothing, kept");
        /* the ship: docked in town 1, status 0, 50 of good 2 → 500 */
        w16(B, MERCH_SHIP_HEAD, 0); w16(DS, 4, 0xffff); DS[0x39] = 1; w32(DS, 0x54 + 8, 50); w16(DS, 0x15e, 0x4242);
        r = career_debt(R, 7, &g, DS, 2, &env);
        EXPECT(r == 1 && rd32t(R + 8) == 500 && db_n[2] == 1 && db_chr[10] == 2 && rd16t(db_chr + 8) == 0x4242 && rd32t(DS + 0x5c) == 0, "debt: ship cargo seized");
        /* the reminder (+18): chronicle 18 to a human borrower, +18 := 0 */
        R[18] = 1; w32(R, 12, (365u * 1349 + 40) << 8); memset(db_n, 0, sizeof db_n);
        r = career_debt(R, 7, &g, DS, 2, &env);
        EXPECT(r == 1 && R[18] == 0 && db_chr[4] == 18 && rd16t(db_chr + 10) == 1349 && db_chr[12] == 2 && db_chr[14] == 10, "debt: reminder %u %u %u",
               rd16t(db_chr + 10), db_chr[12], db_chr[14]);
    }
    {   /* FUN_004db330 immigrants (type 0) */
        static uint8_t IT[5 * GAMEWORLD_TOWN_STRIDE], SITES[5 * 52], R[SCHED_REC];
        uint8_t ROWS[5] = { 0, 1, 2, 3, 4 };
        gameworld_t g = { 0 };
        g.towns = IT; g.town_count = 5;
        /* site y: town 0 far, towns 1..4 at distance 0, 100², 10², 50² from (0, 1500) */
        int32_t ys[5] = { 0, 1500, 1400, 1490, 1450 };
        for (int i = 0; i < 5; i++) { w32(SITES + 52 * i, 4, (uint32_t)ys[i]); w32(IT + i * GAMEWORLD_TOWN_STRIDE, 0x1c, 1000); w32(IT + i * GAMEWORLD_TOWN_STRIDE, 0x328, 50); }
        immigrants_env_t env = { 0, im_rand, im_op };
        memset(R, 0, sizeof R); w32(R, 0, 0x10000); w32(R, 12, 30); R[16] = 2;
        im_r[0] = 0x7ff; im_r[1] = 2; im_ri = 0;
        int r = career_immigrants(R, &g, ROWS, SITES, 0, 0, &env);
        /* the 4 nearest by distance: 1 (0), 3 (100), 4 (2500), 2 (10000) → slot 2 = town 4 */
        EXPECT(r == 1 && rd32t(IT + 2 * GAMEWORLD_TOWN_STRIDE + 0x1c) == 1030 && rd16t(IT + 2 * GAMEWORLD_TOWN_STRIDE + 0x996) == 1 &&
               rd32t(R + 12) == 40 * 250 - 5030 && rd32t(R + 8) == 0x10000 + 0xa00 + 0x3ff && R[16] == 4 && rd32t(R) == rd32t(R + 8),
               "immigrants: +12 %u, town %u", rd32t(R + 12), R[16]);
        im_ops = 0; im_ri = 0;
        EXPECT(career_immigrants(R, &g, ROWS, SITES, 4, 0, &env) == 0 && im_ops == 1, "immigrants: network op");
    }
    {   /* the small scheduler cases: 2, 4, 11, 20 */
        static uint8_t ST[3 * GAMEWORLD_TOWN_STRIDE], SM[2 * GAMEWORLD_MERCHANT_STRIDE], P[2 * SCHED_REC];
        uint8_t *pp = P; int32_t lock = 1; uint16_t hd = 1;
        sched_ref_t s = { &pp, &lock, &hd };
        gameworld_t g = { 0 };
        g.towns = ST; g.merchants = SM; g.town_count = 3; g.merchant_count = 2; g.tick = 0x50000;
        election_env_t ee = { 0, sm_elect };
        uint8_t *R = P + SCHED_REC;
        w16(R, 8, 100); R[14] = 1; memset(sm_n, 0, sizeof sm_n);
        career_election_sched(&s, 99, 1349, &g, &ee);
        EXPECT(sm_n[0] == 0 && rd32t(R) == (((100u + 365u * 1349) << 8) | 0xfa), "election: before the day");
        career_election_sched(&s, 100, 1349, &g, &ee);
        EXPECT(sm_n[0] == 1 && lock == 1 && rd32t(R) == (((100u + 365u * 1350) << 8) | 0xfa), "election: the day");
        w16(R, 8, 400); w32(R, 0, (365u * 1349 + 40) << 8);
        career_election_sched(&s, 10, 1349, &g, &ee);
        EXPECT(rd16t(R + 8) == 40 && R[15] == 10 && R[16] == 2, "election: the day recomputed");
        /* type 4 */
        ai_turn_env_t ae = { 0, sm_prep, sm_think };
        w16(R, 8, 1); w16(SM + GAMEWORLD_MERCHANT_STRIDE, MERCH_AI, 9); w32(R, 0, 0x4ff00);
        EXPECT(career_ai_turn(&pp, 1, 5, &g, &ae) == 1 && sm_n[1] == 1 && sm_n[2] == 1 && rd32t(R) == 0x50200, "ai turn");
        w16(SM + GAMEWORLD_MERCHANT_STRIDE, MERCH_AI, 0); w32(R, 0, 0x10000);
        EXPECT(career_ai_turn(&pp, 1, 5, &g, &ae) == 1 && rd32t(R) == 0x50001, "ai turn: human, clamped to now + 1");
        /* type 11 */
        ai_offer_env_t oe = { 0, sm_try };
        uint8_t *M1 = SM + GAMEWORLD_MERCHANT_STRIDE;
        w32(M1, 0, 40000); M1[0x19] = 2; w32(R, 0, 0x1000); w16(R, 8, 1); w32(R, 12, 0x3); w16(R, 16, 1); w16(R, 18, 0xff);
        sm_n[3] = 0; sm_try_ok = 0;
        EXPECT(career_ai_offer(R, &g, &oe) == 1 && sm_n[3] == 2 && rd16t(R + 16) == 0 && rd32t(R) == 0x1100, "ai offer: none, left 1 → 0");
        EXPECT(career_ai_offer(R, &g, &oe) == 0 && (int16_t)rd16t(R + 16) == -1, "ai offer: left 0 → free");
        sm_try_ok = 1; w16(R, 16, 3);
        EXPECT(career_ai_offer(R, &g, &oe) == 0, "ai offer: success → free");
        /* type 20 */
        reminder_env_t re = { 0, db_note, sm_rand };
        w16(R, 12, 1); w32(R, 8, 0x1000); w32(R, 0, 0x1200); db_n[1] = 0;
        EXPECT(career_reminder(R, &g, &re) == 1 && db_n[1] == 1 && rd32t(R + 8) == 0x1200 && rd32t(R) == 0x1305, "reminder: sent");
        w32(R, 0, 0x1250);
        EXPECT(career_reminder(R, &g, &re) == 1 && rd32t(R) == 0x1200 + 0x100 + 5, "reminder: early");
    }
    {   /* FUN_004dda40 the 10-day world tick (type 3) */
        static uint8_t WM[8 * GAMEWORLD_MERCHANT_STRIDE], P[SCHED_REC];
        uint8_t *pp = P;
        gameworld_t g = { 0 };
        g.merchants = WM; g.merchant_count = 8; g.town_count = 3;
        world10_env_t env = { 0, w10_call, w10_child, w10_rand, im_op };
        w32(P, 8, 2); w10_n = 0; w10_children = 0; w10_child_ok = 0;
        career_world_tick10(&pp, 0, 20, 0, &g, 0, 0, &env);
        /* counter 2 → 3 → 0 (0x4dca90); no 0x4dd400 (day 20); the lottery: start 5 % 8, tries 5..9 = 5 children */
        EXPECT(rd32t(P + 8) == 0 && w10_n == 10 && w10_calls[0] == 0x4d6780u && w10_calls[3] == 0x4dc800u && w10_calls[7] == 0x4dca90u &&
               w10_calls[8] == 0x4dd530u && w10_children == 5, "world10: %d calls, %d children", w10_n, w10_children);
        w10_n = 0;
        career_world_tick10(&pp, 0, 5, 1, &g, 0, 0, &env);
        EXPECT(w10_n == 5 && w10_calls[3] == 0x4dcbf0u && w10_calls[4] == 0x4dd400u, "world10: solo flag 1");
    }
    {   /* FUN_004e23a4 a feast (type 7) */
        static uint8_t FT[2 * GAMEWORLD_TOWN_STRIDE], FM[2 * GAMEWORLD_MERCHANT_STRIDE], FO[0x100], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = FT; g.merchants = FM; g.town_count = 2; g.merchant_count = 2; g.tick = 0x777;
        feast_env_t env = { 0, fe_office, fe_rep, fe_eat, fe_gain_f, db_chron, db_note, fe_letter };
        uint8_t *T1 = FT + GAMEWORLD_TOWN_STRIDE;
        w32(T1, 0x2d4, 3500);          /* pct 42 → guests 1470 */
        w32(FO, 4, 4410); w32(FO, 8, 2940); w32(FO, 12, 2939); w32(FO, 32, 2940);   /* goods 0, 1, (2 short), 7 */
        memset(R, 0, sizeof R); w32(R, 8, 1); w32(R, 12, 1); w32(R, 16, 1);
        fe_off = FO; memset(fe_n, 0, sizeof fe_n); db_n[1] = 0;
        career_feast(R, &g, 1, 0, &env);
        /* served 3 → s = 42·3/6 = 21 → eaten 3500·21/100 = 735; gain 1; town +0x2d0 = now; notice + letter */
        EXPECT(fe_eaten == 735 && fe_gain == 1 && rd32t(T1 + 0x2d0) == 0x777 && db_chr[4] == 36 && rd16t(db_chr + 10) == 735 &&
               db_n[1] == 1 && fe_n[2] == 1, "feast: eaten %u gain %u", fe_eaten, fe_gain);
        fe_off = 0; fe_n[0] = 0;
        career_feast(R, &g, 1, 0, &env);
        EXPECT(fe_n[0] == 0, "feast: no office, nothing");
    }
    {   /* FUN_004e7a14 a pending agreement (type 19) */
        static uint8_t AM[2 * GAMEWORLD_MERCHANT_STRIDE], CH[4 * 16], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.merchants = AM; g.merchant_count = 2;
        agreement_env_t env = { 0, ag_rm, ag_find, ag_drop };
        w16(AM, 10, 0); w16(AM + GAMEWORLD_MERCHANT_STRIDE, 10, 1);
        CH[4] = 30; w16(CH, 6, 0xffff); w32(CH, 8, 77); w16(CH, 12, 0); w16(CH, 14, 1);
        CH[16 + 4] = 31; w16(CH + 16, 6, 0xffff); w32(CH + 16, 8, 77); w16(CH + 16, 12, 0); w16(CH + 16, 14, 1);
        memset(R, 0, sizeof R); w32(R, 8, 77); w32(R, 16, 0); w32(R, 20, 1); w32(R, 0, 0x100);
        ag_found = 1; memset(ag_n, 0, sizeof ag_n);
        EXPECT(career_agreement(R, &g, CH, 4, 1, &env) == 1 && rd32t(R) == 0x140, "agreement: all three → +64");
        ag_found = 0;
        EXPECT(career_agreement(R, &g, CH, 4, 1, &env) == 0 && ag_n[0] == 2 && ag_n[2] == 0, "agreement: no deal → entries removed");
        ag_found = 1; CH[16 + 4] = 32; memset(ag_n, 0, sizeof ag_n);
        EXPECT(career_agreement(R, &g, CH, 4, 1, &env) == 0 && ag_n[0] == 1 && ag_n[2] == 1, "agreement: B's entry gone → A's + the deal removed");
    }
    {   /* FUN_004e2bc4 an AI bidder (type 45) */
        static uint8_t P[3 * SCHED_REC];
        gameworld_t g = { 0 };
        g.merchant_count = 4; g.tick = 0x1000;
        uint8_t *R = P, *A = P + 2 * SCHED_REC;
        w32(R, 0, 0x1000); w32(R, 8, 5000); w16(R, 12, 2); w16(R, 14, 9); R[16] = 3; R[17] = 0x55;
        w32(A, 0, 0x2000); w16(A, 6, 54); A[21] = 0x55; A[20] = 5; w16(A, 8, 9); w16(A, 14, 4000); w16(A, 16, 500); A[23] = 1;
        EXPECT(career_ai_bid(P, 0, 3, &g) == 1 && rd16t(A + 14) == 4500 && A[23] == 3 && A[20] == 4 && rd32t(R) == 0x1001, "ai bid: takes the bid");
        EXPECT(career_ai_bid(P, 0, 3, &g) == 1 && rd16t(A + 14) == 4500 && rd32t(R) == 0x1002, "ai bid: 5000 ≤ the limit, we lead: due + 1");
        w32(R, 8, 4999);
        EXPECT(career_ai_bid(P, 0, 3, &g) == 0, "ai bid: over the limit → 0");
    }
    {   /* FUN_004e4984 (type 13), FUN_004e2144 (type 6) */
        static uint8_t R[SCHED_REC], YT[GAMEWORLD_TOWN_STRIDE], YS[2 * SHIP_REC_SIZE];
        daily13_env_t de = { 0, d13_call };
        memset(R, 0, sizeof R); w32(R, 0, 0x100); d13_n = 0;
        career_daily13(R, 120, 0, &de);   /* summer: 0x4f34a4, 120 % 4 == 0: 0x4f3354, 120 % 3 == 0: 0x4e3f44, 0x4f3264 */
        EXPECT(d13_n == 4 && d13_calls[0] == 0x4f34a4u && d13_calls[2] == 0x4e3f44u && rd32t(R) == 0x200 && rd32t(R + 8) == 1, "daily13: summer");
        d13_n = 0;
        career_daily13(R, 1, 0, &de);     /* winter: 0x4e45c4, (1 + 2) % 3 == 0: 0x4e43e4, 0x4f3264 */
        EXPECT(d13_n == 3 && d13_calls[0] == 0x4e45c4u && d13_calls[1] == 0x4e43e4u, "daily13: winter");
        gameworld_t g = { 0 };
        g.towns = YT; g.town_count = 1;
        yards_env_t ye = { 0, db_chron };
        w16(YT, 0x81c, 0); w16(YS, 6, 1); w32(YS, 0x10, 30000); w16(YS + SHIP_REC_SIZE, 6, 0xffff); w32(YS + SHIP_REC_SIZE, 0x10, 10000);
        w32(YT, 0x814, 39200); w32(YT, 0x810, 300000); wf(YT, 0x818, 26.0f);
        memset(YT + 0x824, 0xff, 4);
        career_yards_monthly(&g, YS, 2, &ye);
        float avg; memcpy(&avg, YT + 0x818, 4);
        /* iv = 40000/2000 + 39200/19600 = 22; avg = 22/26 + 26·0.96153843 ≈ 25.846; +0x810 = 339200: levels −1 → 0 */
        EXPECT(rd32t(YT + 0x810) == 339200 && rd32t(YT + 0x814) == 0 && avg > 25.84f && avg < 25.85f && YT[0x824] == 0 && YT[0x827] == 0xff,
               "yards: avg %g", avg);
    }
    {   /* FUN_004e2634 the pirate spawner (type 8) */
        static uint8_t PT[5 * GAMEWORLD_TOWN_STRIDE], PM[1 * GAMEWORLD_MERCHANT_STRIDE], PS[SHIP_REC_SIZE], R[SCHED_REC];
        uint8_t *sd = 0, *sp = PS, *cp = 0, *fl[5] = { 0 };
        uint16_t nside = 10, nships = 1, nconv = 0;
        ships_ref_t sh = { &sd, &sp, &cp, fl, &nside, &nships, &nconv, 0 };
        gameworld_t g = { 0 };
        g.towns = PT; g.merchants = PM; g.town_count = 5; g.merchant_count = 1;
        pirates_env_t env = { 0, ps_capa, ps_capb, ps_spawn };
        w16(PM, MERCH_SHIP_HEAD, 0xffff);
        memset(R, 0, sizeof R); w32(R, 0, 0x1000);
        /* captain_a 99 ≥ 10 → bit 0 clear (i = 0); captain_b 99 > 10 → bit 1 clear (k = 0) → spawn kind 1; then i = 0 ≤ lim → kind 0 */
        ps_spawns = 0;
        career_pirate_spawn(R, &g, &sh, &env);
        EXPECT(ps_spawns == 2 && ps_spawn_kind == 0 && rd32t(R + 20) == 4 && rd32t(R + 16) == 4 && rd32t(R + 12) == 3 && rd32t(R + 8) == 3 &&
               rd32t(R) == 0x1200, "pirates: spawns %d, cursors %u %u", ps_spawns, rd32t(R + 16), rd32t(R + 8));
        /* every town has a captain (bit 0) → i = 5, not < 8; lim = 0 → 5 > 0 and > 1 → due += 0x400 */
        ps_a = 1; ps_b = 1; ps_spawns = 0;
        career_pirate_spawn(R, &g, &sh, &env);
        EXPECT(ps_spawns == 0 && rd32t(R) == 0x1600, "pirates: enough, due + 0x400");
    }
    {   /* FUN_004dea20 the pacing rescale (type 44) */
        static uint8_t TT[2 * GAMEWORLD_TOWN_STRIDE], TM[1 * GAMEWORLD_MERCHANT_STRIDE], TO[1 * GAMEWORLD_OFFICE_STRIDE], IT[2 * 20], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.offices = TO; g.town_count = 2; g.merchant_count = 1; g.offices_count = 1;
        w32(TT, 0x2d4, 4000); w32(TT + GAMEWORLD_TOWN_STRIDE, 0x2d4, 5999);       /* pop 1 + 9999 = 10000 → 11,059 */
        w32(TM, 0x474, 1000); w16(TM, 0xc, 0); w16(TO, 0x2c8, 0xffff); w16(TO, 0x2cc, 0);
        w16(IT, 4, 100); w16(IT, 8, 1); w16(IT + 20, 4, 24); w16(IT + 20, 8, 0xffff);
        memset(R, 0, sizeof R); w32(R, 8, 999);
        career_time_scale(R, &g, IT, 2, 0);
        /* w = 1124; v = (1124 << 10) / 1000 = 1150 > 0x400 → +12 = (11059 << 10) / 1150 = 9847 */
        EXPECT(rd32t(R + 8) == 1124 && rd32t(R + 12) == (11059u << 10) / 1150u, "time scale: %u", rd32t(R + 12));
        w32(R, 8, 0);
        career_time_scale(R, &g, IT, 2, 0);   /* v = 1124 << 10 > 0x600 → ·2/3 >> 10 */
        EXPECT(rd32t(R + 12) == (uint32_t)(((uint64_t)(11059u << 10) * 0xaaaaaaabu) >> 32) >> 10, "time scale: the 2/3 branch");
    }
    {   /* FUN_004de790 an AI merchant short of ships orders one (type 43) */
        static uint8_t TT[3 * GAMEWORLD_TOWN_STRIDE], TM[3 * GAMEWORLD_MERCHANT_STRIDE], SH[4 * 0x180], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.town_count = 3; g.merchant_count = 3;
        w32(TT, 0x2d4, 5000); w32(TT + GAMEWORLD_TOWN_STRIDE, 0x2d4, 5000); w32(TT + 2 * GAMEWORLD_TOWN_STRIDE, 0x2d4, 5000);
        /* m0 human: +0x478 = 2; m1 AI with 2 ships; m2 AI with 1 ship (the candidate), home town 1, money 50,000 */
        w16(TM, 8, 0); w16(TM, 0x478, 2);
        uint8_t *m1 = TM + GAMEWORLD_MERCHANT_STRIDE, *m2 = TM + 2 * GAMEWORLD_MERCHANT_STRIDE;
        w16(m1, 8, 1); w16(m1, 0xe, 0); w16(SH, 4, 1); w16(SH + 0x180, 4, 0xffff);
        w16(m2, 8, 1); w16(m2, 0xe, 2); w16(SH + 2 * 0x180, 4, 0xffff); w32(m2, 0, 50000); m2[0x19] = 1;
        TT[GAMEWORLD_TOWN_STRIDE + 0x824 + 3] = 0xff;   /* no level-3 yard at home → kind 2 */
        af_town = 2; af_calls = 0; af_ops = 0;
        ai_fleet_env_t env = { 0, af_pick, af_submit };
        memset(R, 0, sizeof R);
        career_ai_fleet(R, &g, SH, 4, 0, &env);   /* S = 5, 2000 < 15000 */
        EXPECT(rd32t(R) == 0x2400 && af_ops == 1 && af_op[0] == 44 && af_op[1] == 2 && af_op[2] == 2 && af_op[3] == 2 &&
               af_op[4] == 1 && af_calls == 2, "ai fleet: op %u %u %u %u, calls %d", af_op[0], af_op[1], af_op[2], af_op[3], af_calls);
        af_town = 9; af_calls = 0; af_ops = 0;   /* no yard anywhere: 3 tries, no op */
        career_ai_fleet(R, &g, SH, 4, 0, &env);
        EXPECT(rd32t(R) == 0x4800 && af_ops == 0 && af_calls == 3, "ai fleet: none found");
        w32(TT, 0x2d4, 0);                          /* 400·5 = 2000 ≥ 10000? no; drop more */
        w32(TT + GAMEWORLD_TOWN_STRIDE, 0x2d4, 0); w32(TT + 2 * GAMEWORLD_TOWN_STRIDE, 0x2d4, 2000);
        af_calls = 0;
        career_ai_fleet(R, &g, SH, 4, 0, &env);
        EXPECT(rd32t(R) == 0x5d00 && af_calls == 0, "ai fleet: enough ships, due + 0x1500");
    }
    {   /* FUN_004de4f0 an AI merchant founds an office (type 42) */
        static uint8_t TT[2 * GAMEWORLD_TOWN_STRIDE], TM[3 * GAMEWORLD_MERCHANT_STRIDE], TO[3 * GAMEWORLD_OFFICE_STRIDE], IT[2 * 20], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.offices = TO; g.town_count = 2; g.merchant_count = 3; g.offices_count = 3;
        uint8_t *m1 = TM + GAMEWORLD_MERCHANT_STRIDE, *m2 = TM + 2 * GAMEWORLD_MERCHANT_STRIDE;
        w32(TM, 0, 900000); w16(TM, 8, 0); w16(TM, 0xc, 0xffff);                    /* human: never */
        w32(m1, 0, 100000); w16(m1, 8, 1); w16(m1, 0xc, 0xffff);                    /* no office: r = 100,000 */
        w32(m2, 0, 150000); w16(m2, 8, 1); w16(m2, 0xc, 1);                         /* 2 offices: r = 75,000 */
        w16(TO + GAMEWORLD_OFFICE_STRIDE, 0x2c8, 2); w16(TO + 2 * GAMEWORLD_OFFICE_STRIDE, 0x2c8, 0xffff);
        /* town 0: Hanse, one AI office (m2) with items a = 70, b = 100 → 10 ≥ 10 ok, 3 wares > 1000 → 3000 / 1 */
        w32(TT, 0x76c, 0x100); w16(TT, 0x784, 1); w16(TO + GAMEWORLD_OFFICE_STRIDE, 0x2ca, 0xffff);
        w16(TO + GAMEWORLD_OFFICE_STRIDE, 0x2c4, 2); w16(TO + GAMEWORLD_OFFICE_STRIDE, 0x2cc, 0);
        w16(IT, 4, 70); w16(IT, 0xc, 100); w16(IT, 8, 0xffff);
        for (int k = 0; k < 3; k++) w16(TT, 0x878 + 16 * k, 1001);
        /* town 1: Hanse, no offices, 2 wares > 1000 → 2000 */
        uint8_t *t1 = TT + GAMEWORLD_TOWN_STRIDE;
        w32(t1, 0x76c, 0x100); w16(t1, 0x784, 0xffff); w16(t1, 0x878, 5000); w16(t1, 0x878 + 16, 5000);
        ao_m = ao_t = 0xffff;
        ai_office_env_t env = { 0, ao_found };
        memset(R, 0, sizeof R);
        career_ai_office(R, &g, IT, 1, &env);
        EXPECT(ao_m == 1 && ao_t == 0 && rd32t(R) == 72u * 121u, "ai office: m %u town %u due %u", ao_m, ao_t, rd32t(R));
        w16(IT, 4, 69);                                                             /* 9 < 10 → town 0 skipped */
        memset(R, 0, sizeof R);
        career_ai_office(R, &g, IT, 1, &env);
        EXPECT(ao_m == 1 && ao_t == 1 && rd32t(R) == 72u * 122u, "ai office: town 1");
        w32(m1, 0, 30000); w32(m2, 0, 70000);                                       /* 35,000 < 40,000 */
        ao_m = 0xffff; memset(R, 0, sizeof R);
        career_ai_office(R, &g, IT, 1, &env);
        EXPECT(ao_m == 0xffff && rd32t(R) == 0x1500, "ai office: nobody rich enough");
    }
    {   /* FUN_004e8e24 the loan desks' offers (type 25) */
        static uint8_t TT[2 * GAMEWORLD_TOWN_STRIDE], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = TT; g.town_count = 2; g.merchant_count = 5;
        w16(TT, 0x9ca, 1); w16(TT, 0x9dc, 1); w16(TT, 0x9dc + 6, 1);              /* town 0: offer 1, applicant 2 free */
        w16(TT, 0x2d8, 1000); w32(TT, 0x2dc, 600);                                  /* w = 1300 */
        lo_n = 0; lo_r = 0;
        loan_offers_env_t env = { 0, lo_rand, lo_submit };
        memset(R, 0, sizeof R); R[8] = 1;                                           /* the cursor steps 1 → 2 → wraps to 0 */
        career_loan_offers(R, &g, 50, 0, 0, 7, 9, &env);                            /* q = 2, n = 3 */
        EXPECT(rd32t(R) == 128 + 3 + 16 && lo_n == 2 && R[8] == 0, "loan offers: due %u, ops %d", rd32t(R), lo_n);
        /* op 1 = town 0 offer slot 1: rand 1..7 → b1 = 1 % 7, b2 = 2 % 9, w = 1300 + (3 & 0x7ff) + 4000 = 5303 (·2 first:
         * 2600 + 3 + 4000 = 6603), b3 = (4 & 7) + 12 = 16, b0 = 6603 / 5000 + 5 % 5 − 2 → clamp 0 */
        EXPECT(lo_ops[0][0] == 123 && lo_ops[0][4] == 0x100 && lo_ops[0][1] == (16u << 24 | 2u << 16 | 1u << 8 | 0u) &&
               (lo_ops[0][2] & 0xffff) == 6603, "loan offers: roll %08x %u", lo_ops[0][1], lo_ops[0][2] & 0xffff);
        EXPECT(lo_ops[1][4] == 0x500, "loan offers: applicant slot 2 → sel %x", lo_ops[1][4]);
        lo_n = 0; memset(R, 0, sizeof R);
        career_loan_offers(R, &g, 50, 1, 0, 7, 9, &env);
        EXPECT(lo_n == 0 && R[8] == 0, "loan offers: ops gate");
        g.merchant_count = 2; lo_n = 0; R[8] = 5;
        career_loan_offers(R, &g, 0, 0, 0, 7, 9, &env);
        EXPECT(lo_n == 0 && R[8] == 5, "loan offers: merchants ≤ towns → nothing");
    }
    {   /* FUN_004e63e4 a ship's delivery job (type 16) */
        static uint8_t TM[2 * GAMEWORLD_MERCHANT_STRIDE], SHP[2 * 0x180], CV[60], POOL[4 * SCHED_REC];
        static uint8_t *ships_p = SHP, *conv_p = CV; static uint16_t nsh = 2, ncv = 1;
        gameworld_t g = { 0 };
        g.merchants = TM; g.merchant_count = 2; g.town_count = 5; g.tick = 0x10000;
        ships_ref_t sh = { 0 }; sh.ships = &ships_p; sh.convoys = &conv_p; sh.ship_count = &nsh; sh.convoy_count = &ncv;
        uint8_t *rec = POOL;                                    /* head 0, next 0xffff */
        w16(rec, 4, 0xffff); w16(rec, 6, 16); w16(rec, 8, 1); rec[10] = 7; rec[11] = 3; w16(rec, 12, 1000);
        uint8_t *s1 = SHP + 0x180;
        s1[0] = 1; s1[0x39] = 3; w16(s1, 0x134, 5); s1[0x157] = 2; w16(s1, 8, 0);
        dv_n = 0;
        delivery_env_t env = { 0, dv_chron };
        w32(rec, 16, 0x10000 - 0x150);                                                  /* late: k = 2 → 3/5 */
        int r = career_delivery(POOL, 0, 4, rec, &g, &sh, &env);
        EXPECT(r == 0 && dv_n == 1 && dv_to == 1 && rd16t(dv_rec + 8) == 1 && rd16t(dv_rec + 0xa) == 600 && rd16t(dv_rec + 0xc) == 7 &&
               rd32t(TM + GAMEWORLD_MERCHANT_STRIDE) == 600 && s1[0x157] == 1 && (rd16t(s1 + 0x3c) & 4) && (rd32t(CV + 24) & 4),
               "delivery: late pay %u", rd16t(dv_rec + 0xa));
        w16(s1, 0x134, 3); w16(s1, 0x138, 70); w32(rec, 0, 0);
        r = career_delivery(POOL, 0, 4, rec, &g, &sh, &env);
        EXPECT(r == 1 && rd32t(rec) == 1, "delivery: unloading, due + 1");
        s1[0x39] = 2; w32(rec, 16, 0x10000); w32(rec, 0, 0);
        r = career_delivery(POOL, 0, 4, rec, &g, &sh, &env);
        EXPECT(r == 1 && rd32t(rec) == 256, "delivery: elsewhere, not due");
        s1[0x39] = 9; w16(s1, 0x134, 17);                                               /* sunk at sea, a twin record → 0, no dec */
        w16(rec, 4, 1); w16(POOL + SCHED_REC, 4, 0xffff); w16(POOL + SCHED_REC, 6, 16); w16(POOL + SCHED_REC, 8, 1);
        r = career_delivery(POOL, 0, 4, rec, &g, &sh, &env);
        EXPECT(r == 0 && s1[0x157] == 1, "delivery: twin record keeps the count");
    }
    {   /* FUN_004db7c0 the towns' shortages (type 34) */
        static uint8_t TT[2 * GAMEWORLD_TOWN_STRIDE], R[SCHED_REC], NE[84];
        gameworld_t g = { 0 };
        g.towns = TT; g.town_count = 2; g.tick = 0x5000;
        uint8_t *t1 = TT + GAMEWORLD_TOWN_STRIDE;
        /* town 1 lacks ware 3 (list bit 1): stock 0, +0xc4 0, +0x4f0 + 12 = 30,000; town 0 has everything */
        for (int w = 0; w < 20; w++) { w32(TT, 4 + 4 * w, 100); w32(t1, 4 + 4 * w, 100); }
        w32(t1, 4 + 12, 0); w32(t1, 0x4f0 + 12, 30000); w32(t1, 0x4f0 + 48, 4000); t1[0x2c4] = 2;
        w32(t1, 0x2d4, 5); w32(t1, 0x314, 2); w32(t1, 0x310, 1); w32(TT, 0x2d4, 6);
        memset(R, 0, sizeof R); w32(R, 8, 0); w32(R, 12, 1);     /* cursor 0 → 1 → 2 (≥ 2: → 3 … wraps mod 53) */
        memset(NE, 0, sizeof NE);
        career_shortages(R, &g, 2, NE);
        uint32_t u = econ_barrel_flag[3] ? 200u : 2000u;
        int32_t iv = (int32_t)(u * (3 + 5 + 2 + 1 + 180));
        int32_t p = x87_ftol((long double)spill32((long double)iv) * (long double)econ_base_price[3] * (long double)0.0099999998f);
        int32_t sv = (4000 >> 1) + 4000;
        EXPECT(NE[0] == 1 && NE[1] == 3 && NE[2] == ((1 & 3) < ((1 + 2) & 3)) && rd32t(NE + 8) == (uint32_t)(p < 1 ? 1 : p) &&
               NE[3] == (uint8_t)(econ_barrel_flag[3] ? sv / 200 : sv / 2000) && NE[12] == 1 && NE[13] == 3 && NE[72] == 1 && rd32t(NE + 80) == (uint32_t)(170 * (p < 1 ? 1 : p)) / 220u,
               "shortages: entry %u %u %u price %u", NE[0], NE[1], NE[3], rd32t(NE + 8));
        EXPECT(rd16t(t1 + 0x2c4) == 2 && rd16t(TT + 0x2c4) == 0 && rd32t(R) == ((6u & 3) + 7) << 8, "shortages: masks %x, due %u",
               rd16t(t1 + 0x2c4), rd32t(R));
    }
    {   /* FUN_004e8234 the marriage broker (type 22) */
        static uint8_t TT[10 * GAMEWORLD_TOWN_STRIDE], TM[2 * GAMEWORLD_MERCHANT_STRIDE], LT[2 * 16], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.town_count = 10; g.merchant_count = 2; g.tick = 1000u << 8; g.clockword = 0x10005;
        for (int i = 0; i < 2; i++) {
            uint8_t *mm = TM + i * GAMEWORLD_MERCHANT_STRIDE;
            mm[0x31] = 0xff; w32(mm, 0x28, 0xffffffffu); w32(mm, 0x2c, 0xffffffffu); w32(mm, 0x46c, 400000); w16(mm, 0xa, 0xffff);
        }
        w16(TM + GAMEWORLD_MERCHANT_STRIDE, 8, 1);                      /* merchant 1 AI: nothing */
        w32(TT, 0x14, 0x1f); w32(TT, 0x20c8, 7);                         /* need 15 + 7 = 22 ≤ 30 + 10 */
        memset(R, 0, sizeof R); w16(R, 8, 7); w16(R, 10, 5); w16(R, 12, 9); R[14] = 8; w32(R, 0, 50);
        dv_n = 0;
        broker_env_t env = { 0, dv_chron };
        career_marriage_broker(R, &g, LT, 2, 4, 6, 3, &env);
        /* k = 9 → 1: +5 = 7 % 10, +8 = 5 % 4, +0xa = 9 % 6, +0xc = 1000 · ((7 · 0) % 6 + 3); Y = 280,320 > 50 */
        EXPECT(dv_n == 1 && dv_to == 0 && R[14] == 1 && dv_rec[4] == 33 && dv_rec[5] == 7 && rd16t(dv_rec + 8) == 1 &&
               rd16t(dv_rec + 0xa) == 3 && rd16t(dv_rec + 0xc) == 3000 && rd16t(dv_rec + 0xe) == 0x13 && rd32t(R) == 93440u * 3,
               "broker: offer %u %u %u %u, due %u", dv_rec[5], rd16t(dv_rec + 8), rd16t(dv_rec + 0xa), rd16t(dv_rec + 0xc), rd32t(R));
        /* an offer letter of day 990 pending (1000 ≤ 990 + 42) → due += 0x6400, no new offer */
        w16(TM, 0xa, 1); LT[16] = 0; LT[17] = 0; w16(LT + 16, 2, 0); LT[16] = (uint8_t)200; LT[20] = 33; w16(LT + 16, 6, 0xffff);
        w16(LT + 16, 2, 2);                                                 /* 365·2 + 0 + 200 = 930; +42 = 972 < 1000 → posts */
        dv_n = 0; w32(R, 0, 0);
        career_marriage_broker(R, &g, LT, 2, 4, 6, 3, &env);
        EXPECT(dv_n == 1, "broker: an expired offer letter → a new offer");
        w16(LT + 16, 2, 2); LT[16] = 240;                                   /* 970 + 42 = 1012 ≥ 1000 → pending */
        dv_n = 0; w32(R, 0, 0);
        career_marriage_broker(R, &g, LT, 2, 4, 6, 3, &env);
        EXPECT(dv_n == 0 && rd32t(R) == 0x6400, "broker: an offer pending, due + 0x6400");
    }
    {   /* FUN_004dfd44 a town's siege (type 30) */
        static uint8_t TT[2 * GAMEWORLD_TOWN_STRIDE], TM[2 * GAMEWORLD_MERCHANT_STRIDE], TO[1 * GAMEWORLD_OFFICE_STRIDE],
                       SHP[2 * 0x180], SITES[2 * 52], S2T[2] = { 1, 0 }, R[SCHED_REC];
        static uint8_t *ships_p = SHP; static uint16_t nsh = 2;
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.offices = TO; g.town_count = 2; g.merchant_count = 2; g.offices_count = 1; g.tick = 0x1000;
        ships_ref_t sh = { 0 }; sh.ships = &ships_p; sh.ship_count = &nsh; sh.sites = SITES;
        w32(SITES + 52, 0, 100); w32(SITES + 52, 4, 200);                   /* town 0 → site 1 at (100, 200) */
        w16(TM, 8, 0); w16(TM, 0xe, 1); w16(TM + GAMEWORLD_MERCHANT_STRIDE, 8, 1);
        uint8_t *s1 = SHP + 0x180; w16(s1, 0x134, 15); w16(s1, 0x1e, 103); w16(s1, 0x22, 204); w16(s1, 4, 0xffff); w16(s1, 0x15e, 77);
        sz_joins = 0;
        siege_env_t env = { 0, dv_chron, sz_join };
        memset(R, 0, sizeof R); R[16] = 2; R[17] = 0; R[20] = 1; R[21] = 3; w32(R, 12, 0x2000);
        int r = career_siege(R, &g, &sh, S2T, 1, &env);                      /* 9 + 16 = 25 < 64 */
        EXPECT(r == 1 && R[16] == 3 && R[22] == 1 && rd16t(R + 18) == 77 && sz_joins == 1 && sz_flag == 1 && R[21] == 2 &&
               rd32t(R) == 0x280, "siege: a ship joins, stage %u", R[16]);
        /* stage 3: +22 = 1 read as merchant 1 (AI); +18 ≠ 0xffff → letter 65; +23 := m +0x1b; then +23 + 4 ≤ +0x1b? no */
        uint8_t *m1 = TM + GAMEWORLD_MERCHANT_STRIDE; m1[0x1b] = 5; m1[0x19] = 1; w16(m1, 0xe, 0xffff);
        dv_n = 0;
        r = career_siege(R, &g, &sh, S2T, 1, &env);
        EXPECT(r == 1 && dv_n == 1 && dv_to == 1 && dv_rec[4] == 65 && rd16t(dv_rec + 0xa) == 77 && R[23] == 5 && rd16t(R + 18) == 0xffff,
               "siege: stage 3 letter 65");
        m1[0x1b] = 9; dv_n = 0;
        r = career_siege(R, &g, &sh, S2T, 1, &env);
        EXPECT(r == 0 && dv_n == 1 && dv_rec[4] == 66 && rd32t(m1) == 4000 && rd32t(m1 + 0x4c8) == 4000, "siege: the 4000 reward");
        /* stage 4: a human office holding ware 23 = 300 → into the town, letter 67, +21 1 → 0 → off */
        w16(TT, 0x784, 0); w16(TO, 0x2ca, 0xffff); w16(TO, 0x2c4, 0); w32(TO, 4 + 4 * 23, 300); w32(TO, 4, 50);
        memset(R, 0, sizeof R); R[16] = 4; R[21] = 1; R[20] = 1; w32(R, 12, 0x2000); w32(R, 8, 0x9000); dv_n = 0;
        r = career_siege(R, &g, &sh, S2T, 1, &env);
        EXPECT(r == 0 && rd32t(TT + 4 + 4 * 23) == 300 && rd32t(TT + 4) == 50 && rd32t(TO + 4 + 4 * 23) == 0 && dv_n == 1 &&
               dv_rec[4] == 67 && rd32t(R + 8) == 0x1700 && rd32t(R + 12) == 0, "siege: stage 4 hands the office over");
    }
    {   /* FUN_004e0334 a siege's start (type 31) */
        static uint8_t TT[3 * GAMEWORLD_TOWN_STRIDE], TM[1 * GAMEWORLD_MERCHANT_STRIDE], POOL[4 * SCHED_REC];
        static uint8_t *pool_p = POOL; static int32_t lock = 1; static uint16_t head = 0;
        static uint8_t *fl[5] = { 0 };
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.town_count = 3; g.merchant_count = 1; g.tick = 0x10000; g.clockword = 0x40;
        sched_ref_t sr = { &pool_p, &lock, &head };
        ss_r = 0; ss_ops = 0; ss_allocs = 0; ss_pool = POOL;
        siege_start_env_t env = { 0, ss_rand, ss_submit, ss_alloc };
        uint8_t *rec = POOL;
        memset(POOL, 0, sizeof POOL);
        for (int i = 0; i < 8; i++) rec[8 + i] = 0xff;
        rec[16] = 1; rec[17] = 1;                         /* no empties counted for c 0/1 */
        rec[8] = 2; rec[16] = 9; rec[23] = 3;             /* candidate 0 = town 2 (not flagged) */
        uint8_t *t2 = TT + 2 * GAMEWORLD_TOWN_STRIDE;
        for (int i = 0; i < 3; i++) w16(t2, 0x300 + 2 * i, (uint16_t)-25);
        w16(t2, 0x308, (uint16_t)-25); w16(t2, 0x30a, (uint16_t)-25); w16(t2, 0x30c, (uint16_t)-25);   /* k = 4 */
        TT[0x2c8] = 0x40; TT[0x6f1] = 0xff; TT[0x6d4 + 0] = 11;                                          /* town 0 flagged, no merchant */
        TT[GAMEWORLD_TOWN_STRIDE + 0x2c8] = 0x40; TT[GAMEWORLD_TOWN_STRIDE + 0x6f1] = 0xff;
        int r = career_siege_start(&sr, 0, &g, fl, 0, 0, 0, &env);
        uint8_t *nr = POOL + SCHED_REC;
        EXPECT(r == 1 && ss_allocs == 1 && rd16t(nr + 6) == 30 && nr[16] == 4 && nr[17] == 2 && nr[20] == (9 & 7) + 1 + 5 && nr[21] == 5 &&
               ss_ops == 1 && ss_op[0] == 132 && (ss_op[2] & 0xff) == 2 && ((ss_op[2] >> 8) & 0xff) == 4 && rec[8] == 0xff && rec[9] == 0xff &&
               rec[10] == 0xff && rec[16] == 0 && rd32t(rec) == 0x1e00u * 2 + (((9u & 7) + 20) << 8) + 9,
               "siege start: k %u, ops %d, due %u", nr[16], ss_ops, rd32t(rec));
        g.clockword = 0x20; w32(rec, 0, 5);
        r = career_siege_start(&sr, 0, &g, fl, 0, 0, 0, &env);
        EXPECT(r == 1 && rd32t(rec) == 148, "siege start: too early in the year → due 148");
        g.clockword = 0x140; ss_ops = 0;
        r = career_siege_start(&sr, 0, &g, fl, 0, 0, 0, &env);
        EXPECT(r == 0 && ss_ops == 1 && ss_op[0] == 126, "siege start: too late → op 126, freed");
    }
    {   /* FUN_004e9a94 a town council's vote (type 46) */
        static uint8_t TT[1 * GAMEWORLD_TOWN_STRIDE], TM[1 * GAMEWORLD_MERCHANT_STRIDE], POOL[3 * SCHED_REC];
        static uint8_t *pool_p = POOL; static int32_t lock = 1; static uint16_t head = 0;
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.town_count = 1; g.merchant_count = 1; g.tick = 0x5000;
        sched_ref_t sr = { &pool_p, &lock, &head };
        memset(POOL, 0, sizeof POOL);
        uint8_t *r = POOL; w32(r, 0, 0x5000); r[12] = 0; r[13] = 2; r[22] = 0xff;
        for (int i = 0; i < 4; i++) TT[0x6dc + i] = 0xff;
        TT[0x6f1] = 0; TM[0x39c] = 5;                                   /* the mayor (merchant 0), rank 5 → −2 */
        w32(TT, 0x2d4, 300); w16(TT, 0x9a0, 0);                         /* q = 812 → y = (812 · 20) >> 10 = 15 */
        dv_n = 0; cv_notices = 0;
        vote_env_t env = { 0, cv_notice, 0, 0, 0, dv_chron, ss_alloc };
        int ret = career_council_vote(&sr, &g, &env);
        EXPECT(ret == 1 && cv_notices == 1 && r[15] == 5 && r[14] == 15 && r[19] == 1 && rd32t(r) == 0x5004,
               "vote: setup %d %d", (int8_t)r[14], (int8_t)r[15]);
        int n = 0;
        while (ret == 1 && n < 100) { g.tick = rd32t(r); ret = career_council_vote(&sr, &g, &env); n++; }
        /* 20 votes: +16 15 yes / +17 5 no → passed: +0x9a0 += 10 */
        EXPECT(ret == 0 && r[16] == 15 && r[17] == 5 && rd16t(TT + 0x9a0) == 10 && dv_n == 1 && dv_rec[4] == 107 &&
               rd16t(dv_rec + 0xc) == (5 | 15 << 8), "vote: %u yes %u no after %d steps", r[16], r[17], n);
    }
    {   /* FUN_004e5664 a hired raid on a rival's office (type 15) */
        static uint8_t TT[2 * GAMEWORLD_TOWN_STRIDE], TM[2 * GAMEWORLD_MERCHANT_STRIDE], OF[GAMEWORLD_OFFICE_STRIDE], POOL[3 * SCHED_REC];
        static uint8_t *pool_p = POOL; static int32_t lock = 1; static uint16_t head = 0;
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.town_count = 2; g.merchant_count = 2; g.tick = 0x8000;
        sched_ref_t sr = { &pool_p, &lock, &head };
        memset(POOL, 0, sizeof POOL);
        uint8_t *r = POOL; w32(r, 0, 0x8000); w16(r, 8, 0x0164); r[10] = 0; r[11] = 1; r[12] = 1;   /* strength 0x164 */
        w16(OF, 0x2ec, 650); OF[0x2c7] = 1;                                             /* g = 600 / 200 + 1 = 4 → p = 3·356 / 5 = 213 */
        ss_allocs = 0; ss_pool = POOL; dv_n = 0; rd_off = OF;
        raid_env_t env = { 0, rd_office, dv_chron, ss_alloc };
        career_office_raid(&sr, &g, &env);
        EXPECT(ss_allocs == 0 && dv_n == 1 && dv_to == 0 && dv_rec[4] == 22 && TT[GAMEWORLD_TOWN_STRIDE + 0x83c] == 0,
               "raid: p 213 → the failure letter (%d letters, code %u)", dv_n, dv_rec[4]);
        w16(OF, 0x2ec, 50); dv_n = 0;                                                   /* g = 1 → p = 0 → caught: a trial */
        career_office_raid(&sr, &g, &env);
        uint8_t *nr = POOL + SCHED_REC;
        EXPECT(ss_allocs == 1 && rd16t(nr + 6) == 5 && nr[8] == 0 && nr[9] == 1 && nr[10] == 1 && nr[16] == 3 && rd32t(nr) == 0x8000 + 16 * 32 &&
               rd16t(nr + 18) == (uint16_t)((0x0164 << 8) + 0x01) && dv_n == 1 && dv_to == 1 && dv_rec[4] == 116 && (dv_rec[0xb] & 1),
               "raid: caught → trial (crime %u, due %x)", nr[16], rd32t(nr));
    }
    {   /* FUN_004e9094 a plague in a town (type 28) */
        static uint8_t TT[1 * GAMEWORLD_TOWN_STRIDE], TM[1 * GAMEWORLD_MERCHANT_STRIDE], R[SCHED_REC];
        gameworld_t g = { 0 };
        g.towns = TT; g.merchants = TM; g.town_count = 1; g.merchant_count = 1; g.tick = 0x1fe;
        memset(R, 0, sizeof R); w32(R, 0, 0x1fe); R[8 + 2] = 3; w32(R, 12, 0x5000); R[22] = 0;   /* step 3 crosses the day */
        w32(TT, 0x2d4, 4000); w32(TT, 0x2d8, 1000); w32(TT, 0x2dc, 1000); w32(TT, 0x2e0, 1000); w32(TT, 0x2e4, 1000);
        w16(TT, 0x784, 0xffff); TT[0x2c0] = 7; TM[0x19] = 0;
        dv_n = 0; cv_notices = 0;
        plague_env_t env = { 0, 0, dv_chron, cv_notice, pl_popup };
        pl_popups = 0;
        int ret = career_plague(R, &g, 0, 0, 0, 0, &env);
        /* quota 4000 / 200 = 20; q = (5 + 4) & ~3 = 8 → +0x2e4 −= 8, +16 = 8; pop = 3992 */
        EXPECT(ret == 1 && rd32t(R) == 0x202 && rd16t(R + 18) == 20 && rd16t(R + 16) == 8 && rd32t(TT + 0x2e4) == 992 &&
               rd32t(TT + 0x2d4) == 3992 && dv_n == 1 && dv_to == -2 && dv_rec[4] == 88 && cv_notices == 1 && pl_popups == 1 &&
               (TT[0x2c8] & 8), "plague: day one (dead %u, pop %u)", rd16t(R + 16), rd32t(TT + 0x2d4));
        w32(R, 12, 0); dv_n = 0;
        ret = career_plague(R, &g, 0, 0, 0, 0, &env);
        EXPECT(ret == 0 && !(TT[0x2c8] & 8) && dv_n == 0, "plague: over");
    }
    printf("test_career: %d/%d checks passed\n", checks - fails, checks);
    return fails != 0;
}
