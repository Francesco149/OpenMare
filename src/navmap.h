/*
 * navmap.h — the sea-navigation map loader (port of FUN_00444d30).
 *
 * Port of retail's FUN_00444d30 (Patrician3.exe @ 0x444d30), the routine that
 * reads a scenario's three `navdata\*.dat` members and assembles the in-memory
 * sea-navigation map. The member paths are resolved out of
 * `./scripts/scrollmaps.ini`, section "Navmap%u" (key 0 for the base map), via
 * the INI-keyed path resolver @ 0x4be060:
 *
 *   key "Navigationsmatrix" → navdata\nav_matrix.dat  (W×H byte region grid)
 *   key "Navigationsvektor" → navdata\nav_vec.dat     (N nav-point cells)
 *   key "Navpointmatrix"    → navdata\matrix_int.dat  (N×N pairwise matrix)
 *
 * Read order is fixed (matrix → vector → point-matrix): matrix_int's N comes
 * from the vector header, so the vector must be parsed first.
 *
 * This module is the *data-decode* slice, matching the established town/world
 * pattern: given the three whole-file member images (read via src/arc.c's
 * arc_read_member in the drop-in, or from fixtures in the host test), it
 * decodes each into the navmap object. The INI-keyed path resolution
 * (@ 0x4be060) and the CArcFile reads themselves are the integration's job.
 *
 * One faithfulness note carried from retail: matrix_int.dat is the lone world
 * file retail reads cell-by-cell (N² six-byte arc_Reads — engine-quirks #33),
 * because each 6-byte on-disk record lands in a 4-byte-aligned 8-byte slot.
 * The on-disk bytes are contiguous, so decoding the whole-file image by
 * 6-byte strides is byte-identical to retail's per-cell stream.
 *
 * Navmap-object field map (retail `this` offsets → our fields), recovered
 * from FUN_00444d30; see docs/findings/save-load.md:
 *
 *   this+0x04  navcell_t**  matrix    the N row pointers (each → N cells)
 *   this+0x0c  uint32_t*    vec       the N nav-point cells (nav_vec)
 *   this+0x14  uint8_t*     grid      the W×H region grid    (nav_matrix)
 *   this+0x18  uint16_t     width     nav_matrix W
 *   this+0x1a  uint16_t     height    nav_matrix H
 *   this+0x1c  uint16_t     n_points  nav_vec N (drives matrix_int dims)
 *   this+0x28  uint8_t      ready     success flag, set 1 at the end
 */
#ifndef OPENMARE_NAVMAP_H
#define OPENMARE_NAVMAP_H

#include <stddef.h>
#include <stdint.h>

/*
 * One matrix_int.dat cell. Retail allocates N×8 bytes per row and reads 6
 * bytes into each 8-byte slot (FUN_00444d30 inner loop), so the cell is a
 * 4-byte-aligned record: a u32 then a u16, with two trailing pad bytes that
 * retail leaves indeterminate (its allocator @ 0x64f7b9 is plain malloc).
 *
 * The a/b split is *inferred* from the 8-byte aligned slot + 6-byte packed
 * read (the only field boundary that makes both consistent). Semantics are
 * unconfirmed — `a` is plausibly a cost/distance (the self-diagonal cells are
 * all zero in 0.* navdata) and `b` a next-hop / flag word. We zero the two
 * pad bytes (a deviation from retail's indeterminate pad) so the host tests
 * run clean under MemorySanitizer-style checks.
 */
typedef struct {
    uint32_t a;
    uint16_t b;
    uint8_t  _pad[2];   /* retail: indeterminate; here: zeroed */
} navcell_t;

/* On-disk packed size of one cell (the byte count retail's per-cell read
 * pulls). Distinct from sizeof(navcell_t) == 8, the in-memory slot stride. */
#define NAVMAP_CELL_DISK_BYTES 6

/* Header sizes: nav_matrix and nav_vec each carry a 4-byte (two u16) header
 * before their bulk payload; matrix_int.dat has no header. */
#define NAVMAP_MATRIX_HDR 4
#define NAVMAP_VEC_HDR    4

/*
 * A loaded sea-navigation map. Owns `grid`, `vec`, and the `matrix` rows
 * (and the row-pointer array). Release with navmap_free.
 */
typedef struct {
    uint16_t width;       /* nav_matrix W  (retail this+0x18) */
    uint16_t height;      /* nav_matrix H  (retail this+0x1a) */
    uint16_t n_points;    /* nav_vec  N    (retail this+0x1c) */
    uint8_t  ready;       /* success flag  (retail this+0x28) */

    uint8_t   *grid;      /* W×H region bytes        (retail this+0x14) */
    uint32_t  *vec;       /* N nav-point cells       (retail this+0x0c) */
    navcell_t **matrix;   /* N rows of N cells each  (retail this+0x04) */
} navmap_t;

/*
 * Decode nav_matrix.dat: u16 W, u16 H, then W×H region bytes.
 *
 * Fills out->width/height/grid. Returns 1 on success, 0 if the buffer is too
 * short, W or H is zero, or the payload length (len-4) does not equal W×H. On
 * failure out->grid is left NULL. Pure; host-testable.
 *
 * Defensive deviation: retail allocates W×H but then reads (filelen-4) bytes
 * into it with no bound check (it trusts the archive — the "read whole, parse
 * in RAM" pattern, quirk #33). We require (len-4) == W×H exactly.
 */
int nav_matrix_parse(const void *buf, size_t len, navmap_t *out);

/*
 * Decode nav_vec.dat: u16 N, u16 (ignored — always 0 in 0.* data, read into a
 * scratch local by retail and discarded), then N cells of 4 bytes.
 *
 * Fills out->n_points/vec. Returns 1 on success, 0 if the buffer is too short
 * or (len-4) != N×4. N == 0 is accepted (empty map: vec is a 1-byte stub).
 * Pure; host-testable.
 */
int nav_vec_parse(const void *buf, size_t len, navmap_t *out);

/*
 * Decode matrix_int.dat: out->n_points² cells of NAVMAP_CELL_DISK_BYTES (6)
 * packed bytes each, no header. Requires out->n_points already set (call
 * nav_vec_parse first). Builds the N-entry row-pointer array; each row is N
 * navcell_t (8-byte slots), with the first 6 bytes copied from disk and the
 * 2 pad bytes zeroed.
 *
 * Returns 1 on success, 0 if len != N²×6 or on allocation failure. N == 0
 * yields an empty matrix (out->matrix NULL). Pure; host-testable.
 */
int matrix_int_parse(const void *buf, size_t len, navmap_t *out);

/*
 * Assemble a navmap from its three whole-file member images, in retail's read
 * order (matrix → vector → point-matrix). On success returns 1 with `out`
 * fully populated and out->ready == 1 (caller owns it; release with
 * navmap_free). On any sub-parse failure returns 0 with `out` left fully freed
 * and zeroed — no partial-alloc leaks.
 */
int navmap_load(navmap_t *out,
                const void *matrix_buf, size_t matrix_len,
                const void *vec_buf,    size_t vec_len,
                const void *mat_int_buf, size_t mat_int_len);

/* Free everything `out` owns and zero it. Safe on a zeroed/failed navmap_t. */
void navmap_free(navmap_t *out);

#endif /* OPENMARE_NAVMAP_H */
