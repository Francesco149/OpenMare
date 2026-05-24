# Finding: SGL renderer (`ddraw_Dll.dll`) and the per-frame render path

> Last revised: 2026-05-24 (renderer ported into src/; first frame validated via sgl_GrabScreen).
> Cross-references:
> - `docs/findings/winmain-and-bootstrap.md` — entry chain, MFC bootstrap,
>   main loop, frame limiter.
> - `tools/frida/openmare-agent.js` `ADDR` — the addresses below mirror
>   the agent's address table.
> - Game install: `vendor/original/ddraw_Dll.dll` (~370 KB) is the file
>   loaded as the SGL renderer. **NOT** Microsoft's `ddraw.dll`.

## The big surprise — `ddraw_dll.dll` is not Microsoft's DDraw

`Patrician3.exe` does **not** import `ddraw.dll` statically. Instead it
runtime-resolves a file called `ddraw_dll.dll` (Ascaron's own naming —
the actual file on disk is `ddraw_Dll.dll`; Windows is case-insensitive)
that ships in the game directory. This is Ascaron's in-house renderer
DLL implementing the "SGL" ("Simple Graphics Library") façade. Inside
`ddraw_Dll.dll` is where the real DirectDraw 7 + Direct3D 7 calls live.

What Patrician3.exe does:

1. At `CYourApp::InitInstance` (`0x00463240`), parse `gl.cfg` via
   `FUN_004bc010`. The default renderer DLL name is `"ddraw_dll.dll"`;
   the `gl.cfg` `[Renderer]` section can override it (probably to
   `dx7_dll.dll` / `direct3d7_dll.dll` / similar alternates — TBD;
   not present in the GOG install).
2. Call `FUN_004bc680` ("SGL init") which calls `FUN_004bad00(dll_name)`.
3. `FUN_004bad00` (`0x004bad00`) is a **generic DLL function-pointer
   table resolver**: `LoadLibraryA` the DLL, then loop 180 times calling
   `GetProcAddress` for each `sgl_*` symbol and writing the resolved
   pointer into a slot in `.data`.
4. From then on every renderer call goes through a 6-byte thunk in
   `.text` that does an indirect jump through one of the 180 `.data`
   slots.

The thunks make the call graph hard to read in Ghidra (each is just
`jmp [_DAT_<slot>]`, no symbol info) but the slot addresses are stable
and we can table them up once.

## The function-pointer table — VA `0x006bbc28`

Format per record (68 bytes — `0x44`):

```c
struct sgl_entry {
    uint32_t *out_ptr;     // [-4..0]: writable .data slot for fn ptr
    char      name[64];    // [0..64]: GetProcAddress symbol (null-terminated)
};
```

The resolver in `FUN_004bad00` reads from `lpProcName = s_sgl_DrawOdinMesh
+ 0`, calls `GetProcAddress`, writes the result to `*(lpProcName - 4)`,
then advances `lpProcName += 0x44`. Loop count is hard-coded
`0xb4 = 180`.

Dump the table:

```bash
nix develop --command python3 tools/analyze/dump_sgl_table.py
```

(See `tools/analyze/dump_sgl_table.py` — it walks the PE sections, locates
file offset 0x2bbc28 for VA `0x006bbc28`, and prints `<index> <slot_va>
<symbol>` triples.)

### Slots most relevant to the harness

