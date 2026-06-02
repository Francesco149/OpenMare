# Finding: the main menu — render spec, hit-test colormap, hover overlay

> Binary: `Patrician3.exe` (0x00400000) + `ddraw_Dll.dll` (SGL, 0x05000000).
> Authored 2026-05-29 (M1 RE session). Empirical: Frida against retail,
> windowed, `/nointro`. Tools: `tools/analyze/scene0_channel_dump.py`,
> the menu blit/text tracers (`/tmp/menu_*`), `tools/frida_capture.py`.

## TL;DR

The main menu is **not** a widget tree. It is:

1. one full-screen **background blit** — `images\Options\Hauptmenu.jpg`
   (cache key 6), with the 8 menu labels (Tutorial … Exit), the logo, the
   coins/inkwell **baked into the JPG**;
2. a per-frame **feather cursor** blit (`images\feder0003.tga`, key 15000)
   and a text-cursor (`edit_cursor`, key 15001);
3. on hover, a **gold-label overlay** faded in over the baked label.

Our drop-in already renders (1)+(2) (see `winmain-and-bootstrap.md` +
`src/main.c`). M1 is making the menu *interactive* — (3) + click dispatch.

## Empirical render spec (at rest — nothing hovered)

`scene0_channel_dump.py` against retail at the menu (`/nointro`, frames
1/30/120) shows **exactly three** drawing C2DAnimations:

| instance | VA | channel key | rect | what |
|----------|----|-------------|------|------|
| `CMainFrame.scene[0]` | `0x6da610` | (15000,0) | 0,0,40,40 | **feather cursor** |
| `CMainFrame.scene[1]` | `0x6da6e8` | (15001,0) | 0,0,18,12 | **text cursor** |
| external | `0x6cc5d0` | (6,0) | 0,0,800,600 | **BG = Hauptmenu.jpg** |

### Correction to prior findings / ROADMAP

- **`scene[0]`/`scene[1]` are the CURSOR layers, not "title"/"menu"
  scenes.** `winmain-and-bootstrap.md` §"scene-graph" called scene[0] the
  title-screen render driver; the dump shows scene[0] draws the 40×40
  feather cursor. The actual menu pixels are the **external** instance
  `0x6cc5d0` (the BG). Treat the old "scene[0] = title content" reading as
  superseded.
- **`FUN_0043d030` is NOT the title/main-menu event dispatcher** (ROADMAP
  M1 card was wrong). Its `in_ECX` is a CMainFrame *in gameplay*: 8
  convoy/screen-tab slots each carrying a town index (`+0x1c4`, masked to
  town count `DAT_006de4b0`), a modal dialog at `+0x4cd4` (`vtable[0x11c]`),
  a single/multiplayer flag `+0x20c`, and save-game scan at `+0x5664`. It's
  the in-game **multi-convoy tab** handler, reached during play — not the
  menu. **Confirmed empirically 2026-06-02 (pm11):** a `--call-trace` hook on
  `0x43d030` (armed `1/1`) fired **zero** times across the resting menu
  (~71 800 frames), a full hover-sweep + Exit click, and the full
  `MAIN_MENU→SUBSCREEN→INGAME` playthrough. `main-menu-scene-state.md` (which
  had re-claimed `0x43d030` *was* the menu driver) is corrected at its head.
  The real menu click dispatcher **is now identified** — see §"Click dispatch
  — the real chain (pm11)" below.

## The hover mechanism (fully RE'd — empirical)

Hovering a menu item **smoothly fades that item's text to bright gold**
(user-confirmed) and fades back out on leave. It is a **bitmap blit**, not
re-rendered text — a `sgl_DrawText` trace on retail caught **zero** menu
text draws while hovering (only the `V1.1` version string bottom-right). A
`sgl_DrawBitmapRect` + `sgl_SetRenderSource` trace caught it.

