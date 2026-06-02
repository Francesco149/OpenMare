/*
 * test_view.c — the CView base object model + scene-graph walk
 * (src/view.c, Inc-2 of docs/plans/cview-object-model.md). Drives the
 * dirty-rect bookkeeping and the per-frame walk with hand-built view
 * trees and asserts the byte-verified behaviour: InvalidateRect
 * propagation up the parent chain, DeflateRect / SetRectEmpty semantics,
 * the should-render gate, and selected-child invalidation (the corrected
 * hover-gold trigger, engine-quirk #27).
 *
 * Pure host build: the only Win32 surface is RECT + SetRectEmpty /
 * IsRectEmpty, supplied by the test shim (tests/host_inc + host_compat).
 * The terminal pixel raster is captured via the raster sink, so no engine
 * / SGL is in the loop. Mirrors test_anchor_trace.c's EXPECT/main shape.
 */
#include <stdio.h>
#include <string.h>

#include "view.h"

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

static int rect_eq(const RECT *r, int l, int t, int ri, int b)
{
    return r->left == l && r->top == t && r->right == ri && r->bottom == b;
}

/* A base view with the given geometry, no parent/children. */
static view_t mk_view(int ox, int oy, int w, int h, int visible)
{
    view_t v;
    memset(&v, 0, sizeof v);
    v.vtable   = &view_base_vtable;
    v.origin_x = ox;  v.origin_y = oy;  v.origin_z = 0;
    v.extent_w = w;   v.extent_h = h;   v.extent_z = 0;
    v.visible  = (uint8_t)visible;
    return v;
}

/* ── accessors ── */

static void test_accessors(void)
{
    view_t v = mk_view(11, 22, 800, 600, 1);
    v.origin_z = 33; v.extent_z = 7;

    int32_t d[3] = {0};
    v.vtable->get_dims(&v, d);
    EXPECT(d[0] == 800 && d[1] == 600 && d[2] == 7,
           "get_dims = extent (got %d,%d,%d)", d[0], d[1], d[2]);
    EXPECT(v.vtable->get_width(&v) == 800,  "get_width = extent_w");
    EXPECT(v.vtable->get_height(&v) == 600, "get_height = extent_h");

    int32_t c[3] = {0};
    v.vtable->set_clip(&v, c);
    EXPECT(c[0] == 11 && c[1] == 22 && c[2] == 33,
           "set_clip = origin (got %d,%d,%d)", c[0], c[1], c[2]);

    EXPECT(v.vtable->should_render(&v) == 1, "should_render = visible flag");
    v.visible = 0;
    EXPECT(v.vtable->should_render(&v) == 0, "should_render reflects cleared flag");
}

/* ── invalidate: {0,0,w,h} into self, propagated up the parent chain ── */

static void test_invalidate_propagation(void)
{
    view_t root = mk_view(0, 0, 1000, 900, 1);
    view_t mid  = mk_view(0, 0, 500, 400, 1);
    view_t leaf = mk_view(0, 0, 80, 24, 1);
    mid.parent  = &root;
    leaf.parent = &mid;

    leaf.vtable->invalidate(&leaf);

    /* leaf invalid = {0,0,leaf.w,leaf.h} */
    EXPECT(rect_eq(&leaf.invalid, 0, 0, 80, 24),
           "leaf invalid = {0,0,80,24} (got %ld,%ld,%ld,%ld)",
           (long)leaf.invalid.left, (long)leaf.invalid.top,
           (long)leaf.invalid.right, (long)leaf.invalid.bottom);
    /* the SAME rect propagates up — ancestors get leaf's rect, not their own */
    EXPECT(rect_eq(&mid.invalid, 0, 0, 80, 24),
           "mid got leaf's rect verbatim (got %ld,%ld,%ld,%ld)",
           (long)mid.invalid.left, (long)mid.invalid.top,
           (long)mid.invalid.right, (long)mid.invalid.bottom);
    EXPECT(rect_eq(&root.invalid, 0, 0, 80, 24),
           "root got leaf's rect verbatim (got %ld,%ld,%ld,%ld)",
           (long)root.invalid.left, (long)root.invalid.top,
           (long)root.invalid.right, (long)root.invalid.bottom);
}

/* ── set_dirty / post_draw ── */

