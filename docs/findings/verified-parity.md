# Human-verified parity ledger

> Elements a **human has eyeballed and confirmed correct**. This is a
> *don't-touch-on-suspicion* list: if a later session suspects one of these is
> inaccurate, **re-confirm with the user before changing it** — the default
> assumption is the code/capture is right and the suspicion is wrong. Distinct
> from the automated bit-exact gates in the scenario harness (those catch
> *regressions*; this records *positive human sign-off*).
>
> Each row records the exact **scope** it was verified at (which screen/frame),
> because parity confirmed on one frame is **not** a claim about every frame or
> state. Widen a row's scope only when a human re-confirms at the new scope.

## How to read "comparison kind"

- **port↔retail** — the port's render was compared against retail and matches
  (the real parity claim; only possible where the port renders that screen).
- **ground-truth fidelity** — the port doesn't render this yet, so what's
  confirmed is that the **retail capture** the harness produces is a faithful,
  complete render of the real game (no capture artifact / missing layer). This
  makes the golden trustworthy as the eventual port target.

## Ledger

| element | scope | comparison kind | verified by | date | notes |
|---------|-------|-----------------|-------------|------|-------|
| Terrain (incl. trees) | first in-game frame (anchor `INGAME`, new-game starting city) | ground-truth fidelity | user (francesco149) | 2026-06-02 | Renders faithfully. **Caveat:** tree *canopy detail* drifts run-to-run (a determinism artifact, `findings/determinism.md` §4) — that is NOT a fidelity bug; the trees themselves are confirmed correct. Don't conflate "trees not 1:1" with the open determinism item. |
| Houses | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | |
| Ships | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | |
| Character sprites (city NPCs) | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | |
| UI / HUD (all of it) | first in-game frame (`INGAME`) | ground-truth fidelity | user | 2026-06-02 | "All of the UI" confirmed correct on this frame. |

## Not yet in this ledger (but worth confirming)

- **Title / main menu** — automated diff says port↔retail is 99.77% identical
  (BG bit-identical; the only delta is the 2 cursor sprites, the port rendering
  the cursor blown out — `findings/main-menu.md`, the 16-bpp secondary-cursor
  item). The user confirmed the *retail* title on the feed (`tas-framework.md`
  §"Validated end-to-end"), but the *port↔retail* match hasn't had an explicit
  "1:1" human sign-off recorded here — add a row when it does.

> When you get a fresh human confirmation, add a row with its exact scope.
> Keep scopes narrow and honest; an over-broad row is worse than no row.
