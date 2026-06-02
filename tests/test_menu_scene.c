/*
 * test_menu_scene.c — the main-menu scene's per-item two-layer view model +
 * selection swap + per-frame walk (src/menu_scene.c, Inc-3 of
 * docs/plans/cview-object-model.md). Drives the byte-verified behaviour of
 * FUN_0043d030's hover swap: selecting an item shows its gold layer (B) and
 * hides its normal layer (A); deselecting restores it; the +0x204 selection
 * bitfield tracks it; and the Inc-2 walk (view_render_children) renders
 * exactly the layers whose visible-or-force gate passes.
 *
 * Pure host build on top of src/view.c (the Win32 surface is RECT, from the
 * test shim). The terminal raster is captured via the injected blit
 * (menu_scene_set_blit), so no engine / SGL is in the loop. Mirrors
 * test_view.c's EXPECT/recording-sink shape.
 *
 * Note (engine-quirk #28): set_visible(0) on the just-hidden normal layer
 * still raises the sticky force-render flag (+0x0c), so on the transition
 * frame BOTH the hidden normal and the shown gold of the selected item are
 * walked. The normal layer is drawn first (node order), so the gold paints
 * over it; in the port the normal layer's raster is a no-op (its text is
 * baked into the background JPG). The tests assert this exact behaviour.
 */
#include <stdio.h>
#include <string.h>

#include "menu_scene.h"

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

/* Label geometry, mirrors menu_scene.c's LABEL (for rect assertions). */
static const struct { int dx, dy, w, h; } LBL[8] = {
    { 235, 185, 157, 55 }, { 208, 211, 191, 68 }, { 180, 239, 246, 88 },
    { 148, 268, 235, 87 }, { 115, 300, 238, 94 }, {  80, 334, 169, 77 },
    {  41, 372, 165, 81 }, {   0, 412, 112, 68 },
};

/* ── recording blit sink (the injected terminal raster) ── */

struct blit_rec {
    int  n;
    int  item[16];
    int  gold[16];
    int  alpha[16];
    RECT rect[16];
};
static struct blit_rec g_rec;

static void rec_blit(int item, int is_gold, int alpha, const RECT *r)
{
    if (g_rec.n >= 16) return;
    g_rec.item[g_rec.n] = item;
    g_rec.gold[g_rec.n] = is_gold;
    g_rec.alpha[g_rec.n] = alpha;
    g_rec.rect[g_rec.n] = *r;
    g_rec.n++;
}

/* find the recorded blit for (item, is_gold), or -1. */
static int rec_find(int item, int is_gold)
{
    for (int i = 0; i < g_rec.n; i++)
        if (g_rec.item[i] == item && g_rec.gold[i] == is_gold)
            return i;
    return -1;
}

/* recorded alpha for (item, is_gold), or -1 if not blitted this frame. */
static int rec_alpha(int item, int is_gold)
{
    int i = rec_find(item, is_gold);
    return i < 0 ? -1 : g_rec.alpha[i];
}

static int rect_eq(const RECT *r, int l, int t, int ri, int b)
{
    return r->left == l && r->top == t && r->right == ri && r->bottom == b;
}

/* ── initial state ── */

static void test_initial_state(void)
{
    menu_scene_init();

    EXPECT(menu_scene_selected() == -1, "fresh scene has no selection");

    for (int i = 0; i < MENU_SCENE_ITEMS; i++) {
        view_t *a = menu_scene_layer(i, 0);
        view_t *b = menu_scene_layer(i, 1);
        EXPECT(a && a->visible == 1, "item %d normal layer visible at rest", i);
        EXPECT(b && b->visible == 0, "item %d gold layer hidden at rest", i);
        EXPECT(menu_scene_flags(i) == 0, "item %d flags clear at rest", i);
        EXPECT(a->extent_w == LBL[i].w && a->extent_h == LBL[i].h,
               "item %d layer extent = label size", i);
    }

    /* out-of-range layer access is NULL-safe. */
    EXPECT(menu_scene_layer(-1, 0) == NULL, "layer(-1) is NULL");
    EXPECT(menu_scene_layer(8, 1) == NULL,  "layer(8) is NULL");
    EXPECT(menu_scene_flags(99) == 0,       "flags(99) is 0");
}

/* ── the selection swap: visibility + bitfield + invalidate/force ── */

