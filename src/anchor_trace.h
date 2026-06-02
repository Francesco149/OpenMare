/*
 * anchor_trace.h — port-side TAS anchor emitter (mirror of the retail
 * Frida agent's `anchorTick`, openmare-agent.js).
 *
 * The TAS harness aligns the port and retail on named, edge-triggered
 * screen-state markers rather than absolute frame numbers (which drift
 * run-to-run with load wall-time): both targets emit the SAME anchor
 * names and the harness captures/diffs *relative to an anchor*
 * ("MAIN_MENU + k"), so port-frame-45 and retail-frame-1 are recognised
 * as the same instant. See docs/plans/tas-framework.md and
 * docs/findings/main-menu.md §"Screen-state anchors".
 *
 * The retail side derives the current screen state from three engine
 * globals (findings/main-menu.md):
 *     INGAME    ⟺ var_game_mode (0x006c3b18) == 10   (game world built)
 *     SUBSCREEN ⟺ in menus (mode==1) AND subscreen_ptr (0x006c7b20) != 0
 *     MAIN_MENU ⟺ in menus, subscreen_ptr == 0       (resting Hauptmenu)
 * and emits the state name on entry to a new state (edge-on-change).
 * This module mirrors that derivation + emission exactly, so one anchor
 * spec drives both targets. The PORT supplies the same three semantic
 * fields from its own state; today it only reaches MAIN_MENU, so the
 * SUBSCREEN/INGAME fields stay zero (un-fireable) until the port grows
 * those screens — at which point the derivation is already correct.
 *
 * Pure C — no Win32, no engine globals. The caller builds an
 * `anchor_world` snapshot each frame and passes it in; the module
 * computes the state-change edge against the previous snapshot and emits
 * via a sink callback. That keeps the edge logic unit-testable with no
 * engine in the loop (tests/test_anchor_trace.c).
 */
#ifndef OPENMARE_ANCHOR_TRACE_H
#define OPENMARE_ANCHOR_TRACE_H

#include <stdint.h>
#include <stdio.h>

/* Per-frame observable snapshot. Fields mirror the retail derivation
 * sources 1:1 (see header comment). Extend with new screen-state inputs
 * as the port grows them; the derivation in anchor_trace_state_name()
 * is the single place that maps a snapshot to a state name. */
struct anchor_world {
    int32_t game_mode;        /* retail var_game_mode: 1 = in menus, 10 = in-game */
    int     subscreen_active; /* retail subscreen_ptr != 0 (a sub-screen object is up) */
    int     menu_ready;       /* port: the resting main menu is loaded + rendering */
};

/* Sink for one emitted anchor. `name` is a stable UPPER_SNAKE token
 * (MAIN_MENU / SUBSCREEN / INGAME); `frame` is the frame index it fired
 * on. `user` is the opaque pointer passed to anchor_trace_tick (e.g. a
 * FILE* or a context struct). Called zero-or-one times per tick. */
typedef void (*anchor_sink_fn)(const char *name, uint32_t frame, void *user);

/* Edge-detector state. Zero-initialize before first use
 * (`struct anchor_trace_state st = {0};`). `last` holds the last emitted
 * state name (NULL until the first real state is observed). */
struct anchor_trace_state {
    const char *last;   /* last emitted state name, or NULL */
};

/* Derive the current screen-state name from a snapshot, or NULL if the
 * port is in no nameable state yet (e.g. pre-menu boot). Mirrors the
 * retail agent's anchorTick derivation order: INGAME > SUBSCREEN >
 * MAIN_MENU. Returns a pointer to a static string literal. */
const char *anchor_trace_state_name(struct anchor_world w);

/* Evaluate `cur`, and if its derived state differs from the last emitted
 * one (and is non-NULL), emit that state's name via `sink` and remember
 * it. Edge-on-change, exactly like the retail agent — so MAIN_MENU fires
 * once on entry, not every frame. */
void anchor_trace_tick(struct anchor_trace_state *st, uint32_t frame,
                       struct anchor_world cur,
                       anchor_sink_fn sink, void *user);

/* Convenience sink: writes one JSONL line `{"anchor":"NAME","frame":N}\n`
 * to the FILE* in `user`. Matches the wire format the retail agent's
 * `kind:"anchor"` message lands as in anchors.jsonl. */
void anchor_trace_sink_jsonl(const char *name, uint32_t frame, void *user);

#endif /* OPENMARE_ANCHOR_TRACE_H */
