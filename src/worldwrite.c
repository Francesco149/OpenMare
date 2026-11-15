/* worldwrite.c — the save writer (FUN_00549cc0 / FUN_0054d870 and their trees). See worldwrite.h. */
#include "worldwrite.h"
#include <string.h>

/* ---- the seam: retail addresses -> bytes ---- */
static uint8_t *M(ww_env_t *e, uint32_t a) { return e->mem(e->ctx, a); }
static uint8_t  R8 (ww_env_t *e, uint32_t a) { return *M(e, a); }
static uint16_t R16(ww_env_t *e, uint32_t a) { uint16_t v; memcpy(&v, M(e, a), 2); return v; }
static uint32_t R32(ww_env_t *e, uint32_t a) { uint32_t v; memcpy(&v, M(e, a), 4); return v; }
static void     W8 (ww_env_t *e, uint32_t a, uint8_t v)  { *M(e, a) = v; }
static void     W16(ww_env_t *e, uint32_t a, uint16_t v) { memcpy(M(e, a), &v, 2); }
static void     W32(ww_env_t *e, uint32_t a, uint32_t v) { memcpy(M(e, a), &v, 4); }

/* ---- the output cursor ---- */
static uint8_t *P8 (uint8_t *d, uint8_t v)  { *d = v; return d + 1; }
static uint8_t *P16(uint8_t *d, uint16_t v) { memcpy(d, &v, 2); return d + 2; }
static uint8_t *P32(uint8_t *d, uint32_t v) { memcpy(d, &v, 4); return d + 4; }
/* copy n bytes of retail memory at a (n may span a record; the seam maps the start) */
static uint8_t *CP(ww_env_t *e, uint8_t *d, uint32_t a, uint32_t n)
{
    if (n) memcpy(d, M(e, a), n);
    return d + n;
}

#define AFFE 0xaffeu

/* ===== shared record pieces ======================================================================= */

/* FUN_0052de90 — the 0x2c0-byte storage struct (towns and offices): +0x0 dword, +0x4/+0x64/+0xc4 0x60 each,
 * +0x124 0x18, +0x13c 0x184 — byte-contiguous */
static uint8_t *w_storage(ww_env_t *e, uint32_t s, uint8_t *d) { return CP(e, d, s, 0x2c0); }

/* FUN_004f9680 — the map object (town+0x7a4, fleet maps): +0x4..+0x68 verbatim (w +0x4, h +0x8, …), then the
 * w*h tile grid from the +0x68 pointer when w*h > 0 (signed) */
static uint8_t *w_map(ww_env_t *e, uint32_t m, uint8_t *d)
{
    int32_t n = (int32_t)(R32(e, m + 8) * R32(e, m + 4));
    d = CP(e, d, m + 4, 100);
    if (n > 0) d = CP(e, d, R32(e, m + 0x68), (uint32_t)n);
    return d;
}
static uint32_t s_map(ww_env_t *e, uint32_t m) { return R32(e, m + 4) * R32(e, m + 8) + 100; }   /* FUN_004f9670 */

/* ===== GAME_WORLD: towns ========================================================================== */

/* FUN_0050fce0 — one +0x9b4 list node: +0x4, +0x8, then the three u16s +0xc / +0xe / +0x12 byte-swapped (the
 * save's big-endian fields) around the u16 +0x10 */
static uint8_t *w_townnode(ww_env_t *e, uint32_t n, uint8_t *d)
{
    d = P32(d, R32(e, n + 4));
    d = P32(d, R32(e, n + 8));
    d = P8(d, R8(e, n + 13)); d = P8(d, R8(e, n + 12));
    d = P8(d, R8(e, n + 15)); d = P8(d, R8(e, n + 14));
    d = P16(d, R16(e, n + 16));
    d = P8(d, R8(e, n + 19)); d = P8(d, R8(e, n + 18));
    return d;
}

/* FUN_0051ea30 — the town map + buildings: the header fields in retail's order, FUN_004fe1e0 (+0x794, 16 B), the
 * buildings array (count u16 +0x776, 8 B each, from the +0x75c pointer), the map object +0x7a4 */
static uint8_t *w_townmap(ww_env_t *e, uint32_t t, uint8_t *d)
{
    uint16_t nb = R16(e, t + 0x776);
    static const uint16_t w16a[] = { 0x776, 0x760, 0x762, 0x764, 0x76a, 0x768, 0x766 };
    for (unsigned k = 0; k < sizeof w16a / sizeof *w16a; k++) d = P16(d, R16(e, t + w16a[k]));
    d = P8(d, R8(e, t + 0x774)); d = P8(d, R8(e, t + 0x771)); d = P8(d, R8(e, t + 0x770));
    d = P32(d, R32(e, t + 0x76c));
    d = P16(d, R16(e, t + 0x784));
    d = P8(d, R8(e, t + 0x773)); d = P8(d, R8(e, t + 0x772));
    d = P8(d, R8(e, t + 0x789)); d = P8(d, R8(e, t + 0x788)); d = P8(d, R8(e, t + 0x78a));
    static const uint16_t w16b[] = { 0x78c, 0x78e, 0x786, 0x790, 0x792 };
    for (unsigned k = 0; k < sizeof w16b / sizeof *w16b; k++) d = P16(d, R16(e, t + w16b[k]));
    d = P8(d, R8(e, t + 0x775)); d = P8(d, R8(e, t + 0x78b));
    d = CP(e, d, t + 0x778, 6);
    d = CP(e, d, t + 0x77e, 6);
    d = CP(e, d, t + 0x794, 16);                         /* FUN_004fe1e0 */
    if (nb) d = CP(e, d, R32(e, t + 0x75c), 8u * nb);
    return w_map(e, t + 0x7a4, d);
}

