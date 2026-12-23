# Driver card: producing a verified retail trace of Patrician 3 with `rd`

For a coding agent with a shell (a Claude Code subagent, or `agent.sh`'s API loop). You turn a task — ordered state
predicates, or "reach / exercise X" — into an input movie that a fresh retail process replays to the same state.
Runs cost no money; your turns are the cost, so work in big strides: one `play` / `search` per
sub-goal, not one per click.

`rd` is `./rd` in the repo root (run it from there). Retail runs headless (no window, no GPU) but pictures
are the real frames and cost nothing: `rd look R` writes a PNG you can Read. The game is mouse-driven: you click at
screen positions, so **look first, then click**.

> **DISK LOW = stop.** If any `rd` / `rhost.py` command prints **`DISK LOW`** (exit code 75: a host — the Windows box,
> bunker or the local machine — is short of disk, and runs refuse to start there), STOP your task at once. Do not retry, do not
> delete files anywhere, do not raise the limit, do not switch hosts (`RD_HOST`) to get around it. Report to the
> orchestrator the line it prints ("DISK LOW on HOST (…): fix disk space before I continue.") and end your turn; you
> are resumed once the orchestrator has fixed it. The same for a refusal naming an **sshd pile-up** on the Windows box.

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
6. **Finish:** `rd check R TASK.md` prints PASS with each step's first frame (if there is a task file), `rd verify R`
   prints MATCH (a session that took savestates differs in its own hash by write-tracking residue: verify then asks
   two clean replays, which must agree), and you have
   LOOKED at the moment the trace is about. Then report: run name, frames, each step's frame, state you named
   (address + meaning + how you validated it), game facts you learned (what is where on screen), what the tool lacked.

Several drivers run at once and share the scratchpad: keep your helper scripts / notes in a folder named after your
run (`<scratchpad>/<run>_drv/`) and pass the run name explicitly — a generic `ff.sh` once got overwritten by another
driver's loop and played inputs into the wrong run.

One command at a time per run (a run is locked while a command works). Give shell calls a timeout above a
search's `--time-limit` (300 s is safe).

## Commands

```
rd new R --from fresh | SCENARIO[@F] | end:SCENARIO | save:SHA | RUN[:CK|@F]   [--force]
rd play R "SPEC" [--until EXPR] [--avoid EXPR] [--watch "EXPR, EXPR"] [--every N] [--rows N]
rd click R X Y [--game] [--right] [--wait N]     rd key R KEY [--wait N]     rd type R "TEXT"
rd status R      rd text R [--age N | --all] [--grep RE]   # default: drawn in the last 2 ticks = on screen now      rd eval R EXPR [EXPR..]
rd look R [--at F] [--zoom X,Y,W,H] [--scale S]   rd strip R --from F --to T [--every N]   # PNG paths → Read them
rd ram R list | read VA [N] | dwords VA [N] | str VA | define NAME --addr HEX --type T [--note ..] [--status] [--event]
          | define NAME --expr "..." | mark | diff [--lo VA --hi VA] [--save NAME] [--minus NAME] [--show N]
rd ck R save NAME | load NAME | list      rd undo R
rd search R --goal EXPR [--avoid EXPR] [--cell "(a, b)"] [--actions SPEC ..] [--score EXPR] [--apply | --apply-best] [--time-limit S]
rd sched R [--type N]                      # the scheduler pool in due order
rd check R TASK.md     rd verify R     rd movie R     rd endsave R     rd file R NAME     rd stop R     rd ls
rd market R [me | prices | best | plan | dist] [--town T ..] [--good G ..] [--to T ..] [--space BBL] [--money M]
rd trade R buy GOOD:N .. | sell GOOD:N|max .. | sell all | plan TOWN       # clicks in the OPEN trade window
rd wait R [--until EXPR] [--date D.M.YYYY] [--max-frames N] [--stop-on-popup | --stop-on-popup-re RE] [--keep-fast]
rd pilot R [--calls N] [--ship ID ..] [--keep GOLD] [--margin F] [--avoid T ..] [--to T ..] [--until-date D.M.YYYY] [--stop-money M]
```

**Trading well: read `tools/drive/PLAYBOOK.md` before any task that needs money.** In short: `rd market R me` (your
ships, cargo, offices, where the cargo sells best), `rd market R plan` (the best cargo + destination from where the ship
lies, priced with retail's own formulas: the quotes equal the trade window's to the gold), `rd trade R plan TOWN` (buys
that cargo in the open window), and **`rd pilot R --calls N`**: the autopilot — each docked own ship sells what pays,
picks the next town by profit per day, buys, sails; F12 until the next ship docks; popups are logged and closed. A
port call costs ~2 s. Measured: one crayer 6.5k → 68k in 11 game days; two ships 15k → ~53k net in 11 days.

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

`rd search` explores on in-process savestates (cell-based exploration): it keeps one savestate per **cell**,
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
  `docs/findings/INDEX.md`, the engine's records in `kb/types.h` and names in `kb/names.tsv`.
- Trust state for progress, pictures for "does this look like the thing". Validate a predicate where you know its
  answer before relying on it.

## Patrician 3 facts (this workbench)

- Named state (`rd ram R list`; addresses in `rd ram` are hex): `date` (GAME_WORLD 0x6de4a0+0: day | month<<8 | year<<16, month 0-based),
  `day month year`, `tick` (256 per game day), `ndays`, `me` (the player's merchant index, 36 in a new game),
  `money` (validated), `my_office`, `office_good0`, `town_base`, `luebeck_good0`, `buy_turnover`, `towns`, `merchants`, `ticking` (1 once the world
  runs), `speed_mode`, `screen_w/h` (800 menus / 1280 in game), `mouse_x/y`.
- `--from fresh` boots to the intro; the main menu is up after ~500 ticks (`.500`). Main menu (800x600, sprite
  entries — `rd text` shows only the version): Single Game at `cg:330,288`. Game settings: the labels / values are
  text (`rd text`); Start at `cg:687,561` → the new game loads in ~400 ticks into Lübeck, 12 Jul 1345, 30,000 gold.
- **Space** in the town view (no ship selected) opens "Trading goods": the town ↔ your Office (Kontor). Layout in
  `docs/findings/ui-map.md`. Goods stock units are 200 per barrel / bale (`office_good0` + 4·good).
- Town view: click a building to open its window (Lübeck's map: `docs/findings/ui-map.md`); **right-click anywhere
  closes** it. `parch_open` / `parch_vt` tell which window is open — use them as step predicates. Move the view by
  clicking the minimap. Save: gear 1245,285 → `cg:368,561` → `rd type` the name → `cg:670,542`.
- `rd text`: side-panel / dialog text is drawn once (cached): `--age 40`. Such strings also appear a second time at
  the coordinates of the off-screen buffer they were drawn into (e.g. "Ratskeller (130,10)") — the screen copy is
  the one inside the visible panel.
- Ships: **Tab** selects the player's ship, **F8** the sea map, **right-click a town** there sends the selected ship;
  names `myship ship ship_town ship_dest ship_status ship_in_dest ship_cargo0`. **Keypad +** (`k:107`) raises the
  game speed (`ms_per_tick` 234 normal → 78 very fast): do it before long waits. Layouts: `docs/findings/ui-map.md`.
- **Long waits: `rd wait R --date D.M.YYYY` / `--until EXPR`** — F12 kept armed (re-pressed after every popup or
  docking ticker that ends it), each popup / message printed with its date and closed (`--stop-on-popup` leaves it
  open; `--stop-on-popup-re RE` stops after a matching one), normal speed at the end. 5 game months ≈ 4k frames, 5 s.
- **Speed for long waits:** keypad + ×4 = very fast (~1,000 frames per game day); **F12** = fast-forward (~26 frames
  per day, `speed_mode` 1) — an event popup (X at 680,724) or a left click ends it, F12 again resumes. Prefer F12 +
  `--until` for anything measured in days.
- **Ship ↔ Office** goods: Tab, Space, then the mode button at 1150,480 (ui-map.md). Max buys are clamped to the money.
- **Automatic routes need a captain** (`ship_captain` != 0xffff); a new game has none and Lübeck's tavern offers none —
  Torun / Cologne / Novgorod do. Route state: `ship_autotrade`, `route_stop`, `route_town` (ui-map.md: the route panel).
- **Money lender** (470,450, east view): a new game's lender often has NO offer on day 1 (`lub_offers` 0) — a few
  ticks of F12 fill one. Open loans: `loan_pool` (vars.json). Layout: ui-map.md.
- **Shipyard** (700,510) is only clickable in the east view (minimap `c:1180,105` first). An order is a ship record at
  once (status 0xe, `myship` = the new ship, `ship2` = the old one); delivered when `ship_hp == ship_hpmax`. Typing
  a name: click the field first; `t:` loses capitals. Crew: `ship_crew` ≥ `ship_crew_min` to sail.
- **Construction menu** (hammer 1165,285): a building's anchor tile is ~40 px BELOW the green tile it is drawn on —
  except Fortification sites (towers): click the green site tile itself (rd-mayor-term).
- **Automatic routes stop themselves** when a round trades nothing (price limits): `ship_autotrade` falls to 0 with
  "trade route: no destination specified".
- Goods of an office / town: `s32(my_office + 4 + 4*G)`, `s32(luebeck + 4 + 4*G)` (`office_good0` is a value).
- **Load** a save: gear → Load game `cg:209,561` (main menu: `cg:290,370`) → the row `cg:450,146 + 20·k` (the list is ALPHABETICAL: k = the save's place in it — row 0 is often AUTO; `rd look` the list first) → Load `cg:670,542`.
- `rd verify` replays on the session's host and waits for a free slot when its pool is full (other agents' sessions).
- After Start (or any load) a retail worker thread lives ~300 ticks: savestates (`ck save`, `ram mark`, search,
  undo) are refused meanwhile. Play `.300` first, and do not chain an action after a failed `mark`.
- In game (1280x1024): the top bar is text — town name (498,3), money (1056,3), date (1250,3). The right column is
  the minimap and two panels; the town view is the big left area. Buildings are clicked in the town view.
- Game time: 256 sim ticks per game day; at "very slow" (the default) that is ~6,000 frames, faster at higher
  speeds. Headless runs ~300 ticks/s in game under wine, ~800 on Windows. Prefer `--until` on the state you wait for.
- `rd ram diff` over the whole heap is noisy (20,000 dwords): narrow with `--lo 5e0000 --hi 800000` (the exe's data)
  or a record's range first.
- Saves: an in-game save writes `save\<profile>\NAME.pat/.pst`; `rd endsave R` files the session's disk as a blob
  (`save:SHA`) a new run can start from — keep movies short by chaining saves.
- A retail worker thread (the music fade-out after a load, ~250 ticks) blocks savestates: `rd ck save` / search
  then say "busy" — step on a little.
- Sessions run on the Windows box when it answers, else bunker, else wine here (`RD_HOST=auto`); `rd ls` shows
  where. `rd verify` replays on the session's host.

- **`rd endsave` files the session's disk: save IN GAME first** (gear → Save, `k:end` + backspaces over the
  pre-filled name), else you get the start save's SHA back.
- **Convoys:** a lead needs crew ≥ 20, a captain, hp ≥ ½ and weapon strength `ship_wstr` ≥ 67 (the crayer's 4 small
  catapults = 36: buy weapons at the smith → Office → Weapons mode onto the ship). Join = select the ship, Create
  convoy (1168,318), "Join convoy X", OK — right-clicking a convoy opens "Move sailors" instead.
- **Improve / Repair** are silently greyed when no ship qualifies (a new game's crayer is already level 2).
- **Route goods:** the limit's sign is the action (`route_lim0`); a stop whose market is empty halts the route.
- F12 can end without a visible popup: check `speed_mode` in long waits. `--until` on a predicate that is already
  true stops after one tick, mid-click (a button left down): make the wait its own `play`.

- **Convoy trade:** select the convoy by clicking its ship sprite in the harbour (the "Ship overview" arrow selects ONE
  ship); Space may need pressing twice. Buys fill members in member-list order (`cv_head` first), not the lead first.
- **Kontor manager:** office tab Total → Employ (391,766); orders in the "Trading Office" tab; he trades once a day at
  `tick % 256 == 8·town + 7`. Names `mgr_*`.
- **Pirates** are owner 0xff + status 0x12 (0x15 = storms). They do not attack a low-rank player on their own (0x515360):
  attack them (park on the path, right-click the pirate; ~18 units starts the battle, convoy status 0x14). A hired pirate
  takes the ship (owner 0xff), pays booty by letter. The 0x6e55d0 battle object lives ~5 ticks only.
- Letters: F7 → Personal (1092,317), Official letters (1045,317: council, tax, Alderman); rows at y 398 + 16·k, x ≈ 1091;
  the top-right banners do not open them. Saving: after the gear, wait ~60 ticks before Save game `cg:368,561`.
- Smuggling: the caught roll is the TICK's (mission script op 36), not rand(): `rd undo` / idle retries repeat it —
  change the arrival tick (a detour). A smuggling trial's court town is the DESTINATION (+9 = +11); bath houses (the
  councillor bribes) exist only in towns with +0x2c8 & 0x40. `parch_vt` names a building: bath 0x678f98, tavern
  0x679a78, arsenal 0x678e68.
- Piracy: the Crew panel's Pirate button (1082,318 → 1150,580; at sea, captained, no ship in sight, not near a town)
  raises ship +0x15c; only then can an AI merchant be attacked. Sailing into a town with the flag up attacks the
  TOWN (crime 13). The battle's crime word = u16 battle +0x1e94 (crime << 10 | the per-mille trial chance), its roll
  seeded from the tick: shift the attack by a tick to re-roll. Crime 15 (jail) needs a successful town plunder.

- **Guild** (820,500, centre view; menu x 1150: Join 411, Auctions 433, Auction hall 455): the fee is ~21k for a small
  merchant (Join greyed below it). Membership `guild_member`; a registered ship is status 0xc until the auction day.
- **Convoy routes:** Auto trade (1250,318) works on a selected convoy (captain on the lead); the route lives on the lead
  (`lead_auto`, `lead_stop`); the convoy trades as one, member-list head first.
- **Manual battle:** "Steer manually" (477,593) in the battle popup; `in_battle` (speed_mode 2) for its duration. Top row
  y 285: Capture 1085 (Ins), Plunder 1130 (Del), Flee 1165 (Home), White flag 1210. The result comes as popups, no letter.
- **Campaign menu:** main menu Tutorial `cg:310,222`, Campaign `cg:310,250`; rows x≈460, y = 169 + 24·k; Start
  `cg:686,534`. In game gear → Quit `cg:209,505` → Yes `cg:303,352` returns to the Campaign list. Load screen: Campaign
  tab `cg:206,521`, rows y = 146 + 20·k (alphabetical). Clear the save-name field first: `k:end (k:back .2)x16`.

- **Battles:** ships fire on their own once given a target (select, right-click the enemy). The deck's Fire button
  (~1228,393; red → grey while reloading) fires a salvo — the tutorial says Space / keypad-0 do the same, rd-battle-won
  measured no effect from Space (untested on a selected ship in range). Capture mode stays on per
  ship until Ins: turn it off before a weak ship meets a second enemy. Pirates: wait on their route, never chase.
- **Long fast-forwards:** event popups end F12 (and each starts a video thread); a year is ~12k frames. Watch `money`:
  missions drain fast (tax bills, theft letters). The plague and elections send NO popup (state only: `lub_plague`,
  `lub_mayor`).
- **Guild auctions** are rare (~1–3 a year Hanse-wide, random towns): don't wait for one in a given town.

- **Tutorials** (parts 2–5): fixed text pages; the strip's arrows (back 982,967 / forward 982,998) move `tut_step`, nothing
  watches the game. Part 5 starts IN a manual battle. Not savable.

- **Town status bits** (town+0x2c8): 0x8 plague, 0x10 siege, 0x200 blockade, 0x400 boycott, 0x800 pirates, 0x1000
  famine, 0x8000 fire, 0x10000 weapons needed, 0x4000000 frozen; the map icons lag (a delayed copy).
- **Contracts / loans / feasts / auctions are scheduler records** (`[0x6dd73c]`, 24 bytes; +6 type: 1 loan, 7 feast,
  10 auction, 17 contract): find them by type, never by a fixed index — **`rd sched R [--type N]`** lists the pool in due
  order (type name, days to due, the 16 payload bytes); don't write your own dump. Popups pause long `--until` waits: loop on
  `--until "... or parch_open == 1"` and close them.

- **The Fire mission's later saves** (from `save:b9fb6f42e1d9` on): money drains ~20k / week (wages, office charge,
  storage, ships) — cut it first in long runs (Office tab Total → dismiss the manager; a business panel's − at 1168,460
  sets production %; demolish = the business, tab 1043,318, Yes 425,576). An office manager's buy orders re-buy what you
  sell in his town the next day. It is won by feeding the poor daily (game-guide.md, rd-fire-win); lost on 23 Oct 1358 otherwise: "continue playing"
  (428,718), then the Game ends table's OK `cg:415,557` — its X quits. Event popups share parch_vt 0x66e7f0: `rd text` before closing.
- `rd new --from save:SHA` boots to the main menu; a campaign save loads from the Campaign tab (`cg:206,521`).
- **Council** (Councillor): Town hall → Town info → Make offer (497,729) proposes a motion (free); the chamber opens on
  the meeting day only, no timer. **Prince** (town gate, menu x 1150): Delivery agreements 501 — supplied only from the
  Office in that town. Names: `home_headtax`, `prince_agr`, `company_value`, `kids`.

- **Selection:** `sel_ship` = the selected ship (0xffff none). **Tab cycles your ships in the TOWN view only** (not on the
  sea map); the selection persists onto the sea map, where a right-click on a town sends THAT ship. **Never right-click
  open sea on the sea map** with a ship selected: it sails there.
- **Sea map geometry** (ui-map.md): a left click on the minimap scrolls the sea map — but ON a town's minimap dot it
  enters that town's view; left-click a town's dot on the sea map = its town view; right-click it = send / trade.
- **F12 is a toggle:** `k:f12` while fast-forward is already on turns it OFF (forgetting this costs thousands of slow frames):
  read `speed_mode` first. An in-game save name takes at most **12 characters**.
- **Storms** (registry `0x6dd7c0`, 16 × 12 bytes; ships-convoys.md wave 15): a white cloud sprite on the sea map, drawn
  only near an own ship (none on the minimap). A lone ship WITHOUT a captain sails straight through and can sink
  (winter: −hpmax/32 every 8 ticks); with a captain its route bends round. Hire captains in river towns / Edinburgh.
- **Public convoys:** an AI ship joins only if it departs from the same town to the same destination during the wait
  (`0x519eb0`); find one by look-ahead (checkpoint, F12 + dump the waiting convoys, reload, form earlier).

## What not to do

- Do not read other runs' movies or `tests/scenarios/*/trace.jsonl` for the inputs of your task: the trace must be
  your own. Reading findings docs, the game guide and the decompile is the point.
- Do not kill processes by name; `rd stop R` ends your session. Do not touch other projects' dirs.
- Do not commit; report instead.
- Never work around a DISK LOW / sshd pile-up refusal (see the top of this card): stop and report it.
