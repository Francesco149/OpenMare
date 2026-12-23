# Coastal water renders desaturated gray vs retail's teal (pm68b → pm74)

> **Status (pm74, 2026-07-01):** a **new structural fact, one more hypothesis
> cleanly ruled out, no resolution yet.** Extended pm72's `water_lock` hook
> (still-safe, passive reads only — no new `Interceptor.attach`) to identify
> *which object* each of the 40 captured locks touches. Found: `fcn_005861c0`'s
> **996×982 terrain-offscreen lock (frame 338) reuses the EXACT SAME heap
> object** as an until-now-uncharacterized **516×558 lock, twice, one frame
> earlier** (frame 337) — a resource-slot reuse, not two unrelated mechanisms.
> Tested the obvious follow-on hypothesis (a stale per-surface palette
> pointer, `surf+0x1c`, surviving from the slot's earlier life into the
> terrain reuse) directly — **clean negative, `palPtr=0x0` at every one of
> the 4 samples on that object** (both the 516×558 and 996×982 phases). The
> 516×558 content itself is still unidentified (likely unrelated SUBSCREEN→
> INGAME transition residue, not confirmed). See "pm74" below.
>
> **Status (pm73, 2026-07-01):** the **blit-dispatch `kase` is now also
> exonerated** — water statically proven to dispatch the exact same case 12 as
> land (the confirmed-faithful palette-copy kernel), via a SAFE static
> disassembly of the dispatch fn (`0x5014050`) + the already-proven EXE-side
> blit hook, with **no live hook on the dispatch instruction itself** (that was
> tried first and reliably crashed retail — see "pm73" below, a documented
> negative result). This closes the **entire per-tile/per-dispatch draw path**:
> asset, constant-color, CPU-clear, dispatch case, and kernel body are now ALL
> exonerated. The teal must come from something genuinely outside any single
> tile's draw call: a pass outside the `[336,340]` frame window, or a global
> ambient/weather tint applied once per surface/session. See "pm73" below.
>
> **Status (pm72, 2026-06-20):** the bake's **per-tile draw path is now fully
> exonerated** — load, blit, and CPU-clear all checked and all faithful — which
> **rules out hypothesis (b) outright** and rules out the simple "modulate" form
> of (a). The teal must come from a mechanism this session's direct Frida probe
> of the bake didn't capture: either a pass outside the `[336,340]` frame window,
> or a different blit dispatch (`kase`) than the one already confirmed faithful.
> See "pm72 — the per-tile path is exonerated" below for the four ruled-out
> mechanisms + the narrowed next read.
>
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

## pm72 — the per-tile path is exonerated (load/blit/clear all faithful)

Built a direct Frida probe of retail's bake (`--water-bake-trace`, new flag on
`tools/frida_capture.py` + `tools/frida/openmare-agent.js` — additive, no
proxy needed, hooks the EXE-side SGL thunks directly so it sees the bake's
draws the studio proxy is blind to). Four checks, each closing one candidate:

1. **Loaded palette is GRAY, not teal — (b) is REFUTED.** The palette pointer
   at the surface's documented `+0x1c` (`ddraw-dll.md`) is NULL until first
   bind, so read it off the kernel's "active palette" global
   (`0x506e980`-adjacent, `ddraw_Dll.dll+0x8d034`) at the first tile blit
   that binds `wasser_neu.aim` instead. Result: mean RGB **(96.2, 97.1,
   110.5)** — R≈G, B moderately higher, the same blue-gray shape as the
   port's already-confirmed load **(90.2, 95.8, 104.8)**. Nowhere near teal
   (86,121,126 — G and B both well above R). Retail loads the *same kind of
   gray asset* the port does; there is no teal `wasser_neu_<n>` variant in
   play.
