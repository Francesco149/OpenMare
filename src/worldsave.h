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
 * …and the sub-blocks after the towns, all ported here too:
 *
 *   FUN_00633730  per-town 0x1024 side record (the DAT_006df270 array),
 *                 incl. its optional embedded 0x650 AI-trader object
 *                 (FUN_00627ad0 byte walk; ctor FUN_00627880/FUN_00627f70
 *                 are pure resets — calloc covers them)
 *   FUN_004d32f0  gw+0x70 records (0x14 B each, count gw+0x6)
 *   FUN_004feff0  offices (0x44c; free slots = 6-B stub + the
 *                 FUN_004febd0 ctor defaults, ported)
 *   FUN_004f4100  merchants (0x650) = FUN_004f6fa0 -> FUN_004f6240 (base
 *                 record) + FUN_00534830 (the +0x4d8 sub-object) + the 10
 *                 variable route arrays (+0x624 ptrs, u16 lens +0x60c)
 *   FUN_005351d0  the GAME_WORLD +0xe8 0xa00-byte blob + 8 optional 0x28
 *                 blocks (slot bytes +0xae8)
 *   FUN_0052bbe0  x16 (x15 for ver>=0x76) — the GAME_WORLD +0xb10 inline
 *                 slot array (0x2c each): 0x1c-B head + u16 count + count
 *                 x 0x10-B ring entries (the tick-scheduler slot lists)
 *   FUN_00533da0  the gw+0xe4 singly-linked 0x14-B node list (recursive
 *                 in retail; iterative here), each node carrying a
 *                 length-prefixed blob retail reads PAST but never stores
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE (pure, host-tested): the complete byte walk of the whole block
 *     with every version gate; records kept as retail-layout byte images;
 *     the derived-threshold recompute FUN_00528070 verbatim; the legacy
 *     building-id remaps; the office free-slot ctor defaults; the
 *     AI-trader tail flag derivation (+0x78/+0x79/+0x578, incl. the
 *     townext-timestamp vs gw-tick gate); the AI-trader post-load
 *     BUILDING WALK inside FUN_00627ad0 (gated on +0x3a / +0x21e: the
 *     town's buildings via FUN_0051f1f0 for types 52/53/55/56 ->
 *     ai+0x244/+0x248/+0x24c, then FUN_00632780 anchors, FUN_0062b2b0 the
 *     +0x250 near list (its f32 frame-clock field seamed to 0),
 *     FUN_0062e810 the pick ai+0x6c) — verified on rd-campaign-blackdeath.
 *   NOT here: the DAT_006cbdc8 singleton alloc (FUN_00444ba0) and
 *     FUN_004482c0() — global-manager bring-up with no cursor interaction.
 *     Legacy
 *     ver<0x57 townext framing and the merchant ver<0x6b __ftol legacy
 *     fill are transcribed as documented failures (nothing below ver 0x82
 *     validates end-to-end anyway — see the campaign-chapter gap).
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
#define WS_TOWNEXT_STRIDE 0x1024   /* per-town side records (DAT_006df270) */
#define WS_OFFICE_STRIDE 0x44c     /* offices array stride (gw+0x74) */
#define WS_MERCHANT_STRIDE 0x650   /* merchants array stride (gw+0x78) */
#define WS_GW_IMAGE 0xdd0          /* GAME_WORLD image span the walk writes:
                                    * header +0x00..+0xff, the +0xe8..+0xae7
                                    * blob + slot bytes +0xae8 (FUN_005351d0),
                                    * the 16 x 0x2c slot objects +0xb10
                                    * (FUN_0052bbe0) */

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
 * One per-town 0x1024 side record (the DAT_006df270 array, FUN_00633730):
 * +0x0 a u32 tick-stamp (the AI tail compares it +0x1e00 against the sim
 * tick), +0x4 the slot byte, +0x1010/+0x1014 4 interleaved byte pairs,
 * +0x1018 u16 / +0x101a..+0x101b bytes, then two chained lists (+0x101c:
 * 0xc-B nodes with 8-B payload; +0x1020: 0x14-B nodes with 0x10-B payload
 * — payloads in the side arrays here, list order = file order) and the
 * optional embedded 0x650 AI-trader object (+0x8 in retail; `ai` here,
 * fields at retail merchant-like offsets — FUN_00627ad0).
 */
