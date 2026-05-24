# C++ class recovery workflow

OpenMare targets two binaries with significant C++ content:

1. **`Patrician3.exe`** — MSVC 6 + MFC42 (statically linked); Ascaron's
   engine code on top.  C++ is mostly the MFC layer; engine logic is
   largely C-style.
2. **`ddraw_Dll.dll`** — Ascaron's in-house SGL renderer.  Heavy use of
   C++ classes with vtable dispatch (Screen, Clipper, Backbuffer; see
   `docs/findings/ddraw-dll.md` §"Object hierarchy").

Both share an awkward starting position for Ghidra's standard C++
recovery tools:

- **MFC has full RTTI**.  Ghidra's auto-analyzer picks up 46 class
  namespaces from `ddraw_Dll.dll` (CObject, CWnd, CFile, CGdiObject, …)
  — verified via `tools/ghidra-scripts/DumpClasses.java`.  These are
  recovered for free.
- **Ascaron's own classes have NO RTTI**.  Verified: the only `.?AV…` /
  `.?AU…` mangled type-name strings in `ddraw_Dll.dll` are MFC + stdlib
  (the 44 of them are all `C*` MFC classes or `type_info` / `AFX_*`).
  Ascaron compiled with `/GR-` — same as the OpenSummoners (sotes.exe)
  case.

This pattern (RTTI-rich MFC, RTTI-free game classes) is what the
sibling OpenSummoners project already has a working workflow for.  This
doc is the OpenMare adaptation.

## What we evaluated and rejected

- **Astrelsky's Ghidra-Cpp-Class-Analyzer** — archived October 2023,
  last release supports Ghidra 10.2.x only.  Won't load on our Ghidra
  12.0.4.  Also: its primary recovery signal IS RTTI, which we don't
  have for the engine classes.

## What's already installed

### CERT Kaiju (shared user-level install)

The OpenSummoners sibling installed CERT Kaiju (Pharos successor) at:

```
~/.config/ghidra/ghidra_12.0.4_NIX/Extensions/kaiju/
```

This is a per-Ghidra-version path, not a per-project one, so any Ghidra
project on this host sees it.  No OpenMare-side install step needed.
Verify: `ls ~/.config/ghidra/ghidra_12.0.4_NIX/Extensions/kaiju/` should
return a populated directory.

Activation (one-time per user): open Ghidra GUI → File → Configure →
Miscellaneous → tick "CERT Kaiju", restart Ghidra.  If it was already
enabled for OpenSummoners, it's already enabled here too.

Kaiju features useful to us:

| Feature                          | Useful? | Why                                  |
|----------------------------------|---------|--------------------------------------|
| OOAnalyzer JSON importer         | Maybe   | Needs Pharos (Docker; deferred)      |
| Function fingerprint matching    | Maybe   | If we find an open-source share with related C++ classes (P2 / Port Royale engines?) |
| Disasm improvements / patching   | No      | Out of scope                         |
| Bookmarking / note tools         | Mild    | Nice-to-have                         |

### Pharos (deferred)

CMU SEI's Pharos (the OOAnalyzer engine) ships as a Docker image.  This
WSL2 host **doesn't have Docker installed** (verified 2026-05-24).
Pharos installation is deferred until we hit a vtable dispatch we can't
tag manually.

## The manual workflow