| slot VA      | symbol                    | role                                      |
|--------------|---------------------------|-------------------------------------------|
| `0x006da9ec` | `sgl_Flip`                | DDraw page flip (engine does NOT call this) |
| `0x006da9e8` | `sgl_SwapBuffer`          | **the actual present call** — thunk `FUN_004bb460` |
| `0x006da958` | `sgl_OffscreenToFront`    | back→primary blit (alt-path; TBD if called) |
| `0x006da954` | `sgl_OffscreenToFront_RC` | rect-clipped variant                    |
| `0x006da9ac` | `sgl_GrabScreen`          | **built-in BMP dump** — thunk `FUN_004bb550` |
| `0x006da9f0` | `sgl_Finish3D`            | end-of-3D-batch — thunk `FUN_004bb440`    |
| `0x006da9f4` | `sgl_FillSolidRect`       | solid-color fill                          |
| `0x006da9a0` | `sgl_InitHardware`        | global renderer init — thunk `FUN_004bb570` |
| `0x006da99c` | `sgl_InitScreen`          | per-window/per-mode init (takes HWND, fullscreen flag, +0x04 cfg, &width_height) — thunk `FUN_004bb590` |
| `0x006da8a4` | `sgl_SetScreenDimensions` | viewport (x, y, w, h, near, far floats) — thunk `FUN_004bb9d0` |
| `0x006da9b8` | `sgl_GetRectClipper`      | render-target alloc — thunk `FUN_004bb520` |
| `0x006da884` | `sgl_ShotDown`            | renderer shutdown                         |
| `0x006da928` | `sgl_SetActiveClipper`    | per-target clipper bind — thunk `FUN_004bb780` |
| `0x006da938` | `sgl_ResetClipper`        | end-of-frame clipper reset — thunk `FUN_004bb740` |

`sgl_Flip` is unreferenced (grep `_DAT_006da9ec` in the decompile —
0 hits). The engine uses `sgl_SwapBuffer(2)` as its present, not
`sgl_Flip`. The literal `2` is the same value `FUN_004b8ff0` passes
unconditionally; the slot's semantics (front/back buffer index? sync
flag?) are TBD inside `ddraw_Dll.dll`.

## Renderer bring-up sequence (retail's InitInstance, our `src/main.c`)

The full SGL init chain, in order, with both retail VAs and our
implementation locations:

| step | retail call                                  | our port                  | semantics                              |
|------|----------------------------------------------|---------------------------|----------------------------------------|
| 1    | `FUN_004bad00("ddraw_dll.dll")` (inside `FUN_004bc680`) | `sgl_load()`         | LoadLibrary + 180× GetProcAddress      |
| 2    | `FUN_004bb570()` (= `sgl_InitHardware()`)    | `sgl_boot_hardware()`     | Global subsystem init (no args)        |
| 3    | `FUN_004c0a20()` — RegisterClass + CreateWindowEx + ShowCursor(0) | inline in `WinMain` | Window creation              |
| 4    | `FUN_004bc880()` — `arc_CreateContainerEx("sgl2d", 1)` + `sgl_SetArchive` | (skipped — no archives yet) | Built-in UI sprite archive container |
| 5    | `FUN_004bb520()` (= `sgl_GetRectClipper()`)  | `sgl_attach_window()`     | Allocates `DAT_006dcd20[0]` render target |
| 6    | `FUN_004bb590(hwnd, settings[0x20], settings[0x4], &settings[0x8])` (= `sgl_InitScreen(...)`) | `sgl_attach_window()` | Per-window/per-mode init |
| 7    | `FUN_004bb9d0(0, 0, w, h, 1.0f, 1000.0f)` (= `sgl_SetScreenDimensions(...)`) | `sgl_attach_window()` | Viewport / clip / projection setup |
| 8    | per-frame: `sgl_SetActiveClipper(rt)` → … → `sgl_SwapBuffer(2)` → `sgl_ResetClipper()` | `main_loop_body()` | Frame bracket |
| 9    | `sgl_ShotDown()`                              | `sgl_shutdown()`          | Renderer teardown                      |

The signature of `sgl_InitScreen` is **(`HWND`, `int fullscreen`, `uint32_t flags`, `int *width_height_pair`)** based on the engine
call shape.  Retail passes:

- `fullscreen` = `DAT_006dcb90` = `1` (baked into `InitInstance`).
  Retail defaults to fullscreen.
- `flags` = `DAT_006dcb74` = set by `FUN_004bc010` (gl.cfg parser).
  Unknown content; with the shipped GOG `gl.cfg` (just
  `TextureCacheSize = 48000000`, no `[Renderer]` section), it's most
  likely 0 or the texture-cache size.  Our port passes 0; bump to
  48000000 if the DLL complains about texture allocation later.
- `width_height_pair` = `&DAT_006dcb78` = `{800, 600}` (baked into
  `InitInstance`).

