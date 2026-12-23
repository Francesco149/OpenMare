# What a player may look up, and how the game works it out

For `mods/overview`; each figure compared with the game's own window on a recorded save (7 offices, 9 ships, 24 towns), 2026-12-23.

## Who may see what
- **Entering a town.** A click on a town of the sea map enters it only with an own ship there (`ship.town`, status not 0x11) or an office (`ui_nav_map.c`, before `town_view_enter_town`). Inside, the market
  hall tells stock and prices to anybody. So: stock and prices of a town = an office or a ship in it.
- **"Information about .."** (`ui_town_info_tick@0x5b75c0`, `_draw@0x5b77f0`) opens for any town: kind, inhabitants, mayor and production. From the sea map the inhabitants are rounded down to hundreds, inside the town they are exact.
- Seen for Hamburg, without a ship or an office there. "Production (effective)" there = goods whose business has a productivity above 900 (`town +0x848 + 16 * kind`, kind = byte 0x672c88[good], 4..20).
- Own offices and ships: everything, from anywhere.

## Figures
| figure | window | rule |
|---|---|---|
| stock | office, trade window, market hall | units / 200 or / 2000, cut off; barrels where byte 0x672c14[good] is not 0; order 0x698538 |
| production, consumption a week | office, Stock of goods | `units * 7 * 0.005f` and `units * 0.035f` (loads a tenth), in single precision: 5.25 shows as 5.3 |
| storage used | trade window | (all 24 stocks + `other_goods`) / 200, rounded up; the room is `capacity` * 10 barrels. The warehouse page counts in loads and leaves out what does not fill a barrel |
| workers | office, Total | `office.staff` and `staff_max`: with the office's own people. `business.workers` is per building |
| manager's stage | office, Total | `skills[1] / 43` |
| average price | trade window | `avg_price * unit + 0.5`, cut off |
| buy, sell | market hall | `price_buy`, `price_sell` for one barrel or load |
| status of a ship | ship overview | `ui_ship_list_draw_own_rows@0x473b20` |
| travelling time | sea map | (`eta_tick` - midnight of today) / 256 |
| why a ship stays | - | the tests of `ship_can_sail@0x519ba0`: sailors under 5, 8, 10, 12 by type; `load > capacity`; no captain and hull under 20 %; `state_flags & 0x4000200` of the town (0x200 blockade, 0x4000000 taken for ice) |
| route | ship menu | `route_stop` valid = it has one; `flags` 1 runs, 2 interrupted by a repair, 0 stopped |

The game keeps no figure for a round trip. `ship.route_income` is the sum since the last route report and goes back to 0 in the middle
of the trade that reports it (`route_trade_at_stop@0x4d5200`: sales, report, purchases). Money before and after that function gives the profit of a stop.