2. **Tile-blit constant-color is WHITE — the simple "modulate" form of (a) is
   REFUTED.** Tracked `SetRenderSource`/`SetConstantColor` state at every
   `DrawBitmapRect`/`StretchBitmapRect` that binds a `wasser_neu.aim` handle
   during the bake (`draw_layer` @ `0x586693`, 34×21 tiles, matching
   `iso.ini`'s `TileSize`). **361 sampled tile blits, ALL at
   `SetConstantColor(0xffffffff)`** (opaque white = identity, no tint). A
   uniform per-tile color modulate is not how the teal is introduced.
3. **The bake's CPU `Lock` is a plain clear, not a tint.** A wide
   `LockTexture` probe over the bake window caught a lock on a **996×982**
   buffer (pitch 3984 = 996×4, i.e. the offscreen's exact dimensions) at
   frame 338, from return address `0x5861db`. Disassembled the owning
   function (`fcn_005861c0`, 112 B, `vendor/original/Patrician3.exe`, via
   `r2`):
   ```
   this->vtable[0x34]()                  ; the per-object "load" virtual
   surf = this+0x34                      ; now populated by the load
   if (LockTexture(surf, &lr, /*mode*/3))
       for (row..) for (col..) buf[col] = 0xff000000;  // opaque BLACK
   Unlock(surf)
   ```
   A nested-loop clear-to-opaque-black, full stop — not a recolor. (The
   loop's inner/outer bounds both read the *same* stack slot, i.e. the same
   struct field; whether that's a genuine square-clear quirk or an
   ASCII-offset misread doesn't change the conclusion — every write is the
   literal constant `0xff000000`, no source/blend operand in sight.) This is
   "allocate the offscreen → clear it → blit tiles on top", the unsurprising
   shape of a fresh composite target, not the teal mechanism.
4. **The confirmed-faithful palette kernel has no hidden operand.**
   Re-disassembled pm69's `0x508e12b` (`ddraw_Dll.dll`) end-to-end:
   `movzx eax, byte [edx+esi]` (read 1-byte index) → `mov eax,[ecx+eax*4]`
   (palette[index]) → `mov [edi+edx*4], eax` (write verbatim). A pure copy,
   no AND/blend/second-operand. Confirms pm69's framing was already exact —
   *if* water tiles dispatch through this case, the kernel itself cannot be
   the source of any tint.

**Bonus, unrelated finding:** the same wide probe also caught a **108-instance
near-transparent (`alpha=0x0f/255`) overlay** through the *same* `draw_layer`
call site, bound to a distinct, not-yet-named source handle, at coastal-edge-
shaped dest offsets (negative Y, narrow/variable width-height — shoreline
silhouettes, not flat tiles). This is almost certainly the already-known,
already-ported **`klippen_flut`** coastal-flood overlay (pm68b). Per pm68b's
own measurement, **open water away from the coastline has no `klippen_flut`
tile present**, so this overlay is very unlikely to explain the general
open-water teal — noted for completeness, not pursued further this session.

**∴ narrowed next read.** With load, the per-tile modulate, the CPU clear,
and the known kernel all exonerated, the teal must come from one of:
   - a pass **outside the `[336,340]` engine-frame capture window** (the
     probe's `WATER_WIDE_FRAME_*` bounds — widen them, or watch past
     `INGAME` for a first-display-only finalize pass), or
   - a **different blit `kase`** for water specifically (pm69's `blit_source_
     probe.py` showed the dispatch is a runtime switch on the source's own
     flags; this session never confirmed *which* case number water's
     `+0x37`/`+0x34` select in retail — it could differ from land's
     confirmed-faithful case 12 even with identical `SetConstantColor`), or
   - a **global ambient/weather tint** the rasterizer reads independently of
     per-call `SetConstantColor` (a `P2.cfg WEATHER`-keyed multiply applied
     once per surface/session, not per draw).
Reusable tool for whichever comes next: `--water-bake-trace` on
`tools/frida_capture.py` (see "Tools / data" below) — extend its hooks rather
than re-deriving the bake-driving recipe.

## pm73 — the blit `kase` is pinned too: water = land = case 12 (the dispatch path is fully exonerated)

Picked up pm72's #2 next-session pick: confirm which dispatch `kase` water's
tile blits take. Two attempts:

**Attempt 1 (live hook, FAILED — retail crashes):** extended
`blit_source_probe.py`'s technique (hook `ddraw_Dll.dll+0x14219`, the
non-stretch blit dispatch `jmp [eax*4+0x501449c]`, and read `eax` at `onEnter`)
into the retail agent, gated on a bound water handle. **Reliably crashed
retail** (`process-terminated`, engine frame stuck) on both tries: once
installed eagerly at SGL-DLL-load (~frame 1, mid `MAIN_MENU` — died within
~600 ms), and again installed lazily right at frame 330 (died immediately on
arming, before a single `water_kase` event was ever sent). Since the SAME RVA,
SAME hook style, on the SAME DLL file (byte-identical between retail and the
port — confirmed via SHA1) is proven safe in `blit_source_probe.py` against the
**port**, the crash is specific to hooking this address while **retail**'s full
game (not just `--render-town`) is live — root cause not pinned (candidates:
thread-safety of Frida's inline trampoline against a second render-adjacent
thread, or some other reentrancy this exact address triggers only under
retail's fuller rendering load). **Do not re-attempt a live hook on
`ddraw_Dll.dll+0x14219` against retail** — the static approach below answers
the same question with zero risk.

**Attempt 2 (static disassembly + the already-safe blit hook, SUCCEEDED):**
read the dispatch's case-selection function statically via `r2` instead of
hooking it live:

```
nix develop --command r2 -q -c 'af @ 0x05014050; pdf @ 0x05014050' \
  "/mnt/c/GOG Games/Patrician 3/ddraw_Dll.dll"
```

`0x5014050` (the function `blit_source_probe.py` already names as the
dispatch host) computes the case index (`eax`) from exactly four inputs, in
this priority order:

1. **A global blend-mode byte** (`ddraw_Dll.dll+0x8d085`, `blit_source_probe
   .py`'s `G_BLEND`): `cl = byte[0x508d085]`. Only `cl==1` falls through to the
   surface-flags tests below; `cl` ∈ {2,3,5} take fixed-offset branches (+8,
   +6,+0xa) and anything else defaults to base case 0. Land's confirmed case
   12 measured `blend=1`.
2. **The bound source surface's own `+0x34` flags**, read once via the global
   "current source" pointer (`esi = *[0x506e980] + 0x34` — `blit_source_probe
   .py`'s `G_SRC`). Tested ONLY against masks `7`, `3`, `0x8000`, and `1`, in
   that priority order (first match wins) — i.e. only **bits 0–3 and bit 15**
   of the flags dword are ever read. Land's confirmed-faithful blit measured
   `flags=0x1030027`; `0x1030027 & 7 == 7` → first branch taken.
3. **`sgl_GetConstantColor()`'s return value** (called at function entry,
   result kept in `eax` through the branch tree): each branch's base value
   depends on whether this equals `-1` (opaque white / identity).
4. **Whether the active-palette global (`ddraw_Dll.dll+0x8d034`) is non-null**
   — if so, `+0xb` (11) is added to the base unconditionally, in an epilogue
   all branches funnel through.

For the matched branch (`flags&7==7`): `base = (ConstantColor==-1) ? 1 : 2`,
then `+11` if the palette is active → **12** when both hold. This is exactly
land's confirmed case.

Extended the **already-proven-safe** `installWaterBakeBlitTrace` EXE-side hook
(the `DrawBitmapRect`/`StretchBitmapRect` thunks — not the risky DLL dispatch)
to additionally read `bpp`/`flags`/`+0x37` off the bound surface and the
global `blend` byte, all passive memory reads with **zero new
`Interceptor.attach` calls** — no new crash surface. Re-ran the unchanged pm72
capture recipe (full 30 s, clean exit, no crash) and measured water's first
sampled tile blit (`wasser_neu.aim`, frame 337, all 30 samples consistent):

```
water:  blend=1  flags=0x1000027  b37=1  bpp=1  color=0xffffffff (ConstantColor == -1)
land:   blend=1  flags=0x1030027  b37=1  bpp=1  (blit_source_probe.py, pm69)
```

`flags` differs — `0x1030027` vs `0x1000027`, bits 16–17 — but **those bits are
never read by `0x5014050`** (only bits 0–3 and 15 are tested). Both values
satisfy `flags&7==7`, both have `ConstantColor==-1` (matches pm72's all-white-
constant-color finding), both have `blend==1` (confirmed across all 30
samples), and both bind an active palette (confirmed both at load and blit
time). **∴ water computes `base=1, +11 = 12` — the identical case land uses,**
purely from inputs already on the record plus this session's two cheap,
already-safe additions. No live read of `eax` at the dispatch site was needed
or used.

**∴ the per-tile/per-dispatch draw path is now exonerated end to end.** Every
mechanism a single tile's draw call could carry a tint through — the loaded
asset (pm72 #1), the constant-color modulate (pm72 #2), the CPU clear (pm72
#3), the dispatch case (this session), and the case-12 kernel body itself
(pm72 #4, a pure `dest[i]=palette[src[i]]` copy) — is now checked and
faithful. The teal cannot come from anything that runs once-per-tile-blit; it
must be either a separate pass outside the bake's per-tile loop (a pass
outside `[336,340]`, e.g. a first-display finalize step touching the whole
finished offscreen at once) or state read independently of any single draw
call (a global ambient/weather modulate, `P2.cfg WEATHER`-keyed or similar).
Next session should widen `WATER_WIDE_FRAME_HI` past 340 (raising
`WATER_WIDE_CAP` and/or filtering `water_wide` to `dest>0` offscreen writes
only, since the unfiltered wide trace already hit its 3000 cap within just the
original 5-frame window — mostly ordinary screen draws, not bake-relevant) —
see `tools/frida/openmare-agent.js`'s `installWaterBakeWideTrace`.

### A "global tint" candidate investigated and RULED OUT (pm73): the screen-space relief-shading pass

While looking at `findings/engine-quirks.md` candidates for "code that touches
the whole composited screen post-bake," the existing `water_lock` data (pm72's
own capture, never fully read) already contained the lead: 33 of its 40
samples are a **previously-unanalyzed, undocumented per-frame pass**
(`ret=0x5889e7`, inside a 1545 B function in the in-game render dispatcher),
locking the **full 1280×1024 screen surface** (`LockTexture(-4, &rect, mode=
3)`, surface code `-4` = screen) every frame from 339 onward — i.e., it had
been hiding in plain sight in data this project already had.

Traced the call: on a successful lock it calls `water_ripple_apply_to_surface@0x59e8e0` (Ghidra
decompile at `docs/decompiled/by-address/59e8e0.c`), which — per the
decompiled C — does an **in-place per-pixel RGB rewrite directly on the
locked screen buffer** (`param_1` = the locked buffer pointer cached from the
lock's out-struct, `param_5` = its stride; `puVar1 = local_28*param_5 +
iVar12*4 + 1 + param_1` is a textbook `row*stride + col*4` address). Per
pixel, it samples **two neighboring entries of a terrain-height-like array**
(`in_ECX`-relative, iterated `*(in_ECX+0x2c)` times from `in_ECX+0x36`),
derives a slope delta `iVar8 = height[next] − height[cur]`, and rewrites all
three channels as `clamp(channel − iVar8, 0, 255)` via a lookup table
(`g_ripple_clamp@0x6e52c7`). This is a genuine, real, previously-undocumented **per-frame
CPU relief/slope-shading pass** over the rendered screen — exactly the shape
of a "global tint" candidate.

**Ruled out by checking the table's own initializer** (`water_ripple_ctor@0x59d940`, the
owning object's ctor — `docs/decompiled/all.c:227136-227151`): `g_ripple_clamp@0x6e52c7`
is filled `table[i] = i` for `i` in `[0,256)` then `table[i] = 0xff` for `i`
in `[256,512)` — a **plain saturating clamp**, `clamp(x,0,255)`, with **no
color information of its own** (the same table is reused completely
unrelated elsewhere — `docs/decompiled/all.c:227387` — to clamp a 1-byte
terrain-smoothing pass). Critically, the **same** `iVar8` is subtracted from
R, G, *and* B identically — a uniform per-channel darken/brighten with
saturation, not a per-channel-asymmetric curve. **A channel-symmetric
transform cannot turn gray (R≈G≈B) into teal (G,B ≫ R)** — it can only change
brightness. So this pass is real, but it is **not** the water-tint mechanism.
Noted here so a future session doesn't re-discover and re-chase the same
lead; see `findings/engine-quirks.md` #56 for the mechanism itself (it's
real, reusable engine knowledge — relevant to any future general lighting/
relief-shading parity work — even though it isn't this bug's cause).

### pm73 continued — the widened/filtered wide-window probe: no new tint candidate in [336,420]

Acted on pm73's #1 next-session pick: widened `WATER_WIDE_FRAME_HI` from 340
to 420 and added a `dest>0` filter (offscreen RTs only — the unfiltered
capture was almost entirely ordinary per-frame screen draws). Took three
iterations to get a clean signal:

1. **`dest>0` alone still hit the 3000 cap within frames 337-339** — the
   known, already-exonerated `draw_layer` tile path (`ret=0x586693`) alone
   issues ~3000 individual offscreen draws in just those 3 frames (the whole
   terrain: land+water+overlay layers across the 996×982 bake target).
2. **Raising the cap to 40000 still hit it, now by frame 395** — and it's
   STILL ~all `draw_layer`. This means **pm71's "baked ONCE at town-load"
   model is incomplete**: the per-tile terrain composite recurs well past
   the initial bake (seen through frame 395, likely tied to the replay's
   camera/scroll input continuing to re-trigger it) — worth knowing for the
   eventual "replicate retail's bake in the port" port work (archive/ROADMAP.md M2),
   but it's still the SAME already-exonerated mechanism repeating, not new
   information for the tint search.
3. **Excluding `ret=0x586693` specifically** (repeated calls into an
   already-cleared mechanism add nothing) finally surfaced a clean, small
   signal: 23 events total across the whole window, no cap hit. Two sources,
   both already-understood:
   - The minimap build's own `StretchBitmapRect`/`DrawBitmapRect` (frame 337
     only, `ret=0x59cfc0`/`0x59d041` — matches the documented `town_minimap_build@0x59ceb0`
     pipeline, `findings/ingame-minimap.md`).
   - A previously-uncharacterized but **not new** call site: `ret=0x58680e`,
     repeating roughly every 4 frames from 337 through 417, identical args
     each time (`StretchBitmapRect` 272×155 → 4369×2497 at a large negative
     offset). `0x58680e` is already on record in `findings/ingame-minimap.md`
     as part of the `scroll_buffer_draw_bitmap@0x586550`/`draw_layer` family driving the **main-
     view RT**'s tile blits (37,879/frame, that doc's own measurement) — so
     this isn't a new code path, just a rarer invocation of it. Cross-
     referencing the bound source handle against this run's (cap-raised
     5000) `water_load_name` log identified it precisely: `iso\towns\0.aim`
     — the documented minimap overview asset. The containing function
     (`scroll_buffer_stretch_bitmap@0x5866a0`, decompiled — `docs/decompiled/by-address/5866a0.c`) is
     a generic flag-gated **4-way wraparound/tiling stretch helper** (clips
     and stretches the same source into 4 offset positions to handle a
     scrolling viewport crossing a tile-wrap boundary) — i.e. minimap/main-
     view infrastructure, not water-specific. `SetConstantColor` was opaque
     white here too. Noted in `findings/ingame-minimap.md` for that thread;
     not pursued further here.

**∴ no new tint candidate found in frames 336-420.** Combined with the
ruled-out relief-shading pass, the search has now covered: the entire
per-tile draw path (pm72/73 main), one whole-screen CPU-lock candidate
(relief shading), and ~85 frames of offscreen-write activity post-bake. None
carry the teal. Remaining hypothesis space: a pass further out than frame
420 (decreasingly plausible the further a "first-display finalize" would
have to be delayed), or a mechanism invisible to all of draw/stretch/fill/
lock instrumentation entirely (e.g. a per-surface state read directly by a
rasterizer kernel, not a separate pass at all).

**One precise, scoped open thread from this session's `water_tex_load` data
(not yet known to be relevant to *this* bug):** the load-time flags pm73
captured for the `/wasser/i`-matching loads are NOT all identical —
`wasser_neu.aim`/`Badhaus_Wasser.aim`/`Siederei_Wasser_TP.aim`/`FWasserTP.bmp`
all show `flags=0x1000027` (`flags&7==7`, the branch `wasser_neu.aim`'s
*blit-time* flags `0x1000027` confirmed dispatches to case 12), but
`Werft_Wasser_gross_TP.aim`/`Werft_Wasser_klein_TP.bmp` show
`flags=0x1000021` — `flags&7==1`, which would dispatch a **different**
branch of `0x5014050` entirely (priority-4, the sub-branching one, not
yet examined). These are shipyard-interior assets (`images/Gebaeude_innen/
Werft/…`), almost certainly a different screen than the open-water terrain
this finding is about (M2's "town interior screens" milestone, unstarted) —
so this is **not** established as relevant to the coastal-water teal, just a
factual data point worth keeping in mind if a future shipyard-interior water
fidelity check ever comes up.

## pm74 — the terrain-offscreen lock is a REUSED slot; a stale-palette leak is ruled out

Came at this from a different angle than pm73's "widen the frame window"
(already tried, came up empty): re-examined pm72's **original** `water_lock`
capture (`runs/water-bake-trace`, never fully broken down) instead of
capturing new data first. `40` total `water_lock` samples had only ever been
attributed to **two** call sites by `ret` address (`0x5889e7` relief-shading,
`0x5861db` the CPU clear) — a full tally by `(ret, w, h, pitch)` surfaced
**three more, never examined**: `0x59ca1c`/`0x59cfe3` (2+1 samples, 257×226 —
turned out to be the already-known minimap build, `town_minimap_build@0x59ceb0`/pm73's own
`0x59cfc0` neighborhood) and **`0x5894ff`** (1 sample, 36×23 — a small
palettized lock, unidentified, but too small to be a terrain-wide mechanism).

**The real find was inside the already-"understood" `0x5861db` clear.** Its
3 samples are NOT all the same shape: 2 at **516×558** (frame 337, never
mentioned in any prior write-up — pm72's "the bake's one CPU Lock" framing
implicitly assumed a single invocation) plus the 1 already-documented
**996×982** (frame 338). `fcn_005861c0` is a **shared, polymorphic** clear
helper (`this->vtable[0x34]()` then `Lock(this+0x34,...)`, pm72's own
disassembly) — unsurprising in the abstract that it's called on more than one
object. What's notable: extending the hook to read the surface pointer itself
(`a[0]` in `sgl_LockTexture(this, out, mode)`, already available in
`onEnter`, just not previously sent — zero new `Interceptor.attach` calls,
same safe-extension pattern as pm73's blit hook) showed **all three locks
share the literal same heap address** (`0xe81ece8` this run) — i.e. **this is
one resource slot, reused**: something 516×558 at frame 337, then resized/
recleared to 996×982 for the terrain bake one frame later, not two unrelated
objects that coincidentally share a `ret`.

**Follow-on hypothesis, tested and killed.** A reused slot raises an obvious
question: does anything *other than* pixel data survive the reuse — e.g. the
surface's documented `+0x1c` palette pointer (`render-565-quantization.md`/
this doc's pm70 section: normally NULL until a fresh bind)? If the slot's
*earlier* (516×558) use had bound a palette there and the resize didn't clear
it, a later reader of `+0x1c` on the "same" surface could pick up a stale,
unrelated palette instead of re-resolving one — a mechanism that would be
**invisible to the tile-blit constant-color/dispatch-case checks already done**
(pm72/73), because it doesn't route through either. Extended the hook once
more (same pattern, one more passive field read) and reran the identical
capture recipe (clean 30 s exit, no crash, deterministic under the pinned
seed): **`palPtr` reads `0x0` at all 4 samples on that object — both 516×558
instances and the 996×982 instance.** No stale palette. Hypothesis killed
cleanly, not just left unconfirmed.

**Timeline check (why this wasn't chased further).** Lined up the 516×558
slot's two clears against the same run's `water_load_name`/`water_wide`/
`water_blit` streams by `t_ms`. Both clears sit inside a dense, unrelated
asset-load burst (scroll/detail-square widgets — `Pergamentrolle.bmp`,
`AniRolleA/B.bmp`, `SchattenPergamentrolle.tga` — then drop-cap letter
glyphs, then an `Expedition/` map screen's images — `Amerika.bmp`,
`Mittelmeer.bmp`). The minimap build (`0.aim` load → stretch → colorize
locks) and the **first `wasser_neu.aim` tile blits** (`ret=0x586693`, the
already-fully-exonerated case-12 path) all fire immediately *after* the
**second** 516×558 clear — while the object's resize to 996×982 doesn't
happen until **frame 338**, one frame later. A clear can't retroactively tint
blits that already happened, so **the frame-337 water blits almost certainly
target something other than this slot** (probably the recurring live
composite archive/ROADMAP.md M2 already notes continues past town-load, not this
one-off offscreen) — the 516×558 clears and the water blits are most likely
coincidental neighbors in a single busy loading frame, not causally linked.
Didn't extend the capture again to *prove* this (would need a `dest`/active-
render-target field on `water_blit`, another live round) — logged the
reasoning instead of chasing a third capture on a lead that's now looking
like noise. If a future session wants to settle it definitively, that's the
next concrete add.

**Net effect on the search.** One genuinely new fact (the slot reuse) is now
on the record — useful context for the eventual "replicate the bake in the
port" work regardless of the tint's cause (archive/ROADMAP.md M2 already noted the
bake recurs past town-load; this adds "and its target buffer is a reused
generic offscreen slot, not dedicated terrain storage"). One more concrete
hypothesis (stale per-surface palette pointer) is cleanly ruled out, the same
rigor as pm72/73's other exonerations. The core mystery is unchanged: pm73's
"remaining hypothesis space" stands as written (a pass past frame 420, or a
mechanism no call-level instrumentation can see at all) — this session's
angle (re-mine existing captures for uncharacterized call sites before
capturing more) is itself worth keeping as a technique: **before adding a new
probe, tally every distinct `ret` in data you already have** — it found three
unexamined call sites for free.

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
- **Water-bake probe (pm72):** `nix develop --command python3
  tools/frida_capture.py --run-dir runs/water-bake-trace --input-trace
  traces/new_game.seg.jsonl --force-input --rng-seed 0xC0FFEE --force-windowed
  --hide-window --turbo --turbo-step-ms 17 --silent-audio --anchor-trace
  --water-bake-trace --max-frames 360 --duration-ms 30000` → `runs/
  water-bake-trace/water_bake_trace.jsonl` (kinds: `water_tex_load` — surface
  struct + palette dump for any `/wasser/i`-matching load; `water_load_name` —
  every OTHER loaded filename, capped, for fallback visibility;
  `water_blit`/`water_lock` — state at the first N draws/locks binding a
  water handle; `water_wide` — unfiltered draws/fills/stretches in the
  `[336,340]` frame window, for finding passes that don't bind a
  "wasser"-named source). Retail-only (`g_is_retail_target`-gated); fully
  additive to the proven replay harness, no proxy DLL involved.
- **`water_blit` now also carries `bpp`/`flags`/`b37`/`blend` (pm73)** — same
  capture recipe, same file, run against `runs/water-bake-trace-kase` this
  session. `blend` is a global (`ddraw_Dll.dll+0x8d085`) so it's read on every
  sampled blit, not once per handle like the palette/flags/b37 dump.
- **Dispatch case-selection function, static read (pm73, no live hook):**
  `nix develop --command r2 -q -c 'af @ 0x05014050; pdf @ 0x05014050'
  "<gamedir>/ddraw_Dll.dll"` — `0x5014050`, the function
  `blit_source_probe.py` already names as the dispatch host. Confirmed the
  retail game-dir copy and the `--render-town` port load the byte-identical
  file (`sha1sum`); RVAs carry over unchanged between the two. **Do not
  `Interceptor.attach` `ddraw_Dll.dll+0x14219` (the dispatch jmp itself)
  against retail** — reliably crashes the process (see pm73 above); read the
  case logic statically instead.
- **`water_lock` now also carries `surf`/`surfVtbl`/`palPtr` (pm74)** — same
  hook (`ddraw_Dll.dll` export `sgl_LockTexture`, EXE-side `onEnter`/`onLeave`
  around `rva(0x004bbb00)`), same capture recipe, run against
  `runs/water-lock-owner-pm74`. `surf` is the raw runtime pointer (`a[0]`, the
  object passed to Lock) — a heap address, only meaningful for
  same-run identity comparisons (grouping/reuse detection), NOT stable
  across runs/relaunches. `surfVtbl`/`palPtr` are `gva()`-translated
  (`surf[0]` / `surf+0x1c` respectively) since vtables and the documented
  palette-pointer field are static/meaningful VAs, unlike the object address
  itself. `ret=0x5889e7` (relief-shading, screen-sentinel) reads `surf` as
  `0xfffffffc` (`-4`) — matches `replay.c`'s documented "surface code -4 =
  screen" convention, a useful sanity check that the new fields are reading
  the right register.
- **Full `ret` breakdown of a `water_lock` capture, one-liner:**
  `python3 -c "import json,collections; c=collections.Counter((e.get('ret'),e.get('w'),e.get('h'),e.get('pitch')) for e in map(json.loads, open('<run>/water_bake_trace.jsonl')) if e.get('kind')=='water_lock'); [print(k,n) for k,n in c.most_common()]"`
  — do this BEFORE capturing new data; it found 3 uncharacterized call sites
  in already-existing pm72 data for free (pm74).
