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
  (`images/sidemenu/SchattenPergamentrolle.tga`) @ y353. Both hit the
  **additive-only blit wall** (quirk #22): the lip is a runtime *alpha-composite*
  (parchment top + `Pergamentrolle_overlay.tga` + shadow blended with true alpha
  — no single opaque asset matches it: `Pergamentrolle` top scores 97 / overlay
  110 meanAbs vs the on-screen border), and the shadow is alpha — compositing or
  blitting either with the additive path brightens where it should darken. They
  land together with the **cursor** and the **minimap bevel** once the
  SGL-internal source-alpha blit is wired (the shared blocker).
- **Tool-button row** (y ~280–353, over chrome D): still deferred — the
  `[BUTTON0..13]` widgets (anchor/sail/convoy/news/options/build/zoom… see
  `[GAMESCREEN0]` BtnIDs). The buttons carry **no `Pos=`** in the INI — positions
  are assigned programmatically by the `GAMESCREEN0` setup, so a faithful port
  needs the per-button layout RE (not in any current trace; they go through the
  generic subframe-blit helper `FUN_00551f70`, ret `0x551ffb`, but the build
  trace caught only world-space sprite draws on that path, not the panel row).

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
| 338  | 1020 | 260×15  | parchment-scroll lip                    | 0x4af5e2  | ⬜   |
| 353  | 1020 | 260×13  | SchattenPergamentrolle (alpha shadow)   | 0x440d5b  | ⬜ (additive) |
| 353  | 1020 | 260×247 | **sidemenu/HauptscreenE (carved square)** | 0x440c3e | ✅ F |
| 600  | 996  | 284×424 | HauptscreenE1280 (ship relief)          | 0x4ad829  | ✅ E |

(Tool-button icons draw over the D band via `FUN_00551f70`; absent from the
screen-dest log because they composite through dest=-4 — the open RE thread.)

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
