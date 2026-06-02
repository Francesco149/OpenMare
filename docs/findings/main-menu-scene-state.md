# Main-menu scene state — `FUN_0043d030` (the hover/transition driver)

> **Binary:** `Patrician3.exe` (ImageBase 0x00400000).
> **2026-06-02 (pm5), Inc-3 RE** of `docs/plans/cview-object-model.md`.
> Read-only decompile + r2 byte-level work against
> `vendor/original/Patrician3.exe`. No code. Resolves the long-open
> "gold-fade source" question (plan Inc-3 / quirk #27) and locates the
> menu's per-item state model + the highlight setter.

`FUN_0043d030` (0x43d030, 4029 B) is the **per-frame state/animation driver
for the title→main-menu scene** (`this` = the menu scene object, a.k.a.
`DAT_006d1c7c`-related singleton; called from the scene dispatch). It does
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

### `+0xcc` = `FUN_004b21a0` — the visible-flag setter (byte-verified)

This is the crux, and it **slots straight onto the Inc-2 port**:

```c
bool view_set_visible(this, bool v):          // vtable +0xcc (0x4b21a0)
    old = this->visible;                      // +0x48 (the should-render flag)
    this->visible = v;                        // +0x48 = v
    if (old != v) {                           // only on change
        this->invalidate();                   // +0xd4  → dirty-rect (Inc-2)
        this->force_render = 1;               // +0x0c  (FUN_004b2220 gate)
        FUN_004b92c0();                       // refresh (ecx = 0x6da5f0 render ctx)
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
both. That confirms Inc-2's `FUN_004b2220`/`+0x0c` gate is load-bearing
exactly for freshly-toggled menu items: a just-shown gold layer has its
`+0x48` flag set true *and* `+0x0c` forced, so the walk renders it on the
transition frame even before steady state.

## Resolved: where the gold + fade live (plan Inc-3 open question)

The earlier open question was "is the un-hover fade a CPU per-item alpha
(stepped by `DAT_006dccf0`) or inside the `ddraw_Dll.dll` buffered blit?"
The answer is now **CPU-side, in the item view's own animated draw — not in
this scene function and not a property of `+0xcc`:**

1. **Gold on/off is a discrete visibility toggle** (`+0xcc` → `+0x48`),
   instant. That is the M1-observed *instant-on*.
2. **The fade is an animation on the view object.** The view base's
   per-frame draw `+0x9c` = `0x42f280` "steps anim channels by the virtual
   clock `DAT_006dccf0`" (Inc-0 finding). On *hide*, `+0xcc` calls the
   teardown trio — `+0xa8` (`0x4b2360`) sets an anim **mode** via `+0x2c(1|3)`
   rather than hard-clearing — i.e. it kicks a fade-*out* animation instead
   of snapping invisible. The step gate `FUN_004c78b0` (0x4c78b0) fires when
   the global ms clock **`var_total_ms` (0x6dccf8, quirk #24)** passes a
   per-channel deadline (`this[0x36]`), then reschedules — so the fade
   advances on a wall-ms schedule (the view draw `+0x9c`/`0x42f280` itself
   steps anim channels by `DAT_006dccf0`). That is the **~23-frame linear
   fade** the M1 capture measured.
3. So the faithful fade does **not** need a `ddraw_Dll.dll` trace — it is
   the view's `+0x9c` anim-channel draw + the `+0xa8`/`+0x2c` mode set,
   both in `Patrician3.exe`. That is the Inc-4 (per-type view) work.

## How it composes with the existing menu findings

- **Detection** (which item is under the cursor): the `hmenu_colormap.bmp`
  pixel hit-test in [main-menu.md](main-menu.md), in the WndProc
  `OnMouseMove` path (quirk #26) — sets `+0x204[i] |= 0x80`.
- **Reaction** (this doc): `FUN_0043d030` reads `+0x204`, toggles the
  item's two view layers via `+0xcc`, and on confirm reads `+0x1c4[i]`
  (target screen) → drives the transition.
- **Render** (Inc-2, [menu-render-callgraph.md](menu-render-callgraph.md)):
  the toggled+invalidated view repaints through the dirty-rect walk.

## RESOLVED 2026-06-02 (pm7) — A/B layer roles + exact `set_visible` args (Inc-3 PORT)

Open question #1 below ("which of A/B is normal vs gold, and the exact `+0xcc`
0/1 args") is now **settled from static r2 disassembly** of `FUN_0043d030` —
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

## Open / next-session (runtime, deferred-verification)

1. ~~**A vs B layer roles**~~ — **RESOLVED above** (A=normal, B=gold; args
   byte-verified). Remaining live check: confirm the gold layer's sprite
   source is the `p_hmenu01.bmp` atlas (item #3 below) when Phase B is wired.
2. **The fade channel math** — port target for Inc-4: `0x42f280` (`+0x9c`)
   + `0x4b2360` (`+0xa8`) + the `+0x2c` anim-mode setter + the
   `DAT_006dccf8`-gated stepper `0x4c78b0`. Decode the alpha/frame curve to
   reproduce the ~23-frame ramp exactly (the M1 approximation in `menu.c`
   can then be retired).
3. **Reconcile with the M1 atlas approach** — confirm the gold layer view
   draws from `p_hmenu01.bmp` (the two-view model and the atlas should be
   the same pixels via different mechanisms).
4. **The id table** `+0x54d4`/`+0x5664` and `+0x1d4[i]` — what the resolved
   `+0x210` index feeds (likely the actual screen-object dispatch).
