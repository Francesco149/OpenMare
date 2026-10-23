# Agent workflow — autonomy conventions

How Claude (the model running this RE project) should structure its work.
Read at the start of every new session.

## TL;DR

- **Stay autonomous.** The user expects to be a periodic visual-confirmation
  checkpoint, not a per-step approver. Make choices and report them.
- **Methodology (2026-10-23 reset, `docs/audits/2026-10-23-rhost-methodology.md`):**
  read IDA pseudocode (`tools/ida/show.py`), port, then verify against retail
  running *inside our own process* — **rhost** (`tools/rhost/README.md`) — on
  identical state: shadow (`rhost.py verify`) and replace (`rhost.py corpus
  --check --hybrid`). Retail runs on the Windows box, **hidden**: never let an
  autonomous run take over the owner's desktop.
- **Subagents are forbidden by default for RE *work*** (see `docs/PLAN.md` §7).
  Inline work, even if it's long. Carve-outs: (1) pure mechanical batch
  tasks with no judgment surface (rename N symbols, regenerate a table);
  (2) **read-only survey/audit workflows** over a wide surface — fan out
  Explore agents to *gather* (band maps, milestone scouts, broad greps),
  then **the orchestrator synthesizes** the findings personally. The agents
  read and report; they never write code or commit understanding. See
  §"Wide audits — use a survey workflow".
- **Port build, tests and hooks run inside `nix develop`.** maximus also has
  native `python3` / `i686-w64-mingw32-gcc` / `wine`, which the rhost and IDA
  drivers (`tools/rhost/rhost.py`, `tools/ida/ida.py`) use directly; `frida`
  and `ghidra-*` (legacy) exist only in the dev shell.

## Start of every session — orient in 60 seconds

1. Read `docs/FRONT.md` (the active front, ★ next task, human queue; also
   injected into the derived `docs/STATUS.md` with the % ported headline).
2. Read the latest 1–2 entries in `docs/PROGRESS.md` for the live thread and
   the "Next session — likely picks" list.
3. Glance at `docs/ROADMAP.md` (next milestones + subsystem map) and
   `docs/port-frontier.md` (mechanically-derived next chips, from the IDA
   export's call graph).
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
file read of large decompiler dumps (the IDA export's `all_ida.c` alone is 12 MB).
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
> doesn't carry the decompiler reads we just did.

Why this works for OpenMare specifically:

- Every session's findings land in `docs/findings/*.md` and a dated
  PROGRESS entry, so the *next* session can pick up from cold by
  reading the latest PROGRESS entries and the relevant findings doc.
- Decompiler reads dominate context (one function dump is 5–50 KB, one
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
its supporting IDA reads". When in doubt, commit at every natural
stop-and-report point.

Conventions:

- Use the user's global git identity (`headpats`). Never
  `git config --local user.email` something else.
- **Every commit Claude makes must include a co-author trailer**:

      Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

  Use a HEREDOC to pass the message so the trailer lands on its own line.
  This is now **enforced** by the `commit-msg` git hook
  (`tools/git-hooks/commit-msg`, wired via `core.hooksPath` in
  `tools/setup.sh`): it appends the trailer if missing and rewrites any
  stale `Claude Opus …` line to the current model. The model version lives in
  exactly one place — that hook. The `pre-commit` hook also regenerates the
  derived port ledger + frontier and runs the host test suite on C changes;
  don't `--no-verify` past a red suite without saying why.
- Commit only what was asked. Never `git add -A` and sweep in stray files
  (we do this every session; stay disciplined).
- Never `git push` unless the user explicitly asks.
- **Evidence line** for a port commit (the rhost gate, see
  §"Verifying against retail"): `rhost shadow: NAME N calls / K scenarios,
  0 divergences; replace: corpus --check --hybrid PASS` — or the divergence
  and why it stands.
- Never amend (`--amend`) or rebase (`-i`) without explicit request — a
  new commit is almost always safer.
- Never bypass hooks (`--no-verify`) without explicit request — fix the
  underlying issue.

## Wide audits — use a survey workflow, get maximum mileage

When the question spans a wide surface — "what subsystems live where", "what's
the next ring of port targets", "map every caller of X across the binary" — a
single inline pass is slow and bloats context with decompiler reads. **Use a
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

## Reading the binaries — the IDA export

`python3 tools/ida/ida.py export [p3 sgl archiver aim vto gogddraw] [--kb]`
runs IDA Pro 9.4 headless on the Windows box (`C:\om-ida\`, over `ssh win`)
and fetches, per target, into `/mnt/ephemeral/openmare/decompiled-ida/<tgt>/`
(never committed):

- `all_ida.c` — every function's pseudocode; `all_ida.asm` — disassembly;
- `functions_ida.tsv` — VA, size, name, FLIRT `lib` flag, callers, callees
  (the derived ledger/frontier read it); `data_xrefs.tsv`;
- `strings_ida.tsv`, `imports_ida.tsv`, `rtti_ida.tsv`, `vtables_ida.tsv`.

`--kb` first applies `knowledge.<tgt>.json` (`tools/ida/gen_knowledge.py`:
the port's doc-comment provenance → IDA names), so pseudocode reads in the
port's vocabulary. Day to day:

    python3 tools/ida/show.py 0x52e430            # pseudocode (sgl auto for 0x05xxxxxx)
    python3 tools/ida/show.py 0x52e430 --asm      # disassembly
    python3 tools/ida/show.py 0x52e430 --xrefs    # callers / callees
    python3 tools/ida/peek.py -t f32 -n 4 0x6a1234  # typed values straight from the exe

Cite functions by VA (`FUN_0052e430`). IDA keeps the x87 operands Ghidra
dropped; for byte-level questions (call encodings, padding) use `--asm`.

## Verifying against retail — rhost

`tools/rhost/README.md` is the reference; `docs/findings/in-process-retail-host.md`
holds the internals and measurements. In short: retail runs inside `rhost.exe`
on the Windows box (queue runner `om-rhost-runner`, `C:\om-rhost\`), hidden,
with a virtual clock, fixed heap/module/handle placement and scripted input,
so a scenario is a pure function of (save, trace). Port functions are linked
into rhost (`build.sh` `PORT_MODS`) and hooked onto retail's call sites:

- **shadow** — retail runs, the port runs on the same arguments/state, results
  are compared (`rhost.py verify` → `hook-result NAME calls= diverged=`);
- **replace** — the port runs instead of retail (`rhost.py corpus --check
  --hybrid`): end state and the chained hash of every presented frame must
  equal the pure-retail `expected.json`.

When a shadow diverges, the hook prints the first diverging inputs; reproduce
with `rhost.py run SCEN --hook shadow:NAME`, add `--trap VA` / `--watch-write
VA@F` to see retail's registers / writers. Determinism gate after any rhost
change: `rhost.py det SCEN -n 3`.

The Frida harness, the Ghidra tree and the r2 recipes that used to live here
are archived verbatim in `docs/archive/AGENT-WORKFLOW-frida-ghidra-2026-10-23.md`.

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
