# Places that take a click without being a button

`Patrician3.exe`, from the disassembly; every line marked "seen" also in the running game with the rectangles drawn over the picture (`loader/tests/targets.py`, Steam's edition, 1024x640 and
800x600, 2026-12-25). The code that reports them: `loader/host/lua/rows.lua`, by the address of the class's vtable.

## How a click gets there
- Nearly everything is a child of the active screen and a button. The rest is a class with an `on_mouse` (+0x18) of its own, or a tick that asks `ui_screen_get_mouse@0x4b77f0` and
  `ui_table_hit_test@0x40aad0` for the row under the mouse.
- A child's place on the picture = the screen's own position + the offset in the list of children + the child's position. The screen begins at 0, 0 everywhere but in the lobby's list of traders.
- A list that scrolls holds a `ui_scroll_list`: +892 height of a row, +900 rows that fit, +924 rows there are, +932 the first one shown, +936 the end; its scroll bar begins at +8.
- Kinds of `on_mouse`: 1 press, 0 move, -2 left button up, -3 right button up, 2 leave.
- **A move after the release takes the click away** from the lists of campaigns and tutorials: `on_mouse` only notes kind and place, `on_frame` looks at them once a turn. Windows and wine send a
  WM_MOUSEMOVE after `ReleaseCapture`; the loader's window drops one that does not move (`loader/display/window.c`).

## The classes
Offsets are of the object. "click" = which kind acts.

| vtable, class | places | click | seen |
|---|---|---|---|
| 66ccf8 title | 8 words, by the map of 800x600 bytes at +0x27c; only x < 427, y > 186 | press and up | yes |
| 66ce60 campaign, 670018 tutorial | rectangle, height of a row, first and number in the screen (rows.lua `screen_list`); two clicks within half a second start | up | yes |
| 66d020 load and save | x +4576..+4584, y +4580 (save, +4536 not 0: +4596), row +4560, first +4292, number +4524, fit +4568 / +4572 | up | yes |
| 66d1d8 map choice | x +2692, +2700, y +2696, row +2680, first +2548, fit +2688; +2652 is the number **less one** | up | yes |
| 66cb90 lobby, traders of a saved game | x +572..+580, y +576, row +1540, first +1520, number +2040, fit +1548; a trader another place has taken does nothing (`ui_menu_is_trader_free@0x43f5e0`) | up | yes |
| 66d390 network menu, games found | page (+19624) 1; up to 12 rows, number `session_t.f_4` | up | **no**: needs a second computer |
| 66f0a8 news and letters | list of 20-byte entries at `sub_page`, ends with 0xffff; u16 +188 left, +192 right, +194 row, +200 fit, +206 first | up | yes |
| 66f358 ship menu, ships of a selection or convoy | table at +14460, number +172, first +15572 | up; Ctrl takes out | yes |
| 66f358, battle: the strip of the sails | 5 places over a strip of 4 parts; the chosen one +22569; `ui_menu_ship_set_sails@0x48d420`, operation 152 | press | yes |
| 66ecf8 ship overview | two tables, +2104 own ships and +2164 others; ids at +2292; not while being built, repaired or lost (status 12, 13, 14, 19). The name selects (Ctrl: more), the arrow button selects and goes there | up | yes |
| 66ebc8 list beside a window | u16 +164: 0 goods, 1 towns, 2 traders, 3 gold / goods / ships of an offer with an empty line between the parts, 4 saved routes; "none" at the end when +196 is set. A click beside a row closes it without a choice | up | 1, 3, 4 |
| 66ace0 create or join a convoy | values at +5420: -1 private, -2 public, else a convoy | up | private |
| 678e68 arsenal | 4 rows of 20 from y + 120; only for the Lord Mayor | up | yes |
| 6790c8 lender | pages 0 offers (70 each), 1 debts (a line each), 2 requests (50), 3 and 4 shares (48); nothing on page 5, granted loans. A debt can only be chosen where it was made, or with an office or a ship in that town; a share only if there is one | **press** | 0, 1, 2, 4 |
| 679458 expedition | known places, 8 pixels, s16 pairs from +212 on the screen, u8 +300 = known. The rest of the chart takes clicks too: an unknown coast | up | yes |
| 6796b8 traders in a town | rows of 16 from y + 100, but the lower limit counts 15 for each, so the last of many rows is only a few pixels high; only another player can be chosen | **press** | yes |
| 6797e8 guild, page 5 | up to 15 trading centres, 296 bytes each at +0x54c; the nearest within 15 pixels of the pointer shows its data: hovering is enough | move | yes |
| 679b78 tavern, page 7 | the burglar's list, 6 rows | up | yes |
| 67a050 town hall, page 4 | a vote: u8 +0x1908 = 1 election (4 rows), 2 and 4 a proposal (3 rows); y on the screen u16 +0x1904; only for who may vote (`sched_can_vote_diet`, `sched_can_vote_motion`) | up | election |
| 67a050 town hall, page 7 | Alderman's meetings: +0x1908 = 0, u8 +0x1966 events, 32 high | up | yes |
| 67a798 shipyard, pages 2 and 3 | 16 high from y + 112, 18 fit; the list of contracts shows all traders, only one's own can be chosen | up | yes |
| 671890, 66dbb8 text field | the whole field; 66dbb8 holds a number | press | yes |
| 671c48 slider | a click beside the knob moves it by one step only, the knob is dragged; value +856 between +848 and +852, middle of the knob float +884 | press | yes |
| 66e120 scroll bar | range +868, height of the track +872, position +876, page +880; its buttons (+148, +380) and the seal (+612) are children of the screen | drag; up beside the seal: a page | yes |
| 670430 anim button | coins and hourglass of the top bar are buttons; the roller of the side menu (0x6cbbc8) is one that nobody asks | up | yes |
| 66e950 scroll button | a button that can be dragged: the stops of a route. The seal of a scroll bar and the names in the route's list of goods are of this class too and do nothing on a click | up | yes |

## Without places of their own
- Only text, buttons and scroll bars: letters, chronicle, statistics (its legend and headings are drawn), town information, citizens, candidates in the town hall, auctions, market hall, church, office, barn,
  town gate, weapon smith, crew transfer, build menu, goods of the side panel, trade window (the row under the mouse only lights up), automatic trading.
- The whole screen is one place: credits, the end of a game, the "next player" card of a hot seat (it has an X too).
- Classes the game never makes, or only empty: `ui_viper_list`, `ui_viper_combo`, `ui_viper_switch`, `ui_sgl_scrollbar`, `ui_status_bar`.
- The ship overview has two enabled buttons without a picture, above and below its arrows (+3756 and +4004 of the window): they cover half rows while it scrolls and do nothing.

## Open
- Never seen with rows: the games found in the network, a vote on a proposal, "Buy shares", the lists of goods and of traders beside a window. They share the code of the ones seen.
