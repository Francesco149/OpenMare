# The GOG DirectDraw to Direct3D 9 wrapper (`ddraw.dll`)

GOG's generic DirectDraw replacement shipped with the game, with `dxcfg.exe` and `dxcfg.ini`; not the Ascaron renderer `ddraw_Dll.dll`
([`ddraw-dll.md`](ddraw-dll.md)). From its disassembly and from retail running in the in-process host. The same three files ship with other GOG
classics, so this applies there too.

## Identity

- About 1.5 MB, image base `0x18000000`, in the game directory. The SGL's `DirectDrawCreate` lands here.
- No public name or schema beyond "the GOG DirectX wrapper". A community description of the config:
  <https://www.mobile-infanterie.de/wiki/doku.php?id=en:game_tech:gog.com_directx_wrapper>.

## `dxcfg.ini`

Read from the game directory with `GetPrivateProfileStringW`, section `[dxcfg]`: `display`, `presentation`, `aspect`, `scaling`, `vsync`, `gamma`,
`anisotropic`, `antialiasing`.

- Values the DLL knows include `desktop`, `windowed`, `fullscreen`, `application`. There is no `800x600`-style value.
- The file needs CRLF line ends. With bare LF the keys read as empty and the defaults apply.
- `display=windowed` and `presentation=windowed` are read, but the game's window still becomes borderless and desktop-sized.

## Window takeover

The function at `0x1801ec00` (the same test also sits in `0x1801c870`) branches on the window's class name:

```
if GetClassNameA(hwnd) == "VideoRenderer":  SetWindowPos(hwnd, ...)          # reposition only, styles kept
else:  SetWindowLongA(GWL_STYLE, WS_POPUP); SetWindowLongA(GWL_EXSTYLE, 0)
       SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, desktop_w, desktop_h, 0x64)
       PostMessageA(hwnd, WM_SIZE, ...)                                       # the SGL resizes its buffer
```

The game's window has an MFC class (`Afx:...`), so it always takes the second branch.

For a windowed game this has two consequences. Rewriting the window calls gives a caption window of any size. The picture, though, is placed by the
wrapper as a 4:3 fit of the **desktop** (1440x1080 on 1920x1080), computed internally, not from any screen query. With `presentation=windowed` its `CreateDevice` asks for
`Windowed = 1` with a desktop-sized back buffer; with `application` (GOG's file) and the game's exclusive mode for `Windowed = 0` (parameters at `0x18461238`, seen under wine). Shrinking that back buffer to 800x600 therefore crops the picture. A window with the desktop's aspect
ratio that keeps the large back buffer shows it correctly, scaled.

## The wrapper's window layer — what retail relies on

Retail depends on more than DirectDraw: all mouse coordinates go through the wrapper's **window layer**. With an own DirectDraw and without it
(`tools/rhost/rh_ddraw.c`, `--own-ddraw`), retail's window shows a caption offset (the SGL's per-frame `Blt` to the primary arrives at `3,26..803,626`)
and menu clicks miss (desktop coordinates of a 1280x1024 screen reach an 800x600 game unmapped).

