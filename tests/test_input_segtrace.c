/*
 * test_input_segtrace.c — the port-side segtrace replay core
 * (src/input_segtrace.c). Pure: drives the parser + replay state machine with
 * synthetic buffers, frames and anchor firings; no engine, no Win32. Compiles
 * + runs on the host under ASan/UBSan. Mirrors test_anchor_trace.c's shape.
 *
 * The replay is the inverse of the distiller (tools/.../model/distill.py): the
 * symmetric test below feeds the segtrace the distiller would emit for the
 * new-game scenario and asserts the dispatched rows land back at the ORIGINAL
 * absolute frames — and that when an anchor fires LATE (turbo/load jitter) the
 * inputs after it rebase to the ACTUAL firing, which is the whole point.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "input_segtrace.h"

static int failures = 0;
static int total = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

/* Recording dispatch sink: append each row's ABSOLUTE frame (base+rel, read
 * from the live replay cursor) + its msg. */
struct rec {
    struct input_replay *rs;
    int      n;
    uint32_t at[64];
    int32_t  msg[64];
};

static void rec_dispatch(const struct seg_row *row, void *user)
{
    struct rec *r = (struct rec *)user;
    if (r->n >= 64)
        return;
    r->at[r->n] = r->rs->base + row->frame;
    r->msg[r->n] = row->msg;
    r->n++;
}

/* ── parse: segments, ops, field extraction ──────────────────────────────── */
static void test_parse(void)
{
    const char *text =
        "# header comment, skipped\n"
        "{\"frame\":7,\"msg\":256,\"wparam\":13,\"lparam\":-5}\n"     /* seg0 kbd */
        "{\"wait\":\"MAIN_MENU\"}\n"
        "{\"frame\":10,\"msg\":512,\"msg_name\":\"WM_MOUSEMOVE\","
        "\"wparam\":0,\"lparam\":1234,\"pt_x\":40,\"pt_y\":50}\n"
        "{\"wait\":\"INGAME\"}\n"
        "{\"caprange\":[0,24,4]}\n"
        "{\"frame\":3,\"msg\":513,\"wparam\":1,\"lparam\":7,"
        "\"pt_x\":100,\"pt_y\":200}\n";

    struct input_segtrace t;
    EXPECT(input_segtrace_parse(&t, text) == 0, "parse ok");
    EXPECT(t.n_segs == 3, "3 segments (seg0 + 2 waits), got %d", t.n_segs);

    /* seg 0: no wait, the pre-anchor keyboard row with a NEGATIVE lparam. */
    EXPECT(t.segs[0].wait[0] == '\0', "seg0 has no wait");
    EXPECT(t.segs[0].n_rows == 1, "seg0 has 1 row, got %d", t.segs[0].n_rows);
    EXPECT(t.segs[0].rows[0].frame == 7 && t.segs[0].rows[0].msg == 256,
           "seg0 row frame/msg");
    EXPECT(t.segs[0].rows[0].lparam == -5, "negative lparam parsed (got %d)",
           t.segs[0].rows[0].lparam);
    EXPECT(t.segs[0].rows[0].has_pt == 0, "keyboard row has no pt");

    /* seg 1: MAIN_MENU, one move with a point. */
    EXPECT(strcmp(t.segs[1].wait, "MAIN_MENU") == 0, "seg1 wait MAIN_MENU");
    EXPECT(t.segs[1].n_rows == 1 && t.segs[1].rows[0].x == 40
           && t.segs[1].rows[0].y == 50 && t.segs[1].rows[0].has_pt,
           "seg1 row pt (40,50)");

    /* seg 2: INGAME + caprange + one row. */
    EXPECT(strcmp(t.segs[2].wait, "INGAME") == 0, "seg2 wait INGAME");
    EXPECT(t.segs[2].has_cap && t.segs[2].cap[0] == 0 && t.segs[2].cap[1] == 24
           && t.segs[2].cap[2] == 4, "caprange [0,24,4]");
    EXPECT(t.segs[2].n_rows == 1 && t.segs[2].rows[0].frame == 3,
           "seg2 row frame 3");
    input_segtrace_free(&t);

    /* empty / comment-only → just segment 0, free-able. */
    struct input_segtrace e;
    EXPECT(input_segtrace_parse(&e, "# nothing\n\n") == 0, "empty parse ok");
    EXPECT(e.n_segs == 1 && e.segs[0].n_rows == 0, "empty → seg0 only");
    input_segtrace_free(&e);
}

/* The new-game segtrace the distiller emits (rebased frames). */
static const char *NEWGAME_SEG =
    "{\"wait\":\"MAIN_MENU\"}\n"
    "{\"frame\":49,\"msg\":512}\n"
    "{\"frame\":59,\"msg\":513}\n"
    "{\"frame\":65,\"msg\":514}\n"
    "{\"frame\":204,\"msg\":513}\n"
    "{\"frame\":213,\"msg\":514}\n"
    "{\"wait\":\"SUBSCREEN\"}\n"
    "{\"frame\":34,\"msg\":512}\n"
    "{\"frame\":110,\"msg\":513}\n"
    "{\"frame\":119,\"msg\":514}\n"
    "{\"wait\":\"INGAME\"}\n"
    "{\"caprange\":[0,24,4]}\n"
    "{\"frame\":21,\"msg\":512}\n";

