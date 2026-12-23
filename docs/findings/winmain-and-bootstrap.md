# Finding: WinMain, MFC bootstrap, main loop, frame limiter

> Last revised: 2026-05-23.
> Cross-references:
> - Ghidra full decompile dump: `docs/decompiled/` (gitignored).
> - Agent address table: `tools/frida/openmare-agent.js` → `ADDR`.

## The binaries (checked against the PE header, 2026-12-22)

- `Patrician3.exe` (GOG): 2,961,408 bytes, i386, Windows GUI, ImageBase `0x00400000`, SizeOfImage `0x002F9000`, entry
  RVA `0x23C947`, linked 2003-09-02 (timestamp `0x3F544D3C`), sections `.text .rdata .data .rsrc`, Rich header present
  (MSVC 6), no DRM or packer.
- MFC42 and the C / C++ runtimes are linked statically (the code from `0x630000` on). Imported DLLs: SHLWAPI,
  SchnellTransfer, mss32 (Miles), VTO, Archiver, KERNEL32, USER32, GDI32, comdlg32, WINSPOOL, ADVAPI32, SHELL32, COMCTL32,
  WINMM. The renderer `ddraw_Dll.dll` is loaded at run time (below, `sgl_load@0x4bad00`); it draws through `ddraw.dll`, which
  in the GOG install is a wrapper ([`gog-ddraw-wrapper.md`](gog-ddraw-wrapper.md)).
- Third-party DLLs beside the game's: `mss32.dll`, `ijl11.dll` (Intel JPEG); intros are Bink (`*.bik`, `binkplay.exe`).
- Game data at the top of the install: `p2arch0_eng.cpr`, `p2arch1_eng.cpr` (the archives; "p2" = the engine of
  Patrician II), `strings.dat`, `sound.cp0`, `Musik/`, `Videos/`, `Maps/`, `save/`, `P2.cfg`, `gl.cfg`.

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
|  6   | `0x004b8a40`  | **`main_loop_body`** (1023 B) — pump messages with `PeekMessageA`, dispatch them (unless input is blocked), call `frame_limiter@0x4bd180` (frame limiter), render through scene-object vtables. |
|  7   | `0x004bd180`  | **`frame_limiter`** (116 B) — the 50 FPS Sleep gate (see below). |
|  8   | `0x004b8ff0`  | **`end_of_frame`** (236 B) — bumps frame counter (2nd time per iteration), saves/restores SGL state, calls `sgl_SwapBuffer(2)`, runs the built-in screenshot dump if both trigger bytes are set. Detailed in `docs/findings/sgl-renderer.md`. |

`AfxGetModuleState` is `0x659981`; `AfxWinInit` is `0x65aa8a`;
`AfxWinTerm` is `0x65ade9`. `AfxGetThread` is unrenamed in the
decompile but Ghidra named it via FLIRT.

## InitInstance call chain (app_init_instance@0x463240)

The CWinApp `this` is in ECX (`__thiscall`). Each step is a hard gate
— if it returns 0 the engine falls through to the `ExceptionList`
unwinder and exits.

| call                                | role                                                                |
|-------------------------------------|---------------------------------------------------------------------|
| `GetCommandLineA()` + arg parsing   | Reads our own command line; fills CWinApp fields at `+0xbf`, `+0xc0`, `+0xc1`, and the path buffer at `+0x308`. |
| `display_opts_mark_all@0x402de0()`                    | First init step (TBD)                                               |
| `display_opts_init@0x4028d0(0,0,0,0)`             | Second init step (TBD)                                              |
| `display_opts_any_mode@0x402940()`                    | Hardware gate — error string "Please run P2Setup.exe to test"       |
| `display_opts_menu_mode_ok@0x402960()`                    | Display-mode gate — error string "The resolution 800x600x16 couldn't…" |
| `CreateDirectoryA(…)` ×2            | User data dirs                                                      |
| `timeBeginPeriod(1)`                | Bump scheduler resolution to 1 ms                                   |
| `app_get_path@0x4643a0()`                    | TBD                                                                 |
| **`sgl_load_settings@0x4bc010()`**                | Parse `gl.cfg` + `game.ini` → "Error loading SGL settings"          |
| **`sgl_boot_hardware@0x4bc680()`**                | Renderer init via `sgl_load@0x4bad00("ddraw_dll.dll")` → "Error initialising SGL" |
| **`app_main_window_create@0x4c0a20(&g_display_settings@0x6dcb70,…)`** | Register class + `CreateWindowEx` + `ShowCursor(0)` → "Error setting up the main window" |
| `LoadIconA(hInst, 0x8e)` + `SendMessage(WM_SETICON)` | Apply app icon to main window                       |
| (optional) `CreateProcessA` + `WaitForSingleObject` | Spawn `P3HardwareSettings.exe`-equivalent if command line lacks the resolution-tuple arg |
| **`archive_open@0x4bc880()`**                | Build `sgl2d` archive container (gameplay textures, fonts)          |
| `sgl_get_rect_clipper@0x4bb520()` ×1 (loop=`<1`)     | Allocate render target into `g_clip_region@0x6dcd20[0]` (= `sgl_GetRectClipper`) |
| **`set_display_mode@0x4bccc0()`**                | Resize window + first render-target activation → "The resolution 800x600x16 couldn't…" |
| `(**(this->vtbl[0xb8]))()`          | CWinApp virtual setup (TBD which method)                            |
| `sgl_set_active_clipper@0x4bb780(…)`                   | First `sgl_SetActiveClipper`                                        |
| Font loader loop                    | Read `scripts/fonts.ini`, then iterate `g_fonts@0x6dcd28` with 168-byte stride loading every font into `&g_fonts@0x6dcd28[N]`. Reaches `0x6dd118` (16 fonts). |
| **`ui_screen_list_load_cursors@0x4b8940()`**                | "Error loading standard settings" — TBD content                     |
| `ui_game_screen_ctor@0x422fc0()`                    | Optional sub-init when `0x64f7b9()` returns non-zero            |
| `ini_set_caching@0x4bf110()`                    | Final init — returns 1 (success)                                    |

Return value: 1 on success, 0 on any gate failure (with an `app_fatal_error@0x4649f0(error_string)` message box). The whole function is wrapped in MSVC 6 SEH (`local_4 = state`/`0x64f253()` unwinder calls).

The **big surprise** here is `sgl_load@0x4bad00`: it isn't `DirectDrawCreate`,
it's a generic `LoadLibrary + GetProcAddress×180` resolver, and the
DLL it loads (`ddraw_dll.dll` per `gl.cfg`) is **Ascaron's custom
renderer DLL**, not Microsoft's `ddraw.dll`. The whole DirectDraw 7
surface management, mode switching, Flip, Blt, Lock/Unlock path lives
inside that DLL. See `docs/findings/sgl-renderer.md` for the SGL
function-pointer table layout and the per-frame render path through
the `FUN_004bbXXX` thunks.

## The frame limiter

```c
void frame_limiter@0x4bd180(void)                  // VA 0x004bd180
{
    g_frame_count@0x6dccec += 1;                   // frame counter
    DWORD now = timeGetTime();
    int elapsed = now - g_time_base@0x6dccfc;    // ms since base
    if ((uint)(elapsed - g_now_ms@0x6dccf0) < 0x14) {  // <20 ms ahead of schedule
        Sleep((g_now_ms@0x6dccf0 - elapsed) + 0x14);   // sleep to next 20-ms slot
        now = timeGetTime();
        elapsed = now - g_time_base@0x6dccfc;
    } else {
        Sleep(1);                                  // yield 1 ms anyway
    }
    int prev = g_now_ms@0x6dccf0;
    g_now_ms@0x6dccf0 = elapsed;
    g_frame_ms@0x6dccf4 = elapsed - prev;       // frame delta
    g_total_ms@0x6dccf8 += elapsed - prev;      // total ms accumulated
    return;
}
```

Engine targets **20 ms per frame = 50 FPS** (`0x14` ms is the threshold).
Note even the fast path calls `Sleep(1)` — the engine never busy-waits.

### Globals it touches

| VA            | type | role                                                       |
|---------------|------|------------------------------------------------------------|
| `0x006dccec`  | u32  | frame counter (bumped here AND in `end_of_frame@0x4b8ff0` — two ticks per main-loop iteration; see §"Open questions") |
| `0x006dccf0`  | u32  | last frame's "elapsed since base" snapshot                 |
| `0x006dccf4`  | u32  | delta of last frame (ms)                                   |
| `0x006dccf8`  | u32  | accumulated elapsed ms across all frames                   |
| `0x006dccfc`  | u32  | base ms (`timeGetTime()` value at engine init or unpause) |

### Other globals seen near the main loop

| VA            | type | role                                                       |
|---------------|------|------------------------------------------------------------|
| `0x006da846`  | u8   | shutdown flag — set to 1 when `WM_QUIT` (0x12) is received; main_loop_body returns -2 instead of -1 to exit |
| `0x006dcb94`  | u32  | windowed/fullscreen mode marker — gates several render paths |
| `0x006dcd04`  | u32  | "render-target index" — index into a 2-element array of CFrameWnd / view ptrs (`g_clip_region@0x6dcd20[i]`) |

## Main loop body shape (main_loop_body@0x4b8a40)

Annotated extract of the relevant section (full body is 1023 B):

