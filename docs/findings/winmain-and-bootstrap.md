# Finding: WinMain, MFC bootstrap, main loop, frame limiter

> Last revised: 2026-05-23.
> Cross-references:
> - Ghidra full decompile dump: `docs/decompiled/` (gitignored).
> - Agent address table: `tools/frida/openmare-agent.js` → `ADDR`.

## Entry chain (CRT → MFC → game)

| step | VA            | role                                                             |
|------|---------------|------------------------------------------------------------------|
|  1   | `0x0063c947`  | `entry` — Ghidra-resolved C runtime entry, sets up startup info, exception list, locale, command-line, then calls WinMain |
|  2   | `0x0064be10`  | `WinMain` (24 B) — thin trampoline; passes `hInstance, hPrev, lpCmdLine, nShowCmd` to `AfxWinMain` |
|  3   | `0x00655732`  | `AfxWinMain` (118 B) — MFC's standard `AfxWinMain` implementation. Calls `AfxGetThread`, `AfxGetModuleState`, `AfxWinInit`, then dispatches through the CWinApp vtable: |
|      |               | • `vtable[0x84/4]` = `InitInstance`                              |
|      |               | • `vtable[0x68/4]` = `Run`                                       |
|      |               | • `vtable[0x54/4]` = error path                                  |
|      |               | • `vtable[0x50/4]`, `vtable[0x58/4]` = idle / cleanup            |
|  4   | `0x00463240`  | **`CYourApp::InitInstance`** (2589 B) — the engine's `this` is in ECX. Parses command line, loads `gl.cfg` + `game.ini`, brings up SGL renderer, creates main window, loads SGL assets + fonts. See §"InitInstance call chain" below. |
|  5   | `0x004b70c0`  | **`main_loop_driver`** (16 B) — `do { ret = main_loop_body(); } while (ret == -1);` — sits inside `CWinApp::Run`. |
|  6   | `0x004b8a40`  | **`main_loop_body`** (1023 B) — pump messages with `PeekMessageA`, dispatch them (unless input is blocked), call `FUN_004bd180` (frame limiter), render through scene-object vtables. |
|  7   | `0x004bd180`  | **`frame_limiter`** (116 B) — the 50 FPS Sleep gate (see below). |
|  8   | `0x004b8ff0`  | **`end_of_frame`** (236 B) — bumps frame counter (2nd time per iteration), saves/restores SGL state, calls `sgl_SwapBuffer(2)`, runs the built-in screenshot dump if both trigger bytes are set. Detailed in `docs/findings/sgl-renderer.md`. |

`AfxGetModuleState` is `FUN_00659981`; `AfxWinInit` is `FUN_0065aa8a`;
`AfxWinTerm` is `FUN_0065ade9`. `AfxGetThread` is unrenamed in the
decompile but Ghidra named it via FLIRT.

## InitInstance call chain (FUN_00463240)

The CWinApp `this` is in ECX (`__thiscall`). Each step is a hard gate
— if it returns 0 the engine falls through to the `ExceptionList`
unwinder and exits.