static void test_set_dirty(void)
{
    /* NULL margins → SetRectEmpty + clear dirty flag. */
    view_t v = mk_view(0, 0, 100, 100, 1);
    v.invalid = (RECT){10, 10, 100, 100};
    v.dirty   = 1;
    v.vtable->set_dirty(&v, NULL);
    EXPECT(v.dirty == 0, "set_dirty(NULL) clears dirty flag");
    EXPECT(rect_eq(&v.invalid, 0, 0, 0, 0), "set_dirty(NULL) empties rect");

    /* post_draw routes to set_dirty(NULL). */
    v.invalid = (RECT){5, 5, 50, 50};
    v.dirty   = 1;
    v.vtable->post_draw(&v);
    EXPECT(v.dirty == 0 && rect_eq(&v.invalid, 0, 0, 0, 0),
           "post_draw = set_dirty(NULL)");

    /* Non-NULL margins → DeflateRect (l+=,t+=,r-=,b-=), no negative edge. */
    v.invalid = (RECT){10, 10, 100, 100};
    RECT m = {2, 3, 4, 5};
    v.vtable->set_dirty(&v, &m);
    EXPECT(rect_eq(&v.invalid, 12, 13, 96, 95),
           "DeflateRect {2,3,4,5} → {12,13,96,95} (got %ld,%ld,%ld,%ld)",
           (long)v.invalid.left, (long)v.invalid.top,
           (long)v.invalid.right, (long)v.invalid.bottom);

    /* DeflateRect that drives an edge negative → SetRectEmpty. */
    v.invalid = (RECT){1, 1, 3, 3};
    RECT m2 = {0, 0, 5, 0};     /* right = 3 - 5 = -2 < 0 */
    v.vtable->set_dirty(&v, &m2);
    EXPECT(rect_eq(&v.invalid, 0, 0, 0, 0),
           "DeflateRect to a negative edge empties the rect");
}

/* ── the scene-graph walk: gate + selected-invalidate + child position ── */

struct blit_rec {
    int      n;
    view_t  *who[8];
    int32_t  pos[8][3];
};
static struct blit_rec g_blits;

static void rec_raster(view_t *self, const int32_t pos[3], const RECT *rect)
{
    (void)rect;
    if (g_blits.n >= 8) return;
    g_blits.who[g_blits.n] = self;
    g_blits.pos[g_blits.n][0] = pos[0];
    g_blits.pos[g_blits.n][1] = pos[1];
    g_blits.pos[g_blits.n][2] = pos[2];
    g_blits.n++;
}

/* index of `v` in the recorded blit list, or -1. */
static int blit_index(view_t *v)
{
    for (int i = 0; i < g_blits.n; i++)
        if (g_blits.who[i] == v) return i;
    return -1;
}

static void test_walk(void)
{
    view_set_raster_sink(rec_raster);

    view_t parent = mk_view(10, 20, 800, 600, 1);
    view_t c0 = mk_view(0, 0, 100, 30, 1);   /* selected → invalidated */
    view_t c2 = mk_view(0, 0, 100, 30, 0);   /* not visible, no force → skipped */
    view_t c3 = mk_view(0, 0, 100, 30, 0);   /* not visible but force_render */
    c3.force_render = 1;

    view_node_t nodes[4] = {
        { &c0,  5,  6, 0 },
        { NULL, 0,  0, 0 },   /* NULL slot → skipped */
        { &c2,  0,  0, 0 },
        { &c3, 50, 60, 0 },
    };
    parent.children    = nodes;
    parent.child_count = 4;
    parent.selected    = 0;   /* c0 is the selected child */

    memset(&g_blits, 0, sizeof g_blits);
    view_render_children(&parent);

    /* parent renders first, at {0,0,0}. */
    int pi = blit_index(&parent);
    EXPECT(pi == 0, "parent blits first (index %d)", pi);
    EXPECT(pi == 0 && g_blits.pos[0][0] == 0 && g_blits.pos[0][1] == 0,
           "parent blits at {0,0,0}");

    /* c0 rendered at parent.origin + node delta = {10+5, 20+6}. */
    int i0 = blit_index(&c0);
    EXPECT(i0 >= 0, "c0 (visible, selected) is rendered");
    EXPECT(i0 >= 0 && g_blits.pos[i0][0] == 15 && g_blits.pos[i0][1] == 26,
           "c0 at origin+delta {15,26} (got %d,%d)",
           i0 >= 0 ? g_blits.pos[i0][0] : -1,
           i0 >= 0 ? g_blits.pos[i0][1] : -1);

    /* c2 (not visible, no force) is skipped; NULL slot is skipped. */
    EXPECT(blit_index(&c2) < 0, "c2 (invisible, no force) is NOT rendered");

    /* c3 (force_render) renders despite visible==0, at {10+50,20+60}. */
    int i3 = blit_index(&c3);
    EXPECT(i3 >= 0, "c3 force_render overrides invisible");
    EXPECT(i3 >= 0 && g_blits.pos[i3][0] == 60 && g_blits.pos[i3][1] == 80,
           "c3 at origin+delta {60,80}");

    /* exactly 3 blits: parent + c0 + c3. */
    EXPECT(g_blits.n == 3, "3 nodes blit (parent,c0,c3) — got %d", g_blits.n);

    /* the SELECTED child (c0) was invalidated → invalid = {0,0,w,h}. */
    EXPECT(rect_eq(&c0.invalid, 0, 0, 100, 30),
           "selected child c0 invalidated {0,0,100,30} (got %ld,%ld,%ld,%ld)",
           (long)c0.invalid.left, (long)c0.invalid.top,
           (long)c0.invalid.right, (long)c0.invalid.bottom);
    /* the force-rendered non-selected child c3 was NOT invalidated. */
    EXPECT(rect_eq(&c3.invalid, 0, 0, 0, 0),
           "non-selected child c3 left un-invalidated");

    view_set_raster_sink(NULL);
}