```c
if (g_quit@0x6da846 == 0) {                          // not yet shutting down
    if (g_full_redraw@0x6dcb94 == 0)
        sgl_set_active_clipper@0x4bb780((&g_clip_region@0x6dcd20)[g_clip_index@0x6dcd04]);
    else
        sgl_set_active_clipper@0x4bb780(g_clip_region@0x6dcd20);

    sgl_set2d_clipping_mode@0x4bb760(uVar7);                          // pre-pump?

    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == 0x12 /*WM_QUIT*/) {
            g_quit@0x6da846 = 1;                     // start shutdown
            break;
        }
        if (in_ECX[0x229] == 0)                   // input-block gate
            DispatchMessageA(&msg);
    }

    frame_limiter@0x4bd180();                               // ← frame limiter
}
// … then render via vtable calls on the active scene object
```

`in_ECX[0x229]` (a byte flag in the main object's instance data) is an
**input-block gate** — when set, message dispatching is suppressed but
the frame limiter and render still run. Useful future hook target: pin
this to 1 during scripted scenarios so the user can't accidentally
interact with the running harness session.

## CMainFrame class layout — `in_ECX` in main_loop_body@0x4b8a40 / app_init_instance@0x463240

Surveyed 2026-05-25 by cross-walking field references in
`main_loop_body@0x4b8a40` (main loop), `ui_screen_list_load_cursors@0x4b8940` (scene-table init), and
`app_init_instance@0x463240` (InitInstance).  The "main object" `in_ECX` is the
engine's `CWinApp`-equivalent and also doubles as the `CFrameWnd`
holder (Patrician 3 collapses the MFC app + frame distinction).

| offset    | type                | role                                                                |
|-----------|---------------------|---------------------------------------------------------------------|
| `+0x00`   | `vtable *`          | CWinApp vtable.  Slot `+0xb8` is called inside InitInstance (CWinApp virtual setup, TBD which method); slot `+0x84/4 = 0x21` is `InitInstance`. |
| `+0x08`   | `node *`            | Head of a **dynamic view linked list** (each node has `[next, ?, view_ptr]`).  Walked per frame in main_loop_body@0x4b8a40 lines 109–115, 125–135.  See "View linked list" below. |
| `+0x0c`   | `document *`        | Pointer to a `CDocument`-equivalent.  `(*(this+0xc))[+8]` is the doc's own view-list head — its first view's vtable methods at `+0xf4` + `+0x12c` are called per frame (a separate dispatch from the +8 list). |
| `+0x10`   | `i32`               | Count of items in the `+8` list (0 = no dynamic views, skip render). |
| `+0x14`   | `i32 *`             | Refcount key array (resource-handle table, populated by texture_cache_load_group@0x4b3ea0). |
| `+0x18`   | `CScreenList`       | **Embedded `CScreenList` subobject** (vtable `0x00670ca4`, ctor `ui_screen_list_ctor@0x4b8740`).  Holds the two C2DAnimation scenes as an inline array starting at `+0x8` of itself.  Resolves the prior "scene 0 vs scene 1 identity" question — they're parallel `C2DAnimation` instances, not heterogeneous.  See "CScreenList / C2DAnimation" below.  Stomps the prior `+0x14`/`+0x18`/`+0x1c` "refcount table" interpretation. |
| `+0x20`   | `C2DAnimation` (0xd8 B) | **CScreenList scene[0]** — alias for `(*(this+0x18))[+8]`.  Vtable `0x006702f0`.  Slots called by the engine: `+0x08` (init), `+0xd4` (post-init setup), `+0xa0` (per-frame draw within clipped rect), `+0x9c` (cursor-position update), `+0xdc` (per-frame post-render), `+0xf4` (resize), `+0x12c` (window resize).  Default render target at startup (current scene index `+0x214` = 0). |
| `+0xf8`   | `C2DAnimation` (0xd8 B) | **CScreenList scene[1]** — alias for `(*(this+0x18))[+0xe0]`.  Same vtable as scene 0; engine constructs both via the `__ehvec_ctor`-shaped helper `0x639e9c(begin=&scenes, stride=0xd8, count=2, ctor=anim2d_ctor@0x4acdd0, dtor=anim2d_dtor@0x4ace40)`.  Render target only when current scene index is 1. |
| `+0x1c4`  | `byte[N]`           | Per-row state byte (read in ui_menu_draw_connect@0x43bbd0 dialog rendering as `[+0x1c4 + iVar4]`). |
| `+0x1cc`  | `byte[N]`           | Per-row state byte 2 (read as `[+0x1cc + iVar4]`).                 |
| `+0x1e8`  | `scene *[2]`        | **Scene pointer table** — populated by ui_screen_list_load_cursors@0x4b8940 to `[&scene0 (=this+0x20), &scene1 (=this+0xf8)]`.  Indexed by current scene index `+0x214`. |
| `+0x1f0`  | `i32[2][3]`         | Per-scene clip offsets (3 ints each: `x_offset, y_offset, ??`). Zero-initialised in ui_screen_list_load_cursors@0x4b8940. |
| `+0x204`  | `byte[N]`           | Per-row "enabled" flag (ui_menu_draw_connect@0x43bbd0 reads `[+0x204 + iVar4]`).    |
| `+0x208`  | `i32`               | Last mouse X (compared per frame against `g_mouse_x@0x6dab50` = current cursor X). |
| `+0x20c`  | `i32`               | Last mouse Y (compared against `g_mouse_y@0x6dab48`).                    |
| `+0x210`  | `i32`               | Last mouse button state.                                            |
| `+0x214`  | `i32`               | **Current scene index** — selects which `+0x1e8[i]` entry is "active."  `ui_screen_list_get_cursor@0x4b9540` is the getter (returns `0` on negative index = no scene); set by ui_screen_list_load_cursors@0x4b8940 to `0` at init.  Other writers transition between scenes (0x43ed40, ui_menu_tick_items@0x43d030, etc.). |
| `+0x228`  | `u8`                | **Render-enable flag** — gates the per-frame `SetZoomFactor + ClearBuffer + Begin3D` bracket and per-view `vtable[0x130]` (Render) call.  Set to 1 inside ui_screen_list_load_cursors@0x4b8940 after scene table is populated. |
| `+0x229`  | `u8`                | Input-block gate (above).                                           |
| `+0x308`  | `char[?]`           | Command-line buffer (filled by InitInstance argv parsing).         |

### View linked list (`+0x8`)

Each node is 3 pointers: `{ next, ?, view_ptr }`.  The list is doubly-
linked-circular (sentinel `g_std_map_nil@0x6dd564` is both first and last when
empty).  Per-frame walk in main_loop_body@0x4b8a40:

```c
puVar3 = *(undefined4 **)(in_ECX + 8);
while (puVar3 != 0) {
    next = *puVar3;
    view = (int *)puVar3[2];

    view->vtable[0x98 / 4 = 0x26](-1);     // "Update"
    if (in_ECX[0x228])                      // render gate
        view->vtable[0x130 / 4 = 0x4c](-1); // "Render"
    view->vtable[0xf8 / 4 = 0x3e]();        // post-render?

    puVar3 = next;
}
if (last_view != NULL) {
    last_view->vtable[0x134 / 4 = 0x4d](-1); // post-pass on last view
}
```

#### Live state on the title screen (2026-05-25, view_list_survey.py)

The `+0x8` list has **exactly one view** at frame 1 onward; the head
pointer is also the value of `+0xc` (the "doc pointer") — both fields
of CMainFrame point at the same heap-allocated 3-pointer container
that hosts both list-head storage AND the doc identity.  The
container's `view` slot (= `node[+0x8]` = `*(doc+0x8)`) points to a
**static .data view object at `0x006cc434`** (zero-initialised in
the PE image; populated by an init function at runtime).

The view's vtable is at `0x0066ccf8` and is **not C2DAnimation's**
(`0x006702f0`).  Method semantics decoded by static disasm:

| slot      | impl VA      | shape                                          |
|-----------|--------------|------------------------------------------------|
| `[0x26]` Update      | `0x004b57b0` | non-trivial; per-frame state tick |
| `[0x3d]` pre-render  | `0x004b6e80` | iterates `this[+0xc0]` count over `this[+0x94]` array |
| `[0x3e]` post-render | `0x004b7020` | same iteration shape as `[0x3d]` |
| `[0x4b]` resize      | `0x0042f4f0` | non-trivial; bit-twiddles a static byte at 0x6dcbdb |
| **`[0x4c]` Render**  | **`0x004b5a50`** | **`ret 4` — A NO-OP STUB** |
| `[0x4d]` last-pass   | `0x004b5a60` | trampolines to view vtable[0x4e] = `[+0x138]` |

The Render slot is a 3-byte stub.  **The view's per-frame contribution
to the visible frame is zero** — all actual title-screen pixels come
from the C2DAnimation pipeline (`scene_table[0]->vtable[0x27]` per
`anim2d_draw_frame@0x4ad680`).

#### Steady-state cache queries (200 frames, cache_key_a_trace.py)

To confirm: hooked `texture_cache_find@0x4b3dd0` (= the 263-caller find_by_key_a
variant, 121 of which target the texture cache singleton).  Over 200
title-screen frames:

| key_a   | hits | caller     | filename / role                                |
|---------|------|------------|------------------------------------------------|
| 16012   |  10  | `0x460d10` | `images/ScrollbalkenMitte.tga` (scrollbar middle) |
| 41101   |   4  | `0x43048a` | `missionen/fliegender_haendler.bmp` (one-shot) |
| 41100   |   3  | `0x43048a` | `missionen/aufstieg.bmp` (one-shot)            |
| 12, 14, 16014, 16030, 16031 | 1 each | `0x42edXX` | UI widget binding init at 0x42ecc0 |
| 40003..40015 | 1 each | `0x40e739` | Credits bitmaps (one-shot resource pre-bind)  |

Two observations:

1. The `+0x8` view's per-frame methods do **not** query the cache.
   Every cache lookup beyond the C2DAnimation BG+cursor pair traces
   to a different call site — either one-shot init code or the
   scrollbar renderer at `0x460d10`.
2. The 5 pre-loaded title-related assets (`Hauptbttn_komplett.tga`,
   `hmenu_colormap.bmp`, `p_hmenu01.bmp`, `Kugel_komplett.tga`,
   `edit_cursor.tga`) are looked up exactly once at startup
   (probably during MFC dialog/control init) and stashed in widget
   structs — not re-queried per frame.  So they're prepared for the
   main-menu transition but invisible on the actual title screen.

So the title-screen render driver is **entirely the embedded
C2DAnimation at +0x20 → vtable[0x27]**.  The `+0x8` view list does
"something else" (probably UI input tick) but contributes no pixels
to the title.  The full main-menu UI (buttons, globe, scrollbars)
will become visible only once we transition to the next scene state
— that path is still TBD.

### Doc view list (`(*this+0xc)+8`)

A second, simpler dispatch path runs only when `in_ECX[0x10] > 0`:

```c
view = *(int **)(*(int *)(in_ECX + 0xc) + 8);
view->vtable[0xf4 / 4 = 0x3d]();       // "Pre-render"?
view->vtable[300 / 4 = 0x4b]();        // "Resize"?
if (view != g_ui_game_screen@0x6cbb40 && this+0x10 > 0
    && *(int *)((*this+0xc)+8) == g_ui_game_screen@0x6cbb40) {
    g_ui_game_screen@0x6cbb40->vtable[0x3d]();
    g_ui_game_screen@0x6cbb40->vtable[0x4b]();
}
```

`g_ui_game_screen@0x6cbb40` is a **global default view** (set in InitInstance from
`ui_game_screen_ctor@0x422fc0()` when `0x64f7b9()` is non-zero, else 0).  Acts as a
fallback for the doc-list dispatch.

### End-of-body draw call (originally mislabeled "cursor draw")

```c
mouse_x = g_mouse_x@0x6dab50;
mouse_y = g_mouse_y@0x6dab48;
scene = scene_table[current_idx];
clip_off = scene_clip_offset[current_idx];   // first int of the 3-int triple

scene->vtable[0x9c / 4 = 0x27](
    -1, mouse_x - clip_off, mouse_y - clip_off, 0);   // PER-FRAME DRAW (anim2d_draw@0x4ad540)
scene->vtable[0xdc / 4 = 0x37]();                     // POST-DRAW APPLY (ui_view_post_draw@0x4b1ba0)
```

Previously labeled "cursor draw" based on the mouse-coord arguments
and the proximity to `ShowCursor(FALSE)`.  Reading `anim2d_draw@0x4ad540`
body confirms it's the **actual per-frame sprite-blit loop** for the
active scene — it reads the C2DAnimation's per-frame channel arrays
(`this[+0x98..+0xa4]`), runs the FPU timing math, and dispatches
`anim2d_draw_frame@0x4ad680` to call `sgl_DrawBitmapRect` per channel.

The 4 args `(-1, mouse_x - clip_off, mouse_y - clip_off, 0)` get
forwarded to `anim2d_draw_frame@0x4ad680`.  `-1` is most likely the "no constant-
color modulation" sentinel (matches `sgl_SetConstantColor(-1)` calls
inside anim2d_draw_frame@0x4ad680).  The `(mouse_x, mouse_y)` pair is the
`(dx, dy)` blit-offset — so the entire active scene is drawn with
the cursor as origin.  Two readings remain plausible:

- "Cursor draw" — the engine uses scenes for the mouse pointer
  itself, and the mouse coords ARE the sprite anchor; the title-
  screen has its OWN UI scene that uses different args, dispatched
  elsewhere.
- "Scene-relative cursor offset" — the active scene's coords are
  expressed relative to the cursor for HUD/cursor-following art.

Resolving needs Frida — hook `anim2d_draw@0x4ad540` and log the args + which
scene is being drawn, then move the mouse and see if it correlates.
Going with "per-frame draw" as the slot's documented role for now,
and "cursor offset" as the most likely arg-list meaning.

See "vtable[0x27] → anim2d_draw@0x4ad540 (per-frame DRAW) and anim2d_draw_frame@0x4ad680
(blit loop)" below for the full algorithm.

### Open scene-graph questions

Resolved 2026-05-25:

- **~~Where does `+0x20`'s vtable get written?~~** RESOLVED.  Construction
  goes through CScreenList's ctor (`ui_screen_list_ctor@0x4b8740`), which delegates to
  the MSVC array-ctor helper `0x639e9c(begin=&this[0x8], stride=0xd8,
  count=2, ctor=anim2d_ctor@0x4acdd0, dtor=anim2d_dtor@0x4ace40)`.  Found by live-tracing
  every C2DAnimation ctor call (`tools/analyze/c2danimation_ctor_trace.py`)
  and filtering for `this` in the CMainFrame instance range
  `[0x6da5f0..0x6dab00)`.  Static analysis missed it because there's no
  `lea ecx,[reg+0x20]; call <ctor>` site — the embedded scenes are
  reached via `lea ecx,[this+0x8]` from CScreenList's own frame, not
  from CMainFrame's.
- **~~Scene 0 vs scene 1 identity.~~** RESOLVED.  Both scenes are
  parallel `C2DAnimation` instances sharing the SAME vtable
  (`0x006702f0`).  They're not "world view" vs "UI overlay" — they're
  two animation buffers.  The render dispatch picks one via
  `+0x214` (current scene index, default 0).  The "title screen" is
  just `scene[0]` with no content loaded yet (post-`InitInstance`,
  pre-asset-load); the actual UI content gets driven into one of these
  via separate per-frame logic we haven't ported.
- **~~Where is the title-screen-specific view added to the `+0x8` list?~~**
  RESOLVED 2026-05-25.  The list has exactly one view, a static
  `.data` object at `0x006cc434` (vtable `0x0066ccf8`), present from
  frame 1.  CMainFrame's `+0x8` and `+0xc` both point at the same
  heap-allocated 3-pointer container (the "doc" and the "list head"
  collapse into one structure here).  The view's `vtable[0x4c]`
  (Render) is a literal `ret 4` no-op — it contributes zero pixels.
  See "View linked list" §"Live state on the title screen" below.

See "CScreenList / C2DAnimation" below for the structural details.

## CScreenList / C2DAnimation classes

Identified 2026-05-25 by combining a live Frida read of the embedded
scene vtable pointers (`tools/analyze/scene_vtable_survey.py`) with a
caller-trace of every C2DAnimation ctor call
(`tools/analyze/c2danimation_ctor_trace.py`).  The classes' own names
are stored verbatim at `0x006bbbc4` ("CScreenList") and `0x006bb3c8`
("C2DAnimation") and passed to their respective class-name
registration helpers at ctor time.

