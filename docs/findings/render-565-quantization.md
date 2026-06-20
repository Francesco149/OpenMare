# The port-wide 565 quantization vs retail's 888 — investigation (M2 fidelity)

> ## ✅ FIXED (pm70, 2026-06-20): the wrapper ddsurf depth — pass `sgl_InitScreen` fullscreen=1
>
> **The port-wide 565 is fixed, port-side-verified.** The in-game `sgl_GrabScreen`
> drops from **100 % → 1.0 %** 565-signature (retail = 0.9 %); the menu content
> from 565 → **0.4 %** — with no geometry change and no window regression. The fix
> is one line: windowed mode now passes **fullscreen=1** to `sgl_InitScreen` (the
> retail value), with the winhook still pinning the D3D9 device to `Windowed=1`.
> Lands in `src/main.c sgl_attach_window` (`g_sgl_coop_fs`, default 1;
> `--sgl-coop-windowed` reverts to the legacy 565 path for A/B).
>
> ### What it actually was (pm69's "back_buffer object 32-bit" was the wrong lever)
>
> pm69 localized the 565 to the **16-bit back_buffer** (`*(DAT_05080b3c)+0x6c`)
> and proposed making that object 32-bit. But the back_buffer **object** is
> `bpp=2 / fmt=7` in **BOTH** retail and the port (existing SGLFMT logs), so the
> object depth can't be the differentiator. The real surface is the **DirectDraw
> surface the GOG wrapper hands the SGL** at `back_buffer+0x48` — measured live
> in the port via `IDirectDrawSurface7::GetSurfaceDesc` (the new `M3 bb-probe`):
>
> | port `sgl_InitScreen` arg | ddsurf RGBBitCount | R/G/B masks | grab 565-sig |
> |---|---|---|---|
> | **fullscreen=0** (old) | **16** | `f800 / 07e0 / 001f` (565) | 100 % |
> | **fullscreen=1** (fix) | **32** | `ff0000 / ff00 / ff` (888) | **1.0 %** |
>
> The 2D render (the 32-bit **secondary**, `DAT_0506e984`) is already 888-faithful
> (native capture ~1.2 %), and the end-of-frame composite is **byte-identical**
> between port and retail (EXE `FUN_004b8ff0`: `SetRenderSource(-1)` /
> `SetRenderDest(-3)` / `Blt_RC(0)` / `SwapBuffer(2)`). So the ONLY truncation was
> `back_buffer::Blt_RC` (`FUN_05003c50`→`FUN_05004120`→`AIM_CONVERT_RAW`) packing
> the 888 secondary into the **16-bit ddsurf** — dest format read from the surface
> (`FUN_05004090`). Make the ddsurf 32-bit and the truncation is gone.
>
> ### Why fullscreen=1 is the knob
>
> Retail **always** passes fullscreen=1 (`DAT_006dcb90`). That drives the SGL
> mode-set (`FUN_050250e0`) to `SetDisplayMode(w,h,bpp=screen+0x60)` under an
> **EXCLUSIVE** DDraw cooperative level, so the wrapper materialises a **32-bit
> (888)** DirectDraw back surface. Retail's *windowing* comes entirely from the
> wrapper override — **`bbfmt-retail` proves retail at fullscreen=1 +
> force_windowed still grabs 888 in a window** (so window mode is NOT the lever).
> The port was passing fullscreen=0 → the SGL took the normal-cooperative path →
> the wrapper emulated a **16-bit 565** surface (and sized it to the 1920×1080
> desktop, not the 1280×1024 screen). With fullscreen=1 + the winhook, the
> back_buffer + ddsurf are now 32-bit **1280×1024** (matching the screen) and the
> window stays a proper 1280×1024 caption window — a real display-mode change
> can't happen because the winhook pins the D3D9 device to `Windowed=1`.
>
> ### Still open (separate, real)
> - **Water desaturation (pm68b)** — `wasser_neu` (rid 9) loads a gray palette
>   `(81,88,97)` vs retail's teal `(86,121,126)`. NOT a 565 artefact (the fix
>   above doesn't touch it); a missing runtime tint / seasonal variant. Next.
> - **Human visual re-confirm** of the 888 frames (terrain/menu/chrome) + the
>   full menu→new-game walk — pixel fidelity only. The *window* is already
>   confirmed: a **visible** run (no `--hide-window`) with fullscreen=1 yields a
>   proper `WS_CAPTION` 1280×1024 window — the winhook catches the SGL activate's
>   `WS_POPUP` attempt and rewrites it (`SetWindowLongA WS_POPUP -> WS_CAPTION`,
>   `CreateDevice Windowed=0 -> 1`), so no borderless-desktop regression.
>
> The pm69 trail (blit dispatch → palettized kernel → surface bpp) and the
> ruled-out levers below are kept for the audit trail; **this box supersedes the
> pm69 "back_buffer depth" framing** — the object bpp was a red herring; the
> wrapper ddsurf depth (gated by the InitScreen fullscreen arg) is the truth.

