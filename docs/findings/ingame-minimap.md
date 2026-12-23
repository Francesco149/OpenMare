# In-game minimap — the panel's top widget (M2 dynamic widgets)

> ## ✅ TERRAIN COLORIZER PORTED (pm36, 2026-06-03): `town_minimap_colour_cells@0x59ca00` lands the green; `vtable[0x50]` == the `.let` param
>
> pm35's port is done. The minimap renders structurally-1:1 green terrain
> (`src/minimap.c`); the only open RE — the type-code accessor — is **resolved**.
>
> ### `objtable[cell]->vtable[0x50]()` is `*(byte*)(this-0xf)` == the sprite-class `param`
>
> - The terrain sprite class `sprite_tile_ctor@0x552820` (vtable `0x673ec8`) has
>   `vtable[0x50]` = **`sprite_tile_get_type@0x552ad0`** = `xor eax,eax; mov al,[ecx-0xf]; ret` —
>   a single stored byte at `subobj-0xf`. The **cliff** (`0x676ab0`) and **tree**
>   (`sprite_tree_ctor@0x582f20`, which calls the base ctor `sprite_tile_ctor@0x552820`) classes share the
>   same slot — it's inherited across the terrain hierarchy.
> - That byte is the **param** the factory `sprite_create@0x54f7e0(param, 0, 1)` dispatches
>   the class on, and it is exactly the **`.let` header @ offset 4** that
>   `tools/analyze/tile_table.py` and `src/worldrender.c parse_let` already read.
>   So **`tile_type(tile) == .let param`** — no live-object table to reverse.
> - Cross-checked decisively: the params actually present in `0.town`
>   (14/15/16/17/20/23/24/26/28/40) each map to a sensible switch case — water
>   14→`0xFF226192` blue, trees 20→`0xFF1C5D19` dark-green, roads 16/23/24→
>   `0xFFAB9F8C` tan, grass 40→default `0xFF5A832D` green, param 15→passthrough —
>   and the rendered minimap matches retail.
>
> ### Port (`src/minimap.c`, `src/worldrender.c`)
>
> - `worldrender_tile_type(tile)` exposes the param (worldrender's tile table
>   **is** the engine objtable `this+0x98`). `minimap_build` creates a **flag-0
>   32-bit** display surface (the build's `sgl_create_memory_texture@0x4bb2a0(w,h,0)` — NOT the 8-bit
>   `0x5000010` the old `.aim` port used), Locks it, and CPU-colorizes **both**
>   `.town` layers via the transcribed type→ARGB switch with the iso diamond
>   layout (2 px/grid-col, odd-row leading / even-row trailing single px). The
>   surface bpp is inferred at lock-time (32/16/8).
> - **Deviations (deferred, documented in the file header):** the `.aim` detail
>   overlay is dropped (its work→display GPU blit can't run outside a render
>   context — pm34/35's abandoned path); the surface is pre-cleared to sea so
>   map-border tile-0 gaps don't read black; the building/town-marker switch
>   cases (0x12/0x13, 0x2a–0x69 via `merchant_at@0x5303c0`) are stubbed to default since
>   those type codes never appear in `.town` terrain layers.
> - Match: port mean RGB `[75,120,66]` vs retail `[83,118,64]` (both
>   green-dominant); mean-abs 22.3 over the panel is the `.aim` mottling + sim
>   markers + wood frame, not a terrain error. Capture `runs/minimap/port-colorize/`.
>   **Pending user visual-confirm** before promoting the verified-parity row.
>
> ---
>
> ## ✅ TERRAIN RENDERER FOUND (pm35, 2026-06-03): `town_minimap_colour_cells@0x59ca00`, a CPU per-cell terrain colorizer — the `.aim` is only an overlay
>
> **pm34's mechanism claim (static town-load build product) is RIGHT and stands.
> What pm34 got wrong is the *internal attribution* of the green terrain.** It
> credited the green to "the `.aim`'s `0x5000010`→flag-0 blit-out applying a
> palette (tan→green)". The build's own decompile
> (`docs/decompiled/by-address/59ceb0.c`) shows otherwise: the `.aim`
> stretch+LUT+blit pm34/pm32 studied is **bracketed by two calls to
> `town_minimap_colour_cells@0x59ca00`** (lines 31 + 54), and **`town_minimap_colour_cells@0x59ca00` is the real minimap
> terrain renderer.**
>
> ### What `town_minimap_colour_cells@0x59ca00(param_1)` does (`docs/decompiled/by-address/59ca00.c`)
>
> A **CPU per-grid-cell colorizer** that paints terrain straight into the
> display surface:
> 1. **Locks the display surface** — `LockTexture(this+0x94, lk, 3)` (line 22).
>    `this+0x94` **is** `this[0x25]`, the build's freshly-allocated displayed
>    surface (`0x25*4 = 0x94`). So it writes the *same* surface that gets
>    composited to the panel.
> 2. **Walks the world grid** `g_town_view@0x6e51ac`: rows `0..grid_h` (`+0xc318`), and
>    within each row writes **2 px per grid column** (`+0xc314`) — exactly the
>    `(grid_w*2+1)×grid_h` surface size. `param_1` (0 or 1) selects which of the
>    **two `.town` tile layers** to read: `*(g_town_view@0x6e51ac + 0xc308 + param_1*4)`
>    (the `this+0xc308[2]` layer array the port already loads, world.h).
> 3. **Per cell, picks an ARGB color by terrain type.** The cell value (a u16
>    tile id) indexes an object table `*(g_town_view@0x6e51ac+0x98)`; the object's
>    `vtable[0x50]()` returns a **terrain-type code 0x00–0x69**; a ~106-case
>    `switch` maps the code → a fixed ARGB color (e.g. default `0xFF5A832D`
>    green; `0xe`→`0xFF226192` water-blue; `0x12/0x13` use town-index vs
>    town-count for town colors). The big case range `0x2a–0x69` looks the type
>    up in **`merchant_at@0x5303c0`** (`type*0x650 + base[0x78]`, a record array) and
>    reads `*(short*)(rec+8)` to choose between two greens. Cells whose layer
>    value is `0` are **skipped** (left transparent → the `.aim`/other layer
>    shows through).
> 4. **Writes `*piVar6 = color`** into the locked surface, then unlocks
>    (line 256).
>
> ### Why pm34's evidence is consistent (reconciled, not contradicted)
>
> - pm34's **23-export draw census found 0 draws to the surface** — correct,
>   because `town_minimap_colour_cells@0x59ca00` writes by **CPU `Lock`+poke**, which is **not** a
>   draw/blit/copy export. The census never instrumented the CPU write path, so
>   it couldn't see the terrain being painted.
> - pm34 saw the surface **go green at f337 and never change** — that f337 write
>   **is** the build's `town_minimap_colour_cells@0x59ca00` passes (+ the `.aim` blit). Static
>   thereafter: still true.
> - pm34's **display-surface == on-screen panel** (mean-abs 8.86) — still true,
>   and the **user-verified parity row stands**: the user confirmed the captured
>   *built surface* == the on-screen minimap. That confirmation is about the
>   build's **output**, which includes the `town_minimap_colour_cells@0x59ca00` terrain — it is *not* a
>   confirmation of the ".aim is the terrain" sub-claim, so nothing the user
>   signed off on is overturned.
>
> ### Build order (`town_minimap_build@0x59ceb0`, corrected)
>
> ```
>   alloc display surface this[0x25] (= this+0x94), flag 0
>   town_minimap_colour_cells@0x59ca00(0)                       // colorize from .town layer 0  → display
>   if (.aim source present) {
>       stretch .aim 272×155 → work(0x5000010) → CPU LUT recolor
>       blit work → display                // .aim detail overlay (color-keyed)
>   }
>   town_minimap_colour_cells@0x59ca00(1)                       // colorize from .town layer 1  → display
>   (optional extra downscale if display > widget display-dims this[0xb/0xc])
> ```
>
> ### What this means for the port
>
> `src/minimap.c` ports **only the `.aim` middle** (stretch+LUT+composite+box),
> so it paints the tan overlay **without** the green terrain — a placeholder, as
> the file header now says. The real terrain needs **`town_minimap_colour_cells@0x59ca00` ported** as
> a CPU colorizer over the port's already-loaded two `.town` layers
> (`world.h this+0xc308[2]`). The remaining unknowns are the **tile→type
> accessor** (`objtable[cellval]->vtable[0x50]()`, ~the same tile taxonomy the
> main-view rasterizer `scroll_buffer_draw_bitmap@0x586550` uses) and the **`merchant_at@0x5303c0` record
> table** (`0x650` stride). Once the type code per tile is recoverable from
> port-side data, the color `switch` transcribes directly from the decompile.
> The earlier two-surface `.aim` blit experiment (work→display via
> `DrawBitmapRect`) is **abandoned**: it left the panel black (the GPU blit
> between offscreen surfaces doesn't flush outside a render context, and without
> the colorizer the surface has no terrain base anyway). The faithful path is
> the CPU colorize, mirroring the engine.
>
> ### Shared dependency with the main-view terrain (the actual blocker)
>
> The `objtable` `town_minimap_colour_cells@0x59ca00` indexes — `*(g_town_view@0x6e51ac+0x98)` — is the **same
> `this+0x98` tile-sprite table** the main scrollmap terrain renderer
> `town_view_draw_terrain@0x590f30` uses (`save-load.md` §"the real TERRAIN + OBJECT renderer").
> The main view calls `sprite->vtable[0x18](canvas,x,y,sub_id)` to **blit** each
> tile; the minimap calls the same object's `vtable[0x50]()` to get its
> **terrain-type code**. `save-load.md` already documents `vtable[0x50]/0x54` as
> that table's **metadata** accessors and flags the table's **loader as
> unidentified** — "the next RE target before the render can draw real terrain."
> So the minimap terrain and the main-view terrain are blocked on the **same**
> thing: recovering the per-tile-id metadata in `this+0x98`.
>
> The minimap is the **simpler consumer**: it needs only `vtable[0x50]`'s
> type code (a CPU color lookup), not sprite blitting — so it can be the first
> path to prove out the tile-table RE. NB: `town_minimap_colour_cells@0x59ca00` reads the **global**
> `g_town_view@0x6e51ac+0x98` (the CLightningView's table), not the minimap widget's own
> `+0x98` (a blit-rect x — the cross-class `+0x98` collision `save-load.md` warns
> about). Note too the port's `worldrender.c` already maps tile id → **sprite**
> (923 tiles from `iso/let/`), but that is the *sprite*, not the terrain-type
> *code* `vtable[0x50]` returns — the type taxonomy (0x00–0x69) is separate
> metadata still to be recovered.
>
> **Next minimap step:** recover the per-tile-id terrain-type code (`vtable[0x50]`
> on the `g_town_view@0x6e51ac+0x98` objects — trace its loader per `save-load.md`'s
> signposts), transcribe the `town_minimap_colour_cells@0x59ca00` color `switch`, then CPU `Lock`+poke
> both `.town` layers into the displayed surface. Verify the port `--render-town`
> minimap crop vs retail `anchor_INGAME` panel `(1021,42)+257×226` on the feed.
>
> ---
>
> ## ✅ MECHANISM RESOLVED — for real (pm34, 2026-06-03): a STATIC town-load build product, NOT a live render
>
> **pm33 and pm32 were both wrong about the mechanism.** There is **no live
> terrain render** — neither the "in-place GPU re-render every frame" (pm33) nor
> the "second green surface swapped in" (pm32). The minimap **terrain** is
> produced **once, at town-load, by the build `town_minimap_build@0x59ceb0`**, and is then
> **static** for the whole town session. The only per-frame work is compositing
> that static surface to the panel + drawing the viewport box and town/ship
> markers.
>
> ### The decisive evidence (all this session, run dirs `runs/minimap/{greenflip,3d-census2..7}/`, harness `--minimap-watch`)
>
> 1. **The display surface (`widget+0x94`) is GREEN at frame 337 and never
>    changes.** A per-frame coarse-mean sampler (Lock the surface at each
>    `fn_end_of_frame`, 16×16 grid mean, log on change) emitted **exactly one**
>    event: `frame=337 rgb=[70,118,67]` (green). **Zero** further changes through
>    f400. If it were re-rendered each frame the mean would still be logged once
>    (no change) — but combined with #2 this is conclusive.
> 2. **Nothing draws to the surface.** A census of **23 SGL draw / blit / copy
>    exports** (`DrawScene`, `DrawSingleObject`, `DrawBackdrop`, `DrawMesh`,
>    `DrawOdinMesh`, `DrawTriangleListVB`/indexed, `3dPoly_*`, `2dPoly_*`,
>    `DrawLine`, `3dLine*`, `Blt`, `Blt_RC`, `DrawBitmapRectWithAlphaMask`,
>    `OffscreenToFront[_RC]`, …), gated three ways — (a) active clipper ==
>    minimap clipper, (b) **any argument == the minimap surface or any inner
>    pointer of its struct**, (c) `SetRenderDest`==minimap fallback — caught
>    **zero** draws to the surface across f337–400. The 2D-thunk hooks
>    (`DrawBitmapRect`/`Stretch`/`Fill`) independently caught **0** to it
>    (31k blits/frame all go to the **main** RT, a different surface).
> 3. **The static surface == the on-screen minimap.** The bare display surface
>    vs the on-screen panel crop (retail f380, region `(1021,42)+257×226`):
>    **mean-abs-diff 8.86**, **85.5 %** of pixels identical (<8). The **11.8 %**
>    big-diff pixels are the **box + markers overlay** the panel draws on top
>    (matches pm32's independent 8.9 measurement of the same pair).
> 4. **The build decompile says exactly this.** `town_minimap_build@0x59ceb0` (below) stretches
>    `iso\towns\<idx>.aim` into a working surface (flag `0x5000010`), CPU
>    LUT-recolors it, then **blits working→display** (a flag-`0x5000010` →
>    flag-`0` surface, line 50). It "fires exactly once at town-load" (pm32). The
>    **green is produced by that working→display blit** — the `0x5000010`
>    format's palette/colorspace is applied on blit-out. (The "teal/tan" pm32 saw
>    was the **working** surface's raw `0x5000010` bytes; the green is the
>    flag-`0` blit result == `+0x94`.)
>
> ### How pm32/pm33 went wrong (reconciled, not contradicted)
>
> - pm32 dumped the **working** surface (`mmwork`, `0x5000010`, tan) and the
>   **display** surface (`+0x94`, green) and — seeing them differ — concluded
>   `+0x94` was a *separate* live-rendered surface. In fact `+0x94` is the build's
>   **own** output, derived from the working surface by the line-50 blit. Same
>   lineage; the blit is the tan→green step.
> - pm33 armed a pixel watchpoint on `+0x94` *after* the build, saw 0 CPU writes,
>   and saw green at f380 → inferred a per-frame GPU re-render. Consistent with
>   the truth (green written **once** during the build's GPU blit, 0 writes
>   after) but the *per-frame* interpretation was unsupported — there are 0
>   draws to the surface in any later frame.
> - The per-frame `SetRenderDest(minimap)` binds pm33 saw (≈4/frame) are **not**
>   followed by any terrain or overlay draw to that surface (census: 0). They do
>   not alter it (sampler: 0 color change). Their exact purpose is unresolved but
>   immaterial — the terrain is the static build product.
>
> ### What this means for the port
>
> `src/minimap.c` is **closer than thought** — no live SGL 3D renderer to port.
> Its remaining bug: it allocates the displayed surface with flag `0x5000010`
> (`SRC_FLAGS`) and stretches+LUTs **into it directly**, *skipping* the
> working→display blit — so it composites the **tan working** surface. The fix is
> to mirror `town_minimap_build@0x59ceb0` faithfully: working surface (flag `0x5000010`) for the
> stretch+LUT, a **separate** display surface (flag **0**), then
> `DrawBitmapRect(working→display)`. **Known blocker** (noted in `minimap.c`): a
> prior two-surface attempt had the work→display blit land **all-zero** while the
> per-frame `Begin3D` 3D target was held — so the blit must run with the right
> render target bound / outside `Begin3D`. That timing is the next port task.
>
> Harness added this session (`tools/frida/openmare-agent.js`, gated by
> `--minimap-watch`): the **3D-draw census** (active-clipper tracker +
> per-draw arg-match against the minimap surface struct's inner pointers +
> clipper-struct dump) and the **green-flip mean-color sampler** at
> `fn_end_of_frame`. Event kinds `mm3d` / `mmclip` / `mmsurf` / `mmcolor` →
> `minimap_blit.jsonl`. Runs: `runs/minimap/{greenflip,3d-census2..7}/`.
> Visuals pushed to the feed: *"Minimap build: working(tan) vs display+0x94(green)"*
> and *"Minimap: build display surface vs on-screen panel (retail f380)"*.
>
> ---
>
> ## ⚠️ SUPERSEDED (pm33, 2026-06-03): "in-place GPU re-render of the SAME surface" — see pm34 above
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
>    `0x4b5a38` **`ui_screen_draw@0x4b58c0`**, `0x428c04` **`ui_game_screen_draw@0x4285c0`**, `0x4ad86c`
>    **`anim2d_draw_frame@0x4ad680`**, `0x4b9022` **`end_of_frame@0x4b8ff0`**. After each bind, **no 2D
>    thunk draws** (Draw/Stretch/Fill all absent for this dest) — the terrain is
>    submitted through the **SGL DLL 3D path** (`0x05xxxxxx`; the deeper —
>    unreliable — backtrace frames point at `0x5001730`/`0x50163cd`). So the real
>    minimap is a **downscaled live SGL render of the world** drawn straight into
>    the widget's display surface, in ~4 passes (terrain / roads-walls / objects
>    / overlay, inferred from the 4 distinct call sites).
>    - `ui_screen_draw@0x4b58c0` is a **generic container-view render dispatcher**: bind a
>      dest, then for each child `child->vtable[0x9c](…)` (draw) + `vtable[0xdc]()`
>      (present). The minimap's terrain is one such child's `vtable[0x9c]`.
>
> 4. **Distinct from the main view.** The big main-view RT (`~0xf8f4xxxx`, a
>    different surface) takes **37 879** 8-bit tile blits/frame from the
>    `scroll_buffer_draw_bitmap@0x586550` family (`0x586693`/`0x58680e`); the minimap surface takes
>    **zero** tile blits. The minimap is its **own** small SGL render, not a
>    downscale-copy of the main scene (nothing ever uses the main RT as a blit
>    source either).
>
> 📍 **`0x58680e` decompiled (pm73, while chasing an unrelated water-tint
> lead — `findings/water-desaturation.md` §"pm73 continued"):** it's inside
> `scroll_buffer_stretch_bitmap@0x5866a0` (`docs/decompiled/by-address/5866a0.c`), a generic flag-
> gated **4-way wraparound/tiling stretch helper** — clips and
> `StretchBitmapRect`s the same bound source into 4 offset positions, for a
> scrolling viewport crossing a tile-wrap boundary. Caught it firing (rarely,
> ~every 4 frames) with `iso\towns\0.aim` (the minimap overview asset) bound
> as source, stretched 272×155 → 4369×2497 — so this is a SHARED helper used
> by both the main-view tile system and (at least sometimes) something
> overview-asset-shaped; not pursued further down this thread, just a data
> point for whoever next traces the SGL-3D minimap render (the "Next RE
> thread" above).
>
> **What the port keeps (still correct):** `src/minimap.c` reproduces the f337
> **placeholder** build byte-for-byte, and the composite/box/marker geometry is
> 1:1. **What changes:** the placeholder is a *loading* image; the steady-state
> minimap must be produced by replicating the **SGL 3D world→small-RT render**
> (the 4 passes above), then composited by the existing path. **Next RE thread:**
> trace the **SGL DLL** (`openmare-sgl`, `0x05xxxxxx`) render-to-target +
> draw-primitive entries reached from `ui_screen_draw@0x4b58c0`/`ui_game_screen_draw@0x4285c0` to recover
> the terrain geometry submission into the minimap RT. Probes are in place:
> `--minimap-watch` (HW watch on `+0x94` / pixel buffer, `mmdestbt` render-dest
> backtraces, `mmkids` child-view enumeration).
>
> ---
>
> ## ⚠️ CORRECTION (pm32, 2026-06-03): the pm30/pm31 pipeline is the LOADING PLACEHOLDER, not the real minimap
>
> Porting the documented build pipeline + byte-level verification against retail
> proved that **`town_minimap_build@0x59ceb0` (the build) + `iso\towns\<idx>.aim` only paints the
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
`DrawBitmapRect` (`sgl_draw_bitmap_rect@0x4bb330`), `StretchBitmapRect` (`sgl_stretch_bitmap_rect@0x4bba80`),
`FillSolidRect` (`sgl_fill_solid_rect@0x4bb430`), `SetRenderSource` (`sgl_set_render_source@0x4bb9c0`),
`SetRenderDest` (`sgl_set_render_dest@0x4bb9b0`) — and, while in-game (or from a `--minimap-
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
| temp (`this[0x25]` working) | **257×226** | stretch+recolor target; alloc'd `sgl_create_memory_texture@0x4bb2a0(grid_w*2+1, grid_h, flag)`; LUT-remapped in place |
| displayed (`this[0x25]`) | **257×226** 32-bit | the surface composited to the panel each frame |

`257×226 = (grid_w*2+1) × grid_h` with **grid_w=128, grid_h=226** (live
`scrollmap_geom`: `g_town_view@0x6e51ac+0xc314 / +0xc318`). So the minimap's native
size is **derived from the world grid**, not a fixed constant.

## Build — `town_minimap_build@0x59ceb0` (once, at town-load / grid change)

`__thiscall`, `this` = the minimap widget object. Pseudocode (Ghidra
`docs/decompiled/by-address/59ceb0.c`):

```c
this[0x29] = grid_w*2 + 1;                 // = 257   (g_town_view@0x6e51ac+0xc314)
this[0x2a] = grid_h;                        // = 226   (g_town_view@0x6e51ac+0xc318)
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

## Draw — `town_minimap_draw@0x59c590` (every frame)

`__thiscall`, `this` = minimap widget. Order:

1. **Composite** the displayed surface to the panel:
   `DrawBitmapRect(0,0, this[0x98], this[0x9c], this[0xa4], this[0xa8])` →
   **dst (1021,42), size 257×226** (1:1, no scale).  *(0x59c68f)*
   - optional 2nd composite from `this[0xc0]` if non-zero (overlay surface).
2. **Viewport box** — `SetConstantColor(0xff646464)` (gray RGB 100,100,100),
   then 4× `draw_line@0x4bd680` (a draw-line helper) between corners
   `(this[0xac],this[0xb0])` and `(this[0xb4],this[0xb8])`.
   Live: corners **(1139,90)–(1199,180)** — per the box-updater formula AND
   the mmdraw probe; an earlier read of this section said (1200,181),
   superseded. *(0x4bd6xx)*
   - **The corners are scroll-derived** (`town_minimap_set_view_rect@0x59d400`, runs on scroll
     change): `x1 = dst_x + (scroll_col·w·2)/(grid_w·2+1)`, `y1 = dst_y +
     (scroll_row·h)/(grid_h−1)`, `x2 = x1 + (vis_cols·w·2)/(grid_w·2+1)`,
     `y2 = y1 + ((vis_rows−1)·h)/(grid_h−1)`, with scroll = the world's
     `+0xc640/+0xc644` (48, 59 live — one row below the pixel-aligned
     render origin 47, the save-load.md provenance gap) and
     vis_cols/vis_rows = camera helpers `town_view_get_visible_cols@0x593bf0/3b70` (ceil
     viewport/tile forms; 30 and 91 at 1280×1024).
   - **The blend is ADDITIVE, not opaque (pm47, from session pixels):** the
     line helper *brightens* the pixels under it by the constant color
     (saturating +100/channel): terrain (85,126,43) under an edge reads
     (185,227,143); deep water (0,72,65) reads (100,172,165); the four
     corners are covered by two endpoint-sharing lines each → **+200**
     (e.g. (255,255,243), clamped). Port: `sgl_add_rect` (sgl_alpha.c) +
     the formula in `minimap.c` (`minimap_set_view` feeds the world
     scroll; verified within quantization over matched base content).
3. **Markers** — walk the object list at `creature_ship_list@0x6e2d50` (`node = *(node+0x30)`).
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

## Minimap widget object layout (offsets off `this`, from town_minimap_draw@0x59c590/ceb0)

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

World grid object = `g_town_view@0x6e51ac`: `+0xc314` grid_w (128), `+0xc318` grid_h
(226), `+0xc32c` the 272×155 source bitmap, `+0xc32c` set during world/town
load.

## ✅ Carved frame — anims 59–62 PORTED (pm37, 2026-06-03)

The carved border anims (`0x4ad829` chrome blitter, `[GAMESCREEN0]`
`*RandKarte=59..62`) land at: top **260×11 @ (1020,42)**, left **9×204 @
(1020,53)**, right **10×204 @ (1270,53)**, bottom **260×12 @ (1020,257)**. So
the frame interior is **~204 px tall** (y 53→257) — this resolves pm29's "204
height doesn't match the ~136 content" puzzle (the earlier 136 measurement was
wrong; the 257×226 minimap surface fills the 204-tall framed area, top-clipped
by the border).

### Anim → texture resolution (pm37)

Each `*RandKarte` key in `[GAMESCREEN0]` is an anim ID into screenGame.ini's
local `[ANIMn]` table; each anim's `Frame0=TEXID subframe srcx srcy ? w h ?`
points at a `[TEXm]` in textures.ini:

| key | anim | `Frame0` | texture (`UseAlpha=true`) | subframe | size |
|-----|------|----------|---------------------------|----------|------|
| `LinkerRandKarte`  | 59 | `20 0 …  9 204` | `images/Hauptscreen_RahmenHoch.tga` (19×204) | (0,0) | 9×204 |
| `RechterRandKarte` | 60 | `20 1 … 10 204` | `images/Hauptscreen_RahmenHoch.tga`          | (9,0) | 10×204 |
| `ObererRandKarte`  | 61 | `21 0 … 260 11` | `images/Hauptscreen_RahmenQuer.tga` (260×23)  | (0,0) | 260×11 |
| `UntererRandKarte` | 62 | `21 1 … 260 12` | `images/Hauptscreen_RahmenQuer.tga`          | (0,11)| 260×12 |

Left+right share TEX20 (`RahmenHoch`, a 19×204 two-subframe atlas), top+bottom
share TEX21 (`RahmenQuer`, 260×23). The frame outer box is a **fixed 260×227
rect at (panel+24, 42)** wrapping the minimap composite — resolution-independent
(`panel = screen_w−284`; left/top/bottom x = panel+24 = screen_w−260, right x =
panel+274 = screen_w−10; y fixed 42/53/257). The asset is fixed-size regardless
of town, so the minimap (drawn first) is overlaid at its top/bottom/left/right
edges by the border (the "top-clipped by the border" above).

### Port (`src/minimap.c draw_frame`)

`minimap_draw` draws the four edge strips **last** (over the composite + the
viewport box), via two `sgl_LoadTexture` loads (slots 0x48/0x49, bracketed by
`sgl_SetArchive(g_container)`, cached) + four **`sgl_blit_alpha`** composites
keyed off `(panel, FRAME_Y)`.

**✅ Soft-alpha bevel — RESOLVED (pm49).** The TGAs are `UseAlpha=true` with a
~26% soft-alpha bevel along the inner edge. The frame originally used
`sgl_DrawBitmapRect`, which is additive-only (no source-alpha lerp — engine-
quirks #22) and so blitted the bevel **opaque** (a crisp edge, not retail's
soft inner shadow). Now it goes through **`sgl_blit_alpha`** — the CPU
source-alpha "over" lerp into the secondary (the same proven path as the
toolbar glyphs / sidemenu shadow / coin / cursor; #22 RESOLVED 2026-06-02) —
so the bevel **fades into the minimap** beneath it. **User-confirmed + numeric:
the bevel scanline matches retail within 1–5/ch (port `[…184,192,200,56,56,88,
192…]` vs retail `[…185,191,198,61,57,86,193…]` across the wood→shadow→minimap
transition); the whole minimap crop drops 5.81 → 4.12 mean-abs/ch.** Studio
`ingame-panel` recapture; feed "pm49 · minimap frame soft-alpha bevel".

## ✅ The `.aim` overlay pipeline — SOLVED (pm48, 2026-06-10): the .aim MODULATE2X's the colorize base

The displayed transform is closed. **The minimap detail overlay is the LUT'd
`.aim` *modulating* the flat per-cell colorize base** — not replacing it, not a
plain blit:

```
displayed[c] = clip( 2 * LUT'd(.aim, channel-swapped)[c] * colorize_base[c] / 255 )
```

the **`2*src*dst/255`** of D3D **MODULATE2X** (equivalently a framebuffer blend
`SrcBlend=D3DBLEND_DESTCOLOR, DestBlend=D3DBLEND_SRCCOLOR` → `src·dst + dst·src`).
**Verified against the built-surface dump to mean-abs 0.94 / 99.7 % of water px
< 8** (`tools/analyze/aim_residual.py`, ground truth `runs/mmdisp/`). This
resolves pm47b's four rejected hypotheses in one shot — they all failed on two
alignment bugs + the wrong blend:

- **No vertical flip.** The engine blits the `.aim` in its **native bottom-up**
  row order; the built surface is bottom-up too. (The earlier "flip to match
  retail" note is about decoding the file for *display*, not about the build —
  the build never flips.) Sweep: flipped GG-corr 0.12, **un-flipped 0.90**.
- **Channels are read B,G,R.** built-R ↔ .aim-byte-2, built-B ↔ .aim-byte-0
  (`built_R` vs `aim_B` corr **0.965**). The "RGB888" file is consumed BGR by
  the SGL loader / blit.
- **The blend is MODULATE2X against the colorize base, not a copy.** Per-channel
  affine fit `built = a·LUT'd_aim + b` over water gives **b≈0** and gains
  `a = (0.26, 0.77, 1.14)` = exactly `2·(34,97,146)/255` — i.e.
  `2·base/255` with `base` = the `town_minimap_colour_cells@0x59ca00` type-`0xe` water-blue
  `(34,97,146)`. The `>1` blue gain is the tell: a plain blit/alpha can't
  brighten, only a 2× modulate can. **This is what `sgl_change_texture_flags@0x4bb220` toggles** (the
  per-surface flag around the stretch = the blend-mode select; experiment #2 is
  now answered by inference and can be confirmed opportunistically).

### The full build model (colorize → modulate → colorize)

`town_minimap_build@0x59ceb0` is `colorize(0) → .aim modulate-blit → colorize(1)`
(`town_minimap_colour_cells@0x59ca00` = the per-cell flat colorizer). So per pixel:

- **layer-1 cell ≠ 0** (roads/walls/buildings) → flat `colorize(1)` color,
  **NO mottle** (painted *after* the `.aim`). Matches retail's crisp roads/town.
- **layer-1 == 0, layer-0 ≠ 0** (water, open ground) →
  `2·LUT'd_aim·colorize(0)_base/255` — **the mottle**, riding the flat base.
- The mottle *pattern* is the `.aim`; the *color* is the colorize base. Deep
  water base `(0,72,65)` (R=0) → `built_R≈0`, dark-teal subtle mottle (reads
  "flat" — pm47b's "masked deep water" was just a near-black base × pattern).

The port's `(24,24,24)` water bug is therefore a **colorize base** bug (it isn't
painting `(34,97,146)`/`(0,72,65)` for water cells), independent of the overlay.

### Established mechanics (unchanged, all confirmed)

### Established facts (new)

- **AIM file format** (`iso/towns/0.aim`, 126 539 B): magic `"AIM\0"`,
  header carries the string `"lala"` (a charming placeholder), dims as u32
  at **`0x2f` (W=272) / `0x33` (H=155)**, row stride u32 at **`0x37`**
  (816 = 272·3) — the port reads these (pm48 corrected the earlier
  `0x2e`/`0x32`/`0x36` by-one error), **RGB888 pixels from byte 59**
  (= `len − W·H·3`; the port uses that form to be header-padding-robust).
  Exactly 272·155·3 to EOF. No black
  pixels in town 0 (min channel 12, max 245, 33 501 unique colors) — it's
  a full-coverage authored painting of the map (wave mottling, land).
- **The recolor LUT (`widget+0xc4`, 256 B) is the `CTownMap` ctor curve** —
  `town_minimap_ctor@0x59c200` (RTTI `CTownMap`, vtable `0x677ac8`) fills it as
  `i<0x5d → 0x5d − i/13`, `0x5d..0x98 → i` (identity),
  `≥0x99 → (i/13) − 0x67 (mod 256)` — i.e. darks compress into 86..93,
  mids pass, brights compress into 164..172 (a contrast clamp).
  **Live-verified byte-identical** via the `mmlut` dump at build entry
  (`runs/mmlut/minimap_lut.bin`).
- **The build's `.aim` middle, line by line** (`town_minimap_build@0x59ceb0`):
  `Set2dClippingMode(0)` → `GetDims(aim)` → `SetRenderSource(aim)` →
  `SetConstantColor(white)` → `work = CreateSurface(257, 226, 0x5000010)`
  → `SetRenderDest(work)` → `prior = sgl_change_texture_flags@0x4bb220(aim, 0)` *(per-surface
  flag toggle — slot name unknown, semantics unknown)* →
  `StretchBitmapRect(0,0, 0,0, 272,155, 257,226)` → restore flag →
  `Lock(work, 3)`; **the LUT is applied to EVERY BYTE of the locked
  buffer** (`for p in base..base+h·stride: *p = lut[*p]` — bytes, not
  pixels) → `Unlock` → `SetRenderSource(work)` → `SetRenderDest(display)`
  → `DrawBitmapRect(0,0,0,0,257,226)` → restore clip → `Free(work)`.

### How it was solved (`tools/analyze/aim_residual.py`, pm48)

A pure offline analysis against `runs/mmdisp/minimap_disp.bin` (no live
capture). The decisive moves, in order: an **alignment sweep** (flip ×
stretch-mode × integer-shift × 3×3 cross-channel corr matrix) found the
un-flipped + BGR-swapped config jumps the correlation 0.12 → 0.90 (G) /
0.965 (R↔B); then a **per-channel affine fit** over the 12 342 blue-dominant
water px gave `b≈0` and gains `= 2·(34,97,146)/255`, naming the blend
MODULATE2X and the base the colorize `0xe` color; then the **explicit
`2·LUT'd_aim·base/255`** check confirmed mean-abs 0.94, 99.7 % < 8.

pm47b's four rejected hypotheses were all run on the *flipped, RGB-ordered,
non-modulated* surface — corr capped at 0.84 instead of 0.96, and the affine
fit was "nonsense" because R↔B were crossed. With alignment fixed the model
is clean and linear. **Marker dots / a handful of deep-water cells are the
only >8 residual** (the max-err tail; they use the `(0,72,65)` base or are
drawn at draw-time, not build-time).

Opportunistic confirmations still worth grabbing (not blocking the port):
**name `sgl_change_texture_flags@0x4bb220`** in the SGL resolve table to nail the exact blend
enum, and a **3d-census of the work→display blit** to read the render-state
the DLL kernel sets — both should independently show the modulate2x /
`DESTCOLOR`·`SRCCOLOR` state.

## Source bitmap — RESOLVED (pm31): `grid[+0xc32c]` = `iso\towns\<idx>.aim`

`grid[+0xc32c]` is **never a blit dest nor a `SetRenderDest` target** in the
capture because it is filled by a **file load**, not a blit. The producer is
**`town_view_load_ground_texture@0x58f1b0`** (the only writer of `grid[+0xc32c]` in the corpus; the build
`town_minimap_build@0x59ceb0` only *reads* it). It frees any prior surface, then sprintf's a
per-town filename and loads it via the SGL texture loader **`sgl_load_memory_texture@0x4bb5c0`**
(`jmp [0x6da990]`, flags `0x5000010`):

```c
// town_view_load_ground_texture@0x58f1b0 (grid object = in_ECX = g_town_view@0x6e51ac), pseudo:
if (grid[+0xc328] == 0) return;                 // gate: only if a map is set
townidx = grid[+0xc324];                         // raw town id...
townidx = 0x6de4e0[townidx & 0x7f] | (townidx & 0x80);   // ...remapped (quirk #39)
if (townidx == 0xff)                             // "no town" sentinel
    Format(buf, "%s\\%u.%s", grid[+0x4c4], 0x6de4b4 % grid[+0x568] + 0xc9, grid[+0x4a8]);
else if (season == 0 or 6)                       // grid[+0x504] = season; 1/6 → summer
    Format(buf, "%s\\%u.%s",         grid[+0x4c4], townidx, grid[+0x4a8]);   // 0.aim
else                                             // seasonal: try Winter_<s>, fall back s-1…0
    Format(buf, "%s\\%u_Winter_%u.%s", grid[+0x4c4], townidx, season, grid[+0x4a8]);
grid[+0xc32c] = sgl_load_memory_texture@0x4bb5c0(buf, 0x5000010);    // SGL load-texture-from-file
```

- **Base path `grid[+0x4c4]`** and **extension `grid[+0x4a8]`** are CString
  fields of the world-grid object, copied in from a config object by
  `merchant_core_read@0x4f6fa0` (`0x63a790(grid+0x4a8, cfg+0x64, 4)` etc). The base is the
  same `iso\towns` dir the `.town`/`.spawn`/`.nodes` readers use (`grid+0x4c4`
  feeds `town_view_load_town_file@0x58e8c0`'s `%s/%u.%s` `.town` path too); the extension is `aim`.
- **Live-traced filename (ground truth):** `--minimap-trace`'s new source probe
  (hook on `sgl_load_memory_texture@0x4bb5c0` filtered to a return addr inside `town_view_load_ground_texture@0x58f1b0`)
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
`scroll_buffer_draw_bitmap@0x586550` family).

## Next — port

The display path is now fully resolved and portable offline-first — the source
is a plain asset the drop-in can load the same way it already loads `.aim`
fonts/atlases (`sgl_LoadTexture`/`sgl_LoadMemoryTexture`, see `src/main.c`):
1. Load `iso\towns\<town>.aim` (272×155) from the CPR container; for town 0 it's
   `0.aim`. Seasonal: `iso\towns\<town>_Winter_<season>.aim` when `season∉{0,6}`,
   falling back season→…→0. (No-town sentinel `0xff` uses a different name; town
   id is remapped through `0x6de4e0`, quirk #39.)
2. Replicate the build (`town_minimap_build@0x59ceb0`): stretch 272×155 → `(grid_w*2+1)×grid_h`
   (= 257×226 for town 0), recolor through the per-widget 256-byte LUT
   (`this+0xc4`) — **grab the live LUT** (one-shot dump of `minimap+0xc4`, 256 B)
   since it's runtime-built, and the SGL 32→8 quantization the stretch uses.
3. Draw per `town_minimap_draw@0x59c590`: composite 257×226 → panel (1021,42); viewport box
   (gray `0x646464`) from the live scroll rect; town/ship 3×3 markers from the
   `creature_ship_list@0x6e2d50` object list (rectilinear projection).
4. port|retail|diff atlas to the feed for sign-off.

**Open for the port (not the RE):** the exact LUT bytes + the 32-bit→8-bit
quantization the engine applies when stretching the RGB888 source into the
`0x5000010` working surface. Until those are pinned, the port can render the
source+stretch+composite+box+markers with an *approximate* recolor; bit-exact
needs the live LUT dump.

> 📍 Live decode pm30; source hop closed pm31. Functions: build `town_minimap_build@0x59ceb0`,
> draw `town_minimap_draw@0x59c590`, **source producer `town_view_load_ground_texture@0x58f1b0`**, loader `sgl_load_memory_texture@0x4bb5c0`
> (`[0x6da990]`), box helper `draw_line@0x4bd680`, chrome blitter `0x4ad829`.
> Harness: `tools/frida_capture.py --minimap-trace [--minimap-trace-from-frame N]`
> (agent `installMinimapBlitTrace`, now incl. the `kind:"mmsrc"` source-filename
> probe). Artifacts: `runs/minimap/blit-trace/`, `runs/minimap/build-trace/`,
> `runs/minimap/source-trace/` (`town0_aim.bmp`, `town0_source_vs_retail.png`),
> `runs/minimap/mm_decoded_annot.png`, `tools/analyze/minimap_annotate.py`.
> Related:
> [`ingame-ui-frame.md`](ingame-ui-frame.md) (static chrome),
> [`save-load.md`](save-load.md) (grid dims/centre ground truth).
