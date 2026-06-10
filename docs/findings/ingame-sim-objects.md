# In-game SIM-OBJECT render layer (M3) — buildings / city wall / warehouses

Covers `Patrician3.exe` (ImageBase `0x00400000`). Resolves the long-deferred
*"the houses/ships/NPCs are a separate object renderer, a later milestone
(M3+)"* hand-wave (`findings/save-load.md` §pm26) into a fully-mapped
architecture + live ground truth.

> **Status:** architecture cracked + confirmed live (this session). **No port
> yet** — the render is the next increment. The placement source is runtime sim
> state (not the `.town`), so this is genuinely M3 (the simulation), not an M2
> finish.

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

- **`FUN_005934e0(col, row, &obj_id, &sub)`** — the **placement primitive**:
  `c310[grid_w·row + col] = {obj_id, sub}`; if the cell is already occupied it
  **merges** via `FUN_00559a50` (so several objects can share a cell — a linked
  list, walked by `FUN_00559970`). Removal: `FUN_00593540` → `FUN_00559bb0`.
  Buildability/blocked query: `FUN_00593580` (terrain-type + occupancy).
- **`FUN_00559810(scrollmap, obj)`** — a creature **stamps its own footprint**
  into `c310`: it reads the object's footprint descriptor (`obj+0x24` table,
  indexed by `obj+0xc/0xd`; per-cell offsets at `+4/+6/+8/+10`, origin
  `obj+6/obj+10`) and calls `FUN_005934e0` once per footprint cell. This is the
  source of the multi-cell `sub`-indexed footprints seen in the dump.
- **Callers of `FUN_00559810`** = per-creature-class **add-to-map** methods:
  `FUN_0057b110`, `FUN_0056e6a0`, `FUN_0057c170`, `FUN_005722a0`,
  `FUN_00573830`, `FUN_0057e770`, `FUN_00568840`, `FUN_00559790` (the `0x57xxxx`
  creature/sprite classes). So objects register themselves into the grid when
  added to the map.

**Still open (the next trace):** what *creates + adds* the initial buildings for
a fresh new game — the sim world-build (`FUN_00498760` subtree / per-town
`FUN_00595ca0`). And the **`+0x3fc` id↔object registrar** (where an object gets
its `obj_id` slot). **Recommended method:** a live **write-trace** hooking
`FUN_00559810`/`FUN_005934e0` during the world-load burst (engine frames
336-337, `findings/save-load.md`) to capture, per building, the creation call
stack — the same `--arc-file-trace`-style backtrace that located the M2 loaders.
That hands the next session the exact sim functions + per-object type, which is
all the faithful render needs (the sprite/blit machinery is already proven).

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

> 📍 Object pass `FUN_00591440` @ 0x591440; terrain `FUN_00590f30` @ 0x590f30;
> object blit `FUN_00558560` @ 0x558560 → `FUN_005599d0` @ 0x5599d0 (recursive);
> hit-test `FUN_0055d700` @ 0x55d700; ctor `FUN_0056ad30` @ 0x56ad30; object
> table `scrollmap+0x3fc`, object-id grid `+0xc310`. Dump:
> `dumpScrollmapObjects` in `tools/frida/openmare-agent.js`; run
> `runs/m3-objects-dump/`.
