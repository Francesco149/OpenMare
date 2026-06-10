/*
 * input_segtrace.h — port-side anchor-gated segtrace replay (S3 piece 2 core).
 *
 * The inverse of the distiller (tools/trace_studio/model/distill.py): given the
 * segtrace it emits, this drives the port's input the same way the retail Frida
 * agent drives retail — but *anchor-gated* instead of at absolute frames, so a
 * load that stretches under turbo can't desync the inputs after it.
 *
 * A segtrace is a list of ops (one JSON object per line):
 *     {"wait":"NAME"}                    open a new segment, gated on anchor NAME
 *     {"frame":F,"msg":M,"wparam":W,"lparam":L,"pt_x":X,"pt_y":Y}   an input row
 *     {"caprange":[start,count,stride]}  a capture window for the segment
 * Ops before the first {"wait"} are segment 0 (base frame 0); each {"wait"}
 * opens a segment whose base is the absolute frame its anchor fires on. A row's
 * `frame` is relative to its segment base, so the absolute frame it dispatches
 * at is (base + frame) — and `base` is only known at replay time, when the
 * anchor actually fires (mirrors model/segments.resolve_bases on this side).
 *
 * Split, like anchor_trace.h, into a PURE state machine (parse + schedule, no
 * engine, no Win32) so the host test (tests/test_input_segtrace.c) can drive it
 * with synthetic frames + anchor firings and assert the dispatched rows. The
 * engine integration (src/main.c --input-trace) supplies the per-frame tick,
 * the anchor firings (tee'd off anchor_trace_tick), and the dispatch callback
 * that actually injects each row (set the mouse globals / menu_on_click).
 *
 * Coordinate spaces are NOT this module's concern: it passes each row's raw
 * fields through to the dispatch callback verbatim; any recording-res → port-res
 * scaling is the integration's job (retail does the analogous client→logical
 * scale in OnMouseMove — see findings/input-trace.md).
 */
#ifndef OPENMARE_INPUT_SEGTRACE_H
#define OPENMARE_INPUT_SEGTRACE_H

#include <stddef.h>
#include <stdint.h>

#define SEG_WAIT_MAX 24      /* anchor names are short UPPER_SNAKE tokens */

/* One replayed input row, frame relative to its segment base. `has_pt` is 0
 * for rows the recording had no pt_x/pt_y on (e.g. keyboard); x/y are then 0. */
struct seg_row {
    uint32_t frame;
    int32_t  msg;
    int32_t  wparam;
    int32_t  lparam;
    int32_t  x, y;
    int      has_pt;
};

/* One segment: the anchor it waits on (empty string = segment 0, no wait), its
 * rows (frame-ascending as recorded), and an optional capture window. */
struct seg_segment {
    char            wait[SEG_WAIT_MAX];
    struct seg_row *rows;
    int             n_rows;
    int             cap_rows;        /* allocation high-water (internal) */
    int             has_cap;
    int32_t         cap[3];          /* start, count, stride */
};

/* A parsed segtrace. Owns its allocations; release with input_segtrace_free. */
struct input_segtrace {
    struct seg_segment *segs;
    int                 n_segs;
    int                 cap_segs;    /* allocation high-water (internal) */
};

/* Parse a segtrace from an in-memory text buffer (NUL-terminated JSONL).
 * `#` comment lines and ops we don't replay (rngseed/esc/…) are skipped;
 * unknown keys are ignored. Returns 0 on success, -1 on allocation failure
 * (in which case `out` is freed + zeroed). `out` is zeroed first, so a 0-return
 * always yields a free-able object even for an empty/comment-only buffer. Pure;
 * host-testable. */
int input_segtrace_parse(struct input_segtrace *out, const char *text);

/* Convenience: read `path` whole, then input_segtrace_parse. Returns 0 on
 * success, -1 on a read or allocation failure. (The only non-pure entry — the
 * integration uses this; the test uses the buffer form.) */
int input_segtrace_load(struct input_segtrace *out, const char *path);

/* Free everything `t` owns and zero it. Safe on a zeroed/failed trace. */
void input_segtrace_free(struct input_segtrace *t);

/* Sink for one due input row. `user` is the opaque pointer passed to the tick /
 * on_anchor calls (e.g. the engine context that knows how to inject). */
typedef void (*seg_dispatch_fn)(const struct seg_row *row, void *user);

/* Replay cursor over a parsed trace. Zero-init then input_replay_init.
 *   seg_i  — index of the CURRENT (open) segment; 0 = segment 0, active from
 *            the start with base 0.
 *   row_i  — next row in the current segment to dispatch.
 *   base   — absolute frame the current segment opened on (0 for segment 0,
 *            else the frame its wait-anchor fired).
 * A trace with only segment 0 (no waits) replays at absolute frames, exactly
 * like the pre-segtrace agent path. */
struct input_replay {
    const struct input_segtrace *t;
    int      seg_i;
    int      row_i;
    uint32_t base;
};

/* Bind a replay cursor to a parsed trace (segment 0 open, base 0). */
void input_replay_init(struct input_replay *rs, const struct input_segtrace *t);

/* Notify the replay that anchor `name` fired at absolute `frame`. If the NEXT
 * segment is waiting on `name`, flush any not-yet-dispatched rows of the
 * current segment (they're all due by now), then OPEN the next segment with
 * base = `frame`. Anchor firings that don't match the next segment's wait are
 * ignored (a re-entered MAIN_MENU only advances a segment that waits on it).
 * Call this once per anchor firing — tee it off anchor_trace_tick's sink. */
void input_replay_on_anchor(struct input_replay *rs, const char *name,
                            uint32_t frame, seg_dispatch_fn dispatch,
                            void *user);

/* Dispatch every row of the current segment whose absolute frame
 * (base + row->frame) is <= `frame`. Call once per engine frame, AFTER feeding
 * this frame's anchor firings to input_replay_on_anchor. */
void input_replay_tick(struct input_replay *rs, uint32_t frame,
                       seg_dispatch_fn dispatch, void *user);

/* 1 once the last segment's rows are all dispatched (nothing left to fire). A
 * trace still waiting on an anchor that hasn't fired is NOT done. */
int input_replay_done(const struct input_replay *rs);

#endif /* OPENMARE_INPUT_SEGTRACE_H */
