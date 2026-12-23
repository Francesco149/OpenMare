# The main menu (title screen)

`Patrician3.exe`: how the title screen draws, hit-tests, fades and dispatches, and the view classes under it. From the
disassembly, with the draw geometry checked against retail in-process. Data files are in `p2arch0_eng.cpr` / `p2arch1_eng.cpr`.

The title screen is not a widget tree. It is one `ui_screen_t` with **no child views**: a background with the labels baked in,
a mask that says which label the mouse is on, and gold copies of the labels drawn over them.

## Objects

| object | address | what |
|---|---|---|
| title screen | `0x6cc434` (static), vtable `0x66ccf8` | `ui_title_ctor@0x42eab0`, load `ui_title_load@0x42ecc0` |
| screen list | `0x6da5f0` | the active screens and the two cursors (`ui_screen_list_t`) |
| mouse cursor | `0x6da610` (list +0x20) | `anim2d_t`, key 15000, `images\feder0003.tga` 40x40; its drop shadow is in the alpha channel |
| text cursor | `0x6da6e8` (list +0xf8) | `anim2d_t`, key 15001, 18x12 |
| background | `0x6cc5d0` (title +0x19c) | `anim2d_t`, key 6, `images\Options\Hauptmenu.jpg` 800x600: labels, logo and ornaments baked in |

Title fields (beyond `ui_screen_t` in `kb/types.h`):

| off | what |
|---|---|
| `+0x278` | picture-table entry 14: source rectangles of the gold atlas |
| `+0x27c` | pixels of the hit-test mask; row stride = view width `+0x2c` (800) |
| `+0x284` | item to reopen on the next frame, -1 = none |
| `+0x28c` | item under the mouse (255 = none) |
| `+0x290` | pressed item |
| `+0x294` | `uint32_t fade_end[8]`: per item, the time its fade-out ends |
| `+0x2b4` | activate latch |
| `+0x2b5` | a press is in progress |

## Drawing: `ui_title_draw@0x42f280`

In order:

1. the background (`+0x19c`, its `+0x9c` draw);
2. the version string `V1.1` at (780, 570), font slot 2 (`0x6dce78`), text mode 2 (right-aligned), white. It is the only text
   the screen draws;
3. the gold label of the item under the mouse, fully opaque;
4. every item whose `fade_end` is in the future, with alpha `(fade_end - g_now_ms) * 255 / 500`;
5. `ui_screen_draw@0x4b58c0` (children, none here).

So gold switches on at once and fades out linearly over **500 ms** after the mouse leaves. `ui_title_on_mouse` sets
`fade_end = now + 500` for the previous item on each move. `ui_title_on_frame` keeps the item band dirty while a fade runs.
Retail only redraws what is dirty (unless `force_redraw` is set in `gl.cfg`).

### Hit-test mask and gold atlas

- `images\Options\hmenu_colormap.bmp`, 800x600, palette indices 0..7 = items top to bottom, 255 = background. The labels are
  slanted and their rectangles overlap in y, so only the mask gives the right answer.
- `images\Options\p_hmenu01.bmp`, 251x624, magenta keyed: the eight gold labels stacked vertically.

| # | item | atlas source y | size | screen position (table at `0x6970d8`) |
|--:|---|--:|---|---|
| 0 | Tutorial | 0 | 157x55 | (235,185) |
| 1 | Campaign | 55 | 191x68 | (208,211) |
| 2 | Single Game | 123 | 246x88 | (180,239) |
| 3 | Multiplayer | 211 | 235x87 | (148,268) |
| 4 | Load Game | 298 | 238x94 | (115,300) |
| 5 | Options | 393 | 169x77 | (80,334) |
| 6 | Credits | 470 | 165x81 | (41,372) |
| 7 | Exit | 551 | 112x68 | (0,412) |

## Mouse: `ui_title_on_mouse@0x42f9b0` (vtable +0x18)

`(CPoint *pt, int mode)`; mode 1 = press, -2 = release, 2 = leave.

- Only the band `x < 427 && y > 186` is looked at; there `+0x28c = colormap[y * 800 + x]`. Outside it, 255.
- Press on an item (and no press in progress): click sound 8000, `+0x290 = item`, `+0x2b5 = 1`.
- Release on the same item: `+0x2b4 = 1`.

Hover is only re-evaluated on a `WM_MOUSEMOVE` that reaches the screen. Replayed moves may need bit 0x80 in `wParam`: that is
for GOG's `ddraw.dll` wrapper, the game never tests it (quirk #26).

## Click dispatch

```
app_main_window_on_mouse_move@0x4c0d30 / OnLButtonDown 0x4c0c20      (MFC message map, table around 0x671040)
  ui_screen_list_on_left_down@0x4b9320(0x6da5f0)                     active screen = last node of the screen list
    screen->vtable[+0x13c] = ui_screen_on_left_down@0x4b5d60         stores down_x/down_y, serves children,
      screen->vtable[+0x18] = ui_title_on_mouse@0x42f9b0             then calls the screen's own handler
```

`ui_screen_on_left_up@0x4b5fa0` (+0x140) does the same with mode -2.

### `ui_title_on_frame@0x42f4f0` (vtable +0x12c)

When the latch or `+0x284` is set it jumps on the item (table `0x42f960`). Each case pushes a sub-screen with
`ui_screen_list_push@0x4b90e0`, opens it, and runs its own message loop (vtable +0x120).