typedef struct {
    uint8_t  raw[WS_TOWNEXT_STRIDE];
    uint8_t (*list1)[8];       /* [list1_count] */
    uint8_t (*list2)[0x10];    /* [list2_count] */
    uint8_t  list1_count;
    uint8_t  list2_count;
    uint8_t  ai[WS_MERCHANT_STRIDE];
    uint8_t  ai_present;
    /* the AI object's +0x250 list (FUN_0062b2b0, rebuilt on load): 12-B
     * entries {u8 index, f32 the frame clock (seamed: 0 here), u32 building},
     * count = u16 ai+0x242 */
    uint8_t (*ai_near)[12];
} ws_townext_t;

/*
 * One merchant record (FUN_004f4100): the 0x650 byte image (gold +0x0,
 * favour +0x124, favour scale +0x464, turnover +0x49c/+0x4b0, embargo
 * +0x608 — economy-records.md) + the 10 variable arrays whose retail heap
 * pointers live at +0x624+i*4 (kept zero in raw); lengths are the u16s at
 * raw+0x60c+i*2 (& 0x7fff; bit 0x8000 is a flag kept in raw), array i is
 * (len*2) bytes.
 */
typedef struct {
    uint8_t  raw[WS_MERCHANT_STRIDE];
    uint8_t *route[10];
} ws_merchant_t;

/* one gw+0xe4 list node (0x14 B in retail; +0x0 = next ptr). Each node's
 * save form ends with a u16-length blob retail reads PAST but never
 * stores, then the has-next flag byte. FILE order here. */
typedef struct {
    uint32_t f04, f08, f10;    /* node+0x4, +0x8, +0x10 */
    uint8_t  b0c[4];           /* node+0xc..+0xf */
} ws_gwnode_t;

/*
 * The deserialized world block. gw[] is the GAME_WORLD byte image for the
 * regions the walk writes: counts (+0x10 towns, +0x0a merchants — copied
 * to +0x80 after the merchants load, +0x08 office capacity/sentinel,
 * +0x06 the gw70 count), the tick +0x14, the two 40-entry per-slot town
 * byte tables +0x18 (slot -> town id; = retail DAT_006de4b8) and +0x40
 * (slot -> class byte; = DAT_006de4e0) — FUN_00527ac0 re-derives their
 * entries per town on load — the office free-list head +0x7e, flag bytes
 * +0x89..+0x8f, the seven 12-byte records at +0x90, the 0xa00-byte blob
 * at +0xe8 + its 8 slot bytes at +0xae8 (FUN_005351d0), and the 16 x 0x2c
 * slot objects at +0xb10 (FUN_0052bbe0; per-slot entry count at
 * slot+0x1c). Array/heap-pointer slots (+0x68/+0x6c/+0x70/+0x74/+0x78/
 * +0xe4/+0xaf0../slot+0x24) stay zero; native sides below.
 */
typedef struct {
    uint8_t        gw[WS_GW_IMAGE];
    ws_town_t     *towns;      /* gw+0x68; [town_count] */
    uint8_t       *town_dist;  /* gw+0x6c; [town_count * town_count] bytes */
    ws_townext_t  *townext;    /* DAT_006df270; [town_count] */
    uint8_t      (*gw70)[0x14];/* gw+0x70; [gw+0x6 u16] */
    uint8_t      (*offices)[WS_OFFICE_STRIDE]; /* gw+0x74; [office capacity] */
    ws_merchant_t *merchants;  /* gw+0x78; [merchant_count] */
    uint8_t        blk28[8][0x28]; /* gw+0xaf0 slot blocks (valid where
                                    * gw[0xae8+i] != 0xff) */
    uint8_t      (*slot16[16])[0x10]; /* gw+0xb10 slot ring entries; count
                                       * = u16 at gw+0xb10+i*0x2c+0x1c */
    ws_gwnode_t   *enodes;     /* gw+0xe4 list, file order */
    uint16_t       enode_count;
} worldsave_t;

