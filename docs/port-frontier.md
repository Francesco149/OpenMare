# OpenMare — port frontier (what to port next)

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py && python3 tools/gen_frontier.py`.

The unported, non-thunk, engine-proper functions already **called by ported code** — the natural next chips. A **leaf** has all of its
own engine callees ported, so it can land today with zero new dependencies. Sorted by how many ported callers want it.

OpenMare's src/ is still a thin drop-in shell, so this set is small today and grows as ports land. For the *forward* port path (WinMain → title → menu → campaign) that isn't yet reachable from
ported code, see `ROADMAP.md`.

- frontier functions: **25**
- of those, zero-dependency **leaves: 15** (recommended order below)

## Leaf shortlist — portable today (top 40 by ported-caller count)

| VA | size | ported callers | band |
|----|-----:|---------------:|------|
| 0x4bae80 | 53 | 2 | main loop + texture cache + arc/glcfg + CScreenList |
| 0x4c1b90 | 7 | 1 | (unsurveyed) |
| 0x402960 | 12 | 1 | early/runtime + low-level helpers |
| 0x464400 | 13 | 1 | MFC widget / cache init helpers (0x42ecc0 family) |
| 0x402de0 | 19 | 1 | early/runtime + low-level helpers |
| 0x4bb9d0 | 22 | 1 | main loop + texture cache + arc/glcfg + CScreenList |
| 0x402940 | 25 | 1 | early/runtime + low-level helpers |
| 0x4643a0 | 32 | 1 | MFC widget / cache init helpers (0x42ecc0 family) |
| 0x4c1b20 | 58 | 1 | (unsurveyed) |
| 0x5311d0 | 133 | 1 | (unsurveyed) |
| 0x4bbe40 | 164 | 1 | main loop + texture cache + arc/glcfg + CScreenList |
| 0x4b2b00 | 204 | 1 | main loop + texture cache + arc/glcfg + CScreenList |
| 0x464730 | 205 | 1 | MFC widget / cache init helpers (0x42ecc0 family) |
| 0x4b1650 | 208 | 1 | main loop + texture cache + arc/glcfg + CScreenList |
| 0x41caa0 | 580 | 1 | (unsurveyed) |

## Full frontier by address band

### early/runtime + low-level helpers (4)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x402960 | 12 | 1 | 0 | ✓ |
| 0x402de0 | 19 | 1 | 0 | ✓ |
| 0x402940 | 25 | 1 | 0 | ✓ |
| 0x4028d0 | 99 | 1 | 3 |  |

### (unsurveyed) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x41caa0 | 580 | 1 | 0 | ✓ |
| 0x422fc0 | 1002 | 1 | 9 |  |

### (unsurveyed) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x41caa0 | 580 | 1 | 0 | ✓ |
| 0x422fc0 | 1002 | 1 | 9 |  |

### (unsurveyed) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x41caa0 | 580 | 1 | 0 | ✓ |
| 0x422fc0 | 1002 | 1 | 9 |  |

### (unsurveyed) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x41caa0 | 580 | 1 | 0 | ✓ |
| 0x422fc0 | 1002 | 1 | 9 |  |

### MFC widget / cache init helpers (0x42ecc0 family) (5)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x464400 | 13 | 1 | 0 | ✓ |
| 0x4643a0 | 32 | 1 | 0 | ✓ |
| 0x4649f0 | 99 | 1 | 1 |  |
| 0x464730 | 205 | 1 | 0 | ✓ |
| 0x464410 | 280 | 1 | 1 |  |

### (unsurveyed) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x41caa0 | 580 | 1 | 0 | ✓ |
| 0x422fc0 | 1002 | 1 | 9 |  |

### main loop + texture cache + arc/glcfg + CScreenList (10)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4bae80 | 53 | 2 | 0 | ✓ |
| 0x4bb9d0 | 22 | 1 | 0 | ✓ |
| 0x4be060 | 72 | 1 | 1 |  |
| 0x4be0b0 | 93 | 1 | 1 |  |
| 0x4bbe40 | 164 | 1 | 0 | ✓ |
| 0x4b2b00 | 204 | 1 | 0 | ✓ |
| 0x4b1650 | 208 | 1 | 0 | ✓ |
| 0x4bf110 | 218 | 1 | 4 |  |
| 0x4b57c0 | 244 | 1 | 1 |  |
| 0x4b8940 | 247 | 1 | 1 |  |

### (unsurveyed) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x41caa0 | 580 | 1 | 0 | ✓ |
| 0x422fc0 | 1002 | 1 | 9 |  |

### (unsurveyed) (6)

| VA | size | ported callers | unported deps | leaf |
|----|-----:|---------------:|--------------:|:----:|
| 0x4c1b90 | 7 | 1 | 0 | ✓ |
| 0x4c1b20 | 58 | 1 | 0 | ✓ |
| 0x503ac0 | 61 | 1 | 1 |  |
| 0x5311d0 | 133 | 1 | 0 | ✓ |
| 0x41caa0 | 580 | 1 | 0 | ✓ |
| 0x422fc0 | 1002 | 1 | 9 |  |