/* FUN_0051b330 — one town (0x9f8 record): 0x7f-separated parts, the 21 facilities, the tail, the node list */
uint8_t *ww_town(ww_env_t *e, uint32_t t, uint8_t *d)
{
    d = P8(d, 0x7f);
    d = w_storage(e, t, d);                              /* FUN_00527910 = FUN_0052de90 + +0x2c0..+0x6d4, */
    d = CP(e, d, t + 0x2c0, 0x6d4 - 0x2c0);              /* every field in place */
    d = P8(d, 0x7f);
    d = CP(e, d, t + 0x82c, 20);                         /* FUN_00525d80 */
    d = P8(d, 0x7f);
    d = w_townmap(e, t, d);                              /* FUN_0051ea30 */
    d = P8(d, 0x7f);
    d = CP(e, d, t + 0x810, 18);                         /* FUN_0052a200: +0x810..+0x822, */
    d = CP(e, d, t + 0x824, 8);                          /* +0x824..+0x82c (+0x822 skipped) */
    d = P8(d, 0x7f);
    d = CP(e, d, t + 0x6d4, 136);                        /* FUN_005287a0: +0x6d4..+0x75c */
    d = P8(d, 0x7f);
    d = CP(e, d, t + 0x840, 21 * 16);                    /* 21 x FUN_0050fff0 (16 B each, in place) */
    d = CP(e, d, t + 0x9a4, 16);
    d = P32(d, R32(e, t + 0x990));
    d = P16(d, R16(e, t + 0x994));
    d = P16(d, R16(e, t + 0x996));
    for (unsigned i = 0; i < 4; i++) { d = P8(d, R8(e, t + 0x998 + i)); d = P8(d, R8(e, t + 0x99c + i)); }
    d = P16(d, R16(e, t + 0x9a0));
    d = P16(d, R16(e, t + 0x9a2));
    d = P32(d, R32(e, t + 0x9b8));
    d = P8(d, R8(e, t + 0x9bc));
    d = P8(d, R8(e, t + 0x9bd));
    d = P32(d, R32(e, t + 0x9c0));
    d = P8(d, R8(e, t + 0x9c4));
    d = CP(e, d, t + 0x9c6, 18);
    d = CP(e, d, t + 0x9d8, 18);
    uint16_t n = 0;
    for (uint32_t p = R32(e, t + 0x9b4); p; p = R32(e, p)) n++;
    d = P16(d, n);
    for (uint32_t p = R32(e, t + 0x9b4); p; p = R32(e, p)) d = w_townnode(e, p, d);
    return d;
}
/* FUN_0051b2d0 */
static uint32_t s_town(ww_env_t *e, uint32_t t)
{
    uint32_t n = 1748 + 20;
    uint16_t nb = R16(e, t + 0x776);
    n += 16 + 52 + (nb ? 8u * nb : 0) + s_map(e, t + 0x7a4);   /* FUN_0051e9f0 */
    n += 26 + 136 + 7 * 16 + 14 * 16 + 91;
    for (uint32_t p = R32(e, t + 0x9b4); p; p = R32(e, p)) n += 16;
    return n;
}

/* ===== GAME_WORLD: townext, offices, merchants, blob, slots, nodes ================================ */

/* FUN_00627920 — the embedded AI trader of a townext record */
static uint8_t *w_aitrader(ww_env_t *e, uint32_t a, uint8_t *d)
{
    d = P32(d, R32(e, a + 4));
    d = P32(d, R32(e, a + 0));
    d = P32(d, R32(e, a + 0x57c)); d = P32(d, R32(e, a + 0x580)); d = P32(d, R32(e, a + 0x584));
    static const uint16_t h[] = { 0x42, 0x66, 0x3c, 0x68, 0x3a, 0x6a, 0x44 };
    for (unsigned k = 0; k < 7; k++) d = P16(d, R16(e, a + h[k]));
    d = P8(d, R8(e, a + 0x78)); d = P8(d, R8(e, a + 0x6d));
    d = P8(d, R8(e, a + 0x5d4)); d = P8(d, R8(e, a + 0x61c)); d = P8(d, R8(e, a + 0x62c));
    for (unsigned i = 0; i < 5; i++) { d = P32(d, R32(e, a + 0x21c + 4 * i)); d = P32(d, R32(e, a + 0x230 + 4 * i)); }
    uint8_t hi = R8(e, a + 0x6e), lo = R8(e, a + 0x6f);
    d = P8(d, hi);
    d = P8(d, lo);
    if (lo != 0xff)
        for (unsigned j = lo; (uint8_t)j < R8(e, a + 0x6e); j = (uint8_t)(j + 1))
            d = CP(e, d, a + 0x254 + 8 * (uint8_t)j, 8);
    return d;
}

/* FUN_006335a0 — one per-town 0x1024 side record */
uint8_t *ww_townext(ww_env_t *e, uint32_t x, uint8_t *d)
{
    uint32_t ai = R32(e, x + 8);
    d = P32(d, R32(e, x));
    d = P8(d, R8(e, x + 4));
    d = P32(d, R32(e, x + 0x1018));
    for (unsigned i = 0; i < 4; i++) { d = P8(d, R8(e, x + 0x1010 + i)); d = P8(d, R8(e, x + 0x1014 + i)); }
    uint8_t n = 0;
    for (uint32_t p = R32(e, x + 0x101c); p; p = R32(e, p + 8)) n++;
    d = P8(d, n);
    for (uint32_t p = R32(e, x + 0x101c); p; p = R32(e, p + 8)) d = CP(e, d, p, 8);
    n = 0;
    for (uint32_t p = R32(e, x + 0x1020); p; p = R32(e, p + 16)) n++;
    d = P8(d, n);
    for (uint32_t p = R32(e, x + 0x1020); p; p = R32(e, p + 16)) d = CP(e, d, p, 16);
    d = P8(d, ai != 0);
    if (ai) d = w_aitrader(e, ai, d);
    return d;
}
/* FUN_00633530 (+ FUN_006278f0) */
static uint32_t s_townext(ww_env_t *e, uint32_t x)
{
    uint8_t n1 = 0, n2 = 0;
    for (uint32_t p = R32(e, x + 0x101c); p; p = R32(e, p + 8)) n1++;
    for (uint32_t p = R32(e, x + 0x1020); p; p = R32(e, p + 16)) n2++;
    uint32_t n = 8u * (n1 + 2u * n2) + 20, ai = R32(e, x + 8);
    if (ai) {
        n += 81;
        if (R8(e, ai + 0x6f) != 0xff) n += 8u * (uint32_t)(R8(e, ai + 0x6e) - R8(e, ai + 0x6f));
    }
    return n;
}

/* FUN_004fed50 — one office slot (0x44c): a free slot (+0x2c4 == 0xffff) is 6 bytes */
uint8_t *ww_office(ww_env_t *e, uint32_t o, uint8_t *d)
{
    uint16_t tag = R16(e, o + 0x2c4);
    d = P16(d, tag);
    if (tag == 0xffff) {
        d = P16(d, R16(e, o + 0x2c8));
        return P16(d, R16(e, o + 0x2ca));
    }
    d = w_storage(e, o, d);
    d = P32(d, R32(e, o + 0x2c0));
    d = P16(d, R16(e, o + 0x2c8));
    d = P8(d, R8(e, o + 0x2c6));
    d = P8(d, R8(e, o + 0x2c7));
    static const uint16_t a[] = { 0x2ca, 0x2cc, 0x2d2, 0x2d4, 0x2ce };
    for (unsigned k = 0; k < 5; k++) d = P16(d, R16(e, o + a[k]));
    d = CP(e, d, o + 0x2de, 6);
    d = CP(e, d, o + 0x2d8, 6);
    d = P32(d, R32(e, o + 0x2e4));
    static const uint16_t b[] = { 0x2d0, 0x2d6, 0x2ec, 0x2ee, 0x2f0, 0x2f2 };
    for (unsigned k = 0; k < 6; k++) d = P16(d, R16(e, o + b[k]));
    d = CP(e, d, o + 0x2f4, 0x60);
    d = CP(e, d, o + 0x354, 0x60);
    d = CP(e, d, o + 0x3b8, 0x60);
    d = P32(d, R32(e, o + 0x3b4));
    d = CP(e, d, o + 0x418, 48);
    d = P16(d, R16(e, o + 0x448));
    d = P16(d, R16(e, o + 0x44a));
    return P32(d, R32(e, o + 0x2e8));
}

