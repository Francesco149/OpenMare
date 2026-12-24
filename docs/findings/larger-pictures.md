# Larger pictures: which method, what it costs, how it fits into the renderer

Groundwork of 2026-12-24 for step 5 of [`../plans/gpu-renderer.md`](../plans/gpu-renderer.md). Tools: `loader/tools/pictures/`. The contact sheets show pictures of the game, so they are not in the repo.
**In the loader since the same day**: [`loader/docs/display.md`](../../loader/docs/display.md) "Larger pictures" says how; what became of the recommendation: "As built" below.

**Verdict.** A small convolution network, run as an ordinary D3D11 compute shader on the player's card while he plays, turns the game's art into something that looks drawn for the larger size: dither goes, edges and window bars become
clean, colours stay. No tool to run first, no cache on the disk. The published network that suits this art best is `realesr-general-x4v3` (BSD-3-Clause, 2.4 MB). It is quick enough for real graphics cards and too slow for integrated ones, which keep the cubic curve for now: a copy with a fourteenth of the
arithmetic, taught by it on free pictures, runs there but is **not good enough yet**. How the pictures are cut, padded and joined matters as much as the network: see "Joins".

## What was compared, and on what
- **Pieces**: 55 pictures from the archives (`sample.py`: houses in summer and snow, walls, gate in three parts, tiles, trees, people of 10 to 25 pixels, ships, smoke, fire, sea map, panel, frames, buttons, icons, rooms).
- **Whole frames**: recorded games, each frame with every call, picture and palette (`record.sh`, a variant of `display/mirror/record.c`), drawn again by `scene.py` at N times the size with the loader's formulas. At N = 1 its result is the game's
  picture, bit for bit, in all 35 frames recorded (town in winter, thaw, summer; sea map; windows).
- **Reading the archives** (`aim.py`): `.aim` is a record of type 34 (8 bits, palette of 256, 2,988 files), 33 (32 bits, 79), 22 (24 bits, 305), 26 / 30 (JPEG, 37, not read); packed with the same bit stream as `src/p3/manual/lzss.c`.
  The key is magenta, whatever the palette's fourth byte says. Snow on a house is a picture of its own (`schnee_*_1..4`), not a palette.

## Methods
Multiplications: per pixel of the game's picture. "Look" is a judgement by eye at 3:1 and more.

