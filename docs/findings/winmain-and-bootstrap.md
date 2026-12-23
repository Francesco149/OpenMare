# WinMain, bootstrap, main loop, screen list, texture cache

How `Patrician3.exe` starts and runs a frame, from its disassembly and the in-process host. Rendering calls: [`sgl-renderer.md`](sgl-renderer.md).

## The binaries

- `Patrician3.exe` (GOG): 2,961,408 bytes, i386, Windows GUI, ImageBase `0x00400000`, SizeOfImage `0x002F9000`, entry RVA `0x23C947`, linked
  2003-09-02 (timestamp `0x3F544D3C`), sections `.text .rdata .data .rsrc`, Rich header present (MSVC 6), no DRM or packer.
- MFC42 and the C / C++ runtimes are linked statically (the code from `0x630000` on). Imported DLLs: SHLWAPI, SchnellTransfer, mss32 (Miles),
  VTO, Archiver, KERNEL32, USER32, GDI32, comdlg32, WINSPOOL, ADVAPI32, SHELL32, COMCTL32, WINMM. The renderer `ddraw_Dll.dll` is loaded at run
  time; it draws through `ddraw.dll`, which in the GOG install is a wrapper ([`gog-ddraw-wrapper.md`](gog-ddraw-wrapper.md)).
- Third-party DLLs beside the game's: `mss32.dll`, `ijl11.dll` (Intel JPEG). The intros are Bink, played by `binkplay.exe`.
- Game data at the top of the install: `p2arch0_eng.cpr`, `p2arch1_eng.cpr` (the archives; "p2" is the engine of Patrician II), `strings.dat`,
  `sound.cp0`, `Musik/`, `Videos/`, `Maps/`, `save/`, `P2.cfg`, `gl.cfg`.

## Entry chain

| VA | function | role |
|---|---|---|
| `0x63c947` | CRT entry | calls WinMain |
| `0x64be10` | `WinMain` | trampoline to `AfxWinMain@0x655732` (the stock MFC one) |
| `0x464980` | `app_thread_init_instance` | InitInstance of the game thread: CD check, `app_init_instance`, `app_run`, `app_shutdown` |
| `0x463240` | `app_init_instance` | boots everything (below) |
| `0x463d20` | `app_run` | sound manager, then title screen and game in turn |
| `0x4b70c0` | `ui_screen_message_loop` | `do r = main_loop_body(&g_screen_list); while (r == -1);` also used for modal loops |
| `0x4b8a40` | `main_loop_body` | one frame |

## InitInstance call chain (`app_init_instance@0x463240`)

`thiscall` on the application object (`g_app@0x6cc3f0`). Any failed step shows `app_fatal_error@0x4649f0`.

1. Command line: `server`, `ip:a.b.c.d`, `name:`, `players:` (default 8), `password:`, `norescheck`, `nointro`, `lowintro`.
   `/norescheck` is always on in GOG's exe, which GOG patched in two places (`0x4634b7`, `ui_options_load@0x45ce70`); Steam's still tests for it
   ([`editions.md`](editions.md)).
2. Display options (`display_opts_*@0x402de0..0x402960`): load from the registry, test that some mode works ("run P2Setup.exe") and that the
   800x600 menu mode works.
3. `CreateDirectoryA` of the save and map folders, `timeBeginPeriod(1)`.
4. `sgl_load_settings` (`gl.cfg`, `game.ini`), then width 800, height 600, 16 bits and full screen are set in `g_display_settings@0x6dcb70`.
5. `sgl_boot_hardware`, `app_main_window_create@0x4c0a20` (hides the cursor), window icon.
6. Unless `nointro` (or a network start): run `binkplay.exe` on the three `intro*.bik` and wait.
   The same player later shows `sound.cp0`, a Bink film under another name, when the local player becomes Alderman (event 37,
   `ui_event_window_start@0x469af0`).
7. `archive_open@0x4bc880`, one rectangle clipper, `set_display_mode@0x4bccc0`.
8. Six fonts from `scripts\fonts.ini` into `g_fonts@0x6dcd28` (168 bytes each).
9. `ui_screen_list_load_cursors@0x4b8940` (cursor animations from the default ini, texture group 15000).
10. `srand(timeGetTime())`, construct the in-game screen (`ui_game_screen_ctor@0x422fc0`, `g_ui_game_screen@0x6cbb40`) and the options
    object (`g_game_options@0x6cc3e8`), sort two name lists, `ini_set_caching`.

The function is wrapped in MSVC 6 structured exception handling, as are most functions with local objects.

## The frame limiter

`frame_limiter@0x4bd180`:

```c
g_frame_count++;                                   // 0x6dccec
elapsed = timeGetTime() - g_time_base;             // 0x6dccfc
if (elapsed - g_now_ms < 20) { Sleep(g_now_ms - elapsed + 20); elapsed = timeGetTime() - g_time_base; }
else Sleep(1);                                     // never busy-waits
g_frame_ms = elapsed - g_now_ms;                   // 0x6dccf4
g_total_ms += g_frame_ms;                          // 0x6dccf8
g_now_ms = elapsed;                                // 0x6dccf0, the time of this frame
```

