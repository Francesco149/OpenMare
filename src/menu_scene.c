/*
 * menu_scene.c — see menu_scene.h.
 *
 * Inc-3 of docs/plans/cview-object-model.md: the main-menu scene's per-item
 * two-layer (normal/gold) view model + the selection swap + the per-frame
 * walk, ported from FUN_0043d030 (findings/main-menu-scene-state.md) on top
 * of the Inc-2 CView base (src/view.c).
 *
 * Byte-verified facts (r2 on vendor/original/Patrician3.exe):
 *   - layer A @ item+0x1c14 = normal text, layer B @ item+0x2354 = gold;
 *   - the hover swap (FUN_0043d030 @ 0x43d141..0x43d191) is
 *       new: A.set_visible(0), B.set_visible(1)   // gold on
 *       old: B.set_visible(0), A.set_visible(1)   // gold off
 *     plus the +0x204 bitfield swap  sel[old] &= 0x7f; sel[new] |= 0x80.
 */
#include "menu_scene.h"

#include <string.h>

/*
 * Per-item label geometry in the 800x600 logical screen space: the rect the
 * normal/gold text occupies. Mirrors menu.c's ATLAS (dx, dy, w, h) — the
 * gold-overlay atlas layout captured from retail's DrawBitmapRect trace
 * (findings/main-menu.md §"Gold-label atlas layout"). Kept here as the view
 * geometry so the dirty-rect math runs on real rects; Phase B (frame-loop
 * wiring) reconciles the single source with menu.c when menu.c is retired.
 */
typedef struct { int dx, dy, w, h; } label_rect_t;
static const label_rect_t LABEL[MENU_SCENE_ITEMS] = {
    /* 0 Tutorial    */ { 235, 185, 157, 55 },
    /* 1 Campaign    */ { 208, 211, 191, 68 },
    /* 2 Single Game */ { 180, 239, 246, 88 },
    /* 3 Multiplayer */ { 148, 268, 235, 87 },
    /* 4 Load Game   */ { 115, 300, 238, 94 },
    /* 5 Options     */ {  80, 334, 169, 77 },
    /* 6 Credits     */ {  41, 372, 165, 81 },
    /* 7 Exit        */ {   0, 412, 112, 68 },
};

/* One menu item = two base-CView layers + the +0x204 state byte. */
typedef struct {
    view_t        normal;     /* layer A (item+0x1c14) — normal text */
    view_t        gold;       /* layer B (item+0x2354) — gold highlight */
    unsigned char flags;      /* item+0x204: MENU_SEL_* bits */
    int           gold_alpha; /* Inc-4 fade level (0..255); 255 = full gold */
} menu_item_t;

static menu_item_t        g_items[MENU_SCENE_ITEMS];
static view_node_t        g_nodes[MENU_SCENE_ITEMS * 2];   /* root child array (+0x94) */
static view_t             g_root;                          /* container view */
static int                g_selected = -1;                 /* retail +0x4cb0 */
static menu_scene_blit_fn g_blit      = NULL;
static int                g_inited     = 0;

/* Init one layer view: extent = label size, origin {0,0} (its screen offset
 * is carried by the child node delta), given initial visibility. */
static void init_layer(view_t *v, int w, int h, int visible)
{
    memset(v, 0, sizeof *v);
    v->vtable   = &view_base_vtable;
    v->extent_w = w;
    v->extent_h = h;
    v->visible  = (uint8_t)(visible != 0);
}

/*
 * The view raster sink (view.c calls this for every layer the walk blits).
 * Maps the view back to its (item, is_gold) and forwards to the injected
 * blit. The root container draws nothing (the background is blitted
 * separately, before the walk).
 */
static void scene_raster(view_t *self, const int32_t pos[3], const RECT *rect)
{
    (void)pos;
    if (g_blit == NULL || self == &g_root)
        return;
    for (int i = 0; i < MENU_SCENE_ITEMS; i++) {
        /* normal layer is always opaque (alpha 255); gold layer carries the
         * fade level so the SGL blit modulates it via SetConstantColor. */
        if (self == &g_items[i].normal) { g_blit(i, 0, 255, rect); return; }
        if (self == &g_items[i].gold)   { g_blit(i, 1, g_items[i].gold_alpha, rect); return; }
    }
}

