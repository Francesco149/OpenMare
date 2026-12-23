# In-game UI frame — the static GAMESCREEN0 chrome (M2)

Covers `Patrician3.exe`'s in-game HUD frame: the **42px top status bar** and the
**right 284px panel**. This doc is the RE behind `src/worldrender.c`'s
`draw_chrome` (the static frame only — the dynamic widgets inside the panel are
a later milestone). Ground truth: retail `anchor_INGAME` @ 1280×1024
(`runs/geom-dump/frames/anchor_INGAME.bmp`).

## The screen is INI-driven, not hard-coded

The in-game HUD is **`scripts/screenGame.ini`** (a CPR member of
`p2arch0_eng.cpr`, `scripts\screenGame.ini`). Nothing about the layout is in the
EXE as strings — the bitmap filenames live in `scripts/textures.ini`, selected
by per-resolution **anim IDs** in `[GAMESCREEN0]`. That's why grepping the EXE
for `Hauptscreen` finds nothing; the engine resolves
anim → `[ANIMn]` → texture slot → `[TEXm]` → `images/Hauptscreen*.bmp`.

Extract the configs with `tools/extract/cpr.py extract <cpr> -o <dir> --pattern
'scripts/screenGame.ini'` (also `textures.ini`, `sidemenu.ini`, `buttons.ini`).

## `[GAMESCREEN0]` — the static frame anims

