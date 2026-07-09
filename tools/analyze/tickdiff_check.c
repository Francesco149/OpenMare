/*
 * tickdiff_check.c — M3 determinism diff: replay the ported case-0 daily
 * callees over retail's captured tick INPUT and assert the port reproduces
 * retail's tick OUTPUT byte-for-byte.
 *
 * Input: a <run-dir>/tickdiff/ directory produced by
 *   tools/frida_capture.py --tick-diff-va 0x5315c0 --tick-diff-va 0x535450
 * where each blob is <va>_<enter|leave>_<region>.bin — the GAME_WORLD econ +
 * tracker state dumped at the callee's onEnter (its input) and onLeave (its
 * output). `gwhdr` carries the counts + tick so no manifest is needed.
 *
 * For each hooked callee we: build the port's gameworld_t/mtrack_t from the
 * ENTER dumps, run the ported function (econ_tick_case0 / mtrack_daily), then
 * diff the resulting bytes against the LEAVE dumps. A full-region byte compare
 * is the strongest possible check: a field the callee changed that the port
 * doesn't reproduce shows up, AND a field the port touches that retail leaves
 * alone shows up too.
 *
 * Build (host gcc; the port callees are pure C, no Win32):
 *   gcc -I src -O1 -g -fsanitize=address,undefined -o tickdiff_check \
 *       tools/analyze/tickdiff_check.c src/econ_tick.c src/mtrack.c src/worldtick.c
 * Run:
 *   ./tickdiff_check runs/m3-tickdiff/tickdiff
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "econ_tick.h"
#include "mtrack.h"
#include "worldtick.h"

static const char *g_dir;
static int g_fail = 0;
static int g_regions = 0;

static uint8_t *load(const char *va, const char *phase, const char *region,
                     size_t *len)
{
    char path[600];
    snprintf(path, sizeof path, "%s/%s_%s_%s.bin", g_dir, va, phase, region);
    FILE *f = fopen(path, "rb");
    if (!f) { *len = 0; return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); *len = 0; return NULL; }
    uint8_t *b = malloc((size_t)n);
    size_t got = fread(b, 1, (size_t)n, f);
    fclose(f);
    if (got != (size_t)n) { free(b); *len = 0; return NULL; }
    *len = (size_t)n;
    return b;
}

static uint16_t rd16(const uint8_t *p, unsigned o){ uint16_t v; memcpy(&v,p+o,2); return v; }
static uint32_t rd32(const uint8_t *p, unsigned o){ uint32_t v; memcpy(&v,p+o,4); return v; }

/* Diff `got` (port) vs `exp` (retail leave) over `len` bytes; on stride!=0
 * report mismatches as record index + within-record offset (→ the field). */
static void diff(const char *label, const uint8_t *got, const uint8_t *exp,
                 size_t len, size_t stride)
{
    g_regions++;
    if (!got || !exp) {
        printf("  SKIP %s: missing blob (port=%p retail=%p)\n",
               label, (void*)got, (void*)exp);
        return;
    }
    size_t nmis = 0; int reported = 0;
    for (size_t i = 0; i < len; i++) {
        if (got[i] != exp[i]) {
            nmis++;
            if (reported < 16) {
                if (stride)
                    fprintf(stderr, "      %s byte %zu (rec %zu, +0x%zx): "
                            "port=0x%02x retail=0x%02x\n",
                            label, i, i/stride, i%stride, got[i], exp[i]);
                else
                    fprintf(stderr, "      %s byte %zu: port=0x%02x retail=0x%02x\n",
                            label, i, got[i], exp[i]);
                reported++;
            }
        }
    }
    if (nmis) {
        g_fail++;
        fprintf(stderr, "  MISMATCH %s: %zu/%zu bytes differ\n", label, nmis, len);
    } else {
        printf("  OK %s: %zu bytes identical\n", label, len);
    }
}

/* ── FUN_005315c0 — the daily economy tick ── */
static void check_econ(void)
{
    const char *va = "5315c0";
    size_t hlen, tl, ol, ml;
    uint8_t *hdr = load(va, "enter", "gwhdr", &hlen);
    if (!hdr || hlen < 0x20) {
        printf("econ (0x5315c0): no enter/gwhdr dump — skipped "
               "(callee never fired post-INGAME?)\n");
        free(hdr);
        return;
    }
    uint16_t office_count   = rd16(hdr, 0x08);
    uint16_t merchant_count = rd16(hdr, 0x0a);
    uint32_t town_count     = rd32(hdr, 0x10);
    uint32_t tick           = rd32(hdr, 0x14);
    uint8_t *towns     = load(va, "enter", "towns", &tl);
    uint8_t *offices   = load(va, "enter", "offices", &ol);
    uint8_t *merchants = load(va, "enter", "merchants", &ml);

    gameworld_t gw; memset(&gw, 0, sizeof gw);
    gw.tick = tick; gw.town_count = town_count;
    gw.offices_count = office_count; gw.merchant_count = merchant_count;
    gw.towns = towns; gw.offices = offices; gw.merchants = merchants;
    int is_new_week = (tick % 1792u) == 0;
    gameworld_date_t d = gameworld_date_from_tick(tick);

    printf("\n== econ (0x5315c0): tick=%u = %u-%02u-%02u, is_new_week=%d; "
           "%u towns / %u offices / %u merchants ==\n",
           tick, d.year, (unsigned)d.month + 1, (unsigned)d.day, is_new_week,
           town_count, office_count, merchant_count);

    econ_tick_case0(&gw, is_new_week);

    size_t xt, xo, xm;
    uint8_t *lt = load(va, "leave", "towns", &xt);
    uint8_t *lo = load(va, "leave", "offices", &xo);
    uint8_t *lm = load(va, "leave", "merchants", &xm);
    diff("towns",     towns,     lt, tl, 0x9f8);
    diff("offices",   offices,   lo, ol, 0x44c);
    diff("merchants", merchants, lm, ml, 0x650);

    free(hdr); free(towns); free(offices); free(merchants);
    free(lt); free(lo); free(lm);
}

