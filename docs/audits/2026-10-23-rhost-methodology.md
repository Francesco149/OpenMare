# OpenMare methodology reset — rhost + IDA (2026-10-23)

Prepared by Claude (Opus 5.5) at the owner's request: "revamp this project to use the same
methodology as ../openrecet; run on the Windows 11 machine like openrecet does and avoid taking
over full screen — run the game hidden." Mirrors openrecet's 2026-10-13 reset
(`../openrecet/docs/audits/2026-10-13-methodology-reset.md`) and its adoption by OpenSummoners and
DioramaEngine. Evidence: `docs/findings/in-process-retail-host.md`, `tools/rhost/README.md`,
quirks #98–#103. **§6 = what needs you.**

## TL;DR

1. **Retail Patrician 3 now runs inside our own process** (`rhost.exe`) on the Windows box,
   through its own queue runner (`om-rhost-runner`, `C:\om-rhost\`), next to the siblings'.
2. **Hidden.** It renders in fullscreen *mode* (the same surfaces the owner's game uses) but never
   touches the desktop: no display-mode change, no window on screen, no cursor clipping, no
   screensaver/power-setting changes, no focus stealing. The GOG DirectDraw wrapper — the part
   that took over the screen — is hand-mapped and sandboxed.
3. **Deterministic.** Boot → main menu, and a scripted new game → ~1,700 frames in Lübeck: 4
   independent runs end in ONE semantic state hash; only 19 address-masked slots (system
   pointers, session handles) differ. ~430 fps to the menu, ~150–200 fps in game.
4. **Port vs retail on identical state works — and already found real bugs.** The port's
   trade-price functions (`price_sell@0x52e1d0` / `price_buy@0x52e430`) were off by one gold on 5 of 78,132
   real calls; fixed by mirroring retail's x87 float32 spills, plus a project-wide trap: under
   the port's `-std=c11`, `0.6f` is not a float32 on x87 (openrecet's `haggle_decide` bug class).
   Now 0 divergences, and with the port **replacing** retail's functions the run ends in the
   identical state and the identical chain of every presented frame (`corpus --check --hybrid`).
5. **IDA 9.4 headless export replaces Ghidra** as the reading source: 7,812 exe functions, 2,672
   SGL, 0 decompile failures, ~4 minutes; plus Archiver/AIM/VTO and GOG's wrapper. The derived
   ledger/frontier now read it (FLIRT separates the linked CRT/MFC code).
6. **Coverage:** the first scenario executes 2,581 of 6,715 non-library exe functions (30.6% of
   their bytes); the port references 191 of them (14.3% of the executed bytes).

## 1. What was built

| piece | where | what |
|---|---|---|
| IDA export | `tools/ida/` | `ida.py export [p3 sgl archiver aim vto gogddraw] [--kb]` over `ssh win` (`C:\om-ida\`); outputs to `/mnt/ephemeral/openmare/decompiled-ida/<tgt>/` (never committed); `show.py` / `peek.py`; `gen_knowledge.py` (port provenance → IDA names) |
| rhost | `tools/rhost/` | module mapper (exe + 7 DLLs at fixed slots), override table, virtual clock, fibers, heap arena, handles + fixed views, overlay, fake registry, silent virtual-time Miles, hidden display + wrapper sandbox, scripted window-message input + recorder, system-stack scrubber with reverse thunks, MFC hash fix, state dumps/hashes, shots, coverage, traps, watchpoints, shadow/replace hooks |
| driver | `tools/rhost/rhost.py` | `setup build stage boot run det corpus verify coverage record diff prune` |
| Windows runner | `tools/rhost/win/` | task `om-rhost-runner` (headless conhost), `C:\om-rhost\{bin,game,runs,queue}` |
| scenarios | `tests/scenarios/rh-*` | `rh-boot`, `rh-newgame` + `expected.json` |
| derived docs | `tools/gen_port_ledger.py`, `gen_frontier.py` | universe = the IDA export; STATUS's front = `docs/FRONT.md` |

## 2. What it took to make Patrician 3 deterministic (each a retail fact)

- The exe probes the SGL renderer and `FreeLibrary`s it before the real load (quirk #101): the
  host must detach and re-map DLLs like Windows does.
- GOG's wrapper patches the user32 imports of the main module from its `DllMain` and calls its own
  imports from its handlers (quirk #100): it must be hand-mapped with retail's view of the module
  list, and bound to rhost's virtual cursor / queue / geometry.
- The only live worker thread is a 5-second music fade that busy-polls the clock (quirk #102):
  fibers with per-fiber TLS (VC6 CRT + MFC thread state are TLS-based).
- MSVC6 `std::string`'s allocator byte is never initialized and gets copied from stack
  temporaries (quirk #98): system-DLL stack garbage reached ~150 heap records until every
  external call ran on a separate system stack.
- MFC's handle maps hash raw HWND values (quirk #99): bucket layout followed the window session.
- The limiter sleeps to a 20 ms slice (quirk #102): a virtual clock advanced only by Sleep gives
  exactly 50 frames per virtual second with no tuning.

## 3. The workflow from here (per function — openrecet's loop)

1. **Read:** `python3 tools/ida/show.py VA` (pseudocode), `--asm`, `--xrefs`; `peek.py` for
   constants. The Ghidra `docs/decompiled/` tree is legacy (and absent on this host).
2. **Write** the C port with retail semantics; cite the VA.
3. **Verify vs retail on identical state:** a wrapper + row in `tools/rhost/rh_hooks.c`
   (return-value shadow for pure functions, `rh_shadow_ex` for state-writing ones), the name in
   `VERIFY_HOOKS`; `rhost.py verify` (shadow) and `rhost.py corpus --check --hybrid` (replace).
4. **Commit with the evidence line:** `rhost shadow: N calls / K scenarios, 0 divergences;
   replace: corpus --check --hybrid PASS`.

Gates: `rhost.py det SCEN -n 3` (only `volatile.txt` slots may differ); `rhost.py corpus
--check` (every scenario vs its `expected.json`; `--bless` only for an intended change).

## 4. What becomes legacy (kept for reference, not extended)

- The Frida retail drive (`tools/frida_capture.py`, `tools/frida/`, the remote frida-server
  default, anchor-segmented traces under `traces/`, the TAS/`scenario-test.py` path) — rhost
  supersedes it for retail-side truth. Its trace format does not transfer (different window
  geometry); scenarios are re-recorded natively.
- The live-probe MCP (`.mcp.json`, `tools/openmare_mcp.py`; currently failing to connect).
- The Ghidra export (`tools/ghidra-*`, `docs/decompiled/`) — IDA is the reading source.
- `tools/xcheck/` (live action-API cross-checks over Frida) — superseded by rhost hooks on
  identical state.
- Trace Studio native viewer stays for visual review of PORT captures; its retail capture path is
  Frida-based (legacy). A rhost-side SGL/D3D stream capture is a TODO.

## 5. Risks / caveats

- Only two scenarios, one scripted. The corpus has to grow (human recordings) before the hybrid
  gate means much beyond the menus and the first in-game minutes.
- The virtual clock is a model: 20 ms per frame matches a machine faster than the limiter.
- The mfc-hash-fix changes MFC map iteration order relative to the owner's game (lookups are
  unaffected) — a documented, switchable deviation.
- Miles is a model too (durations parsed from the data); audio-timed behavior is deterministic but
  not wall-clock-identical.
- The record mode has only been exercised hidden and bounded; a human session is the real test.
- The port still builds `-std=c11` (quirk #103): other float-literal sites may diverge the same way;
  each rhost hook will find them, or the build moves to `-std=gnu11` after an audit (openrecet did).

## 6. What needs you

**Quick checks (≤ 5 min)**
1. Record a first real play: `python3 tools/rhost/rhost.py record rh-trade-1` — a window appears at
   the top centre of the Windows desktop (click into it once); start a new game, open the market,
   buy/sell, then Alt+F4 or Pause. *(First attempt hung invisible — fixed the same day, see
   findings §6 "Record ≡ replay".)* Then `rhost.py det rh-trade-1 -n 3` must PASS (record ≡ replay).
2. Look at one hidden run: `rhost.py run rh-newgame --shot-at 1999` → the PNG in the run dir.

**Decisions** *(answered the same day: retire the Frida drive + MCP — done, `.mcp.json` removed,
entry points marked RETIRED; audit and move to gnu11 — see PROGRESS pm124)*
3. Retire the Frida retail drive, the live-probe MCP and `tools/xcheck/` formally (§4)?
4. Move the port build to `-std=gnu11` (after an audit), or keep c11 and convert float literals as
   rhost finds them?
