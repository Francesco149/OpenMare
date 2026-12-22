# OpenMare — port ledger

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py`. Headline: [`STATUS.md`](STATUS.md). Per function:
> `port-ledger.json`; the recorded verdicts and their keys: `port-evidence.tsv`.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7131 | 2,267,746 | 100.0 % |
| emitted as C | 7102 | 2,239,313 | 98.7 % |
| held back: retail's code runs | 25 | 27,839 | 1.2 % |
| no syntax tree from the decompiler | 4 | 594 | 0.0 % |
| reached by the corpus (retail coverage) | 4428 | 1,875,926 | 82.7 % |
| compared with retail in shadow | 2017 | 345,133 | 15.2 % |
| … clean | 1987 | 328,591 | 14.5 % |
| … diverged | 30 | 16,542 | 0.7 % |
| reached in shadow, never compared | 350 | 78,961 | 3.5 % |
| clean under replace | 0 | 0 | 0.0 % |
| passes in the emulator (lockstep) | 5469 | 781,131 | 34.4 % |
| mismatches in the emulator | 106 | 52,004 | 2.3 % |
| unsupported by the emulator | 141 | 46,828 | 2.1 % |
| named in kb/ | 5759 | 2,048,312 | 90.3 % |
| with a doc line | 5759 | 2,048,312 | 90.3 % |
| `this` typed | 1905 | 782,350 | 34.5 % |

Not available in this checkout, carried over from the last ledger: emitted / held back and the keys (no src/p3 here).

Coverage did not trap 848 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 694, replace 0, emulator 1385.

No passing `corpus --check --port replace:all` batch is on record yet.

| other code (not in the numbers above) | functions | code bytes |
|---|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x630000) | 1605 | 175,189 |
| ddraw_Dll.dll (SGL renderer) | 2923 | 353,086 |
| Archiver.dll | 908 | 81,250 |
| AIM.dll | 474 | 89,102 |
| Vto.dll | 725 | 69,152 |

## By module (`kb/modules.tsv`)

Counts of functions; KB = code bytes / 1000.

| module | KB | fns | emitted | held | reached | compared | clean | diverged | replace | emu | named | doc | this |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ui_player_list | 6 | 54 | 54 | 0 | 45 | 33 | 33 | 0 | 0 | 42 | 51 | 51 | 35 |
| engine_options | 2 | 17 | 17 | 0 | 9 | 0 | 0 | 0 | 0 | 15 | 12 | 12 | 0 |
| ui_autotrade_window | 25 | 43 | 43 | 0 | 20 | 7 | 7 | 0 | 0 | 31 | 22 | 22 | 9 |
| ui_letter_settings | 5 | 16 | 16 | 0 | 13 | 3 | 3 | 0 | 0 | 10 | 14 | 14 | 0 |
| ui_goods_chart | 3 | 40 | 40 | 0 | 26 | 21 | 21 | 0 | 0 | 36 | 38 | 38 | 6 |
| ui_citizen_stats | 3 | 19 | 19 | 0 | 12 | 3 | 3 | 0 | 0 | 14 | 18 | 18 | 9 |
| ui_convoy_create | 7 | 23 | 23 | 0 | 16 | 3 | 3 | 0 | 0 | 12 | 16 | 16 | 9 |
| ui_credits | 5 | 32 | 32 | 0 | 12 | 4 | 4 | 0 | 0 | 27 | 13 | 13 | 7 |
| ui_crew_transfer | 6 | 16 | 16 | 0 | 12 | 2 | 2 | 0 | 0 | 12 | 13 | 13 | 7 |
| debug_window | 51 | 129 | 123 | 6 | 3 | 2 | 2 | 0 | 0 | 72 | 34 | 34 | 2 |
| ui_dialog_parchment | 10 | 35 | 35 | 0 | 26 | 15 | 15 | 0 | 0 | 30 | 34 | 34 | 12 |
| debug_dialogs | 10 | 59 | 59 | 0 | 6 | 5 | 5 | 0 | 0 | 54 | 18 | 18 | 2 |
| ui_text_box | 2 | 16 | 16 | 0 | 9 | 6 | 6 | 0 | 0 | 13 | 13 | 13 | 5 |
| ui_game_over | 7 | 30 | 30 | 0 | 15 | 6 | 6 | 0 | 0 | 22 | 25 | 25 | 11 |
| ui_game_screen | 46 | 63 | 63 | 0 | 45 | 14 | 13 | 1 | 0 | 28 | 51 | 51 | 10 |
| ui_multiplayer_lobby | 4 | 15 | 14 | 1 | 5 | 3 | 3 | 0 | 0 | 12 | 14 | 14 | 6 |
| ui_title_screen | 4 | 16 | 16 | 0 | 10 | 4 | 4 | 0 | 0 | 11 | 16 | 16 | 6 |
| ui_campaign_screen | 6 | 26 | 26 | 0 | 17 | 9 | 9 | 0 | 0 | 23 | 20 | 20 | 7 |
| ui_load_screen | 23 | 51 | 49 | 2 | 25 | 8 | 8 | 0 | 0 | 30 | 41 | 41 | 14 |
| ui_menu_screens | 42 | 79 | 78 | 1 | 11 | 3 | 3 | 0 | 0 | 38 | 33 | 33 | 9 |
| ui_menu_base | 4 | 41 | 41 | 0 | 29 | 17 | 17 | 0 | 0 | 33 | 41 | 41 | 10 |
| sound_manager | 11 | 44 | 44 | 0 | 34 | 17 | 17 | 0 | 0 | 34 | 38 | 38 | 0 |
| nav | 18 | 28 | 28 | 0 | 22 | 9 | 9 | 0 | 0 | 19 | 26 | 26 | 0 |
| ui_nav_map | 39 | 38 | 38 | 0 | 30 | 9 | 9 | 0 | 0 | 14 | 35 | 35 | 8 |
| ui_nav_map_info | 42 | 53 | 52 | 1 | 44 | 16 | 16 | 0 | 0 | 30 | 46 | 46 | 11 |
| ui_options_screen | 16 | 26 | 26 | 0 | 16 | 7 | 7 | 0 | 0 | 19 | 26 | 26 | 6 |
| ui_scrollbar_parchment | 10 | 58 | 58 | 0 | 44 | 26 | 26 | 0 | 0 | 47 | 53 | 53 | 12 |
| app_main | 8 | 37 | 37 | 0 | 21 | 8 | 8 | 0 | 0 | 30 | 29 | 29 | 0 |
| ui_event_window | 24 | 44 | 44 | 0 | 32 | 11 | 11 | 0 | 0 | 23 | 37 | 37 | 7 |
| building_animation | 5 | 27 | 27 | 0 | 24 | 17 | 17 | 0 | 0 | 22 | 24 | 24 | 0 |
| ui_sea_map | 13 | 53 | 53 | 0 | 40 | 21 | 21 | 0 | 0 | 38 | 46 | 46 | 11 |
| ui_autoroute_file | 12 | 27 | 27 | 0 | 16 | 8 | 8 | 0 | 0 | 19 | 20 | 20 | 8 |
| ui_ship_list | 25 | 56 | 56 | 0 | 33 | 6 | 6 | 0 | 0 | 32 | 39 | 39 | 9 |
| ui_side_menu_build | 15 | 25 | 25 | 0 | 21 | 4 | 4 | 0 | 0 | 16 | 24 | 24 | 12 |
| ui_side_menu_info | 44 | 28 | 28 | 0 | 21 | 9 | 8 | 1 | 0 | 19 | 26 | 26 | 12 |
| ui_side_menu_ship | 62 | 95 | 92 | 2 | 71 | 20 | 17 | 3 | 0 | 48 | 43 | 43 | 15 |
| ui_side_menu_statistics | 6 | 23 | 23 | 0 | 17 | 5 | 5 | 0 | 0 | 18 | 22 | 22 | 11 |
| ui_new_game_screen | 16 | 24 | 24 | 0 | 13 | 4 | 4 | 0 | 0 | 15 | 19 | 19 | 8 |
| ui_start_town_screen | 11 | 37 | 36 | 1 | 12 | 9 | 9 | 0 | 0 | 29 | 28 | 28 | 7 |
| ui_statistics_chart | 38 | 45 | 45 | 0 | 32 | 5 | 5 | 0 | 0 | 24 | 27 | 27 | 12 |
| ui_trade_window | 19 | 42 | 42 | 0 | 29 | 14 | 13 | 1 | 0 | 31 | 23 | 23 | 10 |
| ui_tutorial_screen | 8 | 29 | 28 | 1 | 18 | 6 | 6 | 0 | 0 | 22 | 26 | 26 | 13 |
| gfx_animation | 9 | 61 | 61 | 0 | 33 | 18 | 17 | 1 | 0 | 49 | 35 | 35 | 9 |
| ui_buttons_basic | 6 | 74 | 74 | 0 | 27 | 19 | 19 | 0 | 0 | 67 | 54 | 54 | 18 |
| ui_texture_button | 3 | 29 | 29 | 0 | 3 | 3 | 3 | 0 | 0 | 24 | 15 | 15 | 0 |
| ui_view | 5 | 89 | 89 | 0 | 51 | 41 | 41 | 0 | 0 | 77 | 76 | 76 | 34 |
| gfx_texture_cache | 7 | 53 | 53 | 0 | 22 | 14 | 14 | 0 | 0 | 46 | 31 | 31 | 0 |
| ui_screen | 16 | 101 | 101 | 0 | 53 | 27 | 25 | 2 | 0 | 77 | 80 | 80 | 26 |
| ui_screen_list | 4 | 49 | 49 | 0 | 28 | 15 | 15 | 0 | 0 | 43 | 37 | 37 | 0 |
| sgl_import | 7 | 228 | 228 | 0 | 65 | 57 | 57 | 0 | 0 | 198 | 195 | 195 | 5 |
| engine_boot | 8 | 93 | 91 | 2 | 42 | 34 | 34 | 0 | 0 | 82 | 75 | 75 | 8 |
| app_window | 13 | 81 | 81 | 0 | 35 | 12 | 10 | 2 | 0 | 66 | 53 | 53 | 0 |
| gfx_font | 12 | 57 | 56 | 1 | 10 | 9 | 9 | 0 | 0 | 44 | 36 | 36 | 3 |
| sound_effects | 2 | 18 | 18 | 0 | 9 | 6 | 6 | 0 | 0 | 18 | 14 | 14 | 0 |
| ui_status_bar | 8 | 70 | 70 | 0 | 29 | 25 | 25 | 0 | 0 | 61 | 54 | 54 | 6 |
| ui_viper_button | 5 | 31 | 31 | 0 | 24 | 17 | 16 | 1 | 0 | 24 | 29 | 29 | 0 |
| ui_viper_edit | 12 | 96 | 96 | 0 | 31 | 21 | 21 | 0 | 0 | 82 | 61 | 61 | 24 |
| ui_viper_list | 18 | 95 | 95 | 0 | 10 | 8 | 8 | 0 | 0 | 75 | 46 | 46 | 14 |
| ui_viper_slider | 11 | 64 | 63 | 1 | 22 | 11 | 11 | 0 | 0 | 55 | 44 | 44 | 14 |
| ui_viper_text | 5 | 44 | 44 | 0 | 27 | 22 | 22 | 0 | 0 | 41 | 30 | 30 | 9 |
| econ_businesses | 6 | 15 | 15 | 0 | 12 | 9 | 9 | 0 | 0 | 14 | 9 | 9 | 11 |
| trade_route | 6 | 18 | 18 | 0 | 12 | 7 | 7 | 0 | 0 | 15 | 14 | 14 | 13 |
| chronicle | 7 | 36 | 36 | 0 | 22 | 10 | 10 | 0 | 0 | 30 | 19 | 19 | 21 |
| sched | 13 | 45 | 45 | 0 | 37 | 11 | 11 | 0 | 0 | 39 | 36 | 36 | 35 |
| sched_events_town | 19 | 27 | 27 | 0 | 20 | 10 | 10 | 0 | 0 | 14 | 24 | 24 | 6 |
| sched_events_siege | 20 | 20 | 20 | 0 | 15 | 3 | 3 | 0 | 0 | 7 | 18 | 18 | 2 |
| sched_events_merchant | 34 | 32 | 31 | 0 | 29 | 2 | 2 | 0 | 0 | 9 | 31 | 31 | 6 |
| mission_script | 24 | 2 | 2 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 1 | 1 | 0 |
| sched_chain | 3 | 44 | 44 | 0 | 28 | 13 | 13 | 0 | 0 | 42 | 15 | 15 | 22 |
| merchant | 22 | 83 | 83 | 0 | 71 | 17 | 17 | 0 | 0 | 67 | 73 | 73 | 64 |
| town_map | 18 | 41 | 41 | 0 | 36 | 13 | 13 | 0 | 0 | 30 | 9 | 9 | 0 |
| captain | 3 | 17 | 17 | 0 | 16 | 3 | 3 | 0 | 0 | 16 | 15 | 15 | 6 |
| office | 10 | 27 | 27 | 0 | 25 | 8 | 8 | 0 | 0 | 21 | 24 | 24 | 23 |
| convoy | 11 | 26 | 26 | 0 | 22 | 9 | 9 | 0 | 0 | 22 | 16 | 16 | 15 |
| ships | 42 | 77 | 77 | 0 | 64 | 35 | 35 | 0 | 0 | 64 | 59 | 59 | 62 |
| town_production | 11 | 39 | 39 | 0 | 39 | 24 | 24 | 0 | 0 | 34 | 30 | 30 | 24 |
| mission_file | 2 | 13 | 13 | 0 | 9 | 5 | 5 | 0 | 0 | 10 | 10 | 10 | 0 |
| names | 7 | 31 | 31 | 0 | 22 | 13 | 13 | 0 | 0 | 24 | 16 | 16 | 18 |
| pirate_nest | 11 | 34 | 34 | 0 | 27 | 4 | 4 | 0 | 0 | 26 | 22 | 22 | 0 |
| ship | 10 | 39 | 39 | 0 | 34 | 19 | 19 | 0 | 0 | 34 | 31 | 31 | 25 |
| ship_ai | 7 | 27 | 27 | 0 | 26 | 19 | 19 | 0 | 0 | 23 | 23 | 23 | 17 |
| letter_rec | 1 | 8 | 8 | 0 | 8 | 4 | 4 | 0 | 0 | 8 | 8 | 8 | 5 |
| town | 16 | 45 | 45 | 0 | 36 | 14 | 14 | 0 | 0 | 35 | 40 | 40 | 25 |
| town_buildings | 28 | 50 | 50 | 0 | 40 | 10 | 10 | 0 | 0 | 32 | 47 | 47 | 31 |
| town_tavern | 17 | 48 | 48 | 0 | 44 | 17 | 16 | 1 | 0 | 39 | 42 | 42 | 34 |
| town_shipyard | 7 | 21 | 21 | 0 | 18 | 8 | 8 | 0 | 0 | 14 | 19 | 19 | 17 |
| expedition | 9 | 17 | 17 | 0 | 14 | 3 | 3 | 0 | 0 | 12 | 16 | 16 | 0 |
| econ_price | 6 | 18 | 18 | 0 | 14 | 2 | 2 | 0 | 0 | 13 | 15 | 15 | 6 |
| game_world | 21 | 58 | 58 | 0 | 35 | 16 | 16 | 0 | 0 | 47 | 55 | 55 | 34 |
| merchant_known_towns | 4 | 30 | 30 | 0 | 24 | 8 | 8 | 0 | 0 | 27 | 28 | 28 | 0 |
| op_handlers | 58 | 185 | 185 | 0 | 92 | 25 | 25 | 0 | 0 | 154 | 132 | 132 | 1 |
| net_queue | 23 | 56 | 56 | 0 | 35 | 13 | 13 | 0 | 0 | 34 | 52 | 52 | 18 |
| save_game | 10 | 36 | 36 | 0 | 14 | 10 | 10 | 0 | 0 | 26 | 30 | 30 | 15 |
| archive_file | 8 | 43 | 43 | 0 | 34 | 31 | 31 | 0 | 0 | 43 | 36 | 36 | 7 |
| sprite_base | 13 | 97 | 96 | 1 | 75 | 51 | 51 | 0 | 0 | 86 | 81 | 81 | 24 |
| sprite_buildings_a | 24 | 267 | 265 | 0 | 178 | 113 | 111 | 2 | 0 | 244 | 228 | 228 | 65 |
| creature_base | 14 | 78 | 78 | 0 | 59 | 45 | 45 | 0 | 0 | 71 | 60 | 60 | 13 |
| creature_walker | 26 | 59 | 59 | 0 | 40 | 22 | 21 | 1 | 0 | 43 | 49 | 49 | 7 |
| creatures_a | 47 | 328 | 328 | 0 | 208 | 121 | 117 | 4 | 0 | 302 | 305 | 305 | 93 |
| creatures_j | 29 | 215 | 215 | 0 | 114 | 53 | 52 | 1 | 0 | 202 | 194 | 194 | 64 |
| creatures_s | 39 | 201 | 201 | 0 | 126 | 59 | 57 | 2 | 0 | 177 | 184 | 184 | 69 |
| sprite_buildings_b | 17 | 241 | 240 | 1 | 156 | 100 | 100 | 0 | 0 | 218 | 212 | 212 | 72 |
| gfx_frame_sets | 7 | 64 | 64 | 0 | 46 | 32 | 31 | 1 | 0 | 56 | 47 | 47 | 0 |
| ui_town_view | 42 | 78 | 76 | 2 | 60 | 20 | 20 | 0 | 0 | 35 | 74 | 74 | 10 |
| ui_town_view_draw | 43 | 90 | 90 | 0 | 68 | 29 | 28 | 1 | 0 | 49 | 81 | 81 | 5 |
| ui_town_map | 6 | 37 | 37 | 0 | 26 | 13 | 13 | 0 | 0 | 26 | 35 | 35 | 8 |
| water_ripple | 9 | 26 | 26 | 0 | 11 | 9 | 9 | 0 | 0 | 22 | 18 | 18 | 0 |
| ui_menus_a | 25 | 116 | 115 | 1 | 98 | 24 | 23 | 1 | 0 | 91 | 114 | 114 | 48 |
| ui_menus_b | 22 | 100 | 100 | 0 | 83 | 19 | 18 | 1 | 0 | 77 | 98 | 98 | 30 |
| ui_menus_c | 21 | 80 | 80 | 0 | 70 | 18 | 17 | 1 | 0 | 57 | 80 | 80 | 30 |
| ui_arsenal | 9 | 31 | 31 | 0 | 26 | 3 | 3 | 0 | 0 | 18 | 30 | 30 | 19 |
| ui_bank | 17 | 33 | 33 | 0 | 27 | 4 | 4 | 0 | 0 | 11 | 33 | 33 | 10 |
| ui_town_info | 6 | 24 | 24 | 0 | 19 | 4 | 4 | 0 | 0 | 17 | 24 | 24 | 15 |
| ui_expedition | 14 | 36 | 36 | 0 | 28 | 7 | 7 | 0 | 0 | 26 | 36 | 36 | 17 |
| ui_rival_office | 13 | 23 | 23 | 0 | 18 | 5 | 5 | 0 | 0 | 17 | 23 | 23 | 10 |
| ui_guild | 39 | 50 | 50 | 0 | 28 | 4 | 4 | 0 | 0 | 22 | 47 | 47 | 11 |
| ui_church | 16 | 41 | 40 | 1 | 27 | 7 | 7 | 0 | 0 | 26 | 39 | 39 | 17 |
| ui_tavern | 52 | 52 | 52 | 0 | 44 | 6 | 6 | 0 | 0 | 17 | 51 | 51 | 11 |
| ui_office | 23 | 37 | 37 | 0 | 25 | 5 | 5 | 0 | 0 | 16 | 33 | 33 | 10 |
| ui_market_hall | 7 | 32 | 32 | 0 | 21 | 4 | 4 | 0 | 0 | 20 | 32 | 32 | 15 |
| ui_town_hall | 41 | 32 | 32 | 0 | 28 | 1 | 1 | 0 | 0 | 14 | 30 | 30 | 10 |
| ui_loading_shed | 9 | 19 | 19 | 0 | 11 | 1 | 1 | 0 | 0 | 9 | 19 | 19 | 10 |
| ui_weapon_smith | 14 | 47 | 47 | 0 | 24 | 8 | 8 | 0 | 0 | 35 | 46 | 46 | 23 |
| ui_town_gate | 20 | 33 | 33 | 0 | 22 | 1 | 1 | 0 | 0 | 12 | 32 | 32 | 11 |
| ui_shipyard | 34 | 37 | 37 | 0 | 31 | 8 | 8 | 0 | 0 | 17 | 36 | 36 | 11 |
| battle | 29 | 28 | 28 | 0 | 20 | 2 | 2 | 0 | 0 | 16 | 27 | 27 | 4 |
| battle_sea | 22 | 17 | 17 | 0 | 14 | 1 | 1 | 0 | 0 | 11 | 17 | 17 | 3 |
| battle_rules | 27 | 18 | 18 | 0 | 16 | 9 | 8 | 1 | 0 | 13 | 18 | 18 | 5 |
| battle_orders | 17 | 47 | 47 | 0 | 34 | 17 | 17 | 0 | 0 | 39 | 45 | 45 | 26 |
| ship_view | 24 | 29 | 29 | 0 | 22 | 19 | 18 | 1 | 0 | 26 | 27 | 27 | 7 |
| battle_unit | 34 | 38 | 38 | 0 | 29 | 15 | 15 | 0 | 0 | 33 | 35 | 35 | 21 |
| battle_unit_move | 25 | 19 | 19 | 0 | 16 | 5 | 5 | 0 | 0 | 12 | 16 | 16 | 4 |
| siege | 31 | 28 | 28 | 0 | 25 | 0 | 0 | 0 | 0 | 16 | 26 | 26 | 14 |
| siege_paths | 5 | 3 | 3 | 0 | 3 | 0 | 0 | 0 | 0 | 2 | 3 | 3 | 2 |

## Diverged in shadow (30)

| va | function | module | class |
|---|---|---|---|
| 42bb20 | ui_game_screen_add_letter_notice | ui_game_screen | state |
| 47d2f0 | ui_menu_info_roll_open | ui_side_menu_info | state |
| 4877d0 | ui_menu_ship_reset | ui_side_menu_ship | crash |
| 4904b0 | sub_4904B0 | ui_side_menu_ship | state |
| 490c70 | sub_490C70 | ui_side_menu_ship | state |
| 4aafa0 | sub_4AAFA0 | ui_trade_window | ret |
| 4ad530 | anim2d_draw_at_origin | gfx_animation | crash |
| 4b5c20 | ui_screen_set_hover_child | ui_screen | ret |
| 4b6b80 | ui_screen_on_key_down | ui_screen | ret |
| 4bddf0 | ini_files_static_init | app_window | state |
| 4be060 | ini_read_string | app_window | state |
| 4c7a90 | ui_viper_button_copy | ui_viper_button | crash |
| 5299f0 | diet_result | town_tavern | state |
| 5516c0 | sprite_overlay_set_append | sprite_buildings_a | state |
| 553f10 | sprite_farm_overlays_resize | sprite_buildings_a | state |
| 55ffc0 | creature_soldier_on_sequence_end | creature_walker | ret |
| 5629d0 | creature_templates_append | creatures_a | state |
| 564410 | creature_bird_on_sequence_end | creatures_a | ret |
| 56ae30 | creature_ship_reset | creatures_a | ret |
| 56b980 | creature_ship_draw | creatures_a | crash |
| 5759b0 | creature_rain_draw | creatures_j | state |
| 577cb0 | creature_swordsman_on_sequence_end | creatures_s | ret |
| 579b80 | creature_effect_draw | creatures_s | crash |
| 585900 | sprite_overlays_step | gfx_frame_sets | ret |
| 591c50 | town_view_draw_shadows | ui_town_view_draw | state |
| 5a2da0 | ui_menu_bank_close | ui_menus_a | ret |
| 5a6530 | ui_menu_tavern_on_opened | ui_menus_b | ret |
| 5adb20 | ui_menu_shipyard_close | ui_menus_c | ret |
| 60bcda | battle_unit_avoid_box | battle_rules | hang |
| 617380 | ship_view_walk_path | ship_view | crash |

## Not emitted (29)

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
| 5c9d90 | ui_church_set_page | ui_church | held back |
