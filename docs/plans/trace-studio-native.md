# Native Trace Studio — capture the SGL render program, replay bit-exact

**Status (2026-06-13): P0 PROVEN + rasterizer-hook capture landed.** A proxy
`ddraw_Dll.dll` captured the full title-screen SGL call + resource stream from the
real port, and a separate `replay.exe` re-rendered every frame **0 bytes / 0
pixels different** vs the proxy's own secondary-surface reference — at **1.18 ms /
frame** resident reconstruction (1280×1024). Capturing the SGL command stream +
resources IS sufficient to re-render frames exactly as the game did.

**Capture rewritten to the rasterizer hook (the user's chosen layer).** Capture no
longer wraps the `sgl_*` draw/state exports — it patches the secondary surface's
blit/fill/clear vtable slots (15/24/25) where EVERY draw funnels, and emits a
self-contained op group per draw (state read live from the SGL globals). Results:
- **Port menu BIT-EXACT** through the hook (`runs/.../menu-final`, 6/6 frames
  rgb_gt8=0) — including **text glyphs captured as slot-15 blits**, so the old
  pixel-delta text hack + font-atlas machinery are RETIRED.
- **Retail menu now CAPTURES** via the hook (`runs/.../retail-menu-effclip`): the
  C2DAnimation scene-graph DOES funnel through vtable[15] — frame 0 (present 0) is
  the full draw burst (800×600 backdrop + version text + cursor, 3 textures). This
  validates the capture-layer decision: the exports it bypasses replayed blank;
  the hook catches them. **Menu CONTENT (book/menu items/title/text/cursor)
  reproduces 1:1** vs retail's own secondary reference.
- **Open (P1):** retail's menu **backdrop background** doesn't yet replay — retail
  clears mode-2 (no color clear), so present-0 inherits the prior loading-screen
  pixels, and the `blend=1` backdrop composites onto them; the replay starts from a
  fresh (black) secondary, so the surround differs (~217 K px). Needs the secondary
  initial-state captured (a RES_RAW preamble) and/or the blend-1 kernel RE'd
  (quirk #22 territory). Also P1: per-widget sub-rect clippers (in-game HUD
  viewport) need the live clipper-object rect — the menu's clipper is full-DEV, so
  the capture pins full-DEV for now. See findings/native-trace-studio-capture.md.

This is OpenMare's port↔retail visual workhorse, modeled on openrecet's
`tools/trace_studio_v3/` (RenderDoc-for-the-game: capture the render *program*,
not screenshots; replay it on demand; scrub port|retail side-by-side, frame-exact).
**It replaces the retired web trace studio** (all web tooling is abandoned except
the llm-feed — user, 2026-06-13). In-game verification moves here (scrub nearby
frames).

## Why this works for Patrician (the crux RE)

Patrician renders through the Ascaron **SGL renderer `ddraw_Dll.dll`** — a
software 2D rasterizer that composites every sprite/fill/text into a CPU
"secondary" surface, then `Blt_RC`s it to the screen back-buffer and presents via
`sgl_SwapBuffer`. Below SGL is the GOG `ddraw.dll` → D3D9 shim, but that layer is
just a final-surface present (a PNG — useless). **The rich render program is SGL's
198 `sgl_*` exports** (the analog of openrecet's D3D8 draw calls).

Crucially, **both the port and retail load the same real `ddraw_Dll.dll` by
name**, so ONE proxy captures both sides with byte-identical semantics — the same
"one shared proxy" win openrecet has. And SGL is a CPU rasterizer ⇒ replay is
deterministic ⇒ bit-exact, even more robustly than openrecet's GPU path.

See `docs/findings/sgl-renderer.md` + `ddraw-dll.md` for the SGL API/internals.

## Architecture

```
tools/trace_studio_native/
  format/sgltrace_format.h   # the flat binary container (proxy + replay + py share)
  proxy/ddraw_proxy.c        # the capture proxy ddraw_Dll.dll (+ gen_def.py, intercept_list.h)
  replay/replay_core.{c,h}   # resident SGL replay core (reuses src/sgl.c + winhook.c)
  replay/replay.c            # thin CLI: --verify-dir, --frame/--out, --bench
  sgltrace.py                # python container reader + bit-exact slicer
  viewer/                    # native ImGui/d3d9 scrub viewer (TODO)
```

### 1. Capture — a proxy `ddraw_Dll.dll`
Forwards all 198 `sgl_*` exports to the renamed real DLL (`ddraw_Dll_orig.dll`)
via a generated `.def`. Frame delimiter = `sgl_SwapBuffer`; windowed by present-
count `[capframe, capframe+capcount)` (cfg for the port; `OrSglArmRelative` at an
anchor for retail's nondeterministic load — the agent calls it relative to the
proxy's own present clock). `sgl_InitScreen` forces windowed (`fullscreen=0`) +
the studio res (1280x1024x32) so port and retail match. Retail spawns with
`/nointro` (the Bink intro is a separate fullscreen process).

**Capture layer = the SGL RASTERIZER chokepoint (user decision 2026-06-13), NOT
the `sgl_*` draw exports.** The export-level capture is bit-exact for the port,
but RETAIL draws the menu (and possibly in-game terrain) through the engine
scene-graph (C2DAnimation), which blits via the surface's INTERNAL vtable,
bypassing the exports — so it would replay blank. The robust fix: hook the
active-dest surface's vtable where EVERY draw funnels (exports, scene-graph, AND
`DrawText`'s per-glyph blits — which also retires the pixel-delta text hack):
- secondary vtable @ RVA `0x50fc8` (sgl_surface, `PTR_FUN_05050fc8`):
  - slot **15** `FUN_05014740` — blit (8 args: sx,sy,dx,dy,sw,sh,dw,dh).
  - slot **24** `FUN_05015330` — FillSolidRect (4 args: x,y,w,h).
  - slot **25** `FUN_05015440` — ClearBuffer (2 args: mode,color).
  Patch these slots (VirtualProtect → save original → install a `__thiscall`
  interceptor). At each, read the LIVE state the blit uses and emit a
  SELF-CONTAINED op (no inherited-state shadow needed):
  - active source `DAT_0506e980` (RVA `0x6e980`) → snapshot (snap_tex) → resid.
  - constant color `DAT_0506e93c` (`0x6e93c`); colorkey `DAT_05080acc` (`0x80acc`).
  - clip rect `DAT_0506e314..320` (`0x6e314/318/31c/320`); 2d-clip-mode
    `DAT_0506e898` (`0x6e898`); source blend byte `+0x37`.
  Emit the EXISTING ops (SetRenderSource resid + SetConstantColor + SetColorKey +
  SetClipRect_4i + Set2dClippingMode + StretchBitmapRect/FillSolidRect/ClearBuffer)
  so the REPLAY is ~unchanged (replay loads the real, unpatched DLL → real blit).
The export wrappers for the DRAW calls go away; state exports stop being
intercepted (read from globals instead); only `sgl_InitScreen` + `sgl_SwapBuffer`
stay export-intercepted (DEV_PARAMS/windowing + frame delimiter + arm). Outside
the window nothing is recorded. (Port `sgl_blit_alpha` CPU composites still bypass
the vtable — keep the LockTexture-delta path for those if a port frame needs it.)

- **Resources** = source bitmaps bound via `sgl_SetRenderSource(ptr)` (positive
  handle) — snapshot the pixels at draw time via `sgl_LockTexture`, content-hash
  (fnv1a-64) dedup'd across the whole window. Negative sentinels (-1 secondary, -3
  back_buffer) pass through (resolve in the replay's own SGL).
  - **Texture-format fidelity (the in-game RE).** The blit's blend/colorkey kernel
    is keyed on the source's bpp, so a texture must be recreated in its NATIVE
    format. Per source we capture: pixels, `bpp` (`+0x24`), blend byte (`+0x37`),
    the format/colorkey-enable flags (`flags_34` @ `+0x34`, low 3 bits enable the
    key), the per-texture colorkey (`+0x8`, what `sgl_GetColorKey` reads), and —
    for 8-bit sources — the 256-ARGB palette (the lock-result `out[1]`). Replay:
    `sgl_CreateMemoryTexture(w,h, flags|0x20)` makes a true 8-bit surface
    (`Resize` keys bpp on `format_flags & 0x20`), then memcpy pixels +
    `sgl_ChangePalette` + poke `+0x37`/`+0x8`. Without this the in-game terrain
    (78/86 tiles are 8-bit palettized + magenta colorkey) replayed black/magenta;
    with it, the full town (terrain/water/buildings/NPCs) is RGB bit-exact.
- **Inherited state** = a scalar-state shadow (constant color, blend, clip mode,
  active clipper, color key, text mode, render source/dest, font) emitted as a
  preamble at each kept frame so a sliced frame replays standalone.
- **Text + CPU composites** = `sgl_DrawText` (and later `sgl_blit_alpha`) write the
  secondary directly, bypassing the SGL draw API and using an atlas alpha/colorkey
  format that's not faithfully reproducible from a recreated atlas. So we capture
  the **pixel delta**: snapshot the secondary before/after, store the changed
  region's final pixels (content-hash dedup'd as `RES_RAW`), and replay them with a
  straight copy (`RawBlit`). The semantic `DrawText(x,y,str)` is also recorded for
  the studio's richer per-frame info.
- **Readback** = the **render region** (DEV w×h, top-left of the secondary, which
  is allocated desktop-sized) — deterministic + crops the desktop-pad garbage. Both
  proxy reference and replay read it identically ⇒ fair bit-exact compare. The 565
  gap lives in texel decode, so the secondary captures it.

Output goes to Windows-LOCAL `%LOCALAPPDATA%\openmare\trace` (never the 9p mount —
that throttles the engine). Config via `sgltrace.cfg` next to the DLL.

### 2. Replay — resident SGL core
`omreplay_open` brings up a real SGL screen ONCE exactly as the port does (reuses
`src/sgl.c` + `src/winhook.c` — the proven windowed override), recreates every
captured source bitmap (`sgl_CreateMemoryTexture` + lock + memcpy + the `+0x37`
blend byte), and indexes each kept frame. `omreplay_render(idx)` re-issues just
that frame's call section into the live secondary and reads it back — 1.18 ms.

### Two-replay-core isolation (viewer, TODO)
SGL uses DLL GLOBALS (active dest, the 2048-slot texture table) — unlike D3D8's
independent devices. So two cores (port + retail) in one process need either two
physically-distinct DLL copies (LoadLibrary → separate globals) or two replay
SUBPROCESSES + shared-memory frames (more robust — the GOG ddraw wrapper may also
have globals). Decide when building the viewer.

## Phases (de-risk first; commit in logical units; `/clear` at boundaries)
- **P0 — Replay-fidelity spike ✅ DONE (2026-06-13).** Proxy + container + replay.
  - **Menu:** title frame **0 px / 0 byte bit-exact** at 1.18 ms (clears, fills,
    bitmap blits, textures, scalar state, composite, text via pixel-delta).
  - **In-game (`--render-town`, the real use case):** the full town
    (3553 iso-blit draws, 86 textures, 78 of them 8-bit palettized) replays **RGB
    bit-exact** (rgb_gt8=0, maxdelta=0) once the texture-format recipe above
    (8-bit surface + palette + colorkey + flags_34) landed. A 717-px alpha-only
    residual remains — invisible (alpha isn't a displayed channel; the viewer
    uploads X8R8G8B8) — likely an uncleared-secondary-alpha inherited-state diff.
  - `port_capture.py` drives stage→capture→restore→replay-verify (pristine
    `ddraw_Dll_orig.dll`, auto-restore on crash). Go/no-go on the whole bet: **GO.**
- **P1 — Capture drivers + retail.** `port_capture.py` (stage proxy in the game
  dir with pristine restore → run → pull from LOCALAPPDATA → replay-verify
  bit-exact). `retail_capture.py` (Frida spawn + `OrSglArmWindowAt` anchor-relative
  arming, reusing `frida_capture.py`). Then the in-game 2D HUD (the current work
  front) + the iso/mesh draw calls (`sgl_DrawIsoTile`/`DrawMesh`) for the world.
- **P2 — Sync-by-identity + slice cache + window loop.** Port openrecet's
  `(anchor#occ, offset)` join, content-addressed retail cache, window-aware
  early-exit, capture-once/slice-many loop.
- **P3 — Native viewer.** ImGui + d3d9 UI hosting two SGL replay cores
  (port|retail|diff), scrub + diff ribbon + per-frame state/draw-program panels +
  marks → llm-feed. The in-game verification workhorse the user scrubs.
- **P4 — Retire the web trace studio.** Remove `tools/trace_studio` +
  `trace_studio_web` + `trace_studio.py` and all references once the native studio
  is the working tool.

## Conventions
- Build inside `nix develop`: `make -C tools/trace_studio_native/proxy` +
  `.../replay`. mingw i686 (matches the 32-bit SGL DLL).
- Signatures are authoritative in `src/sgl.h`; the export list comes from
  `objdump -p vendor/original/ddraw_Dll.dll` (gen_def.py re-derives it).
- The proxy intercept set lives in `proxy/intercept_list.h` (single source of
  truth for the .def + the C bodies + the real-fn resolver).