/* ── the SHIPS block (FUN_00504230, the .pat sub-block after the
 * GAME_WORLD block) — the SHIPS container @ 0x6dd7a0
 * (docs/findings/ships-convoys.md) ── */

#define WS_SHIP_STRIDE    0x180    /* container+0x4 array (= DAT_006dd7a4) */
#define WS_CONVOY_STRIDE  0x3c     /* container+0x8 array */
#define WS_SIDEREC_STRIDE 0x10     /* container+0x0 array */
#define WS_SHIPS_IMAGE    0x108    /* container image span the walk writes:
                                    * storm registry +0x20 (16 x 0xc), list
                                    * heads/counts +0xe0..+0x101 */

/*
 * One ship record (FUN_00517990 + core FUN_00516520): the retail 0x180
 * byte image (field map: ships.h / ships-convoys.md — state +0x134, owner
 * +0x0, cargo +0x54, avg prices +0xb4, name +0x160; the +0x2/+0x3a/+0x15e
 * u16s and the core's +0x22 are BIG-endian in the save) + the owned route.
 * A save route with needs_free(+0x36)==0 is a shared town-to-town route
 * retail RE-SOLVES from the nav mesh at load (FUN_00445010 over the
 * 0x6ddbb0 town-coordinate table) — route_shared marks it; the solver is
 * not invoked here (seam; no cursor impact). The +0x24 route-pointer slot
 * is zeroed in raw either way.
 */
typedef struct {
    uint8_t   raw[WS_SHIP_STRIDE];
    uint8_t  *route;           /* [route_len * 4] waypoint pairs (u16 x,y) */
    uint16_t  route_len;
    uint8_t   route_shared;
} ws_ship_t;

/* FUN_005182b0 (ship_reweigh) on a ship byte image: the derived cargo
 * fields worldsave_ships_read recomputes after each live ship */
void worldsave_ship_reweigh(uint8_t *raw);

/*
 * One owned-fleet controller (container+0xc ptr[5]; FUN_005138b0, ctor
 * FUN_00513720): a 0x18-byte head (entry count u16 at head+0x8), an
 * optional 0x6c map object (the same FUN_004f9770 shape as town+0x7a4,
 * grid dims at map+0x4/+0x8) and count x 8-byte entries.
 */
typedef struct {
    uint8_t   present;
    uint8_t   head[0x18];
    uint8_t   map[0x6c];
    uint8_t  *map_grid;
    uint8_t  *entries;
} ws_fleet_t;

/*
 * The deserialized SHIPS block. img[] mirrors the container: free-list
 * heads +0xe0/+0xe2/+0xe4/+0xe6, port/sea/convoy list heads +0xe8/+0xea/
 * +0xec, side-record count +0xf2, ship count +0xf4, convoy count +0xf6,
 * the +0xf8..+0x101 scalars, and the 16 x 0xc storm registry at +0x20
 * (per-entry +0xa u16 zeroed on load). `ver` is the BLOCK's own leading
 * version u16 (not the .pat version — 0x82 in the shipped fixtures).
 */
typedef struct {
    uint8_t     img[WS_SHIPS_IMAGE];
    unsigned    ver;
    uint8_t   (*siderecs)[WS_SIDEREC_STRIDE];
    ws_ship_t  *ships;
    uint8_t   (*convoys)[WS_CONVOY_STRIDE];
    ws_fleet_t  fleets[5];
} ws_ships_t;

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
 * Deserialize the complete GAME_WORLD block (FUN_0052fb60) from `cur` with
 * `end` exclusive; `ver` is the .pat version (header high u16). On success
 * returns 1 and sets *cursor_out to the first byte after the block — in
 * the shipped `.pat`s that is the 0xAFFE marker dword FUN_00549f40 reads
 * before dispatching the next sub-block (FUN_00504230). Returns 0 on a
 * truncated/malformed stream or malloc failure (defensive deviation:
 * retail trusts the archive), leaving *ws freed/zeroed.
 *
 * The caller owns *ws afterwards; free with worldsave_free.
 */
