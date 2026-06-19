/*
 * worldsim_snapshot.h — replay a captured in-game object-pass snapshot.
 *
 * The in-game scrollmap's object pass (FUN_00591440) draws the buildings, city
 * wall, docks, warehouses, market stalls, NPCs, animals and ships — all runtime
 * SIM OBJECTS (the +0xc634 building array + the c310/+0x3fc creatures, see
 * docs/findings/ingame-sim-objects.md), which the port does not yet simulate or
 * render. As the M3 first-pixels step (and exactly the pm61 plan — "first
 * buildings off a captured town-0 object snapshot baked as a static table"),
 * this replays the object layer from a baked retail --sim-obj-trace capture
 * (src/worldsim_snapshot_data.h) through the port's own SGL blit pair: the same
 * hardcoded-captured-sim-state pattern as the top-bar money/date strings and
 * the minimap viewport box in worldrender.c. The faithful object-walker port is
 * the follow-up; this snapshot is its visual target.
 *
 * Only the categories the port does NOT already draw are baked (buildings /
 * docks / structures / NPCs / animals / ships); the terrain (port layer 0),
 * trees/bushes (port layer 1) and soft-alpha shadows are excluded by the
 * distiller (tools/distill_simobj_snapshot.py).
 */
#ifndef OPENMARE_WORLDSIM_SNAPSHOT_H
#define OPENMARE_WORLDSIM_SNAPSHOT_H

/* Replay the baked object-pass blits into the active SGL render target.
 * `container` is the archiver.dll handle the textures load from (the same one
 * worldrender uses). Textures are loaded lazily on the first call and cached.
 * No-op if the SGL exports aren't bound. Call after the terrain + before the
 * chrome (so the opaque chrome overpaints any panel bleed). */
void worldsim_snapshot_draw(int container);

#endif /* OPENMARE_WORLDSIM_SNAPSHOT_H */
