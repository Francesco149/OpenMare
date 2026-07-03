/*
 * worldsave.h — the GAME_WORLD save-state deserializer: the `.pat` main
 * state's first sub-block (towns / economy / world header).
 *
 * Port of FUN_0052fb60 (Patrician3.exe @ 0x52fb60) — GAME_WORLD::deserialize,
 * the first length-prefixed sub-block FUN_00549f40 (the `.pat` main-state
 * reader) dispatches after the global-state header — and its whole per-town
 * subtree:
 *
 *   FUN_0052fb60  world header fields -> GAME_WORLD, then per town:
 *     FUN_0051b520  town record (this = towns + i*0x9f8), composed of
 *       FUN_00527ac0    block A: storage + economy core (+0x000..+0x6d3)
 *         FUN_0052df20    the 0x2c0-byte storage struct (stocks/consumption/
 *                         production/weapons) — shared with offices
 *         FUN_00528070    post-load price-threshold recompute (derived data)
 *       FUN_00525e30    block B: +0x82c..+0x83f
 *       FUN_0051ec10    town map + buildings list (+0x75c..+0x792, +0x9b4…)
 *         FUN_004fe240    map header (this = town+0x794)
 *         FUN_004f9770    map object + W*H tile grid (this = town+0x7a4)
 *         FUN_0051f100    buildings-array grow + free-slot pop
 *       FUN_0052a2b0    shipyard (+0x810..+0x82b)
 *       FUN_00528870    civic block (+0x6d4..+0x75b)
 *       FUN_00510070    x21 facilities (this = town+0x840+i*0x10, 0x10 B each)
 *       (tail)          +0x990..+0x9e9 + the 0x14-byte node list (+0x9b4)
 *
 * Full RE: docs/findings/save-game-format.md (the load-save chain + this
 * block's byte layout) and docs/findings/economy-records.md (the runtime
 * record model this fills). Quirks #90 (container codec), #91+ (this block).
 * The version `ver` is the .pat header's high u16 (buf[2..3]); the shipped
 * mission fixtures are version 0x82, but every version gate in the retail
 * walk is transcribed.
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE (pure, host-tested): the complete header + per-town byte walk with
 *     every version gate; the town records kept as retail-layout 0x9f8 byte
 *     images (ws_town_t.raw — accessors below); the derived-threshold
 *     recompute FUN_00528070 verbatim; the legacy building-id remaps.
 *   NOT here (yet): the sub-blocks FUN_0052fb60 walks AFTER the towns —
 *     the per-town 0x1024 side array (DAT_006df270, FUN_00633730), the
 *     gw+0x70 0x14-byte records (FUN_004d32f0), offices (FUN_004feff0),
 *     merchants (FUN_004f4100), and the trailing singletons
 *     (FUN_005351d0 / FUN_0052bbe0 / FUN_00533da0). worldsave_gw_read stops
 *     after the town-distance matrix and returns the cursor for them.
 *     Also not here: the DAT_006cbdc8 singleton alloc (FUN_00444ba0) and
 *     FUN_004482c0() — global-manager bring-up with no cursor interaction.
 *
 * Byte-image representation: retail records embed live heap POINTERS at
 * three town offsets (+0x75c buildings array, +0x80c map tile grid, +0x9b4
 * node-list head). A 32-bit pointer can't round-trip a 64-bit host, so the
 * image keeps those 4-byte slots ZERO and the port carries the heap data in
 * native side fields (bld / grid / nodes below). Everything else — counts,
 * heads, capacities included — lives in the image at retail offsets.
 */
#ifndef OPENMARE_WORLDSAVE_H
#define OPENMARE_WORLDSAVE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define WS_TOWN_STRIDE 0x9f8       /* towns array stride (gw+0x68) */
#define WS_FACILITY_COUNT 0x15     /* 21 facilities per town (+0x840, 0x10 B) */
#define WS_BLD_ENTRY 8             /* buildings-list entry size (+0x75c array) */

/*
 * One 0x14-byte town list node (the +0x9b4 singly-linked list; retail
 * pushes each loaded node on the head, so its runtime order is the REVERSE
 * of file order; we keep FILE order and note it). Node +0x0 is the next
 * pointer (not save data). The +0xc..+0x13 payload is stored BIG-endian in
 * the save — the only big-endian fields met in the format so far; decoded
 * to native here exactly as FUN_0050fd40 does.
 */
typedef struct {
    uint32_t f04;      /* node+0x4  <- u32 */
    uint32_t f08;      /* node+0x8  <- u32, ver >= 0x80 only (else 0) */
    uint16_t be0c;     /* node+0xc  <- u16 BIG-endian */
    uint16_t be0e;     /* node+0xe  <- u16 BIG-endian */
    uint8_t  b10;      /* node+0x10 <- u8 */
    uint8_t  b11;      /* node+0x11 <- u8 */
    int16_t  be12;     /* node+0x12 <- i16 BIG-endian (first byte sign-extends) */
} ws_townnode_t;

