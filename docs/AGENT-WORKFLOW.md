# Agent workflow — autonomy conventions

How Claude (the model running this RE project) should structure its work.
Read at the start of every new session.

## TL;DR

- **Stay autonomous.** The user expects to be a periodic visual-confirmation
  checkpoint, not a per-step approver. Make choices and report them.
- **Subagents are forbidden by default for RE *work*** (see `PLAN.md` §7).
  Inline work, even if it's long. Carve-outs: (1) pure mechanical batch
  tasks with no judgment surface (rename N symbols, regenerate a table);
  (2) **read-only survey/audit workflows** over a wide surface — fan out
  Explore agents to *gather* (band maps, milestone scouts, broad greps),
  then **the orchestrator synthesizes** the findings personally. The agents
  read and report; they never write code or commit understanding. See
  §"Wide audits — use a survey workflow".
- **Everything runs inside `nix develop`.** `python3`, `frida`, `ghidra-*`,
  `i686-w64-mingw32-gcc` are all flake-provided; outside the dev shell
  they will not be on PATH.

## Start of every session — orient in 60 seconds

1. Read `docs/STATUS.md` (derived headline: % ported, current phase + blocker).
2. Read the latest 1–2 entries in `docs/PROGRESS.md` for the live thread and
   the "Next session — likely picks" list.
3. Glance at `docs/ROADMAP.md` (next milestones + subsystem map) and
   `docs/port-frontier.md` (mechanically-derived next chips).
4. Open the relevant `docs/findings/<subsystem>.md` for whatever you're about
   to touch (`findings/INDEX.md` is the map).

Then work. The derived docs (`STATUS.md`, `port-ledger.*`, `port-frontier.md`)
regenerate from `tools/gen_port_ledger.py` + `tools/gen_frontier.py` and are
auto-staged by the pre-commit hook — never hand-edit them.

## Stop-and-report points

The orchestrator should pause when:

- A planning decision is needed (license, scope, format choice).
- A risky action is about to happen (git commit, force-push, anything
  destructive to `vendor/`).
- A subsystem milestone is complete and the next milestone is a fresh
  scope worth talking about.
- The harness asks for visual confirmation (a side-by-side image is
  generated; relay the path to the user).

These are *natural* stop points — the user doesn't have to interrupt;
the orchestrator pauses on its own and reports.

### Suggest `/clear` at natural milestones

The PROGRESS log + findings docs are the durable memory of this project;
the conversation context is a working set that gets *bloated* by every
file read of large Ghidra dumps (`docs/decompiled/all.c` alone is 10 MB).
**At every natural stop-and-report point, suggest the user run `/clear`**
if the just-finished milestone was a clean unit and the next milestone
is a fresh scope.

**Before suggesting `/clear`, update the plan for the next session** — add
(or refresh) the "Next session — likely picks" list in the latest
`PROGRESS.md` entry, and update `ROADMAP.md` if a milestone's status moved.
The next session boots cold from exactly those two places plus `STATUS.md`,
so the `/clear` is only safe once they point at the next move. *This is a
standing instruction: every session ends by updating the plan, then
suggesting a `/clear`.*

The right phrasing is short:

> Good stop point — this milestone is committed and documented in
> PROGRESS.md / `docs/findings/<file>.md`, and the next picks are written
> down. Consider `/clear` before starting the next subsystem so the context
> doesn't carry the Ghidra reads we just did.

Why this works for OpenMare specifically:

- Every session's findings land in `docs/findings/*.md` and a dated
  PROGRESS entry, so the *next* session can pick up from cold by
  reading the latest PROGRESS entries and the relevant findings doc.
- Ghidra reads dominate context (one function dump is 5–50 KB, one
  cross-reference grep can pull in 100s of KB). Without `/clear`
  between subsystems, a 5-hour session can balloon to 200+ K tokens
  of low-value scrollback.
- The `ScheduleWakeup` / `/loop` machinery never carries context
  across sessions anyway, so there's no harm in clearing.

