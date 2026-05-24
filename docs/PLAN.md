# OpenMare — Project Plan

> Living document. Update as decisions change. Linked from `PROGRESS.md`.
> Last revised: 2026-05-23.

## 1. Goal

Produce a **drop-in replacement** for `Patrician3.exe` (the main game executable
of *Patrician III: Rise of the Hanse*, Ascaron 2003) that is **behaviorally
indistinguishable** from the original for a user who owns a legitimate copy of
the game.

Educational reverse-engineering + game preservation. Not byte-identical
(specific MSVC 6 / CRT / MFC42 codegen would be a goose chase — see §3).
Not redistributed. No piracy enablement.

## 2. Hard constraints

1. **Never** redistribute game assets. The vendor symlink to the user's GOG
   install, extracted asset bytes, decompiled C, golden screenshots produced
   from the original — all live under `vendor/` or sibling gitignored paths.
2. The repo ships only: source code, format specifications (text), test
   harness, build tooling, documentation. Anyone cloning the repo gets
   nothing they couldn't write themselves.
3. **Behavioural fidelity > byte fidelity.** Save-file compatibility is
   required; pixel-perfect rendering is the default goal but tiny GDI/DDraw
   rasterization deltas are tolerated.
4. **Faithfully reproduce engine quirks** — load-bearing bugs, hand-rolled
   hash variants, weird off-by-ones — rather than "fixing" them in our port.
   The community has already catalogued many of these in `/opt/src/ref/`
   (see §9); cross-reference before deciding whether a behavior is a bug.

## 3. Tech stack (decided 2026-05-23)

| concern              | choice                                             |
|----------------------|----------------------------------------------------|
| language             | C (C11)                                            |
| build toolchain      | mingw-w64 i686 cross compiler (32-bit Win32)       |
| graphics             | DirectDraw 7 (engine uses `ddraw.dll`)             |
| audio                | Miles Sound System (`mss32.dll`) — runtime-resolved |
| video                | Bink (intro `.bik` files; via `binkplay.exe`)      |
| input                | DirectInput (probably 7) — TBD                      |
| UI shell             | MFC 4.2 (`mfc42.dll`) — partial; mostly dialogs     |
| portability          | phase 1: Win32 only; phase 2: abstract backend     |
| license              | MIT                                                |

Why C over C++/Rust/Zig: matches Ghidra's decompiler output verbatim,
minimal translation friction. We can always uplift later, after phase 5.

Why we **don't** chase byte-equivalence: the original was built with MSVC 6,
which we'd need to dig out and configure with the exact MFC 4.2 + STL +
runtime; even then, link order, /MERGE flags, and PDB-stripping pass would
diverge. The drop-in test is "does the GOG install boot and play
identically when this binary is in Patrician3.exe's place", not "does
`fc /b` print zero differences".

Why DirectDraw direct rather than wrapping into a modern API: the original
calls DirectDraw 7. Wrapping DDraw-for-DDraw makes the test harness simple —
same lock path, same surface format, simple frame diffs. SDL2 / DXGI / etc.
would force us to tolerate rasterization differences from day one. Phase 6
abstracts this; until then we link `ddraw.lib` and call into the same DDraw
runtime the host already provides.

## 4. Target binary — what we know

The original `Patrician3.exe`:

- 32-bit PE, Machine 0x014C, Subsystem 0x0002 (Windows GUI).
- 4 sections; preferred ImageBase `0x00400000`; SizeOfImage `0x002F9000`
  (~3.0 MB); SizeOfHeaders `0x1000`.
- TimeDateStamp `0x3F544D3C` (Sat Sep 3 03:33:00 2003 UTC — original release).
- Entry point RVA `0x00269000`.
- **No DRM packer.** Rich header intact, MSVC 6.0 fingerprint. We confirmed
  this with the P3Modding modloader, which patches the import directory by
  appending a `.mod` section — only possible because the PE is otherwise
  clean. (See `/opt/src/ref/p3modding.github.io/src/modloader.md`.)
- 2.96 MB on disk → Ghidra import is fast (single-digit minutes for full
  auto-analysis).

Companion binaries:

| binary                       | role                                          |
|------------------------------|-----------------------------------------------|
| `Patrician3.exe`             | main game (this is what we replace)           |
| `Mapeditor.exe`              | map editor — same engine, smaller surface; possibly useful as a side-channel test target |
| `binkplay.exe`               | bink video playback (intros)                  |
| `dxcfg.exe`                  | DirectX hardware/options config tool          |
| `P3HardwareSettings.exe`     | resolution / device selection                 |
| `P3Setup.exe`                | installer                                     |

DLL imports of interest (verified on disk):

| dll                          | role                                          |
|------------------------------|-----------------------------------------------|
| `ddraw.dll`, `ddraw_Dll.dll` | DirectDraw 7 — the rendering API              |
| `mss32.dll`                  | Miles Sound System — audio                     |
| `mfc42.dll`, `MSVCP60.dll`   | MFC 4.2 + MSVC 6 STL — UI shell + RTL        |
| `MFC42D.DLL`, `MSVCRTD.DLL`  | debug variants shipped alongside (?)          |
| `ijl11.dll`                  | Intel JPEG Library — image decode             |
| `AIM.dll`                    | (TBD — likely an Ascaron in-house helper)     |
| `archiver.dll`               | (TBD — possibly CPR archive read?)            |
| `Schnelltransfer.dll`        | "fast transfer" — networking? MP code path?   |
| `Vto.dll`                    | (TBD)                                         |
| `WalType.dll`                | (TBD)                                         |
| `drvmgt.dll`                 | (TBD — driver mgmt?)                          |

Game data (top-level of the GOG install):

| path                  | contents                                              |
|-----------------------|-------------------------------------------------------|
| `p2arch0_eng.cpr`     | English-language CPR archive (UI strings, ?)          |
| `p2arch1_eng.cpr`     | second CPR archive                                    |
| `Ascman`              | (dir — TBD)                                           |
| `Maps`                | game maps                                             |
| `Musik`               | music (German for "music"; format TBD — Bink? MP3?)   |
| `Videos`              | bink intro movies                                     |
| `sound.cp0`           | sound archive (Miles bank?)                           |
| `strings.dat`         | string table                                          |
| `save`                | save files                                            |
| `P2.cfg`              | configuration                                         |
| `gl.cfg`              | (TBD — gameloop / map cfg)                            |
| `webcache.zip`        | (zip — TBD; some kind of cache?)                      |
| `Intro_1.bik`, `Intro_2.bik`, `Intro_3.bik`, `Trailer.bik` | Bink videos       |

Note the `p2` prefix on the CPR archives: P2 (Patrician II) and P3 share an
engine. Where the community has already documented format details for P2,
P3, or both, we cross-reference via `/opt/src/ref/`.

## 5. Phased roadmap

### Phase 0 — Bootstrap (THIS PHASE)
- [x] Decisions: language, target, license, layout.
- [x] Flake with full toolchain (mingw32 + Ghidra + Frida + Python tooling).
- [x] Reference repos cloned (`/opt/src/ref/p3modding.github.io`,
      `/opt/src/ref/p3-lib`).
- [x] Game binary characterised (no DRM, MSVC 6, ImageBase 0x00400000).
- [ ] `tools/setup.sh` — symlink GOG install into `vendor/`, sha256 the
      key files, print summary.
- [ ] `tools/ghidra-headless.sh` — batch decompile `Patrician3.exe` to
      `docs/decompiled/{all.c,by-address/,by-name/,functions.csv}`.
- [ ] Frida harness — `tools/frida/openmare-agent.js` + `tools/frida_capture.py`
      with hidden-window + turbo + DDraw frame capture from day 1.
- [ ] First findings doc — `docs/findings/winmain-and-bootstrap.md` after the
      first Ghidra pass + Frida boot-trace.

### Phase 1 — Surface mapping
Goal: understand the binary's overall structure without writing replacement
code yet. Lean hard on community work in `/opt/src/ref/`.

- Run Ghidra auto-analysis. Export full decompiled C tree to
  `docs/decompiled/` (gitignored).
- Identify entry point, `WinMain`, the main loop, the message pump.
- Enumerate imported DLLs and confirm DDraw version + which Miles functions
  are actually called.
- Map high-level subsystems: window/init, input, archive loader (CPR),
  renderer, audio, scripting/event loop, save system, save-state diff
  (multiplayer sync hooks per `multiplayer/operation-synchronization.md`).