Two purpose-built assets drive it (both `images\Options\`, in
`p2arch0_eng.cpr`):

### `hmenu_colormap.bmp` — pixel-perfect hit-test mask (800×600, palettized)

Palette indices used: **0–7 (the eight menu items, top→bottom) + 255
(background)**. Hit-test is `item = colormap[y][x]`; `255` → no item. This
is how the engine hit-tests the **slanted, irregular** item shapes — the
on-screen item rects (below) overlap in *y*, so a bounding-box test would
mis-attribute the overlap zones. The colormap does not. **Any port must
hit-test against this mask, not rectangles.**

### `p_hmenu01.bmp` — gold-label overlay atlas (251×624, magenta color-key)

A vertical strip of the 8 gold menu labels, magenta (`0xFF00FF`) keyed
transparent. On hover of item *i*, the engine blits region `src=(0, sy_i)`
size `(w_i, h_i)` to screen `dst=(dx_i, dy_i)` with an animated alpha over the
baked label. **The alpha is movement-driven, not a steady on/off — see the
animation model below.**

### Hover animation model — RE'd 2026-06-02 (port↔retail fade diff)

Verified empirically (retail, `wParam=0x80` moves, autonomous-leave dense
capture; user-confirmed by direct play):

- **Hover / enter** → gold **snaps on to full** in ~1 frame (no ramp). The
  hovered item lights bright yellow instantly. (`menu-render-callgraph.md`
  independently calls this "retail snaps to gold in 1 frame".)
- **Hold** → stays **full bright** while hovered (no change).
- **Leave** → **linear fade-out to black over ~23 frames** (~460 ms at 50 fps).
  The fade is **autonomous**: after a single leave move, the gold decays on its
  own with no further input.

Measurement notes: the gold blends over the black baked label, so per-pixel
intensity ∝ alpha — the ~23-frame linear fit reflects the alpha rule, not just
pixels. The decay is frame-driven (autonomous per render frame), ~2–3× slower
than the port's old `ALPHA_STEP=32` (8 frames).

> An earlier draft of this section claimed a "movement-driven enter-flash +
> faint steady hold." That was a **metric artifact** (a `B<90` gold threshold
> that dropped retail's bright whitish-yellow). Corrected above.

**Gate (engine-quirks #26):** the hover only re-evaluates on `WM_MOUSEMOVE`
whose `wParam & 0x80` is set. Replayed moves with `wParam=0` are inert.
Authoring a synthetic retail hover trace? Set `wParam=128` on every move.

**Port status (2026-06-02 pm9, Inc-3 Phase B + Inc-4):** the fade now lives in
the **scene model** (`src/menu_scene.c`, `MENU_FADE_OUT_STEP=11`), driven by the
CView walk — `menu.c`'s inline `menu_draw` is retired in favour of the per-layer
`menu_gold_blit` the scene calls. Instant-on (select → gold_alpha 255) + linear
fade-out kicked by de-select via the sticky force-render latch (quirk #28).
Capture machinery: `--mouse-path` + `--grab-range` (port), `sgl_trace`
DLL-export probe (retail).

> **RESOLVED 2026-06-02 — the exact constant is NOT in `Patrician3.exe`, by
> direct measurement.** A DLL-export probe (`installSglDllExportProbes`, hooks
> `sgl_SetConstantColor`/`sgl_DrawBitmapRect`/`sgl_SetRenderSource` in
> `ddraw_Dll.dll`) run over the **full** hover→leave→fade window
> (`mainmenu_hover_leave_wp128.jsonl`, frames 59–105; `until_frame=130`) logged
> **zero** per-frame `SetConstantColor`/`DrawBitmapRect` calls — every event was
> at frame 0 (init). 169 EXE thunks + all 3 DLL exports attached. So retail's
> whole per-frame menu render (BG, cursor, gold, fade) runs through
> `ddraw_Dll.dll`'s **internal C2DAnimation path**, which resolves its draw
> entry once and never re-enters the named SGL exports. The fade curve is
> therefore inside the SGL DLL (an `openmare-sgl` RE task), unobservable from
> the EXE and irrelevant to our **explicit-draw** drop-in (which drives the
> public exports directly). `MENU_FADE_OUT_STEP=11` (255/23 ≈ the measured
> ~23-frame / ~460 ms leave decay) is the faithful *achievable* curve.
> Full decode of the EXE-side state machine that *kicks* the fade:
> `main-menu-scene-state.md` §"Inc-4 RE".
>
> **Known curve-shape gap (user-flagged 2026-06-02 pm9, DEFERRED):** retail's
> fade *lingers* — it holds/decays gold slower than the port's linear ramp
> (gold-pixel counts in the Single-Game region rise mid-fade on retail:
> f88→f95 = 302→355, vs the port falling 166→153). Endpoints + rough duration
> match; the tail does not. Reproducing it needs the internal-ddraw curve
> (`openmare-sgl`), so it's deferred — **not** a tuning bug to guess at.

### The 8 items (captured `SetRenderSource`+`DrawBitmapRect`, retail)

| # | item | atlas src=(0,sy) | size w×h | screen dst (x,y) |
|---|------|------------------|----------|------------------|
| 0 | Tutorial    | (0,0)   | 157×55 | (235,185) |
| 1 | Campaign    | (0,55)  | 191×68 | (208,211) |
| 2 | Single Game | (0,123) | 246×88 | (180,239) |
| 3 | Multiplayer | (0,211) | 235×87 | (148,268) |
| 4 | Load Game   | (0,298) | 238×94 | (115,300) |
| 5 | Options     | (0,393) | 169×77 | (80,334)  |
| 6 | Credits     | (0,470) | 165×81 | (41,372)  |
| 7 | **Exit**    | (0,551) | 112×68 | (0,412)   |

`sy_{i+1} = sy_i + h_i` (the atlas stacks the labels). The dst rects
**overlap in y** (the slant) — confirming the colormap is load-bearing.

### Click actions

- **Exit (item 7)** → app quits immediately, no confirm dialog
  (user-confirmed).
- Others → new-game / load / options / credits screens (not yet RE'd).
- **No globe** on the main menu (`Kugel_komplett.tga` is a sub-menu asset —
  user-confirmed). Drop it from menu scope.

## Validation against recorded input

Mapping the recorded main-menu hover sweep (`runs/menu-trace/input.jsonl`,
321 events) through `hmenu_colormap.bmp` recovers the exact item sequence
the user hovered, in order: Tutorial (engine frames 609–735) → Campaign →
Single Game → Multiplayer → Load Game → Options → Credits → Exit
(1496–1604). The recorded `WM_LBUTTONUP` at client `(60,446)` lands in the
Exit mask. This validates the colormap-as-hit-test before any port code.

## Replay-fidelity blocker — RESOLVED 2026-05-29 (see input-trace.md)

> **This section's root-cause claim was WRONG and is superseded.** The
> engine does **not** consume the physical OS cursor / `GetCursorPos`. It
> reads the logical mouse globals `DAT_006dab50`(x)/`DAT_006dab48`(y),
> written by `OnMouseMove` (`FUN_004c0d30`, the WM_MOUSEMOVE message-map
> handler). Replay now drives both hover and clicks **without touching the
> physical mouse**: pin the globals + `SendMessage(WM_MOUSEMOVE)` for moves
> + `PostMessage` for clicks. **Verified**: gold hover tracks the cursor;
> the Exit click cleanly terminates the process (frame 1609). The mistaken
> `SetCursorPos` "fix" below is NOT needed. Full writeup:
> `input-trace.md` §"RESOLVED 2026-05-29". The original (incorrect) text is
> kept below for the record.

### (superseded) original blocker note — message-only replay drives nothing here

`tools/frida_capture.py --input-trace … --force-input` replays the WM_*
stream via `Send/PostMessageA`. For the main menu this reproduces
**neither hover nor clicks** — confirmed empirically (2026-05-29):

- **Hover**: zoom-diffing replayed hover frames vs at-rest shows **0 changed
  px** on the label.
- **Click**: replaying the trace whose recorded Exit click is at engine
  frame ~1595 runs to the duration ceiling (`last_engine_frame` 1607, full
  20 s) instead of quitting — **the Exit click had no effect**.

Root cause: the engine consumes the **physical OS cursor**, not message
lparams — it calls `GetCursorPos`/`SetCursorPos` itself and clamps
`DAT_006dab50/48` to screen bounds (`FUN_004bccc0`). `PostMessage`/
`SendMessage` injection never moves the OS cursor, so every mouse-driven
hit-test (hover *and* click) sees the stationary real cursor.

**Fix (prerequisite for any mouse-UI trace tooling):** the replay path must
move the physical cursor — `ClientToScreen(hwnd, pt)` → `SetCursorPos`
for each mouse event, and synthesize real button events
(`mouse_event`/`SendInput`) for clicks — instead of (or in addition to)
PostMessage. Until this lands, recorded **mouse** traces replay as a no-op;
keyboard traces are unaffected (the engine reads key messages).

**Turbo + capture:** `--turbo` + `--capture-frames` returned no BMPs in a
smoke test (capture works fine without turbo). The engine's BMP-grab
trigger and/or the grabs sweep doesn't line up under the virtualised clock
— needs fixing before turbo-accelerated verified replay works.

These two are tracked as the foundation for the input-scenario harness
(`tools/analyze/distill_trace.py` is a working ddmin scaffold that depends
on both).

## Port plan (faithful, drop-in)

1. Load `hmenu_colormap.bmp` palette-index pixels into CPU memory (hit-test
   mask). Load `p_hmenu01.bmp` as a magenta-keyed texture (overlay atlas).
2. Per frame: `item = colormap[my][mx]` from the client mouse pos; keep a
   per-item fade alpha (rise while hovered, fall otherwise).
3. For the hovered item, `SetRenderSource(atlas)` →
   `SetConstantColor(alpha<<24 | 0xFFFFFF)` → `DrawBitmapRect(0, sy_i,
   dx_i, dy_i, w_i, h_i)` (after the BG blit, before/with the cursor).
4. On `WM_LBUTTONDOWN` over item 7 → quit (`PostQuitMessage`); stub the
   others until their target screens are RE'd.

Assets: `tools/extract/cpr.py extract <p2arch0_eng.cpr> -o <dir>` →
`images/Options/{hmenu_colormap.bmp,p_hmenu01.bmp,Hauptmenu.jpg}`.

## Menu click-dispatch state globals — found via the mem-dump oracle (2026-06-01)

The main-menu click handler was "statically unidentified (vtable-dispatched)"
above. The **globals it writes** are now pinned empirically, via the TAS
mem-dump oracle (`tools/frida_capture.py --mem-dump` +
`tools/analyze/memdiff_state.py`): dump a global region while the menu is up
vs after a synthesized click, keep the dwords stable-within-each-state but
different-between. Driving `synth_trace` clicks on **Single Game** (item 2,
centroid 303,283) and **Options** (item 5, centroid 164,372):

| VA | meaning | menu (at rest) | after click |
|----|---------|----------------|-------------|
| `0x006cc6c0` | **clicked menu-item index** (= colormap palette index; 255 = none) | `255` | `2` (Single Game) / `5` (Options) |
| `0x006cc558` | **last-click X** (client) | `0` | `303` / `164` |
| `0x006cc55c` | **last-click Y** (client) | `0` | `283` / `372` |
| `0x006cc488` / `0x006cc48c` | active screen W / H | `0` | `800` / `600` |
| `0x006c7b20` / `+4` | heap ptrs (screen object), **screen-specific** | `0` | non-null (Single Game) / `0` (Options) |
| `0x006dcbc0` | bitflag, changes on click (`0x300`→`0x100`) | `0` | `256`/`768` |

- `0x006cc6c0` is the cleanest **menu-navigation anchor source**: an edge
  `255 → N` means "menu item N was activated" (N matches the colormap index
  and the 8-item table above). `NEW_GAME` anchor = `0x006cc6c0 == 2`.
- `0x006cc558/55c` confirm the click registered at the intended coords —
  a built-in replay sanity check.
- **Reject `0x006cc570` as a state source**: it looked menu/setup-stable in a
  2-state diff but oscillates per frame-phase under a longer watch (noise).
- Each menu item routes to a **distinct screen** (Single Game setup: mean
  brightness 62; Options: 91; menu: 114) — confirmed both by the screen pixels
  changing wholesale (~99% px) and by `0x006cc6c0`.

**Still open:** a single "current screen id" that enumerates *every* screen
(menu / each setup page / in-game) — needs dumps across more states, which the
full new-game→in-game trace will provide. The oracle + this table are the
method + the menu-side result.

## Click dispatch — the real chain (pm11, 2026-06-02)

The "statically unidentified (vtable-dispatched)" handler above is now fully
resolved — by reading the **MFC message map** statically (the mouse handlers
sit in one `AFX_MSGMAP_ENTRY` array, 24-byte entries, `pfn` last) and then a
live pointer-walk of the resident screen object (new `--screen-input-probe`).

### The mouse message map (the game window's `CWnd`-derived class)

Anchored on the known `OnMouseMove` pfn `0x4c0d30` at `.rdata` `0x671084`:

| Win32 msg | handler pfn |
|-----------|-------------|
| `0x200` WM_MOUSEMOVE  | `FUN_004c0d30` (OnMouseMove — writes mouse globals `DAT_006dab50/48`) |
| `0x201` **WM_LBUTTONDOWN** | **`FUN_004c0c20`** (OnLButtonDown) |
| `0x202` WM_LBUTTONUP  | `FUN_004c0c60` |
| `0x204` WM_RBUTTONDOWN | `FUN_004c0ca0` |
| `0x205` WM_RBUTTONUP  | `FUN_004c0ce0` |

### The dispatch chain

```
OnLButtonDown  FUN_004c0c20 (0x4c0c20):
    [0x6dcbc1] |= 3                        ; input-state flag
    x = [0x6dab50]; y = [0x6dab48]         ; the logical mouse globals
    [0x6bed74] = x; [0x6bed78] = y         ; (a separate last-mouse latch)
    FUN_004b9320(this=0x6da5f0, flags, x, y)   ; this = the scene/screen ctx global

FUN_004b9320 (0x4b9320, a thin forwarder):
    if ([this+0x10] == 0) return           ; gate: no active screen
    screen = [this+0xc]                    ; current screen object (heap)
    subobj = [screen+8]                    ; the screen's input sub-object
    subobj->vtable[0x13c](flags, x, y)     ; ← the per-screen OnLButtonDown

vtable[0x13c] for the active screen  →  FUN_004b5d60  (base-CView OnLButtonDown)
```

`vtable[0x138]` = `FUN_004b5a90` (move), `vtable[0x140]` = `FUN_004b5fa0` (up)
sit beside it — the base-`CView` mouse trio.

### The menu screen's input object is the **static** object at `0x6cc434`

Live walk (`--screen-input-probe`, per-frame from the scene-ctx global
`0x6da5f0`) at the **resting menu** (frame 9):

```
screen = 0x0f6475d4 (heap)   subobj = 0x006cc434 (STATIC)   vtable = 0x0066ccf8
  +0x138(move)=0x4b5a90   +0x13c(LBtnDn)=0x4b5d60   +0x140(up)=0x4b5fa0
```

The sub-object base `0x6cc434` is the missing key: **every "`0x6cc***` global"
the mem-dump oracle found is a field of this one object**, reached via the
`this` register (`esi`) inside `FUN_004b5d60` — which is exactly why none of
them have an immediate code reference (verified: `/x` finds zero immediates into
`0x6cc***`). Cross-checked against `FUN_004b5d60`'s own writes:

| oracle global | = subobj `0x6cc434` + | confirmed by |
|---------------|----------------------|--------------|
| `0x6cc488` active screen W | `+0x54` | (oracle) |
| `0x6cc558` last-click X | `+0x124` | `FUN_004b5d60`: `mov [esi+0x124], arg_x` |
| `0x6cc55c` last-click Y | `+0x128` | `FUN_004b5d60`: `mov [esi+0x128], arg_y` |
| `0x6cc6c0` clicked-item idx | `+0x28c` | (oracle; written deeper in child dispatch) |

`FUN_004b5d60` is the **generic container `OnLButtonDown`**: it stores the click
coords (`+0x124`/`+0x128`), then hit-tests/dispatches the screen's **child
controls** — an array at `subobj+0x94` (stride `0x10`: `{ptr, x, y, …}`), using
the focused-child index `+0xc8` and the child vtable slots `[+0x38]` (hit-test),
`[+0xb0]`/`[+0xbc]`/`[+0xc0]` (select/activate), `[+0x158]`. The **per-item
colormap hit-test → write `0x6cc6c0` → screen transition** lives one level
deeper, inside those child-control methods — the **next chip**.

> **Note on replay:** under the harness's default global-poke replay
> (`--input-via-globals`), the WndProc handlers (`OnLButtonDown`/`OnMouseMove`)
> **never fire** — the replay pokes `var_mouse_x/y` + a click path directly, so
> a `--call-trace` on `0x4c0c20`/`0x4b9320` shows 0 hits even though the menu
> transitions happen. The vtable chain is *resident* regardless, so the probe
> walks it from the `0x6da5f0` global each frame instead of hooking the
> forwarder. (Same vtable trio `0x4b5d60`/`0x4b5a90`/`0x4b5fa0` resolves for the
> subscreen at frame 217 — a different screen object + vtable `0x66f6c8`, but the
> base-CView mouse slots are shared.)

## Screen-state anchors (game-mode flag + sub-screen ptr) — 2026-06-01

Driving the user-recorded new-game playthrough (`traces/new_game.jsonl`) and
running the mem-dump oracle across **menu / single-player / in-game** found the
globals that name the current screen-state (no single flat enum exists; it's a
mode flag + a sub-screen object pointer):

| VA | meaning | menu | sub-screen | in-game |
|----|---------|------|-----------|---------|
| `0x006c3b18` | **game-mode flag** | `1` | `1` | **`10`** |
| `0x006c7b20` | **current sub-screen object ptr** (0 on main menu) | `0` | ptr | ptr |
| `0x006cba64` | game-world alloc (non-null in-game) | `0` | `0` | ptr |

Derived anchor states (Frida agent `anchorTick`, `--anchor-trace` →
`anchors.jsonl`; mirrors openrecet `anchor_trace`):

- **`INGAME`** ⟺ `0x006c3b18 == 10` (the world is built).
- **`SUBSCREEN`** ⟺ in menus (`mode==1`) with `0x006c7b20 != 0` — the
  single-player menu, the new-game setup, and the in-game ESC→quit menu all
  share this (not yet sub-distinguished).
- **`MAIN_MENU`** ⟺ in menus, `0x006c7b20 == 0` (resting Hauptmenu).

**Validated deterministic** on `traces/new_game.jsonl` (focus-click → Single
Player → New Game): `MAIN_MENU@1 → SUBSCREEN@216 → INGAME@339`, reproducible to
the frame across replays. **First in-game frame = INGAME anchor ≈ f339** (the
starting scenario loads in ~5 frames after the New-Game click). `0x006cc6c0`
(menu hit-item) gives the finer menu-navigation edges (255→2 Single Player,
→7 Exit).
