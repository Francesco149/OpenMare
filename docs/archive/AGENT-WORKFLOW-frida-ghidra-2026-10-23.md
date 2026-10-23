# AGENT-WORKFLOW.md — Frida harness + Ghidra/r2 reading (archived 2026-10-23)

Moved out of `docs/AGENT-WORKFLOW.md` by the rhost/IDA methodology reset
(`docs/audits/2026-10-23-rhost-methodology.md`). Kept verbatim for the legacy
Frida drive and the Ghidra tree; new work reads the IDA export and verifies in rhost.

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