- Reproduce known facts from `p3-api`: `GAME_WORLD_ADDRESS = 0x006DE4A0`,
  `TICKS_PER_YEAR = 93440`, `TICKS_PER_DAY = 256`, etc. — verify by
  read-and-decode through Frida before trusting.
- Document each subsystem under `docs/findings/<subsystem>.md`.

### Phase 2 — File format extractors
Goal: parse every game asset format from outside the engine. Each extractor
is independent code + a spec doc + tests against the user's files.

Priority order (informed by community work and likely binary unblocks):

1. **`p2arch*_eng.cpr`** — index + Latin-1 path entries, well-documented
   format (`/opt/src/ref/p3modding.github.io/src/file-formats/cpr.md`).
   Cross-validate against `/opt/src/ref/p3-lib/cprcli`.
2. **`save/*.sav`** — save game format (multiplayer sync code hints at the
   layout; cross-ref `p3-lib/p3-api/src/game_world.rs`).
3. **`*.rou`** — trade routes (`file-formats/rou.md` in p3modding).
4. **Navigation matrix / vector / navpoint matrix / fixed paths** — all
   documented in p3modding `file-formats/`.
5. **`Musik` / `sound.cp0`** — audio archive layout (Miles bank?).
6. **`strings.dat`** — string table.

Each format gets a `docs/formats/<name>.md` spec and `tools/extract/<name>.py`.

### Phase 3 — Harness everywhere
Goal: a Frida-driven harness that can spin the retail exe up headless,
exercise any boot path or scenario, and produce bit-exact ground-truth
captures (frames + audio events + simulation state) for any scenario we
ask. **This is the foundation that everything else hangs off.**

- Frida agent against `Patrician3.exe` with the openrecet pattern: hidden
  window, turbo (virtual clock), silent audio, force-resolution, force-input.
- DDraw `IDirectDrawSurface7::Lock` / `Blt` hook to grab the front-buffer
  contents as a normalised 32-bit BGRA payload per `Present`/`Flip`.
- Pure-fn differential test infrastructure (`NativeFunction` over Frida)
  for anything we port — RNG, hash, decoder, simulator step.
- Scenario format (yaml + sparse JSONL input trace + golden BMPs + audio
  event log). Adapt `tools/scenario-test.py` from openrecet — the format
  is engine-agnostic, only the Frida agent shape changes.
- TAS bot — drive scripted gameplay via input-trace replay, capture
  per-frame, frame-diff against golden, fail-fast on mismatch with a
  red-tint overlay. Same workflow as openrecet Phase B++.

### Phase 4 — Skeleton drop-in
Goal: an `openmare.exe` that opens a window, initialises DirectDraw, exits
cleanly. Boot smoke test matches the original up through the title splash.

- `WinMain` + classic Win32 message pump.
- Read `P2.cfg` (must be byte-compatible — same keys, same encoding).
- DirectDraw surface creation matching the original's call sequence
  (traced via Frida, cross-checked against decompiled C).
- Splash + title screen rendering.

### Phase 5 — Subsystem-by-subsystem fill-in
Translate Ghidra-decompiled C into hand-tuned C for each subsystem.
Replace one at a time; the rest can fall back to stubs that abort, or to
the harness's "call retail via Frida" oracle path during early iteration.

