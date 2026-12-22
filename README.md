# OpenMare

An open-source reimplementation of **Patrician III: Rise of the Hanse**
(Ascaron, 2003).

This is an **educational reverse-engineering and game-preservation project**.
The goal is a standalone program that plays the game exactly like the original,
for anyone who owns a copy, with none of the original's code running.

**Not distributed:** no game assets, no decompiled code, no copyrighted content
of any kind. You supply your own copy of the game (the GOG release is the
reference).

> *Mare* is Latin for "sea". Fitting for a Hanseatic trading sim.

## Status (December 2026)

**There is nothing to play yet.** The engine exists as C and is being checked,
function by function, against the original. The standalone program comes after
that.

- **Translated:** 7,101 functions of the game's engine compile as C and link.
  26 more are held back because the decompiler misread them.
- **Checked so far:** in 12 recorded games, 2,595 of these functions were run
  side by side with the original on identical state, 137,306 times in all.
  2,453 matched every time; 142 differed at least once and are being fixed.
- **Checked a second way:** 6,469 functions gave the same results as the original's
  machine code on made-up inputs in an emulator.
- **Not checked yet:** everything those recordings don't reach, and the whole
  engine running on its own. The game does boot with 742 of the checked functions
  running instead of the original's; a new game runs too, but ends
  up in a different state.
- **The renderer DLL:** with all 1,249 of its translated functions running instead
  of the original's, two recorded games look identical, pixel for pixel. 32 more
  functions and a block of hand-written assembler are still the original's.
- **Also translated, not run yet:** the archive, image and video DLLs, and the C
  runtime inside the exe.

[`docs/STATUS.md`](docs/STATUS.md) has the current numbers,
[`docs/plans/mass-port.md`](docs/plans/mass-port.md) the plan.

## How it works

1. **From binary to C.** IDA's decompiler gives a syntax tree for every function
   of *your* `Patrician3.exe`. [`tools/port/emit.py`](tools/port/emit.py) turns
   the trees into C that keeps the original's types, calling conventions and
   floating-point rounding.
2. **From C to readable C.** [`kb/`](kb/README.md) is the project's knowledge
   base: names, structures, comments and module boundaries, all written for this
   project. The generator applies them, so documenting the engine means editing
   `kb/` and regenerating.
3. **Proof against the original.** [`tools/rhost`](tools/rhost/README.md) runs
   the original game inside a test program, hidden and fully repeatable. Each C
   function can run beside the original (the memory and results of both are compared) or
   instead of it (the whole game must end in the same state).
4. **Playing for coverage.** 94 recorded games reach functions that hold about
   83% of the engine's code. AI agents play the game through a small command-line
   driver ([`tools/drive`](tools/drive/README.md)) to reach the rest; the
   [coverage matrix](docs/game/coverage-matrix.md) lists what has never been
   tried.

The generated C is not in this repository; the tools produce it from your own
copy of the game.

## Building

You need the GOG release of the game, IDA Pro with the x86 decompiler for the
export step, and [Nix](https://nixos.org) or your own `python3` and
`i686-w64-mingw32-gcc`. The commands are in
[`docs/plans/mass-port.md`](docs/plans/mass-port.md#commands).

`src/` also holds an earlier, hand-written port of parts of the game (title
screen, menus, economy). It still builds with
`nix develop --command make -C src`, and is being replaced by the generated
engine.

## Layout

```
kb/           knowledge base: names, types, modules, comments
src/p3/       the generated engine (not in git) and its small runtime header
src/          the earlier hand-written port
tools/ida/    export from IDA          tools/port/   trees to C, checks
tools/rhost/  the original in a test   tools/drive/  playing the game by command
tests/        recorded games and unit tests
docs/         findings about the engine, file formats, game guide, plans
```

Good places to start reading: [the findings index](docs/findings/INDEX.md), the
[engine quirks](docs/findings/engine-quirks.md) and the
[game guide](docs/reference/game-guide.md).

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

We cite and cross-check their findings, and never copy code.

## License

MIT. See [`LICENSE`](LICENSE). The license covers OpenMare's own code only;
no rights are granted to the original game.
