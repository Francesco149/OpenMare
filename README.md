# OpenMare

An open-source reimplementation of **Patrician III: Rise of the Hanse**
(Ascaron, 2003).

This is an **educational reverse-engineering and game-preservation project**.
The goal is a drop-in replacement for `Patrician3.exe` that behaves
indistinguishably from the original for a user who owns a legitimate copy of
the game.

**Not distributed:** no game assets, no decompiled binary code, no copyrighted
content of any kind. You supply your own copy of the game (GOG, retail CD, …).

> *Mare* — Latin for "sea". Fitting for a Hanseatic trading sim.

## Status

The title screen renders from real assets; surface mapping of the boot/title
path is largely done. See:

- [`docs/STATUS.md`](docs/STATUS.md) — 60-second derived headline (% ported,
  current phase + blocker).
- [`docs/ROADMAP.md`](docs/ROADMAP.md) — next milestones + subsystem map.
- [`docs/port-frontier.md`](docs/port-frontier.md) — mechanically-derived next
  port chips.
- [`docs/PLAN.md`](docs/PLAN.md) — goal, constraints, phased roadmap.
- [`docs/PROGRESS.md`](docs/PROGRESS.md) — dated changelog.
- [`docs/findings/INDEX.md`](docs/findings/INDEX.md) — map of subsystem RE
  write-ups (and [`engine-quirks.md`](docs/findings/engine-quirks.md), the
  faithful-reproduce quirk log).

## Getting started (NixOS / WSL2)

```fish
nix develop
./tools/setup.sh        # symlinks game into vendor/, prepares analysis dirs
```

This enters a dev shell with the full RE toolchain (Ghidra, radare2, mingw-w64
32-bit cross-compiler, Frida, Pillow/numpy/scikit-image, …) and prepares the
game files for analysis.

The game's `Patrician3.exe` (GOG release, sha256 checked at setup time) is a
**clean 32-bit MSVC 6 PE** — no DRM wrapper, no Steamless/UPX/etc. — so the
decompile pipeline can run against the original bytes directly. Imports
include `ddraw.dll` (DirectDraw rendering), `mss32.dll` (Miles Sound),
`mfc42.dll` / `MSVCP60.dll` (MSVC 6 + MFC42 UI shell), and `binkplay.exe`
(intro videos).

## Layout

```
docs/         design notes, file-format specs, progress log, engine quirks
src/          our C reimplementation (cross-compiled with mingw32)
tests/        unit suite + scenario harness (golden BMP + audio/input traces)
tools/        setup, build, extract, capture, contact-sheet, ghidra-headless,
              Frida agent + driver
vendor/       game files (gitignored) — symlink into the user's GOG install
ghidra/       Ghidra projects (gitignored — derived from the original binary)
runs/         test artifacts (gitignored)
```

## Workflow

Heavy use of a Frida-based harness against the retail exe for ground-truth
probing:

- **Hidden window + turbo** from day 1 — the agent rewrites `ShowWindow` →
  `SW_HIDE`, forces the engine's pause flag, and virtualises the wall-clock
  reader so the engine ticks as fast as the host can churn through it.
- **Bit-exact frame diffs** between retail and our re-impl via DirectDraw
  surface lock hooks, with red-tint overlay on mismatch.
- **Input trace** sparse JSONL format the harness replays into both targets
  for deterministic side-by-side runs.
- **Pure-fn differential testing** — anything ported gets cross-checked
  against retail via Frida `NativeFunction` invocation (we keep retail
  suspended; just the Frida thread evaluates).

The harness grows into a **TAS bot** that can drive a whole game session at
inhuman speed, exercising different subsystems against retail and our
re-impl in lock-step. See [`docs/harness-roadmap.md`](docs/harness-roadmap.md).

## Acknowledgments

This project leans heavily on prior community work:

- **[P3Modding](https://github.com/P3Modding/p3modding.github.io)** — the
  community wiki documenting Patrician 3 file formats (CPR archives, .rou
  trade routes, navigation matrices, fixed paths), the scheduled-task
  bytecode, town simulation math, sea-battle math, known bugs and
  patches. Cross-referencing this saved us weeks of independent
  rediscovery.
- **[P3Modding/p3-lib](https://github.com/P3Modding/p3-lib)** — Rust
  monorepo with the modloader (which proves Patrician3.exe is
  unencrypted by appending a PE section), `cprcli` (reference CPR
  parser), per-bug fix mods, and `p3-api` which documents engine VAs
  and struct field offsets (e.g. `GAME_WORLD_ADDRESS = 0x006DE4A0`,
  `TICKS_PER_DAY = 256`) we use as a starting point for analysis.

The reference repos are cloned into `/opt/src/ref/` by the bootstrap
script and are read-only — we cite findings and cross-validate against
them, but never copy code.

## License

MIT. See [`LICENSE`](LICENSE). The license covers OpenMare's own code only;
no rights are granted to the original game.