static void test_select_swap(void)
{
    menu_scene_init();
    menu_scene_set_selected(2);

    view_t *a = menu_scene_layer(2, 0);   /* normal */
    view_t *b = menu_scene_layer(2, 1);   /* gold   */

    EXPECT(menu_scene_selected() == 2, "selected index updated to 2");
    EXPECT(a->visible == 0, "select hides item 2 normal layer");
    EXPECT(b->visible == 1, "select shows item 2 gold layer");
    EXPECT(menu_scene_flags(2) == MENU_SEL_SELECTED,
           "item 2 carries the 0x80 selection bit (got 0x%02x)",
           menu_scene_flags(2));

    /* set_visible raised force-render + invalidate on BOTH toggled layers. */
    EXPECT(a->force_render == 1, "hidden normal layer force-rendered (+0x0c)");
    EXPECT(b->force_render == 1, "shown gold layer force-rendered (+0x0c)");
    EXPECT(rect_eq(&a->invalid, 0, 0, LBL[2].w, LBL[2].h),
           "normal layer invalidated to full rect");
    EXPECT(rect_eq(&b->invalid, 0, 0, LBL[2].w, LBL[2].h),
           "gold layer invalidated to full rect");

    /* no other item is selected. */
    for (int i = 0; i < MENU_SCENE_ITEMS; i++)
        if (i != 2)
            EXPECT(menu_scene_flags(i) == 0, "item %d not selected", i);
}

/* ── re-select moves the highlight, restoring the previous item ── */

static void test_reselect_restores_old(void)
{
    menu_scene_init();
    menu_scene_set_selected(2);
    menu_scene_set_selected(5);

    EXPECT(menu_scene_selected() == 5, "selection moved to 5");

    /* old item 2 restored: normal back on, gold off, bit cleared. */
    EXPECT(menu_scene_layer(2, 0)->visible == 1, "old item 2 normal restored");
    EXPECT(menu_scene_layer(2, 1)->visible == 0, "old item 2 gold hidden");
    EXPECT(menu_scene_flags(2) == 0, "old item 2 selection bit cleared");

    /* new item 5 highlighted. */
    EXPECT(menu_scene_layer(5, 0)->visible == 0, "new item 5 normal hidden");
    EXPECT(menu_scene_layer(5, 1)->visible == 1, "new item 5 gold shown");
    EXPECT(menu_scene_flags(5) == MENU_SEL_SELECTED, "new item 5 selected");
}

/* ── deselect (hover-leave, n = -1) restores with nothing selected ── */

static void test_deselect(void)
{
    menu_scene_init();
    menu_scene_set_selected(4);
    menu_scene_set_selected(-1);

    EXPECT(menu_scene_selected() == -1, "hover-leave clears selection");
    EXPECT(menu_scene_layer(4, 0)->visible == 1, "item 4 normal restored on leave");
    EXPECT(menu_scene_layer(4, 1)->visible == 0, "item 4 gold hidden on leave");
    EXPECT(menu_scene_flags(4) == 0, "item 4 bit cleared on leave");

    /* out-of-range index is treated as deselect. */
    menu_scene_set_selected(3);
    menu_scene_set_selected(42);
    EXPECT(menu_scene_selected() == -1, "out-of-range select → deselect");
    EXPECT(menu_scene_layer(3, 1)->visible == 0, "item 3 gold hidden after oob");
}

/* ── re-selecting the current item is a no-op ── */

static void test_noop_reselect(void)
{
    menu_scene_init();
    menu_scene_set_selected(6);
    view_t *b = menu_scene_layer(6, 1);
    b->force_render = 0;                 /* clear so we can detect a re-toggle */

    menu_scene_set_selected(6);          /* same → no work */
    EXPECT(menu_scene_selected() == 6, "re-select keeps selection");
    EXPECT(b->force_render == 0,
           "re-selecting the same item does not re-toggle (no force raised)");
}

/* ── the walk renders exactly the visible/forced layers ── */

static void test_render_resting(void)
{
    menu_scene_init();
    menu_scene_set_blit(rec_blit);
    memset(&g_rec, 0, sizeof g_rec);

    menu_scene_render();

    /* resting menu: all 8 normal layers blit, no gold. */
    EXPECT(g_rec.n == 8, "resting scene blits 8 layers (got %d)", g_rec.n);
    for (int i = 0; i < MENU_SCENE_ITEMS; i++) {
        EXPECT(rec_find(i, 0) >= 0, "item %d normal layer blits at rest", i);
        EXPECT(rec_find(i, 1) < 0,  "item %d gold layer does NOT blit at rest", i);
    }
    /* the root container itself does not blit. */
    int idx0 = rec_find(0, 0);
    EXPECT(idx0 >= 0 && rect_eq(&g_rec.rect[idx0],
            LBL[0].dx, LBL[0].dy, LBL[0].dx + LBL[0].w, LBL[0].dy + LBL[0].h),
           "item 0 normal blits at its label rect");

    menu_scene_set_blit(NULL);
}

