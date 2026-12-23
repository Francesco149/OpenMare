# Main-menu scene state — `ui_menu_tick_items@0x43d030` (the hover/transition driver)

> ## ⛔ CORRECTION 2026-06-02 (pm11) — `ui_menu_tick_items@0x43d030` is NOT the main-menu driver
>
> **This doc's central attribution is wrong, proven by call-trace.** `ui_menu_tick_items@0x43d030`
> was Frida-hooked (`--call-trace`, hook confirmed armed `1/1`) across three menu
> scenarios and fired **zero** times in all of them:
> 1. **Resting main menu, no input — ~71 800 engine frames:** 0 calls.
> 2. **Full hover sweep of all 8 items + Exit click** (`mainmenu_hover_exit.jsonl`,
>    process cleanly terminated at frame 1607): 0 calls.
> 3. **Full new-game playthrough** `MAIN_MENU@1 → SUBSCREEN@216 → INGAME@339`
>    (`new_game.jsonl`, anchors confirm every transition fired): 0 calls.
>
> So `0x43d030` does not run at the menu — not at rest, not on hover, not on any
> item's click, not through the menu→subscreen→ingame transition. It is the
> **in-game convoy/screen-tab handler** (`main-menu.md` §"Correction" was right;
> the `+0x1c4`/`+0x5664`/`+0x204` offsets below describe the *in-game* convoy-tab
> object, **not** the menu). The byte-level A/B `set_visible` swap decoded below is
> *real code in `0x43d030`* — it is a generic "selectable list with normal+gold
> layers" driver — but it serves the in-game convoy tabs. The menu uses the **same
> normal/gold two-layer pattern**, which is exactly why the behavioural match
> fooled the pm5 attribution.
>
> **The real menu click dispatcher is now positively identified** (pm11):
> `OnLButtonDown 0x4c0c20` → `ui_screen_list_on_left_down@0x4b9320` → the active screen's input
> sub-object `vtable[0x13c]` = **`ui_screen_on_left_down@0x4b5d60`**; the menu's sub-object is the
> **static object at `0x6cc434`** (vtable `0x66ccf8`). Full chain + the object
> model that explains the no-immediate "`0x6cc***` globals" are in
> [main-menu.md](main-menu.md) §"Click dispatch — the real chain (pm11)".
>
> **The Inc-3 port (`src/menu_scene.c`) is unaffected:** it reimplements the
> *behaviour* (8 items, select→gold swap, fade) as an explicit-draw model and
> never called `0x43d030`. The behaviour it copies is correct; only this doc's
> claim about *which engine function inspired it* was wrong. Read everything
> below as a decode of the **in-game convoy-tab** driver, kept for that subsystem.

