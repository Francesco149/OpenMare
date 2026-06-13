# In-game SIM-OBJECT render layer (M3) — buildings / city wall / warehouses

Covers `Patrician3.exe` (ImageBase `0x00400000`). Resolves the long-deferred
*"the houses/ships/NPCs are a separate object renderer, a later milestone
(M3+)"* hand-wave (`findings/save-load.md` §pm26) into a fully-mapped
architecture + live ground truth.

> **Status:** architecture cracked + confirmed live (pm58); the **world-build
> creation chain is now RESOLVED + cross-validated** via a live placement
> write-trace (pm59 — see §"The world-build creation chain"). **No render port
> yet.** Still open: the placement *data source* (what the orchestrator iterates
> to choose each building's template + origin) and the `+0x3fc` id↔render-object
> registrar. The placement source is runtime sim state (not the `.town`), so
> this is genuinely M3 (the simulation), not an M2 finish.

## The gap (visually confirmed)

At the self-replayed new-game `INGAME` frame (studio `newgame-ingame`, town 0 /
Lübeck, 1280×1024), the port renders terrain + water + roads + **vegetation**
(trees/bushes) + the docks/piers + the full static UI chrome — all matching
retail. **Absent:** the entire built city — **houses, the city wall, the dock
warehouses, market stalls/goods, and NPCs.** That absence is ~all of the
settled diff (meanabs ~23, 61 % of px differ by >8). The terrain/veg/chrome are
already 1:1 (`findings/verified-parity.md`); the sim-object layer is the dominant
remaining INGAME gap.

## Why the `.town` can't give it (recap + new confirmation)

`findings/save-load.md` §pm26 established the `.town` carries only two grids —
layer 0 = terrain (`scrollmap+0xc308`), layer 1 = vegetation/scenery
(`+0xc30c`) — with **no building sprite classes** in either. This session
re-confirms it from the *render side* and rules out the other files the port
already reads:

- **`.spawn` is not the buildings.** The town-0 `.spawn` has 61 `(a,b)` pairs;
  the live building set has **106 roots**. Only **13/106** roots coincide with a
  spawn pair under `(a,b)=(col,row)` (3/106 the other way) — i.e. no
  correspondence. `.spawn` is NPC/unit spawn points (its name), not placements.
- So building placement is **runtime sim state**, produced by the new-game
  orchestrator (`FUN_00498760`) / per-town world-build, *not* deserialized from
  any file the M2 readers touch. The port has no offline source for it yet.

## The architecture — a per-cell object-id grid + an object table

The scrollmap (CLightningView, live object `DAT_006e51ac`) holds a **third
grid** beyond the two `.town` layers, plus an object table:

| field | what | town-0 live |
|-------|------|-------------|
| `+0xc308` | layer-0 terrain grid (`.town`) — `u16 tile`,`u8 sub`,`u8 tall` | 28 928 cells (full) |
| `+0xc30c` | layer-1 vegetation grid (`.town`) | 2 815 non-zero |
| **`+0xc310`** | **object-id grid** — 4-byte cells: `u16 obj_id @0`, `u8 sub @2` | **132 non-zero** |
| **`+0x3fc`** | **object table** — `obj_id → object*` | **108 distinct objects** |
| `+0xc6d4`/`+0xc6d0` | route/convoy marker list (ptr/count) — **not buildings** | **0** at fresh INGAME |
| `+0x520` | overlay-pass count | 9 |

`+0xc310` is allocated **zeroed** at world-load (`FUN_0058eb30`,
`findings/save-load.md`) and populated at runtime by the world-build/sim. Each
non-zero cell names an object via `+0x3fc[obj_id]`; the `sub` byte (`@2`)
selects which **footprint cell** of a multi-cell object this is (so one object
spans several `c310` cells with the same `obj_id`, distinct `sub`).

**Hit-test confirms the read** — `FUN_0055d700` (object-at-cell query) does
exactly `obj = +0x3fc[ *(u16*)(c310 + cell*4) ]`, then walks a linked list
(`FUN_00559970` = next), switching on the layer-0 tile's terrain-type
(`vtable[0x50]`, the `.let` param; `findings/save-load.md` §pm36).

## The objects are composite "creature" sprites (the `iso\lcr\` system)

`+0x3fc` entries are **not** tile sprites (the `+0x98` table). They are
animated-sprite objects from the **creature** path
(`CreaturePath = iso\lcr\`, loaded by `FUN_00568c40`; `findings/save-load.md`
§pm24 step 5), with a multi-level class hierarchy:

- ctor `FUN_0056ad30` (+ sibling `FUN_0056adb0`): base `FUN_00557a00` →
  `FUN_00585a60` → installs `obj+0 = 0x675948…`, `obj+4 = vtable 0x6758f8`.
- Four classes observed in town 0, by vtable @ `obj+4`:

  | vtable | blit `vtable[+8]` | ids (live) | note |
  |--------|-------------------|------------|------|
  | `0x6758f8` | `FUN_0056b980` | 2,4,6 | multi-cell (4–5 footprint cells each); special class |
  | `0x6766f8` | `FUN_00558560` | 42,44,46,48,49,50,52,56,57 | 2 cells each |
  | `0x6765c8` | `FUN_00558560` | 29,30,31 | 2 cells each |
  | `0x6753e8` | `FUN_00558560` | 75 + most singles | 1 cell |

  (`obj+0x16` carries the object's own id; the per-class semantics — which
  building type each class is — are **not yet resolved**, a next-session task.)

## The render path

Vtable-dispatched from the live screen's per-frame draw, **paired with** the
terrain pass:

- `FUN_00590f30` — terrain pass (layer 0 `c308`), ground + tall-terrain. **Ported**
  (`src/worldrender.c draw_layer`).
- `FUN_00591440` — the **object pass**. Three sections over `c30c` (layer-1 veg,
  via the `+0x98` tile table — the port draws this as `draw_objects`) **and**
  `c310` (the object grid, via `+0x3fc`), then a depth-sorted flush. Per non-zero
  `c310` cell it calls:

  ```
  obj = +0x3fc[c310_cell.obj_id];
  obj->vtable[+8]( c310_cell.sub );           // FUN_00558560 (most classes)
  ```

  `FUN_00558560(sub)` → `obj->vtable[+0x4c](obj+8)` (a getter) → `FUN_00559470`
  → **`FUN_005599d0(sub)`**, which is **recursive**:

  ```
  sub_id = obj[+4][sub & 0xff];               // sub-part → another +0x3fc id
  if (sub_id) (+0x3fc[sub_id])->vtable[+8]();  // recurse into the sub-object
  ```

  So a building is a **composite of creature sub-objects**; the leaf draw
  bottoms out in `sgl_DrawBitmapRect` (the same SGL primitive the terrain uses).

- `+0xc6d4` marker list (lines 236-249 of `FUN_00591440`): `sprite[tile]->vtable
  [+0x1c](x,y,0xb4ffffff)` — semi-transparent overlay markers, set by
  trade/caravan code (`FUN_004791f0`/`0x47b3c0`/`0x522a00`/`0x5226c0`). Empty at
  fresh INGAME → **not the buildings.**

## The placement writer chain (faithful-route launch point)

Traced the *writers* of `c310`/`+0x3fc` (most `c310`-referencing functions are
readers — render passes, hit-tests; the writers are a short chain):

- **`FUN_005934e0(scrollmap /*ecx*/, &col, &row, &id, &sub)`** — the
  **placement primitive** (`__thiscall`, `ret 0x10`): `c310[grid_w·row + col] =
  {u16 id @0, u8 sub @2}`; if the cell is already occupied it **merges** via
  `FUN_00559a50` (so several objects can share a cell — a linked list, walked by
  `FUN_00559970`). Removal: `FUN_00593540` → `FUN_00559bb0`. Buildability/blocked
  query: `FUN_00593580` (terrain-type + occupancy). **Arg order
  `(&col, &row, …)` byte-verified** (write-trace below): the multiplied stack arg
  (`[esp+8]`) is the row, the added one (`[esp+4]`) is the col; `scrollmap` is
  `ecx` (== `DAT_006e51ac`).
- **`FUN_00559810(footprint_template, placement_desc)`** — the **footprint
  stamp** (`__cdecl`, bare `ret`). **CORRECTION (pm59):** the earlier
  `(scrollmap, obj)` signature was wrong. Arg0 is a **footprint-template object**
  (class vtable `0x674b5c` at `obj+0`; `obj+0x24` = the per-cell offset table,
  `obj+0x14` = the rotation count, here 8); arg1 is a **placement descriptor**
  (origin in fine/sub-tile coords at `+6`/`+0xa`, orientation indices at
  `+0xc`/`+0xd`). It walks the template's cells and calls `FUN_005934e0` once per
  cell with the scrollmap fetched from the global `DAT_006e51ac` — the source of
  the multi-cell `sub`-indexed footprints (1–5 cells; see below).
- **Callers of `FUN_00559810`** = per-creature-class **add-to-map** methods in
  the `0x56xxxx`–`0x57xxxx` creature region. The five that fire during the
  new-game world-build are pinned by the write-trace below.

**RESOLVED (pm59) — see §"The world-build creation chain" below.** A live
placement write-trace (`--sim-write-trace`) hooking both primitives during the
world-load burst confirmed the full creation chain (root = `FUN_00498760`, the
new-game orchestrator), cross-validated against the live grid census. The two
*still-open* pieces are the placement **data source** (what the orchestrator
iterates to pick each building's template + origin) and the `+0x3fc`
id↔render-object registrar.

## The world-build creation chain — RESOLVED (write-trace, pm59)

Added a live **placement write-trace** (`frida_capture.py --sim-write-trace`,
agent `installSimWriteTrace`): hooks both placement primitives, and per call
emits the args + the EXE-side FUZZY backtrace (Ghidra VAs) → `sim_write_trace.jsonl`,
then a de-duped creator-chain summary on the first INGAME edge (the build is
done by then). Run: `runs/m3-write-trace/` (replay `new_game.seg.jsonl` → INGAME@339).

**All 267 placement calls fire in one burst at engine frame 337** (120 ×
`FUN_00559810` per-object stamps + 147 × `FUN_005934e0` per-cell writes),
i.e. the world-load burst (`findings/save-load.md` frames 336-337), producing
the live grid the dump reads (132 cells / 108 objects).

### The chain (root → leaf), 100 % of placements

```
FUN_004b8a40  main loop                         (ret 0x4b8b1d, 79–100% of calls)
  └─ FUN_0049a8xx  new-game command handler      (ret 0x49a96b, 100%)
       └─ FUN_00498760  NEW-GAME ORCHESTRATOR     (ret 0x499923, 100%; size 4607 → [0x498760,0x499d5f])
            └─ … per-class add-to-map method (5 distinct call sites) …
                 └─ FUN_00559810(template, desc)  footprint stamp
                      └─ FUN_005934e0(&col,&row,&id,&sub)  per-cell write
```

`0x499923` lands **inside** `FUN_00498760` (the M2-predicted new-game driver,
`findings/save-load.md` §M2 orchestrators) in **every** backtrace, and
`0x49a96b` in its direct caller, itself called from the main loop — so the
**new-game orchestrator is unambiguously the city builder**. (For a *load-save*,
the sibling driver `FUN_004335b0` is the expected root; not yet trace-confirmed.)

### The five add-to-map call sites (per-object stamp `bt[0]`)

| call-site (ret VA) | calls | object pointers | notes |
|--------------------|------:|-----------------|-------|
| `0x5597a4` (in `FUN_00559790`, 128 B standalone placer) | **79** | one **singleton** `0x6e2350` (static data) | the bulk placer — most buildings |
| `0x57e765` | 20 | heap, distinct | sibling class method (see template below) |
| `0x57c165` | 10 | heap, distinct | "" |
| `0x572293` | 10 | heap, distinct | "" |
| `0x56e693` |  1 | heap | "" |

The four `0x57xxxx`/`0x56xxxx` sites are **byte-identical** code — the same
add-to-map method compiled into sibling creature classes:

```
lea …; push args; call FUN_00559260      ; build the placement descriptor (arg1)
mov ecx,[0x6e51ac]                        ; scrollmap
… push; call FUN_0059b5b0 (×1–2)          ; cell query/validate (reads scrollmap +0x14/+0x18/+0x2c/+0x30 geometry)
push esi; push edi; call FUN_00559810     ; stamp the footprint
```

So **`FUN_00559260` = build placement descriptor**, **`FUN_0059b5b0` = the
buildable/occupancy cell query** (104 B; reads the scrollmap viewport+grid
geometry), **`FUN_00559810` = stamp**. The bulk placer `FUN_00559790` drives
the same stamp via a shared singleton template object.

### Footprints + ids (per-cell `place` records)

- **30 distinct footprint templates** stamped (obj pointers on the 120 stamps).
- Footprint sizes by written `id`: `id 2,4` → 5 cells (`sub 0..4`); `id 6` → 4;
  `id 29/30/31/42/44/46/48/…` → 2 cells (`sub 0,1`); singles (`id 28,32-41,43,…`)
  → 1 cell (`sub 0`). Matches the pm58 class table (multi-cell 0x6758f8 vs
  2-cell vs 1-cell). **`sub` is the footprint-cell index; the cell `id` is a
  property of the template** (read from its `+0x24` cell table, not a separate
  arg).

### Per-class → object-id band (the "per-object type" map)

Correlating each `place` record's written `id` with its add-to-map caller (the
`bt[1]` stamp-caller) shows the five placers own **disjoint, contiguous id
bands** — i.e. they partition the `+0x3fc` object-id space into categories:

| placer (add-to-map) | cells | object-id band |
|---------------------|------:|----------------|
| `FUN_00559790` (bulk) | 94 | `2,4,6` (the multi-cell landmarks) + `69–132` (single-cell tail) |
| sibling-A `0x57e765` | 29 | `38–57` |
| sibling-B `0x57c165` | 13 | `28–37` |
| sibling-C `0x572293` | 10 | `59–68` |
| sibling-D `0x56e693` |  1 | `58` |

The union `{2,4,6} ∪ {28–132}` = **108 ids** — exactly the dump's 108 distinct
objects, each mapped to one placer category. So `obj_id` is banded by category,
and each creature class owns one band; the bulk placer carries the landmark
buildings (2/4/6) plus the long single-cell tail. (The category *labels* — which
band is houses vs. wall vs. warehouses — await the `+0x3fc` render-object
resolution, open-item 2.)

### Cross-validation vs the live grid census

The first `place` record `{col 24, row 44, id 2, sub 4}` (cell `128·44+24 =
5656`) equals the dump's grid cell `{r 44, c 24, id 2, sub 4}` exactly — and
every other sampled cell lines up. This both proves the trace is faithful and
**fixes the primitive's arg order** (`&col, &row` — the row is the multiplied
arg). The first-version agent had col/row swapped in the emitted `cell`; fixed
in `installSimWriteTrace` (now `cell = grid_w·row + col`).

### The dispatcher — narrowed (pm59, same trace)

Mining the deeper backtrace frames (above the add-to-map `bt[0]`) localised the
dispatch, and the dispatch site disassembles cleanly:

```
FUN_00498760 (new-game)               ret 0x499923
  └─ FUN_0058a4f0 (town setup, pm22)  ret 0x58a8ac / 0x58a8b3 ; size 1071 [0x58a4f0,0x58a91f]
       │  0x58a8ae  mov ecx,esi; call FUN_00598280   ; placement group A
       └─ 0x58a8b5  mov ecx,esi; call FUN_00595ca0   ; placement group B  ← pm58's predicted per-town builder, CONFIRMED
            └─ per-class placer (0x58b2b8/0x58b3bd/0x59833f/0x59848d) → add-to-map → stamp
```

So **`FUN_0058a4f0` (the pm22 switch-to-town orchestrator) is the placement
dispatcher**, calling two group drivers **`FUN_00598280`** and **`FUN_00595ca0`**
straight from the new-game orchestrator (`esi`/`ecx` = the town object).
For the **bulk** path (`FUN_00559790`, 79×) the disasm shows a stride-8 roster
loop — `FUN_0055c7xx`: `… add esi,8; push esi; call FUN_00559790` — i.e. it
iterates an **8-byte-stride array** (the bulk building roster) and places each.
(The `0x63cb50/63` CRT frames the FUZZY backtrace inserted on this path are
noise — the call to `FUN_00559790` is direct; quirk #32.)

### Still open (next increments)

1. **Placement data source (narrowed).** The dispatcher is known
   (`FUN_0058a4f0` → `FUN_00598280` / `FUN_00595ca0`; bulk roster = the stride-8
   array `FUN_0055c7xx` walks). The remaining unknown is **what those read** —
   the per-building roster (template id + fine-coord origin `d6`/`da`) the group
   drivers iterate. `FUN_00559260` turns each origin into a grid cell. Next
   trace: hook `FUN_00598280`/`FUN_00595ca0` args + the stride-8 array base, or
   `--sim-write-trace` the descriptor-builder `FUN_00559260`'s inputs.
2. **`+0x3fc` id↔render-object registrar.** Where the written `id`s (2,4,6,29…)
   get their render-object slots in `+0x3fc` (the composite-sprite objects the
   pm58 object pass dispatches). A `+0x3fc`-write watch is the probe.
3. **The render port** — `FUN_00591440` object pass → composite/recursive draw
   (`FUN_00558560`/`FUN_005599d0`) → `sgl_DrawBitmapRect`. Blit machinery proven.

## Live ground truth — `dumpScrollmapObjects`

Added `dumpScrollmapObjects(frame)` to `tools/frida/openmare-agent.js` (fires
once at the first `INGAME`, alongside `dumpScrollmapGeom`; read-only, one-shot —
reads the whole `c310` grid in one `readByteArray`, histograms the object ids,
probes `+0x3fc`). Emits `{kind:'scrollmap_objects'}` → `agent.log` (`[unhandled]`)
+ a `SCROLLMAP_OBJECTS` log line.

Reproduce (the proven retail-replay path):

```
nix develop --command python3 tools/frida_capture.py \
  --run-dir runs/m3-objects-dump \
  --input-trace traces/new_game.seg.jsonl --force-input \
  --hide-window --silent-audio --force-windowed --turbo \
  --force-resolution 1280x1024 \
  --anchor-trace --capture-at-anchor INGAME \
  --rng-seed 0xC0FFEE --max-frames 380 --duration-ms 90000
grep SCROLLMAP_OBJECTS runs/m3-objects-dump/agent.log
```

Town-0 result: `c310_nz=132 distinct=108 (l0=28928 l1=2815) markers=0
overlay=9`. The building cells cluster at rows 55-59 / cols 50-80 — exactly the
viewport region where retail's city sits (scroll row 48 / col 59).

## Port plan (next increment)

Two routes; both are M3-scale (the placement source is the sim):

1. **Faithful** — port the creature object system (`FUN_00557a00`/`00559xxx`
   hierarchy) + the world-build that populates `c310`/`+0x3fc` (trace what
   `FUN_00498760` writes). Correct, multi-session. Open sub-tasks: resolve each
   creature class → building type; find the placement producer; port the
   composite/recursive draw + the `sub`-cell footprint model.
2. **Draw-trace first increment** — the leaf blits **are** `sgl_DrawBitmapRect`,
   which `--sgl-trace` hooks (`installSglDllExportProbes`, the `want` list). An
   INGAME `--sgl-trace --sgl-trace-until-frame 340` captures every building blit
   (texture + src/dst); filter to the building region + map texture handles →
   `.aim`, replay in the port. A faster visible parity win (like the dialog text
   trace, pm57), not a true sim port. Caveat: an INGAME frame emits thousands of
   terrain blits too — capture one frame and filter.

The sprite/blit machinery itself is already proven (`.let`/`.aim` +
`sgl_LoadMemoryTexture`/`sgl_DrawBitmapRect`, `findings/save-load.md` §pm26);
the missing piece is the **placement + the per-object sprite selection**, both
sim-side.

> 📍 **Creation:** new-game orchestrator `FUN_00498760` @ 0x498760 → add-to-map
> methods (`FUN_00559790` @ 0x559790 bulk + sibling sites 0x57e765/0x57c165/
> 0x572293/0x56e693) → footprint stamp `FUN_00559810` @ 0x559810 → per-cell
> placement `FUN_005934e0` @ 0x5934e0 `(scrollmap=ecx, &col,&row,&id,&sub)`.
> Helpers: descriptor `FUN_00559260` @ 0x559260, cell query `FUN_0059b5b0` @
> 0x59b5b0. **Render:** object pass `FUN_00591440` @ 0x591440; terrain
> `FUN_00590f30` @ 0x590f30; object blit `FUN_00558560` @ 0x558560 →
> `FUN_005599d0` @ 0x5599d0 (recursive); hit-test `FUN_0055d700` @ 0x55d700;
> ctor `FUN_0056ad30` @ 0x56ad30; object table `scrollmap+0x3fc`, object-id grid
> `+0xc310`. **Tools:** `dumpScrollmapObjects` + `installSimWriteTrace`
> (`--sim-write-trace`) in `tools/frida/openmare-agent.js`; runs
> `runs/m3-objects-dump/` (census) + `runs/m3-write-trace/` (creation chain).
