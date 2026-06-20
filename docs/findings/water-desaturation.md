# Coastal water renders desaturated gray vs retail's teal (pm68b → pm71)

> **Status (pm71, 2026-06-20):** localized to retail's **terrain BAKE**. The
> decisive retail INGAME native capture is now possible (a tooling unlock this
> session — see "Retail INGAME capture" below) and it shows retail renders the
> in-game terrain by compositing it ONCE into a **32-bit offscreen** (`resid 7`,
> 996×982) at town-load, then blitting that offscreen each frame. A **direct pixel
> read of that baked offscreen shows the water is TEAL** (R90 G127 B131 at the
> finding's (700,360), matching retail's measured (86,121,126)). The port's
> `--render-town` instead composites the **gray** palettized `.lgr` atlas LIVE every
> frame (no bake) → gray water. **So the teal is introduced in retail's town-load
> terrain bake, a step the port does not perform.** NOT a 565 artefact (the
> port-wide 565 is separately FIXED — [`render-565-quantization.md`](render-565-quantization.md)).
> **Still open (honest):** the water SOURCE is consumed *inside* that bake, which
> renders through an **offscreen surface vtable the studio proxy does not hook**
> (it hooks only the secondary), so the proxy captures `resid 7` as an
> already-baked *snapshot* and never sees the bake's water-tile blits. So
> **(a) gray-source tinted at bake** vs **(b) a teal water asset baked** is now
> localized to the bake but not yet pinned — the read needs a Frida hook on the
> bake's water-tile blit (the offscreen vtable) or on the `.lgr` texture-load.
> Top open in-game fidelity item.

## Symptom (pm68b)

The visible coastal water is **gray** in the port, **teal** in retail. Measured at
INGAME (700,360): retail `(86,121,126)`, port `(80,92,96)` — and the G/B are ~30
**below** even the 565-truncation of retail's value, so it is genuine
desaturation, not quantization. Grass / dirt / flowers / variations are faithful;
**water is the exception**. Ruled out (pm68b): not animation (static across all 24
labels), not `klippen_flut` (open water at (700,360) has only `wasser_neu`), not
plain 565.

## Bisection (pm70) — the asset is gray, retail re-tints

The in-game terrain water sheet is captured as **rid 9** (512×256, bpp=1
palettized, `flags=0x1030027`, key `0xff00ff`) in the port native capture
(`runs/trace-studio-native/ingame`). Its **loaded palette is gray**:

```
0xff515861 = R81 G88 B97   0xff555c65 = R85 G92 B101   0xff515962 = R81 G89 B98
0xff4b525a = R75 G82 B90    0xff4d545c = R77 G84 B92    ...   (all R≈G≈B, blue-gray)
```

