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
|  4   | (vtable)      | `CYourApp::InitInstance` — TBD; not yet located. Sets up the main `CFrameWnd`, calls `DirectDrawCreate`, registers window classes, etc. |
|  5   | `0x004b70c0`  | **`main_loop_driver`** (16 B) — `do { ret = main_loop_body(); } while (ret == -1);` — sits inside `CWinApp::Run`. |
|  6   | `0x004b8a40`  | **`main_loop_body`** (1023 B) — pump messages with `PeekMessageA`, dispatch them (unless input is blocked), call `FUN_004bd180` (frame limiter), render via vtable calls on the active scene object. |
|  7   | `0x004bd180`  | **`frame_limiter`** (116 B) — the 50 FPS Sleep gate (see below). |

`AfxGetModuleState` is `FUN_00659981`; `AfxWinInit` is `FUN_0065aa8a`;
`AfxWinTerm` is `FUN_0065ade9`. `AfxGetThread` is unrenamed in the
decompile but Ghidra named it via FLIRT.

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
| `0x006dccec`  | u32  | frame counter (bumped per call)                            |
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
   timing) will see realistic deltas per call, but call rate goes up
   ~50×, so per-frame physics will tick at ~50× speed.

2. **Turbo mode v2** (better, deferred) — `Interceptor.replace`
   `winmm!timeGetTime` with a virtual clock that bumps by 20 ms per
   call to `FUN_004bd180`. Engine sees a steady 50 FPS clock; loop
   runs as fast as the host can; animations / fades stay consistent.
   Pattern is identical to openrecet's `fn_clock_ms` / `fn_tick`
   pair.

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

5. **Pause-flag flip for hidden window** — the engine doesn't appear
   to have an obvious "I'm minimised" gate near the main loop (the
   loop runs regardless once started). The current `ShowWindow →
   SW_HIDE` rewrite should be sufficient on its own; verify on first
   live run.

## Open questions

- **Where is `CYourApp::InitInstance`?** Step 4 above is the actual
  "game starts here" point. Need to either find the CWinApp vtable
  in `.data` and resolve its slot 0x84/4, or grep for unique
  initialisation strings (DirectDraw create, config-file open,
  archive open).
- **What does `in_ECX` point at in `FUN_004b8a40`?** Some main game
  state class. Field `0x229` is the input-block gate; finding all
  the other accessed offsets would map the class layout.
- **`DAT_006dcd20` is a 2-element array** of pointers used in the
  render-target selection. What are the two render targets? Probably
  primary and offscreen back buffer.