static void test_render_after_select(void)
{
    menu_scene_init();
    menu_scene_set_blit(rec_blit);
    menu_scene_set_selected(3);
    memset(&g_rec, 0, sizeof g_rec);

    menu_scene_render();

    /* item 3: gold shown (visible) + normal force-rendered (sticky +0x0c) →
     * both walked. The other 7 items: normal only. Total = 9. */
    EXPECT(g_rec.n == 9, "post-select scene blits 9 layers (got %d)", g_rec.n);
    EXPECT(rec_find(3, 1) >= 0, "selected item 3 gold layer blits");
    EXPECT(rec_find(3, 0) >= 0,
           "selected item 3 normal layer still blits (sticky force-render)");
    for (int i = 0; i < MENU_SCENE_ITEMS; i++) {
        if (i == 3) continue;
        EXPECT(rec_find(i, 0) >= 0, "non-selected item %d normal blits", i);
        EXPECT(rec_find(i, 1) < 0,  "non-selected item %d gold does not blit", i);
    }

    /* the gold layer paints at the item's label rect. */
    int gi = rec_find(3, 1);
    EXPECT(gi >= 0 && rect_eq(&g_rec.rect[gi],
            LBL[3].dx, LBL[3].dy, LBL[3].dx + LBL[3].w, LBL[3].dy + LBL[3].h),
           "item 3 gold blits at its label rect {%d,%d,%d,%d}",
           LBL[3].dx, LBL[3].dy, LBL[3].dx + LBL[3].w, LBL[3].dy + LBL[3].h);

    /* Inc-4: a freshly-selected item snaps to full gold (instant-on). */
    EXPECT(rec_alpha(3, 1) == 255, "selected gold blits at full alpha (got %d)",
           rec_alpha(3, 1));
    EXPECT(menu_scene_gold_alpha(3) == 255, "selected item gold_alpha == 255");

    menu_scene_set_blit(NULL);
}

/* ── Inc-4: the autonomous leave fade ── */

static void test_fade_out(void)
{
    menu_scene_init();
    menu_scene_set_blit(rec_blit);

    /* hover item 2 → full gold. */
    menu_scene_set_selected(2);
    memset(&g_rec, 0, sizeof g_rec);
    menu_scene_render();
    EXPECT(rec_alpha(2, 1) == 255, "hovered item 2 at full gold (got %d)",
           rec_alpha(2, 1));

    /* leave (nothing hovered) → gold ramps down by MENU_FADE_OUT_STEP/frame,
     * but the layer keeps blitting (sticky force-render, quirk #28). */
    menu_scene_set_selected(-1);
    int prev = 255;
    int reached_zero_at = -1;
    for (int f = 0; f < 40; f++) {
        memset(&g_rec, 0, sizeof g_rec);
        menu_scene_render();
        int a = rec_alpha(2, 1);
        EXPECT(a >= 0, "fading gold layer still walked at frame %d (got %d)", f, a);
        EXPECT(a <= prev, "gold alpha is monotonically non-increasing "
               "(frame %d: %d after %d)", f, a, prev);
        if (a == 0 && reached_zero_at < 0) reached_zero_at = f;
        prev = a;
    }

    /* the linear 255/11 ramp lands the fade at 0 in ~23 frames. */
    EXPECT(reached_zero_at >= 0, "gold fully faded out within 40 frames");
    EXPECT(reached_zero_at >= 20 && reached_zero_at <= 24,
           "fade-out completes in ~23 frames (got %d)", reached_zero_at);
    EXPECT(menu_scene_gold_alpha(2) == 0, "item 2 gold_alpha == 0 after fade");

    /* re-hovering mid/after-fade snaps back to full gold. */
    menu_scene_set_selected(2);
    EXPECT(menu_scene_gold_alpha(2) == 255, "re-hover snaps gold back to 255");

    menu_scene_set_blit(NULL);
}

int main(void)
{
    test_initial_state();
    test_select_swap();
    test_reselect_restores_old();
    test_deselect();
    test_noop_reselect();
    test_render_resting();
    test_render_after_select();
    test_fade_out();

    if (failures) {
        fprintf(stderr, "menu_scene: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("menu_scene: %d/%d checks passed\n", total, total);
    return 0;
}