Order driven by user-facing milestones (informed by p3modding's structure):
1. Title → main menu → settings → exit.
2. Single-player campaign init: load a save, render the main scrollmap.
3. Game-world tick (`TICKS_PER_DAY = 256` … the simulation clock).
4. Town interior screens (tavern, shipyard, town hall, …).
5. Ship handling + trade routes.
6. Sea battles.
7. Multiplayer synchronization (the operation-sync model is documented).

### Phase 6 — Conformance & cleanup
- Full behavioral test suite: scenario-driven golden frame diffs,
  save/load round-trip, multiplayer-determinism replay.
- Document open quirks / known bugs (`docs/findings/engine-quirks.md`).

### Phase 7 (deferred) — Portability
Abstract DirectDraw behind a thin backend; add an SDL2 / Vulkan / OpenGL
path. Not in scope until phase 6 is solid.

## 6. Workflow & autonomy

The whole project is designed so the agent can do most of the mechanical
work without a human in the loop.

### Windows `.exe` execution policy under WSL2

WSL2 has `WSLInterop` registered as a `binfmt_misc` handler for `MZ`-prefixed
files, so any `.exe` invocation is transparently handed off to the Windows
host. **We use WSLInterop for everything** — setup, exploration, *and* the
automated test harness. Same rationale as openrecet: real Windows DirectDraw
is available, no wine setup cost, no wineprefix drift, the trade-off (can't
run on pure Linux CI) is acceptable because diffs are taken on the same
host in the same session.

### Frida harness model (adapted from openrecet)

A single Frida agent installed against `Patrician3.exe` exposes:

| capability         | effect                                                    |
|--------------------|-----------------------------------------------------------|
| `hide_window`      | Rewrites first `ShowWindow` call to `SW_HIDE` and force-flips the engine's pause flag (the WM_ACTIVATE-driven flag never gets set for a never-shown window) |
| `turbo`            | Replaces the engine's wall-clock reader with a virtual clock; the dispatcher takes the tick branch every loop pass with no `Sleep`. Game logic stays consistent at its expected timestep; the wall clock spins as fast as the host CPU can chew |
| `silent_audio`     | Hooks the Miles `AIL_*` volume / channel APIs to clamp output to inaudible. Game audio code still ticks, fade animations still run; only the audible signal is suppressed |
| `force_resolution` | Pin DDraw back-buffer to a known size so side-by-side diffs line up |
| `input_trace`      | Sparse-JSONL `{frame, mask}` replay against the engine's per-frame input read. Same format openrecet uses. Pin RNG via a separate hook on the seed global |
| `frame_capture`    | DDraw `Lock`/`Blt` hook on the primary/back surface; emit a BMP per requested engine frame |
| `audio_trace`      | Hook `AIL_*` SE/BGM start calls and emit `{t_ms, kind, name}` JSONL |
| `state_force`      | `readMemory`/`writeMemory`/`callU32NoArgs` RPCs over Frida for pure-fn differential testing — the agent runs while the engine main thread is suspended |
| `save_inject`      | Drop a known save state into the game's loader so we can jump to "year 5, Lübeck, 3 ships, 100k coin" without playing through |

The agent uses the **same `frida-server.exe` instance the openrecet sibling
project drives**. Default endpoint `127.0.0.1:27042` (overridable via
`$OPENMARE_FRIDA_REMOTE`).

### TAS bot — what we're building toward

Once the harness is solid, the same machinery becomes a TAS bot:

1. Boot the game with `hide_window + turbo + silent_audio + input_trace`.
2. Replay a multi-hour gameplay script in seconds.
3. Capture frames + audio events at scripted breakpoints; diff against
   golden; surface mismatches as red-tint overlays.
4. **Parallel A/B**: run our re-impl and retail back-to-back on the same
   scenario; side-by-side everything. Same workflow openrecet's Phase B++
   uses.

The bot is also our way of touching code paths that would otherwise need
a human player — turbo gets us through "wait 5 in-game years and then test
the rank system" in seconds.

### Visual verification protocol

For every screen / scene change OpenMare renders:

1. Run retail under `tools/scenario-test.py --target retail --scenario <name>`.
2. Run ours under `tools/scenario-test.py --target openmare --scenario <name>`.
3. Inspect the auto-generated side-by-side at
   `runs/scenarios/<run>/sidebyside.png` (the Read tool surfaces it as an
   image in the assistant's context — no manual eyeballing needed for
   structural divergence).

Don't accept on pixel diff alone; structural divergence (wrong text, wrong
layout, missing element) is the failure mode that matters.

### Always-reproducible

Every artifact derived from the original game (decompiled C, extracted
asset bytes, golden BMPs) is regenerable from the user's local GOG install
via a single script. Nothing in the repo depends on a derived file living
on disk.

## 7. Subagents are forbidden by default

Unlike openrecet, OpenMare does NOT delegate to Sonnet subagents for RE
work. **Reasoning:** in practice, even seemingly mechanical RE tasks
(translate function X to C, write extractor Y) routinely turn into
multi-subsystem rabbit holes — wrong calling convention, an undocumented
sibling function the original calls, a load-bearing field offset that
disagrees with community docs. A subagent given a tight brief produces a
plausible-looking artefact that the orchestrator then has to fully
re-verify, and the verification is most of the work.

Exceptions — okay to delegate:

- **Pure mechanical batch work** that has no judgment surface: rename N
  identifiers across a tree, regenerate a static lookup table from a
  spec, run a script and report.
