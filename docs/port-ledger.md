# OpenMare — port ledger

> **DERIVED FILE** — regenerate with `python3 tools/gen_port_ledger.py`.
> See `STATUS.md` for the headline.

Per-engine-function port status, derived from the IDA export `functions_ida.tsv` (universe)
and `FUN_<va>` provenance references in `src/` (each port carries a
`FUN_<va>` comment). A function is **tested** when its src module
has a matching `tests/test_<stem>.c`. This is the answer to
*"is FUN_x done?"* at a glance.

## Summary

- engine-proper functions (below `0x630000`): **5527** — the real port universe
- library tail (CRT/STL/MFC, linked not ported): 1708
- non-thunk engine functions total: 7235 (of 7812 incl. thunks)
- touched: **463** (8.0% of engine-proper) — tested 418, ported 45
- code bytes touched: **11.3%** (243,967 / 2,165,454 B of engine-proper)
- unported: **6772**
- orphan refs in src/ not in this table: 38 (34 are SGL-DLL `0x05*`, 4 other)

## tested (418) — ported + host unit suite

| VA | name | size | src |
|----|------|-----:|-----|
| 0x402470 | view_base_get_dims_402470 | 26 | view.c, view.h |
| 0x402530 | view_base_set_clip_402530 | 26 | view.c, view.h |
| 0x43d030 | menu_scene_set_selected_43D030 | 4534 | main.c, menu_scene.c, menu_scene.h |
| 0x444ba0 | sub_444BA0 | 42 | worldsave.h |
| 0x444d30 | sub_444D30 | 734 | navmap.c, navmap.h, worldload.h |
| 0x445010 | sub_445010 | 3387 | ships.h, worldsave.c, worldsave.h |
| 0x4482c0 | sub_4482C0 | 390 | worldsave.c, worldsave.h |
| 0x453df0 | sub_453DF0 | 56 | ships.c, ships.h |
| 0x45bf80 | sub_45BF80 | 129 | worldsave.c |
| 0x4778a0 | sub_4778A0 | 290 | ships.h |
| 0x494990 | sub_494990 | 233 | ships.h |
| 0x494a80 | sub_494A80 | 104 | ships.h |
| 0x497130 | sub_497130 | 3461 | worldtick.h |
| 0x4a81b0 | sub_4A81B0 | 2034 | trade_window.h |
| 0x4a8cf0 | sub_4A8CF0 | 2457 | op_queue.h, outfitting.h, trade_window.c (+1) |
| 0x4ad680 | sub_4AD680 | 522 | view.h |
| 0x4b1980 | sub_4B1980 | 245 | view.c, view.h |
| 0x4b1ad0 | view_base_invalidate_rect_4B1AD0 | 57 | view.c, view.h |
| 0x4b1b10 | view_base_invalidate_4B1B10 | 56 | view.c, view.h |
| 0x4b1b50 | sub_4B1B50 | 80 | view.c, view.h |
| 0x4b1ba0 | view_base_post_draw_4B1BA0 | 11 | view.c, view.h |
| 0x4b21a0 | sub_4B21A0 | 89 | view.c, view.h |
| 0x4b57c0 | view_render_children_4B57C0 | 244 | view.c, view.h |
| 0x4b8a40 | sub_4B8A40 | 1023 | main.c, view.h |
| 0x4b92c0 | sub_4B92C0 | 23 | view.c |
| 0x4b9650 | sub_4B9650 | 103 | worldcam.h |
| 0x4b96c0 | view_render_node_4B96C0 | 99 | view.c, view.h |
| 0x4bc010 | sub_4BC010 | 1647 | glcfg.c, glcfg.h, main.c |
| 0x4bdac0 | view_base_get_width_4BDAC0 | 21 | view.c, view.h |
| 0x4bdae0 | view_base_get_height_4BDAE0 | 21 | view.c, view.h |
| 0x4c78b0 | sub_4C78B0 | 129 | trade_window.h |
| 0x4caad0 | sub_4CAAD0 | 126 | menu_scene.h |
| 0x4d3250 | sub_4D3250 | 147 | worldwrite.c, worldwrite.h |
| 0x4d32f0 | gw70_read_4D32F0 | 147 | worldsave.c, worldsave.h |
| 0x4d4b40 | sub_4D4B40 | 23 | worldwrite.c, worldwrite.h |
| 0x4d4b60 | sub_4D4B60 | 90 | worldwrite.c, worldwrite.h |
| 0x4d4bc0 | worldsave_blk4_read_4D4BC0 | 155 | worldsave.c, worldsave.h |
| 0x4d4c90 | sub_4D4C90 | 308 | ships.h |
| 0x4d4dd0 | sub_4D4DD0 | 165 | ships.c, ships.h |
| 0x4d4e80 | sub_4D4E80 | 214 | ships.c, ships.h |
| 0x4d5200 | sub_4D5200 | 1780 | ships.c, ships.h |
| 0x4d5ab0 | sub_4D5AB0 | 407 | ships.c, ships.h |
| 0x4d6270 | sub_4D6270 | 53 | worldwrite.c, worldwrite.h |
| 0x4d62b0 | sub_4D62B0 | 150 | worldwrite.c, worldwrite.h |
| 0x4d6350 | worldsave_pendops_read_4D6350 | 343 | worldsave.c, worldsave.h |
| 0x4d6530 | sub_4D6530 | 326 | ships.h |
| 0x4d7ac0 | sub_4D7AC0 | 70 | career.c, career.h |
| 0x4d8080 | sub_4D8080 | 106 | worldwrite.c, worldwrite.h |
| 0x4d80f0 | sub_4D80F0 | 229 | worldwrite.c, worldwrite.h |
| 0x4d81e0 | worldsave_timerops_read_4D81E0 | 825 | worldsave.c, worldsave.h |
| 0x4d85c0 | sub_4D85C0 | 1126 | worldsave.h |
| 0x4d8db0 | sub_4D8DB0 | 30 | ships.h |
| 0x4d8dd0 | sub_4D8DD0 | 158 | worldsave.c, worldsave.h |
| 0x4d9fc0 | sub_4D9FC0 | 160 | career.c, career.h |
| 0x4db330 | sub_4DB330 | 432 | career.c, career.h |
| 0x4db4e0 | sub_4DB4E0 | 735 | career.c, career.h |
| 0x4db7c0 | sub_4DB7C0 | 822 | career.c, career.h |
| 0x4dbb00 | sub_4DBB00 | 197 | career.c, career.h |
| 0x4dbbd0 | sub_4DBBD0 | 1559 | career.c, career.h |
| 0x4dc1f0 | sub_4DC1F0 | 1187 | career.c, career.h |
| 0x4dda40 | sub_4DDA40 | 447 | career.c, career.h |
| 0x4de4f0 | sub_4DE4F0 | 667 | career.c, career.h |
| 0x4de790 | sub_4DE790 | 557 | career.c, career.h |
| 0x4dea20 | sub_4DEA20 | 370 | career.c, career.h |
| 0x4dfc94 | sub_4DFC94 | 166 | career.c, career.h |
| 0x4dfd44 | sub_4DFD44 | 1499 | career.c, career.h |
| 0x4e0334 | sub_4E0334 | 1684 | career.c, career.h |
| 0x4e09d4 | sub_4E09D4 | 4477 | career.c, career.h |
| 0x4e1b84 | sub_4E1B84 | 715 | career.c, career.h |
| 0x4e1e54 | sub_4E1E54 | 743 | career.c, career.h |
| 0x4e2144 | sub_4E2144 | 451 | career.c, career.h |
| 0x4e23a4 | sub_4E23A4 | 652 | career.c, career.h |
| 0x4e2634 | sub_4E2634 | 495 | career.c, career.h |
| 0x4e2bc4 | sub_4E2BC4 | 269 | career.c, career.h |
| 0x4e2cd4 | sub_4E2CD4 | 2807 | career.c, career.h |
| 0x4e37f4 | sub_4E37F4 | 190 | career.c, career.h |
| 0x4e4984 | sub_4E4984 | 181 | career.c, career.h |
| 0x4e5664 | sub_4E5664 | 1299 | career.c, career.h |
| 0x4e5b84 | sub_4E5B84 | 2034 | career.c, career.h |
| 0x4e63e4 | sub_4E63E4 | 860 | career.c, career.h |
| 0x4e7a14 | sub_4E7A14 | 408 | career.c, career.h |
| 0x4e7bb4 | sub_4E7BB4 | 189 | career.c, career.h |
| 0x4e8234 | sub_4E8234 | 1102 | career.c, career.h |
| 0x4e8ca4 | sub_4E8CA4 | 352 | career.c, career.h |
| 0x4e8e24 | sub_4E8E24 | 550 | career.c, career.h |
| 0x4e9094 | sub_4E9094 | 1039 | career.c, career.h |
| 0x4e9a94 | sub_4E9A94 | 1556 | career.c, career.h |
| 0x4ea594 | sub_4EA594 | 1499 | career.c, career.h |
| 0x4eab94 | sub_4EAB94 | 1101 | career.c, career.h |
| 0x4eafe4 | sub_4EAFE4 | 3904 | career.c, career.h |
| 0x4ebf54 | sub_4EBF54 | 990 | career.c, career.h |
| 0x4ec354 | sub_4EC354 | 651 | career.c, career.h |
| 0x4ec694 | sub_4EC694 | 101 | career.c, career.h |
| 0x4ec864 | sub_4EC864 | 199 | career.c, career.h |
| 0x4f39c0 | sub_4F39C0 | 21 | worldwrite.c |
| 0x4f39e0 | sub_4F39E0 | 83 | worldwrite.c, worldwrite.h |
| 0x4f3a40 | sub_4F3A40 | 133 | worldsave.c, worldsave.h |
| 0x4f3fe0 | sub_4F3FE0 | 44 | worldwrite.c |
| 0x4f4010 | sub_4F4010 | 236 | worldwrite.c, worldwrite.h |
| 0x4f4100 | merchant_read_4F4100 | 419 | worldsave.c, worldsave.h |
| 0x4f5900 | sub_4F5900 | 164 | ships.c, ships.h |
| 0x4f6090 | sub_4F6090 | 423 | worldwrite.c |
| 0x4f6240 | merchant_base_read_4F6240 | 467 | worldsave.c, worldsave.h |
| 0x4f6420 | sub_4F6420 | 46 | worldsave.c, worldsave.h |
| 0x4f6450 | sub_4F6450 | 27 | worldsave.c, worldsave.h |
| 0x4f6570 | sub_4F6570 | 849 | career.c, career.h |
| 0x4f6cf0 | sub_4F6CF0 | 681 | worldwrite.c |
| 0x4f6fa0 | merchant_core_read_4F6FA0 | 789 | worldsave.c, worldsave.h |
| 0x4f73d0 | sub_4F73D0 | 178 | career.c, career.h, stats.h |
| 0x4f7510 | sub_4F7510 | 220 | career.c, career.h |
| 0x4f75f0 | sub_4F75F0 | 1371 | career.c, career.h |
| 0x4f8690 | trade_book_sale_4F8690 | 423 | trade_book.c, trade_book.h, trade_op.h |
| 0x4f8840 | trade_book_purchase_4F8840 | 413 | trade_book.c, trade_book.h, trade_op.h |
| 0x4f8ca0 | sub_4F8CA0 | 120 | career.c, career.h |
| 0x4f8f10 | sub_4F8F10 | 153 | career.c, career.h |
| 0x4f9050 | sub_4F9050 | 193 | ships.h |
| 0x4f9170 | sub_4F9170 | 71 | career.c |
| 0x4f91c0 | sub_4F91C0 | 87 | career.c, career.h |
| 0x4f9220 | econ_merchant_favour_decay_4F9220 | 82 | econ_tick.c, econ_tick.h |
| 0x4f92b0 | sub_4F92B0 | 176 | career.c, career.h |
| 0x4f9430 | sub_4F9430 | 286 | career.c, career.h |
| 0x4f9580 | sub_4F9580 | 61 | stats.h |
| 0x4f9670 | sub_4F9670 | 11 | worldwrite.c |
| 0x4f9680 | sub_4F9680 | 229 | worldwrite.c, worldwrite.h |
| 0x4f9770 | tow_header_size_4F9770 | 437 | tow.c, tow.h, worldsave.c (+1) |
| 0x4f9b40 | sub_4F9B40 | 307 | tow.c, tow.h, worldload.h |
| 0x4fcfe0 | sub_4FCFE0 | 55 | worldsave.c |
| 0x4fde30 | sub_4FDE30 | 113 | worldwrite.c, worldwrite.h |
| 0x4fdeb0 | sub_4FDEB0 | 156 | worldsave.c |
| 0x4fe1e0 | sub_4FE1E0 | 84 | worldwrite.c |
| 0x4fe240 | town_map_hdr_read_4FE240 | 101 | worldsave.c, worldsave.h |
| 0x4febb0 | sub_4FEBB0 | 21 | worldsave.c |
| 0x4febd0 | office_ctor_defaults_4FEBD0 | 342 | worldsave.c, worldsave.h |
| 0x4fed30 | sub_4FED30 | 23 | worldwrite.c |
| 0x4fed50 | sub_4FED50 | 657 | worldwrite.c, worldwrite.h |
| 0x4feff0 | office_read_4FEFF0 | 736 | worldsave.c, worldsave.h |
| 0x4ff6f0 | office_stow_cargo_4FF6F0 | 137 | warehouse.c, warehouse.h |
| 0x5006f0 | econ_tick_office_weekly_5006F0 | 174 | econ_tick.c, econ_tick.h |
| 0x5007a0 | office_add_cargo_5007A0 | 115 | trade_op.c, trade_op.h, warehouse.c |
| 0x500820 | econ_tick_office_daily_500820 | 152 | econ_tick.c, econ_tick.h |
| 0x5013d0 | sub_5013D0 | 271 | worldwrite.c, worldwrite.h |
| 0x5014e0 | convoy_read_5014E0 | 411 | worldsave.c |
| 0x501680 | convoy_init_501680 | 100 | ships.c, ships.h |
| 0x5017f0 | convoy_reelect_leader_5017F0 | 996 | ships.c, ships.h |
| 0x501be0 | convoy_resync_501BE0 | 496 | ships.c, ships.h |
| 0x501e10 | convoy_dock_prep_501E10 | 152 | ships.c, ships.h |
| 0x501eb0 | convoy_depart_gate_501EB0 | 606 | ships.c, ships.h |
| 0x502110 | convoy_move_step_502110 | 2271 | ships.c, ships.h |
| 0x5029f0 | convoy_spawn_derelict_5029F0 | 297 | ships.c, ships.h |
| 0x503230 | sub_503230 | 1725 | ships.c, ships.h |
| 0x503930 | convoy_battle_walk_503930 | 181 | ships.c, ships.h |
| 0x503b50 | convoy_ai_patrol_503B50 | 405 | ships.c, ships.h |
| 0x503cf0 | convoy_member_speeds_503CF0 | 69 | ships.c, ships.h |
| 0x503f70 | sub_503F70 | 155 | worldwrite.c, worldwrite.h |
| 0x504010 | sub_504010 | 543 | worldwrite.c, worldwrite.h |
| 0x504230 | sub_504230 | 1303 | worldsave.c, worldsave.h |
| 0x5051e0 | ships_storm_spawn_5051E0 | 170 | ships.c, ships.h |
| 0x505290 | storm_avoid_505290 | 303 | ships.c |
| 0x5053c0 | ships_storm_tick_5053C0 | 1602 | ships.c, ships.h |
| 0x505c30 | convoy_wreck_to_sea_505C30 | 85 | ships.c, ships.h |
| 0x505c90 | sub_505C90 | 1522 | ships.h |
| 0x5062f0 | convoy_wrap_5062F0 | 197 | ships.c, ships.h |
| 0x506720 | sub_506720 | 5519 | ships.c, ships.h |
| 0x507d60 | ships_alloc_507D60 | 570 | ships.c, ships.h |
| 0x507fb0 | ships_free_507FB0 | 1018 | ships.c, ships.h |
| 0x509030 | sub_509030 | 65 | ships.c, ships.h |
| 0x5090e0 | ship_launch_5090E0 | 360 | ships.c, ships.h |
| 0x5097c0 | sub_5097C0 | 229 | ships.h |
| 0x509930 | sub_509930 | 167 | career.h |
| 0x509ae0 | sub_509AE0 | 162 | ships.c, ships.h |
| 0x509b90 | convoy_form_509B90 | 381 | ships.c, ships.h |
| 0x509f80 | convoy_release_member_509F80 | 630 | ships.c, ships.h |
| 0x50a240 | convoy_set_anim_50A240 | 108 | ships.c, ships.h |
| 0x50a3d0 | convoy_free_50A3D0 | 267 | ships.c, ships.h |
| 0x50a580 | convoy_disband_50A580 | 1368 | ships.c, ships.h |
| 0x50b030 | sub_50B030 | 533 | ships.h |
| 0x50ba80 | sub_50BA80 | 436 | ships.h |
| 0x50bc40 | sub_50BC40 | 909 | ships.h |
| 0x50ce50 | ships_order_splice_50CE50 | 352 | ships.c, ships.h |
| 0x50d040 | ships_order_unlink_50D040 | 122 | ships.c, ships.h |
| 0x50d0c0 | ships_order_resort_50D0C0 | 483 | ships.c, ships.h |
| 0x50d9e0 | sub_50D9E0 | 613 | ships.h |
| 0x50fca0 | sub_50FCA0 | 33 | worldsave.c |
| 0x50fce0 | sub_50FCE0 | 96 | worldwrite.c |
| 0x50fd40 | town_node_read_50FD40 | 182 | worldsave.c, worldsave.h |
| 0x50fff0 | sub_50FFF0 | 117 | worldwrite.c |
| 0x510070 | town_facility_read_510070 | 117 | worldsave.c, worldsave.h |
| 0x511270 | sub_511270 | 1027 | worldsave.c |
| 0x511690 | sub_511690 | 87 | worldsave.c, worldsave.h |
| 0x511b90 | sub_511B90 | 207 | worldwrite.c, worldwrite.h |
| 0x511c60 | sub_511C60 | 458 | worldwrite.c, worldwrite.h |
| 0x511e30 | sub_511E30 | 910 | worldsave.c, worldsave.h |
| 0x512d40 | sub_512D40 | 626 | worldsave.h |
| 0x5131b0 | sub_5131B0 | 1263 | worldsave.c, worldsave.h |
| 0x513720 | fleet_ctor_defaults_513720 | 54 | worldsave.c, worldsave.h |
| 0x5137b0 | sub_5137B0 | 33 | worldwrite.c |
| 0x5137e0 | sub_5137E0 | 204 | worldwrite.c, worldwrite.h |
| 0x5138b0 | sub_5138B0 | 389 | worldsave.c, worldsave.h |
| 0x513a40 | sub_513A40 | 352 | worldsave.c |
| 0x514000 | sub_514000 | 1170 | ships.c, ships.h |
| 0x515360 | sub_515360 | 1008 | ships.h |
| 0x515d20 | sub_515D20 | 14 | worldcam.c, worldcam.h |
| 0x515f00 | sub_515F00 | 106 | ships.c, ships.h |
| 0x516280 | sub_516280 | 72 | worldwrite.c, worldwrite.h |
| 0x5162d0 | sub_5162D0 | 589 | worldwrite.c, worldwrite.h |
| 0x516520 | sub_516520 | 793 | worldsave.c, worldsave.h |
| 0x516840 | ship_free_route_516840 | 103 | ships.c, ships.h |
| 0x5169c0 | sub_5169C0 | 239 | ships.h |
| 0x516bc0 | ship_depart_prep_516BC0 | 252 | ships.c, ships.h |
| 0x516cc0 | ship_move_step_516CC0 | 1058 | ships.h |
| 0x5170f0 | ship_speed_5170F0 | 117 | ships.c, ships.h |
| 0x517170 | ship_wreck_snap_517170 | 102 | ships.c, ships.h |
| 0x5172a0 | sub_5172A0 | 358 | ships.c, ships.h |
| 0x517410 | sub_517410 | 440 | ships.h |
| 0x517770 | ship_mark_dirty_517770 | 53 | outfitting.c, ships.c, ships.h |
| 0x5177b0 | sub_5177B0 | 27 | worldwrite.c |
| 0x5177d0 | sub_5177D0 | 440 | worldwrite.c, worldwrite.h |
| 0x517990 | ship_read_517990 | 639 | worldsave.c, worldsave.h |
| 0x517fe0 | ship_add_cargo_517FE0 | 219 | ships.c, ships.h |
| 0x5180c0 | ship_stow_cargo_5180C0 | 259 | ships.c, ships.h |
| 0x5182b0 | sub_5182B0 | 420 | outfitting.c, ships.c, ships.h (+2) |
| 0x518860 | sub_518860 | 785 | ships.c, ships.h |
| 0x518b80 | sub_518B80 | 474 | ships.h |
| 0x519b50 | sub_519B50 | 70 | ships.h |
| 0x519ba0 | ship_can_sail_519BA0 | 155 | ships.c, ships.h |
| 0x519c40 | ship_is_ready_519C40 | 80 | ships.c, ships.h |
| 0x519c90 | ship_finish_dock_519C90 | 242 | ships.c, ships.h |
| 0x519d90 | sub_519D90 | 286 | ships.c, ships.h |
| 0x519eb0 | ship_depart_veto_519EB0 | 257 | ships.c, ships.h |
| 0x51a850 | sub_51A850 | 44 | ships.h, worldsave.c |
| 0x51a890 | sub_51A890 | 53 | worldwrite.c |
| 0x51a8d0 | sub_51A8D0 | 214 | worldwrite.c, worldwrite.h |
| 0x51a9b0 | sub_51A9B0 | 248 | worldsave.c, worldsave.h |
| 0x51aab0 | sub_51AAB0 | 112 | worldsave.c |
| 0x51b100 | sub_51B100 | 388 | worldsave.c |
| 0x51b2d0 | sub_51B2D0 | 96 | worldwrite.c |
| 0x51b330 | sub_51B330 | 488 | worldwrite.c, worldwrite.h |
| 0x51b520 | town_read_51B520 | 695 | worldsave.c, worldsave.h |
| 0x51e8d0 | sub_51E8D0 | 199 | tow.h |
| 0x51e9f0 | sub_51E9F0 | 50 | worldwrite.c |
| 0x51ea30 | sub_51EA30 | 469 | worldwrite.c |
| 0x51ec10 | town_map_read_51EC10 | 1079 | worldsave.c, worldsave.h |
| 0x51f100 | town_bld_alloc_51F100 | 239 | worldsave.c, worldsave.h |
| 0x51f1f0 | sub_51F1F0 | 34 | worldsave.c, worldsave.h |
| 0x5252f0 | sub_5252F0 | 147 | worldsave.c |
| 0x525d80 | sub_525D80 | 163 | worldwrite.c |
| 0x525e30 | town_block_b_525E30 | 164 | worldsave.c, worldsave.h |
| 0x527910 | sub_527910 | 417 | worldwrite.c |
| 0x527ac0 | town_block_a_527AC0 | 527 | worldsave.c, worldsave.h |
| 0x528070 | sub_528070 | 1319 | worldsave.c, worldsave.h |
| 0x5287a0 | sub_5287A0 | 199 | worldwrite.c |
| 0x528870 | town_block_c_528870 | 315 | worldsave.c, worldsave.h |
| 0x529700 | sub_529700 | 748 | career.c, career.h |
| 0x529f20 | sub_529F20 | 104 | career.c, career.h |
| 0x529f90 | econ_tick_town_stat_529F90 | 133 | econ_tick.c, econ_tick.h |
| 0x52a020 | econ_tick_town_monthly_52A020 | 123 | econ_tick.c, econ_tick.h |
| 0x52a200 | sub_52A200 | 163 | worldwrite.c |
| 0x52a2b0 | town_shipyard_read_52A2B0 | 163 | worldsave.c, worldsave.h |
| 0x52ac80 | sub_52AC80 | 76 | ships.c |
| 0x52acd0 | sub_52ACD0 | 751 | ships.c, ships.h |
| 0x52bb30 | sub_52BB30 | 165 | worldwrite.c, worldwrite.h |
| 0x52bbe0 | slot16_read_52BBE0 | 416 | worldsave.c, worldsave.h |
| 0x52de90 | sub_52DE90 | 139 | worldwrite.c |
| 0x52df20 | storage_read_52DF20 | 203 | worldsave.c, worldsave.h |
| 0x52e1d0 | econ_price_sell_52E1D0 | 596 | economy.c, economy.h |
| 0x52e430 | econ_price_buy_52E430 | 713 | economy.c, economy.h |
| 0x52f3e0 | econ_solve_affordable_52F3E0 | 313 | economy.c, economy.h |
| 0x52f760 | sub_52F760 | 261 | worldwrite.c, worldwrite.h |
| 0x52f870 | sub_52F870 | 751 | worldwrite.c, worldwrite.h |
| 0x52fb60 | worldsave_gw_read_52FB60 | 1741 | worldsave.c, worldsave.h |
| 0x5303b0 | sub_5303B0 | 16 | stats.h |
| 0x5303c0 | merchant_at_5303C0 | 24 | econ_tick.c, minimap.c, trade_op.h (+1) |
| 0x530400 | office_at_530400 | 40 | mtrack.c |
| 0x5308a0 | sub_5308A0 | 1168 | office.c, office.h, op_queue.c (+3) |
| 0x530e80 | worldtick_advance_530E80 | 548 | mtrack.h, op_queue.h, worldtick.c (+1) |
| 0x5310d0 | sub_5310D0 | 142 | econ_tick.c, econ_tick.h, mtrack.h (+3) |
| 0x5311d0 | sub_5311D0 | 133 | career.c, worldsave.c, worldsave.h |
| 0x5315c0 | econ_tick_case0_5315C0 | 274 | econ_tick.c, econ_tick.h, main.c (+2) |
| 0x531b70 | mtrack_dist_531B70 | 45 | mtrack.c, mtrack.h, ships.h |
| 0x532c50 | sub_532C50 | 455 | career.c, career.h |
| 0x5333c0 | sub_5333C0 | 196 | career.c |
| 0x533cf0 | sub_533CF0 | 20 | worldwrite.c |
| 0x533d10 | sub_533D10 | 138 | worldwrite.c, worldwrite.h |
| 0x533da0 | enodes_read_533DA0 | 217 | worldsave.c, worldsave.h |
| 0x5347f0 | sub_5347F0 | 58 | worldwrite.c |
| 0x534830 | merchant_sub_read_534830 | 90 | worldsave.c, worldsave.h |
| 0x534f10 | sub_534F10 | 330 | ships.h |
| 0x5350f0 | sub_5350F0 | 99 | worldwrite.c, worldwrite.h |
| 0x535160 | sub_535160 | 98 | worldwrite.c, worldwrite.h |
| 0x5351d0 | gwblob_read_5351D0 | 151 | worldsave.c, worldsave.h |
| 0x535400 | sub_535400 | 80 | ships.c, ships.h |
| 0x535450 | mtrack_daily_535450 | 466 | main.c, mtrack.c, mtrack.h (+3) |
| 0x535630 | mtrack_saturate_535630 | 97 | mtrack.c, mtrack.h |
| 0x535740 | sub_535740 | 23 | ships.h, worldtick.c, worldtick.h |
| 0x535760 | op_dispatch_535760 | 6349 | op_queue.c, op_queue.h, trade_op.h |
| 0x537340 | trade_op_sell_537340 | 270 | op_queue.h, trade_op.c, trade_op.h |
| 0x537450 | trade_op_buy_537450 | 434 | op_queue.h, trade_op.c, trade_op.h |
| 0x538100 | warehouse_transfer_ship_538100 | 260 | op_queue.h, warehouse.c, warehouse.h |
| 0x538210 | outfit_transfer_538210 | 1134 | op_queue.h, outfitting.c, outfitting.h (+1) |
| 0x539300 | trade_op_convoy_539300 | 937 | op_queue.h, trade_op.c, trade_op.h |
| 0x5396b0 | warehouse_transfer_convoy_5396B0 | 647 | op_queue.h, warehouse.c, warehouse.h |
| 0x53d2b0 | trade_op_office_sell_53D2B0 | 260 | op_queue.h, trade_op.c, trade_op.h |
| 0x53d3c0 | trade_op_office_buy_53D3C0 | 368 | op_queue.h, trade_op.c, trade_op.h |
| 0x543dd0 | sub_543DD0 | 194 | op_queue.h |
| 0x543f10 | sub_543F10 | 239 | op_queue.c, op_queue.h |
| 0x544040 | sub_544040 | 95 | op_queue.h |
| 0x546620 | worldtick_accumulate_546620 | 590 | main.c, worldtick.c, worldtick.h |
| 0x546870 | opq_drain_546870 | 2589 | op_queue.h, worldtick.h |
| 0x5472f0 | sub_5472F0 | 993 | savegame.c, savegame.h, worldwrite.h |
| 0x548ca0 | sub_548CA0 | 869 | ships.h |
| 0x549c60 | sub_549C60 | 90 | worldwrite.c, worldwrite.h |
| 0x549cc0 | sub_549CC0 | 639 | worldwrite.c, worldwrite.h |
| 0x549f40 | sub_549F40 | 975 | worldsave.c, worldsave.h |
| 0x54aa70 | sub_54AA70 | 97 | op_queue.c, op_queue.h, ships.h (+1) |
| 0x54c410 | sub_54C410 | 98 | savegame.c, savegame.h |
| 0x54c4c0 | sub_54C4C0 | 14 | stats.h |
| 0x54c500 | sub_54C500 | 24 | worldsave.c |
| 0x54c520 | sub_54C520 | 740 | stats.c, stats.h |
| 0x54c810 | sub_54C810 | 295 | stats.c, stats.h |
| 0x54c940 | sub_54C940 | 218 | stats.c, stats.h |
| 0x54ca20 | sub_54CA20 | 278 | stats.c, stats.h, worldsave.c (+1) |
| 0x54cb40 | sub_54CB40 | 69 | worldsave.c, worldsave.h |
| 0x54cb90 | sub_54CB90 | 53 | worldwrite.c |
| 0x54cbd0 | sub_54CBD0 | 230 | worldwrite.c |
| 0x54ccc0 | sub_54CCC0 | 344 | worldsave.c |
| 0x54ce20 | sub_54CE20 | 421 | stats.c, stats.h |
| 0x54d010 | sub_54D010 | 13 | stats.c, stats.h, worldsave.h |
| 0x54d020 | sub_54D020 | 46 | worldsave.h |
| 0x54d050 | sub_54D050 | 35 | worldwrite.c |
| 0x54d080 | sub_54D080 | 127 | worldwrite.c |
| 0x54d100 | pst_list_read_54D100 | 205 | worldsave.c |
| 0x54d1d0 | sub_54D1D0 | 441 | stats.c, stats.h |
| 0x54d390 | sub_54D390 | 594 | stats.c, stats.h |
| 0x54d660 | sub_54D660 | 91 | stats.c, stats.h |
| 0x54d6c0 | sub_54D6C0 | 74 | stats.c, stats.h |
| 0x54d710 | sub_54D710 | 55 | stats.c, stats.h |
| 0x54d7f0 | sub_54D7F0 | 117 | worldwrite.c, worldwrite.h |
| 0x54d870 | sub_54D870 | 488 | worldwrite.c, worldwrite.h |
| 0x54da60 | sub_54DA60 | 911 | worldsave.c, worldsave.h |
| 0x54ddf0 | sub_54DDF0 | 160 | worldsave.c, worldsave.h |
| 0x54de90 | sub_54DE90 | 733 | mtrack.h, stats.c, stats.h (+3) |
| 0x5512a0 | sub_5512A0 | 47 | creature.c, worldrender.c |
| 0x558770 | sub_558770 | 1415 | creature.c, creature.h |
| 0x558e90 | sub_558E90 | 19 | creature.c |
| 0x559470 | sub_559470 | 174 | creature.h |
| 0x567c20 | sub_567C20 | 86 | creature.h |
| 0x5891c0 | sub_5891C0 | 263 | office.h |
| 0x58a4f0 | sub_58A4F0 | 1071 | worldcam.h |
| 0x58b490 | sub_58B490 | 338 | worldcam.h |
| 0x58b680 | sub_58B680 | 182 | worldcam.h |
| 0x58e8c0 | town_parse_58E8C0 | 611 | arc.h, town.c, town.h (+2) |
| 0x58eb30 | sub_58EB30 | 1196 | arc.h, main.c, townrec.c (+6) |
| 0x58f1b0 | sub_58F1B0 | 421 | worldcam.c, worldcam.h |
| 0x590680 | sub_590680 | 441 | office.h |
| 0x590ae0 | sub_590AE0 | 474 | worldcam.c, worldcam.h |
| 0x590e20 | sub_590E20 | 264 | worldcam.h |
| 0x590f30 | sub_590F30 | 1208 | worldcam.h, worldrender.c, worldrender.h |
| 0x591440 | sub_591440 | 2058 | worldrender.c, worldsim_obj.h, worldsim_objtiles_data.h (+1) |
| 0x593b70 | sub_593B70 | 114 | minimap.c, worldcam.c |
| 0x5c6c80 | sub_5C6C80 | 120 | worldsave.c |
| 0x5fbe90 | sub_5FBE90 | 9 | worldwrite.c |
| 0x5fbea0 | sub_5FBEA0 | 144 | worldwrite.c, worldwrite.h |
| 0x5fbf30 | aiplayer_ai_read_5FBF30 | 175 | worldsave.c, worldsave.h |
| 0x5fbfe0 | sub_5FBFE0 | 5412 | ships.h |
| 0x600660 | sub_600660 | 264 | worldsave.c, worldsave.h |
| 0x602a90 | sub_602A90 | 770 | worldsave.c, worldsave.h |
| 0x602e20 | sub_602E20 | 194 | worldwrite.c, worldwrite.h |
| 0x602ef0 | sub_602EF0 | 574 | worldsave.c, worldsave.h |
| 0x603a70 | sub_603A70 | 323 | worldsave.c, worldsave.h |
| 0x604140 | sub_604140 | 209 | worldwrite.c |
| 0x604220 | sub_604220 | 985 | worldwrite.c, worldwrite.h |
| 0x604600 | sub_604600 | 3613 | worldsave.c, worldsave.h |
| 0x605420 | sub_605420 | 6302 | ships.h |
| 0x608230 | sub_608230 | 259 | worldsave.c, worldsave.h |
| 0x6118f0 | sub_6118F0 | 86 | worldwrite.c, worldwrite.h |
| 0x611950 | sub_611950 | 393 | worldwrite.c, worldwrite.h |
| 0x611ae0 | sub_611AE0 | 495 | worldsave.c, worldsave.h |
| 0x611d80 | sub_611D80 | 200 | ships.h |
| 0x6127c0 | sub_6127C0 | 354 | worldsave.c, worldsave.h |
| 0x612a20 | aireg_add_612A20 | 350 | worldsave.c, worldsave.h |
| 0x612db0 | sub_612DB0 | 291 | worldtick.c, worldtick.h |
| 0x6130b0 | sub_6130B0 | 113 | ships.h |
| 0x6132c0 | sub_6132C0 | 764 | ships.h |
| 0x6135c0 | sub_6135C0 | 852 | ships.h |
| 0x613920 | sub_613920 | 396 | ships.h |
| 0x618f10 | sub_618F10 | 105 | worldsave.c, worldsave.h |
| 0x619450 | sub_619450 | 270 | worldsave.c, worldsave.h |
| 0x61a1d0 | sub_61A1D0 | 774 | worldsave.c, worldsave.h |
| 0x61a4e0 | aiunit_ctor_61A4E0 | 487 | worldsave.c, worldsave.h |
| 0x61a790 | sub_61A790 | 228 | worldwrite.c, worldwrite.h |
| 0x61a880 | aiunit_read_61A880 | 337 | worldsave.c, worldsave.h |
| 0x626310 | sub_626310 | 192 | worldwrite.c, worldwrite.h |
| 0x6263d0 | aiunit_core_read_6263D0 | 192 | worldsave.c, worldsave.h |
| 0x627880 | sub_627880 | 81 | worldsave.h |
| 0x6278f0 | sub_6278F0 | 34 | worldwrite.c |
| 0x627920 | sub_627920 | 427 | worldwrite.c, worldwrite.h |
| 0x627ad0 | sub_627AD0 | 1171 | worldsave.c, worldsave.h |
| 0x627f70 | sub_627F70 | 571 | worldsave.c, worldsave.h |
| 0x6281f0 | sub_6281F0 | 6713 | worldtick.h |
| 0x62b2b0 | sub_62B2B0 | 348 | worldsave.c, worldsave.h |
| 0x62e810 | sub_62E810 | 343 | worldsave.c, worldsave.h |
| 0x632780 | sub_632780 | 538 | worldsave.c, worldsave.h |
| 0x6334b0 | sub_6334B0 | 108 | worldsave.c |
| 0x633530 | sub_633530 | 112 | worldwrite.c |
| 0x6335a0 | sub_6335A0 | 389 | worldwrite.c, worldwrite.h |
| 0x633730 | sub_633730 | 644 | worldsave.c, worldsave.h |
| 0x6339c0 | sub_6339C0 | 199 | worldsave.c |
| 0x636920 | sub_636920 | 35 | worldsave.c |
| 0x6381e0 | sub_6381E0 | 147 | savegame.c, savegame.h |
| 0x6387e0 | savegame_decompress_6387E0 | 385 | savegame.c, savegame.h |
| 0x639da8 | ??_M@YGXPAXIHP6EX0@Z@Z | 128 | worldsave.c |
| 0x639e9c | ??_L@YGXPAXIHP6EX0@Z1@Z | 130 | worldsave.c |
| 0x63a790 | _memcpy | 821 | worldsave.c |
| 0x63bd1a | _strtok | 164 | glcfg.c |
| 0x64f49c | cwd_path_64F49C | 116 | glcfg.c |
| 0x64f7b9 | sub_64F7B9 | 41 | worldsave.c |
| 0x64f7e2 | sub_64F7E2 | 11 | worldsave.c |
| 0x6592c2 | ?DeflateRect@CRect@@QAEXPBUtagRECT@@@Z | 29 | view.c |

