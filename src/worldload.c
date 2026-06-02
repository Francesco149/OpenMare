/*
 * worldload.c — see worldload.h.
 *
 * Live read+decode glue for the M2 world load. Reads members through the
 * mounted CPR container and drives the host-tested pure decoders.
 */
#include "worldload.h"

#include <stdlib.h>
#include <string.h>

#include "arc.h"

/* A no-op so callers can pass NULL without us branching at every site. */
static void wl_noop(const char *fmt, ...) { (void)fmt; }

/*
 * Read member `name` out of `container`. retail formats forward-slash names
 * ("iso/towns/0.town"); the CPR index stores backslash ("iso\towns\0.town").
 * archiver.dll normalizes, but to be robust (and to surface which form the
 * archiver accepts) we try the given name first, then a '/'→'\' copy.
 *
 * On success returns 1 with *buf (caller frees) and *len set. On failure
 * returns 0 with *buf = NULL.
 */
static int read_member(int container, const char *name,
                       void **buf, int *len, wl_log_fn log)
{
    *buf = NULL;
    *len = 0;

    if (arc_read_member(container, name, buf, len)) {
        log("  read \"%s\" — %d B", name, *len);
        return 1;
    }

    /* Retry with backslashes (the on-disk separator). */
    char alt[256];
    size_t n = strlen(name);
    if (n < sizeof alt) {
        memcpy(alt, name, n + 1);
        for (size_t i = 0; i < n; i++)
            if (alt[i] == '/') alt[i] = '\\';
        if (strcmp(alt, name) != 0 && arc_read_member(container, alt, buf, len)) {
            log("  read \"%s\" (backslash form) — %d B", alt, *len);
            return 1;
        }
    }

    log("  member \"%s\" not found in container", name);
    return 0;
}

int worldload_town(world_t *out, int container, unsigned index, wl_log_fn log)
{
    if (!log) log = wl_noop;
    memset(out, 0, sizeof *out);

    char tpath[128], spath[128], npath[128];
    world_member_path(tpath, sizeof tpath, "iso/towns", index, "town");
    world_member_path(spath, sizeof spath, "iso/towns", index, "spawn");
    world_member_path(npath, sizeof npath, "iso/towns", index, "nodes");

    void *tbuf = NULL, *sbuf = NULL, *nbuf = NULL;
    int   tlen = 0,    slen = 0,    nlen = 0;

    /* .town is required; .spawn/.nodes are tolerated-missing (empty set). */
    if (!read_member(container, tpath, &tbuf, &tlen, log)) {
        log("worldload_town(%u): .town member missing — abort", index);
        return 0;
    }
    read_member(container, spath, &sbuf, &slen, log);
    read_member(container, npath, &nbuf, &nlen, log);

    int ok = world_load_town(out, (int)index,
                             tbuf, (size_t)tlen,
                             sbuf, (size_t)slen,
                             nbuf, (size_t)nlen);

    /* Decoders copy what they keep; release the raw images either way. */
    free(tbuf); free(sbuf); free(nbuf);

    if (!ok) {
        log("worldload_town(%u): world_load_town rejected the images", index);
        return 0;
    }

    log("worldload_town(%u): grid %dx%d (overlay %s)", index,
        out->width, out->height, out->overlay ? "alloc" : "none");
    for (int id = 0; id < WORLD_SPAWN_IDS; id++)
        if (out->spawn_by_id[id])
            log("    spawn id %d: %u pairs", id, out->spawn_by_id[id]->count);
    for (int id = 0; id < WORLD_NODE_IDS; id++)
        if (out->nodes_by_id[id])
            log("    nodes id %d: %u nodes%s", id, out->nodes_by_id[id]->n_nodes,
                (id == WORLD_NODE_FLAG_ID && out->node4_flags) ? " (+flags)" : "");
    return 1;
}

int worldload_navmap(navmap_t *out, int container, wl_log_fn log)
{
    if (!log) log = wl_noop;
    memset(out, 0, sizeof *out);

    void *mbuf = NULL, *vbuf = NULL, *ibuf = NULL;
    int   mlen = 0,    vlen = 0,    ilen = 0;

    int got_m = read_member(container, "navdata/nav_matrix.dat", &mbuf, &mlen, log);
    int got_v = read_member(container, "navdata/nav_vec.dat",    &vbuf, &vlen, log);
    int got_i = read_member(container, "navdata/matrix_int.dat", &ibuf, &ilen, log);

    int ok = 0;
    if (got_m && got_v && got_i)
        ok = navmap_load(out, mbuf, (size_t)mlen, vbuf, (size_t)vlen,
                         ibuf, (size_t)ilen);
    else
        log("worldload_navmap: a navdata member is missing — abort");

    free(mbuf); free(vbuf); free(ibuf);

    if (!ok) {
        if (got_m && got_v && got_i)
            log("worldload_navmap: navmap_load rejected the images");
        return 0;
    }

    log("worldload_navmap: grid %ux%u, %u nav-points",
        out->width, out->height, out->n_points);
    return 1;
}

int worldload_tow(tow_square_t *out, int container, unsigned index, wl_log_fn log)
{
    if (!log) log = wl_noop;
    memset(out, 0, sizeof *out);

    char path[128];
    tow_member_path(path, sizeof path, index);

    void *buf = NULL;
    int   len = 0;
    if (!read_member(container, path, &buf, &len, log)) {
        log("worldload_tow(%u): .tow member missing — abort", index);
        return 0;
    }

    size_t consumed = tow_square_parse(out, buf, (size_t)len, TOW_VERSION_TOW);
    free(buf);

    if (consumed == 0 || !out->valid) {
        log("worldload_tow(%u): tow_square_parse rejected the image", index);
        tow_square_free(out);
        return 0;
    }

    log("worldload_tow(%u): square %ux%u (consumed %zu/%d B)",
        index, out->width, out->height, consumed, len);
    return 1;
}
