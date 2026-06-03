# In-game minimap — the panel's top widget (M2 dynamic widgets)

The first of the three **dynamic** panel bands deferred by the static-chrome
milestone (see [`ingame-ui-frame.md`](ingame-ui-frame.md) "What is NOT in the
static frame"). The **display pipeline is now fully RE'd from a live trace**
(`tools/frida_capture.py --minimap-trace`, pm30): the two engine functions, the
surface sizes, the panel position, the marker projection, and the viewport box
are all pinned and **visually confirmed** against retail
(`runs/minimap/mm_decoded_annot.png`, pushed to the feed). The one remaining
open is the **origin of the 272×155 source bitmap** (`grid[+0xc32c]`) — see
"The one open hop".

Ground truth: retail `anchor_INGAME` @ 1280×1024
(`runs/minimap/blit-trace/frames/anchor_INGAME.bmp`); live trace in
`runs/minimap/blit-trace/minimap_blit.jsonl` + `runs/minimap/build-trace/`.

> **Supersedes the pm29 survey model.** pm29 called the minimap "an iso-flattened,
> downscaled **live** `.town` terrain render" (a per-tile iso walk). That is the
> right description of *what the picture looks like* but the **wrong mechanism**:
> the display path does **no** per-tile walk. It **stretches + LUT-recolors a
> pre-rendered 272×155 source surface** (`grid[+0xc32c]`) — a single blit, once,
> at town-load. The iso-style imagery lives inside that 272×155 source; whether
> *it* is a live iso render or a loaded asset is the one open hop below. The
> marker overlay (towns/ships) is the only per-frame dynamic part, and it
> projects with a **rectilinear** grid formula, not an iso one.

## How it was found

`--minimap-trace` hooks the five EXE-side SGL thunks that compose the panel —
`DrawBitmapRect` (`FUN_004bb330`), `StretchBitmapRect` (`FUN_004bba80`),
`FillSolidRect` (`FUN_004bb430`), `SetRenderSource` (`FUN_004bb9c0`),
`SetRenderDest` (`FUN_004bb9b0`) — and, while in-game (or from a `--minimap-
trace-from-frame N` window that catches the town-load build), logs every
blit/fill whose dst lands in the right panel (`dst_x ≥ 980`) **or** that is
issued while the active render dest is an offscreen RT. Each event carries its
issuing **return address** (the EXE draw routine), the bound source surface +
its dims, and the active dest. That return address is what pinned the two
minimap functions directly; no static xref hunting.

## The minimap surfaces (token values are run-specific heap ptrs; **sizes** are stable)

| surface | size | role |
|---------|------|------|
| `grid[+0xc32c]` | **272×155** 32-bit | **source** — the iso-style overview. Never a blit dest / `SetRenderDest` target ⇒ filled by a **non-blit** path (open hop). |
| temp (`this[0x25]` working) | **257×226** | stretch+recolor target; alloc'd `FUN_004bb2a0(grid_w*2+1, grid_h, flag)`; LUT-remapped in place |
| displayed (`this[0x25]`) | **257×226** 32-bit | the surface composited to the panel each frame |

`257×226 = (grid_w*2+1) × grid_h` with **grid_w=128, grid_h=226** (live
`scrollmap_geom`: `DAT_006e51ac+0xc314 / +0xc318`). So the minimap's native
size is **derived from the world grid**, not a fixed constant.

## Build — `FUN_0059ceb0` (once, at town-load / grid change)

`__thiscall`, `this` = the minimap widget object. Pseudocode (Ghidra
`docs/decompiled/by-address/59ceb0.c`):

```c
this[0x29] = grid_w*2 + 1;                 // = 257   (DAT_006e51ac+0xc314)
this[0x2a] = grid_h;                        // = 226   (DAT_006e51ac+0xc318)
this[0x25] = sgl_alloc(257, 226, 0);        // render surface
if (grid[+0xc32c] != 0) {                   // the 272×155 source bitmap
    temp = sgl_alloc(257, 226, 0x5000010);  // 8-bit working surface
    SetRenderDest(temp);
    StretchBitmapRect(src=grid[+0xc32c] 272×155 → temp 257×226);   // 0x59cfc0
    lock(temp);
    for (p in temp pixels) *p = this->lut[*p];   // LUT recolor; lut = this+0xc4 (256 B)
    unlock(temp);
    SetRenderSource(temp);
    SetRenderDest(this[0x25]);
    DrawBitmapRect(temp → this[0x25], 1:1);       // 0x59d041
    free(temp);
}
// if (this[0x25] dims) > (display dims this[0xb], this[0xc]) → extra downscale
```

So: **272×155 source → stretch to 257×226 → recolor through a 256-entry LUT
(`this+0xc4`) → that's the displayed surface.** The LUT byte-remap (`*p =
lut[*p]`) is why the palette in the panel differs from the raw source — the
sampled minimap colors (water/coast/land/road/town) are the *LUT outputs*, not
the source texels.

## Draw — `FUN_0059c590` (every frame)

`__thiscall`, `this` = minimap widget. Order:

1. **Composite** the displayed surface to the panel:
   `DrawBitmapRect(0,0, this[0x98], this[0x9c], this[0xa4], this[0xa8])` →
   **dst (1021,42), size 257×226** (1:1, no scale).  *(0x59c68f)*
   - optional 2nd composite from `this[0xc0]` if non-zero (overlay surface).
2. **Viewport box** — `SetConstantColor(0xff646464)` (gray RGB 100,100,100),
   then 4× `FUN_004bd680` (a draw-line helper) between corners
   `(this[0xac],this[0xb0])` and `(this[0xb4],this[0xb8])`.
   Live: **61×91 box at (1139,90)** → corners (1139,90)–(1200,181). *(0x4bd6xx)*
3. **Markers** — walk the object list at `DAT_006e2d50` (`node = *(node+0x30)`).
   For each node, project its world position to the minimap and draw a **3×3
   dot** (`FillSolidRect`, per-node color `*(node+0x34)`):  *(0x59c818)*
   ```c
   mx = this[0x98] + 1 + (this[0xa4] * 2*worldX) / (grid_w*2 + 1);  // ≈ 1022 + 2·col
   my = this[0x9c] + 1 + (this[0xa8] * worldY) / (grid_h - 1);      // ≈   43 + row
   ```
   i.e. **rectilinear: ~2 px per grid column, ~1 px per grid row.** (If
   `*(node+0x3a)!=0`, a 2nd gray dot, gray level `*(this+0x1c8)`.)

The 3 live markers (1160,89),(1062,89),(1068,85) overlay retail's own town dots
1:1 in `mm_decoded_annot.png`; the red viewport box lands over the camera's
visible region; the green composite rect and blue carved borders align with the
wood frame — **all confirmed visually**.

## Minimap widget object layout (offsets off `this`, from FUN_0059c590/ceb0)

| off | field |
|-----|-------|
| `+0x14 / +0x18` | panel origin x / y (1021 / 42) used for the clip rect |
| `+0x2c / +0x30` | panel extent w / h (→ clip 257 / 226) |
| `+0x94` | bound **source** handle for the composite (the displayed surface) |
| `+0x98 / +0x9c` | composite **dst** x / y = **1021 / 42** |
| `+0xa4 / +0xa8` | composite **size** w / h = **257 / 226** |
| `+0xac / +0xb0` | viewport-box corner-1 x / y (1139 / 90) |
| `+0xb4 / +0xb8` | viewport-box corner-2 x / y (1200 / 181) |
| `+0xc0` | optional 2nd overlay source (0 here) |
| `+0xc4 … +0x1c4` | **256-byte recolor LUT** (palette index → display index) |
| `+0x1c8` | marker secondary-dot gray byte |
| `+0x25` | displayed render surface handle |
| `+0x29 / +0x2a` | native render dims (257 / 226) |
| `+0x0b / +0x0c` | display dims (for the optional extra downscale) |

World grid object = `DAT_006e51ac`: `+0xc314` grid_w (128), `+0xc318` grid_h
(226), `+0xc32c` the 272×155 source bitmap, `+0xc32c` set during world/town
load.

## Carved frame — anims 59–62 (RESOLVED: interior is 204 tall)

The carved border anims (`FUN_004ad829` chrome blitter, `[GAMESCREEN0]`
`*RandKarte=59..62`) land at: top **260×11 @ (1020,42)**, left **9×204 @
(1020,53)**, right **10×204 @ (1270,53)**, bottom **260×12 @ (1020,257)**. So
the frame interior is **~204 px tall** (y 53→257) — this resolves pm29's "204
height doesn't match the ~136 content" puzzle (the earlier 136 measurement was
wrong; the 257×226 minimap surface fills the 204-tall framed area, top-clipped
by the border).

## The one open hop — what fills `grid[+0xc32c]` (the 272×155 source)

`grid[+0xc32c]` (272×155, 32-bit) is **never a blit dest and never a
`SetRenderDest` target** in the whole capture — so it is *not* produced by the
five SGL blit/fill primitives. It is either:

- a **loaded asset** (an authored sea-map overview — the fixed Hanseatic world
  map; `[SEAMAP0] BGTexFile=images/hauptscreene.bmp` is the named candidate, but
  the extracted `images\HauptscreenE.bmp` is **246×210 8-bit**, *not* 272×155, so
  the bound bitmap is a different/derived surface), or
- rasterized by a **non-blit path** (direct surface lock + per-tile pixel write,
  or a 3D/mesh render) — which *would* be the live iso walk pm29 imagined, just
  one level below the display functions.

Curiosity worth chasing: run-1's **main view** also stretches *from* a 272×155
surface (16× up, `FUN_00586550` family) — so 272×155 may be a **shared low-res
world overview** both the main view and the minimap derive from. Next session:
hook the SGL surface **lock**/create (`FUN_004bb2a0` / the lock used at
`FUN_0059ceb0`) or watch writes to the surface bound at `grid[+0xc32c]`, in the
town-load window, to pin its producer + confirm whether it's asset or render.
That nails the per-tile color source and closes the geometry story.

## Next — port

The display path is now portable offline-first:
1. Extract/derive the 272×155 source for town 0 (or grab it live via a one-shot
   surface dump at `grid[+0xc32c]`), apply the `this+0xc4` LUT, stretch to
   257×226 → render into the panel at (1021,42).
2. Draw the viewport box (gray `0x646464`) from the live scroll rect, and the
   town/ship markers from the object list.
3. port|retail|diff atlas to the feed for sign-off.

> 📍 Live decode pm30. Functions: build `FUN_0059ceb0`, draw `FUN_0059c590`,
> box helper `FUN_004bd680`, chrome blitter `FUN_004ad829`. Harness:
> `tools/frida_capture.py --minimap-trace [--minimap-trace-from-frame N]`
> (agent `installMinimapBlitTrace`). Artifacts: `runs/minimap/blit-trace/`,
> `runs/minimap/build-trace/`, `runs/minimap/mm_decoded_annot.png`,
> `tools/analyze/minimap_annotate.py`. Related:
> [`ingame-ui-frame.md`](ingame-ui-frame.md) (static chrome),
> [`save-load.md`](save-load.md) (grid dims/centre ground truth).
