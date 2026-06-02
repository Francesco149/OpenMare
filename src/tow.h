/*
 * tow.h — the town-square layout reader (port of FUN_004f9770).
 *
 * Port of retail's FUN_004f9770 (Patrician3.exe @ 0x4f9770), the version-gated
 * record parser that decodes a town-square layout — the `.tow` files
 * `iso/towns/stadtplatzNN.tow`, one per town (German "Stadtplatz" = town
 * square). The outer loader FUN_004f9b40 @ 0x4f9b40 opens the member via the
 * CArcFile wrapper (src/arc.c's arc_read_member in the drop-in), reads it
 * whole, then calls this parser with the version constant 0x85.
 *
 * The same parser is shared by three other call sites (0x4f9770 is also
 * reached from the FUN_005156xx / FUN_0058xxxx record-list readers), which
 * pass `version` as a runtime value — the format embeds a version/record-size
 * byte and older variants omit trailing header fields. We port the full
 * version ladder so all callers can reuse it; only the `.tow` path (version
 * 0x85, == TOW_VERSION_TOW) is exercised by FUN_004f9b40.
 *
 * This is the *data-decode* slice, matching the established town/world/navmap
 * pattern: given the whole-file member image, decode it into the square
 * object. The member-path resolution (the `iso/towns/stadtplatz%.2u.tow`
 * format + retail's fall-back to index 0 when the indexed file is missing)
 * and the CArcFile reads themselves are the integration's job; the pure
 * path-format helper lives here (tow_member_path) for the integration to use.
 *
 * Square-object field map (retail `this` offsets → our fields), recovered from
 * FUN_004f9770; see docs/findings/save-load.md. The square record is embedded
 * at +0x6f4 inside the larger town object that FUN_0051e8d0 (the caller of
 * FUN_004f9b40) pre-zeroes, so retail's this+0x68 grid pointer is that town
 * object's +0x75c:
 *
 *   this+0x00  uint32_t   valid    set to 1 by the parser (record present)
 *   this+0x04  uint32_t   width    square grid width  W
 *   this+0x08  uint32_t   height   square grid height H
 *   this+0x0c  u8[8]      hdr0     opaque header blob (copied verbatim)
 *   this+0x14  u8[8]      hdr1     opaque header blob
 *   this+0x1c  u8[16]     hdr2     opaque header blob
 *   this+0x2c  u8[32]     hdr3     opaque blob (older versions: 16/0 bytes,
 *                                  remainder left 0xff — the memset default)
 *   this+0x4c  u8[16]     hdr4     opaque blob (older versions: 8/0 bytes,
 *                                  remainder left 0 — the memset default)
 *   this+0x5c  u8[8]      tail0    opaque blob (always read)
 *   this+0x64  u8[4]      tail1    opaque blob (version-dependent source)
 *   this+0x68  u8*        grid     malloc'd W*H cell bytes (1 B/cell)
 */
#ifndef OPENMARE_TOW_H
#define OPENMARE_TOW_H

#include <stddef.h>
#include <stdint.h>

/* The version constant FUN_004f9b40 passes for the `.tow` files. >= 0x7d (full
 * 32+16 hdr3/hdr4) and > 0x68 (tail1 present): a 0x64-byte header. */
#define TOW_VERSION_TOW 0x85u

/* The member-path format retail formats before opening the CArcFile (EXE
 * string @ 0x6c035c). Forward slash (the arc layer is slash-agnostic), `%.2u`
 * → zero-padded to ≥2 digits (so stadtplatz00..stadtplatz254). */
#define TOW_PATH_FMT "iso/towns/stadtplatz%.2u.tow"

/*
 * A decoded town-square record. Owns `grid`; release with tow_square_free.
 * The hdrN/tailN blobs are copied verbatim (opaque metadata — index/price
 * lists with 0xff sentinels); the W×H `grid` is the cell layout payload.
 */
typedef struct {
    uint32_t valid;     /* retail this+0x00 — 1 once parsed                  */
    uint32_t width;     /* retail this+0x04 — W                              */
    uint32_t height;    /* retail this+0x08 — H                              */
    uint8_t  hdr0[8];   /* retail this+0x0c                                  */
    uint8_t  hdr1[8];   /* retail this+0x14                                  */
    uint8_t  hdr2[16];  /* retail this+0x1c                                  */
    uint8_t  hdr3[32];  /* retail this+0x2c                                  */
    uint8_t  hdr4[16];  /* retail this+0x4c                                  */
    uint8_t  tail0[8];  /* retail this+0x5c                                  */
    uint8_t  tail1[4];  /* retail this+0x64                                  */
    uint8_t *grid;      /* retail this+0x68 — W*H cell bytes                 */
} tow_square_t;

/*
 * Decode one town-square record from a whole-file image.
 *
 * `version` selects the header layout (the `.tow` files use TOW_VERSION_TOW).
 * Returns the number of bytes consumed (header + W*H grid) — retail returns
 * the end pointer so chained record-list callers advance to the next record.
 * Returns 0 if the buffer is NULL or too short for the version's header or its
 * declared W*H grid (a bound check retail omits — it trusts the archive size).
 *
 * On malloc failure of the grid, mirrors retail: `out` keeps the parsed header
 * but width/height are zeroed and grid left NULL, and the consumed count still
 * accounts for the (un-copied) grid so a chained caller stays aligned. The
 * caller distinguishes this from a clean parse via grid == NULL && a non-zero
 * declared size — but in the host build malloc does not fail, so the tested
 * contract is: non-zero return ⇒ header parsed; grid != NULL when W*H > 0.
 *
 * `out` is fully zeroed first, so a rejected (0-return) call leaves a clean,
 * free-able object. Pure; host-testable.
 */
size_t tow_square_parse(tow_square_t *out, const void *buf, size_t len,
                        unsigned version);

/* Free everything `out` owns and zero it. Safe on a zeroed/failed square. */
void tow_square_free(tow_square_t *out);

/*
 * Format the `.tow` member path for town `index` into `out` (TOW_PATH_FMT).
 * Returns 1 on success, 0 if it would truncate. Pure; host-testable. (The
 * integration uses this with arc_read_member; retail's fall-back to index 0
 * when the indexed member is absent is the integration's concern.)
 */
int tow_member_path(char *out, size_t cap, unsigned index);

#endif /* OPENMARE_TOW_H */