**Symptom (this measured the GRAB = the 16-bit back_buffer — see the box above).**
Every pixel the drop-in renders carries the 5/6/5 truncation
signature (`R&7==0, G&3==0, B&7==0`); retail's grab is full 888. Measured on
the in-game frame (`tools` ad-hoc, 20k random samples):

| grab | 565-signature fraction |
|------|------------------------|
| retail `anchor_INGAME` (any run) | **0.8–1.0 %** (= true 888, chance rate) |
| port `--render-town` grab        | **100 %** |

This is global (terrain **and** chrome), human-verified terrain included — it is
NOT a chrome bug and NOT a layout bug. It is a render-fidelity gap. The user
asked to fix it **the way the engine does it**, not by an output-side
approximation. This doc records the (large) investigation so the next session
does not re-derive it.

## What the grab actually reads

`sgl_GrabScreen(fmt, name)` (`ddraw_Dll.dll` @ `0x501a390`) → `FUN_0500fd20`
returns `*(DAT_05080b3c + 0x6c)` = the active screen's **back_buffer** surface,
and calls its `vtable[0x34]` (save-to-BMP). So the grab is the SGL back_buffer,
not the D3D9 present backbuffer directly. Both port and retail grab via the
identical path (port calls `sgl_GrabScreen` directly; retail's built-in
screenshot trigger calls the same export).

## Levers RULED OUT (do not re-test these)

All measured live (frida `--d3d9-trace`/`--sgl-trace` + an in-port probe),
port vs retail at INGAME:

1. **D3D9 backbuffer format** — both request `BackBufferFormat=21`
   (`D3DFMT_A8R8G8B8`, 32-bit) at `CreateDevice`. (winhook logs it; retail via
   the agent's `force_windowed[L2]` log.) Not it.
2. **The SGL composite surface** (the per-frame `UpdateSurface` *source* the
   wrapper uploads) — **both are `fmt=21` A8R8G8B8, 32-bit**. Confirmed by
   hooking `IDirect3DDevice9::UpdateSurface` (vtable `0x78`) and `GetDesc`-ing
   `args[1]`. Not a surface-depth difference.
3. **The composite's pixel VALUES** — LockRect-sampled the UpdateSurface source:
   - retail: in-game **~5–7 %** 565-signature (menu frames ~43 %) → genuinely 888.
   - port: 100 % (the grab proves it).
   So retail genuinely composites 888 values; the port writes 565 values into an
   identical 32-bit surface. **The 565 is baked into the texel values**, not the
   surface format. (This also kills the "retail's 888 is just bilinear-upscale
   blur of a 565 render" theory — retail's *pre-upscale* 800×600 composite is
   already 888.)
4. **`sgl_InitScreen` bpp** — flipping the port's `wh[2]` 32↔16 changed the
   `screen+0x60` field but **did NOT change the grab** (still 100 % 565). The
   InitScreen bpp arg is not the lever. (Retail's `screen+0x60` reads **16** at
   its 800×600 menu screen, yet retail is 888 — the field is not the depth
   selector we assumed; treat `screen+0x60` readings as unreliable for this.)
5. **Texture storage bpp** — a loaded texture's surface is `bpp_byte=4`
   (32-bit, `stride=w*4`) in the port (`FUN_05013500`: non-palettized →
   `iStack_420=4`). So texture storage is 32-bit; the 565 is in the *values*
   stored there. (The CPU buffer `+0x18` is freed/NULL after GPU upload, so it
   can't be sampled in-port post-load.)
6. **`AIM_SETVENDOR` / `sgl_InitHardware_vid`** — dead end. `AIM_SETVENDOR(int,int)`
   (AIM.dll `0x10003060`) forwards to `fcn.1000bf20`, which is **`mov eax,1; ret`**
   — a stub that ignores its args. So `sgl_InitHardware()` (`SETVENDOR(0,0)`) vs
   `sgl_InitHardware_vid(p1,p2)` makes no difference to the decode format.

## Where retail actually renders (resolution surprise)

Retail's SGL composite (`UpdateSurface` src) is **800×600**, then the GOG
`ddraw.dll`→D3D9 wrapper draws it as a textured quad upscaled to the display;
the 1280×1024 grab is that upscaled result. (The wrapper is `DDRAW.dll` @
`0x18000000`, a DDraw7→D3D9 shim; per frame: `UpdateSurface` sysmem→video, then
`BeginScene`/`DrawPrimitiveUP`/`EndScene`.) The port renders 1280×1024 natively
and presents ~1:1. **NB:** retail's in-game chrome in the geom-dump ground truth
is the 1280-layout (`E1280` etc.), so the geom-dump retail run *did* render at
1280 natively — i.e. retail's render resolution is config-driven and was 800×600
in the frida runs here but 1280 in geom-dump. Resolution is a *separate* axis
from the 565 question (the 565 reproduces at every resolution).

## Update 2 — the AIM decode and EVERY SGL surface format are identical

Early-boot AIM trace (`armAimDecodeTrace`, fires before the EXE-VA sgl-trace
hooks) + a multi-surface SGLFMT probe settled it: **nothing in the format/data
path differs between port and retail.**

- **AIM decode is byte-identical.** `AIM_CONVERT_RAW` / `_MEMFILE` /
  `GETFILEFORMAT_FROMMEM` produce the same `AIM_IMAGE` for the same texture in
  both: `bpp=4` (32-bit), same width/height/stride. Textures are decoded to
  full 888 in **both**.
- **Every SGL surface is identically formatted** (probe via `ddraw_Dll.dll`
  base globals, dumped from the `UpdateSurface` hook so it works in the port
  too):

  ```
  RETAIL: screen bpp=16 800x600  | back_buffer bpp=2 fmt=7 | secondary bpp=4 fmt=4 str=3200 | active_dest bpp=4 fmt=4 str=3200
  PORT:   screen bpp=32 1280x1024| back_buffer bpp=2 fmt=7 | secondary bpp=4 fmt=4 str=7680 | active_dest bpp=4 fmt=4 str=7680
  ```

  The 2D blit **destination** (`active_dest` = the secondary surface,
  `DAT_0506e984`/`DAT_05080b38`) is **bpp=4 / fmt=4 (32-bit) in BOTH**.
- Port composite VALUES (LockRect on the `UpdateSurface` source) = **100 %**
  565; retail = ~5–7 %. So the blit writes 565 into a 32-bit dest **in the port
  only**, from 888 textures, with byte-identical surface descriptors.

**Therefore the 565 is NOT a format/decode difference at all.** With every
surface descriptor and the decoded texture identical, the only thing left is the
**blit routine that gets selected** (the SGL 2D rasterizer dispatches a
per-surface blend/copy routine — `FUN_05014740` reads the dest `+0x37` and
indexes a routine table; see `sgl-renderer.md` §blend-mode) **or a global
render-mode flag set during SGL init that the port's bring-up leaves at a
16-bit-output default.** Screen `+0x60` bpp is NOT it (port@16 still 565;
retail@16 is 888 — identical bpp, opposite output).

## Update 3 — the blit fork DECODED: terrain uses a runtime-GENERATED point kernel; the generator bakes the output format (2026-06-19, pm69)

Static decode of the whole `FUN_05014740`→`FUN_05014050` dispatch (real SGL DLL
`vendor/original/ddraw_Dll.dll`, base `0x05000000`). This pins the 565 to **the
runtime-generated ASSEG blit kernel**, not to loader flags or surface descriptors.

**The vtable[15] entry `FUN_05014740`** (`this`=DEST surface, `edi`=`[0x506e980]`
=active SOURCE texture) copies SOURCE fields into the blitter's working globals:
`[0x508d085] = byte[src+0x37]` (blend mode), `[0x508d034] = dword[src+0x1c]`,
`[0x508d024]=src buf`, `[0x508d02c]=src pitch`, then calls `FUN_05014050`.

**The worker `FUN_05014050`** maps the blend mode `[0x508d085]` to a switch index
(`0/1/2/3/5`→cases; everything else → **case 0**, the opaque path) and dispatches
a 22-entry jump table (`@0x05014354`). Opaque terrain = case 0:

```
case 0:  test byte[src+0x34], 0x10        ; bit 0x10 of the SOURCE format flags
         je   ASSEG(0x50932d7)            ; bit CLEAR  → runtime-generated kernel
         test [0x508d034](=src+0x1c) < 0  ; (only reached if bit set)
         jl   ASSEG(0x50932d7)
         call 0x5097c4a                   ; bit SET & +0x1c>=0 → STATIC bilinear 888 blit
```

- **`0x5097c4a` is a STATIC, full-color 32-bit bilinear blit** — reads 4 B/px,
  lerps each channel (`a+(b-a)·c>>7`), packs **888** (4 bytes OR'd at bits
  0/8/16/24, `0x05098d0c` pack tail). If terrain took this path it would be 888.
- **`0x50932d7` is in the ASSEG segment** (`0x508d000..0x509b000`, `-rwx`,
  runtime-generated, zeros statically) — the per-format point kernel.

**Both port AND retail take the ASSEG path.** Terrain's `+0x34` bit 0x10 comes
*only* from the texture-load flags arg (`FUN_05013500`: `+0x34 = arg_46c`;
`FUN_05013350` forwards the loader's `arg_74h` verbatim to it). The EXE computes
those flags in **`FUN_0054f330`**: `flags = (colorkey ? 7 : 3)` — bit 0x10
(`=16`) is **never set**. The port replicates this exactly
(`worldrender.c:209` `(key?4:0)+3 = 7`). So **both pass 7, bit 0x10 clear, →
both `je ASSEG`** before the `+0x1c` test even matters. Same DLL, same kernel
address `0x50932d7`.

**∴ The 565 is in the GENERATED KERNEL itself.** The same `0x50932d7` is emitted
**565-packing in the port, 888-packing in retail**, because the generator runs at
SGL init off an output-format value the port's leaner bring-up leaves at a
16-bit default. (This is consistent with every earlier ruled-out lever: surface
descriptors, AIM decode, InitScreen bpp, `AIM_SETVENDOR` — none touch the codegen
input.)

**Render-mode globals re-identified (these are NOT the bpp lever):**
`[0x5080acc]` = the **color key** (set by `sgl_SetColorKey` @ `0x501cdc0`);
`[0x5080b6e]` = the **image-filter** mode (set by `sgl_SetImageFilter`
@ `0x501d690`); `0x506e340[256]` = the **mono-filter ramp LUT** (set by
`sgl_SetMonoFilterRamp` @ `0x501d6a0`). The texture build copies them to
`tex+0x65c` / `tex+0x3c`. `[0x505f73c]` (default 1) only gates clearing bit 3 of
`+0x34`. So the real codegen-format input is elsewhere — almost certainly set by
`sgl_InitScreen` / the mode-set chain.

## Update 4 — EMPIRICAL bisection: palettes are 888, the blit is faithful → 565 is in the palette→RGB EXPANSION (pm69)

Corrected pm40's "runtime-generated kernel" model with the real bytes + the
native capture. The ASSEG kernels are **static code in the DLL** (the `ASSEG` PE
section `0x0508d000..0x0509b000`, perms `-rwx`, has real opcodes — `0x50932d7` is
`pushal; call 0x5092e18; …`), **identical in both binaries**. So the kernel is
not the per-process difference.

**Which kernel terrain uses (decoded):** terrain `.let` sprites load **bpp=1
palettized**, `blend=1`, magenta key `0x00ff00ff`, `+0x34` flags `0x1030027`
(`&7 == 7`). In `FUN_05014050` blend `1` → the `cl==1` arm → `(src+0x34 & 7)==7`
+ white constant-color → **case 1 → kernel `0x50931ff`**. That kernel
(`0x50931ff`→`0x509352d` loop) reads the source **32-bit** (`dword[esi+ebp*4]`),
compares each px to the color key, and does a faithful **32-bit keyed copy**
(scalar `mov [edi],ebx` + an MMX `maskmovq` fast path). **No format conversion.**
So by blit time the palettized source is **already expanded to 32 bpp**, and the
copy preserves whatever's there.

**The native capture proves the palettes are 888, not the lever.** Reading the
port `ingame` capture (`runs/trace-studio-native/ingame/`, RES_TEX carries
`w,h,bpp,blend,flags,ck` + palette + pixels):

- **76 of 78** palettized terrain textures have an **888 palette** (<5 %
  565-signature; the big terrain atlas rid 7 @1024² = **0.0 %**). Only rid 9
  (512×256, 56 %) and rid 51 (27 %) skew 565 — *those* are the desaturated-water
  sheets (pm68b's `wasser_neu`).
- The **32-bit** textures (minimap rid 90, detail-square 82/83, top-bar 78) are
  **888** in the capture.
- **But the composite (proxy `ref_*.raw`, the secondary surface) is ~76 % 565
  over the terrain viewport** — while patches drawn by the **CPU compositor**
  (`sgl_blit_alpha`, objects/snapshot/shadows) stay **888** (e.g. a dirt cell
  sampled `(66,39,26)`, 0.4 % 565).

**∴** ⚠️ **SUPERSEDED by the headline box** — this paragraph's premise (the
*secondary composite* is 565) came from a stale Jun-13 native capture; the
current secondary is 888 (the 565 was the back_buffer all along). The durable
facts: palettes are 888, only `draw_layer`/SGL pixels carry the back_buffer's
565 in the grab while the CPU-compositor pixels (objects/shadows) are 888
because they're written straight to the 32-bit secondary and sampled there.
pm68b's water is a *separate* real gap: rid 9's palette is genuinely desaturated
gray (a tint/variant issue, not 565).

**Reusable bisection tool:** `tools/analyze/capture_565_probe.py` (pm69) reads
any native capture's textures + composite and reports 565-signature per resource
— the cheap port-side oracle (no frida, no rebuild). Run:
`capture_565_probe.py runs/trace-studio-native/ingame --region 2 44 994 980`.

### Puzzle RESOLVED by a live blit probe (pm69) — source is palettized indices, the kernel truncates 888→565

`tools/analyze/blit_source_probe.py` hooks `FUN_05014050` in the running port
(`--render-town`, no retail replay — safe) and dumps the blit source the kernel
actually reads. Result for every terrain blit (`blend=1`, `+0x37=1`,
`flags=0x1030027`, `bpp=1`):

- **The source IS 1-byte palettized indices** — `[0x508d024]` (=`src+0x18`) holds
  index bytes (`b6 b6 b6 …`, `00 … 37`, `e6 e6 …`), confirming `+0x24=1`. So the
  earlier "case-1 = 32-bit copy `0x50931ff`" ID was **WRONG** — terrain does a
  **palette-lookup** blit, and the `dword[esi+ebp*4]` kernels (`0x50931ff`,
  `0x5093235`) are *not* the terrain path. (`FUN_05014050`'s case math must land
  elsewhere; the byte-read + palette-lookup kernel is still un-disassembled, but
  no longer needs to be for the diagnosis.)
- **The palette (`[0x508d034]`=`src+0x1c`) is 888** — land atlas (1024²)
  `0xff191917 0xff133909 0xff3d170b …`; ✔ matches the captured 888 palettes.
- **The water sheet (512×256, rid 9) palette is desaturated GRAY** —
  `0xff515861` = (81,88,97), `0xff555c65`, `0xff515962`. 565-truncating (81,88,97)
  → (80,88,96) ≈ pm68b's measured port water (80,92,96). So **two stacked
  defects on water**: a gray palette *and* the 565 truncation.

**∴ Final chain** — ⚠️ **PARTLY SUPERSEDED by the headline box.** The kernel does
NOT truncate: it writes the 888 `palette[index]` as a 32-bit dword to the 32-bit
secondary (the render is 888). The 565 is the **16-bit back_buffer** the grab
reads downstream, not a palette-apply step. What stands here: source = 1-byte
indices, palette = 888, kernel = `0x508e12b` faithful. The "truncates to 565"
inference below was wrong — corrected once the secondary vs back_buffer bpps were
measured (see headline box).

**Two now-separable fix targets:**
1. **Global 565** — the palette-apply output format. Extend the live probe to log
   which kernel address fires + dump the SGL output-format global(s) it reads;
   find the init setter the port skips.
2. **Water desaturation (pm68b)** — rid 9's palette is genuinely gray, NOT a 565
   artefact. Same DLL + same asset load ⇒ retail's loaded water palette should be
   the *same* gray, so retail must re-tint/​light it teal at runtime (or load a
   different seasonal `wasser_neu` variant) — find that pass. Compare the port's
   loaded rid-9 palette to the raw `wasser_neu` asset + a retail capture.

### Update-4 next experiment (the fix target)

Either the live `FUN_05014050` probe above, OR a **retail ingame native
capture** (same proxy): if retail's rid-7 palette is also 888 but its composite
is 888, the delta is purely the palette-apply output format — then diff the two
runs' SGL screen/format state for the global. (Retail native ingame needs the
proven `traces/new_game.jsonl` replay wired into `retail_capture.py`, which today
does only input-free anchors.)

## Update-3 next experiment (DECISIVE, cheap): dump+diff the generated kernel

The kernel address is fixed (`0x50932d7` for case 0; the whole codegen region is
`0x508d000..0x5094000`). Both processes run the same DLL, so **dump the ASSEG
bytes in port vs retail and diff** — the differing bytes ARE the 565-vs-888 pack
ops (look for `0xF800/0x07E0/0x001F` masks + 565 shifts vs the 888 `or` at
bits 0/8/16/24). Then disassemble the generator (whatever wrote those bytes,
runs at init) and read the single format/bpp value it switched on. That value's
origin in `sgl_InitScreen` is the port's missing/мis-set init step.

- In the **port** this is a one-shot in-process dump (the port already has
  `sgl_module_base()`); no frida needed for the port side.
- In **retail** dump via frida at INGAME (the proven replay path).

## Update-2 next experiment (SUPERSEDED by Update 3 — kept for context)

1. **Hook the blit worker** `FUN_05014740` (and the routine-table dispatch it
   indexes off `+0x37`) in both port and retail; log which concrete blit/copy
   routine address is chosen for the composite blit. If they differ, walk back
   to what selects it.
2. **Diff the SGL init sequence.** The port's bring-up (`src/main.c`:
   `sgl_InitHardware` → CreateWindow → `sgl_InitScreen` →
   `sgl_SetScreenDimensions` → `AddClipRect`) is leaner than retail's. Trace
   retail's full SGL init call list (esp. `FUN_0501c450` global init, the
   mode-set chain `FUN_05025030/0e0/270/340`, and anything that writes the
   render-mode / blit-routine globals like `DAT_0505f73c`, `DAT_05080b6e`,
   `DAT_05080acc`) and find the step the port skips or mis-orders that leaves
   the rasterizer in a 565-output mode.

