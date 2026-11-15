# The GOG DirectDraw→D3D9 wrapper (`ddraw.dll`) — window takeover & windowed mode

> Covers `vendor/original/ddraw.dll` — **not** the Ascaron SGL renderer
> (`ddraw_Dll.dll`, see [sgl-renderer.md](sgl-renderer.md) /
> [ddraw-dll.md](ddraw-dll.md)). This is GOG's own generic DirectDraw
> shim that intercepts the game's `DirectDrawCreate` and re-implements it
> on Direct3D 9. It ships across **many** GOG classic re-releases, so this
> writeup is reusable for future GOG ports — the `dxcfg.exe`/`dxcfg.ini`
> triad is the GOG signature.

## Identity

- `ddraw.dll` (~1.5 MB), imagebase **`0x18000000`**, in the game dir next
  to a config GUI `dxcfg.exe` and a config file `dxcfg.ini`.
- The game's *real* renderer (`ddraw_Dll.dll`, the SGL engine) statically
  imports `DDRAW.dll` — so the SGL's `DirectDrawCreate`/`IDirectDraw7`
  calls land in this wrapper, which proxies them onto D3D9.
- No official name beyond "the GOG DirectX wrapper", no published schema.
  Community schema doc:
  <https://www.mobile-infanterie.de/wiki/doku.php?id=en:game_tech:gog.com_directx_wrapper>.

## The window takeover (the M0b root cause)

When the SGL brings up the screen (`sgl_InitScreen`), the game's 800×600
caption window comes back as a **borderless `WS_POPUP` sized to the full
desktop (1920×1080)**, with the 800×600 frame drawn 1:1 in the top-left
and the rest cleared (gray). This is **not** the SGL DLL — the SGL's
windowed path is provably benign:

- `sgl_screen::activate` (`FUN_05024cb0`) gates its style-strip +
  `MoveWindow(0,0,SM_CXSCREEN,SM_CYSCREEN)` on `screen+0x50 != 0`
  (the fullscreen flag). Our windowed run reads `screen+0x50 == 0`, so
  that branch is skipped.
- The SGL's DirectDraw coop level is `DDSCL_NORMAL` (=8) in windowed mode
  (`FUN_05025030`), not `EXCLUSIVE|FULLSCREEN`.
- The SGL's window subclass (`FUN_05024850` via trampoline `0x05024af0`)
  is *cooperative*: on `WM_SIZE` it resizes the back buffer to the new
  client rect and chains everything else to our original WndProc. It does
  not fight a resize.

The takeover is done by **the wrapper**, confirmed by a live user32
backtrace (`tools/analyze/window_takeover_trace.py`): during
`sgl_InitScreen`, three calls originate from `DDRAW.dll`:

```
SetWindowLongA(hwnd, GWL_STYLE,  0x80000000)   ; WS_POPUP   @ ddraw.dll RVA 0x1ecf8
SetWindowLongA(hwnd, GWL_EXSTYLE,0x0)          ;            @ ddraw.dll RVA 0x1ed04
SetWindowPos  (hwnd, HWND_BOTTOM, 0,0,1920,1080, 0x64)      @ ddraw.dll RVA 0x1ed34
```

### The gate: `GetClassNameA(hwnd) == "VideoRenderer"`

The function at **`ddraw.dll` RVA `0x1ec00`** (vaddr `0x1801ec00`) decides
windowed-vs-borderless by the window's **class name**:

```
GetClassNameA(hwnd, buf, 0x104)
if (strcmp(buf, "VideoRenderer") == 0) {
    SetWindowPos(hwnd, 0, x, y, cx, cy, 0x14)   ; benign reposition, NO style change
} else {
    SetWindowLongA(hwnd, GWL_STYLE, WS_POPUP)   ; ← the takeover
    SetWindowLongA(hwnd, GWL_EXSTYLE, 0)
    SetWindowPos(hwnd, HWND_BOTTOM, 0,0,desktopW,desktopH, 0x64)
    PostMessageA(...)
}
```