The CMainFrame is at static VA `0x006da5f0` (verified live via the
`survey` script's ECX read inside `main_loop_body@0x4b8a40`).  Its 800-odd
`mov ecx, 0x006da5f0` callsites confirm singleton-`theApp` semantics.

### Class hierarchy

```
CMainFrame (this = 0x006da5f0)            ← bigger MFC CWinApp/CFrameWnd holder
  +0x00  vtable -> 0x0066e500  (overrides slot 0x84 = InitInstance @ app_thread_init_instance@0x464980)
  +0x08  (dynamic view linked list head — see "View linked list")
  +0x0c  (CDocument-equivalent pointer)
  +0x10  i32  count for the +8 list
  +0x14  (refcount key array, populated by texture_cache_load_group@0x4b3ea0)
  +0x18  CScreenList                      ← embedded subobject
            +0x00  vtable -> 0x00670ca4
            +0x08  C2DAnimation[2]        ← embedded array of two scenes
                     [0] CMainFrame+0x20  vtable -> 0x006702f0
                     [1] CMainFrame+0xf8  vtable -> 0x006702f0
            +0x218 (CScreenList state — 4 dwords, all zero-init in ui_screen_list_ctor@0x4b8740)
  +0x1c4 (per-row state bytes — dialog rendering, see ui_menu_draw_connect@0x43bbd0)
  +0x1e8 C2DAnimation*[2]  scene pointer table (populated by ui_screen_list_load_cursors@0x4b8940)
  +0x1f0 i32[2][3]         per-scene clip offsets
  +0x208 last mouse X / Y / button (frame-cached input state)
  +0x214 i32  current scene index (default 0 = scene[0] active)
  +0x228 u8   render-enable flag (set by ui_screen_list_load_cursors@0x4b8940)
  +0x229 u8   input-block gate
  +0x308 char[?] command-line buffer
```

The "scene 0 / scene 1" we documented earlier ARE the two `C2DAnimation`
instances inside `CScreenList`; the offsets +0x20 / +0xf8 from CMainFrame
just reflect `CScreenList` being at `+0x18` and the array entries being
at `+0x08` and `+0xe0` inside CScreenList.  Stride is exactly 0xd8 bytes
(the C2DAnimation instance size).

### Construction path

`CScreenList` ctor at `ui_screen_list_ctor@0x4b8740`:

```c
void CScreenList::ctor(this) {
    CRuntimeClass_register("CScreenList");      // named_object_ctor@0x4b2bd0(s_CScreenList_006bbbd0)
    0x64e603(10);                            // SEH frame allocator (size 10?)
    // Construct embedded array of 2 C2DAnimation, each 0xd8 bytes:
    __ehvec_ctor(this+0x08, 0xd8, 2,
                 &C2DAnimation::ctor,            // anim2d_ctor@0x4acdd0 — also dtor for SEH unwind
                 &C2DAnimation::scalar_dtor);    // anim2d_dtor@0x4ace40 — full dtor
    *this = &CScreenList::vtable;                // 0x00670ca4
    this[0x86] = this[0x87] = this[0x88] = this[0x89] = 0;  // zero +0x218..+0x224
    ui_screen_list_reset@0x4b8880();                              // post-init (TBD)
}
```

`C2DAnimation` ctor at `anim2d_ctor@0x4acdd0` (the variant `__ehvec_ctor` uses):

```c
void C2DAnimation::ctor(this) {
    CRuntimeClass_register("C2DAnimation");      // ui_view_ctor_2@0x4b15f0(s_C2DAnimation_006bb3d8)
    motion2d_ctor@0x4c5d50();                               // base ctor (TBD what)
    *this = &C2DAnimation::vtable;               // 0x006702f0
    this[0x25] = 0;                              // +0x94 = frame_count = 0
    0x4acea0();                              // shared reset/clear (frees per-frame arrays)
}
```

`C2DAnimation` shared reset/clear at `0x4acea0` — touches the per-
frame arrays at `+0x98..+0xa4` (4 parallel arrays per frame) and resets
`+0x94`, `+0xd4`.  Implies the class wraps a 4-channel-per-frame
animation: think `(texture, mask, sprite, ?) × frame_count`.

#### Title-screen render spec — three instances draw the whole frame

Resolved 2026-05-25 by `tools/analyze/scene0_channel_dump.py`
(dumps each scene's `+0x94..+0xa4` end-to-end + tracks externally-
drawing instances and snapshots those too).  The visible title
screen is produced by exactly **three** C2DAnimation draws per
frame:

| instance VA      | key (a,b) | rect            | asset (from cache manifest) |
|------------------|-----------|-----------------|-----------------------------|
| scene[0] @ `0x006da610` (CMainFrame+0x20) | `(15000, 0)` | `(0, 0, 40, 40)`   | `images/feder0003.tga` (mouse cursor) |
| scene[1] @ `0x006da6e8` (CMainFrame+0xf8) | `(15001, 0)` | `(0, 0, 18, 12)`   | `images/edit_cursor.tga` (text cursor) |
| external @ `0x006cc5d0`                   | `(6, 0)`     | `(0, 0, 800, 600)` | `images/options/Hauptmenu.jpg` (BG) |

All three: `frame_count = 1`, `channel_count[0] = 1`, single
channel per frame — no animation, just static blits.  The blit
positions in scene-local coords are all `(0, 0)`; the per-frame
draw call `anim2d_draw@0x4ad540(this, dx, dy, …)` translates those by
`(mouse_x, mouse_y)` for the cursor scenes and `(0, 0)` for the
BG.

Earlier interpretation of "scene[0] draws BG + cursor" was wrong:
scene[0] is exclusively the cursor, scene[1] is exclusively the
text-cursor, and the BG is rendered by a **static-`.data`
external C2DAnimation at `0x006cc5d0`** (in the same `.data`
neighbourhood as the view-list object at `0x006cc434`).  The
external instance only fires its draw once per ~60 frames in our
sample — likely once on init then redrawn when invalidated;
needs further analysis to pin the cadence.

This is the **complete title-screen render spec** the drop-in
needs to match: three single-channel animations with the asset
keys + scene-local rects shown above.  See
`runs/scene0_channels.json` (gitignored, regen via the dump tool).

#### Live C2DAnimation population (2026-05-25)

`tools/analyze/c2danim_init_trace.py` (hooks vtable[0x08] =
`anim2d_load@0x4acf90` + the reset) and `c2danim_draw_trace.py` (hooks
vtable[0x27] = `anim2d_draw@0x4ad540`) together pin the population/draw
shape:

- **396 external C2DAnimation instances** get created in a single
  burst at +1050..+1057 ms post-spawn.  All come through
  `anim2d_load@0x4acf90`, called from a recurring helper at `0x4c6f4c` with
  `(ini_ctx_ptr, section_idx)` args.  Each instance ends with
  `frame_count=1` and a 4-pointer channel set (`+0x98..+0xa4`).
  These are NOT CMainFrame scenes — they're per-widget animations
  bound into MFC controls during the dialog/control init burst.
- **CMainFrame.scene[0] is the actively-drawn scene** (`vtable[0x27]`
  fires on it 59 of 60 frames; sole non-scene[0] caller was a single
  external draw from `0x42f304`).  Its channels are populated
  (frame_count=1, ch_key_a non-NULL) by the time frame 1 ticks —
  the populate happens between agent attach and main_loop's first
  iteration.
- **scene[0]/scene[1] DO populate via anim2d_load@0x4acf90** — the prior claim
  here ("scene[0]'s population path is NOT via anim2d_load@0x4acf90") was a
  trace-coverage artefact.  Resolved 2026-05-26 by
  `tools/analyze/scene0_writer_probe.py`, which adds three orthogonal
  probes (ui_screen_list_load_cursors@0x4b8940 onEnter/onLeave snapshot, raw unfiltered
  anim2d_load@0x4acf90 hook, and a 1 ms-poll on `scene[0]+0x98`).  Live
  results from a fresh spawn:

  ```
  +1   ms  anim2d_ctor@0x4acdd0(this=scene[0])  caller=0x639eda  (CRT _initterm)
  +1   ms  anim2d_ctor@0x4acdd0(this=scene[1])  caller=0x639eda
  +550 ms  ui_screen_list_load_cursors@0x4b8940 ENTRY:  scene[0] frame_count=0, ch_key_a=NULL
  +550 ms  anim2d_load@0x4acf90(this=scene[0])  caller=0x4b89b0  ← writer
  +550 ms  anim2d_load@0x4acf90(this=scene[1])  caller=0x4b89b0
  +552 ms  scene[0]+0x98 transitions 0 → 0x2ae9738
  +550 ms  ui_screen_list_load_cursors@0x4b8940 LEAVE:  scene[0] frame_count=1, ch_key_a=non-NULL
  ```

  The caller `0x4b89b0` is inside ui_screen_list_load_cursors@0x4b8940's per-scene loop —
  the static call site at `0x4b89ad` (`call dword [eax+8]` =
  `scene->vtable[2]`) advances esi by 0xc and edi by 0xd8 to walk
  scene[0] → scene[1].  vtable[2] is the **same** `anim2d_load@0x4acf90`
  used by the 396 external widgets; the previous trace
  (`c2danim_init_trace.py`) missed the two early fires probably
  because its agent attach raced ui_screen_list_load_cursors@0x4b8940 or its filter
  silently dropped them.  **The drop-in can therefore reuse the
  standard INI-loader path** for scene[0]/[1] if it ever wants
  engine-faithful scene state; nothing special about these two
  instances.

### C2DAnimation vtable map (vtable @ 0x006702f0)

Read live via `scene_vtable_survey.py`.  Slots called from
`main_loop_body@0x4b8a40` (main loop) or known per-frame:

| slot | byte off | VA          | role                                                           |
|------|----------|-------------|----------------------------------------------------------------|
|   0  | `+0x00`  | `0x004adc50` | scalar-deleting destructor (calls anim2d_dtor@0x4ace40 + conditional delete) |
|   1  | `+0x04`  | `0x004adc20` | vector-deleting destructor                                     |
|   2  | `+0x08`  | `0x004acf90` | **init** (called by ui_screen_list_load_cursors@0x4b8940) — INI loader for the 4-channel × frame_count arrays; parses `Count`, `TimerCount`, `Timers`, `TimerIDs`, plus per-frame `%d %d %d %d %d %d %d %d` (8 ints) |
|  0x10| `+0x40`  | (vt accessor)| **extent getter** (returns RECT-ish into out-arg; used by ui_view_add_clip@0x4b1980) |
|  0x11| `+0x44`  | (vt accessor)| ? (read by ui_view_invalidate@0x4b1b10)                                       |
|  0x12| `+0x48`  | (vt accessor)| ? (read by ui_view_invalidate@0x4b1b10)                                       |
|  0x18| `+0x60`  | (vt accessor)| **origin getter** (returns (x,y) into out-arg; used by ui_view_add_clip@0x4b1980 and anim2d_draw@0x4ad540) |
|  0x27| `+0x9c`  | `0x004ad540` | **per-frame DRAW method** (the real one) — was previously mislabeled "cursor-position update".  Gated by `this+0x98 != 0` (textures loaded), `frame_count > 0`, and `vtable[0x32](this)` predicate.  Runs the same FPU timing math as vtable[0x28] to compute new_frame, then calls `anim2d_draw_frame@0x4ad680(new_frame, color/state, dx, dy)` — the actual blit loop.  Called at end of `main_loop_body@0x4b8a40` main body, after vtable[0x28] for every active scene. |
|  0x28| `+0xa0`  | `0x004adc70` | **per-frame clip-push + tick** — advances animation clock, fires `vtable[0x35]` when frame index changes, then `ui_view_add_clip@0x4b1980` to push the scene's clip rect onto the active clipper via `sgl_AddClipRect_r`.  Does NOT touch pixels. |
|  0x32| `+0xc8`  | (vt predicate)| **is-renderable predicate** (gates anim2d_draw@0x4ad540 — early-exits the draw when this returns 0) |
|  0x35| `+0xd4`  | `0x004b1b10` | **animation-tick re-bake** — collects `vtable[0x11]`/`[0x12]`, packs into `(0, 0, val_11, val_12)`, dispatches `vtable[0x36]` |
|  0x36| `+0xd8`  | `0x004b1ad0` | **sub-rect propagator** — copies the 16-byte caller arg into `this+0x4c..+0x58` (the sub-rect read by ui_view_add_clip@0x4b1980), then if `this+0x5c` is a non-null child pointer, tail-calls `child->vtable[0x36](child, arg)` — pushes the rect DOWN the scene tree |
|  0x37| `+0xdc`  | `0x004b1ba0` | **per-frame post-draw** — 11-byte trampoline that calls `vtable[0x38](0)`.  Called at end of main body alongside vtable[0x27]. |
|  0x38| `+0xe0`  | (downstream)| **post-draw apply** (called from vtable[0x37])                  |
|  0x37| `+0xdc`  | `0x004b1ba0` | **cursor finish** (called per frame after CursorDraw)         |
|  0x3d| `+0xf4`  | `0x00621750` | "pre-render"? (called on doc-view list members, not normally on scenes) |
|  0x4b| `+0x12c` | `0x004aefc0` | "resize"? (called on doc-view list members)                    |

The vtable extends past slot 0x4c with what looks like data
(`0x4b000000`, `0xbf800000` = `-1.0f`) — likely the vtable is exactly
0x130 bytes (slots 0..0x4b) and the trailing bytes are either RTTI or
the next vtable.

### CScreenList vtable (vtable @ 0x00670ca4)

Mostly shares slot semantics with C2DAnimation (the two are clearly
siblings of a common base class, or CScreenList inherits the same
shape).  The actual slots differ — e.g. CScreenList::slot[0] is
`0x004b97c0`, not `0x004adc50`.  Surveying CScreenList's per-frame
methods is the next step if we want to understand the scene-table
dispatch in `ui_screen_list_load_cursors@0x4b8940`.

### vtable[0x28] internals — `anim2d_add_clip@0x4adc70` (per-frame draw orchestrator)

Read from r2 disasm (not in `all.c` — the cached export pre-dates the
Ghidra round-trip; re-run `ExportDecompiledC` to pick it up).  This
slot does NOT touch pixels itself; it advances the animation clock,
fires `vtable[0x35]` when the frame index changes, then dispatches
into `ui_view_add_clip@0x4b1980` (the actual draw).

Layout assumed for `this+0xa8` = embedded "timing/state" subobject
(seen in `motion2d_get@0x4c6000` / `motion2d_get_length@0x4c67c0` / `motion2d_is_running@0x4c67a0`):

```
+0x04  ptr/flag  non-zero ⇒ initialised
+0x08  int       total_ticks (returned by motion2d_get_length@0x4c67c0 — 1-instruction getter)
+0x10  int       state, -1 ⇒ "done"
+0x14  float     duration / threshold
+0x20  byte      mode flag (drives motion2d_get@0x4c6000 branch)
```

Algorithm (`__thiscall fastcall`, signature `(this, RECT* clip_rect)`,
`ret 4`):

```c
void C2DAnimation::vtable_0x28(C2DAnimation* this, RECT* clip_rect) {
    int new_frame;

    if (this->frame_count /* +0x94 */ <= 1) {
        new_frame = 0;                                          // shortcut path
    } else {
        int64_t ticks_lo_hi;                                    // local_8/local_c
        int     duration;                                       // local_10 (out)
        motion2d_get@0x4c6000(&this->timing /* +0xa8 */,
                     (int*)&ticks_lo_hi, &duration);            // advance clock
        int total = motion2d_get_length@0x4c67c0(&this->timing);                // = timing[+0x08]
        if (total == 0) total = 1;

        float scaled = (float)(int)ticks_lo_hi
                     * (float)this->frame_count
                     / (float)total;
        new_frame = (int)scaled;                                // 0x639c28 = MSVC __ftol

        if (motion2d_is_running@0x4c67a0(&this->timing)) {                      // predicate (mode flag set?)
            if ((float)duration > *(float*)0x0066bc84) {        // global threshold
                new_frame--;                                    // back off one frame
            }
        }
    }

    if (new_frame != this->current_frame /* +0xd4 */) {
        this->vtable[0x35](this);                               // ui_view_invalidate@0x4b1b10
    }
    ui_view_add_clip@0x4b1980(this, clip_rect);                              // actual draw
}
```

Notes:
- `0x639c28` is the standard MSVC `__ftol` helper (float → int
  truncation).  Body lives inside CRT helpers.
- `*(float*)0x0066bc84` is a `.rdata` const — not yet identified, but
  almost certainly a fractional "we're past 90 % of the frame" cutoff
  used to bias the new_frame value into the previous slot when very
  close to the boundary.
- `new_frame` is never written back to `this+0xd4`; the write happens
  inside `vtable[0x35]` (= `ui_view_invalidate@0x4b1b10`).  That function reloads
  `vtable[17]` / `vtable[18]` (accessors), zeros two slots, then
  dispatches `vtable[0x36]` with the 16-byte local.

### vtable[0x35] / `ui_view_invalidate@0x4b1b10` — animation tick re-bake

```c
void C2DAnimation::vtable_0x35(C2DAnimation* this) {
    int local[4] = {0, 0,
                    this->vtable[0x11](this),   // +0x44
                    this->vtable[0x12](this)};  // +0x48
    this->vtable[0x36](this, local);            // +0xd8
}
```

This is where the C2DAnimation rebakes its draw-time state when the
frame index changes — collecting "current state" from accessors and
handing them to the higher-up slot 0x36.  Not yet traced past this.

### `ui_view_add_clip@0x4b1980` — scene clip-rect push (NOT actual draw)

Computes the final clip RECT (scene origin + caller's clip rect,
optionally clamped by the scene's stored sub-rect at `+0x4c..+0x58`),
then dispatches via the global function pointer `g_imp_sgl_add_clip_rect_r@0x6daa8c`
through the 6-byte trampoline `sgl_add_clip_rect_r@0x4bb140` (`jmp dword [0x006daa8c]`).

**`g_imp_sgl_add_clip_rect_r@0x6daa8c` resolves to `sgl_AddClipRect_r`** — confirmed via
byte-search: the string `"sgl_AddClipRect_r"` lives at `0x006bc5bc`
directly after a binding-table entry at `0x006bc5b8` that holds
`0x006daa8c` (the destination slot).  This is the same
string→pointer-slot deferred-binding table the engine uses for the
whole sgl API surface (ddraw_Dll.dll loaded at startup, table walked,
`GetProcAddress` per entry).

So `ui_view_add_clip@0x4b1980` is **not the per-frame renderer** — it pushes the
scene's bounding rect onto the active clipper's clip stack.  The
existing `docs/findings/ddraw-dll.md` note that retail doesn't call
`sgl_AddClipRect_4i` per frame is consistent: retail uses the `_r`
(RECT*) variant, not the `_4i` (4 ints) variant.  Both probably
resolve to the same SGL implementation internally with thunked arg
shapes.

This means the **actual pixel-touching for a C2DAnimation frame
happens elsewhere** — not in the vtable[0x28] → ui_view_add_clip@0x4b1980 chain.
Candidate locations:
1. Inside `vtable[0x35]` / `ui_view_invalidate@0x4b1b10` (only fires when frame
   index changes; would mean blits are pulled forward to that tick).
2. Inside `vtable[0x36]` (downstream of `[0x35]`, takes the cached
   `vtable[0x11]/[0x12]` outputs).
3. Inside another per-frame slot on the active scene that we haven't
   yet observed being called from `main_loop_body@0x4b8a40` (the main loop
   dispatch we surveyed last session).

This rewrites the "drop-in seam" picture: hooking `[0x006daa8c]` only
intercepts clip-rect pushes, not draws.  We still need to find the
actual draw seam.

```c
void C2DAnimation::ui_view_add_clip@0x4b1980(C2DAnimation* this, RECT* clip_rect) {
    int   local_pos[2];       // filled by vtable[0x18](this, &local_pos)
    RECT  local_size_rect;    // filled by vtable[0x10](this, &local_size_rect)
    RECT  out;

    this->vtable[0x18](this, &local_pos);     // byte off 0x60 — returns origin
    this->vtable[0x10](this, &local_size_rect); // byte off 0x40 — returns extent

    if (this[+0x10] /* init_count */ < *(int*)0x00670f6c /* = 1 */) {
        // first call: full-extent clipping
        out = {clip_rect->left + local_pos[0],
               clip_rect->top  + local_pos[1],
               clip_rect->left + local_pos[0] + local_size_rect.right,
               clip_rect->top  + local_pos[1] + local_size_rect.bottom};
        this[+0x10]++;
    } else {
        out = scene_sub_rect /* this[+0x4c..+0x58] */;
        if (!IsRectEmpty(&out)) {
            // translate by scene origin + clip_rect origin
            out.left   += clip_rect->left + local_pos[0];
            out.top    += clip_rect->top  + local_pos[1];
            out.right  += clip_rect->left + local_pos[0] + 1;
            out.bottom += clip_rect->top  + local_pos[1] + 1;
        }
    }
    sgl_add_clip_rect_r@0x4bb140(&out);   // 6-byte trampoline: call dword [0x006daa8c]
}
```

`g_imp_sgl_add_clip_rect_r@0x6daa8c` is a writable function pointer in `.data`, zero in the
static image — filled in at runtime by whoever owns the render
backend (almost certainly during `SglScreen::Init` / surface
creation, since this is the seam by which sgl draws get dispatched).
That's the **drop-in seam** for our renderer: replace the pointer at
`0x006daa8c` and every `ui_view_add_clip@0x4b1980` call routes through us with a
final clipped RECT.

### vtable[0x27] → `anim2d_draw@0x4ad540` (per-frame DRAW) and `anim2d_draw_frame@0x4ad680` (blit loop)

This is the actual pixel-touching path.  Found by xref-trace from
"who reads `this+0x98..0xa4`?" — `anim2d_draw_frame@0x4ad680` does, with the
double-indexed pattern `*(int*)(*(int*)(this+0xa4) + frame_idx*4)`
that proves the arrays-of-arrays layout, and its single call site
is from inside `anim2d_draw@0x4ad540` at 0x004ad662.

`anim2d_draw@0x4ad540` (the vtable[0x27] entry point, 305 bytes) — guards:

```c
void C2DAnimation::vtable_0x27(C2DAnimation* this, int dx, int dy /*, …*/) {
    if (this->texture_handles_ptr /*+0x98*/ == 0) return;   // arrays not allocated
    if (this->frame_count /*+0x94*/ == 0) return;           // no frames
    if (!this->vtable[0x32](this)) return;                  // is-renderable predicate

    int origin[2];
    this->vtable[0x18](this, &origin);                      // scene origin

    /* … same FPU timing math as vtable[0x28] …
       compute new_frame from timing subobject at +0xa8 … */

    anim2d_draw_frame@0x4ad680(this, new_frame, color_or_state, dx + origin[0], dy + origin[1]);
}
```

`anim2d_draw_frame@0x4ad680` (522 bytes) — the inner blit loop, walks
`channel_count[frame_idx]` channels from the 4 parallel arrays:

```c
void anim2d_draw_frame@0x4ad680(C2DAnimation* this, int frame_idx, int color_state,
                  int dx, int dy) {
    if (this->frame_count == 0) return;

    int saved_dst   = sgl_SetRenderDest(color_state);           // sgl_set_render_dest@0x4bb9b0
    int saved_color = sgl_SetConstantColor(-1);                 // sgl_set_constant_color@0x4bb870
    int channel = 0;
    int byte_off = 0;
    while (channel < this->channel_count[frame_idx]) {
        int   handle;
        char  meta[16];
        int   ok = texture_cache_get_picture@0x4b3d50(
            this->key_a[frame_idx][channel],   // +0x98 — first key
            this->key_b[frame_idx][channel],   // +0x9c — second key
            &handle, &meta);                   // out: tex handle + UV meta

        int* rect = (int*)((char*)this->extents[frame_idx] /* +0xa0 */ + byte_off);
        if (handle == 0) {
            // Texture lookup MISSED — draw a debug-outline RECT in two
            // colors via 4 line draws (4× sgl_SetConstantColor +
            // draw_line@0x4bd680 line-draw).  Useful tell: if you see colored
            // outline rectangles on screen where art should be, the
            // texture name lookup is failing.
            int saved_clip = sgl_set_blend_mode@0x4bb7a0(1);
            int x1 = rect[0] + dx, y1 = rect[1] + dy;
            int x2 = rect[0] + dx + rect[2] - 1;
            int y2 = rect[1] + dy + rect[3] - 1;
            sgl_SetConstantColor(*0x006dcd0c);
            draw_line@0x4bd680(x1, y1, x1, y2);       // left edge
            sgl_SetConstantColor(*0x006dcd10);
            draw_line@0x4bd680(x2, y1, x2, y2);       // right edge
            sgl_SetConstantColor(*0x006dcd0c);
            draw_line@0x4bd680(x1, y1, x2, y1);       // top edge
            sgl_SetConstantColor(*0x006dcd10);
            draw_line@0x4bd680(x1, y2, x2, y2);       // bottom edge
            sgl_set_blend_mode@0x4bb7a0(saved_clip);
        } else {
            /* texture found — set source, blit RECT via DrawBitmapRect */
            sgl_SetRenderSource(handle);                       // sgl_set_render_source@0x4bb9c0
            sgl_DrawBitmapRect(meta[0], meta[1],               // sgl_draw_bitmap_rect@0x4bb330
                               rect[0] + dx, rect[1] + dy,
                               rect[2], rect[3]);
        }
        byte_off += 0x10;
        channel++;
    }
    this->current_frame /*+0xd4*/ = frame_idx;                  // commit
    sgl_SetConstantColor(saved_color);
    if (saved_dst) sgl_SetRenderDest(saved_dst);
    /* … saved-source restore on exit … */
}
```

SGL trampolines confirmed via binding-table byte-search:

| stub VA      | binding slot | string                |
|--------------|--------------|-----------------------|
| `0x004bb330` | `0x006daa28` | `sgl_DrawBitmapRect`  |
| `0x004bb870` | `0x006da8ec` | `sgl_SetConstantColor`|
| `0x004bb9b0` | `0x006da8ac` | `sgl_SetRenderDest`   |
| `0x004bb9c0` | `0x006da8a8` | `sgl_SetRenderSource` |
| `0x004bb140` | `0x006daa8c` | `sgl_AddClipRect_r`   |

### External BG C2DAnimation (`0x006cc5d0`) — dispatch chain

Resolved 2026-05-26 by `tools/analyze/bg_caller_trace.py` (a Frida
agent that hooks both `anim2d_draw@0x4ad540` filtered to `this == BG_VA` and
`fcn.0042f280` unconditionally).  Falsifies the earlier
"fires once per ~60 frames" hypothesis — the dispatcher fires every
frame; the *draw* is gated inside the dispatcher by an "is-renderable"
predicate so most frames it's a no-op.

The full upstream stack:

```
main_loop_body  (main_loop_body@0x4b8a40, retail's frame body)
  ├─ iterates view linked-list at [scene_iterator + 0x8]
  └─ per view: call view->vtable[0x26]    (offset 0x98)
      vtable[0x26] @ 0x4b57b0  =  JMP 0x4b18c0  (one-byte tail-call thunk)
        └─ call view->vtable[0x27]        (offset 0x9c)
            vtable[0x27] @ 0x42f280  (= the parent's draw method)
              ├─ if (view->vtable[0x32]() == 0) early-exit       ← is-renderable predicate
              ├─ if (sgl_is_rect_in_clipping_region@0x4bb7c0(rect) == 0) early-exit         ← AddClipRect_r-like check
              └─ call embedded_C2DAnimation->vtable[0x27]        ← the actual BG draw
                  = anim2d_draw@0x4ad540 with this == 0x006cc5d0
```

The class layout uncovered by the chain:

| address           | role                                            |
|-------------------|-------------------------------------------------|
| `0x006cc3f0`      | **outer class instance** (global, ctor at `0x00463180`) — vtable `0x66e3c0`                              |
| `0x006cc3f0 + 0x44 = 0x006cc434` | **inner view sub-object** (BG-parent) — vtable `0x66ccf8` |
| `0x006cc434 + 0x19c = 0x006cc5d0` | **C2DAnimation** (the BG itself), via `anim2d_ctor@0x4acdd0` ctor |

The inner view's class has vtable @ `0x66ccf8` (slot 0x27 =
`fcn.0042f280`).  This vtable shape (slot 0x26 = view-iterator wrapper,
slot 0x27 = parent-of-C2DAnimation draw, slot 0x32 = is-renderable)
suggests the inner sub-object is some "framed view" or "background
panel" base class — a UI-region wrapper that owns a single
C2DAnimation and decides per-frame whether to paint it.

Per-frame cadence in the 20-frame trace: **`fcn.0042f280` fires every
frame** (19/19), but the inner C2DAnimation's `anim2d_draw@0x4ad540` fires
only when both `vtable[0x32]` AND `sgl_is_rect_in_clipping_region@0x4bb7c0(rect)` return non-zero.
The 60-frame-spacing claim was an early sampling artifact — the
predicate's `0` result during early frames simply suppressed the draw,
not the dispatcher.

**For the drop-in**: this validates that the BG draw is **driven by
the standard per-frame view iteration**, exactly like
`scene[0]` / `scene[1]`.  The drop-in already emits the BG blit
every frame in main_loop_body; no special timer needed.  If we
later port the view-list machinery the parent class @ `0x006cc434` is
the model for "static BG panel" — global instance, embedded
C2DAnimation, vtable[0x32] gate.

### Resolved per-frame call chain for one C2DAnimation

Main loop body (`main_loop_body@0x4b8a40`) per active scene:

1. `active_scene->vtable[0x28](clip_rect)` →
   `anim2d_add_clip@0x4adc70`: advance clock, maybe `vtable[0x35]→[0x36]`
   re-bake, then `ui_view_add_clip@0x4b1980` → `sgl_AddClipRect_r(scene_rect)`.
   **No pixels.**
2. (later in body, "draw phase") `active_scene->vtable[0x27](dx, dy)` →
   `anim2d_draw@0x4ad540`: same timing math, then `anim2d_draw_frame@0x4ad680(frame_idx,
   color, dx, dy)` → `sgl_DrawBitmapRect` per channel.  **The
   actual draw.**
3. `active_scene->vtable[0x37]()` → `ui_view_post_draw@0x4b1ba0` →
   `vtable[0x38](0)` — post-draw apply.

`texture_cache_get_picture@0x4b3d50` is a 115-byte lookup whose `this` is the **texture cache
singleton at static VA `0x006da820`** — hardcoded as `mov ecx, 0x6da820`
at the anim2d_draw_frame@0x4ad680 call site (0x004ad712).  No pointer indirection,
no vtable, no field load: the cache lives at a known global address
and every caller bakes the literal into its prologue.

The cache class is reusable — `texture_cache_find@0x4b3dd0` (the simpler
`find_by_key_a → Entry*` variant) has **263 callers** total, of which
only 121 use `mov ecx, 0x6da820`.  The remaining 142 are sibling
caches at other VAs (not yet enumerated; probably font/sound/string
caches with the same shape).  `texture_cache_get_picture@0x4b3d50` itself, however, has
exactly **one caller** (anim2d_draw_frame@0x4ad680) — it's the only place that
needs the dual-key (key_a, key_b) → (handle, 16-byte meta) lookup.

#### Texture-cache class layout (instance at 0x006da820)

```
Cache @ 0x006da820:
  +0x04  entries[]    // Entry* per slot (primary buffer)
  +0x08  keys[]       // int per slot — the key_a values scanned linearly
  +0x0c  refcounts[]  // int per slot — Add/Release semantics
  +0x10  count        // primary count

  +0x14  secondary_a[]   // mirror layout for staging buffer
  +0x18  secondary_b[]
  +0x1c  secondary_count
  +0x20  flag (0xffffffff after clear)
```

Sizeof is at least 0x24.  The dual primary/secondary split is
unusual — it's likely "currently bound" vs "requested but not yet
loaded".  Not confirmed yet — see open questions.

#### Entry layout (polymorphic, has vtable)

```
Entry:
  +0x00  vtable          // texture_cache_clear@0x4b39e0 calls entry->vtable[0](1) on free
  +0x04  texture_ptr     // assigned to *out_handle by texture_cache_get_picture@0x4b3d50; null = miss
  +0x0c  meta_array[]    // base of 16-byte meta blocks (indexed by key_b)
  +0x14  sub_count       // bound for key_b
```

Live confirmation (`tools/analyze/tex_cache_dump.py`, frame 1 of a clean
launch): all 162 Entry instances share the same vtable `0x00670b28`
(so one concrete class), and the meta blocks are atlas src-rects:

```
Meta block (16 bytes):
  +0x00  src_x  (u32)   // top-left in texture
  +0x04  src_y  (u32)
  +0x08  width  (u32)
  +0x0c  height (u32)
```

Verified by inspecting an atlas entry (sub_count=22): meta[0]=(0,0,29,28),
meta[1]=(29,0,29,28), meta[2]=(58,0,29,28), meta[3]=(0,28,29,28) — a
3-column grid of 29×28 tiles, exactly the pattern asset atlases use.

This refines the earlier note about `sgl_DrawBitmapRect(meta[0], meta[1], …)`:
the call site really passes the meta's `src_x` and `src_y` (as dwords,
not bytes) into the SGL API along with the destination rect from
C2DAnimation's `extents[frame_idx][channel]` array.

