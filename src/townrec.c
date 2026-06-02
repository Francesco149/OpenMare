/*
 * townrec.c — port of the `.spawn` / `.nodes` record-list parsers embedded
 * in retail FUN_0058eb30 (the world-load orchestrator). See townrec.h and
 * docs/findings/save-load.md for the formats and provenance.
 *
 * Retail flow inside FUN_0058eb30, for each of the two files:
 *   1. snprintf "<dir>/<index>.<ext>" and open via CArcFile over the CPR;
 *   2. arc_FileLength → arc_Read the WHOLE file into a heap buffer, close;
 *   3. walk the buffer as a record list (below), allocating per-record
 *      arrays and scattering them into the world object's id-indexed
 *      tables; free the file buffer.
 *
 * This file ports step 3 — the pure walk over an already-read buffer —
 * for both files, producing decoded record lists in file order. Steps 1–2
 * (CArcFile path build + read) and the id-indexed table scatter / runtime
 * flag array / overlay grid are the orchestrator's job (see townrec.h).
 *
 * Each (a,b) pair is two verbatim little-endian i32s, so a bucket's pairs
 * are copied with one bulk memcpy (townrec_pair_t is exactly the on-disk
 * 8 bytes, no padding on the x86/host target). Retail reads them field by
 * field; the result is byte-identical.
 */

#include "townrec.h"

#include <stdlib.h>
#include <string.h>

/* The buffer comes straight off disk and may be unaligned; read scalars
 * through memcpy to avoid cast-deref UB (matches town.c). */
static int32_t rd_i32(const unsigned char *p)
{
    int32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

static uint32_t rd_u32(const unsigned char *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

/* Append a slot to a doubling array of `elem`-sized records. Returns a
 * pointer to the (zeroed) new slot, or NULL on OOM. `*base`/`*cap` track
 * the array; `n` is the current element count (caller bumps it on success).
 * Files are tiny (≤6 groups) so the growth policy barely matters; doubling
 * just keeps it O(n). */
static void *grow_one(void **base, size_t *cap, size_t n, size_t elem)
{
    if (n == *cap) {
        size_t ncap = *cap ? *cap * 2 : 4;
        void *nb = realloc(*base, ncap * elem);
        if (nb == NULL)
            return NULL;
        *base = nb;
        *cap  = ncap;
    }
    unsigned char *slot = (unsigned char *)*base + n * elem;
    memset(slot, 0, elem);
    return slot;
}

/* ── .spawn (flat) ── */

int spawn_parse(const void *buf, size_t len, spawn_t *out)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t cap = 0, off = 0;

    memset(out, 0, sizeof *out);
    if (buf == NULL && len > 0)
        return 0;

    while (off < len) {
        if (len - off < 8)              /* truncated record header */
            goto fail;
        int32_t  id    = rd_i32(p + off);
        uint32_t count = rd_u32(p + off + 4);
        off += 8;

        uint64_t payload = (uint64_t)count * 8u;   /* no 32-bit wrap */
        if (payload > (uint64_t)(len - off))        /* pairs run past EOF */
            goto fail;

        spawn_group_t *g = grow_one((void **)&out->groups, &cap,
                                    out->n_groups, sizeof *out->groups);
        if (g == NULL)
            goto fail;
        g->id    = id;
        g->count = count;
        g->pairs = NULL;
        if (count) {
            g->pairs = (townrec_pair_t *)malloc((size_t)payload);
            if (g->pairs == NULL)
                goto fail;
            memcpy(g->pairs, p + off, (size_t)payload);   /* verbatim */
        }
        out->n_groups++;          /* count only after the slot is valid */
        off += (size_t)payload;
    }
    return 1;

fail:
    spawn_free(out);
    return 0;
}

void spawn_free(spawn_t *t)
{
    if (t == NULL)
        return;
    if (t->groups) {
        for (uint32_t i = 0; i < t->n_groups; i++)
            free(t->groups[i].pairs);
        free(t->groups);
    }
    memset(t, 0, sizeof *t);
}

/* ── .nodes (nested) ── */

int nodes_parse(const void *buf, size_t len, nodes_t *out)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t cap = 0, off = 0;

    memset(out, 0, sizeof *out);
    if (buf == NULL && len > 0)
        return 0;

    while (off < len) {
        if (len - off < 8)              /* truncated group header */
            goto fail;
        int32_t  id      = rd_i32(p + off);
        uint32_t n_nodes = rd_u32(p + off + 4);
        off += 8;

        nodes_group_t *g = grow_one((void **)&out->groups, &cap,
                                    out->n_groups, sizeof *out->groups);
        if (g == NULL)
            goto fail;
        g->id      = id;
        g->n_nodes = n_nodes;
        g->nodes   = NULL;
        if (n_nodes) {
            /* calloc so a mid-loop failure leaves the not-yet-filled
             * nodes as {count=0, pairs=NULL} — nodes_free walks them
             * safely. */
            g->nodes = (node_t *)calloc(n_nodes, sizeof *g->nodes);
            if (g->nodes == NULL)
                goto fail;
        }
        out->n_groups++;          /* count now so the group is freed on fail */

        for (uint32_t i = 0; i < n_nodes; i++) {
            if (len - off < 4)          /* truncated node header */
                goto fail;
            uint32_t pc = rd_u32(p + off);
            off += 4;

            uint64_t payload = (uint64_t)pc * 8u;
            if (payload > (uint64_t)(len - off))
                goto fail;

            g->nodes[i].count = pc;
            g->nodes[i].pairs = NULL;
            if (pc) {
                g->nodes[i].pairs = (townrec_pair_t *)malloc((size_t)payload);
                if (g->nodes[i].pairs == NULL)
                    goto fail;
                memcpy(g->nodes[i].pairs, p + off, (size_t)payload);
            }
            off += (size_t)payload;
        }
    }
    return 1;

fail:
    nodes_free(out);
    return 0;
}

void nodes_free(nodes_t *t)
{
    if (t == NULL)
        return;
    if (t->groups) {
        for (uint32_t i = 0; i < t->n_groups; i++) {
            nodes_group_t *g = &t->groups[i];
            if (g->nodes) {
                for (uint32_t j = 0; j < g->n_nodes; j++)
                    free(g->nodes[j].pairs);
                free(g->nodes);
            }
        }
        free(t->groups);
    }
    memset(t, 0, sizeof *t);
}
