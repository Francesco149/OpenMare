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

- `flake.nix` — mingw32 cross-compiler, Ghidra, Frida, Python tooling
  (pillow / numpy / scikit-image / opencv4 / pytest / construct / rich
  / frida-python). Same shape as openrecet's flake; Steamless dropped
  (no DRM here), `$OPENMARE_GAME_DIR` defaults to
  `/mnt/c/GOG Games/Patrician 3`.
- `.gitignore`, `LICENSE` (MIT), `.editorconfig`, `README.md`.
- Skeleton dirs: `src/`, `tests/`, `tools/{frida,ghidra-scripts,analyze,extract}/`,
  `docs/findings/`, `vendor/`, `ghidra/`, `runs/`, `build/`.
- Initial docs:
  - `docs/PLAN.md` — full project plan, phased roadmap, risk register.
  - `docs/AGENT-WORKFLOW.md` — autonomy conventions, commit policy,
    quirks-doc convention, `nix develop` reminder.
  - `docs/harness-roadmap.md` — phases A–E of the Frida harness +
    TAS-bot plan.
  - `docs/PROGRESS.md` — this file.

**Next-milestone candidates** (pick one to land next):

1. **`tools/setup.sh`** — symlink `/mnt/c/GOG Games/Patrician 3` into
   `vendor/original/`, sha256 the key files, print summary. Adapt
   openrecet's setup.sh; drop the Steamless block.
2. **`tools/ghidra-headless.sh` + `tools/ghidra-scripts/ExportDecompiledC.java`** —
   import `Patrician3.exe` into Ghidra, run full auto-analysis, dump
   `docs/decompiled/{all.c,by-address/,by-name/,functions.csv}`. Copy
   the openrecet Java script verbatim (it's binary-independent).
3. **Frida harness skeleton** — `tools/frida/openmare-agent.js` +
   `tools/frida_capture.py`. First milestone: spawn the game,
   `ShowWindow → SW_HIDE`, ride the message pump for N seconds, exit
   cleanly. Hooks beyond that come once Ghidra has resolved the
   engine's clock/dispatcher addresses.
4. **First findings doc** — `docs/findings/winmain-and-bootstrap.md`,
   the WinMain + early-init chain. Needs (1) and (2) to be useful.

Stop point. Skeleton is in place; nothing to capture yet.
