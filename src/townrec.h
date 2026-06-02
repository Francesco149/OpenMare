/*
 * townrec.h — the `.spawn` / `.nodes` town record-list readers.
 *
 * Port of the two binary record-list parsers embedded in retail's
 * FUN_0058eb30 (Patrician3.exe @ 0x58eb30), the world-load orchestrator
 * that drives the `.town` terrain grid (src/town.c, FUN_0058e8c0) and then
 * reads two sibling files out of the same CPR container:
 *
 *   iso\towns\<N>.spawn  —  a FLAT list of {id, count, (a,b)*count} records
 *                           (spawn-point coordinate lists, one bucket per
 *                           spawn category id).
 *   iso\towns\<N>.nodes  —  a NESTED list of {id, node[], …} records, each
 *                           node carrying its own (a,b) neighbour list (the
 *                           town path-graph adjacency).
 *
 * Located + decoded in docs/findings/save-load.md (M2); both formats are
 * confirmed byte-for-byte against the real `iso\towns\0.spawn` (528 B) and
 * `iso\towns\0.nodes` (2704 B) extracted from p2arch0_eng.cpr.
 *
 * As with town.c, these are the *pure parser* slices: they take the
 * whole-file bytes (retail reads each file entire in one arc_Read, then
 * walks it in RAM — no seeking) and produce decoded record lists in file
 * order. The stateful parts of FUN_0058eb30 are deliberately NOT here:
 *   - the CArcFile path-build + read over the CPR (src/arc.c);
 *   - scattering each record into the world object's per-id pointer/count
 *     tables ([this+0xc688/0xc69c] for .spawn, [this+0xc658/0xc670] for
 *     .nodes) — retail indexes those by `id*4` with no bounds check;
 *   - the `.nodes` id==4 runtime flag array ([this+0xc59c], one all-1 byte
 *     per outer node — runtime state, not file data; see engine-quirks);
 *   - the third W*H runtime overlay grid + the scroll-origin math.
 * Those belong to the world-load orchestrator port that will wrap these.
 *
 * Because we keep the records in file order tagged by their id (rather than
 * scattering into fixed id-indexed tables), the parser needs no id bound:
 * a malformed file's out-of-range id is preserved verbatim for the
 * orchestrator to reject. The defensive length checks below are a
 * deliberate deviation from retail (which trusts the archive); the happy
 * path is byte-identical.
 */
#ifndef OPENMARE_TOWNREC_H
#define OPENMARE_TOWNREC_H

#include <stddef.h>
#include <stdint.h>

/*
 * A verbatim 8-byte record entry — two little-endian i32s. The semantics
 * differ per file/bucket (a spawn (x,y) coordinate; a node's
 * (neighbour-ref, cost); …) and are still being mapped, so we keep the raw
 * pair and let callers interpret. Layout matches the on-disk 8 bytes
 * exactly (no padding on the x86 target), so a bucket's entries are a
 * straight memcpy from the file.
 */
typedef struct {
    int32_t a;
    int32_t b;
} townrec_pair_t;

/* ── .spawn (flat) ───────────────────────────────────────────────────────
 * The file is a sequence, until EOF, of:
 *     i32 id; i32 count; (i32 a, i32 b) * count
 * Each record becomes one group, in file order. Retail stores `count` at
 * [this+0xc688 + id*4] and the (a,b) array ptr at [this+0xc69c + id*4]
 * (5 id slots). 0.spawn carries ids 0..4 (counts 17,15,1,10,18). */
typedef struct {
    int32_t         id;
    uint32_t        count;   /* number of pairs */
    townrec_pair_t *pairs;   /* [count] verbatim; NULL when count==0 */
} spawn_group_t;

typedef struct {
    uint32_t       n_groups;
    spawn_group_t *groups;   /* [n_groups], file order */
} spawn_t;

/* ── .nodes (nested) ─────────────────────────────────────────────────────
 * The file is a sequence, until EOF, of:
 *     i32 id; i32 node_count;
 *     ( i32 pair_count; (i32 a, i32 b) * pair_count ) * node_count
 * Each top-level record becomes a group of `node_count` nodes; each node
 * carries its own (a,b) list. Retail stores `node_count` at
 * [this+0xc658 + id*4] and the node-array ptr at [this+0xc670 + id*4]
 * (6 id slots), and for id==4 additionally allocates a `node_count`-byte
 * flag array at [this+0xc59c] with every byte set to 1 (runtime state, not
 * parsed here). 0.nodes carries ids 0..4 (node_counts 24,3,3,1,29). */
typedef struct {
    uint32_t        count;   /* number of pairs in this node */
    townrec_pair_t *pairs;   /* [count] verbatim; NULL when count==0 */
} node_t;

typedef struct {
    int32_t  id;
    uint32_t n_nodes;
    node_t  *nodes;          /* [n_nodes] */
} nodes_group_t;

typedef struct {
    uint32_t        n_groups;
    nodes_group_t  *groups;  /* [n_groups], file order */
} nodes_t;

/*
 * Parse a whole `.spawn` file image into `out` (file order).
 *
 * `buf`/`len` — the entire file bytes. An empty image (len==0) is valid and
 * yields zero groups, matching retail's "skip when file length is 0".
 *
 * Returns 1 on success (incl. the empty case), 0 on a malformed/truncated
 * buffer (a record header or its pair payload runs past EOF) or NULL buf
 * with len>0. On failure `out` is left fully freed and zeroed. Caller owns
 * `out`; release with spawn_free().
 */
int  spawn_parse(const void *buf, size_t len, spawn_t *out);
void spawn_free(spawn_t *t);

/* As spawn_parse, for the nested `.nodes` format. */
int  nodes_parse(const void *buf, size_t len, nodes_t *out);
void nodes_free(nodes_t *t);

#endif /* OPENMARE_TOWNREC_H */