/* FUN_004f4010 = FUN_004f6cf0 (FUN_004f6090 + FUN_005347f0) + the tail + the 10 route arrays */
uint8_t *ww_merchant(ww_env_t *e, uint32_t m, uint8_t *d)
{
    /* FUN_004f6090 — 268 bytes */
    d = CP(e, d, m, 20);
    d = P16(d, R16(e, m + 20));
    d = CP(e, d, m + 22, 12);
    d = P8(d, R8(e, m + 35)); d = P8(d, R8(e, m + 34));
    d = P32(d, R32(e, m + 36)); d = P32(d, R32(e, m + 40));
    d = CP(e, d, m + 44, 7);
    d = P8(d, R8(e, m + 55)); d = P8(d, R8(e, m + 51)); d = P8(d, R8(e, m + 54));
    d = P16(d, R16(e, m + 52));
    d = CP(e, d, m + 56, 8);
    d = CP(e, d, m + 240, 0x28);
    d = CP(e, d, m + 64, 0xa4);
    /* FUN_004f6cf0's own part */
    d = P32(d, R32(e, m + 0x118));
    d = CP(e, d, m + 0x11c, 0x1e0);
    d = CP(e, d, m + 0x2fc, 0xa0);
    d = CP(e, d, m + 0x3c4, 0xa4);
    d = CP(e, d, m + 0x39c, 0x28);
    for (uint32_t o = 0x468; o < 0x478; o += 4) d = P32(d, R32(e, m + o));
    d = P16(d, R16(e, m + 0x478));
    d = P16(d, R16(e, m + 0x47a));
    d = CP(e, d, m + 0x480, 88);                         /* 22 dwords +0x480..+0x4d4 */
    d = P32(d, R32(e, m + 0x4d8 + 0x60));                /* FUN_005347f0 (this = +0x4d8) */
    d = CP(e, d, m + 0x4d8, 0x30);
    d = CP(e, d, m + 0x4d8 + 0x30, 0x30);
    /* FUN_004f4010's tail */
    d = P32(d, R32(e, m + 0x53c)); d = P32(d, R32(e, m + 0x540)); d = P32(d, R32(e, m + 0x544));
    d = P32(d, R32(e, m + 0x608));
    d = CP(e, d, m + 0x548, 0x60);
    d = CP(e, d, m + 0x5a8, 0x60);
    d = CP(e, d, m + 0x60c, 0x14);
    for (unsigned i = 0; i < 10; i++) {
        uint32_t len = R16(e, m + 0x60c + 2 * i) & 0x7fffu;
        if (len) d = CP(e, d, R32(e, m + 0x624 + 4 * i), 2 * len);
    }
    return d;
}
static uint32_t s_merchant(ww_env_t *e, uint32_t m)   /* FUN_004f3fe0 */
{
    uint32_t n = 268 + 1056 + 228;
    for (unsigned i = 0; i < 10; i++) n += 2u * (R16(e, m + 0x60c + 2 * i) & 0x7fffu);
    return n;
}

/* FUN_00535160 — the +0xe8 0xa00 blob, its 8 slot bytes, the 0x28 blocks of the live slots */
static uint8_t *w_blob(ww_env_t *e, uint32_t b, uint8_t *d)
{
    d = CP(e, d, b, 0xa00);
    d = CP(e, d, b + 0xa00, 8);
    for (unsigned v = 0; v < 8; v++)
        if (R8(e, b + 0xa00 + v) != 0xff) d = CP(e, d, R32(e, b + 0xa08 + 4 * v), 0x28);
    return d;
}
/* FUN_005350f0 — sizes it, dropping the blocks of slots >= the merchant count (freed) and marking slots without a
 * block free */
static uint32_t s_blob(ww_env_t *e, uint32_t b)
{
    uint32_t n = 0xa08;
    uint16_t nm = R16(e, WW_GW + 0xa);
    for (unsigned v = 0; v < 8; v++) {
        uint32_t pa = b + 0xa08 + 4 * v;
        if (R8(e, b + 0xa00 + v) < nm) {
            if (R32(e, pa)) n += 40;
            else W8(e, b + 0xa00 + v, 0xff);
        } else {
            W8(e, b + 0xa00 + v, 0xff);
            if (R32(e, pa)) { e->free(e->ctx, R32(e, pa)); W32(e, pa, 0); }
        }
    }
    return n;
}

/* FUN_0052bb30 — one of the 15 slot objects (+0xb10, 0x2c each): 30 bytes in place + the std::list (+0x24 head
 * sentinel) entries' 16-byte payloads (node +0x8) */
static uint8_t *w_slot(ww_env_t *e, uint32_t s, uint8_t *d)
{
    d = CP(e, d, s, 30);
    uint32_t head = R32(e, s + 0x24);
    for (uint32_t p = R32(e, head); p != head; p = R32(e, p)) d = CP(e, d, p + 8, 16);
    return d;
}

/* FUN_00533d10 — the gw+0xe4 node list (recursive in retail): +0x4, +0x8..+0x10, +0x10, a zero u16, has-next */
static uint8_t *w_gwnodes(ww_env_t *e, uint32_t n, uint8_t *d)
{
    for (;;) {
        d = P32(d, R32(e, n + 4));
        d = CP(e, d, n + 8, 8);
        d = P32(d, R32(e, n + 16));
        d = P16(d, 0);
        uint32_t next = R32(e, n);
        d = P8(d, next != 0);
        if (!next) return d;
        n = next;
    }
}

