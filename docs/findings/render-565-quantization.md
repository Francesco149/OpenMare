# The port-wide 565 quantization vs retail's 888 — investigation (M2 fidelity)

**Symptom.** Every pixel the drop-in renders carries the 5/6/5 truncation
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

## Update-2 next experiment (the precise remaining target)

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
