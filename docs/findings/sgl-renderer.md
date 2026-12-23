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
   `sgl_load_settings@0x4bc010`. The default renderer DLL name is `"ddraw_dll.dll"`;
   the `gl.cfg` `[Renderer]` section can override it (probably to
   `dx7_dll.dll` / `direct3d7_dll.dll` / similar alternates — TBD;
   not present in the GOG install).
2. Call `sgl_boot_hardware@0x4bc680` ("SGL init") which calls `sgl_load@0x4bad00(dll_name)`.
3. `sgl_load@0x4bad00` is a **generic DLL function-pointer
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

The resolver in `sgl_load@0x4bad00` reads from `lpProcName = s_sgl_DrawOdinMesh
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
| `0x006da9e8` | `sgl_SwapBuffer`          | **the actual present call** — thunk `sgl_swap_buffer@0x4bb460` |
| `0x006da958` | `sgl_OffscreenToFront`    | back→primary blit (alt-path; TBD if called) |
| `0x006da954` | `sgl_OffscreenToFront_RC` | rect-clipped variant                    |
| `0x006da9ac` | `sgl_GrabScreen`          | **built-in BMP dump** — thunk `sgl_grab_screen@0x4bb550` |
| `0x006da9f0` | `sgl_Finish3D`            | end-of-3D-batch — thunk `sgl_finish_3d@0x4bb440`    |
| `0x006da9f4` | `sgl_FillSolidRect`       | solid-color fill                          |
| `0x006da9a0` | `sgl_InitHardware`        | global renderer init — thunk `sgl_init_hardware@0x4bb570` |
| `0x006da99c` | `sgl_InitScreen`          | per-window/per-mode init (takes HWND, fullscreen flag, +0x04 cfg, &width_height) — thunk `sgl_init_screen@0x4bb590` |
| `0x006da8a4` | `sgl_SetScreenDimensions` | viewport (x, y, w, h, near, far floats) — thunk `sgl_set_screen_dimensions@0x4bb9d0` |
| `0x006da9b8` | `sgl_GetRectClipper`      | render-target alloc — thunk `sgl_get_rect_clipper@0x4bb520` |
| `0x006da884` | `sgl_ShotDown`            | renderer shutdown                         |
| `0x006da928` | `sgl_SetActiveClipper`    | per-target clipper bind — thunk `sgl_set_active_clipper@0x4bb780` |
| `0x006da938` | `sgl_ResetClipper`        | end-of-frame clipper reset — thunk `sgl_reset_clipper@0x4bb740` |

`sgl_Flip` is unreferenced (grep `g_imp_sgl_flip@0x6da9ec` in the decompile —
0 hits). The engine uses `sgl_SwapBuffer(2)` as its present, not
`sgl_Flip`. The literal `2` is the same value `end_of_frame@0x4b8ff0` passes
unconditionally; the slot's semantics (front/back buffer index? sync
flag?) are TBD inside `ddraw_Dll.dll`.

## Renderer bring-up sequence (retail's InitInstance, our `src/main.c`)

The full SGL init chain, in order, with both retail VAs and our
implementation locations:

| step | retail call                                  | our port                  | semantics                              |
|------|----------------------------------------------|---------------------------|----------------------------------------|
| 1    | `sgl_load@0x4bad00("ddraw_dll.dll")` (inside `sgl_boot_hardware@0x4bc680`) | `sgl_load()`         | LoadLibrary + 180× GetProcAddress      |
| 2    | `sgl_init_hardware@0x4bb570()` (= `sgl_InitHardware()`)    | `sgl_boot_hardware()`     | Global subsystem init (no args)        |
| 3    | `app_main_window_create@0x4c0a20()` — RegisterClass + CreateWindowEx + ShowCursor(0) | inline in `WinMain` | Window creation              |
| 4    | `archive_open@0x4bc880()` — `arc_CreateContainerEx("sgl2d", 1)` + `sgl_SetArchive` | (skipped — no archives yet) | Built-in UI sprite archive container |
| 5    | `sgl_get_rect_clipper@0x4bb520()` (= `sgl_GetRectClipper()`)  | `sgl_attach_window()`     | Allocates `g_clip_region@0x6dcd20[0]` render target |
| 6    | `sgl_init_screen@0x4bb590(hwnd, settings[0x20], settings[0x4], &settings[0x8])` (= `sgl_InitScreen(...)`) | `sgl_attach_window()` | Per-window/per-mode init |
| 7    | `sgl_set_screen_dimensions@0x4bb9d0(0, 0, w, h, 1.0f, 1000.0f)` (= `sgl_SetScreenDimensions(...)`) | `sgl_attach_window()` | Viewport / clip / projection setup |
| 8    | per-frame: `sgl_SetActiveClipper(rt)` → … → `sgl_SwapBuffer(2)` → `sgl_ResetClipper()` | `main_loop_body()` | Frame bracket |
| 9    | `sgl_ShotDown()`                              | `sgl_shutdown()`          | Renderer teardown                      |

The signature of `sgl_InitScreen` is **(`HWND`, `int fullscreen`, `uint32_t flags`, `int *width_height_pair`)** based on the engine
call shape.  Retail passes:

- `fullscreen` = `0x6dcb90` = `1` (baked into `InitInstance`).
  Retail defaults to fullscreen.
- `flags` = `0x6dcb74` = set by `sgl_load_settings@0x4bc010` (gl.cfg parser).
  Unknown content; with the shipped GOG `gl.cfg` (just
  `TextureCacheSize = 48000000`, no `[Renderer]` section), it's most
  likely 0 or the texture-cache size.  Our port passes 0; bump to
  48000000 if the DLL complains about texture allocation later.
- `width_height_pair` = `&0x6dcb78` = `{800, 600}` (baked into
  `InitInstance`).

> **Gotcha (worth bookmarking):** the engine's settings struct at
> `g_display_settings@0x6dcb70` has the **fullscreen** flag at offset `+0x20`, not
> the **windowed** flag.  `1` means fullscreen; `0` means windowed.
> A drop-in that wants the friendlier default needs to pass `0` here.
> When we passed `1` (thinking "windowed"), the SGL DLL fired the
> modal `"SGL: SetDisplayMode failed"` (caught by our `MessageBox →
> stderr` hook in `src/dev_hooks.c`).

`sgl_SetScreenDimensions` takes 6 args: `(int x, int y, int width,
int height, float z_near, float z_far)`.  Retail's float constants
are `0x3f800000` (= `1.0f`) and `0x447a0000` (= `1000.0f`).

## Per-frame render path

The main loop body (`main_loop_body@0x4b8a40`, `0x004b8a40`) per iteration:

1. **Pre-render**:
   - `sgl_set_active_clipper@0x4bb780(render_target[ix])` = `sgl_SetActiveClipper(target)`
   - `sgl_set2d_clipping_mode@0x4bb760(uVar7)` = `sgl_Set2dClippingMode(uVar7)` where
     `uVar7 = 1` in fullscreen (`g_full_redraw@0x6dcb94 != 0`) or `2` in
     windowed. **Load-bearing**: skipping this causes every per-frame
     SGL draw to be silently dropped — wrapper opens / closes scenes
     per frame but issues zero `UpdateSurface`/`StretchRect`/
     `DrawPrimitiveUP` between them, producing the wrapper-engaged
     black screen. Validated 2026-05-24 by d3d9-trace side-by-side
     (`runs/blackscreen-diag/dropin-fs-trace-v3-20s` vs
     `dropin-fs-set2dclip-20s`). Mode 0 (default after init) seems
     to be "rendering disabled"; modes 1/2 enable the
     fullscreen/windowed clipping rectangle. Save+restore pattern in
     UI code (e.g. `ui_convoy_create_draw@0x40cda0`) suggests it's a stack-style
     setting; per-frame the pre-pump call probably sets the baseline
     and UI elements push/pop tighter clip rects via save+restore.
2. **Message pump** — `PeekMessageA` loop; `WM_QUIT (0x12)` sets
   `g_quit@0x6da846 = 1` and exits.
3. **Frame limiter** — `frame_limiter@0x4bd180`. Bumps `g_frame_count@0x6dccec`,
   `Sleep(20 - elapsed)` to hit 50 FPS.
4. **Scene rendering** — multiple `(**(code **)(*piVar + slot))()` calls
   through scene-object vtables (slots `0x9c`, `0xa0`, `0xd4`, `0xdc`,
   `0xf4`, `0xf8`, `0x130`, `0x134`). Layout of these scene vtables is
   TBD. The drop-in skips this entirely — direct `sgl_FillSolidRect`
   in `main_loop_body` is enough to exercise the wrapper's per-frame
   path once `sgl_Set2dClippingMode` is set in step 1.
5. **End of frame** — `end_of_frame@0x4b8ff0(0x004b8ff0)`. This is the per-frame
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

### `end_of_frame@0x4b8ff0` — end-of-frame (236 B)

```c
void end_of_frame(void) {
    g_frame_count@0x6dccec += 1;                  // frame counter (2nd bump this iteration)
    uVar1 = sgl_set_render_source@0x4bb9c0(-1);           // save state X
    uVar2 = sgl_set_render_dest@0x4bb9b0(-3);           // save state Y
    sgl_blt_rc@0x4bb360(0);                    // sgl call (TBD)
    sgl_set_render_source@0x4bb9c0(uVar1);                // restore X
    sgl_set_render_dest@0x4bb9b0(uVar2);                // restore Y

    sgl_swap_buffer@0x4bb460(2);                    // ← sgl_SwapBuffer(2) — THE PRESENT

    // Screenshot trigger (see §"Built-in BMP capture" below)
    if (g_keys_a@0x6dcbd1 != 0) {
        shift_byte(&g_keys_a@0x6dcbd1);
        if (g_keys_b@0x6dcc13 != 0) {
            shift_byte(&g_keys_b@0x6dcc13);
            g_keys_a@0x6dcbd1 = 0; g_keys_b@0x6dcc13 = 0;
            CreateDirectoryA("grabs", 0);
            DWORD t0 = timeGetTime();
            sgl_grab_screen@0x4bb550(2, 0);         // sgl_GrabScreen(2, 0)
            DWORD t1 = timeGetTime();
            g_time_base@0x6dccfc += (t1 - t0);  // bump base_time so the screenshot
                                        // wall-clock duration doesn't count
                                        // toward the next frame's delta
        }
    }

    sgl_reset_clipper@0x4bb740();                     // sgl_ResetClipper (both branches)
    if (g_full_redraw@0x6dcb94 == 0) {            // windowed mode
        g_clip_index@0x6dcd04 = (g_clip_index@0x6dcd04 + 1) > 0 ? 0 : g_clip_index@0x6dcd04 + 1;
        // (the wrap-to-0-if-positive condition floors the index at 0;
        // i.e. only one render target ever gets used in windowed mode.)
    }
}
```

So `end_of_frame@0x4b8ff0` is the perfect frame-boundary hook target — by
the time it returns, the back buffer has been swapped to the front,
the screenshot (if requested) has been written, and the frame counter
has its post-render value.

## Built-in BMP capture — `sgl_GrabScreen` + trigger bytes

The end-of-frame screenshot block is wrapped in two non-zero gates:
`g_keys_a@0x6dcbd1` AND `g_keys_b@0x6dcc13`. When both are non-zero, the engine:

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
`g_keys_a@0x6dcbd1` and `g_keys_b@0x6dcc13` on every `end_of_frame@0x4b8ff0` entry, and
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

### sgl_GrabScreen format codes — enumerated 2026-05-25

Resolved by `tools/analyze/grab_screen_formats.py`.  The
`(fmt, user_data)` pair selects on-disk format; retail only ever
calls `(2, 0)` (24-bit BMP).  All grabs are sized to the SGL DLL's
back-buffer (800×600 in the windowed-mode runs we tested), **not**
the primary surface — the earlier note about 1920×1080 output was
under a different fullscreen-mode state.

| fmt | output                    | bytes (800×600)    |
|-----|---------------------------|--------------------|
| 0   | no-op (returns 0, no file) | —                 |
| 1   | BMP 8-bit (256-color palette) | 481 078         |
| 2   | BMP 24-bit BI_RGB         | 1 440 054 ← retail |
| 3   | TGA 8-bit (palettized)    | 480 786            |
| 4   | TGA 16-bit                | 960 018            |
| 5   | TGA 24-bit                | 1 440 018          |
| 6   | TGA 32-bit (with alpha)   | 1 920 018          |
| 7+  | no-op                     | —                  |

The second arg is **not a bit-flag**; calling with `user_data=1`
triggers an access violation reading `0x1` (the function
dereferences it).  `0` is the only safe value.

The retail call site (`end_of_frame@0x4b8ff0` line 94224 of `all.c`,
`sgl_grab_screen@0x4bb550(2,0)`) thus picks "24-bit BMP, no extra user data."
**For the harness** the most useful alternative is `fmt=6` (TGA
32-bit) — it preserves the per-pixel alpha channel, useful when
visually verifying compositing bugs that 24-bit BMP hides.
**For palette debugging** `fmt=1` (palettized BMP) shows what the
hardware actually rendered before SGL's truecolor present.

## UI-draw thunks — `FUN_004bb***` → `sgl_*` mapping

Resolved 2026-05-25 by `/tmp/thunk_resolve.py` (one-shot script:
walks `FUN_004bbXXX` candidate VAs, checks for `FF 25 <slot_va>`
6-byte `jmp [slot]` opcode pattern, cross-references slot VA
against `tools/analyze/dump_sgl_table.py` output).  Covers the
calls used by retail's UI-render functions (e.g. `ui_convoy_create_draw@0x40cda0` —
the convoy-action dialog, `ui_menu_ship_draw_ship_picture@0x4916e0`, `ui_menu_draw_connect@0x43bbd0`).

| thunk VA       | slot VA      | symbol                          | typical arg shape (from caller sites) |
|----------------|--------------|---------------------------------|---------------------------------------|
| `sgl_begin_3d@0x4bb200` | `0x006daa74` | `sgl_Begin3D`                   | `()`                                  |
| `sgl_blt_rc@0x4bb360` | `0x006daa1c` | `sgl_Blt_RC`                    | `(int)`                               |
| `sgl_draw_bitmap_rect@0x4bb330` | (vtable[15]) | `sgl_DrawBitmapRect`            | `(flags, src_x, src_y, dst_x, dst_y, dst_w_h_packed)` — vtable doubles `(p5,p6)` to `(p5,p6,p5,p6)`. See "Bitmap-draw vtable dispatch" below. |
| `sgl_draw_text@0x4bb3e0` | `0x006daa08` | `sgl_DrawText`                  | `(x, y, c_string)`                    |
| `sgl_fill_solid_rect@0x4bb430` | `0x006da9f4` | `sgl_FillSolidRect`             | `(x, y, w, h)`                        |
| `sgl_finish_3d@0x4bb440` | `0x006da9f0` | `sgl_Finish3D`                  | `()`                                  |
| `sgl_swap_buffer@0x4bb460` | `0x006da9e8` | `sgl_SwapBuffer`                | `(mode)` — engine passes `2`          |
| `sgl_grab_screen@0x4bb550` | `0x006da9ac` | `sgl_GrabScreen`                | `(format, ?)` — engine passes `(2, 0)` |
| `sgl_reset_clipper@0x4bb740` | `0x006da938` | `sgl_ResetClipper`              | `()`                                  |
| `sgl_set2d_clipping_mode@0x4bb760` | `0x006da930` | `sgl_Set2dClippingMode`         | `(mode)` — returns prior mode         |
| `sgl_set_active_clipper@0x4bb780` | `0x006da928` | `sgl_SetActiveClipper`          | `(rt)`                                |
| `sgl_is_rect_in_clipping_region@0x4bb7c0` | `0x006da904` | `sgl_IsRectInClippingRegion`    | `(int *rect[4])` — returns bool       |
| `sgl_set_clip_rect_r@0x4bb820` | `0x006da910` | `sgl_SetClipRect_r`             | `(int *rect[4])`                      |
| `sgl_set_constant_color@0x4bb870` | `0x006da8ec` | `sgl_SetConstantColor`          | `(ARGB)` — engine uses `0xFF000000` (black text), `0xFFFFFFFF` (white passthrough), `0xFFEFD7C0` (parchment) |
| `sgl_set_font@0x4bb8f0` | `0x006da8e0` | `sgl_SetFont`                   | `(font_handle)` from `app->+0x98`     |
| `sgl_set_render_dest@0x4bb9b0` | `0x006da8ac` | `sgl_SetRenderDest`             | `(dest_idx)` — `-1=secondary`, `-3=back_buffer`, `-4=secondary alias` |
| `sgl_set_render_source@0x4bb9c0` | `0x006da8a8` | `sgl_SetRenderSource`           | `(src_handle_or_idx)` — bind for bitmap-draw |
| `sgl_set_text_mode@0x4bba10` | `0x006da898` | `sgl_SetTextMode`               | `(mode)` — x-anchor alignment for DrawText: `2`=right, `3`=center, else left (DLL `0x500edb0` only tests ==2/==3; retail passes 1 for left). |
| `sgl_str_len@0x4bba90` | `0x006da87c` | `sgl_StrLen`                    | `(str)` — pixel width of `str` with the active font (the SGL table's own name); used by the engine's text-rect invalidation (`gfx_font_text_width@0x4c1b20` wrapper: SetFont(slot+0x98) then measure). |
| `sgl_stretch_bitmap_rect@0x4bba80` | (vtable[15]) | `sgl_StretchBitmapRect`         | `(flags, src_x, src_y, dst_x, dst_y, dst_w, dst_h, src_w, src_h)` — 8 args; same vtable slot as DrawBitmapRect |

Wrappers around slot calls (not bare thunks):

| EXE VA         | role                                                          |
|----------------|---------------------------------------------------------------|
| `sgl_clear_buffer@0x4bb260` | `sgl_ClearBuffer(mode, color, depth_f)` — sets up float args then dispatches |
| `sgl_set_zoom_factor@0x4bba50` | `sgl_SetZoomFactor(zx, zy, zz)` — 3 float args                |
| `load_texture_image@0x4bcb90` | `sgl_LoadTextureImage` with archive-fallback: tries default archive first, then falls back to `g_archive@0x6dccc8` (= `g_sgl_archive` in our port) and restores the previously-active archive |

### Bitmap-draw vtable dispatch (resolved)

Both `sgl_DrawBitmapRect` and `sgl_StretchBitmapRect` route to
`(*0x506e984)->vtable[0x3c/4 == 15]` inside the SGL DLL — the
same primitive on the active destination surface.

```c
// SGL DLL @ 0x500f2a0 (DrawBitmapRect)
sgl_DrawBitmapRect(p1, p2, p3, p4, p5, p6) {
    (*0x506e984)->vtable[15](p1, p2, p3, p4, p5, p6, p5, p6);
}
// SGL DLL @ 0x500f3c0 (StretchBitmapRect)
sgl_StretchBitmapRect(p1, p2, p3, p4, p5, p6, p7, p8) {
    (*0x506e984)->vtable[15](p1, p2, p3, p4, p5, p6, p7, p8);
}
```

Decoded from secondary's `vtable[15]` impl (`0x5014740` @
`0x05014740`).  Its body opens with:

```c
iStack_8  = param_3 + param_7;     // clip_x2 = dst_x + dst_w
iStack_c  = param_4;               // clip_y1 = dst_y
iStack_10 = param_3;               // clip_x1 = dst_x
iStack_4  = param_8 + param_4;     // clip_y2 = dst_h + dst_y
iVar4 = 0x5001a90(&iStack_10);  // clip-rect intersect
```

That pins `param_3, param_4 = dst_x, dst_y` and `param_7, param_8
= dst_w, dst_h`.  The blit worker `0x5014050(...)` is called
with `param_5, param_6` passed through unchanged.

### The blend kernels are runtime-GENERATED (the `ASSEG` segment) — there is no static lerp to call; the drop-in CPU-composites instead

> ✅ **RESOLVED 2026-06-04 (pm40)** — closes the alpha wall (engine-quirk #22)
> for the drop-in.

`0x5014050` (the blit worker) does **not** contain the per-pixel blend math.
It computes a blend **index** `uVar3` from the source's `+0x37` byte, the
`SetConstantColor`, and the dest format byte, then `switch`es into a table of
~22 tiny kernels — the non-stretch set `FUN_0508d4XX` (case→kernel) and the
stretch set `FUN_05093XXX`. Crucially **those kernels live in the SGL DLL's
`ASSEG` PE section** (`0x0508d000..0x0509b000`, perms **`-rwx`**): they are
**runtime-generated code** (a JIT/"compiled-sprite" blitter the DLL emits for
the live pixel format — which is exactly why the blend table is *keyed on bpp*,
quirk #22). They do not exist in the static image, so there is **no decompile**
and **no fixed VA to call** — `r2`/Ghidra see only zeroed `.bss`-like bytes
until the generator runs.

Consequence for the four alpha-blocked widgets (cursor / toolbar / minimap
bevel / detail lip+shadow): you **cannot** reach a `dst·(1−α)+src·α` lerp through
`sgl_DrawBitmapRect`, and you **cannot** statically locate "the lerp kernel" to
invoke it — the index `0x5014050` derives for a 32-bit RGBA source caps out
at *additive* (index 3) or *modulate* (index 5); see the case-6 → additive math
that the cursor probe confirmed. Retail composites those widgets through the
DLL's internal **C2DAnimation** path (a different generated kernel the EXE never
selects).

The fix is the option `plans/sgl-impl-own-device.md` §P0/Inc-5 already
sanctioned: **CPU-composite the lerp directly into the secondary's pixel
buffer.** The secondary is a plain 32-bpp CPU surface (`+0x18` base, `+0x28`
pitch, confirmed `pitch=3200`), and the drop-in can already `sgl_LockTexture`
any SGL surface (the minimap recolor does). So:

```c
// src/sgl_alpha.c — sgl_blit_alpha(src_tex, sx,sy, dx,dy, w,h)
dst_surf = *(void**)(sgl_module_base() + 0x6e984);   // 0x506e984 = active dest
sgl_LockTexture(src_tex,  sl, 1);   // read-only:  sl[0]=buf sl[2]=w sl[3]=h sl[4]=pitch
sgl_LockTexture(dst_surf, dl, 3);   // read+write (bit2 invalidates cached upload)
// clip dst rect to both surfaces, then per pixel:
//   a = src>>24;  out.rgb = dst.rgb + (src.rgb - dst.rgb)*a/255
```

`0x506e984` is the SGL DLL's **active-dest surface global** (decompile VA
`0x0506e984`); reading it is the ground truth for "the surface the chrome/terrain
just landed on", so the composite goes over the right pixels regardless of which
magic-index that dest is. Source alpha is **straight** (high byte = α); RGB
channel order is irrelevant because src and dst share the engine's ARGB layout.

**Validated 2026-06-04** on the **tool-button row** (the first widget off the
wall): 6 `menu01.tga` cells composited over chrome-D wood — user-confirmed the
glyphs + soft drop-shadows + continuous wood render correctly (the in-situ 3×
panel grab matched; the earlier 5× "border" notes were just crop framing). The
same `sgl_blit_alpha` unblocks the cursor, the minimap bevel, and the
detail-square lip/shadow.

Final semantics:

| call                                  | meaning                                           |
|---------------------------------------|---------------------------------------------------|
| `sgl_DrawBitmapRect(src_x, src_y, dst_x, dst_y, w, h)` | non-stretching blit; `src_size == dst_size == (w, h)` |
| `sgl_StretchBitmapRect(src_x, src_y, dst_x, dst_y, src_w, src_h, dst_w, dst_h)` | stretching blit; src and dst sizes independent |

Cross-checked against retail call sites:

- `sgl_draw_bitmap_rect@0x4bb330(0, 0, dst_x=iStack_2c, dst_y=local_28, w=iStack_18, h=iVar10)`
  in `ui_menu_ship_draw_ship_picture@0x4916e0:83` — sprite drawn at computed position,
  sampled from (0,0) of the bound source.
- `sgl_stretch_bitmap_rect@0x4bba80(0, 0, dst_x=0x14+ix, dst_y=0x18+iy, src_w=0x100,
  src_h=0x100, dst_w=0x400, dst_h=0x400)` in `town_view_draw_ground@0x58fea0:23` —
  256×256 source tiled-stretched to 1024×1024 dest.

The active *source* is bound via `sgl_SetRenderSource(handle)`
(engine pattern: `SetRenderSource → DrawBitmapRect` pairs visible
in `ui_menu_ship_draw_ship_picture@0x4916e0:82-83`, `:103-104`).  `sgl_SetRenderSource`'s
argument goes through `0x500fd30` which accepts either:
- A **direct surface/texture pointer** (positive, non-zero) —
  returned verbatim from `sgl_LoadTexture(name, slot, flags)` or
  `sgl_GetTexture(slot)`.
- A **magic index** (negative): `-1`/`-4` = secondary, `-3` =
  active-screen back-buffer, `-2` = active screen.  `0` resolves
  to the primary surface.

### ClearBuffer mode bits — `mode & 1` gates color clear

Resolved 2026-05-25 by reading secondary's vtable[25] impl
(`0x5015440` @ SGL DLL `0x5015440`).  The decompile is small
enough to inline:

```c
void __thiscall sgl_surface::ClearBuffer(this, uchar mode, int color) {
    save_blend = sgl_SetBlendMode(0);
    save_clip  = sgl_Set2dClippingMode(0);
    if ((mode & 1) != 0) {
        sgl_SetConstantColor(color);
        this->vtable[24](0, 0, this->width, this->height);  // FillSolidRect
        sgl_SetConstantColor(saved);
    }
    sgl_SetBlendMode(save_blend);
    sgl_Set2dClippingMode(save_clip);
}
```

Mode-bit semantics:

| bit | meaning                                                                  |
|-----|--------------------------------------------------------------------------|
| `1` | clear color via `FillSolidRect(0, 0, w, h)` with the passed `color` arg  |
| `2` | clear depth (`depth` arg) — TBD; secondary has no depth buffer so this is a no-op for 2D surfaces |

Retail uses `sgl_ClearBuffer(2, 0, 1.0)` — `mode=2` so the color
branch is **skipped entirely**.  Retail can pass mode=2 because it
redraws the whole UI every frame (parchment background as a full-
window rect, then buttons, then text), so a stale secondary buffer
is harmless.  A drop-in that only draws a partial scene needs
`mode=3` (color+depth) AND an opaque alpha byte
(`0xFF` in MSB) — without the alpha, `SetConstantColor` receives
`A=0` which the rasterizer treats as "skip" on most blend paths.

The Blt_RC end-of-frame composite is **not** what's overriding the
clear — secondary's content is presented faithfully.  The "clear
doesn't change BG" symptom we observed earlier was just `mode=2`
being a no-op + `color=0x00808080` having zero alpha.

### Secondary surface vtable (sgl_surface, `PTR_FUN_05050fc8`)

Captured 2026-05-25 via `r2 -B 0x5000000 -c 'pxw 0x180 @ 0x05050fc8'
ddraw_Dll.dll`.  Slots most relevant to per-frame work:

| slot | impl VA      | role                                                    |
|------|--------------|---------------------------------------------------------|
| 1    | `0x0501bfb0` | `AcquireAsDest(0, 2)` — called by `sgl_dispatch::set_dest`; returns 0 on failure (zero dims / NULL buffer) and dispatcher falls back to primary |
| 2    | `0x0501c0e0` | `Release` — called when the dispatcher swaps dest away  |
| 5    | `0x0501bf60` | `Resize(w, h, 0)` — called by `sgl_screen::activate` to size + zero-init the back buffer |
| 15   | `0x05014740` | `DrawBitmapRect / StretchBitmapRect` — see "Bitmap-draw vtable dispatch" |
| 19   | `0x05014f50` | secondary-side `Blt_RC` (separate impl from back_buffer's `0x5003c50`) |
| 23   | `0x050152c0` | raw fill (per-rect rasterizer call into `0x50921fb`) |
| 24   | `0x05015330` | `FillSolidRect` — clip wrapper that loops vtable[23] per clipped sub-rect |
| 25   | `0x05015440` | `ClearBuffer` — see above; gates on `mode & 1`           |

The full vtable is 96 slots (the `0x5050fc8..05051148` region).
Unmapped slots are intentionally left blank above; document them as
they get exercised by the port.

### Texture-slot model

Textures live in a fixed 2048-slot table at SGL DLL VA
`0x0506e9b0` (the `(&0x506e9b0)[idx]` array referenced in
`sgl_LoadTextureImage`, `sgl_LoadTexture`, `sgl_GetTexture`).
Slot indices are 11-bit (0..0x7ff); `sgl_LoadTexture` rejects
out-of-range slots with `sgl_MessageBox(error_4)`.

| API                        | shape                                 | role                                                  |
|----------------------------|---------------------------------------|-------------------------------------------------------|
| `sgl_LoadTexture(name, slot, flags)` | returns `texture *` | Loads a single texture into a known slot index        |
| `sgl_LoadTextureImage(name)`         | returns count       | Loads a *multi-frame* image (slot indices read from the asset stream itself, 0x14-byte per-frame records) |
| `sgl_GetTexture(slot)`               | returns `texture *` | Lookup; returns NULL if slot holds the "primary placeholder" sentinel from `0x500fcf0` |

The wrapper `load_texture_image@0x4bcb90(name)` is the engine's preferred entry:
it tries `sgl_LoadTextureImage(name)` with the currently-active
archive, falls back to the archive at `g_archive@0x6dccc8` (= our
`g_sgl_archive`) on failure, and restores the prior archive
selection — so an asset can live in *either* the engine's built-in
asset stream or the loaded p2arch*_eng.cpr archives.

### Texture blend-mode byte at `+0x37` (RE'd 2026-05-25)

Each texture object stores a 1-byte blend mode at offset `+0x37`.
The blit worker `0x5014740` (= secondary's vtable[15]) reads
this byte from the bound source texture and copies it into the
rasterizer's per-blit global at `0x508d085`:

```c
0x508d085 = *(unsigned char *)(source_tex + 0x37);
```

The byte indexes a blend routine in the rasterizer, and **which
index means "source-alpha" depends on the secondary surface's
pixel format (bpp)** — see the bpp table below.  This caught us
out: the original 2026-05-25 enumeration was done before the
drop-in passed a real bpp to `sgl_InitScreen` (the dims[] array was
2 ints, so `screen+0x60` read uninitialised stack), and it reported
"index 2 = source-alpha".  That reading does **not** reproduce once
the surface is initialised to a defined depth.

Re-enumerated 2026-05-29 with `+0x37` swept 0..5, the BG behind it,
and a pixel-pinned 40×40 `feder0003.tga` cursor grabbed per value
(the cursor is confirmed 32-bit RGBA: texture struct `+0x20`=`(40,40)`,
`+0x28`=pitch `0xa0`=40×4):

| `+0x37` | @ **32 bpp** (gl.cfg `col_depth=32`, = retail) | @ 16 bpp |
|---------|------------------------------------------------|----------|
| 0       | opaque box                                     | opaque box |
| 1       | opaque box (load-time alpha-init lands here)   | opaque box |
| 2       | opaque box                                     | opaque box |
| **3**   | **source-alpha — correct colour + alpha** ✓    | alpha works but colour blown to white silhouette |
| 4       | opaque box                                     | opaque box |
| 5       | source-alpha **with colour tint/modulate** (BG bleeds through the feather) | — |

So at the correct 32-bpp surface, **index 3 is true source-alpha**;
index 5 is the modulated variant.  At 16 bpp *no* index composites
the cursor correctly (3 keeps the alpha mask but loses all colour),
which is the second reason the drop-in must pass `bpp=32` — see
`engine-quirks.md` #22.

> ⚠️ **CORRECTION 2026-06-02 — "index 3 = true source-alpha" is WRONG; index 3
> is *additive*.** A live runtime probe + blend/cc/two-pass sweep on the
> confirmed-32-bpp secondary (`tools/analyze/cursor_blit_probe.py`) shows index
> 3 computes `dst += src.rgb · α · constColor`, not `dst·(1-α) + src·α`. It only
> *looked* right in the 2026-05-29 grab sweep because the feather is near-white
> (RGB≈233), so additive ≈ lerp for a pale source over a darkish BG — but the
> soft drop-shadow + AA edges blow toward white. **No `+0x37` value (0..6), no
> `SetConstantColor`, and no two-pass multiply+add yields a true RGBA
> source-alpha lerp through `0x5014740`** — the DLL has no RGBA-lerp blit (the
> 8-bpp palettized gold atlas reaches lerp via index 1, a different source
> format). Retail composites the cursor through the SGL DLL's internal
> C2DAnimation path (it never calls `0x5014740`). A 1:1 cursor needs that path
> RE'd — see `engine-quirks.md` #22 (RESOLVED 2026-06-02) and
> `plans/sgl-impl-own-device.md` §P0/Inc-5. The drop-in keeps index 3 as the
> closest visible stop-gap.

The init path: when `sgl_LoadTexture(name, slot, flags)` is called
with `flags & 1`, the SGL DLL's texture ctor `0x5013500` runs
`if ((tex[0x37] == 0) && (flags & 1)) tex->vtable[12](1);` — which
sets `+0x37 = 1` (opaque).  There is **no public API** that sets
arbitrary values; for our drop-in we poke `+0x37 = 3` directly on
the texture pointer after load (`src/main.c sgl_load_title_assets`),
having initialised the screen at 32 bpp.

`sgl_SetBlendMode(mode)` (`0x500fb10`) writes to the SCREEN
object's `+0x37`, NOT the texture's; per `0x5014740`, the blit
sources its mode from the texture, so `sgl_SetBlendMode` has no
effect on bitmap blits.  Retail's UI helpers call it anyway
(`sgl_set_blend_mode@0x4bb7a0` thunk), suggesting it gates non-textured
primitives (DrawLine etc.) that read the screen's blend mode.

## Font loader (engine `gfx_font_load@0x4c1230` → SGL `sgl_MemoryFont_Create*`)

Resolved 2026-05-25.  Retail's per-font init lives in `gfx_font_load@0x4c1230`
@ 0x4c1230 (846 B), invoked once per font slot from a loop in
`0x4ba240` (start: line 55889, stride 0x2a*4=168 bytes per slot,
6 slots total at `&g_fonts@0x6dcd28..0x6dd118`).

### Font INI (`scripts\fonts.ini`)

Stored in the `.cpr` archives, NOT on disk.  Extract via
`tools/extract/cpr.py extract <archive> -o <dir>`.
Shipped GOG `p2arch0_eng.cpr` content:

```ini
[Font0]
Params=15 16 0           ; cell_w cell_h ? (third int unused)
Font=fonts/tiepolo_black16.aim
[Font1] Params=15 16 0  Font=fonts/tiepolo_bold16.aim
[Font2] Params=19 20 0  Font=fonts/tiepolo_black20.aim
[Font3] Type=Kerning  Params=26 24 0  Font=fonts/elgreco24.aim
[Font4] Params=25 24 0  Font=fonts/tiepolo_bold24.aim
[Font5] Params=80 75 0  Font=fonts/elgreco72.aim
```

`Type` defaults to `proportional` (Font0..2, 4, 5).  `SpaceWidth` key
defaults to 4 — read via the `s_SpaceWidth_006bf374` key in
`ini_read_int@0x4be0b0` (the int-with-default parser).

### Engine call chain

```c
// (a) Texture load — load_memory_texture@0x4bca00(filename, mode=3):
prior   = sgl_SetArchive(g_sgl_archive);    // bracket against the 2D archive
tex     = sgl_LoadMemoryTexture(filename, 3);  // 2-arg call (see "AIM mode" below)
sgl_SetArchive(prior);

