/*
 * world.h — the per-town world-load core (the data half of FUN_0058eb30).
 *
 * Port of retail's FUN_0058eb30 (Patrician3.exe @ 0x58eb30), the world-load
 * orchestrator that reads a town's three sibling members out of the CPR
 * container and assembles the in-memory town world:
 *
 *   iso/towns/<N>.town   → the iso terrain grid      (town.c / FUN_0058e8c0)
 *   iso/towns/<N>.spawn  → flat spawn-point buckets   (townrec.c / spawn_parse)
 *   iso/towns/<N>.nodes  → nested path-graph adjacency (townrec.c / nodes_parse)
 *
 * This module is the *data assembly* slice: given the three whole-file
 * images (read via src/arc.c's arc_read_member in the drop-in, or from
 * fixtures in the host test), it runs the three pure parsers and scatters
 * their records into the id-indexed lookup tables retail keeps on the world
 * object, allocates the id-4 runtime "all-active" flag array, and allocates
 * the third runtime overlay grid. Everything in FUN_0058eb30 that decodes
 * or owns world data lands here.
 *
 * Deliberately NOT here — the engine-state-coupled tail of FUN_0058eb30,
 * which belongs to the Windows integration that owns the live world object:
 *   - the town-index remap (`DAT_006de4e0[id&0x7f] | id&0x80`, gated by the
 *     town count `DAT_006de4b0`): world_load_town takes the *resolved*
 *     index, so the caller does the remap;
 *   - the scroll-origin math (set-scroll @ 0x590ae0 + the float viewport
 *     ratios over fields +0x4d0/+0x4d4/+0x510/+0x514) and the map-extent
 *     fields (retail this[+0xc31c]/[+0xc320]) — camera state, not world data;
 *   - the `this[+0xc324]` handle churn (@ 0x58b490) and the no-.town-fallback
 *     (@ 0x58b680).
 *
 * World-object field map (retail `this` offsets → our fields), recovered
 * from FUN_0058eb30 + FUN_0058e8c0; see docs/findings/save-load.md:
 *
 *   this+0x4c4  dir CString   "iso/towns"   ┐ member-path build,
 *   this+0x4c8  ext CString   "town"        │ CString fmt @ 0x64df80:
 *   this+0x4ac  ext CString   "spawn"       │   ("%s/%u.%s", dir, index, ext)
 *   this+0x4b0  ext CString   "nodes"       ┘ (forward slash — quirk-checked)
 *   this+0x528  .town trailer field_c       this+0x52c  .town trailer field_d
 *   this+0xc308 uint32_t*[2]  the two .town tile layers
 *   this+0xc310 uint32_t*     the third runtime overlay grid (W*H, zeroed)
 *   this+0xc314 int32_t       grid width
 *   this+0xc318 int32_t       grid height
 *   this+0xc59c uint8_t*      id-4 nodes "all-active" flag array
 *   this+0xc658 int32_t[]     .nodes per-id node_count   (6 id slots)
 *   this+0xc670 ptr[]         .nodes per-id node-array    (6 id slots)
 *   this+0xc688 int32_t[]     .spawn per-id pair count    (5 id slots)
 *   this+0xc69c ptr[]         .spawn per-id pair-array     (5 id slots)
 */
#ifndef OPENMARE_WORLD_H
#define OPENMARE_WORLD_H

#include <stddef.h>
#include <stdint.h>

#include "town.h"
#include "townrec.h"

/* Id-table widths, from the retail table spacing (c688→c69c = 0x14 = 5
 * i32 slots for .spawn; c658→c670 = 0x18 = 6 for .nodes). 0.spawn/0.nodes
 * both carry ids 0..4. world_load_town rejects an out-of-range id (a
 * defensive deviation from retail, which scatters with no bound check —
 * see townrec.h). */
#define WORLD_SPAWN_IDS 5
#define WORLD_NODE_IDS  6