So the target is 20 ms per frame (50 per second). `end_of_frame` increments `g_frame_count` again: it moves by **2 per frame**. The exe's clock is
`timeGetTime` alone (no `GetTickCount` or `QueryPerformanceCounter`).

## The screen list (`g_screen_list@0x6da5f0`)

A static object of class `CScreenList` (vtable `0x670ca4`, constructor `ui_screen_list_ctor@0x4b8740`): the stack of screens, the mouse cursor and
the main-loop state (`ui_screen_list_t` in `kb/types.h`).

| offset | type | field |
|---|---|---|
| +0x04 | list | active screens, the last one is on top (head at +0x08, tail at +0x0c, count at +0x10) |
| +0x20 | `anim2d_t[2]` | the two cursor animations, 0xd8 bytes each: feather (id 15000), text cursor (15001) |
| +0x1e8 | ptr x 2 | the two cursor views |
| +0x1f0 | i32[2][3] | hot spot per cursor |
| +0x208 | i32[3] | where the cursor was drawn last |
| +0x214 | i32 | current cursor, negative = none |
| +0x228 | u8 | draw flag |
| +0x229 | u8 | take messages off the queue without dispatching them |

`g_mouse_x@0x6dab50`, `g_mouse_y@0x6dab48`, `g_quit@0x6da846`, `g_screen_w@0x6dab4c`, `g_screen_h@0x6dab44`.

## One frame (`main_loop_body@0x4b8a40`)

1. Select the clipper; clipping mode 2, or 1 when `g_full_redraw@0x6dcb94` is set.
2. `PeekMessageA` / `DispatchMessageA`; `WM_QUIT` sets `g_quit` and the loop returns -2. Then `frame_limiter`.
3. The **top** screen: vtable +0xf4 (tick), then +0x12c (on frame), whose result the function returns. The in-game screen is ticked too when it
   is on top after that call.
4. Dirty rectangles. With full redraw, the whole window. Else the cursor adds its rectangle (+0xa0), after invalidating and adding the old
   one if the mouse moved (+0xd4), and all screens add their children's (`ui_screen_draw_children@0x4b57c0`).
5. If the draw flag is set, the `ClearBuffer(2)` bracket ([`sgl-renderer.md`](sgl-renderer.md)).
6. Every screen, bottom to top: +0x98 (draw), +0x130 (3D render), +0xf8 (post tick). The last one also +0x134 (tooltip).
7. The cursor: +0x9c `(-1, mouse_x − hot_x, mouse_y − hot_y, 0)` (-1 = draw to the secondary surface), then +0xdc.
8. `end_of_frame@0x4b8ff0`.

## Leaving, and the main window's messages

- The message map of the main window is at `0x670fb0` (13 entries before and after `WM_MOUSEMOVE`): `WM_CLOSE` is an empty function (`0x4c0d20`), so closing the window does nothing.
- `WM_QUIT` is no way out either: `main_loop_body` returns -2, which ends one loop only. `app_run@0x463d20` then opens the title screen, whose loop ends at once, and starts a game without data: crash at `0x401166`
  (seen 2026-12-23). The way out is -5, the result of "Exit"; returned from every running loop it closes the game in order (`loader/display/window.c`).
- Button messages take their place from the last `WM_MOUSEMOVE` (`g_mouse_x/y`), not from their own lParam.
- Key and button states are in `0x6dcbc0` by virtual key; bit 1 is cleared only by the key-up message, so a key released in another program stays pressed.
- Both pointers use the first component of the hot spot for x **and** y (`0x4b8df6`).

## binkplay.exe (films)

`%s %s %s %s /b2 /k /r /c /z /i101 /x0 /y0 /w-1 /h-1 /e10000000 /u1 /d508` for the intros: 640x480 full screen (`/d508` = mode 8, true colour preferred; `/d408` high colour), `/i101` = no caption, always on top.
Without `/d` and with `/i2 /xX /yY /wW /hH` it plays in a window without a border at any place and size; `/u7` turns its own keys off. Size of a film: 32-bit numbers at +20 and +24 of the file.

## C2DAnimation (`anim2d_t`, vtable `0x6702f0`)

A view that plays frames of one or more pictures. The cursors are two of them; widgets and the title background are others.

| offset | field |
|---|---|
| +0x00 | base view (0x94 bytes) |
| +0x94 | frame count |
| +0x98 / +0x9c | per frame: an array of texture ids / picture numbers, one per layer |
| +0xa0 | per frame: an array of rectangles `x, y, w, h` (16 bytes per layer) |
| +0xa4 | per frame: the number of layers |
| +0xa8 | `motion2d_t`: the timing |
| +0xd4 | frame drawn last |

`kb/types.h` labels +0xa0 and +0xa4 differently; the above follows `anim2d_draw_frame`.