/* Drive the replay frame-by-frame to `last`, firing each (name,frame) anchor
 * at its frame (before that frame's tick). Records dispatched absolute frames. */
static void drive(const struct input_segtrace *t, struct rec *r, uint32_t last,
                  const char *const *names, const uint32_t *frames, int n_anch)
{
    struct input_replay rs;
    input_replay_init(&rs, t);
    r->rs = &rs;
    for (uint32_t f = 0; f <= last; f++) {
        for (int i = 0; i < n_anch; i++)
            if (frames[i] == f)
                input_replay_on_anchor(&rs, names[i], f, rec_dispatch, r);
        input_replay_tick(&rs, f, rec_dispatch, r);
    }
    EXPECT(input_replay_done(&rs), "replay done after the drive");
}

/* ── replay: inverse of the distiller (recovers absolute frames) ─────────── */
static void test_replay_inverse(void)
{
    struct input_segtrace t;
    EXPECT(input_segtrace_parse(&t, NEWGAME_SEG) == 0, "parse newgame seg");

    const char *names[] = {"MAIN_MENU", "SUBSCREEN", "INGAME"};
    const uint32_t frames[] = {1, 216, 339};
    struct rec r = {0};
    drive(&t, &r, 400, names, frames, 3);

    /* MAIN_MENU base 1 → 50,60,66,205,214; SUBSCREEN base 216 → 250,326,335;
     * INGAME base 339 → 360. Exactly the original new_game absolute frames. */
    uint32_t want[] = {50, 60, 66, 205, 214, 250, 326, 335, 360};
    EXPECT(r.n == 9, "9 rows dispatched, got %d", r.n);
    int ok = (r.n == 9);
    for (int i = 0; ok && i < 9; i++)
        if (r.at[i] != want[i])
            ok = 0;
    EXPECT(ok, "dispatched frames match originals (got %u,%u,%u,%u,%u,%u,%u,%u,%u)",
           r.at[0], r.n > 1 ? r.at[1] : 0, r.n > 2 ? r.at[2] : 0,
           r.n > 3 ? r.at[3] : 0, r.n > 4 ? r.at[4] : 0, r.n > 5 ? r.at[5] : 0,
           r.n > 6 ? r.at[6] : 0, r.n > 7 ? r.at[7] : 0, r.n > 8 ? r.at[8] : 0);
    input_segtrace_free(&t);
}

/* ── turbo-immunity: a LATE anchor rebases the inputs after it ───────────── */
static void test_replay_jitter(void)
{
    struct input_segtrace t;
    input_segtrace_parse(&t, NEWGAME_SEG);

    /* SUBSCREEN fires at 250 (not the recorded 216) and INGAME at 380. The
     * confirm click (SUBSCREEN-relative 110/119) must follow the ACTUAL firing:
     * 250+110=360, 250+119=369 — NOT the recorded 326/335. */
    const char *names[] = {"MAIN_MENU", "SUBSCREEN", "INGAME"};
    const uint32_t frames[] = {1, 250, 380};
    struct rec r = {0};
    drive(&t, &r, 420, names, frames, 3);

    EXPECT(r.n == 9, "9 rows under jitter, got %d", r.n);
    /* index 6 = the confirm WM_LBUTTONDOWN (msg 513) in the SUBSCREEN segment */
    EXPECT(r.n > 6 && r.msg[6] == 513 && r.at[6] == 360,
           "confirm click rebased to late anchor (got frame %u msg %d)",
           r.n > 6 ? r.at[6] : 0, r.n > 6 ? r.msg[6] : 0);
    EXPECT(r.n > 8 && r.at[8] == 401, "INGAME row rebased to 380+21 (got %u)",
           r.n > 8 ? r.at[8] : 0);
    input_segtrace_free(&t);
}

/* ── done() is false while parked before an un-fired wait ─────────────────── */
static void test_not_done_while_waiting(void)
{
    struct input_segtrace t;
    input_segtrace_parse(&t, NEWGAME_SEG);
    struct input_replay rs;
    input_replay_init(&rs, &t);
    /* fire MAIN_MENU, run a while, but never fire SUBSCREEN/INGAME */
    input_replay_on_anchor(&rs, "MAIN_MENU", 1, NULL, NULL);
    for (uint32_t f = 1; f <= 500; f++)
        input_replay_tick(&rs, f, NULL, NULL);
    EXPECT(!input_replay_done(&rs), "not done while SUBSCREEN never fired");
    /* a non-awaited anchor is ignored (INGAME while SUBSCREEN is pending) */
    input_replay_on_anchor(&rs, "INGAME", 200, NULL, NULL);
    EXPECT(rs.seg_i == 1, "out-of-order anchor ignored (seg_i=%d)", rs.seg_i);
    input_segtrace_free(&t);
}

int main(void)
{
    test_parse();
    test_replay_inverse();
    test_replay_jitter();
    test_not_done_while_waiting();

    if (failures) {
        fprintf(stderr, "input_segtrace: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("input_segtrace: %d/%d checks passed\n", total, total);
    return 0;
}