#### Live state on a clean title-screen launch

`tools/analyze/tex_cache_dump.py` snapshots @ frames 1/60/600 (identical):

| field            | value |
|------------------|-------|
| primary.count    | **162** (all keys present at frame 1 — no lazy load) |
| primary.entries  | heap @ `0x0f21d170` (varies per launch) |
| primary.keys[0..15] | `[15000, 15001, 6, 7, 12, 14, 15, 16, 17, 18, 19, 22, 23, 24, 26, 27]` |
| primary.refs[0..15] | all `1` |
| secondary.count  | 7 |
| secondary.a      | `[15000, 1, 16000, 1234, 20000, 40000, 41000]` |
| secondary.b      | `[1, 2, 3, 1, 1, 1, 1]` |
| flag (+0x20)     | `0xffffffff` (matches clear-init) |

The 162-entry preload at startup is split into two phases (timeline
captured by `tools/analyze/cache_count_poll.py`):

```
+   3ms  InitInstance.enter        count=0
+ 599ms  ui_screen_list_load_cursors@0x4b8940.enter        count=0
+ 605ms  ui_screen_list_load_cursors@0x4b8940.leave        count=2     ← first 2 entries land here
+ 605ms  ini_set_caching@0x4bf110.leave        count=2
+ 605ms  InitInstance.leave        count=2
+ 663ms  COUNT_CHANGE              2  -> 28    ← post-InitInstance bursts begin
+ 668ms  COUNT_CHANGE              28 -> 105
+ 673ms  COUNT_CHANGE              105-> 120
+ 678ms  COUNT_CHANGE              120-> 139
+ 684ms  COUNT_CHANGE              139-> 162
+ 688ms  main_loop.first           count=162
```

