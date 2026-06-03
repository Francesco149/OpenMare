# In-game minimap — the panel's top widget (M2 dynamic widgets)

> ## ✅ MECHANISM RESOLVED (pm33, 2026-06-03): in-place GPU re-render of the SAME surface — NOT a swap
>
> pm32 left one open thread and one wrong guess. The open thread ("find the live
> terrain→minimap renderer + where `this+0x94` is reassigned") is now answered,
> and the guess ("a *second* green surface is created and assigned into `+0x94`")
> is **disproven**. Evidence — all live, run dirs `runs/minimap/{watch-94b,
> watch-pix,early335,destbt,kids2}/`, harness `--minimap-watch` (new this session):
>
> 1. **`+0x94` is never reassigned.** A hardware *write*-watchpoint on the live
>    minimap widget's `+0x94` (the display-surface slot), armed right after the
>    build, caught **0 writes across 2377 frames**. The pointer the build stores
>    (`this[0x25]`) is the exact same pointer the steady-state composite reads
>    (`mmdispsurf` @f380 `src94` == build `+0x94`). So there is **no swap** — the
>    displayed surface object is stable for the whole town session.
>
> 2. **The surface goes teal→green via a GPU render-target path, not a CPU
>    write.** A hardware watchpoint on a *pixel byte inside* that surface's
>    locked buffer (center pixel, armed after the build's teal write) also caught
>    **0 hits**, yet the same surface Locks back **green** at f380 (mean RGB
>    71/117/65, green-dominant). CPU never touches the readback page ⇒ the green
>    is rendered on the **GPU** into the surface as a render target, and SGL's
>    `Lock` does a GPU→sysmem readback on demand. (This is why pm32's `mmdispsurf`
>    Lock saw green but no 2D blit ever targeted it.)
>
> 3. **The surface is bound as the render target 4× per frame** (every other
>    engine frame, f337/339/341…). The dest transitions **screen (`-1/-3/-4`) →
>    minimap-surface**, issued from four EXE view-render functions (reliable
>    `this.returnAddress`, not the FUZZY backtrace — quirk #32):
>    `0x4b5a38` **`FUN_004b58c0`**, `0x428c04` **`FUN_004285c0`**, `0x4ad86c`
>    **`FUN_004ad680`**, `0x4b9022` **`FUN_004b8ff0`**. After each bind, **no 2D
>    thunk draws** (Draw/Stretch/Fill all absent for this dest) — the terrain is
>    submitted through the **SGL DLL 3D path** (`0x05xxxxxx`; the deeper —
>    unreliable — backtrace frames point at `0x5001730`/`0x50163cd`). So the real
>    minimap is a **downscaled live SGL render of the world** drawn straight into
>    the widget's display surface, in ~4 passes (terrain / roads-walls / objects
>    / overlay, inferred from the 4 distinct call sites).
>    - `FUN_004b58c0` is a **generic container-view render dispatcher**: bind a
>      dest, then for each child `child->vtable[0x9c](…)` (draw) + `vtable[0xdc]()`
>      (present). The minimap's terrain is one such child's `vtable[0x9c]`.
>
> 4. **Distinct from the main view.** The big main-view RT (`~0xf8f4xxxx`, a
>    different surface) takes **37 879** 8-bit tile blits/frame from the
>    `FUN_00586550` family (`0x586693`/`0x58680e`); the minimap surface takes
>    **zero** tile blits. The minimap is its **own** small SGL render, not a
>    downscale-copy of the main scene (nothing ever uses the main RT as a blit
>    source either).
>
> **What the port keeps (still correct):** `src/minimap.c` reproduces the f337
> **placeholder** build byte-for-byte, and the composite/box/marker geometry is
> 1:1. **What changes:** the placeholder is a *loading* image; the steady-state
> minimap must be produced by replicating the **SGL 3D world→small-RT render**
> (the 4 passes above), then composited by the existing path. **Next RE thread:**
> trace the **SGL DLL** (`openmare-sgl`, `0x05xxxxxx`) render-to-target +
> draw-primitive entries reached from `FUN_004b58c0`/`FUN_004285c0` to recover
> the terrain geometry submission into the minimap RT. Probes are in place:
> `--minimap-watch` (HW watch on `+0x94` / pixel buffer, `mmdestbt` render-dest
> backtraces, `mmkids` child-view enumeration).
>
> ---
>
> ## ⚠️ CORRECTION (pm32, 2026-06-03): the pm30/pm31 pipeline is the LOADING PLACEHOLDER, not the real minimap
>
> Porting the documented build pipeline + byte-level verification against retail
> proved that **`FUN_0059ceb0` (the build) + `iso\towns\<idx>.aim` only paints the
> loading placeholder**, NOT the minimap you see in-game. Evidence (all live,
> `runs/minimap/{lut-dump,work-dump,dispsurf,draw-probe,late-build}/`):
>
> 1. **The build fires exactly once** — at town-load (frame ~337), from the
>    `.aim`. It never re-runs (probe `mmlock`/"BUILD lock fired" logged a single
>    f337 hit across the whole in-game lifetime).
> 2. **The port reproduces that build byte-for-byte.** `src/minimap.c` loads
>    `0.aim`, stretches 272×155→257×226 into a 32-bit lockable surface (NOT 8-bit
>    — pitch 1028 = w·4, confirmed both sides), and LUT-recolors it. Our post-LUT
>    surface == retail's post-LUT build output, **mean-abs-diff 0.0** (`mmwork`
>    dump vs our `mm_work.raw`).
> 3. **But that output is a blurry teal/tan image.** The dumped LUT
>    (`minimap_lut.bin`, widget+0xc4) is a **contrast-compression tone curve**
>    (lifts darks→~90, pulls brights→~168, +sets alpha 255→172), not a
>    teal→green recolor.
> 4. **Retail's steady-state displayed surface is a different, sharp, GREEN,
>    opaque surface.** Dumping the live composite source (`this+0x94`) at frame
>    380 via a NativeFunction `LockTexture` (`mmdispsurf`) gives a green render
>    that matches retail's on-screen minimap (mean-abs-diff **8.9**) and differs
>    from the placeholder by **~39**. The draw's overlay slot `this+0x94`+`+0xc0`:
>    overlay is **0**, so the green IS in `this+0x94` — i.e. the display-surface
>    slot was **reassigned** to a green surface sometime after the build.
> 5. **Same landmass shape.** The placeholder and the green render share the
>    coastline/landmass outline → the real minimap is a **live downscaled render
>    of the actual world terrain** (roads, town walls, buildings drawn in) — i.e.
>    **pm29's original model was right**; pm30 wrongly discarded it after finding
>    the placeholder build.
>
> **What the port has (correct, keep):** `src/minimap.c` — the build (load +
> stretch + LUT), the composite to panel (1021,42 / 257×226), and the viewport
> box (corners (1139,90)–(1199,180), confirmed by the `mmdraw` probe). Geometry
> + placement are 1:1; it renders the engine's genuine frame-337 placeholder.
>
> **Open (next RE thread):** find the **live terrain→minimap renderer** that
> fills the green `this+0x94` surface and the point where `this+0x94` is
> reassigned. Lead: nothing draws into the *build's* `g_disp` handle after f337
> (trace-verified), so a **second surface** is created+rendered elsewhere and
> swapped in. Probes are in place: `--minimap-trace` now also captures
> `mmlut`/`mmlock`/`mmwork`/`mmdraw`/`mmdispsurf`. 3-way visual on the feed
> ("Minimap port: placeholder vs real").
>
> Everything below pm32 describes the **placeholder** build pipeline (accurate
> for what it is). Read it as "the loading placeholder", not "the minimap".

The first of the three **dynamic** panel bands deferred by the static-chrome
milestone (see [`ingame-ui-frame.md`](ingame-ui-frame.md) "What is NOT in the
static frame"). The **display pipeline is now fully RE'd from a live trace**
(`tools/frida_capture.py --minimap-trace`, pm30): the two engine functions, the
surface sizes, the panel position, the marker projection, and the viewport box
are all pinned and **visually confirmed** against retail
(`runs/minimap/mm_decoded_annot.png`, pushed to the feed). The pm30 open hop —
the **origin of the 272×155 source bitmap** (`grid[+0xc32c]`) — is now **CLOSED
(pm31): it is a loaded per-town asset, `iso\towns\<idx>.aim`** (272×155 RGB888),
not a rasterizer. See "Source bitmap — RESOLVED".

Ground truth: retail `anchor_INGAME` @ 1280×1024
(`runs/minimap/blit-trace/frames/anchor_INGAME.bmp`); live trace in
`runs/minimap/blit-trace/minimap_blit.jsonl` + `runs/minimap/build-trace/`.

> **Supersedes the pm29 survey model.** pm29 called the minimap "an iso-flattened,
> downscaled **live** `.town` terrain render" (a per-tile iso walk). That is the
> right description of *what the picture looks like* but the **wrong mechanism**:
> the display path does **no** per-tile walk. It **stretches + LUT-recolors a
> pre-rendered 272×155 source surface** (`grid[+0xc32c]`) — a single blit, once,
> at town-load. The iso-style imagery lives inside that 272×155 source, which
> (pm31) is the **loaded asset `iso\towns\<idx>.aim`** — an authored per-town iso
> overview bitmap, NOT a live render. The marker overlay (towns/ships) is the
> only per-frame dynamic part, and it projects with a **rectilinear** grid
> formula, not an iso one.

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

## Source bitmap — RESOLVED (pm31): `grid[+0xc32c]` = `iso\towns\<idx>.aim`

`grid[+0xc32c]` is **never a blit dest nor a `SetRenderDest` target** in the
capture because it is filled by a **file load**, not a blit. The producer is
**`FUN_0058f1b0`** (the only writer of `grid[+0xc32c]` in the corpus; the build
`FUN_0059ceb0` only *reads* it). It frees any prior surface, then sprintf's a
per-town filename and loads it via the SGL texture loader **`FUN_004bb5c0`**
(`jmp [0x6da990]`, flags `0x5000010`):

```c
// FUN_0058f1b0 (grid object = in_ECX = DAT_006e51ac), pseudo:
if (grid[+0xc328] == 0) return;                 // gate: only if a map is set
townidx = grid[+0xc324];                         // raw town id...
townidx = DAT_006de4e0[townidx & 0x7f] | (townidx & 0x80);   // ...remapped (quirk #39)
if (townidx == 0xff)                             // "no town" sentinel
    Format(buf, "%s\\%u.%s", grid[+0x4c4], DAT_006de4b4 % grid[+0x568] + 0xc9, grid[+0x4a8]);
else if (season == 0 or 6)                       // grid[+0x504] = season; 1/6 → summer
    Format(buf, "%s\\%u.%s",         grid[+0x4c4], townidx, grid[+0x4a8]);   // 0.aim
else                                             // seasonal: try Winter_<s>, fall back s-1…0
    Format(buf, "%s\\%u_Winter_%u.%s", grid[+0x4c4], townidx, season, grid[+0x4a8]);
grid[+0xc32c] = FUN_004bb5c0(buf, 0x5000010);    // SGL load-texture-from-file
```

- **Base path `grid[+0x4c4]`** and **extension `grid[+0x4a8]`** are CString
  fields of the world-grid object, copied in from a config object by
  `FUN_004f6fa0` (`FUN_0063a790(grid+0x4a8, cfg+0x64, 4)` etc). The base is the
  same `iso\towns` dir the `.town`/`.spawn`/`.nodes` readers use (`grid+0x4c4`
  feeds `FUN_0058e8c0`'s `%s/%u.%s` `.town` path too); the extension is `aim`.
- **Live-traced filename (ground truth):** `--minimap-trace`'s new source probe
  (hook on `FUN_004bb5c0` filtered to a return addr inside `FUN_0058f1b0`)
  caught **`iso\towns\0.aim`** at town-load (frame 337), flags `0x5000010`,
  returning a valid surface — for town 0, no-winter. The
  **`_Winter_<season>`** filename variant is itself proof this is a file load,
  not a render. Run: `runs/minimap/source-trace/` (`agent.log`,
  `minimap_blit.jsonl` `kind:"mmsrc"`).
- **The asset, extracted + decoded:** `iso\towns\0.aim` lives in
  `p2arch0_eng.cpr` (126 539 B). Header = `AIM\0` magic + a 59-byte header, then
  **272×155×3 = 126 480 B** of **uncompressed RGB888** (the AIM *NoAlpha*
  encoding: `width1*3 == width2`, i.e. `272*3 = 816` stored at header off 55;
  no palette). **272×155 matches the live source-surface size exactly.** Rows
  are **bottom-up** (vertical-flip needed to match retail orientation —
  structural land/water IoU 0.39→0.52 with the flip). Decode (no AIM.dll
  needed for this file): skip `filesize − W*H*3` header bytes, read `W*H*3`
  bytes as R,G,B. Tool: the inline decoder in PROGRESS pm31 →
  `runs/minimap/source-trace/town0_aim.bmp`.

The displayed minimap palette is **not** the source's RGB — the build stretches
the source into an 8-bit working surface and remaps every byte through the
256-entry LUT `this+0xc4` (`*p = lut[*p]`), so source teal/tan become the
minimap's water-blue/land-green. (Reproducing that recolor exactly is the
**port's** job — it needs the live LUT + the SGL 32→8 quantization, not part of
closing this hop.) The same `iso\towns\<idx>.aim` is the **shared low-res world
overview**: the **main view** also stretches *from* a 272×155 surface (16× up,
`FUN_00586550` family).

## Next — port

The display path is now fully resolved and portable offline-first — the source
is a plain asset the drop-in can load the same way it already loads `.aim`
fonts/atlases (`sgl_LoadTexture`/`sgl_LoadMemoryTexture`, see `src/main.c`):
1. Load `iso\towns\<town>.aim` (272×155) from the CPR container; for town 0 it's
   `0.aim`. Seasonal: `iso\towns\<town>_Winter_<season>.aim` when `season∉{0,6}`,
   falling back season→…→0. (No-town sentinel `0xff` uses a different name; town
   id is remapped through `DAT_006de4e0`, quirk #39.)
2. Replicate the build (`FUN_0059ceb0`): stretch 272×155 → `(grid_w*2+1)×grid_h`
   (= 257×226 for town 0), recolor through the per-widget 256-byte LUT
   (`this+0xc4`) — **grab the live LUT** (one-shot dump of `minimap+0xc4`, 256 B)
   since it's runtime-built, and the SGL 32→8 quantization the stretch uses.
3. Draw per `FUN_0059c590`: composite 257×226 → panel (1021,42); viewport box
   (gray `0x646464`) from the live scroll rect; town/ship 3×3 markers from the
   `DAT_006e2d50` object list (rectilinear projection).
4. port|retail|diff atlas to the feed for sign-off.

**Open for the port (not the RE):** the exact LUT bytes + the 32-bit→8-bit
quantization the engine applies when stretching the RGB888 source into the
`0x5000010` working surface. Until those are pinned, the port can render the
source+stretch+composite+box+markers with an *approximate* recolor; bit-exact
needs the live LUT dump.

> 📍 Live decode pm30; source hop closed pm31. Functions: build `FUN_0059ceb0`,
> draw `FUN_0059c590`, **source producer `FUN_0058f1b0`**, loader `FUN_004bb5c0`
> (`[0x6da990]`), box helper `FUN_004bd680`, chrome blitter `FUN_004ad829`.
> Harness: `tools/frida_capture.py --minimap-trace [--minimap-trace-from-frame N]`
> (agent `installMinimapBlitTrace`, now incl. the `kind:"mmsrc"` source-filename
> probe). Artifacts: `runs/minimap/blit-trace/`, `runs/minimap/build-trace/`,
> `runs/minimap/source-trace/` (`town0_aim.bmp`, `town0_source_vs_retail.png`),
> `runs/minimap/mm_decoded_annot.png`, `tools/analyze/minimap_annotate.py`.
> Related:
> [`ingame-ui-frame.md`](ingame-ui-frame.md) (static chrome),
> [`save-load.md`](save-load.md) (grid dims/centre ground truth).
