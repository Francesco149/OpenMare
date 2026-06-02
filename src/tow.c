/*
 * tow.c — port of retail FUN_004f9770, the town-square layout parser.
 * See tow.h and docs/findings/save-load.md for the format and provenance.
 *
 * Retail flow (FUN_004f9770, a __thiscall on the square object; ECX = `this`,
 * arg0 = buffer, arg1 = version). The version ladder, with the consumed-byte
 * tally per branch (the function returns the end pointer):
 *
 *   this+0x00 = 1
 *   copy W (this+0x04), H (this+0x08), hdr0/1/2 (this+0x0c/0x14/0x1c) — to 0x28
 *   if version < 0x69:                       // oldest: 2-byte field at +0x64,
 *       this+0x64..0x65 ← buf[0x28..0x2a]     //   duplicated into +0x66..0x67,
 *       this+0x66 = this+0x64; +0x67 = +0x65  //   then skip 0xc bytes total
 *       cursor += 0xc                         //   (cursor → buf+0x34)
 *   if version < 0x7d:                        // hdr3 default 0xff[32], hdr4 0[16]
 *       memset hdr3=0xff, hdr4=0
 *       hdr3 ← 16 bytes; cursor += 0x10
 *       if version == 0x7c: hdr4 ← 8 bytes; cursor += 8
 *   else:                                     // 0x7d+: full blobs
 *       hdr3 ← 32 bytes; hdr4 ← 16 bytes; cursor += 0x30
 *   tail0 (this+0x5c) ← 8 bytes; cursor += 8
 *   if version > 0x68: tail1 (this+0x64) ← 4 bytes; cursor += 4
 *   n = W*H; free old grid; if n>0 malloc(n) → this+0x68, copy n bytes
 *
 * (version < 0x69 and version > 0x68 partition every value, so tail1 is
 * written by exactly one path — no conflict.)
 *
 * This file ports the pure parse over the already-read whole-file image. The
 * CArcFile read (FUN_004f9b40) and retail's index→0 path fall-back are the
 * integration's job; src/arc.c provides arc_read_member and tow.h provides
 * tow_member_path.
 *
 * Defensive deviation from retail (the town/world/navmap house style): retail
 * trusts the archive size and reads W*H past the header with no bound check,
 * so a short/corrupt member would read OOB. We reject (return 0) any buffer
 * shorter than the version's header or its declared W*H grid.
 */

#include "tow.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The fixed-header size for a given version (the byte offset of the grid),
 * matching FUN_004f9770's cursor advances exactly. */
static size_t tow_header_size(unsigned version)
{
    size_t hs = 0x28;                       /* W,H,hdr0,hdr1,hdr2 */
    if (version < 0x69) hs += 0x0c;         /* oldest: 2-byte field + skip */
    if (version < 0x7d) {
        hs += 0x10;                         /* hdr3: 16 bytes */
        if (version == 0x7c) hs += 8;       /* hdr4: 8 bytes */
    } else {
        hs += 0x30;                         /* hdr3 32 + hdr4 16 */
    }
    hs += 8;                                /* tail0 */
    if (version > 0x68) hs += 4;            /* tail1 */
    return hs;
}

size_t tow_square_parse(tow_square_t *out, const void *buf, size_t len,
                        unsigned version)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t hs = tow_header_size(version);

    memset(out, 0, sizeof *out);            /* clean defaults; grid = NULL */

    if (buf == NULL || len < hs)
        return 0;

    out->valid = 1;
    memcpy(&out->width,  p + 0x00, 4);
    memcpy(&out->height, p + 0x04, 4);
    memcpy(out->hdr0,    p + 0x08, 8);
    memcpy(out->hdr1,    p + 0x10, 8);
    memcpy(out->hdr2,    p + 0x18, 16);

    const unsigned char *src = p + 0x28;
    if (version < 0x69) {
        out->tail1[0] = src[0];
        out->tail1[1] = src[1];
        out->tail1[2] = out->tail1[0];
        out->tail1[3] = out->tail1[1];
        src += 0x0c;
    }

    const unsigned char *src2;
    if (version < 0x7d) {
        /* older variants leave the unread tail of each blob at its default */
        memset(out->hdr3, 0xff, sizeof out->hdr3);
        memset(out->hdr4, 0x00, sizeof out->hdr4);
        memcpy(out->hdr3, src, 16);
        src2 = src + 0x10;
        if (version == 0x7c) {
            memcpy(out->hdr4, src2, 8);
            src2 = src + 0x18;
        }
    } else {
        memcpy(out->hdr3, src,        32);
        memcpy(out->hdr4, src + 0x20, 16);
        src2 = src + 0x30;
    }

    memcpy(out->tail0, src2, 8);
    const unsigned char *src3 = src2 + 8;
    if (version > 0x68) {
        memcpy(out->tail1, src2 + 8, 4);
        src3 = src2 + 0x0c;
    }

    /* grid: W*H cell bytes. 64-bit math — W,H are u32, product can overflow
     * 32-bit. Bound-check against the bytes remaining after the header. */
    uint64_t n = (uint64_t)out->width * (uint64_t)out->height;
    if (n > (uint64_t)(len - hs)) {         /* len >= hs already checked */
        memset(out, 0, sizeof *out);        /* 0-return ⇒ clean object */
        return 0;
    }

    if (n > 0) {
        out->grid = (uint8_t *)malloc((size_t)n);
        if (out->grid == NULL) {
            /* retail: zero W/H, leave grid NULL, still advance the cursor */
            out->width  = 0;
            out->height = 0;
            return hs + (size_t)n;
        }
        memcpy(out->grid, src3, (size_t)n);
    }
    return hs + (size_t)n;
}

void tow_square_free(tow_square_t *out)
{
    if (out == NULL)
        return;
    free(out->grid);
    memset(out, 0, sizeof *out);
}

int tow_member_path(char *out, size_t cap, unsigned index)
{
    int n = snprintf(out, cap, TOW_PATH_FMT, index);
    return (n > 0 && (size_t)n < cap);
}
