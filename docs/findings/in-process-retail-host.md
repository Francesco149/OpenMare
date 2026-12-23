# In-process retail host (rhost) for Patrician 3 — findings

2026-10-23. Code: `tools/rhost/` (README there for usage). Decision record:
`docs/audits/2026-10-23-rhost-methodology.md`. Siblings that proved the method first:
openrecet (`../openrecet/docs/findings/in-process-retail-host.md`, 2026-10-13), OpenSummoners
(2026-10-14), DioramaEngine (2026-10-14). Measured on the Windows 11 box (`ssh win`, RTX 5060)
through the `om-rhost-runner` queue.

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
ones — windowed mode would change the back buffer to 16-bit 565, `render-565-quantization.md`)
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
| a parallel run or the owner's real game (FindWindowA) | FindWindowA finds nothing; events / mutexes / mappings unnamed |
| HOST stack garbage in structs rhost hands retail (`FindFirstFileA` fills `cFileName` only up to its NUL; the rest of rhost's stack `WIN32_FIND_DATAA` — stale `snprintf` frames: a pointer into rhost's .rdata, system-stack addresses — was copied whole into retail's heap) | every directory entry is a fresh zeroed record (`rh_files.c` `add_dir`). Run-to-run this was invisible (same host binary ⇒ same garbage); it changed every `state_sem` whenever rhost was rebuilt |

**Measured:** `rhost.py det rh-boot -n 4` (600 presents) and `det rh-newgame -n 4` (new game +
~1700 in-game frames): DETERMINISM PASS, ONE semantic hash per scenario
(`5fb289fc15a534dd` for rh-newgame at the time), only the 19 calibrated slots differ in the full
hash. All differences were established during init (frame 1) and none drifted later.
**Rebuild invariance** (the gate `det` cannot see: all its runs share one host binary): a host built
`-O1 -fno-inline` instead of `-O2` (`.text` 0x14ff0 vs 0x17a40: different code layout and stack frames)
ends both scenarios in the identical `state_sem` (rh-boot `64250f9859a774e5`, rh-newgame
`6a77af8f8362b756`, 2026-10-23). Repeat this check after host changes that touch what rhost writes
into retail memory; a `corpus --check` failure on `state_sem` alone, with `fb` matching, after a
rhost-only change is this class (scan the end dump for values inside rhost's image).
**Speed:** ~430 fps boot→menu, ~150-200 fps in game, 3-4 parallel runs per batch; hidden.

### Disk state: saves are state too

`<rundir>\disk\` holds only the game's own files, so a run's disk state at exit (the saves
`save\<profile>\NAME.pat/.pst`, `P2.CFG`'s options) is a folder; `rhost.py` packs it into a
content-addressed blob (`tests/scenarios/_saves/<sha>.disk.tgz`, gitignored). `det` compares the
blobs of its runs; pure complete replays cache theirs by trace sha256 (`_saves/endsaves.json`);
`record NEXT --from PREV` stages the blob PREV ends with. **Measured (rh-trade-1, 2026-10-23):** the
live recording and three hidden replays left byte-identical files: AUTO.pat/.pst (autosave),
test-early.pat/.pst (the owner's save), P2.CFG (`ZEIT=0 → 5`: the owner changed an option). So
record ≡ replay holds down to the bytes retail serializes. Not carried into a chained run: file times
(staged files report the 2003 epoch) and deletions of game files.

### Own DirectDraw instead of GOG's wrapper (`--own-ddraw`, experiment 2026-11-15)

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

Measured (Windows box, headless): **corpus 58/58 with the expected rng, frame count and fb chain**; state_sem differs
in every scenario only by host artifacts — forward-thunk addresses (the wrapper's ~2000 vtable thunks shift later
ones), each retail module's CRT TLS index (the wrapper's CRT took two slots), the DEV region's contents, and one
quirk-#98 stack byte (the std::string allocator copy 0x4c067e: `0xa7` left by the wrapper, 0 here). `det` PASS
(rh-newgame, rd-loan-default — its saves byte-identical to the wrapper run's); `--snap-test` PASS (savestate base 98
MB vs 178 MB). Speed: corpus 319 vs 307 fps (+4%), boot 1791 vs 1435 fps. Host equality NOT improved: bunker vs
Windows differ by ~880k dwords either way (the wrapper accounts for 7) — the cross-host sources are elsewhere.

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
window ends it; Ctrl-C on maximus stops the batch's own process (`rhost.py` `stop_batch`: exe path +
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

Measured 2026-10-23: rh-newgame through the show path ends in the hidden run's `state_sem`
(`6a77af8f8362b756`); a 300-frame off-screen `record` and its hidden replay differ at frame 299 only
in the 16 masked slots.

## 7. Hooks — port vs retail on identical state

`rh_hooks.c`: a row = retail VA + wrapper; installed by redirecting every direct `call VA` in the
exe. Shadow = retail result kept, port compared; replace = the port instead of retail (hybrid).
Port modules are compiled into rhost exactly as the port builds them (`-std=c11`).
First rows: `econ_price_sell` / `econ_price_buy` (`price_sell@0x52e1d0` / `price_buy@0x52e430`, pure,
return-value shadow over a view of the town record `*(0x6de508) + town*0x9f8`).
Result: the shadow found the port's idealized double integral 1 gold off on 4 of 72,919 sell
calls and 1 of 5,213 buy calls; mirroring retail's float32 spills (quirk #103) then left a 1-gold
miss on the flat 0.6 tail — the `-std=c11` float-literal excess precision openrecet also hit
(`0.6f` read as 0.6L). After both fixes: **0 divergences on 78,132 calls**, and with the port
REPLACING both functions the corpus ends in the identical state hash and the identical chain of
presented-frame hashes (`corpus --check --hybrid`).

**Compare-after checks** (pm127, `rh_wscheck.c`): for the save loader, which the port cannot replace
(its parser builds host images, not retail's heap objects), the hook runs retail and then the port's
reader on the same stream bytes, and compares the cursor and every record image with what retail left
in memory, pointer slots by their pointees. Shadow only: `CHECK_HOOKS` in rhost.py (verify), not
`VERIFY_HOOKS` (verify + hybrid). First result: the whole `.pat` + `.pst` chain matches retail on both
corpus loads (`save-game-format.md` §Verified against retail's loader).

**A shadow hook must be stack-transparent.** The first version of these checks (C wrappers, the port's
parser running on retail's stack) reported 0 differences, yet rh-trade-1 and rh-campaign-church ended
with a different semantic state hash than their pure runs (rh-voyage-1 did not). Retail reads
uninitialized stack (quirk #98): a wrapper's frame moves the reader's frame down, and the parse leaves
its own garbage below retail's ESP, so later retail code saw different "uninitialized" values. The
checks now use asm thunks (`rh_wscheck.c` THUNK): the call site's thunk saves the return address and
arguments in a static slot, plants its post label as the return address and *jumps* into retail at the
caller's ESP; on retail's `retn N` it puts the original return address back in its stack slot, then runs
the C check on rh_scrub's system stack (below its live top, `rh_scrub_systop_p`). Retail's stack then
holds exactly what a pure run leaves. The older wrappers (econ / trade, small frames at shallow depth)
have not shown the effect, but the same rule applies to every future hook: a verify run must end with
the pure run's hashes.

## 8. Coverage

`rhost.py coverage rh-newgame` (one-shot INT3 at every IDA function entry, runtime-mapped modules
armed when they map): exe 2,581 of 6,715 non-library functions hit (30.6% of their bytes), of which
the port references 191 (14.3% of the hit bytes); SGL 516 of 2,280 (22.4% of bytes).

## 9. Open / not yet

- Save-chained scenarios: rh-voyage-1 (`record --from rh-trade-1`, pm127) is the first; its replays
  end with the live recording's disk state.
- State-shadow (`rh_shadow_ex`, rh_state.c) runs retail, rolls the state ranges + heap metadata + clock + Miles back,
  runs the port, compares. **Host-side sequences retail stores must roll back too** (2026-11-18): the fake kernel
  handle and HMMIO sequences (`rh_handle_mark` / `rh_handle_rewind`, rh_handles.c) and the fibers the retail phase
  created (`rh_thread_mark` / `rh_thread_rewind`, rh_thread.c — dropped, their events stay open). Without it a shadowed
  call that sends a letter started VTO.dll's event-video thread twice on one object (the Hanse Day `0x4dc1f0`'s phase 0,
  rd-alderman-powers f9873: the survivor AV'd at f10195), and the port phase's HMMIO token was one higher (VTO's record
  +0x34: a 1-dword divergence). The log says `thread: shadow rewind drops N fiber(s)`.
- Shadow residue (2026-11-24, open): with `career_pirate_spawn` (`0x4e2634`) SHADOWED, rd-fleet-build ends at sem
  d22ad4f0 on bunker, while pure retail and the replace-only run both end at b8b0c8b1 (0 divergences in the compared
  ranges). So something the retail phase of a spawn writes lies outside the rolled-back ranges and survives the rewind
  (candidates: the ship-name pool, an AI / convoy list, a CRT heap block). Replace is unaffected.
- Heap call-depth residue (2026-11-24, open): the semantic hash masks main-stack pointers (0x58000000..0x59000000) only in
  MODULE data. `career_plague`'s first-day popup (`0x469af0`, called from the port's seam at a deeper stack) leaves
  such a pointer in a HEAP word (rd-siege-live f6157, arena 0x2156b47c: retail 0x58fff670, port 0x58fff3bc), so the
  hybrid's end sem differs though the game state is equal (`rhost.py diff`: 1 dword, ext-ptr(both)). The hook sits in
  `REPLACE_EXCLUDE` (verify shadows it, `--hybrid` does not replace it). Fix: extend the mask to the arena (every
  scenario's sem changes → a full re-bless; random data hits the 16 MB window ~1/256) or call the seam at retail's esp.
- No port-side determinism yet (port↔retail by frame number, `portshots`).
- No wine target, no D3D/SGL stream capture from rhost for the trace viewer.
- MSVC6 CRT small-block-heap block reuse can carry stale bytes (OpenSummoners' site D); not seen
  here yet — `rhost.py det` would list it.

## 10. Open `rd` asks (from the drivers; ✅ = done)

- ☐ Wave 21 asks: `rd sched` decoding types 5 / 27 by name ("trial", not "smuggler caught"), a freed-record history
  (motion tallies vanish at day end); `rd wait` stopping on a battle / town attack + `--max-days`, and a wait that stops
  at a record's due tick; `rd ships R [--near X,Y]` + a sea-map world → screen click; `rd find R bath` (buildings by
  parch_vt); `rd eval --values` + `hex()`; why a session ended (two silent deaths at a Side room click); `rd play ".N"
  --until X` stopping on X; vars: battle_crime (u16 battle +0x1e94), ship_pirate_flag (+0x15c), town_seats, merch_jailed.
- ☐ Wave 19 asks: a ship / fleet / convoy dump (pirates, battle convoys, fleet lists); a captain finder across towns
  (tavern lists `town+0x82e`); `hex()` in rd eval; why a building placement is refused; the in-game save names + dates of
  a start save without loading each; manual-battle visibility (positions, targets); `rd ram mark` surviving a session
  restart.
- ☐ Wave 18 asks (most-asked first): ✅ **`rd sched R [--type N]`** (2026-11-17: the due list with type names + days);
  `rd send R SHIP TOWN` + select / attack ship N on the sea map by id (world → screen; a missed right-click sends the
  selected ship to open sea); a favour-pump command (target + tick budget); `rd endsave` on a stopped run re-replays the
  whole movie (read the disk from the last state, or document endsave-before-stop); `rd verify` waiting on the run's
  own live session's pool slot; `rd check` silent while queued; letters (F7) verbatim in `rd wait`'s log; town-gate
  helpers; vars `cand_ctr` (merchant +0x37), `alderman` / `alderman_town`, the held mission (type 50, taker == me).
- ☐ Wave 17 asks: ✅ bunker `pool.py` crashing on a missing cgroup `memory.max` (`ensure` waits for the memory files,
  `pool_free` re-ensures + retries, else "no room"); ✅ `rd check` queues for a slot like verify; ✅ `rd pilot
  --until-date` day-exact; ✅ `--ship 120 113`; ✅ `rd type` '-' (OEM key-downs; '.' is refused by the game's name
  field itself) — all 2026-11-16. Open: pilot skipping crewless ships; `--no-home`; a write-watch `rd ram R watch VA`; `rd hits R VA`;
  `rd trade` saying when no click landed; `rd trade tooffice/toship`; convoy / expedition commands; an undo for a whole
  pilot run; a multi-town buy planner for big contracts.
- ☐ Wave 15 asks: ✅ `rd wait R --date D.M.YYYY | --until EXPR` (F12 re-armed, popups logged with dates + closed;
  2026-11-16); `rd send R SHIP TOWN|X,Y` + a sea-map world ↔
  screen helper; `any()` / loops in expressions (16 storm slots × ships blow the 598-token limit); the pilot: mutinies /
  shore leave, a selected AI convoy blocking Space, `--ship` taking several ids; `rd type` dropping '-'; a convoy dump /
  a future-peek (checkpoint, F12 N days collecting events, return); `hex()`; tooltips for buildings in `rd text`.
- ☐ rd pilot / navigation asks (rd-fleet-build): `rd goto R TOWN` (town view / sea map reliably: ~30 % of the driver's
  calls), `rd send R SHIP TOWN`, `rd wait R --ship ID --docked T` (closing popups), `rd trade R tooffice GOOD:N`, `rd crew
  R SHIP N` (tavern hire; the pilot idles a 0-crew ship), `rd yard R plan TYPE` (missing materials + where to buy), a
  per-ship `--avoid`, sailor reputation / wages in `rd market me`, re-sending a ship left at sea with no destination.
- ☐ rd: a strided `any` / `count` in expressions (an open loan, the ship list; list / generator expressions, `hex()`),
  state at a past frame in `rd eval`, `rd text` showing cached dialog text stale, `rd text` on the sea map swamped by off-screen town labels (an
  on-screen filter), a "panel settled" signal (the shipyard panel animates ~30 ticks), `--until` + F12 overshooting, a
  cross-run `rd ram diff`, `--from RUN@F` not inheriting the
  parent's names, `t:` dropping capitals; `--until` already true stops mid-click (finish the token); `rd endsave` should
  warn when the disk is unchanged; verify should report its slot wait apart from the replay; a "selected ship" name.
  Wave 7 asks: `rd play --hit VA` (count a function's executions: evidence that a probe reached it), `rd ram diff
  --small` / a diff over a known pool (the scheduler 0x6dd73c, the chronicle 0x6dd730), `rd ram read {EXPR}`, the
  retail death reason (rhost.log) in rd's SessionEnded, tooltips / names for the battle view.
  Wave 13 asks: `rd check` / `verify` should queue for a slot like verify does (not "not admitted"), `--watch` > ~32
  expressions fails without saying why, a town-index → name lookup, the F7 letter list in `rd text`, a dialog-text
  predicate (a bath citizen present), F12 + `--until` leaving speed_mode inverted after a popup.
  Wave 14 asks: a scheduler finder in expressions (`sched_find(type, off, val)`: predicates pinned to a fixed slot
  today), `rd find "Trading office"` (the player's buildings + screen positions from the records), telling event popups
  apart (Mission lost shares parch_vt 0x66e7f0 with news), the first F12 after a `ck load` / undo being eaten, `(…)x100`
  → "bad ops" (x25 works), `rd new --from save:` loading the save itself, `--watch --every` printing only the header
  under F12, a manager's standing orders, a finance readout (the weekly accumulators), `str()` / town names.
  Wave 8 asks: `count` / `any` over a record array (the 598-token limit: the scheduler, 37 merchants, 24 towns),
  `town_name(T)`, a scheduler / task-pool dump, a sea-map screen ↔ world transform, a per-popup text log.
