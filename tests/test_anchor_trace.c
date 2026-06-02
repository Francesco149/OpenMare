/*
 * test_anchor_trace.c — edge logic of the port-side TAS anchor emitter
 * (src/anchor_trace.c). Pure: drives the module with hand-built world
 * snapshots and asserts which anchors fire on which frame. No engine, no
 * Win32 — compiles + runs on the host under ASan/UBSan.
 *
 * Mirrors test_glcfg.c's self-contained EXPECT/main shape.
 */
#define _GNU_SOURCE   /* fmemopen */
#include <stdio.h>
#include <string.h>

#include "anchor_trace.h"

static int failures = 0;
static int total    = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

/* Recording sink: append every emitted anchor to a fixed buffer. */
struct rec {
    int      n;
    char     name[16][24];
    uint32_t frame[16];
};

static void rec_sink(const char *name, uint32_t frame, void *user)
{
    struct rec *r = (struct rec *)user;
    if (r->n >= 16) return;
    snprintf(r->name[r->n], sizeof r->name[0], "%s", name);
    r->frame[r->n] = frame;
    r->n++;
}

/* snapshot constructors for the three semantic inputs. */
static struct anchor_world W(int32_t mode, int subscreen, int menu_ready)
{
    struct anchor_world w = { mode, subscreen, menu_ready };
    return w;
}
static struct anchor_world W_BOOT(void)     { return W(0,  0, 0); } /* nothing up */
static struct anchor_world W_MENU(void)     { return W(1,  0, 1); } /* resting Hauptmenu */
static struct anchor_world W_SUBSCREEN(void){ return W(1,  1, 1); } /* a sub-screen object up */
static struct anchor_world W_INGAME(void)   { return W(10, 0, 1); } /* game world built */

/* The derivation order matches the retail agent: INGAME > SUBSCREEN > MAIN_MENU. */
static void test_derivation_order(void)
{
    EXPECT(anchor_trace_state_name(W_BOOT()) == NULL,
           "boot snapshot derives to no state");
    EXPECT(strcmp(anchor_trace_state_name(W_MENU()), "MAIN_MENU") == 0,
           "menu_ready + menus + no subscreen → MAIN_MENU");
    EXPECT(strcmp(anchor_trace_state_name(W_SUBSCREEN()), "SUBSCREEN") == 0,
           "subscreen_active → SUBSCREEN");
    EXPECT(strcmp(anchor_trace_state_name(W_INGAME()), "INGAME") == 0,
           "game_mode==10 → INGAME (wins even with menu_ready set)");
    /* INGAME outranks a stale subscreen flag. */
    EXPECT(strcmp(anchor_trace_state_name(W(10, 1, 1)), "INGAME") == 0,
           "INGAME outranks SUBSCREEN");
}

/* Pre-menu boot frames emit nothing; MAIN_MENU fires once, on entry. */
static void test_main_menu_fires_once_on_entry(void)
{
    struct anchor_trace_state st = {0};
    struct rec r = {0};

    anchor_trace_tick(&st, 0, W_BOOT(), rec_sink, &r);   /* no state */
    anchor_trace_tick(&st, 1, W_BOOT(), rec_sink, &r);   /* still nothing */
    EXPECT(r.n == 0, "no anchor before the menu is ready (got %d)", r.n);

    anchor_trace_tick(&st, 30, W_MENU(), rec_sink, &r);  /* MAIN_MENU@30 */
    EXPECT(r.n == 1, "MAIN_MENU fires on entry (got %d)", r.n);
    EXPECT(r.n >= 1 && strcmp(r.name[0], "MAIN_MENU") == 0, "name is MAIN_MENU");
    EXPECT(r.n >= 1 && r.frame[0] == 30, "fired at frame 30 (got %u)",
           r.n >= 1 ? r.frame[0] : 0);

    /* Resting on the menu must NOT re-emit each frame (edge-on-change). */
    anchor_trace_tick(&st, 31, W_MENU(), rec_sink, &r);
    anchor_trace_tick(&st, 120, W_MENU(), rec_sink, &r);
    EXPECT(r.n == 1, "MAIN_MENU does not repeat while resting (got %d)", r.n);
}

/* A full menu → subscreen → in-game walk emits one anchor per transition,
 * in causal order, at the transition frame. (Forward-looking: the port
 * only reaches MAIN_MENU today, but the derivation already handles this.) */
static void test_full_walk(void)
{
    struct anchor_trace_state st = {0};
    struct rec r = {0};

    anchor_trace_tick(&st, 30,  W_MENU(),      rec_sink, &r);
    anchor_trace_tick(&st, 216, W_SUBSCREEN(), rec_sink, &r);
    anchor_trace_tick(&st, 217, W_SUBSCREEN(), rec_sink, &r);  /* dwell: no re-emit */
    anchor_trace_tick(&st, 339, W_INGAME(),    rec_sink, &r);

    EXPECT(r.n == 3, "three transitions emit three anchors (got %d)", r.n);
    EXPECT(r.n == 3 && strcmp(r.name[0], "MAIN_MENU") == 0 && r.frame[0] == 30,
           "MAIN_MENU@30");
    EXPECT(r.n == 3 && strcmp(r.name[1], "SUBSCREEN") == 0 && r.frame[1] == 216,
           "SUBSCREEN@216");
    EXPECT(r.n == 3 && strcmp(r.name[2], "INGAME") == 0 && r.frame[2] == 339,
           "INGAME@339");
}

/* The JSONL sink writes the exact wire format anchors.jsonl uses. */
static void test_jsonl_sink(void)
{
    char buf[64] = {0};
    FILE *fp = fmemopen(buf, sizeof buf, "w");
    EXPECT(fp != NULL, "fmemopen");
    if (fp) {
        anchor_trace_sink_jsonl("MAIN_MENU", 30, fp);
        fclose(fp);
        EXPECT(strcmp(buf, "{\"anchor\":\"MAIN_MENU\",\"frame\":30}\n") == 0,
               "jsonl line is %s", buf);
    }
}

int main(void)
{
    test_derivation_order();
    test_main_menu_fires_once_on_entry();
    test_full_walk();
    test_jsonl_sink();

    if (failures) {
        fprintf(stderr, "anchor_trace: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("anchor_trace: %d/%d checks passed\n", total, total);
    return 0;
}
