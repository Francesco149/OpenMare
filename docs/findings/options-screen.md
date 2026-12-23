# The options screen

`ui_options_t`, one object for the main menu (Options) and for a running game (the gear, Esc). From the decompiled code, and used as described by the mod loader
(`loader/ui/`), which puts pages of its own into it; seen working in both editions (2026-12-23). The classes behind it: [main-menu.md](main-menu.md), "The view classes".

- Object: pointer at `0x6cbdf0`, vtable `0x66dce0`. Built and loaded once, before the main menu shows.
- **It is always 800x600.** Opened in a running game (`g_town_view@0x6e51ac` is not 0) it sets the display mode to 800x600x16 and goes back when it is left. So all its positions are
  those of an 800x600 screen, whatever the game's resolution.
- Its message loop is the common one (`ui_screen_message_loop@0x4b70c0`); a frame result of -1 stays, -3 leaves.

| function | what |
|---|---|
| `ui_options_load@0x45ce70` (ini, section) | reads P2.CFG `[OPTIONS]`, loads one button of each kind from the ini and copies the others from it, sets positions, adds all as children |
| `ui_options_change_resolution@0x45e3d0` | runs whenever the screen opens: display mode, shows Load / Save / Quit in a game, notes the values for Cancel (`+0x198..`), sets which buttons are grey |
| `ui_options_draw@0x45e920` | background, title, labels, values, then the children (`ui_screen_draw@0x4b58c0`) |
| `ui_options_on_frame@0x45f1d0` | Esc, music, then polls every button and slider |
| `ui_options_restore@0x460250`, `ui_options_apply_details@0x45df10` | Cancel and Esc; OK (writes P2.CFG) |

Esc is the key state `0x6dcbdb` (the array of 256 keys at `0x6dcbc0`, entry 0x1b). A screen that acts on it sets it to 0, else the next screen sees it too.

## Children

Offsets in the object; sizes: button 0xe8, text button 0xf4, slider 0x3b0, picture 0xd8.

| offset | n | what | position |
|---|--:|---|---|
| `+0x1d0` | 1 | background (picture 4 of the ini) | not a child, drawn first |
| `+0x2a8` | 20 | pairs of small buttons, auto-repeat: resolution, depth, details, speed, videos, tooltips, stereo, convoy ships, weather, autosave | x 510 and 718, from y 110, 4 (sometimes 8) below each other |
| `+0x14c8` / `+0x15bc` / `+0x16b0` | 1 each | Load, Save, Quit: only in a running game | left of Cancel, Quit above Load |
| `+0x17a4` / `+0x1898` | 1 each | OK, Cancel | (614,544), (453,544) |
| `+0x1990` | 3 | sliders music, sound, films (0..127) | x 526 |
| `+0x24a0` | 3 | the bar behind a slider | x 530 |
| `+0x2728` / `+0x29e0` | 3 each | the buttons at its two ends | |

- The first pair (`+0x2a8`, `+0x390`) is loaded as - and +, the fifth (`+0x9e8`, `+0xad0`) as arrows; the others are copies (`ui_viper_button_copy@0x4c7a90`,
  `ui_viper_button_b_copy@0x464f30`, `anim2d_copy@0x4ada30`). A copy works like the original, sounds included.
- Values: `+0x164` depth, `+0x168` resolution, `+0x16c` details, `+0x170..` music, sound, films, `+0x17c` speed, `+0x180..` videos, tooltips, stereo, convoy ships, weather, autosave.
- A child that is hidden (`ui_view_set_visible`, slot +0xcc) is neither drawn nor hit, and polling it says no. With all children hidden the frame function does nothing but the
  music and the network queue.

## Texts

Font table `g_fonts@0x6dcd28`, 0xa8 bytes each. White, no shadow except the title.

| text | font | place |
|---|---|---|
| title | 5 | right edge 757, y 11; shadow 2 pixels to the lower right in `0x90000000` (`draw_text_shadowed@0x40eb50`) |
| labels | 4 | right edge 494 (button - 16), centred on the height of the button |
| values | 2 | centred between the two buttons |
| tested by the loader as small print | 1 | |

Sliders: `ui_viper_slider_set_min@0x4d0b60`, `_set_max@0x4d0b50`, `_set_value@0x4d0bd0`, `_get_value@0x4d0e40`; while the knob is held, slot +0xc4 says 1.