/* FUN_0052f870 — GAME_WORLD */
uint8_t *ww_gw(ww_env_t *e, uint32_t g, uint8_t *d)
{
    d = P8(d, R8(e, g));
    d = P8(d, R8(e, g + 1));
    d = P16(d, R16(e, g + 2));
    d = P16(d, R16(e, g + 4));
    d = P32(d, R32(e, g + 0x10));
    d = P16(d, R16(e, g + 6));
    d = P16(d, R16(e, g + 8));
    d = P16(d, R16(e, g + 0xa));
    d = P8(d, R8(e, g + 0x89));
    d = P8(d, R8(e, g + 0x8c));
    d = P8(d, R8(e, g + 0x8a) ? 0x7f : 0);
    d = P8(d, R8(e, g + 0x8b));
    d = P32(d, R32(e, g + 0xc));
    d = P32(d, R32(e, g + 0x14));
    d = P16(d, R16(e, g + 0x7c));
    d = P16(d, R16(e, g + 0x7e));
    d = CP(e, d, g + 0x18, 0x28);
    d = CP(e, d, g + 0x40, 0x28);
    d = P8(d, R8(e, g + 0x8d));
    d = P8(d, R8(e, g + 0x8e));
    d = CP(e, d, g + 0x90, 7 * 12);
    uint32_t nt = R32(e, g + 0x10);
    for (uint32_t i = 0; i < nt; i++) d = ww_town(e, R32(e, g + 0x68) + i * 0x9f8u, d);
    d = CP(e, d, R32(e, g + 0x6c), nt * nt);
    d = P8(d, 0xf1); d = P8(d, 0xf2); d = P8(d, 0xf3); d = P8(d, 0xf4);
    for (uint32_t i = 0; i < nt; i++) d = ww_townext(e, R32(e, WW_TOWNEXT_P) + i * 0x1024u, d);
    for (uint32_t i = 0; i < R16(e, g + 6); i++) d = CP(e, d, R32(e, g + 0x70) + i * 20u, 20);   /* FUN_004d3250 */
    /* the office free chain: each free slot's tag := 0xffff */
    for (uint32_t k = R16(e, g + 0x7e); k < R16(e, g + 8); ) {
        uint32_t o = R32(e, g + 0x74) + 0x44cu * k;
        W16(e, o + 0x2c4, 0xffff);
        k = R16(e, o + 0x2c8);
    }
    for (uint32_t i = 0; i < R16(e, g + 8); i++) d = ww_office(e, R32(e, g + 0x74) + i * 0x44cu, d);
    for (uint32_t i = 0; i < R16(e, g + 0xa); i++) d = ww_merchant(e, R32(e, g + 0x78) + i * 0x650u, d);
    d = w_blob(e, g + 0xe8, d);
    for (uint32_t i = 0; i < 15; i++) d = w_slot(e, g + 0xb10 + 0x2c * i, d);
    uint32_t nodes = R32(e, g + 0xe4);
    d = P8(d, nodes != 0);
    if (nodes) d = w_gwnodes(e, nodes, d);
    return P8(d, R8(e, g + 0x8f));
}
/* FUN_0052f760 */
uint32_t ww_gw_size(ww_env_t *e, uint32_t g)
{
    uint32_t nt = R32(e, g + 0x10), n = 198;
    for (uint32_t i = 0; i < nt; i++) n += s_town(e, R32(e, g + 0x68) + i * 0x9f8u);
    n += nt * nt + 4;
    for (uint32_t i = 0; i < nt; i++) n += s_townext(e, R32(e, WW_TOWNEXT_P) + i * 0x1024u);
    n += R16(e, g + 6) * 20u;
    for (uint32_t i = 0; i < R16(e, g + 8); i++)
        n += R16(e, R32(e, g + 0x74) + i * 0x44cu + 0x2c4) != 0xffff ? 1100 : 6;     /* FUN_004fed30 */
    for (uint32_t i = 0; i < R16(e, g + 0xa); i++) n += s_merchant(e, R32(e, g + 0x78) + i * 0x650u);
    n += s_blob(e, g + 0xe8);
    for (uint32_t i = 0; i < 15; i++) n += 16u * R16(e, g + 0xb2c + 0x2c * i) + 30;
    for (uint32_t p = R32(e, g + 0xe4); p; p = R32(e, p)) n += 19;               /* FUN_00533cf0 */
    return n + 2;
}

/* ===== SHIPS ====================================================================================== */

/* FUN_005162d0 — the ship core (+0x0..+0x54) and, when the route is owned, its waypoints. The route pointer +0x24
 * itself is written verbatim (the reader zeroes it). */
static uint8_t *w_shipcore(ww_env_t *e, uint32_t s, uint8_t *d)
{
    d = P16(d, R16(e, s + 4));
    d = P8(d, R8(e, s + 0)); d = P8(d, R8(e, s + 14)); d = P8(d, R8(e, s + 15));
    d = P8(d, R8(e, s + 1)); d = P8(d, R8(e, s + 3)); d = P8(d, R8(e, s + 2));
    d = P32(d, R32(e, s + 16)); d = P32(d, R32(e, s + 20));
    d = P16(d, R16(e, s + 6)); d = P16(d, R16(e, s + 8)); d = P16(d, R16(e, s + 10)); d = P16(d, R16(e, s + 12));
    d = CP(e, d, s + 24, 28);                            /* 7 dwords +0x18..+0x34 */
    d = P16(d, R16(e, s + 52));
    uint32_t route = R32(e, s + 0x24), nt = R32(e, WW_GW + 0x10);
    uint8_t own = 0;
    if (route) own = (R8(e, s + 55) >= nt || R8(e, s + 56) >= nt) ? 1 : R8(e, s + 54);
    d = P8(d, own);
    d = P8(d, R8(e, s + 55)); d = P8(d, R8(e, s + 56)); d = P8(d, R8(e, s + 57));
    d = P8(d, R8(e, s + 59)); d = P8(d, R8(e, s + 58));
    d = CP(e, d, s + 60, 8);                             /* 4 u16s */
    d = CP(e, d, s + 68, 16);                            /* 4 dwords */
    if (own) {
        uint16_t n = R16(e, route + 4);
        uint32_t pts = R32(e, route);
        d = P16(d, n);
        for (uint32_t k = 0; k < n; k++) { d = P16(d, R16(e, pts + 4 * k)); d = P16(d, R16(e, pts + 4 * k + 2)); }
    }
    return d;
}
/* FUN_00516280 — clears +0x36 of a route-less ship */
static uint32_t s_shipcore(ww_env_t *e, uint32_t s)
{
    uint32_t route = R32(e, s + 0x24), nt = R32(e, WW_GW + 0x10);
    int own;
    if (route) own = R8(e, s + 55) >= nt || R8(e, s + 56) >= nt || R8(e, s + 54) != 0;
    else { W8(e, s + 54, 0); own = 0; }
    return own ? 4u * R32(e, route + 4) + 86 : 84;
}