> **Gotcha (worth bookmarking):** the engine's settings struct at
> `DAT_006dcb70` has the **fullscreen** flag at offset `+0x20`, not
> the **windowed** flag.  `1` means fullscreen; `0` means windowed.
> A drop-in that wants the friendlier default needs to pass `0` here.
> When we passed `1` (thinking "windowed"), the SGL DLL fired the
> modal `"SGL: SetDisplayMode failed"` (caught by our `MessageBox →
> stderr` hook in `src/dev_hooks.c`).

`sgl_SetScreenDimensions` takes 6 args: `(int x, int y, int width,
int height, float z_near, float z_far)`.  Retail's float constants
are `0x3f800000` (= `1.0f`) and `0x447a0000` (= `1000.0f`).

## Per-frame render path

The main loop body (`FUN_004b8a40`, `0x004b8a40`) per iteration:

1. **Pre-render**:
   - `FUN_004bb780(render_target[ix])` = `sgl_SetActiveClipper(target)`
   - `FUN_004bb760(uVar7)` = `sgl_Set2dClippingMode(uVar7)` where
     `uVar7 = 1` in fullscreen (`DAT_006dcb94 != 0`) or `2` in
     windowed. **Load-bearing**: skipping this causes every per-frame
     SGL draw to be silently dropped — wrapper opens / closes scenes
     per frame but issues zero `UpdateSurface`/`StretchRect`/
     `DrawPrimitiveUP` between them, producing the wrapper-engaged
     black screen. Validated 2026-05-24 by d3d9-trace side-by-side
     (`runs/blackscreen-diag/dropin-fs-trace-v3-20s` vs
     `dropin-fs-set2dclip-20s`). Mode 0 (default after init) seems
     to be "rendering disabled"; modes 1/2 enable the
     fullscreen/windowed clipping rectangle. Save+restore pattern in
     UI code (e.g. `FUN_0040cda0`) suggests it's a stack-style
     setting; per-frame the pre-pump call probably sets the baseline
     and UI elements push/pop tighter clip rects via save+restore.
2. **Message pump** — `PeekMessageA` loop; `WM_QUIT (0x12)` sets
   `DAT_006da846 = 1` and exits.
3. **Frame limiter** — `FUN_004bd180`. Bumps `DAT_006dccec`,
   `Sleep(20 - elapsed)` to hit 50 FPS.
4. **Scene rendering** — multiple `(**(code **)(*piVar + slot))()` calls
   through scene-object vtables (slots `0x9c`, `0xa0`, `0xd4`, `0xdc`,
   `0xf4`, `0xf8`, `0x130`, `0x134`). Layout of these scene vtables is
   TBD. The drop-in skips this entirely — direct `sgl_FillSolidRect`
   in `main_loop_body` is enough to exercise the wrapper's per-frame
   path once `sgl_Set2dClippingMode` is set in step 1.
5. **End of frame** — `FUN_004b8ff0(0x004b8ff0)`. This is the per-frame
   finisher; see below.

### Wrapper per-frame d3d9 signature

With the 2D clipping mode set, **one** wrapper-engaged frame issues
(measured live retail @ 800×600 main menu, ~46 fps; drop-in same call
shape @ ~14 fps because of frame_limiter overhead):

  | method                | per-frame | what it does                           |
  |-----------------------|-----------|----------------------------------------|
  | `Clear`               | 1         | clear back buffer                      |
  | `BeginScene`          | 1         | open frame                             |
  | `UpdateSurface`       | 1         | upload sysmem surface → texture        |
  | `StretchRect`         | 1         | blit texture → back buffer (or middle) |
  | `SetTexture`          | 4         | bind texture to stage(s)               |
  | `DrawPrimitiveUP`     | 1         | dynamic 2D quad — final composite      |
  | `EndScene`            | 1         | close frame                            |
  | `TestCooperativeLevel`| 2         | lost-device check                      |

Notably `Present` on the device vtable is **never** called — the
wrapper presents via a swap chain (`IDirect3DSwapChain9::Present`)
that lives on a different vtable. EndScene is the more reliable
"frame happened" signal in d3d9-trace.