**DirectDraw surface used by retail** (census `--ddraw-census`, a new-game run): `DirectDrawEnumerateA` (one device:
`NULL, "Primary Display Driver", "display"`), `DirectDrawCreate`; IDirectDraw v1 EnumDisplayModes / GetCaps / GetDisplayMode / GetMonitorFrequency /
SetCooperativeLevel(0x11) / RestoreDisplayMode / WaitForVerticalBlank (every frame); IDirectDraw2 (QI `b3a6f3e0-2b43-11cf`) CreateSurface (primary +
1 back buffer, caps asked 0x4218, answered primary 0x6238 / back 0x6014) / SetDisplayMode / RestoreDisplayMode; IDirectDrawSurface v1
GetAttachedSurface / GetSurfaceDesc / Lock / Unlock (about 2 per frame) / Blt (one per frame: back buffer to primary, at the window's client position).
Surfaces: 800x600 RGB565 pitch 1600 in the menus, 1280x1024 XRGB8888 pitch 5120 in game. The SGL QIs the surface for `IDirectDrawGammaControl`
(`69c11c3e-b46b-11d1`); E_NOINTERFACE changes nothing visible. Modes: 66 plain / 426 with refresh rates, from the D3D9 adapter (`rh_dev9_ref.h`), in
the wrapper's order (`rh_ddraw_ref.h`). The wrapper's GetSurfaceDesc leaves junk in the colour-key fields (17 and a system-DLL pointer at +0x38/+0x3c).

**Import patches** (`0x18046a70`, 56 cases: odd = patch, even = restore; per-module flags). Patched: `Patrician3.exe`'s SetWindowLongA, GetWindowLongA,
GetCursorPos, SetCursorPos, SetFocus, SetWindowPos, MoveWindow, GetClientRect, GetWindowRect, ClientToScreen, ScreenToClient, GetWindowPlacement,
GetSystemMetrics, BeginPaint, PeekMessageA, SetWindowsHookExA, CreateWindowExA, ShowWindow (user32) + GetClipBox (gdi32); the SGL's MoveWindow,
SetWindowLongA, ClientToScreen. (The table also covers ClipCursor, SetCapture, CreateBitmapIndirect, LoadLibraryW/ExW, FreeLibrary, CreateWindowExW,
CoCreateInstance for other modules / `d3d_dll.dll`.) When: DllMain attach patches the exe; **a DirectDraw object released to zero restores
everything** (`0x1801aab0`, also W/H := the desktop); SetCooperativeLevel patches again (`0x1801c3e0`, the exe + the SGL if loaded; a child window at a
normal level restores instead). At boot the SGL's two probe objects each restore on release, the third object's SetCooperativeLevel patches for good.

**Handlers** (`0x180456b0..0x18046a59`, not functions in IDA: disassemble the range; the IAT values are incremental-link `jmp`s). "Enabled" = the
wrapper's Direct3D object `0x18459500`: set by DirectDrawCreate, cleared by RestoreDisplayMode, set again by SetDisplayMode. While enabled:

| handler | effect |
|---|---|
| GetClientRect / GetWindowRect / GetWindowPlacement / GetClipBox (window of the DC = the game's) | `{0,0,W,H}` (W x H = the display mode), any window; GetClipBox answers SIMPLEREGION |
| BeginPaint | the real one, then rcPaint := `{0,0,W,H}`; **returns 0 for any other window** |
| ClientToScreen / ScreenToClient | no-op, TRUE |
| GetSystemMetrics | 0 gives W, 1 gives H, 0x50 gives 1 |
| GetCursorPos | `x = ftol((u32)(c.x − offx − client.left) / sx + 0.49f)` (fild m64 of the zero-extended value, fdiv m32, fadd m32, truncate); client rect = real GetClientRect + ClientToScreen x 2 |
| SetCursorPos | the inverse: `ftol(x·sx + offx + client.left + 0.49f)` |
| PeekMessageA | mouse messages 0x200..0x20a: lParam mapped (`+0.5f`), **wParam \|= 0x80** (marks it mapped); WM_MOVE lParam 0; WM_SIZE `H<<16\|W`; WM_WINDOWPOSCHANGING/ED pos := `0,0,W,H` |
| SetWindowPos | swallowed (TRUE) unless flags & 3 == 3 and not HWND_TOPMOST |
| MoveWindow | non-child: swallowed; child: `MoveWindow(offx, offy, W·sx, H·sy)` |
| SetFocus gives GetFocus; ShowWindow(SW_MAXIMIZE) TRUE; ClipCursor TRUE; SetCapture NULL | |
| SetWindowLongA (the game window) | GWL_STYLE / GWL_EXSTYLE ignored (returns the current); GWL_WNDPROC stored as the procedure behind the wrapper's, returns the wrapper's procedure |
| GetWindowLongA(GWL_WNDPROC) | the stored retail procedure |
| CreateWindowExA (always) | a W x H request becomes the desktop size |
| SetWindowsHookExA(WH_MOUSE) | wrapped to map MOUSEHOOKSTRUCT (retail never asks) |

**Window procedure** `0x18044100`, subclassed once at the first exclusive SetCooperativeLevel: mouse messages with the 0x80 mark get it stripped,
unmarked ones are mapped (the same `+0.5f` map); the first left or right button-down clips the cursor to the scaled mode rect;
WM_ACTIVATE(inactive) / WM_KILLFOCUS unclip; WM_MOVE lParam 0; WM_SIZE `H<<16|W`; WM_WINDOWPOSCHANGING returns 0 (never reaches retail); 0x500 = its
own cross-thread device requests.

**Fit values** (measured): 800x600 in 1280x1024 gives `sx = sy = 1.6f` (1280.0f/800), `offx = 0`, **`offy = 31`** (`(1024 − 600·1.6f) / 2` =
31.99999 truncated, not 32), cursor constant `0.49f`, message constant `0.5f`; 1280x1024 is the identity. The "alt" parameter set (`0x1816f68c`) is
unused here.