> **Binary:** `Patrician3.exe` (ImageBase 0x00400000).
> **2026-06-02 (pm5), Inc-3 RE** of `docs/plans/cview-object-model.md`.
> Read-only decompile + r2 byte-level work against
> `vendor/original/Patrician3.exe`. No code. Resolves the long-open
> "gold-fade source" question (plan Inc-3 / quirk #27) and locates the
> menu's per-item state model + the highlight setter.

`ui_menu_tick_items@0x43d030`, 4029 B) is the **per-frame state/animation driver
for the title→main-menu scene** (`this` = the menu scene object, a.k.a.
`g_ui_new_game@0x6d1c7c`-related singleton; called from the scene dispatch). It does
**not** hit-test the mouse — it *reacts* to the per-item selection flags
(set elsewhere, by the WndProc `OnMouseMove` path, quirk #26) and drives
the highlight show/hide + the screen transitions. This is the missing
"reaction" half of the menu; the "detection" half (which item the cursor is
over) is the colormap hit-test in [main-menu.md](main-menu.md).

## The menu scene object — per-item layout (8 items)

The scene holds **8 menu items** in parallel arrays indexed `0..7`, plus an
array of item view structs. Verified offsets (`in_ECX` = scene object):

| field | stride | meaning |
|---|---|---|
| `+0x184` | 4 (int) | per-item: `local_18` walk base (item record ptr / list link) |
| `+0x1c4` | 1 (byte) | per-item **target screen id** (copied to `+0x214` "current screen" + `+0x4860` on activate; `0x28` used as a sentinel) |
| `+0x1cc` | 1 (byte) | per-item attribute byte (copied to `+0x4cd1`) |
| `+0x1d4` | 4 (int) | per-item **id / object ptr** (matched against the `+0x54d4` table, count `+0x5664`, to resolve `+0x210`) |
| `+0x1f4` (=500) | 1 (byte) | per-item **"entered / active" flag** (`item+500`) |
| `+0x204` | 1 (byte) | per-item **state flags** — see below |
| `+0x1c14 + i*0xe8` | 0xe8 | per-item **view object A** (ptr) |
| `+0x2354 + i*0xe8` | 0xe8 | per-item **view object B** (ptr) |
| `+0x210` | 4 (int) | resolved index into the `+0x54d4`/`+0x5664` id table |
| `+0x214` / `+0x4860` | 4 | current target-screen id |
| `+0x20c` | 1 (byte) | scene mode flag (gates the two top-level branches) |
| `+0x4cb0` | 4 (int) | **current selected item index** |
| `+0x13bc` | 4 | a sub-object (vtable `+0x34` ticked each pass) |

### `+0x204[i]` state-flag byte (the selection bitfield)

- **bit `0x80`** = **this item is the currently selected / hovered one**
  (exactly one item carries it). This is the `& 0x80` the earlier notes
  (quirk #26, M1 commit) saw. The **selected-index writer** is the
  swap:
  ```
  *(byte*)(scene+0x204 + old_idx) &= 0x7f;   // deselect previous
  *(byte*)(scene+0x204 + new_idx) |= 0x80;   // select new
  ```
- **bit `0x02`** = item **activated** (clicked/confirmed); counted at
  function entry, and `+0x204[i]` is written `= 2` on confirm / `= 0` on
  reset (full-byte writes, not bit ops).
- The high-bit test in the decompile is `*(char*)(...) < 0` (signed) =
  bit 0x80 set.

> ⚠️ The `0x80` in `+0x204[i]` (item-selected) is a **different** `0x80`
> from the `WM_MOUSEMOVE wParam & 0x80` in quirk #26 (a mouse-button mask
> in the message path). Same constant, unrelated meaning — don't conflate.

## The two view objects per item — and the highlight setter `+0xcc`

Each item owns **two view sub-objects** (A @ `+0x1c14`, B @ `+0x2354`),
both base-`CView` instances (their vtables share the base slots — `+0xcc`,
`+0xd4`, etc. resolve to the same VAs as the Inc-2 base view). On a
selection change the driver toggles their visibility, one ON and the other
OFF, for both the newly- and previously-selected items, e.g.:

```
newItem.viewB->+0xcc(0);  newItem.viewA->+0xcc(0/…);   // hide one layer
oldItem.viewA->+0xcc(…);  oldItem.viewB->+0xcc(1);      // show the other
```
(Exact 0/1 args vary per branch — confirm vs A/B roles at runtime.) The two
layers are almost certainly **normal-text** vs **gold-text** sprites
(consistent with the `p_hmenu01.bmp` gold atlas in [main-menu.md](main-menu.md)):
toggling which view is visible swaps normal⇄gold.

### `+0xcc` = `ui_view_set_visible@0x4b21a0` — the visible-flag setter (byte-verified)

This is the crux, and it **slots straight onto the Inc-2 port**:

```c
bool view_set_visible(this, bool v):          // vtable +0xcc (0x4b21a0)
    old = this->visible;                      // +0x48 (the should-render flag)
    this->visible = v;                        // +0x48 = v
    if (old != v) {                           // only on change
        this->invalidate();                   // +0xd4  → dirty-rect (Inc-2)
        this->force_render = 1;               // +0x0c  (ui_view_get_force_draw@0x4b2220 gate)
        ui_screen_list_request_hover_update@0x4b92c0();                       // refresh (ecx = 0x6da5f0 render ctx)
        if (v == 0) {                         // turning OFF
            this->+0xa8(0);                   // 0x4b2360: anim-mode set (→ +0x2c(1|3))
            this->+0xb4(0);                   // 0x4b1a80
            this->+0xc0();                    // 0x4026d0
        }
    }
    return old;
```

So the **force-render flag (`+0x0c`) and the self-invalidate (`+0xd4`) that
Inc-2 ported are produced *here*** — `+0xcc` is the single writer that sets
both. That confirms Inc-2's `ui_view_get_force_draw@0x4b2220`/`+0x0c` gate is load-bearing
exactly for freshly-toggled menu items: a just-shown gold layer has its
`+0x48` flag set true *and* `+0x0c` forced, so the walk renders it on the
transition frame even before steady state.

## Resolved: where the gold + fade live (plan Inc-3 open question)

The earlier open question was "is the un-hover fade a CPU per-item alpha
(stepped by `g_now_ms@0x6dccf0`) or inside the `ddraw_Dll.dll` buffered blit?"
The answer is now **CPU-side, in the item view's own animated draw — not in
this scene function and not a property of `+0xcc`:**

1. **Gold on/off is a discrete visibility toggle** (`+0xcc` → `+0x48`),
   instant. That is the M1-observed *instant-on*.
2. **The fade is an animation on the view object.** The view base's
   per-frame draw `+0x9c` = `0x42f280` "steps anim channels by the virtual
   clock `g_now_ms@0x6dccf0`" (Inc-0 finding). On *hide*, `+0xcc` calls the
   teardown trio — `+0xa8` (`0x4b2360`) sets an anim **mode** via `+0x2c(1|3)`
   rather than hard-clearing — i.e. it kicks a fade-*out* animation instead
   of snapping invisible. The step gate `ui_viper_button_poll@0x4c78b0` fires when
   the global ms clock **`var_total_ms` (0x6dccf8, quirk #24)** passes a
   per-channel deadline (`this[0x36]`), then reschedules — so the fade
   advances on a wall-ms schedule (the view draw `+0x9c`/`0x42f280` itself
   steps anim channels by `g_now_ms@0x6dccf0`). That is the **~23-frame linear
   fade** the M1 capture measured.
3. So the faithful fade does **not** need a `ddraw_Dll.dll` trace — it is
   the view's `+0x9c` anim-channel draw + the `+0xa8`/`+0x2c` mode set,
   both in `Patrician3.exe`. That is the Inc-4 (per-type view) work.

## How it composes with the existing menu findings

- **Detection** (which item is under the cursor): the `hmenu_colormap.bmp`
  pixel hit-test in [main-menu.md](main-menu.md), in the WndProc
  `OnMouseMove` path (quirk #26) — sets `+0x204[i] |= 0x80`.
- **Reaction** (this doc): `ui_menu_tick_items@0x43d030` reads `+0x204`, toggles the
  item's two view layers via `+0xcc`, and on confirm reads `+0x1c4[i]`
  (target screen) → drives the transition.
- **Render** (Inc-2, [menu-render-callgraph.md](menu-render-callgraph.md)):
  the toggled+invalidated view repaints through the dirty-rect walk.

## RESOLVED 2026-06-02 (pm7) — A/B layer roles + exact `set_visible` args (Inc-3 PORT)

Open question #1 below ("which of A/B is normal vs gold, and the exact `+0xcc`
0/1 args") is now **settled from static r2 disassembly** of `ui_menu_tick_items@0x43d030` —
no live Frida hook was needed; Ghidra had just dropped the call arguments.
The steady-state hover swap (`0x43d141`–`0x43d191`) reads, with `ebx` = old
selected item, `edi` = new (this loop's item, tracked by `local_20`):

```
0x43d13d push 0 ; 0x43d141 call [eax+0xcc]   new.A.set_visible(0)   ; hide normal
0x43d14a push 1 ; 0x43d154 call [edx+0xcc]   new.B.set_visible(1)   ; show gold
0x43d161 push 0 ; 0x43d17a call [edx+0xcc]   old.B.set_visible(0)   ; hide gold
0x43d183 push 1 ; 0x43d191 call [eax+0xcc]   old.A.set_visible(1)   ; show normal
0x43d19e  and [esi+ebx+0x204], 0x7f          ; sel[old] &= 0x7f
0x43d1af  or  [esi+edi+0x204], 0x80          ; sel[new] |= 0x80
```

So **layer A (`+0x1c14`) = normal text** (visible when deselected) and **layer
B (`+0x2354`) = gold/highlight** (visible when selected). The same A=normal /
B=gold pattern holds in the confirm branch (`0x43d2d8`–`0x43d32a`) and the
auto-unhover branch (`0x43d4a3`–`0x43d50c`).

**Ported** (Inc-3 PORT, Phase A) in `src/menu_scene.{c,h}` on top of the Inc-2
`src/view.c`: the 8 items × 2 base-`CView` layers, the selection swap
(`menu_scene_set_selected` — the four `set_visible` calls + the `+0x204`
bitfield swap, in retail's new-then-old order), and the per-frame walk
(`menu_scene_render` → `view_render_children`). Host-tested:
`tests/test_menu_scene.c` (102 checks, ASan/UBSan clean). The terminal raster
is injected (`menu_scene_set_blit`) so the model runs headless now; the SGL
atlas-blit bridge + the frame-loop call (replacing `menu.c`'s inline fade) are
**Phase B**, which needs a windowed eyeball. The sticky force-render flag this
surfaced is **engine-quirk #28**.

## Inc-4 RE 2026-06-02 (pm8) — the CView transition/animation state machine (static decode)

Drilled the four Inc-4 port targets in r2 + decompile. The result is a
**correction**: the pm6 finding wrote that the `+0xa8` hide-kick "sets an anim
mode via `+0x2c` … and the view draw `+0x9c` (`0x42f280`) steps *that channel*
by `g_now_ms@0x6dccf0`." That conflated **two independent timed systems** on the
view. They are separate:

### System ① — the transition state machine (mode `+0x4`, ms-clocked)

A generic per-view show/hide *transition*. This is what `set_visible`'s hide
teardown (`+0xa8`) drives — **not** a sprite-alpha channel. Field map
(int-index → byte offset; `this` = the view), all byte-verified:

| field | meaning |
|---|---|
| `+0x04` (int) | **current transition mode** `0..3` (the `in_ECX[1]` the stepper gates on) |
| `+0x08` (int) | previous mode (saved on change) |
| `+0x42` (u8) | hide-variant flag — selects hide → mode **1** vs mode **3** |
| `+0x43` (u8) | "currently shown" latch |
| `+0x70` (int[4]) | **per-mode AIL sample-index table** (`-1` = silent); see quirk #29 |
| `+0x7c` (int) | `= +0x70[3]`, the show/mode-3 sound slot |
| `+0xb8` (int) | channel-state (`== 2` = a timed step is armed) |
| `+0xbc` (u8) | running/active byte (the stepper clears it when mode ≠ 2) |
| `+0xd8` (uint) | **next deadline**, compared against `var_total_ms` (`0x6dccf8`) |
| `+0xdc` / `+0xe0` (int) | repeat-step / first-step interval (ms) |
| `+0xe4` (int) | step counter |

The methods (all on the shared `0x66ccf8` base vtable, so the menu-item layers
inherit them):

- **`+0x2c` mode-setter** = `ui_view_set_state@0x4023e0`. Clamps the arg to `0..3`; no-op if
  unchanged; else saves old→`+0x08`, new→`+0x04`; **if the old mode ≠ 2**, fires
  the per-mode sound (`ui_view_play_state_sound@0x4b1ea0`, below); then calls `+0x3c` (region
  refresh `0x402490`) and `+0xd8` **invalidate_rect** — so a mode change marks
  the view dirty → repaints (ties straight into the Inc-2 walk).
- **`+0xc4`** = `ui_view_has_focus@0x4026e0` → `return *(u8*)(this+0x42)` (the hide-variant flag).
- **`+0xa8` HIDE** = `ui_view_release@0x4b2360`: clears `+0x43`; if `+0xc4()` set **and**
  `param != 0` → mode-setter(**3**), else mode-setter(**1**). Returns old `+0x43`.
- **`ui_view_press@0x4b2320` SHOW** (the symmetric counterpart, neighbor of `set_visible`):
  if `+0x43 == 0`, play the show sound (`+0x7c` index, gated like below); set
  `+0x43 = 1`; mode-setter(**3**); return 1.
- **`ui_view_play_state_sound@0x4b1ea0`** (the sound shim): `id = *(int*)(this + 0x70 + mode*4)`;
  `if (id != -1 && g_effect_list@0x6dccdc != 0) soundmgr->effect_list_play@0x4c45a0(id)`. `effect_list_play@0x4c45a0`
  is the **AIL/Miles sample player** (`_AIL_set_sample_file` + `_AIL_start_sample`,
  4-voice round-robin). `g_effect_list@0x6dccdc` = the global sound-enable gate.
- **`ui_viper_button_poll@0x4c78b0` the stepper** (`char` return = "a step elapsed this frame"):
  requires mode (`+0x04`) `== 2` to keep the active byte; the timed advance is
  gated on `+0xb8 == 2` **and** the active byte **and** `+0xd8 < var_total_ms`;
  when it fires it reschedules `+0xd8 = (counter==0 ? firstInterval : repeatInterval) + var_total_ms`,
  bumps the counter, returns 1. **Driven by `var_total_ms` (`0x6dccf8`, the
  wall-ms accumulator — quirk #24), NOT the per-frame `g_now_ms@0x6dccf0`.** Polled
  by the scene helpers `0x43ed40`/`ui_menu_poll_pair_switch@0x43edb0` (which on a `1` return swap
  two sub-views' `+0x34` visibility and advance `+0x214`) and ~hundreds of
  screen drivers engine-wide — this is the **generic UI transition tick**, not
  menu-specific.

### System ② — the sprite-alpha channel loop (`+0x294`, frame-clocked)

Separately, the `+0x9c` draw `0x42f280` walks an **8-entry channel array** at
`this+0x294` (stride `0x10`), each gated on `chan[0] > g_now_ms@0x6dccf0` (the
**per-frame** elapsed-ms clock). For a live channel it computes
`alpha = ((chan[0] - g_now_ms@0x6dccf0) * 255) / 1000` (the `0x10624dd3`/`>>5`
magic-divide), clamps to `0xff`, and builds `color = (alpha << 24) | 0x00ffffff`
(white RGB, ramped alpha) which it hands to the blit (`0x4bb330`). This loop is
**unconditional on the transition mode** — it's the title scene's sprite/cursor
frame blend (the same path that draws the `"V1.1"` watermark and indexes the
`0x6970d8/0x6970dc` frame tables via `+0x28c`).

### What this means for the gold fade (the open question, now sharper)

The ~23-frame gold ramp is produced by **one** of these, and the static binary
can't tell us which without a live trace:

- If gold is **System ①**: the swap is a discrete mode 2↔1/3 transition whose
  *pixels* fade inside the `ddraw_Dll.dll` buffered blit (consistent with
  quirk #27's "the CPU side only marks rects dirty"), with the ms-clocked
  stepper pacing it — i.e. the fade curve lives in the renderer, not here.
- If gold is **System ②**: there's a `+0x294` channel on the menu-item layer
  whose `alpha` linearly ramps over a **1000 ms** window (`/1000` above) against
  the frame clock — which at the engine's frame rate is plausibly ~23 frames.

The `+0x294` 1000 ms/255-step alpha math is the **only explicit per-frame alpha
curve in the view code**, so System ② is the leading candidate for the *visible*
fade; System ① (mode + sound + dirty-rect) is what the hover toggle demonstrably
*kicks*.

### RESOLVED 2026-06-02 (pm9) — measured: neither System surfaces in the EXE; the fade is internal to `ddraw_Dll.dll`

A DLL-export probe (`installSglDllExportProbes` — hooks `sgl_SetConstantColor` /
`sgl_DrawBitmapRect` / `sgl_SetRenderSource` in `ddraw_Dll.dll`) run over the
**full** hover→leave→fade window (`mainmenu_hover_leave_wp128.jsonl`, lands on
Single Game ~f59, leaves f76; probe `until_frame=130`) logged **zero** per-frame
`SetConstantColor`/`DrawBitmapRect` — every `sgl_call` event was at **frame 0**
(init). 169 EXE `jmp [slot]` thunks + all 3 DLL exports attached successfully
(`hooked 3/3`), so this is coverage, not a miss.

Implication, decisive:
- **System ② is NOT the menu-gold mechanism.** Its loop calls `0x4bb330`
  (=`sgl_DrawBitmapRect`) + `0x4bb870` (=`sgl_SetConstantColor`); if it ran for
  the menu layers those thunks/exports would fire per frame. They don't → the
  menu-item layers do **not** populate `+0x294`; that loop is the *title scene's*
  sprite/cursor blend only.
- Retail's **entire** per-frame menu render (BG, cursor, gold, and the fade)
  runs through `ddraw_Dll.dll`'s internal C2DAnimation path, which resolves its
  draw entry once at init and never re-enters the named SGL exports. The gold
  is a discrete EXE-side state change (System ①'s `set_visible`/dirty-rect); the
  **visible fade curve lives inside the SGL DLL** — an `openmare-sgl` RE task,
  unobservable from `Patrician3.exe`.

So for our **explicit-draw** drop-in (which drives the public `sgl_*` exports
itself, not retail's internal path) the achievable-faithful fade is a per-frame
alpha ramp at the blit layer. **Ported (Inc-4):** `src/menu_scene.c`
`MENU_FADE_OUT_STEP=11` (255/23 ≈ the measured ~23-frame / ~460 ms leave decay);
de-select kicks an autonomous fade-out via the sticky force-render latch
(quirk #28), the blit skips `alpha<=0`. Host-tested (`tests/test_menu_scene.c`,
189 checks incl. the fade ramp); visually parity-checked vs retail on the feed
(hold = near-identical gold; fade = same endpoints, mid-curve differs as
expected since the true curve is internal to ddraw). The `+0x9c`/`+0x294`
System ② and the `anim_on_hide`/`+0x2c` System ① decode above stands as the
EXE-side groundwork; neither needs further EXE RE for the menu fade.

## Open / next-session (runtime, deferred-verification)

1. ~~**A vs B layer roles**~~ — **RESOLVED above** (A=normal, B=gold; args
   byte-verified). Remaining live check: confirm the gold layer's sprite
   source is the `p_hmenu01.bmp` atlas (item #3 below) when Phase B is wired.
2. **The fade mechanism** — the static decode is done (Inc-4 RE section above):
   System ① (mode/sound/ms-stepper) vs System ② (`+0x294` frame-clocked alpha,
   1000 ms/255 curve). The remaining work is a **Frida read** of a menu-item
   layer's struct during a live hover to pick the System and the exact curve,
   then port + retire `menu.c`'s approximation. Combine with Phase B.
3. **Reconcile with the M1 atlas approach** — confirm the gold layer view
   draws from `p_hmenu01.bmp` (the two-view model and the atlas should be
   the same pixels via different mechanisms).
4. **The id table** `+0x54d4`/`+0x5664` and `+0x1d4[i]` — what the resolved
   `+0x210` index feeds (likely the actual screen-object dispatch).
