<!--
  The ONE hand-edited status block. tools/gen_port_ledger.py injects everything between the
  markers into docs/STATUS.md's "Current front". Keep it short (a 60-second read) and ONLY
  open / forward-looking: when an item resolves, move its story to PROGRESS.md / findings in the
  same edit. Old snapshots: docs/archive/ (STATUS-front-2026-10-23.md = the pre-reset front).
-->
<!-- FRONT:BEGIN -->
**Methodology:** in-process retail host (**rhost**), adopted 2026-10-23
(`docs/audits/2026-10-23-rhost-methodology.md`; sibling-proven in openrecet / OpenSummoners /
DioramaEngine). Retail Patrician 3 runs inside `rhost.exe` on the Windows box, hidden,
deterministic; port functions are verified against it on identical state.

- ☐ **Windows box RAM unstable** (memslammer 2026-11-25: byte-wide error after 178 s; owner loosened settings, retest
  running). Once a clean memslammer run is confirmed: (1) one full `corpus --check --hybrid` on Windows (every
  expected.json blessed there 2026-11-13..24 has re-PASSed since — 90/90, 93/93, 94/94 — so low risk); (2) watch for
  `SetDisplayMode failed`: 25 real-device runs died mid-batch 2026-11-18 and passed on a rerun (blamed on the desktop's
  display going away; not proven). Bunker / wine results (most shadows, the plague / pirate_spawn residues) are unaffected.

### Agent-driven coverage (2026-11-13: `tools/drive/README.md`, card `tools/drive/DRIVER.md`)
- ✅ headless retail (fake D3D9), wine + bunker + Windows hosts, savestates, live server, `rd`, API driver
  (opt-in `RD_API_OK=1`: the owner announces credits), game guide (`docs/reference/game-guide.md`). PROGRESS 2026-11-13.
- ✅ First probe wave (4 subagent drivers, all check PASS / verify MATCH, filed + blessed: corpus 9/9): purchase,
  sale (turnover fields settled), a voyage Lübeck → Rostock, every Lübeck building mapped (`docs/findings/ui-map.md`,
  `parch_vt` = which window is open). ~90–140k tokens and 3–7 min per probe.
- ✅ Second wave (4 drivers, all check PASS / verify MATCH, filed: rd-month-boundary, rd-ship-office-transfer,
  rd-auto-route, rd-save-load): F12 fast-forward + the speed table; Ship ↔ Office transfers and the **affordability
  clamp seen in retail** (Max cut to the money); the first **automatic route** (captain hired in Torun — the person
  pool = SHIPS+0, route stop records 0x6dd72c, `ship+0x136` bit0); an in-game save → load restoring the world exactly
  (`save:6ad1d3cc383c`). ~85–210k tokens and 11–13 min per probe. PROGRESS 2026-11-13 (wave 2).
- ✅ Third wave (4 drivers, all PASS / MATCH, filed: rd-loan, rd-shipyard, rd-route-months, rd-production): the lender
  + the loan pool, a ship ordered and delivered (orders are ship records), a route that halts itself after two
  unprofitable rounds, a Brickworks producing into the Office. Corpus 17. PROGRESS 2026-11-14 (wave 3).
- ✅ Fourth wave (4 drivers, all PASS / MATCH, filed: rd-convoy, rd-route-steady, rd-repair, rd-weapons-trader): a
  private convoy (lead needs weapon strength ≥ 67), a route trading 19 rounds without halting, Improve / rename, the
  weapon smith + the tavern trader / dealer. Corpus 21. PROGRESS 2026-11-14 (wave 4).
- ✅ Fifth wave (4 drivers, all PASS / MATCH, filed: rd-convoy-trade, rd-manager, rd-hire-pirate, rd-sea-battle): convoy
  trading (0x539300 reached), the Kontor manager, a hired pirate, a sea battle lost to Beneke. Corpus 25. PROGRESS
  2026-11-14 (wave 5).
- ✅ Sixth wave (4 drivers, all PASS / MATCH, filed: rd-convoy-leave, rd-repair-damage, rd-town-notices,
  rd-campaign-blackdeath): leave / dissolve a convoy, a repair after damage (paid up front, the yard tick), the notices
  table + the reliability gate (a Shopkeeper never gets a contract), **the first save with the pirate controller**
  (Black Death mission start, saved + loaded). Corpus 29. PROGRESS 2026-11-14 (wave 6).
