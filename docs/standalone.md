# The standalone: `openmare-standalone.exe` (2026-12-22)

Patrician III played by the port alone. The user's own `Patrician3.exe` and game DLLs give **data** (tables, strings, resources, import lists);
every instruction of the game that runs is ours: the generated C (`emit.py`, six modules) and `src/p3/manual/`. The program holds no game data and is never
committed, like the generated C. Only the GOG edition (English): every address in it is one of that build; other files are refused by hash.

| binary | what | use |
|---|---|---|
| `build/rhost/openmare-standalone.exe` | the product: `tools/product/*.c` + the port's objects; real window, input, DirectDraw, sound, clock, files | put it into the game's folder and start it |
| `build/rhost/rhost.exe`, `rhost.py standalone --all` | the same port on rhost's deterministic platform | the gate: scenarios must end like retail ([`standalone-list.md`](findings/standalone-list.md)) |

```sh
for x in "p3 670000" "sgl 5060000" "archiver 5116000" "aim 5158000" "vto 5192000" "schnell 5340000"; do set -- $x; python3 tools/port/emit.py --target $1 --hi $2; done
python3 tools/rhost/rhost.py build --product
python3 tools/standalone/prove_no_retail_code.py [--audit <game>/openmare-standalone/standalone_audit.txt]
python3 tools/product/live.py start | do '…' | log | stop     # under wine on an X display of its own, muted
python3 tools/product/win.py                                  # stage + check on the Windows box (not run yet)
```
Flags: `--game DIR` (else its own folder, else where GOG's installer put the game), `--system-ddraw` (not the `ddraw.dll` beside the game), `--check` (hashes
and audit only), `--no-box` (messages to the log only). Anything else goes to the game. Log and audit: `<game>\openmare-standalone\`, or below `%LOCALAPPDATA%` when that cannot
be written. Saves lie where retail puts them and are interchangeable.

## How the image is built (`tools/product/map.c`)
1. The program links at 0x200000 with `.bss` first: a hole covers 0x400000..0x5400000, where the modules stand at rhost's addresses
   (`rh_load.c` SLOTS). Headers and sections without code are read from the files; a code section is **never read**, but filled with INT3. DLL data is relocated.
2. A jump to the port at each entry (17,179). Less than 5 bytes of room: a 2-byte jump to a free spot; a single byte: the INT3 stays and the exception handler leads on.
3. Data that retail keeps inside code sections: the 6 index tables of two-level switches are named by symbol (`text_XXXXXX`, `emit.py`) and live in buffers of
   ours, filled from the file. The two `ASSEG` sections (blitters between their variables) are plain memory; the 58 ports there are bound directly by the linker.
4. Code ranges read + execute, all the rest not executable, DEP on. Imports: the system's; the module functions (LoadLibrary, GetProcAddress, GetModuleHandle, resources)
   know the mapped modules. The SGL is freed and loaded again by the game: fresh data each time.
5. Third party: Miles (`mss32.dll`), Intel's JPEG (`ijl11.dll`) and `binkplay.exe` (the intro videos) are loaded by the system from the game's folder. GOG's `ddraw.dll` is loaded by the system but
   connected here: its DllMain patches the window and cursor imports of "the main module", which has to be the mapped game. Wine gives its own `ddraw.dll` for that path unless told otherwise
   (`WINEDLLOVERRIDES=ddraw=n`); that is recognized and works too.
6. Reaching an address without a port, or executing data, ends the game with a message that names the address and function; `openmare.log` has registers and callers.

## The proof
**Every run** (`audit.c` → `standalone_audit.txt`), before a module's first instruction; a failed check ends the program: the ranges taken from each file; every byte of the code
ranges is INT3 or part of a jump into our own code; no 16-byte window of the file's code is in the code ranges (windows that are mostly INT3 aside; a few constants that a data section repeats are
counted apart); what may execute, for the module and for the whole process at the start and the end. For the comparison the file's code is read into a buffer
that cannot execute, and wiped.

**Static** (`prove_no_retail_code.py`, 10 checks, 11 with an audit): no function of the listing lies in a copied section; our exe shares no run of 128 bytes with the original's code and no whole function
(longest 110; rows of `mov [address], constant` up to 563, which have only one encoding) and no 40 bytes with its data; every code address the C names is a port's entry or of a known,
listed kind; values in the data that look like a function without a port are counted (1: two day numbers of a calendar).

## SchnellTransfer.dll (multiplayer)
The exe imports it, so it is mapped and its start-up code runs in every game; a stub was no choice. It is the sixth module: 3,733 functions emitted (it is a debug build with its own MFC and runtime), 8 by hand. It is
under rhost's `standalone --all` too, but no scenario goes further than its start. Tried live: host a network game (TCP 36936, UDP 37704), join from a second instance by address,
both lobbies show both players, leaving frees the place. Not tried: starting and playing a network game; a retail player on the other side.

## Played live (wine 11, Xvfb, 2026-12-22)
Intro videos, menu, new game, trade, a voyage, an event video, save, load, 1024x768 in 16 bit, quit to the menu, exit (longest sitting about 15 minutes); with GOG's wrapper and with wine's DirectDraw. Music reaches the sound device (recorded and
measured, not heard). **Windows 11: not run yet.**

## Known gaps
- **C++ exceptions and `__except`** are not reproduced. Where retail throws and catches (a damaged file, no memory), the program ends with "a C++ exception" in the log.
- Fewer scenarios than the game has code: an unported or wrong function may still be met. The message names it.
- What to watch on Windows 11: (1) as retail, the game asks for full screen modes, GOG's wrapper turns them into a borderless window of the desktop's size (`dxcfg.ini`); without the wrapper 16-bit
  modes fail. (2) Windows' compatibility entries go by file name: any for `Patrician3.exe` do not apply. (3) The exe is unsigned and maps modules by hand: SmartScreen or a virus scanner may
  object. (4) No manifest, as retail: below `Program Files` Windows redirects saves to the VirtualStore.
- The game checks `HKCU\Software\Ascaron\Patrizier 3` for tested screen modes; GOG's installer writes them. Without: retail's own message asking for P2Setup.
