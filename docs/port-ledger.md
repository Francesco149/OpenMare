# OpenMare — port ledger

> **DERIVED FILE** — regenerate with `python3 tools/gen_port_ledger.py`.
> See `STATUS.md` for the headline.

Per-engine-function port status, derived from `functions.csv` (universe)
and `FUN_<va>` provenance references in `src/` (each port carries a
`FUN_<va>` comment). A function is **tested** when its src module
has a matching `tests/test_<stem>.c`. This is the answer to
*"is FUN_x done?"* at a glance.

## Summary

- engine-proper functions (below `0x630000`): **4164** — the real port universe
- library tail (CRT/STL/MFC, linked not ported): 5018
- non-thunk engine functions total: 9182 (of 9217 incl. thunks)
- touched: **306** (7.0% of engine-proper) — tested 258, ported 48
- code bytes touched: **9.6%** (169,685 / 1,767,587 B of engine-proper)
- unported: **8876**
- orphan refs in src/ not in this table: 50 (34 are SGL-DLL `0x05*`, 16 other)

## tested (258) — ported + host unit suite

| VA | name | size | src |
|----|------|-----:|-----|
| 0x40a8f0 | FUN_0040a8f0 | 4 | trade_window.c |
| 0x43d030 | FUN_0043d030 | 4029 | main.c, menu_scene.c, menu_scene.h |
| 0x444ba0 | FUN_00444ba0 | 42 | worldsave.h |
| 0x444d30 | FUN_00444d30 | 734 | navmap.c, navmap.h, worldload.h |
| 0x445010 | FUN_00445010 | 3387 | ships.h, worldsave.c, worldsave.h |
| 0x4482c0 | FUN_004482c0 | 390 | worldsave.c, worldsave.h |
| 0x453df0 | FUN_00453df0 | 56 | ships.c |
| 0x45bf80 | FUN_0045bf80 | 129 | worldsave.c |
| 0x4778a0 | FUN_004778a0 | 290 | ships.h |
| 0x494990 | FUN_00494990 | 233 | ships.h |
| 0x494a80 | FUN_00494a80 | 104 | ships.h |
| 0x497130 | FUN_00497130 | 3461 | worldtick.h |
| 0x4a8cf0 | FUN_004a8cf0 | 2457 | op_queue.h, outfitting.h, trade_window.c (+1) |
| 0x4ad680 | FUN_004ad680 | 522 | view.h |
| 0x4b1980 | FUN_004b1980 | 245 | view.c, view.h |
| 0x4b1b10 | FUN_004b1b10 | 56 | view.c, view.h |
| 0x4b1b50 | FUN_004b1b50 | 80 | view.c, view.h |
| 0x4b1ba0 | FUN_004b1ba0 | 11 | view.c, view.h |
| 0x4b21a0 | FUN_004b21a0 | 89 | view.c, view.h |
| 0x4b2200 | FUN_004b2200 | 4 | view.c, view.h |
| 0x4b2220 | FUN_004b2220 | 4 | view.c, view.h |
| 0x4b57c0 | FUN_004b57c0 | 244 | view.c, view.h |
| 0x4b8a40 | FUN_004b8a40 | 1023 | main.c, view.h |
| 0x4b92c0 | FUN_004b92c0 | 23 | view.c |
| 0x4b9650 | FUN_004b9650 | 103 | worldcam.h |
| 0x4b96c0 | FUN_004b96c0 | 99 | view.c, view.h |
| 0x4bb140 | FUN_004bb140 | 6 | view.c, view.h |
| 0x4bb780 | FUN_004bb780 | 6 | view.c, view.h |
| 0x4bc010 | FUN_004bc010 | 1647 | glcfg.c, glcfg.h, main.c |
| 0x4bdae0 | FUN_004bdae0 | 21 | view.c, view.h |
| 0x4c78b0 | FUN_004c78b0 | 129 | trade_window.h |
| 0x4caad0 | FUN_004caad0 | 126 | menu_scene.h |
| 0x4d32f0 | FUN_004d32f0 | 147 | worldsave.c, worldsave.h |
| 0x4d4bc0 | FUN_004d4bc0 | 155 | worldsave.c, worldsave.h |
| 0x4d4dd0 | FUN_004d4dd0 | 165 | ships.h |
| 0x4d6350 | FUN_004d6350 | 343 | worldsave.c, worldsave.h |
| 0x4d6530 | FUN_004d6530 | 326 | ships.h |
| 0x4d81e0 | FUN_004d81e0 | 825 | worldsave.c, worldsave.h |
| 0x4d85c0 | FUN_004d85c0 | 1126 | worldsave.h |
| 0x4d8db0 | FUN_004d8db0 | 30 | ships.h |
| 0x4d8dd0 | FUN_004d8dd0 | 158 | worldsave.h |
| 0x4f3a40 | FUN_004f3a40 | 133 | worldsave.c, worldsave.h |
| 0x4f4100 | FUN_004f4100 | 419 | worldsave.c, worldsave.h |
| 0x4f6240 | FUN_004f6240 | 467 | worldsave.c, worldsave.h |
| 0x4f6420 | FUN_004f6420 | 46 | worldsave.c, worldsave.h |
| 0x4f6450 | FUN_004f6450 | 27 | worldsave.c, worldsave.h |
| 0x4f6fa0 | FUN_004f6fa0 | 789 | worldsave.c, worldsave.h |
| 0x4f8690 | FUN_004f8690 | 423 | trade_book.c, trade_book.h, trade_op.h |
| 0x4f8840 | FUN_004f8840 | 413 | trade_book.c, trade_book.h, trade_op.h |
| 0x4f9050 | FUN_004f9050 | 193 | ships.h |
| 0x4f9220 | FUN_004f9220 | 82 | econ_tick.c, econ_tick.h |
| 0x4f9770 | FUN_004f9770 | 437 | tow.c, tow.h, worldsave.c (+1) |
| 0x4f9b40 | FUN_004f9b40 | 307 | tow.c, tow.h, worldload.h |
| 0x4fdeb0 | FUN_004fdeb0 | 156 | worldsave.c |
| 0x4fe240 | FUN_004fe240 | 101 | worldsave.c, worldsave.h |
| 0x4febb0 | FUN_004febb0 | 21 | worldsave.c |
| 0x4febd0 | FUN_004febd0 | 342 | worldsave.c, worldsave.h |
| 0x4feff0 | FUN_004feff0 | 736 | worldsave.c, worldsave.h |
| 0x4ff6f0 | FUN_004ff6f0 | 137 | warehouse.c, warehouse.h |
| 0x5006f0 | FUN_005006f0 | 174 | econ_tick.c, econ_tick.h |
| 0x5007a0 | FUN_005007a0 | 115 | trade_op.c, trade_op.h, warehouse.c |
| 0x500820 | FUN_00500820 | 152 | econ_tick.c, econ_tick.h |
| 0x5014e0 | FUN_005014e0 | 411 | worldsave.c |
| 0x501680 | FUN_00501680 | 100 | ships.c, ships.h |
| 0x5017f0 | FUN_005017f0 | 996 | ships.c, ships.h |
| 0x501be0 | FUN_00501be0 | 496 | ships.c, ships.h |
| 0x501e10 | FUN_00501e10 | 152 | ships.c, ships.h |
| 0x501eb0 | FUN_00501eb0 | 606 | ships.c, ships.h |
| 0x502110 | FUN_00502110 | 2271 | ships.c, ships.h |
| 0x5029f0 | FUN_005029f0 | 297 | ships.c, ships.h |
| 0x503230 | FUN_00503230 | 1725 | ships.h |
| 0x503930 | FUN_00503930 | 181 | ships.c, ships.h |
| 0x503b50 | FUN_00503b50 | 405 | ships.c, ships.h |
| 0x503cf0 | FUN_00503cf0 | 69 | ships.c, ships.h |
| 0x504230 | FUN_00504230 | 1303 | worldsave.c, worldsave.h |
| 0x5051e0 | FUN_005051e0 | 170 | ships.c, ships.h |
| 0x505290 | FUN_00505290 | 303 | ships.c |
| 0x5053c0 | FUN_005053c0 | 1602 | ships.c, ships.h |
| 0x505c30 | FUN_00505c30 | 85 | ships.c, ships.h |
| 0x505c90 | FUN_00505c90 | 1522 | ships.h |
| 0x5062f0 | FUN_005062f0 | 197 | ships.c, ships.h |
| 0x506720 | FUN_00506720 | 5519 | ships.c, ships.h |
| 0x507d60 | FUN_00507d60 | 570 | ships.c, ships.h |
| 0x507fb0 | FUN_00507fb0 | 1018 | ships.c, ships.h |
| 0x5090e0 | FUN_005090e0 | 360 | ships.c, ships.h |
| 0x5097c0 | FUN_005097c0 | 229 | ships.h |
| 0x509ae0 | FUN_00509ae0 | 162 | ships.c, ships.h |
| 0x509b90 | FUN_00509b90 | 381 | ships.c, ships.h |
| 0x509f80 | FUN_00509f80 | 630 | ships.c, ships.h |
| 0x50a240 | FUN_0050a240 | 108 | ships.c, ships.h |
| 0x50a3d0 | FUN_0050a3d0 | 267 | ships.c, ships.h |
| 0x50a580 | FUN_0050a580 | 1368 | ships.c, ships.h |
| 0x50b030 | FUN_0050b030 | 533 | ships.h |
| 0x50ba80 | FUN_0050ba80 | 436 | ships.h |
| 0x50bc40 | FUN_0050bc40 | 909 | ships.h |
| 0x50ce50 | FUN_0050ce50 | 352 | ships.c, ships.h |
| 0x50d040 | FUN_0050d040 | 122 | ships.c, ships.h |
| 0x50d0c0 | FUN_0050d0c0 | 483 | ships.c, ships.h |
| 0x50d9e0 | FUN_0050d9e0 | 613 | ships.h |
| 0x50fca0 | FUN_0050fca0 | 33 | worldsave.c |
| 0x50fd40 | FUN_0050fd40 | 182 | worldsave.c, worldsave.h |
| 0x510070 | FUN_00510070 | 117 | worldsave.c, worldsave.h |
| 0x511270 | FUN_00511270 | 1027 | worldsave.c |
| 0x511690 | FUN_00511690 | 87 | worldsave.c, worldsave.h |
| 0x511e30 | FUN_00511e30 | 910 | worldsave.c, worldsave.h |
| 0x512d40 | FUN_00512d40 | 626 | worldsave.h |
| 0x5131b0 | FUN_005131b0 | 1263 | worldsave.c, worldsave.h |
| 0x513720 | FUN_00513720 | 54 | worldsave.c, worldsave.h |
| 0x5138b0 | FUN_005138b0 | 389 | worldsave.c, worldsave.h |
| 0x513a40 | FUN_00513a40 | 352 | worldsave.c |
| 0x514000 | FUN_00514000 | 1170 | ships.c, ships.h |
| 0x515360 | FUN_00515360 | 1008 | ships.h |
| 0x515d20 | FUN_00515d20 | 14 | worldcam.c, worldcam.h |
| 0x516520 | FUN_00516520 | 793 | worldsave.c, worldsave.h |
| 0x516840 | FUN_00516840 | 103 | ships.c, ships.h |
| 0x5169c0 | FUN_005169c0 | 239 | ships.h |
| 0x516bc0 | FUN_00516bc0 | 252 | ships.c, ships.h |
| 0x516cc0 | FUN_00516cc0 | 1058 | ships.h |
| 0x5170f0 | FUN_005170f0 | 117 | ships.c, ships.h |
| 0x517170 | FUN_00517170 | 102 | ships.c, ships.h |
| 0x5172a0 | FUN_005172a0 | 358 | ships.c |
| 0x517410 | FUN_00517410 | 440 | ships.h |
| 0x517770 | FUN_00517770 | 53 | outfitting.c, ships.c, ships.h |
| 0x517990 | FUN_00517990 | 639 | worldsave.c, worldsave.h |
| 0x517fe0 | FUN_00517fe0 | 219 | ships.c, ships.h |
| 0x5180c0 | FUN_005180c0 | 259 | ships.c, ships.h |
| 0x5182b0 | FUN_005182b0 | 420 | outfitting.c, ships.c, ships.h (+1) |
| 0x518860 | FUN_00518860 | 785 | ships.c, ships.h |
| 0x518b80 | FUN_00518b80 | 474 | ships.h |
| 0x519b50 | FUN_00519b50 | 70 | ships.h |
| 0x519ba0 | FUN_00519ba0 | 155 | ships.c, ships.h |
| 0x519c40 | FUN_00519c40 | 80 | ships.c, ships.h |
| 0x519c90 | FUN_00519c90 | 242 | ships.c, ships.h |
| 0x519d90 | FUN_00519d90 | 286 | ships.c, ships.h |
| 0x519eb0 | FUN_00519eb0 | 257 | ships.c, ships.h |
| 0x51a850 | FUN_0051a850 | 44 | worldsave.c |
| 0x51a9b0 | FUN_0051a9b0 | 248 | worldsave.c, worldsave.h |
| 0x51aab0 | FUN_0051aab0 | 112 | worldsave.c |
| 0x51b100 | FUN_0051b100 | 388 | worldsave.c |
| 0x51b520 | FUN_0051b520 | 695 | worldsave.c, worldsave.h |
| 0x51e8d0 | FUN_0051e8d0 | 199 | tow.h |
| 0x51ec10 | FUN_0051ec10 | 1079 | worldsave.c, worldsave.h |
| 0x51f100 | FUN_0051f100 | 239 | worldsave.c, worldsave.h |
| 0x51f1f0 | FUN_0051f1f0 | 34 | worldsave.h |
| 0x525e30 | FUN_00525e30 | 164 | worldsave.c, worldsave.h |
| 0x527ac0 | FUN_00527ac0 | 527 | worldsave.c, worldsave.h |
| 0x528070 | FUN_00528070 | 1319 | worldsave.c, worldsave.h |
| 0x528870 | FUN_00528870 | 315 | worldsave.c, worldsave.h |
| 0x529f90 | FUN_00529f90 | 133 | econ_tick.c, econ_tick.h |
| 0x52a020 | FUN_0052a020 | 123 | econ_tick.c, econ_tick.h |
| 0x52a2b0 | FUN_0052a2b0 | 163 | worldsave.c, worldsave.h |
| 0x52ac80 | FUN_0052ac80 | 76 | ships.h |
| 0x52bbe0 | FUN_0052bbe0 | 416 | worldsave.c, worldsave.h |
| 0x52df20 | FUN_0052df20 | 203 | worldsave.c, worldsave.h |
| 0x52e1d0 | FUN_0052e1d0 | 596 | economy.c, economy.h |
| 0x52e430 | FUN_0052e430 | 713 | economy.c, economy.h |
| 0x52f3e0 | FUN_0052f3e0 | 313 | economy.c, economy.h |
| 0x52fb60 | FUN_0052fb60 | 1741 | worldsave.c, worldsave.h |
| 0x5303c0 | FUN_005303c0 | 24 | econ_tick.c, minimap.c, trade_op.h (+1) |
| 0x530400 | FUN_00530400 | 40 | mtrack.c |
| 0x5308a0 | FUN_005308a0 | 1168 | office.c, office.h, op_queue.c (+1) |
| 0x530e80 | FUN_00530e80 | 548 | mtrack.h, op_queue.h, worldtick.c (+1) |
| 0x5310d0 | FUN_005310d0 | 142 | econ_tick.c, econ_tick.h, mtrack.h (+3) |
| 0x5311d0 | FUN_005311d0 | 133 | worldsave.h |
| 0x5315c0 | FUN_005315c0 | 274 | econ_tick.c, econ_tick.h, main.c (+2) |
| 0x531b70 | FUN_00531b70 | 45 | mtrack.c, mtrack.h, ships.h |
| 0x533da0 | FUN_00533da0 | 217 | worldsave.c, worldsave.h |
| 0x534830 | FUN_00534830 | 90 | worldsave.c, worldsave.h |
| 0x534f10 | FUN_00534f10 | 330 | ships.h |
| 0x5351d0 | FUN_005351d0 | 151 | worldsave.c, worldsave.h |
| 0x535400 | FUN_00535400 | 80 | ships.h |
| 0x535450 | FUN_00535450 | 466 | main.c, mtrack.c, mtrack.h (+3) |
| 0x535630 | FUN_00535630 | 97 | mtrack.c, mtrack.h |
| 0x535740 | FUN_00535740 | 23 | ships.h, worldtick.c, worldtick.h |
| 0x535760 | FUN_00535760 | 6349 | op_queue.c, op_queue.h, trade_op.h |
| 0x537340 | FUN_00537340 | 270 | op_queue.h, trade_op.c, trade_op.h |
| 0x537450 | FUN_00537450 | 434 | op_queue.h, trade_op.c, trade_op.h |
| 0x538100 | FUN_00538100 | 260 | op_queue.h, warehouse.c, warehouse.h |
| 0x538210 | FUN_00538210 | 1134 | op_queue.h, outfitting.c, outfitting.h (+1) |
| 0x539300 | FUN_00539300 | 937 | op_queue.h, trade_op.c, trade_op.h |
| 0x5396b0 | FUN_005396b0 | 647 | op_queue.h, warehouse.c, warehouse.h |
| 0x53d2b0 | FUN_0053d2b0 | 260 | op_queue.h, trade_op.c, trade_op.h |
| 0x53d3c0 | FUN_0053d3c0 | 368 | op_queue.h, trade_op.c, trade_op.h |
| 0x543dd0 | FUN_00543dd0 | 194 | op_queue.h |
| 0x543f10 | FUN_00543f10 | 239 | op_queue.c, op_queue.h |
| 0x544040 | FUN_00544040 | 95 | op_queue.h |
| 0x546620 | FUN_00546620 | 590 | main.c, worldtick.c, worldtick.h |
| 0x546870 | FUN_00546870 | 2589 | op_queue.h, worldtick.h |
| 0x549f40 | FUN_00549f40 | 975 | worldsave.c, worldsave.h |
| 0x54aa70 | FUN_0054aa70 | 97 | op_queue.c, op_queue.h, ships.h (+1) |
| 0x54c500 | FUN_0054c500 | 24 | worldsave.c |
| 0x54ca20 | FUN_0054ca20 | 278 | worldsave.c |
| 0x54cb40 | FUN_0054cb40 | 69 | worldsave.c, worldsave.h |
| 0x54ccc0 | FUN_0054ccc0 | 344 | worldsave.c |
| 0x54d010 | FUN_0054d010 | 13 | worldsave.h |
| 0x54d020 | FUN_0054d020 | 46 | worldsave.h |
| 0x54d100 | FUN_0054d100 | 205 | worldsave.c |
| 0x54da60 | FUN_0054da60 | 911 | worldsave.c, worldsave.h |
| 0x54ddf0 | FUN_0054ddf0 | 160 | worldsave.c, worldsave.h |
| 0x54de90 | FUN_0054de90 | 733 | mtrack.h, worldsave.c, worldsave.h (+1) |
| 0x558770 | FUN_00558770 | 1415 | creature.c, creature.h |
| 0x559470 | FUN_00559470 | 174 | creature.h |
| 0x5891c0 | FUN_005891c0 | 263 | office.h |
| 0x58a4f0 | FUN_0058a4f0 | 1071 | worldcam.h |
| 0x58b490 | FUN_0058b490 | 338 | worldcam.h |
| 0x58b680 | FUN_0058b680 | 182 | worldcam.h |
| 0x58e8c0 | FUN_0058e8c0 | 611 | arc.h, town.c, town.h (+2) |
| 0x58eb30 | FUN_0058eb30 | 1196 | arc.h, main.c, townrec.c (+6) |
| 0x58f1b0 | FUN_0058f1b0 | 421 | worldcam.c, worldcam.h |
| 0x590680 | FUN_00590680 | 441 | office.h |
| 0x590ae0 | FUN_00590ae0 | 474 | worldcam.c, worldcam.h |
| 0x590e20 | FUN_00590e20 | 264 | worldcam.h |
| 0x590f30 | FUN_00590f30 | 1208 | worldcam.h, worldrender.c, worldrender.h |
| 0x591440 | FUN_00591440 | 2058 | worldrender.c, worldsim_obj.h, worldsim_objtiles_data.h (+1) |
| 0x5c6c80 | FUN_005c6c80 | 120 | worldsave.c |
| 0x5fbf30 | FUN_005fbf30 | 175 | worldsave.c, worldsave.h |
| 0x5fbfe0 | FUN_005fbfe0 | 5412 | ships.h |
| 0x600660 | FUN_00600660 | 264 | worldsave.c, worldsave.h |
| 0x602a90 | FUN_00602a90 | 770 | worldsave.c, worldsave.h |
| 0x602ef0 | FUN_00602ef0 | 574 | worldsave.c, worldsave.h |
| 0x603a70 | FUN_00603a70 | 323 | worldsave.c, worldsave.h |
| 0x604600 | FUN_00604600 | 3613 | worldsave.c, worldsave.h |
| 0x605420 | FUN_00605420 | 6302 | ships.h |
| 0x608230 | FUN_00608230 | 259 | worldsave.c, worldsave.h |
| 0x611ae0 | FUN_00611ae0 | 495 | worldsave.c, worldsave.h |
| 0x611d80 | FUN_00611d80 | 200 | ships.h |
| 0x6127c0 | FUN_006127c0 | 354 | worldsave.c, worldsave.h |
| 0x612a20 | FUN_00612a20 | 350 | worldsave.c, worldsave.h |
| 0x612db0 | FUN_00612db0 | 291 | worldtick.c, worldtick.h |
| 0x6130b0 | FUN_006130b0 | 113 | ships.h |
| 0x6132c0 | FUN_006132c0 | 764 | ships.h |
| 0x6135c0 | FUN_006135c0 | 852 | ships.h |
| 0x613920 | FUN_00613920 | 396 | ships.h |
| 0x618f10 | FUN_00618f10 | 105 | worldsave.c, worldsave.h |
| 0x619450 | FUN_00619450 | 270 | worldsave.c, worldsave.h |
| 0x61a4e0 | FUN_0061a4e0 | 487 | worldsave.c, worldsave.h |
| 0x61a880 | FUN_0061a880 | 337 | worldsave.c, worldsave.h |
| 0x6263d0 | FUN_006263d0 | 192 | worldsave.c, worldsave.h |
| 0x627880 | FUN_00627880 | 81 | worldsave.h |
| 0x627ad0 | FUN_00627ad0 | 1171 | worldsave.c, worldsave.h |
| 0x627f70 | FUN_00627f70 | 571 | worldsave.c, worldsave.h |
| 0x6281f0 | FUN_006281f0 | 6713 | worldtick.h |
| 0x62b2b0 | FUN_0062b2b0 | 348 | worldsave.c, worldsave.h |
| 0x62e810 | FUN_0062e810 | 343 | worldsave.c, worldsave.h |
| 0x632780 | FUN_00632780 | 538 | worldsave.c, worldsave.h |
| 0x6334b0 | FUN_006334b0 | 108 | worldsave.c |
| 0x633730 | FUN_00633730 | 644 | worldsave.c, worldsave.h |
| 0x6339c0 | FUN_006339c0 | 199 | worldsave.c |
| 0x636920 | FUN_00636920 | 35 | worldsave.c |
| 0x6387e0 | FUN_006387e0 | 385 | savegame.c, savegame.h |
| 0x639da8 | FUN_00639da8 | 104 | worldsave.c |
| 0x639e9c | FUN_00639e9c | 106 | worldsave.c |
| 0x63a790 | FUN_0063a790 | 664 | worldsave.c |
| 0x63bd1a | FUN_0063bd1a | 164 | glcfg.c |
| 0x64f49c | FUN_0064f49c | 116 | glcfg.c |
| 0x64f7b9 | FUN_0064f7b9 | 41 | worldsave.c |
| 0x64f7e2 | FUN_0064f7e2 | 11 | worldsave.c |
| 0x6592c2 | FUN_006592c2 | 29 | view.c |