| call                                | role                                                                |
|-------------------------------------|---------------------------------------------------------------------|
| `GetCommandLineA()` + arg parsing   | Reads our own command line; fills CWinApp fields at `+0xbf`, `+0xc0`, `+0xc1`, and the path buffer at `+0x308`. |
| `FUN_00402de0()`                    | First init step (TBD)                                               |
| `FUN_004028d0(0,0,0,0)`             | Second init step (TBD)                                              |
| `FUN_00402940()`                    | Hardware gate — error string "Please run P2Setup.exe to test"       |
| `FUN_00402960()`                    | Display-mode gate — error string "The resolution 800x600x16 couldn't…" |
| `CreateDirectoryA(…)` ×2            | User data dirs                                                      |
| `timeBeginPeriod(1)`                | Bump scheduler resolution to 1 ms                                   |
| `FUN_004643a0()`                    | TBD                                                                 |
| **`FUN_004bc010()`**                | Parse `gl.cfg` + `game.ini` → "Error loading SGL settings"          |
| **`FUN_004bc680()`**                | Renderer init via `FUN_004bad00("ddraw_dll.dll")` → "Error initialising SGL" |
| **`FUN_004c0a20(&DAT_006dcb70,…)`** | Register class + `CreateWindowEx` + `ShowCursor(0)` → "Error setting up the main window" |
| `LoadIconA(hInst, 0x8e)` + `SendMessage(WM_SETICON)` | Apply app icon to main window                       |
| (optional) `CreateProcessA` + `WaitForSingleObject` | Spawn `P3HardwareSettings.exe`-equivalent if command line lacks the resolution-tuple arg |
| **`FUN_004bc880()`**                | Build `sgl2d` archive container (gameplay textures, fonts)          |
| `FUN_004bb520()` ×1 (loop=`<1`)     | Allocate render target into `DAT_006dcd20[0]` (= `sgl_GetRectClipper`) |
| **`FUN_004bccc0()`**                | Resize window + first render-target activation → "The resolution 800x600x16 couldn't…" |
| `(**(this->vtbl[0xb8]))()`          | CWinApp virtual setup (TBD which method)                            |
| `FUN_004bb780(…)`                   | First `sgl_SetActiveClipper`                                        |
| Font loader loop                    | Read `scripts/fonts.ini`, then iterate `DAT_006dcd28` with 168-byte stride loading every font into `&DAT_006dcd28[N]`. Reaches `0x6dd118` (16 fonts). |
| **`FUN_004b8940()`**                | "Error loading standard settings" — TBD content                     |
| `FUN_00422fc0()`                    | Optional sub-init when `FUN_0064f7b9()` returns non-zero            |
| `FUN_004bf110()`                    | Final init — returns 1 (success)                                    |

Return value: 1 on success, 0 on any gate failure (with an `FUN_004649f0(error_string)` message box). The whole function is wrapped in MSVC 6 SEH (`local_4 = state`/`FUN_0064f253()` unwinder calls).

The **big surprise** here is `FUN_004bad00`: it isn't `DirectDrawCreate`,
it's a generic `LoadLibrary + GetProcAddress×180` resolver, and the
DLL it loads (`ddraw_dll.dll` per `gl.cfg`) is **Ascaron's custom
renderer DLL**, not Microsoft's `ddraw.dll`. The whole DirectDraw 7
surface management, mode switching, Flip, Blt, Lock/Unlock path lives
inside that DLL. See `docs/findings/sgl-renderer.md` for the SGL
function-pointer table layout and the per-frame render path through
the `FUN_004bbXXX` thunks.

## The frame limiter

```c
void FUN_004bd180(void)                  // VA 0x004bd180
{
    DAT_006dccec += 1;                   // frame counter
    DWORD now = timeGetTime();
    int elapsed = now - DAT_006dccfc;    // ms since base
    if ((uint)(elapsed - DAT_006dccf0) < 0x14) {  // <20 ms ahead of schedule
        Sleep((DAT_006dccf0 - elapsed) + 0x14);   // sleep to next 20-ms slot
        now = timeGetTime();
        elapsed = now - DAT_006dccfc;
    } else {
        Sleep(1);                                  // yield 1 ms anyway
    }
    int prev = DAT_006dccf0;
    DAT_006dccf0 = elapsed;
    DAT_006dccf4 = elapsed - prev;       // frame delta
    DAT_006dccf8 += elapsed - prev;      // total ms accumulated
    return;
}
```

Engine targets **20 ms per frame = 50 FPS** (`0x14` ms is the threshold).
Note even the fast path calls `Sleep(1)` — the engine never busy-waits.

### Globals it touches

| VA            | type | role                                                       |
|---------------|------|------------------------------------------------------------|
| `0x006dccec`  | u32  | frame counter (bumped here AND in `FUN_004b8ff0` — two ticks per main-loop iteration; see §"Open questions") |
| `0x006dccf0`  | u32  | last frame's "elapsed since base" snapshot                 |
| `0x006dccf4`  | u32  | delta of last frame (ms)                                   |
| `0x006dccf8`  | u32  | accumulated elapsed ms across all frames                   |
| `0x006dccfc`  | u32  | base ms (`timeGetTime()` value at engine init or unpause) |

### Other globals seen near the main loop

| VA            | type | role                                                       |
|---------------|------|------------------------------------------------------------|
| `0x006da846`  | u8   | shutdown flag — set to 1 when `WM_QUIT` (0x12) is received; main_loop_body returns -2 instead of -1 to exit |
| `0x006dcb94`  | u32  | windowed/fullscreen mode marker — gates several render paths |
| `0x006dcd04`  | u32  | "render-target index" — index into a 2-element array of CFrameWnd / view ptrs (`DAT_006dcd20[i]`) |