Phase 1 (`ui_screen_list_load_cursors@0x4b8940`, "load standard settings"): adds 2 entries.
Likely the cursor + system sprites (keys 15000, 15001).

Phase 2: 160 entries land in five ~5ms bursts during the gap between
InitInstance.leave (605ms) and main_loop's first frame (688ms).  This
83ms window is **inside CWinApp::Run** — specifically the message-pump
dispatch that processes the WM_CREATE/WM_PAINT/WM_INITDIALOG cascade
for the main window before the idle handler turns over.

**Insert path resolved (2026-05-25):** the cache is fed indirectly via
`load_memory_texture@0x4bca00(filename, mode)` — the engine wrapper around
`sgl_LoadMemoryTexture`.  Each call loads a single texture (or atlas
.tga with embedded sub-frame meta) and returns a texture pointer; that
exact pointer surfaces verbatim as the Entry's `texture_ptr` field.
Confirmed by `tools/analyze/tex_load_trace.py`: of the 168
`load_memory_texture@0x4bca00` calls during the 83ms fill window, 162 return values
land 1:1 in cache entries; the remaining 6 are the font .aim files
(consumed by `sgl_MemoryFont_Create*` instead of the cache).

The Entry struct itself must still be allocated and wired up by some
code that holds the key and the meta layout — likely a thin allocator
in the layer between load_memory_texture@0x4bca00 and a separate Entry-builder that
parses an out-of-band manifest (the 5-burst timing suggests 5
manifest files).  Tracing that builder is no longer gating: with the
filename map in hand the drop-in can populate its own cache shape
however it likes.

