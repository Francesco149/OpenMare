# Human-verified parity ledger

> Elements a **human has eyeballed and confirmed correct**. This is a
> *don't-touch-on-suspicion* list: if a later session suspects one of these is
> inaccurate, **re-confirm with the user before changing it** — the default
> assumption is the code/capture is right and the suspicion is wrong. Distinct
> from the automated bit-exact gates in the scenario harness (those catch
> *regressions*; this records *positive human sign-off*).
>
> Each row records the exact **scope** it was verified at (which screen/frame),
> because parity confirmed on one frame is **not** a claim about every frame or
> state. Widen a row's scope only when a human re-confirms at the new scope.

## How to read "comparison kind"

- **port↔retail** — the port's render was compared against retail and matches
  (the real parity claim; only possible where the port renders that screen).
- **ground-truth fidelity** — the port doesn't render this yet, so what's
  confirmed is that the **retail capture** the harness produces is a faithful,
  complete render of the real game (no capture artifact / missing layer). This
  makes the golden trustworthy as the eventual port target.

## Ledger

| element | scope | comparison kind | verified by | date | notes |
|---------|-------|-----------------|-------------|------|-------|
| Terrain (incl. trees) | first in-game frame (anchor `INGAME`, new-game starting city) | ground-truth fidelity | user (francesco149) | 2026-06-02 | Renders faithfully. **Caveat:** tree *canopy detail* drifts run-to-run (a determinism artifact, `findings/determinism.md` §4) — that is NOT a fidelity bug; the trees themselves are confirmed correct. Don't conflate "trees not 1:1" with the open determinism item. |
| Houses | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | |
| Ships | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | |
| Character sprites (city NPCs) | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | |
| UI / HUD (all of it) | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | "All of the UI" confirmed correct on this frame. |
| Main-menu background | resting `MAIN_MENU` (anchor `MAIN_MENU+5`, no hover) | port↔retail | user (francesco149) | 2026-06-02 | Confirmed 1:1 on the feed comparison (`scenario-test.py title --target port`). |
| Main-menu options (un-highlighted) | resting `MAIN_MENU`, nothing hovered | port↔retail | user | 2026-06-02 | The 8 baked menu labels at rest are 1:1. **Scope caveat:** this is the *un-highlighted* state only — the gold *highlight* fade is NOT yet verified (needs a ≥10-frame hover-in/out capture; see below). |
| In-game scrollmap **framing/layout** | port `--render-town` of `0.town` (Lübeck) @ 1280×1024 vs retail `anchor_INGAME` | port↔retail | user (francesco149) | 2026-06-03 | Terrain **layout/framing is correct** — viewport (0,42,996,982) + live scroll (row 48, col 59) place the port's terrain at retail's position (feed comparison, M2 #2). **Scope caveat:** *framing/positioning* claim only. The port draws ONLY `.town` terrain+vegetation — buildings/ships/NPCs (sim objects) and the UI frame (top bar + right panel) are legitimately absent, and *per-pixel* terrain parity (incl. coastline-cliff seasonal blend) is NOT claimed. The suspected dy=−12 was a metric artifact of the missing layers, not a real offset. |
| **Minimap terrain = static build product** | retail: bare display surface `widget+0x94` (build `FUN_0059ceb0` output) vs on-screen panel `(1021,42)+257×226`, town-0 / `anchor_INGAME` f380 | ground-truth fidelity | user (francesco149) | 2026-06-03 | User confirmed the captured display surface looks **exactly like the on-screen minimap minus the frame** (the box + town/ship markers). Validates the **pm34** mechanism: the minimap terrain is a **one-time town-load build product**, NOT a live per-frame render (corrects pm33/pm32). The display surface is the trustworthy **port target** for the terrain; the box/markers are a separate per-frame overlay. **Scope caveat:** confirms the *retail capture/mechanism*, not the port. **pm35 refinement (does NOT affect this row):** the build product's green terrain is produced by `FUN_0059ca00` (a CPU per-cell terrain colorizer), NOT by the `.aim` blit-out as pm34's internal attribution guessed — the user confirmed the *captured built surface*, which is unchanged by that correction. The port currently renders only the `.aim` overlay (a placeholder, no green terrain); porting `FUN_0059ca00` is the open work (see `findings/ingame-minimap.md` §pm35). |
| **Minimap base terrain (PORT)** | port `--render-town` minimap crop `(1021,42)+257×226` @ 1280×1024 vs retail `anchor_INGAME` (feed comparison, pm36) | port↔retail | user (francesco149) | 2026-06-03 | User confirmed the port "looks like it's correctly rendering the **base layer**" — the ported colorizer `FUN_0059ca00` (`src/minimap.c`) paints the green terrain, roads, water bodies, land masses and harbour in structural 1:1 with retail (port mean RGB `[75,120,66]` vs retail `[83,118,64]`). **Scope caveat:** the **base terrain layer** only. Legitimately absent / deferred and NOT claimed: the `.aim` detail-texture overlay (retail's harbour-water mottling), the live sim markers (ships/buildings dots), the carved wooden frame, and *per-pixel* color (the global 16-bit 565 vs 32-bit gap). See `findings/ingame-minimap.md` §pm36. |
| **Minimap carved frame** (the wooden border) | port `--render-town` minimap region @ 1280×1024 vs retail `anchor_INGAME` (feed comparison, pm37) | port↔retail | user (francesco149) | 2026-06-03 | User confirmed "**border looks correct**" — the four carved-wood edge strips (`[GAMESCREEN0]` `Linker/Rechter/Oberer/UntererRandKarte` = anims 59–62, TGA atlases `Hauptscreen_RahmenHoch`/`RahmenQuer`, `src/minimap.c draw_frame`) are placed/composed 1:1 around the minimap. **Scope caveat:** *placement/composition* of the border. NOT claimed: the soft inner-bevel **alpha** (rendered opaque — `sgl_DrawBitmapRect` additive-only, quirk #22, a documented few-px deviation), and *per-pixel* color (global 565 gap). See `findings/ingame-minimap.md` §pm37. |
| **Carved detail square** (empty/nothing-selected) | port `--render-town` detail crop `(1020,353)+260×247` @ 1280×1024 vs retail `anchor_INGAME` (feed comparison, pm38) | port↔retail | user (francesco149) | 2026-06-04 | User confirmed "the carved detail square **looks good** other than the top border missing" — the 260×247 carved-wood square (`images/sidemenu/HauptscreenE.bmp`, `build_chrome` piece F in `src/worldrender.c`) is placed/composed 1:1 (port meanAbs 5.09 vs retail on the carved body). **Scope caveat:** the carved-square **body** only. The **top border** (the 260×15 parchment lip @ y338) the user flagged is being added; the 260×13 `SchattenPergamentrolle` *alpha shadow* over it stays deferred (additive-only blit, quirk #22 — would brighten not darken). *Per-pixel color* NOT claimed (global 565 gap). See `findings/ingame-ui-frame.md` §"What is NOT in the static frame". |
| **Detail-square top shadow** (`SchattenPergamentrolle`) | port `--render-town` detail-top band `(1020,353)` 260×13 @ 1280×1024 vs retail `bbfmt-retail-1280 anchor_INGAME` (feed cmp, pm40) | port↔retail | numeric (±1/channel) + user feed | 2026-06-04 | The rolled-scroll drop-shadow (32-bit RGBA, the genuine alpha-wall piece) composited via `sgl_blit_alpha` (`src/worldrender.c draw_detail_lip`) matches retail **within ±1/channel** across rows y353..372 (numeric diff vs the retail grab). **Scope caveat:** the **shadow** only. The 260×15 **lip** above it (y338, bpp1 keyed runtime-built surface) is **deferred** — it shows as a gray gap, NOT claimed. See `findings/ingame-ui-frame.md`. |
| **Tool-button row** (6 icon glyphs) | port `--render-town` toolbar band `(1029,269)` 6×32×32 @ 1280×1024 vs retail `runs/toolbtn/retail_toolbar_zoom.png` (feed, pm40) | port↔retail | user (francesco149) | 2026-06-04 | User confirmed the toolbar "**looks correct**" (in-situ 3× panel grab matched; the 5× "border" notes were just my crop framing) — 6 `menu01.tga` neutral cells composited over chrome-D wood with **true source-alpha** via the new CPU lerp `src/sgl_alpha.c sgl_blit_alpha()` (retires the alpha wall, quirk #22). Glyphs + soft drop-shadows + continuous wood all render right. **Scope caveat:** the **6 neutral icons** placement+composite only. NOT claimed: pressed/hover button states; *per-pixel color* (global 565 gap). See `findings/ingame-ui-frame.md` §"Tool-button row" + `sgl-renderer.md` §"runtime-GENERATED". |
| **Title feather cursor** (soft alpha + baked shadow) | port title screen `--mouse 400,300` @ 1280×1024, feed grab (pm40) | port↔retail | user (francesco149) | 2026-06-04 | User confirmed "the cursor looks correct **finally**" — `feder0003.tga` now composites with **true source-alpha** (soft grey feather + baked drop-shadow) via the new CPU lerp `src/sgl_alpha.c sgl_blit_alpha()` (main.c title-cursor draw). This **closes the long-standing blown-out-white cursor diff** (the additive `sgl_DrawBitmapRect` failure, quirk #22 / `findings/main-menu.md`). **Scope caveat:** the cursor *composite* (the lerp math). *Per-pixel color* still under the global 565 gap; positioning tracked separately. |
| In-game **UI frame chrome** (placement/composition) | port `--render-town` @ 1280×1024 vs retail `anchor_INGAME` | port↔retail | user (francesco149) | 2026-06-03 | The static `GAMESCREEN0` chrome — top bar (`HauptscreenA1280`+`B800`), panel left bar (`C800`), divider (`D800`), ship-relief (`E1280`) — is placed/composed correctly ("looks good" on the feed atlas; `E1280` template-matched at meanAbs 0.00). **Scope caveat:** *placement/composition* only. (1) The minimap, tool-button row, carved detail square and money/date text are dynamic sub-views, legitimately **absent** (gray bands). (2) *Per-pixel color* is NOT claimed — the whole port render is 16-bit 565 vs retail's 32-bit (a global, pre-existing gap that hits the verified terrain identically; `findings/ingame-ui-frame.md` §565). |

## Not yet in this ledger (but worth confirming)

- **Main-menu gold highlight (hover fade)** — the resting options are 1:1
  (above), but the gold-on-hover fade has NOT been confirmed 1:1. The user's
  call (2026-06-02): verifying it needs **≥10 frames of hovering in and out** of
  an option, captured on both targets along the *same cursor timeline*, then
  diffed frame-by-frame. That requires port input replay (the port can't yet
  follow retail's hover trace) — the next chip. Known suspected gap: retail
  snaps to gold in ~1 frame + fades only on un-hover, while `menu.c` ramps both
  ways (`ALPHA_STEP`); confirm/measure against the capture before changing it.
- ~~**Main-menu cursor**~~ — ✅ **RESOLVED 2026-06-04 (pm40)**, now in the ledger
  above. The blown-out cursor was never a 16-bpp problem (the secondary is
  32-bpp); it was the additive blit. CPU source-alpha composite fixed it.

> When you get a fresh human confirmation, add a row with its exact scope.
> Keep scopes narrow and honest; an over-broad row is worse than no row.