| item | sub-screen global | class / open call | second argument of push |
|--:|---|---|--:|
| 0 Tutorial | `0x6d9594` | `ui_tutorial_screen_open@0x4ab420` | 10 |
| 1 Campaign | `0x6cbb6c` | `ui_campaign_open@0x42fea0` | 11 |
| 2 Single Game | `0x6d1c7c` | `ui_new_game_ctor@0x496c90`, `ui_new_game_set_defaults@0x497ee0` | 3 |
| 3 Multiplayer | `0x6cbb94` | `ui_menu_ctor@0x436ad0`, `ui_menu_open_page@0x4381e0` | 5 |
| 4 Load Game | `0x6cbb7c` | load screen | 6 |
| 5 Options | `0x6cbdf0` | options screen | 2 |
| 6 Credits | `0x6cbaa4` | credits screen | 9 |
| 7 Exit | none | returns -5 | |

The second argument is a number from the table at `0x66e098`; the body of the push does not use it. A loop result of -2 brings
the title screen back. For items 0..4 any other result makes the title screen return -3 (items 0 and 1 also set `+0x284` to
reopen). Options and Credits always come back. With nothing pending the function returns -1 or -3 (byte `+0x280`).

All these controllers are built by `ui_title_load`, which also loads the menu music (`[Hauptmenu] Titel0`) and the sounds.
The `scripts\Stadtauswahl.ini` it reads belongs to the city-selection screen at `0x6d2f60`.

`ui_screen_list_push` calls the screen's invalidate, sets its force-draw flag, calls +0x15c, appends it to the list and drops
waiting mouse messages. `ui_screen_list_remove@0x4b9150` unlinks it.

## The network menu (`ui_menu_t`)

The Multiplayer screen (`ui_menu_on_frame@0x438680`, module `ui_menu_screens`) is a second menu with eight items, driven by
`ui_menu_tick_items@0x43d030`. It does not run on the title screen or in a game. It shows the normal/gold idea with real views:

| off | stride | what |
|---|---|---|
| `+0x1c4` | 1 | target page per item |
| `+0x204` | 1 | flags: `0x80` selected (one item), `0x02` activated |
| `+0x1c14` | 0xe8 | button A per item, the normal text |
| `+0x2354` | 0xe8 | button B per item, the highlighted text |
| `+0x214` | 4 | town number, 40 = none chosen |
| `+0x4cb0` | | selected item |

On a new selection (`0x43d141`..`0x43d1af`): hide new A, show new B, hide old B, show old A, then move the `0x80` bit.

## The view classes

`view_t`, `ui_screen_t` and `anim2d_t` are laid out in `kb/types.h`. Virtual slots (byte offsets):

| slot | method | slot | method |
|---|---|---|---|
| +0x2c | `ui_view_set_state@0x4023e0` | +0xd4 | `ui_view_invalidate@0x4b1b10` |
| +0x40 | get size | +0xd8 | `ui_view_invalidate_rect@0x4b1ad0` (up the parents) |
| +0x60 | get position | +0xdc | `ui_view_post_draw@0x4b1ba0` |
| +0x98 | draw at origin | +0xe0 | `ui_view_set_dirty_rect@0x4b1b50` |
| +0x9c | draw | +0xf4 | per-frame tick (`ui_screen_tick@0x4b6e80`) |
| +0xa0 | add dirty rectangle to the clip list (`ui_view_add_clip@0x4b1980`) | +0xf8 | `ui_screen_post_tick@0x4b7020` |
| +0xa4 / +0xa8 | `ui_view_press@0x4b2320` / `ui_view_release@0x4b2360` | +0x120 | `ui_screen_message_loop@0x4b70c0` |
| +0xc8 | `ui_view_is_visible@0x4b2200` | +0x12c | on frame |
| +0xcc | `ui_view_set_visible@0x4b21a0` | +0x134 / +0x138 | tooltip draw |

- **Repaint is dirty-rectangle based** (as in MFC): invalidate stores a rectangle in `view+0x4c` and passes it to the parent;
  the clip list then limits what the next frame draws.
- `ui_view_set_visible` sets `+0x48`; on a change it also invalidates, sets `force_draw` (`+0x0c`, quirk #28) and asks for a
  hover update. When hiding it releases the view, sends mouse-leave and drops focus.
- `ui_view_set_state` (0 disabled, 1 normal, 2 hover, 3 pressed) plays `state_sound[state]` when the old state was not hover
  (`ui_view_play_state_sound@0x4b1ea0`). `ui_viper_button_poll@0x4c78b0` uses `g_total_ms` for button auto-repeat.
- `ui_screen_draw_children@0x4b57c0` walks `children` (+0x94, count +0xc0, 16-byte entries `{view, dx, dy, dz}`), draws those
  that are visible or forced, and invalidates the one at `drag_child` (+0xd4, the view that follows the mouse) first.

## One frame: `main_loop_body@0x4b8a40`

1. Pump messages (`PeekMessageA` / `DispatchMessageA`; dropped when list `+0x229` is set), then the frame limiter.
2. Active screen: tick (+0xf4), then on-frame (+0x12c), whose value is the result. If it just exposed the game screen, that one
   is ticked too.
3. If the mouse moved: add the old and new cursor rectangles to the clip list.
4. For every screen in the list: draw children, draw at origin (+0x98), second pass (+0xf8); tooltip for the last one.
5. Draw the cursor, `end_of_frame@0x4b8ff0` (present).

## Screen-state anchors

There is no screen-id variable. The active screen is the last node of the list at `0x6da5f0`. Some globals that look like
state flags are not: `0x6c3b18` is a grain farm overlay setting, `0x6c7b20` is the input pointer of the save decompressor,
`0x6cba64` is the player list window (non-null once the in-game windows exist). `0x6cc6c0` is the title's `+0x28c`.