- ✅ Seventh wave (4 drivers, 8 scenarios, all PASS / MATCH): rd-guild-auction (join + a ship auctioned and sold),
  rd-route-convoy (a convoy on a route: **0x503230 reached**, 1,779 calls), rd-battle-manual (the manual battle view;
  lost), rd-missions-start-1..3 + rd-missions-load-1/2 (every campaign entry started, saved, loaded: the Fire carries an
  AI player, Reorganisation / Poor Harvest AI traders). The headless device leak fixed (rh_dev9). Corpus 37. PROGRESS
  2026-11-14 (wave 7).
- ✅ Eighth wave (4 drivers, 5 scenarios, all PASS / MATCH): rd-battle-won (a pirate cog captured: firing is automatic,
  capture mode, the battle object's counts), rd-year-1/2 (a year of elections: all 12 gave the placeholder 0xfc — no
  merchant reached home rank 5), rd-plague (the Black Death 9 weeks: town+0x2c8 bit 8, +0x2d4 = population),
  rd-guild-wait (no auction came; the auction generator + state machine read). PROGRESS 2026-11-14 (wave 8).
- ✅ Ninth wave (4 drivers, 4 scenarios, all PASS / MATCH): rd-contract (a town-hall bonus contract taken as a Trader,
  delivered, paid: a scheduler record in town+0x830, the payout 0x4e6744), rd-public-convoy (formed + sailed; no
  joiner), rd-fire (the Fire: bit 0x8000, 71 buildings lost, two houses rebuilt), rd-tutorials (parts 2–5: pages only).
  Corpus 46. PROGRESS 2026-11-14 (wave 9).
- ✅ Tenth wave (4 drivers, 4 scenarios, all PASS / MATCH): rd-grant-loan (a citizen's loan granted + repaid: the same
  scheduler record as a taken loan, flipped), rd-social (church / feast / bath bribe: one per-town reputation float),
  rd-price-guarantee (paid per load; a partial delivery settles as reliability only), rd-siege-watch (town+0x2c8 bit
  0x10 + the full flag table; no live siege in the window). PROGRESS 2026-11-14 (wave 10).
- ✅ Eleventh wave (4 drivers; 3 filed, all PASS / MATCH): rd-outfitting (op 9 `0x538210` reached both ways),
  rd-winter-ice (Ladoga closed by ice, a held ship parks on the approach point), rd-tavern-people (+0x83c burglar,
  +0x83f traveller, +0x82c informer). loan-default (a default + impound, rolled at the grant) filed 2026-11-15 as
  rd-loan-default once rhost's two system-stack leaks were closed (PROGRESS 2026-11-15).
  PROGRESS 2026-11-14 (wave 11).
- ✅ Twelfth wave (4 drivers, all PASS / MATCH, filed + blessed): rd-business-auction (a building auction: guild
  membership required, a type-54 scheduler record, town +0x9a2), rd-views-survey (statistics rings, the letters /
  chronicle pool 0x6dd730), rd-sink-ship (a battle sinking frees the ship at the battle teardown, not via 0x11),
  rd-smuggler (type-27 mission-script records; caught odds by cover cargo). Corpus 57. PROGRESS 2026-11-14 (wave 12).
- ✅ Thirteenth wave (4 drivers, all PASS / MATCH, filed + blessed): rd-rank-up (**Councillor reached**: the review
  0x4f75f0's thresholds, the reputation rebuild, one sale to the Prince at the gate), rd-marriage (broker → candidate →
  wedding → dowry → feast), rd-siege-live (Lübeck besieged 1–30 Apr 1349 and fallen: the record's phases + strength
  formulas), rd-town-hall (Town info, the candidature flag, the council-chamber gate). Corpus 62. PROGRESS 2026-11-15.
- ✅ Fourteenth wave (4 drivers, all PASS / MATCH, filed + blessed): rd-council-meeting (a tax motion proposed, voted,
  passed 16–6: the type-46 record + the meeting `0x4e9a94`), rd-prince-delivery (an agreement in the Prince record
  `[0x6df270]+0x101c`, two deliveries by `0x635440`), rd-child (a daughter: the 10-day lottery `0x4dda40`, 279 days after
  the wedding; no reputation term), rd-patrician (**not promoted**: company value `+0x46c`'s formula read and recomputed;
  value falls ~10k / week, 666k vs 900k at 1 Sep). Corpus 66. PROGRESS 2026-11-16.
