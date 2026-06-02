/*
 * navmap.c — port of retail FUN_00444d30, the sea-navigation map loader.
 * See navmap.h and docs/findings/save-load.md for the format and provenance.
 *
 * Retail flow (FUN_00444d30, a __thiscall on the navmap object), per member:
 *
 *   nav_matrix.dat ("Navigationsmatrix"):
 *     read u16 W (this+0x18), u16 H (this+0x1a); malloc(W*H) → this+0x14;
 *     read (filelen-4) bytes into it; close.
 *   nav_vec.dat ("Navigationsvektor"):
 *     read u16 N (this+0x1c), u16 (scratch, discarded); malloc(N*4) → this+0xc;
 *     read (filelen-4) bytes into it; close.
 *   matrix_int.dat ("Navpointmatrix"):
 *     malloc(N*4) → this+0x4 (row pointers); for each of N rows malloc(N*8)
 *     and read N cells of 6 bytes each (into 8-byte slots); close;
 *     set this+0x28 = 1.
 *
 * This file ports the pure parse over already-read whole-file images. The
 * INI-keyed path resolution (@ 0x4be060 over ./scripts/scrollmaps.ini) and
 * the CArcFile reads are the integration's job (src/arc.c provides the read
 * primitives). matrix_int's per-cell read (quirk #33) is byte-identical to a
 * strided walk of the contiguous whole-file image, so we read it whole too.
 */

#include "navmap.h"

#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16(const unsigned char *p)
{
    uint16_t v;
    memcpy(&v, p, sizeof v);   /* archive bytes are unaligned; avoid cast UB */
    return v;
}

static uint32_t rd_u32(const unsigned char *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

int nav_matrix_parse(const void *buf, size_t len, navmap_t *out)
{
    const unsigned char *p = (const unsigned char *)buf;

    out->width  = 0;
    out->height = 0;
    out->grid   = NULL;

    if (buf == NULL || len < NAVMAP_MATRIX_HDR)
        return 0;

    uint16_t W = rd_u16(p + 0);
    uint16_t H = rd_u16(p + 2);
    if (W == 0 || H == 0)
        return 0;

    /* 64-bit math: W*H can reach 65535² ≈ 4.3e9, past 32-bit size_t on the
     * mingw target. The payload must be exactly W*H bytes (defensive — retail
     * blindly reads len-4 into a W*H buffer; quirk #33). */
    uint64_t cells = (uint64_t)W * (uint64_t)H;
    if (cells != (uint64_t)len - NAVMAP_MATRIX_HDR)
        return 0;

    out->grid = (uint8_t *)malloc((size_t)cells);
    if (out->grid == NULL)
        return 0;

    out->width  = W;
    out->height = H;
    memcpy(out->grid, p + NAVMAP_MATRIX_HDR, (size_t)cells);
    return 1;
}

int nav_vec_parse(const void *buf, size_t len, navmap_t *out)
{
    const unsigned char *p = (const unsigned char *)buf;

    out->n_points = 0;
    out->vec      = NULL;

    if (buf == NULL || len < NAVMAP_VEC_HDR)
        return 0;

    uint16_t N = rd_u16(p + 0);
    /* p+2 is a second u16 retail reads into a scratch local and discards
     * (always 0 in 0.* navdata). */

    uint64_t payload = (uint64_t)N * 4u;
    if (payload != (uint64_t)len - NAVMAP_VEC_HDR)
        return 0;

    /* malloc(0) is implementation-defined; allocate a 1-byte stub for N==0
     * so out->vec is non-NULL and ownership is uniform. */
    out->vec = (uint32_t *)malloc(payload ? (size_t)payload : 1);
    if (out->vec == NULL)
        return 0;

    out->n_points = N;
    if (payload)
        memcpy(out->vec, p + NAVMAP_VEC_HDR, (size_t)payload);
    return 1;
}

int matrix_int_parse(const void *buf, size_t len, navmap_t *out)
{
    const unsigned char *p = (const unsigned char *)buf;
    uint16_t N = out->n_points;

    out->matrix = NULL;

    /* No header: the whole file is N² packed 6-byte cells. */
    uint64_t need = (uint64_t)N * (uint64_t)N * NAVMAP_CELL_DISK_BYTES;
    if (need != (uint64_t)len)
        return 0;

    if (N == 0)
        return 1;                       /* empty matrix, no allocation */

    if (buf == NULL)
        return 0;

    navcell_t **rows = (navcell_t **)calloc(N, sizeof *rows);
    if (rows == NULL)
        return 0;

    for (uint16_t i = 0; i < N; i++) {
        /* calloc zeroes the slots, including the two pad bytes per cell that
         * retail leaves indeterminate (its allocator does not zero). */
        navcell_t *row = (navcell_t *)calloc(N, sizeof *row);
        if (row == NULL) {
            for (uint16_t k = 0; k < i; k++)
                free(rows[k]);
            free(rows);
            return 0;
        }
        rows[i] = row;

        for (uint16_t j = 0; j < N; j++) {
            const unsigned char *cell =
                p + ((size_t)i * N + j) * NAVMAP_CELL_DISK_BYTES;
            row[j].a = rd_u32(cell + 0);
            row[j].b = rd_u16(cell + 4);
        }
    }

    out->matrix = rows;
    return 1;
}

int navmap_load(navmap_t *out,
                const void *matrix_buf, size_t matrix_len,
                const void *vec_buf,    size_t vec_len,
                const void *mat_int_buf, size_t mat_int_len)
{
    memset(out, 0, sizeof *out);

    /* Retail's fixed read order: matrix → vector → point-matrix. matrix_int's
     * dimension N comes from the vector, so the vector must precede it. */
    if (!nav_matrix_parse(matrix_buf, matrix_len, out))
        goto fail;
    if (!nav_vec_parse(vec_buf, vec_len, out))
        goto fail;
    if (!matrix_int_parse(mat_int_buf, mat_int_len, out))
        goto fail;

    out->ready = 1;
    return 1;

fail:
    navmap_free(out);
    return 0;
}

void navmap_free(navmap_t *out)
{
    if (out == NULL)
        return;
    if (out->matrix) {
        for (uint16_t i = 0; i < out->n_points; i++)
            free(out->matrix[i]);
        free(out->matrix);
    }
    free(out->vec);
    free(out->grid);
    memset(out, 0, sizeof *out);
}
