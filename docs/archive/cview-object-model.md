# Plan: faithful CView object-model port (menu render parity)

> 🔻 **SCOPE CORRECTION 2026-05-29 (pm) — gap #3 (cursor shadow) is NOT part
> of this plan.** Inc-0 RE (below) established the cursor model and falsified
> the premise that the shadow needs an object-model port:
> - The two "cursor objects" at CMainFrame `+0x20`/`+0xf8` are the
>   **CScreenList C2DAnimation scenes** (scene[0] = mouse cursor, scene[1] =
>   text cursor; `+0x1e8` = scene-pointer table, `+0x214` = active index) —
>   already mapped in `findings/winmain-and-bootstrap.md`. The init
>   (`ui_screen_list_load_cursors@0x4b8940`) builds 2 inline scenes; the per-frame draw is
>   `vtable[0x27]`=`anim2d_draw@0x4ad540`→`anim2d_draw_frame@0x4ad680`, a single-blit-per-channel
>   loop with **no second shadow pass**.
> - The cursor **shadow is baked into `feder0003.tga`'s alpha** (40×40 RGBA;
>   user-confirmed visually). `+0x228` is the views' **render-enable flag**,
>   not a "shadow layer" — the original premise was wrong.
> - So the port already draws the cursor through the right call. It renders
>   **blown-out (opaque white silhouette)** purely because the drop-in's SGL
>   **secondary surface is 16-bpp** (banding-proven), where no `+0x37` blend
>   composites a 32-bit RGBA texture — see engine-quirk #22 CORRECTION. That
>   is the windowed-mode / wrapper bpp problem, tracked separately, **not**
>   the CView object model.
>
> **What remains for THIS plan:** gaps #1 (gold snap) + #2 (un-hover fade),
> the view-list + selected-index dispatch (Inc-2/Inc-3). Inc-1 below
> (cursor) is **retired** — superseded by the 32-bpp-secondary work.

> Decision 2026-05-29 (user): port retail's CView scene-graph + cursor-object
> model rather than tune menu.c's inline approximation. Rationale: the gold-
> snap / un-hover-fade / cursor-shadow gaps share **one** root cause (the port
> draws flat; retail dispatches through a view hierarchy), and the object model
> is shared by **every** later screen (Single Game / Load / Options / Credits),
> so it's the foundation, not a one-off.
>
> Grounded in `docs/findings/menu-render-callgraph.md` (call-graph-verified) +
> the retail decompiles cited below. Verify each increment by re-running the
> Phase-1 call-trace diff (a correct port moves a retail-only row → overlap)
> AND a live eyeball vs retail (per `feedback_validate_subjectively`).

## The object model (from the decompile)

Central per-frame object = the scene/state singleton (`in_ECX` of
`main_loop_body@0x4b8a40`; related to `g_ui_new_game@0x6d1c7c`). Relevant layout:

| offset | meaning (main_loop_body `main_loop_body@0x4b8a40`) |
|---|---|
| `+0x08` | head of a singly-linked **view list**: node = `{next, ?, view*}` |
| `+0x10` | active-view count (`>0` gates the per-frame view dispatch) |
| `+0x0c` | active document/view holder (`*(+0xc)+8` = current view*) |
| `+0x1e8[idx]` | **cursor-object array** (vtable objects) |
| `+0x1f0[idx*0xc]` | cursor hotspot offset (subtracted from mouse pos) |
| `+0x208/+0x20c` | last-drawn cursor x/y (move detection vs `g_mouse_x@0x6dab50/48`) |
| `+0x214` | active cursor index |
| `+0x228` (byte) | "draw extra cursor layer" flag (drives `vtable+0x130/+0x134` + `sgl_finish_3d@0x4bb440`) |
| `+0x229` (byte) | "suppress DispatchMessage" flag |