/*
 * One town record: the retail 0x9f8 byte image + the native heap sides.
 * Known field map (offsets byte-confirmed; docs/findings/economy-records.md
 * has the consolidated table): stocks +0x004, business consumption +0x064,
 * production +0x0c4/+0x490, weapons +0x124, cutlasses +0x2bc, slot id
 * +0x2c0, town id +0x2c1, status flags +0x2c8, favour divisor +0x2d4,
 * citizen consumption +0x310, price thresholds +0x4f0 (4 x i32 per good),
 * specialty +0x6f0, trade-partner flags +0x76c, office chain head +0x784,
 * map centre +0x800/+0x801, shipyard +0x810, facilities +0x840, population
 * +0x968 (u16; read by the threshold recompute), harbor-ice +0x9b8..+0x9c4.
 */
typedef struct {
    uint8_t raw[WS_TOWN_STRIDE];

    /* native mirrors of the three embedded heap pointers (slots kept 0 in
     * raw): buildings array +0x75c (capacity u16 raw+0x776, free head
     * +0x760, used head +0x764, 8-byte entries), map tile grid +0x80c
     * (w = i32 raw+0x7a8, h = i32 raw+0x7ac, w*h bytes), node list +0x9b4. */
    uint8_t       *bld;
    uint8_t       *grid;
    ws_townnode_t *nodes;      /* [node_count], in FILE order */
    uint16_t       node_count;
} ws_town_t;

/*
 * The deserialized world block. gw[] is the GAME_WORLD byte image for the
 * save-header region the walk writes (+0x00..+0xff): counts (+0x10 towns,
 * +0x0a merchants, +0x08 office capacity/sentinel, +0x06 aux count), the
 * tick +0x14, the two 40-entry per-slot town byte tables +0x18 (slot ->
 * town id; = retail DAT_006de4b8) and +0x40 (slot -> class byte; =
 * DAT_006de4e0) — FUN_00527ac0 re-derives their entries per town on load —
 * the office free-list head +0x7e, flag bytes +0x89..+0x8f, and the seven
 * 12-byte records at +0x90. The array-pointer slots (+0x68 towns, +0x6c
 * distance matrix, +0x70/+0x74/+0x78) stay zero; native sides below.
 */
typedef struct {
    uint8_t    gw[0x100];
    ws_town_t *towns;          /* gw+0x68; [town_count] */
    uint8_t   *town_dist;      /* gw+0x6c; [town_count * town_count] bytes */
} worldsave_t;

/* little-endian image readers (host-endian-safe) */
static inline uint8_t  ws_u8 (const uint8_t *p, size_t off) { return p[off]; }
static inline uint16_t ws_u16(const uint8_t *p, size_t off)
{ uint16_t v; memcpy(&v, p + off, 2); return v; }
static inline uint32_t ws_u32(const uint8_t *p, size_t off)
{ uint32_t v; memcpy(&v, p + off, 4); return v; }
static inline int32_t  ws_i32(const uint8_t *p, size_t off)
{ int32_t v; memcpy(&v, p + off, 4); return v; }

/* named accessors for the load-bearing fields */
static inline uint32_t ws_town_count(const worldsave_t *w)   { return ws_u32(w->gw, 0x10); }
static inline uint16_t ws_merchant_count(const worldsave_t *w){ return ws_u16(w->gw, 0x0a); }
static inline uint16_t ws_office_capacity(const worldsave_t *w){ return ws_u16(w->gw, 0x08); }
static inline uint32_t ws_tick(const worldsave_t *w)         { return ws_u32(w->gw, 0x14); }
static inline uint8_t  ws_town_id(const ws_town_t *t)        { return t->raw[0x2c1]; }
static inline int32_t  ws_town_stock(const ws_town_t *t, int good)
{ return ws_i32(t->raw, 0x004 + (size_t)good * 4); }
static inline int32_t  ws_town_price_t(const ws_town_t *t, int good, int k)
{ return ws_i32(t->raw, 0x4f0 + (size_t)good * 16 + (size_t)k * 4); }
static inline uint16_t ws_town_office_head(const ws_town_t *t)
{ return ws_u16(t->raw, 0x784); }

/*
 * Deserialize the GAME_WORLD block (FUN_0052fb60) from `cur` with `end`
 * exclusive; `ver` is the .pat version (header high u16). On success
 * returns 1 and sets *cursor_out to the first byte after the town-distance
 * matrix (+ the ver>0x59 4-byte skip) — the start of the not-yet-ported
 * DAT_006df270 sub-block. Returns 0 on a truncated/malformed stream or
 * malloc failure (defensive deviation: retail trusts the archive), leaving
 * *ws freed/zeroed.
 *
 * The caller owns *ws afterwards; free with worldsave_free.
 */
int worldsave_gw_read(worldsave_t *ws, const uint8_t *cur, const uint8_t *end,
                      unsigned ver, const uint8_t **cursor_out);

void worldsave_free(worldsave_t *ws);

#endif /* OPENMARE_WORLDSAVE_H */