/* FUN_005177d0 — one ship slot (0x180): state +0x134 < 0x17 = a live ship */
uint8_t *ww_ship(ww_env_t *e, uint32_t s, uint8_t *d)
{
    uint16_t st = R16(e, s + 0x134);
    d = P16(d, st);
    if (st >= 0x17) {
        d = P16(d, R16(e, s + 6));
        return P8(d, R8(e, s + 0x137));
    }
    d = w_shipcore(e, s, d);
    d = CP(e, d, s + 0x54, 0x60);
    d = CP(e, d, s + 0xb4, 0x64);
    d = P32(d, R32(e, s + 0x124)); d = P32(d, R32(e, s + 0x128)); d = P32(d, R32(e, s + 0x12c));
    d = P16(d, R16(e, s + 0x130)); d = P16(d, R16(e, s + 0x132));
    d = P8(d, R8(e, s + 0x136)); d = P8(d, R8(e, s + 0x137)); d = P8(d, R8(e, s + 0x13a)); d = P8(d, R8(e, s + 0x13b));
    d = P16(d, R16(e, s + 0x138));
    d = CP(e, d, s + 0x13c, 0x20);
    d = P8(d, R8(e, s + 0x15c)); d = P8(d, R8(e, s + 0x15d)); d = P8(d, R8(e, s + 0x15f)); d = P8(d, R8(e, s + 0x15e));
    return CP(e, d, s + 0x160, 0x20);
}

/* FUN_005137e0 — one owned-fleet controller: +0x8..+0x18 in place, the optional map, the 8-byte entries */
static uint8_t *w_fleet(ww_env_t *e, uint32_t f, uint8_t *d)
{
    uint16_t n = R16(e, f + 8);
    d = CP(e, d, f + 8, 16);
    uint32_t map = R32(e, f);
    d = P8(d, map ? 0x7f : 0);
    if (map) d = w_map(e, map, d);
    if (n) d = CP(e, d, R32(e, f + 4), 8u * n);
    return d;
}

/* FUN_00504010 — SHIPS */
uint8_t *ww_ships(ww_env_t *e, uint32_t c, uint8_t *d)
{
    d = P16(d, 0x85);
    static const uint16_t h[] = { 0xe0, 0xe2, 0xe4, 0xe8, 0xea, 0xec, 0xee, 0xf0, 0xf2, 0xf4, 0xf6, 0xe6, 0xfa, 0xfc,
                                  0xfe, 0xf8 };
    for (unsigned k = 0; k < 16; k++) d = P16(d, R16(e, c + h[k]));
    for (uint32_t i = 0; i < R16(e, c + 0xf2); i++) {   /* FUN_004fde30 */
        uint32_t r = R32(e, c) + 16 * i;
        d = P16(d, R16(e, r));
        d = P8(d, R8(e, r + 2)); d = P8(d, R8(e, r + 3));
        d = P32(d, R32(e, r + 4));
        d = P16(d, R16(e, r + 12));
        d = P8(d, R8(e, r + 8)); d = P8(d, R8(e, r + 9)); d = P8(d, R8(e, r + 10)); d = P8(d, R8(e, r + 11));
        d = P8(d, R8(e, r + 14) != 0);
        d = P8(d, R8(e, r + 15));
    }
    for (uint32_t i = 0; i < R16(e, c + 0xf4); i++) d = ww_ship(e, R32(e, c + 4) + 0x180u * i, d);
    for (uint32_t i = 0; i < R16(e, c + 0xf6); i++) d = CP(e, d, R32(e, c + 8) + 60u * i, 58);   /* FUN_005013d0 */
    d = CP(e, d, c + 0x20, 0xc0);
    for (unsigned i = 0; i < 5; i++) {
        uint32_t f = R32(e, c + 0xc + 4 * i);
        d = P8(d, f ? 0x7f : 0);
        if (f) d = w_fleet(e, f, d);
    }
    return d;
}
/* FUN_00503f70 */
uint32_t ww_ships_size(ww_env_t *e, uint32_t c)
{
    uint32_t n = R16(e, c + 0xf2) * 16u + 39;
    for (uint32_t i = 0; i < R16(e, c + 0xf4); i++) {
        uint32_t s = R32(e, c + 4) + 0x180u * i;
        n += R16(e, s + 0x134) < 0x17 ? s_shipcore(e, s) + 288 : 5;               /* FUN_005177b0 */
    }
    n += R16(e, c + 0xf6) * 58u + 192;
    for (unsigned i = 0; i < 5; i++) {
        uint32_t f = R32(e, c + 0xc + 4 * i);
        if (f) n += 17 + (R32(e, f) ? s_map(e, R32(e, f)) : 0) + 8u * R16(e, f + 8);   /* FUN_005137b0 */
    }
    return n;
}

/* ===== pending ops, the ring, the scheduler ======================================================= */

static int op_blob8(uint8_t op)  { return op == 41 || op == 71 || op == 99 || op == 0x83; }
static int op_blob16(uint8_t op) { return (op >= 0x3c && op <= 0x40) || op == 113; }

/* FUN_0051a8d0 — one 0x10 op record (+0x8/+0xc written as they are: pointer / length) */
static uint8_t *w_op(ww_env_t *e, uint32_t r, uint8_t *d)
{
    d = CP(e, d, r, 8);
    uint8_t op = R8(e, r + 4);
    if (op_blob8(op)) {
        d = CP(e, d, r + 8, 8);
        return CP(e, d, R32(e, r + 8), R32(e, r + 12));
    }
    if (op_blob16(op)) {
        uint32_t h = R32(e, r + 8);
        d = CP(e, d, h, 16);
        return CP(e, d, R32(e, r + 12), R32(e, h));
    }
    return CP(e, d, r + 8, 8);
}
/* FUN_004d62b0 */
uint8_t *ww_pendops(ww_env_t *e, uint32_t p, uint8_t *d)
{
    d = P32(d, 0xaffe0005u);
    d = P16(d, R16(e, p + 6)); d = P16(d, R16(e, p + 4)); d = P16(d, R16(e, p + 8)); d = P16(d, R16(e, p + 10));
    for (uint32_t i = 0; i < R16(e, p + 6); i++) d = w_op(e, R32(e, p) + 16 * i, d);
    return d;
}
/* FUN_004d6270 (+ FUN_0051a890) */
uint32_t ww_pendops_size(ww_env_t *e, uint32_t p)
{
    uint32_t n = 12;
    for (uint32_t i = 0; i < R16(e, p + 6); i++) {
        uint32_t r = R32(e, p) + 16 * i;
        uint8_t op = R8(e, r + 4);
        n += op_blob8(op) ? R32(e, r + 12) + 16 : op_blob16(op) ? R32(e, R32(e, r + 8)) + 24 : 16;
    }
    return n;
}

/* FUN_004d4b60 / FUN_004d4b40 */
uint8_t *ww_ring(ww_env_t *e, uint32_t r, uint8_t *d)
{
    d = P32(d, R32(e, r));
    return CP(e, d, R32(e, r + 4), 220u * R16(e, r + 2));
}
uint32_t ww_ring_size(ww_env_t *e, uint32_t r) { return 220u * R16(e, r + 2) + 4; }

