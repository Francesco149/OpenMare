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
  drawn once at town-load by the generic widget-bg helper `FUN_00440b20`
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
  - ⚠️ **LIP deferred (pm40 RE)** — the blit trace shows it is **bpp1
    (8-bit palettized, keyed)**, ret `0x4af5e2`, **NOT alpha** (so it was never
    the alpha wall, and pm38's "parchment + overlay alpha-composite" guess was
    wrong). It is a surface the engine **builds at runtime** — retail's lip is a
    **dark-light-dark rolled-scroll edge** (`y338≈[53,36,17]`, `y345≈[185,165,138]`,
    `y350≈[60,53,45]`) that **no shipped asset reproduces**: `Pergamentrolle.bmp`
    top-15 is uniformly light `~[190,178,161]`; `Pergamentrolle_overlay.tga` is a
    260×20 transparent-top / dark-**bottom** curl-shade (wrong gradient direction);
    `Pergament_Line.bmp` is 357 wide. Reproducing the lip needs the **ret-0x4af5e2
    build path RE'd** — a keyed-widget task, independent of the alpha blit. The
    15px band stays empty (gray) meanwhile rather than ship a wrong-light lip
    (pm38 precedent: defer over ship-wrong).
  - The **cursor** (✅ pm40) and **minimap bevel** (open) shared the same
    alpha-wall; the bevel touches a user-confirmed-1:1 element so needs a re-OK.
- **Tool-button row** (over chrome D @ y269): ✅ **fully RE'd (pm39)** and ✅
  **rendered (pm40)** — composited over chrome-D wood with true source-alpha via
  `src/sgl_alpha.c` `sgl_blit_alpha()` (the CPU lerp that retires the alpha wall,
  quirk #22; user-confirmed 2026-06-04). The complete decode is in
  §"Tool-button row" below. In one line: it's **6 alpha icon-glyphs from
  `images/menu01.tga` (TEX16037)**, drawn **once at town-load** (frame 339 only,
  via the *chrome* blit channel `ret 0x4ad829` — **not** `FUN_00551f70`, which
  is the world-space NPC sprite path; the pm38 "they go through `0x551ffb`" note
  was a wrong guess, now corrected). Each is a 32×32 cell at `dy=269`,
  `dx = panel+33 + k·41` (k=0..5). Render is blocked because the glyphs sit on a
  transparent surround and cast soft shadows onto the wood — opaque blit would
  box them in black, additive (quirk #22) would wash out their dark detail. They
  land with the **cursor / minimap bevel / detail shadow** once the SGL-internal
  source-alpha blit is wired (the shared blocker).

The top bar's **money / town-name / date text** (`TopFontID`, `MoneyUpdateMS`)
and the coin/hourglass buttons (`AnimButton1/2`) are likewise dynamic. These all
sit *over* the static A/B chrome — which is why the A/B template match has a few
levels of residual.

### Panel composition map (pm38, from the live blit log @1280×1024)

Every right-panel screen draw on a steady in-game frame, top→bottom (source dims;
`ret` = issuing EXE routine). This is the canonical "what fills the panel" table:

| y    | x    | w×h     | source                                  | ret       | port |
|-----:|-----:|---------|-----------------------------------------|-----------|------|
| 0    | 996  | 284×42  | HauptscreenB800 (top bar)               | 0x4ad829  | ✅ B |
| 0    | 1028 | 30×47   | top-bar coin/money button               | 0x4af5e2  | ⬜   |
| 42   | 996  | 24×558  | HauptscreenC800 (panel left bar)        | 0x4ad829  | ✅ C |
| 42   | 1021 | 257×226 | minimap composite                       | 0x59c68f  | ✅   |
| 42/53/257 | 1020 | karte strips | minimap carved frame (anims 59–62) | 0x4ad829 | ✅ |
| 85–180 | 1062+ | dots/box | minimap markers + viewport box        | 0x59c818  | ⬜ (hardcoded box) |
| 269  | 1020 | 260×69  | HauptscreenD800 (button-row bg)         | 0x4ad829  | ✅ D |
| 269  | 1029 | 6×(32×32) | tool-button icon glyphs (menu01.tga)  | 0x4ad829  | ✅ (pm40 — CPU alpha-composite, user-confirmed) |
| 338  | 1020 | 260×15  | parchment-scroll lip (**bpp1 keyed**)   | 0x4af5e2  | ⬜ (deferred — runtime-built surface, see below) |
| 353  | 1020 | 260×13  | SchattenPergamentrolle (alpha shadow)   | 0x440d5b  | ✅ (pm40 — CPU alpha-composite, 1:1 vs retail ±1) |
| 353  | 1020 | 260×247 | **sidemenu/HauptscreenE (carved square)** | 0x440c3e | ✅ F |
| 600  | 996  | 284×424 | HauptscreenE1280 (ship relief)          | 0x4ad829  | ✅ E |

(Correction to the pm38 footnote: the tool-button icons do **not** draw via
`FUN_00551f70`/dest=-4. They draw straight to the **screen** surface (ctx=-1)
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