The port loads this sheet through the **same `ddraw_Dll.dll` SGL** retail uses (a
faithful decode — the SGL doesn't tint at load), so the **SGL-decoded palette
above IS the asset's effective palette**, and retail's SGL would decode the *same*
variant to the *same* gray. That is the solid leg of the argument.

⚠️ **What is NOT evidence:** a raw-byte scan of `iso\let\Wasser_NEU.lgr` (1459 B)
for RGB triples is **threshold-unreliable** — a strict gray test scored it
76-gray-vs-1-teal, a looser test scored every `wasser_neu_*.lgr` teal-dominant.
The `.lgr` is a `.let`-group palette in an unknown (not-plain-RGB) layout, so
scanning arbitrary byte offsets is noise. Decode it as the SGL does (or read the
loaded palette) before trusting any colour claim from the file bytes. There are
**10 variants** (`Wasser_NEU.lgr`, `Wasser_neu_1.lgr`, `wasser_neu_2..9.lgr`);
which one the port (and retail) actually load is not yet pinned — a seasonal /
weather variant select (`P2.cfg WEATHER=3`) could still be teal.

**∴ (leading hypothesis)** Both port and retail load a gray water palette and
retail turns it teal at runtime — so the fix is retail's water **re-tint /
lighting** pass, not a load fix. But the **variant-select** alternative (retail
loads a *teal* `wasser_neu_<n>`) is NOT yet excluded; the retail-loaded-palette
read below disambiguates.

## Retail INGAME capture — the terrain is a town-load BAKE (pm71)

The decisive experiment ran: a **retail INGAME native capture**
(`runs/trace-studio-native/retail-ingame`, the proven `new_game.seg.jsonl` replay
+ proxy, INGAME@339). It needed two tooling fixes (durable, see
[`native-trace-studio-capture.md`](native-trace-studio-capture.md) §retail-INGAME):
the `new_game.seg.jsonl` segtrace replay + `rng 0xC0FFEE` pin in `retail_capture.py`,
and a proxy `fs_force=0` knob — forcing the SGL `InitScreen` fullscreen→0 (or dims
→1280×1024) HANGS retail's town-load world-build, so the proxy must be a fully
transparent passthrough (native 800×600 fullscreen=1) and let the agent's
`force_windowed` do the windowing (identical to the proven no-proxy control).

What the capture shows about the in-game terrain render:

- `resid 7` is a **996×982 `bpp=4` (32-bit, non-palettized)** offscreen. Each
  INGAME frame is one big `StretchBitmapRect src=7 → dst(996,982)` (the terrain) +
  ~1070 small sim-sprite blits. So **retail composites the whole terrain ONCE into
  this 32-bit offscreen at town-load, then blits the offscreen per-frame.**
- A direct read of `resid 7`'s pixels (BGRA) at the water location (700,360) =
  **R90 G127 B131 — teal**; a histogram finds ~15 % teal (water), ~47 % green
  (land). The teal samples (86,121,123)/(88,128,132)/(83,123,128) match the
  finding's measured retail water (86,121,126). **The teal is BAKED into the
  offscreen.**
- The port's `--render-town` (`runs/trace-studio-native/ingame`) has **no** baked
  offscreen — its `rid 7` is the 1024² palettized LAND atlas and `rid 9` the gray
  512×256 water atlas, composited LIVE each frame. **No bake ⇒ the gray `.lgr`
  palette reaches the screen untinted ⇒ gray water.**

∴ The teal is introduced in retail's **town-load terrain bake** — the step the
port skips. (The port's loaded rid-9 palette is confirmed gray: mean RGB
(90.2, 95.8, 104.8), b_lift +14.6 — the ramp `0xff515861`/`0xff555c65`/… read via
`tools/trace_studio_native/read_palette.py`. Reproduced this session, validating
the reader.)

### Why the bake's tint op isn't pinned yet (and the next read)

The proxy hooks only the **secondary** surface's vtable (slots 15/24/25), so draws
INTO an offscreen (`SetRenderDest resid7` + the water-tile blits) are invisible —
confirmed: spanning presents 107..206 (SUBSCREEN→INGAME→post) shows **0 draws into
any offscreen**; `resid 7` is only ever a *snapshot* (already-baked) + a screen
`src`. So whether the bake is **(a)** the gray `.lgr` tiles drawn with a teal
`SetConstantColor`/lighting modulate, or **(b)** a teal water *asset* baded in, is
not distinguishable from this capture. To pin it, hook the bake directly via Frida:

1. **Hook the offscreen water-tile blit** — the terrain draw into `resid 7` at
   town-load. Read its `SetConstantColor`/blend + source palette. A teal const
   color ⇒ (a) modulate; white const + a teal source ⇒ (b) variant. (Candidate ops:
   `sgl_SetConstantColor` + MODULATE on water tiles; the terrain pass distinguishes
   water by type — cf. `worldrender_tile_type`, draw `0x586693`/`draw_layer`.)
2. **Hook the `.lgr` texture-load** (`--arc-file-trace` + the SGL decode) to read
   retail's *loaded* water palette directly — gray ⇒ (a); teal ⇒ a load-time
   recolor or (b) a teal variant (`wasser_neu_<n>`, `P2.cfg WEATHER=3`).
3. Or **extend the proxy to hook offscreen surface vtables** (not just the
   secondary) so the bake's draws are captured in the studio container.

### Port fix (interim, once verified)

Replicate retail's bake tint on the port's water tiles: an empirical gray→teal
transform from the loaded gray (≈81,88,97) to retail's teal (≈86,121,126) is
roughly **+5 R, +33 G, +29 B** (additive, not a darkening multiply — the per-channel
ratios exceed 1). Apply as a per-water-tile modulate/overlay in `worldrender`'s
terrain composite, then visually verify vs retail. Defer until the exact bake op
(above) is pinned, to avoid baking in a guessed transform.

## Tools / data

- **Retail INGAME capture:** `nix develop --command python3
  tools/trace_studio_native/retail_capture.py --session retail-ingame --anchor
  INGAME --input-trace traces/new_game.seg.jsonl --offset 6 --count 4` (writes
  `runs/trace-studio-native/retail-ingame`; teal `resid 7` inside).
- **Palette reader:** `tools/trace_studio_native/read_palette.py <cap.bin> [rid]`
  — lists palettized RES_TEX with mean RGB / blue-lift / teal% / gray%, or dumps
  one rid's full palette. Port water: `… ingame/sgltrace.bin 9`.
- Port loaded palette: rid 9 (512×256 bpp=1), gray, mean (90.2,95.8,104.8).
- Raw assets: `python3 tools/extract/cpr.py extract "<game>/p2arch0_eng.cpr" -o
  /tmp/water --pattern "*[Ww]asser*[Nn][Ee][Uu]*"` → `iso/let/Wasser_NEU.lgr`.
- Measured port water (565-era grab): `(80,92,96)`; retail `(86,121,126)`;
  retail baked `resid 7`: `(90,127,131)`.
