# Plan: own the SGL Screen + a 32-bpp windowed D3D9 device (`src/sgl_impl/`)

> Decision 2026-05-29 (user, via the cursor-gap triage): take the
> **own-D3D9-device** path rather than coercing the GOG wrapper's windowed
> surface. Goal: the drop-in constructs a Windowed **32-bpp** D3D9 device and
> the SGL **Screen + secondary surface** itself, so SGL's rasterizer
> composites 32-bit RGBA correctly (fixes the blown-out cursor) and we own a
> true 800×600 windowed present (the STATUS top blocker).
>
> Grounded in `findings/ddraw-dll.md` (`sgl_InitScreen`, activate, present),
> the `src/sgl_impl/*.h` skeleton (screen/surface/back_buffer/dispatch
> layouts), and engine-quirk #22 (16-bpp secondary can't composite RGBA;
> proven live 2026-05-29 — see PROGRESS pm #2).
>
> ⚠️ **REVISION 2026-06-02 — the cursor rationale below is partly wrong.** P0's
> runtime probe (done — see §P0) proves the SGL secondary is **already 32-bpp**
> (pitch 3200 = 800×4), *not* 16-bpp. The blown-out cursor is NOT a secondary-
> format problem; it's that **`sgl_DrawBitmapRect`'s blit worker (`FUN_05014740`)
> has no RGBA source-alpha *lerp* — index 3 is additive**, and retail draws the
> cursor through the DLL's internal C2DAnimation blit (it never calls the
> worker). So "own a 32-bpp secondary" would NOT fix the cursor by itself; the
> cursor fix lives in **Inc-5** (reproduce/own the internal alpha-blit, or
> CPU-composite into the secondary CPU buffer). The own-device path is still
> valuable for the **true 800×600 windowed present** (STATUS top blocker), just
> not motivated by the cursor anymore. Full data: PROGRESS 2026-06-02.

## Why this, not the wrapper-coercion

The SGL secondary (`DAT_05080b38`) is a **plain CPU pixel buffer** the SGL DLL
allocates in `Resize` (`FUN_05013800`): `+0x18` base, `+0x24` bytes/pixel,
`+0x28` stride. Its 16-bpp comes from the screen's display format, which the
GOG ddraw→D3D9 wrapper reports as **R5G6B5 in windowed mode** (banding-proven).
Coercing just the wrapper's surface leaves the present path (wrapper's D3D9
expecting 16-bpp) mismatched. Owning the device + Screen keeps the whole chain
consistently 32-bpp and removes the wrapper from the takeover path entirely.

## Approach: HYBRID (own the frame, reuse SGL's rasterizer)

We do NOT reimplement the 198 SGL exports. We reuse `ddraw_Dll.dll`'s
rasterizer (it draws into a CPU buffer — no GPU dependency) and own only:
1. the **D3D9 device** (Windowed, `D3DFMT_X8R8G8B8`, 800×600), created by us
   via `d3d9.dll` directly — NOT through the GOG `ddraw.dll` wrapper;
2. the **Screen / surfaces** the rasterizer draws through, forced to 32-bpp;
3. the **present path** (our code Locks the D3D9 backbuffer, copies the 32-bpp
   secondary CPU buffer into it, `Present`), replacing `sgl_SwapBuffer`.

> ⚠️ ALTERNATIVE if the hybrid proves infeasible (e.g. the SGL ctors are too
> entangled with the wrapper's ddraw to construct standalone): fall back to a
> from-scratch `openmare_sgl.dll` reimplementing the exports the drop-in path
> needs. Bigger; decide at Inc-1's spike result.

## Prerequisite RE (must finish before Inc-2 — these are ddraw-dll.md's open
## action items, now load-bearing)

- **P0 — RUNTIME-CONFIRM the actual root cause before building anything.
  ✅ DONE 2026-06-02 (`tools/analyze/cursor_blit_probe.py`).** Findings:
  (a) **dest secondary is 32-bpp** — `+0x20/0x22` = 800×600, pitch `+0x28` =
  3200 (= 800×4), format byte `+0x34` = `0x40` (`&0x20`=0, not palettized);
  (b) cursor texture `+0x37` = 3, dims 40×40, pitch 0xa0 (32-bit RGBA);
  (c) `DAT_0508d085` = the copied source blend byte (3);
  (d) **retail never calls the worker** `FUN_05014740` at all (45 s windowed
  loose probe at the menu → 0 calls) — retail blits the cursor via the SGL DLL
  internal C2DAnimation path. **Verdict:** the own-device "make the secondary
  32-bpp" angle does NOT fix the cursor (the secondary is already 32-bpp). The
  cursor failure is that **blend index 3 for RGBA is additive** (`dst += src·α·cc`),
  and the DLL has no RGBA-lerp blit reachable from `sgl_DrawBitmapRect` (swept
  bytes 0..6, all constant-colors, two-pass multiply+add — none lerp). The 1:1
  cursor fix is **Inc-5** territory (own/replicate the internal alpha-blit, or
  CPU-composite into the secondary CPU buffer). User deferred 2026-06-02.
  *(Original P0 note retained below for context.)*
  ⚠️ P1 (done 2026-05-29) **falsified the "16-bpp secondary" premise.** The
  secondary's `Resize` (`FUN_05013800`) only ever sets `bpp_byte = 4`
  (32-bpp, the `format_flags & 0x20 == 0` path) or `1` (8-bpp palettized,
  `0x20` set) — **there is no 16-bpp Resize path**, and activate calls
  `secondary->Resize(w,h,0)` → **the SGL secondary CPU buffer is 32-bpp.**
  So engine-quirk #22's "the secondary is 16-bpp → can't composite RGBA" is
  almost certainly mis-attributed: the 16-bpp R5G6B5 banding in the grab +
  the *opaque* (BG-occluding) cursor must originate elsewhere — likely the
  wrapper's **borrowed primary/present surface** (`surface.pad_40 != 0` =
  borrowed buffer), or the `sgl_GrabScreen(2,…)` target is not the secondary.
  **Before any device build, hook with Frida at the cursor blit and read:**
  (a) the dest surface's `+0x24` bpp_byte, (b) the cursor texture's `+0x37`,
  (c) `DAT_0508d085`, (d) which surface `sgl_GrabScreen(2,0)` reads. This
  decides whether the own-device path even addresses the failure, or whether
  it's a blend-mode / borrowed-primary issue with a far smaller fix.