Skip the `/clear` suggestion when:

- The current task is mid-flight (a hook is half-implemented, a test
  is failing, a finding is partial).
- The next planned step depends specifically on a fact just learned
  this session that hasn't yet been committed to a doc.

## Commits

**Commit in logical units as you go**, don't let the working tree pile up.
A good unit is "one subsystem ported", "one extractor + its format spec",
"one harness fix + the test that proves it", "one finding documented with
its supporting Ghidra reads". When in doubt, commit at every natural
stop-and-report point.

Conventions:

- Use the user's global git identity (`headpats`). Never
  `git config --local user.email` something else.
- **Every commit Claude makes must include a co-author trailer**:

      Co-Authored-By: Claude Opus 4.8 (1M context) <noreply@anthropic.com>

  Use a HEREDOC to pass the message so the trailer lands on its own line.
  This is now **enforced** by the `commit-msg` git hook
  (`tools/git-hooks/commit-msg`, wired via `core.hooksPath` in
  `tools/setup.sh`): it appends the trailer if missing and rewrites any
  stale `Opus 4.<N>` line to the current model. The model version lives in
  exactly one place — that hook. The `pre-commit` hook also regenerates the
  derived port ledger + frontier and runs the host test suite on C changes;
  don't `--no-verify` past a red suite without saying why.
- Commit only what was asked. Never `git add -A` and sweep in stray files
  (we do this every session; stay disciplined).
- Never `git push` unless the user explicitly asks.
- Never amend (`--amend`) or rebase (`-i`) without explicit request — a
  new commit is almost always safer.
- Never bypass hooks (`--no-verify`) without explicit request — fix the
  underlying issue.

## Wide audits — use a survey workflow, get maximum mileage

When the question spans a wide surface — "what subsystems live where", "what's
the next ring of port targets", "map every caller of X across the binary" — a
single inline pass is slow and bloats context with Ghidra reads. **Use a
`Workflow`** (the orchestration tool): fan out **read-only `Explore` agents**,
each owning a coherent slice (an address band, a forward-path milestone, one
search angle), each returning a *structured card* (use a schema). Then **you,
the orchestrator, synthesize** the cards into the durable doc
(`ROADMAP.md`, a findings doc, the frontier band table). The agents gather;
the understanding-that-gets-committed is yours. This is the sanctioned
exception to the no-subagents rule (see `PLAN.md` §7 and the TL;DR).

`tools/gen_port_ledger.py` derives `STATUS.md` + `port-ledger.*` from
`functions.csv` + `FUN_` refs in `src/`; `tools/gen_frontier.py` derives
`port-frontier.md` (next chips) from the call graph. Run them (the pre-commit
hook does too) before and after an audit so the map reflects reality.

**Get maximum mileage from every analysis.** RE is expensive and the binary
doesn't change — so anything you learn while chasing one question should be
written down *once* where the next session finds it, never re-derived:

- A subsystem you identified in passing → a row in `ROADMAP.md`'s subsystem
  map and/or a band label in `gen_frontier.py`'s `BANDS`.
- A class layout / vtable / global you decoded → the relevant
  `findings/<subsystem>.md`, by VA.
- A weird engine behavior → `findings/engine-quirks.md` (see below).
- A function you confirmed is a no-op / thunk / dead path → say so in the
  finding so nobody ports it twice.

The test: *"if I `/clear` now, will the next session have to re-read the same
Ghidra functions to recover this?"* If yes, it isn't written down yet.

## Note engine quirks as you find them

When porting a function or chasing a bug, you will routinely stumble on
small things the original engine does that are weird, charming, or
inexplicable — non-standard hash variants, hand-rolled obfuscation,
hard-coded retry loops, deliberate-looking buffer over-allocations,
load-bearing-by-accident behavior, etc.

**Append a short entry to `docs/findings/engine-quirks.md`** before moving
on. Even one paragraph. Even if you're not sure it's interesting — it
almost certainly is once you write it down.