`"VideoRenderer"` is almost certainly the class of a child window the
wrapper creates for its own D3D9 output in true windowed mode. The game's
top-level window has an MFC class (`Afx:…`), so it always falls into the
**else** branch → borderless takeover. **This is the key lead for native
windowed mode** — see "Open / next" below. (Confirm against the full
Ghidra decompile in `docs/decompiled-ddraw/`.)

## `dxcfg.ini` config — read, but does NOT change the OS window

The wrapper reads its config from the **game-dir `dxcfg.ini`** (verified:
`GetPrivateProfileStringW(app="dxcfg", …, lpFileName="C:\…\dxcfg.ini")`),
section `[dxcfg]`, keys: `display`, `presentation`, `aspect`, `scaling`,
`vsync`, `gamma`, `anisotropic`, `antialiasing`.

- Valid value tokens present in the DLL (UTF-16): `desktop`, `windowed`,
  `fullscreen`, `application`. There is **no resolution string** like
  `800x600` in the DLL, so `display=800x600` is rejected (the forum
  "explicit resolution" recipe is for a different wrapper build).
- **Gotcha — CRLF:** `GetPrivateProfileString` mis-parses if a key line
  has bare-LF endings. Editing `dxcfg.ini` from WSL with `sed` silently
  rewrites LF; the wrapper then reads empty → falls back to defaults.
  Always preserve CRLF (`open(..., 'wb')`, keep `\r\n`).
- **Result:** with CRLF correct, the wrapper *does* read
  `display=windowed` / `presentation=windowed` (confirmed by hooking the
  return buffer), **but the OS window is still borderless desktop-size.**
  So for *this* wrapper build, the `display`/`presentation` keys affect
  the D3D9 device/scaling, not the top-level window decoration. Config
  alone does **not** give a native decorated window here.

## The working override (Frida-proven) — force windowed by arg-rewrite

`/tmp/hook_window_exp.py` (Frida): intercept the wrapper's own window
calls and rewrite the args so the takeover produces a caption window:

```js
// user32!SetWindowLongA, caller == ddraw.dll, GWL_STYLE(-16):
args[2] = WS_CAPTION|WS_SYSMENU|WS_VISIBLE          // 0x10C80000
// user32!SetWindowPos, caller == ddraw.dll, cx>1000||cy>800:
args[2]=cx_centered; args[3]=cy_centered; args[4]=806; args[5]=629  // 800x600 client + frame
```

**Result (user-confirmed): the window IS windowed** (`GWL_STYLE` reads
back `0x14c80000`, WS_CAPTION set, WS_POPUP clear). **Caveat:** the
background renders **scaled down** — the wrapper's D3D9 swapchain is still
sized to the desktop (`display=desktop`), so it scales the 800×600 frame
into a desktop-size region that then sits in our small window. So the
window-only rewrite is necessary but **not sufficient**: a true 1:1
windowed result also needs the swapchain at 800×600. Two ways to get
there, TBD:
  1. Make the wrapper take its windowed path by giving the SGL window the
     `"VideoRenderer"` class (or otherwise satisfy the RVA-0x1ec00 gate) —
     the "do it natively" route.
  2. Additionally hook the wrapper's D3D9 device-creation present-params
     to 800×600 — the "force it" route.

## Lever map — what each override produces (all user-confirmed)

