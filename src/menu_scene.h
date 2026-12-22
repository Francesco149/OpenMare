/*
 * menu_scene.h — faithful port of the main-menu scene's per-item view model
 * (Inc-3 of docs/plans/cview-object-model.md).
 *
 * Retail's title→main-menu driver FUN_0043d030 (findings/main-menu-scene-
 * state.md) holds **8 menu items**, each owning **two base-CView layers**:
 *   - layer A @ item+0x1c14 = the NORMAL-text sprite,
 *   - layer B @ item+0x2354 = the GOLD/highlight sprite.
 * Exactly one item is "selected" (the hovered one); selecting an item shows
 * its gold layer and hides its normal layer, and restores the previously-
 * selected item (gold off / normal on). The show/hide is the CView visible-
 * flag setter `vtable+0xcc` (view_base_set_visible, src/view.c), which on a
 * change raises the dirty-rect invalidate (+0xd4) + the force-render flag
 * (+0x0c) the Inc-2 walk consumes. A per-item state byte (retail +0x204)
 * carries the selection bit (0x80) + the activated bit (0x02).
 *
 * The A/B roles and the exact set_visible(0/1) arguments are byte-verified
 * from r2 disassembly of FUN_0043d030's selection swap (the steady-state
 * hover block @ 0x43d141..0x43d191): for the newly-selected item
 * A.set_visible(0)/B.set_visible(1) (gold on); for the old item
 * B.set_visible(0)/A.set_visible(1) (gold off). See the finding.
 *
 * This module ports the **scene's view model + the selection swap + the
 * per-frame walk** on top of src/view.c. It deliberately does NOT pull in
 * the screen-transition / activation machinery (the +0x1c4 target-screen
 * dispatch, FUN_004caad0 …) — that is the click path, a later increment;
 * menu.c's menu_on_click still owns Exit. The terminal pixel raster is
 * injected (menu_scene_set_blit) so the model is host-unit-tested now and
 * the SGL atlas blit drops in at the frame-loop wiring step (Phase B), the
 * same split view.c uses for its raster sink.
 *
 * Behavioral, not byte-identical (docs/archive/PLAN.md §3): named per-item fields with the
 * retail byte-offset noted in a comment, not a layout-exact struct.
 */
#ifndef OPENMARE_MENU_SCENE_H
#define OPENMARE_MENU_SCENE_H

#include "view.h"

#define MENU_SCENE_ITEMS 8

/* Per-item selection-state bits (retail +0x204[i]). */
#define MENU_SEL_SELECTED  0x80   /* this item is the hovered/selected one */
#define MENU_SEL_ACTIVATED 0x02   /* item confirmed/clicked (click path) */

/*
 * Build the 8-item scene: two base-CView layers per item (normal A + gold B)
 * held as the children of a root container view. Initial state mirrors the
 * resting main menu: every normal layer visible, every gold layer hidden,
 * nothing selected (selected index = -1). Idempotent — safe to call again.
 */
void menu_scene_init(void);

/*
 * Apply a hover/selection change to item `n` (0..7, or -1 = none hovered).
 * Mirrors FUN_0043d030's selected-index swap:
 *   - old (currently-selected) item, if any: gold→hide, normal→show, clear
 *     its 0x80 bit;
 *   - new item, if any: normal→hide, gold→show, set its 0x80 bit.
 * Each hide/show is a view_base_set_visible() call, so the dirty-rect
 * invalidate + force-render are raised exactly where retail raises them.
 * No-op when `n` already equals the current selection.
 */
void menu_scene_set_selected(int n);

/* Current selected item index, or -1 if none. */
int menu_scene_selected(void);

/* The retail +0x204[i] selection-state byte for item i (MENU_SEL_* bits). */
unsigned char menu_scene_flags(int i);

/*
 * Per-frame: walk the scene's view list (view_render_children on the root) —
 * renders every layer whose visible flag (or force-render) is set, in item
 * order, driving each through the injected blit. Call once per frame, after
 * the background blit and inside the engine's Begin3D/Finish3D bracket.
 */
void menu_scene_render(void);

/*
 * Injected terminal blit: called once per walked layer, with the item index
 * (0..7), `is_gold` (1 = gold B layer, 0 = normal A), the layer's current
 * `alpha` (0..255 — 255 for the always-opaque normal layer; the gold layer's
 * fade level otherwise), and the layer's computed screen rect. NULL (the
 * default) = no raster (host-test / headless). main.c wires this to the SGL
 * gold-atlas blit (which honours `alpha` via sgl_SetConstantColor and skips
 * `alpha <= 0`); the normal layer is a no-op there (text baked into the BG JPG).
 */
typedef void (*menu_scene_blit_fn)(int item, int is_gold, int alpha,
                                   const RECT *rect);
void menu_scene_set_blit(menu_scene_blit_fn fn);

/*
 * Inc-4 — the gold fade.  Selecting an item snaps its gold layer to full
 * (alpha 255, matching retail's instant-on, M1 capture); de-selecting kicks a
 * per-frame linear fade-OUT instead of an instant hide.  `set_visible(gold,0)`
 * leaves the layer walked via the sticky force-render latch (engine-quirk #28),
 * and menu_scene_render() steps the alpha down by MENU_FADE_OUT_STEP each call
 * until it reaches 0 (the blit skips alpha<=0 — "walked but draws nothing",
 * the same harmless steady state #28 describes).
 *
 * The exact retail curve is NOT recoverable from Patrician3.exe: the menu's
 * whole per-frame render (incl. the gold fade) runs through ddraw_Dll.dll's
 * internal C2DAnimation path, which never calls the named SGL exports per
 * frame (measured 2026-06-02 — findings/main-menu-scene-state.md §"Inc-4 RE").
 * So this linear ramp is the faithful *achievable* approximation for our
 * explicit-draw drop-in (255/23 ≈ retail's measured ~23-frame / ~460 ms leave
 * decay); a byte-exact curve is an openmare-sgl DLL task, not an EXE port one.
 */
#define MENU_FADE_OUT_STEP 11   /* 255/11 ≈ 23 render frames */

/* Current gold-layer alpha (0..255) for item i — 255 while selected, ramping
 * down after de-select, 0 once fully faded.  Out-of-range i → 0. */
int menu_scene_gold_alpha(int i);

/*
 * The underlying layer view for (item, is_gold) — exposed for the frame-loop
 * wiring and the host tests. Returns NULL for an out-of-range item.
 */
view_t *menu_scene_layer(int item, int is_gold);

#endif /* OPENMARE_MENU_SCENE_H */
