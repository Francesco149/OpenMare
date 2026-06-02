# OpenMare — port frontier (what to port next)

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py && python3 tools/gen_frontier.py`.

The unported, non-thunk, engine-proper functions already **called by ported code** — the natural next chips. A **leaf** has all of its
own engine callees ported, so it can land today with zero new dependencies. Sorted by how many ported callers want it.

OpenMare's src/ is still a thin drop-in shell, so this set is small today and grows as ports land. For the *forward* port path (WinMain → title → menu → campaign) that isn't yet reachable from
ported code, see `ROADMAP.md`.

- frontier functions: **28**
- of those, zero-dependency **leaves: 18** (recommended order below)

## Leaf shortlist — portable today (top 40 by ported-caller count)

| VA | size | ported callers | band |
|----|-----:|---------------:|------|
| 0x4bae80 | 53 | 2 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4c1b90 | 7 | 1 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x4b7850 | 8 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x402960 | 12 | 1 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x464400 | 13 | 1 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x4bb7a0 | 14 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x402de0 | 19 | 1 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x4bb9d0 | 22 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x402940 | 25 | 1 | class ctors + arc CPR file-IO + adapter enum + screen renderers |
| 0x4643a0 | 32 | 1 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x4c1b20 | 58 | 1 | window/input init + vec/matrix math + sim economy + mem/list utils |
| 0x4b3d50 | 115 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x5311d0 | 133 | 1 | settlement data + caravan logistics + diplomacy + building + naval ops |
| 0x4bbe40 | 164 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x4b2b00 | 204 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x464730 | 205 | 1 | CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool |
| 0x4b1650 | 208 | 1 | main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader |
| 0x41caa0 | 580 | 1 | city/cargo/route/Kontor UI + dialog/string formatting |

## Full frontier by address band

### class ctors + arc CPR file-IO + adapter enum + screen renderers (4)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x402960 | 12 | 1 | 0 | ✓ |
| 0x402de0 | 19 | 1 | 0 | ✓ |
| 0x402940 | 25 | 1 | 0 | ✓ |
| 0x4028d0 | 99 | 1 | 3 |  |

### city/cargo/route/Kontor UI + dialog/string formatting (1)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x41caa0 | 580 | 1 | 0 | ✓ |

### CGameScreen + dialog dispatch + game init (0x42ecc0) (1)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x422fc0 | 1002 | 1 | 9 |  |

### CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool (5)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x464400 | 13 | 1 | 0 | ✓ |
| 0x4643a0 | 32 | 1 | 0 | ✓ |
| 0x4649f0 | 99 | 1 | 1 |  |
| 0x464730 | 205 | 1 | 0 | ✓ |
| 0x464410 | 280 | 1 | 1 |  |

### main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader (13)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4bae80 | 53 | 2 | 0 | ✓ |
| 0x4b7850 | 8 | 1 | 0 | ✓ |
| 0x4bb7a0 | 14 | 1 | 0 | ✓ |
| 0x4bb9d0 | 22 | 1 | 0 | ✓ |
| 0x4be060 | 72 | 1 | 1 |  |
| 0x4be0b0 | 93 | 1 | 1 |  |
| 0x4b3d50 | 115 | 1 | 0 | ✓ |
| 0x4bbe40 | 164 | 1 | 0 | ✓ |
| 0x4bd680 | 189 | 1 | 1 |  |
| 0x4b2b00 | 204 | 1 | 0 | ✓ |
| 0x4b1650 | 208 | 1 | 0 | ✓ |
| 0x4bf110 | 218 | 1 | 4 |  |
| 0x4b8940 | 247 | 1 | 1 |  |

### window/input init + vec/matrix math + sim economy + mem/list utils (2)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |

### contract bytecode VM + town economy + char mgmt + world tick + ships (1)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x503ac0 | 61 | 1 | 1 |  |

### settlement data + caravan logistics + diplomacy + building + naval ops (1)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x5311d0 | 133 | 1 | 0 | ✓ |

