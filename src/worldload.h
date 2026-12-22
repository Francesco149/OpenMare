/*
 * worldload — the live Windows-integration layer for the M2 world load.
 *
 * The pure decoders (src/world.c, src/navmap.c, src/tow.c) walk already-read
 * whole-file images and are host-tested against fixtures. THIS module is the
 * drop-in glue that feeds them: it reads a town's members *by name* out of the
 * mounted CPR container (src/arc.c's arc_read_member, the same path retail's
 * FUN_0058eb30 / FUN_00444d30 / FUN_004f9b40 use) and drives the decoders,
 * logging one summary line per member.
 *
 * This is the *data half* of FUN_0058eb30's Windows integration — enough to
 * prove the whole M2 read+decode path runs live against the real archive. The
 * engine-state-coupled tail (the DAT_006de4e0 town-index remap, the
 * scroll-origin / camera math, the +0xc324 handle churn) and the scrollmap
 * *render* of the decoded grid are still TODO (see docs/findings/save-load.md
 * and docs/archive/ROADMAP.md M2). There is no host test for this layer — like winhook /
 * the sgl_* glue, it is validated by the live run (run-openmare.sh
 * --load-town N), not the unit suite, because the failure mode it catches
 * (wrong member name / container plumbing) is purely live.
 *
 * Member-name note: the CPR index stores names all-backslash, lowercase dir
 * ("iso\towns\0.town", "navdata\nav_matrix.dat"); retail's loader formats the
 * forward-slash form ("iso/towns/0.town") yet still reads them, so
 * archiver.dll's arc_CreateFile normalizes separators (and case). We pass the
 * retail-faithful forward-slash form and, if a lookup misses, retry the
 * backslash form, logging which the archiver accepted.
 */
#ifndef OPENMARE_WORLDLOAD_H
#define OPENMARE_WORLDLOAD_H

#include "world.h"
#include "navmap.h"
#include "tow.h"

/* Variadic logger compatible with main.c's log_line. May be NULL. */
typedef void (*wl_log_fn)(const char *fmt, ...);

/*
 * Load town `index`'s terrain triplet (iso/towns/<index>.{town,spawn,nodes})
 * through `container` and assemble it via world_load_town. `index` is the
 * already-resolved member index (the DAT_006de4e0 remap is the integration
 * tail's job — a dev trigger passes the resolved index directly).
 *
 * On success fills *out (caller owns it; release with world_free) and returns
 * 1. On any failure (binding unresolved, member not found, decode rejected)
 * logs the cause and returns 0 with *out left zeroed. A missing .spawn/.nodes
 * is tolerated (empty set); the .town is required.
 */
int worldload_town(world_t *out, int container, unsigned index, wl_log_fn log);

/*
 * Load the three sea-nav grids (navdata/{nav_matrix,nav_vec,matrix_int}.dat)
 * through `container` and assemble via navmap_load. Retail resolves these
 * names from scripts/scrollmaps.ini (FUN_004be060); we hardcode the known
 * member names for the dev trigger — the INI-keyed resolution stays with the
 * integration tail. On success fills *out (release with navmap_free), else 0.
 */
int worldload_navmap(navmap_t *out, int container, wl_log_fn log);

/*
 * Load town `index`'s square layout (iso/towns/stadtplatz<NN>.tow) through
 * `container` and decode via tow_square_parse (version TOW_VERSION_TOW). On
 * success fills *out (release with tow_square_free) and returns 1, else 0.
 */
int worldload_tow(tow_square_t *out, int container, unsigned index, wl_log_fn log);

#endif /* OPENMARE_WORLDLOAD_H */
