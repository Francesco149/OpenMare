# OpenMare — port ledger

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py`. Headline: [`STATUS.md`](STATUS.md). Per function:
> `port-ledger.json`; the recorded verdicts and their keys: `port-evidence.tsv`.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7131 | 2,267,746 | 100.0 % |
| emitted as C | 7056 | 2,105,024 | 92.8 % |
| held back: retail's code runs | 71 | 162,128 | 7.1 % |
| no syntax tree from the decompiler | 4 | 594 | 0.0 % |
| reached by the corpus (retail coverage) | 4428 | 1,875,926 | 82.7 % |
| compared with retail in shadow | 1360 | 115,958 | 5.1 % |
| … clean | 1349 | 113,893 | 5.0 % |
| … diverged | 11 | 2,065 | 0.1 % |
| reached in shadow, never compared | 205 | 32,778 | 1.4 % |
| clean under replace | 0 | 0 | 0.0 % |
| passes in the emulator (lockstep) | 3874 | 306,912 | 13.5 % |
| mismatches in the emulator | 44 | 9,209 | 0.4 % |
| unsupported by the emulator | 63 | 5,156 | 0.2 % |
| named in kb/ | 5759 | 2,048,312 | 90.3 % |
| with a doc line | 5759 | 2,048,312 | 90.3 % |
| `this` typed | 1905 | 782,350 | 34.5 % |

Coverage did not trap 848 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 1496, replace 0, emulator 3120.

No passing `corpus --check --port replace:all` batch is on record yet.

| other code (not in the numbers above) | functions | code bytes |
|---|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x630000) | 1605 | 175,189 |
| ddraw_Dll.dll (SGL renderer) | 2901 | 343,178 |
| Archiver.dll | 904 | 80,926 |
| AIM.dll | 455 | 87,385 |
| Vto.dll | 729 | 68,727 |

## By module (`kb/modules.tsv`)

Counts of functions; KB = code bytes / 1000.

| module | KB | fns | emitted | held | reached | compared | clean | diverged | replace | emu | named | doc | this |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ui_player_list | 6 | 54 | 54 | 0 | 45 | 32 | 32 | 0 | 0 | 42 | 51 | 51 | 35 |
| engine_options | 2 | 17 | 17 | 0 | 9 | 0 | 0 | 0 | 0 | 15 | 12 | 12 | 0 |
| ui_autotrade_window | 25 | 43 | 42 | 1 | 20 | 7 | 7 | 0 | 0 | 30 | 22 | 22 | 9 |
| ui_letter_settings | 5 | 16 | 15 | 1 | 13 | 3 | 3 | 0 | 0 | 9 | 14 | 14 | 0 |
| ui_goods_chart | 3 | 40 | 40 | 0 | 26 | 21 | 21 | 0 | 0 | 36 | 38 | 38 | 6 |
| ui_citizen_stats | 3 | 19 | 19 | 0 | 12 | 3 | 3 | 0 | 0 | 13 | 18 | 18 | 9 |
| ui_convoy_create | 7 | 23 | 23 | 0 | 16 | 3 | 3 | 0 | 0 | 10 | 16 | 16 | 9 |
| ui_credits | 5 | 32 | 32 | 0 | 12 | 4 | 4 | 0 | 0 | 24 | 13 | 13 | 7 |
| ui_crew_transfer | 6 | 16 | 16 | 0 | 12 | 2 | 2 | 0 | 0 | 8 | 13 | 13 | 7 |
| debug_window | 51 | 129 | 123 | 6 | 3 | 2 | 2 | 0 | 0 | 33 | 34 | 34 | 2 |
| ui_dialog_parchment | 10 | 35 | 35 | 0 | 26 | 11 | 11 | 0 | 0 | 24 | 34 | 34 | 12 |
| debug_dialogs | 10 | 59 | 59 | 0 | 6 | 4 | 4 | 0 | 0 | 51 | 18 | 18 | 2 |
| ui_text_box | 2 | 16 | 16 | 0 | 9 | 6 | 6 | 0 | 0 | 13 | 13 | 13 | 5 |
| ui_game_over | 7 | 30 | 30 | 0 | 15 | 6 | 6 | 0 | 0 | 21 | 25 | 25 | 11 |
| ui_game_screen | 46 | 63 | 62 | 1 | 45 | 7 | 7 | 0 | 0 | 17 | 51 | 51 | 10 |
| ui_multiplayer_lobby | 4 | 15 | 13 | 2 | 5 | 3 | 3 | 0 | 0 | 10 | 14 | 14 | 6 |
| ui_title_screen | 4 | 16 | 16 | 0 | 10 | 4 | 4 | 0 | 0 | 10 | 16 | 16 | 6 |
| ui_campaign_screen | 6 | 26 | 26 | 0 | 17 | 5 | 5 | 0 | 0 | 18 | 20 | 20 | 7 |
| ui_load_screen | 23 | 51 | 47 | 4 | 25 | 8 | 8 | 0 | 0 | 27 | 41 | 41 | 14 |
| ui_menu_screens | 42 | 79 | 76 | 3 | 11 | 3 | 3 | 0 | 0 | 20 | 33 | 33 | 9 |
| ui_menu_base | 4 | 41 | 41 | 0 | 29 | 17 | 17 | 0 | 0 | 32 | 41 | 41 | 10 |
| sound_manager | 11 | 44 | 44 | 0 | 34 | 10 | 10 | 0 | 0 | 20 | 38 | 38 | 0 |
| nav | 18 | 28 | 28 | 0 | 22 | 3 | 3 | 0 | 0 | 9 | 26 | 26 | 0 |
| ui_nav_map | 39 | 38 | 38 | 0 | 30 | 4 | 4 | 0 | 0 | 9 | 35 | 35 | 8 |
| ui_nav_map_info | 42 | 53 | 52 | 1 | 44 | 11 | 11 | 0 | 0 | 19 | 46 | 46 | 11 |
| ui_options_screen | 16 | 26 | 25 | 1 | 16 | 7 | 7 | 0 | 0 | 18 | 26 | 26 | 6 |
| ui_scrollbar_parchment | 10 | 58 | 58 | 0 | 44 | 19 | 19 | 0 | 0 | 31 | 53 | 53 | 12 |
| app_main | 8 | 37 | 36 | 1 | 21 | 6 | 6 | 0 | 0 | 23 | 29 | 29 | 0 |
| ui_event_window | 24 | 44 | 42 | 2 | 32 | 8 | 8 | 0 | 0 | 19 | 37 | 37 | 7 |
| building_animation | 5 | 27 | 27 | 0 | 24 | 15 | 15 | 0 | 0 | 19 | 24 | 24 | 0 |
| ui_sea_map | 13 | 53 | 53 | 0 | 40 | 13 | 13 | 0 | 0 | 25 | 46 | 46 | 11 |
| ui_autoroute_file | 12 | 27 | 27 | 0 | 16 | 4 | 4 | 0 | 0 | 10 | 20 | 20 | 8 |
| ui_ship_list | 25 | 56 | 56 | 0 | 33 | 4 | 4 | 0 | 0 | 21 | 39 | 39 | 9 |
| ui_side_menu_build | 15 | 25 | 25 | 0 | 21 | 4 | 4 | 0 | 0 | 13 | 24 | 24 | 12 |
| ui_side_menu_info | 44 | 28 | 28 | 0 | 21 | 4 | 4 | 0 | 0 | 12 | 26 | 26 | 12 |
| ui_side_menu_ship | 62 | 95 | 91 | 3 | 71 | 9 | 8 | 1 | 0 | 21 | 43 | 43 | 15 |
| ui_side_menu_statistics | 6 | 23 | 23 | 0 | 17 | 5 | 5 | 0 | 0 | 16 | 22 | 22 | 11 |
| ui_new_game_screen | 16 | 24 | 23 | 1 | 13 | 3 | 3 | 0 | 0 | 14 | 19 | 19 | 8 |
| ui_start_town_screen | 11 | 37 | 36 | 1 | 12 | 9 | 9 | 0 | 0 | 25 | 28 | 28 | 7 |
| ui_statistics_chart | 38 | 45 | 45 | 0 | 32 | 5 | 5 | 0 | 0 | 18 | 27 | 27 | 12 |
| ui_trade_window | 19 | 42 | 41 | 1 | 29 | 12 | 12 | 0 | 0 | 28 | 23 | 23 | 10 |
| ui_tutorial_screen | 8 | 29 | 28 | 1 | 18 | 6 | 6 | 0 | 0 | 21 | 26 | 26 | 13 |
| gfx_animation | 9 | 61 | 61 | 0 | 33 | 17 | 16 | 1 | 0 | 48 | 35 | 35 | 9 |
| ui_buttons_basic | 6 | 74 | 74 | 0 | 27 | 15 | 15 | 0 | 0 | 50 | 54 | 54 | 18 |
| ui_texture_button | 3 | 29 | 29 | 0 | 3 | 3 | 3 | 0 | 0 | 21 | 15 | 15 | 0 |
| ui_view | 5 | 89 | 89 | 0 | 51 | 34 | 34 | 0 | 0 | 65 | 76 | 76 | 34 |
| gfx_texture_cache | 7 | 53 | 53 | 0 | 22 | 13 | 13 | 0 | 0 | 38 | 31 | 31 | 0 |
| ui_screen | 16 | 101 | 101 | 0 | 53 | 20 | 19 | 1 | 0 | 69 | 80 | 80 | 26 |
| ui_screen_list | 4 | 49 | 49 | 0 | 28 | 14 | 14 | 0 | 0 | 34 | 37 | 37 | 0 |
| sgl_import | 7 | 228 | 228 | 0 | 65 | 57 | 57 | 0 | 0 | 194 | 195 | 195 | 5 |
| engine_boot | 8 | 93 | 91 | 2 | 42 | 33 | 33 | 0 | 0 | 81 | 75 | 75 | 8 |
| app_window | 13 | 81 | 81 | 0 | 35 | 9 | 8 | 1 | 0 | 49 | 53 | 53 | 0 |
| gfx_font | 12 | 57 | 55 | 2 | 10 | 8 | 8 | 0 | 0 | 39 | 36 | 36 | 3 |
| sound_effects | 2 | 18 | 18 | 0 | 9 | 6 | 6 | 0 | 0 | 18 | 14 | 14 | 0 |
| ui_status_bar | 8 | 70 | 70 | 0 | 29 | 17 | 17 | 0 | 0 | 51 | 54 | 54 | 6 |
| ui_viper_button | 5 | 31 | 31 | 0 | 24 | 10 | 10 | 0 | 0 | 17 | 29 | 29 | 0 |
| ui_viper_edit | 12 | 96 | 96 | 0 | 31 | 15 | 15 | 0 | 0 | 71 | 61 | 61 | 24 |
| ui_viper_list | 18 | 95 | 95 | 0 | 10 | 8 | 8 | 0 | 0 | 61 | 46 | 46 | 14 |
| ui_viper_slider | 11 | 64 | 63 | 1 | 22 | 11 | 11 | 0 | 0 | 49 | 44 | 44 | 14 |
| ui_viper_text | 5 | 44 | 44 | 0 | 27 | 21 | 21 | 0 | 0 | 39 | 30 | 30 | 9 |
| econ_businesses | 6 | 15 | 15 | 0 | 12 | 6 | 6 | 0 | 0 | 7 | 9 | 9 | 11 |
| trade_route | 6 | 18 | 18 | 0 | 12 | 3 | 3 | 0 | 0 | 6 | 14 | 14 | 13 |
| chronicle | 7 | 36 | 35 | 1 | 22 | 4 | 4 | 0 | 0 | 12 | 19 | 19 | 21 |
| sched | 13 | 45 | 45 | 0 | 37 | 8 | 8 | 0 | 0 | 17 | 36 | 36 | 35 |
| sched_events_town | 19 | 27 | 26 | 1 | 20 | 4 | 4 | 0 | 0 | 7 | 24 | 24 | 6 |
| sched_events_siege | 20 | 20 | 18 | 2 | 15 | 2 | 2 | 0 | 0 | 2 | 18 | 18 | 2 |
| sched_events_merchant | 34 | 32 | 27 | 4 | 29 | 0 | 0 | 0 | 0 | 1 | 31 | 31 | 6 |
| mission_script | 24 | 2 | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 1 | 1 | 0 |
| sched_chain | 3 | 44 | 44 | 0 | 28 | 10 | 10 | 0 | 0 | 29 | 15 | 15 | 22 |
| merchant | 22 | 83 | 83 | 0 | 71 | 10 | 10 | 0 | 0 | 46 | 73 | 73 | 64 |
| town_map | 18 | 41 | 41 | 0 | 36 | 1 | 1 | 0 | 0 | 4 | 9 | 9 | 0 |
| captain | 3 | 17 | 17 | 0 | 16 | 3 | 3 | 0 | 0 | 9 | 15 | 15 | 6 |
| office | 10 | 27 | 27 | 0 | 25 | 7 | 7 | 0 | 0 | 18 | 24 | 24 | 23 |
| convoy | 11 | 26 | 26 | 0 | 22 | 5 | 5 | 0 | 0 | 13 | 16 | 16 | 15 |
| ships | 42 | 77 | 77 | 0 | 64 | 11 | 11 | 0 | 0 | 27 | 59 | 59 | 62 |
| town_production | 11 | 39 | 39 | 0 | 39 | 3 | 3 | 0 | 0 | 6 | 30 | 30 | 24 |
| mission_file | 2 | 13 | 13 | 0 | 9 | 3 | 3 | 0 | 0 | 7 | 10 | 10 | 0 |
| names | 7 | 31 | 31 | 0 | 22 | 7 | 7 | 0 | 0 | 12 | 16 | 16 | 18 |
| pirate_nest | 11 | 34 | 34 | 0 | 27 | 0 | 0 | 0 | 0 | 4 | 22 | 22 | 0 |
| ship | 10 | 39 | 39 | 0 | 34 | 14 | 14 | 0 | 0 | 24 | 31 | 31 | 25 |
| ship_ai | 7 | 27 | 27 | 0 | 26 | 13 | 13 | 0 | 0 | 16 | 23 | 23 | 17 |
| letter_rec | 1 | 8 | 8 | 0 | 8 | 2 | 2 | 0 | 0 | 3 | 8 | 8 | 5 |
| town | 16 | 45 | 45 | 0 | 36 | 7 | 7 | 0 | 0 | 17 | 40 | 40 | 25 |
| town_buildings | 28 | 50 | 50 | 0 | 40 | 6 | 6 | 0 | 0 | 12 | 47 | 47 | 31 |
| town_tavern | 17 | 48 | 46 | 2 | 44 | 14 | 14 | 0 | 0 | 26 | 42 | 42 | 34 |
| town_shipyard | 7 | 21 | 21 | 0 | 18 | 4 | 4 | 0 | 0 | 8 | 19 | 19 | 17 |
| expedition | 9 | 17 | 17 | 0 | 14 | 1 | 1 | 0 | 0 | 5 | 16 | 16 | 0 |
| econ_price | 6 | 18 | 18 | 0 | 14 | 2 | 2 | 0 | 0 | 13 | 15 | 15 | 6 |
| game_world | 21 | 58 | 58 | 0 | 35 | 6 | 6 | 0 | 0 | 22 | 55 | 55 | 34 |
| merchant_known_towns | 4 | 30 | 30 | 0 | 24 | 4 | 4 | 0 | 0 | 19 | 28 | 28 | 0 |
| op_handlers | 58 | 185 | 185 | 0 | 92 | 5 | 5 | 0 | 0 | 43 | 132 | 132 | 1 |
| net_queue | 23 | 56 | 55 | 1 | 35 | 10 | 10 | 0 | 0 | 23 | 52 | 52 | 18 |
| save_game | 10 | 36 | 36 | 0 | 14 | 6 | 6 | 0 | 0 | 16 | 30 | 30 | 15 |
| archive_file | 8 | 43 | 43 | 0 | 34 | 17 | 17 | 0 | 0 | 27 | 36 | 36 | 7 |
| sprite_base | 13 | 97 | 96 | 1 | 75 | 36 | 36 | 0 | 0 | 66 | 81 | 81 | 24 |
| sprite_buildings_a | 24 | 267 | 265 | 0 | 178 | 83 | 81 | 2 | 0 | 194 | 228 | 228 | 65 |
| creature_base | 14 | 78 | 78 | 0 | 59 | 30 | 30 | 0 | 0 | 53 | 60 | 60 | 13 |
| creature_walker | 26 | 59 | 59 | 0 | 40 | 4 | 4 | 0 | 0 | 22 | 49 | 49 | 7 |
| creatures_a | 47 | 328 | 328 | 0 | 208 | 66 | 64 | 2 | 0 | 212 | 305 | 305 | 93 |
| creatures_j | 29 | 215 | 215 | 0 | 114 | 26 | 25 | 1 | 0 | 130 | 194 | 194 | 64 |
| creatures_s | 39 | 201 | 201 | 0 | 126 | 31 | 31 | 0 | 0 | 112 | 184 | 184 | 69 |
| sprite_buildings_b | 17 | 241 | 240 | 1 | 156 | 68 | 68 | 0 | 0 | 183 | 212 | 212 | 72 |
| gfx_frame_sets | 7 | 64 | 63 | 1 | 46 | 11 | 10 | 1 | 0 | 34 | 47 | 47 | 0 |
| ui_town_view | 42 | 78 | 74 | 4 | 60 | 9 | 9 | 0 | 0 | 22 | 74 | 74 | 10 |
| ui_town_view_draw | 43 | 90 | 89 | 1 | 68 | 11 | 11 | 0 | 0 | 17 | 81 | 81 | 5 |
| ui_town_map | 6 | 37 | 37 | 0 | 26 | 11 | 11 | 0 | 0 | 20 | 35 | 35 | 8 |
| water_ripple | 9 | 26 | 26 | 0 | 11 | 3 | 3 | 0 | 0 | 8 | 18 | 18 | 0 |
| ui_menus_a | 25 | 116 | 115 | 1 | 98 | 20 | 20 | 0 | 0 | 56 | 114 | 114 | 48 |
| ui_menus_b | 22 | 100 | 99 | 1 | 83 | 14 | 13 | 1 | 0 | 41 | 98 | 98 | 30 |
| ui_menus_c | 21 | 80 | 79 | 1 | 70 | 14 | 14 | 0 | 0 | 37 | 80 | 80 | 30 |
| ui_arsenal | 9 | 31 | 31 | 0 | 26 | 3 | 3 | 0 | 0 | 17 | 30 | 30 | 19 |
| ui_bank | 17 | 33 | 33 | 0 | 27 | 3 | 3 | 0 | 0 | 8 | 33 | 33 | 10 |
| ui_town_info | 6 | 24 | 24 | 0 | 19 | 4 | 4 | 0 | 0 | 17 | 24 | 24 | 15 |
| ui_expedition | 14 | 36 | 36 | 0 | 28 | 7 | 7 | 0 | 0 | 23 | 36 | 36 | 17 |
| ui_rival_office | 13 | 23 | 23 | 0 | 18 | 5 | 5 | 0 | 0 | 16 | 23 | 23 | 10 |
| ui_guild | 39 | 50 | 49 | 1 | 28 | 4 | 4 | 0 | 0 | 19 | 47 | 47 | 11 |
| ui_church | 16 | 41 | 40 | 1 | 27 | 7 | 7 | 0 | 0 | 24 | 39 | 39 | 17 |
| ui_tavern | 52 | 52 | 50 | 2 | 44 | 6 | 6 | 0 | 0 | 14 | 51 | 51 | 11 |
| ui_office | 23 | 37 | 36 | 1 | 25 | 5 | 5 | 0 | 0 | 15 | 33 | 33 | 10 |
| ui_market_hall | 7 | 32 | 32 | 0 | 21 | 4 | 4 | 0 | 0 | 17 | 32 | 32 | 15 |
| ui_town_hall | 41 | 32 | 28 | 4 | 28 | 1 | 1 | 0 | 0 | 11 | 30 | 30 | 10 |
| ui_loading_shed | 9 | 19 | 19 | 0 | 11 | 1 | 1 | 0 | 0 | 9 | 19 | 19 | 10 |
| ui_weapon_smith | 14 | 47 | 47 | 0 | 24 | 8 | 8 | 0 | 0 | 31 | 46 | 46 | 23 |
| ui_town_gate | 20 | 33 | 33 | 0 | 22 | 1 | 1 | 0 | 0 | 9 | 32 | 32 | 11 |
| ui_shipyard | 34 | 37 | 37 | 0 | 31 | 7 | 7 | 0 | 0 | 14 | 36 | 36 | 11 |
| battle | 29 | 28 | 28 | 0 | 20 | 2 | 2 | 0 | 0 | 7 | 27 | 27 | 4 |
| battle_sea | 22 | 17 | 17 | 0 | 14 | 0 | 0 | 0 | 0 | 3 | 17 | 17 | 3 |
| battle_rules | 27 | 18 | 17 | 1 | 16 | 1 | 1 | 0 | 0 | 3 | 18 | 18 | 5 |
| battle_orders | 17 | 47 | 47 | 0 | 34 | 13 | 13 | 0 | 0 | 22 | 45 | 45 | 26 |
| ship_view | 24 | 29 | 28 | 1 | 22 | 7 | 7 | 0 | 0 | 8 | 27 | 27 | 7 |
| battle_unit | 34 | 38 | 37 | 1 | 29 | 10 | 10 | 0 | 0 | 20 | 35 | 35 | 21 |
| battle_unit_move | 25 | 19 | 19 | 0 | 16 | 3 | 3 | 0 | 0 | 5 | 16 | 16 | 4 |
| siege | 31 | 28 | 27 | 1 | 25 | 0 | 0 | 0 | 0 | 6 | 26 | 26 | 14 |
| siege_paths | 5 | 3 | 3 | 0 | 3 | 0 | 0 | 0 | 0 | 0 | 3 | 3 | 2 |

## Diverged in shadow (11)

| va | function | module | class |
|---|---|---|---|
| 490c70 | sub_490C70 | ui_side_menu_ship | state |
| 4ad530 | anim2d_draw_at_origin | gfx_animation | crash |
| 4b6b80 | ui_screen_on_key_down | ui_screen | ret |
| 4be060 | ini_read_string | app_window | state |
| 5516c0 | sprite_overlay_set_append | sprite_buildings_a | state |
| 553f10 | sprite_farm_overlays_resize | sprite_buildings_a | state |
| 5629d0 | creature_templates_append | creatures_a | state |
| 56b980 | creature_ship_draw | creatures_a | crash |
| 5759b0 | creature_rain_draw | creatures_j | state |
| 585900 | sprite_overlays_step | gfx_frame_sets | ret |
| 5a6530 | ui_menu_tavern_on_opened | ui_menus_b | ret |

## Not emitted (75)

| va | function | module | why |
|---|---|---|---|
| 403720 | ui_autotrade_load | ui_autotrade_window | held back |
| 409510 | ui_letter_settings_close | ui_letter_settings | held back |
| 4127f0 | sub_4127F0 | debug_window | held back |
| 414210 | debug_wnd_page_ship_detail | debug_window | held back |
| 419280 | debug_wnd_page_reputation | debug_window | held back |
| 419630 | sub_419630 | debug_window | held back |
| 4198f0 | debug_wnd_page_rng_history | debug_window | held back |
| 419eb0 | debug_wnd_page_taxes | debug_window | held back |
| 42c770 | ui_game_screen_switch_music | ui_game_screen | held back |
| 42dec0 | ui_multiplayer_lobby_load | ui_multiplayer_lobby | held back |
| 42e1d0 | ui_multiplayer_lobby_draw | ui_multiplayer_lobby | held back |
| 431790 | ui_load_load | ui_load_screen | held back |
| 431cc0 | ui_load_open | ui_load_screen | held back |
| 4335b0 | ui_load_start_game | ui_load_screen | held back |
| 434d30 | ui_map_choice_load | ui_load_screen | held back |
| 43a2a0 | ui_menu_tick_page | ui_menu_screens | held back |
| 43f1a0 | sub_43F1A0 | ui_menu_screens | held back |
| 43f2b0 | sub_43F2B0 | ui_menu_screens | held back |
| 45b980 | jpt_45AFE4 | ui_nav_map_info | held back |
| 45ce70 | ui_options_load | ui_options_screen | held back |
| 463240 | app_init_instance | app_main | held back |
| 469700 | ui_event_window_flush_queue | ui_event_window | held back |
| 469af0 | ui_event_window_start | ui_event_window | held back |
| 488540 | ui_menu_ship_on_closed | ui_side_menu_ship | no tree |
| 488600 | ui_menu_ship_load | ui_side_menu_ship | held back |
| 489b80 | ui_menu_ship_layout | ui_side_menu_ship | held back |
| 492580 | ui_menu_ship_update_buttons | ui_side_menu_ship | held back |
| 497130 | ui_new_game_load | ui_new_game_screen | held back |
| 49c410 | ui_start_town_tick | ui_start_town_screen | held back |
| 4a6ce0 | ui_trade_window_load | ui_trade_window | held back |
| 4ac700 | ui_message_box_open | ui_tutorial_screen | held back |
| 4bd200 | sub_4BD200 | engine_boot | held back |
| 4bd230 | sub_4BD230 | engine_boot | held back |
| 4c1230 | gfx_font_load | gfx_font | held back |
| 4c2c60 | jpt_4C280B | gfx_font | held back |
| 4d02a0 | ui_viper_slider_draw | ui_viper_slider | held back |
| 4d7b10 | sub_4D7B10 | chronicle | held back |
| 4dbbd0 | sched_run_diet | sched_events_town | held back |
| 4e09d4 | sched_run_hanse_measure | sched_events_siege | held back |
| 4e23a4 | sched_run_feast | sched_events_siege | held back |
| 4e7c74 | sched_run_wedding | sched_events_merchant | held back |
| 4ea594 | sched_run_town_event | sched_events_merchant | held back |
| 4eafe4 | sched_run_alderman_mission | sched_events_merchant | held back |
| 4ec354 | sched_alderman_mission_success | sched_events_merchant | held back |
| 4ec5e0 | jpt_4EC47A | sched_events_merchant | no tree |
| 4ecf64 | mission_script_run | mission_script | held back |
| 527d40 | town_consume_goods | town_tavern | held back |
| 528e60 | town_mayor_election | town_tavern | held back |
| 548860 | event_window_open | net_queue | held back |
| 550ce0 | sprite_site_draw_silhouette | sprite_base | held back |
| 552d90 | sprite_building_draw_silhouette | sprite_buildings_a | no tree |
| 556680 | sprite_sawmill_draw_silhouette | sprite_buildings_a | no tree |
| 582a00 | sprite_town_gate_animate | sprite_buildings_b | held back |
| 585a90 | aim_shape_set | gfx_frame_sets | held back |
| 58ad30 | town_view_place_ships | ui_town_view | held back |
| 58b7f0 | town_view_tick | ui_town_view | held back |
| 58d030 | town_view_world_to_cell | ui_town_view | held back |
| 590350 | sub_590350 | ui_town_view | held back |
| 593670 | sub_593670 | ui_town_view_draw | held back |
| 5a003b | sub_5A003B | ui_menus_a | held back |
| 5a7e60 | ui_menu_warehouse_draw | ui_menus_b | held back |
| 5ae540 | ui_menu_dwelling_draw | ui_menus_c | held back |
| 5c1b00 | ui_guild_draw_auctions | ui_guild | held back |
| 5c9d90 | ui_church_set_page | ui_church | held back |
| 5cd540 | ui_tavern_tick | ui_tavern | held back |
| 5d21a0 | ui_tavern_draw_burglar_result | ui_tavern | held back |
| 5dbcd0 | ui_office_draw_move | ui_office | held back |
| 5e1a10 | ui_town_hall_draw_outrigger | ui_town_hall | held back |
| 5e29c0 | ui_town_hall_draw_town_info | ui_town_hall | held back |
| 5e39f0 | ui_town_hall_draw_hanse_info | ui_town_hall | held back |
| 5e4160 | ui_town_hall_draw_council | ui_town_hall | held back |
| 60d299 | battle_finish | battle_rules | held back |
| 617380 | ship_view_walk_path | ship_view | held back |
| 620ef0 | sub_620EF0 | battle_unit | held back |
| 629c60 | siege_start | siege | held back |