int worldsave_gw_read(worldsave_t *ws, const uint8_t *cur, const uint8_t *end,
                      unsigned ver, const uint8_t **cursor_out);

void worldsave_free(worldsave_t *ws);

/*
 * Deserialize the SHIPS block (FUN_00504230 — FUN_00549f40's second
 * sub-block; `cur` starts right after its 0xAFFE marker dword). The block
 * carries its own leading version u16 — the `.pat` version is NOT passed
 * in retail either. `ws` supplies the merchants for the two post-load
 * fixups retail runs here: each merchant's ship COUNT (merchant+0x47c —
 * the quirk-#92 turnover hole, actually derived here) is recounted from
 * its +0xe ship-chain, and dangling +0x50/+0x52 refs of state-0xf ships
 * are cleared. Same return convention as worldsave_gw_read.
 */
int worldsave_ships_read(ws_ships_t *sh, worldsave_t *ws, const uint8_t *cur,
                         const uint8_t *end, const uint8_t **cursor_out);

void worldsave_ships_free(ws_ships_t *sh);

/* ── the PENDING-OPERATIONS block (FUN_004d6350, the third sub-block) ──
 * A container with its OWN leading version dword (low u16 meaningful; the
 * shipped saves stuff 0xAFFE into the high half): head/tail u16s + a
 * count, then count x 0x10 operation records (FUN_0051a9b0) whose payload
 * shape depends on the opcode byte (rec+0x4): {0x29,0x47,0x63,0x83} =
 * 8-B head + a blob sized by rec+0xc; {0x3c..0x40,0x71} = a 0x10-B head
 * whose first dword sizes a second blob; else 8 inline bytes. The heap
 * pointers (rec+0x8/+0xc) are kept zero in the image; payloads side. */
typedef struct {
    uint8_t   raw[0x10];
    uint8_t  *blob;            /* [blob_len] (both payload shapes) */
    uint32_t  blob_len;
} ws_pendop_t;

typedef struct {
    unsigned     ver;          /* the block's own version (low u16) */
    uint8_t      img[0x10];    /* container image: +0x4/+0x6 u16s, +0x8
                                * u16, +0xa u16 (ver>=2); +0x0 ptr zero */
    ws_pendop_t *ops;          /* [count = u16 at img+0x6] */
} ws_pendops_t;

int worldsave_pendops_read(ws_pendops_t *po, const uint8_t *cur,
                           const uint8_t *end, const uint8_t **cursor_out);
void worldsave_pendops_free(ws_pendops_t *po);

/* ── the fourth sub-block (FUN_004d4bc0): a u16 scalar + count x 0xdc
 * verbatim records into a heap array (this+0x4) ── */
typedef struct {
    uint8_t   img[0x8];        /* +0x0 u16 scalar, +0x2 u16 count */
    uint8_t (*recs)[0xdc];
} ws_blk4_t;

int worldsave_blk4_read(ws_blk4_t *b4, const uint8_t *cur,
                        const uint8_t *end, const uint8_t **cursor_out);
void worldsave_blk4_free(ws_blk4_t *b4);

/* ── the TIMER-WHEEL block (FUN_004d81e0, the fifth sub-block) — the
 * scheduled-task queue FUN_004d85c0 pumps (game-world-tick.md pm92): a
 * u16 list head (+0x8) + u16 (+0xa) + u16 count (+0xc), then count x 0x18
 * records VERBATIM, then per-opcode extras: opcode 0x1b appends a
 * rec+0x12-sized waypoint stream (n x 4 B; retail expands it into an
 * n x 0x10 heap array and resolves rec+0x8 via FUN_00511690 — derived,
 * seamed); opcode 0x34 (rec+0x15 > 6 and rec+0x8 != 0) appends a
 * FUN_004f3a40 chain (3 head bytes + pad, then 0x7f-tagged 4-byte links,
 * then a terminator). Blobs kept verbatim in save form. Retail's
 * opcode-2 date-rebase pass (rec+0x0 >= 0x42d56000 -> reschedule the
 * year-anchored event relative to the current date via FUN_005311d0 +
 * FUN_004d8dd0, re-threading the +0x8 list) and the DAT_006dd8b4/
 * DAT_006e5558 singleton bring-ups are cursor-neutral and NOT
 * transcribed — a documented POST-LOAD-STATE gap: mission 2 carries 12
 * records that trip the gate (every other fixture: none); their raw
 * far-future dates load verbatim here where retail would rebase them. ── */
