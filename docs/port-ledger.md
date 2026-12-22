# OpenMare — port ledger

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py`. Headline: [`STATUS.md`](STATUS.md). Per function:
> `port-ledger.json`; the recorded verdicts and their keys: `port-evidence.tsv`.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7232 | 2,250,461 | 100.0 % |
| emitted as C | 7110 | 2,217,723 | 98.5 % |
| held back: retail's code runs | 122 | 32,738 | 1.5 % |
| no syntax tree from the decompiler | 0 | 0 | 0.0 % |
| reached by the corpus (retail coverage) | 4515 | 1,870,305 | 83.1 % |
| compared with retail in shadow | 2369 | 798,283 | 35.5 % |
| … clean | 2354 | 783,288 | 34.8 % |
| … diverged | 15 | 14,995 | 0.7 % |
| reached in shadow, never compared | 608 | 247,836 | 11.0 % |
| clean under replace | 4329 | 1,671,121 | 74.3 % |
| passes in the emulator (lockstep) | 6787 | 1,823,300 | 81.0 % |
| mismatches in the emulator | 83 | 134,837 | 6.0 % |
| unsupported by the emulator | 74 | 117,103 | 5.2 % |
| named in kb/ | 5861 | 2,032,101 | 90.3 % |
| with a doc line | 5861 | 2,032,101 | 90.3 % |
| `this` typed | 1952 | 774,341 | 34.4 % |

Coverage did not trap 849 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 274, replace 88, emulator 267.

| other code (not in the numbers above) | functions | code bytes | emitted | compared in shadow | … clean | clean under replace |
|---|---:|---:|---:|---:|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x638a16) | 1500 | 139,277 | | | | |
| ddraw_Dll.dll (SGL renderer) | 2912 | 344,952 | 1275 | 252 | 251 | 393 |
| Archiver.dll | 895 | 79,608 | 228 | 104 | 104 | 125 |
| AIM.dll | 466 | 89,190 | 247 | 65 | 65 | 67 |
| Vto.dll | 723 | 68,072 | 14 | 4 | 4 | 12 |

## By module (`kb/modules.tsv`)

Counts of functions; KB = code bytes / 1000.

| module | KB | fns | emitted | held | reached | compared | clean | diverged | replace | emu | named | doc | this |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ui_player_list | 6 | 54 | 54 | 0 | 45 | 40 | 40 | 0 | 45 | 54 | 51 | 51 | 35 |
| engine_options | 2 | 17 | 17 | 0 | 9 | 0 | 0 | 0 | 9 | 17 | 12 | 12 | 0 |
| ui_autotrade_window | 24 | 42 | 42 | 0 | 20 | 8 | 8 | 0 | 20 | 41 | 22 | 22 | 9 |
| ui_letter_settings | 5 | 16 | 16 | 0 | 13 | 4 | 3 | 1 | 13 | 16 | 14 | 14 | 0 |
| ui_goods_chart | 3 | 40 | 40 | 0 | 26 | 21 | 21 | 0 | 25 | 40 | 38 | 38 | 6 |
| ui_citizen_stats | 3 | 19 | 19 | 0 | 12 | 4 | 4 | 0 | 8 | 19 | 18 | 18 | 9 |
| ui_convoy_create | 7 | 23 | 23 | 0 | 16 | 12 | 12 | 0 | 17 | 23 | 16 | 16 | 9 |
| ui_credits | 5 | 31 | 31 | 0 | 12 | 4 | 4 | 0 | 12 | 31 | 13 | 13 | 7 |
| ui_crew_transfer | 6 | 16 | 16 | 0 | 12 | 3 | 3 | 0 | 11 | 16 | 13 | 13 | 7 |
| debug_window | 48 | 129 | 129 | 0 | 3 | 3 | 3 | 0 | 4 | 33 | 34 | 34 | 2 |
| ui_dialog_parchment | 9 | 35 | 35 | 0 | 26 | 17 | 17 | 0 | 25 | 35 | 34 | 34 | 12 |
| debug_dialogs | 9 | 59 | 59 | 0 | 6 | 5 | 5 | 0 | 7 | 59 | 18 | 18 | 2 |
| ui_text_box | 2 | 16 | 16 | 0 | 9 | 9 | 9 | 0 | 9 | 16 | 13 | 13 | 5 |
| ui_game_over | 6 | 30 | 30 | 0 | 15 | 6 | 6 | 0 | 10 | 30 | 25 | 25 | 11 |
| ui_game_screen | 45 | 64 | 63 | 1 | 45 | 25 | 25 | 0 | 44 | 58 | 51 | 51 | 10 |
| ui_multiplayer_lobby | 3 | 15 | 15 | 0 | 5 | 3 | 3 | 0 | 5 | 15 | 14 | 14 | 6 |
| ui_title_screen | 4 | 16 | 16 | 0 | 10 | 6 | 6 | 0 | 10 | 15 | 16 | 16 | 6 |
| ui_campaign_screen | 6 | 26 | 26 | 0 | 17 | 8 | 8 | 0 | 17 | 26 | 20 | 20 | 7 |
| ui_load_screen | 22 | 51 | 51 | 0 | 25 | 10 | 10 | 0 | 25 | 50 | 41 | 41 | 14 |
| ui_menu_screens | 40 | 79 | 78 | 1 | 11 | 3 | 3 | 0 | 33 | 73 | 33 | 33 | 9 |
| ui_menu_base | 4 | 41 | 41 | 0 | 29 | 25 | 25 | 0 | 29 | 41 | 41 | 41 | 10 |
| sound_manager | 11 | 44 | 44 | 0 | 34 | 23 | 23 | 0 | 33 | 44 | 38 | 38 | 0 |
| nav | 18 | 28 | 28 | 0 | 22 | 15 | 15 | 0 | 22 | 26 | 26 | 26 | 0 |
| ui_nav_map | 39 | 38 | 38 | 0 | 30 | 23 | 23 | 0 | 29 | 35 | 35 | 35 | 8 |
| ui_nav_map_info | 42 | 52 | 52 | 0 | 44 | 29 | 29 | 0 | 41 | 19 | 46 | 46 | 11 |
| ui_options_screen | 16 | 26 | 26 | 0 | 16 | 7 | 7 | 0 | 15 | 24 | 26 | 26 | 6 |
| ui_scrollbar_parchment | 10 | 58 | 58 | 0 | 44 | 26 | 25 | 1 | 42 | 57 | 53 | 53 | 12 |
| app_main | 8 | 38 | 38 | 0 | 21 | 8 | 8 | 0 | 21 | 37 | 29 | 29 | 0 |
| ui_event_window | 24 | 44 | 44 | 0 | 32 | 22 | 20 | 2 | 33 | 42 | 37 | 37 | 7 |
| building_animation | 5 | 27 | 27 | 0 | 24 | 22 | 22 | 0 | 24 | 27 | 24 | 24 | 0 |
| ui_sea_map | 13 | 53 | 53 | 0 | 40 | 24 | 24 | 0 | 40 | 53 | 46 | 46 | 11 |
| ui_autoroute_file | 12 | 27 | 27 | 0 | 16 | 5 | 5 | 0 | 16 | 27 | 20 | 20 | 8 |
| ui_ship_list | 24 | 56 | 56 | 0 | 33 | 13 | 13 | 0 | 30 | 52 | 40 | 40 | 10 |
| ui_side_menu_build | 14 | 25 | 25 | 0 | 21 | 6 | 6 | 0 | 21 | 23 | 24 | 24 | 12 |
| ui_side_menu_info | 43 | 30 | 30 | 0 | 21 | 6 | 5 | 1 | 21 | 27 | 26 | 26 | 12 |
| ui_side_menu_ship | 59 | 95 | 95 | 0 | 71 | 50 | 50 | 0 | 68 | 87 | 43 | 43 | 15 |
| ui_side_menu_statistics | 5 | 23 | 23 | 0 | 17 | 6 | 6 | 0 | 10 | 23 | 22 | 22 | 11 |
| ui_new_game_screen | 15 | 24 | 24 | 0 | 13 | 4 | 4 | 0 | 13 | 23 | 19 | 19 | 8 |
| ui_start_town_screen | 10 | 38 | 38 | 0 | 12 | 8 | 8 | 0 | 13 | 37 | 28 | 28 | 7 |
| ui_statistics_chart | 37 | 44 | 44 | 0 | 32 | 7 | 7 | 0 | 12 | 39 | 27 | 27 | 12 |
| ui_trade_window | 19 | 42 | 42 | 0 | 29 | 22 | 22 | 0 | 30 | 41 | 23 | 23 | 10 |
| ui_tutorial_screen | 7 | 29 | 29 | 0 | 18 | 7 | 7 | 0 | 18 | 28 | 26 | 26 | 13 |
| gfx_animation | 8 | 61 | 61 | 0 | 33 | 24 | 24 | 0 | 33 | 61 | 35 | 35 | 9 |
| ui_buttons_basic | 6 | 74 | 74 | 0 | 27 | 21 | 21 | 0 | 28 | 74 | 54 | 54 | 18 |
| ui_texture_button | 3 | 29 | 29 | 0 | 3 | 3 | 3 | 0 | 3 | 29 | 15 | 15 | 0 |
| ui_view | 5 | 89 | 89 | 0 | 51 | 47 | 47 | 0 | 51 | 88 | 76 | 76 | 34 |
| gfx_texture_cache | 7 | 53 | 53 | 0 | 22 | 13 | 13 | 0 | 23 | 53 | 31 | 31 | 0 |
| ui_screen | 15 | 101 | 101 | 0 | 53 | 40 | 39 | 1 | 51 | 101 | 80 | 80 | 26 |
| ui_screen_list | 4 | 49 | 49 | 0 | 28 | 16 | 16 | 0 | 27 | 49 | 37 | 37 | 0 |
| sgl_import | 7 | 228 | 228 | 0 | 65 | 57 | 57 | 0 | 64 | 227 | 195 | 195 | 5 |
| engine_boot | 8 | 93 | 91 | 2 | 42 | 33 | 33 | 0 | 42 | 90 | 75 | 75 | 8 |
| app_window | 12 | 81 | 81 | 0 | 35 | 17 | 15 | 2 | 43 | 80 | 53 | 53 | 0 |
| gfx_font | 12 | 56 | 56 | 0 | 10 | 9 | 8 | 1 | 10 | 56 | 36 | 36 | 3 |
| sound_effects | 2 | 18 | 18 | 0 | 9 | 6 | 6 | 0 | 9 | 18 | 14 | 14 | 0 |
| ui_status_bar | 8 | 70 | 70 | 0 | 29 | 25 | 25 | 0 | 30 | 69 | 54 | 54 | 6 |
| ui_viper_button | 5 | 31 | 31 | 0 | 24 | 22 | 22 | 0 | 24 | 29 | 29 | 29 | 0 |
| ui_viper_edit | 12 | 96 | 96 | 0 | 31 | 21 | 21 | 0 | 31 | 96 | 61 | 61 | 24 |
| ui_viper_list | 17 | 95 | 95 | 0 | 10 | 8 | 8 | 0 | 10 | 94 | 46 | 46 | 14 |
| ui_viper_slider | 10 | 64 | 64 | 0 | 22 | 12 | 12 | 0 | 22 | 64 | 44 | 44 | 14 |
| ui_viper_text | 5 | 44 | 44 | 0 | 27 | 21 | 21 | 0 | 27 | 44 | 30 | 30 | 9 |
| econ_businesses | 6 | 15 | 15 | 0 | 12 | 10 | 10 | 0 | 12 | 14 | 9 | 9 | 11 |
| trade_route | 6 | 18 | 18 | 0 | 12 | 2 | 2 | 0 | 11 | 18 | 14 | 14 | 13 |
| chronicle | 7 | 35 | 35 | 0 | 22 | 8 | 8 | 0 | 19 | 33 | 19 | 19 | 21 |
| sched | 13 | 45 | 45 | 0 | 37 | 8 | 8 | 0 | 35 | 44 | 36 | 36 | 35 |
| sched_events_town | 18 | 27 | 27 | 0 | 20 | 8 | 8 | 0 | 20 | 24 | 24 | 24 | 6 |
| sched_events_siege | 20 | 20 | 20 | 0 | 15 | 8 | 8 | 0 | 14 | 20 | 18 | 18 | 2 |
| sched_events_merchant | 33 | 32 | 32 | 0 | 29 | 6 | 6 | 0 | 16 | 32 | 31 | 31 | 6 |
| mission_script | 24 | 1 | 1 | 0 | 1 | 1 | 1 | 0 | 1 | 1 | 1 | 1 | 0 |
| sched_chain | 3 | 44 | 44 | 0 | 28 | 12 | 12 | 0 | 23 | 44 | 15 | 15 | 22 |
| merchant | 21 | 82 | 82 | 0 | 71 | 20 | 20 | 0 | 58 | 80 | 73 | 73 | 64 |
| town_map | 18 | 41 | 41 | 0 | 36 | 6 | 6 | 0 | 32 | 40 | 9 | 9 | 0 |
| captain | 3 | 17 | 17 | 0 | 16 | 3 | 3 | 0 | 11 | 17 | 15 | 15 | 6 |
| office | 10 | 27 | 27 | 0 | 25 | 10 | 10 | 0 | 22 | 26 | 24 | 24 | 23 |
| convoy | 11 | 26 | 26 | 0 | 22 | 11 | 11 | 0 | 21 | 26 | 16 | 16 | 15 |
| ships | 41 | 76 | 76 | 0 | 64 | 34 | 34 | 0 | 58 | 76 | 59 | 59 | 62 |
| town_production | 11 | 39 | 39 | 0 | 39 | 29 | 29 | 0 | 39 | 38 | 30 | 30 | 24 |
| mission_file | 2 | 13 | 13 | 0 | 9 | 4 | 4 | 0 | 10 | 13 | 10 | 10 | 0 |
| names | 7 | 31 | 31 | 0 | 22 | 9 | 9 | 0 | 22 | 30 | 16 | 16 | 18 |
| pirate_nest | 11 | 34 | 34 | 0 | 27 | 4 | 4 | 0 | 23 | 33 | 22 | 22 | 0 |
| ship | 10 | 39 | 39 | 0 | 34 | 18 | 18 | 0 | 34 | 39 | 31 | 31 | 25 |
| ship_ai | 7 | 27 | 27 | 0 | 26 | 20 | 20 | 0 | 24 | 27 | 23 | 23 | 17 |
| letter_rec | 1 | 8 | 8 | 0 | 8 | 4 | 4 | 0 | 8 | 8 | 8 | 8 | 5 |
| town | 16 | 46 | 46 | 0 | 36 | 18 | 18 | 0 | 33 | 45 | 40 | 40 | 25 |
| town_buildings | 28 | 50 | 50 | 0 | 40 | 15 | 15 | 0 | 33 | 47 | 47 | 47 | 31 |
| town_tavern | 16 | 48 | 48 | 0 | 44 | 18 | 18 | 0 | 41 | 45 | 42 | 42 | 34 |
| town_shipyard | 7 | 21 | 21 | 0 | 18 | 6 | 6 | 0 | 18 | 20 | 19 | 19 | 17 |
| expedition | 9 | 17 | 17 | 0 | 14 | 1 | 1 | 0 | 14 | 17 | 16 | 16 | 0 |
| econ_price | 6 | 18 | 18 | 0 | 14 | 6 | 6 | 0 | 14 | 18 | 15 | 15 | 6 |
| game_world | 20 | 57 | 57 | 0 | 35 | 12 | 12 | 0 | 35 | 55 | 55 | 55 | 34 |
| merchant_known_towns | 4 | 30 | 30 | 0 | 24 | 10 | 10 | 0 | 24 | 30 | 28 | 28 | 0 |
| op_handlers | 58 | 185 | 185 | 0 | 92 | 23 | 23 | 0 | 68 | 180 | 132 | 132 | 1 |
| net_queue | 23 | 55 | 55 | 0 | 35 | 13 | 13 | 0 | 34 | 52 | 52 | 52 | 18 |
| save_game | 10 | 36 | 36 | 0 | 14 | 9 | 9 | 0 | 16 | 36 | 30 | 30 | 15 |
| archive_file | 8 | 43 | 43 | 0 | 34 | 22 | 22 | 0 | 34 | 43 | 36 | 36 | 7 |
| sprite_base | 12 | 97 | 97 | 0 | 75 | 50 | 50 | 0 | 78 | 96 | 81 | 81 | 24 |
| sprite_buildings_a | 23 | 268 | 268 | 0 | 178 | 118 | 118 | 0 | 203 | 267 | 228 | 228 | 65 |
| creature_base | 13 | 78 | 78 | 0 | 59 | 53 | 53 | 0 | 59 | 77 | 60 | 60 | 13 |
| creature_walker | 26 | 59 | 59 | 0 | 40 | 29 | 29 | 0 | 40 | 55 | 49 | 49 | 7 |
| creatures_a | 47 | 328 | 328 | 0 | 208 | 137 | 137 | 0 | 218 | 326 | 305 | 305 | 93 |
| creatures_j | 29 | 213 | 213 | 0 | 114 | 51 | 51 | 0 | 131 | 211 | 194 | 194 | 64 |
| creatures_s | 38 | 197 | 197 | 0 | 126 | 79 | 79 | 0 | 131 | 194 | 184 | 184 | 69 |
| sprite_buildings_b | 17 | 241 | 241 | 0 | 156 | 109 | 109 | 0 | 186 | 239 | 212 | 212 | 72 |
| gfx_frame_sets | 7 | 63 | 63 | 0 | 46 | 33 | 32 | 1 | 44 | 61 | 47 | 47 | 0 |
| ui_town_view | 42 | 78 | 78 | 0 | 60 | 30 | 29 | 1 | 59 | 74 | 74 | 74 | 10 |
| ui_town_view_draw | 43 | 90 | 90 | 0 | 68 | 49 | 48 | 1 | 63 | 83 | 81 | 81 | 5 |
| ui_town_map | 5 | 36 | 36 | 0 | 26 | 19 | 19 | 0 | 27 | 35 | 35 | 35 | 8 |
| water_ripple | 9 | 26 | 26 | 0 | 11 | 9 | 9 | 0 | 11 | 25 | 18 | 18 | 0 |
| ui_menus_a | 24 | 115 | 115 | 0 | 98 | 33 | 32 | 1 | 95 | 113 | 115 | 115 | 48 |
| ui_menus_b | 21 | 100 | 100 | 0 | 83 | 31 | 31 | 0 | 81 | 100 | 98 | 98 | 30 |
| ui_menus_c | 20 | 80 | 80 | 0 | 70 | 22 | 22 | 0 | 74 | 79 | 80 | 80 | 30 |
| ui_arsenal | 9 | 31 | 31 | 0 | 26 | 5 | 5 | 0 | 17 | 31 | 30 | 30 | 19 |
| ui_bank | 17 | 33 | 33 | 0 | 27 | 7 | 6 | 1 | 24 | 32 | 33 | 33 | 10 |
| ui_town_info | 6 | 24 | 24 | 0 | 19 | 5 | 5 | 0 | 11 | 24 | 24 | 24 | 15 |
| ui_expedition | 14 | 36 | 36 | 0 | 28 | 8 | 8 | 0 | 29 | 35 | 36 | 36 | 17 |
| ui_rival_office | 12 | 23 | 23 | 0 | 18 | 6 | 6 | 0 | 19 | 23 | 23 | 23 | 10 |
| ui_guild | 38 | 49 | 49 | 0 | 28 | 5 | 5 | 0 | 27 | 43 | 47 | 47 | 11 |
| ui_church | 15 | 41 | 41 | 0 | 27 | 8 | 8 | 0 | 14 | 40 | 39 | 39 | 17 |
| ui_tavern | 51 | 51 | 51 | 0 | 44 | 14 | 14 | 0 | 37 | 47 | 51 | 51 | 11 |
| ui_office | 22 | 36 | 36 | 0 | 25 | 6 | 6 | 0 | 22 | 35 | 33 | 33 | 10 |
| ui_market_hall | 7 | 32 | 32 | 0 | 21 | 5 | 5 | 0 | 16 | 32 | 32 | 32 | 15 |
| ui_town_hall | 40 | 32 | 32 | 0 | 28 | 2 | 2 | 0 | 26 | 26 | 30 | 30 | 10 |
| ui_loading_shed | 9 | 19 | 19 | 0 | 11 | 2 | 2 | 0 | 18 | 17 | 19 | 19 | 10 |
| ui_weapon_smith | 13 | 47 | 47 | 0 | 24 | 14 | 14 | 0 | 26 | 47 | 46 | 46 | 23 |
| ui_town_gate | 19 | 33 | 33 | 0 | 22 | 2 | 2 | 0 | 17 | 7 | 32 | 32 | 11 |
| ui_shipyard | 33 | 37 | 37 | 0 | 31 | 8 | 8 | 0 | 31 | 36 | 36 | 36 | 11 |
| battle | 29 | 27 | 27 | 0 | 20 | 2 | 2 | 0 | 15 | 25 | 27 | 27 | 4 |
| battle_sea | 22 | 17 | 17 | 0 | 14 | 5 | 5 | 0 | 13 | 15 | 17 | 17 | 3 |
| battle_rules | 27 | 18 | 18 | 0 | 16 | 11 | 11 | 0 | 11 | 12 | 18 | 18 | 5 |
| battle_orders | 17 | 47 | 47 | 0 | 34 | 21 | 21 | 0 | 28 | 43 | 45 | 45 | 26 |
| ship_view | 24 | 29 | 29 | 0 | 22 | 17 | 16 | 1 | 22 | 29 | 27 | 27 | 7 |
| battle_unit | 34 | 37 | 37 | 0 | 29 | 20 | 20 | 0 | 28 | 35 | 35 | 35 | 21 |
| battle_unit_move | 25 | 18 | 18 | 0 | 16 | 7 | 7 | 0 | 14 | 15 | 16 | 16 | 4 |
| siege | 31 | 28 | 28 | 0 | 25 | 4 | 4 | 0 | 25 | 28 | 26 | 26 | 14 |
| siege_paths | 17 | 26 | 3 | 23 | 24 | 0 | 0 | 0 | 3 | 3 | 24 | 24 | 11 |
| town_side | 13 | 41 | 0 | 41 | 28 | 0 | 0 | 0 | 0 | 0 | 32 | 32 | 30 |
| ui_tutorial | 6 | 29 | 0 | 29 | 19 | 0 | 0 | 0 | 0 | 0 | 24 | 24 | 7 |
| archive_codec | 2 | 10 | 2 | 8 | 7 | 1 | 1 | 0 | 1 | 0 | 8 | 8 | 0 |
| library_glue | 0 | 17 | 0 | 17 | 12 | 0 | 0 | 0 | 0 | 0 | 15 | 15 | 0 |

## Diverged in shadow (15)

| va | function | module | class |
|---|---|---|---|
| 409e90 | ui_letter_settings_load | ui_letter_settings | state |
| 460ef0 | ui_scrollbar_p2_place | ui_scrollbar_parchment | state |
| 4653a0 | ui_picture_load | ui_event_window | state |
| 465ba0 | ui_picture_draw | ui_event_window | ret |
| 47c9b0 | ui_menu_info_load | ui_side_menu_info | state |
| 4b6b80 | ui_screen_on_key_down | ui_screen | ret |
| 4bddf0 | ini_files_static_init | app_window | state |
| 4be680 | ini_parse_file | app_window | state |
| 4c1230 | gfx_font_load | gfx_font | state |
| 585900 | sprite_overlays_step | gfx_frame_sets | ret |
| 58f4e0 | town_view_update_weather | ui_town_view | state |
| 5928a0 | town_view_create_variant | ui_town_view_draw | ret |
| 59fdc0 | ui_menu_bath_draw | ui_menus_a | ret |
| 5b2a20 | ui_bank_open | ui_bank | state |
| 6148c0 | ship_view_path_none | ship_view | ret |

## Not emitted (122)

| va | function | module | why |
|---|---|---|---|
| 425ee0 | sub_425EE0 | ui_game_screen | held back |
| 43f290 | sub_43F290 | ui_menu_screens | held back |
| 4bd200 | sub_4BD200 | engine_boot | held back |
| 4bd230 | sub_4BD230 | engine_boot | held back |
| 630640 | siege_find_retreat_tile | siege_paths | held back |
| 630760 | siege_distance_to_camp | siege_paths | held back |
| 6307b0 | siege_spawn_watch | siege_paths | held back |
| 630a30 | siege_forget_gate_sprite | siege_paths | held back |
| 630a80 | siege_create_gate_sprites | siege_paths | held back |
| 630c40 | siege_influence_at_least | siege_paths | held back |
| 630cc0 | siege_influence_add | siege_paths | held back |
| 630d40 | siege_influence_sub | siege_paths | held back |
| 630dc0 | siege_place_guard | siege_paths | held back |
| 631120 | siege_place_watch | siege_paths | held back |
| 6311e0 | siege_spawn_shooters | siege_paths | held back |
| 631730 | siege_find_rally_points | siege_paths | held back |
| 631940 | siege_tile_is_type24 | siege_paths | held back |
| 6319d0 | siege_distance_to_ram | siege_paths | held back |
| 631a50 | siege_view_tick | siege_paths | held back |
| 632690 | siege_get_guard_value | siege_paths | held back |
| 6326e0 | siege_get_gate_value | siege_paths | held back |
| 632780 | siege_set_gate_tiles | siege_paths | held back |
| 6329a0 | sub_6329A0 | siege_paths | held back |
| 6329f0 | sub_6329F0 | siege_paths | held back |
| 632a20 | siege_field_push_neighbours | siege_paths | held back |
| 632e90 | siege_field_pop | siege_paths | held back |
| 633060 | siege_field_step | siege_paths | held back |
| 6334b0 | town_side_ctor | town_side | held back |
| 633520 | town_side_dtor | town_side | held back |
| 633530 | town_side_save_size | town_side | held back |
| 6335a0 | town_side_save_write | town_side | held back |
| 633730 | town_side_save_read | town_side | held back |
| 6339c0 | town_side_reset | town_side | held back |
| 633a90 | town_side_tick | town_side | held back |
| 633ae0 | ?getLastChar@pDNameNode@@UBEDXZ | town_side | held back |
| 633af0 | town_side_start_siege | town_side | held back |
| 633db0 | town_side_plunder | town_side | held back |
| 634660 | town_side_buy_off_siege | town_side | held back |
| 634870 | sub_634870 | town_side | held back |
| 6348e0 | prince_add_present | town_side | held back |
| 634970 | sub_634970 | town_side | held back |
| 6349f0 | prince_daily_tick | town_side | held back |
| 634c50 | prince_reset_mood | town_side | held back |
| 634d50 | sub_634D50 | town_side | held back |
| 634d80 | town_side_remove_fighter | town_side | held back |
| 635040 | prince_on_home_change | town_side | held back |
| 635120 | sub_635120 | town_side | held back |
| 635170 | prince_init | town_side | held back |
| 635220 | prince_choose_goods | town_side | held back |
| 635420 | sub_635420 | town_side | held back |
| 635440 | prince_run_agreements | town_side | held back |
| 635660 | prince_get_decree_good | town_side | held back |
| 6356d0 | prince_add_agreement | town_side | held back |
| 635740 | prince_buy_surplus | town_side | held back |
| 6358a0 | town_side_clear_fighters | town_side | held back |
| 635990 | prince_sell_goods | town_side | held back |
| 635b60 | sub_635B60 | town_side | held back |
| 635b80 | overland_add_delivery | town_side | held back |
| 635cd0 | overland_announce_delivery | town_side | held back |
| 635de0 | overland_deliver | town_side | held back |
| 6361e0 | sub_6361E0 | town_side | held back |
| 636230 | overland_process_due | town_side | held back |
| 636560 | sub_636560 | town_side | held back |
| 636590 | prince_find_agreement | town_side | held back |
| 6365b0 | overland_find_open | town_side | held back |
| 6365e0 | overland_find_next | town_side | held back |
| 636620 | overland_format_goods | town_side | held back |
| 636920 | town_side_get_siege_value | town_side | held back |
| 636950 | ui_tutorial_init_ios | ui_tutorial | held back |
| 636970 | ui_tutorial_exit_ios | ui_tutorial | held back |
| 636980 | ui_tutorial_init_wios | ui_tutorial | held back |
| 6369a0 | ui_tutorial_exit_wios | ui_tutorial | held back |
| 6369b0 | ui_tutorial_ctor | ui_tutorial | held back |
| 636aa0 | ui_tutorial_ctor_2 | ui_tutorial | held back |
| 636ba0 | ui_tutorial_dtor | ui_tutorial | held back |
| 636c90 | sub_636C90 | ui_tutorial | held back |
| 636cf0 | ui_tutorial_reset | ui_tutorial | held back |
| 636dd0 | ui_tutorial_get_save_name | ui_tutorial | held back |
| 636e90 | ui_tutorial_load | ui_tutorial | held back |
| 637080 | ui_tutorial_load_page_texts | ui_tutorial | held back |
| 637470 | ui_tutorial_open | ui_tutorial | held back |
| 637490 | ui_tutorial_draw_at_origin | ui_tutorial | held back |
| 6374c0 | ui_tutorial_draw | ui_tutorial | held back |
| 637860 | ui_tutorial_mark_highlights | ui_tutorial | held back |
| 637a70 | ui_tutorial_tick | ui_tutorial | held back |
| 637b60 | sub_637B60 | ui_tutorial | held back |
| 637bc0 | ui_tutorial_add_to_screen | ui_tutorial | held back |
| 637c20 | ui_tutorial_invalidate_area | ui_tutorial | held back |
| 637cf0 | sub_637CF0 | ui_tutorial | held back |
| 637db0 | sub_637DB0 | ui_tutorial | held back |
| 637df0 | ui_tutorial_play_speech | ui_tutorial | held back |
| 637e20 | ui_tutorial_enter_page | ui_tutorial | held back |
| 638010 | ui_tutorial_update_buttons | ui_tutorial | held back |
| 638080 | ui_tutorial_load_save | ui_tutorial | held back |
| 638190 | static_init_ui_tutorial | ui_tutorial | held back |
| 6381b0 | ui_tutorial_delete | ui_tutorial | held back |
| 6381d0 | sub_6381D0 | ui_tutorial | held back |
| 6382a4 | lzss_compress_init | archive_codec | held back |
| 638434 | lzss_insert | archive_codec | held back |
| 6384d4 | lzss_next_token | archive_codec | held back |
| 638728 | lzss_write_bits | archive_codec | held back |
| 6387e0 | lzss_decompress | archive_codec | held back |
| 63896c | imp_ail_shutdown | archive_codec | held back |
| 638980 | sub_638980 | archive_codec | held back |
| 638990 | j__AIL_shutdown@0 | archive_codec | held back |
| 6389a0 | imp_arc_create_file | library_glue | held back |
| 6389a6 | imp_arc_release_file | library_glue | held back |
| 6389ac | imp_arc_read | library_glue | held back |
| 6389b2 | imp_arc_get_pos | library_glue | held back |
| 6389b8 | imp_arc_file_length | library_glue | held back |
| 6389be | imp_arc_seek | library_glue | held back |
| 6389c4 | imp_arc_get_file_name_end | library_glue | held back |
| 6389ca | imp_arc_get_next_file_name | library_glue | held back |
| 6389d0 | imp_arc_get_first_file_start | library_glue | held back |
| 6389d6 | imp_cpr_open_archive_ro | library_glue | held back |
| 6389dc | imp_arc_release_container | library_glue | held back |
| 6389e2 | imp_arc_append_archive | library_glue | held back |
| 6389e8 | imp_arc_create_container_ex | library_glue | held back |
| 6389ee | imp_arc_create_mem_mapped | library_glue | held back |
| 6389f4 | imp_arc_release_mem_mapped | library_glue | held back |
| 6389fa | sub_6389FA | library_glue | held back |
| 638a0e | sub_638A0E | library_glue | held back |