/* FUN_004f39e0 — an opcode-52 chain: per node {+4, +5, sign(+6), +6}, 0x7f between nodes, 0 at the end */
static uint8_t *w_chain(ww_env_t *e, uint32_t n, uint8_t *d)
{
    for (;;) {
        int8_t v = (int8_t)R8(e, n + 6);
        d = P8(d, R8(e, n + 4)); d = P8(d, R8(e, n + 5)); d = P8(d, (uint8_t)(v >> 7)); d = P8(d, (uint8_t)v);
        n = R32(e, n);
        if (!n) return P8(d, 0);
        d = P8(d, 0x7f);
    }
}
/* FUN_004d80f0 */
uint8_t *ww_sched(ww_env_t *e, uint32_t s, uint8_t *d)
{
    uint16_t n = R16(e, s + 12);
    d = P16(d, R16(e, s + 8)); d = P16(d, R16(e, s + 10)); d = P16(d, n);
    d = CP(e, d, R32(e, s), 24u * n);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t r = R32(e, s) + 24 * i;
        uint16_t op = R16(e, r + 6);
        if (op == 27) {
            uint16_t k = R16(e, r + 18);
            if (k) d = CP(e, d, R32(e, r + 12), 4u * k);
        } else if (op == 52 && R8(e, r + 21) >= 7) {
            if (R32(e, r + 8)) d = w_chain(e, R32(e, r + 8), d);
        }
    }
    return d;
}
/* FUN_004d8080 (+ FUN_004f39c0) */
uint32_t ww_sched_size(ww_env_t *e, uint32_t s)
{
    uint16_t n = R16(e, s + 12);
    uint32_t sz = 24u * n + 6;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t r = R32(e, s) + 24 * i;
        uint16_t op = R16(e, r + 6);
        if (op == 27) sz += 4u * R16(e, r + 18);
        else if (op == 52 && R8(e, r + 21) >= 7)
            for (uint32_t p = R32(e, r + 8); p; p = R32(e, p)) sz += 5;
    }
    return sz;
}

/* ===== AI players ================================================================================= */

/* FUN_0061a790 + FUN_00626310 (this = unit+0x4) — one unit, 47 bytes */
static uint8_t *w_aiunit(ww_env_t *e, uint32_t u, uint8_t *d)
{
    d = P16(d, R16(e, u + 0x128));
    d = P8(d, R8(e, u + 0x12a)); d = P8(d, R8(e, u + 0x130)); d = P8(d, R8(e, u + 0x131)); d = P8(d, R8(e, u + 0x132));
    d = P16(d, R16(e, u + 0x13a));
    d = P8(d, R8(e, u + 0x13d)); d = P8(d, R8(e, u + 0x13e));
    d = P16(d, R16(e, u + 0x140));
    d = P8(d, R8(e, u + 0x142));
    d = P32(d, R32(e, u + 0x144));
    d = P8(d, R8(e, u + 0x162));
    uint32_t c = u + 4;
    d = P32(d, R32(e, c));
    d = CP(e, d, c + 4, 10);                             /* 5 u16s +0x4..+0xe */
    d = CP(e, d, c + 16, 12);                            /* 3 dwords */
    d = P16(d, R16(e, c + 32));
    return P8(d, R8(e, c + 34));
}

/* FUN_00602e20 — one auto-route record, 31 bytes */
static uint8_t *w_airoute(ww_env_t *e, uint32_t r, uint8_t *d)
{
    d = CP(e, d, r, 12);
    d = CP(e, d, r + 12, 12);
    d = P8(d, R8(e, r + 24));
    d = P32(d, R32(e, r + 28));
    return P16(d, R16(e, r + 36));
}

/* FUN_00604220 — the base player walk */
static uint8_t *w_aip_base(ww_env_t *e, uint32_t p, uint8_t *d)
{
    uint8_t ng = R8(e, p + 0x558);
    d = P8(d, ng);
    static const uint16_t h[] = { 0x658, 0x65a, 0x10, 0x65c, 0x65e, 0x660, 0xad4, 0xad6, 0xad8, 0xada };
    for (unsigned k = 0; k < 10; k++) d = P16(d, R16(e, p + h[k]));
    d = P32(d, R32(e, p + 0xadc));
    d = P8(d, R8(e, p + 0x12e8));
    d = P16(d, R16(e, p + 0x130c));
    d = P8(d, R8(e, p + 0x130e)); d = P8(d, R8(e, p + 0x5c));
    d = P8(d, R8(e, p + 0x670)); d = P8(d, R8(e, p + 0x671));
    d = P8(d, R8(e, p + 0x1e90)); d = P8(d, R8(e, p + 0x1e91));
    d = P8(d, R8(e, p + 0xaca)); d = P8(d, R8(e, p + 0xacb));
    d = P16(d, R16(e, p + 0x1e94));
    d = P8(d, R8(e, p + 0xad2));
    for (uint32_t v = 0; v < R8(e, p + 0x558); v++) {
        d = P16(d, R16(e, p + 0x35a + 2 * v));
        d = P8(d, R8(e, p + 0x5d + v));
        d = P8(d, R8(e, p + 0x559 + v));
        if (v < 2) d = P32(d, R32(e, p + 0xa84 + 4 * v));
    }
    uint16_t nw = R16(e, p + 0xace);
    d = P16(d, nw);
    for (uint32_t v = 0; v < R16(e, p + 0xace); v++) d = P32(d, R32(e, R32(e, p + 0x664) + 4 * v));
    for (uint32_t j = 0; j < R16(e, p + 0x14); j++) d = P16(d, R16(e, R32(e, p + 0xc) + 2 * j));
    for (uint32_t j = 0; j < R16(e, p + 0x14); j++) d = P16(d, R16(e, R32(e, p + 8) + 2 * j));
    d = CP(e, d, p + 0x672, 512);
    d = CP(e, d, p + 0x872, 512);
    for (uint32_t v = R16(e, p + 0x10); v != 0xffff; v = R16(e, R32(e, p + 0xc) + 2 * v))
        d = w_aiunit(e, R32(e, R32(e, p + 4) + 4 * v), d);
    for (uint32_t v = R16(e, p + 0x65c); v != 0xffff; v = R16(e, R32(e, p + 0xc) + 2 * v))
        d = w_aiunit(e, R32(e, R32(e, p + 4) + 4 * v), d);
    for (uint32_t i = 0; i < R16(e, p + 0xacc); i++)
        if ((1u << (i & 0x1f)) & R32(e, R32(e, p + 0x664) + 4 * (i >> 5)))
            d = w_airoute(e, R32(e, R32(e, p + 0x668) + 4 * i), d);
    return d;
}
static uint32_t s_aip_base(ww_env_t *e, uint32_t p)   /* FUN_00604140 */
{
    uint32_t n = 4u * (R16(e, p + 0x14) + R8(e, p + 0x558) + R16(e, p + 0xace)) + 1073;
    for (uint32_t v = R16(e, p + 0x10); v != 0xffff; v = R16(e, R32(e, p + 0xc) + 2 * v)) n += 47;
    for (uint32_t v = R16(e, p + 0x65c); v != 0xffff; v = R16(e, R32(e, p + 0xc) + 2 * v)) n += 47;
    for (uint32_t i = 0; i < R16(e, p + 0xacc); i++)
        if ((1u << (i & 0x1f)) & R32(e, R32(e, p + 0x664) + 4 * (i >> 5))) n += 31;
    return n;
}