**Entry-builder resolved (2026-05-26):** the primary-insert allocator
is `texture_cache_get_or_load@0x4b3c30` (formerly unrenamed in the decompile dump).  Found
by `tools/analyze/cache_entry_builder.py`: hooks `0x64f7b9`
(operator new) plus a 1 ms poll on the cache's `entries[]` array.
Cross-references every new entry pointer against recent
operator-new returns — 161 of 162 entries match `op_new(0x2c)` from
caller VA `0x004b3c73` (= inside texture_cache_get_or_load@0x4b3c30 at offset 0x43).

```c
// texture_cache_get_or_load@0x4b3c30  @ 0x004b3c30  (282 bytes) — texture-cache primary insert
// __thiscall: ECX = cache@0x006da820, arg_20h = key_a, arg_24h = extra
char insert_or_find(Cache *this, int key_a, ... extra) {
    int  count = this[+0x10];                  // primary count
    int *keys  = this[+0x08];                  // keys[]
    for (int i = 0; i < count; i++) {
        if (keys[i] == key_a) return refcount_bump_and_return(...);
    }
    Entry *e = (Entry *)op_new(0x2c);          // 44-byte Entry alloc
    Entry_ctor_4b2cc0(e);                      // sets e->vtable = 0x00670b28,
                                               // zeroes texture_ptr/sub_count/etc.
    bool ok = Entry_load_4b2de0(e, key_a, ...); // populates texture_ptr +
                                               // meta_array from arg
    if (!ok) { /* error path */ }
    insert_into_primary(this, e, key_a);       // appends to entries[]/keys[]
    return ok;
}
```

`Entry::ctor` (`texture_entry_ctor@0x4b2cc0`, 118 bytes) sets the well-known
`0x00670b28` vtable.  `Entry::load` (`texture_entry_load@0x4b2de0`) is the function
that calls `load_memory_texture@0x4bca00 → sgl_LoadMemoryTexture` and populates
`texture_ptr` (+0x04) + the 16-byte meta blocks at +0x0c.

The *outer* caller of texture_cache_get_or_load@0x4b3c30 is `texture_cache_load_group@0x4b3ea0` (839 bytes) — a
"find-or-insert" wrapper that:
1. Scans the SECONDARY buffer (+0x14/+0x18/+0x1c) first for the key.
2. On hit, increments refcount and returns.
3. On miss, falls through to call texture_cache_get_or_load@0x4b3c30 (primary insert).

So the prior "6 methods on the cache, none inserts into primary"
static-RE claim was wrong-ish: texture_cache_get_or_load@0x4b3c30 / texture_cache_load_group@0x4b3ea0 ARE
methods of the cache class (they take `this` in ECX, scan
`this[+0x08/+0x10/+0x14/...]`); they just weren't part of the
6-method survey because that survey enumerated a different
method-table.  Both are now mapped — the entire texture-cache
insert path is closed.

What we know that's load-bearing for the eventual port:
1. The cache fills with 162 entries during a ~83ms window via 5
   batched bursts (= 5 INI/manifest files).  Each entry's texture is
   loaded via `sgl_LoadMemoryTexture(filename, mode)`.