- **P1 — secondary bpp origin. ✅ DONE (see P0):** Resize is 32/8-bpp only;
  secondary is 32-bpp. The 16-bpp is NOT the secondary.
- **P2 — per-frame Screen/surface vtable slots.** Survey which slots SGL
  calls on the active screen (`DAT_05080b3c`) + active dest
  (`DAT_0506e984`) during one composited frame (the present path:
  `Blt_RC` slot 19, `FillSolidRect` 24, `ClearBuffer` 25, plus `SwapBuffer`
  / `GrabScreen`). Runtime vtable dump via Frida. That's the contract our
  owned objects must satisfy.
- **P3 — present internals.** What `sgl_SwapBuffer(2)` + the
  `end_of_frame` `Blt_RC(0)` composite actually do (secondary → primary →
  wrapper present), so our replacement reproduces the pixel path.

## Increments (each independently verifiable)

**Inc 1 — D3D9 device spike (de-risk).** Create our own Windowed 32-bpp
`IDirect3DDevice9` (800×600, `X8R8G8B8`) in `src/sgl_impl/`, in a normal
caption window, present a test pattern. Proves we can get a true 32-bpp
windowed swap chain under WSLInterop **without** the GOG wrapper.
> 🟢 **Risk largely retired already:** the GOG wrapper's own `CreateDevice`
> succeeds today with `Windowed=1, BackBufferFormat=21` (A8R8G8B8 = 32-bpp)
> under WSLInterop (logged via the winhook). So windowed 32-bpp D3D9 *works*
> here — the bug is only that the wrapper's DirectDraw-emulation allocates the
> SGL **secondary** at 16-bpp. Inc-1 just confirms we can stand up our own
> device (or reuse the wrapper's 32-bpp one) and present.

**Inc 2 — own Screen + 32-bpp secondary.** Construct the Screen (0x7c) +
back_buffer (0x254) + secondary (0x48, **bpp=4**) + primary, using the SGL
DLL's own ctors where they're standalone (`FUN_05024630` screen,
`FUN_0501bf30` secondary, …) or our equivalents. Resize the secondary to
800×600×32. Verify via a direct rasterizer poke (`sgl_FillSolidRect` +
`sgl_GrabScreen`) that the grabbed secondary is **32-bpp (no R5G6B5
banding)**.

**Inc 3 — install our Screen as active.** Intercept `sgl_InitScreen` (or
`sgl_attach_window`) so SGL adopts our Screen (`DAT_05080b3c`) instead of the
wrapper-routed one; skip the GOG wrapper's window/device takeover entirely.
Verify the title screen still renders (BG + menu) into our 32-bpp secondary.

**Inc 4 — own present.** Replace `end_of_frame`'s `Blt_RC`+`SwapBuffer` with
our composite: Lock the D3D9 backbuffer, copy the 32-bpp secondary buffer in,
`Present`. Verify a live windowed frame at true 800×600.

**Inc 5 — the payoff.** Re-grab the feather cursor (the original driver):
soft alpha + baked drop-shadow composite 1:1 with the reference
(`/tmp/cursor_expected_vs_port.png` method). **Live user eyeball** per
`feedback_validate_subjectively`.

## Verification loop

Per increment: headless 32-bpp grab + banding check (engine-quirk #22 method)
→ then a live windowed eyeball. The cursor composite-diff (real `feder0003.tga`
source-alpha "over" the same BG vs the port grab) is the end-to-end oracle.

## Risks / unknowns

- WSLInterop D3D9: own-device windowed present may hit the same wall as
  `--fullscreen` ("likely fails under WSLInterop"). Inc-1 is the go/no-go.
- SGL ctor entanglement with the wrapper's ddraw — may force the from-scratch
  fallback (see ALTERNATIVE).
- Keeping retail bootable later is a non-goal for now; scope is the drop-in
  window path (ddraw-dll.md action item 4).
