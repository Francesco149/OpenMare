# OpenMare progress log

Reverse-chronological journal of substantial changes. Each entry is a
self-contained dispatch: what was done, what was learned, what the next
candidate milestones are. Engine specifics belong in
`docs/findings/<subsystem>.md`; this log is the narrative thread.

---

## 2026-05-23 — Project bootstrap

**Decisions made:**

- Project name **OpenMare** — Latin *mare* (sea), fitting for a Hanseatic
  trade game.
- Goal: drop-in replacement for the retail `Patrician3.exe`. Same shape as
  the sibling `openrecet` project but adapted for an engine that uses
  DirectDraw 7, Miles Sound System, and MFC 4.2 instead of DX8 +
  DirectMusic. See `PLAN.md` §3.
- C11 + mingw-w64 i686. No byte-equivalence target — MSVC 6 quirks are
  too costly to chase. See `PLAN.md` §1, §3.
- Behavioral fidelity over pixel-perfection; reproduce known engine
  quirks rather than fix them. See `PLAN.md` §2.
- **Subagents forbidden by default** for RE work. Even "mechanical"
  tasks end up rabbit-holing in practice — the orchestrator does the
  understanding. See `PLAN.md` §7 and `AGENT-WORKFLOW.md`.
- Harness-first: hidden window + turbo + silent audio from day 1. The
  harness is the foundation, not a verification afterthought. See
  `harness-roadmap.md`.

**Binary characterised:**

- `Patrician3.exe` (GOG) is **a clean 32-bit MSVC 6 PE**. No DRM
  wrapper (Rich header intact, no Steamless/UPX/Themida signature,
  the P3Modding modloader confirms this by simply appending a `.mod`
  section). Machine `0x014C`, ImageBase `0x00400000`,
  SizeOfImage `~3.0 MB`, 4 sections, entry RVA `0x00269000`, build
  timestamp `0x3F544D3C` (2003-09-03 — original release date).
- Companion: `Mapeditor.exe` (~600 KB) is the level editor — same engine,
  smaller surface. Potentially useful as a side-channel testbed (lower
  startup cost, narrower asset graph).
- No unpack step required. We point Ghidra straight at the GOG file.

**Reference repos cloned to `/opt/src/ref/`:**

- `p3modding.github.io` — community wiki: file formats, scheduled-task
  bytecode docs, town simulation math, sea battle math, known bugs,
  patches. Browse as plain markdown.
- `p3-lib` — Rust monorepo: modloader, `cprcli` (CPR archive parser),
  per-bug fix mods, and `p3-api/` which carries documented VAs +
  struct field offsets we can cross-reference (e.g.
  `GAME_WORLD_ADDRESS = 0x006DE4A0`, `TICKS_PER_YEAR = 93440`,
  `TICKS_PER_DAY = 256`).

**Bootstrap landed:**

- `flake.nix` — mingw32 cross-compiler, Ghidra, Frida 17.5.1, Python
  tooling (pillow / numpy / scikit-image / opencv4 / pytest / construct
  / rich / frida-python). Same shape as openrecet's flake; Steamless
  dropped (no DRM here), `$OPENMARE_GAME_DIR` defaults to
  `/mnt/c/GOG Games/Patrician 3`.
- `.gitignore`, `LICENSE` (MIT), `.editorconfig`, `README.md`.
- Skeleton dirs: `src/`, `tests/`, `tools/{frida,ghidra-scripts,analyze,extract}/`,
  `docs/findings/`, `vendor/`, `ghidra/`, `runs/`, `build/`.
- Docs: `docs/PLAN.md`, `docs/AGENT-WORKFLOW.md`, `docs/harness-roadmap.md`,
  `docs/PROGRESS.md`, `docs/findings/engine-quirks.md` (seeded empty).
- `tools/setup.sh` — symlink GOG install into `vendor/original/`,
  SHA256 + size of every key binary. Verified end-to-end (256 MB CPR
  archive + 16 binaries hashed).
- `tools/ghidra-headless.sh` + `tools/ghidra-scripts/ExportDecompiledC.java`
  — adapted from openrecet (Java post-script is binary-agnostic).
  Currently mid-run on first import; outputs land in
  `docs/decompiled/{all.c,by-address/,by-name/,functions.csv}` (all
  gitignored).
- `tools/frida/openmare-agent.js` — Phase A agent: `ShowWindow → SW_HIDE`
  hook on first call, message-pump tick counter as a frame proxy until
  DDraw hook lands, declarative `init({hide_window,turbo,silent_audio,
  force_input,force_resolution})` RPC surface, diagnostic
  `readMemory`/`readU32`/`writeU32` RPCs. Turbo / silent-audio / input-
  injection are wired as no-op stubs that log a warning — they get real
  hooks once Ghidra resolves engine clock + Miles AIL_* + input-poll
  addresses.
- `tools/frida_capture.py` — driver. Same shape as openrecet's: spawn
  via remote frida-server (auto-start helper with UAC prompt if not
  running), JSON event protocol, BMP frame writer matching openrecet's
  on-disk layout (so the same scenario-test diff path can eat both
  projects' outputs).
- `tools/smoke-test.py` — minimal end-to-end harness check: spawn
  Patrician3.exe under Frida, verify `[ready]` + `ShowWindow hook
  installed` + `[sw_hide]` events emit, tear down. First test the user
  should run after starting frida-server.
- `tools/contact-sheet.py` — copied from openrecet (engine-agnostic).

**String-probe findings on retail (pre-Ghidra):**

- Confirmed Miles Sound System surface: `AIL_startup`, `AIL_shutdown`,
  `AIL_set_digital_master_volume@8` (the silent-audio hook target),
  `AIL_start_sample` / `_stream` / `_pause_stream`, `AIL_set_preference`,
  `AIL_open_stream`, etc. — all stdcall (`@N` size suffix).
- Found `sgl_*` symbols (`sgl_AddDirectionalLight` and others) — a
  custom scene-graph library layered over DDraw, probably "Simple
  Graphics Library" or an Ascaron in-house name. Worth a dedicated
  finding once Ghidra's done.
- `CDirectTextureBtn` confirms MFC-derived UI classes.

**Next-milestone candidates** (pick one to land next, after Ghidra
finishes):

1. **First Ghidra read-through**: locate `WinMain`, the main message
   loop, and the engine's wall-clock reader. Land
   `docs/findings/winmain-and-bootstrap.md` mirroring openrecet's
   findings shape. With those addresses in hand the turbo + silent-audio
   stubs in the agent become live hooks (1–2 lines per address).
2. **Map the Miles surface** — every `AIL_*` call site, especially the
   master-volume / sample-volume / stream-volume calls. That's the
   silent-audio v1 target.
3. **CPR archive extractor** — `tools/extract/cpr.py`. Format is fully
   documented in `/opt/src/ref/p3modding.github.io/src/file-formats/cpr.md`
   and there's a reference parser in `/opt/src/ref/p3-lib/cprcli/`. Easy
   Phase 2 win that unblocks asset-level work.
4. **DDraw primary surface lock hook** — to grab frames out of retail
   for golden BMPs. Plays well with the message-pump tick counter
   already in the agent.

**Stop point.** Bootstrap is complete; harness has hidden-window +
ShowWindow + tick-counter hooks ready, all subsequent hooks lined up
for Ghidra-driven address resolution. Next interactive step: review +
commit the bootstrap (working tree is staged, no commit made — waiting
for sign-off).
