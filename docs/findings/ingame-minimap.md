# In-game minimap — the panel's top widget (M2 dynamic widgets)

The first of the three **dynamic** panel bands deferred by the static-chrome
milestone (see [`ingame-ui-frame.md`](ingame-ui-frame.md) "What is NOT in the
static frame"). This doc is the RE survey behind the eventual minimap port; the
**projection is confirmed**, the **exact scale/crop/centering and color source
are still open** (best nailed from the engine's builder function — see "Next").

Ground truth: retail `anchor_INGAME` @ 1280×1024
(`runs/geom-dump/frames/anchor_INGAME.bmp`); offline prototype +
comparisons in `runs/minimap/`.

## The three dynamic panel bands (top → bottom)

Cropping the panel (x≥996) below the 42px top bar shows three sub-views the
static `GAMESCREEN0` anims do **not** cover (`runs/minimap/panel_upper.png`):

1. **Minimap** — a carved-framed map at the top of the panel (this doc).
2. **Tool-button row** — a single row of ~9 icon buttons (coin/number, anchor,
   ships, convoy, build, options, …) on a carved bar, just under the minimap.
3. **Carved detail square** — the large concentric-beveled empty wood square
   below the button row (the town-detail / context sub-view; empty when nothing
   is selected).

## The minimap is an ISO-FLATTENED, downscaled terrain render — CONFIRMED

The panel minimap is **the same `.town` layer-0 terrain grid the main view
renders, in the same isometric projection, scaled down** — *not* a north-up
top-down grid. Confirmed by an offline shape-match:

- Rendered town 0's grid with `tools/analyze/town_preview.py` (which walks the
  grid with `FUN_00590f30`'s exact iso formula: `x = col*34 + (row&1)*17`,
  `y = row*11`), scaled it to the minimap band, and stacked it under the retail
  minimap crop (`runs/minimap/minimap_proj_cmp.png`, `mm_compare.png`).
- **The structure corresponds**: the coastline along the top, the water inlet
  immediately right of the town, the gray town cluster upper-centre, and the
  zig-zag road network all land in the same relative positions. A north-up
  top-down projection would not produce this layout.
- Consistency check: the minimap's **viewport box is an axis-aligned rectangle**
  (`runs/minimap/minimap_band.png`), which is what the iso/screen-space visible
  region projects to — another point for iso-flattened over north-up.

So the minimap render is: `iso_project(grid cell)` → scale/crop into the band →
recolor to the minimap palette → overlay the viewport rectangle.

## Carved frame — karte-border anims 59–62

`[GAMESCREEN0]` names four border anims (`screenGame.ini`):
`LinkerRandKarte=59 RechterRandKarte=60 ObererRandKarte=61 UntererRandKarte=62`.
Their `[ANIMn]` defs:

| key | anim | role | Size (w×h) | TexList/frame |
|-----|------|------|-----------|---------------|
| LinkerRandKarte  | 59 | left edge   | 9×204  | tex 20 frame 0 |
| RechterRandKarte | 60 | right edge  | 10×204 | tex 20 frame 1 |
| ObererRandKarte  | 61 | top edge    | 260×11 | tex 21 frame 0 |
| UntererRandKarte | 62 | bottom edge | 260×12 | tex 21 frame 1 |

The **260** width matches the measured map-content width in the retail frame
(~262 px, x≈1011..1273). The **204** height does **not** match the measured
map-content height (~136 px, y≈51..187) — so either the map content is
letterboxed inside a taller frame, or these anims are a baseline the 1280 layout
overrides. Unresolved; pin it alongside the scale (below).

## Colors (sampled from retail, `runs/minimap/`)

The minimap is **blended/averaged**, not flat per-tile-type fills (gradients
within land and water), consistent with a downscale of a per-tile-colored
buffer. Dominant samples from the minimap interior:

| feature | sampled RGB | hex |
|---------|-------------|-----|
| water (shallow) | (43,126,190) … (31,125,188) | #2b7ebe |
| water (deep/coast) | (0,72,65) | #004841 |
| land (dark) | (28,93,25) | #1c5d19 |
| land (mid) | (61,89,31) | #3d591f |
| town shadow | (57,52,45) | #39342d |
| road | tan ~(168,158,128) | #a89e80 |

The offline prototype (`runs/minimap/mm_proto.png`) recolors `town_preview`'s
category output to this palette and reproduces the retail *look* — but the
exact per-tile color source (averaged sprite texel vs a baked category table) is
unconfirmed.

## What's NOT yet nailed (the geometry gap)

Stacking the prototype under retail (`mm_compare.png`) shows the projection is
right but the **scale / crop / centering differ**: retail shows more water to
the north and a shorter vertical extent than a fit-to-box render of the whole
grid. Working hypothesis: the engine renders at a **fixed pixels-per-tile,
centred on the town centre** (`.town` trailer centre row 67 / col 74, see
[`save-load.md`](save-load.md) "LIVE GROUND TRUTH"), then **crops** to the band
— not a fit-the-whole-grid scale. This is the main thing the builder function
will settle.

## Next — find the builder function (then port)

The authoritative answer to scale/crop/centering **and** the color source is the
EXE function that fills the minimap. Static hunting is broad (≈56 functions
reference both grid dims `+0xc314/+0xc318`); do it **live** instead: in-game,
find the function that writes the small minimap texture (hook texture
lock/`UpdateSurface` on a ~260×136 surface, or watch writes keyed off the world
grid `DAT_006e51ac+0xc308`). That nails:

1. pixels-per-tile + the centre/crop rule (the geometry gap above),
2. the per-tile → color mapping (table vs averaged texel),
3. update cadence (built once per town-load, or per frame),
4. the viewport-box derivation.

Then port: an offline-validated recipe first (extend `town_preview` /
`runs/minimap/`), then the live `src/` renderer into the panel band, then a
port|retail|diff atlas to the feed for human sign-off.

> 📍 Survey only — no `src/` yet. Projection reuses `tools/analyze/town_preview.py`
> (iso walk of `FUN_00590f30`). Frame anims 59–62 in
> `runs/ui-frame/scripts/screenGame.ini`. Artifacts: `runs/minimap/`.
> Related: [`ingame-ui-frame.md`](ingame-ui-frame.md) (static chrome, the other
> panel bands), [`save-load.md`](save-load.md) (grid + centre ground truth).
