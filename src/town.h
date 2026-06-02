/*
 * town.h — the iso terrain-grid (`.town`) reader.
 *
 * Port of retail's FUN_0058e8c0 (Patrician3.exe @ 0x58e8c0), the
 * deserializer for `iso\towns\<N>.town` — the per-scenario isometric
 * terrain grid that feeds the scroll-map render. Located + decoded in
 * docs/findings/save-load.md (M2). The full byte format, verified against
 * a real `iso\towns\0.town` (128×226), lives there.
 *
 * This is the *pure parser* slice: it takes the whole-file bytes (retail
 * reads the entire file in one arc_Read, then parses in RAM — no seeking)
 * and produces the decoded grid. The file I/O plumbing (the CArcFile over
 * the CPR container, src/arc.c) and the stateful grid-reuse / third runtime
 * overlay layer that retail's caller at 0x58eb30 manages are deliberately
 * *not* here — they belong to the world-load orchestrator port that will
 * wrap this.
 */
#ifndef OPENMARE_TOWN_H
#define OPENMARE_TOWN_H

#include <stddef.h>
#include <stdint.h>

#define TOWN_LAYERS 2

/*
 * A decoded `.town` file.
 *
 * `layer[0]` / `layer[1]` are each `width*height` cells, copied verbatim
 * (4 bytes/cell) from the file. Retail keeps them as two parallel grids
 * (ground + overlay) and stores them in the world object's
 * `this[+0xc308]` pointer array. We keep them as `uint32_t` arrays because
 * each cell is a verbatim little-endian 4-byte record on the x86 target;
 * use the cell accessors below for the (inferred) field interpretation.
 */
typedef struct {
    uint16_t  tag;            /* header[0..1] — read by us for completeness;
                               * retail never reads it (0x0100 observed). */
    int32_t   width;          /* header[2..5] (= 128 for 0.town) */
    int32_t   height;         /* header[6..9] (= 226 for 0.town) */
    uint32_t *layer[TOWN_LAYERS]; /* [width*height] verbatim cells (malloc'd) */

    /* 16-byte trailer, four i32 (observed 67, 74, 0, 0 for 0.town). The
     * first two look like a map origin / centre; field_c/field_d are
     * force-zeroed by retail when the town index exceeds 0xC0. */
    int32_t   field_a;
    int32_t   field_b;
    int32_t   field_c;
    int32_t   field_d;
} town_t;

/*
 * Parse a whole `.town` file image.
 *
 * `buf`/`len`  — the entire file bytes (as retail reads them in one go).
 * `town_index` — the scenario/town id (`N` in `<N>.town`); only used to
 *                replicate retail's `index > 0xC0 → field_c = field_d = 0`
 *                gate, exactly as FUN_0058e8c0 does.
 * `out`        — filled on success; zeroed on failure (no partial alloc
 *                leaks).
 *
 * Returns 1 on success, 0 on a malformed/too-short buffer. Retail trusts
 * the archive and performs no bounds checks; the drop-in adds a length
 * guard so a corrupt member fails cleanly instead of reading OOB (a
 * deliberate deviation — see docs/findings/save-load.md). The happy path
 * is byte-identical to retail.
 *
 * The caller owns `out`'s buffers; release them with town_free().
 */
int  town_parse(const void *buf, size_t len, int town_index, town_t *out);

/* Free the layer buffers and zero the struct. Safe on a zeroed/failed
 * town_t (frees nothing). */
void town_free(town_t *t);

/* ── inferred cell-field interpretation ──────────────────────────────────
 * Retail copies each cell as an opaque 4-byte record; the decompiler split
 * the copy into u16 + u8 + u8, which is the best evidence for the layout
 * below. The exact semantics of the middle byte are still TBD, so these
 * are *interpretation* helpers, not part of the faithful parse. A cell is
 * a little-endian u32: byte0..1 = tile id, byte2 = mid, byte3 = flags. */
static inline uint16_t town_cell_tile (uint32_t c) { return (uint16_t)(c & 0xFFFFu); }
static inline uint8_t  town_cell_mid  (uint32_t c) { return (uint8_t)((c >> 16) & 0xFFu); }
static inline uint8_t  town_cell_flags(uint32_t c) { return (uint8_t)((c >> 24) & 0xFFu); }

#endif /* OPENMARE_TOWN_H */
