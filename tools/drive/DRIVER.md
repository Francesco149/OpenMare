# Driver card: producing a verified retail trace of Patrician 3 with `rd`

For a coding agent with a shell (a Claude Code subagent, or `agent.sh`'s API loop). You turn a task — ordered state
predicates, or "reach / exercise X" — into an input movie that a fresh retail process replays to the same state.
Everything runs locally and is free; your turns are the cost, so work in big strides: one `play` / `search` per
sub-goal, not one per click.

`rd` = `/opt/src/OpenMare/rd` (run it from the repo root). Retail runs headless (no window, no GPU) but pictures
are the real frames and cost nothing: `rd look R` writes a PNG you can Read. The game is mouse-driven: you click at
screen positions, so **look first, then click**.

## The loop

1. **Read the task and what it points to** (findings docs, `docs/reference/game-guide.md` for how the game is
   played). Say in state terms what each step means before touching the controls.
2. **Create your run:** `rd new <run> --from <start>` (the task's `start:`). Never write into another run.
3. **Per sub-goal: look, act, read state.** `rd look R` (+ `rd text R` for the strings on screen with their
   positions), then `rd play R "c:X,Y .20"` / `rd click R X Y --game`. `--until EXPR` stops on the tick the
   predicate turns true. For waiting on the simulation (a ship arriving, a day passing), play long with `--until`.
4. **When something does not happen, find out why before repeating it:** `rd look` (zoom: `--zoom X,Y,W,H`),
   `rd text`, `rd eval`, `rd ram R mark` → act → `rd ram R diff`. Never run the same failing thing twice.
5. **Checkpoint before anything you might redo:** `rd ck R save NAME`; `load NAME` returns in a fraction of a second.
   **A load is a step back in time: the movie is cut there and later checkpoints are dropped.** `rd undo` reverts
   the last state-changing command (8 deep).
6. **Finish:** `rd check R TASK.md` prints PASS (if there is a task file), `rd verify R` prints MATCH, and you have
   LOOKED at the moment the trace is about. Then report: run name, frames, each step's frame, state you named
   (address + meaning + how you validated it), game facts you learned (what is where on screen), what the tool lacked.

One command at a time per run (a run is locked while a command works). Give shell calls a timeout above a
search's `--time-limit` (300 s is safe).

## Commands

```
rd new R --from fresh | SCENARIO[@F] | end:SCENARIO | save:SHA | RUN[:CK|@F]   [--force]
rd play R "SPEC" [--until EXPR] [--avoid EXPR] [--watch "EXPR, EXPR"] [--every N] [--rows N]
rd click R X Y [--game] [--right] [--wait N]     rd key R KEY [--wait N]     rd type R "TEXT"
rd status R      rd text R [--age N | --all] [--grep RE]      rd eval R EXPR [EXPR..]
rd look R [--at F] [--zoom X,Y,W,H] [--scale S]   rd strip R --from F --to T [--every N]   # PNG paths → Read them
rd ram R list | read VA [N] | dwords VA [N] | str VA | define NAME --addr HEX --type T [--note ..] [--status] [--event]
          | define NAME --expr "..." | mark | diff [--lo VA --hi VA] [--save NAME] [--minus NAME] [--show N]
rd ck R save NAME | load NAME | list      rd undo R
rd search R --goal EXPR [--avoid EXPR] [--cell "(a, b)"] [--actions SPEC ..] [--score EXPR] [--apply | --apply-best] [--time-limit S]
rd check R TASK.md     rd verify R     rd movie R     rd endsave R     rd stop R     rd ls
```

**Input SPEC** — tokens separated by spaces (shell-quote the whole spec):

| token | meaning |
|---|---|
| `c:X,Y` / `rc:X,Y` | left / right click at window-client (X, Y) of the 1280x1024 desktop: move, press, 1 tick, release, 1 tick |
| `cg:X,Y` / `rcg:X,Y` / `mg:X,Y` | the same at GAME coordinates — what `rd text` prints first, and the PNG's pixels |
| `m:X,Y` | move only (hover: tooltips appear in `rd text`) |
| `ld: lu: rd: ru:X,Y` (+`g`) | a button down / up alone — drags: `ldg:A,B mg:C,D .3 lug:C,D` |
| `k:KEY` | a key press: esc enter space tab back del up down left right pgup pgdn home end f1..f12 a..z 0..9, or a VK number |
| `kd:KEY` / `ku:KEY` | key down / up alone (hold shift: `kd:shift c:.. ku:shift`) |
| `t:"TEXT"` | type text |
| `.N` / `w:N` / `.` | wait N ticks / one tick (a tick = one main-loop iteration ≈ one frame; 50 per game second) |
| `(A B)xN` | repeat a group |

X / Y may be `{EXPR}` — a position read from state at that moment.

**Coordinates.** In game the screen is 1280x1024 and game = client coordinates. In the menus (main menu, game
settings, load screen) the game draws 800x600 and the desktop shows it scaled ×1.6 with 32 px bars: use `cg:` with
the PNG's pixel coordinates and rd converts. `rd look` PNGs are always in game coordinates.

**Expressions** (`--until`, `--avoid`, `--goal`, `eval`, task steps): Python syntax over named state (`rd ram R list`),
`frame`, `rng`, raw reads `u8(va) s8 u16 s16 u32 s32 f32 f64` (nestable: `s32(u32(0x6de4a0 + 0x78) + 36 * 0x650)`),
arithmetic, comparisons, `and or not`, `x in (1, 2)`, `a if c else b`, `min max abs int sqrt sin cos atan2 hypot pow sum`.

## Search: how to think

`rd search` explores on in-process savestates (the Kirby / openrecet method): it keeps one savestate per **cell**,
expands rarely-visited cells with random macro-actions until the **goal** holds. In a mouse UI most steps are a
known click — use search for what is not: finding which screen spot opens something (`--actions "c:200,300 .10"
"c:400,300 .10" …`, goal = the state that changes), timing (a click while something moves), or a stepping stone
("a screen I have not seen": `--cell "(screen_id,)"`). Give the actions it may use; `--avoid` everything that must not
happen; `--score` (higher = closer) + `--apply-best` keeps progress when the goal is not reached in time.
Nothing is kept unless `--apply` / `--apply-best`.

## Finding state

- `rd ram R mark`, do the thing, `rd ram R diff`: every dword that changed (hex, int, float). Drop noise: mark, wait
  (`rd play R ".50"`), `diff --save noise`; then mark, act, `diff --minus noise`.
- Name what you find: `rd ram R define NAME --addr HEX --type s32 --note "..."` (this run's vars.json). Report
  names worth sharing; do not edit `tools/drive/vars.json` yourself.
- The game's own code: `python3 tools/ida/show.py VA [--xrefs|--asm]` (IDA export), findings in
  `docs/findings/INDEX.md`, the port's structs in `src/*.h` (retail offsets in comments).
- Trust state for progress, pictures for "does this look like the thing". Validate a predicate where you know its
  answer before relying on it.

## Patrician 3 facts (this workbench)

- Named state (`rd ram R list`): `date` (GAME_WORLD 0x6de4a0+0: day | month<<8 | year<<16, month 0-based),
  `day month year`, `tick` (256 per game day), `ndays`, `me` (the player's merchant index, 36 in a new game),
  `money` (provisional: confirm with a purchase and report), `towns`, `merchants`, `ticking` (1 once the world
  runs), `speed_mode`, `screen_w/h` (800 menus / 1280 in game), `mouse_x/y`.
- `--from fresh` boots to the intro; the main menu is up after ~500 ticks (`.500`). Main menu (800x600, sprite
  entries — `rd text` shows only the version): Single Game at `cg:330,288`. Game settings: the labels / values are
  text (`rd text`); Start at `cg:687,561` → the new game loads in ~400 ticks into Lübeck, 12 Jul 1345, 30,000 gold.
- In game (1280x1024): the top bar is text — town name (498,3), money (1056,3), date (1250,3). The right column is
  the minimap and two panels; the town view is the big left area. Buildings are clicked in the town view.
- Game time: at the default speed a game day is ~2 minutes of game time (~6,000 ticks). Headless runs ~300 ticks/s
  in game under wine, more on Windows: a day ≈ 20 s wall. Prefer `--until` on the state you wait for over long blind
  waits; look up how to speed the game up (game-guide.md §7) and record what works.
- Saves: an in-game save writes `save\<profile>\NAME.pat/.pst`; `rd endsave R` files the session's disk as a blob
  (`save:SHA`) a new run can start from — keep movies short by chaining saves.
- A retail worker thread (the music fade-out after a load, ~250 ticks) blocks savestates: `rd ck save` / search
  then say "busy" — step on a little.
- Sessions run on the Windows box when it answers, else bunker, else wine here (`RD_HOST=auto`); `rd ls` shows
  where. `rd verify` replays on the session's host.

## What not to do

- Do not read other runs' movies or `tests/scenarios/*/trace.jsonl` for the inputs of your task: the trace must be
  your own. Reading findings docs, the game guide and the decompile is the point.
- Do not kill processes by name; `rd stop R` ends your session. Do not touch other projects' dirs (`C:\orc-*`, …).
- Do not commit; report instead.
