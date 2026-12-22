# OpenMare — port ledger

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py`. Headline: [`STATUS.md`](STATUS.md). Per function:
> `port-ledger.json`; the recorded verdicts and their keys: `port-evidence.tsv`.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7232 | 2,250,461 | 100.0 % |
| emitted as C | 7224 | 2,249,013 | 99.9 % |
| held back: retail's code runs | 8 | 1,448 | 0.1 % |
| no syntax tree from the decompiler | 0 | 0 | 0.0 % |
| reached by the corpus (retail coverage) | 4515 | 1,870,305 | 83.1 % |
| compared with retail in shadow | 2364 | 768,758 | 34.2 % |
| … clean | 2349 | 753,763 | 33.5 % |
| … diverged | 15 | 14,995 | 0.7 % |
| reached in shadow, never compared | 608 | 247,836 | 11.0 % |
| clean under replace | 4776 | 1,904,670 | 84.6 % |
| passes in the emulator (lockstep) | 6895 | 1,824,056 | 81.1 % |
| mismatches in the emulator | 83 | 134,837 | 6.0 % |
| unsupported by the emulator | 74 | 117,103 | 5.2 % |
| named in kb/ | 5861 | 2,032,101 | 90.3 % |
| with a doc line | 5861 | 2,032,101 | 90.3 % |
| `this` typed | 1952 | 774,341 | 34.4 % |

Coverage did not trap 849 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 279, replace 0, emulator 159.

| other code (not in the numbers above) | functions | code bytes | emitted | compared in shadow | … clean | clean under replace |
|---|---:|---:|---:|---:|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x638a16) | 1500 | 139,277 | | | | |
| ddraw_Dll.dll (SGL renderer) | 2912 | 344,952 | 1275 | 252 | 251 | 397 |
| Archiver.dll | 895 | 79,608 | 228 | 104 | 104 | 125 |
| AIM.dll | 466 | 89,190 | 247 | 65 | 65 | 67 |
| Vto.dll | 723 | 68,072 | 14 | 4 | 4 | 12 |

## By module (`kb/modules.tsv`)

Counts of functions; KB = code bytes / 1000.

| module | KB | fns | emitted | held | reached | compared | clean | diverged | replace | emu | named | doc | this |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| ui_player_list | 6 | 54 | 54 | 0 | 45 | 40 | 40 | 0 | 46 | 54 | 51 | 51 | 35 |
| engine_options | 2 | 17 | 17 | 0 | 9 | 0 | 0 | 0 | 12 | 17 | 12 | 12 | 0 |
| ui_autotrade_window | 24 | 42 | 42 | 0 | 20 | 8 | 8 | 0 | 21 | 41 | 22 | 22 | 9 |
| ui_letter_settings | 5 | 16 | 16 | 0 | 13 | 4 | 3 | 1 | 13 | 16 | 14 | 14 | 0 |
| ui_goods_chart | 3 | 40 | 40 | 0 | 26 | 21 | 21 | 0 | 31 | 40 | 38 | 38 | 6 |
| ui_citizen_stats | 3 | 19 | 19 | 0 | 12 | 4 | 4 | 0 | 8 | 19 | 18 | 18 | 9 |
| ui_convoy_create | 7 | 23 | 23 | 0 | 16 | 12 | 12 | 0 | 17 | 23 | 16 | 16 | 9 |
| ui_credits | 5 | 31 | 31 | 0 | 12 | 4 | 4 | 0 | 18 | 31 | 13 | 13 | 7 |
| ui_crew_transfer | 6 | 16 | 16 | 0 | 12 | 3 | 3 | 0 | 12 | 16 | 13 | 13 | 7 |
| debug_window | 48 | 129 | 129 | 0 | 3 | 3 | 3 | 0 | 4 | 33 | 34 | 34 | 2 |
| ui_dialog_parchment | 9 | 35 | 35 | 0 | 26 | 17 | 17 | 0 | 25 | 35 | 34 | 34 | 12 |
| debug_dialogs | 9 | 59 | 59 | 0 | 6 | 5 | 5 | 0 | 7 | 59 | 18 | 18 | 2 |
| ui_text_box | 2 | 16 | 16 | 0 | 9 | 9 | 9 | 0 | 9 | 16 | 13 | 13 | 5 |
| ui_game_over | 6 | 30 | 30 | 0 | 15 | 6 | 6 | 0 | 15 | 30 | 25 | 25 | 11 |
| ui_game_screen | 45 | 64 | 63 | 1 | 45 | 25 | 25 | 0 | 48 | 58 | 51 | 51 | 10 |
| ui_multiplayer_lobby | 3 | 15 | 15 | 0 | 5 | 3 | 3 | 0 | 10 | 15 | 14 | 14 | 6 |
| ui_title_screen | 4 | 16 | 16 | 0 | 10 | 6 | 6 | 0 | 10 | 15 | 16 | 16 | 6 |
| ui_campaign_screen | 6 | 26 | 26 | 0 | 17 | 8 | 8 | 0 | 17 | 26 | 20 | 20 | 7 |
| ui_load_screen | 22 | 51 | 51 | 0 | 25 | 10 | 10 | 0 | 33 | 50 | 41 | 41 | 14 |
| ui_menu_screens | 40 | 79 | 78 | 1 | 11 | 3 | 3 | 0 | 38 | 73 | 33 | 33 | 9 |
| ui_menu_base | 4 | 41 | 41 | 0 | 29 | 25 | 25 | 0 | 29 | 41 | 41 | 41 | 10 |
| sound_manager | 11 | 44 | 44 | 0 | 34 | 23 | 23 | 0 | 34 | 44 | 38 | 38 | 0 |
| nav | 18 | 28 | 28 | 0 | 22 | 15 | 15 | 0 | 23 | 26 | 26 | 26 | 0 |
| ui_nav_map | 39 | 38 | 38 | 0 | 30 | 23 | 23 | 0 | 31 | 35 | 35 | 35 | 8 |
| ui_nav_map_info | 42 | 52 | 52 | 0 | 44 | 29 | 29 | 0 | 45 | 19 | 46 | 46 | 11 |
| ui_options_screen | 16 | 26 | 26 | 0 | 16 | 7 | 7 | 0 | 16 | 24 | 26 | 26 | 6 |
| ui_scrollbar_parchment | 10 | 58 | 58 | 0 | 44 | 26 | 25 | 1 | 43 | 57 | 53 | 53 | 12 |
| app_main | 8 | 38 | 38 | 0 | 21 | 8 | 8 | 0 | 21 | 37 | 29 | 29 | 0 |
| ui_event_window | 24 | 44 | 44 | 0 | 32 | 22 | 20 | 2 | 34 | 42 | 37 | 37 | 7 |
| building_animation | 5 | 27 | 27 | 0 | 24 | 22 | 22 | 0 | 24 | 27 | 24 | 24 | 0 |
| ui_sea_map | 13 | 53 | 53 | 0 | 40 | 24 | 24 | 0 | 41 | 53 | 46 | 46 | 11 |
| ui_autoroute_file | 12 | 27 | 27 | 0 | 16 | 5 | 5 | 0 | 17 | 27 | 20 | 20 | 8 |
| ui_ship_list | 24 | 56 | 56 | 0 | 33 | 13 | 13 | 0 | 39 | 52 | 40 | 40 | 10 |
| ui_side_menu_build | 14 | 25 | 25 | 0 | 21 | 6 | 6 | 0 | 22 | 23 | 24 | 24 | 12 |
| ui_side_menu_info | 43 | 30 | 30 | 0 | 21 | 6 | 5 | 1 | 21 | 27 | 26 | 26 | 12 |
| ui_side_menu_ship | 59 | 95 | 95 | 0 | 71 | 50 | 50 | 0 | 74 | 87 | 43 | 43 | 15 |
| ui_side_menu_statistics | 5 | 23 | 23 | 0 | 17 | 6 | 6 | 0 | 10 | 23 | 22 | 22 | 11 |
| ui_new_game_screen | 15 | 24 | 24 | 0 | 13 | 4 | 4 | 0 | 14 | 23 | 19 | 19 | 8 |
| ui_start_town_screen | 10 | 38 | 38 | 0 | 12 | 8 | 8 | 0 | 20 | 37 | 28 | 28 | 7 |
| ui_statistics_chart | 37 | 44 | 44 | 0 | 32 | 7 | 7 | 0 | 12 | 39 | 27 | 27 | 12 |
| ui_trade_window | 19 | 42 | 42 | 0 | 29 | 22 | 22 | 0 | 30 | 41 | 23 | 23 | 10 |
| ui_tutorial_screen | 7 | 29 | 29 | 0 | 18 | 7 | 7 | 0 | 18 | 28 | 26 | 26 | 13 |
| gfx_animation | 8 | 61 | 61 | 0 | 33 | 24 | 24 | 0 | 34 | 61 | 35 | 35 | 9 |
| ui_buttons_basic | 6 | 74 | 74 | 0 | 27 | 21 | 21 | 0 | 28 | 74 | 54 | 54 | 18 |
| ui_texture_button | 3 | 29 | 29 | 0 | 3 | 3 | 3 | 0 | 3 | 29 | 15 | 15 | 0 |
| ui_view | 5 | 89 | 89 | 0 | 51 | 47 | 47 | 0 | 52 | 88 | 76 | 76 | 34 |
| gfx_texture_cache | 7 | 53 | 53 | 0 | 22 | 13 | 13 | 0 | 23 | 53 | 31 | 31 | 0 |
| ui_screen | 15 | 101 | 101 | 0 | 53 | 40 | 39 | 1 | 54 | 101 | 80 | 80 | 26 |
| ui_screen_list | 4 | 49 | 49 | 0 | 28 | 16 | 16 | 0 | 28 | 49 | 37 | 37 | 0 |
| sgl_import | 7 | 228 | 228 | 0 | 65 | 57 | 57 | 0 | 64 | 227 | 195 | 195 | 5 |
| engine_boot | 8 | 93 | 91 | 2 | 42 | 33 | 33 | 0 | 42 | 90 | 75 | 75 | 8 |
| app_window | 12 | 81 | 81 | 0 | 35 | 17 | 15 | 2 | 44 | 80 | 53 | 53 | 0 |
| gfx_font | 12 | 56 | 56 | 0 | 10 | 9 | 8 | 1 | 10 | 56 | 36 | 36 | 3 |
| sound_effects | 2 | 18 | 18 | 0 | 9 | 6 | 6 | 0 | 9 | 18 | 14 | 14 | 0 |
| ui_status_bar | 8 | 70 | 70 | 0 | 29 | 25 | 25 | 0 | 30 | 69 | 54 | 54 | 6 |
| ui_viper_button | 5 | 31 | 31 | 0 | 24 | 22 | 22 | 0 | 24 | 29 | 29 | 29 | 0 |
| ui_viper_edit | 12 | 96 | 96 | 0 | 31 | 21 | 21 | 0 | 31 | 96 | 61 | 61 | 24 |
| ui_viper_list | 17 | 95 | 95 | 0 | 10 | 8 | 8 | 0 | 10 | 94 | 46 | 46 | 14 |
| ui_viper_slider | 10 | 64 | 64 | 0 | 22 | 12 | 12 | 0 | 22 | 64 | 44 | 44 | 14 |
| ui_viper_text | 5 | 44 | 44 | 0 | 27 | 21 | 21 | 0 | 28 | 44 | 30 | 30 | 9 |
| econ_businesses | 6 | 15 | 15 | 0 | 12 | 10 | 10 | 0 | 12 | 14 | 9 | 9 | 11 |
| trade_route | 6 | 18 | 18 | 0 | 12 | 2 | 2 | 0 | 14 | 18 | 14 | 14 | 13 |
| chronicle | 7 | 35 | 35 | 0 | 22 | 8 | 8 | 0 | 23 | 33 | 19 | 19 | 21 |
| sched | 13 | 45 | 45 | 0 | 37 | 8 | 8 | 0 | 38 | 44 | 36 | 36 | 35 |
| sched_events_town | 18 | 27 | 27 | 0 | 20 | 8 | 8 | 0 | 20 | 24 | 24 | 24 | 6 |
| sched_events_siege | 20 | 20 | 20 | 0 | 15 | 8 | 8 | 0 | 16 | 20 | 18 | 18 | 2 |
| sched_events_merchant | 33 | 32 | 32 | 0 | 29 | 6 | 6 | 0 | 31 | 32 | 31 | 31 | 6 |
| mission_script | 24 | 1 | 1 | 0 | 1 | 0 | 0 | 0 | 1 | 0 | 1 | 1 | 0 |
| sched_chain | 3 | 44 | 44 | 0 | 28 | 12 | 12 | 0 | 28 | 44 | 15 | 15 | 22 |
| merchant | 21 | 82 | 82 | 0 | 71 | 20 | 20 | 0 | 72 | 80 | 73 | 73 | 64 |
| town_map | 18 | 41 | 41 | 0 | 36 | 6 | 6 | 0 | 36 | 40 | 9 | 9 | 0 |
| captain | 3 | 17 | 17 | 0 | 16 | 3 | 3 | 0 | 16 | 17 | 15 | 15 | 6 |
| office | 10 | 27 | 27 | 0 | 25 | 10 | 10 | 0 | 25 | 26 | 24 | 24 | 23 |
| convoy | 11 | 26 | 26 | 0 | 22 | 11 | 11 | 0 | 22 | 26 | 16 | 16 | 15 |
| ships | 41 | 76 | 76 | 0 | 64 | 34 | 34 | 0 | 67 | 76 | 59 | 59 | 62 |
| town_production | 11 | 39 | 39 | 0 | 39 | 29 | 29 | 0 | 39 | 38 | 30 | 30 | 24 |
| mission_file | 2 | 13 | 13 | 0 | 9 | 4 | 4 | 0 | 10 | 13 | 10 | 10 | 0 |
| names | 7 | 31 | 31 | 0 | 22 | 9 | 9 | 0 | 22 | 30 | 16 | 16 | 18 |
| pirate_nest | 11 | 34 | 34 | 0 | 27 | 4 | 4 | 0 | 25 | 33 | 22 | 22 | 0 |
| ship | 10 | 39 | 39 | 0 | 34 | 18 | 18 | 0 | 34 | 39 | 31 | 31 | 25 |
| ship_ai | 7 | 27 | 27 | 0 | 26 | 20 | 20 | 0 | 26 | 27 | 23 | 23 | 17 |
| letter_rec | 1 | 8 | 8 | 0 | 8 | 4 | 4 | 0 | 8 | 8 | 8 | 8 | 5 |
| town | 16 | 46 | 46 | 0 | 36 | 18 | 18 | 0 | 36 | 45 | 40 | 40 | 25 |
| town_buildings | 28 | 50 | 50 | 0 | 40 | 14 | 14 | 0 | 43 | 46 | 47 | 47 | 31 |
| town_tavern | 16 | 48 | 48 | 0 | 44 | 18 | 18 | 0 | 44 | 45 | 42 | 42 | 34 |
| town_shipyard | 7 | 21 | 21 | 0 | 18 | 6 | 6 | 0 | 18 | 20 | 19 | 19 | 17 |
| expedition | 9 | 17 | 17 | 0 | 14 | 1 | 1 | 0 | 14 | 17 | 16 | 16 | 0 |
| econ_price | 6 | 18 | 18 | 0 | 14 | 6 | 6 | 0 | 14 | 18 | 15 | 15 | 6 |
| game_world | 20 | 57 | 57 | 0 | 35 | 12 | 12 | 0 | 45 | 55 | 55 | 55 | 34 |
| merchant_known_towns | 4 | 30 | 30 | 0 | 24 | 10 | 10 | 0 | 24 | 30 | 28 | 28 | 0 |
| op_handlers | 58 | 185 | 185 | 0 | 92 | 23 | 23 | 0 | 96 | 180 | 132 | 132 | 1 |
| net_queue | 23 | 55 | 55 | 0 | 35 | 13 | 13 | 0 | 38 | 52 | 52 | 52 | 18 |
| save_game | 10 | 36 | 36 | 0 | 14 | 9 | 9 | 0 | 16 | 36 | 30 | 30 | 15 |
| archive_file | 8 | 43 | 43 | 0 | 34 | 22 | 22 | 0 | 34 | 43 | 36 | 36 | 7 |
| sprite_base | 12 | 97 | 97 | 0 | 75 | 50 | 50 | 0 | 78 | 96 | 81 | 81 | 24 |
| sprite_buildings_a | 23 | 268 | 268 | 0 | 178 | 116 | 116 | 0 | 204 | 265 | 228 | 228 | 65 |
| creature_base | 13 | 78 | 78 | 0 | 59 | 52 | 52 | 0 | 61 | 76 | 60 | 60 | 13 |
| creature_walker | 26 | 59 | 59 | 0 | 40 | 29 | 29 | 0 | 42 | 55 | 49 | 49 | 7 |
| creatures_a | 47 | 328 | 328 | 0 | 208 | 137 | 137 | 0 | 220 | 326 | 305 | 305 | 93 |
| creatures_j | 29 | 213 | 213 | 0 | 114 | 51 | 51 | 0 | 138 | 211 | 194 | 194 | 64 |
| creatures_s | 38 | 197 | 197 | 0 | 126 | 79 | 79 | 0 | 133 | 194 | 184 | 184 | 69 |
| sprite_buildings_b | 17 | 241 | 241 | 0 | 156 | 109 | 109 | 0 | 189 | 239 | 212 | 212 | 72 |
| gfx_frame_sets | 7 | 63 | 63 | 0 | 46 | 33 | 32 | 1 | 44 | 61 | 47 | 47 | 0 |
| ui_town_view | 42 | 78 | 78 | 0 | 60 | 30 | 29 | 1 | 60 | 74 | 74 | 74 | 10 |
| ui_town_view_draw | 43 | 90 | 90 | 0 | 68 | 49 | 48 | 1 | 68 | 83 | 81 | 81 | 5 |
| ui_town_map | 5 | 36 | 36 | 0 | 26 | 19 | 19 | 0 | 27 | 35 | 35 | 35 | 8 |
| water_ripple | 9 | 26 | 26 | 0 | 11 | 9 | 9 | 0 | 11 | 25 | 18 | 18 | 0 |
| ui_menus_a | 24 | 115 | 115 | 0 | 98 | 33 | 32 | 1 | 105 | 113 | 115 | 115 | 48 |
| ui_menus_b | 21 | 100 | 100 | 0 | 83 | 31 | 31 | 0 | 89 | 100 | 98 | 98 | 30 |
| ui_menus_c | 20 | 80 | 80 | 0 | 70 | 22 | 22 | 0 | 74 | 79 | 80 | 80 | 30 |
| ui_arsenal | 9 | 31 | 31 | 0 | 26 | 5 | 5 | 0 | 28 | 31 | 30 | 30 | 19 |
| ui_bank | 17 | 33 | 33 | 0 | 27 | 7 | 6 | 1 | 31 | 32 | 33 | 33 | 10 |
| ui_town_info | 6 | 24 | 24 | 0 | 19 | 5 | 5 | 0 | 21 | 24 | 24 | 24 | 15 |
| ui_expedition | 14 | 36 | 36 | 0 | 28 | 8 | 8 | 0 | 29 | 35 | 36 | 36 | 17 |
| ui_rival_office | 12 | 23 | 23 | 0 | 18 | 6 | 6 | 0 | 20 | 23 | 23 | 23 | 10 |
| ui_guild | 38 | 49 | 49 | 0 | 28 | 5 | 5 | 0 | 29 | 43 | 47 | 47 | 11 |
| ui_church | 15 | 41 | 41 | 0 | 27 | 8 | 8 | 0 | 29 | 40 | 39 | 39 | 17 |
| ui_tavern | 51 | 51 | 51 | 0 | 44 | 14 | 14 | 0 | 46 | 47 | 51 | 51 | 11 |
| ui_office | 22 | 36 | 36 | 0 | 25 | 6 | 6 | 0 | 26 | 35 | 33 | 33 | 10 |
| ui_market_hall | 7 | 32 | 32 | 0 | 21 | 5 | 5 | 0 | 23 | 32 | 32 | 32 | 15 |
| ui_town_hall | 40 | 32 | 32 | 0 | 28 | 2 | 2 | 0 | 29 | 26 | 30 | 30 | 10 |
| ui_loading_shed | 9 | 19 | 19 | 0 | 11 | 2 | 2 | 0 | 18 | 17 | 19 | 19 | 10 |
| ui_weapon_smith | 13 | 47 | 47 | 0 | 24 | 14 | 14 | 0 | 27 | 47 | 46 | 46 | 23 |
| ui_town_gate | 19 | 33 | 33 | 0 | 22 | 2 | 2 | 0 | 31 | 7 | 32 | 32 | 11 |
| ui_shipyard | 33 | 37 | 37 | 0 | 31 | 8 | 8 | 0 | 32 | 36 | 36 | 36 | 11 |
| battle | 29 | 27 | 27 | 0 | 20 | 2 | 2 | 0 | 20 | 25 | 27 | 27 | 4 |
| battle_sea | 22 | 17 | 17 | 0 | 14 | 5 | 5 | 0 | 13 | 15 | 17 | 17 | 3 |
| battle_rules | 27 | 18 | 18 | 0 | 16 | 11 | 11 | 0 | 14 | 12 | 18 | 18 | 5 |
| battle_orders | 17 | 47 | 47 | 0 | 34 | 21 | 21 | 0 | 30 | 43 | 45 | 45 | 26 |
| ship_view | 24 | 29 | 29 | 0 | 22 | 17 | 16 | 1 | 22 | 29 | 27 | 27 | 7 |
| battle_unit | 34 | 37 | 37 | 0 | 29 | 20 | 20 | 0 | 29 | 35 | 35 | 35 | 21 |
| battle_unit_move | 25 | 18 | 18 | 0 | 16 | 7 | 7 | 0 | 15 | 15 | 16 | 16 | 4 |
| siege | 31 | 28 | 28 | 0 | 25 | 4 | 4 | 0 | 25 | 27 | 26 | 26 | 14 |
| siege_paths | 17 | 26 | 26 | 0 | 24 | 0 | 0 | 0 | 24 | 26 | 24 | 24 | 11 |
| town_side | 13 | 41 | 41 | 0 | 28 | 0 | 0 | 0 | 32 | 41 | 32 | 32 | 30 |
| ui_tutorial | 6 | 29 | 29 | 0 | 19 | 0 | 0 | 0 | 20 | 29 | 24 | 24 | 7 |
| archive_codec | 2 | 10 | 6 | 4 | 7 | 1 | 1 | 0 | 3 | 4 | 8 | 8 | 0 |
| library_glue | 0 | 17 | 17 | 0 | 12 | 0 | 0 | 0 | 12 | 17 | 15 | 15 | 0 |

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

## Not emitted (8)

| va | function | module | why |
|---|---|---|---|
| 425ee0 | sub_425EE0 | ui_game_screen | held back |
| 43f290 | sub_43F290 | ui_menu_screens | held back |
| 4bd200 | sub_4BD200 | engine_boot | held back |
| 4bd230 | sub_4BD230 | engine_boot | held back |
| 6382a4 | lzss_compress_init | archive_codec | held back |
| 638434 | lzss_insert | archive_codec | held back |
| 6384d4 | lzss_next_token | archive_codec | held back |
| 638728 | lzss_write_bits | archive_codec | held back |
