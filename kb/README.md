# kb/ — names and types of the whole engine

What reverse engineering knows about `Patrician3.exe` (GOG release), in a form a program reads. `tools/port/` turns the
decompiler's syntax tree into C with these files. Tab-separated, sorted by address, one header line. Check after every edit:
`python3 tools/kb/check.py` (add `--stats` for the counts per module).

| file | columns | what |
|---|---|---|
| `types.h` | C | every record, enum and class we know, at retail's layout; read by IDA and by gcc (32-bit) |
| `layout.tsv` | struct, field, offset, size, source | what `check.py` asserts about `types.h`; `*` = the whole struct. source = an instruction or function that uses the field; `vars.json` = `tools/drive/vars.json`; `doc` = a member whose own type carries the evidence |
| `names.tsv` | va, kind, name, module, type, doc | functions and globals. A function's type is a full prototype or empty, a global's a C declaration without the name (`town_t *`, `uint8_t[40]`) |
| `this.tsv` | va, struct, source | functions that take an object in ecx, and its record. source: `prototype` (sure), `vtable slot`, `writes the vtable`, `callers pass it` (majority of the call sites, `evidence.py`) |
| `modules.tsv` | va_start, va_end, module, title, doc | the source files: a partition of the code; `doc` says how sure the start is |
| `pops.tsv` | target, site, pop, why | calls through pointers whose popped bytes a person read; `spsolve.py` takes them as facts |
| `protos.tsv` | va, place, type, evidence | arguments (from 1, `this` included) and results (`ret`) the export gives the wrong type, in the export's words; `emit.py` and `lockstep.py` read it |
| `not_in_ida.tsv` | va, evidence | functions the IDA export misses (reached only through a vtable): create them before a tree export |

## Rules
- Only what the code or a finding shows. A guess: neutral name and a doc (or comment) that ends in ` ?`.
- Names: `lower_snake_case`, subsystem first, unique, no address. Globals `g_`, constant tables `k_`.
- `doc`: one plain sentence, what it does. No game text, no decompiler output.
- `gap_X` = unidentified bytes, `f_X` = a field the code uses with this width, meaning open. Name one: replace it in `types.h`
  and `layout.tsv`, with an instruction that uses it as source.
- An address inside a typed global gets no entry of its own: it is a field.
- Methods of the view classes carry the name of their slot (`view_vtbl_t`); a body shared by several classes has the base's name,
  and trivial bodies the linker merged (`ret`, `return 1`) have none.
- `_ctor` writes the vtable, `_dtor`, `_delete` is the compiler's deleting destructor, `_init_*` / `_exit_*` are static initialisers.
- Return types in the vtable structs are all `int32_t`; the argument counts come from the `ret` of the methods.
- The sizes of the `ui_*` windows come from the `operator new` in front of their constructors.

## Tools
- `tools/kb/evidence.py` — which offsets of the records the machine code touches, with which width (`--at ship_t 4c`).
- `tools/kb/dossier.py FROM TO --unnamed` — what is known about the functions nobody has named.

## How the module boundaries were found
The CRT's table of static initialisers (0x692004) lists the source files in link order. A file that includes `<iostream>` starts
with two initialisers 0x30 bytes apart and has at most one string initialiser near its end; inline functions follow. Files are
linked in alphabetical order of their (German) class names inside each project directory. Other starts are inferred.
The SGL (`ddraw_Dll.dll`) has RTTI for MFC and the standard library only, none for Ascaron's classes.

## Corrections (the disassembly against our docs)
- **`0x6e55d0` is the battle manager, not an AI player.** vtable 0x67ad44 (0x1e98 bytes) = battle at sea, 0x67aaa0 (0x2f24) = battle at
  a town or pirate nest. `aiplayer_*` = `battle_*`, `aiunit_*` = `battle_unit_*`, `aigraph_*` = sorted collision boxes, "auto-route
  record" = a shot in flight (`src/worldsave.h`, `save-game-format.md`, quirks #67 / #93).
- **"AI trader" objects (town side record +8) are sieges** (`siege_t`); `ai_near_*` / `ai_anchor` = wall towers and gate of a siege.
- `0x4ecf64` is the interpreter of the mission scripts (scheduler type 27).
- Parchment windows: vtable +0x118 closes, +0x120 shows (`trade-window.md` calls 0x4a9ed0 "Toggle/Show").
- `view +0xd0` is "is clean" (`IsRectEmpty`). The active screen's key-up (0x4b9300) only restarts the tooltip delay; it does not
  call vtable +0x20, which is the hit test (`trade-window.md`).
- `engine-actions.md`: op 0x0c = ship upgrade, 0x15 = form a convoy, 0x27 = add building goods, 0x30..0x32 = food and gold for the
  church, 0x89..0x8e = Prince, overland deliveries, siege.
- `economy-records.md`: town +0x784 is the office chain head, the coffers are +0x700; +0x101b of the side record counts the weeks to
  the Prince's own purchase.
- `building_t`: +0 is the row, +1 the column (0x53cf50: `tiles[row * columns + column]`); `town_map_t` +4 rows, +8 columns.
- The town's tile pointer (+0x80c) is the last member of the town map (+0x7a4, 0x6c bytes).
- `merchant +8` is a u16 of AI flags, `+0x14` a u16 whose high byte is the "title" byte +0x15, `+0x16` an i16 whose high byte is +0x17.
- The price object 0x6de3d8 is 0xc8 bytes: two tables of inverse prices (+0, +0x68), a constant (+0x60), the scarcity factor (+0x64).
- The convoy's +2 is a scheduler index (0x4d8db0 = `sched_at`), not a side pool; ship +0x158 = pirate fleet.
- `0x4be060` (`worldload_navmap` in the port) is the general ini string reader. 0x6dccf0 is the frame's absolute time, 0x6dccf4 its duration.
- vars.json `click_x` / `click_y` = the position of the last drawn cursor.
- `ingame-sim-objects.md`: creature types 0..4 are citizens, 15 birds, 13 ships, 30 flags; `water-desaturation.md`: 0x59d940..0x59fc40 is a
  water ripple field, not relief shading.
- Retail quirk: op 0x80 looks up scheduler record 0x80, its own code, instead of the one in its payload (`push 0x80` at 0x536765).

## Open
- About 1,370 engine functions (10 % of the code bytes) have no name, among them ship menu pages (0x48cf50..0x494f90), statistics charts (0x49fd70..0x4a3fa0), debug
  window pages (0x4127f0..0x41be70), the trade route window (0x404b50..0x407ca0), town map geometry (0x4fa1d0..0x4fdce0).
- Letter codes whose enum name ends in a letter or a number: sender known, text not matched. Payloads of letters are a plain union.
- Payload fields `argN` of operations: read by the handler, meaning open. Scheduler payloads: types and offsets compared with the
  pseudocode of the handlers by script, not with every creator.