Why this lives here, not in code comments: each quirk is a one-paragraph
story about *why* the engine does the weird thing, and that story rots
quickly if scattered across `// note:` comments next to faithful ports.
Collecting them in one file gives the user a fun read, signposts future
debugging ("oh right, this is the function with the subtract-instead-
of-XOR hash"), and lets you cite a single anchor in commit messages
instead of restating the quirk every time it's relevant.

Format: numbered entry, 1–3 short paragraphs, optional code snippet, and
a `> 📍` pointer to the source location (Ghidra address, our port file,
or the relevant `docs/findings/*.md` section).

## Findings docs

Per-subsystem findings live in `docs/findings/<subsystem>.md`. Each doc
captures the **why** behind our implementation choices: which Ghidra
addresses cover which behavior, what the calling convention is, which
struct field is what offset, where retail's quirks influence our port.

Don't worry about being polished — a findings doc that drifts from the
code as we port is *less* useful than no doc; bias toward keeping these
fresh, even at the cost of being terse.

## How to use the Frida harness

`tools/frida_capture.py` is the canonical entry point. It accepts:

- `--hide-window` — almost always on; only off when the user wants to
  watch the screen.
- `--turbo` — almost always on; off only if you need wall-clock-accurate
  audio (we have `silent_audio` for everything else).
- `--silent-audio` — on by default; off if you're debugging audio.
- `--force-resolution WxH` — pin if you're side-by-side-diffing.
- `--input-trace <file>` — sparse JSONL.
- `--capture-frames i,j,k` + `--max-frames N` — pin which engine frames
  to capture and how long to run.
- `--capture-at-anchor NAME[+k]` — grab a BMP at the frame the named
  anchor (`MAIN_MENU`/`SUBSCREEN`/`INGAME`) is *entered*, +k frames; written
  `frames/anchor_<NAME[+k]>.bmp`. Robust to the frame-count non-determinism
  `--capture-frames` suffers (it pins an absolute index); the right way to
  capture a screen whose arrival frame drifts run-to-run. Repeatable.
  **Dense-window stride caveat (pm46):** under turbo each grab stalls the
  engine ~1 frame, so back-to-back anchor captures land at engine stride
  ~2: label `+k` = engine frame `anchor+2k` (check `[shot] seq … requested=
  R actual=A` in agent.log for the real mapping). Engine-frame-cadence
  claims derived from dense windows must use the *actual* frames. Related:
  the in-game virtual clock advances ~8.5 ms per engine frame under
  `--turbo` (timeGetTime +17 per *call*, read every other frame), so one
  captured label ≈ 17 virtual ms — which is why the port's 17 ms-per-
  rendered-frame tick matches session timelines 1:1.

When you add a new hook to `tools/frida/openmare-agent.js`, expose it via
the `init({...})` RPC and add a matching CLI flag to `frida_capture.py`.
Keep the surface symmetric.

## Reading the decompiled output

`tools/ghidra-headless.sh` emits:

- `docs/decompiled/all.c` — flat file with every function.
- `docs/decompiled/by-address/<addr>.c` — one file per function by entry.
- `docs/decompiled/by-name/<name>.c` — same, by Ghidra-resolved name.
- `docs/decompiled/functions.csv` — index (name, addr, size, thunk, cc).

When citing Ghidra functions in findings docs, use the
`docs/decompiled/by-address/<addr>.c` form — names rename over time but
addresses are stable until we re-import.

For fast iteration: edit a function's name in Ghidra GUI on the same
project, then re-run `ghidra-headless.sh` with the project already
present (it skips reanalysis and just regenerates the C tree, ~seconds).

### When Ghidra's decompile isn't enough — drop to r2

Ghidra's decompiler hides things that matter for the RE work:

- The actual instruction at a call site (`call rel32` vs `call [imm32]`
  vs `jmp [imm32]` tail-call) — Ghidra prints all of them as
  `FUN_xxxxxxxx(args)`, but the byte form changes whether a Frida
  inline-hook on the target will fire.
- Byte-level surroundings of a thunk (NOP padding? next function
  adjacent? code XREFs landing mid-function?) — relevant when a Frida
  hook is rejected with "short prologue" or "unable to intercept".
- Whether two-byte prefixes (`66 ...`, `f2 ...`) or compiler-inserted
  jump-table tables sit between basic blocks.

For these, drop to **radare2** (already in the dev shell). The
canonical one-shot recipe — borrowed from sibling RE projects:

    nix develop --command r2 -q -c 'af @ 0xADDR; pdf @ 0xADDR' \
        vendor/original/Patrician3.exe 2>&1

- `-q` suppresses r2's banner.
- `af @ ADDR` analyses **only** that function (~2-3 s on this binary).
  Do **NOT** use `-A` / `-AA` (whole-binary auto-analysis takes 2+ min
  on `Patrician3.exe` and is almost never what you want).
- `pdf @ ADDR` prints the function's full disassembly with bytes +
  XREFs in the gutter.
- If `pdf` complains "Linear size differs too much from the bbsum,
  please use pdr instead", swap `pdf` for `pdr` — branchy functions
  with computed jumps need recursive disasm instead of linear.

Other useful per-call commands:

- `pd N @ 0xADDR` — print N instructions (no function analysis needed).
  Cheap and reliable for "what bytes are at this address?".
- `px N @ 0xADDR` — raw hex bytes, N bytes.
- `axt @ 0xADDR` — list XREFs *to* this address ("who calls this?").
- `axf @ 0xADDR` — list XREFs *from* this address ("what does this
  reach?").
- `s ADDR; pdb` — disassemble the basic block containing ADDR.

Chain multiple per-function commands with `;` inside one `-c`. Always
pipe through the dev shell:

    nix develop -c r2 -q -c '
      af @ 0x4b8ff0; pdf @ 0x4b8ff0
      pd 4 @ 0x4bb550
      px 32 @ 0x4bb550
      axt @ 0x4bb200
    ' vendor/original/Patrician3.exe 2>&1 | head -200

The output is ANSI-coloured; pipe through `| sed 's/\x1b\[[0-9;]*m//g'`
if you need plain text for paste-into-doc.

When to reach for r2 vs Ghidra:

- **Ghidra first** — high-level structure, function boundaries,
  variable typing, control flow.  90 % of the time this is enough.
- **r2 when** — verifying a specific byte sequence; investigating
  why a Frida hook didn't fire; checking for inline asm that the
  decompiler swallowed; resolving relative addresses
  (Ghidra shows `FUN_004bb550`, r2 shows `e8 be 24 00 00` so you
  know it's a 5-byte relative call AND the math
  `0x4b908d + 5 + 0x000024be = 0x4bb550` checks out).

## Build outputs (placeholder — once src/ is populated)

`make -C src` will produce **two** PE binaries from the same `.o` set:

- `build/openmare.exe` — GUI subsystem (`-mwindows`). The shippable
  binary. No console pops up on launch; `fprintf` to stdout/stderr is
  silently dropped (Windows GUI subsystem doesn't wire stdio).
- `build/openmare-debug.exe` — console subsystem. Same code, different
  PE header. Windows hooks stdin/stdout/stderr to the launching shell's
  TTY, so any `fprintf` line surfaces in real time.

**Prefer the debug binary for interactive runs** when you want to read log
lines. The shippable binary is fine for the harness since it pipes stdio
explicitly via `Popen`.

## Persistent analysis tooling

Inline one-off Python (PE-string lookups, VA → file-offset conversions,
fixed-table dumps from the exe) lives at `tools/analyze/`. Grow it
instead of pasting throwaway scripts; one-purpose-per-file is fine.

## Always run inside `nix develop`

If you find yourself typing `python3 …` and getting `command not found` or
the wrong version, you forgot to enter the dev shell. Wrap with:

    nix develop --command python3 tools/whatever.py …

…or prefix the whole session: `nix develop` once, then run tools normally.
This is the #1 most common failure across sibling RE projects — call it
out aggressively in your own notes.