## Current best hypothesis (UNCONFIRMED) + the decisive next experiment

The 565 is introduced when the SGL **decodes/blits texels** — either the texture
decode (AIM → surface) quantizes to 565, or the 2D blit worker
(`FUN_05014740`, format-dispatched on the dest `+0x37`/`+0x24`/`+0x25`) writes
through a 16-bit path — into what is ultimately a 32-bit surface, leaving the
565 signature. Since the InitScreen bpp doesn't move it and `AIM_SETVENDOR` is a
stub, the selector is some **other SGL global / init step the port's bring-up
diverges from**, OR AIM decodes to a depth taken from the live D3D device caps
(which differ port vs retail).

**Next experiment (fresh session):** the SGL texture loads happen at **boot,
before the `--sgl-trace` hooks install** (zero `Load*` calls seen in a full
title→INGAME trace), so they must be caught earlier. Install the texload + AIM
hooks at the *earliest* point (hook `LoadLibrary`/the SGL DLL load, or attach in
the suspended-spawn before first run), and:
1. Hook `AIM_GETFILEFORMAT_FROMMEM` / `AIM_CONVERT_RAW` (AIM.dll) and log the
   decoded `AIM_IMAGE` depth for the same texture in port vs retail.
2. Compare the port's vs retail's full SGL bring-up call sequence
   (`sgl_InitHardware`, `sgl_InitScreen`, the mode-set chain
   `FUN_05025030/0e0/270/340`, `FUN_0501c450` global init) for the step that
   sets the render/decode depth.