typedef struct {
    uint8_t   raw[0x18];       /* rec+0x8/+0xc heap slots kept zero */
    uint8_t  *blob;            /* the opcode extra, verbatim save bytes */
    uint32_t  blob_len;
} ws_timerop_t;

typedef struct {
    uint8_t       img[0x10];   /* +0x8 head, +0xa, +0xc count */
    ws_timerop_t *recs;        /* [count] */
} ws_timerops_t;

int worldsave_timerops_read(ws_timerops_t *to, const uint8_t *cur,
                            const uint8_t *end, const uint8_t **cursor_out);
void worldsave_timerops_free(ws_timerops_t *to);

/* ── the AI-PLAYER / PIRATE block (FUN_00611ae0, the sixth sub-block) ──
 *
 * The serialized state of the "Class11" manager singleton @ 0x6e55d0 —
 * the object FUN_006127c0(1) ticks EVERY world tick (game-world-tick.md,
 * quirk #67). Its player array (mgr+0x0, u32 ptr x 0xff; the ctor also
 * registers each object in the same table) holds polymorphic AI-player
 * objects; the shipped fixtures show they are the PIRATE controllers:
 * missions 6/7 + tutorial 4 each carry one whose chain-1 units control
 * ownerless ships named "Pirat 1..3"/"Fenrizwulf"/"Flotte Minna" (owner
 * 0xff, state 0x12) and whose chain-2 unit holds a CAPTURED merchant
 * ship (owner = a live merchant, state 0x14 — the prize list).
 *
 * Class pair (selector byte per entry, ver >= 0x46; 0 in every shipped
 * fixture):
 *   0    -> the 0x1e98 base class  (ctor FUN_00603a70 -> FUN_00618f10,
 *           vtable PTR_FUN_0067ad44; deserialize vtbl+0x10 = FUN_00604600)
 *   != 0 -> the 0x2f24 extended class (same ctor, vtable PTR_LAB_0067aaa0;
 *           deserialize FUN_005fbf30 = a 29-byte prefix — u8 +0x1e98 + 4 x
 *           {u32 +0x1ec4, u8 +0x1eae, u8 +0x1eb2, u8 +0x1ebe} — then the
 *           base walk; its vtbl+0x28 class predicate returns 1, switching
 *           the per-unit objects from 0x164 to the 0x1168 extended kind)
 *
 * Per player (FUN_00604600): a scalar header (heavily version-gated), a
 * count-sized group table (+0x35a/+0x5d/+0x559, the first two groups with
 * a u32 at +0xa84), the route bitmask (+0x664, u16 word count +0xace),
 * two n_all-sized u16 tables (chain-next +0xc and +0x8), two 0x40 x 8-B
 * slot tables (+0x672/+0x872; only the low 0x20 read for ver <= 0x46),
 * then the two unit CHAINS (heads +0x10/+0x65c, next via the +0xc table):
 * each unit is FUN_0061a880 (id/status fields at +0x128..+0x162) + the
 * embedded ship-controller record FUN_006263d0 (this = unit+0x4: the
 * SHIP INDEX u32 at +0x4, then scalars to +0x26), then per set bit an
 * auto-route record (FUN_00602ef0, 0x38 B). After all players, a ver>0x32
 * registration tail replays FUN_00612a20 onto the manager's growable
 * +0xc30 table: key -> list of {u32 value, u8 flag} (dedup-updating) —
 * mission 7 links pirate<->prey ship ids symmetrically there (flag 0xf5).
 *
 * Derived/seamed (cursor-neutral, documented):
 *   - the FUN_00619450 nav-graph registrations per live slot-table entry
 *     and the FUN_0061a4e0/FUN_00602a90 ctor peeks they overwrite;
 *   - unit+0x13c armament classification IS transcribed (weight tables
 *     0x672cd0/"  MM`:"/0x672ce4 over ship+0x13c..+0x153) when the SHIPS
 *     block is supplied, skipped when sh == NULL;
 *   - route +0x30 (the 0x67aae0 atan-table angle) and +0x32 (ver >= 0x5c:
 *     _rand()-scaled) — derived, left zero;
 *   - the vtbl+0x18(0) post-load notify (FUN_00608230/FUN_00600660);
 *   - mgr+0xc44 = DAT_006dccf8 (var_total_ms) — runtime clock, left zero;
 *   - the ver <= 0x49 convoy-derived +0x1e90/+0x1e91 legacy fixup.
 *
 * Fixture coverage note: the 0x2f24 extended class, the auto-route
 * records and every ver < 0x82 gate are transcribed from the decompile
 * but UNEXERCISED by the shipped v0x82 fixtures (all players there are
 * class 0 with zero route words); the header walk, unit chains and the
 * registration tail are byte-validated by the 0xAFFE landings. */

