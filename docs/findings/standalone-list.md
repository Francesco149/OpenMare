# What still runs of retail's code (2026-12-22)

`rhost.py standalone --all` fills every code section of the exe, the SGL (`ddraw_Dll.dll`), Archiver, AIM and VTO with INT3; what executes is the port, plus
the ranges named in [`tools/port/sa_keep.tsv`](../../tools/port/sa_keep.tsv) (one line each: range, module, name, kind, proposal). Reaching anything else ends the run.

**23 of the 23 scenarios tried run to their end under it, 22 with retail's frame count and rng**: rh-boot, rh-newgame, rh-voyage-1, rh-trade-1, rd-loan, rd-save-load,
rd-sea-battle, rd-shipyard, rd-sweep-menus, rd-tavern-people, rd-council-meeting, rd-marriage, rd-plague, rd-mission-lock, rd-price-guarantee, rd-winter-ice, rd-grant-loan,
rd-buildings-tour, rd-town-hall, rd-mayor-term (46,711 frames), rd-trial-acquit, rd-tutorials; rd-battle-won (17,411 frames) ends with another rng. No retail function runs
in any of them: what is left of the list is data and rhost's own replacements.

```sh
for x in "p3 670000" "sgl 5060000" "archiver 5116000" "aim 5158000" "vto 5192000"; do set -- $x; python3 tools/port/emit.py --target $1 --hi $2; done   # with the static MFC / CRT
S=replace:p3,replace:sgl,replace:archiver,replace:aim,replace:vto,replace:630000-670000,replace:502fc81-505f000,replace:5105f30-5116000,replace:51511fc-5158000,replace:5181979-5192000
python3 tools/rhost/rhost.py standalone --all rh-boot rh-newgame rd-loan rd-save-load --port $S --target bunker -j 2
python3 tools/rhost/rhost.py standalone-survey SCEN .. --port $S --target bunker -j 2     # what other scenarios reach → worklist.tsv
```
`replace:p3` = every emitted function of the exe but for `tools/port/exclude.tsv`.

## The list by kind

| kind | lines | what | proposal |
|---|---:|---|---|
| data | 8 | index tables of two-level switches inside `.text`, read by generated C; the arguments of the hand-written drawing code and a text setting in the SGL's `ASSEG` | no code: the generated C names the tables by symbol (`text_XXXXXX`); the product keeps them in buffers of its own, outside the code pages, and maps `ASSEG` without the right to execute |
| rhost | 6 | the present, `srand`, `CMapPtrToPtr`'s hash: rhost replaces them itself | emitted; not needed in rhost |

Gone since: `hand` (all of `ASSEG`: [`sgl-asseg.md`](sgl-asseg.md)), `export` (the trees type the float-format table and the MFC thread entry now), `machine`
(`__ftol`, `__alloca_probe`, `__EH_prolog`: only retail's machine code called them).

`SchnellTransfer.dll` (network) is the sixth module since the evening of 2026-12-22 (`--target schnell --hi 5340000`, `replace:schnell,replace:5203d40-5316000`): sealed as well; the scenarios only run its
start-up. Not sealed: the third-party `ijl11.dll`; Miles and Bink are not retail Patrician code. The product (real platform): [`../standalone.md`](../standalone.md).

## The static libraries

The exe and each DLL link their own MSVC6 runtime (the exe also MFC). `emit.py --hi` emits them; about 200 functions stay out, most of them the same 20 in five copies.
They are C++ exception handling (`__CxxFrameHandler`, `__except_handler3`, `__local_unwind2` ..: reached only when something throws), helpers with register arguments, and
`memcpy`, `strcpy`, `strstr`, `_msize`, the vector constructor / destructor iterators, `_threadstartex`: those are written once in `src/p3/manual/crt.c` with a row per copy.
The floating point part (`_sqrt` .. `_log`, `_floor`, `_ceil`, `__ctrlfp`, `__87except`, `_control87`, `__fltout2` ..) is `manual/crt_fp.c`: equal to retail in all 80
bits of st0, errno, control word and exception flags (`native.py crt_fp`). Two things to know: under any control word but 0x27f an inexact result of sqrt, sin, .. is
rounded to a double, under 0x27f it is not; and `_CIsqrt` .. have no caller in the exe, the generated code uses the plain entries.

## Found on the way

- **A pointer to code in the tree is a value, not a place.** IDA folds a constant like 0x5A003B (day 59 / 90 of the date table) into "offset of code"; the emitter read the
  bytes at that address. `op_world_reset`, `op_diet_schedule`, `new_game_submit_ops` were wrong by it.
- **After `alloca` the array at the bottom of the frame is the new block**: `emit.py` keeps it in `sp_`.
- **`text_format` (0x64d410)**: the decompiler drops the steps of the argument pointer in a variadic function; by hand (`manual/text_format.c`, 493 compares, 0 divergences). Its twin 0x64d910 takes a pointer and is right.
- **Residue** that two correct runs may differ in: the allocator byte of a `std::string`, and the fields that retail copies from locals it never set (`rhs.py` `unset_bytes` lists each with its instruction: z of a view's position and size, padding of dialog options and containers, quirk #120).
- **An argument that shares its stack slot with the next call's by-value string gets lost**: `cstring_format(&s, "The port of %s is frozen.")` without the town, in
  0x4e45c4, 0x4e94a4, 0x4e2cd4 (`tools/port/fixes.py`). A scan of every format literal of the exe against the arguments passed found these three. They were why
  rd-tavern-people drew other frames (the message line at 13717).

- **The same for code behind an indirect call**: in all five runtimes the trees end `printf`'s float cases at the call of `_cfltcvt`; the sign, `%g`'s zeros and the
  length were missing (`fixes.py` float_text). No end state showed it, the shadow of `__woutput` did. `native.py printf` compares the emitted engines with retail's.
- **The lock number in the C runtime's `__finally`** (`push 9; call __unlock`) was a return address or a variable nobody sets in the tree: the generated C unlocked a random address in
  `_msize` / `free` / `realloc` paths of every module. `emit.py` `finally_unlock`.
- **Functions that only pass by address in the middle of another one** (`manual/strays.c`): `std::_Lockit`'s atexit 0x64b5ac, which every regular end of the game runs and no scenario
  reached, and MFC's 0x5114658 in Archiver. `tools/standalone/prove_no_retail_code.py` looks for more.

## Open

rd-battle-won plays to its end with another rng than retail, under `corpus --port replace:p3` too: a generated function of the exe, not the libraries.
Scenarios beyond these 23 may still reach something that is not emitted: `standalone-survey` lists it.