/* vtbl+0xc: FUN_00604220 (base) / FUN_005fbea0 (extended: a 29-byte prefix, then the base walk) */
uint8_t *ww_aiplayer(ww_env_t *e, uint32_t p, uint8_t *d)
{
    uint32_t vt = R32(e, p);
    if (vt == WW_VT_AIP_X) {
        if (R16(e, p + 0x2f18)) W8(e, p + 0x5e, 1);
        d = P8(d, R8(e, p + 0x1e98));
        for (unsigned i = 0; i < 4; i++) {
            d = P32(d, R32(e, p + 0x1ec4 + 4 * i));
            d = P8(d, R8(e, p + 0x1eae + i));
            d = P8(d, R8(e, p + 0x1eb2 + i));
            d = P8(d, R8(e, p + 0x1ebe + i));
        }
    } else if (vt != WW_VT_AIP) {
        e->err = 1;
    }
    return w_aip_base(e, p, d);
}

/* FUN_00611950 — the manager: the live player count, per player {class byte (vtbl+0x28), vtbl+0xc}, then the
 * registration table (+0xc30 entries of 12 B {ptr, ?, count}) */
uint8_t *ww_aimgr(ww_env_t *e, uint32_t m, uint8_t *d)
{
    uint8_t np = 0;
    for (unsigned i = 0; i < 0xff; i++) if (R32(e, m + 4 * i)) np++;
    d = P8(d, np);
    for (unsigned i = 0; i < 0xff; i++) {
        uint32_t p = R32(e, m + 4 * i);
        if (!p) continue;
        d = P8(d, R32(e, p) == WW_VT_AIP_X);
        d = ww_aiplayer(e, p, d);
    }
    uint32_t nr = R32(e, m + 0xc34), tbl = R32(e, m + 0xc30), live = 0;
    for (uint32_t v = 0; v < nr; v++) if (R32(e, tbl + 12 * v + 8)) live++;
    d = P32(d, live);
    for (uint32_t v = 0; v < R32(e, m + 0xc34); v++) {
        uint32_t en = R32(e, m + 0xc30) + 12 * v, cnt = R32(e, en + 8);
        if (!cnt) continue;
        d = P32(d, v);
        d = P32(d, cnt);
        for (uint32_t k = 0; k < R32(e, en + 8); k++) d = CP(e, d, R32(e, en) + 8 * k, 8);
    }
    return d;
}
/* FUN_006118f0 (vtbl+0x8: FUN_00604140 / FUN_005fbe90 = +29) */
uint32_t ww_aimgr_size(ww_env_t *e, uint32_t m)
{
    uint32_t n = 1;
    for (unsigned i = 0; i < 0xff; i++) {
        uint32_t p = R32(e, m + 4 * i);
        if (p) n += s_aip_base(e, p) + (R32(e, p) == WW_VT_AIP_X ? 29 : 0) + 1;
    }
    n += 4;
    for (uint32_t v = 0; v < R32(e, m + 0xc34); v++) {
        uint32_t cnt = R32(e, R32(e, m + 0xc30) + 12 * v + 8);
        if (cnt) n += 8 * cnt + 8;
    }
    return n;
}

/* ===== names ====================================================================================== */

static const uint16_t names_start[3] = { 0xd0, 0xd2, 0xd6 };

/* FUN_00511c60 — 40 x "A", the three '#'-terminated custom-name lists (each entry NUL-terminated in its pool
 * first, retail), the extra-names pool */
uint8_t *ww_names(ww_env_t *e, uint32_t n, uint8_t *d)
{
    for (unsigned i = 0; i < 40; i++) { d = P8(d, 0x41); d = P8(d, 0); }
    for (unsigned l = 0; l < 3; l++) {
        uint32_t pool = R32(e, n + 0xa8 + 4 * l), offs = R32(e, n + 0xbc + 4 * l);
        for (unsigned j = 0; j < 20; j++) {
            uint32_t ix = j + R16(e, n + names_start[l]);
            W8(e, pool + R16(e, offs + 2 * ix + 2) - 1, 0);
            uint32_t s = pool + R16(e, offs + 2 * ix);
            uint8_t c;
            do { c = R8(e, s++); d = P8(d, c); } while (c);
        }
        d = P8(d, '#');
    }
    uint16_t cnt = (uint16_t)(R16(e, n + 0xda) - R16(e, n + 0xd8));
    d = P16(d, cnt);
    uint32_t tbl = R32(e, n + 0xcc);
    if (!tbl) return P16(d, 0);
    uint16_t sz = R16(e, tbl + 2 * cnt);
    d = P16(d, sz);
    return CP(e, d, R32(e, n + 0xb8), sz);
}
/* FUN_00511b90 */
uint32_t ww_names_size(ww_env_t *e, uint32_t n)
{
    uint32_t sz = 83;
    for (unsigned l = 0; l < 3; l++) {
        uint32_t pool = R32(e, n + 0xa8 + 4 * l), offs = R32(e, n + 0xbc + 4 * l);
        for (unsigned j = 0; j < 20; j++) {
            uint32_t s = pool + R16(e, offs + 2 * (j + R16(e, n + names_start[l])));
            uint8_t c;
            do { c = R8(e, s++); sz++; } while (c);
        }
    }
    sz += 4;
    uint32_t tbl = R32(e, n + 0xcc);
    if (tbl) sz += R16(e, tbl + 2 * (uint16_t)(R16(e, n + 0xda) - R16(e, n + 0xd8)));
    return sz;
}

/* ===== the .pat main state ======================================================================== */

/* FUN_00549cc0 — the header (it first refreshes the settings record from GAME_WORLD and the player's merchant,
 * then copies its 0x4c bytes), the three request dwords, the seven blocks */