#define WS_AIP_BASE 0x1e98         /* base player class size */
#define WS_AIP_AI   0x2f24         /* extended class size (raw[] span) */
#define WS_AIUNIT   0x164          /* unit image (the 0x1168 extended
                                    * unit's extra state is ctor/derived
                                    * only — nothing loads above 0x164) */
#define WS_AIROUTE  0x38           /* auto-route record */

typedef struct { uint8_t raw[WS_AIROUTE]; uint8_t present; } ws_airoute_t;
typedef struct { uint8_t raw[WS_AIUNIT];  uint8_t present; } ws_aiunit_t;

/* The player's embedded node graph (the 0x618f10 base object, player +0x18..+0x5a): FUN_0061a1d0 grows it 32
 * nodes / 64 half-node slots at a time, FUN_00619450 adds a node (type, owner, two u16 pairs) and pushes it on two
 * doubly linked half-node lists. The scalars live in raw (+0x20 free head, +0x34 / +0x44 list heads, +0x54 high
 * water, +0x56 node capacity, +0x58 slot capacity, +0x5a layer count); the per-layer tables (+0x48/+0x4c/+0x50,
 * `layers` x 4·cap bytes) are all zero after a load and not kept. */
typedef struct {
    uint8_t  *type;               /* +0x18 [cap] */
    uint16_t *owner;              /* +0x1c [cap] */
    uint16_t *freenext;           /* +0x24 [cap] */
    uint16_t *boxa, *la1, *la2;   /* +0x28 / +0x2c / +0x30 [2·cap] */
    uint16_t *boxb, *lb1, *lb2;   /* +0x38 / +0x3c / +0x40 [2·cap] */
} ws_aigraph_t;

typedef struct {
    uint8_t       raw[WS_AIP_AI]; /* base players use [0, 0x1e98) */
    uint8_t       is_ai;          /* class byte != 0 -> the 0x2f24 class */
    ws_aiunit_t  *units;          /* [n_all = u16 raw+0x14], by unit id;
                                   * the player+0x4 ptr table stays zero */
    uint16_t     *tbl2;           /* player+0x8 table, [n_all] */
    uint16_t     *next;           /* player+0xc chain-next table, [n_all] */
    uint32_t     *routemask;      /* player+0x664, [u16 raw+0xace] words */
    ws_airoute_t *routes;         /* [words * 32] by bit index */
    ws_aigraph_t  graph;          /* player +0x18..+0x5a */
    uint16_t     *unode0, *unode6;/* player +0xa74 / +0xa78 [n_all]: each unit's type-0 / type-6 node */
} ws_aiplayer_t;

typedef struct { uint32_t value; uint8_t flag; } ws_aireg_entry_t;
typedef struct { ws_aireg_entry_t *e; uint32_t count; } ws_aireg_t;