## ported (48) — reimplemented, no host test yet

| VA | name | size | src |
|----|------|-----:|-----|
| 0x402740 | FUN_00402740 | 16 | arc.c, arc.h |
| 0x402760 | FUN_00402760 | 30 | arc.c, arc.h |
| 0x402780 | FUN_00402780 | 28 | arc.c, arc.h |
| 0x4027a0 | FUN_004027a0 | 34 | arc.c, arc.h |
| 0x402860 | FUN_00402860 | 20 | arc.c, arc.h |
| 0x40cda0 | FUN_0040cda0 | 948 | main.c, sgl.h |
| 0x4285c0 | FUN_004285c0 | 1628 | worldrender.c |
| 0x428c70 | FUN_00428c70 | 202 | worldrender.c |
| 0x440b20 | FUN_00440b20 | 617 | worldrender.c |
| 0x463240 | FUN_00463240 | 2589 | main.c |
| 0x496c90 | FUN_00496c90 | 487 | subscreen.h |
| 0x498760 | FUN_00498760 | 4455 | main.c, subscreen.c |
| 0x4b8ff0 | FUN_004b8ff0 | 236 | main.c |
| 0x4b90e0 | FUN_004b90e0 | 105 | menu.c |
| 0x4b9150 | FUN_004b9150 | 235 | menu.c |
| 0x4bad00 | FUN_004bad00 | 213 | sgl_table.h |
| 0x4bb200 | FUN_004bb200 | 6 | main.c |
| 0x4bb260 | FUN_004bb260 | 14 | main.c |
| 0x4bb2a0 | FUN_004bb2a0 | 6 | minimap.c |
| 0x4bb440 | FUN_004bb440 | 6 | main.c |
| 0x4bb520 | FUN_004bb520 | 6 | main.c |
| 0x4bb590 | FUN_004bb590 | 6 | main.c |
| 0x4bba50 | FUN_004bba50 | 30 | main.c |
| 0x4bc680 | FUN_004bc680 | 228 | main.c |
| 0x4bc880 | FUN_004bc880 | 173 | arc.h, main.c |
| 0x4bca00 | FUN_004bca00 | 46 | main.c, sgl.h, worldrender.c |
| 0x4bccc0 | FUN_004bccc0 | 537 | main.c |
| 0x4bd180 | FUN_004bd180 | 116 | main.c |
| 0x4bd680 | FUN_004bd680 | 189 | minimap.c |
| 0x4be060 | FUN_004be060 | 72 | worldload.h |
| 0x4c0a20 | FUN_004c0a20 | 245 | main.c |
| 0x4c1230 | FUN_004c1230 | 846 | main.c |
| 0x4c1780 | FUN_004c1780 | 93 | subscreen.c, worldrender.c |
| 0x4c58d0 | FUN_004c58d0 | 913 | worldrender.c |
| 0x54f330 | FUN_0054f330 | 440 | worldrender.c, worldsim_snapshot.c |
| 0x54f7e0 | FUN_0054f7e0 | 2480 | worldrender.c |
| 0x551000 | FUN_00551000 | 660 | worldrender.c, worldrender.h |
| 0x552900 | FUN_00552900 | 104 | worldrender.c |
| 0x589360 | FUN_00589360 | 2686 | worldrender.c, worldrender.h |
| 0x593b70 | FUN_00593b70 | 114 | minimap.c |
| 0x593bf0 | FUN_00593bf0 | 93 | minimap.c |
| 0x59c200 | FUN_0059c200 | 310 | minimap.c |
| 0x59c590 | FUN_0059c590 | 784 | minimap.c, minimap.h |
| 0x59ca00 | FUN_0059ca00 | 878 | minimap.c, minimap.h, worldrender.h |
| 0x59ceb0 | FUN_0059ceb0 | 631 | minimap.c, minimap.h |
| 0x59d400 | FUN_0059d400 | 317 | minimap.c, minimap.h |
| 0x59d780 | FUN_0059d780 | 280 | minimap.c |
| 0x64be10 | FUN_0064be10 | 24 | main.c |

## SGL-DLL refs (34) — RE'd in `ddraw_Dll.dll`, not in this table

These `0x05xxxxxx` VAs are referenced from src/ but belong to the
separate SGL renderer DLL (Ghidra project `openmare-sgl`). Listed
here so they read as progress, not as dangling references.

`0x5001060 0x5001a90 0x5003c50 0x500e7e0 0x500edb0 0x500fcf0 0x5012e60 0x5012ff0 0x5013500 0x5013800 0x5013dd0 0x5014740 0x5015440 0x5016630 0x5016770 0x50167c0 0x501bf30 0x501bf60 0x501c2a0 0x501d5b0 0x501d9d0 0x501d9f0 0x501dbf0 0x501de60 0x5021360 0x5024630 0x50246f0 0x5024cb0 0x50250e0 0x50419f6 0x5050ad0 0x5050d70 0x50512b8 0x50921fb`

