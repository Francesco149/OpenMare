# C++ exceptions, `__except` and damaged saves

Who throws and catches in `Patrician3.exe` and its DLLs, how the generated port does it, and what a damaged save or a full disk does.
From the compiler's tables and disassembly; the last section was measured in the in-process host and under wine.

The list: `python3 tools/analyze/eh_tables.py [--module p3] [--all]`, from the compiler's tables (FuncInfo 0x19930520 in `.rdata`, the SEH scope tables).

| module | functions with a C++ frame | that catch (blocks) | of them game code | `__except` / `__finally` (all C runtime) |
|---|---|---|---|---|
| Patrician3.exe | 1139 | 25 (34) | 13 | 20 |
| ddraw_Dll.dll (SGL) | 133 | 21 (35) | 8 | 22 |
| Archiver / AIM / VTO | 68 / 18 / 42 | 7 / 1 / 9 | 0 / 1 / 0 | 14 / 10 / 15 |
| SchnellTransfer | 310 | 22 (25) | 0 (MFC) | 33 |

**Who throws.** MFC only: `AfxThrowMemoryException` 0x64e49c (every `operator new` that fails, 0x64f7b9), `AfxThrowFileException` 0x653822 (`CFile` read, write, seek), archive, resource, user and not-supported
exceptions; the STL's `length_error` / `out_of_range` (by value; nobody names them, only `catch (...)` takes them). `catch (...)` also takes access violations, as MSVC6 does.
No game code has `__except`; the runtime's filters are for string conversions, thread starts, the array constructors and `start()`.

**Who catches, in the game.**
- `CFileException`: save_game_write 0x5472f0, stats 0x5499f0, 0x544b80, 0x4d5c50, deleting files 0x433cc0, 0x472470. SGL: textures 0x501cbd0..0x501d350, 0x50130a0 (memory, file, `...`: a line in the SGL's log, no picture).
- `...`: around the screens' scripts 0x424d50, 0x42ecc0, 0x4335b0, 0x43c450, 0x43d030, 0x498760 (the blocks open the game screen from its script again and go on; nothing a player does was found that gets there), the string class 0x464530.
- MFC: the window procedure 0x6503ca (whatever a mouse or key handler throws becomes a message box, the game goes on), dialogs, threads, idle work.

## How the port does it
`tools/port/eh.py` + `rt/eh.c`. A function with objects to destroy or a catch block keeps its frame in ONE block at retail's offsets, with the registration node {previous, handler, state} on `fs:0`
where retail has it. The tables' unwind steps and catch blocks work on that frame alone, so they are translated instruction by instruction to C over `ebp` (5,700 steps, 90 catch blocks).
`eh_frame` is `__CxxFrameHandler`: the tables are read from the module's own data; Windows does the walking, so retail's functions may stand between ours (rhost's hybrid runs).
- **Where a catch block goes on** is by hand: `tools/port/ehfix.py`. A catching function is compiled without optimization: after the jump back its locals must be in memory.
- What the decompiler drops because only a step reads it (`this` in a constructor, the block of a `new`) is stored again (`Frame.kept`); where the place is used twice, the step has a word of its own.
- An argument whose place is used again stays the parameter (`Fn.escape`, `twice`): 13 functions broke without it, `lockstep.py changed` found them all.
- Differences to retail: a catch block runs after the frames above it are gone (nothing thrown by pointer notices); a `length_error` caught by `...` is not destroyed (a leaked string);
  14 steps are left out (`emit_report.tsv`, "exception"): a vtable reset, retail's own garbage reads (0x551610, 0x585640), Intel-compiled AIM code.

## Measured: damaged saves, retail and port
The loader 0x5476e0 checks nothing. Copies of one save, in rhost (`f` = the frame it ends in) and live under wine:

| the `.pat` | retail | port |
|---|---|---|
| empty | loads nothing, plays on | the same |
| 4 bytes, wrong bytes at the head, in the middle, `.pst` cut in half or with a wrong size | access violation f562 / f562 / f575 / f575 / f575, the game is gone | the same access at the same address and frame; the product says that the save is probably damaged |
| cut in half | hangs in 0x54c6xx | hangs as well |
| size word 0x3ffffff0 | `CMemoryException`: selecting it gives "Nicht genügend Speicher." (German in the English game), the game goes on; loading it: "abnormal program termination" | the same; its address space is emptier: 1 GB can succeed once (`--tight` shows retail's case) |
| disk full while saving | `CFileException`, caught, **the save is lost without a word** (0x547511), the game goes on | the same |