| method | licence | mult. | look on this art |
|---|---|---|---|
| repeated pixel (today at N) | | 0 | blocks, dither in full |
| cubic (today in the zoomed town) | | 0.0001 M | soft, dither as coloured blotches |
| xBR (ffmpeg's) | LGPL; Hyllian's shader MIT | small | made for drawn sprites: turns dither and texture into worms |
| ArtCNN C4F32 DS | MIT | about 0.05 M | brightness only: edges good, colour dither stays |
| ArtCNN R8F64 | MIT | about 0.9 M | as above, sharper |
| SPAN x4, official | Apache-2.0 | 0.43 M | trained on clean photographs: sharpens the dither |
| realesr-animevideov3 | BSD-3 | 0.62 M | clean, but draws outlines round every tile of a roof |
| **realesr-general-x4v3** | BSD-3 | 1.21 M | **dither gone, roofs, bars and masonry clean; takes some grain from sea map and bare walls** |
| the same mixed 1 : 1 with its "wdn" twin | BSD-3 | 1.21 M | a little more grain, a little more dither left |
| Rybu (Compact) | CC0 | 0.62 M | invents grit |
| PBRify SPAN V4 | CC0 | 0.43 M | second best: dither gone, rough grain on everything, good on stone and wood, dirty on people and plaster |
| HDCube Compact x2, ModernSpanimation x2 | CC-BY 4.0, MIT | 0.60, 0.73 M | the first keeps the dither, the second smears |
| PBRify RPLKSRd V3 (heavy) | CC0 | 7.4 M | not better than realesr-general here |
| PBRify V4 DAT2 (heavy) | CC0 | 11.3 M | fine detail, but the dither becomes detail too |
| GTAV dither RGT-S, AoMR MoSR (heavy) | CC-BY 4.0 | 9.7, 4.3 M | the first looks good on the one dithered house, but its run was not dependable (see "Open"); the second leaves worms |
| small copy, 32 features, 8 layers (`train.py`, one short run) | ours | 0.088 M | edges between cubic and its teacher; **strong dither stays** |

Left out for their licence: AnimeJaNai, UltraSharp V2, ClearReality (non-commercial), 4x-SGI (GPL, made for just this kind of art), xBRZ and FSRCNNX (GPL / LGPL). Not tried: ScaleFX, MMPX, FSR 1, the vendors' own upscalers, diffusion models.

**So the ceiling is not above the small ones.** The heavy models have more to say about texture, but none knows better what is dither and what is masonry; with 11 times the arithmetic none was preferred over realesr-general in any row of the sheets.

## What a machine can check
`check.py`, N = 2, median / worst over the pieces. colour: drift of a picture's mean; patch: drift around a pixel (99 % below); frames: how much more the large picture changes from one frame of an animation to the next (bee-keeper, tree, clerk; the game = 1).

| method | colour | patch | per pixel | frames |
|---|---|---|---|---|
| repeat | 0.0 / 0.0 | 0.0 / 0.0 | 0.0 / 0.0 | 1.00 1.00 1.00 |
| cubic | 0.1 / 0.9 | 1.3 / 5.9 | 7.3 / 15.1 | 0.96 0.87 0.97 |
| xbr | 0.8 / 3.0 | 4.2 / 7.2 | 10.3 / 18.4 | 1.03 1.05 0.94 |
| small-x4 | 0.2 / 0.7 | 2.0 / 3.6 | 7.8 / 14.6 | 1.16 0.95 1.03 |
| realesr-general-x4 | 0.1 / 1.2 | 2.4 / 6.9 | 9.8 / 23.0 | 1.23 1.13 1.06 |
| realesr-mix50-x4 | 0.1 / 1.1 | 2.2 / 7.1 | 9.9 / 22.8 | 1.21 1.27 1.06 |
| realesr-anime-x4 | 0.2 / 1.2 | 2.8 / 5.0 | 9.7 / 21.2 | 1.25 1.41 1.05 |
| pbrify-span-x4 | 0.3 / 1.1 | 2.6 / 5.3 | 8.8 / 25.3 | 1.23 1.16 1.07 |
| span-x4 | 0.0 / 0.8 | 1.2 / 7.3 | 5.3 / 11.6 | 1.45 1.65 1.40 |
| artcnn-c4f32-ds | 0.2 / 2.0 | 1.6 / 6.8 | 6.5 / 11.3 | 1.34 1.59 1.20 |
| pbrify-rplksr-x4 | 0.1 / 2.6 | 1.8 / 10.8 | 9.2 / 21.3 | 1.18 1.08 1.09 |
| pbrify-dat2-x4 | 0.1 / 0.6 | 1.4 / 4.4 | 7.6 / 19.7 | 1.17 1.29 1.05 |

Outline and area: 0 pixels tipped over and at most 0.5 % of area gained, the same for all. At N = 4 the numbers are the same within 0.3, frames 1.1 to 1.3 for realesr-general.

- **Colour**: with `settle` (difference between the game's picture and the reduced result, blurred by 1.5 pixels, added back) the mean stays within 1.2 of 255. An exact reduction to the original is not wanted: it would bring the dither back.
- **Outline**: no pixel tips over, whatever the network, because the outline does not come from it. Summer and winter house: the outlines differ in 1.4 % of the small picture's pixels and in 1.8 % of the large one's.
- **Flicker**: a convolution gives the same answer for the same surroundings wherever they lie, so what stands still stands still, exactly. What moves changes 6 to 23 % more than in the game. Networks with windows (DAT, RGT) have no such guarantee.
- **Half floats** for weights and values: realesr-general differs from torch by 0.2 of 255 on average, 1.9 at most.

## Joins
| where | what goes wrong | what works |
|---|---|---|
| ground tiles, 34 x 21 rhombs | one by one, each tile's edge is made without knowing its neighbour: a net of seams over the water. Steps across tile borders against steps inside: game 1.32 to 1.38, tile by tile **1.75 to 1.80**, with copies of itself around each tile no better (1.85 to 1.96) | **enlarge the finished ground as one picture**, before the light map is multiplied: 1.32 to 1.42. The ground stands still: of 2,591 tiles in view 11 (surf) change |
| houses | drawn in columns of 17 pixels from one picture | the piece is the union of rectangles that touch on the sheet *and* are drawn with the same shift |
| sheets of figures and tiles | neighbours on the sheet leak in | a piece never sees the sheet around it; its surroundings are made up |
| behind an edge | magenta or black bleeds into the rim | colours are spread outwards ring by ring, 12 pixels, before the network |
| walls, gates, towers that meet | an opening where two soft edges meet | at the picture's own border colour and coverage go on, so the border stays full; a hairline remains in places |
| frames of windows | a joint every 50 pixels | a part drawn beside itself gets itself as surroundings; joints between *different* parts remain faintly visible: those parts keep the cubic curve |

**Outline.** The key gives only yes or no. Coverage at N comes from a very small network of its own (`train_edges.py`: 16 features, 4 layers, learnt from outlines whose large form is known), used as (1 + f(a) - f(1 - a)) / 2: what one side gets the other loses.
It straightens the 2 : 1 slopes that the arithmetic version (`pictures.coverage`, blur and steepen) leaves wavy. Ropes one pixel wide stay a little knotted.

## Cost
A town of 1280 x 1024 (measured in the recorded frames): 340 to 410 pieces, 0.8 to 0.95 million pixels of world, 0.3 of interface, 1.0 of ground; with surroundings about **3.2 million**. The sheets they come from hold 9 to 15 million:
enlarging whole pictures, or the whole archive, is wasted work. New pieces while playing: 0.06 million between two moments in the same town, 0.7 to 1.3 for another town or season.

`loader/display/net.hlsl` (cs_5_0, texture arrays of half floats, weights as constants), D3D11 through DXVK under wine, on an Intel UHD 630 that the desktop was using too. The others are **estimates**: the UHD reached 23 % of its peak, the same share is assumed.

| | UHD 630 (measured) | Steam Deck (est.) | RTX 5060 (est.) |
|---|---|---|---|
| multiplications a second | 0.041 to 0.054 T | 0.18 T | 2.2 T |
| realesr-general, 1.21 M | 0.034 million pixels a second; a town in 94 s | 0.15; 21 s | 1.8; 1.8 s |
| small copy, 0.088 M | 0.55; 6 s | 2; 1.6 s | 25; 0.13 s |
| outlines, 2 x 0.017 M | 2.3; 0.7 s | 8; 0.2 s | about 100 |

For comparison, torch on an RX 7800 XT: realesr-general 3.7 million pixels a second. 16-bit arithmetic (`min16float`) changed nothing under DXVK on the UHD; on Windows' own driver not tried. The shader is a first version.

**Memory on the card**, R8G8B8A8: pieces of a town 1.2 million pixels x 4 x N²: 19 MB at 2, 43 at 3, 77 at 4. The ground needs none: it lies in the scroll buffer's own target. Weights: 2.4 MB and 25 KB.

## The small copy: a first run
`train.py`: the layers of the published network (SRVGGNetCompact) with 32 features and 8 layers in the place of 64 and 32. Material: 2,405 renders and photographs of Poly Haven (CC0, public API), made small, sharpened, reduced to 24 to 256 colours
with error diffusion, as the game's pictures once were; wanted is the answer realesr-general gives to the same input. No picture of the game was used, so the weights could be published.

Result of 5,000 steps of 16 pieces of 72 x 72, on a processor (the card was taken by other work): mean distance to the teacher 3.5 of 255, still falling slowly. On the game's art it sharpens edges and calms light dither; on the houses with strong
dither it does nothing of what the teacher does. Whether more steps or more layers are missing is not known. Next try, in this order: the same net with 100,000 steps of 32 on a card; 48 features and 12 layers (0.28 M); a smooth curve in the place of the repeated
pixel that the network's answer is added to (the repeated pixel brings the dither in and has to be unlearnt).

The **outline network** needed no more than such a run (8,000 steps of 64). It is in the repo as half floats, `loader/display/weights/edges16.net`; the weights of the small copy were not kept.

## Recommendation
Enlarge **on the card, in the background, while playing**, with **realesr-general-x4v3 unchanged**, on cards that do a town in 30 seconds or less; keep results in the card's memory only. Slower cards keep the cubic curve, and get the outlines, until a small network is good enough.

Against a tool that runs once over the archives: that needs a step before playing, about 12 GB for all pictures at 4 times (190 million pixels in the 8-bit `.aim` alone, most never seen), its own list of names, sizes and palettes, and it cannot know the ground
as one picture. The shader needs a few seconds after a town is entered (what is in the middle of the view first), and nothing from the player.

Slow cards lose less than it seems: laptops with integrated graphics and the Deck mostly have screens on which N is 1, and there larger pictures only show in the zoomed town.

**1. Networks.** Colour: SRVGGNetCompact, 3 channels in, 64 features, 1 + 32 + 1 convolutions of 3 x 3 with PReLU, 48 channels out, shuffled to 4 x 4 pixels, plus the pixel itself. Outline: 1 in, 16 features, 1 + 4 + 1, ReLU, 16 out, run twice
(a and 1 - a). Weights as half floats in the order `net.hlsl` reads (`export.py`, `edges.py`): 2,427,760 and 24,560 bytes, as a resource in `winmm.dll` or a file beside `settings.ini`. Always computed 4 times as large, averaged down to N = 2, resampled by area for 3.
Licence: the BSD-3 notice of Real-ESRGAN goes into the release; the outline network is ours. Speed: at the first start one sheet is timed and remembered with the card's name, as `slow-card` is.

**2. Pieces** (`mirror.c`, where `source` and the call are known). Key: picture, version, palette, rectangle. For each call of a town, map or window: rectangles of the same picture that touch and have the same `dx - sx`, `dy - sy` in this frame are one piece
(`pictures.pieces`); a piece that grows (a house coming into view) is made anew. A palette change raises the version as today, so season and owner's colours are simply other pieces; there is no enlarged index picture.

**3. Preparation, a shader**: palette and key resolved to R G B and coverage; colours spread 12 pixels outwards from the edge; the piece's own border repeated, or the piece itself where it is drawn beside itself.

**4. Work in slices.** Pieces are packed into sheets, reckoned here with 256 x 128 small pixels (a block of ground needs 324 x 324); a layer of 64 features is four dispatches, a sheet 133 for the whole network: estimated 0.14 ms each on an RTX 5060 (18 ms a sheet), 1.7 ms on a Deck, 7 ms measured on the UHD 630. A network may stop after any dispatch and go on in the next frame. After the frame has been shown, as many as fit into a budget measured with
timestamps (4 ms at 60 frames a second: a quarter of the card, so a town is complete on an RTX 5060 after about 7 seconds, on a Deck after 90; on a loading screen the whole card). Order: what is in view and largest first, ground before houses, then people, then the interface.

**5. Last step, a shader**: average, `settle`, clamp, coverage; result into a texture array R8G8B8A8, pages of 2,048 x 2,048, least recently used out. 128 MB, 256 MB if the card has 4 GB. 11.0 allows no buffer that large, a texture yes.

**6. Drawing** (`mirror.hlsl`). `Op` gets the place of the large picture, as `glyphs` for letters. Where there is one, `s` is its pixel at `q * N + sub`; KEY becomes `(s a + d (255 - a)) / 255`, BLEND stays. Until it is there: the cubic curve,
not the repeated pixel, so that the change is small; no fading needed. Stretched blits read the large picture too.

**7. Ground.** The scroll buffer is drawn at scale 1 without the light map, kept, enlarged in blocks of 256 x 256 with **34 pixels** around (as far as the network sees, so blocks meet exactly; the test enlarged it in one go), wrapped as the ring is; that makes the first million pixels 1.6; the light map is multiplied afterwards at N, with its smooth step taken at the large pixel.
A block is dirty when a tile in it is drawn; while scrolling that is a strip a frame.

**8. The zoomed town** exists at scale 1 today (`world_at`). It needs a target of scale S = min(4, ceil(zoom x N)): the view shrinks as the zoom grows, so its size stays near that of the screen, at most (1 + 1 / (zoom x N))² times it. Then the wheel shows new detail
up to 4 times, and beyond that `world`'s curve.

**9. Checks.** `renderer = check` compares at scale 1 and must go on: with larger pictures the large screen no longer equals the small one, so `check` runs with them off (as `card_plain`), and a test mode compares each finished piece, reduced, against
the original with the limits of the table above. A setting `[display] pictures = auto | off`.

**Stays as it is:** letters (`mirror_font.c`), both minimaps and charts written pixel by pixel, films, ripples, fills and lines, masks (`E_PAL_MASK`), rain and snow, smoke (its colours and coverage look torn when they are enlarged apart) and the parts of window frames: cubic curve.

| step | what is seen after it |
|---|---|
| 1. `net.hlsl` in the loader, one sheet, right against `export.py`'s numbers and **timed on the RTX 5060**: the estimate above decides about the rest | nothing |
| 2. pieces, preparation, last step, `Op` with a large picture: world without ground, N = 2 to 4 | houses, trees, people |
| 3. ground as one picture | no seam, clean water and paving |
| 4. zoomed town at scale S | detail under the wheel |
| 5. interface, rooms, sea map | the rest |

## As built (2026-12-24)
`loader/display/fine.cpp`; how it hangs together: [`loader/docs/display.md`](../../loader/docs/display.md) "Larger pictures". What turned out otherwise than planned above:

| planned | built, and why |
|---|---|
| RTX 5060: 1.8 million pixels a second (estimate) | 2.2 to 2.8 measured |
| a town: 3.2 million pixels | 7 to 9: people, trees in the wind and water have hundreds of steps, each a piece |
| piece known by picture, version, palette, rectangle | by a hash of the content: a version changes with every upload, and everything would be made again after a loaded game |
| shadows stay | outlines of their own: beside clean figures their steps stood out. The network for colours has nothing to say about black |
| ground in the scroll buffer's target at scale N | in squares by their place on the map, in the pages: scrolling back finds them again |
| until it is there the cubic curve, no fading | mixed for 250 ms: a whole house that changes in one picture is seen |
| pages 4 times as large | 2 times for scale 2: a quarter of the room; zooming in makes the larger ones |
| `net.hlsl` as it was | 5 variants, each layer in dispatches of 16 channels |

**The weights**: `loader/display/weights/pictures.net`, sha256 `184b5b0105d40ba9feee4235b82439d964604b00ad7d09950ae168ceb14dd6e6`, made by `export.py` from <https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesr-general-x4v3.pth>, sha256 `8dc7edb9ac80ccdc30c3a5dca6616509367f05fbc184ad95b731f05bece96292`
(made once more from the download: the same bytes). `make` puts it and `edges16.net` into one file, `openmare\pictures.dat`: in the DLL it would be in the player's zip twice.

Mistakes worth remembering: a hash over an upload has to leave out the bytes that fill it up (every house was new with every upload, and the work never ended); a budget taken from the time between two pictures grows when the card falls behind; a sheet must not be cut out while a frame is half drawn (black ground);
`sgl_AddClipRect_4i` takes left, top, right, bottom.

## Open
- Movement was judged from bursts of 14 pictures, not by a person at the screen.
- Bare walls and the sea map lose grain. If that disturbs: a little of the game's own grain back, `settle` with a smaller blur, needs no other network.
- A small network that is good enough for integrated graphics.
- Speed on AMD and Windows' Intel driver. NVIDIA's makes its programs of the shaders in about a second, at the start.
- Battles, siege, storm and the 37 JPEG pictures were not looked at. Night was not found.
- On a card that other programs were using, torch returned some wrong pictures without an error (noise, blur). The small networks were run again on a processor and the tables and sheets made from that; PBRify V4 and RGT-S were not. The shader's results should be checked for that in the test mode.