/* ── render-suppress gate + NULL-safety of view_render_node ── */

static void test_render_node_gates(void)
{
    view_set_raster_sink(rec_raster);
    view_t v = mk_view(0, 0, 100, 100, 1);
    int32_t pos[3] = {0, 0, 0};

    /* NULL view → no blit. */
    memset(&g_blits, 0, sizeof g_blits);
    view_render_node(NULL, pos);
    EXPECT(g_blits.n == 0, "render_node(NULL) is a no-op");

    /* suppressed → no blit even with a valid view. */
    view_set_render_suppressed(1);
    memset(&g_blits, 0, sizeof g_blits);
    view_render_node(&v, pos);
    EXPECT(g_blits.n == 0, "render_node suppressed → no blit");

    /* un-suppress → blits. */
    view_set_render_suppressed(0);
    memset(&g_blits, 0, sizeof g_blits);
    view_render_node(&v, pos);
    EXPECT(g_blits.n == 1, "render_node renders when enabled");

    view_set_raster_sink(NULL);
}

/* ── self-blit branch selection (drawn_latch) ── */

static void test_blit_latch(void)
{
    view_t v = mk_view(0, 0, 100, 30, 1);
    int32_t pos[3] = {0, 0, 0};

    /* first blit: drawn_latch 0 → full-rect branch, latch bumped to 1. */
    EXPECT(v.drawn_latch == 0, "latch starts at 0");
    v.vtable->blit(&v, pos);
    EXPECT(v.drawn_latch == 1, "first blit bumps drawn_latch to 1");

    /* second blit: latch >= 1 → invalid-rect branch (no further bump). */
    v.vtable->blit(&v, pos);
    EXPECT(v.drawn_latch == 1, "subsequent blit leaves latch at 1");
}

/* ── set_visible (+0xcc): the menu hover bridge ── */

static int g_on_hide_calls = 0;
static void rec_on_hide(view_t *self) { (void)self; g_on_hide_calls++; }

static void test_set_visible(void)
{
    /* no-op when value is unchanged: no invalidate, no force-render. */
    view_t v = mk_view(0, 0, 100, 30, 1);   /* already visible */
    int old = v.vtable->set_visible(&v, 1);
    EXPECT(old == 1, "set_visible returns previous value");
    EXPECT(v.force_render == 0 && rect_eq(&v.invalid, 0, 0, 0, 0),
           "set_visible(unchanged) is a no-op (no invalidate/force)");

    /* show: 0 -> 1 invalidates {0,0,w,h} + raises force_render. */
    view_t s = mk_view(0, 0, 120, 40, 0);   /* hidden */
    old = s.vtable->set_visible(&s, 1);
    EXPECT(old == 0, "show returns old=0");
    EXPECT(s.visible == 1, "show sets visible flag");
    EXPECT(s.force_render == 1, "show raises force_render (+0x0c)");
    EXPECT(rect_eq(&s.invalid, 0, 0, 120, 40),
           "show invalidates {0,0,120,40} (got %ld,%ld,%ld,%ld)",
           (long)s.invalid.left, (long)s.invalid.top,
           (long)s.invalid.right, (long)s.invalid.bottom);

    /* hide: 1 -> 0 invalidates + force + fires the anim_on_hide hook. */
    view_vtable_t vt = view_base_vtable;     /* per-type vtable with a hide hook */
    vt.anim_on_hide = rec_on_hide;
    view_t h = mk_view(0, 0, 80, 24, 1);     /* visible */
    h.vtable = &vt;
    g_on_hide_calls = 0;
    old = h.vtable->set_visible(&h, 0);
    EXPECT(old == 1, "hide returns old=1");
    EXPECT(h.visible == 0 && h.force_render == 1,
           "hide clears visible + raises force_render");
    EXPECT(rect_eq(&h.invalid, 0, 0, 80, 24), "hide invalidates the full rect");
    EXPECT(g_on_hide_calls == 1, "hide fires anim_on_hide once");

    /* base vtable (anim_on_hide == NULL) hides without crashing (snap-hide). */
    view_t hb = mk_view(0, 0, 10, 10, 1);
    hb.vtable->set_visible(&hb, 0);
    EXPECT(hb.visible == 0, "base hide snaps (no hook, no crash)");

    /* normalisation: any non-zero v becomes 1. */
    view_t n = mk_view(0, 0, 10, 10, 0);
    n.vtable->set_visible(&n, 7);
    EXPECT(n.visible == 1, "set_visible normalises non-zero to 1");
}

int main(void)
{
    test_accessors();
    test_invalidate_propagation();
    test_set_dirty();
    test_walk();
    test_render_node_gates();
    test_blit_latch();
    test_set_visible();

    if (failures) {
        fprintf(stderr, "view: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("view: %d/%d checks passed\n", total, total);
    return 0;
}
