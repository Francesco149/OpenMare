# Native Trace Studio — the SGL rasterizer-hook capture layer

How the proxy `ddraw_Dll.dll` captures the render program, and the SGL facts that
make it work. Companion to `docs/plans/trace-studio-native.md` (the build plan)
and `findings/ddraw-dll.md` / `sgl-renderer.md` (the SGL internals).

## Why hook the rasterizer, not the exports

The first capture wrapped the ~35 `sgl_*` draw/state exports. That is bit-exact
for the PORT (the drop-in calls the exports), but **retail draws its UI through
the engine scene-graph (C2DAnimation), which blits via the surface's internal
vtable and bypasses the exports** — so the export capture replays retail's menu
blank. The fix (user decision 2026-06-13): capture one layer down, at the SGL
rasterizer chokepoint — the **secondary surface's vtable** — where EVERY draw
funnels regardless of origin (exports, scene-graph, AND `DrawText`'s per-glyph
blits). Confirmed: retail's menu DOES funnel through vtable[15]; the hook catches
the full menu where the export wrapper saw nothing.

## The hook (proxy/ddraw_proxy.c)

Only TWO exports stay intercepted: `sgl_InitScreen` (windowing + DEV_PARAMS +
install the hook) and `sgl_SwapBuffer` (frame delimiter + arm + finalize). All
draws are caught by patching the **secondary `sgl_surface` vtable** (RVA `0x50fc8`)
slots, via VirtualProtect → save original → install a `__thiscall` interceptor:

| slot | impl       | op captured        | worker args (verbatim → op) |
|------|------------|--------------------|------------------------------|
| 15   | `0x5014740`| blit               | 8 ints → `StretchBitmapRect` |
| 24   | `0x5015330`| FillSolidRect      | 4 ints (x,y,w,h)             |
| 25   | `0x5015440`| ClearBuffer        | 3 ints (mode,color,depthbits)|

Each interceptor (when in the capture window, at the OUTERMOST hook depth) reads
the live state the worker consumes from the SGL globals and emits a
**self-contained op group** — `SetActiveClipper`/`ResetClipper`/`AddClipRect4i`/
`SetClipRect4i`/`Set2dClippingMode`/`SetConstantColor`/`SetColorKey` (+ for blits
`SetRenderSource` of the snapshotted source) — then the draw op. Because every
draw re-emits its full state, a sliced kept frame replays standalone: **no
inherited-state shadow preamble, no font registry, no pixel-delta text hack** (all
removed). The replay loads the real, unpatched DLL and re-issues the export
(`sgl_StretchBitmapRect` etc.), so the same clip/blend kernels re-run ⇒ bit-exact.

## Load-bearing SGL facts (RE'd / confirmed this session)

- **The draw exports forward args 1:1 to vtable[15].** `sgl_StretchBitmapRect(p1..p8)
  → (*active_dest)->vtable[15](p1..p8)`; `sgl_DrawBitmapRect(p1..p6) →
  vtable[15](p1..p6,p5,p6)`. So capturing the worker's 8 args and replaying through
  `StretchBitmapRect` is **positionally faithful** — we never need to decode the
  src/dst-size arg semantics. (sgl-renderer.md "Bitmap-draw vtable dispatch".)
- **ClearBuffer (vtable[25]) re-enters vtable[24]** (`FillSolidRect`) via an
  INDIRECT call through the (now-patched) vtable: `call [edx+0x60]` = `this->vtable[24]`,
  for the `mode&1` color clear. Without guarding, a clear would emit `ClearBuffer`
  AND a spurious full-surface fill. A **re-entrancy depth counter** (SGL renders
  single-threaded) emits ONLY at the outermost hook; the nested fill is suppressed
  (the real `ClearBuffer` reproduces it on replay).