| approach | resulting style | resulting size | background |
|----------|-----------------|----------------|-----------|
| default (game's `Afx:` class) | borderless `WS_POPUP` | desktop (1920×1080) | 1:1 in top-left, gray gutter |
| spoof `GetClassNameA`→`"VideoRenderer"` | **`WS_CAPTION` kept** | desktop (maximized-looking) | — |
| hook `SetWindowLong`+`SetWindowPos` (caller=ddraw.dll) | `WS_CAPTION` | **800×600** | scaled-down (swapchain still desktop) |

**Conclusion: the wrapper cannot natively produce an 800×600 window for the
game.** It always sizes the game window to the desktop; the `VideoRenderer`
branch only spares the caption. A clean 1:1 800×600 windowed result needs
**two** overrides together:
  1. **Window** → `WS_CAPTION` + 800×600 (hook the wrapper's
     `SetWindowLongA`/`SetWindowPos`, or spoof the class for caption + still
     hook the size).
  2. **D3D9 swapchain** → 800×600 (hook the wrapper's `CreateDevice`/`Reset`
     present-params `BackBufferWidth/Height`; `dxcfg` has no resolution
     token to do this). Otherwise the wrapper scales the 800×600 SGL
     surface across a desktop swapchain and the result is mis-scaled in
     the small window.

**PROVEN (2026-05-29, user-confirmed "perfect 800x600 window, 1:1").** Both
overrides together give a true 1:1 800×600 window. The wrapper's
`CreateDevice` `D3DPRESENT_PARAMETERS` already has `Windowed=1`; only
`BackBufferWidth/Height` were desktop (1920×1080) — rewriting them to
800×600 returns `D3D_OK` and renders correctly. Reference implementation
(Frida, also the dev/visual aid): `tools/analyze/force_windowed.py`. The
hook points:
  - `user32!SetWindowLongA` (GWL_STYLE) when caller is `ddraw.dll` → `WS_CAPTION|WS_SYSMENU|WS_VISIBLE`
  - `user32!SetWindowPos` when caller is `ddraw.dll` and size≈desktop → 800×600 client
  - `d3d9!Direct3DCreate9` → `IDirect3D9::CreateDevice` (vtbl+0x40) and
    `IDirect3DDevice9::Reset` (vtbl+0x40) → `pp.BackBufferWidth/Height = 800/600`,
    `pp.Windowed=1`, `pp.FullScreen_RefreshRateInHz=0`.

**DONE in `src/` (2026-05-29, user-confirmed "that worked").** Ported to
an in-process hook in `src/winhook.c` — `winhook_install_ddraw_windowed()`,
called from `main.c`'s SGL bring-up (windowed default; `--fullscreen`
skips it). It **IAT-patches the loaded `ddraw.dll`'s** imports of
`user32!SetWindowLongA`, `user32!SetWindowPos`, and `d3d9!Direct3DCreate9`,
then patches the `IDirect3D9::CreateDevice` / `IDirect3DDevice9::Reset`
vtable slots (index 16, offset 0x40). Patching the wrapper's *own* IAT
means only its calls are rewritten. No Frida, no proxy DLL.

## ⚠ CORRECTION (2026-05-29 pm) — the "1:1" recipe CROPS a real scene

Revisiting the above against **retail (`Patrician3.exe`) showing the real
main menu** (Frida harness `--window-rect`, not the drop-in): the
back-buffer override does **not** produce 1:1 — it **crops** the scene
(zoomed-in, partially cropped, with a black gutter on the left). The
earlier "perfect 800×600 1:1" was almost certainly judged on an early
blank/clear frame, before a real scene exposed the offset.

**Root cause (call-traced, retail, all hooks confirmed firing or not):**
the wrapper (`DDRAW.dll`) computes its present quad as the **4:3 fit of the
desktop** — observed via the host-cursor clip it sets:
`ClipCursor(291,74,1731,1154)` = **1440×1080** on a 1920×1080 desktop. That
geometry is computed **internally**; it is NOT derived from any
interceptable Win32/D3D9 screen query — all of these were hooked and either
did not fire from `DDRAW.dll` or returned values it ignored:
  - `GetSystemMetrics(SM_CXSCREEN/CYSCREEN)` — only `ddraw_dll.dll` (the SGL
    layer) calls it (→1920/1080); the wrapper does not.
  - `IDirect3D9::GetAdapterDisplayMode` (vtbl slot 8) — never called.
  - `gdi32!GetDeviceCaps(HORZRES/VERTRES)` — never called.
  - `user32!GetClientRect` / `GetWindowRect` — never called from the wrapper.
  - `PostMessageA(WM_SIZE)` to the game HWND carries **800×600** (correct) —
    so the SGL window resize is fine; WM_SIZE is not the lever.