### `FUN_004b8ff0` — end-of-frame (236 B)

```c
void end_of_frame(void) {
    DAT_006dccec += 1;                  // frame counter (2nd bump this iteration)
    uVar1 = FUN_004bb9c0(-1);           // save state X
    uVar2 = FUN_004bb9b0(-3);           // save state Y
    FUN_004bb360(0);                    // sgl call (TBD)
    FUN_004bb9c0(uVar1);                // restore X
    FUN_004bb9b0(uVar2);                // restore Y

    FUN_004bb460(2);                    // ← sgl_SwapBuffer(2) — THE PRESENT

    // Screenshot trigger (see §"Built-in BMP capture" below)
    if (DAT_006dcbd1 != 0) {
        shift_byte(&DAT_006dcbd1);
        if (DAT_006dcc13 != 0) {
            shift_byte(&DAT_006dcc13);
            DAT_006dcbd1 = 0; DAT_006dcc13 = 0;
            CreateDirectoryA("grabs", 0);
            DWORD t0 = timeGetTime();
            FUN_004bb550(2, 0);         // sgl_GrabScreen(2, 0)
            DWORD t1 = timeGetTime();
            DAT_006dccfc += (t1 - t0);  // bump base_time so the screenshot
                                        // wall-clock duration doesn't count
                                        // toward the next frame's delta
        }
    }

    FUN_004bb740();                     // sgl_ResetClipper (both branches)
    if (DAT_006dcb94 == 0) {            // windowed mode
        DAT_006dcd04 = (DAT_006dcd04 + 1) > 0 ? 0 : DAT_006dcd04 + 1;
        // (the wrap-to-0-if-positive condition floors the index at 0;
        // i.e. only one render target ever gets used in windowed mode.)
    }
}
```

So `FUN_004b8ff0` is the perfect frame-boundary hook target — by
the time it returns, the back buffer has been swapped to the front,
the screenshot (if requested) has been written, and the frame counter
has its post-render value.

## Built-in BMP capture — `sgl_GrabScreen` + trigger bytes

The end-of-frame screenshot block is wrapped in two non-zero gates:
`DAT_006dcbd1` AND `DAT_006dcc13`. When both are non-zero, the engine:

1. Resets both to 0 (single-shot trigger).
2. `CreateDirectoryA("grabs", 0)` in the game dir.
3. Calls `sgl_GrabScreen(2, 0)` which writes a BMP somewhere under
   `<game-dir>/grabs/`.

The shift-bit dance on each byte before the AND test
(`bVar5 = (DAT >> 1) & 0x7e | DAT & 0xfe`) suggests these are key-state
bytes treated as press-counters; the engine code that *sets* them (TBD)
likely fires once per recognised hotkey press (probably F12 or a chord
involving F12 + Shift), shifts down the previous state, and the
combination "both non-zero this frame" means "both keys held this
frame".

**For the harness this is gold**: we don't need to hook DDraw or build
our own BGRA frame extractor. We just write `0xff` to both
`DAT_006dcbd1` and `DAT_006dcc13` on every `FUN_004b8ff0` entry, and
the engine itself dumps a BMP per frame to `<game-dir>/grabs/`. After
each scenario run, the driver walks `grabs/` and moves the files into
`runs/<dir>/frames/` (cross-FS-safe via `shutil.move` — `grabs/` lives
under the Windows mount, run dirs live in the WSL ext4 tree, so a
naive rename fails with `EXDEV`).

Implementation: `installScreenshotTriggerHook()` in
`tools/frida/openmare-agent.js` and `_sweep_grabs()` /
`_snapshot_grabs()` in `tools/frida_capture.py`. The CLI flag is
`--capture-frames N1,N2,…`; the driver passes the list to the agent
via `init.capture_frames`, the agent sorts it ascending, and fires on
the first `fn_end_of_frame` entry where `frameNo() >= head`.

### Validated 2026-05-24

First live fire against retail Patrician 3 on the GOG install
(800×600 windowed, no turbo). Confirmed:

- **On-disk format is BMP**. 800×600 × 24-bit (BI_RGB, no compression,
  1440054-byte files with the standard 14-byte `BITMAPFILEHEADER` +
  40-byte `BITMAPINFOHEADER`, pixel data starting at byte 54). So
  `sgl_GrabScreen(2, 0)`'s second arg is presumably the BMP-format
  enum value; `2` (the only call site value) maps to "24-bit BMP."
  Other format codes still TBD — need to call from a Frida-injected
  shim with different first args to enumerate. Not a current
  blocker for the harness.
- **Filename pattern is `Grab_NNNN.bmp`** with a zero-padded
  process-lifetime counter starting at `0000`. Counter resets to 0
  on each new engine process. The harness's `_sweep_grabs()` ignores
  the source name and renames to `frame_<requested_frame:05d>.bmp`
  via mtime-order pairing against the agent's in-order
  `screenshot_triggered` events; this is robust to the engine's
  internal counter (which we never need to know) and survives the
  case where pre-existing `Grab_NNNN.bmp` files in `grabs/` from
  previous runs (or manual F12 presses) are present at start.
- **The trigger fires reliably from outside.** Across 4 requested
  frames in one session and 1 in another (the second session ended
  early because the user quit the game before frame 2000), every
  agent fire produced a BMP in `grabs/` synchronously — no missed
  shots, no race with the engine's `end_of_frame` clear of the
  trigger bytes.

## Notes

- **Dual frame-counter increment**. `DAT_006dccec` is bumped both at
  the start of `FUN_004bd180` (frame_limiter) AND at the start of
  `FUN_004b8ff0` (end-of-frame). So the counter ticks **twice per main
  loop iteration** — once mid-frame (just before render) and once
  post-frame (just after present). The existing
  `installFrameCounterHook()` in the agent reads it from
  frame_limiter.onLeave, which means it's reading the mid-frame value.
  For true frame-boundary semantics, hook `FUN_004b8ff0` onLeave
  instead. (Or read the value mod 2 for a phase indicator.) Either
  way, the absolute count divided by 2 is the actual frame index.

- **No fullscreen `IDirectDraw7::Flip` path in `Patrician3.exe`.** All
  the DDraw machinery lives inside `ddraw_Dll.dll`. A separate Ghidra
  import of that DLL would let us see the actual `CreateSurface`,
  `Flip`, `Blt`, `Lock`/`Unlock` call sites. Filed as
  `docs/findings/engine-quirks.md` ↦ "ddraw_Dll.dll is its own
  subsystem".

- **The "two render target" `DAT_006dcd20[2]` array** identified earlier
  in `winmain-and-bootstrap.md` makes more sense now: this is the
  pair of SGL render targets (front + back? or primary + offscreen
  compose?). Only one is ever used in windowed mode (per the
  `DAT_006dcd04` wrap logic in `FUN_004b8ff0`).

## Action items for the harness

1. **Frame-capture v1** — hook `FUN_004b8ff0` onEnter, write `0xff` to
   both `DAT_006dcbd1` and `DAT_006dcc13`. Engine dumps a BMP to
   `<game-dir>/grabs/`. Driver picks it up after the run.

2. **`fn_end_of_frame` as the canonical "rendered N" hook**. Move the
   `frame_tick` event from `installFrameCounterHook` (which fires on
   `fn_frame_limiter` onLeave — mid-frame) to a new
   `installEndOfFrameHook()` that fires on `fn_end_of_frame` onLeave
   (post-present). Keep both for now and emit a `frame_tick_kind`
   discriminator (`"mid"` vs `"end"`) until we've decided which one
   downstream events should align to.

3. **Live boot first**. None of these new hooks land until the
   existing 3 (ShowWindow, frame_counter, turbo_sleep, silent_audio)
   have been verified live against retail. The agent's address
   table is updated to expose the new VAs (so the next session can
   wire hooks cheaply), but no new Interceptor.attach calls land.

4. **Separate Ghidra import of `ddraw_Dll.dll`**. The real DDraw surface
   creation, format negotiation, mode switching, and frame flow lives
   there. A follow-up `docs/findings/ddraw-dll.md` will capture it.