/* ── FUN_00535450 — the office-presence tracker ── */
static void check_tracker(void)
{
    const char *va = "535450";
    size_t hlen, tl, ol, ml, sl, matl;
    uint8_t *hdr = load(va, "enter", "gwhdr", &hlen);
    if (!hdr || hlen < 0x20) {
        printf("\ntracker (0x535450): no enter/gwhdr dump — skipped\n");
        free(hdr);
        return;
    }
    uint16_t office_count   = rd16(hdr, 0x08);
    uint16_t merchant_count = rd16(hdr, 0x0a);
    uint32_t town_count     = rd32(hdr, 0x10);
    uint32_t tick           = rd32(hdr, 0x14);
    uint8_t *towns     = load(va, "enter", "towns", &tl);
    uint8_t *offices   = load(va, "enter", "offices", &ol);
    uint8_t *merchants = load(va, "enter", "merchants", &ml);
    uint8_t *subobj_e  = load(va, "enter", "subobj", &sl);
    uint8_t *matrix_e  = load(va, "enter", "matrix", &matl);

    if (!subobj_e || sl < 0xa08) {
        printf("\ntracker (0x535450): enter subobj missing/short — skipped\n");
        free(hdr); free(towns); free(offices); free(merchants);
        free(subobj_e); free(matrix_e);
        return;
    }

    gameworld_t gw; memset(&gw, 0, sizeof gw);
    gw.tick = tick; gw.town_count = town_count;
    gw.offices_count = office_count; gw.merchant_count = merchant_count;
    gw.towns = towns; gw.offices = offices; gw.merchants = merchants;

    mtrack_t mt; memset(&mt, 0, sizeof mt);
    memcpy(mt.history, subobj_e, MTRACK_HISTORY);
    memcpy(mt.slot_index, subobj_e + 0xa00, MTRACK_SLOTS);
    mt.town_dist = matrix_e;    /* borrowed; freed once below */
    int enter_slots = 0;
    for (int i = 0; i < MTRACK_SLOTS; i++) {
        if (mt.slot_index[i] == 0xff) continue;
        enter_slots++;
        char reg[16]; snprintf(reg, sizeof reg, "slotbuf%d", i);
        size_t bl; uint8_t *b = load(va, "enter", reg, &bl);
        if (b && bl == MTRACK_SLOT_BUF) memcpy(mt.slot_buf[i], b, MTRACK_SLOT_BUF);
        free(b);
    }

    printf("\n== tracker (0x535450): tick=%u; %u towns / %u merchants; "
           "%d slot(s) tracked on entry ==\n",
           tick, town_count, merchant_count, enter_slots);

    mtrack_daily(&gw, &mt, tick);

    /* compare the SUBOBJ (history + slot indices) against retail's leave */
    size_t xs; uint8_t *subobj_l = load(va, "leave", "subobj", &xs);
    if (subobj_l && xs >= 0xa08) {
        diff("subobj.history",    mt.history,    subobj_l,          MTRACK_HISTORY, MTRACK_HIST_ROW);
        diff("subobj.slot_index", mt.slot_index, subobj_l + 0xa00,  MTRACK_SLOTS,   0);
        /* each slot retail left populated → its 0x28 buffer must match ours */
        int leave_slots = 0;
        for (int i = 0; i < MTRACK_SLOTS; i++) {
            if (subobj_l[0xa00 + i] == 0xff) continue;
            leave_slots++;
            char reg[16]; snprintf(reg, sizeof reg, "slotbuf%d", i);
            size_t bl; uint8_t *b = load(va, "leave", reg, &bl);
            char lbl[24]; snprintf(lbl, sizeof lbl, "slotbuf%d", i);
            diff(lbl, mt.slot_buf[i], b, MTRACK_SLOT_BUF, 0);
            free(b);
        }
        printf("  (%d slot(s) tracked on leave)\n", leave_slots);
    } else {
        printf("  SKIP subobj leave missing\n"); g_regions++;
    }

    /* sanity: the tracker must NOT modify towns/offices/merchants */
    size_t yt, yo, ym;
    uint8_t *lt = load(va, "leave", "towns", &yt);
    uint8_t *lo = load(va, "leave", "offices", &yo);
    uint8_t *lm = load(va, "leave", "merchants", &ym);
    diff("towns(unchanged)",     towns,     lt, tl, 0x9f8);
    diff("offices(unchanged)",   offices,   lo, ol, 0x44c);
    diff("merchants(unchanged)", merchants, lm, ml, 0x650);

    free(hdr); free(towns); free(offices); free(merchants);
    free(subobj_e); free(matrix_e); free(subobj_l);
    free(lt); free(lo); free(lm);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <run-dir>/tickdiff\n", argv[0]);
        return 2;
    }
    g_dir = argv[1];
    printf("tickdiff_check: replaying the ported case-0 callees over retail's "
           "captured tick and diffing the output\n  dir: %s\n", g_dir);
    check_econ();
    check_tracker();
    printf("\n%s: %d region(s) checked, %d mismatch(es)\n",
           g_fail ? "FAIL" : "PASS", g_regions, g_fail);
    return g_fail ? 1 : 0;
}