## Main loop body shape (FUN_004b8a40)

Annotated extract of the relevant section (full body is 1023 B):

```c
if (DAT_006da846 == 0) {                          // not yet shutting down
    if (DAT_006dcb94 == 0)
        FUN_004bb780((&DAT_006dcd20)[DAT_006dcd04]);
    else
        FUN_004bb780(DAT_006dcd20);

    FUN_004bb760(uVar7);                          // pre-pump?

    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == 0x12 /*WM_QUIT*/) {
            DAT_006da846 = 1;                     // start shutdown
            break;
        }
        if (in_ECX[0x229] == 0)                   // input-block gate
            DispatchMessageA(&msg);
    }

    FUN_004bd180();                               // ← frame limiter
}
// … then render via vtable calls on the active scene object
```

`in_ECX[0x229]` (a byte flag in the main object's instance data) is an
**input-block gate** — when set, message dispatching is suppressed but
the frame limiter and render still run. Useful future hook target: pin
this to 1 during scripted scenarios so the user can't accidentally
interact with the running harness session.

## Audio (Miles) init — FUN_00441e10

| VA           | role                                                          |
|--------------|---------------------------------------------------------------|
| `0x00441e10` | Miles audio init (thiscall). Calls `AIL_set_redist_directory("__win32")`, `AIL_startup`, `AIL_set_preference(15, 0)`, `AIL_waveOutOpen`, `AIL_digital_configuration` |
| (mss32.dll)  | `_AIL_set_stream_volume@8`, `_AIL_set_sample_volume@8` — the volume-clamp hook targets for `--silent-audio`. Engine **does not** call `AIL_set_digital_master_volume` (verified by grep on the full decompile — 0 hits); per-stream / per-sample volume is the way in. |

## Globals identified near audio init

| VA           | type | role                                                  |
|--------------|------|-------------------------------------------------------|
| `0x00697be4` | u32  | bit-depth (probably 8 or 16)                          |
| `0x00697be8` | u32  | samplerate                                            |
| `0x00697bec` | u32  | channels                                              |
| `0x00697c7c` | str  | `"__win32"` redist dir                                |
| `0x00697c84` | str  | `"Device: "` log prefix                               |
| `0x00697c90` | str  | `"Emulated"` (probably software-mixer marker)         |
| `0x006cbda0` | u32  | digital config struct base (size, channels, freq…)    |

## Action items for the harness

These translate into `tools/frida/openmare-agent.js` ADDR entries +
hook installers:

1. **Turbo mode v1** — hook `kernel32!Sleep` to a no-op. Bypasses
   the frame limiter without touching the engine's timing math; the
   engine still sees `timeGetTime` advance at wall-clock rate, but
   without the Sleep stalls the loop runs as fast as the host can.
   Trade-off: subsystems that compute deltas (animation, audio
   timing) see ~0 ms per call, so wall-clock-driven animations barely
   advance per iteration. Validated by tick-rate alone (~1800 iters/sec
   in the first live run) but **observably useless on its own** — UI
   animations still play at normal speed and the wrapper present
   still hits DWM vsync at ~60 FPS. Kept as a building block for v2.

2. **Turbo mode v2** (landed 2026-05-24) — `Interceptor.attach` on
   `winmm!timeGetTime` with `retval.replace()` returning a virtual
   clock that bumps by `g_turbo_step_ms` (default 17) per
   `FUN_004bd180` onEnter. Main-thread-gated so audio threads keep
   wall-clock. The two layers (Sleep no-op + virtualised clock)
   compose: loop spins as fast as the host allows AND each iteration
   advances the engine's perceived time by `turbo_step_ms`, so
   wall-clock-driven animations fast-forward proportionally.
   User-confirmed: in-game UI animations actually run faster.
   Implementation: `installVirtualClockHook()` +
   `installFrameCounterHook()` onEnter in
   `tools/frida/openmare-agent.js`. Only 10 `timeGetTime` call sites
   in the binary, zero `GetTickCount`/`QPC`/`GetSystemTimeAsFileTime`
   — this hook covers the entire clock surface.

3. **Silent audio v1** — hook `mss32!_AIL_set_stream_volume@8` and
   `mss32!_AIL_set_sample_volume@8` on every call; clamp the volume
   arg (LONG, range 0..127 per Miles docs) to 0. The engine's
   volume-state machine still runs; only the audible output is
   suppressed.

4. **Frame-capture stub** — register a hook on the engine's frame
   counter (`0x006dccec`) write path, or — better — on the DDraw
   `IDirectDraw7::Flip` / `Blt`-to-primary call once located.
   `DAT_006dccec` makes a reliable "rendered another frame" event
   even before the DDraw hook lands.

5. **~~Pause-flag flip for hidden window~~** — RESOLVED 2026-05-24.
   The engine's main loop runs regardless of window visibility (no
   pause-on-deactivate gate near the dispatcher); the only reason
   `--hide-window` was failing is that the single-call ShowWindow
   latch missed re-show calls. New approach in
   `tools/frida/openmare-agent.js`: track every HWND returned by
   `user32!CreateWindowEx{A,W}` and intercept ShowWindow,
   ShowWindowAsync, SetWindowPos, SetWindowLong{A,W} for those
   HWNDs (forcing SW_HIDE / clearing WS_VISIBLE / swapping
   SWP_SHOWWINDOW→SWP_HIDEWINDOW). MessageBox / system error
   popups create their windows via a kernel-internal path that
   doesn't surface as a user32 CreateWindowEx return, so they
   pass through untouched and stay visible — which is what we
   want for error dialogs during interactive runs.

   Concretely on the first live validation run:

   | Run                                 | Hide forces fired |
   |-------------------------------------|-------------------|
   | `--hide-window` only                | 2× ShowWindow(5) + 2× SetWindowPos (flags 0x250, 0x64) |
   | `--hide-window --force-windowed`    | 1× ShowWindow(5) + 1× SetWindowPos (flags 0x64)        |

   With `--force-windowed` on, the D3D9 wrapper's windowed-mode
   init bypasses some of the re-show paths (the engine doesn't
   need to negotiate a mode change), so fewer hide forces fire.
   The single-call latch the prior agent used would have caught
   only the first ShowWindow(5) in either case — explaining the
   regression where the window stayed visible.