So shrinking the D3D9 back-buffer to 800×600 leaves the wrapper drawing a
1440×1080 quad offset ~+240 in x → it overflows the small buffer (left
gutter + zoom). Redirecting the quad needs **decompile-level work inside
`ddraw.dll`'s present/blit path** (likely the size is handed over from the
SGL layer via the DirectDraw surface dimensions, or cached in the wrapper's
own init before our hooks matter). Deferred — not worth it for a dev window.

**What the harness ships instead (`--window-rect WxH[+X+Y]`, user-confirmed
2026-05-29):** a reliable, movable, sized **titled window** = caption-style
+ `SetWindowPos` size/pos override + the `Windowed=1` flip, with the
back-buffer **left at desktop size**. D3D9 windowed Present then scales the
wrapper's (correct, fullscreen-geometry) back-buffer into the client. So:
  - window at the **desktop ASPECT** (e.g. `1280x720` on 16:9) → content
    fills it cleanly, undistorted, exactly like fullscreen-in-a-window
    (**user-confirmed clean**);
  - a **4:3 `800x600`** window on a 16:9 desktop → horizontally squished
    (16:9 back-buffer scaled into a 4:3 client). Avoid for eyeballing.
For **pixel-exact** scene inspection use the engine's headless BMP grabs
(`frida_capture.py --capture-frames`) — the pre-wrapper 800×600 SGL surface,
always correct regardless of the display window.

**Implication for `src/winhook.c`:** its back-buffer→800×600 rewrite has the
same crop bug for a real scene. Not yet re-tested on the drop-in's menu;
when the drop-in renders a real menu, expect the same and prefer the
desktop-aspect-window approach (or solve the wrapper present path).

## Reusable harness notes (future GOG ports)

- **Frida `device.spawn` of a console-subsystem mingw exe hangs unless you
  pass `stdio='pipe'`.** Without it the child blocks on its first stderr
  write at CRT init and never reaches `WinMain` — looks like "the agent
  caught nothing / n=0". Retail (GUI subsystem) doesn't need it; our
  `-debug` build does. Fixed in `initscreen_window_probe.py` and
  `window_takeover_trace.py`.
- **Stage the drop-in next to the assets:** under frida's env-less spawn,
  `OPENMARE_GAME_DIR` isn't propagated; copy the built exe into the game
  dir (= `vendor/original`, a symlink to `C:\GOG Games\Patrician 3`) so
  its own exe-dir resolves `ddraw_Dll.dll`.
- **In-engine probe:** `sgl_InitScreen` returns the `sgl_screen` pointer
  (as `int`); read `+0x50` (fullscreen flag), `+0x58/+0x5c/+0x60`
  (w/h/bpp). See the M0b block in `src/main.c` `sgl_attach_window`.

## Decompile confirmation (`docs/decompiled-ddraw/`, project `openmare-ddraw`)

Full Ghidra decompile of the wrapper confirms the above:

