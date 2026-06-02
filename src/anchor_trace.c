/*
 * anchor_trace.c — see anchor_trace.h.
 *
 * State-machine anchor emitter that mirrors the retail Frida agent's
 * `anchorTick` (tools/frida/openmare-agent.js): derive one current
 * screen state per frame, emit its name on entry to a new state. This is
 * deliberately the *same* model as the retail side (not openrecet's
 * independent per-anchor rising-edge predicates) so one anchor spec
 * aligns the port and retail captures.
 */
#include "anchor_trace.h"

#include <string.h>

/* retail var_game_mode value for "the game world is built / in-game". */
#define ANCHOR_GAME_MODE_INGAME 10

const char *anchor_trace_state_name(struct anchor_world w)
{
    /* Derivation order matches the retail agent: INGAME wins, then a
     * live sub-screen object, then the resting main menu. NULL = no
     * nameable state yet (e.g. before the menu has loaded). */
    if (w.game_mode == ANCHOR_GAME_MODE_INGAME) return "INGAME";
    if (w.subscreen_active)                     return "SUBSCREEN";
    if (w.menu_ready)                           return "MAIN_MENU";
    return NULL;
}

void anchor_trace_tick(struct anchor_trace_state *st, uint32_t frame,
                       struct anchor_world cur,
                       anchor_sink_fn sink, void *user)
{
    const char *now = anchor_trace_state_name(cur);
    if (now == NULL) return;                 /* no state to emit yet */

    /* Edge-on-change: emit only when the derived state name differs from
     * the last one we emitted. String identity is fine — the names are
     * static literals — but compare by value to be safe. */
    if (st->last != NULL && strcmp(st->last, now) == 0) return;

    st->last = now;
    if (sink) sink(now, frame, user);
}

void anchor_trace_sink_jsonl(const char *name, uint32_t frame, void *user)
{
    FILE *fp = (FILE *)user;
    if (!fp) return;
    fprintf(fp, "{\"anchor\":\"%s\",\"frame\":%u}\n", name, frame);
}
