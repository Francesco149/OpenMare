# rhost: retail Patrician 3 inside our process

How the in-process host loads the GOG release's exe and DLLs, hides them and makes them deterministic; measured in the host
on Windows 11. Code and commands: [`tools/rhost/README.md`](../../tools/rhost/README.md). The decision to build it:
[`2026-10-23-rhost-methodology.md`](../audits/2026-10-23-rhost-methodology.md).

## 1. What runs where

`rhost.exe` (mingw i686, ImageBase 0x200000, no ASLR, large-address-aware) is linked with
`.bss` FIRST (`rhost.x`) and a 0x5200000-byte hole (`RETAIL_HOLE_DEFINE`): the PE loader reserves
0x00202000..0x05402000 for us before Windows puts heaps there. `rh_load.c` hand-maps into it:

| module | slot | notes |
|---|---|---|
| Patrician3.exe | 0x00400000 (+0x2f9000) | relocs stripped; static MSVC6 CRT + MFC42 (no MSVCRT/MFC42.DLL imports) |
| GOG `ddraw.dll` | 0x01000000 (+0x559000) | the DirectDraw7/D3D7 → D3D9 wrapper; prefers 0x18000000; sandboxed (§3) |
| ddraw_Dll.dll (SGL) | 0x05000000 (+0xa8000) | preferred base: the port's `sgl_*` VAs stay valid |
| Archiver.dll | 0x05100000 | CPR archives (memory-mapped) |
| AIM.dll | 0x05140000 | image decode, imports DDRAW |
| VTO.dll | 0x05180000 | SKDN in-game video |
| ijl11.dll | 0x051c0000 | Intel JPEG |
| SchnellTransfer.dll | 0x05200000 | network (multiplayer only) |

Five of the game DLLs prefer 0x10000000; the system loader used to scatter them. All are MEM_IMAGE
pages of rhost.exe (rhost has no SafeSEH table, so SEH handler validation accepts them). rhost
resolves every import itself through ONE override table (`iat_override(name, fn)` patches the
name in every retail module; a module mapped later gets the current overrides). `mss32.dll` is
not loaded at all (§5). Nothing uses static TLS. `WalType.dll` (UPX) and `drvmgt.dll` are never
referenced.

**DLL lifetime (quirk #101):** retail `LoadLibrary`s the SGL, probes it, `sgl_ShotDown` +
`FreeLibrary`, then loads it again. rhost refcounts its modules: FreeLibrary to zero on a module
nothing imports statically → `DLL_PROCESS_DETACH`, and the next load maps a FRESH image at the same
slot. (Keeping the image mapped crashed the second boot in an SGL list insert, 0x501c243.)

## 2. The process start

`main` maps the exe (its imports map Archiver / VTO / SchnellTransfer → AIM → ijl11 + the wrapper),
installs every override, then `call_on_stack(retail_main)` on the fixed main stack
0x58000000..0x59000000 (TEB bounds set; retail's own region is 0x58800000.., the system stack
below, §4). `retail_main` attaches the game DLLs in Windows' order (dependencies first — the
wrapper before AIM) and jumps to `WinMainCRTStartup` 0x63c947. InitInstance 0x463240 then: parses
the (fixed) command line, reads gl.cfg / P2.cfg through the overlay, loads the SGL twice,
creates the main window (MFC `CWnd::CreateEx`), launches `binkplay.exe Intro_1.bik …` and waits
(rhost: `CreateProcessA` returns an already-signaled process — the intro is skipped exactly as if
the player had pressed Esc at once), seeds `srand(timeGetTime())`.

Frame boundary = the present: the three `call 0x4bb460` sites (the thunk `jmp [0x6da9e8]` =
`sgl_SwapBuffer`; 0x4b9024 the main loop, 0x432ab8 / 0x434a48 loading screens) go through a stub
that runs rhost's per-frame work first. `g_frame` = presents completed.

## 3. Hidden display (never the desktop)

Retail runs FULLSCREEN: the SGL asks DirectDraw for EXCLUSIVE + `SetDisplayMode`, calls
`ChangeDisplaySettingsA` itself, sizes its window to SM_CX/CYSCREEN; the GOG wrapper turns the
window into a desktop-sized WS_POPUP, clips the cursor and creates a fullscreen D3D9 device.
`rh_display.c` keeps fullscreen SEMANTICS (the surfaces retail renders into are the fullscreen
ones — windowed mode would change the back buffer to 16-bit 565)
and blocks every effect on the machine:

- a fixed "desktop" of `--screen` (default **1280x1024**): GetSystemMetrics, EnumDisplaySettingsA,
  GetDeviceCaps, SPI_GETWORKAREA;
- `ChangeDisplaySettingsA` and every `SystemParametersInfoA` SET (retail disables the screensaver
  and power timeouts at boot, `sgl_boot_hardware@0x4bc680` / 0x4bc770): logged, never applied;
- retail's windows live at (-32000,-32000), never activated, no taskbar button; retail sees the
  position it asked for (ClientToScreen / ScreenToClient / GetWindowRect / MapWindowPoints /
  GetWindowPlacement shifted back); `ClipCursor` never clips; `SetCursorPos` moves only the
  virtual cursor; global low-level hooks are refused;
- the wrapper's `IDirect3D9::CreateDevice` / `IDirect3DDevice9::Reset` get `Windowed=TRUE`
  (logged: `d3d9 CreateDevice: 1280x1024 fmt 21 windowed 0 → windowed`): the device renders into
  the hidden window, no display mode change;
- activation is synthetic: one `WM_ACTIVATEAPP(1)` / `WM_ACTIVATE` / `WM_SETFOCUS` when the game
  window is first shown; OS activation / focus / paint / timer / broadcast / input messages never
  reach retail's window procedures (a filter in front of whatever procedure retail installs —
  MFC subclasses through `SetWindowLongA(GWL_WNDPROC)`).

**The wrapper is hand-mapped, not loaded by Windows** (quirk #100): its `DllMain` patches the
user32 imports of "the main module" and of `ddraw_dll.dll`, so it must see the mapped
Patrician3.exe as `GetModuleHandleA(NULL)` (via its sandboxed imports) — loaded by the system
loader it patched rhost.exe's own IAT and recursed. Its `DllMain` runs after rhost's overrides
are installed, so the layering matches the owner's game: retail → the wrapper's handler → rhost's
override → the OS. Its handlers call the wrapper's OWN imports, so those (PeekMessageA,
GetCursorPos, SetCursorPos, ClientToScreen, ScreenToClient, GetWindowRect, GetSystemMetrics,
GetKeyState, GetAsyncKeyState) are re-bound to rhost's virtual versions after install
(`rh_load_rebind_wrapper`). Its named shared memory is made anonymous (parallel runs would share
it); its `EnumDisplaySettingsA` call passes an uninitialized `dmSize` (only 124..156 honored).

Screenshots / the frame hash read the SGL back buffer `IDirectDrawSurface7*` at 0x050889b0
(= `*(*(0x5080b3c)+0x6c)+0x48`) through the wrapper at the present: 800x600 16-bpp in the menus,
1280x1024 32-bpp in game.

## 4. Determinism — sources found and how each is closed