- ✅ **Playing well (2026-11-16):** `rd market` (every market from RAM, retail's price formulas — quotes = the trade
  window's), `rd trade`, **`rd pilot`** (the trading autopilot for the whole fleet), `tools/drive/PLAYBOOK.md`, the
  game-guide research pass (p3modding formulas). One crayer 30k → 370k in 4 months (rd-pilot-trade); a driver playing
  the playbook from a new game reached **Councillor, 7 ships, value 1.04M on 1 Jan 1346** (rd-fleet-build,
  `save:e921011bae07`). PROGRESS 2026-11-16 (playing well).
- ✅ Fifteenth wave (4 drivers from the Councillor save, all check PASS / verify MATCH, filed): rd-patrician-free
  (**Patrician on 1 Feb 1346**, rep 41 → 70: the favour pump, Church Extension, loans — `save:aa825ce43624`),
  rd-expedition (a convoy to the Mediterranean and back: ops 0x1e / 0x1f, the departure `0x5029f0` — renamed in the
  port —, the type-18 return record, the Med town table `0x6defb0`, Santander + Izmir discovered), rd-storm (the
  registry measured, a lone captainless ship SUNK, a captain detours), rd-convoy-joiner (an AI joiner `0x519eb0` by
  look-ahead, the arrival payment both ways, convoy +0x20..+0x38 = the mission block). PROGRESS 2026-11-16 (wave 15).
- ✅ Sixteenth wave (3 drivers from the Patrician save, all check PASS / verify MATCH, filed + det PASS): rd-mayor
  (**Lord Mayor of Lübeck, 21 Jan 1347**, 36 votes to 30: the election `0x528e60` read — 120 votes split by int(rep_home)
  against placeholders 80 / 70 / 65, +3 per bath bribe — `save:fbb3a1d6e85b`), rd-production-chain (Aalborg ↔ Lübeck
  businesses + managers + a route convoy: production records, the daily producers, output limits —
  `save:aa5b2b63998a`), rd-expedition-trade (Trade + Contracts: the sale / purchase / contract formulas, the full
  Mediterranean table — `save:81decd5b3fb9`). Then rd-mayor-coffers (by hand: gold taken from the coffers → **favour
  decay `0x4f9220`'s first live call**, shadow 1 call / 0 divergences). PROGRESS 2026-11-16 (wave 16).
- ✅ Seventeenth wave (4 drivers, all check PASS / verify MATCH on bunker, filed + det PASS on bunker; **bless pending:
  the Windows box was unreachable**): rd-mayor-term (a port bombard from the coffers — the order pays MARGINAL material
  prices —, a troop unit needing swords in the mayor's office, an Expand-military motion: the mayor casts 2 but reserves
  3 seats, a pass adds 10 units; a present to the Prince — `save:1126afef9bfb`), rd-alderman (the Hanse council letter's
  gate S ≥ 120 read + reached by pumping favour; the Alderman's office; an overland route Cologne–Bremen accepted, round
  1 of 130 consumed — `save:c050290d1f0c`), rd-med-contract (a Pisa contract part-delivered, then expired SILENTLY:
  `0x52c6c0` fulfils without a deadline check, `0x52d7d0` erases — `save:a4fb7eb64430`), rd-demotion (**no demotion**
  by reputation / value: only the offices drop, 6 → 5, 7 → 5 / 2 — `save:8f539e59052c`). PROGRESS 2026-11-16 (wave 17).
- ✅ Eighteenth wave (2026-11-17; drivers on bunker, all check PASS / verify MATCH, filed, det PASS × 3 on bunker):
  rd-mission-lock (one Alderman mission at a time: `0x4ec694`), rd-pirate-hunt (a notorious pirate CAPTURED: `0x540520`
  → `0x4ec864`), rd-overland-fail (the route let expire: letter 112, kind 5, a 28-day block), rd-overland-route
  (Cologne ↔ Bremen completed, barns, the 1347 Diet read), **rd-alderman-elected** (two more pirate hunts → merchant
  `+0x37` = 4, Lord Mayor re-elected, **Alderman at the 4 Sep 1348 Diet**, 15 votes to 9 — `save:649e03d79d3f`). The
  career is complete; rd-found-town: **Windau founded**, 1,000 citizens + the wall, 18 Nov 1348 (`save:b9096ca98815`). The Diet `0x4dbbd0` / picker `0x529700` / score `0x4f73d0` read (quirk #111: the score's base
  term is town 0's). PROGRESS 2026-11-17 (wave 18).
- ✅ Waves 17 + 18 blessed on Windows (real device, 2026-11-17, CORPUS PASS 11/11 with the control rd-mayor) after the
  box was rebooted: it had filled twice with orphaned `sshd.exe -R` processes spinning a core each (our lease beat killed
  its ssh after 40 s; Win32-OpenSSH orphans a session whose client dies mid-command). Fixed: no ssh client is ever killed
  mid-command (rhost.py lease beat / ssh_win, drive.py win_ps / forward / stop), `rd` probes the box by its TCP banner,
  and the SYSTEM task `om-sshd-watchdog` (tools/rhost/win/) reaps true orphans conservatively.
- ✅ Nineteenth wave (2026-11-17; 2 drivers on bunker, check PASS / verify MATCH, filed, det PASS × 3 on bunker; blessed
  on Windows `4eb6906`): rd-alderman-powers (the office as Alderman, **a Hanse Day**: the type-48 event records, the type-33 vote
  `0x4dc1f0`, two 60k bath bribes → a small fine on Novgorod carried 20–18, a boycott of Oslo rejected 35–3; the weapon
  gate: the Alderman only extends HAND weapons to towns with an office — `save:7fc0d774734d`), rd-pirate-hideout (kind 3
  accepted, discovered, attacked and lost: the site table `0x6ddb90`, the fleet object `[0x6dd7ac]`, the battle at
  distance 0, the withdrawal — `save:dbc28cae2241`).
- ✅ Career code ported (`src/career.c`, 2026-11-17): `0x4f73d0` score, `0x4ec694` held mission, `0x4ec864` pirate
  callback, `0x4f9430` title, `0x529700` Diet picker (quirk #112), `0x529f20` placeholder ranks (quirk #113) — rhost
  shadow 0 divergences (economy-records.md "Alderman missions" for the counts).
- ✅ `ships_tick` replace on rd-demotion fixed (2026-11-17): ship 114, culled out of convoy 4 at 0 HP, then took the
  sea walk's lost-at-sea branch, where the port zeroed +0x138 and retail doesn't. Hybrid rd-demotion PASS on Windows.
  NB: on bunker, rd-demotion's pure retail ends at 91e2f401 vs the Windows bless f9fde13c (host inequality: compare
  hybrid against bunker's own pure run there, not expected.json).
- ✅ Twentieth wave (2026-11-19; driver on bunker, check PASS / verify MATCH, filed, det PASS × 3 on Windows): rd-hanse-measure
  (a **boycott of Bergen passed** 23–15 on a matching advice, the type-35 record run to its end, a breach punished: op
  0x81 → a type-5 record → a 24,500 fine as a loan, seized — `save:7a8902d33741`). Port: ✅ the Hanse Day follow-ups
  `0x4e09d4` (types 35 / 36 / 52, 2026-11-19: shadow 333 calls / 3 scenarios, 0 divergences; 52 host-tested only). rd-hanse-blockade
  (a **blockade of London** forced with 3 bribed seats 20–18 and run out; no event ever advises 0 / 1 — and the Diet
  of 4 Sep 1349 elected Kinski: no longer Alderman — `save:f94ff247334a`, det × 3 on bunker).
  Both blessed on Windows; corpus --check --hybrid on Windows PASS 90/90 (2026-11-19).
- ✅ Twenty-first wave (2026-11-24; 4 drivers on bunker, all check PASS / verify MATCH, filed, det PASS × 3 on bunker):
  rd-hideout-won (**a pirate hideout destroyed** on the third attack: attrition — the reserve keeps hp / crew between
  battles; +530,250 gold, `+0x37` 4 → 5 — `save:91d506b30781`), rd-extra-tax (a 60,000 extra tax passed 13–9 and
  collected by `0x4eab94` — `save:4dd8081c7f78`), rd-trial-acquit (a smuggling trial convicted (31,000) and one
  **acquitted** on 2 bribed seats — `save:468ce304f709`), rd-piracy-trial (a pirate-flagged ship attacking a town:
  crime 13, a 13,000 fine — `save:d7b566fb298e`). Read: **type 52 (a pirate fleet) is unreachable in play** (no event
  advises it). Blessed on Windows (corpus 93/93; rd-piracy-trial blessed separately).
- ✅ Scheduler cases ported (2026-11-24, `src/career.c`): the town event `0x4ea594` (48), the extra tax `0x4eab94` (49),
  the trial `0x4e5b84` (5), loans / debts `0x4db4e0` (1, + the collection `0x4f6570`), immigrants `0x4db330` (0), the
  election date `0x4dbb00` (2), the AI turn `0x4dfc94` (4), `0x4e37f4` (11), `0x4e7bb4` (20), the 10-day world tick
  `0x4dda40` (3), the feast `0x4e23a4` (7), `0x4e7a14` (0x13), an AI bidder `0x4e2bc4` (0x2d), the daily weather
  `0x4e4984` (13), the yards' monthly experience `0x4e2144` (6), the pirate spawner `0x4e2634` (8), the pacing rescale
  `0x4dea20` (0x2c) — rhost shadow 0 divergences each (economy-records.md; 11 / 0x13 / 0x14 / 0x2d unreached by the
  corpus, host-tested). **corpus --check --hybrid on Windows with every VERIFY_HOOKS replace: 93/93 PASS**
  (batch 20261124-095619-corpus).
- ☐ Open harness item: `career_pirate_spawn`'s SHADOW run of rd-fleet-build ends at sem d22ad4f0 while pure and the
  replace-only run end at b8b0c8b1 — the shadow rewind leaves residue outside its compared ranges on some spawn (the
  port itself is proven by replace). Find what the spawn touches outside the snapshot (a ship-name / AI pool?).
- ✅ Eleven more scheduler cases ported (2026-11-24 later, economy-records.md "Eleven more …"): 43 `0x4de790`, 42
  `0x4de4f0`, 25 `0x4e8e24`, 16 `0x4e63e4`, 34 `0x4db7c0`, 22 `0x4e8234`, 30 `0x4dfd44`, 31 `0x4e0334`, 46 `0x4e9a94`, 15
  `0x4e5664`, 28 `0x4e9094` — shadow 0 divergences each; replace on bunker (pure == hybrid, 10 scenarios) through
  type 31; and pure == hybrid on 10 more (sieges, plague, auctions, votes) with every hook through the auction
  replacing except career_plague (REPLACE_EXCLUDE: heap call-depth residue, in-process-retail-host.md). Quirks #115–#117. **Windows corpus --check --hybrid with them (all but career_plague, REPLACE_EXCLUDE): 94/94 PASS** (batch
  20261124-133655-corpus).
- ☐ **★ NEXT:** port the rest of the dispatcher table hit by
  the corpus: 0x12 `0x4e6a54` (4 KB) and 0xe `0x4e4a44` (3 KB: the game-goal / game-over checker — end popups and
  videos with register-junk args; seam them as whole retail sequences); the mission script `0x4ecf64` last. (Done
  since: 37 / 38 the building tear-downs, 10 / 54 the auctions — shadow 0 divergences.) Probes: a jail term (crime 15 = a
  SUCCESSFUL town plunder: a fleet that beats the port towers, types 48 / 49 = 196k / 490k hp; Lübeck has one 48); a
  crime-14 trial (hit / board an AI merchant: the Pirate flag, Crew panel); the extra tax's forced loans + type-48 raise
  (an outside payer short of money in a non-Hanse council town); a trial in a 1-seat case (+18 decides); the AI's
  type 11 / 19 / 20 / 45 (unreached).
  **Port work in a worktree while drivers run** (a rebuild of rhost.exe restarts their live sessions).
- ☐ Wave 21 asks: `rd sched` decoding types 5 / 27 by name ("trial", not "smuggler caught"), a freed-record history
  (motion tallies vanish at day end); `rd wait` stopping on a battle / town attack + `--max-days`, and a wait that stops
  at a record's due tick; `rd ships R [--near X,Y]` + a sea-map world → screen click; `rd find R bath` (buildings by
  parch_vt); `rd eval --values` + `hex()`; why a session ended (two silent deaths at a Side room click); `rd play ".N"
  --until X` stopping on X; vars: battle_crime (u16 battle +0x1e94), ship_pirate_flag (+0x15c), town_seats, merch_jailed.
- ☐ Wave 19 asks: a ship / fleet / convoy dump (pirates, battle convoys, fleet lists); a captain finder across towns
  (tavern lists `town+0x82e`); `hex()` in rd eval; why a building placement is refused; the in-game save names + dates of
  a start save without loading each; manual-battle visibility (positions, targets); `rd ram mark` surviving a session
  restart.
- ☐ Wave 18 asks (most-asked first): ✅ **`rd sched R [--type N]`** (2026-11-17: the due list with type names + days);
  `rd send R SHIP TOWN` + select / attack ship N on the sea map by id (world → screen; a missed right-click sends the
  selected ship to open sea); a favour-pump command (target + tick budget); `rd endsave` on a stopped run re-replays the
  whole movie (read the disk from the last state, or document endsave-before-stop); `rd verify` waiting on the run's
  own live session's pool slot; `rd check` silent while queued; letters (F7) verbatim in `rd wait`'s log; town-gate
  helpers; vars `cand_ctr` (merchant +0x37), `alderman` / `alderman_town`, the held mission (type 50, taker == me).
- ☐ Wave 17 asks: ✅ bunker `pool.py` crashing on a missing cgroup `memory.max` (`ensure` waits for the memory files,
  `pool_free` re-ensures + retries, else "no room"); ✅ `rd check` queues for a slot like verify; ✅ `rd pilot
  --until-date` day-exact; ✅ `--ship 120 113`; ✅ `rd type` '-' (OEM key-downs; '.' is refused by the game's name
  field itself) — all 2026-11-16. Open: pilot skipping crewless ships; `--no-home`; a write-watch `rd ram R watch VA`; `rd hits R VA`;
  `rd trade` saying when no click landed; `rd trade tooffice/toship`; convoy / expedition commands; an undo for a whole
  pilot run; a multi-town buy planner for big contracts.
- ☐ Wave 15 asks: ✅ `rd wait R --date D.M.YYYY | --until EXPR` (F12 re-armed, popups logged with dates + closed;
  2026-11-16); `rd send R SHIP TOWN|X,Y` + a sea-map world ↔
  screen helper; `any()` / loops in expressions (16 storm slots × ships blow the 598-token limit); the pilot: mutinies /
  shore leave, a selected AI convoy blocking Space, `--ship` taking several ids; `rd type` dropping '-'; a convoy dump /
  a future-peek (checkpoint, F12 N days collecting events, return); `hex()`; tooltips for buildings in `rd text`.
- ☐ rd pilot / navigation asks (rd-fleet-build): `rd goto R TOWN` (town view / sea map reliably: ~30 % of the driver's
  calls), `rd send R SHIP TOWN`, `rd wait R --ship ID --docked T` (closing popups), `rd trade R tooffice GOOD:N`, `rd crew
  R SHIP N` (tavern hire; the pilot idles a 0-crew ship), `rd yard R plan TYPE` (missing materials + where to buy), a
  per-ship `--avoid`, sailor reputation / wages in `rd market me`, re-sending a ship left at sea with no destination.
- ☐ rd: a strided `any` / `count` in expressions (an open loan, the ship list; list / generator expressions, `hex()`),
  state at a past frame in `rd eval`, `rd text` showing cached dialog text stale, `rd text` on the sea map swamped by off-screen town labels (an
  on-screen filter), a "panel settled" signal (the shipyard panel animates ~30 ticks), `--until` + F12 overshooting, a
  cross-run `rd ram diff`, `--from RUN@F` not inheriting the
  parent's names, `t:` dropping capitals; `--until` already true stops mid-click (finish the token); `rd endsave` should
  warn when the disk is unchanged; verify should report its slot wait apart from the replay; a "selected ship" name.
  Wave 7 asks: `rd play --hit VA` (count a function's executions: evidence that a probe reached it), `rd ram diff
  --small` / a diff over a known pool (the scheduler 0x6dd73c, the chronicle 0x6dd730), `rd ram read {EXPR}`, the
  retail death reason (rhost.log) in rd's SessionEnded, tooltips / names for the battle view.
  Wave 13 asks: `rd check` / `verify` should queue for a slot like verify does (not "not admitted"), `--watch` > ~32
  expressions fails without saying why, a town-index → name lookup, the F7 letter list in `rd text`, a dialog-text
  predicate (a bath citizen present), F12 + `--until` leaving speed_mode inverted after a popup.
  Wave 14 asks: a scheduler finder in expressions (`sched_find(type, off, val)`: predicates pinned to a fixed slot
  today), `rd find "Trading office"` (the player's buildings + screen positions from the records), telling event popups
  apart (Mission lost shares parch_vt 0x66e7f0 with news), the first F12 after a `ck load` / undo being eaten, `(…)x100`
  → "bad ops" (x25 works), `rd new --from save:` loading the save itself, `--watch --every` printing only the header
  under F12, a manager's standing orders, a finance readout (the weekly accumulators), `str()` / town names.
  Wave 8 asks: `count` / `any` over a record array (the 598-token limit: the scheduler, 37 merchants, 24 towns),
  `town_name(T)`, a scheduler / task-pool dump, a sea-map screen ↔ world transform, a per-popup text log.
- ☐ Speed: in-game ~300 ticks/s under wine (~820 Windows). Profile (`rhost --coverage`/a sampling profiler) and
  skip proven-pure render work in live sessions (openrecet's `skip-check`: every scenario ends equal with and
  without the skip); the game's own speed setting for long-horizon tasks.
- ☐ Host equality: make wine / bunker hash like Windows — virtualize TlsAlloc indices, CS SpinCount, GetSysColor,
  stock-object handles in strings (AfxRegisterWndClass), CPUID (patch `cpuid` in retail modules → the reference
  box's answers), rh_scrub thunk order; Windows-faithful WritePrivateProfileString. Then `rd verify` across hosts.
- ☐ `rd scan` (state per tick over a stretch of the movie), `rd lint`, `rd accept`, `search -j N` (workers on
  several hosts), as openrecet has them.

### Phase 0 — foundation (in progress)
- ✅ IDA 9.4 headless export (`tools/ida/ida.py`): p3 7812 fns, sgl 2672, archiver/aim/vto,
  gogddraw; 0 decompile failures. Replaces Ghidra as the reading source.
- ✅ rhost boots retail hidden (fixed module slots, sandboxed GOG wrapper, virtual clock, fibers,
  fake Miles, scripted input, overlay): `det rh-boot` / `det rh-newgame` PASS (1 semantic hash).
- ✅ First hybrid proof: `econ_price_sell` / `econ_price_buy` — shadow 72,919 + 5,213 calls,
  0 divergences (after the x87 float32 fix, quirk #103); `corpus --check --hybrid` PASS.
- ✅ The save LOADER verified against retail (pm127, `rh_wscheck.c`, compare-after: `CHECK_HOOKS`): the
  whole `.pat` chain (`0x549f40` + 7 sub-readers) and the `.pst` (`0x54da60`) land on retail's cursor
  and match every record image byte for byte on the corpus's 3 loads (2 streams). The hooks are
  stack-transparent asm thunks: the first C-wrapper version changed 2 scenarios' end state (retail reads
  uninitialized stack), now every verify run ends with the pure hashes. Not exercised: block 4 (empty), the NAMES block's contents (cursor only).
  ✅ rd-campaign-blackdeath (the first save with the pirate controller + AI traders owning buildings): `ws_aiplayers`
  and `ws_gw` 0 divergences on both loads (the player's node graph and the AI-trader building walk ported).
- ☐ **★ NEXT: hook what the corpus reaches** (`rhost.py coverage rh-trade-1 rh-voyage-1`: 263 of the
  port's 318 functions): ✅ convoy movement (`0x502110`), ✅ the convoy route step (`0x503230`), ✅ `ship_move_step`
  (`0x516cc0`), ✅ **the whole SHIPS tick `0x506720`** (`ships_tick`: shadow 36k sampled + 181k every-tick calls, 0
  divergences; hybrid PASS 53/53 — ships_free / convoy_disband re-ported on the way), ✅ the daily economy pass
  `0x5315c0` (`econ_tick_case0`: 3,102 calls / 47 scenarios, 0 divergences; hybrid PASS), ✅ the office-presence tracker `0x535450` (`mtrack_daily`,
  same totals; hybrid PASS); ✅ **the save WRITER** (`src/worldwrite.c`: `.pat` 0x549cc0 + the seven block writers + sizers, `.pst` 0x54d870 — 23
  hooks, retail-layout memory behind a mem seam: 57 in-game saves / 41 scenarios, 0 divergences; hybrid PASS 57/57; host
  round trip of all 167 retail-written saves byte-exact, quirk #110 masked) — and ✅ the compressor
  (`FUN_0054c410` → `0x6381e0`, `savegame_compress`: all 334 corpus streams re-packed byte-exact; the port writes every
  `.pst` file whole), ✅ the daily statistics roll `0x54de90` (`stats_daily`: 3,219 calls / 51 scenarios, 0 divergences; hybrid PASS 57/57); per-entity totals recorded: convoy_move_step 182,834 sampled calls / 42 scenarios, ship_move_step 73,687 / 42, 0 divergences.
- ☐ Port post-load gaps the loader check pinned down (they matter once `worldstate` drives the sim from a
  save): the NAMES block's merchant fixups (`FUN_004f6420` / `FUN_004f6450`: name pointers +0xe4/+0xe8,
  and merchant +0x1c bit 7 := `+0x1a == 0`), the shared-route re-solve (`FUN_00445010` → ship +0x24 /
  +0x36), the timer opcode-2 date rebase.
- ☐ Grow the corpus where it is blind: ✅ the affordability solver `0x52f3e0` hooked (wave 3); ✅ the office trade ops
  `0x53d2b0` / `0x53d3c0` hooked (8 + 15 calls). ✅ the autotrade step `0x518860` ported (`ship_autotrade_step`) + hooked (97 calls / 3
  scenarios) and the monthly town tick `0x52a020` hooked (1,560 calls / 20). ✅ convoy trading `0x539300` hooked (8 calls / 2). ✅ `0x503230` reached (rd-route-convoy: port + hook it next).
  ✅ favour decay `0x4f9220` reached (rd-mayor-coffers: shadow 1 call, 0 divergences — the gate is a merchant mayor
  who TOOK coffer gold, not just a mayor). The worldsave readers still unreached are sub-readers for records these saves lack.
- ☐ Re-verify the port's earlier "1:1" claims under rhost shadow: ✅ trade_op ship sell/buy, ✅ worldsave
  (the load chain), ✅ the office trade ops; next ships (the per-tick walk), econ_tick, mtrack.
- ✅ gnu11 audit (`docs/findings/x87-float-semantics.md`): port builds `-std=gnu11`; `src/x87.h`;
  favour decay + the 4 cargo folds rewritten retail-exact, oracle-verified 5×1M, 0 mismatches
  (2 were port bugs under either flag).
- ✅ The 3 remaining flag-dependent float functions: `worldcam_visible_tiles` / `worldcam_clamp_scroll` converted per
  x87.h + oracles `worldcam_rows` (0x593b70) / `worldcam_scroll` (0x590ae0), 1M each, 0 mismatches — **quirk #40
  corrected** (Y = ceil(2r), the port's trunc(r) was a misread); `ship_launch` was converted earlier and runs inside the
  hooked SHIPS tick (shadow 0 divergences). Open: the camera's centre (save-load.md, update 2026-11-16).
- ☐ Port-side determinism (port↔retail by frame number) + `portshots` (retail | port at the
  same frame). ✅ the port runs at retail's x87 CW 0x027F (WinMain + re-asserted per frame; mingw starts at 0x037F —
  2026-11-16); the wrapper's CreateDevice passes FPU_PRESERVE (flags 0x82, measured on the desktop): it stays.
- ☐ `ship_t` (`src/ships.h`) is not a byte mirror (no `+0x4c` member, gaps at `+0x124..+0x12b`,
  `+0x157..`): its offset COMMENTS are retail's (`rh_views.c` maps by them; the trade shadow + the
  reweigh oracle confirm every field they touch). Make it a mirror when the deserializer needs one.
- ☐ IDA export: 12-16 functions fail per export, "call analysis failed (code -12)" (now in
  `all_ida.c`); the set depends on the database's analysis state (cached vs `--fresh`). Mostly CRT, plus
  engine `0x552d90` / `0x556680` (asm still there). pm123's export had none.
- ☐ rhost `--own-ddraw` (own DirectDraw + the wrapper's window layer emulated, `rh_ddraw.c`; PROGRESS 2026-11-15
  late): corpus 58/58 same rng / frames / fb, det + snap-test PASS, +4% speed; state_sem differs by host artifacts only.
  Owner (2026-11-15): stays OPTIONAL, not the default — revisit only if it becomes more useful (defaulting = re-bless every
  expected.json's state_sem). Host equality is NOT helped by it
  (bunker vs Windows ~880k dwords either way). Not emulated: the wrapper's WH_MOUSE hook mapping (retail never asks),
  the gamma-control interface (fb equal without it).

### Human queue
1. The next chained play: `python3 tools/rhost/rhost.py record rh-route-1 --from rh-voyage-1` (the window
   opens top-centre as before; your Kam saves + options are on its disk). Any of, most valuable first:
   give a ship an automatic trade route and let it run a leg; move goods ship ↔ Kontor; trade with a
   convoy; buy weapons / outfit a ship; try to buy more than you can pay for; let the date pass a
   month. Alt+F4 / Pause. Then `rhost.py det rh-route-1 -n 3` must PASS (it also compares the saves).
<!-- FRONT:END -->