View object vtable slots seen per frame (in `main_loop_body@0x4b8a40` + `ui_screen_draw_children@0x4b57c0`):
`+0x60` (set clip/region), `+0x98`(arg 0xffffffff), `+0x9c`(cursor draw at
pos), `+0xa0`(cursor blit at &pos), `+0xc8`/200(should-render? → char),
`+0xd4`(**invalidate self → `+0xd8` dirty-rect, NOT a gold draw — quirk #27**),
`+0xdc`, `+0xf4`, `+0xf8`, `+0x130`, `+0x134`. Full slot→VA table in
`findings/menu-render-callgraph.md` §"CView object model — Inc-0 RE foundation".

Per-view render `ui_screen_draw_children@0x4b57c0` (244 B) is a **recursive scene-graph walk**:
child array `in_ECX[0x25]`, count `[0x30]`, 0x10 stride; selected index
`[0x35]`; recurse via `ui_view_draw_into_buffers@0x4b96c0`. Node whose index == `[0x35]` gets
`vtable+0xd4` (gold). Other view types exist (e.g. `anim2d_draw_frame@0x4ad680` = a
grid/table panel with cell-border line draws) — port per-type as reached.

## Increment plan (each independently verifiable)

**Inc 0 — RE foundation (this is the gate). ✅ DONE 2026-06-02 (pm4).**
Done: (a) cursor-object class = `C2DAnimation` (vtable `0x006702f0`, ctor
`anim2d_ctor@0x4acdd0`), embedded inline at scene `+0x20`/`+0xf8`; (b) **view base
vtable `0x0066ccf8` fully enumerated** (byte-verified slot→VA table) + the
view object data layout; (c) construction = `CWinApp::InitInstance`
(`app_init_instance@0x463240`) → `ui_screen_list_load_cursors@0x4b8940` builds the cursor array; the interactive
`+0x8` menu view-list is stood up by the title→menu state **`ui_menu_tick_items@0x43d030`**
(NOT at title-init — the title `+0x8` view is the inert static `0x6cc434`).
Full writeup: `findings/menu-render-callgraph.md` §"CView object model —
Inc-0 RE foundation". **Key correction (quirk #27):** the dispatched
`vtable+0xd4` on the selected node is **dirty-rect invalidation**
(`0x4b1b10`→`0x4b1ad0`, MFC `InvalidateRect`-up-the-parent), not a gold
rasterizer — there is no per-frame alpha-ramp method to port; the gold pixels
emerge from the dirty node's `+0xa0` re-blit through the internal
`ddraw_Dll.dll` path.

**Inc 1 — cursor object + shadow (self-contained, fixes gap #3).**
Port the cursor-object array (`+0x1e8`) + the per-frame erase-old/draw-new
(`vtable+0xa0`) + active-cursor draw (`vtable+0x9c`) + the `+0x228` extra
layer = the **shadow**. Replaces menu.c's flat feather cursor. Smallest
faithful slice; verify cursor shadow appears + tracks 1:1.

**Inc 2 — view-list + base view dispatch. ✅ DONE 2026-06-02 (pm5).**
Landed in `src/view.{c,h}` (host-tested, `tests/test_view.c`, 30 checks).
Ported, all byte-verified against `vendor/original/Patrician3.exe` with r2:
- the **view base class** data layout + vtable (`view_base_vtable`);
- the **4 dirty-rect methods** — `+0xd4` invalidate-self (`0x4b1b10`),
  `+0xd8` invalidate-rect (`0x4b1ad0`, copy→`+0x4c` then tail-chain the
  SAME rect up the `+0x5c` parent), `+0xe0` set-dirty (`0x4b1b50`:
  clear flag; NULL→`SetRectEmpty`; else **DeflateRect** `0x6592c2`
  [`l+=,t+=,r-=,b-=`] + empty-on-negative-edge), `+0xc8` should-render
  (`0x4b2200` = `+0x48` flag);
- dims/clip accessors (`+0x40/+0x44/+0x48/+0x60`) + post-draw (`+0xdc`);
- the **walk** `view_render_children` (`ui_screen_draw_children@0x4b57c0`) +
  `view_render_node` (`ui_view_draw_into_buffers@0x4b96c0`): render gate = `should_render` **OR**
  the `+0x0c` force flag (`ui_view_get_force_draw@0x4b2220`, newly RE'd); the **selected**
  child gets `invalidate()`'d (the quirk-#27 gold trigger); children
  positioned at `parent_origin + node delta`.

**Deferred (needs a live ddraw trace, not more static RE):** the terminal
pixel raster `ui_view_add_clip@0x4b1980 → sgl_add_clip_rect_r@0x4bb140` (indirect jump into the SGL
renderer) is abstracted behind a **raster sink** (NULL default — production
behaviour unchanged, no callers yet). The exact screen-space rect math in
`view_base_blit` matches the decompile but its pos/origin accumulation
awaits the trace. Also not yet done: building the actual `+0x8` view list
at the scene singleton and calling `view_render_children` from the
per-frame loop (`main_loop_body@0x4b8a40`) — that wiring is part of Inc-3 (the menu
view node has to exist before the list has anything in it).

**Inc 3 — menu view + selected-index gold (fixes gaps #1, #2).**
**RE DONE 2026-06-02 (pm5)** — `findings/main-menu-scene-state.md`. The
menu model is now fully located (no longer "owns the node class" guesswork):
- The scene object (`ui_menu_tick_items@0x43d030`) holds **8 items** in per-item parallel
  arrays; **`+0x204[i]` is the selection bitfield** (bit 0x80 = selected;
  bit 0x02 = activated). Selected-index writer = the `&= 0x7f` / `|= 0x80`
  swap. Each item owns **two `CView` sub-objects** (A `+0x1c14`, B `+0x2354`,
  stride `0xe8`) = the normal/gold text layers.
- **The gold is a discrete visibility toggle, not a `+0xd4` state machine.**
  `+0xcc` = `ui_view_set_visible@0x4b21a0` sets the view's `+0x48` visible flag and, on
  change, calls `+0xd4` (invalidate) **and** sets `+0x0c` (force-render) —
  i.e. `+0xcc` is the single writer that drives the exact Inc-2 hooks. Show
  gold layer / hide normal layer = the swap.
- **Open question RESOLVED: the fade is CPU-side, in the view's own anim
  draw — no ddraw trace needed.** `+0xcc(0)` (hide) kicks a fade-*out* via
  the teardown `+0xa8` (`0x4b2360` → `+0x2c(1|3)` anim-mode), and the view
  base draw `+0x9c` (`0x42f280`) steps the anim channel by `g_now_ms@0x6dccf0`,
  gated once-per-interval by `0x4c78b0` (`g_total_ms@0x6dccf8`) — the ~23-frame
  ramp. **Inc-4 target**, not a ddraw dependency.

**Inc-3 PORT — Phase A (scene model). ✅ DONE 2026-06-02 (pm7).**
Landed `src/menu_scene.{c,h}` on top of Inc-2's `src/view.c`: the 8 items ×
two base-`CView` layers (A `+0x1c14` = normal, B `+0x2354` = gold — roles +
exact `set_visible(0/1)` args **byte-verified statically** from
`ui_menu_tick_items@0x43d030` `0x43d141`–`0x43d191`, no Frida hook needed), the selection
swap `menu_scene_set_selected` (the four `set_visible` calls in retail's
new-then-old order + the `+0x204` bit-`0x80` swap), and the per-frame walk
`menu_scene_render` → `view_render_children`. Host-tested
(`tests/test_menu_scene.c`, 102 checks, ASan/UBSan clean); both the mingw
production build and the host suite are green. Surfaced **engine-quirk #28**
(the sticky force-render flag `+0x0c`). Finding updated:
`findings/main-menu-scene-state.md` §"RESOLVED … A/B layer roles".

**Inc-3 PORT — Phase B (live wiring + eyeball). NEXT — needs a user-present
visual session.** Inject the SGL gold-atlas blit into `menu_scene_set_blit`
(gold layer → `sgl_DrawBitmapRect(ATLAS[i])`, the proven M1 path; normal
layer = no-op since its text is baked into `Hauptmenu.jpg`), call
`menu_scene_set_selected(menu_hit_test(...))` + `menu_scene_render()` from
`main.c`'s frame loop in place of `menu_draw()`, and live-verify
(call-trace diff: ported VAs move retail-only → overlap; windowed eyeball of
the gold snap). Phase B replaces `menu.c`'s inline gold *snap*; the *fade-out*
stays approximated until Inc-4. Caveat: with `anim_on_hide == NULL` the gold
snaps off (no fade) — Phase B should keep `menu.c`'s fade for the hide
direction or land alongside Inc-4 so the ~23-frame ramp isn't regressed.

**Inc 4 — generalize.**
Port additional view types (grid/table `anim2d_draw_frame@0x4ad680`, etc.) as later
screens reach them. The object model now carries forward.

## Verification loop (every increment)

1. Re-diff: `call_trace_diff.py --retail runs/ct-retail-hover2/... --port
   <fresh port trace> --retail-frame 415 --port-frame N`. Expect the
   increment's target VA(s) to move retail-only → overlap (add a
   `CALL_TRACE_ENTER` at each ported fn).
2. Live eyeball vs retail (hidden+turbo headless grab, then a windowed live
   check for gold-snap/fade/shadow) — internal overlap is necessary, not
   sufficient (memory `feedback_validate_subjectively`).
