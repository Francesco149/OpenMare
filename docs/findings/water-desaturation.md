# Coastal water renders desaturated gray vs retail's teal (pm68b → pm70)

> **Status (pm70, 2026-06-20):** partially bisected. The port's **SGL-decoded
> loaded** water palette is unambiguously gray, and it loads through the same
> `ddraw_Dll.dll` SGL retail uses — so the leading hypothesis is **retail re-tints
> the water teal at runtime** (the unported pass). NOT a 565 artefact (the
> port-wide 565 is separately FIXED, see
> [`render-565-quantization.md`](render-565-quantization.md)). Now the top open
> fidelity item for the in-game scrollmap. **Caveat:** the raw-`.lgr` byte scan is
> UNRELIABLE (threshold-flips gray↔teal — the `.lgr` palette isn't plain RGB
> triples), so the "asset is gray" leg rests on the SGL-decoded loaded palette,
> NOT the byte scan; and *which* of the 10 `wasser_neu_*.lgr` variants is loaded
> is not yet pinned. The decisive read is retail's loaded rid-9 palette (below).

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

## Next session — find the re-tint pass

Candidates for *where* retail tints the loaded water sheet teal (gray→teal is a
hue shift + slight saturation/lightness, roughly `+0 R, +30 G, +30 B`):

1. **A per-sheet runtime recolor** like the minimap's `FUN_0059ca00` (Lock +
   per-pixel poke) — search for a load-time pass that rewrites rid-9's palette or
   pixels after the SGL decode. The minimap LUT-recolor path (`this+0xc4`,
   `FUN_0059ceb0`) is a known precedent for runtime recolor in this engine.
2. **A per-blit constant-color / modulate** at terrain-draw time — `sgl_SetConstantColor`
   + a MODULATE blend on the water tiles only (the terrain pass distinguishes
   water tiles by type; cf. `worldrender_tile_type`). Check whether retail sets a
   teal constant color around the `wasser_neu` blits in the terrain draw
   (`0x586693` / `draw_layer`), which the port's distiller bakes as `key=0`.
3. **A seasonal/weather variant** — `P2.cfg WEATHER=3`; the minimap had
   `_Winter_<s>` variants. Check if retail loads a *different* `wasser_neu_<n>`
   (the numbered `.lgr` variants 1–9) keyed on season/weather that is teal.

Decisive experiment: a **retail INGAME native capture** (proxy + the proven
`new_game.jsonl` replay) → read retail's loaded rid-9 palette. If retail's loaded
water palette is teal, the tint happens *at/before load* (variant select or a
post-decode recolor); if it's gray like the port's, the tint is *per-blit*
(constant-color/modulate at draw time) — that disambiguates 1/2 vs 3.

## Tools / data

- Port loaded palette: `tools/trace_studio_native/sgltrace.py` Container over
  `runs/trace-studio-native/ingame/sgltrace.bin`, rid 9 (512×256 bpp=1).
- Raw assets: `python3 tools/extract/cpr.py extract "<game>/p2arch0_eng.cpr" -o
  /tmp/water --pattern "*[Ww]asser*[Nn][Ee][Uu]*"` → `iso/let/Wasser_NEU.lgr`.
- Measured port water (565-era grab): `(80,92,96)`; retail `(86,121,126)`.