Five static pieces compose the frame. The per-resolution ones (`ObenLinks`,
`RechtsUnten`) have `800`/`1024`/`1280` variants; the right-edge bars
(`ObenRechts`, `Vertikal/HorizontalRechtsBalken`) are "alle res" with an
**800-baseline x** that the engine shifts right by `(screen_w − 800)` (quirk
#44). Positions below are the **confirmed 1280×1024** values — every one was
template-matched against retail `anchor_INGAME` (E1280 matched at **meanAbs 0.00**,
the bars within the few-level noise of the dynamic text drawn over them):

| role | INI key | texture (`[TEXm]`) | size | pos @1280 | pos @800 (baseline) |
|------|---------|--------------------|------|-----------|---------------------|
| top bar over map | `ObenLinks{W}Anim` | `HauptscreenA{W}.bmp` | (W−284)×42 | (0, 0) | (0,0) |
| top bar over panel | `ObenRechtsAnim`=2 | `HauptscreenB800.bmp` | 284×42 | (996, 0) | (516,0) |
| panel left edge | `VertikalRechtsBalkenAnim`=3 | `HauptscreenC800.bmp` | 24×558 | (996, 42) | (516,42) |
| panel divider | `HorizontalRechtsBalkenAnim`=4 | `HauptscreenD800.bmp` | 260×69 | (1020, 269) | (540,269) |
| ship relief / wood | `RechtsUnten{W}Anim` | `HauptscreenE{W}.bmp` | 284×EH | (996, 600) | — (no E at 800) |

- `W` = screen width (800 / 1024 / 1280). `A` width = `screen_w − 284` (= the map
  viewport width). `E` height EH = **168** @1024, **424** @1280; there is no
  `RechtsUnten800` anim (the 600px-tall panel has no room for it).
- The right-anchored bars (B/C/D) shift by `(screen_w − 800)`: at 1280 that's
  **+480**, confirmed by the template match landing B/C at x=996 and D at x=1020.
- `C` is exactly 558 tall (= 600 − 42) — it borders the panel's left edge from
  the top bar down to y=600, where `E` (which carries its own left border) takes
  over to the bottom.

So the frame at 1280×1024 is: **top bar = full 1280×42** (A1280 + B800),
**panel left border = C** (y42–600), **a D divider**, and **E1280 = the bottom
ship-relief + carved wood** (y600–1024). `src/worldrender.c build_chrome`
encodes exactly this, keyed off `(screen_w, screen_h)`.

## What is NOT in the static frame (deferred dynamic widgets)

Inside the panel, several bands are **sub-view content**, not `GAMESCREEN0`
anims. Status as of the panel-composition sweep (pm38 — every panel draw was
mapped from the live `runs/minimap/build-trace` blit log):

- **Minimap** (y 42–280): ✅ PORTED (pm36 terrain + pm37 frame) — see
  `ingame-minimap.md`.
- **Carved detail square** (y 353–600): ✅ PORTED (pm38, empty state). The
  town-detail / context sub-view's nothing-selected background is a **single
  opaque 260×247 blit of `images/sidemenu/HauptscreenE.bmp`** at (panel+24,353),
  drawn once at town-load by the generic widget-bg helper `ui_menu_base_draw@0x440b20`
  (ret `0x440c3e`) — *not* a `GAMESCREEN0` anim and *not* root `HauptscreenE.bmp`
  (that one is 246×210; the **sidemenu** one is the 260×247 carved-square wood).
  We replicate it as a static chrome blit (`build_chrome` piece F); port meanAbs
  **5.09** vs retail on the carved body. **Deferred residual** sitting on its top
  edge (user-flagged on the pm38 feed confirm — "looks good other than the top
  border missing"): a 260×15 rolled-scroll lip @ y338 and a 260×13 *alpha shadow*
  (`images/sidemenu/SchattenPergamentrolle.tga`) @ y353.
  - ✅ **SHADOW done (pm40)** — `SchattenPergamentrolle.tga` (260×13, 32-bit RGBA,
    the genuine alpha-wall piece, ret `0x440d5b`) is now composited via
    `src/sgl_alpha.c` `sgl_blit_alpha()` and is **1:1 with retail** (rows
    y353..372 match `bbfmt-retail-1280 anchor_INGAME` within ±1/channel).
    `src/worldrender.c draw_detail_lip`.
  - ✅ **LIP ported (pm42)** — pm40's "runtime-built surface" conclusion was
    **WRONG**: the asset sweep checked the `Pergament*` family but missed
    `images/menuroll/`. The lip is the **sidemenu.ini "menu roll" widget** —
    `[AnimButton1]` → `TexCol=1` → `[TEXCOL1] FileMask0=images/menuroll/
    AniRolle*.bmp`, with the INI's own commented `;Pos=540 338` (= x1020 @1280
    after the +`(W−800)` shift, quirk #44; y338 exact). **`AniRolleA.bmp` is
    exactly 260×15, 8-bit palettized, fully opaque** (all 256 palette indices
    are real colors — the "keyed" in the trace is the texture format class,
    not used transparency), and matches retail's steady-state band at
    **maxAbs 3/channel**; `AniRolleB.bmp` is the alternate roll-animation
    phase (diverges meanAbs 16 — steady state shows frame A). The ±3 residual
    is a pure per-value LUT retail's palettized decode applies
    (`retail = ((v−1)·254)>>8` — **quirk #48**, mechanism still open,
    suspected in the SGL ASSEG upload kernels). Port: plain opaque
    `sgl_DrawBitmapRect` of the raw asset (`worldrender.c draw_detail_lip`),
    loaded with retail's exact call `sgl_LoadMemoryTexture(name, 3)` (the
    TEXCOL loader path, see §CAnimButton below); band meanAbs 2.11 vs retail
    (global-565 class). ⚠️ Port lesson: the draw must set
    `sgl_SetConstantColor(white)` first — alpha-loaded textures modulate by
    the *current* constant color, and a stale non-white left the band black.
  - The **cursor** (✅ pm40) and **minimap bevel** (open) shared the same
    alpha-wall; the bevel touches a user-confirmed-1:1 element so needs a re-OK.
- **Tool-button row** (over chrome D @ y269): ✅ **fully RE'd (pm39)** and ✅
  **rendered (pm40)** — composited over chrome-D wood with true source-alpha via
  `src/sgl_alpha.c` `sgl_blit_alpha()` (the CPU lerp that retires the alpha wall,
  quirk #22; user-confirmed 2026-06-04). The complete decode is in
  §"Tool-button row" below. In one line: it's **6 alpha icon-glyphs from
  `images/menu01.tga` (TEX16037)**, drawn **once at town-load** (frame 339 only,
  via the *chrome* blit channel `ret 0x4ad829` — **not** `sprite_def_draw_shadow@0x551f70`, which
  is the world-space NPC sprite path; the pm38 "they go through `0x551ffb`" note
  was a wrong guess, now corrected). Each is a 32×32 cell at `dy=269`,
  `dx = panel+33 + k·41` (k=0..5). Render is blocked because the glyphs sit on a
  transparent surround and cast soft shadows onto the wood — opaque blit would
  box them in black, additive (quirk #22) would wash out their dark detail. They
  land with the **cursor / minimap bevel / detail shadow** once the SGL-internal
  source-alpha blit is wired (the shared blocker).

  > ⚠️ **If a native-studio port capture ever shows this row (or the coin/
  > hourglass/detail-shadow below) as missing/plain-wood, that is a KNOWN
  > CAPTURE-TOOLING BLIND SPOT, not a regression** — `sgl_blit_alpha` reads
  > `sgl_module_base()`, which resolves to the ~140 KB proxy stub (not the
  > real SGL DLL) under `port_capture.py`, so every alpha-composite silently
  > no-ops in that one harness only. Root-caused pm74:
  > [`native-trace-studio-capture.md`](native-trace-studio-capture.md)
  > §"sgl_blit_alpha is fully BLIND under port capture". Verify with a direct
  > standalone run instead (recipe in that section) before suspecting the port.

The top bar's **money / town-name / date text** (`TopFontID`, `MoneyUpdateMS`)
and the coin/hourglass buttons (`AnimButton1/2`) are likewise dynamic. These all
sit *over* the static A/B chrome — which is why the A/B template match has a few
levels of residual. ✅ **The text + the einwohner/kontor icons are ported
(pm43)** — see §"Top-bar text + einwohner/kontor icons" below; the top-bar band
now diffs at maxAbs 8 / 0 px > 30 vs retail on the comparison frame (565-class
only), with the rolling money digits (quirk #49) + coin glint as the expected
dynamic residuals on later frames.

### Panel composition map (pm38, from the live blit log @1280×1024)

Every right-panel screen draw on a steady in-game frame, top→bottom (source dims;
`ret` = issuing EXE routine). This is the canonical "what fills the panel" table:

| y    | x    | w×h     | source                                  | ret       | port |
|-----:|-----:|---------|-----------------------------------------|-----------|------|
| 0    | 40   | 32×27   | einwohner icon (einwohner_haus_TP cell 0,0) | 0x4ad829 | ✅ (pm43 — alpha composite) |
| 3    | 72   | text    | population count, font 2, left          | 0x4c17c8  | ✅ (pm43 — "1831", window-stable) |
| 3    | 498  | text    | town name, font 2, centered @ panel/2   | 0x4c17c8  | ✅ (pm43 — "Luebeck") |
| 0    | 944  | 32×27   | kontor icon (einwohner_haus_TP cell 36,0) | 0x4ad829 | ✅ (pm43 — alpha composite) |
| 3    | 944  | text    | kontor count, font 2, right-aligned     | 0x4c17c8  | ✅ (pm43 — "1") |
| 0    | 996  | 284×42  | HauptscreenB800 (top bar)               | 0x4ad829  | ✅ B |
| 3    | 1056 | text    | money readout, font 2, left             | 0x4c17c8  | ✅ (pm46 — odometer LIVE: largest-10^k+7 stepper, quirk #49 resolved; digits match retail on every session label) |
| 3    | 1250 | text    | date, font 2, right-aligned             | 0x4c17c8  | ✅ (pm43 — "12.Jul 1345", window-stable) |
| 0    | 1028 | 30×47   | top-bar coin button (frames_konto)      | 0x4af5e2  | ✅ (pm45 — glint ANIMATED, stepper ported; frame parity 23/23 vs retail) |
| 0    | 1248 | 35×29   | top-bar hourglass (frames_sanduhr)      | (CAnimButton) | ✅ (pm42b — static frame 0; = retail within short windows: it's the game clock, quirk #50) |
| 42   | 996  | 24×558  | HauptscreenC800 (panel left bar)        | 0x4ad829  | ✅ C |
| 42   | 1021 | 257×226 | minimap composite                       | 0x59c68f  | ✅   |
| 42/53/257 | 1020 | karte strips | minimap carved frame (anims 59–62) | 0x4ad829 | ✅ |
| 85–180 | 1062+ | dots/box | minimap markers + viewport box        | 0x59c818  | ◐ (pm47 — box scroll-derived + ADDITIVE blend, 1:1 over matched base; markers need the live sim list, deferred) |
| 269  | 1020 | 260×69  | HauptscreenD800 (button-row bg)         | 0x4ad829  | ✅ D |
| 269  | 1029 | 6×(32×32) | tool-button icon glyphs (menu01.tga)  | 0x4ad829  | ✅ (pm40 — CPU alpha-composite, user-confirmed) |
| 338  | 1020 | 260×15  | parchment-scroll lip (menuroll/AniRolleA.bmp) | 0x4af5e2  | ✅ (pm42 — opaque blit, ±3 LUT residual quirk #48) |
| 353  | 1020 | 260×13  | SchattenPergamentrolle (alpha shadow)   | 0x440d5b  | ✅ (pm40 — CPU alpha-composite, 1:1 vs retail ±1) |
| 353  | 1020 | 260×247 | **sidemenu/HauptscreenE (carved square)** | 0x440c3e | ✅ F |
| 600  | 996  | 284×424 | HauptscreenE1280 (ship relief)          | 0x4ad829  | ✅ E |

(Correction to the pm38 footnote: the tool-button icons do **not** draw via
`sprite_def_draw_shadow@0x551f70`/dest=-4. They draw straight to the **screen** surface (ctx=-1)
through the chrome channel `ret 0x4ad829`, once at town-load — they were simply
missing from the earlier *steady-frame* read because the toolbar is a one-time
composite that only fires on the town-load frame (339), not every frame. The
dest=-4 / `0x551ffb` draws are the **world-space NPC sprites**, a different path.)

## Tool-button row (pm39) — fully decoded, render alpha-blocked

The carved button row on chrome D. RE'd end-to-end from the live blit log
(`runs/minimap/build-trace/minimap_blit.jsonl`, screen surface ctx=-1) +
`scripts/textures.ini`; the only open item is the render path (the alpha wall).

### The atlas — `images/menu01.tga` = `[TEX16037]`

A **256×128, UseAlpha=true** atlas, `Count=32` = **8 button columns × 4 state
rows**, every cell 32×32. The columns (by `sx`) and their `;`-comment labels in
`textures.ini`:

| col `sx` | button (INI label)        | `[GAMESCREEN0]` key |
|---------:|---------------------------|---------------------|
| 0        | Bau (build)               | `BauBtn=9`          |
| 32       | Zoom                      | `ZoomBtn=8`         |
| 64       | Nachrichten (news)        | `NachrichtenBtn=4`  |
| 96       | Naechster Spieler (next player) | `NSpielerBtn=6` |
| 128      | Vorlauf (fast-forward)    | `VorlaufBtn=7`      |
| 160      | Optionen (options)        | `OptionenBtn=5`     |
| 192      | Stadt verlassen (leave town) | `SeeTownBtn=10`  |
| 224      | Schiffsliste (ship list)  | `ShipListBtn=12`    |

The 4 rows (by `sy` = 0/32/64/96) are the button **states** (neutral + 3
pressed/hover/disabled variants — exact mapping not needed for the static
render; subframe index `i = (sx/32)*4 + (sy/32)`, neutral = `sy=0`).

### The live draw — 6 buttons, neutral, one-time at town-load

On the town-load frame (339, and **only** that frame — it's a one-time composite
like chrome D / the detail square, not a per-frame redraw) six cells blit to the
**screen** surface (ctx=-1) via the chrome channel `ret 0x4ad829`, all `sy=0`
(neutral), all 32×32, all `dy=269`:

| order | `dx`  | `sx`  | button            |
|------:|------:|------:|-------------------|
| 0     | 1029  | 224   | Schiffsliste      |
| 1     | 1070  | 128   | Vorlauf           |
| 2     | 1111  | 64    | Nachrichten       |
| 3     | 1152  | 0     | Bau               |
| 4     | 1193  | 192   | Stadt verlassen   |
| 5     | 1234  | 160   | Optionen          |

Pitch is a uniform **41px**; `dy=269` (top of chrome D). With `panel = screen_w
− 284` (= 996 @1280) the x is **`panel + 33 + k·41`** for k=0..5. **Hidden** in
this state: Zoom (`sx=32`) and Naechster Spieler (`sx=96`) — next-player is
MP-only; zoom is toggled. So the empty-town toolbar is exactly these 6.

### Why it can't render faithfully yet (the alpha wall, quirk #22)

`menu01.tga` is `UseAlpha=true` and the cells are **glyph-on-transparent**: the
retail zoom (`runs/toolbtn/retail_toolbar_zoom.png`) shows the wood grain running
*continuously* behind/between the icons, each glyph smaller than its 32×32 cell
and casting a **soft drop-shadow onto the wood** — i.e. true source-alpha
compositing. The exposed `sgl_DrawBitmapRect` offers only **opaque box-overwrite**
(would paint the transparent surround as black boxes) or **additive** (`dst +=
src·α`, which makes the icons' dark outlines/shadows *vanish* — they'd read as
faint brightenings of the wood). Quirk #22 already proved there is **no** exposed
blend (incl. the two-pass darken trick) that yields `dst·(1−α) + src·α`. So a 1:1
toolbar needs the **SGL-DLL internal source-alpha blit** — the same blocker as
the **title cursor**, the **minimap inner bevel**, and the **detail-square
parchment lip/shadow**. Deferred to land with that one piece of work. Porting it
additively now would be the visibly-wrong hack pm38 declined for the shadow.

## CAnimButton — the INI-driven textured-widget class behind `ret 0x4af5e2` (pm42)

Both `ret 0x4af5e2` draws in the panel map (the **parchment lip** and the
**top-bar coin/money button**) come from one method: **`CAnimButton::Draw`**.
The class was RE'd while chasing the lip:

- **Identification:** the call at `0x4af5dd → 0x4bb330` (`sgl_DrawBitmapRect`)
  sits in a **Ghidra function-definition gap** (`0x4af4eb..0x4af740` — the
  decompile export has no function here; r2 `af @ 0x4af4f0` recovers it).
  The only data xref to `0x4af4f0` is **vtable `0x670430` slot `+0x9c`** — the
  "full animated draw" slot of the documented view object model
  (`menu-render-callgraph.md`), in the vtable that immediately follows the
  C2DAnimation one. Ctor `ui_anim_button_ctor@0x4af090` carries the RTTI string
  **`CAnimButton`** (`0x6bb574`) and installs `0x670430` (alt ctor
  `ui_anim_button_dtor@0x4af170`).
- **`Draw` (`0x4af4f0`, `__thiscall`, 4 stack args, `ret 0x10`):** rect from
  `this+0x14/0x18` (origin) + `this+0x2c/0x30` (extent); early-outs on
  `vtbl+0xc8` (visible?) and `sgl_IsRectInClippingRegion`; picks a frame index
  by **state**: `this+4==3 && this+0xdc≠−1 → 0`, `this+4==2 && this+0xe4≠−1 →
  0`, else `(this+0xac, this+0xa8)`; resolves the texture handle via
  `gfx_texture_set_get@0x4c5870(&this+0x94, i, j)` = **`texcol->handles[col][frame]`** (cached
  to `this+0xb0`); then `sgl_SetRenderSource(handle)`,
  `sgl_SetRenderDest(arg)`, **`sgl_SetConstantColor(this+0xe8)`** (ctor inits
  `−1` = white; no restore after), `0x4bbb20(handle, &rect)` (dims),
  `sgl_DrawBitmapRect(0, 0, dx, dy, w, h)`, dest restored.
- **The texcol subobject (`this+0x94`)** is filled by the **`[TEXCOL%u]`
  loader `tex_collection_load@0x4c58d0`**: reads `Count`, **`UseAlpha` (default 1!)**,
  `UseColorKey` (default 0, key `0xffffff` via `sgl_set_color_key@0x4bb850`), `UseFiltering`
  (default 0); expands each `FileMask%u` wildcard and loads every matching
  file with `load_memory_texture@0x4bca00(name, flags)` where
  `flags = (UseFiltering?0x10:0) | (UseColorKey?7:0) | (UseAlpha?3:0)` —
  `load_memory_texture@0x4bca00` = swap archive to `g_archive@0x6dccc8` + **`sgl_LoadMemoryTexture
  (name, flags)`** (`[0x6da990]`) + restore. So every default TEXCOL texture
  loads with **flags 3**, the exact call our font loader already used.
- **The anim stepper (`vtbl+0xf4` pre-render = `0x4af600`, also a Ghidra-gap
  fn):** `if (this+0xc8 == 0) idle` (just re-resolve the handle); else
  `period = this+0xd0`; period 0 → `frame(+0xa8)++` every tick, else
  `steps = round((g_total_ms@0x6dccf8 − this+0xd4) / period)` (virtual ms),
  `frame += steps`, re-anchor `+0xd4`. When `frame ≥ framecount(+0xcc)`:
  decrement repeat `+0xc8`, or if exhausted switch to the **queued program**
  `{col ← +0xb8, repeat ← +0xc0, period ← +0xc4}` (zeroed after),
  `+0xcc = gfx_texture_set_frame_count@0x4c5850(col)` (frame count), `frame = 0`. Resolved handle
  cached at `+0xb4`. `vtbl+0x98` (Update) just forwards to `vtbl+0x9c`
  (Draw) with `(arg,0,0,0)`.
- **The two top-bar instances (pm42b geometry; anim models corrected pm45):**
  `screenGame.ini [AnimButton1]` = the **coin/money button** — `TexCol=1`
  from `buttons.ini` = `images/frames_konto/konto00*.tga` (30×47 RGBA,
  30-frame coin-glint loop; cols 1–3 = hover `konto01*` ×25 / pressed
  `konto0201/0202`, per `HoverSet=2 PressedSet=3`), `Pos=32 0` →
  **(panel+32, 0)** (panel-relative, ≠ the sidemenu lip's 800-baseline
  convention — different parent view). `[AnimButton2]` = the **hourglass**
  ("sanduhr") — `TexCol=2` = `images/frames_sanduhr/sanduhr00*.tga` (35×29
  RGBA sand-flow anim ×30 + hover/pressed), `Pos=252 0` → **(panel+252, 0)**.
  Both RGBA-over-wood → `sgl_blit_alpha` (`worldrender.c
  draw_topbar_buttons`).
- **PlayAnim / the anim-program setter (`0x4af740`, `__thiscall`, 5 stack
  args; trace flag `--animbtn-trace`, pm45):**
  `PlayAnim(col, total_ms, start_frame, repeat, force)` → **`period(+0xd0) =
  total_ms / (framecount(col) · repeat)`** (the INI never carries a period —
  callers pass a total duration). If an anim is live and `!force`, the
  program is *queued* (`{+0xb8 col, +0xc0 repeat, +0xbc start, +0xc4
  period}`) for the stepper's wrap to swap in. `repeat 0` (with `total_ms
  0`) = **set static frame** `start` — the stepper idles. Companion
  `SetStaticFrame(0x4af970)`. Sibling callers found: the sidemenu roll
  open/close (`ui_menu_base_roll_open@0x440e50/0ed0`: col 0, `2·g_menu_roll_ms@0x6cbd98` ms over
  framecount·2/100 repeats).
- **The coin's real schedule (pm45, `runs/animbtn2/animbtn_trace.jsonl`) —
  corrects pm42b's "glints continuously":** the GAMESCREEN0 builder fires
  **one** `PlayAnim(col 0, 1500ms, start 0, repeat 1, force 1)` at town
  entry (ret `0x4240c9`, 2 engine frames *before* the INGAME anchor) →
  period = 1500/30 = **50 ms**; the stepper walks the 30 frames once and
  **parks at frame 0** (repeat exhausted, queue empty). No re-glint in an
  idle town — "continuous" was the 24-frame session window fitting inside
  the single 1.5 s pass. **Timeline correction (pm46):** under turbo the
  in-game vclock advances ~**8.5 ms per engine frame** (timeGetTime is +17
  per *call*, read every other frame — `vclock 2856 / frame 337` at entry;
  hourglass intervals 3740 ms / 441 frames agree), so a 50 ms period =
  a step every **6 engine frames**; and dense anchor windows sample engine
  stride 2 (each grab stalls a frame — see archive/AGENT-WORKFLOW-frida-ghidra-2026-10-23.md §capture-at-
  anchor), so the session shows a step every **3 labels**. pm45's "every 3
  engine frames at the 17 ms tick" conflated labels with engine frames —
  the port's per-rendered-frame 17 ms tick is nonetheless the correct
  per-LABEL rate (1 port frame = 1 label = 2 engine frames ≈ 17 virtual
  ms), which is why the glint parity held.
- **The hourglass is NOT stepper-driven — it's the game clock (quirk #50):**
  the screen tick (ret `0x423fed`) sets static frames 1..31 every ~3740
  virtual ms (~220 engine frames), then a 200 ms `col 1` turn-over flip
  (ret `0x423f97`) each full cycle (7048 engine frames ≈ 119.8 virtual s =
  one game day). Static frame 0 is exact for short windows (first step
  lands ~160 frames after entry).
- **Port (pm45): the coin glint is LIVE** — `worldrender.c` loads all 30
  konto frames and replays the stepper faithfully (`coin_glint_step()`:
  strict `elapsed > period` gate, `round(elapsed/period)` steps, re-anchor
  discards the residual, parks at 0 after the single pass) on a 17 ms/frame
  virtual tick (`VFRAME_MS`, = the harness `--turbo-step-ms` default).
  Phase pinned empirically: `COIN_GLINT_PRE_MS 0` lands the transitions at
  captured INGAME+2,5,8,… exactly like retail (PRE 17 was one frame early).
  **Template-match verdict: 23/23 comparable session labels show the same
  glint frame on both targets**; the only coin-band ≥30 residual is the
  rolling money *text* at x≥1056 (quirk #49). The hourglass stays static
  frame 0 (exact for the window; a live one needs game time).

## Top-bar text + einwohner/kontor icons (pm43) — the font/text-widget path, ported

The last gap in the top-bar band: five live strings + the two anchor icons.
RE'd dynamically with the new `--text-trace` harness (one JSONL event per
in-game `sgl_DrawText`, with live font/color/mode/dest + the issuing ret VA —
`runs/topbar-text/trace1..5`) and `--minimap-trace --minimap-panel-x 0` (the
icon blits, excluded from earlier traces by the right-panel x-filter).

### The draw chain

- **`ui_game_screen_draw@0x4285c0`** (`0x4285c0`, GAMESCREEN0 vtable draw, 1628 B) draws all
  top-bar text each frame: `sgl_SetConstantColor(0xff000000)` once, then per
  string → **`gfx_font_draw@0x4c1780`** (`0x4c1780`, the font-slot **DrawString**
  method, `__thiscall(slot, dest, x, y, str, mode)`): `prior =
  sgl_SetRenderDest(dest)`; `sgl_SetFont(slot+0x98)`; `sgl_SetTextMode(mode)`;
  `sgl_DrawText(x, y, str)`; restore dest. (Trace `ret 0x4c17c8` = the
  DrawText call inside it.) All five strings use **font slot 2**
  ([GAMESCREEN0] `TopFontID=2` → tiepolo_black20) at **y=3**
  (`TopBarYSpacing=3`), dest −1.
- **Alignment = `sgl_SetTextMode`**: the SGL DLL DrawText impl
  (`0x500edb0`) adjusts the x anchor — `mode==2 → x −= width`,
  `mode==3 → x −= width/2`, anything else = left (retail passes 1; 0 and 1
  draw identically). Per-glyph advance = width byte, or the kerning table
  when the font has one.
- **Invalidation, not draw**: the four small helpers `ui_game_screen_invalidate_money@0x428c70/d40/e00/f50`
  compute each string's screen rect (same widget-anchored math) and pass it to
  `screen_add_dirty_rect@0x4b9650` (per-render-target clip/dirty registration). Retail's
  per-frame chrome repaint is clipped to those dirty rects — that's how text
  changes without re-blitting the whole bar. The port repaints everything per
  frame, so plain paint order replaces the whole mechanism.

### The five strings @1280 (live trace3/5 values, INGAME anchor)

| string         | x anchor                                  | mode | engine source field |
|----------------|-------------------------------------------|------|---------------------|
| money "10.007" | `panel + 32 + 30 − 2 = 1056` (coin right edge − 2) | 1 (left) | inline buf `this+0x123c`, value `this+0x7c0` — an odometer, quirk #49 |
| date "12.Jul 1345" | `panel + 252 + 2 = 1250` (hourglass x + 2) | 2 (right) | ptr `this+0x1260` |
| town "Luebeck" | `panel/2 = 498` (chrome-A width / 2)       | 3 (center) | `0x6dda00[town_idx]` (global town-name table) |
| population "1831" | `40 + 32 = 72` (einwohner icon right edge) | 1 (left) | ptr `this+0x2630` |
| kontor count "1" | `944` (kontor icon left edge)            | 2 (right) | ptr `this+0x262c` |

(There's also a sea-map variant — `this[0x98d]==1` draws four ship/convoy
counts right-aligned under the seamap buttons, strings `this+0x261c..0x2628` —
and a transient "Game speed: …" toast at (8, 53) in font 0. Not in the town
scene's static frame.)

Money/date formatting: the live formatter (German thousands-dots, the
`%d.%s %d` date) was unfound in the static decompile for a long time (Ghidra
gaps — the reset `ui_game_screen_reset_topbar@0x423720` only snprintf's `"%i"`). **pm46: the money
side is now fully empirical-spec'd and LIVE in the port** — the odometer
rule (each `MoneyUpdateMS` update adds the largest `10^k+7` fitting the
remaining gap; full roll `runs/moneyroll/` lands exactly on the 30 000 start
balance, quirk #49 RESOLVED) + a thousands-dots formatter in `worldrender.c`
(`money_odometer_step` / `topbar_fmt_money`), updating every 4 rendered
frames (60 ms on the 17 ms-per-label grid), phase: first in-window update at
label 3 → the digits match retail on **every** session label (top bar 0 px
> 30 across labels 1–23, maxAbs 8 = 565-class). The displayed money still
depends on the virtual clock (turbo `10.007` vs real-time `~29.398` at the
anchor) — comparison captures must match harness flags, not just the seed.

**The date's `%u.%s %u` formula is now found too, and LIVE in the port
(pm81)** — not from this screen's own code, but from `calendar_update_date@0x5310d0`
(`GAME_WORLD`'s tick→calendar recompute, `docs/findings/game-world-tick.md`
§"`calendar_update_date@0x5310d0`"): `day = tick_of_year - MONTH_CUMDAYS[month] + 1`, `month`
via a 13-entry cumulative-days table (no leap years — `TICKS_PER_YEAR` is
exactly `365*TICKS_PER_DAY`), `year = tick / TICKS_PER_YEAR`, month name
from a 12-entry `"Jan\0Feb\0…"` pointer table (`0x6c0d04`). Ported as
`gameworld_date_from_tick()` (`src/worldtick.{c,h}`) + `topbar_fmt_date()`
(`worldrender.c`), replacing the old hardcoded `TOPBAR_DATE` string;
reproduces byte-identical `"12.Jul 1345"` at the new-game tick (host-tested
+ live-verified, no regression) and now genuinely advances once `GAME_WORLD.
tick` crosses a day boundary (quirk #50's 7048-engine-frame cadence — far
outside a normal capture window, same caveat as before, but no longer a
window-stable *lie*: the value is computed live, not frozen).

Population/town/kontor are still window-stable constants (no subsystem
populates offices/towns/merchants yet to derive them from).

### The icons — `[TEX16033]` = `images/einwohner_haus_TP.tga`

72×84 RGBA, **6 cells of 36×28** (2 cols × 3 rows: einwohner / kontor ×
neutral / pressed / hover). The live draws (chrome channel `ret 0x4ad829`,
once at town-load) blit the **32×27 sub-rect** of the neutral cells (the
BUTTON13/14 `Size`): einwohner bust at **(40, 0)** (BUTTON13 `Pos=26 0` +
Align=center inside its box), kontor house at **(944, 0)** = `panel − 52`
(BUTTON14 `Pos=-52`, panel-relative). Soft alpha over wood → `sgl_blit_alpha`
in the port, like the toolbar.

Beware: `scripts/textures.ini` contains a stray control byte — plain `grep`
treats it as binary and silently matches nothing (`grep -a` works). Cost this
session a wrong "TEX16033 isn't in textures.ini" detour.

### Port (`worldrender.c draw_topbar_icons` / `draw_topbar_text`)

Drawn after chrome + coin/hourglass (the money string starts 2px into the
coin's transparent right fringe). Font handle = main.c's slot 2, passed via
`worldrender_set_topbar_font`. Mirrors retail's call order (money, date,
town, pop, kontor) with per-draw SetTextMode; constant color black for the
text block, restored to white after (the draw_detail_lip lesson). Verified:
top-bar band maxAbs 8, 0 px > 30 vs retail on `ingame-panel` frame 1
(comparison `runs/topbar-text/topbar_text_cmp_zoom3.png`, pushed to the feed);
later frames diff only in the rolling money digits + coin glint (expected).
`worldrender_draw()` takes `tick` (main.c's `g_gameworld.tick`) and
`draw_topbar_text` formats it live via `topbar_fmt_date` (pm81, see above) —
verified byte-identical to the pre-pm81 hardcoded string at the new-game
tick, both via `--render-town` (the static dev snapshot, seeded but not
ticking) and the live Start→INGAME path (ticking).

## Port integration (`src/worldrender.c`)

- **Clip terrain to the map viewport.** Retail clips the scrollmap to its
  viewport; the port now does the same in `blit_cell` — each cell's dest rect is
  trimmed to `[0, screen_w−284) × [42, screen_h)` (with the src origin shifted to
  match) before `sgl_DrawBitmapRect`. This keeps bottom-anchored / wide-overhang
  sprites off the chrome and out of the (not-yet-drawn) panel bands. The verified
  map region (x<996, y≥42) is byte-identical to before.
- **Load + blit the chrome** via `sgl_LoadTexture("images/Hauptscreen*.bmp",
  slot, 0)` from the same archive container as the tiles (slots 0x40+), drawn
  full-screen *after* the terrain so the opaque bitmaps overpaint any bleed.
  `sgl_SetArchive(g_container)` is bracketed around the loads (restored after),
  mirroring the tile loader.

## Known port-wide color gap — 565 quantization (NOT chrome-specific)

The port renders **every** texel with the 5/6/5 truncation signature
(`R&7==0, G&3==0, B&7==0`) — a port chrome pixel reads `(176,120,64)` where the
888 source reads `(176,122,70)` — while retail's grab is full 888. Verified
global: **100 %** of the port's pixels carry the signature; retail's **~1 %**
(chance rate). Affects the already-human-verified terrain identically — **not** a
chrome bug.

**Deep-dived 2026-06-03 — see [`render-565-quantization.md`](render-565-quantization.md).**
The investigation ruled out the obvious surface-format levers: both port and
retail use a 32-bit `A8R8G8B8` D3D9 backbuffer **and** a 32-bit `A8R8G8B8` SGL
composite surface; the `sgl_InitScreen` bpp arg doesn't move it; texture storage
is 32-bit in both; `AIM_SETVENDOR` is a stub. The 565 is baked into the **texel
values** (the port's decode/blit writes 565 values into a 32-bit surface;
retail's are 888). The exact selector is still open — next step is an
early-boot AIM-decode trace (the texture loads fire before the `--sgl-trace`
hooks install). Still tracked as a render-fidelity follow-up, not blocking.

> 📍 Port: `src/worldrender.c` (`build_chrome`/`draw_chrome`, `blit_cell` clip).
> Configs: `runs/ui-frame/scripts/{screenGame,textures,sidemenu}.ini`.
> Ground truth + atlas: `runs/ui-frame/`. Geometry: `findings/save-load.md`
> "LIVE GROUND TRUTH". Quirk #44 (the +`(W−800)` right-anchor offset).
