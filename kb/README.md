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

## Names that mislead
The generated C takes struct and union member names from the types inside IDA's syntax-tree export, not from `types.h`.
So renaming a member that the C spells breaks the compile until the trees are exported again (`ida.py ctree`). Type, enum
constant and function names can change freely. A member name that two records share is part of the function keys
(`tools/port/keys.py`), so renaming one of them can void evidence.

Until the next export these keep a wrong or empty name, and the comment in `types.h` says what they hold:

| member | holds |
|---|---|
| `merchant_t.title_b` | captured ships |
| `merchant_t.f_470`, `f_474`, `f_498` | hold capacity and crew of all his ships, open debt |
| `office_t.rent`, `rent_last` | property tax, this week and last week |
| `town_t.hospitals` | defence towers; the hospitals are `f_773`, chapels `f_771`, wells `f_789` |
| `game_world_t.f_8c` | difficulty level 0..4 |
| `anim2d_t.frame_x`, `frame_y` | rectangles and layer counts per frame |
| `sched_data_t.siege`, `wealth_tax`, `ai_offer` | a foreign town's offence (`sched_town_offence_t`), a company share's dividend, a repeated ship order (`sched_new_ship_t`) |

The hand-written modules in `src/` use older names: `aiplayer_*` / `aiunit_*` are the battle manager and its units
(`battle_*`), and the "AI traders" of the town side record are sieges (`siege_t`).

## Open
- About 1,370 engine functions (10 % of the code bytes) have no name, among them ship menu pages (0x48cf50..0x494f90), statistics charts (0x49fd70..0x4a3fa0), debug
  window pages (0x4127f0..0x41be70), the trade route window (0x404b50..0x407ca0), town map geometry (0x4fa1d0..0x4fdce0).
- Letter codes whose enum name ends in a letter or a number: sender known, text not matched. Payloads of letters are a plain union.
- Payload fields `argN` of operations: read by the handler, meaning open. Scheduler payloads: types and offsets compared with the
  pseudocode of the handlers by script, not with every creator.
