/*
 * town.c — port of retail FUN_0058e8c0, the `.town` iso terrain-grid
 * deserializer. See town.h and docs/findings/save-load.md for the format
 * and provenance.
 *
 * Retail flow (FUN_0058e8c0, a __thiscall on the world object):
 *   1. snprintf the path "<dir>\<index>.<ext>" from this[+0x4c4]/+0x4c8.
 *   2. open via CArcFile over the active CPR, read the WHOLE file in one
 *      arc_Read into a heap buffer, close.
 *   3. W = i32@2, H = i32@6 (the u16 tag @0 is never read).
 *   4. allocate/reuse two W*H*4 cell grids, zero them, then copy each
 *      layer's cells verbatim from the buffer.
 *   5. read the 4-i32 trailer (field_a..d); force field_c/d to 0 when the
 *      town index > 0xC0.
 *
 * This file ports step 3–5 — the pure parse over an already-read buffer.
 * Steps 1–2 (path build + CArcFile read) and the grid-reuse / runtime
 * third-layer bookkeeping (retail's caller at 0x58eb30) are the loader's
 * job and land with the world-load orchestrator port.
 *
 * Quirk faithfully preserved on the happy path, noted but not replicated:
 * retail memset()s both grids to 0 and then overwrites every cell — the
 * pre-zero is dead work since the copy is total (engine-quirks). We skip
 * the redundant zero and copy each layer in one bulk memcpy; the result
 * is byte-identical because every cell is overwritten anyway.
 */

#include "town.h"

#include <stdlib.h>
#include <string.h>

/* Header is u16 tag + i32 W + i32 H = 10 bytes; data follows at off 10. */
#define TOWN_HDR_BYTES  10
#define TOWN_CELL_BYTES 4

static int32_t rd_i32(const unsigned char *p)
{
    int32_t v;
    memcpy(&v, p, sizeof v);   /* buffer may be unaligned; avoid cast-deref UB */
    return v;
}

static uint16_t rd_u16(const unsigned char *p)
{
    uint16_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

int town_parse(const void *buf, size_t len, int town_index, town_t *out)
{
    const unsigned char *p = (const unsigned char *)buf;

    memset(out, 0, sizeof *out);

    if (buf == NULL || len < TOWN_HDR_BYTES)
        return 0;

    int32_t W = rd_i32(p + 2);
    int32_t H = rd_i32(p + 6);
    if (W <= 0 || H <= 0)
        return 0;

    /* 64-bit math so the size never wraps on the 32-bit (mingw) target,
     * where size_t is 32-bit and W/H come from untrusted archive bytes. */
    uint64_t cells       = (uint64_t)W * (uint64_t)H;
    uint64_t layer_bytes = cells * TOWN_CELL_BYTES;
    /* header + two layers + the two mandatory trailer i32 (field_a/_b). */
    uint64_t need        = (uint64_t)TOWN_HDR_BYTES + layer_bytes * 2u + 8u;
    if (need > (uint64_t)len)
        return 0;

    out->tag    = rd_u16(p + 0);
    out->width  = W;
    out->height = H;

    /* layer_bytes <= len here, so the cast to size_t is safe. */
    size_t lb = (size_t)layer_bytes;
    out->layer[0] = (uint32_t *)malloc(lb ? lb : 1);
    out->layer[1] = (uint32_t *)malloc(lb ? lb : 1);
    if (out->layer[0] == NULL || out->layer[1] == NULL) {
        town_free(out);
        return 0;
    }

    const unsigned char *data = p + TOWN_HDR_BYTES;
    memcpy(out->layer[0], data,            lb);   /* verbatim 4-byte cells */
    memcpy(out->layer[1], data + lb,       lb);

    /* Trailer starts right after the two layers. field_a/_b are read
     * unconditionally by retail; field_c/_d only if the file is long
     * enough. Retail's predicate is the loose `&trailer[2] < end`; we use
     * the safe `trailer+16 <= len` (identical for the well-formed 16-byte
     * trailers every real .town carries — see save-load.md). */
    const unsigned char *tr = data + lb * 2;
    out->field_a = rd_i32(tr + 0);
    out->field_b = rd_i32(tr + 4);
    if ((uint64_t)TOWN_HDR_BYTES + layer_bytes * 2u + 16u <= (uint64_t)len) {
        out->field_c = rd_i32(tr + 8);
        out->field_d = rd_i32(tr + 12);
    }

    /* Retail gates the last two fields off for high town indices. */
    if (town_index > 0xC0) {
        out->field_c = 0;
        out->field_d = 0;
    }

    return 1;
}

void town_free(town_t *t)
{
    if (t == NULL)
        return;
    free(t->layer[0]);
    free(t->layer[1]);
    memset(t, 0, sizeof *t);
}