uint8_t *ww_pat(ww_env_t *e, uint32_t self, uint8_t *d)
{
    uint32_t S = R32(e, WW_SETTINGS_P), g = WW_GW;
    d = P32(d, 0x0085affeu);
    W8(e, S + 0x1a, R8(e, g));
    W8(e, S + 0x1b, (uint8_t)(R8(e, g + 1) + 1));
    W16(e, S + 0x1c, R16(e, g + 2));
    uint32_t mer = R32(e, g + 0x78) + 0x650u * R32(e, WW_CUR_MERCHANT);
    W8(e, S + 0x1e, (R8(e, self) & 0xc) ? 0 : R8(e, mer + 0x19));
    memset(M(e, S + 0x27), 0, 0x14);
    {   /* strcpy: the name may run past the 0x14 field (its tail is then cut at +0x3b below) */
        uint32_t src = R32(e, WW_TOWN_NAMES + 4u * R8(e, mer + 0x19)), dst = S + 0x27;
        uint8_t c;
        do { c = R8(e, src++); W8(e, dst++, c); } while (c);
    }
    W8(e, S + 0x3b, 0);
    W8(e, S + 0x3b, (uint8_t)(R8(e, S + 0x3b) | (uint8_t)(R8(e, mer + 0x1a) << 7)));
    W8(e, S + 0x3b, (uint8_t)(R8(e, S + 0x3b) | R8(e, mer + R8(e, mer + 0x19) + 0x39c)));
    memset(M(e, S + 0x3c), 0, 0x10);
    d = CP(e, d, S, 0x4c);
    d = P32(d, R32(e, self + 0x8d4));
    d = P32(d, R32(e, self + 0x8d8));
    d = P32(d, R32(e, self + 0x8dc));
    d = P32(d, AFFE);
    d = ww_gw(e, WW_GW, d);                  d = P32(d, AFFE);
    d = ww_ships(e, WW_SHIPS, d);            d = P32(d, AFFE);
    d = ww_pendops(e, WW_PENDOPS, d);        d = P32(d, AFFE);
    d = ww_ring(e, WW_RING, d);              d = P32(d, AFFE);
    d = ww_sched(e, WW_SCHED, d);            d = P32(d, AFFE);
    d = ww_aimgr(e, WW_AIMGR, d);  d = P32(d, AFFE);
    d = ww_names(e, WW_NAMES, d);
    return P32(d, AFFE);
}
/* FUN_00549c60 */
uint32_t ww_pat_size(ww_env_t *e)
{
    uint32_t n = ww_gw_size(e, WW_GW) + 124;
    n += ww_ships_size(e, WW_SHIPS);
    n += ww_pendops_size(e, WW_PENDOPS);
    n += ww_ring_size(e, WW_RING);
    n += ww_sched_size(e, WW_SCHED);
    n += ww_aimgr_size(e, WW_AIMGR);
    return n + ww_names_size(e, WW_NAMES);
}

/* ===== the .pst =================================================================================== */

/* FUN_0054d080 — a list of {u32 n, n x 0x204 B, next} segment nodes; a 1 byte before every later segment, 0 at
 * the end */
static uint8_t *w_pstlist(ww_env_t *e, uint32_t l, uint8_t *d)
{
    for (;;) {
        uint32_t n = R32(e, l);
        d = P32(d, n);
        d = CP(e, d, R32(e, l + 4), 516u * n);
        l = R32(e, l + 8);
        if (!l) return P8(d, 0);
        d = P8(d, 1);
    }
}
static uint32_t s_pstlist(ww_env_t *e, uint32_t l)   /* FUN_0054d050 */
{
    uint32_t n = 0;
    for (; l; l = R32(e, l + 8)) n += 516u * R32(e, l) + 5;
    return n;
}

/* FUN_0054cbd0 — one 0x2310 merchant record: the 8-byte head, its 0x50 slots (0x6c of each 0x70), the +0x6
 * chained extras (a missing link repeats slot 0, retail) */
static uint8_t *w_pstrec(ww_env_t *e, uint32_t r, uint8_t *d)
{
    d = CP(e, d, r, 8);
    for (unsigned k = 0; k < 32; k++) d = CP(e, d, r + 8 + 0x70 * k, 0x6c);
    for (unsigned k = 0; k < 24; k++) d = CP(e, d, r + 0xe08 + 0x70 * k, 0x6c);
    for (unsigned k = 0; k < 24; k++) d = CP(e, d, r + 0x1888 + 0x70 * k, 0x6c);
    uint32_t x = R32(e, r + 0x2308);
    for (uint32_t k = R16(e, r + 6); k; k--) {
        if (x) { d = CP(e, d, x, 0x6c); x = R32(e, x + 0x6c); }
        else d = CP(e, d, r + 8, 0x6c);
    }
    return d;
}

uint8_t *ww_pst(ww_env_t *e, uint32_t o, uint8_t *d)
{
    d = P32(d, 0xaffe000bu);
    d = CP(e, d, o, 12);
    for (unsigned i = 0; i < 4; i++) {
        uint32_t l = R32(e, o + 0xc + 4 * i);
        d = P8(d, l != 0);
        if (l) d = w_pstlist(e, l, d);
        d = P32(d, 0xaffeaffeu);
    }
    uint32_t r = R32(e, o + 0x1c);
    for (uint32_t k = 0; k < R16(e, o + 10); k++) {
        if (r) { d = w_pstrec(e, r, d); r = R32(e, r + 0x230c); }
        else if (e->new_mrec) d = w_pstrec(e, e->new_mrec(e->ctx), d);
        else { memset(d, 0, 8 + 80 * 0x6c); d += 8 + 80 * 0x6c; }
    }
    return P32(d, 0xaffeaffeu);
}
/* FUN_0054d7f0 — recounts the record count (+0xa) and each record's chain (+0x6, FUN_0054cb90) as it sizes; the
 * third list is counted one byte larger (retail) */
uint32_t ww_pst_size(ww_env_t *e, uint32_t o)
{
    uint32_t n = 36;
    n += s_pstlist(e, R32(e, o + 0xc)) + 1;
    n += s_pstlist(e, R32(e, o + 0x10)) + 1;
    if (R32(e, o + 0x14)) n += s_pstlist(e, R32(e, o + 0x14)) + 1;
    n += 1;
    n += s_pstlist(e, R32(e, o + 0x18)) + 1;
    W16(e, o + 10, 0);
    for (uint32_t r = R32(e, o + 0x1c); r; r = R32(e, r + 0x230c)) {
        W16(e, o + 10, (uint16_t)(R16(e, o + 10) + 1));
        uint16_t c = 0;
        for (uint32_t x = R32(e, r + 0x2308); x; x = R32(e, x + 0x6c)) c++;
        W16(e, r + 6, c);
        n += (uint32_t)(c + 80) * 108 + 8;
    }
    return n;
}