3. If AIM decode depth tracks the D3D device's displayed format, find where the
   SGL queries it and why the port's windowed device reports differently.

## Reusable diagnostics added this session

- frida agent (`tools/frida/openmare-agent.js`):
  - `force_windowed[L2]` present-params log now includes `BackBufferFormat`.
  - `--d3d9-trace` `UpdateSurface` hook logs `UPDSURF: src[fmt=.. WxH] -> dst[..]`
    plus a LockRect 565-signature sample of the source (composite) surface.
  - `--sgl-trace` logs `TEXLOAD <fn> path=.. arg1=.. arg2=..` for the three
    texture-load exports (fires only if a load happens in-window — see the
    boot-timing caveat above).
  - one-shot `SGLFMT:` probe (screen → `+0x6c` back_buffer fields) at frame ≥335.
- `src/winhook.c` `patch_pp` logs `BackBufferFormat`.

> 📍 SGL: `sgl_GrabScreen` `0x501a390`, `FUN_0500fd20`, build worker
> `FUN_05013500` (`+0xb0` of surface vtable `0x05050ad0`), `FUN_05013350`
> (`&0x10040` → AIM native-load vs convert). Wrapper `DDRAW.dll` @ `0x18000000`.
> Runs: `runs/fmt-retail-fs/`, `runs/fmt-port/`, `runs/bbfmt-*`.
> Supersedes the §565 note in [`ingame-ui-frame.md`](ingame-ui-frame.md).