| source | layer |
|---|---|
| wall clock (timeGetTime; QPC / GetTickCount / local time for completeness) | virtual clock, base 1,000,000 ms; time passes ONLY in `Sleep(ms)` (the limiter 0x4bd180 sleeps to a 20 ms slice ⇒ exactly 50 frames per virtual second, quirk #102); after 5000 reads without a Sleep it creeps 1 ms per read |
| the music fade-out thread 0x442090 (busy-polls timeGetTime for 5 s) | retail threads are FIBERS (`rh_thread.c`) stepped at main's Sleeps; a fiber reading the same time twice yields; per-fiber TLS swapping (VC6 CRT + MFC thread state live in TLS); fixed thread ids 0x1000.. (translated for SetWindowsHookEx / PostThreadMessage) |
| heap placement (each module's static CRT heap, Global/LocalAlloc) | fixed-address arena 0x20000000..0x58000000 (`rh_heap.c`) for every retail module |
| kernel handle numbers | sequence-numbered fakes (`rh_handles.c`) |
| REAL handle values reused after `CloseHandle` (rhost's own fiber lookup: `rh_thread.c` knew a fiber by its real event handle; once retail closed the music fibers' handles, the kernel could give the same value to MFC's next `CreateEvent`, the startup event `CWinThread::CreateThread` waits on; the wait took it for the dead fiber and returned at once, and VTO.dll's video thread (`SKDN_StartVideo` → `AfxBeginThread`, rh-trade-1 f37789) first ran after `CreateThread` had returned: AV in `_AfxThreadEntry` reading the dead startup block. It hit or missed with the process's handle history (det PASS ×3, then a rebuilt host crashed); tell-tale: `waits-run=2` instead of 4) | a fiber's event is never really closed (retail's `CloseHandle` retires only the fake), so its value stays unique for the run |
| file-mapping addresses (Archiver maps the 248 MB CPR) | fixed bump window 0x80000000..0xb0000000, not hashed |
| GOG wrapper / D3D9 / user32 garbage on retail's stack (quirk #98: MSVC6 `std::string`'s never-set allocator byte copied by 0x4c0640 — ~150 heap dwords) | every external call (each retail module's IAT, re-scanned at every present; every function table in the wrapper's .rdata, i.e. its COM vtables) runs on a system stack 0x58010000..0x58700000 (`rh_scrub.c`, from OpenSummoners); retail callbacks the OS invokes there (window procedures via the filter, MFC's hook procs, the old procedure the GOG wrapper's subclass chains to — it gets the thunk from `wr_SetWindowLongA` —, and any retail procedure retail itself passes to `CallWindowProcA/W`, e.g. the SGL subclass 0x05024850 chaining to MFC) switch BACK to the retail stack via reverse thunks; the system-stack top is lowered under live callbacks. Diagnose a leak with `--trap VA --trap-mem ADDR` (the trap logs the scrub frames: `depth/rdepth`, each forward switch's retail return address) |
| retail reads UNINITIALIZED HEAP (quirk #105: the building scene's mode; a recycled block's old pointer crashed the first recording) | uninit-fix: every arena block and every module's MSVC6 `___sbh_alloc_block` block is zeroed (a fixed-VA stub, no host frames on retail's stack); `--no-uninit-fix` = raw |
| MFC handle maps hash HWND/HMENU/HDC values (quirk #99) | the three `CMapPtrToPtr` hash sites hash a first-seen sequence number (`mfc-hash-fix`) |
| stored USER/GDI handle values, wrapper COM pointers | masked by ADDRESS (`tools/rhost/volatile.txt`, 24 slots, learned by `det --calibrate`); dumps carry the run's handle values so `rhs.py` classifies them (`handle`) |
| config / saves / registry / command line / environment / OS version / drives / file times | canonical gl.cfg / P2.cfg / dxcfg.ini (`tools/rhost/cfg/`), overlay (game dir read-only, writes into `<rundir>\disk\`, `save\` whited out unless the scenario stages a save there), in-memory empty registry, fixed values (Windows XP SP3, one drive C:, file times from a 2003-09-02 epoch + the virtual clock) |
| audio (Miles timer thread) | Miles replaced (§5) |
| intros (binkplay.exe) | a process that is over at once |
| a parallel run or a game being played (FindWindowA) | FindWindowA finds nothing; events / mutexes / mappings unnamed |
| HOST stack garbage in structs rhost hands retail (`FindFirstFileA` fills `cFileName` only up to its NUL; the rest of rhost's stack `WIN32_FIND_DATAA` — stale `snprintf` frames: a pointer into rhost's .rdata, system-stack addresses — was copied whole into retail's heap) | every directory entry is a fresh zeroed record (`rh_files.c` `add_dir`). Run-to-run this was invisible (same host binary ⇒ same garbage); it changed every `state_sem` whenever rhost was rebuilt |

**Measured:** `det` ends every run of a scenario in one semantic hash; only the calibrated address slots of `volatile.txt`
differ, and all differences are established at frame 1. `det` cannot see a dependence on the host binary, since its runs share
one: a host built `-O1 -fno-inline` instead of `-O2` ended rh-boot and rh-newgame in the identical `state_sem`. Repeat that
check after a host change that touches what rhost writes into retail memory; a `corpus --check` failure on `state_sem` alone,
with `fb` matching, after a rhost-only change is this class (look in the end dump for values inside rhost's image).
**Speed:** about 430 fps to the menu and 150..200 fps in game, 3 or 4 runs in parallel.

### Disk state: saves are state too

`<rundir>\disk\` holds only the game's own files, so a run's disk state at exit (the saves
`save\<profile>\NAME.pat/.pst`, `P2.CFG`'s options) is a folder; `rhost.py` packs it into a
content-addressed blob (`tests/scenarios/_saves/<sha>.disk.tgz`, gitignored). `det` compares the
blobs of its runs; pure complete replays cache theirs by trace sha256 (`_saves/endsaves.json`);
`record NEXT --from PREV` stages the blob PREV ends with. A live recording and its hidden replays leave byte-identical files
(autosave, named saves, `P2.CFG`). Not carried into a chained run: file times (staged files report the 2003 epoch) and
deletions of game files.

### Own DirectDraw instead of GOG's wrapper (`--own-ddraw`)

`rh_ddraw.c`: `--own-ddraw` (implies `--headless`) resolves the SGL's / AIM's `DDRAW.dll` imports to rhost's own
DirectDraw; the wrapper is never mapped. Objects, method tables and pixels live in the DEV region (savestates, fixed
addresses); the methods are host code reached through rh_scrub forward thunks, enumeration callbacks through reverse
thunks; method tables are generated (`gen_ddraw.py`, unimplemented methods log + DDERR_UNSUPPORTED); the answers
(modes, caps) are the wrapper's (`rh_ddraw_ref.h` from `--ddraw-census`, `gen_ddraw_ref.py`). Surfaces are plain
memory (the SGL rasterizes in software); Blt clips like the wrapper (the primary blit arrives at the client position).
**The wrapper's window layer is emulated too** (findings/gog-ddraw-wrapper.md "The wrapper's window layer"): its
import handlers in the exe + the SGL with its patch / restore / enable state machine, its window procedure in front
of retail's, x87-exact coordinate maps; pass-through calls go where the wrapper's own imports go under rhost.
`--ddraw-census` (with the wrapper) counts its COM calls and logs its answers, its window globals and the imports
it patched.

Measured (headless): every scenario tried (58) gives the expected rng, frame count and fb chain; `state_sem` differs by host
artifacts only (forward-thunk addresses, each module's CRT TLS index, the DEV region's contents, one uninitialized stack
byte, quirk #98). `det` passes and so does `--snap-test` (savestate base 98 MB against 178 MB). It does not make hosts agree:
wine and Windows differ by as many dwords either way.

## 5. Miles (mss32.dll) — a silent virtual-time model

Retail imports 43 `AIL_` functions (only the exe). `rh_miles.c` implements them over handle objects
at fixed addresses: a stream / sample plays for its data's duration (MP3: every frame header
counted; WAV: data bytes / byte rate), position = virtual time since start (+ offset), loop count
1 by default (0 = forever), SMP_DONE after the last pass; the device handshake (0x441e10) sees a
working DirectSound device ("DirectSound", not "Emulated") and one "LowPass Filter". Buffers come
from the arena. The music manager (0x442180) closes streams on SMP_DONE, so track changes now
happen on a fixed virtual timeline. Nothing is audible (record mode too, for now).

## 6. Input — window messages

No DirectInput: the pump 0x4b8a40 does `PeekMessageA(PM_REMOVE)` + `DispatchMessageA`; MFC routes
WM_MOUSEMOVE to `OnMouseMove` 0x4c0d30, which scales the client point into the game resolution
and stores the game cursor at **0x6dab50 (x) / 0x6dab48 (y)** (0x6dab4c / 0x6dab44 = the screen
size). `rh_input.c` serves retail's PeekMessageA / GetMessageA a scripted queue first (the trace's
messages for the current frame, to the game window); the real queue only contributes what retail
posted itself. Cursor / key state / message time are virtual.

**Coordinates:** a trace holds window-client pixels of the 1280x1024 desktop. The wrapper's
PeekMessageA handler maps them into the game through a 4:3 fit of that desktop: in the 800x600
menus game = (x / 1.6, (y - 32) / 1.6); in game (1280x1024) 1:1. The main menu hit-tests the
palettized mask `images/Options/hmenu_colormap.bmp` (item index per pixel; findings/main-menu.md):
"Single Game" = item 2, centroid game (313,282) → window (501,483). The book is slanted: clicks
between rows hit nothing.

**Record ≡ replay:** `--record` shows the window (top centre of the real screen; `--show-at X,Y`)
and paces at 50 fps wall time; every real input message is captured (keydowns TranslateMessage'd
first so their WM_CHAR is captured too), written as the NEXT frame's `"m"` entry and delivered
through the same scripted queue — a replay takes the identical path. Alt+F4 / Pause / closing the
window ends it; Ctrl-C on the driving machine stops the batch's own process (`rhost.py` `stop_batch`: exe path +
batch id, never by name).

What a visible window must NOT change for retail (each found by replaying rh-newgame through the
show path off-screen, `--show-at -32000,-32000`, until its end state equalled the hidden run's):
- **the launcher's STARTUPINFO:** the runner starts rhost `-WindowStyle Hidden`, and Windows applies
  that to a process's first `ShowWindow(SW_SHOW)` — the first record window stayed invisible and the
  run waited forever for an Alt+F4 nobody could give. Retail's show calls get `SW_SHOWNOACTIVATE` and
  its SetWindowPos calls `SWP_NOZORDER|SWP_NOACTIVATE` in both modes (identical messages); the
  window is raised (TOPMOST↔NOTOPMOST) and its taskbar button flashed host-side, unseen by retail.
- **OS-sent messages** while retail's PeekMessage pumps (activation by the human's click, the
  shell's `WM_GETICON`): `DefWindowProc` only. MFC stores every message it sees (its message
  cache / `m_lastSentMsg`), so one extra message is a state difference. The focusing click is
  eaten (`MA_ACTIVATEANDEAT`), not recorded.
- **OS-posted registered messages** (0xC000..0xFFFF): retail's ids are rhost's fixed 0xC100+n,
  never registered with Windows, so a real one — a taskbar window's "TaskbarButtonCreated" arrived
  as 0xC103 = retail's 4th registered name — would run that handler. Only registered messages
  retail posted itself (`my_PostMessageA` notes them) pass the queue filter.

Measured: a run through the visible-window path ends in the hidden run's `state_sem`, and an off-screen `record` and its
hidden replay differ in masked slots only.

## 7. Hooks: port against retail on identical state

`--port` rows (one per generated function) are the main mechanism: [`tools/rhost/README.md`](../../tools/rhost/README.md)
"Port functions by the thousand". The older hand-written hooks of `rh_hooks.c` wrap the superseded modules of `src/`. What
they taught about any hook:

- **A shadow hook must be stack-transparent.** Retail reads uninitialized stack (quirk #98). A C wrapper moves the callee's
  frame down and leaves its own garbage below retail's ESP, so later retail code sees other "uninitialized" values: a check
  that reports 0 differences can still change the end state. `rh_wscheck.c` uses asm thunks that jump into retail at the
  caller's ESP and run the C check on the system stack afterwards. A verify run must end with the pure run's hashes.
- **Host-side sequences that retail stores must roll back with the state.** A state shadow runs retail, rolls memory, clock
  and Miles back and runs the port. The fake kernel-handle and HMMIO sequences (`rh_handle_mark` / `rh_handle_rewind`) and the
  fibers the retail phase created (`rh_thread_mark` / `rh_thread_rewind`) roll back too, or a shadowed call that sends a
  letter starts the event video twice on one object.
- **`x87` in a comparison:** the port's float code must spill where retail spills, and C's excess precision for float literals
  (`0.6f` read as `0.6L` under `-std=c11`) is visible as 1-gold price differences (quirk #103).

## 8. Coverage

`rhost.py coverage SCEN..` sets a one-shot INT3 at every function entry of the IDA listing (exe and SGL; modules mapped at run
time are armed when they map). `--list FILE` takes any addresses instead: basic blocks, or `call r/m32` sites, whose real
targets are logged.

## 9. Open

- No port-side determinism gate (port and retail are matched by frame number).
- No D3D or SGL stream capture from rhost; audio is silent even while recording.
- MSVC6 small-block-heap reuse could carry stale bytes; not seen here, `det` would list it.
- Heap words can keep a main-stack pointer (the semantic hash masks those in module data only), so two correct runs can
  differ in one dword; `rhost.py diff` shows it as `ext-ptr`.

## 10. Open `rd` asks

Wishes of the driving agents, not yet built ([`tools/drive/README.md`](../../tools/drive/README.md)).
- **Commands:** `goto` a town (town view / sea map reliably); `send SHIP TOWN` and select / attack a ship by id (needs the
  sea-map world to screen transform); `find` a building by window class; ship / fleet / convoy / pirate dumps; a captain
  finder; trade to and from the office; crew hire and shipyard plan; convoy and expedition commands; a multi-town buy
  planner; an undo for a whole pilot run; a write watch and an execution counter on an address.
- **Expressions:** `count` / `any` over record arrays (the program limit is 598 tokens); `hex()`; a scheduler finder by type
  and field; town and building names; state at a past frame.
- **Waiting:** stop on a battle, a town attack or a due scheduler record; `--max-days`; a "panel settled" signal; F12
  left toggled after `--until` or eaten after a load; `--until` already true stopping mid-click.
- **Reading:** the letter list (F7) and popup texts as log lines; `rd text` on the sea map swamped by off-screen labels; stale
  cached dialog text; why a building placement is refused; why a session ended.
- **Runs:** `--from RUN@F` inheriting names; a cross-run `ram diff`; `ram mark` surviving a session restart; `endsave` on a
  stopped run without a full replay, warning when the disk is unchanged; `verify` reporting its slot wait apart.