typedef struct {
    uint8_t        img[0xc48];    /* manager image: player count +0x404,
                                   * +0x3fc = 0xff, +0x3fd/+0x3fe/+0x408/
                                   * +0x42c; ptr slots (+0x0 array, +0xc30)
                                   * and +0xc44 stay zero */
    ws_aiplayer_t *players;       /* [img+0x404 u8] */
    ws_aireg_t    *regs;          /* the +0xc30 table, [reg_count] */
    uint32_t       reg_count;     /* mgr+0xc34 (capacity, 100-granular) */
} ws_aiplayers_t;

static inline uint8_t  ws_aip_count(const ws_aiplayers_t *ap) { return ap->img[0x404]; }
static inline uint16_t ws_aip_nall(const ws_aiplayer_t *p)    { return ws_u16(p->raw, 0x14); }
static inline uint32_t ws_aiunit_ship(const ws_aiunit_t *u)   { return ws_u32(u->raw, 0x4); }

/*
 * Deserialize the AI-player block (`cur` starts after its 0xAFFE marker
 * dword; `ver` is the .pat version). `sh` may be NULL — it only feeds the
 * derived unit+0x13c armament classification (retail reads the live SHIPS
 * array loaded two blocks earlier). Same return convention as the other
 * block readers.
 */
int worldsave_aiplayers_read(ws_aiplayers_t *ap, const ws_ships_t *sh,
                             const uint8_t *cur, const uint8_t *end,
                             unsigned ver, const uint8_t **cursor_out);
void worldsave_aiplayers_free(ws_aiplayers_t *ap);

/* ── the NAMES block (FUN_00511e30, the seventh and LAST sub-block) ──
 *
 * The custom-SHIP-NAME state of the name-table singleton @ 0x6ddaa0
 * (standard-name pools +0xb4/+0xb8 with offset tables +0xc8/+0xcc and
 * counts +0xd8/+0xda come from game assets, not the save). Stream:
 *
 *   1. 0x28 town-name strings — retail reads PAST them (the per-town
 *      global name pointers DAT_006dd960/DAT_006dda00 are re-derived
 *      from the ASSET pool through the gw+0x18 slot->id table, quirk
 *      #91's DAT_006de4b8) — discarded here like retail;
 *   2. three '#'-terminated custom-name LISTS, written into the
 *      singleton's three list pools (+0xa8/+0xac/+0xb0, offset tables
 *      +0xbc/+0xc0/+0xc4) from the asset-derived start indices
 *      +0xd0/+0xd2/+0xd6, 20 slots zeroed first, each entry clamped to
 *      0x17 chars retail-style (every fixture ships exactly 20/20/20);
 *   3. (retail: a per-merchant FUN_004f6420/FUN_004f6450 pass deriving
 *      the merchant name pointers +0xe8/+0xe4 from the asset pools —
 *      cursor-neutral, seamed);
 *   4. the EXTRA-NAMES pool: u16 count + u16 pool size + the pool bytes
 *      (the scenario's christened ship names — "Pirat 1..3", "Seegurke",
 *      "Altes Fass" …); the singleton grows its id space (+0xdc =
 *      count + 0x20, +0xda = standard + count) and REBUILDS the offset
 *      table by walking the NULs (offsets[0] = 0, offsets[count] =
 *      pool size) — reproduced here.
 *
 * After this block FUN_00549f40 runs the cursor-neutral ship-name
 * resolver FUN_005131b0 over every merchant ship chain and the five
 * fleet controllers (legacy-id remap table "Adler der See"/"Altes
 * Fass"/… + pool lookups + the FUN_00512d40 generator — needs the ASSET
 * name pools, seamed), reads ONE final discarded marker dword (0xAFFE —
 * the last 4 bytes of every shipped .pat) and returns: the `.pat` main
 * state is fully walked. */
typedef struct {
    char    (*lists[3])[0x18]; /* the three custom-name lists, in stream
                                * order, entries clamped like retail */
    uint16_t  list_count[3];
    uint16_t  extra_count;     /* christened-name count (ids above the
                                * standard space) */
    uint16_t  pool_size;
    uint8_t  *pool;            /* the extra-names pool, verbatim */
    uint16_t *offsets;         /* [extra_count + 1], rebuilt; last =
                                * pool_size */
} ws_names_t;

