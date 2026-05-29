# OpenMare — porting roadmap (next milestones + subsystem map)

> Hand-maintained. The mechanical "what's reachable from ported code" frontier
> lives in [`port-frontier.md`](port-frontier.md) (derived from the call graph);
> this file adds the *semantic* layer the call graph can't give: the
> user-facing milestone order, and a map of which subsystem lives where in
> `Patrician3.exe`. Update by hand as milestones land.
>
> The subsystem map below is **seeded by the `openmare-subsystem-survey`
> workflow** (read-only Explore agents over the engine-proper address bands +
> the forward port path). Re-run that survey, or `gen_frontier.py`, to refresh.

## Milestone order (user-facing, from PLAN §5)

The port advances along the path a player walks, because each milestone is a
visually-verifiable checkpoint against retail (the harness diffs frames).

| # | milestone | state | notes |
|---|-----------|-------|-------|
| 0 | Title screen renders | ✅ done | 3 C2DAnimation draws (BG + cursor + text-cursor); see `findings/sgl-renderer.md`, PROGRESS 2026-05-25/26 |
| 0b | True 800×600 windowed mode | 🔲 blocked | `sgl_InitScreen` hijacks to 1920×1080 WS_POPUP; needs the `initscreen_window_probe` run against the drop-in (user-present visual session) |
| 1 | Title → main menu → settings → exit | 🔲 next | the menu-button hit-test + CScreenList scene switch (CMainFrame+0x214) |
| 2 | Campaign init: load a save, render the scrollmap | 🔲 | save loader + game-world populate + map render |
| 3 | Game-world tick (`TICKS_PER_DAY=256` sim clock) | 🔲 | per-tick dispatcher around GAME_WORLD @ 0x006DE4A0 |
| 4 | Town interior screens (tavern, shipyard, …) | 🔲 | |
| 5 | Ship handling + trade routes | 🔲 | `.rou` format documented in p3modding |
| 6 | Sea battles | 🔲 | sea-battle math documented in p3modding |
| 7 | Multiplayer synchronization | 🔲 | operation-sync model documented in p3modding |

## Subsystem map — `Patrician3.exe` (engine-proper, below 0x630000)

> **Populated by the subsystem-survey workflow.** Until that synthesis lands,
> the authoritative per-band hints live in `tools/gen_frontier.py`'s `BANDS`
> table and the existing `findings/` docs. This section will hold: band →
> subsystem(s) → representative VAs → which `findings/` doc covers it.

_(pending survey synthesis — see PROGRESS for the audit dispatch)_

## Next-chip triage

> Seeded from `port-frontier.md` (mechanical) + the milestone scouts (semantic).
> **difficulty:** `mechanical` = verbatim leaf port · `moderate` = maps a struct
> or several globals · `hard` = jump table / float math / unknown layout.

_(pending survey synthesis)_

## Per-milestone port-readiness cards

> Each card: best entry VA to port from, key functions, load-bearing globals,
> cross-subsystem dependencies, difficulty, gotchas, quirks. Seeded by the
> milestone scouts.

_(pending survey synthesis)_