/* The id-4 magic: the .nodes bucket whose id is exactly 4 gets a parallel
 * one-byte-per-node flag array, every byte set to 1 (engine-quirks #35). */
#define WORLD_NODE_FLAG_ID 4

/*
 * A loaded town world.
 *
 * Owns the three parser outputs (`town`/`spawn`/`nodes`) plus two runtime
 * allocations retail makes during the load (`overlay`, `node4_flags`). The
 * id tables are *views* — they point into `spawn`/`nodes` groups, not
 * separate allocations — so world_free only frees the owned buffers.
 */
typedef struct {
    int      town_index;        /* resolved index used to name the members */
    int32_t  width;             /* = town.width  (retail this+0xc314) */
    int32_t  height;            /* = town.height (retail this+0xc318) */

    town_t   town;              /* owns the two terrain layers (this+0xc308) */
    spawn_t  spawn;             /* owns the flat spawn buckets */
    nodes_t  nodes;             /* owns the nested node groups */

    /* Third terrain layer: a width*height grid of 4-byte cells, malloc'd and
     * zeroed at load (retail this+0xc310). Runtime scratch the sim/render
     * fills in; not read from any file. NULL only if width*height == 0. */
    uint32_t *overlay;

    /* id-4 "all nodes active" flags: one byte per node in the .nodes id-4
     * group, all set to 1 (retail this+0xc59c). NULL when there is no id-4
     * group. Length is nodes_by_id[4]->n_nodes. */
    uint8_t  *node4_flags;

    /* id-indexed lookup tables (retail this+0xc688/c69c, c658/c670). Each
     * slot points at the file-order group carrying that id, or is NULL when
     * no group has that id. Views into spawn/nodes above. */
    spawn_group_t *spawn_by_id[WORLD_SPAWN_IDS];
    nodes_group_t *nodes_by_id[WORLD_NODE_IDS];
} world_t;

/*
 * Build "<dir>/<index>.<ext>" into `out` — the member name retail formats
 * via the CString format at 0x64df80 ("%s/%u.%s", …). The separator is a forward
 * slash (confirmed from the EXE string table @ 0x6c4d04), and `index` is
 * printed with %u (unsigned decimal, no zero-pad).
 *
 * Returns the length written (excluding the NUL), or -1 if the result would
 * not fit in `cap` (in which case `out` is left as a valid empty string when
 * cap>0). Pure — host-testable, no archive dependency.
 */
int world_member_path(char *out, size_t cap, const char *dir,
                      unsigned index, const char *ext);

/*
 * Assemble a town world from its three whole-file member images.
 *
 * `town_index`   — the *resolved* member index (caller has already applied
 *                  the DAT_006de4e0 remap); only forwarded to town_parse for
 *                  its index>0xC0 trailer gate and stored for reference.
 * `*_buf`/`*_len`— the three file images. A NULL/zero spawn or nodes image
 *                  is valid and yields an empty set for that file (retail
 *                  skips a member whose length is 0); the `.town` image is
 *                  required.
 *
 * On success returns 1 with `out` fully populated (caller owns it; release
 * with world_free). On failure (the `.town` image is malformed, a record
 * list is truncated, or an id is out of range) returns 0 with `out` left
 * fully freed and zeroed — no partial-alloc leaks.
 *
 * Faithful to FUN_0058eb30's data path; the scroll/camera tail is the
 * caller's (see the header comment). The happy path matches retail byte for
 * byte; the added id-range and length guards are the drop-in's defensive
 * deviation (consistent with the parsers).
 */
int world_load_town(world_t *out, int town_index,
                    const void *town_buf,  size_t town_len,
                    const void *spawn_buf, size_t spawn_len,
                    const void *nodes_buf, size_t nodes_len);

/* Free everything `out` owns and zero it. Safe on a zeroed/failed world_t. */
void world_free(world_t *out);

#endif /* OPENMARE_WORLD_H */
