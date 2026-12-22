# What still runs of retail's code (2026-12-22)

`rhost.py standalone --all` fills every code section of the exe, the SGL (`ddraw_Dll.dll`), Archiver, AIM and VTO with INT3; what executes is the port, plus
the ranges named in [`tools/port/sa_keep.tsv`](../../tools/port/sa_keep.tsv) (one line each: range, module, name, kind, proposal). Reaching anything else ends the run.

**rh-boot, rh-newgame, rd-loan and rd-save-load end under it with retail's frame count, rng and pixels.** So for these four the list is complete:
of 3.1 MB of code sections, only the listed ranges are not INT3.

```sh
for x in "p3 670000" "sgl 5060000" "archiver 5116000" "aim 5158000" "vto 5192000"; do set -- $x; python3 tools/port/emit.py --target $1 --hi $2; done   # with the static MFC / CRT
S=replace:@/mnt/ephemeral/openmare/wide6.txt,replace:sgl,replace:archiver,replace:aim,replace:vto,replace:630000-670000,replace:502fc81-505f000,replace:5105f30-5116000,replace:51511fc-5158000,replace:5181979-5192000
python3 tools/rhost/rhost.py standalone --all rh-boot rh-newgame rd-loan rd-save-load --port $S --target bunker -j 2
python3 tools/rhost/rhost.py standalone-survey SCEN .. --port $S --target bunker -j 2     # what other scenarios reach → worklist.tsv
```
`wide6.txt` = the exe's rows that are right as far as known (7,050 of the 7,063 emitted; the others are in the list or in `export-asks`).

## The list by kind

| kind | lines | what | proposal |
|---|---:|---|---|
| export | 51 (exe 45, AIM 4, SGL 2) | functions held back or emitted wrongly: an object or argument lost at a pointer call, popped bytes, a jump table; `__output`, `__woutput`, `__input` | generated, once the export has the types |
| hand | 17 (exe 13, SGL 2, AIM 2) | the LZSS packer (5 functions with register arguments, 1.5 KB); x87 helpers of the CRT; `cpuid`; the `ASSEG` sections (SGL: 86 functions, 28 KB of MMX blitters, 24 reached; AIM: 8, 1 reached) | by hand in `src/p3/manual/` |
| data | 5 | index tables of two-level switches inside `.text`, read by generated C | no code: the product maps `.text` readable, not executable |
| machine | 2 | `__ftol`, `__alloca_probe` | not needed: only retail's machine code calls them |
| rhost | 6 | the present, `srand`, `CMapPtrToPtr`'s hash: rhost replaces them itself | emitted; not needed in rhost |

Not sealed: `SchnellTransfer.dll` (network; no module yet) and the third-party `ijl11.dll`; Miles and Bink are not retail Patrician code.

## The static libraries

The exe and each DLL link their own MSVC6 runtime (the exe also MFC). `emit.py --hi` emits them; about 200 functions stay out, most of them the same 20 in five copies.
They are C++ exception handling (`__CxxFrameHandler`, `__except_handler3`, `__local_unwind2` ..: reached only when something throws), helpers with register arguments, and
`memcpy`, `strcpy`, `strstr`, `_msize`, the vector constructor / destructor iterators, `_threadstartex`: those are written once in `src/p3/manual/crt.c` with a row per copy.

## Found on the way

- **A pointer to code in the tree is a value, not a place.** IDA folds a constant like 0x5A003B (day 59 / 90 of the date table) into "offset of code"; the emitter read the
  bytes at that address. `op_world_reset`, `op_diet_schedule`, `new_game_submit_ops` were wrong by it.
- **After `alloca` the array at the bottom of the frame is the new block**: `emit.py` keeps it in `sp_`.
- **`text_format` (0x64d410)**: the decompiler drops the steps of the argument pointer in a variadic function; by hand (`manual/text_format.c`, 493 compares, 0 divergences). Its twin 0x64d910 takes a pointer and is right.
- **Residue** that two correct runs may differ in: the third word of a view's position (+0x1c, scroll buttons also +0xf4) when the caller sets x and y only; the allocator byte of a `std::string`.

## Open

rd-tutorials, rd-sweep-menus, rd-trial-acquit and rh-trade-1 die in a port, rd-plague and rd-marriage end with another rng (survey of 12 more scenarios): `hookbisect SCEN --on status|rng --port $S`.