- **Independent broad-search reads** where context bloat is the only
  reason not to do it inline (e.g. "grep `Direct3D` in all of
  `docs/decompiled/`, return a list").

If the task involves *understanding* anything about the engine, the
orchestrator does it.

## 8. Risk register

| risk                                       | mitigation                                                     |
|--------------------------------------------|----------------------------------------------------------------|
| MFC42 dialogs are hard to reproduce        | We don't reimplement MFC; we link against the host's `mfc42.dll` like the original. The drop-in is still a Win32 PE that loads MFC42 the same way. |
| Miles Sound System is proprietary          | We call into the host's `mss32.dll` the same way. No reimplementation of Miles internals — just match the API call sequence. |
| Bink intro videos                          | We don't reimplement Bink; spawn `binkplay.exe` (or stub with a black-frame timer in phase 1; revisit if anyone cares). |
| DirectDraw on modern Windows               | DDraw still works on Win10/11 (the OS emulates it via D3D). Same code path retail uses. |
| CPR archives have an "unknown" field       | Documented per p3modding; cross-validate against `cprcli` parser. |
| Multiplayer determinism (operation sync)   | The community already mapped this: `multiplayer/operation-synchronization.md`. We mirror their model.   |
| MFC entry-point glue (CWinApp etc.)         | Need to recreate `theApp` / `InitInstance` chain. Doable but fiddly — schedule into phase 4. |
| Save format depends on undocumented engine state | Mitigate via Frida `save_inject` for tests + a golden round-trip suite. |
| MSVC 6 codegen quirks (FPU control word, etc.) | Where it affects output, document and reproduce. Where it doesn't, ignore. |

## 9. References (cloned under `/opt/src/ref/`)

- `p3modding.github.io` — community wiki: file formats, scheduled-task
  bytecode, town simulation, sea battle math, bugs, patches. Browse with
  `mdbook serve` if useful, or just read the markdown directly.
- `p3-lib` — Rust monorepo with the modloader implementation, CPR/RouCLI,
  per-bug patch DLLs, and `p3-api/` which contains documented VAs,
  struct field offsets, and tick-clock math we can trust as a starting
  point.

External (no clones — preserve for citation only):
- DirectDraw 7 docs in the legacy DirectX SDK.
- Miles Sound System SDK docs (mss32 prototypes).
- Ghidra: https://ghidra-sre.org/
- Frida: https://frida.re/

## 10. Open questions

- Which exact DDraw / D3D7 entry points does the engine use for the 3D
  world view (sea, ships)? `ddraw.dll` covers 2D; the 3D path likely
  goes through `ddraw.dll`'s `IDirect3D7` interface but it may also use
  `d3dim700.dll` etc. — confirm post-Ghidra.
- `AIM.dll`, `Vto.dll`, `WalType.dll`, `Schnelltransfer.dll` —
  responsibilities still TBD.
- Save format compatibility across the German and English builds
  (the CPR archives have `_eng` suffix; is there a parallel `_ger`?).
- How much of the engine is shared with Patrician II / Port Royale —
  affects whether community work outside the P3 wiki applies.
- **Bitmap-draw arg semantics.** `sgl_DrawBitmapRect(p1..p6)` and
  `sgl_StretchBitmapRect(p1..p8)` both route to vtable[15] of the
  active dest surface (`*DAT_0506e984`).  Stretch passes 8 args
  directly; Draw doubles `(p5,p6)` → `(p5,p6,p5,p6)`.  Retail call
  sites (e.g. `FUN_004bba80(0, 0, dst_y, dst_x, 0x100, 0x100,
  0x400, 0x400)`) imply args are `(flags, src_x, src_y, dst_x,
  dst_y, dst_w, dst_h, src_w, src_h)` but that's 9, so the layout
  isn't pinned by static analysis alone.  Cheapest resolution: live
  Frida trace of retail title-screen sprite draws — capture the
  `sgl_LoadTextureImage`, `sgl_SetRenderSource`, and
  `sgl_DrawBitmapRect` arg-value pairs across one rendered UI frame
  and read off the semantics from the actual numbers.  Until then,
  the drop-in can't draw archive sprites; the placeholder rects
  in `src/main.c:main_loop_body` remain.

Mark each as resolved in this section as we learn it (with a finding link).
