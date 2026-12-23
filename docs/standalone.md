# The standalone: `openmare-standalone.exe`

Patrician III played by the port alone, for the GOG release (English): how to use and build it, how its image is made and
how it is shown to run no retail code. The user's `Patrician3.exe` and game DLLs give **data** (tables, strings, resources,
import lists); every instruction of the game that runs is the generated C (`emit.py`, six modules) or `src/p3/manual/`. The
program holds no game data. It is built from your own files and never committed. Other editions are refused by hash
(`tools/product/editions.h`).

| binary | what | use |
|---|---|---|
| `build/rhost/openmare-standalone.exe` | the product: `tools/product/*.c` + the port's objects; real window, input, DirectDraw, sound, clock, files | put it into the game's folder and start it |
| `build/rhost/rhost.exe`, `rhost.py standalone --all` | the same port on rhost's deterministic platform | the check: scenarios must end like retail ([`standalone-list.md`](findings/standalone-list.md)) |

## Use it
1. Copy `openmare-standalone.exe` into the folder of your installed GOG game and start it.
2. It plays like the original: videos (Esc skips), menu, options (GOG's wrapper makes the full screen modes a borderless window). Saves lie in `save\` and work in both programs.
3. When something goes wrong it says so in a box. The log is `openmare-standalone\openmare.log` beside the game, the check of this run `standalone_audit.txt`: send both with the save.
4. A network game needs the open seats closed, else Start stays grey: retail's rule.

Flags: `--game DIR` (else its own folder, else where GOG's installer put the game), `--system-ddraw` (not the `ddraw.dll` beside the game), `--debug-window` (below), `--check` (only test the
files and the image), `--no-box` (messages to the log only), `--tight` (tests: no room for a big block of memory). Anything else goes to the game. Log and audit:
`<game>\openmare-standalone\`, or below `%LOCALAPPDATA%` when that cannot be written.

**`--debug-window`** opens the original developers' own window ("Patrizier 2 Debug Window", German) as soon as a game runs: pages about towns, ships, pirates and coming events, and a menu
"Einstellungen" that **cheats** (fire, siege, Alderman ..). Ctrl+Shift+D brings it back after closing, and to the front; it goes away with the game. In network games most of that menu is grey.
While one of its dialogs is open the game waits ("Gegnerinfo" closes with Esc); the page "Bauplätze" is a map to be scrolled with the arrow keys. With the switch GOG's wrapper is told
`presentation=windowed`, else nothing could show above the game: not together with `--system-ddraw`. How: `tools/product/debugwin.c`.

## Build and test
The export from IDA and the environment variables: [`plans/mass-port.md`](plans/mass-port.md#commands). Then:
```sh
for x in "p3 670000" "sgl 5060000" "archiver 5116000" "aim 5158000" "vto 5192000" "schnell 5340000"; do set -- $x; python3 tools/port/emit.py --target $1 --hi $2; done
python3 tools/rhost/rhost.py build --product
python3 tools/standalone/prove_no_retail_code.py [--game DIR] [--audit <game>/openmare-standalone/standalone_audit.txt]
python3 tools/product/live.py start --game COPY_OF_THE_GAME | do '…' | log | stop     # under wine on an X display of its own, muted (needs wine, Xvfb, xdotool, ImageMagick)
python3 tools/product/win.py --next                           # stage + check on the Windows machine of rhost (`ssh win`); without --next: the folder that is played in
```

## How the image is built (`tools/product/map.c`)
1. The program links at 0x200000 with `.bss` first: a hole covers 0x400000..0x5400000, where the modules stand at rhost's addresses
   (`rh_load.c` SLOTS). Headers and sections without code are read from the files; a code section is **never read**, but filled with INT3. DLL data is relocated.
2. A jump to the port at each entry (17,181). Less than 5 bytes of room: a 2-byte jump to a free spot; a single byte: the INT3 stays and the exception handler leads on.
3. Data that retail keeps inside code sections: the 6 index tables of two-level switches are named by symbol (`text_XXXXXX`, `emit.py`) and live in buffers of
   ours, filled from the file. The two `ASSEG` sections (blitters between their variables) are plain memory; the 58 ports there are bound directly by the linker.
4. Code ranges read + execute, all the rest not executable (whether Windows enforces that, DEP, is tried at every start: below). Imports: the system's; the module functions (LoadLibrary, GetProcAddress, GetModuleHandle, resources)
   know the mapped modules. The SGL is freed and loaded again by the game: fresh data each time.
5. Third party: Miles (`mss32.dll`), Intel's JPEG (`ijl11.dll`) and `binkplay.exe` (the intro videos, and the film `sound.cp0` shown to a new Alderman) are loaded by the system from the game's folder. GOG's `ddraw.dll` is loaded by the system but
   connected here: its DllMain patches the window and cursor imports of "the main module", which has to be the mapped game. Wine gives its own `ddraw.dll` for that path unless told otherwise
   (`WINEDLLOVERRIDES=ddraw=n`); that is recognized and works too.
6. Reaching an address without a port, or executing data, ends the game with a message that names the address and function; `openmare.log` has registers and callers.

## The proof
**Every run** (`audit.c` → `standalone_audit.txt`), before a module's first instruction; a failed check ends the program: the ranges taken from each file; every byte of the code
ranges is INT3 or part of a jump into our own code; no 16-byte window of the file's code is in the code ranges (windows that are mostly INT3 aside; a few constants that a data section repeats are
counted apart); what may execute, for the module and for the whole process at the start and the end. For the comparison the file's code is read into a buffer
that cannot execute, and wiped.
**DEP** is asked for by the exe's mark (NX_COMPAT); `SetProcessDEPPolicy` is then refused, the policy being permanent. What holds is tried: three bytes of ours in a data page are called, and the audit says
`data pages execute: no` or `YES on this system`. A machine whose Exploit protection has DEP switched off says YES for every 32-bit program (`MitigationOptions`).
The proof does not rest on it: no code of the original is in memory, executable or not; without DEP a jump into data would not stop at once.

**Static** (`prove_no_retail_code.py`, 10 checks, 11 with an audit): no function of the listing lies in a copied section; our exe shares no run of 128 bytes with the original's code and no whole function
(longest 110; rows of `mov [address], constant` up to 563, which have only one encoding) and no 40 bytes with its data; every code address the C names is a port's entry or of a known,
listed kind; values in the data that look like a function without a port are counted (1: two day numbers of a calendar).

## SchnellTransfer.dll (multiplayer)
The exe imports it, so it is mapped and its start-up code runs in every game; a stub was no choice. It is the sixth module: 3,733 functions emitted (it is a debug build with its own MFC and runtime), 9 by hand. It is
under rhost's `standalone --all` too, but no scenario goes further than its start. Played live (TCP 36936, UDP 37704, joined by address): retail as host with the port as guest, and port with port: about twelve
game days, sailors hired, saved, left. Both sides write the save at the same moment; the `.pst` are identical, the unpacked `.pat` differ exactly as between two retail players (whose seat it is, heap addresses,
a byte in free list entries). Two instances on one machine cannot search for games at the same time as hosting ("The network could not be initialised!"), as retail.

## C++ exceptions
As retail: frames, unwind steps, catch blocks, MFC's message boxes. What a player meets (damaged save, full disk, no memory), side by side with retail: [`findings/exceptions.md`](findings/exceptions.md).

## Tested
- Wine (Xvfb): intro videos, menu, new game, trade, a voyage, an event video, save, load, 1024x768 in 16 bit, quit; with GOG's wrapper and with wine's DirectDraw; a manual
  sea battle. Music reaches the sound device (measured, not heard).
- Port and retail side by side for half an hour at "very fast" with the same rounds of clicks: no crash, level memory, handles and threads. Then half an hour of town
  screens. Not visited live: church, shipyard, weapon smith, moneylender, council.
- The sea of a battle comes in one of several tints, drawn by lot in both programs; in rhost both draw the same battle picture, 0 pixels apart, in 16 and in 32 bit.
- Windows 11: files, image and audit are checked there (`win.py`); a first session by a person (2026-12-23) found nothing wrong.

## Known gaps
- Recorded games do not reach all of the game's code: a wrong or missing function may still be met. The message names it.
- A crash: retail vanishes or shows Windows' box; here a box names the function (and a damaged save, when one was being read).
- "Entries that trap" (exe 4, SGL 8, VTO 4, Archiver 4, AIM 1): functions of one byte (`ret`) with no room for a jump. The INT3 leads the handler to their port; nothing is missing.
- On Windows 11: (1) as retail, the game asks for full screen modes, GOG's wrapper turns them into a borderless window of the desktop's size (`dxcfg.ini`); without the
  wrapper 16-bit modes fail. (2) Windows' compatibility entries go by file name: those for `Patrician3.exe` do not apply. (3) The exe is unsigned and maps modules by
  hand: SmartScreen or a virus scanner may object. (4) No manifest, as retail: below `Program Files` Windows redirects saves to the VirtualStore.
- The game checks `HKCU\Software\Ascaron\Patrizier 3` for tested screen modes; GOG's installer writes them. Without: retail's own message asking for P2Setup.
