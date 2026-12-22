# OpenMare — port ledger

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py`. Headline: [`STATUS.md`](STATUS.md). Per function:
> `port-ledger.json`; the recorded verdicts and their keys: `port-evidence.tsv`.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7131 | 2,267,746 | 100.0 % |
| emitted as C | 7101 | 2,238,609 | 98.7 % |
| held back: retail's code runs | 26 | 28,543 | 1.3 % |
| no syntax tree from the decompiler | 4 | 594 | 0.0 % |
| reached by the corpus (retail coverage) | 4428 | 1,875,926 | 82.7 % |
| compared with retail in shadow | 2595 | 953,359 | 42.0 % |
| … clean | 2453 | 773,197 | 34.1 % |
| … diverged | 142 | 180,162 | 7.9 % |
| reached in shadow, never compared | 466 | 229,000 | 10.1 % |
| clean under replace | 0 | 0 | 0.0 % |
| passes in the emulator (lockstep) | 6469 | 1,510,153 | 66.6 % |
| mismatches in the emulator | 251 | 281,999 | 12.4 % |
| unsupported by the emulator | 244 | 203,237 | 9.0 % |
| named in kb/ | 5758 | 2,047,890 | 90.3 % |
| with a doc line | 5758 | 2,047,890 | 90.3 % |
| `this` typed | 1905 | 782,350 | 34.5 % |

Coverage did not trap 848 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 0, replace 0, emulator 137.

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
| ui_player_list | 6 | 54 | 54 | 0 | 45 | 41 | 40 | 1 | 0 | 53 | 51 | 51 | 35 |
| engine_options | 2 | 17 | 17 | 0 | 9 | 0 | 0 | 0 | 0 | 17 | 12 | 12 | 0 |
| ui_autotrade_window | 25 | 43 | 43 | 0 | 20 | 15 | 13 | 2 | 0 | 38 | 22 | 22 | 9 |
| ui_letter_settings | 5 | 16 | 16 | 0 | 13 | 4 | 3 | 1 | 0 | 15 | 14 | 14 | 0 |
| ui_goods_chart | 3 | 40 | 40 | 0 | 26 | 23 | 23 | 0 | 0 | 40 | 38 | 38 | 6 |
| ui_citizen_stats | 3 | 19 | 19 | 0 | 12 | 4 | 4 | 0 | 0 | 18 | 18 | 18 | 9 |
| ui_convoy_create | 7 | 23 | 23 | 0 | 16 | 4 | 4 | 0 | 0 | 22 | 16 | 16 | 9 |
| ui_credits | 5 | 32 | 32 | 0 | 12 | 4 | 4 | 0 | 0 | 30 | 13 | 13 | 7 |
| ui_crew_transfer | 6 | 16 | 16 | 0 | 12 | 3 | 3 | 0 | 0 | 15 | 13 | 13 | 7 |
| debug_window | 51 | 129 | 123 | 6 | 3 | 2 | 2 | 0 | 0 | 96 | 34 | 34 | 2 |
| ui_dialog_parchment | 10 | 35 | 35 | 0 | 26 | 18 | 18 | 0 | 0 | 33 | 34 | 34 | 12 |
| debug_dialogs | 10 | 59 | 59 | 0 | 6 | 5 | 5 | 0 | 0 | 59 | 18 | 18 | 2 |
| ui_text_box | 2 | 16 | 16 | 0 | 9 | 9 | 8 | 1 | 0 | 16 | 13 | 13 | 5 |
| ui_game_over | 7 | 30 | 30 | 0 | 15 | 6 | 6 | 0 | 0 | 28 | 25 | 25 | 11 |
| ui_game_screen | 46 | 63 | 63 | 0 | 45 | 34 | 26 | 8 | 0 | 50 | 51 | 51 | 10 |
| ui_multiplayer_lobby | 4 | 15 | 14 | 1 | 5 | 3 | 3 | 0 | 0 | 14 | 14 | 14 | 6 |
| ui_title_screen | 4 | 16 | 16 | 0 | 10 | 7 | 7 | 0 | 0 | 15 | 16 | 16 | 6 |
| ui_campaign_screen | 6 | 26 | 26 | 0 | 17 | 9 | 9 | 0 | 0 | 25 | 20 | 20 | 7 |
| ui_load_screen | 23 | 51 | 49 | 2 | 25 | 13 | 12 | 1 | 0 | 45 | 41 | 41 | 14 |
| ui_menu_screens | 42 | 79 | 78 | 1 | 11 | 3 | 3 | 0 | 0 | 70 | 33 | 33 | 9 |
| ui_menu_base | 4 | 41 | 41 | 0 | 29 | 24 | 23 | 1 | 0 | 41 | 41 | 41 | 10 |
| sound_manager | 11 | 44 | 44 | 0 | 34 | 24 | 24 | 0 | 0 | 44 | 38 | 38 | 0 |
| nav | 18 | 28 | 28 | 0 | 22 | 15 | 14 | 1 | 0 | 23 | 26 | 26 | 0 |
| ui_nav_map | 39 | 38 | 38 | 0 | 30 | 26 | 24 | 2 | 0 | 27 | 35 | 35 | 8 |
| ui_nav_map_info | 42 | 53 | 52 | 1 | 44 | 30 | 29 | 1 | 0 | 43 | 46 | 46 | 11 |
| ui_options_screen | 16 | 26 | 26 | 0 | 16 | 10 | 9 | 1 | 0 | 23 | 26 | 26 | 6 |
| ui_scrollbar_parchment | 10 | 58 | 58 | 0 | 44 | 33 | 31 | 2 | 0 | 57 | 53 | 53 | 12 |
| app_main | 8 | 37 | 37 | 0 | 21 | 10 | 9 | 1 | 0 | 33 | 29 | 29 | 0 |
| ui_event_window | 24 | 44 | 44 | 0 | 32 | 24 | 22 | 2 | 0 | 38 | 37 | 37 | 7 |
| building_animation | 5 | 27 | 27 | 0 | 24 | 22 | 21 | 1 | 0 | 27 | 24 | 24 | 0 |
| ui_sea_map | 13 | 53 | 53 | 0 | 40 | 34 | 31 | 3 | 0 | 50 | 46 | 46 | 11 |
| ui_autoroute_file | 12 | 27 | 27 | 0 | 16 | 13 | 11 | 2 | 0 | 25 | 20 | 20 | 8 |
| ui_ship_list | 25 | 56 | 56 | 0 | 33 | 15 | 14 | 1 | 0 | 52 | 39 | 39 | 9 |
| ui_side_menu_build | 15 | 25 | 25 | 0 | 21 | 7 | 5 | 2 | 0 | 20 | 24 | 24 | 12 |
| ui_side_menu_info | 44 | 28 | 28 | 0 | 21 | 14 | 11 | 3 | 0 | 24 | 26 | 26 | 12 |
| ui_side_menu_ship | 62 | 95 | 92 | 2 | 71 | 43 | 34 | 9 | 0 | 80 | 43 | 43 | 15 |
| ui_side_menu_statistics | 6 | 23 | 23 | 0 | 17 | 8 | 6 | 2 | 0 | 21 | 22 | 22 | 11 |
| ui_new_game_screen | 16 | 24 | 24 | 0 | 13 | 7 | 5 | 2 | 0 | 21 | 19 | 19 | 8 |
| ui_start_town_screen | 11 | 37 | 36 | 1 | 12 | 10 | 10 | 0 | 0 | 31 | 28 | 28 | 7 |
| ui_statistics_chart | 38 | 45 | 45 | 0 | 32 | 8 | 8 | 0 | 0 | 35 | 27 | 27 | 12 |
| ui_trade_window | 19 | 42 | 42 | 0 | 29 | 22 | 19 | 3 | 0 | 39 | 23 | 23 | 10 |
| ui_tutorial_screen | 8 | 29 | 28 | 1 | 18 | 6 | 6 | 0 | 0 | 26 | 26 | 26 | 13 |
| gfx_animation | 9 | 61 | 61 | 0 | 33 | 25 | 24 | 1 | 0 | 61 | 35 | 35 | 9 |
| ui_buttons_basic | 6 | 74 | 74 | 0 | 27 | 22 | 22 | 0 | 0 | 71 | 54 | 54 | 18 |
| ui_texture_button | 3 | 29 | 29 | 0 | 3 | 3 | 3 | 0 | 0 | 29 | 15 | 15 | 0 |
| ui_view | 5 | 89 | 89 | 0 | 51 | 48 | 48 | 0 | 0 | 86 | 76 | 76 | 34 |
| gfx_texture_cache | 7 | 53 | 53 | 0 | 22 | 17 | 17 | 0 | 0 | 52 | 31 | 31 | 0 |
| ui_screen | 16 | 101 | 101 | 0 | 53 | 42 | 39 | 3 | 0 | 97 | 80 | 80 | 26 |
| ui_screen_list | 4 | 49 | 49 | 0 | 28 | 17 | 17 | 0 | 0 | 48 | 37 | 37 | 0 |
| sgl_import | 7 | 228 | 228 | 0 | 65 | 57 | 57 | 0 | 0 | 202 | 195 | 195 | 5 |
| engine_boot | 8 | 93 | 91 | 2 | 42 | 36 | 36 | 0 | 0 | 90 | 75 | 75 | 8 |
| app_window | 13 | 81 | 81 | 0 | 35 | 19 | 16 | 3 | 0 | 75 | 53 | 53 | 0 |
| gfx_font | 12 | 57 | 56 | 1 | 10 | 9 | 9 | 0 | 0 | 50 | 35 | 35 | 3 |
| sound_effects | 2 | 18 | 18 | 0 | 9 | 6 | 6 | 0 | 0 | 18 | 14 | 14 | 0 |
| ui_status_bar | 8 | 70 | 70 | 0 | 29 | 28 | 28 | 0 | 0 | 64 | 54 | 54 | 6 |
| ui_viper_button | 5 | 31 | 31 | 0 | 24 | 22 | 18 | 4 | 0 | 29 | 29 | 29 | 0 |
| ui_viper_edit | 12 | 96 | 96 | 0 | 31 | 28 | 27 | 1 | 0 | 89 | 61 | 61 | 24 |
| ui_viper_list | 18 | 95 | 95 | 0 | 10 | 8 | 8 | 0 | 0 | 89 | 46 | 46 | 14 |
| ui_viper_slider | 11 | 64 | 63 | 1 | 22 | 13 | 12 | 1 | 0 | 61 | 44 | 44 | 14 |
| ui_viper_text | 5 | 44 | 44 | 0 | 27 | 25 | 24 | 1 | 0 | 43 | 30 | 30 | 9 |
| econ_businesses | 6 | 15 | 15 | 0 | 12 | 9 | 9 | 0 | 0 | 14 | 9 | 9 | 11 |
| trade_route | 6 | 18 | 18 | 0 | 12 | 8 | 8 | 0 | 0 | 18 | 14 | 14 | 13 |
| chronicle | 7 | 36 | 36 | 0 | 22 | 12 | 12 | 0 | 0 | 33 | 19 | 19 | 21 |
| sched | 13 | 45 | 45 | 0 | 37 | 12 | 12 | 0 | 0 | 39 | 36 | 36 | 35 |
| sched_events_town | 19 | 27 | 27 | 0 | 20 | 17 | 17 | 0 | 0 | 21 | 24 | 24 | 6 |
| sched_events_siege | 20 | 20 | 20 | 0 | 15 | 7 | 7 | 0 | 0 | 15 | 18 | 18 | 2 |
| sched_events_merchant | 34 | 32 | 31 | 0 | 29 | 7 | 7 | 0 | 0 | 21 | 31 | 31 | 6 |
| mission_script | 24 | 2 | 2 | 0 | 1 | 1 | 0 | 1 | 0 | 0 | 1 | 1 | 0 |
| sched_chain | 3 | 44 | 44 | 0 | 28 | 14 | 14 | 0 | 0 | 44 | 15 | 15 | 22 |
| merchant | 22 | 83 | 83 | 0 | 71 | 26 | 23 | 3 | 0 | 67 | 73 | 73 | 64 |
| town_map | 18 | 41 | 41 | 0 | 36 | 18 | 18 | 0 | 0 | 36 | 9 | 9 | 0 |
| captain | 3 | 17 | 17 | 0 | 16 | 3 | 3 | 0 | 0 | 17 | 15 | 15 | 6 |
| office | 10 | 27 | 27 | 0 | 25 | 11 | 11 | 0 | 0 | 23 | 24 | 24 | 23 |
| convoy | 11 | 26 | 26 | 0 | 22 | 10 | 10 | 0 | 0 | 23 | 16 | 16 | 15 |
| ships | 42 | 77 | 77 | 0 | 64 | 41 | 40 | 1 | 0 | 73 | 59 | 59 | 62 |
| town_production | 11 | 39 | 39 | 0 | 39 | 30 | 30 | 0 | 0 | 35 | 30 | 30 | 24 |
| mission_file | 2 | 13 | 13 | 0 | 9 | 5 | 5 | 0 | 0 | 13 | 10 | 10 | 0 |
| names | 7 | 31 | 31 | 0 | 22 | 14 | 14 | 0 | 0 | 25 | 16 | 16 | 18 |
| pirate_nest | 11 | 34 | 34 | 0 | 27 | 8 | 8 | 0 | 0 | 27 | 22 | 22 | 0 |
| ship | 10 | 39 | 39 | 0 | 34 | 22 | 22 | 0 | 0 | 37 | 31 | 31 | 25 |
| ship_ai | 7 | 27 | 27 | 0 | 26 | 21 | 20 | 1 | 0 | 24 | 23 | 23 | 17 |
| letter_rec | 1 | 8 | 8 | 0 | 8 | 4 | 4 | 0 | 0 | 8 | 8 | 8 | 5 |
| town | 16 | 45 | 45 | 0 | 36 | 17 | 16 | 1 | 0 | 38 | 40 | 40 | 25 |
| town_buildings | 28 | 50 | 50 | 0 | 40 | 18 | 16 | 2 | 0 | 44 | 47 | 47 | 31 |
| town_tavern | 17 | 48 | 48 | 0 | 44 | 21 | 17 | 4 | 0 | 41 | 42 | 42 | 34 |
| town_shipyard | 7 | 21 | 21 | 0 | 18 | 10 | 9 | 1 | 0 | 18 | 19 | 19 | 17 |
| expedition | 9 | 17 | 17 | 0 | 14 | 3 | 3 | 0 | 0 | 16 | 16 | 16 | 0 |
| econ_price | 6 | 18 | 18 | 0 | 14 | 5 | 4 | 1 | 0 | 17 | 15 | 15 | 6 |
| game_world | 21 | 58 | 58 | 0 | 35 | 19 | 19 | 0 | 0 | 51 | 55 | 55 | 34 |
| merchant_known_towns | 4 | 30 | 30 | 0 | 24 | 10 | 10 | 0 | 0 | 26 | 28 | 28 | 0 |
| op_handlers | 58 | 185 | 185 | 0 | 92 | 33 | 33 | 0 | 0 | 169 | 132 | 132 | 1 |
| net_queue | 23 | 56 | 56 | 0 | 35 | 17 | 16 | 1 | 0 | 48 | 52 | 52 | 18 |
| save_game | 10 | 36 | 36 | 0 | 14 | 11 | 11 | 0 | 0 | 30 | 30 | 30 | 15 |
| archive_file | 8 | 43 | 43 | 0 | 34 | 31 | 31 | 0 | 0 | 43 | 36 | 36 | 7 |
| sprite_base | 13 | 97 | 96 | 1 | 75 | 57 | 56 | 1 | 0 | 89 | 81 | 81 | 24 |
| sprite_buildings_a | 24 | 267 | 265 | 0 | 178 | 116 | 113 | 3 | 0 | 249 | 228 | 228 | 65 |
| creature_base | 14 | 78 | 78 | 0 | 59 | 52 | 52 | 0 | 0 | 78 | 60 | 60 | 13 |
| creature_walker | 26 | 59 | 59 | 0 | 40 | 33 | 32 | 1 | 0 | 52 | 49 | 49 | 7 |
| creatures_a | 47 | 328 | 328 | 0 | 208 | 131 | 126 | 5 | 0 | 316 | 305 | 305 | 93 |
| creatures_j | 29 | 215 | 215 | 0 | 114 | 53 | 52 | 1 | 0 | 207 | 194 | 194 | 64 |
| creatures_s | 39 | 201 | 201 | 0 | 126 | 66 | 64 | 2 | 0 | 185 | 184 | 184 | 69 |
| sprite_buildings_b | 17 | 241 | 240 | 1 | 156 | 114 | 113 | 1 | 0 | 238 | 212 | 212 | 72 |
| gfx_frame_sets | 7 | 64 | 64 | 0 | 46 | 33 | 32 | 1 | 0 | 58 | 47 | 47 | 0 |
| ui_town_view | 42 | 78 | 76 | 2 | 60 | 40 | 36 | 4 | 0 | 61 | 74 | 74 | 10 |
| ui_town_view_draw | 43 | 90 | 90 | 0 | 68 | 50 | 47 | 3 | 0 | 82 | 81 | 81 | 5 |
| ui_town_map | 6 | 37 | 37 | 0 | 26 | 21 | 20 | 1 | 0 | 35 | 35 | 35 | 8 |
| water_ripple | 9 | 26 | 26 | 0 | 11 | 9 | 9 | 0 | 0 | 23 | 18 | 18 | 0 |
| ui_menus_a | 25 | 116 | 115 | 1 | 98 | 37 | 27 | 10 | 0 | 108 | 114 | 114 | 48 |
| ui_menus_b | 22 | 100 | 100 | 0 | 83 | 31 | 25 | 6 | 0 | 97 | 98 | 98 | 30 |
| ui_menus_c | 21 | 80 | 80 | 0 | 70 | 29 | 22 | 7 | 0 | 75 | 80 | 80 | 30 |
| ui_arsenal | 9 | 31 | 31 | 0 | 26 | 5 | 5 | 0 | 0 | 30 | 30 | 30 | 19 |
| ui_bank | 17 | 33 | 32 | 1 | 27 | 14 | 12 | 2 | 0 | 30 | 33 | 33 | 10 |
| ui_town_info | 6 | 24 | 24 | 0 | 19 | 5 | 5 | 0 | 0 | 22 | 24 | 24 | 15 |
| ui_expedition | 14 | 36 | 36 | 0 | 28 | 8 | 8 | 0 | 0 | 33 | 36 | 36 | 17 |
| ui_rival_office | 13 | 23 | 23 | 0 | 18 | 6 | 6 | 0 | 0 | 21 | 23 | 23 | 10 |
| ui_guild | 39 | 50 | 50 | 0 | 28 | 5 | 5 | 0 | 0 | 39 | 47 | 47 | 11 |
| ui_church | 16 | 41 | 40 | 1 | 27 | 8 | 8 | 0 | 0 | 34 | 39 | 39 | 17 |
| ui_tavern | 52 | 52 | 52 | 0 | 44 | 17 | 13 | 4 | 0 | 37 | 51 | 51 | 11 |
| ui_office | 23 | 37 | 37 | 0 | 25 | 6 | 6 | 0 | 0 | 30 | 33 | 33 | 10 |
| ui_market_hall | 7 | 32 | 32 | 0 | 21 | 5 | 5 | 0 | 0 | 32 | 32 | 32 | 15 |
| ui_town_hall | 41 | 32 | 32 | 0 | 28 | 2 | 2 | 0 | 0 | 24 | 30 | 30 | 10 |
| ui_loading_shed | 9 | 19 | 19 | 0 | 11 | 2 | 2 | 0 | 0 | 14 | 19 | 19 | 10 |
| ui_weapon_smith | 14 | 47 | 47 | 0 | 24 | 9 | 9 | 0 | 0 | 41 | 46 | 46 | 23 |
| ui_town_gate | 20 | 33 | 33 | 0 | 22 | 2 | 2 | 0 | 0 | 25 | 32 | 32 | 11 |
| ui_shipyard | 34 | 37 | 37 | 0 | 31 | 19 | 17 | 2 | 0 | 32 | 36 | 36 | 11 |
| battle | 29 | 28 | 28 | 0 | 20 | 2 | 2 | 0 | 0 | 19 | 27 | 27 | 4 |
| battle_sea | 22 | 17 | 17 | 0 | 14 | 3 | 2 | 1 | 0 | 14 | 17 | 17 | 3 |
| battle_rules | 27 | 18 | 18 | 0 | 16 | 12 | 9 | 3 | 0 | 15 | 18 | 18 | 5 |
| battle_orders | 17 | 47 | 47 | 0 | 34 | 17 | 17 | 0 | 0 | 42 | 45 | 45 | 26 |
| ship_view | 24 | 29 | 29 | 0 | 22 | 21 | 20 | 1 | 0 | 23 | 27 | 27 | 7 |
| battle_unit | 34 | 38 | 38 | 0 | 29 | 18 | 18 | 0 | 0 | 32 | 35 | 35 | 21 |
| battle_unit_move | 25 | 19 | 19 | 0 | 16 | 5 | 5 | 0 | 0 | 12 | 16 | 16 | 4 |
| siege | 31 | 28 | 28 | 0 | 25 | 0 | 0 | 0 | 0 | 25 | 26 | 26 | 14 |
| siege_paths | 5 | 3 | 3 | 0 | 3 | 0 | 0 | 0 | 0 | 3 | 3 | 3 | 2 |

## Diverged in shadow (142)

| va | function | module | class |
|---|---|---|---|
| 401a90 | ui_player_list_on_frame | ui_player_list | state |
| 405a20 | sub_405A20 | ui_autotrade_window | hang |
| 406d50 | sub_406D50 | ui_autotrade_window | crash |
| 409e90 | ui_letter_settings_load | ui_letter_settings | state |
| 421040 | sub_421040 | ui_text_box | ret |
| 423840 | ui_game_screen_on_frame | ui_game_screen | state |
| 4285c0 | ui_game_screen_draw | ui_game_screen | regs |
| 428e00 | ui_game_screen_invalidate_caption_left | ui_game_screen | state |
| 428f50 | ui_game_screen_invalidate_caption_right | ui_game_screen | state |
| 429a40 | ui_game_screen_enter_game | ui_game_screen | state |
| 429fe0 | ui_game_screen_layout | ui_game_screen | regs |
| 42bb20 | ui_game_screen_add_letter_notice | ui_game_screen | state |
| 42d230 | ui_game_screen_add_chat_message | ui_game_screen | crash |
| 433f30 | ui_load_draw_details | ui_load_screen | state |
| 441750 | ui_menu_base_set_origin | ui_menu_base | regs |
| 446f20 | nav_snap_to_water | nav | state |
| 44ab70 | ui_nav_map_draw | ui_nav_map | regs |
| 44cbf0 | ui_nav_map_draw_ships | ui_nav_map | regs |
| 458050 | ui_nav_map_tick_animals | ui_nav_map_info | state |
| 45e920 | ui_options_draw | ui_options_screen | state |
| 460ef0 | ui_scrollbar_p2_place | ui_scrollbar_parchment | state |
| 462c20 | text_layout_add_text | ui_scrollbar_parchment | regs |
| 464c80 | ui_viper_button_b_draw | app_main | crash |
| 465ba0 | ui_picture_draw | ui_event_window | ret |
| 4673f0 | ui_draw_picture_frame | ui_event_window | regs |
| 46afb0 | building_animation_ctor | building_animation | state |
| 46c420 | ui_input_dialog_open | ui_sea_map | state |
| 46d940 | ui_sea_map_load | ui_sea_map | regs |
| 46da60 | ui_sea_map_draw | ui_sea_map | state |
| 46f9b0 | ui_autoroute_file_show | ui_autoroute_file | state |
| 470700 | ui_autoroute_file_load | ui_autoroute_file | regs |
| 4768b0 | ui_ship_list_select_row | ui_ship_list | ret |
| 478920 | ui_menu_build_load | ui_side_menu_build | regs |
| 479550 | ui_menu_build_draw | ui_side_menu_build | ret |
| 47c9b0 | ui_menu_info_load | ui_side_menu_info | state |
| 47ccc0 | ui_menu_info_tick | ui_side_menu_info | crash |
| 47d2f0 | ui_menu_info_roll_open | ui_side_menu_info | state |
| 4877d0 | ui_menu_ship_reset | ui_side_menu_ship | crash |
| 488080 | ui_menu_ship_roll_open | ui_side_menu_ship | state |
| 48ac30 | ui_menu_ship_init_texts | ui_side_menu_ship | crash |
| 48b060 | ui_menu_ship_draw | ui_side_menu_ship | ret |
| 48df90 | sub_48DF90 | ui_side_menu_ship | crash |
| 4901c0 | sub_4901C0 | ui_side_menu_ship | state |
| 4904b0 | sub_4904B0 | ui_side_menu_ship | state |
| 490c70 | sub_490C70 | ui_side_menu_ship | state |
| 4934b0 | sub_4934B0 | ui_side_menu_ship | ret |
| 495c10 | ui_menu_statistics_load | ui_side_menu_statistics | regs |
| 4963d0 | ui_menu_statistics_draw | ui_side_menu_statistics | ret |
| 498060 | ui_new_game_draw | ui_new_game_screen | regs |
| 49a7a0 | ui_new_game_tick | ui_new_game_screen | regs |
| 4a7390 | ui_trade_window_draw | ui_trade_window | regs |
| 4a81b0 | ui_trade_window_tick | ui_trade_window | state |
| 4aafa0 | sub_4AAFA0 | ui_trade_window | ret |
| 4ad530 | anim2d_draw_at_origin | gfx_animation | crash |
| 4b5c20 | ui_screen_set_hover_child | ui_screen | ret |
| 4b6650 | ui_screen_on_mouse_move | ui_screen | ret |
| 4b6b80 | ui_screen_on_key_down | ui_screen | ret |
| 4bddf0 | ini_files_static_init | app_window | state |
| 4be060 | ini_read_string | app_window | state |
| 4be680 | ini_parse_file | app_window | crash |
| 4c6b90 | ui_viper_button_on_mouse | ui_viper_button | ret |
| 4c6d20 | ui_viper_button_load | ui_viper_button | crash |
| 4c74c0 | ui_viper_button_draw | ui_viper_button | ret |
| 4c7a90 | ui_viper_button_copy | ui_viper_button | crash |
| 4c9dd0 | ui_viper_edit_draw | ui_viper_edit | ret |
| 4d0cb0 | ui_viper_slider_move_to | ui_viper_slider | state |
| 4d27c0 | ui_viper_text_draw | ui_viper_text | state |
| 4ecf64 | mission_script_run | mission_script | crash |
| 4f42b0 | merchant_flagged_turn | merchant | state |
| 4f75f0 | merchant_review_rank | merchant | state |
| 4f7bb0 | merchant_daily | merchant | state |
| 5083b0 | yard_finish_builds | ships | regs |
| 518ff0 | ship_ai_best_purchase_town | ship_ai | state |
| 51ce80 | town_bank_loan_check | town | ret |
| 520840 | town_view_refresh_building | town_buildings | state |
| 521580 | town_view_add_all | town_buildings | state |
| 525f30 | town_update_beer_mood | town_tavern | state |
| 527d40 | town_consume_goods | town_tavern | crash |
| 528e60 | town_mayor_election | town_tavern | state |
| 5299f0 | diet_result | town_tavern | state |
| 52a360 | shipyard_order_ship | town_shipyard | regs |
| 52f030 | price_route_profit | econ_price | ret |
| 5483d0 | event_window_log | net_queue | state |
| 5513f0 | sprite_def_load_sections | sprite_base | crash |
| 5516c0 | sprite_overlay_set_append | sprite_buildings_a | state |
| 5531b0 | sprite_farm_load | sprite_buildings_a | crash |
| 553f10 | sprite_farm_overlays_resize | sprite_buildings_a | state |
| 55ffc0 | creature_soldier_on_sequence_end | creature_walker | ret |
| 5629d0 | creature_templates_append | creatures_a | state |
| 564410 | creature_bird_on_sequence_end | creatures_a | ret |
| 56ae30 | creature_ship_reset | creatures_a | ret |
| 56b980 | creature_ship_draw | creatures_a | crash |
| 56c010 | creature_ship_draw_name | creatures_a | regs |
| 5759b0 | creature_rain_draw | creatures_j | state |
| 577cb0 | creature_swordsman_on_sequence_end | creatures_s | ret |
| 579b80 | creature_effect_draw | creatures_s | crash |
| 580fb0 | sprite_cannon_tower_load_overlay | sprite_buildings_b | regs |
| 585900 | sprite_overlays_step | gfx_frame_sets | ret |
| 58d030 | town_view_world_to_cell | ui_town_view | stack |
| 58dd70 | town_view_clear_sprite | ui_town_view | crash |
| 58eb30 | town_view_load_town_map | ui_town_view | state |
| 58f1b0 | town_view_load_ground_texture | ui_town_view | state |
| 591c50 | town_view_draw_shadows | ui_town_view_draw | state |
| 595ca0 | town_view_place_citizens | ui_town_view_draw | crash |
| 59a090 | town_view_start_sound_at | ui_town_view_draw | ret |
| 59c590 | town_minimap_draw | ui_town_map | state |
| 59fdc0 | ui_menu_bath_draw | ui_menus_a | ret |
| 5a2750 | ui_menu_bank_draw | ui_menus_a | ret |
| 5a28c0 | ui_menu_bank_load | ui_menus_a | state |
| 5a2da0 | ui_menu_bank_close | ui_menus_a | ret |
| 5a2e80 | ui_menu_bank_tick | ui_menus_a | state |
| 5a3340 | ui_menu_guild_draw | ui_menus_a | ret |
| 5a34c0 | ui_menu_guild_load | ui_menus_a | state |
| 5a4510 | ui_menu_office_load | ui_menus_a | state |
| 5a50b0 | ui_menu_church_draw | ui_menus_a | ret |
| 5a5220 | ui_menu_church_load | ui_menus_a | state |
| 5a5eb0 | ui_menu_tavern_draw | ui_menus_b | ret |
| 5a6030 | ui_menu_tavern_load | ui_menus_b | state |
| 5a6530 | ui_menu_tavern_on_opened | ui_menus_b | ret |
| 5a66c0 | ui_menu_tavern_tick | ui_menus_b | state |
| 5a8c40 | ui_menu_town_hall_draw | ui_menus_b | ret |
| 5aa800 | ui_menu_weapon_smith_draw | ui_menus_b | ret |
| 5ab360 | ui_menu_town_gate_draw | ui_menus_c | ret |
| 5ab6e0 | ui_menu_town_gate_load | ui_menus_c | state |
| 5ac570 | ui_menu_market_hall_draw | ui_menus_c | ret |
| 5ac6e0 | ui_menu_market_hall_load | ui_menus_c | state |
| 5ad590 | ui_menu_shipyard_load | ui_menus_c | state |
| 5adb20 | ui_menu_shipyard_close | ui_menus_c | ret |
| 5ae0a0 | ui_menu_shipyard_open | ui_menus_c | state |
| 5b36e0 | ui_bank_draw_take_loan | ui_bank | crash |
| 5b3c70 | ui_bank_draw_repay | ui_bank | crash |
| 5cd540 | ui_tavern_tick | ui_tavern | ret |
| 5ced00 | ui_tavern_set_page | ui_tavern | state |
| 5cf830 | ui_tavern_draw_hire_captain | ui_tavern | state |
| 5d0330 | ui_tavern_draw_hire_sailors | ui_tavern | crash |
| 5f5a60 | ui_shipyard_draw_build_materials | ui_shipyard | regs |
| 5f67d0 | ui_shipyard_draw_build_ordered | ui_shipyard | state |
| 605420 | battle_start | battle_sea | state |
| 60bcda | battle_unit_avoid_box | battle_rules | hang |
| 60c1c9 | battle_boarding_won | battle_rules | state |
| 60d299 | battle_finish | battle_rules | state |
| 617380 | ship_view_walk_path | ship_view | crash |

## Not emitted (30)

| va | function | module | why |
|---|---|---|---|
| 4127f0 | sub_4127F0 | debug_window | held back |
| 414210 | debug_wnd_page_ship_detail | debug_window | held back |
| 419280 | debug_wnd_page_reputation | debug_window | held back |
| 419630 | sub_419630 | debug_window | held back |
| 4198f0 | debug_wnd_page_rng_history | debug_window | held back |
| 419eb0 | debug_wnd_page_taxes | debug_window | held back |
| 42e1d0 | ui_multiplayer_lobby_draw | ui_multiplayer_lobby | held back |
| 431790 | ui_load_load | ui_load_screen | held back |
| 431cc0 | ui_load_open | ui_load_screen | held back |
| 43f1a0 | sub_43F1A0 | ui_menu_screens | held back |
| 45b980 | jpt_45AFE4 | ui_nav_map_info | held back |
| 488540 | ui_menu_ship_on_closed | ui_side_menu_ship | no tree |
| 489b80 | ui_menu_ship_layout | ui_side_menu_ship | held back |
| 492580 | ui_menu_ship_update_buttons | ui_side_menu_ship | held back |
| 49c410 | ui_start_town_tick | ui_start_town_screen | held back |
| 4ac700 | ui_message_box_open | ui_tutorial_screen | held back |
| 4bd200 | sub_4BD200 | engine_boot | held back |
| 4bd230 | sub_4BD230 | engine_boot | held back |
| 4c1230 | gfx_font_load | gfx_font | held back |
| 4d02a0 | ui_viper_slider_draw | ui_viper_slider | held back |
| 4ec5e0 | jpt_4EC47A | sched_events_merchant | no tree |
| 550ce0 | sprite_site_draw_silhouette | sprite_base | held back |
| 552d90 | sprite_building_draw_silhouette | sprite_buildings_a | no tree |
| 556680 | sprite_sawmill_draw_silhouette | sprite_buildings_a | no tree |
| 582a00 | sprite_town_gate_animate | sprite_buildings_b | held back |
| 58ad30 | town_view_place_ships | ui_town_view | held back |
| 590350 | sub_590350 | ui_town_view | held back |
| 5a003b | sub_5A003B | ui_menus_a | held back |
| 5b6400 | ui_bank_tick_buy_shares | ui_bank | held back |
| 5c9d90 | ui_church_set_page | ui_church | held back |
