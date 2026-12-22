# OpenMare — port ledger

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py`. Headline: [`STATUS.md`](STATUS.md). Per function:
> `port-ledger.json`; the recorded verdicts and their keys: `port-evidence.tsv`.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7112 | 2,217,394 | 100.0 % |
| emitted as C | 7063 | 2,091,176 | 94.3 % |
| held back: retail's code runs | 49 | 126,218 | 5.7 % |
| no syntax tree from the decompiler | 0 | 0 | 0.0 % |
| reached by the corpus (retail coverage) | 4428 | 1,840,839 | 83.0 % |
| compared with retail in shadow | 1332 | 226,055 | 10.2 % |
| … clean | 1308 | 199,674 | 9.0 % |
| … diverged | 24 | 26,381 | 1.2 % |
| reached in shadow, never compared | 164 | 36,914 | 1.7 % |
| clean under replace | 2740 | 735,817 | 33.2 % |
| passes in the emulator (lockstep) | 3508 | 207,928 | 9.4 % |
| mismatches in the emulator | 16 | 4,150 | 0.2 % |
| unsupported by the emulator | 30 | 3,993 | 0.2 % |
| named in kb/ | 5761 | 2,000,130 | 90.2 % |
| with a doc line | 5761 | 2,000,130 | 90.2 % |
| `this` typed | 1906 | 755,847 | 34.1 % |

Coverage did not trap 833 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 1575, replace 0, emulator 3517.

| other code (not in the numbers above) | functions | code bytes | emitted | compared in shadow | … clean | clean under replace |
|---|---:|---:|---:|---:|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x630000) | 1621 | 172,088 | | | | |
| ddraw_Dll.dll (SGL renderer) | 2911 | 344,295 | 2721 | 252 | 251 | 388 |
| Archiver.dll | 895 | 81,417 | 863 | 104 | 104 | 125 |
| AIM.dll | 466 | 89,102 | 412 | 63 | 63 | 63 |
| Vto.dll | 724 | 69,142 | 693 | 2 | 2 | 3 |

## By module (`kb/modules.tsv`)

Counts of functions; KB = code bytes / 1000.

| module | KB | fns | emitted | held | reached | compared | clean | diverged | replace | emu | named | doc | this |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ui_player_list | 6 | 54 | 54 | 0 | 45 | 33 | 33 | 0 | 43 | 41 | 51 | 51 | 35 |
| engine_options | 2 | 17 | 17 | 0 | 9 | 0 | 0 | 0 | 9 | 15 | 12 | 12 | 0 |
| ui_autotrade_window | 24 | 42 | 41 | 1 | 20 | 7 | 7 | 0 | 6 | 27 | 22 | 22 | 9 |
| ui_letter_settings | 5 | 16 | 15 | 1 | 13 | 4 | 3 | 1 | 4 | 9 | 14 | 14 | 0 |
| ui_goods_chart | 3 | 40 | 40 | 0 | 26 | 20 | 20 | 0 | 23 | 35 | 38 | 38 | 6 |
| ui_citizen_stats | 3 | 19 | 19 | 0 | 12 | 3 | 3 | 0 | 5 | 13 | 18 | 18 | 9 |
| ui_convoy_create | 7 | 23 | 23 | 0 | 16 | 3 | 3 | 0 | 5 | 10 | 16 | 16 | 9 |
| ui_credits | 5 | 31 | 31 | 0 | 12 | 4 | 4 | 0 | 12 | 21 | 13 | 13 | 7 |
| ui_crew_transfer | 6 | 16 | 16 | 0 | 12 | 2 | 2 | 0 | 4 | 7 | 13 | 13 | 7 |
| debug_window | 48 | 129 | 129 | 0 | 3 | 2 | 2 | 0 | 2 | 33 | 34 | 34 | 2 |
| ui_dialog_parchment | 9 | 35 | 35 | 0 | 26 | 12 | 12 | 0 | 16 | 24 | 34 | 34 | 12 |
| debug_dialogs | 9 | 59 | 59 | 0 | 6 | 4 | 4 | 0 | 3 | 46 | 18 | 18 | 2 |
| ui_text_box | 2 | 16 | 16 | 0 | 9 | 7 | 7 | 0 | 9 | 13 | 13 | 13 | 5 |
| ui_game_over | 6 | 30 | 30 | 0 | 15 | 6 | 6 | 0 | 10 | 18 | 25 | 25 | 11 |
| ui_game_screen | 45 | 64 | 60 | 4 | 45 | 11 | 11 | 0 | 30 | 14 | 51 | 51 | 10 |
| ui_multiplayer_lobby | 3 | 15 | 14 | 1 | 5 | 3 | 3 | 0 | 4 | 9 | 14 | 14 | 6 |
| ui_title_screen | 4 | 16 | 16 | 0 | 10 | 5 | 5 | 0 | 10 | 10 | 16 | 16 | 6 |
| ui_campaign_screen | 6 | 26 | 26 | 0 | 17 | 5 | 5 | 0 | 11 | 14 | 20 | 20 | 7 |
| ui_load_screen | 22 | 51 | 48 | 3 | 25 | 8 | 8 | 0 | 22 | 24 | 41 | 41 | 14 |
| ui_menu_screens | 40 | 79 | 76 | 3 | 11 | 4 | 3 | 1 | 9 | 17 | 33 | 33 | 9 |
| ui_menu_base | 4 | 41 | 41 | 0 | 29 | 18 | 18 | 0 | 26 | 32 | 41 | 41 | 10 |
| sound_manager | 11 | 44 | 44 | 0 | 34 | 10 | 10 | 0 | 28 | 20 | 38 | 38 | 0 |
| nav | 18 | 28 | 28 | 0 | 22 | 5 | 4 | 1 | 17 | 8 | 26 | 26 | 0 |
| ui_nav_map | 39 | 38 | 38 | 0 | 30 | 5 | 5 | 0 | 11 | 7 | 35 | 35 | 8 |
| ui_nav_map_info | 42 | 52 | 52 | 0 | 44 | 12 | 12 | 0 | 11 | 19 | 46 | 46 | 11 |
| ui_options_screen | 16 | 26 | 25 | 1 | 16 | 8 | 7 | 1 | 12 | 17 | 26 | 26 | 6 |
| ui_scrollbar_parchment | 10 | 58 | 58 | 0 | 44 | 18 | 17 | 1 | 29 | 29 | 53 | 53 | 12 |
| app_main | 8 | 38 | 37 | 1 | 21 | 7 | 6 | 1 | 19 | 22 | 29 | 29 | 0 |
| ui_event_window | 24 | 44 | 42 | 2 | 32 | 11 | 10 | 1 | 21 | 19 | 37 | 37 | 7 |
| building_animation | 5 | 27 | 27 | 0 | 24 | 15 | 15 | 0 | 17 | 18 | 24 | 24 | 0 |
| ui_sea_map | 13 | 53 | 53 | 0 | 40 | 15 | 15 | 0 | 23 | 25 | 46 | 46 | 11 |
| ui_autoroute_file | 12 | 27 | 27 | 0 | 16 | 5 | 5 | 0 | 5 | 10 | 20 | 20 | 8 |
| ui_ship_list | 24 | 56 | 55 | 1 | 33 | 4 | 4 | 0 | 8 | 20 | 40 | 40 | 10 |
| ui_side_menu_build | 14 | 25 | 24 | 1 | 21 | 6 | 6 | 0 | 7 | 13 | 24 | 24 | 12 |
| ui_side_menu_info | 43 | 30 | 30 | 0 | 21 | 4 | 3 | 1 | 8 | 7 | 26 | 26 | 12 |
| ui_side_menu_ship | 59 | 95 | 94 | 1 | 71 | 13 | 13 | 0 | 16 | 16 | 43 | 43 | 15 |
| ui_side_menu_statistics | 5 | 23 | 23 | 0 | 17 | 6 | 6 | 0 | 8 | 15 | 22 | 22 | 11 |
| ui_new_game_screen | 15 | 24 | 23 | 1 | 13 | 6 | 6 | 0 | 11 | 13 | 19 | 19 | 8 |
| ui_start_town_screen | 10 | 38 | 38 | 0 | 12 | 7 | 7 | 0 | 13 | 20 | 28 | 28 | 7 |
| ui_statistics_chart | 37 | 44 | 44 | 0 | 32 | 5 | 5 | 0 | 9 | 17 | 27 | 27 | 12 |
| ui_trade_window | 19 | 42 | 41 | 1 | 29 | 12 | 12 | 0 | 23 | 22 | 23 | 23 | 10 |
| ui_tutorial_screen | 7 | 29 | 29 | 0 | 18 | 7 | 7 | 0 | 10 | 16 | 26 | 26 | 13 |
| gfx_animation | 8 | 61 | 61 | 0 | 33 | 14 | 13 | 1 | 31 | 42 | 35 | 35 | 9 |
| ui_buttons_basic | 6 | 74 | 74 | 0 | 27 | 13 | 13 | 0 | 23 | 47 | 54 | 54 | 18 |
| ui_texture_button | 3 | 29 | 29 | 0 | 3 | 3 | 3 | 0 | 3 | 17 | 15 | 15 | 0 |
| ui_view | 5 | 89 | 89 | 0 | 51 | 33 | 33 | 0 | 49 | 62 | 76 | 76 | 34 |
| gfx_texture_cache | 7 | 53 | 53 | 0 | 22 | 13 | 13 | 0 | 19 | 37 | 31 | 31 | 0 |
| ui_screen | 15 | 101 | 101 | 0 | 53 | 20 | 18 | 2 | 43 | 65 | 80 | 80 | 26 |
| ui_screen_list | 4 | 49 | 49 | 0 | 28 | 13 | 13 | 0 | 27 | 33 | 37 | 37 | 0 |
| sgl_import | 7 | 228 | 228 | 0 | 65 | 55 | 55 | 0 | 60 | 183 | 195 | 195 | 5 |
| engine_boot | 8 | 93 | 91 | 2 | 42 | 30 | 30 | 0 | 42 | 67 | 75 | 75 | 8 |
| app_window | 12 | 81 | 81 | 0 | 35 | 11 | 9 | 2 | 42 | 48 | 53 | 53 | 0 |
| gfx_font | 12 | 56 | 56 | 0 | 10 | 9 | 8 | 1 | 10 | 37 | 36 | 36 | 3 |
| sound_effects | 2 | 18 | 18 | 0 | 9 | 6 | 6 | 0 | 9 | 18 | 14 | 14 | 0 |
| ui_status_bar | 8 | 70 | 70 | 0 | 29 | 17 | 17 | 0 | 29 | 51 | 54 | 54 | 6 |
| ui_viper_button | 5 | 31 | 31 | 0 | 24 | 14 | 14 | 0 | 21 | 17 | 29 | 29 | 0 |
| ui_viper_edit | 12 | 96 | 96 | 0 | 31 | 16 | 16 | 0 | 30 | 68 | 61 | 61 | 24 |
| ui_viper_list | 17 | 95 | 95 | 0 | 10 | 8 | 8 | 0 | 10 | 54 | 46 | 46 | 14 |
| ui_viper_slider | 10 | 64 | 64 | 0 | 22 | 13 | 13 | 0 | 20 | 44 | 44 | 44 | 14 |
| ui_viper_text | 5 | 44 | 44 | 0 | 27 | 20 | 20 | 0 | 26 | 33 | 30 | 30 | 9 |
| econ_businesses | 6 | 15 | 15 | 0 | 12 | 6 | 6 | 0 | 2 | 7 | 9 | 9 | 11 |
| trade_route | 6 | 18 | 18 | 0 | 12 | 2 | 2 | 0 | 6 | 5 | 14 | 14 | 13 |
| chronicle | 7 | 35 | 34 | 1 | 22 | 5 | 5 | 0 | 9 | 11 | 19 | 19 | 21 |
| sched | 13 | 45 | 45 | 0 | 37 | 7 | 7 | 0 | 16 | 15 | 36 | 36 | 35 |
| sched_events_town | 18 | 27 | 26 | 1 | 20 | 2 | 2 | 0 | 10 | 5 | 24 | 24 | 6 |
| sched_events_siege | 20 | 20 | 18 | 2 | 15 | 0 | 0 | 0 | 7 | 0 | 18 | 18 | 2 |
| sched_events_merchant | 33 | 32 | 29 | 3 | 29 | 0 | 0 | 0 | 4 | 0 | 31 | 31 | 6 |
| mission_script | 24 | 1 | 0 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 1 | 1 | 0 |
| sched_chain | 3 | 44 | 44 | 0 | 28 | 9 | 9 | 0 | 15 | 27 | 15 | 15 | 22 |
| merchant | 21 | 82 | 82 | 0 | 71 | 10 | 10 | 0 | 39 | 32 | 73 | 73 | 64 |
| town_map | 18 | 41 | 41 | 0 | 36 | 3 | 3 | 0 | 27 | 3 | 9 | 9 | 0 |
| captain | 3 | 17 | 17 | 0 | 16 | 1 | 1 | 0 | 10 | 7 | 15 | 15 | 6 |
| office | 10 | 27 | 27 | 0 | 25 | 6 | 6 | 0 | 16 | 16 | 24 | 24 | 23 |
| convoy | 11 | 26 | 26 | 0 | 22 | 3 | 3 | 0 | 14 | 10 | 16 | 16 | 15 |
| ships | 41 | 76 | 76 | 0 | 64 | 11 | 11 | 0 | 34 | 23 | 59 | 59 | 62 |
| town_production | 11 | 39 | 39 | 0 | 39 | 4 | 4 | 0 | 39 | 5 | 30 | 30 | 24 |
| mission_file | 2 | 13 | 13 | 0 | 9 | 3 | 3 | 0 | 10 | 7 | 10 | 10 | 0 |
| names | 7 | 31 | 31 | 0 | 22 | 7 | 7 | 0 | 20 | 10 | 16 | 16 | 18 |
| pirate_nest | 11 | 34 | 34 | 0 | 27 | 0 | 0 | 0 | 13 | 4 | 22 | 22 | 0 |
| ship | 10 | 39 | 39 | 0 | 34 | 11 | 11 | 0 | 25 | 19 | 31 | 31 | 25 |
| ship_ai | 7 | 27 | 27 | 0 | 26 | 9 | 9 | 0 | 18 | 10 | 23 | 23 | 17 |
| letter_rec | 1 | 8 | 8 | 0 | 8 | 1 | 1 | 0 | 7 | 1 | 8 | 8 | 5 |
| town | 16 | 46 | 46 | 0 | 36 | 8 | 8 | 0 | 28 | 16 | 40 | 40 | 25 |
| town_buildings | 28 | 50 | 50 | 0 | 40 | 5 | 5 | 0 | 21 | 5 | 47 | 47 | 31 |
| town_tavern | 16 | 48 | 46 | 2 | 44 | 13 | 13 | 0 | 22 | 24 | 42 | 42 | 34 |
| town_shipyard | 7 | 21 | 21 | 0 | 18 | 4 | 4 | 0 | 10 | 6 | 19 | 19 | 17 |
| expedition | 9 | 17 | 17 | 0 | 14 | 0 | 0 | 0 | 4 | 4 | 16 | 16 | 0 |
| econ_price | 6 | 18 | 18 | 0 | 14 | 2 | 2 | 0 | 8 | 11 | 15 | 15 | 6 |
| game_world | 20 | 57 | 57 | 0 | 35 | 5 | 5 | 0 | 24 | 18 | 55 | 55 | 34 |
| merchant_known_towns | 4 | 30 | 30 | 0 | 24 | 4 | 4 | 0 | 18 | 16 | 28 | 28 | 0 |
| op_handlers | 58 | 185 | 185 | 0 | 92 | 7 | 5 | 2 | 29 | 38 | 132 | 132 | 1 |
| net_queue | 23 | 55 | 55 | 0 | 35 | 11 | 9 | 2 | 27 | 22 | 52 | 52 | 18 |
| save_game | 10 | 36 | 36 | 0 | 14 | 6 | 6 | 0 | 13 | 15 | 30 | 30 | 15 |
| archive_file | 8 | 43 | 43 | 0 | 34 | 16 | 16 | 0 | 34 | 26 | 36 | 36 | 7 |
| sprite_base | 12 | 97 | 97 | 0 | 75 | 36 | 36 | 0 | 59 | 63 | 81 | 81 | 24 |
| sprite_buildings_a | 23 | 268 | 268 | 0 | 178 | 66 | 66 | 0 | 120 | 172 | 228 | 228 | 65 |
| creature_base | 13 | 78 | 78 | 0 | 59 | 26 | 26 | 0 | 55 | 44 | 60 | 60 | 13 |
| creature_walker | 26 | 59 | 59 | 0 | 40 | 8 | 8 | 0 | 33 | 21 | 49 | 49 | 7 |
| creatures_a | 47 | 328 | 328 | 0 | 208 | 61 | 61 | 0 | 154 | 198 | 305 | 305 | 93 |
| creatures_j | 29 | 213 | 213 | 0 | 114 | 26 | 26 | 0 | 65 | 126 | 194 | 194 | 64 |
| creatures_s | 38 | 197 | 197 | 0 | 126 | 33 | 33 | 0 | 76 | 110 | 184 | 184 | 69 |
| sprite_buildings_b | 17 | 241 | 241 | 0 | 156 | 46 | 46 | 0 | 153 | 157 | 212 | 212 | 72 |
| gfx_frame_sets | 7 | 63 | 62 | 1 | 46 | 10 | 9 | 1 | 38 | 29 | 47 | 47 | 0 |
| ui_town_view | 42 | 78 | 77 | 1 | 60 | 15 | 14 | 1 | 47 | 18 | 74 | 74 | 10 |
| ui_town_view_draw | 43 | 90 | 90 | 0 | 68 | 21 | 19 | 2 | 51 | 16 | 81 | 81 | 5 |
| ui_town_map | 5 | 36 | 36 | 0 | 26 | 13 | 13 | 0 | 23 | 20 | 35 | 35 | 8 |
| water_ripple | 9 | 26 | 26 | 0 | 11 | 4 | 4 | 0 | 10 | 8 | 18 | 18 | 0 |
| ui_menus_a | 24 | 115 | 114 | 1 | 98 | 24 | 23 | 1 | 39 | 49 | 115 | 115 | 48 |
| ui_menus_b | 21 | 100 | 99 | 1 | 83 | 13 | 13 | 0 | 20 | 36 | 98 | 98 | 30 |
| ui_menus_c | 20 | 80 | 79 | 1 | 70 | 16 | 16 | 0 | 20 | 33 | 80 | 80 | 30 |
| ui_arsenal | 9 | 31 | 31 | 0 | 26 | 2 | 2 | 0 | 5 | 16 | 30 | 30 | 19 |
| ui_bank | 17 | 33 | 33 | 0 | 27 | 7 | 6 | 1 | 16 | 8 | 33 | 33 | 10 |
| ui_town_info | 6 | 24 | 24 | 0 | 19 | 4 | 4 | 0 | 5 | 17 | 24 | 24 | 15 |
| ui_expedition | 14 | 36 | 36 | 0 | 28 | 6 | 6 | 0 | 8 | 22 | 36 | 36 | 17 |
| ui_rival_office | 12 | 23 | 23 | 0 | 18 | 4 | 4 | 0 | 6 | 15 | 23 | 23 | 10 |
| ui_guild | 38 | 49 | 48 | 1 | 28 | 3 | 3 | 0 | 6 | 17 | 47 | 47 | 11 |
| ui_church | 15 | 41 | 41 | 0 | 27 | 6 | 6 | 0 | 8 | 23 | 39 | 39 | 17 |
| ui_tavern | 51 | 51 | 49 | 2 | 44 | 5 | 5 | 0 | 7 | 13 | 51 | 51 | 11 |
| ui_office | 22 | 36 | 35 | 1 | 25 | 4 | 4 | 0 | 6 | 14 | 33 | 33 | 10 |
| ui_market_hall | 7 | 32 | 32 | 0 | 21 | 4 | 4 | 0 | 5 | 17 | 32 | 32 | 15 |
| ui_town_hall | 40 | 32 | 28 | 4 | 28 | 0 | 0 | 0 | 2 | 10 | 30 | 30 | 10 |
| ui_loading_shed | 9 | 19 | 19 | 0 | 11 | 0 | 0 | 0 | 2 | 8 | 19 | 19 | 10 |
| ui_weapon_smith | 13 | 47 | 47 | 0 | 24 | 7 | 7 | 0 | 9 | 30 | 46 | 46 | 23 |
| ui_town_gate | 19 | 33 | 33 | 0 | 22 | 0 | 0 | 0 | 2 | 7 | 32 | 32 | 11 |
| ui_shipyard | 33 | 37 | 37 | 0 | 31 | 6 | 6 | 0 | 6 | 13 | 36 | 36 | 11 |
| battle | 29 | 27 | 27 | 0 | 20 | 2 | 2 | 0 | 1 | 5 | 27 | 27 | 4 |
| battle_sea | 22 | 17 | 17 | 0 | 14 | 0 | 0 | 0 | 0 | 3 | 17 | 17 | 3 |
| battle_rules | 27 | 18 | 17 | 1 | 16 | 1 | 1 | 0 | 0 | 2 | 18 | 18 | 5 |
| battle_orders | 17 | 47 | 47 | 0 | 34 | 8 | 8 | 0 | 12 | 12 | 45 | 45 | 26 |
| ship_view | 24 | 29 | 29 | 0 | 22 | 6 | 6 | 0 | 19 | 6 | 27 | 27 | 7 |
| battle_unit | 34 | 37 | 37 | 0 | 29 | 5 | 5 | 0 | 8 | 13 | 35 | 35 | 21 |
| battle_unit_move | 25 | 18 | 18 | 0 | 16 | 3 | 3 | 0 | 2 | 5 | 16 | 16 | 4 |
| siege | 31 | 28 | 27 | 1 | 25 | 0 | 0 | 0 | 0 | 6 | 26 | 26 | 14 |
| siege_paths | 5 | 3 | 3 | 0 | 3 | 0 | 0 | 0 | 0 | 0 | 3 | 3 | 2 |

## Diverged in shadow (24)

| va | function | module | class |
|---|---|---|---|
| 409e90 | ui_letter_settings_load | ui_letter_settings | state |
| 4406a0 | sub_4406A0 | ui_menu_screens | state |
| 446f20 | nav_snap_to_water | nav | state |
| 45e920 | ui_options_draw | ui_options_screen | state |
| 460ef0 | ui_scrollbar_p2_place | ui_scrollbar_parchment | state |
| 464c80 | ui_viper_button_b_draw | app_main | crash |
| 465ba0 | ui_picture_draw | ui_event_window | ret |
| 47c9b0 | ui_menu_info_load | ui_side_menu_info | state |
| 4ad530 | anim2d_draw_at_origin | gfx_animation | crash |
| 4b6650 | ui_screen_on_mouse_move | ui_screen | crash |
| 4b6b80 | ui_screen_on_key_down | ui_screen | ret |
| 4bddf0 | ini_files_static_init | app_window | state |
| 4be680 | ini_parse_file | app_window | state |
| 4c1230 | gfx_font_load | gfx_font | state |
| 53f8b0 | op_diet_schedule | op_handlers | state |
| 5434e0 | op_world_reset | op_handlers | state |
| 544e50 | new_game_submit_ops | net_queue | state |
| 545f50 | town_new_buildings | net_queue | crash |
| 585900 | sprite_overlays_step | gfx_frame_sets | ret |
| 58f4e0 | town_view_update_weather | ui_town_view | state |
| 5928a0 | town_view_create_variant | ui_town_view_draw | ret |
| 595ca0 | town_view_place_citizens | ui_town_view_draw | crash |
| 59fdc0 | ui_menu_bath_draw | ui_menus_a | ret |
| 5b2a20 | ui_bank_open | ui_bank | state |

## Not emitted (49)

| va | function | module | why |
|---|---|---|---|
| 403720 | ui_autotrade_load | ui_autotrade_window | held back |
| 409510 | ui_letter_settings_close | ui_letter_settings | held back |
| 425ee0 | sub_425EE0 | ui_game_screen | held back |
| 429a40 | ui_game_screen_enter_game | ui_game_screen | held back |
| 429fe0 | ui_game_screen_layout | ui_game_screen | held back |
| 42c770 | ui_game_screen_switch_music | ui_game_screen | held back |
| 42dec0 | ui_multiplayer_lobby_load | ui_multiplayer_lobby | held back |
| 431790 | ui_load_load | ui_load_screen | held back |
| 4335b0 | ui_load_start_game | ui_load_screen | held back |
| 434d30 | ui_map_choice_load | ui_load_screen | held back |
| 43a2a0 | ui_menu_tick_page | ui_menu_screens | held back |
| 43f290 | sub_43F290 | ui_menu_screens | held back |
| 43f2b0 | sub_43F2B0 | ui_menu_screens | held back |
| 45ce70 | ui_options_load | ui_options_screen | held back |
| 463240 | app_init_instance | app_main | held back |
| 469700 | ui_event_window_flush_queue | ui_event_window | held back |
| 469af0 | ui_event_window_start | ui_event_window | held back |
| 4749c0 | ui_ship_list_sub_clip | ui_ship_list | held back |
| 47b3c0 | ui_menu_build_select | ui_side_menu_build | held back |
| 488600 | ui_menu_ship_load | ui_side_menu_ship | held back |
| 497130 | ui_new_game_load | ui_new_game_screen | held back |
| 4a6ce0 | ui_trade_window_load | ui_trade_window | held back |
| 4bd200 | sub_4BD200 | engine_boot | held back |
| 4bd230 | sub_4BD230 | engine_boot | held back |
| 4d7b10 | sub_4D7B10 | chronicle | held back |
| 4dbbd0 | sched_run_diet | sched_events_town | held back |
| 4e09d4 | sched_run_hanse_measure | sched_events_siege | held back |
| 4e23a4 | sched_run_feast | sched_events_siege | held back |
| 4e7c74 | sched_run_wedding | sched_events_merchant | held back |
| 4eafe4 | sched_run_alderman_mission | sched_events_merchant | held back |
| 4ec354 | sched_alderman_mission_success | sched_events_merchant | held back |
| 4ecf64 | mission_script_run | mission_script | held back |
| 527d40 | town_consume_goods | town_tavern | held back |
| 528e60 | town_mayor_election | town_tavern | held back |
| 585800 | sub_585800 | gfx_frame_sets | held back |
| 58ff40 | sub_58FF40 | ui_town_view | held back |
| 59fff0 | ui_menu_bath_render_slide_image | ui_menus_a | held back |
| 5a7e60 | ui_menu_warehouse_draw | ui_menus_b | held back |
| 5ae540 | ui_menu_dwelling_draw | ui_menus_c | held back |
| 5c1b00 | ui_guild_draw_auctions | ui_guild | held back |
| 5cd540 | ui_tavern_tick | ui_tavern | held back |
| 5d21a0 | ui_tavern_draw_burglar_result | ui_tavern | held back |
| 5dbcd0 | ui_office_draw_move | ui_office | held back |
| 5e1a10 | ui_town_hall_draw_outrigger | ui_town_hall | held back |
| 5e29c0 | ui_town_hall_draw_town_info | ui_town_hall | held back |
| 5e39f0 | ui_town_hall_draw_hanse_info | ui_town_hall | held back |
| 5e4160 | ui_town_hall_draw_council | ui_town_hall | held back |
| 60d299 | battle_finish | battle_rules | held back |
| 629c60 | siege_start | siege | held back |
