# OpenMare — port frontier (what to port next)

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py && python3 tools/gen_frontier.py`.

The unported, non-thunk, engine-proper functions already **called by ported code** — the natural next chips. A **leaf** has all of its
own engine callees ported, so it can land today with zero new dependencies. Sorted by how many ported callers want it.

OpenMare's src/ is still a thin drop-in shell, so this set is small today and grows as ports land. For the *forward* port path (WinMain → title → menu → campaign) that isn't yet reachable from
ported code, see `ROADMAP.md`.

- frontier functions: **85**
- of those, zero-dependency **leaves: 38** (recommended order below)

## Leaf shortlist — portable today (top 40 by ported-caller count)

| VA | size | ported callers | band |
|----|-----:|---------------:|------|
| 0x402750 | 7 | 4 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x4b7850 | 8 | 2 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4bae80 | 53 | 2 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4c1b90 | 7 | 1 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x4d2ec0 | 9 | 1 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x4b2210 | 10 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x402960 | 12 | 1 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x464400 | 13 | 1 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x4bb7a0 | 14 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4b70c0 | 16 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x402de0 | 19 | 1 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x4bb9d0 | 22 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x535740 | 23 | 1 | settlement data + caravan logistics + diplomacy + building + naval ops |
| 0x5303c0 | 24 | 1 | settlement data + caravan logistics + diplomacy + building + naval ops |
| 0x402940 | 25 | 1 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x4643a0 | 32 | 1 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x58cf70 | 56 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x4429d0 | 58 | 1 | menu/UI framework + AIL audio + NPC sim + pathfinding |
| 0x4c1b20 | 58 | 1 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x59dbe0 | 87 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x568ab0 | 101 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x460680 | 103 | 1 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x593b70 | 114 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x4b3d50 | 115 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4c78b0 | 129 | 1 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x595c10 | 129 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x5311d0 | 133 | 1 | settlement data + caravan logistics + diplomacy + building + naval ops |
| 0x58b5f0 | 144 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x58b3f0 | 145 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x59b410 | 151 | 1 | NPC AI + hex pathfinding + map tile render + melee |
| 0x4bbe40 | 164 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4349a0 | 184 | 1 | game-screen setup + frame logic + save/load + title->menu dispatch |
| 0x4b2b00 | 204 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x464730 | 205 | 1 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x4b1650 | 208 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4f99b0 | 389 | 1 | contract bytecode VM + town economy + char mgmt + world tick + ships |
| 0x41caa0 | 580 | 1 | city/cargo/route/Kontor UI + dialog/string formatting |
| 0x62f5a0 | 1514 | 1 | game-mechanics engine + town screens + sea battle + commodities |

## Full frontier by address band

### class ctors + arc CPR file-IO + adapter enum + screen renderers (5)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x402750 | 7 | 4 | 0 | ✓ |
| 0x402960 | 12 | 1 | 0 | ✓ |
| 0x402de0 | 19 | 1 | 0 | ✓ |
| 0x402940 | 25 | 1 | 0 | ✓ |
| 0x4028d0 | 99 | 1 | 3 |  |

### city/cargo/route/Kontor UI + dialog/string formatting (1)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x41caa0 | 580 | 1 | 0 | ✓ |

### CGameScreen + dialog dispatch + game init (0x42ecc0) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x42da50 | 115 | 1 | 1 |  |
| 0x42cd90 | 181 | 1 | 1 |  |
| 0x42e080 | 326 | 1 | 3 |  |
| 0x42a6c0 | 580 | 1 | 1 |  |
| 0x42aae0 | 664 | 1 | 3 |  |
| 0x422fc0 | 1002 | 1 | 9 |  |

### game-screen setup + frame logic + save/load + title->menu dispatch (9)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x43e040 | 43 | 1 | 3 |  |
| 0x43e148 | 158 | 1 | 5 |  |
| 0x4349a0 | 184 | 1 | 0 | ✓ |
| 0x43edb0 | 193 | 1 | 1 |  |
| 0x43ea60 | 370 | 1 | 3 |  |
| 0x43fba0 | 372 | 1 | 4 |  |
| 0x43e8e0 | 380 | 1 | 2 |  |
| 0x43f2b0 | 434 | 1 | 4 |  |
| 0x438ea0 | 1088 | 1 | 5 |  |

### menu/UI framework + AIL audio + NPC sim + pathfinding (2)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x444ba0 | 42 | 1 | 1 |  |
| 0x4429d0 | 58 | 1 | 0 | ✓ |

### CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x464400 | 13 | 1 | 0 | ✓ |
| 0x4643a0 | 32 | 1 | 0 | ✓ |
| 0x4649f0 | 99 | 1 | 1 |  |
| 0x460680 | 103 | 1 | 0 | ✓ |
| 0x464730 | 205 | 1 | 0 | ✓ |
| 0x464410 | 280 | 1 | 1 |  |

### UI render dispatcher + unit sprite anim + fleet inventory overlay (3)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x49a2d0 | 347 | 1 | 1 |  |
| 0x497ee0 | 369 | 1 | 5 |  |
| 0x49c0d0 | 462 | 1 | 2 |  |

### screen dispatcher + world view + archive load + SGL thunks (1)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4ac700 | 518 | 1 | 3 |  |

### main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader (15)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4b7850 | 8 | 2 | 0 | ✓ |
| 0x4bae80 | 53 | 2 | 0 | ✓ |
| 0x4b2210 | 10 | 1 | 0 | ✓ |
| 0x4bb7a0 | 14 | 1 | 0 | ✓ |
| 0x4b70c0 | 16 | 1 | 0 | ✓ |
| 0x4bb9d0 | 22 | 1 | 0 | ✓ |
| 0x4be0b0 | 93 | 1 | 1 |  |
| 0x4b3d50 | 115 | 1 | 0 | ✓ |
| 0x4bbe40 | 164 | 1 | 0 | ✓ |
| 0x4bd680 | 189 | 1 | 1 |  |
| 0x4b2b00 | 204 | 1 | 0 | ✓ |
| 0x4b1650 | 208 | 1 | 0 | ✓ |
| 0x4bf110 | 218 | 1 | 4 |  |
| 0x4b8940 | 247 | 1 | 1 |  |
| 0x4be1e0 | 1184 | 1 | 5 |  |

### window/input init + vec/matrix math + sim economy + mem/list utils (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4d2ec0 | 9 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x4c78b0 | 129 | 1 | 0 | ✓ |
| 0x4d8f00 | 165 | 1 | 1 |  |
| 0x4d2ed0 | 190 | 1 | 2 |  |

### contract bytecode VM + town economy + char mgmt + world tick + ships (2)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x4f99b0 | 389 | 1 | 0 | ✓ |

### settlement data + caravan logistics + diplomacy + building + naval ops (8)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x535740 | 23 | 1 | 0 | ✓ |
| 0x5303c0 | 24 | 1 | 0 | ✓ |
| 0x54aa70 | 97 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x547f10 | 180 | 1 | 4 |  |
| 0x54b230 | 715 | 1 | 4 |  |
| 0x521580 | 892 | 1 | 6 |  |
| 0x546870 | 2589 | 1 | 27 |  |

### NPC AI + hex pathfinding + map tile render + melee (19)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x58cf70 | 56 | 1 | 0 | ✓ |
| 0x59dbe0 | 87 | 1 | 0 | ✓ |
| 0x568ab0 | 101 | 1 | 0 | ✓ |
| 0x593b70 | 114 | 1 | 0 | ✓ |
| 0x586d10 | 116 | 1 | 1 |  |
| 0x595c10 | 129 | 1 | 0 | ✓ |
| 0x589130 | 140 | 1 | 3 |  |
| 0x58b5f0 | 144 | 1 | 0 | ✓ |
| 0x58b3f0 | 145 | 1 | 0 | ✓ |
| 0x59b410 | 151 | 1 | 0 | ✓ |
| 0x58a920 | 270 | 1 | 3 |  |
| 0x58b090 | 286 | 1 | 1 |  |
| 0x58b1b0 | 565 | 1 | 4 |  |
| 0x598280 | 607 | 1 | 4 |  |
| 0x59ceb0 | 631 | 1 | 1 |  |
| 0x58ad30 | 861 | 1 | 3 |  |
| 0x5928a0 | 1223 | 1 | 3 |  |
| 0x58f4e0 | 2314 | 1 | 9 |  |
| 0x595ca0 | 4594 | 1 | 10 |  |

### game-mechanics engine + town screens + sea battle + commodities (2)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x62f5a0 | 1514 | 1 | 0 | ✓ |
| 0x6141d0 | 1728 | 1 | 7 |  |