2. The active title screen only uses 2 cache entries at runtime
   (keys 15000 and 6).  The other 160 are pre-loaded for the rest of
   the UI (mehrspieler, options, credits, missions, frames_listen,
   sidemenu — see the full asset list).
3. Our drop-in `src/` doesn't need to mimic the engine's cache
   structure — we can populate our own texture map however we like,
   as long as the title-screen draw seam can resolve the same keys
   to compatible bitmaps.

#### Title-screen asset map (cache @ frame 1)

| key   | sub | filename                                  | role                |
|-------|-----|-------------------------------------------|---------------------|
| 6     | 1   | `images/options/Hauptmenu.jpg`            | 800×600 title BG    |
| 7     | 9   | `images/options/hauptbttn_komplett.tga`   | main-menu buttons atlas (9 frames) |
| 12    | 1   | `images/options/hmenu_colormap.bmp`       | colour-key map      |
| 14    | 8   | `images/options/p_hmenu01.bmp`            | menu sub-art (8)    |
| 15    | 22  | `images/options/Kugel_komplett.tga`       | globe/ball atlas (3×8 of 29×28 tiles — this is the atlas whose meta we already decoded) |
| 15000 | 1   | `images/feder0003.tga`                    | feather cursor (64×64) |
| 15001 | 1   | `images/edit_cursor.tga`                  | text-edit cursor    |

Lookup pattern at runtime (208 hits over the first ~600 frames):
exactly **two** unique (key_a, key_b) pairs flow through texture_cache_get_picture@0x4b3d50:
- `key_a=15000 key_b=0` → `images/feder0003.tga` (cursor)
- `key_a=6     key_b=0` → `images/options/Hauptmenu.jpg` (BG)

So the C2DAnimation path renders only background + cursor; the
buttons / globe / colormap are present in the cache but consumed
by a different draw path (likely the +0x8 view-list CButton widgets,
or the per-frame state machine that hasn't ticked yet on a fresh
title — needs verification).

Archive case-insensitivity: queries use `images/options/...`
(lowercase), but cpr entries are stored as `images\Options\...`
(capitalised) — confirmed against `p2arch0_eng.cpr`.  All listed
files resolve cleanly in the first archive; no fallback to
`p2arch1_eng.cpr`.  Full 162-entry manifest in
`runs/title_cache_manifest.json` (regenerate via
`tools/analyze/tex_load_trace.py`).

The secondary buffer is small and stable.  Shape `(a=keys, b=small_int)`
suggests it's a request list, but values like 1/2/3 in `b` don't match
the (key_a, key_b) lookup convention.  Open question.

#### Cache class methods (caller counts in parens — `mov ecx, 0x6da820` of 298 total)

| VA           | callers (this=tex) | role                                                  |
|--------------|--------------------|-------------------------------------------------------|
| `0x004b3d50` |   1                | `lookup(key_a, key_b, &handle, &meta16) → bool` — only used by anim2d_draw_frame@0x4ad680 |
| `0x004b3dd0` | 121                | `find_by_key_a(key_a) → Entry*` — generic; 263 total callers across all cache instances |
| `0x004b3ea0` |  24                | `add_to_secondary(...)` — writes +0x14/+0x18/+0x1c only; 25 total callers |
| `0x004b41f0` |   8                | INI batch-decref — reads `Count`/`Files`/`IDs` sections, calls `gfx_texture_cache_release@0x4b4550` per matched key |
| `0x004b39e0` |   3                | `clear()` — frees both buffers, calls `entry->vtable[0](1)` per entry |
| `0x004b39a0` |   1                | thin wrapper around `clear` (likely dtor) |

`gfx_texture_cache_release@0x4b4550` (1 caller, only from texture_cache_release_group@0x4b41f0) = `decref+remove`:
finds entry by key_a in primary, decrements `refcounts[idx]`, clamps
at 0, and if zero physically removes the slot from all three primary
arrays (alloc smaller buffers, memcpy with shift, free old, swap
pointers, write back new count).

#### What we know about the primary insert path

None of the 6 documented methods writes to the primary buffer in the
"add" direction.  Zero direct refs to `0x006da824` (entries ptr) or
`0x006da828` (keys ptr) exist anywhere in `.text` — every mutation
goes through `this` in ECX.  But the 6 known methods only:
- read primary (3dd0, 3d50)
- mutate secondary (3ea0)
- decref primary (41f0 → 4550, removes only)
- clear both (39e0, 39a0)

The texture loads themselves are now traced: every cache Entry's
`texture_ptr` is exactly the return value of `load_memory_texture@0x4bca00 →
sgl_LoadMemoryTexture(filename, mode)`, fired during the 83ms phase-2
window (see "Title-screen asset map" above).  What we still don't have
is the call site that allocates each Entry, sets its
key/texture_ptr/meta and wires it into the primary arrays.  Hypothesis
based on the 5-burst timing: an INI-parser somewhere reads a
manifest file (`Files=...; IDs=...; Counts=...`) and calls
load_memory_texture@0x4bca00 per file + Entry-builder per IDs/Counts row.  Finding
that builder is no longer gating — the drop-in can synthesize its
own Entry shape — so it's deferred to a curiosity-only follow-up.

### Why this matters for the port

For the title screen drop-in we now have a precise seam choice:

1. **Hook `[0x006daa28]` (`sgl_DrawBitmapRect`)** — intercept every
   per-channel blit.  Cheapest hook, but you only see post-resolved
   sprites (textures already loaded into the SGL texture cache).
2. **Hook `anim2d_draw_frame@0x4ad680`** — see every per-channel call with the
   `(name_a, name_b)` keys before texture lookup.  Tells us which
   art assets the active scene wants.
3. **Replace `vtable[0x27]` at the C2DAnimation vtable level** —
   our own draw method that reads the same per-frame arrays but
   blits via our own renderer.  Heaviest, cleanest for the eventual
   rewrite.

The "missing texture → debug outline rect" path (handle == 0 branch)
is a great validation tool: hook `texture_cache_get_picture@0x4b3d50` to log which key
pairs return 0, and we'll know exactly which asset names the game
expects vs has loaded.

### C2DAnimation init reads (`anim2d_load@0x4acf90`, 1230 bytes)

INI-parser-style loader.  Keys it pulls (string-table xrefs):

- `Count`        — number of frames; sizes the 4 parallel arrays at `this[0x26..0x29]` = `+0x98..+0xa4`
- `TimerCount`   — timer-track count (gated by 2nd init path at end of fn)
- `Timers`       — timer-track defaults INI section
- `TimerIDs`     — timer-track id INI section
- per-frame: a `printf` schema `%d %d %d %d %d %d %d %d` (8 ints per frame entry — matches the 4-channel × 2-coord-per-channel layout)

Per-frame the loader allocates 16-byte blocks (`_memset(..., 0, 0x10)`) and
parses 8 ints into them.  Confirms the "4 channels per frame, each
channel being a `(x,y)` or `(off,len)` pair" interpretation that
`0x4acea0` (reset) suggested.

Open: what the channels mean semantically (texture index vs UV vs
animated-offset, etc.) — answer is in `vtable[0x32]` / `vtable[0x36]`
and the cursor-update path `anim2d_draw@0x4ad540`, which iterate the arrays
with frame_count.

## Audio (Miles) init — sound_mgr_open_device@0x441e10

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
   `frame_limiter@0x4bd180` onEnter. Main-thread-gated so audio threads keep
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
   `g_frame_count@0x6dccec` makes a reliable "rendered another frame" event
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
  `app_init_instance@0x463240` at `0x00463240`. Located by grepping the decompile
  for `DirectDrawCreate` (zero hits, which itself was the clue),
  then for `"ddraw"` (two hits both inside `sgl_load_settings@0x4bc010`, the
  `gl.cfg` parser), then walking back to its single caller. See the
  new "InitInstance call chain" section above and
  `docs/findings/sgl-renderer.md` for the renderer story.

- **Dual frame-counter increment.** `g_frame_count@0x6dccec` ticks at TWO
  points per main loop iteration: at frame_limiter entry (mid-frame)
  AND at `end_of_frame` entry (post-present). So the absolute frame
  index is `g_frame_count@0x6dccec / 2` and the phase (mid=0, post=1) is
  `g_frame_count@0x6dccec % 2`. The existing `installFrameCounterHook` in the
  agent reads from frame_limiter, which means it observes the
  mid-frame phase. Not wrong, but for "back buffer is on screen
  *now*" semantics, hook `end_of_frame@0x4b8ff0` onLeave instead. Open
  question: is this *intentional* engine design (some subsystem
  treats the phase bit as a 2-buffer index?) or is it a duplicate-
  increment bug? Won't matter for our drop-in since we'll just
  preserve the behaviour.

- **What does `in_ECX` point at in `main_loop_body@0x4b8a40`?** Some main game
  state class. Field `0x229` is the input-block gate; finding all
  the other accessed offsets would map the class layout. (Probably
  the same `this` that `CYourApp::InitInstance` runs against — a
  `CFrameWnd` subclass, judging from the vtable slots called.)

- **`g_clip_region@0x6dcd20` is a 2-element array** of pointers used in the
  render-target selection. SGL renderer findings make this clearer:
  `sgl_get_rect_clipper@0x4bb520` (= `sgl_GetRectClipper`) is called once in the
  setup loop and the result goes into slot 0. In windowed mode
  `g_clip_index@0x6dcd04` always wraps to 0, so only slot 0 is ever used.
  Fullscreen behavior TBD; possibly a double-buffer scheme.