For each `__thiscall` function we identify (typical pattern: a function
that reads from `in_ECX` / "ECX-from-DAT" — visible in r2's disasm and
in Ghidra's decomp as `int *in_ECX` artifacts):

1. **Define the `this` struct in Ghidra**.  Window → Data Type Manager
   → right-click the program folder → "New" → Structure.  Match the C
   struct we've reverse-engineered field-by-field (offsets matter).
   For ported structs: keep an `src/sgl_impl/<thing>.h` that's the
   source of truth, and `File → Parse C Source` on it to bring the
   struct into the Data Type Manager.
2. **Open the function in the Listing view**, right-click signature →
   "Edit Function Signature".
3. Change **Calling Convention** to `__thiscall`.
4. Edit the prototype: explicit args only (no `this`, no `__thiscall`
   keyword — Ghidra adds both automatically once the function lives in
   the class namespace).
5. Re-decompile the function and its callers.  ECX setups should now
   appear as `this->field` accesses; call sites that load slot pointers
   into ECX should show the slot pointer as the first arg.

For many functions at once, **drop them into the
`TagThiscallFunctions.java` table and run the headless wrapper** — see
"Automated tagging" below.

## When we actually hit a vtable

`ddraw_Dll.dll` is heavily vtable-driven — `sgl_FillSolidRect`,
`sgl_ClearBuffer`, `sgl_Blt_RC`, and dozens of others all dispatch
through `*DAT_0506e984` (the "active dest renderer" global).  We have
not yet recovered the vtable shape.

Order of operations when we do:

1. **Identify the vtable** — search for `mov [esi/edi/this], offset
   DAT_XXX` followed by indirect calls of the form `call [eax + N]` in
   the same basic block, or look at the `PTR_FUN_*` pointers Ghidra
   already labels (120 of them in `docs/decompiled-sgl/all.c`).
2. **Define a function-pointer struct** for the vtable in Ghidra (one
   entry per slot, named by what the dispatch site does — we know
   slot 0x18 = `Blt`, 0x19 = `Blt_RC`, 0x24 = `FillSolidRect`, 0x25 =
   `ClearBuffer` from the existing decomp).
3. **Stamp the vtable Data Type** at the relevant `DAT_XXX`.
4. **Add a `vftable *` field at offset 0 of the class struct** so
   `this->vftable->method()` resolves cleanly.
5. **If we're swamped**: install Pharos + run OOAnalyzer to JSON,
   import via Kaiju's OOAnalyzer JSON importer.  (Requires Docker.)

## Headless struct definition — `ParseCSource.java`

The OpenSummoners workflow assumes `File → Parse C Source` happens in
the GUI before tagging.  We can't iterate autonomously that way, so
OpenMare ships `tools/ghidra-scripts/ParseCSource.java` — a headless
equivalent that parses a list of `.h` files into the program's DTM.

Usage (chained with TagThiscallFunctions in one analyzeHeadless run):

```bash
nix develop -c ghidra-analyzeHeadless ghidra/projects openmare-sgl \
    -process ddraw_Dll.dll -noanalysis \
    -scriptPath tools/ghidra-scripts \
    -postScript ParseCSource.java src/sgl_impl/screen.h \
    -postScript TagThiscallFunctions.java
```

### Header authoring rules

Ghidra's `CParser` is grammar-only.  No preprocessor.  Headers fed
to `ParseCSource.java` must follow these rules:

1. **No `#` directives.**  Strip `#include`, `#define`, `#pragma`,
   `#ifndef/#define/#endif` guards.  `ParseCSource.java` strips
   line-leading `#` lines before parsing so commented-out copies are
   tolerated, but the bytes still need to be `#`-free in spirit.
2. **No `<stdint.h>` / `<windows.h>`.**  CParser doesn't follow
   includes.  Use plain C types: `void *`, `int`, `unsigned char`,
   `unsigned int`, `long`.  Or use Ghidra's built-in `dword` /
   `undefined4` / etc.
3. **Array sizes must be literal integers.**  CParser does NOT fold
   arithmetic — `unsigned char pad[0x4c - 0x08]` silently becomes a
   1-byte struct (verified empirically: size goes from expected 0x7c
   to 1, no warning).  Precompute the size in a comment annotation
   and use the literal.  Example pattern:

       unsigned char pad_08_4c[68];  /* +0x08..+0x4b (0x4c-0x08=0x44=68) */

4. **No need for `#pragma pack`** if every field is naturally aligned
   to its size and you precompute padding correctly.  All four-byte-
   aligned fields with byte-array padding to fill gaps gives the same
   layout MSVC would produce.

### Verifying a parse

`tools/ghidra-scripts/DumpDataTypes.java` lists DTM types; pass an
optional substring to filter.  The struct size returned by Ghidra is
the ground truth — if it doesn't match what you expect, the parse hit
one of the rules above silently.

```bash
nix develop -c ghidra-analyzeHeadless ghidra/projects openmare-sgl \
    -process ddraw_Dll.dll -noanalysis \
    -scriptPath tools/ghidra-scripts \
    -postScript DumpDataTypes.java sgl_screen
# → /sgl_screen  [size=124]    ← expected 0x7c = 124
```

## Automated tagging — `TagThiscallFunctions.java`

The script in `tools/ghidra-scripts/TagThiscallFunctions.java` takes a
hard-coded table of `(address, class_name, prototype)` rows and applies
all three layers (namespace + convention + signature) to each function.
Idempotent across re-runs.

The table is multi-project: `TAGS_SGL` for `ddraw_Dll.dll`, `TAGS_MAIN`
for `Patrician3.exe`.  The script dispatches based on
`currentProgram.getName()`.  Both arrays are currently empty —
populate them as RE work identifies thiscall constructors / methods.

Usage:

```bash
# Apply tags to SGL DLL + re-export decomp:
nix develop -c ./tools/ghidra-tag-and-export.sh sgl

# Same for Patrician3.exe:
nix develop -c ./tools/ghidra-tag-and-export.sh main
```

The wrapper runs two stages:

```bash
# Stage 1 — tag (a few seconds):
ghidra-analyzeHeadless ghidra/projects openmare-sgl \
    -process ddraw_Dll.dll \
    -noanalysis \
    -scriptPath tools/ghidra-scripts \
    -postScript TagThiscallFunctions.java

# Stage 2 — re-export the C dump (~3 min full re-decompile):
./tools/ghidra-headless-sgl.sh
```

### Batching guidance

- **Accumulate edits to the TAGS table before re-exporting.**  When
  porting a new module (say all the SGL Screen-class methods), tag
  every thiscall in one session, then re-export once.
- **Don't re-export to spot-check a single function** — iterate in the
  Ghidra GUI to see tag effects live, batch several edits, re-export
  only when done.

If we need cheaper iteration later, the obvious enhancement is a
function-address filter on `ExportDecompiledC.java` so we re-export
just N functions instead of all 2086.

## Gotchas

- **Decompiler "Response buffer size exceeded"**.  Once thiscall
  functions are typed, large dispatch sites blow through Ghidra's
  default 50 MB per-function payload cap.  **The export script bumps
  it to 500 MB** (`opts.setMaxPayloadMBytes(500)` in
  `tools/ghidra-scripts/ExportDecompiledC.java`) — but the **GUI uses
  a separate setting**.  To match for interactive work:
  Edit → Tool Options → Decompiler → Analysis → bump "Payload Limit"
  to 500.  This is permanent across the project once set.
- **Settings dir on Nix Ghidra is `~/.config/ghidra/…`**, NOT the
  upstream NSA convention `~/.ghidra/…`.  Extensions dropped in the
  latter are invisible to Ghidra.
- **Project write lock.**  Headless tagging fails if the GUI has the
  project open.  Close Ghidra before running `ghidra-tag-and-export.sh`.
- **Empty TAGS table is fine.**  The script just prints "tag table for
  X is empty — nothing to do" and exits successfully.

## What the user needs to do (one-time)

Items the harness can't automate:

1. **Verify Kaiju enabled** — File → Configure → Miscellaneous → tick
   "CERT Kaiju".  Restart Ghidra.  (If already done for OpenSummoners,
   the setting persists.)
2. **Bump the GUI's decompiler payload limit** — Edit → Tool Options
   → Decompiler → Analysis → "Payload Limit" → 500.  This affects only
   interactive decomp; the headless export already does it itself.

That's it.  Nothing else interactive is needed until a new struct
needs typing, at which point the workflow is:
- Write the struct in an `.h` (typically inside `src/sgl_impl/`).
- File → Parse C Source on it.
- Edit `TagThiscallFunctions.java`'s `TAGS_SGL` array.
- Run `./tools/ghidra-tag-and-export.sh sgl`.

## Provenance / verification log

- 2026-05-24: Confirmed CERT Kaiju installed at
  `~/.config/ghidra/ghidra_12.0.4_NIX/Extensions/kaiju/` (shared with
  OpenSummoners).
- 2026-05-24: Confirmed RTTI present for MFC (46 classes recovered by
  Ghidra auto-analysis); confirmed Ascaron classes have NO RTTI (the
  44 `.?AV*` strings in `ddraw_Dll.dll` are all MFC/stdlib).  Same
  starting position as OpenSummoners.
- 2026-05-24: Confirmed Docker NOT installed; Pharos workflow deferred.
- 2026-05-24: Ported tooling from OpenSummoners — bumped
  `ExportDecompiledC.java`'s payload limit to 500 MB, added
  `TagThiscallFunctions.java`/`.py` with multi-project dispatch,
  `ghidra-tag-and-export.sh` wrapper with `{main|sgl}` target arg.
  Tag wiring smoke-tested against `openmare-sgl` (empty TAGS_SGL →
  "nothing to do" message).
