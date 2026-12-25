# What can be clicked: the children of the active screen

For `mod.ui.targets` (`loader/host/lua/targets.lua`), which the gamepad's D-pad and the snapping pointer live on. Rows inside windows: [ui-rows.md](ui-rows.md). Buildings, ships, towns: [map-targets.md](map-targets.md).

| | |
|---|---|
| who gets a click | the active screen, last node of `g_screen_list` (`+0xc` -> node `+8`), gives it to the topmost child under the mouse: `ui_screen_child_at@0x4b7240` walks `children` (`+0x94`, count `+0xc0`, records of 16 bytes: view, dx, dy, dz) from the back and takes the first that is enabled (slot `+0x38`) and whose `hit_test_point` (slot `+0x20`) says 1 |
| place of a child | the record's dx, dy **plus** the view's own x, y (`+0x14`, `+0x18`), size at `+0x2c`, `+0x30`. Buttons of the trade window have all of it in dx, dy and 0, 0 in the view, those of the side menus the other way round |
| buttons | nearly every button of the game is a child of its own, those of windows and menus too, 40 in the trade window. Three vtables (`0x6714c8`, `0x66e550`, `0x66ee20`), one class name function, by which they are told. The coin and the hourglass are `ui_anim_button_t`; so is the roll of the side menu, which takes no click |
| disabled | `is_enabled` is 0: the child is passed over, and the click goes to the window below it |
| covered | windows are children too, later ones above earlier ones. A button is a target only if `child_at` gives itself at its middle or at one of four other points |
| which window | the open parchment windows are a list, topmost at the tail `0x6cc3bc` (node: next, previous, view). A building opens two things at once: its window, which often has nothing but the X, and the menu in the panel (`0x6cbd90` = the side menu shown, its state at `+0x94`: 0 closed, 2 rolling up, 3 open, 4 rolling down for 0.35 s, without buttons until it is open; `0x6cbd8c` = the one that waits for it to be gone) |
| lists that scroll | the screen keeps the scroll bars the wheel may turn (`+0x144`, tail `+0x14c`): on `+0x360`, total `+0x364`, position `+0x36c`, shown `+0x370`, step `+0x374`, the rectangle in which the wheel is for it `+0x380` |
| the trade window's amount | `+0x520` = 0..3 for 1, 5, 50, Max; the keys 1 to 4 choose it |

**Placing the pointer** (`om_point` in `loader/display/window.c`) is `SetCursorPos` on the real pixel that shows the wanted one; the game hears of it by the `WM_MOUSEMOVE` that follows. Works under wine, on Windows, and on the Deck inside gamescope, where Steam's virtual mouse moves the same pointer.