void menu_scene_init(void)
{
    memset(g_items, 0, sizeof g_items);
    memset(g_nodes, 0, sizeof g_nodes);

    /* Root container: covers the full logical screen, no own pixels. */
    init_layer(&g_root, 800, 600, 1);
    g_root.children    = g_nodes;
    g_root.child_count = MENU_SCENE_ITEMS * 2;
    /* The gold is driven by the per-layer visible flag (the set_visible
     * swap), not by the walk's selected-child invalidate — so the root's
     * selected index stays -1 (no walk-driven invalidate; set_visible
     * already dirties the toggled layer). */
    g_root.selected    = -1;

    for (int i = 0; i < MENU_SCENE_ITEMS; i++) {
        const label_rect_t *r = &LABEL[i];
        /* resting menu: normal visible, gold hidden */
        init_layer(&g_items[i].normal, r->w, r->h, 1);
        init_layer(&g_items[i].gold,   r->w, r->h, 0);
        g_items[i].normal.parent = &g_root;
        g_items[i].gold.parent   = &g_root;
        g_items[i].flags         = 0;

        /* two child slots per item: normal then gold, both at the label
         * position (only one is visible at a time, so draw order between an
         * item's two layers is immaterial). */
        g_nodes[i * 2 + 0].view = &g_items[i].normal;
        g_nodes[i * 2 + 0].dx   = r->dx;
        g_nodes[i * 2 + 0].dy   = r->dy;
        g_nodes[i * 2 + 1].view = &g_items[i].gold;
        g_nodes[i * 2 + 1].dx   = r->dx;
        g_nodes[i * 2 + 1].dy   = r->dy;
    }

    g_selected = -1;
    view_set_raster_sink(scene_raster);
    g_inited = 1;
}

void menu_scene_set_selected(int n)
{
    if (!g_inited)
        menu_scene_init();
    if (n < -1 || n >= MENU_SCENE_ITEMS)
        n = -1;
    if (n == g_selected)
        return;

    int o = g_selected;

    /* New item first, matching retail's order (0x43d141 → 0x43d191). */
    if (n >= 0) {
        view_t *a = &g_items[n].normal, *b = &g_items[n].gold;
        a->vtable->set_visible(a, 0);          /* hide normal  (A push 0) */
        b->vtable->set_visible(b, 1);          /* show gold    (B push 1) */
        g_items[n].flags |= MENU_SEL_SELECTED; /* sel[new] |= 0x80 */
        g_items[n].gold_alpha = 255;           /* Inc-4: instant-on (retail) */
    }
    /* Old item: restore normal, kick the gold fade-out. set_visible(gold,0)
     * clears its visible flag but raises the sticky force-render latch
     * (quirk #28), so the walk keeps blitting it while menu_scene_render()
     * ramps gold_alpha down — the autonomous leave fade, no further input. */
    if (o >= 0) {
        view_t *a = &g_items[o].normal, *b = &g_items[o].gold;
        b->vtable->set_visible(b, 0);          /* hide gold    (B push 0) */
        a->vtable->set_visible(a, 1);          /* show normal  (A push 1) */
        g_items[o].flags &= (unsigned char)~MENU_SEL_SELECTED; /* &= 0x7f */
        /* gold_alpha[o] left at its current level → fades over the next frames */
    }

    g_selected = n;
}

int menu_scene_selected(void)
{
    return g_selected;
}

unsigned char menu_scene_flags(int i)
{
    if (i < 0 || i >= MENU_SCENE_ITEMS)
        return 0;
    return g_items[i].flags;
}

view_t *menu_scene_layer(int item, int is_gold)
{
    if (item < 0 || item >= MENU_SCENE_ITEMS)
        return NULL;
    return is_gold ? &g_items[item].gold : &g_items[item].normal;
}

void menu_scene_set_blit(menu_scene_blit_fn fn)
{
    g_blit = fn;
}

int menu_scene_gold_alpha(int i)
{
    if (i < 0 || i >= MENU_SCENE_ITEMS)
        return 0;
    return g_items[i].gold_alpha;
}

void menu_scene_render(void)
{
    if (!g_inited)
        menu_scene_init();

    /* Inc-4: step the gold fade before the walk. The selected item holds full
     * gold; every other item with residual gold ramps down by the linear step
     * (the autonomous ~23-frame leave decay). At 0 the layer is still walked
     * (force-render latch, quirk #28) but the blit skips it (alpha<=0). */
    for (int i = 0; i < MENU_SCENE_ITEMS; i++) {
        if (i == g_selected) {
            g_items[i].gold_alpha = 255;
        } else if (g_items[i].gold_alpha > 0) {
            g_items[i].gold_alpha -= MENU_FADE_OUT_STEP;
            if (g_items[i].gold_alpha < 0)
                g_items[i].gold_alpha = 0;
        }
    }

    /* (re)assert our raster sink in case another walker swapped it. */
    view_set_raster_sink(scene_raster);
    view_render_children(&g_root);
}
