# OpenMare — port frontier (what to port next)

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py && python3 tools/gen_frontier.py`.

The unported, non-thunk, engine-proper functions already **called by ported code** — the natural next chips. A **leaf** has all of its
own engine callees ported, so it can land today with zero new dependencies. Sorted by how many ported callers want it.

OpenMare's src/ is still a thin drop-in shell, so this set is small today and grows as ports land. For the *forward* port path (WinMain → title → menu → campaign) that isn't yet reachable from
ported code, see `ROADMAP.md`.

- frontier functions: **583**
- of those, zero-dependency **leaves: 248** (recommended order below)

## Leaf shortlist — portable today (top 40 by ported-caller count)

| VA | size | ported callers | band |
|----|-----:|---------------:|------|
| 0x4d8cf0 | 182 | 11 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x44f940 | 55 | 9 | menu/UI framework + AIL audio + NPC sim + pathfinding |
| 0x402750 | 7 | 5 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x4f9650 | 28 | 4 | contract bytecode VM + town economy + char mgmt + world tick + ships |
| 0x46c350 | 36 | 4 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x4b9730 | 17 | 3 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4f3980 | 23 | 3 | contract bytecode VM + town economy + char mgmt + world tick + ships |
| 0x512ae0 | 58 | 3 | settlement data + caravan logistics + diplomacy + building + naval ops |
| 0x512a60 | 125 | 3 | settlement data + caravan logistics + diplomacy + building + naval ops |
| 0x58dac0 | 126 | 3 | NPC AI + hex pathfinding + map tile render + melee |
| 0x4f9930 | 128 | 3 | contract bytecode VM + town economy + char mgmt + world tick + ships |
| 0x612c90 | 129 | 3 | game-mechanics engine + town screens + sea battle + commodities |
| 0x446d50 | 292 | 3 | menu/UI framework + AIL audio + NPC sim + pathfinding |
| 0x4d6780 | 408 | 3 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x4c1b90 | 7 | 2 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x4b7850 | 8 | 2 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4d2ec0 | 9 | 2 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x4bb7a0 | 14 | 2 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4b70c0 | 16 | 2 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x40a940 | 25 | 2 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x40a960 | 25 | 2 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x533e80 | 31 | 2 | settlement data + caravan logistics + diplomacy + building + naval ops |
| 0x4f3ad0 | 32 | 2 | contract bytecode VM + town economy + char mgmt + world tick + ships |
| 0x4aee50 | 35 | 2 | screen dispatcher + world view + archive load + SGL thunks |
| 0x4bae80 | 53 | 2 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4429d0 | 58 | 2 | menu/UI framework + AIL audio + NPC sim + pathfinding |
| 0x4c1b20 | 58 | 2 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x503ac0 | 61 | 2 | contract bytecode VM + town economy + char mgmt + world tick + ships |
| 0x4c7780 | 69 | 2 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x460680 | 103 | 2 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x4aebc0 | 128 | 2 | screen dispatcher + world view + archive load + SGL thunks |
| 0x48fdf0 | 133 | 2 | UI render dispatcher + unit sprite anim + fleet inventory overlay |
| 0x4aec40 | 134 | 2 | screen dispatcher + world view + archive load + SGL thunks |
| 0x612d20 | 134 | 2 | game-mechanics engine + town screens + sea battle + commodities |
| 0x4f95c0 | 141 | 2 | contract bytecode VM + town economy + char mgmt + world tick + ships |
| 0x4d6a50 | 147 | 2 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x586d90 | 161 | 2 | NPC AI + hex pathfinding + map tile render + melee |
| 0x40a990 | 162 | 2 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x611cd0 | 176 | 2 | game-mechanics engine + town screens + sea battle + commodities |
| 0x4349a0 | 184 | 2 | game-screen setup + frame logic + save/load + title->menu dispatch |

## Full frontier by address band

### class ctors + arc CPR file-IO + adapter enum + screen renderers (11)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x402750 | 7 | 5 | 0 | ✓ |
| 0x40a940 | 25 | 2 | 0 | ✓ |
| 0x40a960 | 25 | 2 | 0 | ✓ |
| 0x40a990 | 162 | 2 | 0 | ✓ |
| 0x402960 | 12 | 1 | 0 | ✓ |
| 0x402de0 | 19 | 1 | 0 | ✓ |
| 0x402940 | 25 | 1 | 0 | ✓ |
| 0x40ea20 | 44 | 1 | 1 |  |
| 0x40e120 | 69 | 1 | 0 | ✓ |
| 0x4028d0 | 99 | 1 | 3 |  |
| 0x40aad0 | 226 | 1 | 0 | ✓ |

### city/cargo/route/Kontor UI + dialog/string formatting (2)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x41d9b0 | 2885 | 3 | 11 |  |
| 0x41caa0 | 580 | 1 | 0 | ✓ |

### CGameScreen + dialog dispatch + game init (0x42ecc0) (9)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x42b4c0 | 473 | 3 | 2 |  |
| 0x42da50 | 115 | 2 | 1 |  |
| 0x42a6c0 | 580 | 2 | 1 |  |
| 0x424d50 | 11267 | 2 | 87 |  |
| 0x42cd90 | 181 | 1 | 1 |  |
| 0x42e080 | 326 | 1 | 3 |  |
| 0x42fea0 | 372 | 1 | 5 |  |
| 0x42aae0 | 664 | 1 | 3 |  |
| 0x422fc0 | 1002 | 1 | 7 |  |

### game-screen setup + frame logic + save/load + title->menu dispatch (14)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4349a0 | 184 | 2 | 0 | ✓ |
| 0x43e4f0 | 89 | 1 | 3 |  |
| 0x43edb0 | 193 | 1 | 0 | ✓ |
| 0x434c40 | 230 | 1 | 4 |  |
| 0x435130 | 239 | 1 | 6 |  |
| 0x434b40 | 248 | 1 | 9 |  |
| 0x43ea60 | 370 | 1 | 3 |  |
| 0x43fba0 | 372 | 1 | 4 |  |
| 0x4381e0 | 375 | 1 | 2 |  |
| 0x43e8e0 | 380 | 1 | 2 |  |
| 0x43c450 | 409 | 1 | 6 |  |
| 0x43f2b0 | 434 | 1 | 3 |  |
| 0x431cc0 | 541 | 1 | 3 |  |
| 0x438ea0 | 1088 | 1 | 5 |  |

### menu/UI framework + AIL audio + NPC sim + pathfinding (13)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x44f940 | 55 | 9 | 0 | ✓ |
| 0x446d50 | 292 | 3 | 0 | ✓ |
| 0x4429d0 | 58 | 2 | 0 | ✓ |
| 0x444c10 | 125 | 1 | 1 |  |
| 0x444c90 | 148 | 1 | 0 | ✓ |
| 0x44f490 | 427 | 1 | 1 |  |
| 0x448450 | 442 | 1 | 0 | ✓ |
| 0x4445a0 | 604 | 1 | 0 | ✓ |
| 0x444800 | 916 | 1 | 1 |  |
| 0x448780 | 1176 | 1 | 1 |  |
| 0x446f20 | 1448 | 1 | 0 | ✓ |
| 0x447580 | 2738 | 1 | 0 | ✓ |
| 0x445d50 | 3242 | 1 | 5 |  |

### harbor/convoy UI + scripting eval + viewport/dirty-rect + Miles (2)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x457c90 | 349 | 1 | 1 |  |
| 0x45e3d0 | 1357 | 1 | 2 |  |

### CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool (15)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x469380 | 396 | 7 | 4 |  |
| 0x469af0 | 4189 | 7 | 9 |  |
| 0x46c350 | 36 | 4 | 0 | ✓ |
| 0x460680 | 103 | 2 | 0 | ✓ |
| 0x4643a0 | 32 | 1 | 0 | ✓ |
| 0x464f30 | 43 | 1 | 1 |  |
| 0x4624a0 | 44 | 1 | 1 |  |
| 0x46c380 | 56 | 1 | 0 | ✓ |
| 0x4649f0 | 99 | 1 | 1 |  |
| 0x464ad0 | 102 | 1 | 3 |  |
| 0x462280 | 133 | 1 | 1 |  |
| 0x464730 | 205 | 1 | 0 | ✓ |
| 0x466320 | 268 | 1 | 0 | ✓ |
| 0x464410 | 280 | 1 | 1 |  |
| 0x4751d0 | 2496 | 1 | 15 |  |

### UI render dispatcher + unit sprite anim + fleet inventory overlay (8)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x48fdf0 | 133 | 2 | 0 | ✓ |
| 0x497ee0 | 369 | 2 | 5 |  |
| 0x49c0d0 | 462 | 2 | 2 |  |
| 0x4885a0 | 81 | 1 | 0 | ✓ |
| 0x499af0 | 202 | 1 | 0 | ✓ |
| 0x49b180 | 261 | 1 | 0 | ✓ |
| 0x49a2d0 | 347 | 1 | 1 |  |
| 0x499be0 | 749 | 1 | 0 | ✓ |

### screen dispatcher + world view + archive load + SGL thunks (22)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4aee50 | 35 | 2 | 0 | ✓ |
| 0x4aeea0 | 59 | 2 | 1 |  |
| 0x4aebc0 | 128 | 2 | 0 | ✓ |
| 0x4aec40 | 134 | 2 | 0 | ✓ |
| 0x4aecd0 | 372 | 2 | 0 | ✓ |
| 0x4aac00 | 481 | 2 | 3 |  |
| 0x4ac700 | 518 | 2 | 3 |  |
| 0x4a63c0 | 59 | 1 | 1 |  |
| 0x4a61b0 | 87 | 1 | 3 |  |
| 0x4acdd0 | 105 | 1 | 4 |  |
| 0x4aa2a0 | 151 | 1 | 1 |  |
| 0x4aa3f0 | 162 | 1 | 1 |  |
| 0x4aa340 | 167 | 1 | 1 |  |
| 0x4aa910 | 186 | 1 | 1 |  |
| 0x4aab10 | 235 | 1 | 1 |  |
| 0x4aafa0 | 300 | 1 | 0 | ✓ |
| 0x4aa9d0 | 308 | 1 | 2 |  |
| 0x4aa7c0 | 327 | 1 | 2 |  |
| 0x4a9ff0 | 466 | 1 | 1 |  |
| 0x4a89b0 | 529 | 1 | 4 |  |
| 0x4aa4a0 | 799 | 1 | 1 |  |
| 0x4ab420 | 1138 | 1 | 7 |  |

### main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader (33)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4b9730 | 17 | 3 | 0 | ✓ |
| 0x4b7850 | 8 | 2 | 0 | ✓ |
| 0x4bb7a0 | 14 | 2 | 0 | ✓ |
| 0x4b70c0 | 16 | 2 | 0 | ✓ |
| 0x4bae80 | 53 | 2 | 0 | ✓ |
| 0x4b4e30 | 54 | 2 | 1 |  |
| 0x4be0b0 | 93 | 2 | 1 |  |
| 0x4b1650 | 208 | 2 | 0 | ✓ |
| 0x4b8380 | 395 | 2 | 2 |  |
| 0x4b2210 | 10 | 1 | 0 | ✓ |
| 0x4b1640 | 11 | 1 | 1 |  |
| 0x4b0440 | 14 | 1 | 0 | ✓ |
| 0x4bb9d0 | 22 | 1 | 0 | ✓ |
| 0x4b77f0 | 24 | 1 | 0 | ✓ |
| 0x4bb390 | 38 | 1 | 0 | ✓ |
| 0x4b93e0 | 39 | 1 | 0 | ✓ |
| 0x4b1e10 | 62 | 1 | 0 | ✓ |
| 0x4b15f0 | 80 | 1 | 3 |  |
| 0x4b03e0 | 96 | 1 | 0 | ✓ |
| 0x4b1c40 | 103 | 1 | 0 | ✓ |
| 0x4b3d50 | 115 | 1 | 0 | ✓ |
| 0x4b4a60 | 143 | 1 | 2 |  |
| 0x4bd5e0 | 145 | 1 | 0 | ✓ |
| 0x4b4920 | 147 | 1 | 3 |  |
| 0x4bbe40 | 164 | 1 | 0 | ✓ |
| 0x4b2b00 | 204 | 1 | 0 | ✓ |
| 0x4bf110 | 218 | 1 | 4 |  |
| 0x4b8940 | 247 | 1 | 1 |  |
| 0x4b4af0 | 375 | 1 | 2 |  |
| 0x4b58c0 | 399 | 1 | 1 |  |
| 0x4b4eb0 | 563 | 1 | 3 |  |
| 0x4b5380 | 1042 | 1 | 4 |  |
| 0x4be1e0 | 1184 | 1 | 5 |  |

### window/input init + vec/matrix math + sim economy + mem/list utils (46)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4d8cf0 | 182 | 11 | 0 | ✓ |
| 0x4d6780 | 408 | 3 | 0 | ✓ |
| 0x4c1b90 | 7 | 2 | 0 | ✓ |
| 0x4d2ec0 | 9 | 2 | 0 | ✓ |
| 0x4c1b20 | 58 | 2 | 0 | ✓ |
| 0x4c7780 | 69 | 2 | 0 | ✓ |
| 0x4d6a50 | 147 | 2 | 0 | ✓ |
| 0x4d5900 | 417 | 2 | 0 | ✓ |
| 0x4cab50 | 11 | 1 | 0 | ✓ |
| 0x4c7c30 | 18 | 1 | 0 | ✓ |
| 0x4c67a0 | 20 | 1 | 0 | ✓ |
| 0x4d2e20 | 21 | 1 | 0 | ✓ |
| 0x4d2d80 | 35 | 1 | 0 | ✓ |
| 0x4d6af0 | 73 | 1 | 0 | ✓ |
| 0x4c9970 | 117 | 1 | 1 |  |
| 0x4c99f0 | 122 | 1 | 0 | ✓ |
| 0x4d69d0 | 125 | 1 | 0 | ✓ |
| 0x4c6000 | 128 | 1 | 1 |  |
| 0x4d8f00 | 165 | 1 | 1 |  |
| 0x4d2ed0 | 190 | 1 | 2 |  |
| 0x4dde70 | 194 | 1 | 3 |  |
| 0x4daf10 | 204 | 1 | 1 |  |
| 0x4d6680 | 224 | 1 | 3 |  |
| 0x4dd400 | 231 | 1 | 0 | ✓ |
| 0x4c9790 | 238 | 1 | 3 |  |
| 0x4d74c0 | 259 | 1 | 0 | ✓ |
| 0x4d6b40 | 261 | 1 | 1 |  |
| 0x4dcd90 | 269 | 1 | 0 | ✓ |
| 0x4db100 | 280 | 1 | 0 | ✓ |
| 0x4d60b0 | 281 | 1 | 0 | ✓ |
| 0x4dc6b0 | 321 | 1 | 1 |  |
| 0x4d7960 | 346 | 1 | 0 | ✓ |
| 0x4dca90 | 348 | 1 | 0 | ✓ |
| 0x4dcbf0 | 402 | 1 | 0 | ✓ |
| 0x4c7a90 | 414 | 1 | 5 |  |
| 0x4da860 | 490 | 1 | 0 | ✓ |
| 0x4dd790 | 557 | 1 | 0 | ✓ |
| 0x4ddc00 | 565 | 1 | 1 |  |
| 0x4dd530 | 606 | 1 | 0 | ✓ |
| 0x4dc800 | 653 | 1 | 0 | ✓ |
| 0x4da510 | 845 | 1 | 1 |  |
| 0x4d98f0 | 889 | 1 | 1 |  |
| 0x4dab00 | 1032 | 1 | 2 |  |
| 0x4dcea0 | 1069 | 1 | 1 |  |
| 0x4ddf40 | 1392 | 1 | 1 |  |
| 0x4deba0 | 4340 | 1 | 6 |  |

### contract bytecode VM + town economy + char mgmt + world tick + ships (68)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4f9650 | 28 | 4 | 0 | ✓ |
| 0x4f3980 | 23 | 3 | 0 | ✓ |
| 0x4f9930 | 128 | 3 | 0 | ✓ |
| 0x4f3ad0 | 32 | 2 | 0 | ✓ |
| 0x503ac0 | 61 | 2 | 0 | ✓ |
| 0x4f95c0 | 141 | 2 | 0 | ✓ |
| 0x505b60 | 197 | 2 | 1 |  |
| 0x50b250 | 2094 | 2 | 4 |  |
| 0x4f6ce0 | 11 | 1 | 0 | ✓ |
| 0x4f39a0 | 31 | 1 | 0 | ✓ |
| 0x4f9390 | 33 | 1 | 0 | ✓ |
| 0x5048c0 | 57 | 1 | 1 |  |
| 0x50e340 | 58 | 1 | 0 | ✓ |
| 0x4f9120 | 78 | 1 | 0 | ✓ |
| 0x500ec0 | 78 | 1 | 0 | ✓ |
| 0x4f8eb0 | 87 | 1 | 0 | ✓ |
| 0x4fac70 | 93 | 1 | 0 | ✓ |
| 0x5098b0 | 114 | 1 | 0 | ✓ |
| 0x509a50 | 134 | 1 | 1 |  |
| 0x50cfb0 | 134 | 1 | 0 | ✓ |
| 0x4f6c10 | 136 | 1 | 0 | ✓ |
| 0x4fe2d0 | 142 | 1 | 1 |  |
| 0x50a4e0 | 151 | 1 | 1 |  |
| 0x4e94a4 | 185 | 1 | 1 |  |
| 0x50e280 | 191 | 1 | 0 | ✓ |
| 0x4f34a4 | 192 | 1 | 0 | ✓ |
| 0x4f4940 | 209 | 1 | 6 |  |
| 0x4f3264 | 233 | 1 | 0 | ✓ |
| 0x5004c0 | 290 | 1 | 0 | ✓ |
| 0x4f8560 | 295 | 1 | 1 |  |
| 0x4fe420 | 311 | 1 | 1 |  |
| 0x4f3354 | 330 | 1 | 1 |  |
| 0x4f42b0 | 334 | 1 | 0 | ✓ |
| 0x504970 | 335 | 1 | 0 | ✓ |
| 0x4f4400 | 336 | 1 | 1 |  |
| 0x4ecdf4 | 363 | 1 | 1 |  |
| 0x4e8684 | 371 | 1 | 0 | ✓ |
| 0x4f99b0 | 389 | 1 | 0 | ✓ |
| 0x50dc50 | 392 | 1 | 1 |  |
| 0x50cc90 | 437 | 1 | 0 | ✓ |
| 0x4e43e4 | 476 | 1 | 1 |  |
| 0x4ec934 | 480 | 1 | 0 | ✓ |
| 0x4f3af0 | 495 | 1 | 3 |  |
| 0x4fdf50 | 509 | 1 | 0 | ✓ |
| 0x4f69b0 | 536 | 1 | 1 |  |
| 0x4f5d80 | 580 | 1 | 7 |  |
| 0x509d10 | 612 | 1 | 3 |  |
| 0x4e3f44 | 708 | 1 | 1 |  |
| 0x4ecb14 | 726 | 1 | 0 | ✓ |
| 0x4e6744 | 769 | 1 | 0 | ✓ |
| 0x4fe557 | 789 | 1 | 1 |  |
| 0x5063c0 | 801 | 1 | 8 |  |
| 0x4e2824 | 892 | 1 | 0 | ✓ |
| 0x4e45c4 | 954 | 1 | 3 |  |
| 0x4f4550 | 974 | 1 | 1 |  |
| 0x50ac40 | 997 | 1 | 6 |  |
| 0x508660 | 1074 | 1 | 3 |  |
| 0x4e8804 | 1173 | 1 | 1 |  |
| 0x4f9c80 | 1201 | 1 | 0 | ✓ |
| 0x4ea0d4 | 1213 | 1 | 1 |  |
| 0x4e9564 | 1315 | 1 | 7 |  |
| 0x509250 | 1382 | 1 | 2 |  |
| 0x4e7c74 | 1414 | 1 | 3 |  |
| 0x4e38b4 | 1639 | 1 | 2 |  |
| 0x4f7bb0 | 2470 | 1 | 6 |  |
| 0x4e4a44 | 2997 | 1 | 3 |  |
| 0x4e6a54 | 4020 | 1 | 13 |  |
| 0x4ecf64 | 24270 | 1 | 51 |  |

### settlement data + caravan logistics + diplomacy + building + naval ops (240)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x512ae0 | 58 | 3 | 0 | ✓ |
| 0x512a60 | 125 | 3 | 0 | ✓ |
| 0x533e80 | 31 | 2 | 0 | ✓ |
| 0x515ae0 | 152 | 2 | 1 |  |
| 0x547f10 | 180 | 2 | 2 |  |
| 0x521240 | 193 | 2 | 1 |  |
| 0x51a2c0 | 218 | 2 | 0 | ✓ |
| 0x522b20 | 328 | 2 | 4 |  |
| 0x5116f0 | 388 | 2 | 1 |  |
| 0x519920 | 555 | 2 | 2 |  |
| 0x5196b0 | 610 | 2 | 0 | ✓ |
| 0x5193f0 | 693 | 2 | 0 | ✓ |
| 0x54b230 | 715 | 2 | 3 |  |
| 0x52a360 | 1122 | 2 | 4 |  |
| 0x531d50 | 1339 | 2 | 11 |  |
| 0x54c400 | 7 | 1 | 0 | ✓ |
| 0x54c3f0 | 9 | 1 | 0 | ✓ |
| 0x52de00 | 15 | 1 | 0 | ✓ |
| 0x511000 | 18 | 1 | 0 | ✓ |
| 0x54c3b0 | 21 | 1 | 0 | ✓ |
| 0x54c390 | 22 | 1 | 0 | ✓ |
| 0x52de70 | 23 | 1 | 0 | ✓ |
| 0x54c4e0 | 24 | 1 | 0 | ✓ |
| 0x5548b0 | 25 | 1 | 1 |  |
| 0x5549f0 | 25 | 1 | 1 |  |
| 0x554d40 | 25 | 1 | 1 |  |
| 0x556080 | 25 | 1 | 1 |  |
| 0x556160 | 25 | 1 | 1 |  |
| 0x556240 | 25 | 1 | 1 |  |
| 0x556de0 | 25 | 1 | 1 |  |
| 0x556ec0 | 25 | 1 | 1 |  |
| 0x556fa0 | 25 | 1 | 1 |  |
| 0x5570e0 | 25 | 1 | 1 |  |
| 0x5571c0 | 25 | 1 | 1 |  |
| 0x5572a0 | 25 | 1 | 1 |  |
| 0x52a150 | 27 | 1 | 0 | ✓ |
| 0x515d00 | 28 | 1 | 0 | ✓ |
| 0x51a3a0 | 28 | 1 | 0 | ✓ |
| 0x554c70 | 28 | 1 | 0 | ✓ |
| 0x51a4c0 | 29 | 1 | 0 | ✓ |
| 0x544e30 | 29 | 1 | 0 | ✓ |
| 0x54e2d0 | 29 | 1 | 1 |  |
| 0x554af0 | 29 | 1 | 1 |  |
| 0x5303e0 | 31 | 1 | 0 | ✓ |
| 0x544de0 | 31 | 1 | 0 | ✓ |
| 0x543da0 | 33 | 1 | 0 | ✓ |
| 0x544e00 | 33 | 1 | 0 | ✓ |
| 0x5512d0 | 34 | 1 | 1 |  |
| 0x551300 | 34 | 1 | 1 |  |
| 0x558d00 | 34 | 1 | 1 |  |
| 0x5100f0 | 36 | 1 | 0 | ✓ |
| 0x52e1a0 | 38 | 1 | 0 | ✓ |
| 0x517260 | 50 | 1 | 1 |  |
| 0x5440a0 | 52 | 1 | 0 | ✓ |
| 0x534090 | 61 | 1 | 0 | ✓ |
| 0x52b0d0 | 63 | 1 | 0 | ✓ |
| 0x51a470 | 71 | 1 | 0 | ✓ |
| 0x526a50 | 73 | 1 | 1 |  |
| 0x54bd80 | 76 | 1 | 0 | ✓ |
| 0x513760 | 77 | 1 | 2 |  |
| 0x533840 | 77 | 1 | 0 | ✓ |
| 0x525ee0 | 80 | 1 | 0 | ✓ |
| 0x54a420 | 92 | 1 | 2 |  |
| 0x515d30 | 94 | 1 | 0 | ✓ |
| 0x53da30 | 94 | 1 | 1 |  |
| 0x5185c0 | 97 | 1 | 0 | ✓ |
| 0x5348b0 | 103 | 1 | 0 | ✓ |
| 0x552820 | 108 | 1 | 5 |  |
| 0x544830 | 109 | 1 | 0 | ✓ |
| 0x554190 | 109 | 1 | 4 |  |
| 0x53fca0 | 110 | 1 | 1 |  |
| 0x557bb0 | 110 | 1 | 1 |  |
| 0x51d680 | 112 | 1 | 0 | ✓ |
| 0x53ec30 | 118 | 1 | 0 | ✓ |
| 0x5436d0 | 118 | 1 | 2 |  |
| 0x53ad10 | 122 | 1 | 1 |  |
| 0x53fa80 | 122 | 1 | 1 |  |
| 0x52a8d0 | 123 | 1 | 0 | ✓ |
| 0x54e520 | 127 | 1 | 0 | ✓ |
| 0x539f30 | 129 | 1 | 0 | ✓ |
| 0x53e9c0 | 129 | 1 | 0 | ✓ |
| 0x556380 | 129 | 1 | 5 |  |
| 0x51d5f0 | 130 | 1 | 0 | ✓ |
| 0x539c60 | 132 | 1 | 0 | ✓ |
| 0x53dbf0 | 135 | 1 | 1 |  |
| 0x538930 | 137 | 1 | 1 |  |
| 0x5434e0 | 137 | 1 | 7 |  |
| 0x5144a0 | 139 | 1 | 1 |  |
| 0x5424d0 | 139 | 1 | 1 |  |
| 0x543570 | 142 | 1 | 1 |  |
| 0x53b440 | 143 | 1 | 0 | ✓ |
| 0x539270 | 144 | 1 | 1 |  |
| 0x540490 | 144 | 1 | 2 |  |
| 0x53a010 | 145 | 1 | 0 | ✓ |
| 0x5159c0 | 146 | 1 | 0 | ✓ |
| 0x518d60 | 148 | 1 | 0 | ✓ |
| 0x542e40 | 149 | 1 | 2 |  |
| 0x554e60 | 149 | 1 | 7 |  |
| 0x53d990 | 150 | 1 | 2 |  |
| 0x54f290 | 152 | 1 | 0 | ✓ |
| 0x542380 | 159 | 1 | 0 | ✓ |
| 0x541cc0 | 166 | 1 | 3 |  |
| 0x516b10 | 168 | 1 | 0 | ✓ |
| 0x5261d0 | 168 | 1 | 1 |  |
| 0x512ba0 | 169 | 1 | 0 | ✓ |
| 0x5269a0 | 170 | 1 | 1 |  |
| 0x542420 | 170 | 1 | 3 |  |
| 0x549940 | 170 | 1 | 2 |  |
| 0x519fc0 | 171 | 1 | 1 |  |
| 0x51d410 | 172 | 1 | 0 | ✓ |
| 0x5176c0 | 173 | 1 | 0 | ✓ |
| 0x542980 | 173 | 1 | 1 |  |
| 0x5535f0 | 174 | 1 | 4 |  |
| 0x5557e0 | 174 | 1 | 5 |  |
| 0x5389c0 | 180 | 1 | 0 | ✓ |
| 0x53ac50 | 180 | 1 | 1 |  |
| 0x53ca30 | 181 | 1 | 1 |  |
| 0x51a750 | 187 | 1 | 1 |  |
| 0x53a0b0 | 187 | 1 | 0 | ✓ |
| 0x53b010 | 187 | 1 | 2 |  |
| 0x539cf0 | 193 | 1 | 0 | ✓ |
| 0x53e7c0 | 196 | 1 | 2 |  |
| 0x538800 | 197 | 1 | 0 | ✓ |
| 0x54beb0 | 201 | 1 | 0 | ✓ |
| 0x53edf0 | 206 | 1 | 1 |  |
| 0x53af30 | 211 | 1 | 0 | ✓ |
| 0x53a170 | 213 | 1 | 2 |  |
| 0x54bdd0 | 213 | 1 | 0 | ✓ |
| 0x5181d0 | 219 | 1 | 0 | ✓ |
| 0x51ab20 | 220 | 1 | 0 | ✓ |
| 0x543810 | 232 | 1 | 3 |  |
| 0x549040 | 235 | 1 | 4 |  |
| 0x5419c0 | 236 | 1 | 1 |  |
| 0x512c50 | 237 | 1 | 0 | ✓ |
| 0x52a9e0 | 239 | 1 | 0 | ✓ |
| 0x53fd10 | 242 | 1 | 1 |  |
| 0x515c00 | 247 | 1 | 1 |  |
| 0x540f50 | 252 | 1 | 0 | ✓ |
| 0x5414e0 | 252 | 1 | 0 | ✓ |
| 0x5482d0 | 254 | 1 | 3 |  |
| 0x538000 | 255 | 1 | 1 |  |
| 0x53ad90 | 256 | 1 | 0 | ✓ |
| 0x52bd80 | 258 | 1 | 0 | ✓ |
| 0x519170 | 261 | 1 | 0 | ✓ |
| 0x539b50 | 261 | 1 | 1 |  |
| 0x537dd0 | 262 | 1 | 0 | ✓ |
| 0x53d5c0 | 262 | 1 | 0 | ✓ |
| 0x53b4d0 | 266 | 1 | 0 | ✓ |
| 0x516170 | 270 | 1 | 7 |  |
| 0x53ddf0 | 271 | 1 | 2 |  |
| 0x53f8b0 | 273 | 1 | 1 |  |
| 0x537ee0 | 278 | 1 | 1 |  |
| 0x5415e0 | 280 | 1 | 0 | ✓ |
| 0x53a2c0 | 281 | 1 | 1 |  |
| 0x53ce30 | 281 | 1 | 5 |  |
| 0x53b0d0 | 284 | 1 | 1 |  |
| 0x542860 | 285 | 1 | 3 |  |
| 0x53d190 | 286 | 1 | 2 |  |
| 0x51e780 | 287 | 1 | 5 |  |
| 0x541050 | 290 | 1 | 0 | ✓ |
| 0x53e890 | 293 | 1 | 0 | ✓ |
| 0x51d4c0 | 297 | 1 | 0 | ✓ |
| 0x513ec0 | 307 | 1 | 2 |  |
| 0x53ecb0 | 307 | 1 | 3 |  |
| 0x541700 | 312 | 1 | 0 | ✓ |
| 0x549190 | 315 | 1 | 1 |  |
| 0x5386c0 | 319 | 1 | 0 | ✓ |
| 0x541200 | 323 | 1 | 1 |  |
| 0x53cce0 | 327 | 1 | 2 |  |
| 0x541380 | 344 | 1 | 0 | ✓ |
| 0x538c40 | 350 | 1 | 1 |  |
| 0x53da90 | 350 | 1 | 2 |  |
| 0x53fb00 | 359 | 1 | 2 |  |
| 0x53eac0 | 361 | 1 | 1 |  |
| 0x539dc0 | 362 | 1 | 2 |  |
| 0x517e00 | 365 | 1 | 0 | ✓ |
| 0x519280 | 367 | 1 | 0 | ✓ |
| 0x541840 | 374 | 1 | 2 |  |
| 0x52d7d0 | 376 | 1 | 1 |  |
| 0x51b890 | 377 | 1 | 2 |  |
| 0x53fea0 | 381 | 1 | 0 | ✓ |
| 0x518ff0 | 382 | 1 | 2 |  |
| 0x5110e0 | 385 | 1 | 0 | ✓ |
| 0x547fd0 | 389 | 1 | 0 | ✓ |
| 0x53e480 | 395 | 1 | 0 | ✓ |
| 0x53caf0 | 402 | 1 | 0 | ✓ |
| 0x5421e0 | 402 | 1 | 5 |  |
| 0x518e00 | 410 | 1 | 0 | ✓ |
| 0x52b110 | 419 | 1 | 0 | ✓ |
| 0x539990 | 422 | 1 | 2 |  |
| 0x537c20 | 427 | 1 | 3 |  |
| 0x53e610 | 428 | 1 | 1 |  |
| 0x5499f0 | 429 | 1 | 2 |  |
| 0x514b80 | 438 | 1 | 2 |  |
| 0x538a80 | 445 | 1 | 1 |  |
| 0x53cf50 | 458 | 1 | 6 |  |
| 0x52ea80 | 463 | 1 | 0 | ✓ |
| 0x53a620 | 483 | 1 | 1 |  |
| 0x53c840 | 495 | 1 | 1 |  |
| 0x53b850 | 496 | 1 | 5 |  |
| 0x5513f0 | 497 | 1 | 5 |  |
| 0x53a810 | 499 | 1 | 0 | ✓ |
| 0x541ab0 | 521 | 1 | 5 |  |
| 0x52ec50 | 564 | 1 | 0 | ✓ |
| 0x53aa10 | 570 | 1 | 1 |  |
| 0x53a3e0 | 575 | 1 | 0 | ✓ |
| 0x53b1f0 | 580 | 1 | 1 |  |
| 0x53ba40 | 585 | 1 | 1 |  |
| 0x540240 | 587 | 1 | 1 |  |
| 0x51a070 | 590 | 1 | 2 |  |
| 0x5340d0 | 602 | 1 | 1 |  |
| 0x53c050 | 612 | 1 | 0 | ✓ |
| 0x53b5e0 | 618 | 1 | 0 | ✓ |
| 0x5244f0 | 650 | 1 | 5 |  |
| 0x53d6d0 | 700 | 1 | 0 | ✓ |
| 0x5256f0 | 735 | 1 | 2 |  |
| 0x5316e0 | 741 | 1 | 2 |  |
| 0x521580 | 892 | 1 | 2 |  |
| 0x52b2c0 | 925 | 1 | 0 | ✓ |
| 0x51ba10 | 927 | 1 | 22 |  |
| 0x53bc90 | 954 | 1 | 1 |  |
| 0x5299f0 | 970 | 1 | 2 |  |
| 0x514530 | 999 | 1 | 7 |  |
| 0x542a30 | 1031 | 1 | 8 |  |
| 0x5483d0 | 1048 | 1 | 2 |  |
| 0x538de0 | 1060 | 1 | 3 |  |
| 0x541d70 | 1133 | 1 | 12 |  |
| 0x53c2c0 | 1358 | 1 | 2 |  |
| 0x5326e0 | 1369 | 1 | 3 |  |
| 0x542f10 | 1382 | 1 | 0 | ✓ |
| 0x53df00 | 1401 | 1 | 2 |  |
| 0x537670 | 1447 | 1 | 1 |  |
| 0x514d40 | 1454 | 1 | 6 |  |
| 0x5492d0 | 1646 | 1 | 0 | ✓ |
| 0x528e60 | 1935 | 1 | 6 |  |
| 0x557d10 | 1953 | 1 | 36 |  |
| 0x53eec0 | 2115 | 1 | 6 |  |
| 0x540520 | 2596 | 1 | 10 |  |
| 0x522c70 | 3004 | 1 | 12 |  |
| 0x521900 | 3369 | 1 | 12 |  |

### NPC AI + hex pathfinding + map tile render + melee (72)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x58dac0 | 126 | 3 | 0 | ✓ |
| 0x590610 | 101 | 2 | 3 |  |
| 0x586d90 | 161 | 2 | 0 | ✓ |
| 0x599040 | 996 | 2 | 14 |  |
| 0x5928a0 | 1223 | 2 | 3 |  |
| 0x586e40 | 11 | 1 | 1 |  |
| 0x5813f0 | 25 | 1 | 1 |  |
| 0x581650 | 25 | 1 | 1 |  |
| 0x581fb0 | 25 | 1 | 1 |  |
| 0x582220 | 25 | 1 | 1 |  |
| 0x582390 | 25 | 1 | 1 |  |
| 0x583660 | 25 | 1 | 1 |  |
| 0x583720 | 25 | 1 | 1 |  |
| 0x5837e0 | 25 | 1 | 1 |  |
| 0x5838a0 | 25 | 1 | 1 |  |
| 0x583960 | 25 | 1 | 1 |  |
| 0x583a20 | 25 | 1 | 1 |  |
| 0x583d20 | 25 | 1 | 1 |  |
| 0x584840 | 25 | 1 | 1 |  |
| 0x584920 | 25 | 1 | 1 |  |
| 0x584ce0 | 25 | 1 | 1 |  |
| 0x584e00 | 25 | 1 | 1 |  |
| 0x584ec0 | 25 | 1 | 1 |  |
| 0x581300 | 29 | 1 | 1 |  |
| 0x5814d0 | 29 | 1 | 1 |  |
| 0x581d50 | 29 | 1 | 1 |  |
| 0x582e50 | 29 | 1 | 1 |  |
| 0x584040 | 29 | 1 | 1 |  |
| 0x584b10 | 29 | 1 | 1 |  |
| 0x5822a0 | 31 | 1 | 1 |  |
| 0x584210 | 33 | 1 | 1 |  |
| 0x582470 | 35 | 1 | 1 |  |
| 0x586030 | 44 | 1 | 0 | ✓ |
| 0x586ce0 | 46 | 1 | 0 | ✓ |
| 0x580f80 | 47 | 1 | 0 | ✓ |
| 0x568c40 | 50 | 1 | 0 | ✓ |
| 0x58cf70 | 56 | 1 | 0 | ✓ |
| 0x580990 | 72 | 1 | 1 |  |
| 0x586e50 | 85 | 1 | 1 |  |
| 0x59b4b0 | 85 | 1 | 0 | ✓ |
| 0x5825f0 | 86 | 1 | 0 | ✓ |
| 0x59dbe0 | 87 | 1 | 0 | ✓ |
| 0x582130 | 90 | 1 | 0 | ✓ |
| 0x568ab0 | 101 | 1 | 0 | ✓ |
| 0x582f20 | 112 | 1 | 3 |  |
| 0x5629d0 | 116 | 1 | 1 |  |
| 0x586d10 | 116 | 1 | 1 |  |
| 0x58cfb0 | 116 | 1 | 0 | ✓ |
| 0x595c10 | 129 | 1 | 0 | ✓ |
| 0x589130 | 140 | 1 | 3 |  |
| 0x58b5f0 | 144 | 1 | 0 | ✓ |
| 0x58b3f0 | 145 | 1 | 0 | ✓ |
| 0x59d540 | 148 | 1 | 0 | ✓ |
| 0x59b410 | 151 | 1 | 0 | ✓ |
| 0x590d70 | 163 | 1 | 0 | ✓ |
| 0x599d40 | 207 | 1 | 1 |  |
| 0x580da0 | 213 | 1 | 1 |  |
| 0x58a920 | 270 | 1 | 3 |  |
| 0x582650 | 275 | 1 | 1 |  |
| 0x58d030 | 280 | 1 | 1 |  |
| 0x58b090 | 286 | 1 | 1 |  |
| 0x59a090 | 331 | 1 | 2 |  |
| 0x58e760 | 345 | 1 | 2 |  |
| 0x59da40 | 402 | 1 | 0 | ✓ |
| 0x58a310 | 467 | 1 | 9 |  |
| 0x58db40 | 548 | 1 | 3 |  |
| 0x58b1b0 | 565 | 1 | 4 |  |
| 0x598280 | 607 | 1 | 4 |  |
| 0x58ad30 | 861 | 1 | 3 |  |
| 0x589ed0 | 872 | 1 | 10 |  |
| 0x58f4e0 | 2314 | 1 | 9 |  |
| 0x595ca0 | 4594 | 1 | 10 |  |

### game-mechanics engine + town screens + sea battle + commodities (28)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x612c90 | 129 | 3 | 0 | ✓ |
| 0x618a30 | 682 | 3 | 1 |  |
| 0x6141d0 | 1728 | 3 | 4 |  |
| 0x61a750 | 36 | 2 | 1 |  |
| 0x612d20 | 134 | 2 | 0 | ✓ |
| 0x611cd0 | 176 | 2 | 0 | ✓ |
| 0x6107b9 | 877 | 2 | 1 |  |
| 0x60234c | 1147 | 2 | 1 |  |
| 0x61a780 | 12 | 1 | 0 | ✓ |
| 0x60d259 | 52 | 1 | 0 | ✓ |
| 0x607990 | 58 | 1 | 0 | ✓ |
| 0x5c6ba0 | 66 | 1 | 0 | ✓ |
| 0x5e94b0 | 70 | 1 | 0 | ✓ |
| 0x5c6740 | 92 | 1 | 0 | ✓ |
| 0x6116a9 | 118 | 1 | 0 | ✓ |
| 0x5c6bf0 | 144 | 1 | 1 |  |
| 0x611309 | 181 | 1 | 0 | ✓ |
| 0x612930 | 232 | 1 | 0 | ✓ |
| 0x62b860 | 256 | 1 | 1 |  |
| 0x611e50 | 335 | 1 | 4 |  |
| 0x60fec9 | 521 | 1 | 2 |  |
| 0x62be90 | 526 | 1 | 2 |  |
| 0x5ffc10 | 527 | 1 | 2 |  |
| 0x62dd70 | 562 | 1 | 5 |  |
| 0x613da0 | 701 | 1 | 1 |  |
| 0x62e970 | 1075 | 1 | 2 |  |
| 0x62f5a0 | 1514 | 1 | 0 | ✓ |
| 0x60f479 | 2637 | 1 | 2 |  |