// (b) Font create — picks variant based on INI Type key.  All three
//     are 6-arg cdecl (ret 0x18 on the SGL impls — caller must push 6):
font = sgl_MemoryFont_CreateProportional(
           charset, tex, cell_w, cell_h, baseline_adjust, space_width);
//   OR sgl_MemoryFont_CreateKerning     (...same 6-arg shape);
//   OR sgl_MemoryFont_CreateFixed       (charset, tex, cell_w, cell_h, advance);
//                                        (Fixed is 5-arg, ret 0x14)
```

- `baseline_adjust` — retail's third "Params" int (e.g. the `0` in
  `Params=15 16 0`).  Written to `font+0x120`, then read as a byte
  inside `0x500e7e0` and added to every measured glyph width.
- `space_width` — retail's `SpaceWidth` INI key (default 4 via
  `ini_read_int@0x4be0b0`).  Written to `font+0x124`, then used as the
  fallback width for glyphs whose measured width is `<= baseline_adjust`.

**Critical ABI gotcha (RE'd 2026-05-25):** Ghidra decompiles the
Proportional/Kerning ctors as 4-arg, but the asm pops 6 stack args
(`ret 0x18`).  Calling with the wrong arity feeds garbage to
`font+0x120` / `font+0x124`, which makes the width-scanner produce
nonsense widths, which makes `sgl_DrawText` render glyphs at wrong
sizes → visually scrambled text.  The drop-in's first text-render
attempt hit this exact mode; fix landed by extending our typedef
and passing `0, 4` for the two missing args.  See PROGRESS
2026-05-25.

### `sgl_LoadMemoryTexture` is 2-arg, not 1

Ghidra decompiles `sgl_LoadMemoryTexture(undefined4 param_1)` as
1-arg cdecl.  The asm (`ddraw_Dll.dll` RVA `0x1ce00`) actually
reads **two** args from the stack — `[ebp+8]` (filename) and
`[ebp+0xc]` (mode).  The first goes to `0x50124d0` for the .aim
parse; the second feeds `0x501de60` (texture-build worker) as a
format/blend flag.  Retail's `load_memory_texture@0x4bca00` always passes mode=3
for font atlases.  Passing only 1 arg leaves mode as
uninit-stack garbage, producing a black-with-keying texture that
renders as a black rectangle on black BG (verified by drop-in
A/B 2026-05-25).

### `0x500ec60` lookup-builder — the charset IS used (Ghidra mis-decompile)

The C decompile of `0x500ec60` declares it `__fastcall(int this)`
with the charset reachable only via `pcStack_4` (which Ghidra paints
as a meta-struct field populated by the texture's `vtable[1]`).  The
**asm tells a different story** — the function is `__thiscall(this,
charset)`, where `pcStack_4` is the stack-passed `charset` arg, not
part of the meta struct.  Decoded asm at `0x0500ec60`:

```
sub esp, 0x14            ; alloc 20-byte stack buffer (the meta struct)
push ebp; mov ebp, ecx   ; this = font
push edi
xor eax, eax; mov ecx, 0x40
lea edi, [ebp + 0x20]
rep stosd                ; zero font+0x20..+0x120 = 256-byte char→glyph_idx
mov ecx, [ebp + 0x1c]    ; ecx = texture pointer
mov eax, [ecx]           ; eax = texture vtable
push 1
lea edx, [esp + 0xc]     ; edx = &meta (the 20-byte local)
push edx
call [eax + 4]           ; texture->vtable[1](meta, 1) — fills meta with (buf,pal,w,h,stride)
test eax, eax
je done
mov eax, [esp + 0x10]    ; eax = meta.width  (NOT a charset ptr!)
xor edx, edx
div [ebp + 4]            ; eax = width / cell_w  = max_glyphs
push esi
mov esi, [esp + 0x24]    ; esi = CHARSET (the stack-passed arg1)
...
loop: lookup[charset[i]] = i, advance i, stop when i >= max_glyphs OR charset[i] == 0
```

So:
- The texture's `vtable[1]` (= `0x5013dd0` for `sgl_surface`)
  populates a 5-dword "lock-result" struct `(buf, palette, width,
  height, stride)`.  No charset field.
- The CHARSET comes from the stack arg the **font constructor**
  passes through to `0x500ec60` via `__thiscall(font, charset)`.
- The previous PROGRESS finding "Charset is unused" was wrong —
  it followed Ghidra's mis-decompile of the calling convention.

The drop-in's printable-ASCII charset (`OPENMARE_FONT_CHARSET`)
matches the layout of the shipped `.aim` atlases (glyphs laid out
left-to-right in printable-ASCII order starting at space), so
`charset[i] = atlas_position_i` produces the correct lookup with
no `.aim`-format RE needed.  No `0x50124d0` deep-dive required
unless we hit a font whose atlas uses a non-ASCII glyph order.

### `.aim` header bytes (tiepolo_black16.aim, 16716 B)

```
00: 41 49 4d 00     "AIM\0"  — magic
04: 03              ?         — version?
05: 48 41 00        "HA\0"
08: 00 6c 61 6c 61 00 ... "lala\0" — name? padding to 0x29
29: 21 23 41 00 06 08 08 08 08 ea 06 ...  — metadata + pixel data
```

The `21 23 41` at offset 0x29 looked like `"!#A"` but isn't a
charset (only 3 chars).  Texture pixel data is **4 bytes per pixel**
(verified from `0x500e7e0`'s width-detection scan which walks
`pcVar16 += 4` per pixel and reads `pcVar16[-1] + pcVar16[1] +
*pcVar16` — looks like an RGBA-ish sum).

### Per-glyph width extraction (`0x500e7e0`)

After `0x500ec60` builds the char-lookup, `0x500e7e0(this, 0)`
(proportional/kerning) or `(this, 1)` (fixed) scans the texture
pixel data to extract per-glyph widths:

- Allocate `this+0x14` = byte array of size `num_glyphs+1`.
- For each glyph_idx (rows of `cell_h`, cols of `cell_w`), find
  the rightmost column with a non-zero RGB-sum.
- Store the width at `this->widths[glyph_idx]`.
- Per-glyph horizontal stride in the pixel buffer = `cell_w * 4`
  bytes (= cell_w pixels at 4 bpp).

The KERNING variant (0x500e210 → 0x500e7e0(this, 1)) also
allocates and fills a kerning table at `this+0x18` (= per-pair
offset adjustments, indexed `[prev_glyph * num_glyphs + cur_glyph]`).

### `sgl_DrawText` per-char blit (`0x500edb0`)

The impl takes `(x, y, str, text_width)` (the public entry measures first) and
applies the **text mode** (`0x5099534`, set via `sgl_SetTextMode`) as an
x-anchor adjustment before the glyph loop:

```c
if (mode == 2)      x -= text_width;       // right-aligned (x = right edge)
else if (mode == 3) x -= text_width >> 1;  // centered      (x = center)
/* anything else: x unchanged = left-aligned; retail passes 1 */
```

Engine-side wrapper: `gfx_font_draw@0x4c1780` = the font-slot **DrawString** method
`__thiscall(slot, dest, x, y, str, mode)` — `prior = sgl_SetRenderDest(dest)`,
`sgl_SetFont(slot+0x98)`, `sgl_SetTextMode(mode)`, `sgl_DrawText(x,y,str)`,
restore dest. It does NOT touch the constant color — callers set it (the
top-bar text caller `ui_game_screen_draw@0x4285c0` sets opaque black first). See
`findings/ingame-ui-frame.md` §"Top-bar text".

For each char in the input string:

```c
glyph_idx = font->lookup[char];                                          // [+0x20+char]
width     = font->widths[glyph_idx];                                     // [+0x14][glyph_idx]
src_x     = font->cell_w * glyph_idx;                                    // [+4] * idx
// vtable[15] on active dest surface (= sgl_StretchBitmapRect):
//   (src_x, src_y=0, dst_x, dst_y, src_w=width, src_h=cell_h, dst_w=width, dst_h=cell_h)
dst_x += kerned_width;
```

So a wrong char-lookup produces glyph 0 for every miss, and a
wrong cell_w samples from the wrong horizontal slot in the atlas.

## Notes

- **Dual frame-counter increment**. `g_frame_count@0x6dccec` is bumped both at
  the start of `frame_limiter@0x4bd180` (frame_limiter) AND at the start of
  `end_of_frame@0x4b8ff0` (end-of-frame). So the counter ticks **twice per main
  loop iteration** — once mid-frame (just before render) and once
  post-frame (just after present). The existing
  `installFrameCounterHook()` in the agent reads it from
  frame_limiter.onLeave, which means it's reading the mid-frame value.
  For true frame-boundary semantics, hook `end_of_frame@0x4b8ff0` onLeave
  instead. (Or read the value mod 2 for a phase indicator.) Either
  way, the absolute count divided by 2 is the actual frame index.

- **No fullscreen `IDirectDraw7::Flip` path in `Patrician3.exe`.** All
  the DDraw machinery lives inside `ddraw_Dll.dll`. A separate Ghidra
  import of that DLL would let us see the actual `CreateSurface`,
  `Flip`, `Blt`, `Lock`/`Unlock` call sites. Filed as
  `docs/findings/engine-quirks.md` ↦ "ddraw_Dll.dll is its own
  subsystem".

- **The "two render target" `g_clip_region@0x6dcd20[2]` array** identified earlier
  in `winmain-and-bootstrap.md` makes more sense now: this is the
  pair of SGL render targets (front + back? or primary + offscreen
  compose?). Only one is ever used in windowed mode (per the
  `g_clip_index@0x6dcd04` wrap logic in `end_of_frame@0x4b8ff0`).

## Action items for the harness

1. **Frame-capture v1** — hook `end_of_frame@0x4b8ff0` onEnter, write `0xff` to
   both `g_keys_a@0x6dcbd1` and `g_keys_b@0x6dcc13`. Engine dumps a BMP to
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

## What the game never uses (2026-12-23, `tools/port/dead.py -t sgl -l`)

Half of the DLL has no caller in the game. The larger pieces:
- **The 3D scene** (0x5028de8..0x502e6f4: objects, lights, sorting, hand-written triangle loops with arguments in esi / edi / ebp, plain and SSE). `sgl_CreateWorld` and
  `sgl_SetActiveWorld` have no caller, so the world 0x506e928 is always 0; `sgl_DrawScene`, which `ui_screen_clear_backbuffer` does call, returns at once. The C of these functions
  reads registers nobody sets and could not work; nothing gets there.
- **Polygons** (`sgl_2dPoly*`, `sgl_3dPoly*`, slots +70h..+ACh of the renderers' tables, 0x5026780..0x5028b00): exported, never called by the exe or VTO.dll.
- TrueType fonts, texture saving, the state dump.