- **`sgl_SetClipRect_4i(l,t,r,b)` writes the 2D clip-rect global `DAT_0506e758..764`**
  directly (RVA `0x6e758/75c/760/764`). The clip-intersect `FUN_05001a90` reads it
  (mode 1 = use it; mode 3 = intersect clipper ∩ it) and writes the effective clip
  to `DAT_0506e314..320`. **Mode 2 uses the active CLIPPER object's rect**
  (`DAT_0506e92c`, set by `sgl_ResetClipper`+`sgl_AddClipRect_4i`), not the global.
  - The replay clip is pinned by emitting the clipper rect (full-DEV for the menu;
    the engine sets the screen clipper once to the whole screen) + the live clip-rect
    global + the mode. Per-widget sub-rect clippers (in-game HUD viewport) need the
    live clipper-OBJECT rect read back — P1.
  - **Do NOT read the effective clip `0x6e314..320` post-call:** `FUN_05001a90`
    early-returns without rewriting it on some paths, so it goes STALE (observed: a
    backdrop blit picking up the previous frame's 41×41 cursor clip).
- Blit live-state globals: source `DAT_0506e980`, constant color `DAT_0506e93c`,
  color key `DAT_05080acc`, 2d clip mode `DAT_0506e898`. The blit also reads the
  SOURCE texture's own `+0x8` colorkey, `+0x37` blend, `+0x34` flags — all captured
  by `snap_tex` and restored on replay.

## Port vs retail render model (matters for capture windowing)

- **Port:** clears mode-3 (full color clear) + fully redraws every frame ⇒ every
  present is self-contained ⇒ any in-window frame replays standalone.
- **Retail:** clears **mode-2 (NO color clear)** and draws the static menu ONCE at
  the MAIN_MENU transition (present 0), then each later frame redraws only the
  cursor. So only the **draw-burst frame** is self-contained; steady-state frames
  are cursor-only deltas on the persisted secondary. Capture retail with the window
  armed AT the burst (`MAIN_MENU+0`), not in steady state.

## Verification status (2026-06-13)

- Port menu: **6/6 BIT-EXACT** via the hook (`menu-final`), text glyphs included.
- Retail menu: **captured** (`retail-menu-effclip`); content (book/menu/title/text/
  cursor) reproduces 1:1. **Open (P1):** the backdrop BACKGROUND — retail's mode-2
  clear leaves the prior loading-screen pixels and the `blend=1` backdrop composites
  onto them; the replay starts from a black secondary, so the surround differs
  (~217 K px). Fix needs the secondary's initial state captured (RES_RAW preamble)
  and/or the blend-1 kernel RE'd (quirk #22). Also P1: the port's `sgl_blit_alpha`
  CPU composites (vegetation/soft sprites) bypass the vtable entirely — in-game port
  capture needs a lock-delta path for those.

## Retail INGAME capture — UNLOCKED (pm71, 2026-06-20)

Native SGL-container capture of **retail past the menu** (INGAME) now works — all
prior retail native captures were MAIN_MENU only. Two fixes in
`tools/trace_studio_native/retail_capture.py` + the proxy:

- **Drive retail to INGAME.** `--input-trace traces/new_game.seg.jsonl` loads the
  proven anchor-gated segtrace as `input_segtrace` + `force_input`, and a
  `--scene-seed` (default `0xC0FFEE` on a replay) pins CRT-rand + turbo-clock +
  `var_total_ms` — the determinism the SUBSCREEN→INGAME dialog-confirm needs to
  land reproducibly (without it the confirm fires at the right frame but the
  transition stalls). Mirrors the proven `frida_capture.py` recipe;
  `runs/ctrl-ingame` is the no-proxy control (INGAME@339 in ~2 s).
- **Proxy `fs_force` knob (`ddraw_proxy.c`).** The proxy's `sgl_InitScreen` override
  forced fullscreen→0 (and dims→1280×1024×32) for menu-diff parity. That HANGS
  retail's town-load world-build: retail re-creates the D3D9 device at town-load
  (a 2nd `CreateDevice`), and the windowed-cooperative surface path the forced
  fullscreen=0 takes never completes the build (vs the exclusive-DDraw path
  fullscreen=1 takes — cf. [`render-565-quantization.md`](render-565-quantization.md)).
  Fix: `sgltrace.cfg` `fs_force=0` (+ `force_w=0`) makes the proxy a transparent
  InitScreen passthrough — retail runs at its native **800×600×16 fullscreen=1**,
  with the agent's `force_windowed` doing the windowing (identical to the control).
  `retail_capture.py` writes this cfg automatically when `--input-trace` is set.
  Forcing EITHER fullscreen→0 OR dims→1280×1024 hangs it; native is the only config
  that reaches INGAME.

**Capture limitation surfaced.** Retail's in-game terrain is a **town-load bake**
into a 32-bit offscreen (`resid 7`), blitted per-frame. The bake's draws render
through *that offscreen's* surface vtable — but the proxy hooks only the
**secondary** surface vtable, so it captures `resid 7` as a *snapshot*
(already-baked) and never sees the bake's tile blits (0 draws-into-offscreen across
presents 107..206). To capture an offscreen bake (e.g. to pin the water teal — see
[`water-desaturation.md`](water-desaturation.md)) the proxy must hook offscreen
surface vtables too, or use a Frida hook on the bake. Steady-state INGAME capture
(sim sprites, the final composite, the baked terrain snapshot) works today.