- The class-name gate appears in **two** window-setup paths:
  `FUN_1801c870` (a 4550-byte mode/message handler; `all.c` ~L35516) and
  the function at `0x1801ec00` (`all.c` ~L36403). Both do
  `GetClassNameA(hwnd)` → `strcmp(_,"VideoRenderer")`; the **match** branch
  repositions only, the **else** (game-window) branch does
  `SetWindowLongA(GWL_STYLE,WS_POPUP)` + `SetWindowLongA(GWL_EXSTYLE,0)` +
  `SetWindowPos(…,desktopW,desktopH)` + `PostMessageA(hwnd, WM_SIZE=5,
  0, h<<16|w)` (the `WM_SIZE` drives the SGL subclass to resize its back
  buffer to the wrapper's chosen size).
- The `dxcfg` parse (`all.c` ~L19180, duplicated ~L63142) reads each key
  with `GetPrivateProfileStringW(app="dxcfg")` and resolves the value
  through a token-match loop (`FUN_180fa190`, a `wcsicmp`-style compare)
  into a small **mode index** — `presentation` iterates 3 candidates
  (application/windowed/fullscreen), `display` iterates a longer preset
  list. So the keys are genuinely parsed; they just don't feed a
  game-window-decoration path in this build (empirically:
  `presentation=windowed`+`display=windowed` read correctly, window still
  borderless).

## Tooling

- `tools/analyze/window_takeover_trace.py` — user32 geometry-API hooks with
  module+offset backtraces (names the culprit module).
- `tools/analyze/initscreen_window_probe.py` — screen-object + window-state
  snapshot after `sgl_InitScreen`.
- `tools/ghidra-headless-ddraw.sh` — full Ghidra decompile of the wrapper
  → `docs/decompiled-ddraw/` (project `openmare-ddraw`).

## The wrapper's window layer — what retail relies on (2026-11-15, rhost `--own-ddraw`)

Replacing the wrapper with an own DirectDraw (`tools/rhost/rh_ddraw.c`) showed that retail depends on more than
DirectDraw: every scenario's mouse coordinates go through the wrapper's **window layer**. Without it retail's
window shows a caption offset (the SGL's per-frame `Blt` to the primary arrives at `3,26..803,626`) and menu
clicks miss (desktop 1280x1024 coordinates reach an 800x600 game unmapped).

**DirectDraw surface used by retail** (census `--ddraw-census`, rh-newgame): `DirectDrawEnumerateA` (one device:
`NULL, "Primary Display Driver", "display"`), `DirectDrawCreate`; IDirectDraw v1 EnumDisplayModes / GetCaps /
GetDisplayMode / GetMonitorFrequency / SetCooperativeLevel(0x11) / RestoreDisplayMode / WaitForVerticalBlank (every
frame); IDirectDraw2 (QI `b3a6f3e0-2b43-11cf`) CreateSurface (primary + 1 back buffer, caps asked 0x4218, answered
primary 0x6238 / back 0x6014) / SetDisplayMode / RestoreDisplayMode; IDirectDrawSurface v1 GetAttachedSurface /
GetSurfaceDesc / Lock / Unlock (~2 per frame) / Blt (one per frame: back buffer → primary, at the window's client
position). Surfaces: 800x600 RGB565 pitch 1600 in the menus, 1280x1024 XRGB8888 pitch 5120 in game. The SGL QIs the
surface for `IDirectDrawGammaControl` (69c11c3e-b46b-11d1) — E_NOINTERFACE changes nothing visible (fb equal). Modes:
66 plain / 426 with refresh rates, from the D3D9 adapter (rh_dev9_ref.h), in the wrapper's order (`rh_ddraw_ref.h`).
The wrapper's GetSurfaceDesc leaves junk in the colour-key fields (17 and a system-DLL pointer at +0x38/+0x3c).

**Import patches** (`0x18046a70`, 56 cases: odd = patch, even = restore; per-module flags). Patched: Patrician3.exe's
SetWindowLongA, GetWindowLongA, GetCursorPos, SetCursorPos, SetFocus, SetWindowPos, MoveWindow, GetClientRect,
GetWindowRect, ClientToScreen, ScreenToClient, GetWindowPlacement, GetSystemMetrics, BeginPaint, PeekMessageA,
SetWindowsHookExA, CreateWindowExA, ShowWindow (user32) + GetClipBox (gdi32); the SGL's MoveWindow, SetWindowLongA,
ClientToScreen. (The table also covers ClipCursor, SetCapture, CreateBitmapIndirect, LoadLibraryW/ExW, FreeLibrary,
CreateWindowExW, CoCreateInstance for other modules / `d3d_dll.dll`.) When: DllMain attach patches (the exe);
**a DirectDraw object released to zero restores everything** (`0x1801aab0`, also W/H := the desktop); SetCooperativeLevel
patches again (`0x1801c3e0`, the exe + the SGL if loaded; a child window at a normal level restores instead). Boot:
the SGL's two probe objects each restore on release, the third object's SetCooperativeLevel patches for good.

**Handlers** (`0x180456b0..0x18046a59`, not functions in IDA: objdump the range; the IAT values are incremental-link
`jmp`s). "Enabled" = the wrapper's Direct3D object `0x18459500`: set by DirectDrawCreate, cleared by
RestoreDisplayMode, set again by SetDisplayMode. While enabled:

| handler | effect |
|---|---|
| GetClientRect / GetWindowRect / GetWindowPlacement / GetClipBox (window of the DC = the game's) | `{0,0,W,H}` (W×H = the display mode), any window; GetClipBox answers SIMPLEREGION |
| BeginPaint | the real one, then rcPaint := `{0,0,W,H}`; **returns 0 for any other window** |
| ClientToScreen / ScreenToClient | no-op, TRUE |
| GetSystemMetrics | 0 → W, 1 → H, 0x50 → 1 |
| GetCursorPos | `x = ftol((u32)(c.x − offx − client.left) / sx + 0.49f)` (fild m64 of the zero-extended value, fdiv m32, fadd m32, truncate); client rect = real GetClientRect + ClientToScreen ×2 |
| SetCursorPos | the inverse: `ftol(x·sx + offx + client.left + 0.49f)` |
| PeekMessageA | mouse messages 0x200..0x20a: lParam mapped (`+0.5f`), **wParam \|= 0x80** (marks it mapped); WM_MOVE lParam 0; WM_SIZE `H<<16\|W`; WM_WINDOWPOSCHANGING/ED pos := `0,0,W,H` |
| SetWindowPos | swallowed (TRUE) unless flags & 3 == 3 and not HWND_TOPMOST |
| MoveWindow | non-child: swallowed; child: `MoveWindow(offx, offy, W·sx, H·sy)` |
| SetFocus → GetFocus; ShowWindow(SW_MAXIMIZE) → TRUE; ClipCursor → TRUE; SetCapture → NULL | |
| SetWindowLongA (the game window) | GWL_STYLE / GWL_EXSTYLE ignored (returns the current); GWL_WNDPROC stored as the procedure behind the wrapper's, returns the wrapper's procedure |
| GetWindowLongA(GWL_WNDPROC) | the stored retail procedure |
| CreateWindowExA (always) | a W×H request becomes the desktop size |
| SetWindowsHookExA(WH_MOUSE) | wrapped to map MOUSEHOOKSTRUCT (retail never asks) |

**Window procedure** `0x18044100`, subclassed once at the first exclusive SetCooperativeLevel: mouse messages with
the 0x80 mark get it stripped, unmarked ones are mapped (the same `+0.5f` map); the first L/R button-down clips the
cursor to the scaled mode rect; WM_ACTIVATE(inactive) / WM_KILLFOCUS unclip; WM_MOVE lParam 0; WM_SIZE `H<<16|W`;
WM_WINDOWPOSCHANGING returns 0 (never reaches retail); 0x500 = its own cross-thread device requests.

**Fit values** (rh-newgame census): 800x600 in 1280x1024 → `sx = sy = 1.6f` (1280.0f/800), `offx = 0`, **`offy = 31`**
(`(1024 − 600·1.6f) / 2` = 31.99999 truncated — not 32), cursor constant `0.49f`, message constant `0.5f`;
1280x1024 → identity. The "alt" parameter set (`0x1816f68c`) is unused here.