## ported (45) — reimplemented, no host test yet

| VA | name | size | src |
|----|------|-----:|-----|
| 0x402740 | arc_file_init_402740 | 16 | arc.c, arc.h |
| 0x402760 | arc_file_open_402760 | 30 | arc.c, arc.h |
| 0x402780 | arc_file_close_402780 | 28 | arc.c, arc.h |
| 0x4027a0 | arc_file_read_4027A0 | 34 | arc.c, arc.h |
| 0x402860 | arc_file_length_402860 | 20 | arc.c, arc.h |
| 0x40cda0 | sub_40CDA0 | 948 | main.c, sgl.h |
| 0x4285c0 | sub_4285C0 | 1628 | worldrender.c |
| 0x428c70 | sub_428C70 | 202 | worldrender.c |
| 0x42f4f0 | sub_42F4F0 | 1135 | main.c, menu.c, menu.h |
| 0x440b20 | sub_440B20 | 617 | worldrender.c |
| 0x463240 | sgl_load_test_font_463240 | 2589 | main.c |
| 0x496c90 | sub_496C90 | 487 | subscreen.h |
| 0x498760 | load_missav_state_498760 | 4607 | main.c, subscreen.c |
| 0x4ad540 | sub_4AD540 | 305 | main.c |
| 0x4b8ff0 | sub_4B8FF0 | 236 | main.c |
| 0x4b90e0 | sub_4B90E0 | 105 | menu.c |
| 0x4b9150 | sub_4B9150 | 235 | menu.c |
| 0x4bad00 | sub_4BAD00 | 213 | sgl_table.h |
| 0x4bb260 | sub_4BB260 | 14 | main.c |
| 0x4bba50 | sub_4BBA50 | 30 | main.c |
| 0x4bc680 | sgl_boot_hardware_4BC680 | 228 | main.c |
| 0x4bc880 | sub_4BC880 | 173 | arc.h, main.c |
| 0x4bca00 | sub_4BCA00 | 46 | main.c, sgl.h, worldrender.c |
| 0x4bccc0 | sub_4BCCC0 | 584 | main.c |
| 0x4bd180 | frame_limiter_4BD180 | 116 | main.c |
| 0x4bd680 | sub_4BD680 | 189 | minimap.c |
| 0x4be060 | worldload_navmap_4BE060 | 72 | worldload.h |
| 0x4c0a20 | create_main_window_4C0A20 | 295 | main.c |
| 0x4c0d30 | sub_4C0D30 | 208 | main.c |
| 0x4c1230 | sub_4C1230 | 846 | main.c |
| 0x4c1780 | sub_4C1780 | 93 | subscreen.c, worldrender.c |
| 0x4c58d0 | sub_4C58D0 | 913 | worldrender.c |
| 0x54f330 | ensure_tex_54F330 | 440 | worldrender.c, worldsim_snapshot.c |
| 0x54f7e0 | sub_54F7E0 | 2480 | worldrender.c |
| 0x551000 | parse_let_551000 | 660 | worldrender.c, worldrender.h |
| 0x552900 | sub_552900 | 104 | worldrender.c |
| 0x589360 | sub_589360 | 2686 | worldrender.c, worldrender.h |
| 0x593bf0 | sub_593BF0 | 93 | minimap.c |
| 0x59c200 | sub_59C200 | 310 | minimap.c |
| 0x59c590 | sub_59C590 | 784 | minimap.c, minimap.h |
| 0x59ca00 | sub_59CA00 | 878 | minimap.c, minimap.h, worldrender.h |
| 0x59ceb0 | sub_59CEB0 | 631 | minimap.c, minimap.h |
| 0x59d400 | minimap_set_view_59D400 | 317 | minimap.c, minimap.h |
| 0x59d780 | sub_59D780 | 280 | minimap.c |
| 0x64be10 | _WinMain@16 | 24 | main.c |

## SGL-DLL refs (34) — RE'd in `ddraw_Dll.dll`, not in this table

These `0x05xxxxxx` VAs are referenced from src/ but belong to the
separate SGL renderer DLL (IDA target `sgl`). Listed
here so they read as progress, not as dangling references.

`0x5001060 0x5001a90 0x5003c50 0x500e7e0 0x500edb0 0x500fcf0 0x5012e60 0x5012ff0 0x5013500 0x5013800 0x5013dd0 0x5014740 0x5015440 0x5016630 0x5016770 0x50167c0 0x501bf30 0x501bf60 0x501c2a0 0x501d5b0 0x501d9d0 0x501d9f0 0x501dbf0 0x501de60 0x5021360 0x5024630 0x50246f0 0x5024cb0 0x50250e0 0x50419f6 0x5050ad0 0x5050d70 0x50512b8 0x50921fb`

