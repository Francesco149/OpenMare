/* world — per-town world-load core (FUN_0058eb30 data path). See world.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "world.h"

int world_member_path(char *out, size_t cap, const char *dir,
                      unsigned index, const char *ext)
{
    if (cap == 0) return -1;
    /* retail's CString format at 0x64df80: ("%s/%u.%s", dir, index, ext). */
    int n = snprintf(out, cap, "%s/%u.%s", dir, index, ext);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return -1;
    }
    return n;
}

void world_free(world_t *out)
{
    if (!out) return;
    town_free(&out->town);
    spawn_free(&out->spawn);
    nodes_free(&out->nodes);
    free(out->overlay);
    free(out->node4_flags);
    memset(out, 0, sizeof(*out));
}

int world_load_town(world_t *out, int town_index,
                    const void *town_buf,  size_t town_len,
                    const void *spawn_buf, size_t spawn_len,
                    const void *nodes_buf, size_t nodes_len)
{
    memset(out, 0, sizeof(*out));
    out->town_index = town_index;

    /* ── .town terrain grid (required) ── */
    if (!town_parse(town_buf, town_len, town_index, &out->town))
        goto fail;
    out->width  = out->town.width;
    out->height = out->town.height;

    /* ── third runtime overlay grid: W*H 4-byte cells, zeroed (this+0xc310).
     * town_parse already proved width*height*4 is a sane size (it allocated
     * two such layers), so the multiply can't overflow here. */
    size_t cells = (size_t)out->width * (size_t)out->height;
    if (cells != 0) {
        out->overlay = calloc(cells, 4);
        if (!out->overlay) goto fail;
    }

    /* ── .spawn flat buckets → id table (this+0xc688/c69c) ── */
    if (spawn_buf != NULL && spawn_len != 0) {
        if (!spawn_parse(spawn_buf, spawn_len, &out->spawn))
            goto fail;
        for (uint32_t g = 0; g < out->spawn.n_groups; g++) {
            spawn_group_t *grp = &out->spawn.groups[g];
            if (grp->id < 0 || grp->id >= WORLD_SPAWN_IDS) {
                fprintf(stderr, "[world] .spawn id %d out of range [0,%d)\n",
                        grp->id, WORLD_SPAWN_IDS);
                goto fail;
            }
            out->spawn_by_id[grp->id] = grp;   /* last wins on dup, as retail */
        }
    }

    /* ── .nodes nested adjacency → id table (this+0xc658/c670) + the id-4
     *    all-active flag array (this+0xc59c) ── */
    if (nodes_buf != NULL && nodes_len != 0) {
        if (!nodes_parse(nodes_buf, nodes_len, &out->nodes))
            goto fail;
        for (uint32_t g = 0; g < out->nodes.n_groups; g++) {
            nodes_group_t *grp = &out->nodes.groups[g];
            if (grp->id < 0 || grp->id >= WORLD_NODE_IDS) {
                fprintf(stderr, "[world] .nodes id %d out of range [0,%d)\n",
                        grp->id, WORLD_NODE_IDS);
                goto fail;
            }
            out->nodes_by_id[grp->id] = grp;
            if (grp->id == WORLD_NODE_FLAG_ID && grp->n_nodes != 0) {
                out->node4_flags = malloc(grp->n_nodes);
                if (!out->node4_flags) goto fail;
                memset(out->node4_flags, 1, grp->n_nodes);
            }
        }
    }

    return 1;

fail:
    world_free(out);
    return 0;
}