/* `cur` starts after the block's 0xAFFE marker dword. (Retail passes the
 * .pat version too but never reads it — not a parameter here.) Same
 * return convention as the other block readers. */
int worldsave_names_read(ws_names_t *nm, const uint8_t *cur,
                         const uint8_t *end, const uint8_t **cursor_out);
void worldsave_names_free(ws_names_t *nm);

/* ── the `.pst` second half (FUN_0054da60) — the daily-merchant-walk /
 * logbook singleton @ 0x6dfc90 ──
 *
 * The OTHER member of every save slot (`<name>.pst`, its own codec
 * stream). The target singleton is the one FUN_0054de90 walks once per
 * game day (game-world-tick.md quirk #61: per-merchant 0x2310 records
 * chained at +0x230c, plus date-gated "news" queues). Layout of the
 * stream (biased leading dword: stored + 0x50020000 must equal 0xb —
 * i.e. the file starts `0b 00 fe af`; retail 1.51 WRITES 0xb, the
 * shipped tutorial members are v8):
 *
 *   - ver == 0xb: six u16 header scalars (record count at +0xa), then
 *     FOUR optional lists (flag byte == 1 -> segments of {u32 n, n x
 *     0x204-byte entries, u8 has-next} — the retail in-memory form is a
 *     chain of 0xc-byte nodes {count, blob, next}), each list followed
 *     by a discarded marker dword (the real 1.51 autosave carries
 *     0xAFFEAFFE there — the double-monkey variant of quirk #92's
 *     sentinel); then count x 0x2310 records — 8-byte header (u16, u16,
 *     u8, u8, u16 extra count) + 0x50 sub-records x 0x6c stream bytes
 *     into the record's contiguous 0x70-stride slots at +0x8 (retail
 *     groups them 0x20/0x18/0x18 at +0x8/+0xe08/+0x1888) + extra-count
 *     x 0x6c chained heap records; then one final discarded marker.
 *     The real autosave leaves 1 byte of trailing slack after it.
 *   - ver != 0xb (legacy): retail RESETS the singleton and ignores the
 *     whole payload (FUN_0054ddf0) — reproduced: ver is reported, the
 *     struct stays empty, and the cursor stays right after the version
 *     dword.
 *
 * Cursor-neutral / seamed: the FUN_0054d010/FUN_0054d020 node ctors and
 * dtors, the FUN_0054cb40 record-chain teardown, and the post-load
 * FUN_0054cb40 call. Validated against the retail v0xb autosave (parse
 * + final-marker landing + ASan truncation sweep; content-agnostic — an
 * autosave changes) and the shipped v8 Tut0.pst (legacy path). */

typedef struct { uint32_t count; uint8_t (*recs)[0x204]; } ws_pstseg_t;

typedef struct {
    uint8_t   raw[0x2310];     /* 8-B header + 0x50 x 0x70 slots (each
                                * slot's +0x6c next ptr stays 0); the
                                * +0x2308 head / +0x230c next stay 0 */
    uint8_t (*extras)[0x6c];   /* [u16 raw+0x6] chained extra records,
                                * save form */
} ws_pstrec_t;

typedef struct {
    unsigned     ver;          /* biased version; 0xb = live layout */
    uint8_t      hdr[0xc];     /* obj+0x0..+0xb (six u16s, count +0xa) */
    uint8_t      list_present[4];
    ws_pstseg_t *lists[4];     /* [seg_count[i]] segments, stream order */
    unsigned     seg_count[4];
    ws_pstrec_t *recs;         /* [u16 hdr+0xa] */
} ws_pst_t;

static inline uint16_t ws_pst_count(const ws_pst_t *ps) { return ws_u16(ps->hdr, 0xa); }

/* `cur` is the start of the DECOMPRESSED .pst stream (savegame_decompress
 * output). Returns 1 with *cursor_out after the final marker (ver 0xb)
 * or right after the version dword (legacy reset). */
int worldsave_pst_read(ws_pst_t *ps, const uint8_t *cur, const uint8_t *end,
                       const uint8_t **cursor_out);
void worldsave_pst_free(ws_pst_t *ps);

#endif /* OPENMARE_WORLDSAVE_H */