## Open questions

- **~~Where is `CYourApp::InitInstance`?~~** RESOLVED — it's
  `FUN_00463240` at `0x00463240`. Located by grepping the decompile
  for `DirectDrawCreate` (zero hits, which itself was the clue),
  then for `"ddraw"` (two hits both inside `FUN_004bc010`, the
  `gl.cfg` parser), then walking back to its single caller. See the
  new "InitInstance call chain" section above and
  `docs/findings/sgl-renderer.md` for the renderer story.

- **Dual frame-counter increment.** `DAT_006dccec` ticks at TWO
  points per main loop iteration: at frame_limiter entry (mid-frame)
  AND at `end_of_frame` entry (post-present). So the absolute frame
  index is `DAT_006dccec / 2` and the phase (mid=0, post=1) is
  `DAT_006dccec % 2`. The existing `installFrameCounterHook` in the
  agent reads from frame_limiter, which means it observes the
  mid-frame phase. Not wrong, but for "back buffer is on screen
  *now*" semantics, hook `FUN_004b8ff0` onLeave instead. Open
  question: is this *intentional* engine design (some subsystem
  treats the phase bit as a 2-buffer index?) or is it a duplicate-
  increment bug? Won't matter for our drop-in since we'll just
  preserve the behaviour.

- **What does `in_ECX` point at in `FUN_004b8a40`?** Some main game
  state class. Field `0x229` is the input-block gate; finding all
  the other accessed offsets would map the class layout. (Probably
  the same `this` that `CYourApp::InitInstance` runs against — a
  `CFrameWnd` subclass, judging from the vtable slots called.)

- **`DAT_006dcd20` is a 2-element array** of pointers used in the
  render-target selection. SGL renderer findings make this clearer:
  `FUN_004bb520` (= `sgl_GetRectClipper`) is called once in the
  setup loop and the result goes into slot 0. In windowed mode
  `DAT_006dcd04` always wraps to 0, so only slot 0 is ever used.
  Fullscreen behavior TBD; possibly a double-buffer scheme.