| slot | VA | role |
|---|---|---|
| +0x00 | `anim2d_delete@0x4adc50` | scalar deleting destructor |
| +0x08 | `anim2d_load@0x4acf90` | read the layout from an ini section: `Count`, `TimerCount`, `Timers`, `TimerIDs`, 8 integers per frame line |
| +0x9c | `anim2d_draw@0x4ad540` | draw |
| +0xa0 | `anim2d_add_clip@0x4adc70` | add the dirty rectangle to the clipper |
| +0xc8 | | is visible |
| +0xd4 | `ui_view_invalidate@0x4b1b10` | mark dirty (also passed down to a child view) |
| +0xdc | `ui_view_post_draw@0x4b1ba0` | after drawing |

`anim2d_draw` does nothing without loaded frames or when invisible. The frame is `time * frame_count / length` from the motion, one less while the
motion runs and its fraction is below 50.0. `anim2d_add_clip` computes the same number, invalidates if it differs from +0xd4, and calls
`ui_view_add_clip@0x4b1980`: the whole extent on the first call, the stored dirty rectangle (view +0x4c) afterwards, via `sgl_AddClipRect_r`.

`anim2d_draw_frame@0x4ad680(frame, dest, x, y, ..)` sets the destination and a white constant colour, and per layer looks up
`(id, picture)` in the texture cache and calls `sgl_DrawBitmapRect(src_x, src_y, x + rect.x, y + rect.y, rect.w, rect.h)`. **A missing texture is
drawn as an outline rectangle** in two colours (`0x6dcd0c`, `0x6dcd10`): coloured outlines on screen mean a failed lookup.

## Title-screen render

The title screen is a view with vtable `0x66ccf8` at `0x6cc434`. Its draw (`ui_title_draw@0x42f280`) draws an embedded `anim2d_t` at `0x6cc5d0` (texture
id 6, the 800x600 `Hauptmenu.jpg`), the version string at (780, 570) right-aligned, up to eight buttons that fade out by constant-colour alpha
over 500 ms, and then its child views. Its 3D render slot (+0x130) is empty.

## Texture cache (`g_texture_cache@0x6da820`)

Textures are addressed by `(id, picture)`. Ini files list, per id, the file, flags and picture rectangles, and per group id the textures of a
screen.

| offset | cache field (`texture_cache_t`) |
|---|---|
| +0x04 | entry pointers |
| +0x08 | id per entry |
| +0x0c | user count per entry |
| +0x10 | entry count |
| +0x14 / +0x18 / +0x1c | loaded group ids / users per group / group count |

| entry offset (`texture_entry_t`, 0x2c bytes, vtable `0x670b28`) | field |
|---|---|
| +0x04 | SGL texture (the pointer `sgl_LoadMemoryTexture` returned) |
| +0x0c | rectangles `x, y, w, h`, one per picture |
| +0x10 | ini file name |
| +0x14 | picture count |
| +0x18 / +0x1c | has colour key / the key |
| +0x20 | load flags |
| +0x28 | id |

| function | does |
|---|---|
| `texture_cache_load_group@0x4b3ea0` | loads a group's textures, or counts one more user of the group |
| `texture_cache_release_group@0x4b41f0` | one user less; at zero releases each texture |
| `texture_cache_get_or_load@0x4b3c30` | finds the id (and counts a user) or makes and loads an entry (`texture_entry_load@0x4b2de0`), appends with `texture_cache_add@0x4b3b00` |
| `texture_cache_find@0x4b3dd0` | entry of an id, or 0 |
| `texture_cache_get_picture@0x4b3d50` | texture and source rectangle of `(id, picture)` |
| `gfx_texture_cache_release@0x4b4550` | one user less; at zero deletes the entry and shrinks the arrays |
| `texture_cache_clear@0x4b39e0` | deletes everything |

Ids seen at the title screen (names in the archive are `images\Options\..`, matched without case):

| id | pictures | file |
|---|---|---|
| 6 | 1 | `images/options/Hauptmenu.jpg` |
| 7 | 9 | `images/options/hauptbttn_komplett.tga` |
| 12 | 1 | `images/options/hmenu_colormap.bmp` |
| 14 | 8 | `images/options/p_hmenu01.bmp` |
| 15 | 22 | `images/options/Kugel_komplett.tga` |
| 15000 | 1 | `images/feder0003.tga` (mouse cursor) |
| 15001 | 1 | `images/edit_cursor.tga` |

## Audio (Miles): `sound_mgr_open_device@0x441e10`

`AIL_set_redist_directory("./win32")`, `AIL_startup`, `AIL_set_preference(15, 0)`, `AIL_waveOutOpen` and `AIL_digital_configuration`; a device
reported as "Emulated" is reopened with preference 15 = 1. Then 20 sample handles and the filter list. The format comes from `0x697be4` (44100 Hz),
`0x697be8` (16 bits) and `0x697bec` (2 channels). The exe sets volume per stream and per sample, never the digital master volume. The manager is
`g_sound_mgr@0x6cbdb8`.

## Open

- Whether the double increment of `g_frame_count` is used as a phase bit anywhere.
