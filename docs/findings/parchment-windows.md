# Parchment windows: how the game opens, draws and closes its own windows

`Patrician3.exe`, from the disassembly, and proven by a window of ours that lives among them (`loader/host/window.c`, 2026-12-23).

## The class
`ui_parchment_t` (vtable 0x66e240) is a `view_t` without fields of its own and four more virtual methods: `+0x118` close, `+0x11c` may it close, `+0x120` show,
`+0x124` take its area out of the clip region. `ui_dialog_bg_t` (constructor 0x41c320) adds the torn paper of any size: `+0x94` with a shadow, `+0x98` / `+0x9c` tiles across and
down, `+0xa0` their numbers. A tile is `0x6cbb00` = 32 pixels. `ui_dialog_bg_set_size@0x41c5a0` picks the tiles with `rand()` (a new size on an old window goes to `0x41c420`, which leaves wrong tiles at the right if it grows wider; a changed shadow flag `+0x94` makes it choose all anew), `ui_dialog_bg_draw@0x41caa0` draws them. The ship overview, the
letters and the town information use it; the trade window and the buildings have a picture of fixed size with a wooden frame.

## Life
- **Open** (as `ui_ship_list_open@0x475e40`): `ui_parchment_close_all(0)`; place it in the middle of the town view, but not lower than half a tile below its top; add the view, then its buttons, to
  the active screen (`ui_screen_add_child@0x4b4e30`: later children lie on top); append it to the list `g_parchments` (`ui_parchment_show@0x462390`).
- **Close**: `ui_dialog_bg_close@0x41ccf0` takes it off the list and marks its area; the window removes its own children.
- Esc (`ui_game_screen_on_key_down`) and the right button (`ui_game_screen_on_right_up`) call `ui_parchment_close_top`. The mouse goes to the topmost child under it, so the town below gets none.
- `on_mouse(point, kind)`: kind -2 = the left button came up. A disabled button draws its text in the colour at `+0xc8`.
- Tooltip: `+0x100` constructs a CString; an empty one means none.
- At 800x600 the view is 516 wide: wider windows lie over the side panel.

## Parts that can be copied
| what | where |
|---|---|
| buttons with 32 (the X), 128 and 16 pixels | 0x6cc290, 0x6cc1a8, 0x6cbe08, copied by `ui_viper_button_copy@0x4c7a90` |
| scroll bar with rope and seals | `ui_scrollbar_p2_t`, its number `ScrollbarID` in section `ShipList0` of `scripts/parchment.ini`; `ui_scrollbar_p2_place@0x460ef0` also registers it for the wheel. `ui_screen_on_mouse_wheel@0x4b6a90(keys, delta)` gives a turn to the first bar whose rectangle has the pointer |
| pictures | entries at 0x6cc37c coin, 0x6cc380 barrel, 0x6cc384 bale, 0x6cc3a4 heart; `g_ui_ship_list` `+0xa8` anchor, `+0xac` sailing, `+0xb0` captain, `+0xc0` crew, `+0xc8` repair |
| ship overview | rows 20 apart, 18 high in 0x64fffaca; titles font 3 in black over 0xffefd7c0; headings font 0, rows font 1; under the mouse 0xff0020cc, selected 0xff003c8c |
