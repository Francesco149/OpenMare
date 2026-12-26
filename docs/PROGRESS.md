# OpenMare progress log

Reverse-chronological journal of substantial changes. Each entry is a
self-contained dispatch: what was done, what was learned, what the next
candidate milestones are. Engine specifics belong in
`docs/findings/<subsystem>.md`; this log is the narrative thread.

---

## 2026-12-26 — the mod loader 0.2.0: the Steam Deck without a mouse

- **What can be clicked is known at any moment** (`mod.ui.targets`; findings `ui-targets.md`, `ui-rows.md`, `map-targets.md`): buttons are children of the active screen; rows, sliders and fields from what each class does with the mouse; buildings, ships and towns asked with the game's own tests.
- On it: the D-pad steps from button to button and, with B, from building to building; the pointer snaps to what it comes to rest beside (`mods/gamepad`). The owner on his Deck: "it feels good".
- **A larger interface on the Deck** (960 x 600 enlarged) at the power of 1:1. It first took 6 W instead of 3.7: houses partly below the panel were drawn anew in every picture, on every machine since the finer pictures; found by measuring, mended.
- **A crash of 0.1.0 found by the last long test:** the finer pictures (`fine.cpp`) began a sheet with the buffers of this picture and could then wait for the card; if the game's size changed meanwhile (the options), the buffers were gone. Once in some hours on a busy card, in 25 seconds with `soak.py --card --sizes`. A sheet now begins only where its first steps follow at once.
- New tests: `monkey.py` (random buttons), `pad.py` (a virtual Xbox pad), `targets.py`, `places.py` (what is reported, drawn on the picture).

---

## 2026-12-25 — the mod loader 0.1.0 is released

- **Release** `loader-v0.1.0` on GitHub: the zip that GitHub built is byte for byte the one tested here. Before it an hour of play by itself in both editions on the owner's card, no fault, 2,277 pictures compared, none different.
- **Found on the last evening:** no other campaign or tutorial than the first could be chosen. Windows makes up a mouse movement after a button is released, and the loader passed it on; those lists forget the click over it. Mended, tried on Windows.
- **Web page:** a section for the loader (loader, mods, Steam Deck, questions), its version, settings and news read from the newest release tag, the button always to the latest release.
- Next: 0.2.0, branch `deck-ui`: the D-pad steps from button to button and from building to building, the pointer snaps to things, a larger interface on the Deck.

---

## 2026-12-23 (afternoon) — the repository goes public; docs and quirks audited, a web page, what the game hides

- **Standalone** rebuilt from d963e96, checked on Windows 11, shortcut `OpenMare (standalone)` on the owner's desktop. The 11 hold-out games pass `standalone --all` too: 123 of 123 with every code section of the original blanked out.
- **Docs audit**: every finding, plan and tool page read against the code and `kb/`: some sixty wrong claims corrected, the superseded port's diaries cut (long versions: tag `docs-before-audit-2026-12-23`), 14 files archived. README's status
  table and the web page are generated from the ledger.
- **Quirks**: 1..122 checked again in the assembly: 47 confirmed, 56 amended, 18 retracted, 1 unsettled (about the old port); 25 new (#123..#147). What fell: "AI pirate controller" = the battle manager, "office tracker" = how old a player's news is,
  "siege" records 30 / 31 = a town's offence against the League. Names in `kb/` follow.
- **Hidden things** (`site/hidden.md`): the developers' debug window (`debug_wnd_ctor@0x4103d0`, `debug_wnd_create@0x4105d0`) works when called, cheat menu included; nine statistics pages without a button (byte 0x6ce790); a stone circle at
  Edinburgh; an unused snowman, boar and squire; `sound.cp0` is a film. Rules no manual has: computer merchants sell at 6/5 and buy at 5/6, 81 reputation wins a mayor's election, a present of one coin insults the Prince.
- **Web page**: `tools/site/build.py`, texts in `site/`, pictures on the branch `site-media`, published by every push to master.
- **`--debug-window`** (`tools/product/debugwin.c`): the developers' window beside a running game; every page, setting and dialog tried under wine, none crashes; the owner tried it on Windows 11: works.
- For strangers: the dev shell has what the port's tools import, paths come from the environment. Open: FRONT item 7.

---

## 2026-12-23 (night) — the whole corpus plays like retail with every function replaced: 112 of 112

- `corpus --check --port replace:all` on 50996e5: 112 of 112 with retail's frames, rng and pixels, 112 with an equal end state but for bytes retail never sets. At 14:42 the day before it was 52 of 104.
- `standalone --all` over the whole corpus: every code section of the exe and its DLLs INT3, 112 of 112 with retail's frames, rng and pixels. The command prints that verdict itself now.
- **Hold-out: 11 of 11** new scenarios play like retail the first time (the afternoon before: 1 of 8). Recorded by two players for code nothing had run; `rd-town-raid-manual` and `rd-battle-save-load` repeat an older movie at first.
- Shadow: 4,632 exe functions clean, 0 diverged (1,981 and 8 before); 1,016 ported functions IDA lists as bytes had never been installed in it. Emulator: 7,209 of 7,222.
- The last cause: three more writers of the stack bytes a ship collision reads unset (boarding test, shore, shot hits; quirk #121). What a deeper caller leaves there is not modelled: a new battle may still split.
- 0x5028de8..0x502e6f4 of the SGL (3D scene, register arguments) has no caller: dead, not ported (`tools/port/dead.py`).

- Next: the owner plays it on Windows. Tools that found the last causes: `tools/port/debug/`.

---

## 2026-12-22 (evening) — the port runs without retail: `openmare-standalone.exe`

- **The product** (`tools/product/`, `docs/standalone.md`): a host of its own maps the data of the user's files, never reads a code section but for the audit, links the port's objects. Live under wine: intro, new game, trade,
  voyage, event video, save, load, 16 bit, network lobby, exit. `tools/standalone/prove_no_retail_code.py`: no function of retail in the exe, none in memory. On Windows 11 `--check` passes.
- **Corpus with `replace:all`: 98 of 112** (52 of 104 at 14:42). Causes since: three calls that lost an argument to a shared stack slot, a lost 16-bit cut (0x45a6b0), `test ah, 1`, a frame block split by a negative index.
- **End states explained**: a second build where locals nobody sets hold `fe`; a difference counts as residue only where the port has `fe` and the field is named with retail's instruction. 48 of 48.
- **The emitter's bound was wrong**: game code runs to 0x638a16, not 0x630000; 114 functions had run as retail's under `replace:all`.
- **109 of 112** at 22:09 (build of 20:38), 108 states equal. Causes: stale stack bytes `battle_collide_ships` reads (quirk #121), the SGL's bare `fistp` rounds, a record's owner field outside its frame block (0x5244f0: no road
  was built), a float handed on as a dword. The last two are rules in `emit.py`.
- **Real errors in code no recorded game reaches** (emulator): the overdue-loan letter's length, AIM's row copy, a random map with 32 towns, -0.0 in clipping.
- **Exceptions as retail does them** (`docs/findings/exceptions.md`), network games between port and retail in step.
- Found by the native comparison and the proof: printf's float cases (five runtimes), the lock number in `__finally`, `std::_Lockit`'s atexit (0x64b5ac, every normal end of the game).

---

## 2026-12-22 (afternoon) — every generated function in place of retail; the first standalone runs

- `replace:all` (7,108 functions of the exe, 1,764 of the DLLs, the static MFC / CRT): four scenarios with equal end states; first whole corpus 52 of 104 (build of 14:42). Held back in the exe: 114 this
  morning, 3 now. Causes that mattered: lost `this` of virtual calls and jump thunks, constants folded into code addresses, a structure's room inside a local, `alloca`, a variadic formatter.
- `standalone --all`: exe and DLL code is INT3 but for 40 listed ranges; 9 of 16 scenarios end like retail (`docs/findings/standalone-list.md`).
- Second pass over the corpus (trees of 16:12): 48 of 48 earlier passes hold, 16 of 29 earlier failures and 1 of 8 new scenarios pass; 17 hangs had one cause (0x522c70: a 68-byte record split into locals).
  The merge gate grew from 4 to 14 scenarios, because 4 had missed them.
- By hand: the save packer, the CRT's x87 mathematics, the renderer's MMX blitters, stretching, lines, rectangles, AIM's conversions; each beside retail's machine code (`tools/port/native.py`), 0 differences.
- Play: The Fire won (feeding the poor does it), a town raid won and its trial (crime 15 = 16 weeks without trade in that town, no jail), the Prince's loan, a burglary, the raid rule read from the code
  (only harbour towers and outriggers defend). Filed: rd-fire-win, rd-pirate-line, rd-pirate-line-2, rd-war-outlaws, rd-sweep-town-windows, rd-sweep-ships-map, rd-builder-tycoon-3.

---

## 2026-12-22 (midday) — two crashes explained, 6,668 generated functions play like retail

- **The machine ran out of memory at 08:51 and 11:03.** Not ours: the kernel's process tables show the same command both times, a probe of another project (chantelise-foss `pb probe`, 17.9 and
  25.8 GB; that project has fixed it). It still took all sessions down, so: every tool here runs in one slice (`openmare.slice`, 10 GB, `tools/memcap.py`), `rd` included, nothing starts while the machine
  has less than 4 GB left (exit 75 `LOW MEMORY`), and wine batches go to bunker (pool 6 GB).
- **Recovered:** the `triage` merge (a compare of unknown width became `int0_t`: fixed; 0 worse, 10 better, 23 new) and the export of 11:02, finished on the Windows box minutes before the crash and never looked at:
  held back 114 → 49, emulator 80 mismatch → pass, 62 new pass, 4 worse. sgl 40 → 16, aim 30 → 22 published too; SchnellTransfer's new trees are worse and stay out.
- **Pixels equal:** with the renderer wrappers' arguments back (`set_display_mode` 0x4bccc0), 6,668 functions in `replace` end rh-boot, rh-newgame, rd-loan, rd-save-load like retail, pixels included.
- lockstep: an engine that had just exited was asked once more only, which called good functions unsupported at random; now up to 5 times.

---

## 2026-12-22 — moved from FRONT.md (verbatim): finished stories + the long form of condensed items

Text as it stood in FRONT.md; not current status. Open work: `FRONT.md`.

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

## 2026-11-24 (evening) — eleven more scheduler cases (AI growth, loans, sieges, plague, votes, raids)

- **Ported (`src/career.c`, tests 204 checks):** 43 `0x4de790`, 42 `0x4de4f0`, 25 `0x4e8e24` (+ `0x4e8ca4`), 16
  `0x4e63e4`, 34 `0x4db7c0` (x87), 22 `0x4e8234`, 30 `0x4dfd44`, 31 `0x4e0334`, 46 `0x4e9a94` (sqrt x87), 15
  `0x4e5664` (+ the LCG `0x46c350`), 28 `0x4e9094`. Shadow on bunker, 0 divergences each (counts in economy-records.md).
- **Replace on bunker:** pure == hybrid (rng + state_sem) on 10 scenarios with all hooks through type 31 replacing.
- **Read:** quirk #115 the marriage broker's AI branch tests a function's address (dead); #116 a siege's stage 3 uses
  the ship index as a merchant; #117 the siege's trade cause sums the slot-indexed town N times (and IDA hides the
  cause-1 byte 25 in .rdata).
- **Harness lessons:** IDA's prototypes lie twice here — `0x4e5664` takes no stack arg (a `ret 4` wrapper ran without
  a crash but changed the run: rd-mayor reached it once instead of twice; check every wrapper against the call site's
  pushes and the callee's `retn`), and `0x5308a0`'s `edi` input is spurious.
- **Then:** 37 `0x4e1b84` / 38 `0x4e1e54` (building tear-downs) and 10 / 54 `0x4e2cd4` (auctions: 348 shadow calls / 5
  scenarios, 0 divergences; IDA's `0x5256f0` prototype had 5 args, the asm pushes 4).
- **Windows:** corpus --check --hybrid with every hook (career_plague excluded: REPLACE_EXCLUDE) — 94/94 PASS, batch
  20261124-133655-corpus (after ~1.5 h waiting on the sshd guard at 13–25).

## 2026-11-24 (later) — eight more scheduler cases; the Windows bless + hybrid PASS

- **Ported (`src/career.c`, tests 171 checks):** the feast `0x4e23a4` (7), a pending agreement `0x4e7a14` (0x13), an AI
  bidder `0x4e2bc4` (0x2d), the daily weather / season step `0x4e4984` (13), the shipyards' monthly experience
  `0x4e2144` (6; x87 per the asm), the pirate spawner `0x4e2634` (8; + the ship census `0x509930`), the pacing rescale
  `0x4dea20` (0x2c). Shadow on bunker, 0 divergences: feast 4 / 3, daily13 903 / 7, yards 128 / 7, pirate_spawn
  258 / 7, time_scale 12 / 4; agreement and the AI bidder never reached by the corpus (host-tested).
- **Windows:** corpus --check --bless-missing 93/93 (rd-hideout-won, rd-extra-tax, rd-trial-acquit blessed);
  **corpus --check --hybrid with all of VERIFY_HOOKS replacing retail (48 career hooks included): 93/93 PASS**.
  rd-piracy-trial blessed in a follow-up run.
- **Open:** pirate_spawn's shadow run of rd-fleet-build drifts (sem d22ad4f0 vs b8b0c8b1) while replace-only matches
  pure — shadow residue outside the compared ranges (FRONT).

## 2026-11-24 — wave 21 (a hideout won, an extra tax, two trials) + ten scheduler cases ported

- **Probes (4 drivers on bunker, all check PASS / verify MATCH, det PASS × 3 on bunker):** rd-hideout-won (a pirate
  hideout destroyed on the third attack by attrition, +530,250, `+0x37` 4 → 5), rd-extra-tax (a 60,000 extra tax passed
  13–9 in Lübeck, collected 10,000 even + 30,000 by office weight), rd-trial-acquit (smuggling, crime 8: Edinburgh no
  seats → a 31,000 fine; Bremen with 2 bribed seats → acquitted; the court town of a smuggling catch = the destination;
  the caught roll is tick-derived), rd-piracy-trial (the Pirate flag; sailing into Gdansk = a town attack, crime 13 → a
  13,000 fine). Findings: economy-records.md, DRIVER.md facts.
- **Read:** a pirate fleet (type 52) is unreachable in play: measure 0 needs an offender ≥ the town count or an
  advice-0 event, and no type-48 writer produces either. Crime 15 (jail) = a successful town plunder (`0x5fe7e0`).
- **Ported (`src/career.c`, tests 156 checks):** the town event `0x4ea594` (+ `0x4d9fc0`, `0x4f91c0`), the extra tax
  `0x4eab94`, the trial `0x4e5b84` (+ `0x4f8f10`), loans / debts `0x4db4e0` (+ `0x4f6570`), immigrants `0x4db330`, the
  election date `0x4dbb00`, the AI turn `0x4dfc94`, `0x4e37f4`, `0x4e7bb4`, the 10-day world tick `0x4dda40`.
- **Evidence:** rhost shadow on Windows (92 scenarios) career_trial 260 calls / 42 scenarios, career_town_event 37 /
  27, career_extra_tax 1 / 1; on bunker career_debt 47 / 5, career_immigrants 68 / 5, career_ai_turn 16,387 / 6,
  career_election_sched 25 / 5, career_world_tick10 111 / 7 — 0 divergences everywhere; types 11 / 20 unreached.
  Replace on bunker: pure == hybrid (rng + state_sem) on 12 scenarios with every VERIFY_HOOK replacing retail.
- **Hosts:** my own `timeout 3000` cut the first Windows corpus verify at 50 min (nothing fetched: never wrap a corpus
  run in a short timeout). Then the box sat at 25–31 sshd (busy siblings, none spinning, C: 390 GB free): the guard
  held the bless / hybrid until it dropped to 9.

## 2026-11-19 — wave 20: a boycott and a blockade passed; the Hanse Day follow-ups (0x4e09d4) ported

- **Probe (driver on bunker, check PASS / verify MATCH, det PASS × 3 on Windows):** rd-hanse-measure from `alderman2`:
  an export-tax event against Bergen with the advice "boycott" → the Hanse Day carried it 23–15 on our 3 votes alone
  (a measure matching the advice passes; against "no action" it needs ~17 bribed seats). The type-35 record ran 0 → 1
  → 2 → 3 → 6 → 5 → freed (16 Apr – 3 Jun 1349); we guarded Bergen with a cog in the boycott convoy; a snaikka sent in
  on purpose was caught (op 0x81 → a type-5 trial → a 24,500 fine as a loan, seized). `save:7a8902d33741`.
  economy-records.md "A boycott passed and run to its end". **rd-hanse-blockade** (from `measure`): no event ever
  advises a blockade or pirate fleet in practice (the writers read), so a blockade of London was forced with 3 bribed
  seats (20–18) and run 0 → 1 → 2 → 4 → 5 → freed (14 Jul – 9 Sep); the Diet of 4 Sep elected Kinski (we are no longer
  Alderman). `save:f94ff247334a`, det PASS × 3 on bunker. economy-records.md "A blockade forced through".
- **Ported (`src/career.c`, tests/test_career.c 112 checks):** `career_hanse_followup` = `0x4e09d4` (boycott 35,
  blockade 36, pirate fleet 52; 11 phases) + `0x4f8ca0` (the participant penalty) and `0x4f92b0` (ready ships / 5)
  inline. Seams are retail's own calls (chronicles, the notice / letter, the convoy build `0x50ac40`, the ship fit
  `0x519c40`, the op `0x54aa70`, the sailing orders `0x5172a0`, the splice `0x50ce50`, the report object
  `0x4f3980`/`0x4f3ad0`/`0x4f3af0`/`0x4f39a0`). Quirk-ish: the participant sort never moves entry 0.
- **Evidence:** rhost shadow career_hanse_followup 145 calls on rd-hanse-measure (type 35, phases 0–6 incl. the op
  path) + 42 on rd-hanse-blockade (type 36, phases 0–5), 0 divergences; the corpus-wide shadow on bunker also hit rd-mayor (146 calls, an AI-called measure), so 333 calls / 3 scenarios;
  replace: pure == hybrid on bunker for all three (rng 6eb60c08 / 7ac1936c / 7d4597a0; fb f37b0c26 / 7400ed85 /
  a1ff94c9). Type 52 is
  host-tested only.
- **Hosts:** the Windows box sat at 23 sshd sessions (busy siblings, none spinning, C: 387 GB free): the guard refused
  the bless until it dropped; then both blessed there and **corpus --check --hybrid on Windows PASS 90/90**. `rhost.py`: a worktree now resolves a trace's `../_saves/…`
  through the main checkout's `_saves` (and a rebuilt start save is used, not the missing path).
- **Next (FRONT ★):** a pirate fleet (bribed) run out; the type-48 town-event writers; the smuggler trial (type 5).

## 2026-11-18 — the rank review (0x4f75f0) ported

- **Ported (`src/career.c`, tests/test_career.c 95 checks):** `career_rank_review` + the rank letter `0x4f7510` + the
  letter lookup `0x4d7ac0`. "Self" is the owner byte of the merchant's first office (`office+0x2c4`), not his index;
  the Hanse letter (chronicle 109, the offers `0x5326e0`) gates on the score at ≥ 120; the rank letter is sent once per
  level. The Diet's rank-review seam takes the port in replace mode. economy-records.md "The rank review … ported".
- **rhost:** the new-game set-up reviews every merchant × town ~9.5k times in frame 311; a shadow per call starved the
  60 s present watchdog (16 new-game scenarios "stalled"). The hook shadows the first 64 calls of a frame and runs the
  rest as retail (logged).
- **Evidence:** rhost shadow career_rank_review 515,138 calls / 87 scenarios, 0 divergences; replace: corpus --check
  --hybrid on Windows PASS 88/88.
- **Host notes:** maximus OOM'd once mid-verify (the batch stopped cleanly); `ssh win` reachable only as `win-wifi`;
  the box briefly sat at 13 sshd (busy siblings, none spinning, C: 407 GB free) and the guard held our run until it
  dropped.
- **Next (FRONT ★):** the Hanse Day follow-ups `0x4e09d4` (types 35 / 36 / 52, 4.5 KB).

## 2026-11-18 — the Accept set-up (0x4ebf54) and the offer validity (0x532c50) ported

- **Ported (`src/career.c`, tests/test_career.c 82 checks):** `career_accept_setup` (per-kind deadlines, the route
  table `0x672bf8`, the route towns' 0x8000 flag, a founded town's founder `+0x6f1` + type-57 record, the chronicles
  with the Alderman's name `0x5333c0` and retail's calendar `0x5311d0`) and `career_offer_valid`. The mission
  handler's seams take the port's versions when those hooks are in replace mode. economy-records.md "The Accept set-up …".
- **Evidence:** shadow accept 9 calls / 5 scenarios (kinds 0–3), offer_valid 1,127 / 10, 0 divergences; hybrid PASS
  88/88 on Windows, then 10/10 on the mission scenarios with the seams routed through the port.
- **Host note:** the wired address of `ssh win` was unreachable (`RHOST_WIN=win-wifi` worked), and 25 real-device runs
  died with `SetDisplayMode failed` mid-batch (the desktop's display went away); they passed on a rerun.
- **Next (FRONT ★):** the rank review `0x4f75f0` (1.4 KB, x87), the Hanse Day follow-ups `0x4e09d4` (4.5 KB).

## 2026-11-18 — the Alderman missions ported (0x4eafe4 + 0x4ec354); quirk #114

- **Ported (`src/career.c`, tests/test_career.c 59 checks):** the Alderman-mission handler `0x4eafe4` (scheduler type
  50: open offer aging + AI take, accept set-up, deadline / withdrawal, the per-kind rounds for found-town, overland
  route, pirate hunt, hideout, prosperity) and the success `0x4ec354` (+0x37 counter, letters 31+kind, chronicle,
  notice 0x1f). Seams = retail's own calls (validity `0x532c50`, accept `0x4ebf54`, scheduler alloc, chronicle,
  notices, letters, office refresh/redraw, barn placement, fleet / convoy / battle calls). economy-records.md "The
  Alderman-mission handler … ported".
- **Quirk #114:** the overland route's barn search `0x4f9c80` starts from uninitialized stack dwords left by the
  dispatcher's earlier callees. The rhost hook captures them on entry (`_w_alderman_mission_entry`) and plants them
  back for the retail call (`_am_call_retail`), so shadow and replace see the same seed.
- **Evidence:** rhost shadow career_alderman_mission 1,945 calls / 10 scenarios, 0 divergences (2 skipped: arena
  commit changed during the call); replace: corpus --check --hybrid on Windows PASS 88/88.
- **Next (FRONT ★):** the Accept `0x4ebf54`, the offer validity `0x532c50`, the Hanse Day follow-ups `0x4e09d4`, the
  rank review `0x4f75f0`.

## 2026-11-18 — the Diet and the Hanse Day ported; the shadow rewinds host-side sequences

- **Ported (`src/career.c`, tests/test_career.c 44 checks):** the Diet `0x4dbbd0` (scheduler type 32) and the Hanse Day
  `0x4dc1f0` (type 33). Both keep their phase in the due tick's low byte; formulas in economy-records.md "The Diet …
  and the Hanse Day … ported". Seams = retail's own calls: the notices `0x548ca0`, the letters `0x469380` + `0x469af0`
  (by-value CStrings built in the wrapper), the chronicle `0x4d6530`, the rank review `0x4f75f0`, the text `0x5299f0`,
  `0x5499f0`; the ledger is the port's `econ_tick_town_stat`, the picker / placeholder ranks / score the port's own.
- **rhost shadow fix:** the Hanse Day's first verify crashed at f10195 — its phase-0 letter starts VTO.dll's event-video
  thread, and `rh_shadow_ex` ran it twice (retail phase + port phase) because the fibers and the fake handle / HMMIO
  sequences are host state outside the rollback. They now rewind with memory (`rh_thread_mark/rewind`,
  `rh_handle_mark/rewind`). in-process-retail-host.md §9.
- Evidence: rhost shadow career_diet 732 calls / 3 scenarios, career_hanse_day 1,350 / 3, 0 divergences (2 calls
  skipped: "arena commit changed during call"); replace: corpus --check --hybrid on Windows PASS 88/88.

## 2026-11-17 (ships_tick fix) — a culled convoy member keeps its counter

- rd-demotion's hybrid failure was a `ships_tick` port bug. At tick 125832448 the convoy wear culls ship 114 (convoy 4,
  health 1 → 0) onto the sea list at status 0x0f. On the next tick the sea walk's lost-at-sea branch (retail
  `0x506720`) writes status 0x11 + health 0 and leaves +0x138 alone; the port also zeroed the counter (0x40 → 0).
  Found with a live rd session at frame 23315 + a per-phase log in a full-rate shadow. Removed; regression check in
  tests/test_ships.c; findings ships-convoys.md.
- Evidence: rhost shadow `ships_tick` (ST_SAMPLE 1) 23,492 calls / rd-demotion, 0 divergences; replace `ships_tick`
  alone + every hook group on bunker = bunker's pure retail; corpus --check --hybrid rd-demotion PASS on Windows.
- Host note: on bunker, rd-demotion's pure retail ends at 91e2f401, but the Windows bless is f9fde13c. A bunker hybrid
  "FAIL" against expected.json there is the host, not the port.

## 2026-11-17 (wave 19 + career port) — Hanse Day, a hideout lost; the career leaves ported

- **`rd sched R [--type N]`**: the scheduler pool walked in due order with type names (wave 18's most-asked tool).
- **Drivers (bunker; check PASS / verify MATCH, filed, det PASS × 3):** rd-alderman-powers — the Alderman's office,
  the type-48 town-event records, a Hanse Day called (type 33) and voted (`0x4dc1f0`'s AI split read and matched), a
  small fine on Novgorod carried 20–18 after two 60,000 bath bribes (−80,000 from its coffers, 3,478 to each other
  town), a boycott rejected 35–3; the weapon gate (`0x5aaa30` / `0x5aada0`) — the Alderman gets hand weapons in towns
  with an office, not "weapons anywhere". rd-pirate-hideout — kind 3 accepted, the site found (distance² < 200), the
  battle at distance 0 against a refit reserve (~780 vs ~200 firepower), all ours fled, the contract withdrawn. Both
  bless pending (the Windows box on wifi: `RHOST_WIN=win-wifi`).
- **Ported (`src/career.c`, tests/test_career.c 28 checks):** `0x4f73d0` (30k shadow calls / 14 scenarios), `0x4ec694`
  (29k / 10), `0x4ec864` (5 / 4), `0x4f9430` (8.8k / 13), `0x529700` (330 / 8), `0x529f20`; 0 divergences. Quirks #112
  (the Diet picker's town rows take their rank from a stale register) and #113 (a citizen Alderman's mayor never
  shows rank 7).
- Hybrid (Windows): CORPUS 85/86 blessed scenarios PASS with the six career hooks replaced; **rd-demotion FAILs on a
  pre-existing `ships_tick` divergence** (bisected on bunker; career-only replace = retail; FRONT has the details).
- **The Windows box wedged again** (C: full → every new sshd session spun from birth; our scp give-up + retry fed it):
  every ssh/scp client now uses `SSH_OPTS` (no client-side give-up), a batch's results come back as one tar, and runs
  refuse to start on a host short of disk (exit 75 `DISK LOW`: agents stop and report to the orchestrator).
- Lesson: `rhost.py verify` rebuilds rhost.exe, which restarted the drivers' live sessions mid-task — port in a
  worktree while drivers run (FRONT said so).

## 2026-11-17 (wave 18) — Alderman: the missions, the Diet, elected

Subagent drivers on bunker (the Windows link was flaky), all check PASS / verify MATCH, filed, det PASS × 3 on bunker:
- **The Diet read first (code):** the only writer of the Alderman byte `0x6de52c+1` is the type-32 handler `0x4dbbd0`
  — rd-demotion's 0xff → 0xfc in Sep 1346 was the 1346 Diet won by a citizen-mayor town. The picker `0x529700` admits
  merchants with `+0x37` ≥ 4 and a score `0x4f73d0` > 200 (quirk #111: its base term is town 0's).
- **rd-mission-lock** (from rd-alderman's end save): one mission at a time — `0x4ec694` in the office window and the
  Accept op. **rd-pirate-hunt** (from rd-alderman's run @8755, before its Accept): Walpot's crayer captured (a capture
  counts: `0x540520` → `0x4ec864`), `+0x37` 1 → 2 — the mission counter. **rd-overland-fail**: the route left to its
  deadline (letter 112, kind 5, the office blocked 28 more days). **rd-overland-route**: Cologne ↔ Bremen completed
  (the gate draws from docked ships; only the total by the deadline matters; hemp is the bottleneck), barns, the 1347
  Diet. **rd-alderman-elected**: two more pirate hunts (`+0x37` = 4), re-elected Lord Mayor (pump before the 20th: the
  rebuild runs before the election tick), 114 favour-pump cycles (S 37 → 309), **Alderman at the 4 Sep 1348 Diet**,
  15–9 (`save:649e03d79d3f`). The career Shopkeeper → Alderman is now covered end to end by the corpus.
- Tools: rhost.py retries pre-session ssh failures and any scp (keepalives); **a corpus bless no longer accepts a run
  that did not finish** — a batch of stalled Windows runs (frame 0) had blessed five scenarios (discarded).
- Not done: the Windows bless (every Windows run stalled: human queue item 0); found-town (kind 0) still running.
  ~150–330k tokens and 5–72 min per driver.

## 2026-11-16 (wave 17) — a mayor's term, the Alderman letter + an overland mission, a Med contract expired, no demotion

Four subagent drivers (session model), all check PASS / verify MATCH on bunker, filed, det PASS on bunker. Not yet
blessed: `ssh win` unreachable all session (expected.json are Windows-reference hashes).
- **mayor-term → rd-mayor-term** (`save:fbb3a1d6e85b` → `save:1126afef9bfb`): a port bombard ordered from the coffers
  (`0x523830`: paid at the market's marginal material prices, 12,401 vs the 11,283 quote), a town-watch unit
  (`0x5b0930`: swords in the mayor's OWN office, ≥ 20 beggars, under the authorised count), an Expand-military motion
  passed 12–9 (the mayor casts 2 votes but the meeting reserves 3 seats; the pass adds 10 authorised units though the
  letter says one — quirk candidate), a 5,000 present to the Prince (+409 mood: amount·256/3125). The coffer lines
  mapped.
- **alderman → rd-alderman** (`save:fbb3a1d6e85b` → `save:c050290d1f0c`): the Hanse council letter's gate in the rank
  review (S = 2·base + Σ favour + Σ flagged stable+social ≥ 120, merchant +0x37 latch) read, then reached by 36 favour
  pump cycles the day before 1 Mar; the Alderman's office in Cologne, the five offers (type-50 records), an overland route
  Cologne–Bremen accepted: 130 rounds of 3 / 4 / 1 / 2 loads every 1.5 days, barns at the end; round 1 consumed.
- **med-contract → rd-med-contract** (`save:81decd5b3fb9` → `save:a4fb7eb64430`): 619 of 1,088 skins delivered
  (736,610), the rest expired on 23 Nov with no letter and no penalty (`0x52d7d0`); late skins sold at the market; a new
  kind-0 contract signed. The Hanse holds only ~400 loads of skins.
- **demotion → rd-demotion** (`save:aa5b2b63998a` → `save:8f539e59052c`): the rank review lowers a rank only when an
  office is lost (6 → 5, 7 → 5 or 2); a Patrician at rep_home 19.9 stayed rank 5 over three reviews.
Docs: economy-records.md (three sections + the rank review note), ships-convoys.md (the contract), ui-map.md (mayor /
Alderman screens), DRIVER.md (fortification placement), vars (`prince_home` is u16). ~105–255k tokens and 28–57 min per
driver.

## 2026-11-16 (wave 16) — Lord Mayor, a production chain, Trade / Contracts expeditions; favour decay reached

Three subagent drivers from rd-patrician-free's save (`save:aa825ce43624`), all check PASS / verify MATCH, filed, det
PASS × 3, blessed:
- **mayor → rd-mayor:** elected Lord Mayor of Lübeck on 21 Jan 1347, 36 votes to Albers' 30. The election `0x528e60`
  read and confirmed to the vote: 120 votes split by int(rep_home) against the citizen placeholders (80 / 70 / 65),
  +3 per bath bribe naming a candidate — no bribe needs rep 81. The player was on the list all along (we are "Georg
  Stromberg": rd-patrician-free misread it). Won with a timber favour pump (+1.57 / cycle for ~100 gold), one bribe and
  a donation. Reputation fell 70 → 10 over a lever-free 1346. `save:fbb3a1d6e85b`.
- **production-chain → rd-production-chain:** businesses in Aalborg + Lübeck, managers, a route convoy; the building
  entries (town +0x75c), production records (`[0x6de510]`), the daily producers `0x4d3780` (per-type rates), the
  output limits (workers, inputs — not office space), the route ↔ office transfer rules and the store lock read by
  `0x500ec0`; buildings add nothing to reputation; pirates never attack empty ships. `save:aa5b2b63998a`.
- **expedition-trade → rd-expedition-trade:** a Trade expedition (4 stops, 100k) and a Contracts one (a Pisa skins
  contract signed); the order word (0 / 1 / 2), the sale / purchase / contract formulas (`0x52d4f0` / `0x52d6b0` /
  `0x52c6c0`) matched every letter total, the full Mediterranean table, an unsigned-weapon-strength pirate formula
  (quirk candidate). `save:81decd5b3fb9`.
- **rd-mayor-coffers (by hand, wine):** favour decay's real gate is a merchant mayor who took coffer gold (the monthly
  town tick's only call). 14,371 taken → at 1 Mar social −0.72 extra = 14,371/2 · 1e-4. Verify: `econ_favour_decay`
  1 call, 0 divergences — the last of the port's 0-call hooks reached. rd-mayor's verify: 0 divergences on every hook
  (ships_tick 11,689 calls, office trade ops 510 + 510, monthly town tick 288).
- Tools: `rd wait` (F12 kept armed, popups logged) used by all three; DRIVER.md's Load row fixed (the list is
  alphabetical; row 0 is usually AUTO). Asks: `rd route` (the stop editor's `0` button zeroes every good), a pump
  command, `rd letters` (letter bodies are not in `rd text`), `rd type` keeping '-', pilot `--until EXPR`.

## 2026-11-16 — stray-process sweep; batches now die with their client on every host

Session-start sweep: nothing of ours stray on maximus (no wine under our prefix), Windows (only `om-rhost-runner`) or
bunker (our pool idle; the wine trees there were `oss-bunker-pool`). Testing the kill paths found four leaks, each
reproduced, fixed and re-tested (SIGTERM / SIGINT / SIGKILL per host → nothing of ours left):
- **Windows Ctrl-C (the FRONT ask):** `stop_batch` matched powershell by `*\queue\<batch>.running.ps1*`, and its OWN
  ssh-side command line contains that text — it killed itself (ssh 255) before stopping the exes. Now `$PID` is excluded.
  SIGTERM / SIGHUP and an inherited-ignored SIGINT (`&` jobs) take the same path.
- **A client killed outright:** Windows' sshd leaves a remote command running after its client disconnects, and a
  SIGKILL'd rhost.py left its `ssh` child alive. Now: `PR_SET_PDEATHSIG` on ssh children, and a lease (`lease_beat`
  renews `<batch>.alive` from rhost.py every 20 s; `go.ps1` stops its runs when it is 180 s old). win_job's waiting
  loop on the box looped forever once `stop_batch` deleted `.done` — it now ends when its job files vanish.
- **wine:** runs under `setpriv --pdeathsig`, interrupts kill the started groups; `reap_wine_orphans` (wineboot's
  system processes outliving a dead wineserver — the sibling's 5-day leak; reproduced here by killing the wineserver).
- **bunker:** `pool.py run` stops the container when its client goes (ppid → 1, or POLLERR on stdout under the
  ControlMaster); the local ssh dies with rhost.py.
Details: `tools/rhost/README.md` §Stopping and leaks.

## 2026-11-16 (wave 15) — Patrician, an expedition, a storm sinking, a convoy joiner; quirk #40 corrected

Four subagent drivers from rd-fleet-build's Councillor save (`save:e921011bae07`), all check PASS / verify MATCH:
- **patrician-free → rd-patrician-free:** Patrician at the 1 Feb 1346 review (rep 41.25 → 70.02, value 1.36M). The
  favour pump (buy 10 / sell 10 between T1 / 2 and T1: +0.43 for ~53 gold) dwarfs every other lever; Church Extension
  20k = +6; a Donation counts only the pool's room (`town+0x794`); loans `0x4f8fe0` at the grant. Lübeck's election 21
  Jan 1347; its mayor is a citizen placeholder (`town+0x6f1` ≥ merchant count → name slot (−1−b)&3) — the earlier
  elections' 0xfc was real, not a wrong offset. `save:aa825ce43624`.
- **expedition → rd-expedition:** a one-ship convoy to Pisa + two coasts (Explore, 5,000 gold), 6 Jan → 4 Apr; ops
  0x1e / 0x1f, the exit `0x5029f0` (status 0x13 off-map, a type-18 return record ~75 days), the Mediterranean table
  `0x6defb0`, Santander + Izmir discovered (+0.5 × merchant+0x464 social in all towns). The port's
  "convoy_spawn_derelict" was this: renamed `convoy_expedition_depart` (+ `exp_dest0_x`). The dialog in ui-map.md.
- **storm → rd-storm:** the registry `0x6dd7c0` read live; winter −hpmax/32 per storm tick; a lone ship without a
  captain sails through and **sinks** ("Your ship snaikka 2 has sunk."), one with a captain detours (latch +0x2).
- **convoy-joiner → rd-convoy-joiner:** the AI join `0x519eb0` (same town + destination during the wait — found by
  look-ahead), the arrival payment both ways (+10 / −210, the √ formula; the findings' version corrected), convoy
  +0x20..+0x38 = the mission block (travel gold, 4 waypoints, buy flags, order).
- **Port (worktree, merged after the drivers):** `worldcam_visible_tiles`: retail's Y is ceil(2r) at all three sites —
  the port and quirk #40 had trunc(r) vs 2r from the Ghidra era. x87-exact rewrite + a wrap-safe clamp; oracles
  `worldcam_rows` (0x593b70) and `worldcam_scroll` (0x590ae0) 1M each, 0 mismatches (the old formula 892k). The last of
  the flag-dependent float functions is closed; the camera centre stays open.
Docs: economy-records.md, ships-convoys.md (two sections), ui-map.md (the expedition dialog), PLAYBOOK (the pump, the
church), DRIVER.md facts, shared vars (storm slot 0, escort counters, the mayor note). ~195–275k tokens and 18–41 min per
driver.

---

## 2026-11-16 (playing well) — rd market / rd trade / rd pilot, the playbook; a new game to Councillor in 5½ months

Progress through the game had become the blocker (the Fire saves drain, no rich free game), so this session taught the
drivers to play for profit:
- **`rd market`** reads all 24 towns (stock, the four price breakpoints, specialty, status), the player's ships /
  offices, and prices them with a Python mirror of `0x52e1d0` / `0x52e430`: equal to the trade window's quotes live
  (20 goods), within 1 gold of `src/economy.c` on 20k random cases. Views: me / prices / best / plan / dist.
- **`rd trade`** clicks buy / sell orders (1 / 5 / 50 / Max) in the open window; **`rd pilot`** runs the fleet: each
  docked own ship sells above its cost basis, picks the next town by profit per day (inbound cargo of other ships counted,
  return cargo at half weight, home-bias for reputation, river towns skipped for cogs / hulks, `--reserve` for yard
  materials), buys, sails; F12 to the next docking; popups / sea battles / mutiny handled and logged. ~2 s per call.
- RE found on the way (ui-map.md "Sea map geometry"): names `[0x6dda00 + 4·town]`, the sea-distance matrix
  `[GAME_WORLD+0x6c]`, dots = static record pair 0 (screen = dot − scroll; scroll from the always-drawn labels), the
  minimap transform (a click on a town dot enters it), the selection object `[0x6ce6d0]` (`sel_ship`).
- **rd-pilot-trade**: one crayer 30k → 370k cash, 12 Jul → 3 Nov 1345, Trader (det PASS, corpus 67/67).
- **rd-fleet-build** (a subagent driver given only DRIVER.md + PLAYBOOK.md): 7 ships (snaikkas first), guild 14.4k,
  ~150k lent at very low interest, church donations to 45.5k → **Councillor on 1 Jan 1346, value 1.04M, 642k cash**;
  check PASS / verify MATCH; `save:e921011bae07`. Its gaps list fixed the pilot (crash on a ship at sea without a
  destination, rivers, battle / mutiny messages, reserves) and filled FRONT's rd asks.
- Research (game-guide.md "Scaling up", PLAYBOOK.md): reputation, not company value, gates the ranks; the p3modding
  formulas (loans granted at very low interest + amount / 80k × 4, church 0.0003 / gold, tenants, bribes) match ours
  where measured.

---

## 2026-11-16 — wave 14: a council motion, a Prince's delivery agreement, a child; Patrician not reached

Four subagent drivers (all check PASS / verify MATCH / det PASS, filed + blessed: corpus 66):
- council-meeting → rd-council-meeting: Make offer in Town info proposes a motion (free); the type-46 record's layout
  (kind, vote pools, cast counts, the human-voter mask); the meeting `0x4e9a94` splits 22 votes by a per-kind formula and
  casts one every 4 ticks; the human's vote has no timer. Per-head tax 10 → 11 %, passed 16–6.
- prince-delivery → rd-prince-delivery: agreements are 12-byte nodes on the per-town Prince record (`[0x6df270] +
  4132·T + 0x101c`), not scheduler records; `0x635440` delivers on day bytes 8 / 22 from the Office in that town only;
  a missed date costs the mood countdown 410 (a discarded branch); the three mood texts.
- child → rd-child: the 10-day lottery `0x4dda40` → `0x53fea0`, 279 days after the wedding, a per-name child cap; the
  letter "Baby boom"; no reputation term in this build. The Fire mission is lost on 23 Oct 1358 regardless (continue
  playing works); the driver first cut the save's ~20k / week drain.
- patrician → rd-patrician: no promotion at 1 Aug / 1 Sep. Company value `merchant+0x46c` read (money, loans' repayment
  sums, ships, offices + buildings + goods at base price) and recomputed within 12 gold; it falls ~10k a week from this
  save, reputation sits ~40 (needs 60 / 900k). Granting loans is the strongest lever (the whole repayment counts).
Findings: economy-records.md (four sections); game-guide corrections (the vote timer, children); shared names
`company_value`, `kids`, `home_headtax`, `prince_agr`; DRIVER.md facts for the Fire saves. ~145–290k tokens and 7–27 min
per driver.

---

## 2026-11-15 (night) — wave 13: Councillor, a marriage, a live siege, the town hall; the codec's compressor

- **The compressor ported** (`savegame_compress`, `FUN_0054c410` → `0x6381e0`, hand-written asm): u16-keyed hash chains
  over a 510-position ring, the equal-byte run shortcut, first-longest match, the stored fallback. All 334 retail-written
  corpus streams re-pack byte for byte; the port writes all 167 `.pst` FILES whole (writer + compressor; no `.pat` can:
  quirk #110's loader-re-derived bytes). Done in a worktree while the drivers ran. save-game-format.md.
- **Wave 13** (4 subagent drivers, all check PASS / verify MATCH / det PASS, blessed: corpus 62/62):
  - rank-up → rd-rank-up: Lübeck's Councillor on 1 Jul 1358 (Fire mission); the review `0x4f75f0` (reputation /
    company value / guild per step), the daily reputation rebuild in `0x4f7bb0` (stable / social / favour floats +
    fleet / workforce / buildings), what moves each; the town gate's pages and one pitch sale (the prince countdown +0x1018).
  - marriage → rd-marriage: the 90-day broker `0x4e8234`, candidate (14 days, not 5), wedding `0x4e7c74` (merchant
    +0x28..+0x33), dowry on the day, the feast `0x4e23a4` (guest count + per-guest goods).
  - siege-live → rd-siege-live: five sieges in the Black Death window, all silent (no letter unless home / mayor);
    Lübeck's followed from approach to fall: strengths, countdowns, the loot (coffers → town+0x724).
  - town-hall-politics → rd-town-hall: every page verbatim; the candidature flag merchant+0x118; candidates need rank ≥ 5,
    the council chamber rank ≥ 4 + a motion / Diet record.
  Findings: economy-records.md (four sections). Shared names added to vars.json (married, rep_home, cand_accept,
  siege_mask, prince_home).
- **Incident:** a driver ran another driver's generic `ff.sh` from the shared scratchpad and played ~1,300 frames of
  inputs into its run; the victim cut its movie back to its own last input (`rd new … --from RUN@F`) and re-verified
  (same end SHA). DRIVER.md now asks for per-run scratch folders. The Windows box answered only on `win-wifi`.

---

## 2026-11-15 (late) — an own DirectDraw for rhost (`--own-ddraw`): corpus-equal to GOG's wrapper

The FRONT's optional item, done as an experiment (`tools/rhost/rh_ddraw.c`, off by default):
- **Census first** (`--ddraw-census`): a counting stub per wrapper COM-table entry + the wrapper's answers logged. Retail
  uses little DirectDraw: IDirectDraw v1 / IDirectDraw2 (not 7), a primary + one back buffer, Lock / Unlock, one Blt
  back → primary per frame, WaitForVerticalBlank, 66 / 426 enumerated modes. The SGL rasterizes in software, so a
  surface is plain memory in the DEV region; method tables generated (`gen_ddraw.py`), answers from the census
  (`gen_ddraw_ref.py` → `rh_ddraw_ref.h`).
- **The surprise: the wrapper's window layer.** The first own-DDraw run booted at 2900 fps but ignored every click:
  the wrapper patches 20 user32/gdi32 imports of the exe + 3 of the SGL, shows retail a W×H window at (0,0) and maps the
  cursor / mouse messages between the 1280x1024 desktop and the 800x600 menu mode (scale 1.6f, y offset **31**,
  constants 0.49f / 0.5f, a wParam 0x80 "mapped" mark), with a patch / restore / enable state machine across the SGL's
  probe objects, and a window procedure in front of retail's. All emulated, x87-exact (findings/gog-ddraw-wrapper.md
  "The wrapper's window layer").
- **Result** (Windows, headless): `corpus --check --extra=--own-ddraw` → 58/58 with the expected rng, frame and **fb**
  (every frame of every scenario renders identically); state_sem differs only by host artifacts (thunk addresses, the
  CRT TLS index, DEV contents, one quirk-#98 stack byte). det PASS (rh-newgame, rd-loan-default with byte-identical
  saves), snap-test PASS. Speed +4% on the corpus (319 vs 307 fps), +25% at boot. Host equality: unchanged (bunker vs
  Windows ~880k dwords either way) — the wrapper is not where wine and Windows part.
- Owner decision: it stays optional (not the default) unless it becomes more useful later.

---

## 2026-11-15 (later) — the GOG wrapper's system-stack calls closed; loan-default filed

The open rhost item ("the GOG wrapper runs retail's window procedure on the SYSTEM stack") is resolved without
replacing the wrapper. Three fixes in `tools/rhost/`:
- **rh_scrub's reverse thunk was broken on its direct path.** Last session's depth guard grew the thunk body past 127
  bytes, so its `jb`/`jae`/`jz` (rel8) to the direct path wrapped to 89 bytes BEFORE the thunk: the 0xC000001D at
  thunk−0x47 was garbage decoded 18 bytes into the preceding thunk. The conditional jumps are now near (jcc rel32), in
  the forward thunk too. (Hook procs never took that path; the wrapper's subclass, called at the synthetic
  activation, did.)
- **The wrapper's subclass gets the retail-stack thunk** (`wr_SetWindowLongA`: only when the new procedure is in the
  wrapper's module; retail's own SetWindowLongA calls pass through the wrapper's handler too and keep raw values; a
  restore maps the thunk back).
- **`CallWindowProcA/W` overridden for retail modules:** the SGL's subclass 0x05024850 chains to MFC's procedure via
  CallWindowProcA, and user32 ran it on the system stack. This was loan-default's actual leak (the letter window's
  0x41da05 copy at f5383, nested in the SGL's forward call 0x050249ff). Found with new trap output: `--trap-mem ADDR`,
  the scrub frames per trap (`depth/rdepth`, each forward switch's retail return address), system DLLs named in the
  deep chain, plus `--watch-ext` (only non-retail writers; a hot stack slot stalls the run).

Evidence: `det rd-loan-default -n 3` 1 semantic hash (was 3); `det rh-trade-1` / `det rd-fire -n 3` PASS. The corpus
was re-blessed with state_sem changes only (fb / rng / frames unchanged); `corpus --check --hybrid` PASS 58/58. Diffs: thunk addresses everywhere (the forward
thunks grew 12 bytes); in 9 scenarios that reach the SGL's chain, residue that no longer comes from system code (e.g.
rh-trade-1: one padding byte, two stale pointers). rd-loan-default joined the corpus (start = rd-grant-loan's rebuilt
end 15af646f…, end 0f3bfc9fad18). Corpus 58. Still unthunked: system functions retail resolves via GetProcAddress (only
IsProcessorFeaturePresent at boot). The own DirectDraw7 layer is no longer needed for determinism (FRONT keeps it as
optional, for host equality and speed).

---

## 2026-11-15 — the save writer ported and verified

- **`src/worldwrite.c`**: the `.pat` writer `0x549cc0` (header + GAME_WORLD / SHIPS / pending ops / ring / scheduler /
  AI players / names, ~45 functions incl. the per-record writers and every sizer) and the `.pst` writer `0x54d870`, over
  retail-layout memory through a `mem(addr)` seam (the stats.c pattern). IDA's pseudo-code shows the AI manager
  0x6e55d0 as a pointer; it is the object itself (the first run crashed on it).
- **rhost** `rh_wwcheck.c`: 23 hooks; shadow = a stack-transparent compare-after (the port re-runs on the same objects
  into scratch, every byte of retail's output compared; the writers' mutations are idempotent), replace = the port.
  Evidence: 57 in-game saves across 41 scenarios, 0 divergences (2,106 merchant / 3,648 office / 8,704 ship / 1,365
  town records); `corpus --check --hybrid` PASS 57/57.
- **Host round trip** `tests/test_worldwrite.c` (+ `make ww-fixtures`: the corpus disks' saves): read → an arena
  adapter rebuilds retail memory from the ws_* images → write → all 167 `.pat` + `.pst` byte-exact. What differs is
  what retail's loader re-derives — quirk #110: cargo rounded DOWN to whole units on load, the price thresholds, free
  building coords, the storm registry's +0xa.

---

## 2026-11-14 (late) — econ_tick + mtrack hooked; wave 12; the wrapper's system-stack wndproc found

- **Hooks:** the daily economy pass `0x5315c0` (`econ_tick_case0`) and the office-presence tracker `0x535450`
  (`mtrack_daily`, retail's per-slot `operator new` through a `slot_alloc` seam) — each 3,102 calls / 47 scenarios, 0
  divergences; hybrid PASS (now 57/57 with every hook replacing retail).
- **Wave 12** (4 drivers, filed + blessed): rd-business-auction, rd-views-survey, rd-sink-ship, rd-smuggler (findings in
  economy-records.md, ships-convoys.md, ui-map.md). Corpus 57; blobs backed up to cold.
- **rhost:** loan-default's nondeterminism traced to the GOG wrapper calling retail's window procedure on rh_scrub's
  system stack (FRONT has the full chain and why the quick fix crashed); rh_scrub's depth arrays are now bounded
  (fatal instead of a silent overwrite; corpus re-blessed, state_sem only); `--trap` logs the deep return chain.

---

## 2026-11-14 (evening) — wave 11; the whole SHIPS tick hooked; the save blobs lost and guarded

- **Wave 11** (4 subagent drivers from save:5631f3e42752): rd-outfitting, rd-winter-ice, rd-tavern-people filed
  (check PASS, verify MATCH, det PASS); loan-default found how a default is decided (at the grant, 0x51d270) and the
  impound path, but one stack byte differs between its replays (FRONT). Findings: economy-records.md (tavern bytes,
  defaults), weather-season.md (a winter observed), ships-convoys.md (outfitting), ui-map.md.
- **`ships_tick` (0x506720) hooked**, the whole walk replacing retail: ~65 seams glued at their retail call shapes.
  Reading the asm against the port found real port bugs — ships_free was an approximation (now the faithful
  destructor, quirk #107), convoy_disband's freight formula was wrong (sqrt-based in retail), the sea walk re-runs a
  held / sinking ship the same tick (quirk #108), the town ship-list add appends, the convoy ctor's 0xff fill.
  Evidence: shadow 36,485 sampled calls / 38 scenarios + 181,146 every-tick calls, 0 divergences; hybrid PASS 53/53.
  state_sem now masks retail globals holding main-stack addresses (call-depth residue; corpus re-blessed).
- **The save blobs were lost** (a worktree symlink committed under the ignored `_saves`, then merged) and rebuilt by
  replay; nine session-made blobs were not replayable byte-equal, so their dependents now start from replayed disks
  (each still PASSes its blessed end hashes). Guards: .gitignore + pre-commit, worktree-aware SAVES, the tracked
  `saves-index.json` (rebuild recursively), det's ENDSAVE MISMATCH, `tools/backup-saves.sh` (blobs now on cold).

---

## 2026-11-14 (session end) — the at-sea steps hooked

- `convoy_move_step` (0x502110) + `ship_move_step` (0x516cc0) hooked; both replace retail in `corpus --check
  --hybrid` (PASS 50/50). Two methods learned (tools/rhost/README.md): glue every seam (an unglued derelict path
  showed only as `skipped` in shadow but changed 12 hybrid end states), and per-entity-per-tick hooks need cheap views
  (`rv_one_ship` / `rv_ships_only`) plus a sampled shadow (1/16 convoys, 1/256 ships).
- Open for the next session (FRONT): a full `verify` to record the sampled ship_move_step totals; the ship walk
  0x506720 itself; probe wave 11 (a live siege, outfitting, a ship sunk, marriage); rhost's Ctrl-C path.

---

## 2026-11-14 (wave 10) — a loan granted, church / feast / bribe, a price guarantee, the siege machinery

Four subagent drivers (`tools/drive/tasks/{grant-loan,social-acts,price-guarantee,siege-watch}.md`), each `rd check`
PASS + `rd verify` MATCH (bunker; verifies waited ~30 min for a slot: the pool cap of 4), filed; `det -n 3` PASS
(Windows, 1 hash each, no new volatile slots). Findings all in economy-records.md.
- **grant-loan** → rd-grant-loan: a granted loan is the taken loan's type-1 scheduler record with lender / borrower
  flipped; five interest levels; the compounded sum arrives once on the due day.
- **social-acts** → rd-social: church donation, feast (guests = pct × population, goods table 0x6734e8) and bath-house
  bribe (stored per town, +0x6dc..+0x6df) all raise the per-town float merchant +0x120 + town·12.
- **price-guarantee** → rd-price-guarantee: kind 0 pays loads × price per hand-over; 3 / 7 settles as +26 reliability,
  no money, no letter.
- **siege-watch** → rd-siege-watch: town+0x2c8 bit 0x10 = siege and the whole flag table (by the tooltip code); the
  per-town siege object and the prince countdown; no siege live in the window (a valid result).
- **Hook:** the convoy at-sea step `0x502110` (`convoy_move_step`) hooked — a full-state shadow of every call ran the
  corpus at ~13 fps, so shadow mode samples 1 call in 16 (see the commit for the evidence). A Ctrl-C'd rhost batch now
  stops its job script first (it had kept launching runs).

---

## 2026-11-14 (wave 9) — a contract fulfilled, a public convoy, the Fire, the tutorials

Four subagent drivers (`tools/drive/tasks/{contract-trader,public-convoy,fire-play,tutorial-survey}.md`), each `rd
check` PASS + `rd verify` MATCH, filed; `det -n 3` PASS (Windows, 1 hash each, after 12 more external-pointer slots
joined volatile.txt → every expected.json re-blessed, only state_sem moved); `corpus --check --hybrid` PASS 46/46.
- **contract-trader** → rd-contract: a Trader (reliability 21) takes "Bonus for wool in Rostock", hands 7 loads to the
  broker in the tavern (op 0x51 → 0x53c050), is paid 12,257 at the deadline (0x4e6744; reliability +61). The accepted
  contract is a scheduler record indexed from the target town's +0x830. economy-records.md.
- **public-convoy** → rd-public-convoy: convoy +0x14 = 0 for public (3 private), a 5-day departure countdown, the
  guild's "public convoys" list; no AI joiner. ships-convoys.md.
- **fire-play** → rd-fire: "Fire in Luebeck" 22 Apr 1358 (town +0x2c8 bit 0x8000), 71 of 264 buildings destroyed, the
  building list / free chain / construction chain decoded, two Half-timbered Houses ordered and finished. economy-records.md.
- **tutorial-survey** → rd-tutorials: parts 2–5 are fixed page sequences (the tutorial object 0x6ee120 watches no
  state); part 5 starts inside a manual battle. game-guide.md.

---

## 2026-11-14 (wave 8) — a battle won, a year of elections, the Black Death, a guild auction that never came; three ports

**Ports (between the waves):** the convoy route step `0x503230` (`convoy_route_continue`, hooked: 4 calls, 0
divergences, replace PASS); the timer wheel's opcode-2 date rebase (the flying trader's 12 records; `ws_timerops` 0 /
37 loads) and the tutorials' .pst cursor (`ws_pst` 0 / 28) — both exposed by wave 7's mission scenarios.
**Tools:** rh_thread's cap of 8 retail threads (a year of popups killed rd-year-1; now 256, dead fibers freed).

Four subagent drivers (`tools/drive/tasks/{battle-won,year-election,plague-play,guild-bid}.md`), each `rd check` PASS
+ `rd verify` MATCH, filed. ~140–300k tokens, 10–25 min per probe.
- **battle-won** → rd-battle-won: five crayers from the Reorganisation fleet captured Beneke's cog; firing is
  automatic (Space does nothing), capture mode per ship, the battle object's counts +0x658 / +0x65a. ships-convoys.md.
- **year-election** → rd-year-1 / rd-year-2 (chained: the thread cap): every election in the 12 electing towns gave the
  placeholder 0xfc (no merchant of home rank ≥ 5), so favour decay stays unreached; +0x6f3 = consecutive re-elections.
  game-world-tick.md.
- **plague-play** → rd-plague: 9 game weeks; the plague = town+0x2c8 bit 8 (no popup), +0x2d4 is the POPULATION
  (economy-records.md corrected), the spread London → Cologne → Hamburg → Bremen → Lübeck → Rostock.
- **guild-bid** → rd-guild-wait: no auction reached Lübeck in 4½ months (a valid negative); the generator `0x4dd400`
  and the state machine `0x4e2cd4` read. economy-records.md.

---

## 2026-11-14 (wave 7) — the guild + a ship auction, a convoy on a route, a manual battle, every campaign entry

Four subagent drivers (`tools/drive/tasks/{guild-auction,route-convoy,battle-manual,missions-survey}.md`), each `rd
check` PASS + `rd verify` MATCH, filed as 8 scenarios; `rhost.py det -n 3` PASS on the Windows real device, 1 semantic
hash each (after `--calibrate`: 15 external-pointer slots joined `volatile.txt`, so every expected.json was re-blessed —
only `state_sem` moved, frame / rng / fb unchanged). ~130–200k tokens, 10–20 min per probe.
- **guild-auction** → rd-guild-auction: the fee (21,200) paid with a loan; membership = merchant +0x468 (a bit per
  town); a registered ship = status 0xc + a scheduler event type 10 in `[0x6dd73c]`; sold on the day to an AI merchant
  for 8,300 − the guild's 10 %. economy-records.md. `save:ed2ded57581a`.
- **route-convoy** → rd-route-convoy: Auto trade works for a convoy; the route lives on the LEAD ship (+0x136 / +0x132);
  the convoy trades as one, member-list head first. **`0x503230` reached: 1,779 calls** (coverage). ships-convoys.md.
  `save:1f85c53f57c9`.
- **battle-manual** → rd-battle-manual: the manual view = `speed_mode` 2; the 0x6e55d0 battle object lives through
  the whole battle; boarding lost, the snaikka fled; no letter (popups only). Firing not understood (no hits).
  ships-convoys.md. `save:1b9ce04cdfb3`.
- **missions-survey** → rd-missions-start-1/2/3, rd-missions-load-1/2: all 5 remaining campaign entries + tutorial 1
  started, saved, loaded back; the Fire carries an AI player for one day (`fire0`), Reorganisation and Poor Harvest have
  AI traders owning buildings (the `ws_gw` walk), the flying trader is a 21-town map, tutorials cannot be saved.
  engine-quirks.md #93, save-game-format.md, game-guide.md. `save:d5ccb360e8f2`.
- **Tool:** the headless fake D3D9 never freed a device (a self-reference via the back buffer): a session died after ~10
  screen-mode switches; fixed (6ead96e). Found by the missions driver, which chained 5 runs around it.
- **RE (read-only, while the drivers ran):** town+0x6f1 is the mayor — the gate that keeps favour decay `0x4f9220`
  unreached (game-world-tick.md).

Evidence: `corpus --check --hybrid` PASS 37/37 (Windows, after the re-bless).

---

## 2026-11-14 (wave 6) — convoy trading hooked; leave / dissolve, a repair, the notices gate, and the first save with a pirate unit

- **Hook:** the convoy trade op `0x539300` (`trade_op_convoy`, op 0x19 / 0x1a) — shadow 8 calls / 2 scenarios, 0
  divergences; `corpus --check --hybrid` PASS 25/25.
- Four subagent drivers (`tools/drive/tasks/{convoy-leave,repair-damage,town-contract,campaign-start}.md`), each `rd
  check` PASS + `rd verify` MATCH (Windows box over wifi), filed. ~125–145k tokens, 5–8 min per probe.
  - **convoy-leave** → rd-convoy-leave: "Disband convoy" on a member = leave, on the leader = dissolve (one op 0x17);
    leaving does not resync the convoy's capacity / speed; dissolve frees the record but leaves leader / capacity
    stale. ships-convoys.md. `save:e82ef8e925df`.
  - **repair-damage** → rd-repair-damage: the sea battle's snaikka repaired in Lübeck: paid up front (`0x52acd0`,
    cost formula `0x52a9e0` = the dialog's 115), no materials, the yard adds 100·w hp on the town's daily tick
    (`0x508aa0`). ships-convoys.md. `save:abd24843513b`.
  - **town-contract** → rd-town-notices (a refusal, verified): the notice table `0x6de530` mapped; Accept `0x5e7730`
    needs reliability merchant+0x22 ≥ 20, which tracks 20 × home rank — a Shopkeeper never gets a contract (game
    guide corrected). economy-records.md. No end save.
  - **campaign-start** → rd-campaign-blackdeath: "Mission: The Black Death" starts with the pirate controller (count 1:
    two pirates + a prize), saved in game and loaded back — **the first corpus save carrying the AI-player block**
    (quirk #93 runtime note). `save:80e4801df1a6`. The unit is freed within ~3 game days.
- vars.json +7 names (reliability, rank_home, notices, ship_spend, cv_free_head / cv_active_head, aip_count).
- **The loader on the first mission save:** rd-campaign-blackdeath made two loader checks diverge for the first time —
  `ws_aiplayers` (the player's embedded node graph, `0x61a1d0` / `0x619450`, which earlier ports had taken for
  global nav state) and `ws_gw` (the AI-trader building walk inside `0x627ad0`: `0x5252f0`, `0x632780`, `0x62b2b0`,
  `0x62e810`, skipped as "derived" until a save had AI traders owning buildings). Both ported; full verify: every
  loader check 0 divergences (16 loads / 15 scenarios).
- Tool notes (FRONT): `rd text` on the sea map needs an on-screen filter; no "panel settled" signal; `--until` + F12
  overshoots; a cross-run `rd ram diff`; `rd eval` at a past frame (already listed).

---

## 2026-11-14 — the owner looked at hidden-run frames (showcase)

A private showcase page of agent-played clips + stills (rhost headless frames via `rd strip` / `rd look`, ffmpeg) was
reviewed by the owner: the hidden runs look like the game. That closes the "glance at a hidden-run shot" human item.
Building it found `rd strip` replaying no inputs past FROM (fixed: keep_trace).

## 2026-11-14 (wave 5) — convoy trading, the Kontor manager, a hired pirate, a sea battle

Four subagent drivers (`tools/drive/tasks/{convoy-trade,manager,hire-pirate,sea-battle}.md`), each `rd check` PASS +
`rd verify` MATCH (Windows box over wifi), filed as `rd-*`. ~140–250k tokens, 6–15 min per probe.

- **convoy-trade** (from `save:d3f695679db1`): the convoy trade op `0x539300` reached for the first time (buy + sell):
  the window shows the members' sum; buys fill and sells drain in member-list order, not lead first. `save:d9e2d078596a`.
- **manager**: hired (10/day); office +0x2f2 person, +0x2f4 limits (sign = action), +0x354 targets, +0x3b4 store bits,
  +0x2d6 bit0; he trades daily in the town routine at `tick%256 == 8N+7`, booking on the +0x4b0/+0x4b4 pair.
  economy-records.md. `save:a14b62114a1d`.
- **hire-pirate**: the snaikka goes owner 0xff / status 0x12 under the pirate captain, refitted at an off-map hideout,
  two booty letters (+7,949). The 0x6e55d0 object exists only for ~5 ticks of a battle: an in-game save carries no
  quirk-#93 unit (that still needs a mission start). `save:e66372e2c385`.
- **sea-battle**: pirates never attack a low-rank player (0x515360 gate read from the decompile), so the convoy hunted
  Stoneheart (Beneke) and lost — auto-resolve, the crayer captured, the snaikka fled; convoy status 0x14 = in battle.
  `save:34defd1f5237` (a world with the pirates after a battle).
- Docs: ships-convoys.md, economy-records.md, ui-map.md; vars.json (+17 names); DRIVER.md facts.

Evidence: `rhost.py det -n 3` PASS on all 4 (1 semantic hash each, Windows real device); `corpus --check
--bless-missing` 25/25.

## 2026-11-14 (wave 4) — a convoy, a route that keeps trading, Improve / rename, weapons + the tavern trader

Four subagent drivers (`tools/drive/tasks/{convoy,route-steady,repair,weapons-trader}.md`), each `rd check` PASS +
`rd verify` MATCH (all on bunker: the Windows box was on wifi, `RHOST_WIN=win-wifi`), filed as `rd-*`. ~150–180k
tokens, 39–43 min per probe, about half of it waiting for a bunker verify slot (pool cap 4).

- **convoy** (from `save:8ef081239342`): the first "Create convoy" was refused — a lead needs crew ≥ 20, a captain,
  hp ≥ ½ and **weapon strength ship+0x120 ≥ 67** (`ship_is_ready` 0x519c40; the guide's "10" is the display scale).
  Weapons bought (smith → Office → Weapons mode), 12 sailors, a captain hired in Torun, convoy formed there, the
  snaikka joined in Lübeck ("Join convoy X"; the guide's right-click opens "Move sailors"), sailed to Rostock.
  Convoy record matches ships-convoys.md; end save `save:d3f695679db1` (a docked two-ship convoy).
- **route-steady** (from rd-auto-route's end): the first edit still halted — Lübeck's beer market was EMPTY, which no
  limit fixes. Reversed beer + iron goods both ways: ~19 round trips in 37 days, never halted, money 29,361 →
  35,690. The route-stop limit's sign IS the action (`+0x1c + 4·good`). `save:5234c757f877`.
- **repair**: a new game's crayer is already level 2 (Improve greyed) and undamaged (Repair greyed), both silently;
  rename works (name pool 0x6ddaa0). A snaikka ordered + Improved to level 1: capacity ×0.8, hpmax ×1.2 at once,
  status 7 while the yard repairs the gap, materials from the town's stock.
- **weapons-trader**: the office / town weapon stock (+0x124 + 4·T, weight units; cutlasses +0x2bc), the ship's 24
  mount bytes (+0x13c; the crayer has 4 small catapults), the tavern people bytes (town +0x83c..0x83f), the trader's
  deal (15 timber for 562 into the Office), the dealer's hand weapons (cargo wares 20–23).
- Layouts → ui-map.md; names → vars.json (13); ships-convoys.md / economy-records.md; DRIVER.md facts; game-guide
  corrections (convoy threshold, right-click).
- Tool notes from the drivers (FRONT): editing rhost sources while drivers run makes `rd` rebuild under them (it
  happened: a link error mid-session, recovered by a replay); `rd endsave` without an in-game save hands back the
  start SHA; `--until` already true stops mid-click; verify's wait for a slot is reported as replay time.

Evidence: `rhost.py det -n 3` PASS on all 4 (1 semantic hash each, Windows real device); `corpus --check
--bless-missing` 21/21.

## 2026-11-14 (wave 3) — loan, shipyard, a route left alone, a business; the affordability solver hooked; the op record's amount; Vto's HMMIO made deterministic

Four subagent drivers (`tools/drive/tasks/{loan,shipyard,route-months,production}.md`), each `rd check` PASS +
`rd verify` MATCH, filed as `rd-*` scenarios. ~110–195k tokens, 9–29 min per probe.

- **loan**: the lender had no offer on day 1 (empty offer slots, town +0x9c9), one appeared within ticks; 3,550 for
  9 weeks at 3.1 %/week, repaid after 5 days for the full 4,672. Open loans = type-1 records in the scheduler pool
  `[0x6dd73c]` (0x539dc0). economy-records.md.
- **shipyard**: a snaikka for 12,977 (paid in full); the order is a ship record from the start (status 0xe, hp =
  progress, head of the player's list, yard list town +0x81c); promised 20 Sep, delivered 13 Aug; 10 sailors hired.
  The end save `save:8ef081239342` has two ships in Lübeck — the start for convoy probes. ships-convoys.md.
- **route-months**: the route runs two round trips and then **turns itself off** ("no destination specified", op 0x24
  from 0x518860): Lübeck's beer rose above the stop's price limit, a round with no trade halts the route. Both legs
  lost money (captain's reports −12, −18). The captain's wage rises on the weekly tick; the 1 Aug tick does not touch a
  route ship.
- **production**: a Brickworks in Lübeck (1,000 + 1,043 materials, 5 days), 2,010 bricks/day from 1,005 timber/day
  out of the Office. Buildings are 8-byte entries at town +0x75c; the office holds the per-good production /
  consumption totals (+0xc4 / +0x64). economy-records.md.
- Layouts → ui-map.md (lender, shipyard, sailors, construction menu); names → vars.json; DRIVER.md facts.
- **The affordability solver `0x52f3e0` hooked** (`econ_solve_affordable`, stdcall in/out shadow). Its first run found
  a real port gap in the trade ops: retail stores the realized amount in the op record (op+4) — **0** when the solve
  finds nothing (the unaffordable 1-barrel buy of rd-ship-office-transfer, f1185) and on the sell's empty-hold clamp;
  the port only returned it. `trade_op_{sell,buy}_op` now take the slot in / out like retail (42b86ac).
- **Vto.dll's HMMIO** (`SKDN_InitVideo` keeps `mmioOpenA`'s handle at record +0x34 — a winmm heap pointer): an event
  video (the "snaikka finished" one) made rd-shipyard hash 3 ways in 3 det runs. Masking the arena address in
  volatile.txt was tried and is wrong (that address holds stable data in 10 other scenarios: their hashes moved);
  rh_handles.c now hands out sequence-numbered HMMIO tokens (0x7D000000+, in the savestate) and translates them back.
- rd: `rd ram` refuses a non-hex / > 32-bit address (a decimal one used to kill the session: `strtoul` overflow →
  `mem_ok` wrapped), and prints the live server's error instead of a hex-decode crash.

Evidence: `rhost.py det -n 3` PASS on all 4 (1 semantic hash each, Windows real device); `corpus --check
--bless-missing` 17/17. rhost shadow + replace: see the commit.

## 2026-11-13 (wave 2) — four more agent-driven scenarios: a month boundary, ship ↔ Office + the affordability clamp, the first automatic route, save → load

Four subagent drivers (DRIVER.md + `tools/drive/tasks/{month-boundary,ship-office-transfer,auto-route,save-load}.md`),
each `rd check` PASS + `rd verify` MATCH, filed as `rd-*` scenarios. ~85–210k tokens, 11–13 min per probe.

- **month-boundary** (from the tour save): the speed table (`ms_per_tick` 468 / 351 / 234 / 117 / 78; very fast ≈
  1,000 frames per game day) and **F12 fast-forward** = `speed_mode` 0x6dfc1c (it is the FF flag, not "mode0/1"), paced
  by `ff_ms_per_tick` 0x6dfbc8 = 2 (~26 frames/day); popups and clicks end it. The favour decay `0x4f9220` writes
  merchant **+0x120** of the town's own merchant only (the port's econ_tick.c agrees); the player's +0x124 favour does
  not decay. The month change writes no letter; the tax bill is weekly.
- **ship-office-transfer**: the trade window's four modes (Ship ↔ Office at 1150,480); **retail clamps a Max buy to
  the money** (85 of 111 barrels, 29,882 → 121) and silently ignores an unaffordable 1-unit buy.
- **auto-route**: a new game's ship has no captain and Lübeck's tavern has none; the person pool (SHIPS+0, "side
  records" until now) holds captains and pirates (kind byte +8), towns list theirs from town+0x82e. Hired in Torun,
  set Lübeck (buy beer) → Rostock (sell), the ship ran both legs alone. Route stops 0x6dd72c stride 0xdc; the active
  flag is ship+0x136 bit0 (+0x15c stays 0 for a lone ship). ships-convoys.md updated.
- **save-load**: an in-game save, a changed day, the load: money / date / tick / stocks / turnover / game speed all
  restored exactly. `buy_turnover` resets daily. `save:6ad1d3cc383c`.
- Names → vars.json (ship_captain, ship_autotrade, route_*, persons, town_tavern_head, ship_salt / ship_beer,
  ff_ms_per_tick; notes fixed); layouts → ui-map.md; DRIVER.md facts.
- rd fixes: `rd endsave` on bunker sessions (the disk dir came back empty: `session_file` now tars directories);
  `rd verify` waits for a slot on the session's host instead of ending without a verdict when the pool is full.
- Coverage: the corpus now reaches `0x52f3e0`, `0x53d3c0`, `0x518860`, `0x52a020` (FRONT).

Evidence: `rhost.py det -n 3` PASS on all 4 (1 semantic hash each, Windows real device); `corpus --check
--bless-missing`: 4 blessed, the other 9 PASS (13/13).

## 2026-11-13 — the agent-driving methodology (openrecet's `rd`, Kirby playbook) on Patrician 3: headless retail, three hosts, savestates, live server, `rd`, API driver

- **Headless retail** (`tools/rhost/rh_dev9.c`): a fake Direct3D 9 under GOG's DirectDraw wrapper. `--d3d-census`
  counted what the wrapper uses on the real device (~45 methods: sysmem surfaces it locks, one UpdateSurface /
  StretchRect / DrawPrimitiveUP / Present per frame); the adapter answers (140 modes, CheckDeviceFormat, caps) were
  recorded on the Windows box (`ref/d3dref-win11.txt` → `rh_dev9_ref.h`). The wrapper's heap / VirtualAlloc / timer
  go to a deterministic DEV region (0x60000000, reserved first thing in `main`). Top-level windows are message-only
  (wine without X refuses others). Screenshots read the SGL back buffer, so **headless pictures are the real frame**.
  Evidence: on Windows headless ≡ real device on all 5 corpus scenarios (frame, RNG, semantic hash, save bytes);
  headless 590–2,459 fps vs 157–502 real.
- **Three hosts**: `rhost.py --target wine` (maximus, no X) and `--target bunker` (`tools/bunker`, the temporary
  NixOS box, own `om-bunker` pool 4 G / 6 CPUs) beside Windows. Wine / bunker match Windows in frame, RNG and
  `.pat/.pst` bytes; the state hash differs by OS-environment slots (TLS indices, CPUID → ijl11 decode paths, system
  colours) and P2.CFG by one INI blank line (FRONT: host equality).
- **OS leaks closed**: WM_GETOBJECT / WM_IME_* (desktop windows only) kept from retail — MFC's message cache stored
  them; USER / GDI handle values masked by value in the semantic hash (wine numbers stock objects per process).
  Corpus re-blessed for both (intended).
- **Main-loop coroutine** (`rhost.c`): the host takes over at main_loop_driver's call of main_loop_body (0x4b70c5)
  and runs each iteration on the game stack at the native depth; re-entrant through a context stack, because every
  modal screen (new game, load, menus) runs a nested driver from inside the body (a single-level coroutine tangled
  them: one extra RNG draw at the new-game transition). Transparent: the corpus hashes did not move.
- **Savestates** (`rh_snap.c`, openrecet's): anchor + write tracking + dirty-page slabs over every module's data (the
  wrapper's too), the arena, DEV, the fixed page; plus the overlay disk (all files, re-captured by generation), handle
  numbering, fiber / input / Miles / display / registry tables; refused while a retail fiber lives. Touch-before-write
  wrappers on retail's imports and the wrapper's kernel32 file reads (a rewritten user32 slot of the wrapper got its
  detour patched into our wrapper: AV). `--snap-test 700:1400:2` PASS on rh-newgame and rh-campaign-church.
- **Live server** (`rh_live.c`) + **`rd`** (`tools/drive/drive.py`, `./rd`): P3's input model (mouse / key ops,
  `cg:` game coordinates through the menus' 4:3 fit), screen text from the SGL's one text function `sub_500EEE0`
  (labels, values, the top bar), free pictures, explore, check / verify / file, sessions on win (WMI session 0,
  content-addressed exe, ~820 in-game ticks/s) → bunker → wine (~300/s). `rd verify` MATCH after the handle mask.
- **API driver** `tools/drive/agent.py` (+ `agent.sh --check-credit`); default = subagents on the session's model.
- **Game knowledge** for drivers: `docs/reference/game-guide.md` (manual, the game's own mission / town data,
  community guides). Named state: `tools/drive/vars.json` (GAME_WORLD date / tick / counts, the player 0x6dfc14,
  money provisional).

## 2026-10-23 (pm127) — rh-voyage-1 (the owner's chained play: trading + a campaign load) joins the corpus; **the save loader verified against retail** (compare-after, stack-transparent hooks); the loader's reweigh made retail-exact

- **rh-voyage-1** (`8901a87`): `record --from rh-trade-1`, 9,854 frames. det -n 3 PASS (1 semantic hash),
  its replays end with the live recording's disk state (7 files); corpus 5/5. It adds the `.pst` reader
  (`FUN_0054da60`). Correction to pm126's note: the `.pat` loader was never unreached (rh-trade-1 loads the
  campaign start at f161, rh-campaign-church at f332). The worldsave readers still unreached are
  sub-readers for records these saves lack.
- **The loader vs retail** (`tools/rhost/rh_wscheck.c`, `CHECK_HOOKS`: shadow only, no replace). The
  hooks sit on `FUN_00549f40` + its 7 sub-readers + `FUN_0054da60`; at each return the port's reader
  parses the same bytes and the hook compares the cursor and every record image with what retail left in
  memory, pointer slots by their pointees. **0 differences** on all 3 loads: GAME_WORLD ~1.0 MB per load,
  SHIPS 137 KB, pending ops, timers, the AI manager, `.pst` 463 KB. Three exclusions, each traced to its
  writer (save-game-format.md §Verified): `gw+0x88` (ctor byte; `--watch-write` showed neither the reset
  `FUN_00530230` nor the walk writes it), the merchant name pointers (re-derived by the NAMES block, which
  also rewrites merchant +0x1c bit 7: a port post-load gap, FRONT), the 16th slot list. A mutation test
  caught value changes (37 merchants, 127 ships) but not byte-order slips in fields that read the same
  either way.
- **A shadow hook must be stack-transparent.** The first (C-wrapper) version reported 0 differences while
  changing rh-trade-1's and rh-campaign-church's end state: retail reads uninitialized stack (quirk #98),
  and the wrapper frame + the parse on retail's stack changed what it read. Now asm thunks jump into
  retail at the caller's ESP, restore the return-address slot afterwards and run the check on rh_scrub's
  system stack; every verify run ends with the pure hashes (in-process-retail-host.md §7).
- **`worldsave_ship_reweigh`**: the loader's per-ship reweigh was a second transcription (double product,
  saturation). It is now ships.c's retail arithmetic (m32 spill, `__ftol` low dword, quirk #106). Oracle
  `ws_ship_reweigh`: 0 / 1M (the old: 1M / 1M). `cstd_diff`: 8 flag-dependent functions left (was 11).
- Tooling: the IDA knowledge pack named 4 readers `*_free` (their free functions sat under the readers'
  section comments; reordered, so `show.py` now says `worldsave_gw_read_52FB60` etc.). The IDA export now
  logs Hex-Rays' failure reason ("call analysis failed (code -12)", 12-16 functions depending on the
  database state; FRONT) and retries once uncached.

Evidence: `rhost shadow: ws_gw / ws_ships / ws_pendops / ws_blk4 / ws_timerops / ws_aiplayers / ws_names / ws_pat 3 calls / 3 scenarios, ws_pst 1 / 1, 0 divergences (every verify run ends with the pure hashes); econ_price_sell 131,004 / 4, econ_price_buy 48,620 / 4, trade_op_sell 246 / 2, trade_op_buy 242 / 2, 0; oracles 7 x 1M 0 mismatches (ws_ship_reweigh new); corpus --check PASS 5/5, --check --hybrid PASS 5/5`.

### Next session — likely picks

1. Hook what the corpus reaches (FRONT ★): the ship tick walk `0x506720`, econ_tick, mtrack, the office
   trade ops `0x53d2b0` / `0x53d3c0`. Use the stack-transparent thunk for any hook that runs much port code.
2. The owner's next chained play (Human queue: trade routes, Kontor transfers, a month boundary).
3. The port's post-load gaps (FRONT) once `worldstate` drives the sim from a save.

## 2026-10-23 (pm126) — rh-trade-1 (the owner's trading play, ends in a save) joins the corpus; saves become run state (`record --from`); two rhost bugs (det ran VISIBLE; fiber handle reuse); `__ftol` = low dword (quirk #106); trade_op sell/buy verified (shadow 280 calls, hybrid PASS)

- **det opened a window every run** (`766bb5a`): its `--show-rows` shared argparse dest `show`
  (default 30), and the run builder passed `--show` for any truthy value. Since the first rhost
  commit. `--show` now only for an explicit True.
- **Saves are state** (`6135ed7`): the overlay writes into `<rundir>\disk\`, so a run's disk state is
  one folder → a content-addressed blob in `tests/scenarios/_saves/` (gitignored). `endsave`,
  `record NEXT --from PREV`, `corpus --check --bless-missing`; det compares its runs' blobs. The live
  recording and every replay left **byte-identical** saves (AUTO + test-early, P2.CFG `ZEIT=5`).
- **Fiber handle reuse** (same commit): rh_thread knew fibers by their REAL event handle and retail's
  CloseHandle really closed it. When the kernel reused the value for MFC's startup event, the
  `CWinThread::CreateThread` wait returned at once, and VTO.dll's video thread (`SKDN_StartVideo`,
  f37789 of rh-trade-1) ran on a dead frame (AV in `_AfxThreadEntry`). It came and went with the
  handle history: det PASS ×3, then a rebuilt host crashed. The events now stay open.
- **quirk #106** (`c0645f5`): MSVC6 `__ftol` is `fistp qword` + `eax`, so out of int32 range it
  wraps mod 2^32. `x87_ftol` fixed; `ship_reweigh` made retail-exact. New oracle (whole 0x180-byte
  record): 0 / 1M (old port: 1M / 1M; without the m32 spill: 264,187).
- **trade_op verified**: `tools/rhost/rh_views.c` builds the port's structs from retail memory by
  the documented offsets and writes them back field by field, so the full-state shadow also checks
  the offsets. Ship sell / buy (`0x537340` / `0x537450`) on rh-trade-1: 140 + 140 calls. Everything
  matched except 33 favour floats 1 ULP off (trade_book's double chain; retail spills m32 at every
  step). After the spill-exact rewrite: **0 / 280**; `corpus --check --hybrid` PASS 4/4 with the
  port replacing them. The host test's reference was the same idealized double; it is re-transcribed
  from the disassembly.

Evidence: `rhost shadow: trade_op_sell 140 calls / 1 scenario, trade_op_buy 140 / 1, 0 divergences;
econ_price_sell 123,688 / 3, econ_price_buy 43,749 / 3, 0; replace: corpus --check --hybrid PASS 4/4`.

## 2026-10-23 (pm125) — the owner's first recording crashed on a building click: retail reads uninitialized heap (quirk #105) → uninit-fix; the play becomes scenario `rh-campaign-church`

The owner played the campaign start (Lübeck, 13 May 1300) and clicked the church. AV at `0x46b49d`:
the interior-animation frame loader stored through a NULL array. Cause: the building scene's mode
`+0x1d30` is never initialized by retail, and rhost's recycled heap block held a pointer there, so
the animation path ran without its allocator. (Traced with `--trap` / `--watch-write` on the replay;
the recording reproduces the crash exactly.) Fix: OpenSummoners' site D: zero every arena block and
every module's MSVC6 small-block allocation (fixed-VA stub). The replay now opens the church interior.
`volatile.txt` 19 → 23 (calibrated); det PASS ×3 (1 hash each); corpus re-blessed, `--check --hybrid`
PASS 3/3; oracles 0 mismatches. rh-newgame's end RNG changed: stale heap bytes were steering
logic there too. `FUN_005cbf30` frees the frames without resetting the kind: a second latent path
(noted in #105).

## 2026-10-23 (pm124) — record works (it hung invisible); Frida + MCP retired; **gnu11 audit**: port builds `-std=gnu11`, `src/x87.h`, 5 float functions retail-exact by oracle (2 real port bugs)

Same day as pm123; the owner's first round of feedback.

- **`rhost.py record` hung with no window** (`395076c`). The queue runner starts rhost
  `-WindowStyle Hidden`, and Windows applies that to a process's first `ShowWindow(SW_SHOW)`.
  Now retail's show / z-order calls get the hidden run's flags in both modes; `--show` places
  the window top-centre and raises / flashes it host-side; a click focuses it (eaten, not
  recorded). OS-sent messages during retail's PeekMessage, and OS-posted registered messages
  (a real "TaskbarButtonCreated" arrived as 0xC103 = retail's 4th registered name), are kept
  from retail. Proof: the show path ends in the hidden run's state hash; an off-screen record
  and its replay differ only in masked slots. Ctrl-C stops only our own batch (exe path + batch
  id). OpenLords2 (`C:\ol2-*`) is on the sibling list now.
- **Retired** (`8875f0d`, owner decision): the Frida retail drive and the live-probe MCP
  (`.mcp.json` removed; entry points marked RETIRED; `tools/xcheck/` goes with the daemon).
- **gnu11 audit** (`docs/findings/x87-float-semantics.md`, quirks #103 addendum + #104):
  `tools/analyze/cstd_diff.py` compiles every `src/*.c` both ways: 17 functions + 1 data section
  differed (15 float, 1 builtin `strnlen`). `tools/analyze/x87_ops.py` shows retail's spill
  widths, which differ per function (m32 vs m64). New `rhost.py oracle NAME|all` (openrecet's P1):
  retail's function is called directly on 1M inputs in-process. Favour decay `FUN_004f9220` and
  the cargo folds `FUN_00517fe0` / `FUN_005180c0` / `FUN_005007a0` / `FUN_004ff6f0` are now
  rewritten per `src/x87.h`: **0 mismatches each, under c11 and gnu11**. Before: 2–23% off.
  Favour decay (double `0.0001` vs retail's `0.0001f`) and ship stow (retail stores the rounded
  sum first) were wrong under BOTH flags. Port + tests build gnu11; host suite 32/32; rhost
  shadow 72,919 + 5,213 calls 0 divergences; hybrid PASS 2/2.
- Side findings: the standalone port never sets retail's CW 0x027F; `ship_t` has no `+0x4c`
  member (later fields 4 bytes below their comments). Both are in FRONT.

### Next session — likely picks

1. The owner's recording (`rhost.py record rh-trade-1`) → `det` → `corpus --bless`; then shadow
   the trade functions it exercises.
2. The 6 remaining flag-dependent float functions (FRONT): read the spills, `x87.h`, an
   oracle each (`ship_reweigh` and `book_favour` look oracle-friendly).
3. Port CW 0x027F + port-side determinism.

## 2026-10-23 (pm123) — METHODOLOGY RESET: retail runs **inside our process** (rhost), hidden + deterministic, on the Windows box; IDA 9.4 replaces Ghidra; first port functions verified on identical state (0 divergences / 78,132 calls)

The owner asked for openrecet's methodology (its 2026-10-13 reset, since adopted by
OpenSummoners and DioramaEngine), run on the Windows 11 machine, with the game **hidden**
instead of taking over the screen. Decision record: `docs/audits/2026-10-23-rhost-methodology.md`;
internals: `docs/findings/in-process-retail-host.md`; usage: `tools/rhost/README.md`.

- **IDA 9.4 headless export** (`a39fbd5`, `tools/ida/`): p3 7,812 fns, sgl 2,672, plus
  Archiver/AIM/VTO/GOG ddraw; 0 decompile failures, ~4 min. `show.py` / `peek.py`;
  `gen_knowledge.py` feeds port provenance back as IDA names. The derived ledger/frontier now
  read `functions_ida.tsv` (FLIRT lib flag separates the linked CRT/MFC): 307/5,527
  engine-proper functions touched (5.3%), frontier 562.
- **rhost** (`eca91ae`, `f04ee60`, `tools/rhost/`): `Patrician3.exe` + 7 DLLs hand-mapped at
  fixed slots in a 0x5200000 .bss hole; virtual clock (the 20 ms limiter ⇒ exactly 50 fps
  virtual), fibers with per-fiber TLS (the music-fade thread), fixed heap arena / handles /
  file views, overlay + canonical configs, fake registry, silent virtual-time Miles, system-stack
  scrubbing, MFC hash fix, scripted window-message input + a recorder. Runs under its own queue
  runner `om-rhost-runner` (`C:\om-rhost\`), never visible: fake 1280x1024 desktop, no mode
  change, off-screen non-activating windows, GOG wrapper sandboxed (its D3D9 device forced
  windowed). New quirks #98–#103 (std::string allocator byte, MFC handle hashing, GOG IAT
  patching + DEVMODE, SGL probe/unload/reload, limiter + fade thread, price float32 spills).
- **Gates green:** `det rh-boot` / `det rh-newgame` PASS (4 runs → 1 semantic hash; 19
  calibrated pointer/handle slots), ~430 fps to the menu, ~150–200 in game.
- **First hybrid proof** (`987aa4a`): shadowing `econ_price_sell` / `econ_price_buy`
  (`FUN_0052e1d0` / `FUN_0052e430`) found 5 one-gold mismatches in 78,132 real calls — the port
  didn't round to float32 where MSVC6 spills, and under `-std=c11` `0.6f` evaluates as long
  double (quirk #103). Fixed → 0 divergences; with both REPLACING retail, `corpus --check
  --hybrid` matches the end state and every presented frame's hash.
- **Coverage** (`rhost.py coverage rh-newgame`): exe 2,581 / 6,715 non-lib fns hit (30.6% of
  bytes), port references 191 of them (14.3% of hit bytes); SGL 516 / 2,280 (22.4%).
- **Legacy now** (kept, not extended): the Frida retail drive + anchor traces, the live-probe
  MCP (failing to connect anyway), `tools/xcheck/`, the Ghidra exports. `docs/FRONT.md` is the
  new hand-edited front injected into STATUS.md; the old front is in `docs/archive/`.

### Next session — likely picks

1. **Grow the corpus** — the human recordings in FRONT's queue (`rhost.py record rh-trade-1`),
   then scripted menu traces; every new scenario gets an `expected.json` via `corpus --bless`.
2. **Re-verify the earlier "byte-faithful" ports under rhost** — one hook row each
   (`econ_tick`, `ships`' pure helpers, `mtrack`, `trade_op`), shadow first; non-pure ones via
   `rh_shadow_ex`. Each divergence is either a port bug or a new quirk.
3. Port-side determinism + `portshots`, and decide c11 vs gnu11 (quirk #103) before more float
   code is verified.

## 2026-07-10 (pm122) — PORT: the ship walks land — **`FUN_00506720` is COMPLETE**: `ships_tick` is the whole retail SHIPS per-tick step in C, host-tested (`test_ships` 407→475)

Immediate follow-on to pm121 (same session): the port-list and sea-list
walks + their callee layer, byte-read then ported (`4ac9977`):

- **`ship_depart_prep`** (`FUN_00516bc0`, upgraded from a seam to a port):
  harbor-point park via the existing `town_approach` seam (the same
  `0x6ddbb0` table) + route plot via the NEW `nav_plot` seam
  (`FUN_00445010` + the `FUN_005169c0` eta estimate).
- **`ship_launch`** (`FUN_005090e0`): the cast-off — with the lone-ship
  in-transit ledger asymmetry pinned (lone ships post BOTH town ledgers
  at the DEST; the convoy gate posts src/dest split; the finish-dock
  reverses both at the dest).
- **`ship_depart_veto`** (`FUN_00519eb0`): the AI convoy-pooling step —
  join an OPEN waiting convoy on the same leg, else form a 5-day join-me
  convoy (`convoy_form`), else sail alone. With it came the **convoy
  allocation band**: `convoys_grow`/`convoy_init`/`convoy_wrap`/
  `convoy_form` (`FUN_00509ae0`/`FUN_00501680`/`FUN_005062f0`/
  `FUN_00509b90`); `convoy_t` gains `side_handle` (+0x02).
- **`ship_wreck_snap`** (`FUN_00517170`) and the wreck rows: player hulks
  persist snapped to the harbor, AI/fleet wrecks are destroyed (with the
  ship-list window purge seam, event 0x17).
- **`ships_tick`** composes it all: counters → fleet-daily seam (tick-of-
  day 0x6f) → port walk → sea walk → convoy walk → storm tick (&7). The
  sea 0xf row runs the pm120-validated `ship_move_step` with the every32
  idle-age recovery, the loss path (loss-notice seam + crew-death op
  0x16), dock / blockade-bounce / restricted-dock ambush / autoroute
  wrap-and-band-handoff arrival resolution; loners wrap into convoys.

`FUN_00518860` (lone-ship autotrade), `FUN_00514000` (fleet daily) and
`FUN_00519d90` (loss message) stay seams — the AI/trade-route/fleet
subsystems. 8 new NULL-able `ships_env_t` seams; +68 checks; full suite
green. **Every instruction of the retail SHIPS pump (5519 bytes) plus its
whole non-seam callee tree is now accounted for in `src/ships.c`.**

### Next session — likely picks

1. **Wire `ships_tick` live**: a `worldtick_hooks_t` slot for the SHIPS
   pump over loaded missav state — needs worldsave/worldstate to
   deserialize the retail ship/convoy records into `ships_t` (the .pat
   field maps are in this doc; the runtime views exist). That makes ships
   SAIL in the drop-in's sim, and the xmove harness can then validate the
   pump tick-by-tick against retail (the pm120 oracle pattern, now for
   the full step).
2. **`FUN_0054de90`** (last case-0 daily callee) or wire the trade
   window's price rows to the loaded `econ_town_t`.
3. The piracy band (0x50d9e0/0x515360/0x505c90/0x50bc40) once a battle
   model exists; the trade-route exec band (0x503230 + the 0x6130b0
   attach) as its own campaign.

## 2026-07-10 (pm121) — RE + PORT: the **convoy PUMP** (`FUN_00506720`'s convoy walk) lands in `src/ships.{c,h}` — the full in-port↔at-sea convoy lifecycle is now byte-faithful C, host-tested (`test_ships` 262→407)

Executed pm120's pick #1 end-to-end in two committed units, per the
"findings precede ports" workflow:

**1. Full read of the walk + every callee** (`098bd2e`, ships-convoys.md
"Convoy pump" rewritten). The nine unread callees resolved:

- `FUN_00501eb0` = the **departure gate**: leader ready/manned checks
  (`FUN_00519ba0` is the put-to-sea sibling of `ship_is_ready` — min-crew
  table 0x673660 `{5,8,10,12}`, one-full-idle-day rule, 20%-health gate
  for side-record holders), the frozen-port bounce to a one-day retry
  (counter 0x100), per-member **cargo-in-transit accounting** (wares
  added to `src_town+0x370` outbound / `dest_town+0x670` expected — and
  reversed asymmetrically by the finish-dock `FUN_00519c90`, which also
  bumps the `town+0x996` arrivals counter), and the unready-member drop.
  Both bounce paths ASSIGN the leader's dirty word `= 0xa0` (r2-verified
  0x501f56/0x502102).
- `FUN_0050a580` = disband + the **convoy-captain freight settlement**:
  a mixed merchant convoy completing a leg charges each foreign member's
  owner `((Σ max(cargo_value,100))·dist·20 + 99)/100·10` gold, credits
  the captain, moves the +0x4bc/+0x4c8 ledgers, posts messages 0x31/0x32
  and reputation (with retail's last-group-count quirk). The economics of
  the "join convoy" service, previously invisible.
- `FUN_00509f80` = the universal **member release** (per-status
  re-placement incl. the 2/3 countdown mirror and the leader's recursive
  release; statuses 0/1/4/5 skip the `flags32 |= 0x4000` mark verbatim);
  `FUN_0050a3d0` = the convoy free (remaining members DESTROYED).
- `FUN_00503b50` = the **AI patrol-op enqueue** (pure healthy light AI
  convoys enqueue synced ops 0x1e + 4×0x1f — two new rows for the
  0x535760 opcode table) with a comma-expression side effect that strips
  the purity bit off every AI convoy.
- `FUN_0050ba80` = the arrival **ambush check** (a type-0x24 side record
  at the arrival town + a status-9 battle-wait convoy → `FUN_00605420`
  sea-battle launch instead of docking).
- The **piracy band** characterized for seams: `FUN_0050d9e0` target scan
  (three SAFE-RECT sea zones at 0x673568), `FUN_00515360` engage decision
  (war-standing/strength), `FUN_00505c90` cruise/retarget (pirate anchor
  points, blockaded-town shadowing, go-home absorb), `FUN_0050bc40`
  boarding. Also pinned: the 0x14-arrival's `FUN_006130b0` args read a
  **stale esi** (real retail artifact), and the walk's cursor REPROCESSES
  a convoy after re-elect/follow-intervention (no advance).

**2. The port** (`5432b06`): `ships_convoy_pump` + the eight new
functions, all 13 status cases including disperse-to-sea
(`flags32 = 0xffffffff`, r2 0x507573), the dock→disband decision (mixed
convoys ALWAYS settle+disband on dock), the moor/unmoor town-list seams,
and the 0x12 piracy case over four seams. `ship_t` gains
`target`/`target2` (+0x50/+0x52). 27 new NULL-able `ships_env_t` seams
(view band / AI brain / trade-route exec band / town ledgers+lists /
freight externals / piracy band). One deliberate DEVIATION: the release
loops break instead of reproducing retail's infinite spin on convoy
statuses `FUN_00509f80` refuses to release (a real retail hang hazard,
documented). +145 checks; the full suite (worldsave/worldstate/trade/
econ/mtrack) stays green.

With this, the ships subsystem's every-tick machinery is ported end to
end for CONVOYS: pump → movement → arrival/dock/disband, over the pm120
live-validated `convoy_move_step`.

### Next session — likely picks

1. **The ship walks** (`FUN_00506720`'s port + sea list loops) — the
   convoy pump's siblings; most rows are already-ported primitives
   (`ship_move_step`, `FUN_005090e0` launch, `FUN_00519c90` finish-dock
   now ported) plus the AI-think seams this session added. Landing them
   completes the whole SHIPS per-tick step; then wire it into
   `worldtick_hooks_t` over the loaded missav state.
2. **`FUN_0054de90`** (last case-0 daily callee — the merchant news/
   logbook walk) or wire the trade window's price rows to the loaded
   `econ_town_t`.
3. An xmove-style live cross-check of the pump itself (per-tick convoy
   status/counter transitions vs retail) if (1) wants a live oracle.

## 2026-07-10 (pm120) — XCHECK: `convoy_move_step` VALIDATED against live retail — **840/840 consecutive-tick pairs byte-exact**, including a fully-diffed live DOCK arrival (pm119 pick #2 executed)

Built the movement edition of the live cross-check (the pm117 trade-op
pattern, now for a *per-tick* function): `tools/xcheck/xmove.c` (host
predictor — feeds a live-read pre-tick snapshot through the REAL
`src/ships.c convoy_move_step`) + `tools/xcheck/xmove_convoy.py` (driver —
slows the sim to ~400ms/tick, bracket-reads coherent snapshots of an at-sea
AI convoy with the game tick re-read to prove nothing advanced mid-read,
then diffs the port's prediction against retail's own next-tick state,
field by field, every tick).

**Result.** Four runs over three AI convoys (2/2/3/5 members): **840/840
tick pairs, zero mismatches** on every compared field (positions, wear,
idle-age, waypoints, statuses, towns, counters, convoy aggregates) across
28 every32 decay events, ~210 wear-phase ticks, 10 waypoint advances and
one live **DOCK arrival** — on the transition tick the port predicted
`ret=0,status=3`, consumed the same `nav_pos_to_town`/`town_flags` seam
values retail did, and STILL diffed clean under the pump's same-tick
composition. Convoys 20/21 also docked exactly on the predicted tick.

**Two field identities fell out** (oracle blind spots, decompile-confirmed,
NOT port bugs): `ship+0x01` is the **heading selector** — retail `nav_aim`
(0x517410) rewrites it (quadrants 1/5/9/0xd ± skew, `&0xf`) before
`convoy_set_anim` propagates it (ships.h updated); and `convoy.flags32` is
**view-consumed** like `ship.dirty` (the resync's `|=0x20` is
retail-identical but cleared before the post-snapshot lands). Also pinned:
the step runs with the tick ALREADY incremented (`DAT_006de4b4 == T+1` for
the T→T+1 transition) and `every32 = (tick & 0x1f) == 0` — any ±1 shift
would have broken all 28 every32 alignments.

**Infra note.** The ghidra MCP daemon was decommissioned (native decompiler
runaway → ~25GB RSS → OOM'd the box); use `docs/decompiled/all.c` or the
Ghidra GUI. The probe daemon also died silently twice mid-session — relaunch
with the setsid/nohup recipe and re-verify INGAME before long runs.

### Next session — likely picks

(unchanged from pm119 — the cross-check retires pick #2)

1. **The convoy PUMP** (`FUN_00506720`'s convoy walk) — the status switch
   that CALLS `convoy_move_step`; still leans on the merchant/town arrays +
   op-queue (the standing data-model blocker).
2. **`FUN_0054de90`** (last case-0 daily callee — the merchant news/logbook
   walk) or wire the trade window's price rows to the loaded `econ_town_t`.
3. The same xmove harness generalizes to `ship_move_step`/the storm tick if
   those ever need a live audit — the snapshot/diff layer is function-agnostic.

## 2026-07-10 (pm119) — PORT: the convoy at-sea step `FUN_00502110` + its whole callee tree lands in `src/ships.{c,h}` — the "last big at-sea black box" is now **byte-faithful C**, host-tested (`test_ships` 193→259)

Executed pm118b's pick #1 (port convoy movement) end-to-end, following the
plan's recommended split as three committed, host-tested units:

- **Phase A — the leaf prims** (`b50ab9f`): `convoy_resync` (`FUN_00501be0`,
  re-derive type-mask/min-speed/leader-status/towns/capacity from members),
  `convoy_set_anim` / `convoy_wreck_to_sea` / `convoy_dock_prep`
  (`0x50a240`/`0x505c30`/`0x501e10`) and `ship_is_ready` (`0x519c40`, the pure
  leader-readiness gate shared with opcode 0x15). No new driver seams; +36 checks.
- **Phase B — the leader handover** (`0ac2d97`): `convoy_reelect_leader`
  (`FUN_005017f0`, 996B) — keep-alive-leader, else the merchant cascade (ready
  member + trade-route handover → side-record member + regroup → any member →
  adopt first+owner) or the fleet cascade (healthy+side-record → healthy+alloc).
  Caught + reproduced retail's cursor semantics: the fleet path advances
  `convoy.leader` PAST the end on total failure, so a dead convoy leaves
  `leader >= ships_size` (the caller's "no leader" sentinel). +24 checks.
- **Phase C — the driver + derelict** (`7e57b07`): `convoy_move_step`
  (`FUN_00502110`, 2271B) + `convoy_spawn_derelict` (`FUN_005029f0`). Leader
  16.16 move + MOVED latch → member propagate/wear (quirk #78: human 1HP on
  `tick&3`, AI/fleet 1HP on the 0x28/0x50/0x78 phase)/cull-to-sea → waypoint
  resolve (sail-on / resync+aim+anim / fleet-loner / open-sea-derelict-or-notice
  / dock / autoroute-arrived / blockade). +66 checks; 259/259 green;
  worldsave/worldstate unaffected.

**Faithful quirks reproduced.** (1) The driver reuses `param_1` (the every32
flag) as its return byte, so the blockaded-autoroute path returns every32
unchanged — `result` inits to every32 and only some paths override it. (2) The
entry leader (`pbVar18`) is captured ONCE and used for all arrival reads even
after a re-elect/cull swaps `convoy.leader` — a rare incoherence that never
crashes (culled leaders return 0 before the aim path). (3) `convoy+0x24`
(`convoy_t.word24`) gates the open-sea derelict spawn (`< 0x7fff`); the convoy
ctor memsets it to 0xffff, so the default SUPPRESSES derelict — a calloc'd
convoy would wrongly enable it, so the field carries a load-bearing default.

**Seam surface.** The step reaches the still-unmodeled side pools + town flags +
UI notices through 12 NULL-able `ships_env_t` seams (the biggest env growth yet:
`town_flags` / `drift_nudge` / `human_notify` / `member_view_detach` /
`wreck_alloc` / `view_wreck_event` / `merchant_gold[_set]` /
`trade_route_release` / `side_record_alloc` / `merchant_touch`). The whole C++
`__try` member-death view swap folds into one opaque `member_view_detach` seam.
No new engine quirks (this ports already-documented behavior).

### Next session — likely picks

1. **The convoy PUMP** (`FUN_00506720`'s convoy walk, findings/ships-convoys.md
   "Convoy pump") — the status switch that CALLS `convoy_move_step` / the dock/
   disband band. Now that the at-sea step + resync + destructor exist, the pump
   is the natural composer, but it still leans on the merchant/town arrays +
   op-queue (the standing data-model blocker).
2. **Wire a live convoy cross-check** — the `xtrade_convoy.py` harness already
   drives a moored player convoy; extend it to send a convoy to sea (op 0x18
   attach a 2nd ship, then depart) and validate `convoy_move_step`'s movement/
   wear against the live engine tick-by-tick (the byte-exact oracle pattern).
3. **`FUN_0054de90`** (last case-0 daily callee — the merchant news/logbook walk)
   or wire the trade window's price rows to the loaded `econ_town_t`.

## 2026-07-10 (pm118b) — RE: convoy movement `FUN_00502110` READ + port-planned — the "last big at-sea black box" is characterized, and it turns out to be the **most port-ready remaining ships chip** (composes mostly EXISTING `ships_env_t` seams, not a new subsystem)

Follow-on to pm118 (the live convoy context made this the natural next read).
Surveyed the M3 port frontier for a clean next chip and found every large target
(convoy movement, the news walk `FUN_0054de90`, the ships state-machine
`FUN_00506720`) is a multi-function C++ subsystem with a deep dep-tree — not a
single-session port. Per the project's "findings precede ports" workflow, I did
the correct next step: **RE convoy movement** (`ships-convoys.md` had it marked
"unread/deferred") and wrote it up with a port plan.

**Key finding — it's far more portable than 2271B suggests.** `FUN_00502110`
(the status-0xf/0x16 convoy at-sea step, the `ship_move_step` counterpart)
reaches the outside world almost entirely through **seams that already exist in
`ships_env_t`**: `nav_aim` (0x517410), `nav_pos_to_town` (0x446d50, wrapped by
the 50-byte `FUN_00517260`), `view_drop_route` (0x44f940), `post_event`
(0x548ca0), `merchant_is_ai` (0x5303c0). The rest is ported list primitives
(order unlink/splice, free-route, reweigh, resync). Algorithm: leader move →
member position-propagate + at-sea wear (quirk #78: human 1HP/`tick&3`, AI 1HP
on the 0x28/0x50/0x78 phase) → cull dead members to the sea list → waypoint
advance or arrival resolution (dock 3 / autoroute-arrived 0x14 / loner 0x12 /
derelict spawn / blockade-notify). Six sub-callees characterized (re-leader
`FUN_005017f0`, anim `FUN_0050a240`, wreck-splice `FUN_00505c30`, dock-prep
`FUN_00501e10`, pos→town `FUN_00517260`, derelict `FUN_005029f0`), each with a
port status; the only NEW deps are small (a town `+0x2c8` flag seam shared with
`ship_move_step`'s frozen-port read, `FUN_00519c40` readiness shared with opcode
0x15, and the `FUN_005029f0` wreck-pool/view seam). Full section + a
land-order port plan in [`findings/ships-convoys.md`](findings/ships-convoys.md)
§"Convoy movement". Also flagged a field-map refinement: `convoy+0x02` is a real
u16 pool handle (`FUN_004d8db0`), not the padding `ships.h` currently implies.

**Net:** convoy movement moves from "deferred black box" to "port-ready, plan in
hand" — the recommended next actual PORT (land the 4 small prim/seam-only
callees, then `FUN_005017f0`, then the driver, then `FUN_005029f0`).

### Next session — likely picks

1. **Port convoy movement** per the pm118b plan — the most port-ready ships chip;
   start with `FUN_0050a240`/`FUN_00505c30`/`FUN_00517260`/`FUN_00501e10`
   (small, compose ported prims + existing seams), host-tested like `test_ships`.
2. **`dismiss_dialog`** — CONFIRMED blocked on the MFC nested-modal wall (the
   `0x652xxx` `RunModalLoop` band starves the harness drain); needs the
   PostMessage/click-actuation fix, not a call/poke. Documented so it's not
   re-litigated blind. Lower priority until the click fix lands.
3. Multi-ship convoy `trade` cross-check (needs a 2nd player ship) / the news
   walk `FUN_0054de90` (completes the case-0 quartet, but a 5-callee C++ subsystem).

## 2026-07-10 (pm118) — VALIDATION: the CONVOY `trade` cross-check completes the six-opcode set — **all six trade opcodes now reproduce `src/trade_op.c` byte-for-byte against the live engine** (3/3 convoy trades exact, incl. the convoy-unique quirk #83 inline 32-bit shrink), over a faithful moored player convoy created with the engine's own lone-ship wrapper

Executed pm117's pick #1 (the convoy cross-check, the last two of the six trade
opcodes: **0x19 sell / 0x1a buy**, handler `FUN_00539300` → the ported
`trade_op_convoy`). With office+ship done in pm117, this closes the trade-family
validation: the entire ported trade slice is proven against retail. Full
reference: [`findings/engine-actions.md`](findings/engine-actions.md) §"`trade` —
the CONVOY cross-check completes the six-opcode set".

**The blocker was setup, not the check.** The convoy trade handler gates on a
**moored** convoy (`convoy.town @+0x1c == op.town`), but the fresh game gives the
player (merchant 36) one **lone** ship (109, `convoy@+8 = 0xffff`, IDLE, docked at
town 9) and no convoy. Rather than pixel-drive the convoy UI, I created one with
the engine's own lone-ship→convoy wrapper **`FUN_005062f0`** (`call_function`,
`__thiscall`, `this=SHIPS 0x6dd7a0, head=&convoy_head 0x6dd88c, ship=109`): it
pops a free convoy, copies the ship's town/dest/cap/owner/type in, threads the
ship as sole member, backlinks `ship+8`, and inits convoy state via
`FUN_00501680` (whose ECX is the CONVOY — it writes leader/flags/payout, NOT the
ship). Because it copies `ship+0x39` (town) into `convoy+0x1c`, wrapping a
**docked** ship yields a convoy **moored at that town** — and it does NOT send the
ship to sea (verified: ship 109 stayed status-0). Result: convoy 6 = {owner 36,
cap 36000, member 109, town 9}, stable across ticks (the sim leaves an idle
in-port single-ship convoy alone → its member hold is a noise-free oracle).

**What shipped:**

1. **Harness** — `xcheck.c` gains `op=convoy_buy|convoy_sell` (one convoy + one
   member ship, exercising the per-member distribution + price-once split);
   `dctl.py` gains SHIPS/convoy readers (`convoy_town/members`,
   `convoy_member_ships`, `ship_ware`) + a `poke`/`set_merchant_gold` helper to
   stage the affordability scenario; `xtrade_convoy.py` is the driver (find-or-
   create the convoy → read pre-state → predict → submit `via=convoy` → poll the
   observer → compare). Same noise-free-oracle method as pm117.

2. **Verified live** (INGAME `new_game.seg.jsonl` rng 19937, convoy 6 @ town 9) —
   **3/3 exact**: convoy_buy beer ×2000 (per-member buy + price-once; −522 /
   −2000 / +2000), convoy_sell beer ×5000 (sell distribution + cargo clamp → 2000
   held; +485 / +2000 / −2000), and convoy_buy beer ×1000000 **on staged 500
   gold** — the **quirk #83 inline 32-bit iterative shrink**, distinct from the
   office/ship 64-bit `econ_solve_affordable`. It shrank a 12000-unit budget to
   1000 units / 256 gold, matching the port exactly (had the shrink not fired the
   amount would have been 12000). Every `(Δgold, Δtown_stock, Δholder)` matched.

**The six-opcode result** (office 0x58/0x59 + ship 0x01/0x02 pm117, convoy
0x19/0x1a here) means the whole ported trade path — `econ_price_buy/sell`,
`econ_area_curve`, `econ_solve_affordable`, all four `trade_op_*` handlers,
`ships.c`'s cargo/reweigh slice, and the `op_make_trade → submit_op →
FUN_0054aa70 → FUN_00535760 → handler` transport — is live-validated byte-for-byte.

### Next session — likely picks

1. **`dismiss_dialog`** (pm116/117 pick #2) — RE the news/event popup close so a
   direct call clears the modal (fixes the sim-pause + probe-input-eating blocker
   without the click fix). The last standing harness blocker for live-driving.
2. **`open_screen(name)`** (pm116/117 pick #3) — RE the in-game screen-push so
   trade/office/shipyard open by name (analogue of the menu's `FUN_004b90e0`).
3. **Multi-ship convoy** — attach a second ship (op 0x18 `FUN_00509d10`, needs a
   ready ship) to exercise `trade_op_convoy`'s cross-member distribution with
   >1 member (this session's convoy had one); `xtrade_convoy.py` already sums
   owner-member holds, but `xcheck.c` models a single member.
4. Resume the M3 port frontier: `FUN_0054de90` (last case-0 daily callee) or wire
   the trade window's price rows to the loaded `econ_town_t` (the visible half).

## 2026-07-10 (pm117) — TOOLING/VALIDATION: the `trade` wrapper LANDS over `submit_op` — and doubles as a byte-exact LIVE cross-check of the ported trade transaction: **every submitted trade reproduced `src/trade_op.c`'s deltas to the last gold piece across FOUR of the six trade opcodes** (office + ship buy/sell; every price-curve, clamp, and the affordability inverse-solver path)

Executed pm116's pick #1 ("thin action wrappers over `submit_op`") and turned it
into the highest-value thing it could be: a **live ground-truth check of already-
ported code**. The trade family drives the PORTED handlers (`src/trade_op.c`), so
a submitted trade both *does the thing by name* AND *proves the port matches
retail*. Full reference: [`findings/engine-actions.md`](findings/engine-actions.md)
§"`trade` — semantic wrapper + LIVE cross-check of the port".

**What shipped:**

1. **The wrapper** — `tools/probe_daemon.py` gains a `trade` command and
   `tools/openmare_mcp.py` a `trade` tool (the agent's generic `probeSubmitOp`
   stays the transport; packing is pure and lives DRY in the daemon). `via ∈
   {ship,convoy,office}`, `side ∈ {buy,sell}`, `good` by id or name, `amount` in
   internal units, `partner`/`owner`/`town`. `op_make_trade()` packs the 5-dword
   record, mirroring `src/op_queue.c`. Refactored `submit_op` + `trade` onto a
   shared `_submit_words()`. The six trade opcodes' record layout was re-confirmed
   by decompiling **all six handlers** (ship `FUN_00537340/450`, convoy
   `FUN_00539300`, office `FUN_0053d2b0/3c0`): every one reads `amount@+4,
   good@+8, partner@+0xa, owner@+0xc, town@+0xe` — matching `op_make_trade`, and
   correcting the old trade-window.md "op.ship = op[+0xe]" scramble (the ship is
   `partner@+0xa`; `+0xe` is town).
2. **The cross-check harness** — `tools/xcheck/xcheck.c` is a HOST build of the real
   `src/trade_op.c` + `economy.c` + `ships.c`: fed the exact live-read pre-state,
   it prints the PORT's predicted `(amount, cost, Δgold, Δtown, Δoffice)`.
   `tools/xcheck/xtrade.py` drives the loop: read retail pre-state → predict →
   submit via the `trade` command → poll the dispatch observer → read post-state
   → compare. **The office-stock delta is a noise-free oracle** (only the player's
   office touches it; town-9 measured 0 drift over the read windows, so the
   concurrent economy sim can't contaminate the measurement).

**Verified live** (INGAME `new_game.seg.jsonl` rng 19937, player = merchant 36;
its lone office + its one ship (idx 109) both @ town 9) — **7 trades, all exact**,
covering four opcodes: office_buy beer ×2000 (spans the T0 threshold; cost 522),
office_buy skins ×400 (steep premium region + the town-stock clamp 245→200),
office_sell beer ×2000 (sell curve + scarcity E64=2.2; +485), the **affordability
inverse-solver** twice (grain ×200000 on 500 gold → 8000u/447; timber ×200000 on
1500 gold → 50000u/1484), plus **ship_buy** beer ×1000 (op 0x02 + `ship_add_cargo`;
cost 256) and **ship_sell** beer ×5000 (op 0x01 + the cargo clamp → 1000 held;
+240). Every `(Δgold, Δtown_stock, Δholder)` matched the port EXACTLY. This
validates against the live engine: `econ_price_buy/sell` (the universal oracle,
25+39 call sites), `econ_area_curve` (the piecewise integral, incl. a
threshold-crossing span), `econ_solve_affordable` (`FUN_0052f3e0`),
`trade_op_office_buy/sell` + `trade_op_buy/sell`, `ships.c`'s
`ship_add_cargo`/`ship_reweigh`, and the whole `op_make_trade → submit_op →
FUN_0054aa70 → FUN_00546870 → FUN_00535760 → handler` transport. The observer
logged each opcode (0x01/0x02/0x58/0x59) with the exact submitted record.

### Next session — likely picks

1. **Convoy `trade` cross-check** — the last two trade opcodes (0x19/0x1a)
   exercise `trade_op_convoy`'s per-member distribution + the inline 32-bit
   affordability shrink (quirk #83), the slice office+ship don't touch. Needs a
   moored convoy (the trade ops gate only on moored-town/cargo/embargo, not
   pm115's movement-op readiness gate). `tools/xcheck/` is the ready harness.
2. **`dismiss_dialog`** (pm116 pick #2) — RE the news/event popup close so a
   direct call clears the modal (fixes the sim-pause blocker without the click fix).
3. **`open_screen(name)`** (pm116 pick #3) — RE the in-game screen-push so
   trade/office/shipyard open by name.

## 2026-07-10 (pm116) — TOOLING: the `submit_op` primitive LANDS + is verified live — one RPC pokes a 0x14-byte synced-Operation record and calls `FUN_0054aa70(0x6df2f0,…)`, the engine dispatches it through `FUN_00535760`, and a single-session dispatch observer proves arrival; opcode 0x27 mutated a live town record by EXACT deltas

Executed pm115's pick #1 ("one primitive unlocks the whole catalog"). The
harness can now **drive gameplay by submitting engine actions**, not pixel-
clicking — the strategic answer to pm114's in-game click-actuation blocker.
Full reference: [`findings/engine-actions.md`](findings/engine-actions.md)
§"`submit_op` — the primitive, LANDED + verified".

**What shipped (all three harness layers + verified end-to-end):**

1. **agent** (`tools/frida/openmare-agent.js`) — `probeSubmitOp(words)`: allocate
   a 0x14-byte scratch record, poke up to 5 dwords `[opcode,w1,w2,w3,w4]`, enqueue
   `FUN_0054aa70(0x6df2f0, op_ptr)` `__thiscall` on the ENGINE thread (the same
   `probeDrainTick` seam as `call_function` — never races the ops pump). The
   scratch buffer is kept alive on the call descriptor until the submit drains;
   the engine copies the record by value (`FUN_00543f10` memcpy 0x14), so it's
   free immediately after. Plus a **dispatch observer**: a lazy
   `Interceptor.attach` on `FUN_00535760` (op record in ECX, opcode = `*ECX`) that
   rings the executed ops + a never-evicting per-opcode counter (`probeOpTrace` /
   `probeArmOpObserver`) — the single-session hook that proves an opcode arrived.
2. **daemon** (`tools/probe_daemon.py`) — `submit_op {words}` (enqueue + wait on
   the submit call's result) and `op_trace {clear?}`; factored the call-wait loop
   into `_await_call`.
3. **MCP** (`tools/openmare_mcp.py`) — `submit_op` (words[] or opcode+w1..w4,
   documents the `FUN_00535760` catalog) + `op_trace`. (New MCP tools need a
   server reload to be callable from an agent session; agent+daemon are live
   immediately — this session verified via the daemon socket directly.)

**Verified live** (INGAME via `new_game.seg.jsonl` rng 19937, 24 towns / 37
merchants / player gold 30000): submitting `{0x27, 0, 7, 11, 13}` produced EXACT
town-0 record deltas `+0x50 += 7`, `+0x30 += 11`, `+0x34 += 13` (and `+0x48`
unchanged — `w1`'s sign bit was clear, so the handler's `+100000` branch correctly
didn't fire), the fields otherwise stable frame-to-frame (clean deltas, not sim
noise). The observer logged `counts[0x27]==1` with the exact record `[39,0,7,11,13]`
— **and** `counts[0x94]==24` from the sim's OWN turn-advance op stream, so the
observer is wired into the live drain, not just our submits. A back-to-back
two-record stress (`+0x30 += 100` AND `+0x34 += 200`, applied independently)
confirmed the scratch-buffer design under concurrent submits. Both pm115 claims
proven: the opcode **reaches `FUN_00535760`** and **the world mutates**.

**Handler fact banked** (`FUN_00535760` case 0x27): `town = w1 & 0xff` (guarded
`town < town_count`), sign-bit of `w1` is a hidden "+100000 to `town+0x48`" flag,
then `town+0x50 += w2`, `+0x30 += w3`, `+0x34 += w4`. The full 0x0..0xc0 switch was
decompiled this session to pick this precondition-light effect target.

### Next session — likely picks

1. **Thin action wrappers over `submit_op`** — `trade(good, amount, buy|sell, via)`
   / `move_ship(ship, dest)` / `set_route(...)` that pack the family-specific
   record (`src/op_queue.h` `op_make_*`) and submit. The trade family
   (0x01/0x02/0x19/0x1a/0x58/0x59) drives the PORTED handlers, so a `submit_op`
   trade is a **live cross-check of `src/trade_op.c` vs retail** — but satisfy the
   guards first (valid ship/convoy/office + affordable gold; pm115 hit the
   ship-readiness gate on 0x15).
2. **`dismiss_dialog`** — RE the news/event popup close so a direct call clears the
   modal (fixes the sim-pause blocker without the click fix).
3. **`open_screen(name)`** — RE the in-game screen-push so trade/office/shipyard
   open by name.

## 2026-07-10 (pm115) — TOOLING/RE: the harness ACTION-API direction — drive the game by CALLING/POKING engine entry points, not pixel-clicking; mapped the full `FUN_00535760` gameplay-action catalog (0x0..0xc0), pinned the op-submit primitive (`FUN_0054aa70`→`0x6df2f0`), and proved live `call_function` on real engine logic (the town price oracle)

User strategy steer (after pm114 found in-game clicks don't actuate): rather than
fix click injection and keep pinpointing pixel targets, **RE the game far enough
that the MCP `call_function`/`poke_memory` tools drive gameplay semantically** —
"buy 10 grain", "send convoy to town", "dismiss the popup" — by calling the code
that does the thing. This session established that this is not only possible but
the natural model, and mapped the catalog. Full reference:
[`findings/engine-actions.md`](findings/engine-actions.md).

**Layer 1 — direct calls, proven LIVE.** The MCP `call_function` (engine-thread,
never races the sim) calls any RE'd function on live state. Demonstrated the town
**price oracle** (`economy.h`, quirk #79): `FUN_0052e430`(buy)/`FUN_0052e1d0`(sell)
`__thiscall` on the economy singleton `0x6de3d8`, stack `(good, town, amount)` →
gold. On live town-0: buy 2000 grain = **129**, sell = **124** (the arbitrage
spread), buy 2000 skins = **73** — real economic computation, no UI. (Tiny
amounts return 0: grain base 0.055 × 10 → `ftol` → 0, correct.) Note: the ghidra
MCP `decompile_function` works by bare `FUN_<va>` name (the earlier "not found"
was an address-format issue; `disassemble` is still broken — returns a fixed
listing regardless of address).

**Layer 2 — the synced-Operation queue, the universal "do a thing" transport.**
Every gameplay mutation is a fixed **0x14-byte opcode record** (`op_queue.h`).
Submit via **`FUN_0054aa70(container=0x6df2f0, op_ptr)`** `__thiscall` (single-
player is a lock-free append `FUN_00543f10`; the `&0xc` MP spin is skipped); the
engine drains once per world step → **`FUN_00535760`**, the 0x0..0xc0 action
switch. Decompiled the WHOLE switch (~180 opcodes) and grouped it: trade
(0x01/0x02/0x19/0x1a/0x58/0x59 — all ✅ ported), warehouse xfer (0x08/0x09/0x1b ✅),
**ship/convoy movement** (0x03/0x0a/**0x0c**=`FUN_00508660` dock+unload /0x0f/0x15/
0x16/0x18/0x1c/0x21/0x22 — the 0x505xxx–0x50axxx subsystem, where "set a ship
route/waypoint" lives, the user's example), town/economy pokes (0x27/0x55/0x57/
0x79/0x7a/0x88 over `DAT_006de508+town*0x9f8`), merchant/office (0x30-0x32/0x5a/
0x62/0x63/0xaa/0xab), news/diplomacy (0x89-0x8e, the `FUN_0054de90` band), and
player/session (0x94 turn-advance, **0xa6** = set-active-players over
`DAT_006cbb94+0x1d4`, tying back to the `DAT_006dfc14` player index).

### Next session — likely picks

1. **`submit_op` MCP primitive** — a probe RPC that pokes the 0x14-byte record
   into an agent scratch buffer + calls `FUN_0054aa70(0x6df2f0, …)`; verify a
   submitted opcode reaches `FUN_00535760` (single-session agent hook) and the
   world mutates. One primitive unlocks the whole catalog; then `trade` /
   `move_ship` / `set_route` are thin wrappers. (Needs an MCP-server reload to
   expose new tools — or drive via raw `call_function` + `poke_memory` today.)
2. **`dismiss_dialog`** — RE the news/event popup's close so a direct call clears
   the modal (fixes the sim-pause blocker without needing the click fix).
3. **`open_screen(name)`** — RE the in-game screen-push (analogue of the menu's
   `FUN_004b90e0`) so trade/office/shipyard open by name.
4. Still valuable from pm114: the in-game click-actuation fix (for the UI a call
   can't reach) + a real sim-freeze.

## 2026-07-10 (pm114) — TOOLING: dogfooded the live-probe harness in-game — corrected the coordinate space (1280×1024 1:1, not 800×600), found the KEY recipe blocker (in-game probe CLICKS don't actuate — only globals-polled hover works), found event popups PAUSE the sim + eat no probe input, and RESOLVED the player-merchant identity (`DAT_006dfc14`=36, gold@+0) — fixing curated `gold` + `set_gold` which had been reading/writing an AI merchant

Continuation of pm113's picks 1 (extend the play-through recipe) and 2 (probe
open RE targets live). Booted the harness to INGAME (`new_game.seg.jsonl`, rng
19937), drove it, and probed live. Net: the recipe's **in-game clicking is
broken** (characterized, with a fix direction), but the **economy/merchant data
model got real live validation** and a curated-state bug was fixed. Full detail
in [`findings/live-probe-harness.md`](archive/live-probe-harness.md).

**Coordinate space — corrected.** The doc's "logical 800×600" is stale: this
config renders/hit-tests at **1280×1024**, and the grab + cursor globals are 1:1
with it (a `move` to (1100,500) drew the feather exactly there; the post-boot
cursor reads (925,838), impossible in 800×600). The engine's client→logical
scaler is **identity** (`DAT_006dcce0/e4 == DAT_006dab4c/44 == 1280×1024`), so
pm113's "reconstructs from 800×600 scale" theory is void. The actual OS window is
a single hidden **1920×1080** MFC frame (side-channel `EnumWindows`: one window,
no child dialogs; GOG ddraw wrapper subclasses its WNDPROC) — the 1280×1024
backbuffer is presented stretched to it.

**The recipe blocker: in-game probe CLICKS do nothing.** Moves work (globals-pin
drives cursor + hover), but clicks on pixel-exact targets — the ledger tool
button, a minimap point, the Options gears — had **zero effect** in a clean,
non-modal, sim-frozen state. Menu clicks worked (pm113) only because the menu
hit-tests the **pinned globals** in its frame poll; in-game click *actions* need
the click **event** actuated by the screen's `OnLButtonDown`, which the current
path (**reentrant `SendMessage(suppress)` from the `fn_frame_limiter` drain**)
doesn't trigger. (Cross-session frida hooks proved unreliable — a 2nd session's
Interceptor on `SendMessageA` saw 0 calls, implausible for MFC, i.e. the daemon's
`NativeFunction` path bypasses it; `PeekMessageA` hooks DID fire. So "0 handler
hits" is not trustworthy evidence.) **Fix direction (next session):** deliver
in-game clicks via **PostMessage into the engine's own queue** (like a real
click, processed at its `PeekMessage` pump) and reconcile with the real-input
suppress filter; verify with single-session agent logging. This is the unblock
for named in-game waypoints — deferred until the fix lands, since blind surgery
on the proven replay path is risky.

**Event popups pause the sim + eat no probe input.** A live *"Beneke has struck
again"* pirate popup **froze the sim tick** (frames kept rendering) and ran a
nested modal loop that ignored ESC/Enter/clicks-on-X — the same actuation gap,
worse. It re-fired repeatedly because `set_sim_speed`/`GW+0x8d8` does **not**
actually gate pacing (poked to 60000 ms/tick, the sim still advanced ~3 days/min;
the accumulator runs off real elapsed ms via `STATIC_OPERATIONS@0x6df2f0`,
quirk #58) — so there's no clean way yet to hold an event-free state.

**RE win — player-merchant identity + a curated-state bug fixed.** Curated `gold`
read **merchant 0**, which is an **AI competitor** (~964 K gold), not the player.
The human player is **`DAT_006dfc14`** (= 36 of 37 at mission-1; `src/ships.h:250`).
Confirmed live byte-exact: `merchant+0` **is** cash (`merchant[36]+0 == 29808 ==`
the HUD odometer), `merchant+0x8` (u16) `== 0` marks the active player (AI have
`+8 != 0`, `ships.h:257`), and `set_gold merchant=36` snapped the odometer to
777.777 on the next event (so pm113's "set_gold doesn't move the HUD" was the
**wrong merchant**, not quirk #49 caching). **Fixed** (`openmare-agent.js`
`probePlayerIdx()` off `DAT_006dfc14`): curated `gold` + `set_gold`'s default now
resolve the player; `set_gold merchant=N` still targets N. Agent + daemon fixes
are **live** (game_state now shows the player's 30000); the MCP-server default
(`-1` sentinel) lands on the next MCP reload (the registered server process
doesn't hot-reload). Also walked the three GW arrays live (merchants 0x650 /
towns 0x9f8 / offices 0x44c strides all valid) and pinned `read_chain`'s
semantics (it derefs `va` first — pass the pointer-slot VA, e.g. `GW+0x78`, not
the struct base).

### Next session — likely picks

1. **Land the in-game click fix** (the recipe unblock): switch probe clicks to
   PostMessage-into-queue + suppress-filter passthrough, verify a tool button
   opens its screen and a news popup's `X` dismisses, then build the named
   waypoints (trade window, office, minimap, ship list) pm113 pick 1 wanted.
2. **Real sim freeze**: find the accumulator's ms-per-tick on
   `STATIC_OPERATIONS@0x6df2f0` so `set_sim_speed` can hold an event-free state.
3. **Keep probing the loaded economy live** now that the arrays + player index
   are pinned: diff a mission day's merchant/office/town fields vs the ported
   tick (the standing determinism goal), reading live via `read_chain`.

## 2026-07-10 (pm113) — TOOLING: the LIVE-PROBE MCP harness lands — a persistent frida session drives & probes live retail (mouse/keyboard/read/poke/engine-call/screenshot/cheats), verified boot→menu-nav→INGAME→gold-cheat; the fullscreen Bink intro fixed with `/nointro`; two RE targets surfaced

The openrecet probe pattern is now in OpenMare. Goal (user request): a live
harness to probe things static RE / deterministic traces can't easily crack,
build cheats/memory-poking/main-thread-safe function calling to speed up
exercising the game, and form the play-through recipe — with the **ghidra
MCP** wired in alongside for on-demand decompile/xref.

**What shipped** (all committed; details in
[`findings/live-probe-harness.md`](archive/live-probe-harness.md)):

1. **agent live-probe layer** (`tools/frida/openmare-agent.js`, `probe_mode`):
   a per-frame op queue drained at the `fn_frame_limiter` onLeave point (the
   engine thread — the safe place for sim-touching calls). Input ops
   (move/click/drag/wheel/key/text) reuse the PROVEN `var_mouse_x/y`-poke +
   `Send/PostMessage` path (identical engine code to a real player). Plus
   typed read/reads/read_bytes/read_chain/poke, engine-thread `enqueue_call`,
   engine-BMP `shot`, curated `state`, runtime `set_turbo` (conditional Sleep
   swallow + monotonic virtual clock so turbo toggles live), input-lock
   `activate`, and cheats `set_gold` / `set_ms_per_tick`.
2. **`tools/probe_daemon.py`** — spawns retail ONCE (cutestation.soy frida)
   with `/nointro`, bootstraps via `traces/*.seg.jsonl`, BMP→PNG grab sweep,
   line-JSON control socket (`runs/probe/daemon.json`).
3. **`tools/openmare_mcp.py`** — 23-tool stdlib stdio MCP skinning the daemon;
   registered `openmare` in `.mcp.json` via a GC-pinned raw python
   (`~/.local/state/openmare/mcp-python`).
4. ~~`tools/ghidra-mcp.sh` + `.mcp.json` ghidra entry — pyghidra-mcp over
   the analyzed `openmare.rep` (decompile/xrefs on demand).~~ **DECOMMISSIONED
   2026-07-10** (the native decompiler ran away to ~25 GB RSS and OOM'd the box);
   the serving layer (script, venv, `.mcp.json` entry) is gone — use the static
   export `docs/decompiled/all.c` or the Ghidra GUI on `openmare.rep` instead.

**Verified live** (screenshots on the feed): daemon boots retail hidden+turbo
→ MAIN_MENU screenshot → probe click navigates to the Campaign screen →
relaunch with the `new_game` bootstrap trace (rng 19937) reaches **INGAME@339**
→ curated state reads 24 towns / 64 offices / 37 merchants → **`set_gold
999999` round-trips** through `GAME_WORLD.merchants[0]+0` → in-game Lübeck
harbor screenshot. The tick-diff dumper committed first as its own unit
(pm111 pick 1 capture side).

**The intro fix (user-reported):** retail played `Intro_*.bik` FULLSCREEN on
the host monitor at boot — the Bink intro runs in a separate `binkplay.exe`
the window-hide hooks can't catch. Spawning with `/nointro` (like
`frida_capture`) skips it; boot-to-menu dropped 14s → 0.8s, no `binkplay.exe`
process.

**First harness dogfood — the live tick offset RESOLVED (and a
self-correction).** Curated `day` first read 491117 and I wrongly called
`GW+0x14` a "heap pointer" (it reads 0x077e____ — but only because the world
heap shares that range). Warping the sim and watching a **date rollover** with
the harness proved it: clockword 195→196 arrived with a **+253≈256**
(TICKS_PER_DAY) tick delta, so `GW+0x14` IS the sim tick exactly as
`worldtick.h` says, and `day_abs = tick/256` is a day-count from a ~year-0
epoch (491117 ≈ 1345y) that with `day_of_year=193` reproduces the HUD's
"13.Jul 1345". Curated state now reports `tick`/`day_abs`/`day_of_year`/
`week_phase` correctly. Only `ms_per_tick@+0x8d8` + `ticking@+0x914` genuinely
read 0 live (offsets don't match the live object) → kept in `tick_raw`,
untrusted. This is the harness earning its keep: a warp-and-diff nailed in
minutes what byte-staring mis-called.

**One RE target still open** (see the findings doc): **CWnd-button clicks need
real-coord lParam.** Menu items hit-test on `var_menu_hititem` (probe clicks
work); the Campaign screen's buttons hit-test the raw WM lParam client coords,
which the probe reconstructs from logical 800×600 and misses on the hidden
window. Bootstrap traces replay recorded lParams verbatim, so they're faithful
— reach subscreens via a trace until the client-rect scale is resolved.

### Next session — likely picks

1. **Extend the play-through recipe** — record click coords from a `--view`
   session (or resolve the client-rect scale) so probe-driven clicks reach
   Campaign/Load screens without a bootstrap trace; build named waypoints for
   the in-game panels (trade window, office, minimap).
2. **Probe the unfinished RE** — the save DESCRIPTOR player-id slot table
   (`FUN_0043d030`, desc+0x1d4 → DAT_006dfc14) and `FUN_0054de90`'s
   merchant news/logbook sub-callees, live, with `read_chain` + `enqueue_call`.

## 2026-07-03 (pm112) — M3: the daily quartet's 3rd callee SIMULATES — the merchant OFFICE-PRESENCE TRACKER (`FUN_00535450` + `FUN_00535630`) PORTED as `src/mtrack.c` and wired live: per-(merchant,town) "days-absent" counters + a 40-town/16-day history evolve over the loaded `missav\1.pat` SUBOBJ; the last fully-RE'd case-0 callee is now live (quirk #97)

Straight continuation of pm111's "the loaded world SIMULATES" thread —
same pattern, next callee. The dispatcher's case-0 (once/day) slot fires
four callees; pm111 ported the economy (`FUN_005315c0`), `FUN_005310d0`
(date) was ported pm81, and this session ports the **third**:
`FUN_00535450`, the per-player merchant **office-presence tracker**, plus
its saturation helper `FUN_00535630`. That leaves only `FUN_0054de90`
(the merchant news/logbook walk, whose per-merchant sub-callees are still
black boxes) — so **every fully-RE'd case-0 callee is now ported and
running live over loaded state**.

**What it does** (`src/mtrack.{c,h}`, driver `FUN_00535450`): maintains,
per tracked merchant (up to 8 = 1 human + 7 AI), a per-town byte counter
of "consecutive days with no office in this town" — aged +1 each day,
zeroed the instant the merchant opens an office there, then pulled toward
a distance-decayed floor by `FUN_00535630` (reading the `GAME_WORLD+0x6c`
town-distance matrix via `FUN_00531b70`). Plus a separate 40-town × 16-day
rolling history refreshed from `town+0x2c8`. A natural input to AI
expansion/withdrawal decisions; nothing renders it (like the econ tick, it
moves internal accumulators — no new pixel to diff).

**The unblock is the same as quirk #96's:** the pm108-110 save-load work
loads *all* of this callee's inputs. `worldsave.c`'s `gwblob_read`
(`FUN_005351d0`) writes the SUBOBJ image (`gw[0xe8..0xaf0]`), the 8
per-slot `0x28` aging buffers go to `wsv.blk28[]`, the matrix to
`wsv.town_dist`; `worldstate.c` now copies all three into a new `mtrack_t`
before it frees `wsv`. So this runs over real loaded records, not a
speculative fresh model — resolving quirk #64/#65's "not ported: no data
model / would be speculative."

**Port subtleties worth the quirk (#97):** (1) the 8 slot buffers are
retail heap pointers at `SUBOBJ+0xa08`, **not** serialized in the image —
saved out-of-band per non-`0xff` slot — so the port inlines them
(`slot_buf[8][0x28]`) and collapses malloc/free to an index-sentinel +
`memset(0x0f)` on reclaim (behavior-identical, the OOM branch is dead for
a fixed array); (2) the history refresh clears bit `0x20000` iff
`(v & 0x7c0000) >= 0x600000`; (3) the distance-decay tops at 16 = one
above the 15 saturation ceiling, so the absent/NULL-matrix path degrades
exactly to "clamp to 15", and a fresh slot is seeded to `0x0f` (the
ceiling) — closing quirk #64's "why 15"; (4) the free-slot test is
`slot_index ≥ merchant_count`, not `== 0xff`.

**Validated** (`tests/test_mtrack.c`, 31 checks): synthetic byte-exact per
behavior (history sanitize, the matrix accessor, the saturation pass, slot
aging + office-zeroing, inactive release, free-slot assignment), then the
**live missav\1.pat** through the full worldstate chain — four daily
passes, then Part 1's history matches `sanitize(town+0x2c8)` for every
town, every non-free slot indexes an active merchant, tracked == `min(8,
active)`, and each tracked merchant's buffer reads **0 exactly at its
office-towns** (walked independently) and **> 0 elsewhere**. Finding of
note: at mission-1 **start exactly one merchant is active** (the player,
`merchant+8 == 0`); the AI competitors are dormant (`+8 != 0`) and get
tracked as the mission activates them — so the multi-slot machinery is
real but lightly exercised at t=0 (covered synthetically instead). Wired
into `main.c` (the `fn_00535450` hook + `mtrack_bind` on `--load-missav` +
`mtrack_daily` in the `--econ-warp` loop); the mingw32 drop-in builds
clean and the full host suite is green (`make -C tests run`). No
retail/human needed — the verification is the host suite over the
deterministic fixture, same stance as pm111.

### Next session — likely picks

1. **Diff a mission day vs retail** (the determinism goal of the whole
   campaign, unchanged from pm111 pick 2): a frida capture of the same
   mission-1 day compared field-by-field against the ported tick (econ +
   tracker) over the same loaded world. With two of the daily callees now
   ported, the diffable surface is much larger. Needs the retail capture
   (human/remote).
2. **Wire the trade window's price rows to the loaded `econ_town_t`** (the
   visible half — pm110e pick 1's second part): makes the loaded economy
   *tangible* on screen, a real pixel to verify. The price oracle
   (`economy.c`) + loaded `econ` are ready; the window currently opens on
   a demo model.
3. **`FUN_0054de90`** (the last case-0 callee): the merchant news/logbook
   walk. Its `.pst` `0x2310` records are loaded now, but its per-merchant
   step callees (`FUN_0054ce20` et al.) are still black boxes — a bigger,
   multi-session lift than the other three (start by RE'ing `FUN_0054ce20`).

## 2026-07-03 (pm111) — M3: the loaded world SIMULATES — the daily economy tick (`FUN_005315c0` + 4 callees) PORTED as `src/econ_tick.c` and wired live: office income accrues to merchants once per game-day over `missav\1.pat`; `--load-missav 1 --econ-warp 30` evolves the mission-1 economy 30 days (merchant 0 turnover +1200, 13 May → 12 Jun 1300) — the first per-tick callee to run over LOADED state, not just tick the clock (quirk #96)

The M3 headline finally moves from "the tick runs" to "the tick
SIMULATES." The whole trade+save campaign (pm96-110) existed to unblock
exactly this: the case-0 daily quartet has been shaped since pm81 but sat
behind one blocker — *"the port has no runtime town/office/merchant data
model."* The save-load work (pm108-110) delivered it: `worldstate` loads
the full `0x9f8` town / `0x44c` office / `0x650` merchant byte images at
the exact retail strides `FUN_005315c0` walks. So this session byte-decoded
the four black-box callees and ported the whole cluster.

**The cluster** (`src/econ_tick.{c,h}`, driver `FUN_005315c0`):
`FUN_00500820` (daily/office — the income accrual `(office+0x2d2 +
office+0x2d4 + 1) * town-rate` → the owning merchant's turnover pair +
the office's weekly window), `FUN_005006f0` (weekly/office — roll
this-week→last-week, halve + feed the town ledger), `FUN_00529f90`
(the categorized town ledger with a ~84-day windowed sum), `FUN_0052a020`
(monthly/town — a standing-float decay + the 11-slot ledger roll), and
`FUN_004f9220` (the per-town standing float). It runs **directly on the
loaded byte images** — the byte image stays the single ground truth, no
re-modeling. Wired as the `worldtick_hooks_t.fn_005315c0` hook (bound to
the live `gameworld_t`); the day-of-month gate derives from
`gameworld_date_from_tick` (retail's `GAME_WORLD+0x0`, recomputed just
before). Three subtleties worth the quirk (#96): `+0x2c6` means a byte
town-index in an office but a u16 rate in a town (same offset, read both
in one expression); a town timestamp is packed into a field's high 3 bytes
with its low byte reused as a weight (and included in the window compare);
and the monthly-decayed float (`merchant+0x120+town*12`) is the dword
*before* trade_book.md's trade favour (`+0x124`), a distinct field.

**Validated** (`tests/test_econ_tick.c`, 49 checks): synthetic byte-exact
per sub-step, then the live `missav\1.pat` — one daily tick = exactly the
independently-summed office income (**1480 gold/day** across 24 towns / 64
offices / 37 merchants), every office `+0x438` up by its own income, every
merchant turnover pair matching, and town stocks + merchant gold untouched.
**Live in the drop-in**: `--load-missav 1 --econ-warp 30` fast-forwards 30
game-days (the live tick is ~2 min real-time/day) — merchant 0's turnover
`2920 → 4120`, date `13 May → 12 Jun 1300`, headless-logged. The hook is
also installed in the real per-frame tick, so the loaded economy evolves
daily as the sim clock advances (verified the warp doesn't stall the
accumulator — `worldtick_accumulate`'s target is `tick + due`, relative).

Note: the economy tick moves internal ACCUMULATORS (turnover, the town
ledger, AI standing floats) that feed future weekly/monthly rollups and AI
decisions — not the top-bar GOLD (`merchant+0x0`), which only market trades
and payouts move. So there's no new pixel to diff; the verification is the
host suite + the warp log (both deterministic, no retail/human needed).

### Next session — likely picks

1. **The other two case-0 callees, now unblocked**: `fn_0054de90` (daily
   merchant walk + news/logbook — the `.pst` 0x2310 records worldstate
   loads) and `fn_00535450` (the merchant office-presence tracker + the
   `GAME_WORLD+0x6c` distance matrix, both loaded). Same pattern, same
   host-test-over-missav validation — completes the daily quartet live.
2. **Diff a mission day vs retail** (the determinism goal): a frida capture
   of the same mission-1 day, compared field-by-field against the ported
   tick over the same loaded world. Needs the retail capture (human/remote).
3. **Wire the trade window's price rows to the loaded econ_town_t** (the
   standing pm110e pick 1 second half — the render port that makes the
   loaded prices visible).

## 2026-07-03 (pm110f) — M3: top-bar GOLD wired to the loaded merchant — `worldrender_set_money_live` snaps the quirk-#49 odometer to the loaded balance; the headless grab now shows "760.737" + "14.May 1300", BOTH readouts live from `missav\1.pat` (feed: pm110f) — session close: six commits, quirks #93-#95, the complete save chain + a booting drop-in

Small closer on pm110e's pick 1a. The odometer's roll stays what it is (the
new-game intro animation 0→30.000); a LOAD snaps display+target to the
loaded value, and later live changes roll from there. **Player-id
assumption documented in main.c**: merchant 0 — retail resolves the local
player from the save DESCRIPTOR's 8-slot table (FUN_0043d030 reads
desc+0x1d4/+0x204 into DAT_006dfc14), which the port doesn't parse yet;
parsing the descriptor is the clean fix and would also unlock save-slot
metadata (player name, difficulty) for a load-game UI.

Operational note for future headless live runs: pass `--input-trace` as a
WINDOWS UNC path (`\\wsl.localhost\NixOS\opt\src\OpenMare\traces\...`) —
the exe auto-cds to the game dir, so the repo-relative form silently fails
to load and the run idles at MAIN_MENU.

**Deferred for human eyes (next session):** the pm110e/f top-bar frames on
a visible window (both pushed to the feed), and whether booting a mission
should ALSO switch the terrain/minimap to the mission map (currently
town-0 Lübeck renders under mission-1 Edinburgh state — the DAT_006de4e0
town-id→terrain remap is the missing piece).

## 2026-07-03 (pm110e) — M3: the DROP-IN boots from a mission save — `--load-missav N` wires worldstate into the live menu walk: Menu → Single Game → Start now seeds the sim from `missav\N.pat` through the in-process CPR read + savegame_decompress + the seven-block chain + the adapter; the top-bar date renders the LOADED tick ("14.May 1300" headless-grabbed at frame 420, pushed to the feed) — visual re-confirm deferred to the next human session

The second half of pick 1, live in the mingw32 build. `enter_ingame_from_
subscreen` gains the missav path: after the town-0 terrain load and the
new-game seed, `--load-missav N` reads `missav/N.pat` straight out of the
mounted CPR (arc_read_member), decompresses, runs worldstate_from_pat and
replaces g_gameworld with the LOADED state (tick/counts + the packed
town/merchant/office arrays; g_worldstate owns the memory, freed at
shutdown). Verified headless end-to-end: the new_game.seg.jsonl menu replay
(NB: pass the trace as a Windows UNC path — the exe cd's to the game dir,
so the old relative `traces/...` form silently fails) reaches INGAME@317
with "--load-missav 1: v0x82, 24 towns / 37 merchants / 64 offices, 192
ships / 32 convoys, tick 121506024 = 1300-05-13" in the log, runs clean to
frame 600, and the frame-420 grab's top bar reads **"14.May 1300"** — the
loaded tick (232/256 through 13 May) crossed midnight under the live
worldtick. Feed: "pm110e: SIM boots from missav\1.pat".

**Known gaps (deliberate, logged):** the top-bar GOLD readout still shows
the baked 30.000 — not yet wired to the loaded merchant 0 (760,737); the
terrain render stays town-0 (the town-id → terrain-index remap
DAT_006de4e0 is the M2 integration tail); nothing consumes the loaded
econ/ships state in-render yet beyond the date.

### Next session — likely picks

1. **Wire the visible readouts to the loaded state**: top-bar gold ←
   tmerch[player].gold, and the trade window's price rows ← the loaded
   econ_town_t (it currently opens on a demo model) — small, visible,
   headless-verifiable chips that make the loaded economy TANGIBLE.
2. **The tick against loaded state**: with real merchant/town arrays the
   dispatcher's count-gated cases arm; watch a mission-1 day tick over
   the loaded world and diff against a retail frida capture of the same
   mission day (the determinism goal of the whole campaign).
3. **The v0x4d campaign chapters** (unchanged; needs the frida capture).


## 2026-07-03 (pm110d) — M3: the LOADED WORLD becomes PLAYABLE STATE — `src/worldstate.{c,h}`, the save-state→runtime-model adapter: maps worldsave's byte images onto `gameworld_t` / `ships_t` (full field-wise ship/convoy/storm mapping) / `econ_town_t` / `trade_merchant_t`, and the ported trade ops EXECUTE against the loaded `missav\1.pat` — 10 barrels of grain in mission-start Edinburgh cost 143 gold, sell back for 136, everything round-trips (tests/test_worldstate.c, 189 checks)

The first half of the standing pick 1 (wire the loaded state into the live
drop-in), done as a host-tested unit: the adapter (deliberately a separate
layer — worldsave's byte images stay the byte-exact ground truth, so a
mapping bug can never masquerade as a parsing bug; named worldstate because
worldload.{c,h} is the M2 CPR→terrain glue). It runs the FULL seven-block
chain and converts the economy slice: gameworld_t (tick/clock/counts +
packed towns/merchants/offices raw arrays at retail strides), econ_town_t
(stock/thresholds/specialty/flags), trade_merchant_t (gold/embargo), and
the complete ships_t container — every ship_t field in ships.h's offset
map, convoys, storms, list heads, owned routes as ship_route_t (shared
routes stay NULL, worldsave's documented nav-re-solve seam).

**The milestone moment**: `trade_op_buy(&w, ship 0 "Lupus", grain, 2000
units, Edinburgh)` against the LOADED mission-1 economy debits merchant 0's
loaded 760,737 gold by exactly `econ_price_buy` = 143 (stock 36,982 sits in
the cheap band of the loaded+recomputed thresholds), stock drops to 34,982,
the reweighed load rises 21,600→23,600; selling back credits 136 (the
curve's spread — no free money) and every quantity round-trips to the
byte. Date decodes to 13 May 1300 (not January — the epoch pin corrected).
Unit scale documented: 200 internal units = 1 barrel, 2000 = 1 load.

Also this session (pm110→pm110d recap): quirks #93/#94/#95, blocks 6+7,
the .pst, the retail-autosave fixtures, and this adapter — the save chain
went from "five blocks ported" to "a playable loaded world" in one day.

### Next session — likely picks

1. **Boot SCREEN_INGAME from the loaded state** (the second half of pick
   1): main.c gains a `--load-missav 1` path that worldstate_from_pat's a
   CPR member and seeds worldtick/trade with it instead of the baked
   snapshot; the top-bar date should read "13. Mai 1300" — a headless
   frame capture can verify the text without human eyes, and the trade
   window should show the loaded Edinburgh prices.
2. **The tick against loaded state**: the worldtick dispatcher's
   count-gated cases stop being inert with real merchant/town arrays —
   watch the daily quartet run over mission 1 and diff a day of economy
   against retail (frida capture of the same mission day).
3. **The v0x4d campaign chapters** (unchanged).


## 2026-07-03 (pm110c) — M3: the `.pst` second half PORTED — `worldsave_pst_read` = FUN_0054da60 (the 0x6dfc90 daily-merchant-walk/logbook singleton, quirk #61's data): the 0x50020000 "length bias" decodes to a version check (live `.pst` starts `0b 00 fe af`), pre-0xb payloads are DISCARDED (the tutorials' v8 members load as an EMPTY logbook), and the v0xb walk (4 blob lists + count x 0x2310 records) validates against the RETAIL AUTOSAVE — the entire load-save chain now deserializes (quirk #95; suite 2195 checks)

Same-session continuation (pm110 pick 2 → the .pst). Two discoveries made
this chip cheap: (a) FUN_0054ddf0 is a pure RESET — retail throws away
pre-0xb .pst payloads wholesale, so the shipped tutorial fixtures only
exercise the legacy path; (b) the live GOG install carries a retail-1.51
AUTOSAVE (`save/Ein/AUTO.pat`+`AUTO.pst`, written during the user's July 2
retail session) — the only v0xb .pst source, AND a v0x85 .pat (above every
shipped mission's 0x82). Both parse end-to-end: the .pat lands all seven
blocks byte-exactly with zero trailing slack on the FIRST run against the
0x85 gates, and the .pst walks to its final 0xAFFEAFFE marker (13 records,
three populated news lists) with the expected 1 byte of slack. Wired as
OPTIONAL content-agnostic fixtures (`make -C tests fixtures` copies them
from `$OPENMARE_GAME_DIR`; tests skip cleanly when absent).

**Milestone: the complete save-game chain is ported.** FUN_00549f40 (.pat,
seven blocks) + FUN_0054da60 (.pst) + the container codec (quirk #90) —
every byte of a retail save deserializes into host-tested structures. The
runtime bring-up seams (name-pool resolution, nav-graph registrations,
post-load notifies) are documented per block.

### Next session — likely picks

1. **Wire the loaded state into the live drop-in** (the standing pick 1,
   now with the full chain behind it): adapt `worldsave_t`/`ws_ships_t`
   onto `gameworld_t`/`ships_t`/econ views and boot SCREEN_INGAME from
   `missav\1.pat`. The autosave also gives a mid-game state to test
   against once the wiring exists.
2. **The v0x4d campaign-chapter divergence** (unchanged; needs a retail
   frida capture of a campaign load).
3. **Save WRITING** (`FUN_0054a2e0`-side?): with both readers cursor-exact
   and the 0xAFFE sentinel semantics known, a writer would let the port
   round-trip saves — worth a survey chip.


## 2026-07-03 (pm110b) — M3: `FUN_00549f40` CLOSED — the NAMES block PORTED (`worldsave_names_read` = FUN_00511e30: 40 read-past town names, three 20-slot custom-name lists, the christened-ship pool with its on-load offset-table rebuild) and the whole `.pat` main state now parses with ZERO trailing slack — the final 0xAFFE is byte-exactly the last dword of all 12 fixtures (quirk #94; suite 2123 checks)

Same-session continuation of pm110 (pick 2 fell immediately): FUN_00511e30
turned out to be the NAMES block, and everything after it in FUN_00549f40
is cursor-neutral — the FUN_005131b0 ship-name resolver (per-merchant
chains + the five fleet controllers, with a hardcoded legacy-id remap
"Adler der See"/"Altes Fass"/"Willeharm"/… — patch-era compat in the
loader), the FUN_004f6420/FUN_004f6450 merchant name-pointer pass and the
FUN_005048c0/FUN_004d60b0 bring-ups, all needing ASSET name pools the host
port doesn't load (seamed, documented). The christened-ship pools decode
to exactly the scenario names the resolver remaps ("Pirat 1..3",
"Seegurke", "Altes Fass") — a nice internal cross-check.

**Milestone: every byte of the `.pat` main state deserializes.** Seven
sub-blocks, all 0xAFFE-exact across the 12 shipped v0x82 fixtures, and the
buffer is consumed to the very last dword. Remaining in the save chain:
only the `.pst` second half (FUN_0054da60 — the tutorials ship `.pst`
members, so fixtures exist).

### Next session — likely picks

1. **Wire the loaded state into the live drop-in** (pm109/pm110 pick 1,
   unchanged and now strictly more attractive: the whole main state
   loads).
2. **The `.pst` second half** (`FUN_0054da60`, 911 B, same length-prefixed
   shape + `FUN_0054ca20` merchant-record ctor + the 0x50020000 length
   bias): Tut0.pst is already a shipped fixture; same oracle workflow.
3. **The v0x4d campaign-chapter divergence** (unchanged; needs a retail
   frida capture).


## 2026-07-03 (pm110) — M3: the `.pat` AI-PLAYER/PIRATE block PORTED — `worldsave_aiplayers_read` = FUN_00611ae0, the serialized Class11 singleton (0x6e55d0): the polymorphic class pair (0x1e98 base / 0x2f24 extended, save-byte-selected, virtual deserialize), per-ship unit chains (FUN_0061a880 + the FUN_006263d0 ship-controller record), the auto-route records, and the FUN_00612a20 pirate↔prey registration replay; 12/12 fixtures land on the next 0xAFFE (quirk #93; suite now 2108 checks + a new mission-7 fixture)

Continuation of pm109's pick 2 — the "genuine class-hierarchy RE campaign"
turned out to be a single-session port: the cursor-affecting surface of the
whole subtree (FUN_00611ae0 → FUN_005fbf30/FUN_00604600 → FUN_0061a880 →
FUN_006263d0, FUN_00602ef0, FUN_00612a20) is small once the vtables
(PTR_FUN_0067ad44 / PTR_LAB_0067aaa0, slots +0x10/+0x18/+0x28 r2-dumped)
resolve the virtual dispatch. Autonomous session (pure C + host suite + r2;
visual verification n/a). Full byte map: `findings/save-game-format.md`
block 6; quirk #93; cross-ref added at game-world-tick.md §FUN_006127c0.

**What it is.** The sixth `.pat` sub-block deserializes the Class11 manager
@ 0x6e55d0 — the singleton FUN_006127c0(1) ticks EVERY world tick (quirk
#67) — and its player array. The shipped fixtures identify the payload as
the **pirate controller**: missions 6/7 + tutorial 4 carry one class-0
player whose chain-1 units control the scenario's ownerless pirate ships
("Pirat 1..3", "Fenrizwulf", "Flotte Minna", "Herr der Winde"; owner 0xff)
and whose chain-2 unit holds a captured merchant prize ("Grote Marie",
owner merchant 32); mission 7 additionally populates the manager's +0xc30
relation table with symmetric pirate↔prey ship links (96/98 ↔ 136, flag
0xf5) — replayed through the dedup-updating FUN_00612a20 exactly as retail.
Another cross-block dependency like the quirk-#92 ship recount: the derived
unit armament class (unit+0x13c) recomputes from the block-2 SHIPS array's
armament slots (weight tables 0x672cd0/"  MM`:"/0x672ce4, transcribed).

**Validation.** All 12 v0x82 fixtures land byte-exactly on the next 0xAFFE
marker (9 empty, 3 populated); `7.pat` promoted to a shipped test fixture
(units + chains + registrations + a sampled truncation sweep under ASan);
test_worldsave 2108/2108. Documented fixture gaps: the 0x2f24 extended
class, the 0x38 auto-route records, and every ver<0x82 gate are transcribed
from the decompile but unexercised (no shipped save uses them).

**FUN_00549f40 is nearly closed.** Remaining in the `.pat` main chain:
`FUN_00511e30`, then the per-merchant `FUN_005131b0` ship-list fixup — then
`FUN_0054da60` opens the `.pst` second half.

### Next session — likely picks

1. **Wire the loaded state into the live drop-in** (pm109 pick 1,
   unchanged): adapt `worldsave_t` + `ws_ships_t` onto the runtime models
   and boot SCREEN_INGAME from `missav\1.pat` — the first live,
   deterministic economy the ported trade loop can PLAY against.
2. **Close FUN_00549f40**: `FUN_00511e30` + the `FUN_005131b0` ship-list
   fixup, then start the `.pst` (`FUN_0054da60`) — the same
   fixture-oracle workflow, probably another single-session chip.
3. **The v0x4d campaign-chapter divergence** (pm109 pick 3, unchanged):
   needs a retail campaign-load frida capture to locate the legacy
   town-record delta.


## 2026-07-03 (pm109) — M3: the `.pat` MAIN STATE deserializes — five sub-blocks PORTED in one sweep (`src/worldsave.{c,h}`): the GAME_WORLD block (world header + 24 full 0x9f8 town records incl. the FUN_00528070 threshold re-derivation + townext/offices/MERCHANTS/the gw+0xb10 timer-slot array), the SHIPS block (192 ships/32 convoys, names decode, ship_reweigh transcribed), the pending-op queue, the 0xdc block, and the TIMER WHEEL — every one of the 12 shipped v0x82 fixtures lands byte-exact on each block's 0xAFFE marker (quirks #91/#92; tests/test_worldsave.c, 2081 checks)

Continuation of pm108's pick 1 — and it went much further than the towns
block: the trade loop's ENTIRE record set now deserializes from the shipped
missions. Five commits, each a validated logical unit; autonomous session
(pure C + host suite + r2; visual verification n/a). Full byte maps:
`findings/save-game-format.md`; the record models: `economy-records.md`,
`ships-convoys.md`.

**What the trade loop gains.** Everything `economy.c`/`trade_op.c`/
`office.c`/`trade_book.c`/`ships.c` read through views but nothing populated
now loads from `missav\1.pat`: 24 towns (stocks / consumption / production /
flags / office chain heads / facilities / buildings + the 128x226 tile grid
per town), 64 offices (chains cross-check office.c's directory model 1:1),
37 merchants (gold / favour / turnover / embargo / routes), 192 ships + 32
convoys (positions, cargo, names — "Lupus", "Sigel von Danzig"), the pending
synced-op queue and the FUN_004d85c0 timer wheel (two of STATUS's missing
tick data models, incl. GAME_WORLD+0xb10 = FUN_0052d7d0's 15-slot array,
located and loaded). Representation: retail-layout BYTE IMAGES + native side
fields for embedded heap pointers (64-bit-host safe) + typed accessors.

**The 0xAFFE oracle.** The inter-block "length" dwords FUN_00549f40 discards
are a writer sentinel (0xAFFE); landing on `fe af 00 00` after EVERY block x
12 fixtures is a byte-exact whole-block validation that caught a real
transcription trap: the merchant turnover block's NEVER-WRITTEN hole at
+0x47c (quirk #92 — it's the ship count, derived by the SHIPS block's
post-load recount).

**Derived-data discoveries (quirk #91):** the saved price thresholds are
DISCARDED on load — FUN_00528070 re-derives all four bands from flags +
consumption + production + population; the gw+0x18/+0x40 tables double-load
(header verbatim + per-town re-derivation, fixtures agree 1:1); a synthetic
market ('-') building is inserted at the map centre when missing.

**Documented gaps (deliberate):** the v0x4d campaign chapters don't parse
(legacy divergence inside the town record; everything retail 1.51 WRITES is
v0x82 and validates); the AI-trader building-walk fixup + shared-route
re-solve (FUN_00445010) + mission 2's 12 timer-wheel date-rebases are
cursor-neutral post-load fixups seamed with fat comments; the merchant
ver<0x6b __ftol legacy fill refuses rather than guesses.

### Next session — likely picks

1. **Wire the loaded state into the live drop-in**: adapt `worldsave_t` +
   `ws_ships_t` onto the runtime models (`gameworld_t`, `ships_t`,
   `econ_town_t`/`trade_*` views) and boot SCREEN_INGAME from `missav\1.pat`
   instead of the baked snapshot — the first live, deterministic economy the
   ported trade loop can PLAY against. The office_find seam wires directly
   (the office arrays now load).
2. **`FUN_00611ae0`** — the polymorphic AI-player block (12 KB vtable'd
   objects, virtual deserialize): the next unported `.pat` sub-block and a
   genuine class-hierarchy RE campaign. Then `FUN_00511e30` + the
   `FUN_005131b0` ship-list fixup close FUN_00549f40, and `FUN_0054da60`
   opens the `.pst`.
3. **The v0x4d campaign-chapter divergence** — capture a retail campaign
   load via frida (breakpoint FUN_0051b520, dump per-town cursor positions)
   to locate the legacy town-record delta the decompile hides.

## 2026-07-03 (pm108) — M3: the save-game format cracked + the container LZSS codec PORTED — `docs/findings/save-game-format.md` maps the load-save chain (`FUN_004335b0` → header `FUN_00547be0` → loader `FUN_005476e0` → the `.pat`/`.pst` deserializers `FUN_00549f40`/`FUN_0054da60`) and its member naming, and `src/savegame.{c,h}` = `FUN_006387e0` (the bitstream-LZSS every save member + `.rou` file is packed with) — the keystone that turns the 26 shipped `missav\*` scenarios into deterministic, decompressed economy fixtures (quirk #90)

Continuation of pm107's gameplay-trace campaign, **pick 1** (the load-save
economy deserializer — the top trade-loop chip, since the trade loop's pure
functions are all ported but nothing populates the runtime records). Done,
host-tested, one logical unit. Autonomous session (pure C + host suite + r2 RE +
the `p3-lib` reference; no visual/human verification).

**The fixture problem — solved, not deferred.** pm107 flagged pick 1 as needing
a real save file (a fresh game generates its economy from RNG — non-portable,
non-testable per `determinism.md` #4). This session found the fixtures already
ship: `p2arch0_eng.cpr` carries **26 `MISSAV\` members** — the mission /
tutorial / campaign scenarios, each a deterministic `.pat` (main state, +
`.pst` second half for the tutorials). Extractable straight from the CPR by
name; no live game needed. That turns pick 1 from "blocked on a save" into a
concrete, ground-truth-validated port.

**The load-save chain, mapped end to end** (`save-game-format.md`). The
orchestrator `FUN_004335b0` (the `FUN_00498760` new-game twin) is only the
post-load sim bring-up; the reads are `FUN_00547be0` (a version-gated descriptor
header) + `FUN_005476e0` (the state loader). The loader reads TWO members per
slot — `<prefix>\<name>.pat` (→ `FUN_00549f40`, main state) and `.pst` (→
`FUN_0054da60`, second half) — where `<prefix>` is the save class (`Save_Ein\`
single / `Save_Kam\` campaign / `Save_Mehr\` MP / `MISSAV\` mission). Both
members are **codec streams**: the loader mmaps them, reads a 4-byte length
header, and (if compressed) decompresses via `FUN_0054c480` → `FUN_006387e0`
before handing the buffer to the deserializer.

**Ported the container codec `FUN_006387e0`** — `src/savegame.{c,h}`
`savegame_decompress`. It's the engine's bitstream **LZSS**, shared by every
save member AND every `.rou` trade-route file (one routine, many file types).
Byte-verified from `pdf @ 0x6387e0` + the two lookup tables dumped from the
binary, and cross-checked against `p3-lib/p3-rou`'s independent `.rou`
reimplementation. Two load-bearing subtleties (quirk #90): the `int32` length
header is **signed tri-state** (`>0` compressed / `<0` stored-verbatim / `0`
empty), and the count-continuation loop uses **one `2^n−1` mask table for both
the mask and the all-ones terminator** — `p3-rou` splits it into two tables and
carries a typo at index 13 (`0x1ff` for `0xfff`), which retail's single-table
read structurally can't have (masks derived arithmetically here). One house
defensive deviation (retail trusts the archive and never bounds-checks its
cursor; the port refuses to over-read / underflow). Host-tested
(`tests/test_savegame.c`, 39 checks): the real `missav\1.pat` (190 164 →
**955 484 B**, starts `fe af 82 00` = Lübeck) + `Tut0.pst` (357 988 →
**1 099 328 B**), validated by decompressed length + FNV-1a + spot bytes; plus
hand-built synthetic streams (empty / stored / literal / overlapping back-ref /
varlen count) + the defensive error paths. Exact-length match is a strong oracle
— any bit-level desync mis-sizes the output. Full suite green (877 checks incl.
the new 39); mingw drop-in links clean (`savegame.c` globbed into the build).

**Why the codec is the right keystone, not a detour.** The two record
deserializers (`FUN_00549f40`/`FUN_0054da60`) are each a sequential walk of ~8
length-prefixed sub-blocks (towns/ships/office/…) — a genuine multi-session
tree. Decompression gates ALL of it: without it the `.pat`/`.pst` bytes are
opaque. With `savegame_decompress` landed + the fixtures extracted, the next
session decompresses a real save and ports sub-decoders one at a time against
`economy-records.md`'s field maps, each host-validated against the decompressed
ground truth — the established parser pattern (town/navmap/tow), now unblocked
for the live economy.

### Next session — likely picks

1. **Port `FUN_0052fb60` — the `.pat` towns/economy sub-block** (the first +
   version-gated decoder in `FUN_00549f40`'s chain). Decode the `0x9f8` town
   records over `economy-records.md`'s field map (stocks / price thresholds /
   demand / gold), host-tested by decompressing `1.pat` and asserting the
   recovered town state — the first **live, deterministic** economy data the
   ported trade loop (`economy.c`/`trade_op.c`) can read. The concrete unblock
   of the whole M3 trade loop.
2. **Map the rest of `FUN_00549f40`'s chain** (`FUN_00504230`/`004d6350`/
   `004d4bc0`/`004d81e0`/`00611ae0`/`00511e30`) + `FUN_0054da60` (`.pst`) — which
   sub-block carries merchants (`0x650`), offices (`0x44c`), ships (`0x180`);
   cross-ref the per-merchant SHIPS-list fixup `FUN_005131b0` at the tail.
3. **The per-town/merchant field-map deep dive** (pm106/pm107 pick 2, still
   open) — name the opaque town `+0x2c8/+0x2d4/+0x2d8..+0x2e0` + merchant
   `+0x124/+0x464` by their writers; now cross-checkable against a decompressed
   save's actual bytes.

## 2026-07-03 (pm107) — M3: the GAME_WORLD economic-record MODEL mapped + the office (Kontor) directory lookup PORTED — `docs/findings/economy-records.md` decodes the three parallel entity arrays hanging off GAME_WORLD (`0x6de4a0`) — towns `+0x68` (= `DAT_006de508`, stride `0x9f8`) / offices `+0x74` (stride `0x44c`) / merchants `+0x78` (stride `0x650`) — and their accessors; `src/office.{c,h}` ports the per-town office-chain read lookup (`FUN_005308a0`, `alloc_flag=0` — the form all six trade ops call), closing `trade_op.h`'s `resolve_office` seam's read path (quirk #89)

Continuation of pm106's gameplay-trace campaign, **pick 1** (wire the
transactions to real records) — but attacked from its foundation: the record
MODEL, since porting the deserializer blind was the wrong first move (see below).
Done, host-tested, one logical unit. Autonomous session (pure C + host suite +
r2 RE; no visual/human verification).

**Why the model, not the deserializer.** Pick 1's headline ask ("find where the
frames-336–337 burst deserializes the sim/economy records") rests on two
assumptions that r2 dismantled this session: (1) the new-game path does **not**
deserialize the economy — it **procedurally generates** it, and per
`determinism.md` #4 the digits are per-launch **RNG-nondeterministic**, so a
faithful new-game init port is neither cleanly portable nor host-testable — a
poor first target; (2) the array **allocation** + the count writes are all
**`this`-relative** (`mov [GAME_WORLD+0x68], eax` / `[+0x10]`), invisible to
absolute-address search (1011 refs to `0x6de508`, **zero** stores) — and
low-value anyway, since the drop-in allocates its own memory; it needs the
*field data*, not retail's heap layout. So the tractable unblock is the
**load-save** path (`FUN_004335b0`, deterministic, fixture-testable) — and the
prerequisite for porting *any* of it is the record **model**, which is what this
session nails.

**RE'd the GAME_WORLD entity-array container** (from the two accessors, both
`__thiscall this=GAME_WORLD`). `GAME_WORLD` (`0x6de4a0`) owns three parallel
heap arrays: **towns** `+0x68` (stride `0x9f8`), **offices** `+0x74` (stride
`0x44c`), **merchants** `+0x78` (stride `0x650`); counts `+0x10` (towns) / `+0xa`
(merchants); office sentinel `+0x8` / free-list `+0x7e`. **`DAT_006de508` is
literally `*(GAME_WORLD+0x68)`** — the towns pointer, not a separate global. The
merchant accessor `FUN_005303c0` = `id*0x650 + [gw+0x78]` (fully decoded — the
lea-chain is `id*101*16`).

**The offices are the trap.** Unlike towns/merchants they are **not** id-keyed:
`FUN_005308a0` resolves an office by `(town, owning-merchant)` via a **per-town
singly-linked chain** — head in the town record (`town+0x784`), next in the
office record (`office+0x2ca`), owner `office+0x2c4`, town `office+0x2c6`;
a sentinel (`gw+0x8`) terminates. All six trade Ops call it with `alloc_flag=0`
(read path). The `alloc_flag≠0` grow-and-insert path is UI-entangled (reallocs +
per-slot ctor `FUN_004febb0` + local-player **minimap office-marker draws**
`FUN_00590680`/`FUN_005891c0` + a free-list threaded on `+0x2c8`) and is a sim
event, never triggered by the read path — omitted (documented boundary).

**Ported `src/office.{c,h}`** — `office_find(offices, sentinel,
town_office_head, town_count, merchant_count, town, merchant)`, the read-path
chain walk over minimal `office_link_t{owner,next}` VIEWS (like econ_town_t),
returning the office index or `OFFICE_NONE`. Faithful u16 arithmetic; one
defensive deviation (a hop guard so malformed cyclic data returns NONE instead
of spinning — never fires on acyclic data). This is the concrete `resolve_office`
read path (wire it once a world-load builds the office array + per-town heads).
Host-tested (`tests/test_office.c`, 23 checks: single/multi-hop hits, per-town
keying — the same merchant's distinct office in two towns — misses, empty chain,
town/merchant bounds, free-slot skip, the cycle guard, and the sentinel-boundary
head). Full suite green (the new module is standalone — nothing else changed);
mingw drop-in links clean (`src/Makefile` globs `*.c`, so `office.c` is in the
build though not yet called).

**Findings:** new `docs/findings/economy-records.md` (the container + accessors +
consolidated town/merchant/office field maps + the deserializer scoping);
`engine-quirks.md` #89; `INDEX.md` row added.

### Next session — likely picks

1. **The load-save economy deserializer** — now the top trade-loop chip. Find
   where `FUN_004335b0`'s load burst reads the `0x9f8` town / `0x650` merchant /
   `0x44c` office record blocks (the economy analog of the terrain readers in
   `save-load.md`), and port it over `economy-records.md`'s field maps — the
   deterministic, fixture-testable path to LIVE economy data (needs a real save
   file as a fixture). Unblocks the whole ported trade loop + the tick callees.
2. **The per-town/merchant field-map deep dive** (pm106 pick 3, still open) —
   name the opaque town `+0x2c8/+0x2d4/+0x2d8..+0x2e0` (demand/divisor/flags) and
   merchant `+0x124/+0x464` (favour/scale) by cross-referencing their writers;
   `economy-records.md` now has the anchored offsets to hang this off.
3. **The click-DETECTION layer** (pm106 pick 2) — still needs the CButton widget
   model (`FUN_004c78b0`) ported first; unchanged.

## 2026-07-03 (pm106) — M3: the TOWN-SIDE BOOKKEEPING ported, closing the trade transaction's last two seams — `src/trade_book.{c,h}` = `FUN_004f8690` (sale) + `FUN_004f8840` (purchase), the accumulators EVERY trade Op runs after goods+gold move: a saturating merchant "turnover" total + a per-(merchant,town) FAVOUR float (a sale RAISES it, a purchase LOWERS it, weighted by three town demand fields, a 20×3 per-good weight table `0x672e10`, and a headroom fraction), wired through trade_op.c's now-`owner`-carrying `record_sale`/`record_purchase` callbacks

Continuation of pm105's gameplay-trace campaign, **pick 3** (the town-side
bookkeeping bodies — the pm98/pm99 seams). Done, host-tested, one logical unit.
Autonomous session (pure C + host suite + r2 RE; no visual/human verification).

**Why pick 3 and not pick 1/2.** The three standing picks were scoped by r2
first: **pick 1** (wire to real records) needs the economic-record deserializer
(town 0x9f8 / merchant 0x650), which `save-load.md` does NOT cover — it maps
only the terrain world-load — so it's a genuine fresh multi-session RE hunt, not
a single-session chip. **Pick 2** (click-detection) turned out to drag in the
whole **CButton** widget object model: the repeat-click helper `FUN_004c78b0` is
a `__thiscall` on a button with a virtual hit-test (`vtable+0x38`) + auto-repeat
timing (`+0xb8/+0xbc/+0xd8..+0xe4`, global clock `0x6dccf8`) — framework-heavy,
not self-contained. **Pick 3** is pure arithmetic over the merchant + town
records, self-contained, host-testable, and it CLOSES the already-ported
transaction's last seams — the right clean unit. Bonus: it reveals real town +
merchant record fields (a down payment on pick 1's data model).

**RE'd `FUN_004f8690`/`FUN_004f8840` (413/423 B, near-identical mirrors).** Both
`__thiscall` on `this` = merchant[owner], stack args `(int town, int good, int
money, int amount, int flag)` — the arg order nailed from all five call sites
(the earlier finding's buy annotation `(merch,good,town,amount,cost)` was
scrambled; it is `(town,good,cost,amount,0)`). Every one of the six trade Ops
calls them (ship/convoy/office × sell/buy — xref-confirmed; all push `flag 0`).
Two effects: (1) a **saturating lifetime "turnover" total** — `money` added to a
merchant accumulator that re-inits from `money` when `<= 0`, else saturating-adds
at `INT32_MAX`; sale/buy each have a PAIR (`+0x49c`/`+0x4b0`, `+0x4a0`/`+0x4b4`)
picked by `flag` (trade path always 0). (2) a **per-(merchant,town) FAVOUR
float** (`merchant + town*12 + 0x124`) — a **sale adds** it, a **purchase
subtracts** it — `favour ±= (Σ town.demand[k]·W[good][k]) · frac`, where
`frac = min(amount, T1−stock)/T1/town.divisor·merchant.scale`, ×2 for the low
goods when town flag `0x1000` is set (good 0 sale / goods 0..2 buy), ×1.5 when
flags & `0x8a18`; buy halves T1. `W` = the 20×3 float32 weight table `0x672e10`
(dumped). Two load-bearing subtleties (quirk #88): the ×2 gate fires when the
flag bit is SET (the `test/je` reads as "skip when clear") with the good range
differing sale-vs-buy, and the two functions read town stock at OPPOSITE points
around the stock move (sale before the `+=`, buy after the `-=`) — both see the
lower value.

**Ported `src/trade_book.{c,h}`** over minimal VIEWS (`trade_book_merchant_t`
turnover pair + scale + caller-owned `favour[town]`; `trade_book_town_t` for the
`+0x2c8`/`+0x2d4`/`+0x2d8..` fields — stock + T1 shared from `econ_town_t`),
house-style double math with a float32 favour store (economy.c precision
stance). **Wired into the transaction**: `trade_op.h`'s `record_sale`/
`record_purchase` callbacks now carry the acting merchant `owner` (retail's
`this`), and `trade_book_on_sale`/`_on_purchase` are ready adapters snapping onto
them via a `trade_book_ctx_t`. All six trade_op.c call sites + the two existing
tests (`test_trade_op`, `test_op_queue`) updated for the new signature.

**Host-tested** (`tests/test_trade_book.c`, 40 checks; full suite green — the
callback change broke nothing: trade_op 79 / op_queue 73 / trade_window 125 /
warehouse 70 / outfitting 78 all pass; mingw drop-in links clean). Coverage: the
saturating turnover (init/accumulate/saturate/bucket/distinct sale-buy pairs),
the favour delta matched EXACTLY against an independent reference (sale adds/buy
subtracts, min-headroom clamp, halved buy threshold, the ×2 good-range
difference, the ×1.5 mask, both gates → ×3), the edge no-ops (no headroom /
good-OOB still books turnover / town-OOB / NULL favour), and a full round-trip
driving a real `trade_op_sell`/`trade_op_buy` through the wired adapters
(turnover == credited gold / paid cost; favour moved the right way, acting
merchant only). New quirk #88; `findings/trade-window.md` + `engine-quirks.md`
updated.

### Next session — likely picks

1. **Wire the transactions to real records** — the standing M3 unblock (now the
   top remaining trade-loop chip): the economic-record deserializer (town 0x9f8
   / merchant 0x650 / office 0x44c + a live SHIPS array) that populates the
   views ALL these ports read (`econ_town_t` + `trade_merchant_t` +
   `trade_book_merchant_t`/`trade_book_town_t` + `trade_office_t`), plus the
   office lookup `FUN_005308a0`. `save-load.md` covers only the terrain load, so
   this is a fresh RE hunt (find where the burst at frames 336–337 deserializes
   the sim/economy records) — highest leverage, biggest lift; unblocks the tick
   callees too. The whole click→op→dispatch→transaction→bookkeeping loop is now
   ported end to end for all three op families — what it lacks is live data.
2. **The click-DETECTION layer** (the last trade-window seam) — but it first
   needs the **CButton widget model** ported: the repeat-click helper
   `FUN_004c78b0` (virtual hit-test `vtable+0x38` + auto-repeat timing
   `+0xb8/+0xbc/+0xd8..+0xe4` off the global clock `0x6dccf8`) is high-leverage
   UI infra used everywhere, but it's a framework chip, not a trade-window one.
   Port the button widget first, then the parchment Tick `FUN_004a81b0`'s scan
   over `window+0xe8/+0xec` that turns a raw click into the `(row, column)` the
   builders consume.
3. **A per-town/merchant field-map deep dive** — trade_book revealed town
   `+0x2c8/+0x2d4/+0x2d8/+0x2dc/+0x2e0` and merchant `+0x124/+0x464/+0x49c..+0x4b4`;
   cross-reference the ~20 other sim/economy writers of these to name them
   (demand tiers? population? reputation?), a down payment on pick 1.

## 2026-07-03 (pm105) — M3: block A of `FUN_004a8cf0` ported, COMPLETING the parchment's op-derivation (blocks C+B+A) — `src/trade_window.c` gains the office/OUTFIT view's two builders (`trade_window_build_office_goods_op` = opcode-8 PROVISION goods 20..23 in a ×10 unit; `trade_window_build_outfit_op` = opcode-9 fittings/aux, incl. the AUX row at type −1) — and, correcting pm102's premise, `warehouse.c`'s good gate is restored to retail's `< 0x18` so the provision transfer round-trips

Continuation of pm104's gameplay-trace campaign, **pick 1** (the last builder
block), COMPLETING the op-derivation of `FUN_004a8cf0` for all three routing
blocks (C pm101, B pm104, A this session). Done, host-tested, one logical unit.
Autonomous session (pure C + host suite + r2 RE; no visual/human verification).

**RE'd block A (`0x4a8f04`, partner type 5) — the office/OUTFIT view for one
ship.** Reading the two sub-loops straight from `pdf` (Ghidra-undefined, 2457 B)
+ the parchment Tick `FUN_004a81b0` + `px @ 0x69854c`, the "fragile shared-index
loop" the pm104 note flagged resolved cleanly:

- **Goods sub-loop → opcode 8 (`ebp` 0..3).** The good is a fixed 4-entry table
  `0x69854c` = **{0x14,0x15,0x16,0x17} = ids 20..23** — the non-trade SUPPLY
  slots at the tail of the 24-wide ware arrays (matching `ships.c
  ship_ware_unit`, which already returns unit 10 for `good >= ECON_NGOODS`). The
  quantity is a **flat ×10** (`amount = qty×10`, no barrel-flag / ×200 / load
  floor); otherwise it is block B (WITHDRAW buy-col dir 1 + free-hold clamp in
  internal units, DEPOSIT sell-col dir 0; the same `sell_max↔withdraw /
  buy_max↔deposit` cross-wiring; `op_make_transfer` packing). Opcode is always 8
  (office mode targets a ship, never a convoy 0x1b).
- **Fittings sub-loop → opcode 9 (`ebp` 4..10).** Fitting TYPE = `ebx = ebp−5`,
  so the SEVEN rows are types **−1..5**: the first (`ebp=4`) is the AUX row at
  type **−1**, which routes to aux mode via the outfitting handler's UNSIGNED
  `>= 6` compare (quirk #86: `0xffffffff >= 6`). INSTALL = buy col (dir clear);
  REMOVE = sell col (`or 0x80000000` → dir in **bit 31** of `window+0xf8`, quirk
  #85). Count Max is a per-row widget `esi+ebp*4+0x6dc` (`[+0x1c]` install /
  `[+0]` remove). Packed via `op_make_outfit`.

**Ported both builders into `src/trade_window.{c,h}`** (the `0x69854c` table +
`TRADE_OFFICE_*` / `TRADE_OUTFIT_AUX_TYPE` constants), taking the resolved
row/type + column as parameters (sidestepping the `ebp` threading), exactly as
B/C take the resolved good. The field derivations were transcribed from the
push-adjusted stack stores (`c744241c08` opcode-8 base @esp+0x1c; the opcode-9
base likewise), cross-checked against the already-ported `op_make_transfer` /
`op_make_outfit` layouts.

**Corrected pm102 + restored retail's warehouse good gate.** Block A window-
builds opcode-8 transfers for goods 20..23 — DISPROVING pm102's stated premise
that the supply slots "are never window-built for a warehouse op" (the basis for
its narrowing of `warehouse_transfer_ship`'s gate from retail's `good < 0x18` to
`< ECON_NGOODS`). Restored the gate to `< TRADE_NWARES` for both the ship and
convoy handlers and grew `wh_unit` the `>= ECON_NGOODS → 10` supply branch
(mirroring `ship_ware_unit`), so the provision transfer now moves end-to-end.
The ship withdraw path already worked (it uses `ship_stow_cargo`/`ship_ware_unit`
+ the round-free `office_stow_cargo`, never `wh_unit`); no price/`base_price`
path touches these goods, so the widening is safe.

**Host-tested end to end** (`tests/test_trade_window.c` 56 → **125**; full suite
green, warehouse 70 + outfitting 78 unaffected; mingw drop-in links clean). New
coverage: the goods build (opcode 8, good = table[row], the ×10 unit, field
packing, the `sell_max↔buy_max` direction cross-wiring, the internal-units
free-hold clamp, row-OOB / zero no-ops); the fittings build (opcode 9, raw type
packing incl. aux −1 reading unsigned `>= 6`, install/remove dir bit, ship/town/
count fields, count-Max clamp, no-op); a **goods round-trip** (office supply →
ship, good 20 in the ×10 unit, NO gold) and an **outfit round-trip** (a fitting
INSTALL debiting the weight-denominated office inventory + an AUX install
proving the −1 → unsigned-`>=6` route through `outfit_transfer`). New quirk #87;
`findings/trade-window.md` + `engine-quirks.md` updated.

### Next session — likely picks

1. **Wire the transactions to real records** — the standing M3 unblock (pick 2
   for several sessions, now the top remaining trade-loop chip): a world-load
   deserializer populating the views (`econ_town_t` + `trade_merchant_t` +
   `trade_office_t` incl. fittings + a live SHIPS array) + the office lookup
   `FUN_005308a0` behind `resolve_office`. Highest leverage, biggest RE lift;
   unblocks the tick callees too. The whole click→op→dispatch→transaction loop
   is now ported for all three op families — what it lacks is live data.
2. **The click-DETECTION layer** (the last trade-window seam): the parchment
   Tick `FUN_004a81b0` proper — the `FUN_004c78b0` repeat-click scan over the
   per-row button arrays (`window+0xe8/+0xec`), the qty-button '1'..'4'
   selection, and the per-row Max / price / count refresh that fills the view
   the builders read. Turns a raw click coordinate into the `(row, column)` the
   builders consume, closing the window's input half.
3. **The town-side bookkeeping bodies** (`0x4f8690` sell / `0x4f8840` buy, the
   pm98/pm99 seams) — 423 B each; a reputation/turnover accumulator over a large
   unmodeled slab of the 0x9f8 town + 0x650 merchant. Portable over extended
   views, lower-confidence without the data model that populates those fields.

## 2026-07-03 (pm104) — M3: the WAREHOUSE-transfer OP-BUILDER ported — `src/trade_window.c trade_window_build_transfer_op` = block B of `FUN_004a8cf0`, turning a ship(0)/convoy(3) warehouse-mode click into the exact moneyless goods op (opcode 8 / 0x1b) that pm102's `warehouse.c` handlers consume — closing the click→op→dispatch→transaction loop for the GOODS transfer

Continuation of pm103's gameplay-trace campaign, **pick 1** (the widget layer
that ORIGINATES the click), scoped to its clean, high-confidence half: the
op-DERIVATION for **block B** of the parchment key/click handler
`FUN_004a8cf0`. Done, host-tested, one logical unit. Autonomous session (pure C
+ host suite + r2 RE; no visual/human verification).

**Why block B and not the whole of pick 1.** `FUN_004a8cf0` (2457 B) fans out
on the partner-type field `window+0xf0` into THREE routing blocks. pm101 ported
**block C** (the primary market buy/sell, `trade_window_build_op`) by extracting
just the op-derivation and leaving the click-detection (the `FUN_004c78b0`
button arrays + the '1'..'4' qty-key selection) as a seam. This session did the
same for **block B** (partner types 0 ship / 3 convoy = the warehouse mode),
which builds the SECOND family's goods ops. It deliberately left **block A**
(office mode 5) a seam: block A pairs a 4-item **×10-unit** goods loop (opcode 8,
via a 4-entry table `0x69854c`) with a 6-type **opcode-9 fittings** builder whose
fitting index (`ebx = ebp − 5`) is carried across from the goods loop through a
shared `ebp`/`var_14h` — its unit semantics + fragile shared-index loop need the
parchment Tick (`FUN_004a81b0`) RE'd first. Block B is self-contained and maps
1:1 onto the pm102 `warehouse.c` handlers, so it's the right clean unit.

**Ported `trade_window_build_transfer_op(view, good, to_ship, &op)`** (26 host
checks, folded into `tests/test_trade_window.c` — now 56). Block B loops the 20
goods (`goodsmgr` count `0x40a8f0`, display order `0x698538`), hit-tests two
columns, and on a hit builds the moneyless transfer op. The derivation (r2-read
at `0x4a91e1..0x4a9427`):

- **opcode** `(partner_type == 0) ? 0x08 : 0x1b` — retail's branchless
  `neg; sbb; and 0x13; add 8` off `window+0xf0` (ship 0 → 8, any nonzero →
  0x1b), landing exactly on `warehouse_transfer_ship` / `_convoy`.
- **two columns = two directions**, the load-bearing subtlety: col `window+0xe8`
  → WITHDRAW office→ship (dir 1), qty capped by **`sell_max`** (`+0x588`) AND the
  free-hold clamp `window+0x734/200 − window+0x584`; col `window+0xec` → DEPOSIT
  ship→office (dir 0), qty capped by **`buy_max`** (`+0x524`), NO clamp. So the
  `sell_max`/`buy_max` arrays **keep their block-C offsets but flip meaning** in
  warehouse mode — a naive port that assumes the left "buy" column reads
  `buy_max` gets it backwards.
- **amount** — the SAME unit math as block C's buy (load ×10 → ×200 → floor
  ×2000); `amount == 0` ⇒ no submit. Faithful edge kept: an over-capacity ship
  yields a negative withdraw amount that the handler's `abs()` re-withdraws
  (retail skips only an exactly-zero amount; block C shares this).
- **fields** `amount@+4 / partner=window+0xf4@+8 / good@+0xa /
  owner=DAT_006dfc14@+0xc / dir@+0xe` — the `op_xfer_*` layout via
  `op_make_transfer`.

**r2 was load-bearing again.** The Ghidra gap (2457 B, undefined) meant reading
the three blocks straight from `pdf`; the stack-var offsets (`afvd`) resolved the
op record base (`var_1ch`@esp+0x3c → amount@+4, w[2]@+8, w[3]@+0xc), which is how
the field packing + the `sell_max`↔`buy_max` cross-wiring were pinned. The
opcode arithmetic (`sbb`/`and 0x13`) and the ×10/×200/×2000 conversions were
transcribed verbatim.

**Host-tested end to end.** The round-trip builds a WITHDRAW op, submits +
drains it through `op_dispatch` → `warehouse_transfer_ship`, and asserts the
office↔ship move touches **no gold** (the distinguishing behavior vs the market
trade). Coverage: opcode per type, both directions, the field packing, the unit
math, the direction→Max-array selection (withdraw=`sell_max`, deposit=`buy_max`),
the withdraw free-hold clamp vs the deposit no-clamp, and the zero/OOB no-ops.
Full host suite green (trade_window 56; every other suite unchanged); the mingw
drop-in links cleanly (`$(wildcard *.c)`). No new engine quirk — the
cross-wiring is faithful field-usage, not a bug; the negative-amount edge is
block C's, already documented. `findings/trade-window.md` updated (block table +
the §"Block B" subsection + the "what stays a seam" note now points at block A
only).

### Next session — likely picks

1. **Block A of `FUN_004a8cf0`** (the office-mode goods+fittings builder) — the
   last builder block: RE the parchment Tick (`FUN_004a81b0`) enough to nail the
   ×10 goods unit, the 4-entry `0x69854c` table, and the opcode-9 fittings
   builder's shared-index loop, then port it alongside block B. Completes the
   whole `FUN_004a8cf0` op-derivation for all three families.
2. **Wire the transactions to real records** — the standing M3 unblock (pick 2
   for several sessions): a world-load deserializer populating the views
   (`econ_town_t` + `trade_merchant_t` + `trade_office_t` incl. fittings + a live
   SHIPS array) + the office lookup `FUN_005308a0` behind `resolve_office`.
   Highest leverage, biggest RE lift; unblocks the tick callees too.
3. **The town-side bookkeeping bodies** (`0x4f8690` sell / `0x4f8840` buy, the
   pm98/pm99 seams) — 423 B each; `0x4f8690` is a reputation/turnover
   accumulator reading a large unmodeled slab of the 0x9f8 town (`+0x2c8` flags,
   `+0x2d4/8/c/e0`) + 0x650 merchant (`+0x124` per-town reputation matrix,
   `+0x464`, `+0x49c/+0x4b0` turnover). Portable over extended views but
   lower-confidence without the data model that populates those fields.

## 2026-07-02 (pm103) — M3: the ship OUTFITTING transfer ported — `src/outfitting.{c,h}` installs/removes FITTINGS + AUXILIARY units ship↔office against the Kontor's fitting inventory (the warehouse family's THIRD op, opcode 9); the second op family (quirk #84) is now COMPLETE (8/9/0x1b all ported); quirk #86

Continuation of pm102's gameplay-trace campaign, pick 3: the last member of the
trade window's second op family — opcode 9, the ship OUTFITTING transfer
(`FUN_00538210`), which pm102 decoded (quirk #85) and left as the `OP_XFER_FIT`
seam. Done, host-tested, one logical unit. Autonomous session (pure C + host
suite + r2 RE; no visual/human verification).

**Ported `FUN_00538210` into `src/outfitting.{c,h}`** (78 host checks) — kept a
SEPARATE file on quirk #85's explicit warning ("do not fold opcode 9 into
warehouse.c"). `outfit_transfer` moves ship FITTINGS (the `equipment[24]` slots
`ship+0x13c`) and AUXILIARY units (`ship+0x154`) to/from the office's own
fitting inventory, with NO gold and NO price curve — the free "fit out my ship
from my Kontor's armoury" action, the counterpart to the goods transfer.
INSTALL (office→ship) vs REMOVE (ship→office) is the DIRECTION bit — op+8 bit
31, NOT op+0xe. `amount@+4 ≤ 5` = a fitting TYPE, `> 5` = AUXILIARY mode; the
count is at op+0x10 — a **fourth** interpretation of the 5-dword record (quirk
#85), packed by the new `op_make_outfit` + read via `op_outfit_*`.

**The fitting model (r2-verified, `ship_reweigh` already half-touched it).**
The 24 slots hold a TYPE `0..5` or a sentinel `≥ 6`: **6** = the paired half of
a HEAVY mount (weight `≥ 2000` claims an even+odd PAIR, type in the even + 6 in
the odd), **7** = a light-mount marker (an empty odd half flagging its even
neighbour), **0xff** = generic empty. LIGHT fittings (weight `< 2000`) fill any
7-flagged even slot first, then any empty slot. The weight table `0x672cb4`
(`{1000,1000,2000,2000,2000,1000}`, quirk #81) is now **exposed from `ships.h`**
(un-static'd) so both the reweigh and the outfitting share it. Two new
`trade_office_t` VIEW fields carry the office's armoury: `fitting_stock[6]`
(`office+0x124`, **weight-denominated** — count = `stock/weight`) + `aux_pool`
(`office+0x2bc`, a plain count; each aux unit costs 10 hold).

**r2 was load-bearing again (the pm98/pm99/pm102 lesson).** Confirmed the office
lookup is `__thiscall this=GAME_WORLD` with stack args `(ship.owner, ship.town,
0)` (same as opcode 8; the Ghidra `CONCAT22` was noise); the `ret` (no
immediate) confirming a zero-stack-arg `__thiscall(ecx=record)`; and three
oddities Ghidra alone would have blurred, now **quirk #86**: (a) the free-hold
clamp is an UNSIGNED compare of a SIGNED `idiv`, so an **over-full ship (free
hold < 0) reads as "unlimited"** and still fits out — a naive signed-min port
does the opposite; (b) the office inventory is weight-denominated; (c) the
light-fitting REMOVE runs a provably-dead second pass (the port keeps one). The
convoy-integrity REMOVE gate (a valid convoy's leader can't be stripped unless
`convoy.flags & 2` = all-same-owner) is modelled faithfully.

**Wired into `op_dispatch`** as `OP_XFER_FIT` (opcode 9) with the fourth field
layout; `op_is_ported(9)` now true. Every test binary that links `op_queue.o`
(op_queue/trade_window/warehouse) also links `outfitting.o`. Tests +78
(`tests/test_outfitting.c`: light/heavy install with the 6/7 sentinels, the
office-stock + free-hold clamps, the quirk-#86 negative-hold edge, aux
install/remove with both clamps, light remove + the even-half-of-heavy guard,
heavy remove clearing the pair, an install↔remove inventory round-trip, the
gates, all three arms of the convoy-leader gate, and the op_queue layout /
dispatch / submit-drain). One stale `test_warehouse.c` assertion flipped
(opcode 9 is no longer a seam). Full host suite green (outfitting 78; warehouse
70; op_queue 73; ships 132 unchanged). The mingw drop-in links `outfitting.o`
(auto via `$(wildcard *.c)`); not wired live (no CTradeParchment widget layer
originates the click). `findings/trade-window.md` + `ships-convoys.md` +
`engine-quirks.md` updated; quirk #86 added.

### Next session — likely picks

1. **The widget layer that ORIGINATES the click** (still pm101/pm102's pick 1)
   — port enough of the CTradeParchment Tick (`FUN_004a81b0`) + the repeat-click
   helper `FUN_004c78b0` + the '1'..'4' qty-key selection so a real click drives
   `trade_window_build_op` AND the two transfer builders (blocks A/B, which
   originate the warehouse GOODS + OUTFITTING ops — now that all their handlers
   are ported, the builder is the last upstream hop). Larger, only partly
   host-testable.
2. **Wire the transactions to real records** — the standing M3 unblock: a
   world-load deserializer populating the views (`econ_town_t` +
   `trade_merchant_t` + `trade_office_t` incl. the new fitting-inventory fields
   + a live SHIPS array) + the office lookup `FUN_005308a0` behind
   `resolve_office`. Highest leverage, biggest RE lift; unblocks the tick
   callees too. See `save-load.md`.
3. **The town-side bookkeeping bodies** (`0x4f8690`/`0x4f8840`, the pm98/pm99
   seams) — deferred with the full 0x9f8 town + per-(merchant,town) reputation
   records.

## 2026-07-02 (pm102) — M3: the WAREHOUSE GOODS transfer ported — `src/warehouse.{c,h}` moves cargo ship/convoy↔office for free (the second op family's opcodes 8 + 0x1b); `op_dispatch` routes both; opcode 9 decoded and found to be the ship OUTFITTING transfer, not a convoy variant (quirk #85)

Continuation of pm101's gameplay-trace campaign, pick 3: the WAREHOUSE-TRANSFER
family (quirk #84's second op family) — the free "load/unload my own Kontor"
move, the counterpart to block C's market trade. Done, host-tested, one logical
unit. Autonomous session (pure C + host suite + static/r2 RE; no visual/human
verification).

**The "warehouse family" is really TWO goods opcodes + ONE outfitting opcode
(quirk #85 corrects pm101).** pm101 guessed "9/0x1b are the convoy/multi
variants" of the ship transfer 8. Decoding all three: **0x1b (`FUN_005396b0`)
IS the convoy variant** of 8 — the same moneyless goods move distributed across
a convoy's owner-filtered members. **But 0x09 (`FUN_00538210`) is a different
subsystem: the ship OUTFITTING transfer** — installing/removing *fittings*
(cannons/upgrades in the `ship+0x13c` equipment slots) and *auxiliary units*
(`ship+0x154`) against the office's fitting inventory (`office+0x124`) + aux
pool (`office+0x2bc`), sized by the weight table `0x672cb4`. It re-purposes the
op record a FOURTH way (a town byte @+8 whose high bit is the direction; branch
on amount ≤ 5 = fitting-type vs > 5 = aux). So opcode 9 needs the office
fitting-inventory model none of the goods transfer touches — a separate future
slice, left an unported seam (`OP_XFER_FIT`).

**Ported the goods transfer (opcodes 8 + 0x1b) into `src/warehouse.{c,h}`**
(70 host checks): `warehouse_transfer_ship` (`FUN_00538100`) and
`warehouse_transfer_convoy` (`FUN_005396b0`) over the `trade_world_t` view +
the `resolve_office` seam (the same the market office ops use). Both resolve the
ship/convoy owner's office at its current town, `abs()` the amount, then move
goods with NO gold and NO price curve: deposit (ship→office) clamps to the hold;
withdraw (office→ship) clamps to free hold then office stock. The convoy variant
DISTRIBUTES across members (deposit dumps each whole hold in list order, last
member gives the remainder; withdraw fills each to a whole-unit multiple of its
free hold, skipping a member that can't fit one unit). Each touched ship is
reweighed + view-dirtied.

**New ship primitive `ship_stow_cargo` (`FUN_005180c0`, `ships.{c,h}`)** — the
SIBLING of `ship_add_cargo`: it stows cargo at a known per-UNIT price (not a
total cost), divides the running average by the un-rounded (old+amount) BEFORE
re-rounding the hold, and has an explicit empty-hold branch (avg = price). The
office side has its own per-unit stow (`FUN_004ff6f0`, a static in warehouse.c),
mirroring the same split against trade_op.c's total-cost `office_add_cargo`
(`0x5007a0`). The two per-unit stows are how the moneyless transfer carries the
sender's running-average valuation into the receiver.

**Wired into `op_dispatch` (`op_queue.{c,h}`)** with the second-family field
layout: `OP_XFER_SHIP=0x08` / `OP_XFER_CONVOY=0x1b` (+ `OP_XFER_FIT=0x09`
documented as a seam), an `op_make_transfer` packer, and `op_xfer_*` accessors
(partner@+8, good@+0xa, owner@+0xc, dir@+0xe byte) — so a submitted opcode-8
record now dispatches to warehouse.c exactly as the trade family dispatches to
trade_op.c. The convoy owner is gated on the full u16 before the u8 narrowing
(same alias guard as the convoy trade).

**r2 was load-bearing** (the pm98/pm99 lesson): confirmed the office lookup is
`__thiscall this=GAME_WORLD(0x6de4a0)` with stack args `(owner, town, 0)` (the
Ghidra `CONCAT22` was noise), and the exact ecx targets of every `__thiscall`
the two handlers make — `0x5180c0` ecx=ship, `0x4ff6f0` ecx=office,
reweigh/mark-dirty ecx=the touched member. Ghidra alone would have mis-attributed
which object each stow/reweigh operates on.

Tests +78 (new `tests/test_warehouse.c` +70: both directions of both handlers,
the hold/stock/abs clamps, the whole-unit floor, member distribution + owner
filter, the running-average transfer, not-in-port + office-seam no-ops, the
faithful sub-unit discard, and the op_queue round-trip; `tests/test_ships.c` +8
for `ship_stow_cargo` directly). Full host suite green (all modules; ships
124→132, op_queue/trade_op unchanged at 73/79). The mingw drop-in links
`warehouse.o` (auto via `$(wildcard *.c)`); not wired live yet (no
CTradeParchment widget layer originates the click). `findings/trade-window.md`
+ `ships-convoys.md` + `engine-quirks.md` updated; quirk #85 added.

### Next session — likely picks

1. **The widget layer that ORIGINATES the click** (still pm101's pick 1) — port
   enough of the CTradeParchment Tick (`FUN_004a81b0`) + the repeat-click helper
   `FUN_004c78b0` + the '1'..'4' qty-key selection so a real click drives
   `trade_window_build_op` (and, for the warehouse modes, the transfer builder
   in blocks A/B) in the drop-in. Larger, only partly host-testable.
2. **Wire the transactions to real records** — the standing M3 unblock: a
   world-load deserializer populating the views (`econ_town_t` +
   `trade_merchant_t` + `trade_office_t` + a live SHIPS array) + the office
   lookup `FUN_005308a0` behind `resolve_office`. Highest leverage, biggest RE
   lift; unblocks the tick callees too. See `save-load.md`.
3. **Port the SHIP OUTFITTING transfer** (opcode 9, `FUN_00538210`; quirk #85)
   — the third warehouse-family op, now characterized: fittings + aux move
   against the office's fitting inventory (`office+0x124`/`+0x2bc`) sized by the
   weight table `0x672cb4`. Needs the office fitting-inventory model + the
   equipment-slot semantics (light/heavy split, the paired-slot `6` sentinel)
   the `equipment[24]` model already half-touches in `ship_reweigh`.
4. **The town-side bookkeeping bodies** (`0x4f8690`/`0x4f8840`, the pm98/pm99
   seams) — deferred with the full 0x9f8 town + per-(merchant,town) reputation
   records.

## 2026-07-02 (pm101) — M3: the OP-BUILDER ported — `src/trade_window.{c,h}` turns a buy/sell click into the exact synced op the window submits; `op_dispatch`'s six opcodes VERIFIED against the dispatcher; the parchment's SECOND op family found (quirk #84)

Continuation of pm100's gameplay-trace campaign, pick 1: the last upstream
hop — the window's own submit call site (`FUN_004a8cf0`). Done, host-tested,
one logical unit. Autonomous session (pure C + host suite + static RE; no
visual/human verification).

**`FUN_004a8cf0` is not one buy/sell path — it forks into TWO op families.**
The parchment key/click handler fans out on the partner-type field
`window+0xf0` into three routing blocks. **Block C** (types 1 ship / 2 office
/ 4 convoy, at `0x4a9427`) is the direct trade — it builds exactly the six
opcodes `op_dispatch`/`trade_op.c` handle. **Blocks A/B** (types 5/0/3, at
`0x4a8f04`/`0x4a91e1`) build a **second family** — opcodes 8/9/0x1b →
dispatcher handlers `0x538100`/`0x538210`/`0x5396b0`, bodies undecoded. The
partner-type PAIR (ship 0 vs 1, convoy 3 vs 4, office 2 vs 5) picks the family;
pm96's "`FUN_004a8cf0` builds a 16-byte op" saw only one fork (quirk #84). The
opcodes look adjacent (8 vs 1/2) but are NOT the same transaction — a trap
worth a quirk.

**`op_dispatch` VERIFIED, not guessed.** The dispatcher `FUN_00535760` switches
the record's opcode through a 193-entry jump table at `0x537030`; the six
trade cases resolve to exactly the ported handlers (1→`0x537340`, 2→`0x537450`,
0x19/0x1a→`0x539300`, 0x58→`0x53d2b0`, 0x59→`0x53d3c0`). pm99/pm100's opcode
constants are confirmed correct. Block C's own opcode is computed
**arithmetically** (office special-cased to 0x58/0x59; ship/convoy is
`base + ((type!=1)?0x18:0)`, base 1 sell / 2 buy), and the field stores —
read through a `push`-shifted esp — re-confirm the op_queue.h record layout
(`amount@+4`, `good@+8`, `partner=window+0xf4@+0xa`, `owner=DAT_006dfc14@+0xc`,
`town=window+0xf8@+0xe`).

**Ported into `src/trade_window.{c,h}`** (30 host checks): `trade_window_build_op(
view, good, buy, &op)` over a minimal `trade_parchment_t` selection view. It
mirrors block C's opcode selection + the qty-button→internal-units amount (the
per-good-Max clamp; buy: loads×10→barrels, non-office hold-capacity clamp
`+0x738/200 − +0x5e8`, ×200, load-good floor `/2000*2000`; sell: ×200 barrel /
×2000 load; amount==0 ⇒ no submit) + the field packing via `op_make_trade`.
Tests pin each opcode per partner×column, the qty table + unit conversions,
the Max/capacity clamps, the load floor, the zero no-op, and a full
build→`opq_submit`→`opq_drain`→`op_dispatch`→`trade_op` round-trip (a docked
ship's hold sells into a town, stock/gold move). The widget layer that DETECTS
the click (the `FUN_004c78b0` button arrays, the '1'..'4' qty-key selection,
the Tick's per-good Max/price refresh) stays a seam — the caller supplies
(good, column) + the view's precomputed Max/capacity.

Tests +30 (new `tests/test_trade_window.c`). Full host suite green (all
modules); the mingw drop-in links `trade_window.o` (auto via `$(wildcard *.c)`).
Not wired live yet — no CTradeParchment widget layer to originate the click.
`findings/trade-window.md` updated (the op-builder + the op_dispatch
verification + §"Two op families"); quirk #84 added.

### Next session — likely picks

1. **The widget layer that ORIGINATES the click** — port enough of the
   CTradeParchment Tick (`FUN_004a81b0`) + the repeat-click helper
   `FUN_004c78b0` over the per-good buy/sell button arrays (`window+0xe8/+0xec`)
   + the qty-button key ('1'..'4') selection, so a real click drives
   `trade_window_build_op` in the drop-in. This is the parchment widget model
   the port has deferred; larger, and only partly host-testable.
2. **Wire the transaction to real records** — the standing M3 unblock: a
   world-load deserializer populating the views (`econ_town_t` +
   `trade_merchant_t` + `trade_office_t` + the live SHIPS array) + the office
   lookup `FUN_005308a0`. Highest leverage, biggest RE lift; unblocks the tick
   callees too. See `save-load.md`.
3. **Port the WAREHOUSE-TRANSFER family** (quirk #84, now characterized) — the
   second op family is the free ship↔office (Kontor) cargo move, no gold/price.
   `FUN_00538100` (opcode 8, decoded) composes the already-ported ship
   reweigh/add-cargo primitives + the `trade_office_t` view + two new helpers
   (`0x5180c0` ship add-cargo-with-avg, `0x4ff6f0` office add-cargo); 9/0x1b are
   the convoy/multi variants (undecoded). A clean, self-contained next unit.
4. **The town-side bookkeeping bodies** (`0x4f8690`/`0x4f8840`, the pm98/pm99
   seams) — pure leaf reputation/turnover accumulators (423/413 B, no calls),
   but they read ~8 still-opaque town/merchant fields (`town+0x2c8/0x2d4/0x2d8/
   0x2dc/0x2e0` + a per-(merchant,town) reputation array at `merchant+0x124`),
   so validation is arithmetic-only until the records are modeled. Deferred.

## 2026-07-02 (pm100) — M3: the OP-QUEUE transport ported — `src/op_queue.{c,h}` carries the six trade ops from a window submit to the ported handlers; the whole window→submit→dispatch→transaction path is now reachable in the drop-in

Continuation of pm99's gameplay-trace campaign, pick 1: the sharpest chip —
the transport that carries all six now-ported trade Operations from the
window's submit to `trade_op.c`. Done, host-tested, one logical unit.
Autonomous session (pure C + host suite; no visual/human verification).

**The op record is 0x14 bytes / 5 dwords, not 16.** The pm96 "16-byte op"
was the payload; the real stride the insert copies (`FUN_00543f10`, `0x14`)
and the drain walks (`FUN_00546870`, `in_ECX + i*5`) is 20 bytes. Fields sit
at fixed offsets the handlers read straight off ECX: opcode `+0`, amount
`+4`, good `+8`, partner `+0xa` (ship / convoy / office-merchant id), owner
`+0xc` (acting merchant, convoy ops), town `+0xe`. Ported as `op_t {u32 w[5]}`
with typed accessors mirroring the exact `*(u16*)(in_ECX+n)` reads — a
`_Static_assert` pins the 20-byte ABI, and a byte-offset test nails good@8 /
partner@0xa / owner@0xc / town@0xe.

**Submit / drain are two halves of a double-buffered command queue.**
`FUN_0054aa70` (submit, ~170 call sites — the universal "do a synced action"
API) is a thin MP-lockstep wrapper: `container[0] & 0xc` ("networked game")
spins on a sync flag, single-player is a **lock-free append** into the queue
sub-object at `container+0x48` via `FUN_00543f10` (a block list: `0x34`
records/block, next block at `+0x420`). `FUN_00546870` (the Operations
manager, once per world step) swaps the submit buffer to a drain buffer and
walks it — **opcode `< 0xc1` → `FUN_00535760`** (the 0x0..0xc0 gameplay
dispatcher, where the six trade cases live); **opcodes `0xc1..0xd4` are
engine/network control handled inline by the manager, NOT the dispatcher**
(the world **tick is opcode 0xc4** → `FUN_00530e80` — this session finally
places the pm-era tick inside the same Operation stream as the trade ops).

**Ported into `src/op_queue.{c,h}`** (73 host checks): the record + accessors,
a FIFO transport (`opq_submit`/`opq_drain` — drain snapshots the count so a
handler's re-entrant submit defers to the next drain, the retail submit/
drain-buffer split), and `op_dispatch` routing the six trade opcodes into
`trade_op.c`. `FUN_00535760` dispatches the six cases with **no pre-check**
(the handlers self-validate), so `op_dispatch` is a pure field-unpacking
router; ~40 other cases (ship/convoy/town/office notifications) stay seams,
and `op_is_ported` reports coverage. Two faithful edges: the convoy owner is
gated on the **full u16** (`op_owner >= merchant_count`) BEFORE the u8
narrowing `trade_op_convoy` takes, so a high owner can't alias onto a valid
low merchant; office ops resolve their record through a new
`trade_world_t.resolve_office` seam (retail `FUN_005308a0`, a 0x44c-stride
hash-chained array — still unmodeled), no-op'ing when unwired or on a miss.

**The convoy sub-barrel discard (a test caveat, confirmed not a code bug).**
My first convoy test used amount 500 (2.5 barrels of spices) and saw both
members fully drained where 100 units should have survived — because
`ship_reweigh`'s whole-unit floor (`wares[k] % unit`, quirk-adjacent to #81)
**discards** the sub-barrel remainder the distribution stranded in the last
member. But the window only ever submits whole barrel/load multiples (qty ×
200 / × 2000), so this is unreachable in play; the test now uses barrel-
aligned amounts (400/400 members, sell 600 → 200 survives). Good confirmation
that the flooring is real and that `trade_op_convoy` is faithful.

Tests +73 (new `tests/test_op_queue.c`): record ABI + accessors, `op_is_ported`,
dispatch routing for all six opcodes (world mutation matches a direct
`trade_op_*` on a pre-trade snapshot), the not-docked / seam-opcode no-ops,
the office resolver seam (used + NULL + miss), the convoy owner full-width
guard, and FIFO submit/drain incl. buffer growth past one block. Full host
suite green (all modules); the mingw drop-in links `op_queue.o` (auto via the
`$(wildcard *.c)` build). Not wired live yet — the drop-in has no
CTradeParchment widget layer to originate a submit. `findings/trade-window.md`
updated (the record layout table + the submit/drain architecture + the port).

### Next session — likely picks

1. **The window submit call site** (`FUN_004a8cf0`) — the last hop that turns
   a buy/sell click into an `op_make_trade` + `opq_submit`. Small and now
   fully unblocked (the record layout + transport are ported); it needs the
   CTradeParchment qty-button state (`window+0x148`/`+0x520`) and the ×200/
   ×2000 unit conversion. Makes the trace-authored Space→buy path submit a
   real op in the drop-in.
2. **Wire the transaction to real records** — the standing M3 unblock: a
   world-load deserializer populating the views (`econ_town_t` +
   `trade_merchant_t` + `trade_office_t` + the live SHIPS array), plus the
   office lookup `FUN_005308a0` behind the `resolve_office` seam. Highest
   leverage, biggest RE lift; unblocks the tick callees in the same stroke.
   See `save-load.md`.
3. **The town-side bookkeeping bodies** (`0x4f8690`/`0x4f8840`, the pm98/pm99
   seams) — a reputation/turnover model over the 0x9f8 town + per-(merchant,
   town) reputation array. Deferred with the full records.
4. **Trace inc-2 live** (a watched session): author a buy click into
   `trade_loop.seg.jsonl`, capture retail, verify the town-stock/merchant-gold
   deltas match `op_dispatch(op_make_trade(...))` via a `--mem-dump`.

## 2026-07-02 (pm99) — M3: the CONVOY + OFFICE trade variants ported — the whole six-opcode trade-transaction family now lives in `src/trade_op.{c,h}`; quirk #83 (the convoy buy's own 32-bit affordability shrink)

Continuation of pm98's gameplay-trace campaign, pick 3: finish the trade
family. The ship buy/sell was pm98; this session ports the remaining four
opcodes — convoy sell/buy (`0x19/0x1a`) and office sell/buy (`0x58/0x59`) —
so `trade_op.c` now covers all six synced trade Operations. Done,
host-tested, one logical unit. Autonomous session (pure C + host suite; no
visual/human verification needed).

**The convoy handler is NOT a "lead-ship wrapper"** (the pm98 dispatch's
guess). `FUN_00539300(sell)` **distributes** the trade across the convoy's
member ships — walking `convoy+0xa` via `ship+0x6`, filtered to the op's
owner (`+0xc`). The two directions are asymmetric in a way that matters for
pricing: **SELL** dumps `amount` member-by-member (each ship's whole hold of
the good in turn), then prices the **TOTAL through the curve ONCE** and
credits gold once; **BUY** caps to min(amount, Σ free hold, town stock) then
buys **per member**, each chunk its own `econ_price_buy` (the curve moves per
member — but the per-chunk integrals sum to the whole-quantity integral, bar
per-call ftol rounding, which the test exploits). Reuses the pm95b/pm98 ship
primitives verbatim (`ship_reweigh`/`ship_add_cargo`).

**Quirk #83** — the convoy buy declines the 64-bit affordability solver
(`FUN_0052f3e0`, quirk #82) the ship/office buys call, and inlines its **own
32-bit** proportional shrink (`imul eax,esi; cdq; idiv edi` — r2-confirmed at
`0x539584`). So `gold·amount` **truncates to 32 bits** — the exact overflow
the 64-bit solver exists to avoid — and the step is re-derived each iteration
with no grow-back. Latent in normal play but faithful; the port replicates
the wrap with `(int32_t)((uint32_t)gold * (uint32_t)amount)`. The shrink runs
per member against the merchant's *running* gold, so a convoy spends its
owner's purse down ship by ship.

**The office (Kontor) variant** introduces a new record — but only a minimal
VIEW of it (the `trade_merchant_t` pattern): `trade_office_t` = stock
`+0x4+good*4`, running-avg price `+0x3b8+good*4`, owner `+0x2c4`, town
`+0x2c6`. The office IS the cargo holder (no ship), with its own add-cargo
**`FUN_005007a0`** — simpler than the ship's (no unit re-round; the buy rounds
before calling). Faithful edges preserved: office buy has **no hold clamp**
(retail gates warehouse capacity `+0x2ec` at the window, not the op) and **no
embargo gate**; office sell moves stock even for a fleet-owned office, just
skipping the gold credit; the office buy's commit block runs even at amount 0
when the cost is already affordable (a faithful 0-unit no-op that still books).
The office lookup itself (`FUN_005308a0(merchant, town)` — a `0x44c`-stride
hash-chained array under `GAME_WORLD+0x74`, alloc-on-miss) was read for the
record layout but stays a seam: the port takes the resolved office directly,
like it takes the resolved ship.

**r2 was load-bearing again** (the pm98 lesson): confirmed the convoy loop's
`ship_reweigh`/`ship_add_cargo` operate on the current **member** ship
(`ecx=esi`/`edi` at `0x53940c`/`0x539669`, not the op or convoy), the office
add-cargo's `ecx=ebp`=office, and the shrink's 32-bit width. Ghidra alone
would have mis-attributed all three.

`trade_op.c` also DRY'd: the inline `(avail/unit)*unit` in the ship buy is now
the shared `round_down_unit(good, x)` helper the convoy/office buys use too.
Tests +40 (39→79): convoy sell (distribution + owner filter), convoy buy
(multi-member distribution priced against a snapshot replay + the shrink
invariants), the not-moored gate, office sell (clamp + fleet-owner), office
buy (stock clamp + the shared affordability path). Full host suite green
(all modules); the mingw drop-in links `trade_op.o` (not wired live — awaits
the op-queue consumer). `findings/trade-window.md` + `ships-convoys.md` +
`engine-quirks.md` updated.

### Next session — likely picks

1. **The op-queue** (`FUN_00535760` dispatch + `FUN_0054aa70` enqueue) — now
   the sharpest chip: it is the transport that carries all six now-ported
   trade ops (plus the ship/convoy notifications) from the window's submit to
   the handlers. `FUN_0054aa70` is a thin MP-lockstep sync wrapper around the
   real insert `FUN_00543f10` (the `& 0xc` gate = "networked game"; single-
   player is a lock-free append). `FUN_00535760` (1028-line decompile) is the
   0x0–0xc0 opcode switch; porting the dispatch skeleton + wiring the six
   trade cases to `trade_op_*` (and seaming the rest) makes the trade submit
   path reachable. Most of its ~46 handlers stay unported (seams).
2. **Wire the transaction to real records** — the standing M3 unblock: a
   world-load deserializer populating the views (`econ_town_t` +
   `trade_merchant_t` + `trade_office_t` + the live SHIPS array). Highest-
   leverage but the biggest RE lift; unblocks the tick callees in the same
   stroke. See `save-load.md` for the format.
3. **The town-side bookkeeping bodies** (`0x4f8690`/`0x4f8840`, the pm98/pm99
   seams) — a reputation/turnover model needing the 0x9f8 town production
   fields + the per-(merchant,town) reputation array. Deferred with the full
   records.
4. **Trace inc-2 live** (a watched session): author a buy click into
   `trade_loop.seg.jsonl`, capture retail, verify the town-stock/merchant-gold
   deltas match `trade_op_buy` via a `--mem-dump` (gate on the delta
   relationship — digits are nondeterministic per determinism.md #4).

## 2026-07-02 (pm98) — M3: the buy/sell TRANSACTION ported — `src/trade_op.{c,h}` composes a new SHIPS cargo/load slice + the affordability solver over minimal merchant/town views (the standing data-model blocker, routed around)

Continuation of pm97's gameplay-trace campaign, pick 2: turn the RE'd-but-
deferred trade EXECUTION into a live port. Done, host-tested, in three
logical commits. Autonomous session (user away; no visual/human verification
needed — pure C + host suite).

The pm97 dispatch framed the buy/sell execution as blocked on "the runtime
town(0x9f8)/merchant(0x650)/ship records." The unblock: don't model the FULL
records — model **minimal VIEWS** of exactly the fields the transaction
reads (the same pattern `econ_town_t` set in pm97), and **seam** the rest.
That made the whole transaction portable now.

**Slice 1 — the SHIPS cargo/load primitives** (`src/ships.{c,h}` +24 checks;
commit 1). The three retail "reweigh" fns the trade Ops compose:
`ship_reweigh` (`FUN_005182b0` — recompute cargo_value/load/hold_penalty/
crew_need, return FREE hold), `ship_add_cargo` (`FUN_00517fe0` — add cargo at
a running average purchase price), `ship_mark_dirty` (`FUN_00517770`).
**r2 was essential**: Ghidra rendered the cargo-value accumulator as a bare
`__ftol()` with no argument; the disassembly showed `cargo_value +=
ftol(float32(ware) · avg_price[+0xb4])`. Dumped the fitting weight/crew
tables (`0x672cb4` u16[6] / `0x672cc8` u8[6]). Added the ship fields these
touch (avg_price[24], cargo_value, hold_penalty, crew_need, equipment[24],
aux_hold, pax) and fixed `ship_reset` to seed empty fitting slots to the ≥6
sentinel retail uses (else a fresh ship levies a phantom 24-slot penalty).
**Quirk #81**: the stored load rounds UP to 200 but the returned free hold
uses the un-rounded body count — a silent off-by-≤199 if you conflate them.
Reuses `economy.h`'s `econ_barrel_flag` for the shared ware-unit table (DRY;
`ships.o` now links `economy.o`).

**Slice 2 — the affordability inverse-solver** (`src/economy.{c,h}` +section;
commit 2). `econ_solve_affordable` (`FUN_0052f3e0`) — the "buy as much as my
money allows" path: 64-bit proportional shrink to an affordable amount (the
ORIGINAL cost held as a fixed divisor), then a unit-by-unit grow-back capped
at the desired amount. **Quirk #82**: when the proportional seed rounds below
one whole unit it early-returns 0/0 — "buy Max" with just under a barrel's
worth of gold buys *nothing*, not one (faithful; the seed is a heuristic, not
a floor). Tested vs an exact anchor + an invariant sweep (affordable,
unit-aligned, maximal, cost-consistent).

**Slice 3 — the transaction** (`src/trade_op.{c,h}` 39 checks; commit 3).
`trade_op_sell` (`FUN_00537340`) + `trade_op_buy` (`FUN_00537450`) compose
the price oracle + the cargo/load slice + a **minimal merchant view**
(gold `+0` / embargo `+0x608`) + the `econ_town_t` stock (mutated in place),
with **seams** for the town-side reputation/turnover bookkeeping
(`0x4f8690`/`0x4f8840` — they touch an unmodeled slab of the 0x9f8 town + a
per-(merchant,town) reputation array). The exact operation ORDER is
preserved (pricing + bookkeeping read PRE-trade stock; the town-stock move
happens last). Faithful edges: the embargo gate applies only to merchant
owners (fleets bypass); the trade-partner flag is NOT re-gated in the handler
(retail gates the *window* upstream — a non-partner op still dumps cargo for
0 gold); fleet-owned trades return 0 (retail would credit `merchant[owner]`
OOB, unreachable via the window). Tests check the COMPOSITION against a fresh
`econ_price_*` call on a pre-trade snapshot (clamps, gates, deltas, a
buy→sell round-trip losing gold to the arbitrage spread) — prices aren't
re-anchored (that's `test_economy`'s job).

Ledger +11 touched / +11 tested (113→124 / 65→76). Full host suite green;
mingw drop-in links all three (not wired live — like `worldtick`/`economy`,
standalone host-tested until a consumer calls them). `findings/trade-window.md`
+ `ships-convoys.md` updated (transaction PORTED); quirks #81/#82.

### Next session — likely picks

1. **Wire the transaction to real records** — the standing M3 unblock is now
   sharply defined: a **world-load deserializer** that populates the views
   these ports read (the 0x9f8 town-economy record → `econ_town_t` + the
   trade fields; the 0x650 merchant → `trade_merchant_t` gold/embargo; the
   live SHIPS array). With that, `trade_op_*` runs on real data and the tick
   callees (pm80-90) unblock in the same stroke — they wait on the same
   records. This is the highest-leverage next chip.
2. **The op-queue** (`FUN_00535760`, the 0x0-0xc0 synced-action dispatcher):
   trade ops 1/2/0x19/0x1a/0x58/0x59 are cases in it. Porting the dispatch +
   the enqueue helper (`FUN_0054aa70`) lets the trade window's submit path
   reach `trade_op_*` end-to-end (and carries the ship/convoy notifications).
3. **Convoy/office trade variants** — `0x19/0x1a` (`FUN_00539300`) convoy and
   `0x58/0x59` (`FUN_0053d2b0/3c0`) office sell/buy: same pieces, no ship
   (office capacity from `office+0x2ec`, gold from the office's merchant).
4. **The town-side bookkeeping bodies** (`0x4f8690`/`0x4f8840`, the pm98
   seams): a reputation/turnover model — needs the 0x9f8 town production
   fields (`+0x2d4/2d8/2dc/2e0`, flags `+0x2c8`) + the per-(merchant,town)
   `+0x124` reputation array. Deferred with the full records.
5. **Trace inc-2 live** (pm97 pick 1, deferred to a watched session): author
   a buy click into `trade_loop.seg.jsonl`, capture retail, and verify the
   town-stock/merchant-gold deltas match `trade_op_buy` via a `--mem-dump`
   (gate on the delta relationship — digits are nondeterministic).

## 2026-07-02 (pm97) — M3: the trade PRICE MODEL fully resolved and PORTED — `src/economy.{c,h}` (the economy Rosetta stone) + the whole buy/sell transaction RE'd end-to-end

Continuation of pm96's gameplay-trace campaign, pick 1: finish the price
formula. Done — and ported and host-tested — plus the transaction
execution RE'd end-to-end. Autonomous session (user away; human
verification deferred).

**RE — the two price fns FULLY RESOLVED** (`findings/trade-window.md`
§"Price functions — FULLY RESOLVED", x87 read of `FUN_0052e1d0` sell /
`FUN_0052e430` buy). Both are **`__thiscall`** on the fixed **economy
singleton `0x6de3d8`** (pm96's pseudocode missed the `this`); stack args
`(good, town, amount)`. The model:

```
gold = ftol( base_price[good] * INTEGRAL of M(s) ds )
```

integrated (trapezoidally — `fmul 0.5` @ `0x66bc58`) over the stock the
trade *moves* (sell raises town stock, buy lowers it). `M(s)` is
piecewise-linear through the good's 4 stock thresholds
(`town+0x4f0+good*0x10`), with **asymmetric** level sets — the arbitrage
spread: SELL `[E64,1.4,1.0,0.7,0.5]` (`0x673a08`), BUY
`[4.0,1.5,1.0,0.8,0.6]` (`0x6739e8`). Resolves pm96's two open items:
(a) the **per-good base-price factor = table `0x673a18`** (20 goods,
dumped + mapped to names via `0x6c0bb0`: grain 0.055 … skins 3.3825 —
the premium goods are exactly the strategy guides' high-profit list);
(b) the sell zero-stock level **E64 = `*(float*)(this+0x64)=0x6de43c` is a
difficulty VARIABLE** (default 2.0, alt 2.2/1.8), not a constant. Buy-side
edges: **overshoot** charged flat 4.0×, hard **reserve floor** (200
barrel / 2000 load = the manual's silent no-op), **specialty** good 1.15×
(`town+0x6f0`). Quirks **#79, #80**. Correction to pm96: the sell/buy
gates (`byte 0x76d & 1` vs `dword 0x76c & 0x100`) are the **same physical
bit** — one "town is a trade partner" flag.

**PORT — `src/economy.{c,h}` + `tests/test_economy.c` (52 checks, green)**.
The 20-good tables (base price / barrel flag / names) dumped verbatim;
`econ_area_curve()` integrates the curve (flat 4.0 below stock 0 = the buy
overshoot); `econ_price_sell/buy` apply the gate, E64, reserve floor,
overshoot, specialty. Area in double but base_price as the exact float32
constants, so results reproduce retail's ftol off-by-ones (`1.4f*170 →
237`, not 238). Test: integrator vs an **independent 200k-step
dense-sample reference**, hand-computed anchors, difficulty ordering,
every edge, the buy>sell spread. `econ_town_t` is a minimal VIEW of the
retail 0x9f8 record; a deserializer will map it. Ledger +2 (113 touched /
65 tested). mingw drop-in links it.

**RE — the transaction EXECUTION, end-to-end** (op-1 sell `FUN_00537340`
already had; op-2 buy `FUN_00537450` now). A buy adds two clamps a sale
doesn't need: **hold-space** (`FUN_005182b0`) and **affordability**
(`FUN_0052f3e0` — a 64-bit iterative **price-curve inverse-solver**: the
"buy Max within my gold" path), with whole-barrel/load rounding
(÷200/÷2000). Then cargo/gold/stock moves + town bookkeeping
(`0x4f8690` sell / `0x4f8840` buy). **Merchant model anchor**
(`FUN_005303c0`): `merchant[id] = *(GAME_WORLD+0x78) + id*0x650` (stride
**0x650**, gold `+0`, embargo `+0x608`) — cross-confirms quirk #61.
The two ported price fns are the engine's **universal price oracle** —
**25 sell + 39 buy call sites** (trade window, op handlers, office/convoy,
the whole merchant-AI / auto-trade / world-init economy). Display
cross-check: CTradeParchment::Tick (`0x4a8480`/`0x4a850e`) prices each
good row with exactly these two fns → `"%u"` — the port's numbers ARE the
retail display.

**Why the EXECUTION isn't ported** (deliberate boundary): it touches the
still-unmodeled **ship** (owner/town/cargo — `src/ships.c` domain),
**merchant** (gold/embargo, stride 0x650), and **town** runtime records —
the same standing data-model blocker the tick callees hit. `economy.c`
stops at the price boundary; a `src/trade_op.c` composes the execution
once those records land (`*_env_t` seam, `ships.c` style).

### Next session — likely picks

1. **Trace inc-2 live** (frida, deferred to a watched session): author the
   `1`-key + a buy click at fixed coords into `trade_loop.seg.jsonl`,
   capture retail, and verify the town-stock/merchant-gold deltas match
   `econ_price_buy` via a `--mem-dump` of the town record
   (`0x6de508+town*0x9f8`) + merchant. Digits are nondeterministic
   (determinism #4) so gate on the *delta relationship*, not absolutes.
2. **Unblock the runtime data model** — the town-economy record (0x9f8;
   have stock/thresholds/specialty/flags) + merchant (0x650; gold/embargo)
   + ship trade fields. This is THE standing M3 blocker (tick callees AND
   the trade execution wait on it); the anchors are now concrete. Then
   `src/trade_op.c` (op-1/op-2 execution) falls out.
3. **Parchment render skeleton** (pm96 pick 2): window base (SetVisible
   `0x4b21a0`) + `scripts/parchment.ini` geometry + the per-row draw
   (`FUN_004a7390`) fed by `econ_price_*` over a baked town fixture; then
   port-side INGAME keystate + Space poll so `trade_loop.seg.jsonl`
   replays on the port. (Visual — human verify when back.)
4. **Trace inc-3**: ESC close → F8 sea map (big new-view arc, CSeaMap
   class37).
5. Standing pm95b picks (ships slice 2 `FUN_00506720`, convoy movement
   `FUN_00502110`, the `FUN_00535760` opcode table — the trade ops
   1/2/0x19/0x1a/0x58/0x59 are cases in it).

## 2026-07-02 (pm96) — M3: gameplay-trace campaign opens — the trading loop researched, `traces/trade_loop.seg.jsonl` opens the retail trade window, the whole open path RE'd (`CTradeParchment`, new `findings/trade-window.md` + `findings/gameplay-trading-loop.md`)

Course change (user): step off the at-sea/combat RE and drive the port
from **gameplay** — build up an input trace that *plays* the game
(the core trading loop; combat skippable), porting whatever it hits.

**Research** (`findings/gameplay-trading-loop.md`): official manual
(hotkey appendix §17.1 extracted from the Steam PDF) + strategy guides.
The loop: town view → select ship → dock crane / **Space** = trade
window (buy low) → **F8** sea map → right-click town → sail (worldtick
domain) → arrive → sell high. Full hotkey + mouse-gesture tables are in
the doc — the trace-authoring vocabulary.

**Trace inc-1** (`traces/trade_loop.seg.jsonl`, committed): new_game
canon + authored `WM_KEYDOWN/UP(VK_SPACE)` at INGAME+200/+208. Retail
replay 2/2: the **"Trading goods" window opens over Lübeck** at the
exact frame — 20 goods, town stock, buy/sell prices, Office 0/500
column (the player starts WITH a Lübeck office), Ø-price, qty
1/5/50/Max. Pushed to the feed. Determinism caveat: structure is
run-stable, the DIGITS are not — determinism.md #4 (per-launch rand
consumption) provably reaches the world-gen economy; port tests will
gate on structure + baked fixtures.

**RE** (`findings/trade-window.md`): the full Space→window chain —
keystate table `0x6dcbc0` (VK-indexed, bit0 edge/bit1 level; the mouse
"button bits" are entries +1/+2 of the same table), two-tier dispatch
(MFC map → `CGameScreen::OnKeyDown FUN_004247a0` — ESC/Ctrl-digits/
Enter/Tab/Pause/± only — vs per-frame keystate polls), the **Space
poll at `0x58cc18`** inside CLightningView's tick (`0x58b7f0`, slot
+0xf4) → `FUN_0059ae40` (selection→partner logic, the manual's §8.1.4
verbatim, incl. the no-office error parchment) → **`CTradeParchment::
Open FUN_004a9690(type, idx, town)`**. Window factory `FUN_00424d50`
names ~a dozen UI singletons with exact sizes (incl. the standing
DAT_006cbb10 candidate, 0x5d8B, ctor `0x41cdc0`). Class fully mapped:
singleton `DAT_006d9584`, vtable `0x66fea0`, Draw `FUN_004a7390`
(sgl_DrawText, text-trace-proven), Tick `0x4a81b0`, Toggle `+0x118`,
'1234' qty hotkeys in `FUN_004a8cf0`, layout from
`./scripts/parchment.ini`. Click path = town-view command dispatcher
`FUN_00594dd0` case 0x16 (dock crane). **Two data-model anchors**: the
town array `DAT_006de508` / stride `0x9f8` / count `[0x6de4b0]`, and
the office lookup `FUN_005308a0(merchant, town, 0)` — the announced
approach vector into the missing town/merchant models. Harness notes:
killed two stray retail instances (teardown hangs on long no-exit
traces — keep runs short); call_trace.jsonl rows are FLAT (not
batched) — a wrong parser cost three "empty" runs before the fix.

**Inc-2 head start (same session)**: the buy/sell click is a **synced
Operation** — `FUN_004a8cf0` packs `{op, qty×200|×2000, (good,partner),
(player,town)}` → `FUN_0054aa70` → `FUN_00535760` cases **1/2**
(ship sell/buy), **0x19/0x1a** (convoy), **0x58/0x59** (office); six
more opcodes of the pm95 table named. Op-1 handler `FUN_00537340`
decoded = the economy Rosetta stone: **ship cargo array `ship+0x54` +
good×4**, **town stock `DAT_006de508 + town×0x9f8 + 4 + good×4`**,
merchant gold at `merchant+0x0` (`FUN_005303c0` lookup, `+0x608`
embargo bits), and the **price functions `FUN_0052e1d0` (sell) /
`FUN_0052e430` (buy)**: piecewise-linear over a per-good 4-threshold
curve table `town+0x4f0+good×0x10`, band multipliers 1.4/1.0/0.7
(`0x673a08/0c/10`), min-stock reserve 1 load/1 barrel on the buy side.
Internal stock unit = barrel/200 (load-goods ×2000, barrel-goods ×200,
flag `DAT_00672c14[good]`; 1 load = 10 barrels confirms the manual).
Goods order table `DAT_00698538`, name table `0x6c0bb0`, count
`FUN_0040a8f0`. All in findings/trade-window.md §transaction.

### Next session — likely picks

1. **Finish the price formula** (x87 read of `FUN_0052e1d0/e430`
   @0x52e2a0.., find the per-good base-price factor + the window's
   displayed-price refresh site as cross-check), then **trace inc-2
   live**: '1' + a buy click at fixed coords → verify stock/gold deltas
   against the formula via a `--mem-dump` of the town record.
2. **Port the parchment layer skeleton**: window base (SetVisible
   `0x4b21a0` semantics), parchment.ini geometry, `FUN_004a7390` column
   layout → render the trade window in the drop-in over the town view,
   fed from a baked town-goods fixture; extend port-side INGAME input
   (keystate table + Space poll) so `trade_loop.seg.jsonl` replays
   end-to-end on the port.
3. **Trace inc-3**: ESC close → F8 sea map (a whole new main view — big
   arc, the CSeaMap/class37 world).
4. Standing picks from pm95b (ships slice 2, `FUN_00502110` convoy
   movement, `FUN_00535760` opcode table).

## 2026-07-02 (pm95b) — M3: `src/ships.{c,h}` lands — the SHIPS at-sea core PORTED and host-tested (100 checks); two byte-precision corrections to the pm95 read

Same-day port of the morning's RE, pm95 pick 1 (first slice). New module
`src/ships.{c,h}` implements the **at-sea core**: the container (entity +
convoy arrays, four free lists, three active list heads, the 16-slot
storm registry, player counters), entity alloc (`0x507d60` grow-by-0x40
semantics) and the unlink-from-everything destructor (`FUN_00507fb0`),
the full x-sorted order list (`FUN_0050d040` unlink / `FUN_0050ce50`
splice with its defensive half-unlink + sea-anchor clamp /
`FUN_0050d0c0` bubble re-sort, translated write-for-write), the
byte-exact speed formula (`FUN_005170f0`, base table `0x67366c` dumped:
{635, 693, 520, 578}), the **storm system** (`FUN_005051e0` spawn +
`FUN_005053c0` storm tick + `FUN_00505290` avoidance — quirk #77
verbatim) and the **movement/wear step** (`FUN_00516cc0` — quirk #78),
with a `ships_env_t` seam for everything outside the container (nav
class35, view class37, merchant/town accessors, op queue) in the
worldtick-hooks style. The state-machine walk, convoy pump, and in-port
AI band are the documented next slice. `tests/test_ships.c`: 100 checks
(alloc/grow/free-list segregation, order-list sort/scan/defensive
orphaning, hand-derived speed vectors, storm spawn/cap/expiry/
stationarity, damage asymmetry, stall-to-cell-edge, type matrix,
avoidance gating + safe-waypoint selection, wear cadence, derelict-op
stagger, waypoint advance/arrival/open-sea endpoint). Suite green
(now 15 binaries); mingw build links the module.

**Two corrections to pm95's docs, caught by implementing against the
bytes** (both fixed in quirks #77/#78 + the findings doc): (1) storm
damage's min-1-HP clamp applies ONLY to convoy members — solo ships are
unclamped and can be storm-sunk outright (and N in-core members of one
convoy each trigger the convoy-wide pass: N× damage per storm tick);
(2) `ship+0x3e/+0x3f` is ONE u16 idle-age counter that SATURATES at
0x700 (high byte = idle days 0–7), not a wrapping counter plus a stage
byte. Also pinned: `+0x3c/+0x3d` are one u16 dirty-flags field (the
"storm damage" and "sinking" marks are the same bit 0x100), and the
frozen-port bounce writes counter `0x100` = a one-day state-1 wait.
Ledger hygiene: unported functions are cited in src/ comments as bare
`0x...` VAs so the derived coverage counts only the 11 genuinely
ported functions.

### Next session — likely picks

1. **Slice 2 of `src/ships.c`**: the `FUN_00506720` state-machine walk
   itself (port + sea + convoy loops) over these primitives, with the
   unread in-port AI band (`0x518860`/`0x518b80`) as NULL hooks.
2. **`FUN_00502110`** (2271B, convoy movement) — unblocks the convoy
   half of the machine.
3. **Map `FUN_00535760`'s opcode table** (0x0–0xc0).
4. Standing deep-dives / backlog per pm95.

## 2026-07-02 (pm95) — M3: the SHIPS tick fully shaped — ship/convoy state machine + the storm tick; storms turn out to be STATIONARY (quirks #77, #78; new `findings/ships-convoys.md`)

The last untouched every-tick dispatcher callee is down:
`FUN_00506720` (5519B) is the **ship/convoy state machine** — two
intrusive ship lists (in-port head `SHIPS+0xe8`, at-sea `+0xea`) and a
convoy list (`+0xec`), each walked with a per-status switch, plus a
daily (tick-of-day `0x6f`) pump of five self-destructing pirate-fleet
objects (`SHIPS+0xc` = `DAT_006dd7ac[5]`) and an every-8th-tick tail
`FUN_005053c0` that IS the storm tick pm94 predicted — with the twist
that **storms never move**: no drift code exists; they sit, damage
(`max_health>>6` type 0, `>>5` winter, none type 1), stall ships by
rewinding their fractional movement without crossing a cell (types 0/1
only), and expire (duration −8 per run; quirk #77). The x-sorted
doubly-linked order list (`+0xa/+0xc`, pm94b) turns out to exist FOR
the storm's O(local) neighbor scan; storm avoidance is gated on a
newly-found 0x10-stride side-record pool (`SHIPS+0x0`, count `+0xf2`)
and reroutes via nav `FUN_00447580`. Second headline: **at-sea wear**
(quirk #78) — real-merchant ships lose 1 HP every 4th tick while
sailing (storm damage clamps at 1 HP; wear is what sinks you), and
derelict AI ships sail home via ops staggered by `tick ^ ship_id`.
Four more byte-exact `p3-lib` cross-confirmations land for free:
`ship+0x18` health / `+0x24` = `ShipRoute{points,len}` / the full speed
formula (`0x67366c` base table, /4096 load, /1024 health factors) /
departure routes solved by class35's `calculate_route` (`0x445010`,
type 2) with ETA at `ship+0x48`. Identities resolved by cross-ref:
`[0x6cbdc8]` = **class35, the navigation singleton** (pm94's open-water
grid = its nav matrix), `[0x6cbdd8]` = **class37, the sea-map view**,
`0x6ddbb0` = static town data **Anfahrt coords** (`0x6ddb90+0x20`),
`DAT_006dfc14` = **local player merchant index**, `merchant+0xe` =
ship-list head (pm90 confirmed), and a trade-route pool singleton at
`0x6dd728` (0xdc-stride records in a ring, indexed by `ship+0x132`).
Container now complete: four free lists (`+0xe0/+0xe2/+0xe4/+0xe6` —
entities segregate on `ship+0x137`), per-town list heads
`town+0x81c/+0x81e/+0x820`, four per-tick player counters
`+0x100..+0x106`. ~25 new ship fields, full convoy layout, destructor
(`FUN_00507fb0`) unlink protocol documented. Deferred: convoy movement
`FUN_00502110` (2271B), the in-port AI/autotrade think band, battle
checks. Docs-only; suite green.

### Next session — likely picks

1. **Build `src/ships.{c,h}`** — the SHIPS model is now the
   best-specified missing runtime data model (container + ship + convoy
   byte-complete, state machine mapped); a host-tested skeleton with
   stubbed merchant/town/op-queue seams is feasible today, worldtick.c
   pattern. Statuses 0/1/2/3/0xf/0x11 + storm tick + wear first.
2. **`FUN_00502110`** (2271B) — convoy movement, the `FUN_00516cc0`
   counterpart; completes the at-sea half of the machine.
3. **Map `FUN_00535760`'s opcode table** (`0x0`–`0xc0`) — five more
   opcodes seen enqueued this session (0, 3, 8, 0x16, 0x22) all land
   there; the table read would name them wholesale.
4. The three standing deep-dive candidates — `FUN_006281f0` (6713B),
   `FUN_0051ba10` (927B), `FUN_004f7bb0` (2470B).
5. Unchanged backlog (pm94 pick 5) minus the entries closed here
   (`[0x6cbdc8]` identity, `0x6ddbb0` producer, DAT_006dd7a4 suspect row).

## 2026-07-02 (pm94b) — M3 chaser: Operation `0x78` traced to the storm creator; `FUN_00535760` identified as THE low-opcode Operation dispatcher (the synced gameplay-action table)

Same-day chaser off pm94's spawner finding, closing the weather
system's last black box — and finding the op-queue's counterpart to
pm92's wheel table on the way. Inside the Operation pump
(`FUN_00546870`), opcodes `< 0xc1` route to `FUN_00535760` (6349B, one
incidental citation in six weeks, previously unidentified): a flat
switch over cases `0x0`–`0xc0` — **the multiplayer-synced gameplay-
action dispatch table**. Mapping it wholesale is a pm92-style session
of its own; today only case `0x78` was cashed in: `FUN_005051e0`
(170B, `__thiscall` on SHIPS), which finds a free slot in the 16-entry
storm registry, allocates a **class-4 scrollmap entity** via
`FUN_00507d60` (the entity allocator — grows the `SHIPS+0x4` array by
0x40×0x180 with malloc/memcpy/free and free-list-links the tail;
surface-read), stores position into registry and entity, and sets a
dirty byte on `[0x6cbdd8]+0x2b22`. Registry layout byte-proven:
`{entity_id, duration, x, y, type, 0}` — which **corrects pm94's field
order** and reveals that the daily proximity scan keys on `type == 0`:
bit1 of `town+0x9c4` flags *late-summer type-0 storms only*. All 16
slots busy → the operation is silently dropped (the registry is the
real storm cap). Remaining storm unknowns (drift, duration decrement,
slot free) are expected inside the SHIPS tick — the standing next
target. Docs-only; suite green.

### Next session — likely picks

1. **`FUN_00506720`** (5519B) — the SHIPS class per-tick step; now
   additionally motivated as the likely storm drift/expiry home.
2. **Map `FUN_00535760`'s opcode table** (`0x0`–`0xc0`) — the synced
   gameplay-action set; the third and biggest treasure map after the
   wheel (#73) and the pump's own high cases.
3. The three standing deep-dive candidates — `FUN_006281f0` (6713B),
   `FUN_0051ba10` (927B), `FUN_004f7bb0` (2470B).
4. **Ships/convoys runtime data model** — now five shaped consumers
   (+ the entity allocator surface).
5. Unchanged backlog (see pm94 pick 5).

## 2026-07-02 (pm94) — M3: the whole weather/season family read — harbor-ice model, storm system, deterministic weather RNG; an original-engine BUG found in the winter-storm spawner (quirks #75, #76; new `findings/weather-season.md`)

All six step-function bodies pm93 deferred are now read; the daily
driver's subsystem is fully shaped end to end (new subsystem doc:
`findings/weather-season.md`). The pieces: **harbor ice** — the freeze
step walks all towns daily updating `town+0x9b8` (amount) with a
latitude-derived rate `(x−2y+3600)/50` off a previously-unknown
per-town coordinate table (`0x6ddbb0`, stride 0x34), derives the level
byte `+0x9bd` (quirk #70's consumer value), and while frozen solid
rolls a 1.5%-daily port closure: `town+0x2c8 |= 0x4000000`, "The port
of %s is frozen!" through the default view, and a wheel task (opcode
`0x35` = the reopen handler, now read too) due level+1 days out —
dropping the wheel's `+0x4` reentrancy guard around the mid-pump
insert. **Storms** — a 16-slot registry embedded at `SHIPS+0x20` over
quirk #72's scrollmap-entity array; seasonal spawners roll template
tables and enqueue **Operation `0x78`** (so weather syncs through the
op queue); a daily scan flags towns within 151 units (bit1 of
`town+0x9c4`). **Determinism** — the freeze/rotation steps build a
ror-1 LCG RNG *on the stack*, seeded from a game-state hash: identical
peers compute identical weather (quirk #76). And the headline find,
**quirk #75**: the winter spawner advances its template table by 2
bytes instead of 14 — six coherent designed storm records proven in
the data, of which retail only ever reads record 0 aligned; the rest
fire as garbage overlays or never. The drop-in must reproduce the bug.

Also mapped in passing: `GAME_WORLD+0x8f` (rotating chosen-town
cache), the speed-scale table `0x66de7c` `{120,90,60,30,20,900}`, the
open-water grid singleton `[0x6cbdc8]` (untraced identity), and
`FUN_0042b4c0` = post-message-via-default-view (`[0x6cbb40]`).

Not ported — needs town model + wheel + op queue; the doc is the port
plan. Docs-only; suite green.

### Next session — likely picks

1. **`FUN_00506720`** (5519B) — the SHIPS class per-tick step; the last
   untouched every-tick callee (quirk #72 receiver). Multi-session
   sized, highest-leverage single target in the tick campaign.
2. **The Operation dispatcher's `0x78` case** — the storm-entity
   creator / registry writer; would close the weather system's last
   black box and open the op-opcode table the way pm92 opened the
   wheel's.
3. The three standing deep-dive candidates — `FUN_006281f0` (6713B),
   `FUN_0051ba10` (927B), `FUN_004f7bb0` (2470B).
4. **Ships/convoys runtime data model** — still the best-documented
   build candidate (now four shaped consumers).
5. Unchanged backlog: singleton classes (`DAT_006cbb10`/`DAT_006e5558`/
   `DAT_006cc3e8`, now also `[0x6cbdc8]` the nav/water grid),
   `DAT_006df270` suspect row, speed-mode UI control, `GAME_WORLD+0x6c`
   producer, water-tint search, native-studio blind spot.

## 2026-07-02 (pm93) — M3: timer-wheel opcode 0xd shaped — the daily weather/season driver; `GAME_WORLD+0x4` day-of-year PROVEN with calendar anchors (quirk #74)

Same-day chaser off pm92's opcode table: `FUN_004e4984` (181B), the
function ROADMAP and quirk #70 had already cited twice from unrelated
directions, is the **daily season/weather step**. It branches on
absolute day-of-year windows — freeze processing for days 333-58 (≈ Nov
29 - Feb 28, exactly bracketing quirk #70's Nov-Jan harbor-ice months),
a thaw step otherwise, every-4th-day and winter/summer every-3rd-day
periodic events (the latter pair gated on the `DAT_006df31c` sim-live
check, its 4th sighting) — then self-reschedules `due += 0x100` (one
day). The payoff: `GAME_WORLD+0x4` ("clockword") was inferred to be
day-of-year from watch correlation (pm76) and ported as
`(tick>>8)%365` (pm81); absolute season windows in a weather function
are the first *semantic* proof. Also: `FUN_0051ba10`'s argument
(dispatcher case 3/7) is therefore the day-of-year, and the freeze step
(`FUN_004e45c4`, surface only) walks all towns reading `town+0x9bd` —
the producer trail for the harbor ice flag. Six step-function bodies
deferred; not ported (needs the town model). Docs-only; suite green.

### Next session — likely picks

Unchanged from pm92 except: pick (b)'s flagship example is done — the
remaining wheel handlers are mostly `0x4db330`-`0x4ecf64` unknowns;
`FUN_004e45c4` (freeze step, town+0x9bd producer) is now the most-cited
unread one.

## 2026-07-02 (pm92) — M3: `FUN_004d85c0` fully shaped — the engine's generic timer wheel; ~46-handler opcode table mapped; only ONE every-tick black box left (quirk #73)

Same-day follow-on to pm91, cashing in the receiver identity it found:
`FUN_004d85c0` (1126B, `this = 0x6dd73c` = p3-lib
`SCHEDULED_TASKS_ADDRESS`, byte-verified at the dispatcher call site)
is not one subsystem's tick at all — it's the **scheduled-task queue
pump**, the engine's generic "run X at tick T" mechanism. A
sorted-ascending-by-due-tick intrusive linked list over a stride-0x18
task array (all three p3-lib `scheduled_task.rs` offsets byte-exact:
due `+0x0`, next `+0x4`, opcode `+0x6`), with a free-list recycle path,
a reentrancy guard, and an insertion-sort re-sink helper
(`FUN_004d8dd0`, 158B, fully read). Due timestamps are **absolute
`GAME_WORLD.tick` values**; the dispatcher pumps it every tick.

**The payload is the opcode→handler table** (0-0x39, ~46 distinct
handlers, all mapped in `findings/game-world-tick.md`) — a subsystem
treasure map where several known threads reconverge: opcode 0xd is
`FUN_004e4984` (ROADMAP's ice/sailing-season citation, third
corroboration); opcode 0x1a walks all merchants backwards via quirk
#61's exact accessor+count; opcode 0x2c uses the `DAT_006df31c`
sim-live gate (third subsystem seen using it) and a per-task period;
opcode 0x14 is tied to the jump-one-day flag
(`STATIC_OPERATIONS+0x928`); opcode 0x32 is p3-lib's
`ALDERMAN_MISSION`, exactly as their enum claims; opcode 0x37 exposes a
new per-merchant flag bitmask at `merchant+0x608`. Weekly (`0x700`) and
10-day (`0xa00`) reschedule constants recur inline. Also flagged:
p3-lib's `missions.rs` is a *conflicting* second read of this same
singleton — the bytes match `scheduled_task.rs`, not it (quirk #67
lesson applied).

**Not ported** — the pump is trivial but meaningless without handlers;
`fn_004d85c0` stays `NULL`. The handler table IS the port plan for this
subsystem. Docs-only; host suite green (83/83 worldtick). With this,
the tick dispatcher has exactly ONE untouched callee left:
`FUN_00506720` (5519B), now known to be the SHIPS class tick.

### Next session — likely picks

1. **`FUN_00506720`** (5519B) — the SHIPS class per-tick step; the last
   untouched every-tick callee, receiver layout fully confirmed (quirk
   #72). Multi-session sized, but the highest-leverage single target
   left in the tick campaign.
2. **Timer-wheel handlers** — pick off small opcode handlers from
   pm92's table (`0x4db330`-`0x4ecf64` band); `FUN_004e4984`
   (ice/sailing season) is the one with three independent citations
   already.
3. The three standing deep-dive candidates — `FUN_006281f0` (6713B),
   `FUN_0051ba10` (927B), `FUN_004f7bb0` (2470B).
4. **Build the ships/convoys runtime data model** — best-documented
   candidate (byte-exact p3-lib layout + three shaped consumers now:
   quirks #72, #73's opcode handlers touch ships too, and the SHIPS
   tick next).
5. Unchanged backlog: singleton classes (`DAT_006cbb10`/`DAT_006e5558`/
   `DAT_006cc3e8`), `DAT_006df270` suspect row, speed-mode UI control,
   `GAME_WORLD+0x6c` producer, water-tint search, native-studio blind
   spot.

## 2026-07-02 (pm91) — M3: `FUN_00613da0` fully shaped — the every-tick ship-view interpolator; p3-lib's ships/convoy layout confirmed byte-exact; pm90's suspect cheat-sheet row resolved (quirk #72)

Also this session: condensed `STATUS.md`'s Current-front source
(`gen_port_ledger.py`'s `CURRENT_PHASE`/`CURRENT_BLOCKER`) from ~130
lines of piled-up pm78-pm90 session narrative back down to the
snapshot it was designed to be — the narrative lives here, not there.

The RE target was the smallest completely-untouched unconditional
every-tick callee: `FUN_00613da0` (701B, `__thiscall` on a
p3-lib-unknown singleton `0x6e6220`, byte-verified at the dispatcher
call site). At this size it got a **full shaping**, not the
surface-only pass the last three sessions' bigger targets needed.

**What it is:** the render-side half of the fixed-timestep split. Per
listed ship (intrusive u16-index linked list of view records), it
advances a stored i16 by `elapsed_ms * 0x20 / ms_per_tick` and eases it
toward `target * 0x20` — snap if more than one step away, 7/8-EWMA
converge within one. The target is a per-ship u16 (`ship+0x138`) or the
convoy's (`convoy+0x16`) when convoyed; the rate is exactly one
target-unit per tick-duration, i.e. **sub-tick interpolation of a
once-per-tick sim value** (motion phase vs facing left open). Two
noteworthy details: the divisor literally reuses the world-tick
accumulator's own constants (`STATIC_OPERATIONS+0x8d4` in mode 0, the
fixed `0xd2f`=3375 otherwise — so turbo mode does NOT speed up the
visual interpolation), and a status-driven side dispatch (statuses
0-0xd; 8/9 trigger a second whole-list flag pass; ≥0xe evicts the
record — consistent with p3-lib's scrollmap mod treating 0xf/0x12 as
map-visible states).

**The real payload is the identification cascade.** Five offsets match
`p3-lib`'s ships model byte-exact in one function: `SHIPS @ 0x6dd7a0`,
ships array `+0x4` stride `0x180` (`SHIP_SIZE`), convoys `+0x8` stride
`0x3c` (`CONVOY_SIZE`), counts `+0xf4/+0xf6`, `ship.status +0x134`,
`ship.convoy_id +0x8`, `convoy.status +0x12`. That: (1) **resolves the
`DAT_006dd7a4` "town detail buffer" row pm90 had just flagged suspect**
— it's the ships array, quirk #11 corrected in place; (2)
retro-identifies pm90's "per-merchant linked list with a ship-lifecycle
state field" as the merchant's ship list (`ship+0x4` =
`get_next_ship_index_of_merchant`); (3) names the receivers of BOTH
remaining untouched every-tick callees for free — `FUN_00506720`
(5519B) is the `SHIPS` class's own tick, `FUN_004d85c0` (1126B) is
`SCHEDULED_TASKS`/`MISSIONS`. One session after quirk #71's "inferred
labels are leads, not citations" lesson, the flagged row got its
independent re-derivation and flipped from suspect to confirmed.

**Not ported** — needs the missing ship/convoy data model (the standing
model gap grows a ship-view entry); `worldtick_hooks_t::fn_00613da0`
stays `NULL`. Deferred callees: `FUN_006135c0` (852B), `FUN_006132c0`
(764B), `FUN_00619330` (201B), `FUN_005708f0` (64B — its `this` is the
sub-object `*(this+0x60)`, another elided-`ecx` tail), `FUN_006141d0`
(1728B list rebuild), `FUN_00614080`. Docs-only session, host suite
untouched.

### Next session — likely picks

1. **`FUN_004d85c0`** (1126B) — the `SCHEDULED_TASKS`/`MISSIONS` tick,
   now the smallest untouched every-tick callee, with a p3-lib model
   (`scheduled_task.rs`, `mission.rs`) to cross-read against — the same
   setup that made this session cheap.
2. **`FUN_00506720`** (5519B) — the `SHIPS` tick; big, but now has a
   fully-confirmed receiver layout to lean on.
3. The three standing deep-dive candidates — `FUN_006281f0` (6713B),
   `FUN_0051ba10` (927B, ~23 callees), `FUN_004f7bb0` (2470B, ~17
   callees) — all real multi-session efforts.
4. **Build a runtime data model** — ships/convoys just became the
   best-documented candidate (byte-exact p3-lib layout + two tick
   consumers shaped); merchant/town/office still block the case-0 trio.
5. Unchanged low-priority backlog: singleton classes (`DAT_006cbb10` /
   `DAT_006e5558` / `DAT_006cc3e8`), the `DAT_006df270` still-suspect
   row, speed-mode UI control, `GAME_WORLD+0x6c` producer, water-tint
   search, native-studio blind spot.

## 2026-07-01 (pm90) — M3: `FUN_004f7bb0` surface-characterized — corrects a five-week-old survey mislabel three sessions had already silently contradicted (quirk #71)

Follow-on to pm89 (same day). `FUN_004f7bb0` (2470 bytes) is case 1 and
6's shared callee — the per-merchant counterpart to `FUN_0051ba10`'s
per-town walk (`this = merchants_array + bucket*0x650`, reconfirming the
merchant stride a *third* independent way: quirk #61's treasury clamp,
`FUN_0051ba10`'s own accessor, now this dispatch site). Same story as
the last two sessions: ~17-20 unanalyzed callees, dense floating-point
state, the tick subsystem's first SEH-wrapped function (SEH itself
isn't new to the project — `winmain-and-bootstrap.md` has it already) —
surface-characterized only, not fully shaped.

**The real find is a documentation correction, not new engine
behavior.** `engine-quirks.md` quirk #11's struct-stride cheat sheet —
seeded by the 2026-05-29 subsystem survey, unchanged since — has listed
`merchant / ship records | (via 0x530400) | 0x650` the whole time. This
tick campaign has independently, byte-level-confirmed `FUN_00530400`
*three separate times* (quirks #63, #64, and again inside pm89's own
`FUN_0051ba10` section) as something else entirely: the **offices**
accessor, stride `0x44c`, not `0x650`. The `0x650` merchant stride was
never wrong, just attributed to the wrong function — the real accessor
is `FUN_005303c0` (quirk #61). None of the three prior sessions that
touched `FUN_00530400` had a reason to cross-check the old cheat sheet;
it took a fourth, unrelated function calling a *neighbor* of the real
merchant accessor to notice the mismatch. Same "an inferred label is a
lead, not a citation" lesson quirk #67 drew about an external project's
naming — this time about the project's own five-week-old survey output.
Corrected in place, with two more rows in the same table (`DAT_006dd7a4`
"town detail buffer," `DAT_006df270` "ship entity array") flagged as
now-also-suspect but not re-derived blind.

**The directly-visible body** reads as a per-merchant weekly settlement
plus a daily "which town to focus on tomorrow" scorer: an EWMA-smoothed
per-town interest float (`merchant+0xbf`, decayed `*0.99`/activation),
fed by a wealth index and a same-office-category bonus, with a
`(day+merchant_index) % town_count` rotating tie-breaker. A per-merchant
linked list through `DAT_006dd7a4` (the now-suspect "town detail
buffer") carries a ship-lifecycle-shaped state field — read as "probably
ships," not confirmed. A day-of-month-`==1`-gated tail touches three
more unanalyzed functions, left as a lead for a bigger monthly decision
(negotiation/contract/relocation-shaped, not confirmed).

**Not ported**, no behavior change — `worldtick_hooks_t::fn_004f7bb0`
stays `NULL`, signature unchanged from pm78. Full suite still green,
83/83 `worldtick` checks (comment-only change, count unchanged).

### Next session — likely picks

1. **`FUN_006281f0`** (6713B), **`FUN_0051ba10`** (927B, ~23 callees),
   or **`FUN_004f7bb0`** (2470B, ~17 callees) — three standing
   dedicated-deep-dive candidates now; all real multi-session efforts.
2. **The two remaining untouched every-tick callees** —
   `FUN_004d85c0` (1126B), `FUN_00613da0` (701B), `FUN_00506720`
   (5519B) — every case-1/3/4/6/7 callee has now had at least a surface
   pass; these three (all unconditional, every-tick) are the last
   completely-untouched ones.
3. **Trace a singleton's class** — `DAT_006cbb10` (quirk #67),
   `DAT_006e5558` (quirk #68), or `DAT_006cc3e8` (quirk #69/#70,
   referenced from dozens of unrelated functions repo-wide).
4. **Re-derive the two newly-flagged cheat-sheet rows** —
   `DAT_006dd7a4` (ships? — this session's lead) and `DAT_006df270`
   (quirk #66's own lead) — both now flagged suspect in quirk #11 but
   neither independently confirmed.
5. **Build a runtime data model** — the standing five-model gap
   (merchant/town/office, the `0x6df270` array, whatever
   `DAT_006cbb10`/the countdown-list need, the `+0xb10` 15-slot array,
   `DAT_006ddbc0`'s category table) is unchanged this session — nothing
   here added a new blocked-on model, just deepened the existing ones.
6. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, `GAME_WORLD+0x6c`'s
   producer, the water-tint search, the native-studio blind-spot
   tooling fix, human 888 re-confirm.

## 2026-07-01 (pm89) — M3: `FUN_0051ba10` surface-characterized — a per-town harbor ice-season flag confirms a citation from an unrelated survey session (quirk #70)

Follow-on to pm88 (same day). `FUN_0051ba10` (927 bytes) is case 3 *and*
7's shared callee — unlike `FUN_006349f0`, the two cases' index ranges
(`day_bucket>>3` 0-31 and `(day_bucket+0xff)>>3` 32-63) together cover
every town each day, no towns-32+ gap here. But the function itself is a
different kind of target than the last three: ~23 unanalyzed callees
and dozens of touched `town` fields. Consistent with how `FUN_006281f0`
(quirk #66) got treated, this session stops at a surface pass rather
than tracing all 23 — `FUN_0051ba10` is now flagged as the strongest
remaining dedicated-deep-dive candidate alongside `FUN_006281f0`, not
claimed as "shaped."

**The one fully byte-confirmed finding is a nice one, though.** The
function opens by reading `GAME_WORLD`'s month byte (quirk #62) and
setting a per-*town* flag bit when it's November, December, or January
— else clearing it. `ROADMAP.md`'s subsystem map, written independently
months of narrative time earlier by an unrelated survey session, already
flagged a *different* function (`FUN_004e4984`) as gating "ice/sailing-
season logic against day-of-year ranges." Neither session was looking
for the other; the two sightings reinforce each other precisely because
neither cites the other. Baltic harbors freezing three months a year is
exactly the kind of mechanic a Hanseatic trading game would model.

**Everything else is characterized but not chased down**, deliberately:
a merchant-stock update gated on a day-of-week boundary (reusing the
already-confirmed `FUN_005303c0` merchant accessor); a 24-slot buffer
reset; an office walk through a **new** `+0x2ca` "next" field, distinct
from the already-confirmed `+0x2c8` merchant-scoped one (quirk #64) —
plausibly a second, town-scoped office chain, not confirmed; and a
closing gate — `GAME_WORLD+0x8a == 0 && DAT_006df31c == 0` — byte-
identical to `FUN_006349f0`'s own closing gate from the *previous*
session, now reinforced as a general "is the economic sim live" check
rather than something specific to event-scheduling. Three more
`GAME_WORLD` fixed-address aliases turned up too, all reinforcing
already-confirmed fields (`offices_count`/`merchant_count` packed into
one dword read) — no new offsets, just the quirk #65 pattern recurring
again.

**Not ported**, no source changes to the hook's behavior —
`worldtick_hooks_t::fn_0051ba10` stays `NULL`, its signature already
correct since pm78 (`uint16_t clockword_lo`, no change needed this
time). Full suite still green, 83/83 `worldtick` checks (comment-only
change, count unchanged from pm88).

### Next session — likely picks

1. **`FUN_006281f0`** (6713 bytes) or **`FUN_0051ba10`** (927 bytes,
   ~23 callees) — the two standing dedicated-deep-dive candidates;
   either is a real multi-session undertaking, not a quick follow-up.
2. **The remaining cheap every-tick callees** — `FUN_004f7bb0` (2470B,
   case 1/6), `FUN_004d85c0` (1126B), `FUN_00613da0` (701B),
   `FUN_00506720` (5519B) — all still untouched black boxes.
3. **Trace a singleton's class** — `DAT_006cbb10` (quirk #67, three call
   sites), `DAT_006e5558` (quirk #68, one call site), or `DAT_006cc3e8`
   (quirk #69/#70 — referenced from dozens of unrelated functions
   repo-wide; a broader survey might be the faster way in here).
4. **Build a runtime data model** — five independent missing models
   block shaped-but-inert callees (see quirk #69's session for the
   count; `FUN_0051ba10`'s partial characterization doesn't add a new
   one, it just deepens the existing town-model need).
5. **Place opcode `0x8e`**, and now also **`office+0x2ca`**'s identity
   (town-scoped office chain? unconfirmed) — two small, concrete,
   checkable leads for a future session with fresh `p3-lib` eyes.
6. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, `GAME_WORLD+0x6c`'s
   producer, the water-tint search, the native-studio blind-spot
   tooling fix, human 888 re-confirm.

## 2026-07-01 (pm88) — M3: `FUN_006349f0` shaped out — one confirmed call site proves a per-town mechanic structurally skips towns 32+ (quirk #69)

Follow-on to pm87 (same day), picking up its own "Next session" pick #2:
`FUN_006349f0`, case 7's second callee (597 bytes) — now the cheapest
remaining case-1/3/6/7 candidate. `r2 /r 0x6349f0` (search references,
no full-binary analysis needed) finds exactly **one** call site in the
whole binary — case 7 itself, `this = *0x6df270 + bucket8*0x1024`
(quirk #66's array), `bucket8` capped 0-31 by construction (case 7 has
no `case-6`-style second pass). One call site is the whole proof: **this
function can never run for a town indexed 32+**, even though
`GAME_WORLD+0x18`'s roster (quirk #63) supports up to 40 — a retail
dispatch gap, not a port simplification, and not something that needed
reading the callee's own body to establish.

**The callee itself turned out to be a tour of this session's (and this
campaign's) own back catalog.** It rereads `slot+0x8` the same way
`FUN_00633a90` (quirk #66) does — a second, independent confirmation of
that offset. It's the first call site this doc has found that *reads*
`GAME_WORLD+0x0`/`+0x2` (day-of-month/year) rather than *writing* them —
quirk #62's fields, closing that loop. It calls `FUN_00535740` (quirk
#59/#67's "blank Operation" helper) with a third distinct receiver — the
slot's own base this time, suggesting the slot's first 20 bytes are
themselves an embedded Operation record. It rereads `town+0x2d4` (quirk
#68, one function earlier this same session) for a single town instead
of a sum, to compute a countdown-decrement formula scaled by a
difficulty-shaped byte. And it elides a `this`-pointer reload on a call
to `FUN_00629c30` exactly the way quirk #63 first flagged — recurring
for at least the fourth time this campaign.

**The shape: a per-town "safe to schedule?" gate.** Once a per-slot
countdown depletes, the function scans other towns for one sharing this
town's category (a new, `p3-lib`-unknown table, `DAT_006ddbc0`, stride
`0x34`) that also looks busy or recently active; a match — or an
exhausted search budget — just arms a short retry and returns. A clean
scan builds and enqueues a genuine `Operation` (opcode `0x8e`/142, not
in `p3-lib`'s enum — its highest named opcode is `0x5b`) through the
already-identified `INSERT_INTO_PENDING_OPERATIONS` helper
(`FUN_0054aa70`, exact address match against `p3-lib`'s own constant)
bound to `STATIC_OPERATIONS`, with year-gated randomized args (`< 1350`
/ `< 1400` / else, using quirk #62's confirmed year field). Reads
overall as an anti-clustering scheduler for some per-town special
event — plausible but not confirmed identity, same discipline as
quirks #66/#68.

**Shaped, not wired.** `worldtick_hooks_t::fn_006349f0` gained a
`uint32_t bucket8` parameter (mirroring `fn_00633a90`/`fn_0052d7d0`
precedent); the case-7 call site and the host test's hook stub were
updated to match, plus one new value-assertion on the last-seen
`bucket8`. Full suite green, 83/83 `worldtick` checks (was 82), no
behavior change.

### Next session — likely picks

1. **`FUN_006281f0`** (6713 bytes, pm85's find) — still the biggest
   single target in the subsystem; budget it as multi-session.
2. **The remaining case-1/3/6/7 callees** — `FUN_0051ba10` (927B, shared
   by case 3/7, and now doubly interesting since it shares case 7 with
   this session's target), `FUN_004f7bb0` (2470B, shared by case 1/6),
   `FUN_004d85c0` (1126B), `FUN_00613da0` (701B), `FUN_00506720` (5519B).
3. **Trace a singleton's class** — `DAT_006cbb10` (quirk #67, three call
   sites), `DAT_006e5558` (quirk #68, one call site), or `DAT_006cc3e8`
   (quirk #69 — unlike the others, this one is referenced from *dozens*
   of unrelated functions repo-wide, so a broader survey rather than a
   single-call-site trace might be the faster way in).
4. **Build a runtime data model** — five independent missing models now
   block shaped-but-inert callees: merchant/town/office (quirks #61/#63/
   #64/#65/#68), the `0x6df270` per-town array + its embedded-Operation
   header (quirks #66/#69), whatever `DAT_006cbb10`/the countdown-list
   need (quirk #67), the 15-slot `+0xb10` array + its tick-expiring list
   (quirk #68), and `DAT_006ddbc0`'s per-town category table (quirk #69).
5. **Place opcode `0x8e`** — not in `p3-lib`'s `Operation` enum; if a
   future session identifies it, `FUN_006349f0`'s whole "reads overall
   as" paragraph gets a lot more concrete.
6. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, `GAME_WORLD+0x6c`'s
   producer, the water-tint search, the native-studio blind-spot
   tooling fix, human 888 re-confirm.

## 2026-07-01 (pm87) — M3: `FUN_0052d7d0` shaped out — its `GAME_WORLD` sub-array lands byte-exact against quirk #64's `SUBOBJ`, independently (quirk #68)

Follow-on to pm86 (same day), picking up its own "Next session" pick #2:
the cheapest remaining case-1/3/4/6/7 callee, `FUN_0052d7d0` (case 4,
376 bytes). Unlike every case-0 callee, its receiver isn't `GAME_WORLD`
itself — the dispatcher computes `this = GAME_WORLD + 0xb10 +
bucket8*0x2c` from a 3-instruction LEA chain (`bucket8` = the tick's
position within the current day, `>>3`, gated `<15`), a derivation
`worldtick.h`'s original pm78 scaffolding hadn't decoded (its hook entry
had no "retail this=" comment, unlike siblings like `fn_00633a90`).

**The headline find is structural, not behavioral.** `0xb10` is exactly
where quirk #64's `SUBOBJ` (`FUN_00535450`'s own `GAME_WORLD+0xe8`
sub-object, sized `0xa28` bytes in an *earlier, unrelated* session) ends:
`0xe8 + 0xa28 = 0xb10`. Two sub-object sizes, derived independently from
different call sites in different sessions, agree to the byte —
`GAME_WORLD` is packed tight with no padding between sub-objects, which
means a confirmed neighbor's end can predict where the next unexplored
one starts. `FUN_0052d7d0`'s own new region is 15 fixed 44-byte slots,
one serviced every 8 ticks for roughly the first half of each day.

**The function itself:** each slot sums a per-town field (`town+0x2d4`,
unconfirmed identity — no `p3-lib` hit) across every town, scales it by
a type-indexed divisor (`30.0`/`40.0`/`50.0`, decoded via
`struct.unpack`, selected by a byte at `slot+5`; other byte values skip
scaling), and shifts the result between two parallel (source, dest)
clamped-pair fields — then separately sweeps an intrusive circular
doubly-linked list on the same slot, evicting any node whose stamped
tick has passed `GAME_WORLD.tick` or whose quantity field reads zero,
freeing it (the already-confirmed CRT `free()` wrapper) and optionally
firing an engine-proper UI-notify callback (`FUN_005c7810`) gated on a
newly-seen fifth fixed-address singleton, `DAT_006e5558`. Reads overall
as a per-category world aggregate — a town-wide sum driving a bounded
counter, with a per-category list of tick-stamped records expiring once
a day — but the categories themselves aren't identified. The double-
precision int↔float roundtrip in the middle is entirely CRT tail
(`FUN_0063aae4`/`FUN_00639c28`, the latter already confirmed `__ftol` in
`findings/winmain-and-bootstrap.md`) wearing engine clothing — nothing
new to RE there.

**Bonus, doc hygiene:** desk-checking case 4's guard against
`GAME_WORLD.tick`'s ~125.7M new-game epoch (quirk #60) made it look like
dead code (`tick>>3` at that magnitude dwarfs the `<15` bound) until the
disassembly showed the dispatcher masks a *register copy* to `tick &
0xff` before the switch. `worldtick.h`'s own dispatch comment already
modeled this correctly (`day_bucket`/`bucket8`) — the port was never
wrong — but `game-world-tick.md`'s illustrative pseudocode hadn't shown
the mask. Fixed in place, same session.

**Shaped, not wired — but this time the hook signature changed.**
`worldtick_hooks_t::fn_0052d7d0` gained a `uint32_t bucket8` parameter
(mirroring `fn_00633a90`'s `entity_index` precedent) since the port now
knows what a real implementation would need to recompute `this`; the
call site (`src/worldtick.c` case 4) and the host test's hook stub
(`tests/test_worldtick.c`) were updated to match, plus one new
value-assertion on the last-seen `bucket8`. Full suite still green,
82/82 `worldtick` checks (was 81), no behavior change — the hook itself
stays `NULL`, blocked on the same missing town data model as the case-0
quartet.

### Next session — likely picks

1. **`FUN_006281f0`** (6713 bytes, pm85's find) — still the biggest
   single target in the subsystem; budget it as multi-session.
2. **Another every-tick or case-1/3/6/7 callee** — `FUN_006349f0` (597B,
   case-7-only) is the cheapest remaining; `FUN_0051ba10` (927B, shared
   by case 3/7), `FUN_004f7bb0` (2470B, shared by case 1/6),
   `FUN_004d85c0` (1126B), `FUN_00613da0` (701B), `FUN_00506720` (5519B)
   are bigger.
3. **Trace `DAT_006cbb10`'s class** (quirk #67) — three call sites known;
   or now also **`DAT_006e5558`'s class** (quirk #68, one call site) —
   either might resolve faster from a UI/dialog subsystem survey than
   more tick-dispatch archaeology.
4. **Build a runtime data model** — four independent missing models now
   block shaped-but-inert callees: merchant/town/office (quirks #61/#63/
   #64/#65, also blocks this session's `town+0x2d4` sum), the `0x6df270`
   per-town array (quirk #66), whatever `DAT_006cbb10`/the countdown-list
   need (quirk #67), and this session's 15-slot `+0xb10` array + its
   tick-expiring list (quirk #68).
5. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, `GAME_WORLD+0x6c`'s
   producer, the water-tint search, the native-studio blind-spot
   tooling fix, human 888 re-confirm.

## 2026-07-01 (pm86) — M3: `FUN_006127c0` shaped out — `p3-lib`'s own "calculate_game_time" label for it doesn't survive a byte-level read (quirk #67)

Follow-on to pm85 (same session), picking up its own "Next session" pick
#2: a cheaper every-tick callee, `FUN_006127c0` (354 bytes, already
partially named "Class11 tick" via `p3-lib`'s `HANDLE_CLASS11_TICK`).
Picked it specifically because it had a head start: `p3-lib` hooks the
*exact* call site this port's own dispatch trace already found
(`HOOK1_ADDRESS = 0x00531036`, landing precisely inside `FUN_00530e80`'s
body) — useful independent confirmation of the call site.

**But the callee's own label turned out not to hold up.** `p3-lib`
binds its trampoline's original-function pointer to a Rust variable
named `calculate_game_time_orig` — a name that reads like a confirmed
identity but is really just a placeholder (reasonable for a live-
hooking project whose goal isn't static RE). A byte-level r2 read
(register-precise through both internal loops) found nothing resembling
calendar or clock arithmetic anywhere in the function. It's two
unrelated mechanisms:

1. **A countdown-timer list**, gated on the tick dispatch's always-true
   argument: an outer array of records, each holding its own inner
   array of `[dword, byte countdown]` pairs. Every tick, entries with
   countdown `<= 1` get evicted (swap-remove with the last live entry);
   survivors get decremented. If an entire sweep leaves nothing alive
   anywhere, the whole outer array is freed. Generic expiry-list shape;
   what it times isn't identified.
2. **A UI/mode-readiness gate**, unconditional and structurally
   unrelated to the timer list: gated on a flag byte, it queries a
   **fourth new fixed-address singleton** this campaign has now run
   into, `DAT_006cbb10` (an unfamiliar vtable object — distinct from
   `GAME_WORLD`, `STATIC_OPERATIONS`, and pm85's `0x6df270` array), two
   different ways (two virtual calls plus a plain field read compared
   against another new global constant, `10`), then dispatches through
   a selector-indexed callback array on `this` itself or defers.
   Plausibly dialog/screen-transition logic, not simulation.

**Bonus, confirmed in passing:** the entry call, `FUN_00535740()` —
already cited quirk #59 as an "orthogonal" bracket call on
`FUN_00546620`, from a completely different call site — turns out to
construct a blank/invalid `Operation` record (20 bytes, opcode `-1` in
the first dword), cross-matched exactly against `p3-lib`'s independently
authored `Operation::to_raw()` layout. A nice confirmation of quirk
#59's "orthogonal, generic helper" read, now with a concrete shape. Its
receiver here is a **local stack variable**, not `this` — Ghidra's
decompile elides that substitution too, the same recurring pattern
quirks #63/#65/#66 already flagged.

**Not ported, no source changes.** `worldtick_hooks_t::fn_006127c0`
stays `NULL`. Full derivation: `findings/game-world-tick.md`
§"`FUN_006127c0`"; quirk #67 in `findings/engine-quirks.md`.

### Next session — likely picks

1. **`FUN_006281f0`** (6713 bytes, pm85's find) — still the biggest
   single target in the subsystem, budget it as multi-session.
2. **Another every-tick or case-1/3/4/6/7 callee** — `FUN_0052d7d0`
   (376B) and `FUN_006349f0` (597B) are the cheapest remaining;
   `FUN_0051ba10` (927B), `FUN_004f7bb0` (2470B), `FUN_004d85c0`
   (1126B), `FUN_00613da0` (701B), `FUN_00506720` (5519B) are bigger.
3. **Trace `DAT_006cbb10`'s class** — three call sites now known
   (vtable `0xc8`/`0x118`, field `+0x5a4`), enough to maybe identify it
   from a completely different angle (e.g. the UI/dialog subsystem
   survey) rather than more tick-dispatch archaeology.
4. **Build a runtime data model** — now three independent missing
   models block shaped-but-inert callees: merchant/town/office (quirks
   #61/#63/#64/#65), the `0x6df270` per-town array (quirk #66), and
   whatever `DAT_006cbb10`/the countdown-list turn out to need (quirk
   #67).
5. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, `GAME_WORLD+0x6c`'s
   producer, the water-tint search, the native-studio blind-spot
   tooling fix, human 888 re-confirm.

## 2026-07-01 (pm85) — M3: `FUN_00633a90` shaped out — first callee outside case-0; surfaces a ~6.7 KB deferred target + a second per-town array (quirk #66)

Follow-on to pm84 (same session), picking up its own "Next session" pick
#2: pivot off the now-fully-exhausted case-0 quartet to a different
dispatch slot. Picked `FUN_00633a90` (68 bytes — the cheapest candidate,
part of the "every tick, unconditionally" block rather than a day/week-
gated case).

**The function itself is small and fully shaped.** `FUN_00633a90` runs
once per town every tick (`this = *(u32*)0x6df270 + i*0x1024`) and is
just an optional-sub-object lifecycle wrapper: if a sub-object exists at
`this+0x8`, tick it (`FUN_006281f0`), ask a 33-byte predicate
(`FUN_00629c30`) whether to keep it, and if not — and a directly
rechecked countdown field also reads zero — reset it (a destructor-
shaped routine, `FUN_00627f70`) and free it. r2-confirmed bare `ret`
(zero stack args), no elided receiver this time.

**What it's managing turned out to be the interesting part.** The outer
per-town slot lives in a **second per-town array** this port hadn't
encountered before — base pointer at fixed global `0x6df270`, stride
`0x1024`, distinct from `GAME_WORLD+0x68`'s towns array (stride
`0x9f8`) and not referenced anywhere in `p3-lib`. Its optional
sub-object reads like a per-town trading-office/depot economic actor:
own town-index backref, fixed-capacity sub-arrays (40/22/18/15/6
entries, read off the reset routine's loop bounds), and calls into a
ship/order-dispatch factory plus a news/event-queue pair distinct from
`FUN_0054de90`'s own news mechanism.

**The actual per-tick economic work, `FUN_006281f0`, is deliberately
out of scope this session — 6713 bytes, ~12× the tick dispatcher itself
and by far the largest function this whole campaign (pm75 onward) has
looked at.** Fully RE'ing it is its own multi-session project; this
session stops at a surface characterization from field-usage evidence,
same discipline already applied to the other oversized every-tick
callees (`FUN_00506720` etc.).

**Not ported, no source changes** — `worldtick_hooks_t::fn_00633a90`
stays `NULL`. A second, independent missing data model now blocks this
callee specifically (the `0x6df270` array + its sub-object), separate
from the merchant/town/office model already blocking the case-0
quartet. Full derivation: `findings/game-world-tick.md`
§"`FUN_00633a90`"; quirk #66 in `findings/engine-quirks.md`.

### Next session — likely picks

1. **`FUN_006281f0`** (6713 bytes) — if the goal is finishing what this
   session started, this is the obvious next target, but budget it as a
   multi-session effort, not a quick follow-up like quirks #61-#66 were.
2. **Pick a different every-tick or case-1/3/4/6/7 callee instead** —
   cheaper options remain: `FUN_006127c0` (354 bytes, already partially
   named "Class11 tick" via p3-lib) or the case-1/3/4/6/7 callees
   (`FUN_0052d7d0` 376B, `FUN_0051ba10` 927B, `FUN_006349f0` 597B,
   `FUN_004f7bb0` 2470B).
3. **Build a runtime data model** — now genuinely two separate missing
   models: merchant/town/office (blocks quirks #61/#63/#64/#65) and the
   `0x6df270` per-town array (blocks quirk #66). Either would make a
   shaped-but-inert callee port-ready.
4. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, `GAME_WORLD+0x6c`'s
   producer, the water-tint search, the native-studio blind-spot tooling
   fix, human 888 re-confirm.

## 2026-07-01 (pm84) — M3: `FUN_00535630` shaped out — resolves pm83's "why 15" mystery + a new `GAME_WORLD+0x6c` inter-town matrix (quirk #65)

Follow-on to pm83 (same session), picking up its own "Next session" pick
#3: `FUN_00535630` (97 bytes), `FUN_00535450`'s own merchant-tracker
post-processing callee — the one pm83 left unread. Small function, but it
closed a real loose end and turned up a genuinely new `GAME_WORLD` field.

**Resolves the "why 15, not 0" mystery.** `FUN_00535630` clamps every
per-town "days without an office" byte to a ceiling of 15 — so
`FUN_00535450`'s "final pass" seeding a freshly-tracked merchant's buffer
with 15 (via `FUN_00639f20`, confirmed this session as the CRT `memset`)
just starts it pre-saturated at the ceiling this function would clamp it
to anyway. No separate "just initialized" case needed; the baseline was
never mysterious, just downstream of a function this port hadn't read
yet.

**Closed pm83's other loose end too:** the "second register argument"
feeding the call site, flagged "not analyzed." A byte-level r2 read
(needed again — Ghidra's decompile of the *caller* elides a `this`-reload
around the call, same pattern quirk #63 hit) showed it's a dead load:
`this` gets reloaded into `ecx` right before the call as routine codegen,
but `FUN_00535630` clobbers `ecx` as its very first instruction and never
reads it. The *actual* second read of that stack slot is right *after*
the call, restoring a register the callee's own active-branch had
repurposed. A red herring, not a hidden parameter.

**New field: `GAME_WORLD+0x6c`, a `town_count`×`town_count` byte matrix**
— read (bounds-checked) by a new small accessor, `FUN_00531b70`, and used
to propagate a proximity-based "coverage" value to nearby towns: any town
within a decayed-distance bucket of an actual office gets treated as less
stale than its own pure aging counter says. Unlike every other
`GAME_WORLD` offset the case-0 quartet touched this week (`+0x8`, `+0x10`,
`+0x18`, `+0x68`, `+0x74`, `+0x78`, `+0xa`, all exact `p3-lib` matches),
`+0x6c` has **no** `p3-lib` counterpart — checked directly, nothing sits
between its documented `+0x18` and `+0x68`. Working guess is an
inter-town distance/travel-cost table, from usage only — not confirmed,
and no producer/writer located this session (open question).

**Not ported, no source changes this session** — same boundary as
quirks #61/#63/#64 (no merchant/town/office runtime data model), and
`GAME_WORLD+0x6c` is deliberately not added to `gameworld_t` either
(nothing ported reads it, so modeling it now would be speculative). Full
derivation: `findings/game-world-tick.md` §"`FUN_00535630`"; quirk #65 in
`findings/engine-quirks.md`.

### Next session — likely picks

1. **Build a runtime merchant/town/office data model** — unchanged from
   pm83, still the shared blocker for three shaped-but-inert callees
   (`FUN_0054de90`, `FUN_005315c0`, `FUN_00535450`) plus now a fourth,
   smaller one (`FUN_00535630`) riding on the same missing model.
2. **Pivot off case-0** (fully exhausted, including its one-level-deep
   callee) to a different dispatch slot. Cheapest candidates by size:
   `FUN_00633a90` (68 bytes — the every-tick per-entity loop body,
   `*0x6df270 + i*0x1024`) or `FUN_006127c0` (354 bytes — already
   partially named "Class11 tick" via p3-lib's `HANDLE_CLASS11_TICK`).
3. **Find `GAME_WORLD+0x6c`'s producer** — nothing writes it in any path
   traced so far; world-load time is the obvious place to look next to
   the towns/offices array setup, but unconfirmed.
4. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, the water-tint search,
   the native-studio blind-spot tooling fix, human 888 re-confirm.

## 2026-07-01 (pm83) — M3: `FUN_00535450` shaped out — the case-0 quartet is now COMPLETE (quirk #64)

Follow-on to pm82 (same session), picking up its own "Next session" pick
#1: `FUN_00535450` (466 bytes, `this = GAME_WORLD+0xe8`), the fourth and
last untried once-per-day tick callee. With this one shaped, all four
case-0 callees (`FUN_005310d0` ported, `FUN_0054de90`/`FUN_005315c0`/
`FUN_00535450` shape-understood) now have a documented identity — a full
sweep of one entire tick-dispatch case.

**Two structures, self-consistently sized.** A 40-town × 16-day rolling
history (`SUBOBJ+0x0`..`+0x9FF`: per town, a raw `town+0x2c8` dword
sanitized and copied into a day-count-mod-16 ring slot) sits immediately
before an 8-slot merchant office-presence tracker (`SUBOBJ+0xa00`..
`+0xa27`). The history block's own size — 40 towns × `0x40` bytes = 
exactly `0xa00` — is a clean internal check that lines up with the next
structure's start, and "40" is now confirmed three independent ways
(the inline `TownId[40]` array from pm82, this block's implicit cap, and
a `0x28`-byte per-merchant buffer allocation below).

**The 8-slot tracker reads as a per-player merchant AI signal**: for each
of up to 8 concurrently-tracked *active* merchants, increment every
town's "days with no office here" counter, then zero it for any town
where the merchant still has one (walking the merchant's own office list
via fields `FUN_005315c0` already named last session). The cap of 8 lines
up with Patrician 3's known max player/competitor count — plausible, not
independently confirmed. Bonus: `FUN_00530400` (40 bytes), one of the two
callees this function makes, is `GAME_WORLD`'s **offices** accessor
(bounds-checked, `office_index*0x44c + GAME_WORLD+0x74`) — a second,
independent confirmation of quirk #63's `+0x74`/`+0x8` offices fields
from an unrelated call site.

**Not ported, no source changes this session.** Same blocker as
`FUN_0054de90`/`FUN_005315c0` (no merchant/town/office runtime data
model) — but unlike those two, nothing here resolves an existing
ambiguous port field, so there's no rename to make either; this was a
pure documentation session. Full derivation: `findings/game-world-tick.md`
§"`FUN_00535450`"; quirk #64 in `findings/engine-quirks.md`.

### Next session — likely picks

1. **Build a runtime merchant/town/office data model** — now the clearest
   priority: it's the shared blocker for *three* shaped-but-inert
   callees (`FUN_0054de90`, `FUN_005315c0`, `FUN_00535450`), not just one.
2. **Pivot off case-0** (now fully exhausted) to a different dispatch
   slot. Cheapest candidates by size: `FUN_00633a90` (68 bytes! — the
   every-tick per-entity loop body, `*0x6df270 + i*0x1024`) or
   `FUN_006127c0` (354 bytes — already partially named "Class11 tick" via
   p3-lib's `HANDLE_CLASS11_TICK`). The case-1/3/4/6/7 callees
   (`FUN_004f7bb0` 2470B, `FUN_0051ba10` 927B, `FUN_0052d7d0` 376B,
   `FUN_006349f0` 597B) and the other every-tick ones (`FUN_00506720`
   5519B, `FUN_004d85c0` 1126B, `FUN_00613da0` 701B) are all bigger.
3. **RE `FUN_00535630`** (97 bytes — the merchant-tracker's own
   post-processing step, takes the per-town buffer plus a second
   register arg) — small, would likely explain the "why 15, not 0"
   baseline mystery this session left open.
4. Unchanged low-priority backlog: which UI control sets speed_mode/
   one_day_mode, the new-game day-of-year source, the water-tint search,
   the native-studio blind-spot tooling fix, human 888 re-confirm.

## 2026-07-01 (pm82) — M3: `FUN_005315c0` shaped out — monthly per-town + daily/weekly per-office walk; resolves `entity_count`→`town_count` and confirms `+0x68`/`+0x74`/`+0x8`/`+0x18` against p3-lib (quirk #63)

Follow-on to pm81 (same session), picking up its own "Next session" pick #1:
`FUN_005315c0` (274 bytes), the last untried case-0 (once/day) tick callee,
flagged "worth a quick look before committing." It was more than a quick
look — Ghidra's decompile renders all four of its callees as zero-argument
calls (`FUN_0052a020(); FUN_00500820(); FUN_005006f0(); FUN_00529f90(arg,
1);`), silently eliding the `this`-pointer `mov ecx` each `__thiscall`
needs; a byte-level r2 read (`af`/`pdf @ 0x5315c0` on
`vendor/original/Patrician3.exe`) recovered all four receivers, and they
turned out to walk two `GAME_WORLD` arrays this port hadn't named before.

**Shape:** gated on day-of-month==1, call `FUN_0052a020(town)` once per
town (a monthly per-town step). Unconditionally every day, for each town,
walk a linked list of that town's offices (head at `town+0x784`, "next" at
`office+0x2ca`, terminated at the offices count) calling
`FUN_00500820(office)` daily and, on a new week, also
`FUN_005006f0(office)`; once per town on a new week, also
`FUN_00529f90(town, weighted_avg, 1)` where `weighted_avg` is a 3:2:1
recency-weighted average of three town fields scaled by a per-town byte
weight (plausibly population or price-trend smoothing — not independently
named, so a guess, not a confirmed identity).

**Every offset this touches matches `p3-lib` exactly** (`/opt/src/ref/
p3-lib`, vendored locally, already the source for quirks #57/#58/#61):
`GAME_WORLD+0x08` = offices_count, `+0x10` = towns_count, `+0x68` = towns
array (`TOWN_SIZE=0x9f8`), `+0x74` = offices array (`OFFICE_SIZE=0x44c`),
`town+0x784` = first_office_index, `office+0x2ca` =
next_office_in_town_index — all exact matches against `p3-lib`'s
independently-written `game_world.rs`/`town/mod.rs`/`office.rs`. Two bonus
resolutions: `GAME_WORLD+0x68` is *also* independently `findings/
save-load.md`'s already-documented `DAT_006de508` (`0x006DE4A0+0x68`,
same stride, a third independent source on the same field), and
`GAME_WORLD+0x18` — a previously-flagged open ambiguity — turns out to be
p3-lib's `get_raw_town_ids()`, a 40-entry **inline** array, not a pointer.

**This resolves the `entity_count`/`town_count` naming discrepancy**
flagged since the pm75-77 struct-layout work: `p3-api` types
`GAME_WORLD+0x10` as `u16` while this port's disassembly read uses the
full `u32`, but both now agree on *what* it counts — towns, not a generic
"entity". Renamed throughout the port (mechanical, no behavior change,
mirrors quirk #61's `count_a`→`merchant_count` precedent):
`gameworld_t.entity_count` → `.town_count`, plus new inert fields for the
newly-confirmed arrays — `.offices_count`, `.towns`, `.offices` — in
`src/worldtick.{c,h}` + `tests/test_worldtick.c`. Host suite: 81/81 green
(rename only, no new behavior); mingw32 build clean.

**Deliberately not ported.** The four callees (`FUN_0052a020` 123B,
`FUN_00500820` 152B, `FUN_005006f0` 174B, `FUN_00529f90` 133B) are still
black boxes beyond their receiver, and — same conclusion as `FUN_0054de90`'s
merchants — the port has no runtime town/office data model at all
(`src/town.c`/`townrec.c` are the unrelated *static* map-load records from
`findings/save-load.md`). `worldtick_hooks_t::fn_005315c0` stays a `NULL`
hook. Full derivation: `findings/game-world-tick.md` §"`FUN_005315c0`";
quirk #63 in `findings/engine-quirks.md`. Also fixed in passing: `ROADMAP.md`'s
M3 card still said "not yet wired into main.c's live loop" — stale since
pm79 — corrected alongside this session's own addition.

### Next session — likely picks

1. **RE `FUN_00535450`** (466 bytes, `GAME_WORLD+0xe8`'s sub-object
   callee, the fourth and last case-0 callee — `fn_00535450(tick)`) —
   bigger than `FUN_005315c0` but completes the case-0 quartet if shaped
   out.
2. Build a runtime economy data model (merchants/towns/offices) — the
   real unlock now for **both** `FUN_0054de90` and `FUN_005315c0` (unchanged
   scope from pm80, but now serves two shaped-but-inert functions instead
   of one).
3. Which UI control sets `STATIC_OPERATIONS+0x92c`/`+0x928` (speed mode /
   one-day jump) — unchanged from pm77.
4. Unchanged low-priority backlog: the new-game day-of-year source, the
   water-tint search, the native-studio blind-spot tooling fix, human 888
   re-confirm.

## 2026-07-01 (pm81) — M3: `FUN_005310d0` (tick→calendar) fully RE'd and ported — the in-game top-bar date is LIVE for the first time (quirk #62)

Follow-on to pm80 (same session), picking up its own "Next session" pick #2
("worth a quick look before committing" — `FUN_005310d0`/`FUN_005315c0`,
the other two case-0 daily/weekly callees, both small). `FUN_005310d0`
(142 bytes) turned out to be a complete, self-contained win: the exact
function that recomputes `GAME_WORLD`'s packed "clock" (`+0x0`) and
`clockword` (`+0x4`) fields from the raw `tick` (`+0x14`) — the thing the
epoch section's live decode (pm79) had only reverse-engineered empirically
by reading watch data, now confirmed as an actual formula with literal
immediates (`tick/93440` for year, `(tick>>8)%365` for day-of-year) plus
two flat data tables live-dumped via r2 (no `af`/`aa` needed): a 13-entry
cumulative-days-per-month table (`{0,31,59,...,365}` — confirms the
calendar has **no leap years**, every year is exactly 365 days) and a
12-entry month-abbreviation pointer table (`"Jan\0Feb\0...Dec\0"`).

**Ported as `gameworld_date_from_tick()`** (`src/worldtick.{c,h}`) — a
pure function, fresh-scanning the month table each call rather than
replicating retail's stateful up/down walk from a carried previous month
(behavior-identical for every input, simpler, no state to carry). Host-
tested against the new-game tick (exact `1345-6-12`) plus year/month-
boundary edges (day-of-year 0, 30, 31, 364) — 75/75 → **81/81**.

**This unlocked a real, visible fix, not just another verified struct
field.** `src/worldrender.c`'s top-bar date has been `static const char
TOPBAR_DATE[] = "12.Jul 1345"` since M2 — hardcoded because nothing ticked
yet and the live formula "becomes relevant only when sessions span a day
boundary" (`findings/ingame-ui-frame.md`, pre-pm79 that was permanently
true). With pm79's tick now running and this formula found, there's no
reason for it to stay static. `worldrender_draw()` now takes `tick` and
formats the date live via `topbar_fmt_date()` + a `TOPBAR_MONTH_ABBREV`
table (`src/worldrender.c`), replacing the hardcode entirely.

**Verified thoroughly, both logically and visually.** Reproduces the exact
same `"12.Jul 1345"` at the new-game tick — confirmed via a live capture +
crop-zoom pushed to the llm-feed, both through `--render-town` (the static
dev snapshot — now seeded via `gameworld_init_new_game()` too, so it still
shows the right date without ticking) and the live Start→INGAME path.
Caught a real regression risk before it shipped: `--render-town` doesn't
reach `enter_ingame_from_subscreen()`, so without the extra seed call it
would have shown the zero-init epoch ("1.Jan 0") instead of the historical
value — fixed by seeding `g_gameworld` in that boot path too (display only,
`ticking_enabled` stays off, so the dev snapshot stays exactly as frozen
as it's documented to be).

### Next session — likely picks

1. **RE `FUN_005315c0`** (274 bytes, the once-per-week case-0 sibling,
   `is_new_week` param) — cheap (similar size to `FUN_005310d0`), and the
   last untried case-0 callee.
2. Build a merchant-loading subsystem (pm80's pick #1, unchanged — the
   real unlock for `FUN_0054de90` and anything economy-adjacent).
3. Which UI control sets `STATIC_OPERATIONS+0x92c`/`+0x928` (speed mode /
   one-day jump) — unchanged from pm77.
4. Unchanged low-priority backlog: the new-game day-of-year source, the
   water-tint search, the native-studio blind-spot tooling fix, human 888
   re-confirm.

## 2026-07-01 (pm80) — M3: first per-tick callee shaped out — `FUN_0054de90` is a daily merchant walk, and it cross-confirms `GAME_WORLD+0xa`/`+0x78` as the merchant count/array (quirk #61)

Follow-on to pm79 (same session), picking its own "Next session" pick #1:
RE one of `FUN_00530e80`'s dozen-plus black-box per-tick callees, starting
with `FUN_0054de90` (cited by both the 2026-05-29 survey and pm75). Scoped
deliberately narrow — enough to give the function a semantic identity and
decide whether it's port-ready, not a full byte-level verification (that
would be a multi-session effort on the scale of pm75-77's tick-mechanism
mapping, for a function whose prerequisite data doesn't exist in the port
yet regardless).

**The finding paid for itself twice over.** Reading `FUN_0054de90` (733B)
plus three of its own cheap callees (a 41-byte generic `malloc` wrapper, a
13-byte 3-dword zeroing ctor, and a 24-byte array-index helper) was enough
to see its overall shape AND, as a bonus, resolve one of
`findings/game-world-tick.md`'s standing "full struct layout" open
questions: the index helper computes `i*0x650 + *(GAME_WORLD+0x78)` —
which is *exactly* `p3-lib`'s independently-written `get_merchant()`
(`base=self.get(0x78); base + index*MERCHANT_SIZE`, `MERCHANT_SIZE=0x650`).
Same offset, same stride, arrived at by a wholly different RE effort.
`GAME_WORLD+0xa` (this port's placeholder `count_a`) is the **merchant
count**; `+0x78` (`econ_records`) is the **merchants array**. Renamed
throughout `src/worldtick.{c,h}` + tests (`merchant_count`/`merchants`/
`GAMEWORLD_MERCHANT_STRIDE`) — mechanical, no behavior change, host suite
still 75/75 green and the mingw32 build still clean. Full derivation +
quirk #61: `docs/findings/game-world-tick.md` §"`FUN_0054de90`".

**`FUN_0054de90`'s own shape** (decompile-level, not byte-verified): once a
day, for every merchant not yet in a working list, allocate an 8976-byte
context record and link it in; then step every merchant currently in that
list. Separately, three independent day-type conditions (day-of-month==1,
day-of-month==1 *and* day-of-year==0 i.e. New Year's Day, and a
day-of-week-like `(tick>>8)%7==6`) each queue a small tagged record through
a shared insert helper — reads as month/year/weekly "news" notifications,
plausibly feeding the in-game logbook/letters system. The tick catch-up
loop's exit-time treasury clamp (each record's first dword capped at
999,999,999) is now most likely a per-merchant cash ceiling, though
`p3-lib` doesn't independently name that specific sub-field.

**Deliberately not ported.** Four mid-size callees (`FUN_0054d1d0` 441B,
`FUN_0054d390` 594B, `FUN_0054ce20` 421B, `FUN_0054ca20` 278B) remain black
boxes, and — the real blocker — the port has no merchant-loading subsystem
at all, so even a byte-perfect `FUN_0054de90` port would just be a no-op
loop over zero merchants today. Recorded as groundwork, not wired.

### Next session — likely picks

1. Build a merchant-loading subsystem (needed before `FUN_0054de90` or any
   economy-adjacent callee can do anything) — likely the next real M3
   unlock, and would also resolve whether `p3-api`'s offices/towns offsets
   (`+0x08`/`+0x10`/`+0x18`) hold up the same way merchants just did.
2. RE a *different* per-tick callee instead, if merchant-loading looks
   like a bigger side-quest than expected — `FUN_005310d0`/`FUN_005315c0`
   (the other two case-0 daily/weekly callees) are the cheapest untried
   leaves (no size info yet — worth a quick look before committing).
3. Which UI control sets `STATIC_OPERATIONS+0x92c`/`+0x928` (speed mode /
   one-day jump) — unchanged from pm77.
4. Unchanged low-priority backlog: the new-game day-of-year source, the
   water-tint search, the native-studio blind-spot tooling fix, human 888
   re-confirm.

## 2026-07-01 (pm79) — M3: the tick epoch is RESOLVED and `worldtick_step()` is wired live into `main.c`

Follow-on to pm78 (same thread), picking up its own "Next session" item #1
(the tick epoch question). Turned out to need no new capture at all — the
answer was sitting statically in code neither this thread nor the earlier
survey had read yet, and the live-watch data pm75/77 already collected was
enough to cross-check it three independent ways.

**The epoch isn't an engine constant — it's a settings-dialog default.**
`GAME_WORLD.tick`'s ~125.7M starting value comes from the Single-Game
"Game settings" sub-screen's **STARTJAHR** field. Its dialog-init function
(`FUN_00497130`, found by tracing the field's *save* path `FUN_00499be0` —
`WritePrivateProfileStringA(..., "STARTJAHR", ...)` — back to the matching
`GetPrivateProfileIntA` load) reads `GetPrivateProfileIntA("SPIELEINST...",
"STARTJAHR", 0x541, "P2.cfg")` — **0x541 = 1345**, the fallback used
whenever `P2.cfg` has no `STARTJAHR` key (any fresh/never-configured
install), clamped to `[1300,1400]` and rounded to a multiple of 5 (both
no-ops at 1345). Cross-checked three independent ways with zero
discrepancy: the hardcoded fallback (1345); `GAME_WORLD+0x0`'s packed
day|month|year "clock" field, which reads exactly `0x0541060c` = "12 July
1345" at the live-captured `INGAME` frame; and a wholly separate session's
independently-captured top-bar screenshot text, "12.Jul 1345"
(`findings/ingame-ui-frame.md` pm43). `tick=125725958` itself decomposes
exactly as `1345*93440 + 192*256 + 6` (year·TICKS_PER_YEAR +
day_of_year·TICKS_PER_DAY + a small same-day remainder). The day-of-year
default (12 July) isn't a settings-dialog field, so its exact source is
still unfound — low priority, one fixed number, already known empirically.
Full derivation: `docs/findings/game-world-tick.md` §"The new-game epoch,
RESOLVED"; `engine-quirks.md` #60.

**Wired live.** With both blockers from pm78's "Still open" resolved (the
epoch above, and — it turns out — no second question at all: `now_ms`
needed no independent checkpoint, since `main.c`'s `g_total_ms` already
ports the exact retail global `FUN_00546620` reads, `DAT_006dccf8`/quirk
#24), the wiring itself was small: `src/worldtick.h` gained
`GAMEWORLD_NEWGAME_TICK` (the confirmed constant, heavily commented with
the derivation above) and `gameworld_init_new_game()`. `main.c`'s
`enter_ingame_from_subscreen()` calls it + `static_operations_init()` +
sets `ticking_enabled=1` the moment the Start click's world-load succeeds
(retail: `STATIC_OPERATIONS+0x914` flips `0→1` exactly at the `INGAME`
frame, pm77); `main_loop_body()` calls `worldtick_step(&g_gameworld,
&g_static_ops, NULL, g_total_ms)` once per frame while `g_screen ==
SCREEN_INGAME`. Deliberately NOT wired into the `--render-town` dev flag's
path — that stays the static baked-snapshot replay it's documented as.

**Verified beyond the host suite.** Added a test pinning the exact seed
value and its decomposition (`test_init_new_game_seeds_epoch`,
`tests/test_worldtick.c`, now 75/75). Then went further: built the real
mingw32 `openmare.exe` and ran it standalone (headless, hidden window)
through the recorded `new_game.seg.jsonl` replay — Menu → Single Game →
Start → INGAME, exactly like the retail captures. The log shows the seed
firing at Start (`tick seeded to 125725958`), then `worldtick_step` firing
every few frames afterward: the very first catch-up call correctly clamped
to the mode-0 8-tick/call cap (real wall-clock time spent on the
world-load I/O had already exceeded 8×468ms by the time ticking checked
in), then a clean +1/tick roughly every 468ms of `total_ms` for the rest
of a 500-frame run, no drift, no crash. This is real behavior, not just
passing assertions — the temporary verification log line was removed
before committing; the one-time "seed" log stays (matches the existing
"Start →" log style).

**Not done, deliberately — same list as pm78, now one item shorter.**
`FUN_00530e80`'s dozen-plus per-tick callees (`worldtick_hooks_t`) are all
still `NULL` — the tick now *runs* live but doesn't yet touch anything a
player (or the render path) would notice, since nothing reads
`gameworld_t`/`static_operations_t` for rendering yet. That's the next
thing that makes M3 visible rather than just running.

### Next session — likely picks

1. **RE one per-tick callee** — same pick as pm78 #3, now more clearly the
   long pole: `FUN_00530e80`'s dozen-plus black-box callees are the only
   thing standing between "the tick runs" and "the tick does something
   visible." `FUN_0054de90` is still the best-cited starting point
   (independently flagged by the 2026-05-29 survey and pm75 both).
2. Which UI control sets `STATIC_OPERATIONS+0x92c` (speed mode) / `+0x928`
   (one-day jump) — unchanged from pm77's "Still open".
3. The new-game day-of-year default's source function (12 July / day 192)
   — low priority, one fixed number, not blocking anything.
4. Unchanged low-priority backlog from pm74/77: the water-tint search, the
   native-studio blind-spot tooling fix, human 888 re-confirm.

## 2026-07-01 (pm78) — M3: the tick core is PORTED — structs, accumulator, catch-up loop, all host-tested (`src/worldtick.{c,h}`)

Follow-on to pm75-77 (same thread, new session): those three sessions
fully mapped the tick mechanism end to end but stayed pure RE. This session
is the first to land `src/` for M3, per pm77's own "Next session" pick —
straight porting work, not new investigation, though re-reading both
functions at the byte level (needed to port them faithfully rather than
from prose) turned up two things worth recording.

**What landed.** `src/worldtick.{c,h}`: `gameworld_t` (the tick-relevant
`GAME_WORLD` fields: `tick`, `clockword`, `count_a`, `entity_count`,
`cooldown`, the treasury-clamp array) and `static_operations_t` (the
accumulator-relevant `STATIC_OPERATIONS` fields) as clean structs — not
byte-exact memory mirrors, matching `worldcam_t`/`world_t`'s precedent.
`worldtick_accumulate()` ports `FUN_00546620`'s elapsed_ms→ticks_due
conversion verbatim (remainder carry, per-mode 8/256/1 cap, the one-day
one-shot mode), seeded with pm77's exact 468/2 ms constants.
`worldtick_advance()` ports `FUN_00530e80`'s catch-up loop verbatim — the
8-way per-tick stagger switch, day/week boundary calls, five unconditional
every-tick calls, the per-entity loop, and the exit-time treasury clamp.
The dozen-plus per-tick callees are `worldtick_hooks_t`: NULL-able function
pointers named by `FUN_<va>` rather than a guessed semantic name, so the
*shape* of the dispatch (which tick fires which case, gated by which
field, in what order) is faithful today and each callee slots in
independently once RE'd — no redesign needed later. `worldtick_step()`
composes accumulate+advance into one per-frame call, deliberately calling
the catch-up loop directly instead of replicating retail's generic
Operation queue (pm77 already confirmed that round trip is synchronous
same-frame in retail, so this is behavior-preserving, not a shortcut) —
ROADMAP's port-plan step 4, now done.

**Two finds while reading at the byte level, folded into quirk #59 and a
doc correction:** (1) `findings/game-world-tick.md`'s prose had the
treasury clamp running "on loop exit (target reached OR aborted)" — a
fresh disasm read this session found that's wrong; the clamp block sits
*inside* the target-reached arm only, and an aborted catch-up skips it
entirely. Corrected in the finding and locked in with a host test
(`test_advance_gate_abort_skips_clamp`). (2) `FUN_00546620` isn't purely a
tick accumulator — it also self-enqueues an unrelated `0xC2` "AUTO"
heartbeat operation (its target field is literally the ASCII bytes "AUTO"
as a hex literal, `0x4f545541`), gated by its own deadline pair and a
queue-depth counter (`+0x56`) that turned out to *also* gate the real
`0xC4` tick enqueue — a retail Operation-queue capacity guard, meaningless
once the queue itself isn't ported, so deliberately not modeled. Full
story: quirk #59.

**Testing.** 19 new test functions / 72 checks (`tests/test_worldtick.c`),
mirroring `test_worldcam.c`'s pure hand-derived-expectations style — except
for the 256-tick full-dispatch case, where hand-counting an 8-way stagger
over 256 iterations is genuinely error-prone, so the expected counts were
cross-checked against an independent from-scratch Python transcription of
the raw decompile before being hard-coded into the C test (both agreed
exactly on the first pass: `004f7bb0`×64, `0051ba10`×64, `0052d7d0`×15,
entity loop×16384, one day-boundary at tick 256 with `is_new_week=false`).
Also caught and locked in a genuinely surprising cross-function
interaction: a "jump one day" request only completes if the live speed
mode already matches the mode the jump implicitly requires — if the player
somehow left fast-forward mid-request, the catch-up self-cancels on its
very first tick (`test_step_one_day_mode_cancelled`). Full host suite green
(all prior suites unaffected), plus a real mingw32 `make -C src` build
sanity-check (the file compiles into `openmare.exe` cleanly, though it
isn't called from anywhere yet).

**Not done, deliberately.** `worldtick_step()` isn't wired into `main.c`'s
live per-frame loop. Two open questions block that safely: `GAME_WORLD.
tick`'s absolute starting value (~125.7M, meaning still unresolved — see
the finding's "Still open") and where `now_ms` should come from relative
to `main.c`'s existing frame-pacing globals (`g_base_time_ms`/`g_total_ms`,
near `frame_limiter()` — almost certainly its own independent checkpoint,
since retail's `DAT_006dccf8` is a free-running clock unrelated to
`FUN_004bd180`'s render-pacing state, but not yet decided). Wiring live
before resolving the epoch would bake in a guess; better to land the pure,
tested logic now and wire it once that question has an answer.

### Next session — likely picks

1. **The tick epoch question** — where `GAME_WORLD.tick`'s ~125.7M
   starting value comes from (save-file field? derived from a campaign
   start date? persists across sessions?). Resolving this unblocks live
   `main.c` wiring of `worldtick_step()` — probably a `--watch` capture at
   a *fresh new game* start (not just mid-session, like pm75-77's captures)
   to see what the very first in-game value actually is, cross-checked
   against `p3-api`'s calendar math (`year = raw/93440`).
2. **Wire `worldtick_step()` into `main.c`** once the epoch is known — needs
   a live `gameworld_t`/`static_operations_t` pair (globals, likely next to
   `g_world`) and a `now_ms` source decision (see above).
3. **RE one per-tick callee** — `FUN_00530e80`'s dozen-plus black-box
   callees are the long pole for M3 actually doing anything visible.
   `FUN_0054de90` is still the best-cited starting point (independently
   flagged by both the 2026-05-29 survey and pm75).
4. Unchanged low-priority backlog from pm74/77: the water-tint search, the
   native-studio blind-spot tooling fix, human 888 re-confirm.

## 2026-07-01 (pm77) — M3: exact tick-pacing constants live-confirmed (468ms/2ms), plus a free arithmetic find unifying two previously-separate globals

Third and final follow-on this session (pm75 entry → pm76 conversion →
pm77 exact constants). After pm76 mapped the accumulator's *shape*
(`elapsed_ms / ms_per_tick`, clamped, remainder carried), the divisor
values themselves (`STATIC_OPERATIONS+0x8d4`/`+0x8d8`) were still unread —
cheap to close out with one more `--watch` capture reusing the exact same
harness pattern as pm75, so did it rather than leaving it for a future
session to re-derive the addresses from scratch.

**Result, `runs/m3-tick-watch3/watch.jsonl`** (45s headless turbo,
8 watched fields): mode-0 `ms_per_tick` is a flat **468 ms/tick**, constant
across the whole capture (menu through 45s in-game) — cross-checked two
ways at once (the raw static value AND, independently, dividing the
measured `GAME_WORLD.tick` delta by the accumulator-checkpoint ms delta:
`144612/309 = 468.03`, dead-on). Mode-1's divisor reads **25 ms/tick
pre-game, 2 ms/tick once `INGAME`** — reconfigured contextually, and once
in-game extremely fast (500 ticks/s theoretical, capped at a day/call) —
reads as a genuine "fast-forward" mode, not a modest speed bump. The
master ticking-enabled switch (`+0x914`) flipped `0→1` at the *exact* frame
`INGAME` was entered. The "operation in flight" flag (`+0x93c`) was never
once observed nonzero across 312 samples — the enqueue→dispatch round trip
is synchronous within a single frame, not cross-frame-queued.

**A free find, no tool call needed:** while writing up which globals the
capture touched, did the arithmetic on the two already-known fixed
addresses (`STATIC_OPERATIONS=0x6df2f0`, `DAT_006dfc1c` from pm75's
`FUN_00530e80` disassembly) and noticed `0x6df2f0 + 0x92c = 0x6dfc1c`
exactly. That's not a coincidence — `DAT_006dfc1c` (the "gate" pm75 called
a generic "session validity" token) **is** `STATIC_OPERATIONS+0x92c`, the
same speed-mode field pm76 found. Reframes `param_2` in
`FUN_00530e80`'s catch-up loop: it's not "abort if the session changed",
it's "abort if the speed mode changed" — the "jump one day" one-shot
(`gate=1`) and continuous accumulation (`gate=0`) each self-cancel if the
game leaves the speed mode that requested them. A nice example of a
correction that fell out of just re-reading already-collected facts
side by side, not new capture work.

**Docs updated once more** (`findings/game-world-tick.md`,
`engine-quirks.md` #58) — this also **corrects** a same-session
approximation: pm76's write-up estimated "~935 ms/tick" from raw
engine-frame deltas under `--turbo-step-ms 17`; that frame-counting
shortcut doesn't map cleanly to virtual ms 1:1 (plausibly related to quirk
#3's frame-counter dual-bump) and is wrong by ~2x — the checkpoint-delta
measurement above (468 ms, matching the static constant exactly) is the
number to trust, and the doc now says so explicitly rather than quietly
swapping the number. The "Still open" list in the findings doc is now down
to: which UI control selects each speed mode, `GAME_WORLD`'s full struct
layout, `GAME_WORLD+0x14`'s absolute epoch, and the dozen-plus per-tick
callee black boxes — none of which blocks starting the actual port.

This feels like the natural stopping point for the tick-entry investigation
thread specifically (three tight, cheap, high-signal follow-ons in one
session, each answering exactly what the previous one flagged as open) —
next real progress on M3 is `src/` work, not more RE, and that's a big
enough scope shift to be its own session's focus rather than tacked onto
this one.

### Next session — likely picks

1. **Start the M3 port** — `GAME_WORLD`/`STATIC_OPERATIONS` structs, the
   `FUN_00546620` accumulator (with the now-exact 468ms/2ms constants), and
   the `FUN_00530e80` catch-up loop. First session that can land `src/` for
   M3 instead of only `findings/`.
2. `FUN_00530e80`'s dozen-plus per-tick callees remain black boxes — pick
   one per session as M3 porting proceeds (start with `FUN_0054de90`, cited
   independently by both the 2026-05-29 survey and pm75).
3. pm74's still-standing picks are unchanged: the water-tint search
   (low priority), the native-studio blind-spot tooling fix (optional), and
   human 888 re-confirm.

## 2026-07-01 (pm76) — M3: the real-time→tick conversion is ALSO resolved — a fixed-timestep accumulator, chained straight off the main loop

Immediate follow-on to pm75 (same session, kept going per standing
instruction rather than stopping at a still-warm lead). pm75 left one
explicit "still open" item: who enqueues the `0xC4` tick-advance operation
and computes its target tick count from real elapsed time — the piece the
port actually needs to drive its own loop, not just replicate the dispatch
table.

**Found it one function away.** Grepped the whole decompile for literal
assignments of `0xc4` (not just comparisons) and got 4 hits; three landed in
`FUN_00546620` (`0x546620`, 590 bytes) — the function immediately preceding
`FUN_00546870` (pm75's "Operation" pump) in address order. Read it in full:
it's a **fixed-timestep accumulator**. `elapsed_ms = now_ms(DAT_006dccf8) −
checkpoint`; divides by a per-speed-mode `ms_per_tick` (three modes: two
runtime-configurable divisors at `+0x8d4`/`+0x8d8`, else a fixed 3375 ms);
clamps the result to a per-mode cap (8 / 256 / 1 ticks per call — the
catch-up limiter); **carries the remainder forward** into the next
checkpoint instead of discarding it (the drift-free part); if any ticks are
due, builds a 5-`u32` stack record and calls `FUN_0054aa70(&record)` —
which is exactly `p3-lib`'s `INSERT_INTO_PENDING_OPERATIONS_WRAPPER_ADDRESS`,
another exact cross-reference hit. A separate one-shot mode
(`STATIC_OPERATIONS+0x928==1`) skips the accumulator and jumps the clock
forward exactly one day (`+0x100` ticks) in a single enqueue — presumably a
UI "skip to next day" action, distinct from normal real-time play.

**`FUN_00546870`'s `this` turned out to be a second fixed-address singleton**
— confirmed via `r2 -q -c 'af @ 0x402390; pdr @ 0x402390'`: `FUN_00402390`
loads `ecx=0x006DF2F0` before calling it. `0x006DF2F0` is exactly `p3-lib`'s
`STATIC_OPERATIONS_ADDRESS` — a third independent-project cross-reference
hit in two sessions (after `GAME_WORLD` and `HANDLE_CLASS11_TICK`), which by
now is enough to trust `p3-lib`'s other VAs as strong leads rather than
re-deriving everything from scratch (see pm75's cross-reference note).

**And the main-loop connection fell out for free.** The same `FUN_00402390`
disassembly shows it **tail-jumps** (`jmp`, not `call`) directly into
`0x4b6e80` right after the two setup calls — and `0x4b6e80` is a function
`findings/menu-render-callgraph.md` *already* documents (from an unrelated
2026-05-29 menu-render call-graph audit) as a **direct child of
`main_loop_body`**. So the entire chain this session and pm75 mapped —
main loop → `FUN_00402390` → `FUN_00546870` (Operation pump) →
`FUN_00546620` (accumulator, enqueues `0xC4`) → `FUN_00530e80` (GAME_WORLD
catch-up loop, pm75) — sits on the ordinary once-per-frame path out of the
main loop, not some rare or conditional branch. No new capture needed to
confirm this; it's a direct, unambiguous read of two already-open
disassemblies.

**Updated the same docs pm75 touched**, since this is a direct continuation
rather than a new topic: `findings/game-world-tick.md` gets a new
"The real-time→tick conversion" section (and the "Still open" list shrinks
to genuinely smaller items — the exact `ms_per_tick` constants, which UI
control sets the speed mode, and one flag's clear-site); quirk #58 (new,
the fixed-timestep-accumulator behavior itself — the remainder-carry and
catch-up-cap are exactly the two details a naive port would get wrong);
`ROADMAP.md`'s M3 card and milestone-table row updated to say this is now a
**porting task**, not a research one; `STATUS.md` regenerated again. No
`src/` changes — still pure RE, same as pm75.

### Next session — likely picks

1. **Start the M3 port** — `GAME_WORLD`/`STATIC_OPERATIONS` structs, the
   `FUN_00546620` accumulator, and the `FUN_00530e80` catch-up loop can all
   be ported now with an approximate `ms_per_tick` placeholder (exact value
   still open); this is the first session that can produce `src/` for M3
   instead of only `findings/`.
2. Cheap follow-up before porting, if a session wants exact fidelity from
   the start: one more `--watch` capture on `STATIC_OPERATIONS+0x8d4`/
   `+0x8d8` (same recipe as pm75) to nail the real `ms_per_tick` constants
   instead of approximating from the turbo-mode cadence.
3. `FUN_00530e80`'s dozen-plus per-tick callees remain black boxes — pick
   one per session as M3 porting proceeds (start with `FUN_0054de90`, cited
   independently by both the 2026-05-29 survey and this session).
4. pm74's still-standing picks are unchanged: the water-tint search
   (low priority), the native-studio blind-spot tooling fix (optional), and
   human 888 re-confirm.

## 2026-07-01 (pm75) — M3: the game-world tick ENTRY is RESOLVED — GAME_WORLD is a fixed-address struct ticked by a plain thiscall through a generic "Operation" dispatcher, not a vtable call

Picked up pm74's #3 next-session pick: M3's live-sim entry, "still genuinely
unlocated" per `ROADMAP.md` and quirk #16 since the 2026-05-29 subsystem
survey ("likely needs Frida — the GAME_WORLD ctor isn't in the export").

**Found a vendored community reference first.** Before reaching for Frida,
checked whether the address `0x006DE4A0` (community-known as `GAME_WORLD`)
was documented anywhere in the sibling reference repos under `/opt/src/ref`.
It was: `/opt/src/ref/p3-lib` is an actively-maintained Rust mod-injection
framework for retail Patrician 3 (not part of this repo, vendored for
reference), with `p3-api/src/game_world.rs` defining `GAME_WORLD_ADDRESS =
0x006DE4A0`, `TICKS_PER_DAY = 256`, `TICKS_PER_YEAR = 93440`, and a
`get_game_time_raw()` reading a `u32` at `GAME_WORLD+0x14`. Its
`p3-agent/src/lib.rs` goes further — it live-patches a call instruction at
`0x00531036` (labeled "Class11 tick") to hook a per-tick callback in the
running game, with `p3-agent/src/ffi.rs` naming the hooked original
`HANDLE_CLASS11_TICK = 0x006127C0`. Decoding their relative-call arithmetic
by hand (`(0x531036+4) + 0x000E1786 = 0x006127C0`) reproduces their own
constant exactly — strong evidence their Patrician3.exe and ours are
byte-identical in this region, and a huge head start over cold Frida
exploration.

**Cross-checked against our own static decompile — clean match.**
`docs/decompiled/functions.csv` has a function starting at the *exact*
address `0x6127c0` (`FUN_006127c0`, 354 bytes) — no adjacent-address fuzz,
an exact hit. Its only call site anywhere in the binary sits inside
`FUN_00530e80` (`docs/decompiled/by-address/530e80.c`), which reads/writes
`*(uint*)(in_ECX+0x14)` — exactly `p3-lib`'s `get_game_time_raw` offset.
Disassembled both with r2 (`af @ ADDR; pdf @ ADDR`, per
`AGENT-WORKFLOW.md`'s "Ghidra hides thiscall args" guidance): `FUN_00530e80`
is a frame-rate-independent catch-up loop (`while (tick < target) { tick++;
dispatch-by-tick&7; ...; call 0x6127c0(1); }`) with `tick&0xff==0` gating a
once-per-256-ticks (**TICKS_PER_DAY**) branch and a nested
once-per-1792-ticks (**TICKS_PER_WEEK**, 7×256) check inside it. Its own
(and only) caller resolved via `axt @ 0x530e80`: VA `0x546a2f`, inside
`FUN_00546870` — a generic per-slot **"Operation" dispatcher** (2589 bytes,
called from 23 sites across the binary), where advancing the tick is just
**operation type `0xC4`** among several (`0xC1`-`0xC6`+). The disassembly
right before the call is unambiguous: `mov ecx, 0x6de4a0` — a **literal
immediate**, not a vtable load. This **disproves** the old quirk #16 /
`ROADMAP.md` theory that the tick fires through `vtable[0x14]` via
`FUN_004caad0 → FUN_004d2ed0` — those two turned out to be unrelated
generic container helpers with 100+ callers each, a dead lead from static
inference alone.

**Live-verified in retail, not just statically.** `tools/frida_capture.py`
already supports arbitrary-address polling watches (`--watch NAME=VA:type`)
with zero new code needed. Replayed `traces/new_game.seg.jsonl` into
`INGAME` (`--anchor-trace`, no `--capture-at-anchor` this time — that flag
makes the harness exit as soon as its trigger fires, which defeats a long
free-run; learned this the hard way on the first attempt, which exited at
frame 347) and watched `GAME_WORLD+0x14`/`+0x0`/`+0x4` for a 60-second
headless turbo run (`runs/m3-tick-watch2/`, ~23,500 engine frames). Result:
the tick counter climbs a clean, monotonic **+1 every ~55 engine frames**
starting the instant `INGAME` is entered — textbook live-sim-tick behavior,
no stalls, no skips. `GAME_WORLD+0x0`/`+0x4` (a slower "day count"/"day of
year" pair, the latter cross-checked against `FUN_004e4984`'s ice/sailing-
season gates) advanced by exactly +1 in lockstep, once, consistent with one
day boundary in the observed ~427-raw-tick window (427/256 ≈ 1.67 days).
Three-way corroboration (byte-level static + independent community project
+ fresh live capture) on the same mechanism, about as solid as this kind of
RE gets without shipping a port yet.

**Wrote it up properly**, since this unblocks the milestone everyone's been
waiting on M2 finish for:
[`findings/game-world-tick.md`](findings/game-world-tick.md) (new — full
dispatch table, disassembly, live-capture recipe, and an explicit "Still
open" section), quirk #57 in `engine-quirks.md` (+ a correction note left on
the superseded #16, preserving the session trail per this repo's usual
practice rather than silently rewriting it), `ROADMAP.md`'s M3 card
rewritten (old "Entry: unknown" struck through with the correction inline,
not deleted), the subsystem-map's stale `0x4e4984 (tick)` cell corrected
(it's a day-boundary *consumer*, not the dispatcher), `findings/INDEX.md`
gets a new "Simulation (M3)" section, and `STATUS.md`'s "Current front"
prose regenerated via `tools/gen_port_ledger.py` (edited the
`CURRENT_PHASE` constant, the sanctioned source — never hand-edit the
derived file itself).

**Explicitly NOT done this session** (scoped out, not forgotten — see the
findings doc's "Still open"): tracing who *enqueues* the `0xC4`
tick-advance operation and computes its target tick count from real elapsed
time (the actual real-time→tick conversion the port needs); the absolute
epoch/meaning of `GAME_WORLD+0x14`'s huge (~125.7M, not near-zero) starting
value; the dozen-plus per-tick side-function black boxes
(`FUN_005310d0`/`FUN_0054de90`/`FUN_00633a90`/etc — each its own future
session); reconciling a `+0x10` field-width discrepancy against `p3-lib`'s
struct layout. No `src/` changes this session — pure RE, matching the
"locate the entry" scope of the pick.

### Next session — likely picks

1. **The real-time→tick conversion** — the natural next hop and the actual
   piece the port needs: trace `FUN_00546870`'s callers/enqueue path for a
   `0xC4`-type operation record (or `p3-lib`'s
   `INSERT_INTO_PENDING_OPERATIONS_WRAPPER` @ `0x0054AA70`) to find what
   computes `param_1` (target tick) from elapsed real time. Once known, M3
   has an honest port plan for a first (even if approximate) ticking town.
2. The water-tint search (pm68b-74, still open, low priority per pm74) — see
   `findings/water-desaturation.md` §pm74.
3. (Optional, tooling) Fix the native-studio `sgl_blit_alpha` blind spot
   (pm74 #2) — not urgent, improves studio coverage only.
4. pm70/71 deferred picks still stand: human 888 re-confirm.
5. `p3-lib`'s other `p3-api` modules (`ships.rs`, `operation.rs`,
   `merchant.rs`, `facility.rs`, `town/*.rs`) are now a proven-reliable
   cross-reference source (this session validated it byte-for-byte) — worth
   raiding for VA leads whenever a future session touches those subsystems,
   the same way it shortcut this one from "needs Frida exploration" to
   "confirm a specific address" in minutes.

## 2026-07-01 (pm74) — M2/M3: sim-object render layer RE-AUDITED post-565-fix (healthy) + a false-alarm "toolbar regression" root-caused to a native-studio capture blind spot (tooling, not port) + water-tint: terrain offscreen is a reused slot, stale-palette leak ruled out

Picked up STATUS.md's flagged item: the sim-object render layer (pm58-66,
buildings/creatures/shadows) was "not re-verified" since the 565 fix (pm70)
landed after it, and pm73 independently found + flagged the same ROADMAP.md
subsection as stale and unaudited. Did the actual audit pm73 asked for,
instead of continuing the water-tint search (still unresolved, see pm73 —
picked this because it's bounded and STATUS.md called it out explicitly,
whereas the water lead had run out of cheap next steps).

**Method:** host suite first (837/837, `test_worldsim_obj` 154/154 — the code
is internally consistent with its pm64/65 ground truth). Then visual: rather
than re-capturing, confirmed the existing `ingame-pm70` native-studio still
postdates the pm70 565-fix commit AND no rendering-relevant `src/` file has
changed since — so it's valid current-state ground truth. Wrote a small
raw→PNG converter for the studio's `ref_NNNN.raw` frames (8-byte WxH header +
BGRA topdown, same layout `frame_io.py` already uses) since no existing tool
dumped a still from the native container; pushed frame 0 to the llm-feed.

**Result: genuinely good.** Buildings, creatures/NPCs (market stalls, walking
figures), tree/building/creature ground shadows, the city wall + gate, and the
terrain (still gray water, the tracked separate bug) all composite correctly
together at 888 color depth. This is real, not assumed — a full-frame visual
plus targeted crops confirmed it directly.

**A scare, then a root-cause, then a relief.** Zoomed the panel between the
minimap and the detail square — the **tool-button row was plain wood, no
icons**. Pixel-sampled the coin/hourglass slots and the detail-square shadow
band too: **also missing.** All four are `sgl_blit_alpha`-composited
(pm40/42/43) and all four were previously human-confirmed 1:1 — this read as
a real regression, plausibly the pm70 565 fix (back buffer 16-bit→32-bit)
breaking a hardcoded assumption in the CPU alpha compositor.

Per `verified-parity.md`'s standing rule, root-caused before touching any
render code. Instrumented `sgl_blit_alpha` (temporary, reverted after) and ran
it two ways: **standalone** (`openmare-launcher.exe … openmare-debug.exe
--render-town`, no capture proxy) — all 1200 sampled calls across 80 frames
get a valid `dst_surf` (clean 1280×1024 stride-5120 surface) and succeed.
**Under `port_capture.py`** (identical binary, proxy staged as
`ddraw_Dll.dll`) — **every call reads `dst_surf` as NULL** and bails
immediately.

**Mechanism:** `sgl_blit_alpha` finds SGL's internal globals via
`sgl_module_base() + RVA`; `sgl_module_base()` just returns `g_sgl_dll`, the
port's own `LoadLibraryA("ddraw_Dll.dll")` handle. Under the trace-studio
proxy, `ddraw_Dll.dll` on disk **is the ~140 KB proxy stub**, not the ~540 KB
real SGL renderer (staged separately as `ddraw_Dll_orig.dll`) — so
`sgl_module_base()` resolves to the *proxy's* base, and the RVA lands in the
small stub's own memory instead of the real DLL's live global. The proxy's
own capture code sidesteps this exact trap with a *separate* `g_orig_base` for
its own RVA reads; the port's `sgl_alpha.c` has no such split because it has
no reason to — outside this one capture harness, `ddraw_Dll.dll` is always
the real DLL. **Not a port defect — a capture-tooling blind spot,
scoped to exactly this one harness.**

Confirmed the scope is fully closed: the pm40-46 human confirmations used
direct live screenshots (`runs/toolbtn/port_toolbar*`), predating the native
studio entirely (first native capture 2026-06-13, pm40 confirmation
2026-06-04) — no proxy involved, so they were never affected and remain
valid. Retail is unaffected too (doesn't run `sgl_alpha.c`, it's OpenMare-only
glue). Reverted the diagnostic instrumentation cleanly (`git checkout --`,
confirmed clean rebuild) — **zero net `src/` change this session.**

Documented in full:
[`native-trace-studio-capture.md`](archive/native-trace-studio-capture.md)
§"sgl_blit_alpha is fully BLIND under port capture" (root cause + the
standalone-run verification recipe for next time), cross-referenced from
`ingame-ui-frame.md` at the toolbar row so a future session sees the warning
before re-diagnosing. `ROADMAP.md`'s M2 "Next" section is rewritten: pm73's
staleness warning is resolved (superseded text kept for the session trail),
and the "far larger — sim-object render layer, not started" framing (which
undersold pm58-66's actual shipped state) is corrected — the real remaining
"far larger" scope is the **live sim** driving these objects (M3), not the
render layer, which is done modulo the known viewport-only-capture gap.

### Also this session — water-tint search: one new fact, one more hypothesis killed (pm68b-74, still open)

With the audit above done, went back to the water-tint search with a
different angle than pm73's "widen the frame window" (already tried, came up
empty): **re-mined pm72's own `water_lock` capture** (never fully broken
down) instead of capturing fresh data first. A full tally by
`(ret, w, h, pitch)` surfaced **3 call sites that had never been examined**
out of 40 samples — 2 turned out to be the already-known minimap build, but
the third was inside the "already-understood" CPU-clear site itself: its 3
samples are NOT one shape, they're **2× a never-mentioned 516×558 (frame
337) + the 1 documented 996×982 (frame 338)**.

Extended the (already-proven-safe, passive-read-only) `water_lock` hook to
read the surface pointer itself — zero new `Interceptor.attach` calls, same
pattern pm73 used on the blit hook. Result: **all 3 locks are the literal
same heap object** — the terrain offscreen is a **reused resource slot**
(something 516×558 one frame earlier, resized/recleared to 996×982 for the
bake), not two unrelated mechanisms that happen to share a `ret`. Tested the
obvious follow-on — a stale per-surface palette pointer (`+0x1c`) surviving
the reuse from the slot's earlier life — with one more passive field read,
reran the identical deterministic recipe (clean 30s exit both times, no
crash): **`palPtr=0x0` at all 4 samples, both phases. Hypothesis killed
cleanly.** Full writeup: `findings/water-desaturation.md` §pm74.

Net: one genuinely new structural fact on the record (slot reuse — relevant
context for the eventual "replicate the bake in the port" work regardless of
the tint's cause), one more concrete hypothesis cleanly exonerated, core
mystery unchanged. The technique itself (tally existing captures for
uncharacterized call sites before capturing more) is worth reusing — it found
3 leads for zero new retail risk.

### Next session — likely picks

1. **The water-tint search (pm68b-74, still open)** — pm73's remaining
   hypothesis space stands (a pass past frame 420, or a mechanism no
   call-level instrumentation can see at all), now joined by one unresolved
   scrap from pm74: the 516×558 slot's timeline puts it right next to the
   first `wasser_neu.aim` tile blits (same frame, load-burst-adjacent) but
   the object's own resize to 996×982 happens a frame LATER — reasoned this
   makes the two coincidental, not causal, but never proved it (would need a
   `dest`/active-render-target field on `water_blit` to settle definitively).
   Low priority unless a future lead points back at it. See
   `findings/water-desaturation.md` §pm74.
2. **(Optional, tooling) Fix the native-studio blind spot properly** — mirror
   `DAT_0506e984` from the real DLL into the proxy's own image (the proxy
   already resolves `g_orig_base`; syncing this one live-changing global,
   e.g. every `SetRenderDest` or once per frame, would make the studio see
   `sgl_blit_alpha` composites). Not urgent — the port is confirmed correct
   without it, this only improves the studio's own coverage — but would
   remove a recurring false-alarm trap for future sessions.
3. **M3 live sim entry** — still genuinely unlocated (`ROADMAP.md` M3: "Entry
   unknown … tick seems to fire through vtable[0x14]"). This is the real
   "far larger" scope now that the render layer is confirmed solid — needed
   to turn the baked object snapshot into an actually-ticking town.
4. pm70/71 deferred picks still stand: human 888 re-confirm; a fresh native
   studio re-capture is NOT needed for the sim-object layer (this session
   confirmed `ingame-pm70` is still valid ground truth) but would be if any
   further `src/` render change lands.

## 2026-07-01 (pm73) — M3: water-bake blit `kase` PINNED (water = land = case 12) — per-tile/per-dispatch path now fully exonerated

Picked up pm72's #2 next-session pick: confirm which blit-dispatch `kase`
water's tile blits take inside the SGL DLL, to settle whether a different
(possibly blending) case explains the teal.

**First attempt failed safely-on-paper but crashed retail.** Extended
`blit_source_probe.py`'s technique (hook `ddraw_Dll.dll+0x14219`, the
non-stretch dispatch `jmp [eax*4+0x501449c]`, read `eax` live) into the retail
agent, filtered to water-bound blits. The identical hook is proven safe
against the **port** (`blit_source_probe.py`, pm69) — but **reliably crashed
retail** on both tries: installed eagerly at SGL-DLL-load (~frame 1, mid
`MAIN_MENU`, died within ~600 ms) and again installed lazily right before the
bake window (frame 330, died immediately on arming, zero events ever sent).
Confirmed via SHA1 that retail and the port load the byte-identical DLL file,
so the crash is specific to exercising this address under retail's fuller
render load, not a different binary. **Reverted both attempts cleanly** —
no broken instrumentation left in the tree — and documented the negative
result (`findings/engine-quirks.md` #55, `findings/water-desaturation.md`
§pm73) so a future session doesn't re-attempt a live hook there.

**Second attempt: static disassembly, zero retail risk, decisive.** Read the
dispatch's case-selection function (`FUN_05014050`, the function
`blit_source_probe.py` already names as the dispatch host) via `r2` instead of
hooking it live. It computes the case from exactly four inputs in priority
order: a global blend-mode byte (`+0x8d085`, must be 1), the bound surface's
`+0x34` flags (tested ONLY against masks `7`/`3`/`0x8000`/`1` — bits 4–14 and
≥16 are never read), `sgl_GetConstantColor()`'s return value (specifically
`==-1`), and whether the active-palette global (`+0x8d034`) is non-null
(`+11` in a shared epilogue). Land's confirmed case 12 = branch
`flags&7==7`, base 1, `+11`.

Extended the **already-proven-safe** EXE-side blit hook
(`installWaterBakeBlitTrace`, the `DrawBitmapRect`/`StretchBitmapRect`
thunks — not the DLL dispatch) to also read `bpp`/`flags`/`+0x37` off the
bound surface plus the global `blend` byte: passive memory reads, zero new
`Interceptor.attach` calls, zero new crash surface. Re-ran the unchanged pm72
capture recipe (full 30 s, clean exit) and measured water's tile blits:
`blend=1, flags=0x1000027, b37=1, bpp=1, ConstantColor=-1` (all 30 samples
consistent on `blend`/`color`). `flags` differs from land's `0x1030027` in
bits 16–17 — but those bits are **never read** by the dispatch function,
and both values satisfy `flags&7==7`. Every other input matches land's
exactly. **∴ water computes the identical case 12** — fully derived from
static analysis + two cheap additions to an already-safe hook, no live read
of `eax` at the dispatch site needed.

**∴ the entire per-tile/per-dispatch draw path is now exonerated.** Asset
load (pm72 #1), constant-color modulate (pm72 #2), CPU clear (pm72 #3),
dispatch case (this session), and the case-12 kernel body (pm72 #4, a pure
`dest[i]=palette[src[i]]` copy) are all checked and faithful. The teal cannot
come from anything that runs once-per-tile-blit. Full writeup:
`findings/water-desaturation.md` §pm73.

**Also found and ruled out one "global tint" candidate.** pm72's own
`water_lock` capture already contained an unanalyzed lead: 33/40 samples are
a previously-undocumented per-frame pass (`ret=0x5889e7`) that locks the
**whole 1280×1024 screen** every frame and calls `FUN_0059e8e0` — a real CPU
relief/slope-shading pass that rewrites the locked screen in place from a
terrain-height array, via a saturating clamp table (`DAT_006e52c7`, ctor
`FUN_0059d940`). Looked extremely promising at first (an in-place RGB
rewrite over the whole screen, gated, once per frame) but the table's own
initializer shows it's a **plain `clamp(x,0,255)`** applied with the **same**
delta to R, G, and B — channel-symmetric, so it can only change brightness,
never hue. Gray can't become teal through it. Ruled out; documented as
`findings/engine-quirks.md` #56 (real, reusable engine knowledge, just not
this bug) so it isn't re-chased.

**Did pick 1 too, same session — also came up empty.** Widened
`WATER_WIDE_FRAME_HI` to 420, filtered `water_wide` to `dest>0`, raised
`WATER_WIDE_CAP` to 40000 (the already-exonerated `draw_layer` alone hit even
that within frames 337-395 — pm71's "baked ONCE" model is incomplete, the
per-tile composite recurs well past town-load), then excluded
`ret=0x586693` specifically to finally get a clean signal: only 23 events in
the whole `[336,420]` span, all already-understood (the minimap build +
a shared main-view/minimap wraparound-tiling helper, `FUN_005866a0`/
`0x58680e` — cross-referenced its source to `iso\towns\0.aim` via the
load-name log, also raised to a 5000 cap to catch it). **No new tint
candidate turned up in frames 336-420.** Full blow-by-blow:
`findings/water-desaturation.md` §"pm73 continued".

### Next session — likely picks

1. **A mechanism invisible to draw/stretch/fill/lock instrumentation
   entirely** — every per-call draw mechanism in frames 336-420 is now
   either exonerated or already-understood-and-unrelated. The next
   candidate has to be something instrumentation keyed on draw *calls* can't
   see at all (a per-surface state read inside a rasterizer kernel, not a
   separate pass) — or push the frame window past 420, though that gets
   less plausible the further a "first-display finalize" would have to be
   delayed.
2. **A per-channel-ASYMMETRIC global pass**, if one exists — the ruled-out
   `0x5889e7` relief-shading pass is the template for "where this kind of
   thing lives" (a per-frame whole-screen `LockTexture(-4,...)`), but it was
   channel-symmetric; if a tint pass exists it must vary R vs G/B
   differently, which is a property worth checking directly in any new
   Lock-adjacent function found, before going deep on the math.
3. The pm70/pm71 deferred picks still stand: human 888 re-confirm; native
   studio re-capture. **Drop "tool-button alpha glyphs via `sgl_blit_alpha`"
   from this recurring list — it's stale.** Checked while looking for the
   next task (pm73): `findings/ingame-ui-frame.md` + actual `src/
   worldrender.c` code confirm the tool-button row, cursor, and detail
   lip/shadow were ported and user-confirmed back at **pm40 (2026-06-04)** —
   this bullet has been carried forward unverified since pm70 (2026-06-19/20)
   for ~4 sessions including this one's own first draft. `ROADMAP.md`'s M2
   card had the same staleness (now corrected, with a broader staleness
   warning — see its M2 "Next" section); only the **minimap bevel**'s
   alpha-mode upgrade is still genuinely open there, and it's intentionally
   left alone pending human re-confirm (it's already confirmed-1:1 via the
   old technique).

## 2026-06-20 (pm72) — M3: water-bake per-tile path EXONERATED (load/blit/clear all faithful) — new `--water-bake-trace` probe

Picked up pm71's #1 next-session item ("pin the bake tint"). Built a direct
Frida probe of retail's terrain bake (`--water-bake-trace`, new flag on
`tools/frida_capture.py` + `tools/frida/openmare-agent.js` — fully additive,
no proxy DLL, hooks the EXE-side SGL thunks directly so it sees the bake's
draws the native-studio proxy is blind to). Ran it against retail driven to
INGAME via the proven `new_game.seg.jsonl` replay + `rng 0xC0FFEE` seed.

**Four mechanisms checked, all exonerated:**

1. Retail's *loaded* `wasser_neu.aim` palette (read off the kernel's active-
   palette global at first bind, since the surface's own `+0x1c` is NULL
   until then) is **gray** — mean RGB (96.2, 97.1, 110.5), the same blue-gray
   shape as the port's already-confirmed (90.2, 95.8, 104.8). **Rules out
   hypothesis (b)** (a teal asset variant) outright.
2. The water tile blits (`draw_layer` @ `0x586693`, 361 sampled, 34×21 tiles)
   all carry `SetConstantColor(0xffffffff)` — opaque white, no tint. **Rules
   out a simple per-tile modulate** (the leading form of hypothesis (a)).
3. The bake's one CPU `Lock` on the 996×982 offscreen (frame 338) belongs to
   a 112-byte function (`fcn_005861c0`, disassembled via `r2`) that's a plain
   clear-to-opaque-black (`this->vtable[0x34]()` load → `Lock(this+0x34,
   mode 3)` → nested loop writes literal `0xff000000` everywhere → `Unlock`)
   — not a tint.
4. Re-disassembled pm69's palette-expand kernel (`0x508e12b`) end to end:
   `dest[i] = palette[src[i]]`, a pure copy with no second operand. Confirms
   it can't be tinting anything, for whichever case dispatches to it.

Bonus: the same wide probe caught a **108-instance near-transparent
(alpha≈6%) overlay** through the same `draw_layer` call site at coastal-edge-
shaped offsets — almost certainly the already-ported `klippen_flut` overlay
(pm68b), and per pm68b's own measurement irrelevant to *open*-water teal
(noted, not pursued).

**∴** the per-tile draw path is now fully exonerated. The teal must come from
something this capture didn't see: a pass outside the `[336,340]` frame
window, a *different* blit `kase` for water specifically (never confirmed
this session — land's case 12 is faithful, but water might not dispatch
there), or a global ambient/weather tint the rasterizer reads independent of
per-call `SetConstantColor`. Full writeup: `findings/water-desaturation.md`
§pm72.

### Next session — likely picks

1. **Widen the bake-window probe** past frame 340 (a first-display-only
   finalize pass would land right around/after the SUBSCREEN→INGAME
   transition, which this session's `[336,340]` window may have just missed
   the tail of) — `--water-bake-trace` is already built; only the
   `WATER_WIDE_FRAME_*` bounds need adjusting.
2. **Pin water's blit `kase`** — extend `blit_source_probe.py`'s dispatch-RVA
   technique (`0x14219`, already proven for the port) into the retail agent,
   filtered to `draw_layer`'s water-bound calls, to see whether it matches
   land's confirmed-faithful case 12 or a different (possibly blending) case.
3. The pm70/pm71 deferred picks still stand: human 888 re-confirm; native
   studio re-capture; tool-button alpha glyphs via `sgl_blit_alpha`.

## 2026-06-20 (pm71) — M3: water teal localized to retail's town-load terrain BAKE + retail INGAME native capture UNLOCKED

Chased the top in-game fidelity gap (coastal water gray vs retail's teal) with the
decisive experiment pm70 set up — a **retail INGAME native SGL capture** — and in
the process unlocked that capture path, which never worked past the menu before.

### Tooling unlock — native SGL capture of retail INGAME (`retail_capture.py` + proxy)

`tools/trace_studio_native/retail_capture.py` could only capture MAIN_MENU. Now it
drives retail to **INGAME@339** via the proven `traces/new_game.seg.jsonl` segtrace
(`--input-trace` → `input_segtrace`+`force_input`) with an `rng 0xC0FFEE` pin
(`--scene-seed`, default on a replay — the determinism the SUBSCREEN→INGAME confirm
click needs to land). The blocker was the **proxy's `sgl_InitScreen` override**:
forcing fullscreen→0 (or dims→1280×1024) HANGS retail's town-load world-build
(retail re-creates the D3D9 device at town-load; the forced windowed-cooperative
surface path never completes the build). Added a proxy **`fs_force=0`** cfg knob so
the proxy is a transparent passthrough — retail runs native **800×600×16
fullscreen=1**, agent `force_windowed` does the windowing (== the no-proxy control
`runs/ctrl-ingame`, INGAME in ~2 s). `retail-ingame` captured, 4 frames, fails=0.
Full recipe: [`findings/native-trace-studio-capture.md`](archive/native-trace-studio-capture.md)
§"Retail INGAME capture".

### Water — the teal is in retail's terrain BAKE, a step the port skips

The retail INGAME capture shows retail composites the **whole terrain ONCE into a
32-bit offscreen** (`resid 7`, 996×982, `bpp=4`) at town-load, then blits that
offscreen each frame. A **direct pixel read of `resid 7`** at the finding's water
location (700,360) = **R90 G127 B131 — teal** (matches retail's measured
(86,121,126); ~15 % of the offscreen is teal water). The port's `--render-town`
has **no bake** — it composites the **gray** palettized `.lgr` water atlas (rid 9,
loaded palette mean (90,96,105), confirmed gray again this session via the new
`read_palette.py`) LIVE every frame → gray water. **∴ the teal is introduced in
retail's town-load terrain bake.** Disambiguates pm70's candidates: not a 565
artefact, not a per-display-frame modulate.

**Honest open:** the water SOURCE is consumed *inside* the bake, which renders
through an **offscreen surface vtable the proxy doesn't hook** (it hooks only the
secondary), so the proxy snapshots `resid 7` already-baked and never sees the
bake's tile blits (0 draws-into-offscreen across presents 107..206). So
**(a) gray tiles + teal modulate** vs **(b) a teal water asset** is localized to the
bake but not yet pinned. Next read: a Frida hook on the bake's water-tile blit (the
offscreen vtable) or on the `.lgr` texture-load — see
[`findings/water-desaturation.md`](archive/water-desaturation.md) §pm71.

### Next session — likely picks

1. **Pin the bake tint** — Frida-hook retail's offscreen water-tile blit (read its
   `SetConstantColor`/blend + source palette) or the `.lgr` load, to settle (a) vs
   (b). Then the port water fix is exact (interim empirical transform ≈ +5R/+33G/+29B,
   additive — derived in the finding; defer baking it in until the op is pinned).
2. **Replicate retail's terrain bake** in the port render (offscreen composite) —
   the faithful path for water AND the general in-game terrain model; bigger item.
3. The deferred pm70 picks still stand (human 888 re-confirm; native studio
   re-capture; tool-button alpha glyphs via `sgl_blit_alpha`).

## 2026-06-20 (pm70) — M3: the port-wide 565 is FIXED — pass `sgl_InitScreen` fullscreen=1 (32-bit wrapper ddsurf)

The dominant remaining visible gap for ~30 sessions is **fixed at the source**,
port-side-verified. One line: windowed mode now passes **fullscreen=1** to
`sgl_InitScreen` (the value retail always passes), with the winhook still pinning
the D3D9 device to `Windowed=1`. Result (`sgl_GrabScreen`, identical code path to
retail): in-game **100 % → 1.0 %** 565-signature (retail 0.9 %); menu content
565 → **0.4 %**. No geometry change; the window stays a proper 1280×1024 caption
window. Land: `src/main.c` (`g_sgl_coop_fs`, default 1; `--sgl-coop-windowed`
reverts for A/B). Full RE: [`findings/render-565-quantization.md`](archive/render-565-quantization.md)
headline box.

### pm69's framing was wrong — the back_buffer OBJECT bpp was a red herring

pm69 said "the 565 is the 16-bit back_buffer object; make it 32-bit." But the
back_buffer **object** is `bpp=2 / fmt=7` in **both** retail and the port
(existing SGLFMT logs), so it can't be the differentiator. The decisive new
measurement: the **DirectDraw surface the GOG wrapper hands the SGL** at
`back_buffer+0x48`, read live in the port via `IDirectDrawSurface7::GetSurfaceDesc`
(new `M3 bb-probe` in `sgl_attach_window`):

```
fullscreen=0 (old): ddsurf RGBBitCount=16  Rmask=f800 Gmask=07e0 Bmask=001f  (565)  grab 100%
fullscreen=1 (fix): ddsurf RGBBitCount=32  Rmask=ff0000 Gmask=ff00 Bmask=ff  (888)  grab 1.0%
```

The 2D render (the 32-bit secondary) was already 888-faithful, and the
end-of-frame composite is **byte-identical** to retail's `FUN_004b8ff0`
(`SetRenderSource(-1)`/`SetRenderDest(-3)`/`Blt_RC(0)`/`SwapBuffer(2)`). So the
only truncation was `Blt_RC` (→`AIM_CONVERT_RAW`) packing the 888 secondary into
the 16-bit ddsurf. Retail's ddsurf is 32-bit because retail's fullscreen=1 takes
the SGL's exclusive-DDraw mode-set path (`FUN_050250e0` `SetDisplayMode`);
**`bbfmt-retail` proves retail at fullscreen=1 + force_windowed still grabs 888
windowed**, so window mode was never the lever. The port's fullscreen=0 took the
normal-cooperative path → the wrapper emulated a 16-bit 565 surface.

### How it was reached (the trail)

Decoded the composite chain in the SGL DLL (`FUN_05003c50`→`FUN_05004120`→
`AIM_CONVERT_RAW`, dest format from `FUN_05004090` = surface `+0x24/+0x25`) and
the present (`sgl_SwapBuffer`→screen `vtable[18]`); confirmed the EXE present
(`FUN_004b8ff0`) is identical to the port's. Measured 6 retail INGAME grabs (all
0.9 % 888) vs the port's (100 % 565) — same `sgl_GrabScreen` code, so the
difference had to be the surface. The `GetSurfaceDesc` probe pinned it to the
ddsurf depth; flipping the InitScreen fullscreen arg flipped it 16↔32.

### Verification (port-side; human visual deferred)

- in-game terrain grab (`--render-town`): **1.0 %** 565-sig (was 100 %).
- menu content (800×600 region): **0.4 %** (was 565); border is just black.
- ddsurf: 32-bit 1280×1024; window: 1280×1024 caption (`WS_POPUP=0`).
- host suite: 32/32 pass. A/B `--sgl-coop-windowed`: still 100 % (legacy 565).

### Next session — likely picks

1. **Human visual re-confirm** (deferred checkpoint): eyeball the 888 in-game +
   menu frames vs retail and re-confirm the `verified-parity.md` elements still
   hold at 888 — **pixel fidelity only**. The window is already confirmed: a
   visible run (no `--hide-window`) with fullscreen=1 gives a proper WS_CAPTION
   1280×1024 window (the winhook rewrites the SGL's WS_POPUP attempt), no
   borderless-desktop regression; and the native port capture (the studio oracle)
   still works (composite 888, fails=0).
2. **Water desaturation (pm68b)** — now the top real gap, **partially bisected**
   ([`findings/water-desaturation.md`](archive/water-desaturation.md)): the port's
   **SGL-decoded** water palette (rid 9) is unambiguously gray and it loads via the
   same SGL retail uses, so the leading hypothesis is **retail re-tints the water
   teal at runtime** (find + port that pass — candidates: runtime recolor like the
   minimap `FUN_0059ca00`, a per-blit constant-color/modulate on water tiles).
   Caveat: a raw-`.lgr` byte scan is threshold-unreliable, and *which* of the 10
   `wasser_neu_*.lgr` variants loads isn't pinned, so a **seasonal-variant select**
   (a teal `wasser_neu_<n>`, `P2.cfg WEATHER=3`) isn't excluded. Decisive next
   experiment: a retail INGAME native capture → read retail's loaded rid-9 palette
   (teal ⇒ variant/at-load tint; gray ⇒ per-blit tint at draw).
3. **Re-capture the native studio** ingame-panel/menu-idle so the user scrubs the
   888 frames; push a port-grab vs retail-grab INGAME A/B to the llm-feed.
4. Dynamic panel widgets: the tool-button row was alpha-blocked (pm39); `sgl_alpha.c`
   (`sgl_blit_alpha`) now exists — check whether it unblocks the glyph blits.

## 2026-06-19 (pm69) — M3: the port-wide 565 is RESOLVED — it's the 16-bit BACK_BUFFER, the 2D render is 888-faithful

Pure-RE session on the **port-wide 565 quantization** (the "dominant remaining
visible gap" for many sessions). **Result: it was never the render.** The SGL 2D
composite (the secondary the terrain blits land on) is a 32-bit, 888-faithful
surface; the 565 lives only in the **16-bit back_buffer** that `sgl_GrabScreen`
and the GOG-wrapper present read. Every prior "composite is 565" measurement was
reading that back_buffer. No code change yet (the fix is the back_buffer depth, a
next-session change). Headline box + trail:
[`findings/render-565-quantization.md`](archive/render-565-quantization.md).

### What the 565 is NOT (ruled out this session)

- **Not the blit kernel.** Decoded the whole `FUN_05014740`→`FUN_05014050`
  dispatch in the real SGL DLL; the ASSEG kernels are **static DLL code,
  identical in both binaries** (corrects pm40's "runtime-generated" model — they
  have real opcodes in the `ASSEG` PE section, not zeros), and the candidate
  copy/bilinear kernels (`0x50931ff` keyed-copy, `0x5097c4a` bilinear) **pack
  faithfully (888), no format conversion**. (Caveat: the exact terrain kernel
  isn't 100% pinned — see the finding's "OPEN puzzle"; a bpp=1-source-vs-32-bit-
  read contradiction needs a blit-time probe. The localization below is solid
  regardless.)
- **Not the loader flags.** The EXE's `FUN_0054f330` computes `flags=(key?7:3)`;
  the port replicates it exactly (`7`). Both pass the *same* flags, so both take
  the same kernel.
- **Not the palettes.** Read the port `ingame` native capture
  (`runs/trace-studio-native/ingame/`, RES_TEX carries the palette + pixels):
  **76 of 78** palettized terrain textures have an **888 palette** (rid 7, the
  1024² atlas = 0.0 % 565-sig); the 32-bit textures (minimap/detail) are 888 too.

### What it IS — the 16-bit back_buffer (live-measured)

A live probe (`tools/analyze/blit_source_probe.py`, hooking the SGL non-stretch
blit dispatch in the real port) nailed it:

- **Terrain blit decoded:** `.let` sprites are bpp=1 palettized, blend=1; they
  dispatch to **case 12** (the palettized variant = the +11 offset when
  `[0x508d034]` palette is non-null) → kernel **`0x508e12b`**, which reads 1-byte
  indices, looks up an **888 palette**, and writes `palette[index]` as a **32-bit
  dword**. No quantization — the 2D render is **888-faithful**.
- **The two surfaces:** the **active dest** (`DAT_0506e984`, the 2D render
  target) is **bpp=4 (32-bit), 1280×1024** — native capture's fully-rendered
  secondary is ~1.2 % 565 (888). The **back_buffer** (`*(DAT_05080b3c)+0x6c`,
  what `sgl_GrabScreen` + the present read) is **bpp=2 (16-bit), 1920×1080** —
  the 565. The "100 % 565" seen at the first blit is just the **black clear**
  (0 is 565-aligned), before terrain covers it.

So the 888 secondary is down-converted to a 16-bit back_buffer for grab/present
→ 565. The earlier "76 % composite" reading (a stale Jun-13 native capture) and
every "100 % composite" reading were the back_buffer / UpdateSurface source, not
the 2D render. The port MENU matched retail because the 32-bit path is format-
agnostic; the back_buffer downconvert hits everything equally in the grab.

### The fix (next session) + the separate water gap

- **Fix = the back_buffer depth.** Retail's grab is 888 ⇒ its back_buffer is
  32-bit. Make the port's screen back_buffer 32-bit. It's set at `sgl_InitScreen`
  / the display mode (the `dims[2]` bpp arg does NOT move it — already tested),
  so the knob is the display mode / `P2.cfg FARBTIEFE` / the GOG-wrapper
  present-params. The drawcall-faithful 2D render needs no change.
- **Water (pm68b) is SEPARATE and real:** `wasser_neu` loads a desaturated GRAY
  palette `(81,88,97)` in the 888 secondary vs retail's teal `(86,121,126)` —
  not a 565 artefact. Same DLL + same asset ⇒ retail must re-tint/​light it (or
  load a seasonal variant); find that pass.

### Reusable tooling (committed)

- `tools/analyze/capture_565_probe.py` — reads any native capture's textures +
  composite, reports 565-signature per resource (port-side oracle, no frida).
- `tools/analyze/blit_source_probe.py` — hooks the live port's SGL blit, dumps
  the case / source / palette / secondary+back_buffer bpp (no retail replay).

### Next session

- **Confirm + fix the back_buffer:** read retail's back_buffer bpp (expect 32),
  then make the port's 32-bit and verify the grab 565-signature drops (capture
  oracle + studio). NB the live-probe runs are timing-flaky — re-run for the
  `[DEST]` line.
- **Water tint:** trace the runtime water re-tint/seasonal-variant pass; compare
  the port's loaded `wasser_neu` palette to the raw asset + a retail capture.

## 2026-06-19 (pm68b) — M3: klippen_flut overlay added + the coastal-WATER desaturation gap found (wasser_neu G/B ~−30, beyond 565)

Acting on the user's "do klippen_flut next": added the one missing terrain
drawcall (the coastal cliff flood overlay) AND, verifying it, found the real
coastal-water gap is **not** klippen_flut.

### klippen_flut added (the one terrain drawcall the port omitted, pm68)

The distiller extracts the 134 `klippen_flut.bmp` blits from the terrain pass
(`0x586693`) into `SIMOBJ_TERRAIN_OVERLAY[]`, drawn by `worldsim_terrain_overlay_draw`
right after `draw_layer` (it overlays the cliff tiles), before the shadow pre-pass.
**Gotcha:** the `.bmp` is magenta-keyed (mean RGB ≈ magenta) but the leaf trace
records `key=0` (the SGL's live SetColorKey register), so the bake forces
`key=0xffff00ff` or the padding washes the coast magenta. It's faint (~6 % alpha)
— faithful but low visible weight.

### The real coastal gap: wasser_neu renders DESATURATED (a pm68 correction)

The visible coastal water is gray in the port, teal in retail. Ruled out:
**not animation** (both static across all 24 labels), **not klippen_flut** (open
water at (700,360) has only `wasser_neu`, no flut), **not plain 565**. At
(700,360): retail `(86,121,126)`, port `(80,92,96)` — R matches the 565 of retail
(80) but **G/B are ~30 BELOW even the 565 value** (565 of (86,121,126) = (80,120,120),
not (80,92,96)). So the port's `wasser_neu` blit loses ~24 % of G/B beyond
quantization. This **corrects pm68's blanket "terrain faithful"**: grass / dirt /
flowers / variations are faithful (Δ within 565), but **water is the exception** —
it renders desaturated. Likely the same blit/decode path as the dominant 565 gap
(the per-frame blit-worker `FUN_05014740` selection), surfaced sharply by water's
saturated teal. The next decisive 565 experiment (early-boot SGL blit-worker /
init diff) now has a crisp, measurable target: make port `wasser_neu` == retail.

### Tooling

`tools/distill_simobj_snapshot.py` (`TERRAIN_OVERLAY_SUBSTR`, `raw_tuple`
`key_override`); `src/worldsim_snapshot.c` `worldsim_terrain_overlay_draw` +
`draw_raw_entries` (shared with the shadow pre-pass); render hook in
`worldrender.c`. Studio `ingame-panel` recaptured (HEAD-current).

## 2026-06-19 (pm68) — M3: the terrain is PROVEN drawcall-faithful (live c308/c30c captured + diffed; frames verified) — the "darker gradient" is 565, not a missing layer

Following the user's drawcall-by-drawcall scrutiny, captured the **live layer-0
(c308) and layer-1 (c30c) grids** at INGAME@339 (extended `dumpScrollmapObjects`
to emit `c308_grid.bin`; the proven retail-replay path, rng 0xC0FFEE — INGAME@339
intact) and diffed them against the `.town` + the leaf trace. Result: **the port's
terrain is faithful.**

### The three proofs

1. **Live c308 (terrain) grid == the `.town` layer-0, exactly** — 28928/28928 cells
   identical (tile+sub+tall). The runtime does **not** edit terrain; `draw_layer`
   reads the same grid retail does. (The "live grid differs" hypothesis is false
   for layer-0.)
2. **The port's `.let` frames match retail's terrain src-rects** — 2561/2561
   `.let`-based terrain blits in the leaf trace have their exact `(sx,sy,w,h)` as a
   port `.let` sub-record. The only 134 misses are **all `klippen_flut.bmp`** — a
   runtime flood/water overlay on the coastal cliffs (NOT a `.town` tile; color
   `0x0fffffff` ≈ 6 % alpha; y≤562, off the user's wall crop).
3. **Per-tile pixel parity** — pure single-blit cells: base grass Δ(+2,0,−1),
   trampelpfad Δ(0,0,−1), blumen Δ(+0,−0,−5), variations Δ within ~−11 — all within
   the 565 floor.

So the **"flat ground / much darker gradient"** the user saw is **not** a missing
terrain layer — it's the global 565 quantization (exaggerated 4× in the diff
crops) plus the pm67 shadow mis-order (now fixed). Layer-1: veg is unchanged
(8 removed / 18 changed of 2242), the +581 added cells are the runtime buildings
(pm63, already replayed).

### The one real terrain drawcall gap + remaining items

- **`klippen_flut` flood overlay (134 blits)** — the single terrain element the
  port omits (runtime overlay on coastal cliffs, faint). Replayable from the leaf
  trace like the shadows, or via its runtime producer. Off the wall crop, low
  visual weight.
- The dominant remaining *visible* gap is unchanged: the **global 565
  quantization** (port renders every texel 5/6/5 vs retail 888).
- A few captured object/creature shadows (e.g. `Laubbaum02_Schatten`) don't
  co-register at specific cells — an occlusion edge case (the 26 runtime-modified
  veg cells / building overdraw), not a systematic terrain gap.

### Tooling

`dumpScrollmapObjects` now emits `c308_grid.bin` alongside `c30c_grid.bin`
(`tools/frida/openmare-agent.js` + the `c308_grid` handler in `frida_capture.py`).
Capture: `runs/m3-c308/` (the documented retail-replay command). The diff scripts
are ad-hoc (in this session's shell history); the durable facts are the three
proofs above.

## 2026-06-19 (pm67) — M3: shadow paint-ORDER fixed (structure/veg shadows pre-pass, no longer on top of the trees) + terrain confirmed drawcall-faithful

User review of the pm66 shadows flagged real gaps (drawcall-by-drawcall scrutiny):
the tree shadow painted **on top of** the tree, the ground looked flat vs retail's
darker gradient, and "darker patches / a noise layer" were missing. Investigated
each; one clean fix landed, the rest precisely characterized.

### Terrain is drawcall-faithful (the "flat ground" was NOT a terrain gap)

Per-tile-type pixel sampling (pure single-blit cells, port vs retail, studio
`ingame-panel` label 5): **base grass Δ(+2,+0,−1), trampelpfad Δ(0,0,−1), blumen
Δ(+0,−0,−5), variations Δ within ~−11** — i.e. the base terrain + flowers + dirt +
grass-variations all reproduce retail within the 565 floor. The `.town` layer-0
**does** carry the detail (blumen 1629 cells, variations 462, dirt 279, cliffs
2014) and the port loads all 923 `.let` descriptors and draws them. So `draw_layer`
is fundamentally correct — the "flat ground" perception was the shadow mis-ordering
below, not missing terrain.

### Fix: structure/veg shadows now render in a PRE-PASS (before the vegetation)

Retail draws the `0x551ffb` veg/structure shadows as a contiguous **early block**
(capture i=2703..3128) that precedes ALL trees (i=3134+) / buildings (i=3156+) —
they paint on the bare ground, then the trees/buildings cover them. The port drew
its `.town` trees (`draw_objects`) and the snapshot buildings AFTER the terrain,
so the snapshot's shadows landed **on top of** them (the "shadow over the tree"
bug). Fix: split `0x551ffb` into `SIMOBJ_SHADOW_PRE[]` and draw it between the
terrain pass and `draw_objects` (`worldsim_shadow_prepass_draw`, called from
`worldrender.c`); the creature shadows `0x5595d7` stay interleaved with their
creatures. Distiller-only + the new pre-pass fn — host suite 154/154, clean build.
Verified: the misplaced grass shadow-blob is gone; **frame floor gt8 565k→551k,
steady meanabs ~11.0→10.19**.

### Residual (characterized, needs a direction call) — the regenerate-vs-replay seam

A real gap remains: grass near walls is ~15-20 lum **brighter** in the port (retail
has a darker gradient), and some captured tree shadows (e.g. `Laubbaum02_Schatten`
@ dst 428,761: port lum 50 vs retail 31) don't appear — because the port
**regenerates** trees/terrain from the `.town` while the captured shadows align
with retail's **live** layout (runtime/RNG scatter + per-tile frame selection
diverge from the `.town`). The snapshot objects/shadows are captured; the
terrain/veg are regenerated; the two don't perfectly co-register. Closing this to
true drawcall-by-drawcall parity is a fork: **(A)** replay the whole terrain+veg+
object pass from the leaf trace (exact, but frozen town-0 INGAME@339), or **(B)**
capture the live layer-0/-1 grids (à la pm63's c30c) + fix frame selection so the
faithful `draw_layer` co-registers (general, more RE). Deferred to the user's call.

## 2026-06-19 (pm66) — M3: the in-game SHADOWS now render (tree / building / creature ground shadows) — a one-line distiller fix, the "soft-alpha defer" was a misdiagnosis

The object pass's **446 shadow blits** (tree-cast ground shadows, building/wall/
dock shadows, creature shadows) — deferred since pm62 as "soft-alpha, blocked on
the quirk #22 alpha wall" — now render in the port and **match retail**. The fix
is a **one-line logic change** in the distiller; the chased "CPU constant-alpha
compositor" turned out to be unnecessary (and is fully reverted — net-zero diff
to `src/`).

### What it actually was (the misdiagnosis, corrected)

pm62 bucketed the shadows (`0x551ffb` veg/structure `Schatten_*`/`*_Schatten`,
`0x5595d7` creature `_X_*_shd`) with the panel widgets as "soft-alpha → quirk #22
→ defer." **Wrong on two counts**, both nailed by a live texel dump
(`sgl_LockTexture` on each loaded shadow texture, read back via a temp port hook):

1. **The shadow textures are 8-bit PALETTIZED**, not 32-bit RGBA — the lock
   returns `stride ≈ width` (1 byte/pixel; the byte is a palette index: 0/1 hard
   masks for most, 24..215 anti-aliased for the conifers). The CPU compositor I
   first wrote (`sgl_blit_alpha_const`) assumes 32-bpp and **bails on them**, so
   it drew *nothing* — that, not "too light", was the real symptom.
2. **They are NOT the quirk #22 alpha wall.** Quirk #22 is the 32-bit-RGBA
   C2DAnimation path the EXE can't reach (cursor / toolbar glyphs). The shadows
   are **ordinary object-pass blits** retail draws with the *same*
   `SetConstantColor(0x64ffffff)` + `sgl_DrawBitmapRect` as the buildings — just
   a ~39 %-alpha constant color instead of opaque white. Same DLL + same call +
   same palettized texture ⇒ **same blend, bit-for-bit**. The port already makes
   that call for buildings (verified 1:1), so the shadows just needed to **stop
   being skipped**.

### The fix

`tools/distill_simobj_snapshot.py`: drop `0x551ffb`/`0x5595d7` from `SKIP_SITES`
so they bake as ordinary **raw blits** (kind 0) carrying their captured constant
color `0x64ffffff` + magenta key, world-anchored like the creatures (pm65), in
capture/painter order. Re-distill → `src/worldsim_snapshot_data.h` (846 entries:
280 cells + 566 raw, +446 shadows / +62 textures). Zero `src/` code change.

### Validation (objective)

Studio `ingame-panel`, label 5: **in-shadow port-vs-retail meanabs 17.7 → 11.2**
(now *below* the whole-frame 565 floor), **in-shadow luminance port 84.8 → 74.2
vs retail 75.7** (was 9 too light, now within 1.5). Headline frame floor
**gt8 587k → 565k, steady-state meanabs ~12.9 → ~11.0**. Visual A/B (tree-cast
ground shadow, dock/wall shadows): the dark blobs that were present in retail and
absent in the port now match; the residual diff is the global 565 grass noise
only. Host suite **154/154**, clean cross-build. **Awaiting user sign-off** in the
studio before adding to `findings/verified-parity.md`.

### Next session

- **Off-screen / remaining shadow tail** — only the viewport-visible shadows are
  captured (the snapshot is one INGAME frame); same off-screen gap as the
  buildings, irrelevant until the port pans.
- **Veg-shadow ↔ port-tree paint order (minor):** retail draws the `0x551ffb`
  block *before* the trees (early i=2703..3128); the port draws its `.town` trees
  (layer 1) then the snapshot, so a tree's ground shadow paints *after* its tree.
  Visually fine (shadows fall on open ground, offset from the trunk; meanabs went
  *down*), but a faithful pre-pass (draw the `0x551ffb` shadows before the layer-1
  veg) would remove the last cross-layer order skew. Low urgency.
- The two big fronts are unchanged from pm65: the **565 quantization** (dominant
  visible gap, needs the early-boot SGL blit-worker/​init RE) and **live sim**
  (the M3 tick, entry unknown).

## 2026-06-19 (pm65) — M3: the in-game object layer is now SCROLL-DRIVEN by one camera (world-anchored creatures; scroll origin nailed) — pixel-neutral

Picked up pm64's "next piece" (so buildings + creatures scroll as a unit) and
landed it **without a new capture** — the existing `--sim-obj-trace` leaf data
already carried the proof. One commit.

### What changed

The snapshot's **raw creature/decoration blits** (the last baked-absolute data —
NPCs, ships, fish, birds, the archer, Werft/Arsenal decorations, sea-sparkle
markers; 120 blits) are now **WORLD-anchored**: each stores `wx,wy = captured dst
+ the object-layer scroll origin`, and `src/worldsim_snapshot.c` renders `dst = wx
− SCROLL_PX`. Buildings were already grid-driven (pm64); now **both classes scroll
under one camera** (+1 col ⇒ −34 px, +1 row ⇒ −11 px for both). The depth-sort was
never the blocker — the snapshot is one capture-ordered list, so painter order is
preserved verbatim; the only baked-absolute remnant was the raw *coordinates*,
which this retires.

### The scroll origin `SCROLL_PX = (2023, 496)` = `scrollmap+0xc650/+0xc654`

Established **four independent ways** (full writeup: `findings/ingame-sim-objects.md`
§pm65): (1) a least-squares fit of the 64 creature leaves' own `plc_x/plc_y` →
`screen = plc − (2023,496)`, residual ~1e-10; (2) algebra from the building scroll
48/59 (`col·34+17`, `row·11−32`); (3) the live `dumpScrollmapGeom` `origin_x=2023`
exact — **gotcha:** its `origin_y=538 = 496 + VP_Y(42)`, so use 496 (the
dst-consistent value), not 538; (4) forward — `dst = plc − SCROLL_PX + frame_off`
reproduces **64/64** creature dst (the new host pin, non-tautological since `plc`
is captured separately from `dst`).

### Validation (objective, no eyes needed)

**Pixel-neutral, proven five ways:** by construction (same constants both sides);
120/120 raw entries reconstruct to the captured dst; world anchors all fit signed
short (241..4253 / 24..2388, no truncation); host suite **154/154**
(`test_worldsim_obj` now 280/280 building + **64/64 creature anchor**); clean
drop-in cross-build. So HEAD is bit-identical to the verified pm64 frame —
human-verified parity preserved — but the object layer is now scroll-coherent.

### Next session

- **The full faithful creature port** (retire the *frozen snapshot* itself): the
  raw creature positions are still the captured INGAME@339 state. Making them live
  needs the **`c310` creature grid** (dump it as a binary payload, like pm63 did
  for `c30c`) + the **composite-object model** (`FUN_00558560`/`FUN_005599d0`
  recursive walk over `obj+4` sub-tables) + the `.lcr` `anim` animation
  (`src/creature.c` already parses `.lcr`, host-tested 32/32). That's multi-session
  M3 — but no longer blocked on scroll-robustness.
- **Off-screen building tiles** (55/95 high-id) — still needs a multi-scroll
  capture; only relevant once the port actually pans.
- **Studio `ingame-panel`** is HEAD-current (recaptured this session, port runs
  clean) and pixel-identical (0-diff), so no new visual check is required.
- **Scroll-row 44↔48 reconcile — SHARPENED this session** (separate commit, static
  r2 of `FUN_0058eb30`): the engine's initial-scroll **Y half-span** is
  `ceil(2·(vp_h+half_h)/(tile_h+1))>>1` (=45), not `worldcam_place`'s `vy/2` (=23) —
  the iso grid doubles in Y (X has no doubling, X is exact). worldcam's 44 lands near
  the live 48 only because the small half-span and a too-small centre (`.town` trailer
  67 vs the engine's ≈93) near-cancel. **Next:** capture `DAT_006de508[*(scrollmap
  +0xc324)]+0x800` (the real centre — almost certainly game state, NOT the `.town`,
  so the framing likely can't be derived offline until the scenario/town-record
  populate is ported) + the load-time `vp_h`, then fix `worldcam_place`. Low urgency
  (town-0 hardcode 48 = retail; only blocks *other* towns). See `findings/save-load.md`
  "The Y half-span is the bug".

### Landscape note (what's tractable next, from this session's triage)

A studio triage of `ingame-panel` (24 labels) shows the in-game frame is ~1:1: the
steady-state divergence is a constant floor (meanabs ~12.4) dominated by the **global
565 quantization**, and the panel widgets are done (tool-button row / minimap bevel /
detail lip / coin / einwohner all ported via `sgl_blit_alpha`, the now-solved alpha
wall). Label 0 is a fade/transition frame (whole-frame ~98 meanabs), not a bug. So the
dominant remaining *visible* gap is the **565** — but `findings/render-565-quantization.md`
shows the obvious levers are exhausted and the decisive next experiment (compare the
per-frame blit-worker `FUN_05014740` dispatch / an SGL-init render-mode global, port vs
retail) needs **early-boot SGL DLL hooking** (texture loads + init fire before the
`--sgl-trace` hooks install) — a frida-infra build-out, not a quick win. The other big
front (live buildings/creatures) is blocked behind the **sim tick** (M3-hard, entry
unknown). Both are multi-session; pm65 + the reconcile finding are the clean wins.

## 2026-06-19 (pm64) — M3: building TILE-DESCRIPTOR MAP resolved (leaf↔cell, 280/280) + buildings now grid-driven (pixel-neutral, 0-diff confirmed)

Executed pm63's "Next session" plan and landed both halves: the **building
tile-descriptor map** (the durable RE) and a **grid-driven building render**
(faithful path), validated to the pixel. Two commits.

### 1 — the descriptor map (leaf↔cell correlation, no `+0x98` capture)

`tools/distill_building_tiles.py` recovers `tile_id → {aim, key, frames[sub]=
{src_x,src_y,w,h,flip}}` for the in-game C30C building tiles by inverse-
transforming each captured object-pass leaf blit's dst → its `c30c` cell (the
same iso transform `draw_objects` uses, scroll 48/59) and reading off the src
rect = the frame. **73 tiles / 207 frames, including the 40 captured high-id
walls/landmarks (924..1018) that aren't in `iso/let/`** (`8bit_rathaus`/`mauer2`/
`stadttor`/`werft`/`arsenal`/`gilde`/house classes/…). Baked →
`src/worldsim_objtiles_data.h`. The render transform is **pinned**: a building
cell blits at `dst = (sx [+w if flip], sy − h + 11)` — the **`+11` (HALF_H)
building anchor** vs the veg tiles (engine quirk #54). Self-validating: the
forward direction reproduces **every** captured blit's dst — **280/280, 0
mismatch**, **0 inconsistent (tile,sub) pairs**.

### 2 — buildings grid-driven (replacing the baked building blits)

`src/worldsim_snapshot.c` now replays an **ordered heterogeneous entry list**
(`tools/distill_simobj_snapshot.py`): building cells as grid refs `{tile,sub,idx}`
resolved through the descriptors + `src/worldsim_obj.h` (the pure, host-tested
transform), creatures/decorations as raw blits — in retail's exact painter order.
**Why ordered-not-split:** retail depth-interleaves buildings + creatures (34/97
creatures occluded by a later building; a y-sort flips 40 pairs), so a clean
split would float NPCs in front of walls — capture order is kept verbatim.

**Validation (objective, no eyes needed):** host test `test_worldsim_obj`
(153/153) pins `worldsim_obj_cell_dst` reproducing all 280 retail dst exactly;
and a studio A/B — rebuilt the OLD render code, captured, diffed vs the new
render: **0 px differ across all 24 frames** (the port is deterministic,
new1==new2==0). So the grid-driven render is **bit-identical** to the verified
pm62 snapshot — human-verified parity preserved — but now driven by the real
grid + real tile resolution + real transform. *(A scare during validation was a
stale session backup; the clean old-vs-new A/B settled it at 0.)*

### What's still gated / next session

- **A faithful snapshot *replacement* (drop the creature raw-blits) needs the
  COMBINED buildings+creatures depth-sort** — i.e. the **c310 creature grid**
  must be captured + ported (pm62 RE'd the creature system; the grid dump +
  descriptors are the remaining piece), so both classes depth-sort together the
  way the object pass does. That retires the last baked-absolute data and makes
  the whole object layer scroll-robust. **This is the top next pick.**
- **Off-screen building tiles** — only 40/95 high-id overlay tiles were captured
  (one INGAME frame sees only the viewport); the other 55 belong to off-screen
  cells (clipped anyway now). A multi-scroll capture (or the `+0x98` per-class
  sprite walk) completes the map for when the port scrolls.
- Studio `ingame-panel` is current (HEAD render); nothing visually changed (0-diff),
  so no new verification is required — but the city is now grid-driven if you want
  to confirm: http://127.0.0.1:8781/?session=ingame-panel

## 2026-06-19 (pm63) — M3 REDIRECT: buildings are `c30c` TILES via the object pass (NOT a `+0xc634` walker); source = `stadtplatz00.tow`

Picked up pm62's "Next session #1" (port the `+0xc634` object-walker `FUN_0059a320`)
and **overturned it**. The walker is real, but its premise is wrong: tracing the
building render bottom-up + a live grid capture shows the buildings are **`c30c`
(layer-1) TILES drawn by the *existing* object pass `FUN_00591440`** — the same
pass the port's `draw_objects` already runs for trees/bushes — **not** a separate
`+0xc634` list. This is a far simpler, cleaner path than pm62 envisioned. Full
writeup: `findings/ingame-sim-objects.md` §"⚠⚠ CORRECTION (pm63)".

### The three findings that redirect M3

1. **`+0xc634` holds only 2 objects, not the buildings.** `+0xc638` is a **u16
   count** (the walker reads `cmp word [esi+0xc638], bx`); the dword reads
   `0x00400002` = `{count 2, cap 64}`. pm62 read it as i32 (`4194306`) and assumed
   a big building array. RE'd the full container: `CArray<obj*>` @ `+0xc634`
   (append `FUN_0059a260` / remove `FUN_0059a2c0` / draw-walker `FUN_0059a320`,
   called from one site `0x588a36`; per-frame order = walker → `[0x6e2d50]` →
   object pass `FUN_00591440`).
2. **Buildings/docks/structures are `c30c` tiles.** Every building blit's
   backtrace bottoms out at **`FUN_00591440 @ 0x591596`** (the object pass's
   section-1 `c30c → +0x98[id] → vtable[0xc]` tile draw) — the *same* call-site as
   the trees/bushes the port renders. The `0x558645 ← 0x59a3e7` frames pm62 read
   as "the walker" are **identical FUZZY-backtrace noise across every leaf
   category** (terrain, veg, building, dock), i.e. stale-stack artifacts. Per-cell
   tile blits: `FUN_00552c90` (building, ret `0x552d54`) / `FUN_00551c80` (dock,
   ret `0x551ce2`) — both read an **8-byte** `{src_x,src_y,w,h}` frame record (the
   `.let` format the port's `blit_cell` already mirrors).
3. **The buildings are file-driven, from `stadtplatz00.tow`.** The `.town` file's
   layer-1 has 2242 veg tiles; the live `c30c` has 2815 (+573 building tiles the
   world-build adds). The **717 overlay cells coincide 1:1 with the non-zero cells
   of `iso/towns/stadtplatz00.tow`** (the town-square TYPE grid the port already
   parses, `src/tow.c`). So placement is deterministic file data — *but* the
   `.tow`-type → `c30c`-tile mapping is context-dependent (type 32 → 85 distinct
   tiles), i.e. the world-build producer is complex (the deferred pm60 piece).

### The revised port path + this session's tooling

The port already has `draw_objects` + `blit_cell` + the iso transform + **all 934
`iso/let/*.let` tiles (ids 1..923), including buildings** (`mauer1`=20/`mauer2`=192/
`kaimauer`=233/`kranlinks`=270/`arsenal`=865). The only gaps: the **717 building
`c30c` cells** (captured) and the **high-id tiles 924..1018** (95 of the 143
overlay tile ids — the walls/big buildings, loaded outside `iso/let/`, need a
`+0x98`-table capture). Built this session:
- **`--`-less live `c30c` dump** — extended the agent's `dumpScrollmapObjects` to
  emit the full `c30c` grid as a binary `c30c_grid` payload (+ fixed the `+0xc634`
  count to the true u16); `frida_capture.py` writes `c30c_grid.bin`. Captured
  town-0 at INGAME (`runs/m3-c30c/`, rng `0xC0FFEE`, matches the snapshot framing).
- **`tools/distill_c30c_overlay.py`** — diffs live `c30c` vs the `.town` file →
  the 717 building-overlay cells; reports which tile ids the port lacks; bakes
  `worldsim_overlay_data.h` (cells) when `--out` is given.

### Next session

1. **Tile-descriptor map via leaf↔cell correlation** — the 95 high-id tiles
   (924..1018) aren't in `iso/let/`; their sprite is a per-class sub-object via
   `tile_obj->vtable[0x74]` (main class → global table `0x6dfcc0` stride 60; wall
   class `0x677288` → singleton `0x6e48c0`), so a `+0x98` capture is non-trivial
   (pm63 tried it; `+0x98[id]` is the tile object, not the sprite). **Cleaner:**
   the leaf trace (`sim_obj_leaf.jsonl`) already has every building tile's
   `tex_name` + frame (src rect) + colorkey; inverse-transform each blit's dst →
   its `c30c` cell to build `tile_id → {aim, frames, key}`. No `+0x98` capture.
2. **Distill + port** — bake `worldsim_overlay_data.h` (the 717 cells) + the
   tile descriptors; load the captured tiles into `g_tiles[id]`, merge the
   overlay into `world.layer[1]`, and let the existing `draw_objects` render the
   buildings — **real grid + real tile resolution + real transform**, replacing
   the baked-blit building snapshot.
3. **Re-distill the leaf snapshot to creatures only** (`c310` leaves) to avoid
   double-draw; validate vs retail in the studio (`newgame-ingame`).

## 2026-06-19 (pm62) — M3 FIRST PIXELS: the in-game city renders + a major RE correction (`c310` is the CREATURES, not the buildings)

Followed pm61 straight into "first buildings on screen", and the very first live
trace of the **actual** object-render pass **overturned pm58–61's core
assumption**. Built a new capture (`--sim-obj-trace`), discovered the real
building renderer, baked a town-0 snapshot, and **the in-game city now renders in
the port — buildings, city wall, docks, warehouses, market, NPCs, ships — matching
retail** (studio `newgame-ingame` label 5). See `findings/ingame-sim-objects.md`
§"⚠ CORRECTION (pm62)".

### The correction — `c310`/`+0x3fc` is the CREATURE system, NOT the buildings

A live leaf-blit trace at INGAME@339 (town 0, 1280×1024) showed **every** `c310`/
`+0x3fc` leaf draw is a **creature**: NPCs (`arme_mann`/`reiche_frau`/`bettler`/
`kinder`), animals (`katze`/`hund`/`rehbock`/`hase`), birds (`spatz`/`möwe`), fish,
**ships** (`kogge`/`kraier` — the multi-cell class `0x6758f8`, *not* landmark
buildings), market stalls — all `images\creatures/*.aim` via the `.lcr` anim leaves.
So pm58–61 RE'd the **creature/NPC system correctly** but **mislabelled it
"buildings".** The actual buildings render through a **separate** `module_stadtkarte/`
tile system: object pass `FUN_00591440` → walker `FUN_0059a3xx` over a **second
object array at `scrollmap+0xc634`** (distinct from `c310`) → tile blits at
`0x552d54` (`8bit_rathaus`/`mauer`/`mittelstands`) / `0x551ce2` (`steg`/`kran`).
Full call-site census (3749 blits/frame) + render chains in the finding.

### New tooling — `--sim-obj-trace`

`tools/frida_capture.py --sim-obj-trace` (+ `installSimObjTrace` in the agent):
arms at INGAME, captures every object-pass leaf blit fully expanded — `tex_name` +
colorkey + src rect + dst rect + tint + call-site backtrace → `sim_obj_leaf.jsonl`.
Self-validating (the resolved `.lcr` frame record == the final blit rect). Also
extended `dumpScrollmapObjects` with the `+0xc634` building-grid probe.

### First pixels — captured-snapshot replay (the pm61 plan, realized)

`tools/distill_simobj_snapshot.py` filters the capture by call-site to the
categories the port lacks (buildings/docks/structures/NPCs/animals/ships — not the
terrain/trees/bushes it draws, nor the soft-alpha shadows) and bakes them (400
blits / 93 textures) → `src/worldsim_snapshot_data.h`. `src/worldsim_snapshot.c`
replays them through the port's own SGL blit pair (`ensure_tex` recipe + colorkeys),
after the terrain and under the chrome — the **same hardcoded-captured-sim-state
pattern** as the top-bar strings + minimap box. The verified terrain/trees/chrome
are untouched. Buildings land 1:1 (white in the studio diff); remaining gaps:
building shadows (soft-alpha, quirk #22), water animation (pre-existing), 565 floor.

### Next session

1. **The faithful `+0xc634` object-walker port** — finish the walker `FUN_0059a3xx`
   (the `+0xc638` bound read), the building-object → `module_stadtkarte` tile
   resolution, and the world→screen transform, so buildings render from the live
   grid (not a snapshot). Validate against this snapshot.
2. **Building shadows** + the soft-alpha `module_stadtkarte` sprites — the next
   piece off the alpha wall (quirk #22 / `sgl_blit_alpha`).
3. The literal placement producer (pm60 open item) stays deferred (full sim).

## 2026-06-19 (pm61) — M3 `.lcr` sprite format + the runtime `anim` object RESOLVED: the last RE blocker before the building render port is gone

Continued the pm60 M3 render-port thread. pm60 mapped the building draw chain to
the proven SGL blit pair but flagged **"the one remaining unknown = the `anim`
sprite objects"** (`vtable[0x4c]` → `+0x14` rot count, `+0x18` frame table,
`+0x34` texture) and left the **`.lcr` format** + **`type` → asset map** as the
next RE sub-increment. This session **resolved both** by disassembling the actual
`.lcr` parser and cross-validating it against 287 extracted assets and the leaf
blit — a clean, self-contained RE increment (still no pixels; the port is next).
See `findings/ingame-sim-objects.md` §"The `.lcr` format + the `anim` object".

### The parser (`FUN_00558770`) ↔ the blit (`FUN_00559470`) are one contract

The `.lcr` loader is the creature class's `vtable[+0x10]`, found via the scene
loader `FUN_00589360`'s **second** loop (the first loads `.let` tiles): it
iterates `iso\lcr\files.lst`, and per file does `type = .lcr@0x04` →
`obj = FUN_00557d10(type)` (the **same 37-case placement factory**) → register →
`obj->vtable[0x10](file)` to parse. `FUN_00558770` (magic `0x0600`) fills the
0x7c-byte creature `anim` at exactly the offsets the blit reads:

- `@0x14` (u32, blob `@0x14`) = **rotation count** — always pow2 `{1,8,16,32}`
  across all 287 (the blit masks `& (rotcount-1)`).
- `@0x18` = `malloc(rotcount*4)`, then per rotation `@0x18[r] =
  malloc(framecount*12)` — the **per-rotation 12-byte frame-record table**.
- each frame record `{src_x@0, src_y@2, w@4, h@6, off_x@8, off_y@0xa}` is built
  from an on-disk `{x1,y1,x2,y2}` rect (`w=x2-x1+1`, off relative to a per-rotation
  anchor) — **byte-identical** to what `FUN_00559470` indexes (`anim+0x18[rot] +
  subframe*12`, `rot=(plc[0xc]*rotcount+0x80)>>8 & (rotcount-1)`).
- `@0x34` = the **main** `.aim` texture (length-prefixed path at the file tail,
  e.g. `_X_markt_tp_8.aim`), `@0x38` = the **shadow** texture (`_X_markt_shd_…`),
  both via the path-keyed cache `FUN_00557bb0`→`FUN_00557c20` (the creature analog
  of the ported `.let` `ensure_tex`).

### The `type` → asset model

The `.lcr` **self-declares** its component class in `@0x04` (== `anim+0x08`), the
0..36 id the placement factory `FUN_00557d10` switches on. The 287 files load into
a load-order registry as concrete sprite templates; **`type 18` (111 files) +
`type 13` (100 files)** dominate — the common-subpart and multi-cell-landmark
classes from pm60. The body layout is a `.let` cousin (header → records →
length-prefixed `.aim`) but richer: an optional shadow track, an optional flag-
gated sub-animation per frame, and a trailing child-sprite list — all of which a
first port can parse-and-skip, rendering rotation-`rot` subframe-0 only.

### Same session — `parse_lcr` ported + host-tested (the RE realized in code)

Followed the crack straight into the first port increment: **`src/creature.c`
`lcr_parse`** (pure, host-testable; mirrors `FUN_00558770`) walks the `.lcr` body
into an `anim` mirror — rotation banks of the 12-byte frame records + the main
`.aim` path + colorkey. The host test **`tests/test_creature.c`** validates the
byte-walk *empirically*: a synthetic `.lcr` checks the `{x1,y1,x2,y2}→{src,wh,off}`
transform exactly, and the real markt/armbrust/baer fixtures prove the cursor
stays aligned through every optional shadow/flag block — the trailing main `.aim`
lands exactly (`_X_markt_tp_8.aim` etc.), which only happens if all preceding
blocks were consumed right. 32/32 checks, full suite green, ASan/UBSan clean.
Still **no pixels** (the parser is data-only); the `newgame-ingame` INGAME frame
is unchanged, so the native studio has nothing new to scrub yet.

### Next session (the port — first M3 pixels)

1. **`blit_anim` + the object pass** — wire `creature.c` into the SGL side
   (`src/worldrender.c`): a `blit_anim(anim, orient, sub, dst)` that `ensure_tex`-
   loads `anim->aim` (colorkey from `@0x08`) and blits the `lcr_frame` via the
   terrain `sgl_SetRenderSource → sgl_DrawBitmapRect` pair; then the object pass
   (`FUN_00591440` → composite walk `FUN_00558560`/`FUN_005599d0`) with the
   object→screen transform (leaf blit's `scrollmap` `vtable[0x6c]`/`[0x70]` +
   scroll origin `+0xc650`/`+0xc654`).
2. **The object data** — the port has no placement (unported sim), so drive the
   first buildings off a **captured town-0 object snapshot** (extend
   `dumpScrollmapObjects` to also dump each `+0x3fc` object's `type` + `plc`
   origin/orient/subframe) baked as a static table → **first buildings on
   screen**; capture + diff vs retail in the native studio (M3's first
   human-verification checkpoint).
3. *(Deferred)* the per-object template selection (`vtable[0x4c]`) for full
   fidelity, then idle animation (`anim+0x10` timing), then the literal placement
   producer (pm60 open item).

## 2026-06-13 (pm60) — M3 creation funnel + `+0x3fc` registrar RESOLVED: every object is `factory(type)` → first-free id → `+0x3fc[id]=obj`, with the full 16-class category map (108 buildings + 26 NPCs)

Continued the pm59 M3 thread. pm59 resolved the world-build *chain* (root =
`FUN_00498760`) but left two open: the placement **data source** (#1) and the
**`+0x3fc` id↔render-object registrar** (#2). This session **resolved #2 outright
and mapped the creation funnel + the full per-class category breakdown** behind
#1 — a clean, self-contained RE increment (no render port yet; still next). See
`findings/ingame-sim-objects.md` §"The creation funnel + the `+0x3fc` registrar".

### Byte-prep (r2) — the shared funnel

Disassembling the two group drivers (`FUN_00598280` group A, `FUN_00595ca0` group
B / 4594 B) showed **every** placement block funnels through ONE sequence:

```
obj = FUN_00557d10(type)        ; creature-class factory (37-case switch @0x5584b4
                                ;   → operator new + class ctor); `type` = class
id  = FUN_00568a70(table, 1)    ; allocate id = FIRST-FREE slot (scan from 1)
      FUN_00568b20(table,obj,id); (*(scrollmap+0x3fc))[id] = obj   ← REGISTRAR
obj->vtable[0x40](pos…)         ; add-to-map → descriptor/query/stamp/cell-write
```

### #2 — the `+0x3fc` registrar (RESOLVED)

The id table is a `CArray<object*>` container at `scrollmap+0x3f8`; **`+0x3fc` is
its data pointer** (`+0xc` = max id, `+0x14` = capacity). `FUN_00568a70` allocates
the **first-free** id (so ids come out in *build order*); `FUN_00568b20` grows the
array + writes `data[id]=obj`. (Refines pm58's loose "`+0x3fc[id]`" =
`(*(scrollmap+0x3fc))[id]`.)

### #1 — the data source: funnel + categories (RESOLVED), literal producer still open

Extended `--sim-write-trace` to also hook the factory (`type` + returned obj) and
the registrar (`obj` + `id`), correlated by object pointer / id with the pm59
stamp/place records (run `runs/m3-create-funnel/`, replay → INGAME@339):

```
factory 401   register 134   stamp 120   place 147   (one burst, frame 337)
```

- **`type` (0..36) is the COMPONENT class, not the building id.** Register-rate
  splits **roots** (get a `+0x3fc` id) from **sub-parts** (composite components,
  created but never registered): e.g. `type 18` = 112 factory → 1 root (a common
  sub-component); `type 13` = 83 factory → **3 landmark roots (ids 2,4,6) + 80
  sub-parts** (the multi-cell composites).
- **134 registered = 108 on-grid buildings + 26 off-grid creatures.** The 108
  that write a `c310` cell == the live dump's 108 distinct objects **exactly**.
  The 26 that register but never stamp are non-building creatures: **`type 15` =
  20 NPCs/population (ids 8–27)**, `type 30` = 4 markers (ids 1,3,5,7), 2
  singletons. The 12 building-root classes map to disjoint id bands and
  **reconcile pm59's placer bands** (`type 16`→38–57 = sibling-A, `17`→28–37 =
  sibling-B, `5`→59–68 = sibling-C, `6`→58 = sibling-D, `13`→2,4,6 = landmarks).
- **ids are assigned in build order** (first-free): landmarks+markers 1–7 → NPCs
  8–27 → sibling-class buildings 28–68 → the rand-scattered filler 69–132.
- **Placement is deterministic + procedural, mixed.** `0x639c03` is the MSVCRT
  `rand()` (LCG `x*0x343fd+0x269ec3`). Rand appears only for `types 0–4,8,9`
  (≈52 roots, the ids-69–132 "filler" houses, via group B's scatter blocks); the
  landmarks, the four sibling classes, and the 20 NPCs are placed without rand.
  This is why the harness pins `--rng-seed`. *(Rand link is FUZZY-adjacent,
  quirk #32 — a lead to confirm via the position math.)*

### Tooling

`installSimWriteTrace` (`--sim-write-trace`) now also hooks `FUN_00557d10`
(factory) + `FUN_00568b20` (registrar); additive, gated to the build burst,
read-only — the delicate IME/frame-drain replay path is untouched (re-verified
INGAME@339, exit 0). No visual/studio change (pure sim RE); the `newgame-ingame`
INGAME frame is unchanged until the render port lands.

### Render port chosen + scoped (same session, follow-on commits)

The user picked the **faithful render port** as the next M3 direction. Two
follow-on commits scoped it (doc-only, no pixels yet):

- **Draw chain mapped** (`findings/ingame-sim-objects.md` §"The leaf blit + sprite
  source"). The composite draw `FUN_00558560`/`FUN_005599d0`/`FUN_00559470`
  bottoms out in the **same `sgl_SetRenderSource → sgl_DrawBitmapRect` pair the
  terrain already uses** (`FUN_004bb9c0`→`0x6da8a8`, `FUN_004bb330`→`0x6daa28`).
  The sprite comes from the per-class `anim` object (`vtable[0x4c]`): texture
  `+0x34`, rotation count `+0x14`, frame table `+0x18`; orientation/subframe from
  `obj+8`. All *structure* now maps to already-ported primitives.
- **Sprite-asset survey** — buildings are `iso\lcr\*.lcr` (287 files), loaded by
  the **same `FUN_00589360`** as the ported `.let` tiles, and byte-compare shows
  `.lcr` is a **structural cousin of `.let`** (same magenta colorkey + header
  skeleton; magic `0x0600` vs `0x5200`, richer rotation/frame sub-records). The
  port can adapt the existing `.let` parser.

### Next session (clearly scoped)

1. **`.lcr` format + the `type`→asset map** — crack the `.lcr` rotation/frame
   sub-records (→ the runtime `anim` `+0x14`/`+0x18`/`+0x34`) by adapting the
   `.let` parser, and map each building `type` → its `.lcr` file (per-`type` ctor
   + `iso\lcr\files.lst`). Last RE piece before the port.
2. **Port the draw chain** → first buildings on screen (studio diff vs retail).
3. *(Deferred)* **Literal placement producer** — where the `+0xc5xx/+0xc6xx`
   roster fields are written at world-load / what seeds the `rand` filler. Needed
   for fully-offline placement, but the render can drive off the live/captured
   `c310`+`+0x3fc` first.

## 2026-06-13 (pm59) — M3 world-build creation chain RESOLVED: a live placement write-trace proves `FUN_00498760` (new-game orchestrator) builds the city, cross-validated vs the grid census

Continued the pm58 M3 thread: pm58 cracked the sim-object *render* architecture
+ live census but left **"what creates + adds the buildings"** as the next
trace. This session built that trace, ran it, and **resolved the full creation
chain** — a clean, self-contained RE increment (no render port yet; that's
next). See `findings/ingame-sim-objects.md` §"The world-build creation chain".

### The tool (new, reusable) — `--sim-write-trace`

Modeled on `--arc-file-trace` (the M2 loader-finder pattern). `installSimWriteTrace`
in `tools/frida/openmare-agent.js` hooks the two placement primitives and emits,
per call, the args + the EXE-side FUZZY backtrace (Ghidra VAs) →
`sim_write_trace.jsonl`, then a de-duped creator-chain summary on the first
INGAME edge. Wired end-to-end through `frida_capture.py` (`--sim-write-trace`).
Recording is gated to the world-build (stops at INGAME). Read-only.

### Byte-level prep (r2, before hooking)

Verified both primitives' conventions directly (the SGL-ctor lesson — don't
trust Ghidra's arg count):
- **`FUN_005934e0`** = `__thiscall`, `ret 0x10`: `ecx` = scrollmap (`DAT_006e51ac`),
  4 stack pointer args. Writes `c310[grid_w·row+col] = {u16 id, u8 sub}`.
- **`FUN_00559810`** = `__cdecl`: arg0 = a **footprint-template** object
  (NOT the scrollmap — pm58's `(scrollmap,obj)` signature corrected), arg1 = a
  placement descriptor; loads the scrollmap from the global before stamping.

### What the trace proved (run `runs/m3-write-trace/`, replay → INGAME@339)

- **All 267 placement calls fire in ONE burst at engine frame 337** (120
  per-object stamps + 147 per-cell writes) — the world-load burst, producing the
  exact grid the dump reads (132 cells / 108 objects).
- **Root = `FUN_00498760` (the new-game orchestrator):** its body (ret `0x499923`,
  inside [0x498760,0x499d5f]) is on the stack for **100 %** of placements, called
  from the main loop `FUN_004b8a40` via a new-game command handler (ret
  `0x49a96b`). This is the M2-predicted new-game driver — now confirmed as the
  city builder.
- **Five add-to-map call sites** stamp footprints: a dominant standalone bulk
  placer `FUN_00559790` (79×, via a singleton template `0x6e2350`) + four
  **byte-identical** sibling class methods (20/10/10/1×) sharing the sequence
  `FUN_00559260` (build descriptor) → `FUN_0059b5b0` (cell buildable/occupancy
  query) → `FUN_00559810` (stamp).
- **Footprints 1–5 cells**, `sub` = footprint-cell index, `id` is a property of
  the footprint template (30 distinct templates) — matches the pm58 class table.
- **Cross-validated:** the first `place` record `{col 24,row 44,id 2,sub 4}`
  (cell 5656) == the dump's grid cell `{r 44,c 24,id 2,sub 4}` exactly. This also
  **fixed the primitive arg order** to `(&col,&row,&id,&sub)` (the row is the
  multiplied arg) — the first-cut agent had col/row swapped; corrected.

### Next session (clearly scoped, same tool)

1. **Placement data source** (dispatcher already narrowed this session by mining
   the captured backtraces): `FUN_00498760` → `FUN_0058a4f0` (town setup, pm22)
   → group drivers `FUN_00598280` / `FUN_00595ca0` (the latter = pm58's
   prediction, confirmed); the bulk path is a stride-8 roster loop
   (`FUN_0055c7xx` → `FUN_00559790`). Remaining unknown = **what those read**
   (the per-building roster: template id + fine-coord origin). Trace their args /
   the stride-8 array base next.
2. **`+0x3fc` id↔render-object registrar** — where written ids (2,4,6,29…) get
   their composite-sprite slots (a `+0x3fc`-write watch).
3. **The render port** — `FUN_00591440` object pass → composite draw → blit
   (machinery already proven). First visible M3 increment.

No visual/studio change this session (pure sim RE + tooling); the studio
`newgame-ingame` INGAME frame is unchanged until the render lands.

## 2026-06-10 (pm58) — M3 begins: the in-game SIM-OBJECT (buildings/wall/warehouses) render architecture, cracked + confirmed live

Picked the top remaining pm57 candidate — the **sim-object render layer**, the
largest INGAME gap — and **fully scoped M3** this session: identified the gap
visually, reverse-engineered the building render architecture end to end, and
**confirmed it with a live dump**. No port yet (the render is the next
increment); this session's deliverable is the durable architecture finding +
ground truth that unblocks it. See `findings/ingame-sim-objects.md`.

### The gap (visually confirmed)

Looked at the settled `newgame-ingame` INGAME frame (studio): the port renders
terrain + water + roads + **vegetation** + docks + the full UI chrome (all 1:1),
but is **missing the entire built city** — houses, the city wall, dock
warehouses, market goods, NPCs. That absence is ~all of the diff (meanabs ~23,
61 % px>8). So the sim-object layer is unambiguously the dominant remaining gap.

### The architecture (NEW — was just "M3+, a separate object renderer, TBD")

The scrollmap (CLightningView, `DAT_006e51ac`) holds a **third grid** beyond the
two `.town` layers, plus an object table:

- **`+0xc310`** = a per-cell **object-id grid** (4-byte cells: `u16 obj_id @0`,
  `u8 sub @2`), allocated **zeroed** at world-load and populated by the runtime
  **sim world-build** (NOT the `.town`).
- **`+0x3fc`** = the **object table** (`obj_id → object*`). Objects are composite
  **creature** sprites (`iso\lcr\` system; class hierarchy `FUN_0056adxx` →
  `FUN_00557a00`; vtables `0x6758f8`/`0x6765c8`/`0x6766f8`/`0x6753e8`). A
  multi-cell building spans several `c310` cells (same `obj_id`, distinct `sub`).
- **Render** (vtable-dispatched, paired with terrain): `FUN_00590f30` = terrain
  (ported); **`FUN_00591440`** = the object pass — walks `c310` and calls
  `(+0x3fc[id])->vtable[+8]` = `FUN_00558560` → recursive `FUN_005599d0` (draws
  sub-objects) → leaf `sgl_DrawBitmapRect`. Hit-test `FUN_0055d700` confirms the
  `c310→+0x3fc` indexing.
- The `+0xc6d4` "object marker" list (semi-transparent, `0xb4` alpha; set by
  trade/caravan code) is **route/convoy markers, not buildings** — empty at fresh
  INGAME.

### Confirmed live + ruled out the offline shortcuts

Added a read-only one-shot `dumpScrollmapObjects` to the Frida agent (fires at
INGAME alongside `dumpScrollmapGeom`; reads the whole `c310` in one
`readByteArray`, histograms ids, probes `+0x3fc`). Town-0 / Lübeck:
**132 non-zero `c310` cells, 108 distinct objects** (vs terrain 28 928, veg
2 815; markers 0). The building cells cluster at rows 55-59 / cols 50-80 —
exactly retail's in-view city. Run: `runs/m3-objects-dump/`.

- **`.spawn` is not the buildings:** 61 spawn pairs vs 106 building roots, only
  **13/106** coincide → no correspondence. So placement is **runtime sim state**
  (the new-game orchestrator `FUN_00498760`), not derivable from any file the M2
  readers touch. That's the next RE target.

### Route chosen + the placement writer chain (located)

User chose the **faithful sim port** (over the draw-trace shortcut) — the right
call for a preservation port. Made the first step on it: traced the *writers* of
`c310`/`+0x3fc` (most `c310` refs are readers):

- **`FUN_005934e0(col,row,&id,&sub)`** = the placement primitive — stamps the
  `c310` cell (merge via `FUN_00559a50` if occupied; remove `FUN_00593540`;
  buildable-query `FUN_00593580`).
- **`FUN_00559810`** = a creature stamps its **own footprint** (from `obj+0x24`)
  into `c310` via the primitive — the source of the multi-cell `sub` footprints.
- Callers = per-creature-class **add-to-map** methods (`FUN_0057b110`/`0056e6a0`/
  `0057c170`/`005722a0`/`00573830`/`0057e770`/`00568840`/`00559790`).

**Next session:** trace what *creates + adds* the initial buildings for a fresh
new game (the `FUN_00498760` sim world-build / per-town `FUN_00595ca0`) + the
`+0x3fc` id↔object registrar. **Recommended:** a live **write-trace** hooking
`FUN_00559810`/`FUN_005934e0` during the world-load burst (frames 336-337) to
capture per-building creation call stacks — the `--arc-file-trace` pattern that
found the M2 loaders. The sprite/blit machinery is already proven; the missing
piece is **placement + per-object type**, both sim-side.

---

## 2026-06-10 (pm57) — new-game-setup "Game settings" dialog TEXT ported (banner + labels + values + Back/Start) — user-confirmed 1:1

Picked the top pm56 candidate — **flesh out the new-game-setup screen's
visible payload** to close the SUBSCREEN 11% diff — and landed its biggest,
cleanest layer: the dialog's **entire static text** now renders, RE'd live and
**user-confirmed 1:1** ("text looks 1:1, can confirm").

### What landed (one tested commit)

- **The retail oracle** (`runs/scene3-oracle/`): a one-off `frida_capture.py
  --text-trace --text-trace-from-frame 150 --sgl-trace --sgl-trace-until-frame
  260` replaying `new_game.seg.jsonl` to SUBSCREEN. The from-frame is the key
  unlock — `--text-trace` is INGAME-gated by default, so a SUBSCREEN (menu-
  level) screen needs the gate bypassed. Result: the settled dialog at frame
  216 is **21 `sgl_DrawText` draws**, fully specified (x, y, font slot, color,
  alignment mode, string).
- **`src/subscreen.{c,h}`** — `subscreen_newgame_render_text()` + a font
  setter. Replays the 21 draws via the **same path as the in-game top-bar**
  (`worldrender.c draw_topbar_text`): per draw `sgl_SetConstantColor` →
  `sgl_SetFont` → `sgl_SetTextMode` → `sgl_DrawText`. The banner is **font 5
  elgreco72** (the first use of the big ornate font — gold because the atlas
  glyphs are pre-colored), drawn twice (a `0x90`-alpha black +2px drop-shadow
  then the white face); labels are **font 4** right-aligned (mode 2) at x=493;
  values + buttons are **font 2** centred (mode 3) at x=625. All three slots
  were already built by `sgl_load_test_font` at boot.
- **`src/main.c`** — wires the three font handles (`g_fonts[2/4/5]`) to the
  module at boot, and calls `subscreen_newgame_render_text()` after the
  backdrop in the SUBSCREEN render branch.

### Verified + user-confirmed

Studio `newgame-subscreen` (port self-replays, `forced_state:false`):
recapture clean (16/16, verdict exit 0). The settled SUBSCREEN diff drops
**mean-abs 9.0 → 4.11, px>8 11% → 7.4%, px>30 4.0%**. Feed `pm57` (label-34
crop + banner crop): every text glyph aligns with retail; the Δ residual is
**only** the deferred gold pill/arrow widget art. **User-confirmed 1:1**
(`findings/verified-parity.md`).

### Identity notes (corrections)

- **No parchment panel.** pm55's "parchment settings panel" guess was wrong —
  the labels are white text drawn **directly on the wood**; the only chrome is
  the thin gold pills behind values. `images/dialogparchment/*` is unrelated.
- **`Georg`/`Stromberg`** (the editable trader-name defaults) are **NOT** in
  the text trace — the edit fields render via the MFC edit control's own paint,
  not the controller's `sgl_DrawText`. They belong with the input-widget port.
- The **`--sgl-trace` probe only caught the frame-0 init burst** — the per-frame
  menu/sub-screen `DrawBitmap` calls don't go through the hooked slot thunks
  (unlike `sgl_DrawText`). So the widget-art increment needs a different
  capture (or measure-from-frame + asset hunt).

### Next session — likely picks

1. **Gold pill / arrow widget art** (closes the rest of the SUBSCREEN diff):
   the value-field pill frames, ◄ ► spinner + dropdown arrows, the First/
   Surname input pills (+ their `Georg`/`Stromberg` text), and the Back/Start
   button pills. Alpha-keyed → `sgl_blit_alpha` (now proven). Needs the widget
   `DrawBitmap` geometry — measure from the retail frame + find the assets, or
   a draw-capture probe that catches the menu-level blits.
2. **The sim-object render layer** — buildings/ships/NPCs (the big INGAME diff
   residual; not in the `.town`). The largest remaining M2 in-game gap.
3. **Reconcile the worldcam scroll derivation** so the self-replay framing comes
   from the loaded world, not the hardcoded `--scroll-cell` (STATUS open item).
4. **Other sub-screen backdrops** (Options/Load/Save/Multiplayer) — cheap, same
   seam.

---

## 2026-06-10 (pm56) — port self-replays the FULL new-game path: Start button → SUBSCREEN→INGAME (forced_state RETIRED for the menu round-trip)

Picked the top pm55 candidate — wire the new-game-setup screen's **Start**
button to the world load — and landed the S3 milestone it pointed at: the port
now walks **MAIN_MENU → SUBSCREEN → INGAME entirely by replaying**
`new_game.seg.jsonl`, with **no `forced_state` and no `--render-town`** flag.

### What landed (one tested commit, a248c24)

- **`src/subscreen.{c,h}`** — `subscreen_newgame_hit(x,y)`: hit-test a click
  against the screen's only two wired widgets, the **Back**/**Start** gold-pill
  buttons. Rects recovered from retail (studio `newgame-subscreen` frame_00034
  gold borders): Back `x[456,600]`, Start `x[617,761]`, both `y[547,577]`. The
  recorded SUBSCREEN Start click (`client (678,555)`, segtrace seg-rel f110)
  lands squarely in Start. The setup FIELDS stay unported, so a click on them is
  deliberately inert (the menu colormap would be the wrong hit-test).
- **`src/main.c`** — `enter_ingame_from_subscreen()`: on the Start hit, load the
  new-game world via the already-ported reader (`worldload_town`, town 0 =
  Lübeck) and switch to a new port-side **`SCREEN_INGAME`** state. Retail runs
  this through the Single-Game controller's Start handler (the new-game
  orchestrator `FUN_00498760`, `findings/save-load.md`); we don't reconstruct
  that MFC object — we load the same world + render the same payload
  (explicit-draw). A new helper **`ingame_render_active()`** (`= g_render_town ||
  g_screen==SCREEN_INGAME`) centralizes "is the in-game scrollmap up" across the
  render branch, the menu-cursor suppress, the minimap build-once gate, the
  `game_mode==10` INGAME anchor, and shutdown — so the forced dev path AND the
  live Start→INGAME walk drive the **same `render_town_dev`** and fire the INGAME
  anchor identically.

### Verified

Headless (`--input-trace new_game.seg.jsonl`, no `--render-town`): the port
emits **`MAIN_MENU@1` → `scene_push item 2 → SUBSCREEN` → `SUBSCREEN@206` →
Start (678,555) → "loading new-game world (town 0)" → `SUBSCREEN→INGAME` →
worldrender_init (923 tiles) → `INGAME@317`** — the whole journey on its own.

New studio session **`newgame-ingame`** (`forced_state:false`; retail replays
the same segtrace to INGAME@~339, reused from `ingame-panel`): port self-replays
to INGAME@317, **24/24 window frames, kept-count parity OK, verdict exit 0**. The
self-replayed INGAME frame's terrain / water / bridge / roads align with retail;
the diff residual (mean-abs ~23, 36% px>30) is the **still-unported sim-object
layer** (buildings/ships/NPCs — not in the `.town`) + the global 16-bit 565
floor — i.e. the *same render* as the forced `--render-town` path, now reached
by the port on its own. Feed `pm56`. **User-confirmed "looks good" (2026-06-10)**
— the self-replayed INGAME frame reads correct vs retail (the residual is the
expected sim-object layer + 565 floor, not a self-replay artifact).

> Side-finding: `ingame-panel`'s cached PORT frames are **stale** (port-vs-retail
> mean-abs 98 — its `--render-town` cache predates recent render fixes); a
> `recapture ingame-panel --only port` would refresh it. Not touched here.

### Next session — likely picks

1. **Flesh out the new-game-setup screen's visible payload** (closes the
   SUBSCREEN 11% diff): the parchment settings panel, the field labels +
   default values (text path like the in-game top-bar), and the rendered
   Back/Start buttons. Needs a fresh `--text-trace` retail capture of scene 3
   (this session's retail traces are empty) to pin font/positions/strings.
2. **The sim-object render layer** — buildings/ships/NPCs (the big INGAME diff
   residual; not in the `.town`). The largest remaining M2 in-game gap.
3. **Reconcile the worldcam scroll derivation** so the self-replay framing comes
   from the loaded world, not the hardcoded `--scroll-cell` (STATUS open item).
4. **Other sub-screen backdrops** (Options/Load/Save/Multiplayer) — cheap, same
   seam.
5. **S3 finish — TraceEditor return** (still open from pm54).

---

## 2026-06-10 (pm55) — first ported menu SUB-SCREEN: Single Game → new-game "Game settings" (scene 3); port now REPLAYS to SUBSCREEN (forced_state retired for the menu round-trip)

Picked the top "next session" candidate — **port the menu sub-screens
(scene_push)**, "the real unblock for a full menu→in-game replay on the PORT."
Landed the first one end-to-end and **user-confirmed 1:1** on the studio feed.

### What landed (one tested commit)

The menu's `scene_push` now has a port-side seam, and the first sub-screen
renders:

- **`src/subscreen.c` / `.h`** — the ported sub-screen module. First screen:
  Single Game (menu item 2, retail **sceneId 3**) = the new-game **"Game
  settings"** dialog. Explicit-draw (PLAN §3, like `worldrender.c draw_chrome`)
  — we render the screen's visible payload, NOT retail's MFC controller
  (`FUN_00496c90`, vtable `0x66f6c8`). First piece: the full-screen backdrop
  `images/Background/spieleinstellungen.jpg` (opaque JPG, loaded slot 3 like the
  menu BG). The settings panel / field text / Back-Start buttons are deferred
  (text + alpha widgets, quirk #22).
- **`src/menu.{c,h}`** — `menu_set_scene_push(fn)`: items 0–6 now hand off to a
  registered scene_push with the recovered `(controller_va, sceneId)` (pm12
  `MENU_TARGET`), falling back to the old stub log when none is set.
- **`src/main.c`** — `main_scene_push` (scene 3 → enter
  `SCREEN_SUBSCREEN_NEWGAME`; others log stub), a `screen_on_click` router
  (clicks inert in a sub-screen — the menu colormap is the wrong hit-test), the
  per-frame SUBSCREEN render branch, and — the load-bearing bit —
  `anchor_world.subscreen_active = (g_screen == SUBSCREEN)` so the **SUBSCREEN
  anchor fires on the port** and the input-replay's SUBSCREEN segment opens.

### The identity correction (why verifying against retail matters)

I first built the backdrop as `Vollansichtskarte800.bmp` (the Hanse city map),
trusting pm12's note that scene 3 = `Stadtauswahl.ini` (city selection). The
studio diff immediately said otherwise: **mean-abs 65, 99.6% of pixels
differing** — two unrelated images. Retail's scene-3 SUBSCREEN is the **"Game
settings"** dialog (trader name / world map / home town / starting year /
difficulty / game speed). The Stadtauswahl city map is a **later** picker (the
World-map/Home-town field), not the scene-3 entry — pm12 mis-attributed it.
Re-pointed at `spieleinstellungen.jpg` → diff dropped to **mean-abs 9.0, 11%**
(the 11% = the deferred settings panel, retail-only).

### Verified live + user-confirmed

New studio session **`newgame-subscreen`** (port `--input-trace
new_game.seg.jsonl`, **`forced_state:false`** — the port genuinely replays
there — vs retail replaying the same segtrace): `MAIN_MENU@1` → replayed Single
Game click → `scene_push: item 2 → SUBSCREEN (scene 3)` → **`SUBSCREEN@206`**
(retail `@~216`), 16/16 paired frames, kept-count parity OK. **User confirmed
the background is 1:1** and the diff correctly isolates the settings panel
(feed `pm55`). Recorded in `findings/verified-parity.md`. The port-drive now
stages the spec's segtrace into the game dir so the replay session is
self-contained (`tools/trace_studio/drive/port.py`).

This is the milestone step the S3 plan named: **`forced_state` shrinks to
INGAME-only** for the menu round-trip — the port walks MAIN_MENU → SUBSCREEN by
itself now.

**Findings:** `docs/findings/subscreen-newgame.md` (new); `verified-parity.md`
(new row); `main-menu.md` scene-3 note corrected via the new finding.

### Next session — likely picks

1. **Flesh out the new-game-setup screen** — the settings panel (parchment +
   field rows), the field **text** + values, and the **Back/Start** buttons.
   Start → world load is the SUBSCREEN→INGAME transition (M2 save/load already
   ported; just the trigger). That would let the port replay PAST SUBSCREEN.
2. **Port the other sub-screens' backdrops** — cheap now (`Background/*.jpg` +
   the same seam): Options (scene 2 `optionen.jpg`), Load/Save, Multiplayer.
3. **The World-map/Home-town city picker** (`Stadtauswahl.ini` Hanse map +
   `p_global_stadt01.tga` city dots) — the screen I first mistook for scene 3.
4. **S3 finish — TraceEditor return** (still open from pm54).

---

## 2026-06-10 (pm54) — trace-studio S3 piece 3: the RETAIL agent replays the anchor-gated segtrace (INGAME@339 re-verified) — S3 core complete

Continued the S3 trace-studio milestone with its last core piece. The retail
Frida agent previously replayed the raw `new_game.jsonl` at **absolute** frames
(reached INGAME@339, but a stretchy load under turbo would desync every input
after it). Now retail consumes the **same anchor-gated segtrace the port does**
(`new_game.seg.jsonl`, distilled pm51; the port replays it since pm52/53), so
both targets are turbo-immune and fed by one format.

### The change (one tested commit, agent + driver in lock-step)

- **Driver** (`frida_capture.py` `_run_capture_impl`): `--input-trace`
  auto-detects a segtrace by content (any `{"wait"}` op) and passes its ordered
  op stream verbatim as `input_segtrace` (file order kept — frames are
  per-segment-relative, never globally sorted). A flat trace still takes the
  proven `input_trace` path unchanged.
- **Agent** (`openmare-agent.js`): unified replay on the port's segment model
  (`g_input_segs`, mirroring `src/input_segtrace.c`). Segment 0 (`wait ""`) holds
  raw/pre-anchor rows at base 0 — i.e. **absolute replay, the proven path,
  behaviourally identical**; each later segment waits on an anchor, its rows'
  frames relative to that anchor's firing. `anchorTick` (already deriving the
  screen-state edge for `anchors.jsonl`) tees each firing to
  `inputReplayNoteAnchor`; the input-force `onLeave` consumes the pending advance
  — flush the closing segment's stragglers, open the next based at the firing
  frame, drain rows due this frame. The per-row injection (`dispatchRow`:
  IME-class-gated target + the Send/Post/globals-poke split) is **byte-identical
  to the absolute path** — only the scheduling moved, so the delicate 2026-06-02
  IME fix is untouched. State machine mirrors `input_segtrace.c` (host-tested).

### Re-verified live (the gate this piece demanded)

`runs/seg-verify-retail/` (retail via `cutestation.soy:27042`, turbo + hidden +
1280×1024, rng 0xC0FFEE): driver loads `116 rows across 3 anchor-gated segments
[seg0→MAIN_MENU→SUBSCREEN→INGAME]`; `input_seg_open` fires MAIN_MENU@1,
SUBSCREEN@216, INGAME@339; the Start-Game confirm click dispatches at
`requested=326 actual=326` (= SUBSCREEN base 216 + rel 110, exactly the proven
f326); the run reaches **INGAME@339** and captures the in-game frame —
**identical to the raw-absolute path it replaces, now turbo-immune.**

### Studio wired + session refreshed

The `ingame-panel` spec now points at `traces/new_game.seg.jsonl`; `recapture
ingame-panel --only retail` collected **24/24** INGAME-window frames, kept-count
parity OK (port == retail == 24), anchors MAIN_MENU@1/SUBSCREEN@216/INGAME@339,
videos (port/retail/diff) re-encoded. The recaptured retail frame is the real
in-game scene (mean RGB ≈119,113,62, healthy variance); the port's label-0 black
frame is the known pre-present artifact `triage` already flags (pm49b), unchanged
(port side not recaptured). **Studio is live for the user to scrub:**
`http://127.0.0.1:8781/?session=ingame-panel`.

**Findings:** `docs/findings/input-trace.md` §"Anchor-gated segtrace replay";
`docs/plans/trace-studio.md` S3 piece 3 ✅ (S3 core complete — only the
TraceEditor return remains).

### Next session — likely picks

1. **Port menu sub-screens (scene_push).** The real unblock for a full
   menu→in-game replay on the PORT: `menu_on_click` items 0–6 are stubs
   (`src/menu.c` MENU_TARGET has the recovered controller VAs + scene ids).
   Porting Single-Game's sub-screen (scene 3) lets the port replay THROUGH
   SUBSCREEN — retiring `forced_state` for the menu round-trip (bigger milestone:
   sub-screen render + the new-game UI).
2. **S3 finish — TraceEditor return** (message-row flavored): openrecet's
   working-trace model so a trace can be edited → recaptured without re-recording.
3. **S4 — state oracle + call-trace verdict**: wire `--call-trace` into a
   flow_diff-style verdict + StatePanel `state.jsonl` (the next phase).
4. **User eyeball queue:** pm44–pm50 minimap items + pm53 menu-hover replay →
   promote verified-parity rows.

---

## 2026-06-10 (pm51–53) — trace-studio S3: segtrace v1 — the distiller + the PORT-side anchor-gated replay (`--input-trace`), menu hover verified live

User picked the **S3 trace-studio milestone** ("the big engine milestone:
port-side segtrace replay") as the next direction. Landed two of its three
pieces — the segtrace *format* + the genuinely-new *port-side replay* — in
three tested commits. The retail side already replays raw JSONL at absolute
frames (reaches INGAME@339); piece 3 (re-pointing it at the segtrace,
anchor-gated) is the last step and is deferred because it touches that delicate
proven path.

### What a segtrace is (the format both targets share)

A recording's two **absolute-frame** streams — the window-message trace
(`input.jsonl`) + the anchor firings (`anchors.jsonl`) — collapse into an
**anchor-gated** JSONL: each anchor firing → a `{"wait":NAME}` sync op, and the
messages after it are rebased to frames **relative to that anchor**. On replay
each side spins until the named state *actually* fires, then counts frames from
there — so a load that stretches under turbo can't desync the inputs after it.
The op vocabulary (`wait` / `{frame,msg,…}` input / `caprange`) is exactly what
`model/segments.parse_segments` already read, so one format feeds the studio
timeline, the port, and (eventually) the retail agent.

### pm51 — the distiller (`tools/distill_segtrace.py` + `model/distill.py`)

Pure core + thin CLI; mirrors openrecet's `emit_anchor_segments` adapted for our
discrete message rows (we keep rows verbatim, only rewrite `frame`; slim off
recording-only `seq/t_ms/hwnd`). Tested incl. a **round-trip** through
`parse_segments`/`resolve_bases`/`item_abs` that proves the rebase is
invertible. Named `distill_segtrace.py` to avoid colliding with the existing
ddmin minimiser `tools/analyze/distill_trace.py`.

### pm52 — the replay scheduler core (`src/input_segtrace.{c,h}`)

The **inverse** of the distiller, as a PURE C state machine (no Win32/engine),
split like `anchor_trace.c`: parse the segtrace, then `input_replay_on_anchor`
opens a segment when its `{wait}` fires (base = the firing frame) and
`input_replay_tick` dispatches due rows via a callback. Host test (24 checks,
ASan/UBSan clean): replaying the new-game segtrace recovers the ORIGINAL
absolute frames, and when SUBSCREEN fires LATE (250 not 216) the confirm click
rebases to 360 not 326 — **turbo-immunity, demonstrated**.

### pm53 — wired into the drop-in (`--input-trace`)

`main.c`: load at init, `input_replay_on_anchor` in the anchor sink,
`input_replay_tick` per frame, dispatch → `g_mouse_x/y` (moves) + `menu_on_click`
(left-down). Coords from **lParam (client)**, which == the port's 800×600 menu
logical space (menus recorded windowed at 800×600 — verified: new_game's
Single-Game click lParam = client (298,271) = that item's atlas box; the screen
`pt_x/pt_y` are ignored). `traces/new_game.seg.jsonl` + `.anchors.jsonl`
sidecar committed (regenerable from `new_game.jsonl`).

**Verified live** (`run-openmare.sh`, hidden+capture): `input trace →
new_game.seg.jsonl (4 segments)`, MAIN_MENU@1 opens the segment, the gold
**tracks the replayed cursor down onto Single Game** (captured MAIN_MENU+180/
+205 change-bbox = (180,239) = Single Game's atlas slot), then the replayed
click hit-tests item 2 → `scene_push` stub. **Montage pushed to the feed**
("pm53 · PORT replays new_game segtrace (MAIN_MENU hover)") — *pending user
eyeball*. Because the menu sub-screens are unported, the replay stops at
MAIN_MENU (SUBSCREEN/INGAME segments never open on the port) — `forced_state`
shrinks to INGAME-only exactly as the S3 plan predicted.

### Next session — likely picks

1. **S3 piece 3 — retail agent segment-gated replay.** Re-point
   `openmare-agent.js`'s replay at the segtrace: gate each segment on the
   agent's own anchor firing (rebase rows on the firing frame) instead of
   absolute frames, so retail consumes the SAME segtrace the port does and
   gains turbo-immunity. **Careful:** touches the delicate proven path (the
   `g_dispatch_hwnd` IME class-gate, the frame-drain) — re-verify INGAME@339
   (`runs/ingame-fix-*`) after. This completes S3's core.
2. **Port menu sub-screens (scene_push).** The real unblock for a full
   menu→in-game replay on the port: `menu_on_click` items 0–6 are stubs
   (`src/menu.c` MENU_TARGET has the recovered controller VAs + scene ids).
   Porting Single-Game's sub-screen (scene 3) would let the port replay through
   SUBSCREEN — a much bigger milestone (sub-screen render + the new-game UI).
3. **User eyeball queue:** pm44–pm50 minimap items + **pm53 menu-hover replay**
   → promote verified-parity rows.
4. **Minimap markers** (still the deferred scope call: fake town-0 dots vs wait
   for live sim state).

---

## 2026-06-10 (pm50) — trace-studio S2: crop-zoom → llm-feed push (box-select a divergence → ≥3:1 NEAREST port│retail│Δ triptych → the user's phone)

S2's second piece. The user's standing verification loop is *crop a region →
NEAREST-zoom ≥3:1 → push to the llm-feed → eyeball on the phone* (the
`zoom-3to1` + `visual-confirmation` rules). Until now that was a hand-run
`tools/analyze/zoom_compare.py` + `feed.py` dance, one still at a time. This
packages it into the studio so a box-select in the scrub viewer becomes one
click to the phone.

- **`analysis/zoom.build_zoom`** — resolves a label's `port`/`retail`
  `frame_<label>.png`, converts the SPA box `[x0,y0,x1,y1]` (corners, native px;
  sorted so any drag works) → a crop, and NEAREST-upscales into a
  port│retail│Δ sheet under `<sess>/zoom/`. Box renders **floor the factor at
  3** (zoom-3to1); a whole-frame push is ×1. The Δ panel threshold is **8**
  (== triage's gt8 criterion) so the red-tint marks structural divergence, not
  the global 565 1-LSB floor.
- **`analysis/feed.push_zoom`** — builds the zoom then pushes the PNG via the
  feed's own `feed.py image`. **Best-effort**: a down feed still renders the
  zoom on disk and reports `pushed:false` — never an exception that could break
  the serve loop (mirrors `tools/feed_push_run`).
- **Three surfaces, one renderer.** CLI `trace_studio.py feed <sess> --label L
  [--box X0,Y0,X1,Y1] [--factor N]`, route `POST /s/<sess>/feed`, and a **📲
  feed** button in the MarkBar crop lightbox + on every box-bearing mark. The
  NEAREST renderer is now the single source of truth
  `zoom_compare.render_sheet` (extracted from its `main()`; the standalone CLI
  is byte-for-byte unchanged).

**Validated end-to-end:** the 4 studio tests are green (new
`test_trace_studio_zoom.py` pins box-sort, factor-floor, Δ-over-upscaled-crop,
the missing-frame guard); SPA imports all 200 + `node --check` clean; the live
route returns `ok/pushed` (404/400 guards hold) and the rendered triptych is
served back. Three real `ingame-panel` f1 zooms (box 1000,60 120×80, Δ 18 144
px) are **on the feed now** for the user to confirm the render looks right.

No engine/port change. Findings: `plans/trace-studio.md` (S2 — crop-zoom+feed ✅;
`apply`→worklist noted as already-live from S1).

### Next session — likely picks

1. **Continue S2 / start S3.** Remaining S2: SUBSCREEN coverage (waits on port
   menu screens) + the anchor-parity verdict hardening. Then **S3** — the big
   engine milestone: port `--input-trace` segtrace replay (distiller + segment
   gating), which retires `forced_state` for the menu round-trip.
2. **Minimap markers** (the deferred content gap) — still a scope call: fake
   the 3 town dots from `.tow`, or wait for real sim state.
3. **User eyeball queue:** pm44–pm50 feed items → promote verified-parity rows.

---

## 2026-06-10 (pm49b) — trace-studio S2 begins: `triage` (rank divergent labels) + the studio tests are now actually enforced

User confirmed pm49 and chose the **S2/S3 trace-studio milestone** as the next
direction (minimap markers stay deferred — they need live sim state). S1 (the
studio core + `ingame-panel`/`menu-idle` live sessions + the recapture loop) is
in use, so this opens **S2 (divergence-workflow depth)** with its first piece.

- **`triage`** (`tools/trace_studio/analysis/triage.py` + the `triage` CLI
  command) ranks a session's labels by divergence so the worst frames surface
  without scrubbing the whole ribbon. Default metric **gt8** (pixels >8/ch —
  the structural-divergence count that sees through the global 565 1-LSB noise
  floor; `differ` ranks everything the same). Reports the **static floor**
  (min metric across the window) + each label's **excess** above it, so a
  *temporal* divergence (a wrong animation frame) pops out from the *constant*
  divergence (unported widgets + 565) every static frame carries; prints
  `drill --at` commands for the >5%-above-floor outliers. On `ingame-panel` it
  correctly flags **only label 0** (the port's pre-present black frame, +487 K
  gt8) and treats the clustered ~805 K rest as the floor.
- **The studio's Python tests now actually run.** `make -C tests run` only
  covers the C binaries and pre-commit only triggered it on C changes, so the
  `test_trace_studio_*.py` suite (which S1 *claimed* was wired in) never gated
  a commit. Added a pre-commit step: a `tools/trace_studio/**` or
  `test_trace_studio_*` change now runs all studio tests (pure model/analysis
  logic — no frida) and aborts on red. New `test_trace_studio_triage.py`.

No engine/port change. Findings: `plans/trace-studio.md` (S1 landed, S2 in
progress, triage ✅).

### Next session — likely picks

1. **Continue S2:** crop-zoom drill (box-select → ≥3:1 NEAREST zoom pair),
   per-session `worklist.md` from marks (the `apply` path), the llm-feed
   push button (phone bridge). Then **S3** — port-side segtrace replay (the
   big engine milestone: distiller + port `--input-trace` + retail
   segment-gated replay).
2. **Minimap markers** (the deferred content gap) — still a scope call: fake
   the 3 town dots from `.tow`, or wait for real sim state.
3. **User eyeball queue:** pm44–pm49 feed items → promote verified-parity rows.

---

## 2026-06-10 (pm49) — minimap frame soft-alpha bevel: the inner border now fades (sgl_blit_alpha), user-confirmed

User verified pm48 (.aim mottle matches) and named three remaining minimap
gaps: the inner-border gradient, the town buildings/markers, and the
everywhere-faint 565 noise. Took the first — it's self-contained and the
alpha wall (#22) is already resolved.

The carved wood frame's ~26% soft-alpha inner bevel was blitted **opaque**
(`sgl_DrawBitmapRect` is additive-only). Switched `draw_frame` to
**`sgl_blit_alpha`** — the CPU source-alpha "over" lerp the toolbar / sidemenu
shadow / coin / cursor already use — so the bevel now **fades into the
minimap** like retail. One-line change + comments; builds clean, host suite
green.

**Verdict (studio `ingame-panel` recapture): the bevel scanline matches retail
within 1–5/ch across the wood→shadow→minimap transition; the whole minimap
crop drops 5.81 → 4.12 mean-abs/ch.** Feed: "pm49 · minimap frame soft-alpha
bevel — port | retail". Findings updated (frame §RESOLVED).

### Next session — likely picks

1. **User eyeball queue:** pm44 (V1.1), pm45 (coin glint), pm46 (odometer),
   pm47 (viewport box), pm48 (.aim overlay), pm49 (frame bevel) → then
   promote the verified-parity rows.
2. **Minimap markers / town structure** — the last minimap content gap: the
   colored town/ship 3×3 dots + the central building outlines retail draws.
   Needs the live sim object list `DAT_006e2d50`, which the forced-state
   `--render-town` world doesn't populate → **state-forcing, a scope call**
   (fake the 3 known town dots from the `.tow`, or wait for real sim state?).
   Self-contained alternative with no sim state: the **detail-square
   interior** (nothing-selected parchment).
3. **S2 studio depth / S3 segtrace replay** (the big engine milestone).
4. **Sidemenu roll anim** (PlayAnim callers `0x440e50/0ed0` RE'd pm45).

(The everywhere-faint 565 diff the user noted is the global 16-bit-vs-32-bit
deviation — port-wide, not a minimap task; tracked in STATUS/ingame-ui-frame.)

---

## 2026-06-10 (pm48) — minimap `.aim` overlay SOLVED + PORTED: it's a MODULATE2X of the authored painting over the colorize base (water verified 0.94 mean-abs; live render matches retail)

Took pm47b's banked `.aim` pick — its "3 decisive next experiments" — and
closed it the cheap way: a **pure offline analysis** against the
built-surface dump already on disk (`runs/mmdisp/minimap_disp.bin`), no live
capture. The displayed transform that resisted four hypotheses is:

```
displayed = clip( 2 · LUT'd(channel-swapped .aim) · colorize_base / 255 )
```

— the **`.aim` MODULATES the flat per-cell terrain color** (D3D MODULATE2X,
`2·src·dst/255`), it doesn't replace it. The mottle *pattern* is the
authored painting; the *color* is the terrain type the colorizer laid down.

### What pm47b had wrong (two alignment bugs + the blend)

An alignment sweep (flip × stretch-mode × integer-shift × 3×3 cross-channel
corr matrix) found the fix in one shot — correlation jumped **0.12 → 0.90
(G) / 0.965 (R↔B)**:

- **No vertical flip** — the build blits the `.aim` in its native (file) row
  order. The "flip for retail orientation" note is about previewing the file
  standalone, not the build.
- **Channels read B,G,R** — `built_R` ↔ `.aim` byte 2 (corr 0.965). The
  "RGB888" file is consumed BGR.
- **The blend is MODULATE2X, not a copy** — a per-channel affine fit over
  12 342 water px gave `b≈0` and gains `(0.26,0.77,1.14)` = exactly
  `2·(34,97,146)/255`, naming the `×2` and the colorize `0xe` base. The
  `>1` blue gain is the tell (only a 2× modulate can brighten). The explicit
  model then checked to **mean-abs 0.94, 99.7 % of water px < 8**. This is
  what `FUN_004bb220` (the per-surface flag toggled around the stretch)
  selects.

### Port (`src/minimap.c`)

`overlay_aim` (reads `iso/towns/<town>.aim` via `arc_read_member`; dims u32
@`0x2f`/`0x33` — the findings' `0x2e`/`0x32` was a by-one error, now fixed)
+ `modulate_aim` (the per-pixel `2·LUT'd_aim·base/255`, centre-sampled
nearest stretch, BGR swap) inserted between the two `colorize_layer` passes,
mirroring the engine's `colorize(0) → .aim → colorize(1)` build order. The
LUT is generated from the RE'd `CTownMap` ctor curve (`build_lut`, verified
byte-identical to the live dump). Fail-soft: a missing `.aim` leaves the
pre-pm48 flat colorize intact. Builds clean.

**Live verdict (studio `ingame-panel` recapture, `--only port`): the minimap
now renders the full harbour-water mottle + ground texture + roads; overall
mean-abs 5.81/ch over the panel crop, water 8.42/ch, and the mottle is
clearly present (port water std matches retail's variation).** Feed: "pm48 ·
minimap .aim overlay (MODULATE2X) — port | retail" — **pending user
eyeball**. The remaining visible gap is the **markers** (the colored
town/ship dots + central town detail in retail) — deferred, they walk the
live sim object list `DAT_006e2d50` the forced-state world doesn't populate.

Minor open item: the port's water std runs ~1.8× retail's on blue — the
colorize→modulate two-pass on the (16-bit) intermediate surface double-
quantizes; within the documented global 565 deviation, worth a glance if a
future pass makes the minimap surface 32-bit.

Tooling added: `tools/analyze/aim_residual.py` (the offline solver — decode,
align-sweep, affine fit, explicit modulate2x check, visualization). Findings
rewritten (`ingame-minimap.md` §SOLVED); quirk **#51** logged.

### Next session — likely picks

1. **User eyeball queue:** pm44 (V1.1 bit-exact), pm45 (coin glint), pm46
   (odometer), pm47 (viewport box), **pm48 (.aim overlay)** → then promote
   the verified-parity rows.
2. **Minimap markers** (the biggest remaining minimap gap now): the per-node
   3×3 town/ship dots + central town structure. Needs the live sim object
   list `DAT_006e2d50` — the forced-state `--render-town` world doesn't
   populate it, so this is **state-forcing** (could fake the 3 known town
   dots from the `.tow`; discuss scope). OR the **detail-square interior**
   (the nothing-selected parchment) — self-contained, no sim state.
3. **S2 studio depth / S3 segtrace replay** (the big engine milestone).
4. **Sidemenu roll anim** (PlayAnim callers `0x440e50/0ed0` RE'd pm45).

---

## 2026-06-10 (pm47b) — `.aim` overlay: mechanics fully RE'd (AIM format, the ctor-curve LUT, the build's middle), displayed transform OPEN — banked with 4 rejected hypotheses + 3 decisive next probes

Attempted the minimap `.aim` detail overlay (pm47's pick #2). The
*mechanics* landed; the *visible transform* didn't — written up in
`ingame-minimap.md` §"`.aim` overlay pipeline" so nothing re-derives:

- **AIM format pinned** (magic, dims @0x2e, stride @0x36, RGB888 @59,
  "lala" header placeholder). Town 0 = full-coverage map painting, no
  black pixels.
- **The recolor LUT is the `CTownMap` ctor's contrast-compression curve**
  (`FUN_0059c200`: darks→86..93, mids identity, brights→164..172),
  live-verified byte-identical (`runs/mmlut/`). Applied per **byte** over
  the whole locked work surface (R, G, B *and* A through one curve).
- **The build middle line-by-line** (stretch → byte-LUT → blit, with an
  unknown per-surface flag `FUN_004bb220` toggled around the stretch).
- **Four hypotheses rejected against session pixels** (plain blit,
  affine, 565-packed-byte curve, α=172 blend) — the displayed mottle is
  NOT a direct function of the stretched .aim at these alignments. Also:
  retail masks the overlay out of flat deep-water areas, and the port's
  composite shows `(24,24,24)` where retail has `(0,72,65)` deep water (a
  separate port-side colorizer gap worth its own check).
- **Probe 1 built + run in-session:** the built display surface
  (`widget+0x94`) now dumps one-shot at `FUN_0059ceb0` onLeave
  (`--minimap-watch` → `minimap_disp.bin/.json`; agent Lock(1) +
  readByteArray, 232 KB). **Result: the mottle is BORN IN THE BUILD**
  (the dump = the on-screen minimap minus frame/box/markers; feed
  montage "pm47b") — but the water is *not* per-channel `f(stretched
  .aim)` at any alignment/filter (corr 0.84 G / 0.42 B over 13k water
  px): the blue level mixes in a base the model lacks (per-cell depth?).
  Remaining probes re-ordered in `ingame-minimap.md` (check the
  colorizer's water case first; then residual-difference the dump
  against the LUT'd stretch).

Tooling changed: the `mmdisp` dump (agent + driver). No port src change.

### Next session — likely picks

(unchanged from pm47, with the .aim item now carrying its updated probe
list and the `minimap_disp.bin` ground truth on disk)

---

## 2026-06-10 (pm47) — minimap viewport box: scroll-derived corners + the blend is ADDITIVE (not gray)

Took the standing minimap-content pick, box half (markers stay deferred —
they walk the live sim object list `DAT_006e2d50`, which the forced-state
port doesn't populate).

- **Geometry from state:** the box corners now compute from the world
  scroll cell per retail's updater `FUN_0059d400` — corner-1 from
  `world+0xc640/+0xc644` (48, 59 live; one row below the pixel-aligned
  render origin 47, the save-load.md provenance gap, now encoded at the
  `--scroll-cell` handler as `minimap_set_view(r+1, c)`), corner-2 from
  the camera visible-extent helpers `FUN_00593bf0/3b70` (30 cols / 91
  rows at 1280×1024, resolution-derived constants until a live camera
  exists). Formula output = the mmdraw-probe corners **(1139,90)–
  (1199,180)** exactly; the findings' older "(1200,181)" line was wrong
  and is superseded in `ingame-minimap.md`.
- **The blend discovery:** retail's box is NOT opaque gray — session
  pixels show the line helper `FUN_004bd680` **adds the 0x646464 constant
  to the pixels under it** (saturating +100/channel; terrain (85,126,43)
  reads (185,227,143), deep water (0,72,65) reads (100,172,165)), and the
  four endpoint-sharing line calls cover each corner twice → **+200 at
  corners** (clamped, e.g. (255,255,243)). The port drew opaque gray-100;
  now `sgl_add_rect()` (new, sgl_alpha.c — same lock mechanics as
  `sgl_blit_alpha`) reproduces the add, corner overlap included.
- **Numeric verdict (studio recapture):** box corners land exactly; edge
  pixels over matched base content compare within quantization (port
  (184,228,144) vs retail (185,227,143) at the spot checks); the residual
  along edges tracks the *underlying* content gap (the deferred `.aim`
  overlay + markers + per-pixel colorizer class, mean edge diff ≈ the
  adjacent-content diff) — the box adds no new error. Feed: "pm47 ·
  minimap viewport box" — **pending user eyeball** (deferred).

### Next session — likely picks

1. **User eyeball queue:** pm44 (V1.1 bit-exact), pm45 (coin glint
   filmstrip), pm46 (odometer pairs), pm47 (viewport box) → then
   verified-parity rows.
2. **Minimap `.aim` detail overlay** (the harbour-water mottling — the
   biggest remaining minimap content gap) or **markers** (needs a sim
   object list; could fake the 3 known town dots from the .tow, but that's
   state-forcing — discuss scope).
3. **S2 studio depth / S3 segtrace replay** (the big engine milestone).
4. **Sidemenu roll anim** (PlayAnim callers `0x440e50/0ed0` RE'd pm45) or
   the detail-square interior.

---

## 2026-06-10 (pm46) — the money odometer LIVE (quirk #49 RESOLVED: largest-10^k+7 steps); top bar fully closed (0 px > 30, all labels); the dense-window stride artifact found

Took pm45's pick #1 (date/money live formatting). Two real discoveries on
the way to a 0-px top bar:

### The odometer rule, captured whole

A full-roll `--text-trace` (`runs/moneyroll/`) shows all 24 transitions:
`10.007 → 20.014 → +1.007×9 → +107×7 → +17×3 → +8×2 = 30.000` exactly (the
scenario start balance). The rule: **each MoneyUpdateMS update adds the
largest `10^k + 7` (k ≥ 0) that fits the remaining gap** — the `+7` IS the
step quantum, making the trailing digits spin while the magnitude digit
walks. Quirk #49 updated to RESOLVED.

### The dense-window stride artifact (important for ALL session math)

Cross-checking the trace cadence (money changed every 8 engine frames)
against the session captures (every 4 labels) exposed a standing harness
artifact: **under turbo each `sgl_GrabScreen` stalls ~1 engine frame, so a
stride-1 anchor window actually samples engine stride 2** — label `+k` =
engine `anchor+2k` (`[shot] requested=342 actual=345…` in BOTH today's and
the session's agent.log). Corollary measured from the animbtn vclocks: the
in-game **virtual clock advances ~8.5 ms per engine frame** under turbo
(timeGetTime +17 per *call*, read every other frame). Net identity: **1
captured label = 1 port rendered frame = 2 retail engine frames ≈ 17
virtual ms** — which is why pm45's 17 ms-per-frame port tick matched
retail even though its "every 3 engine frames" reading conflated labels
with engine frames (corrected in `ingame-ui-frame.md`; caveat documented
in AGENT-WORKFLOW §capture-at-anchor).

### Port

`worldrender.c`: `money_odometer_step()` (the largest-fitting `10^k+7`
stepper, update every 4 draws = 60 ms on the 17 ms grid, first in-window
update at label 3) + `topbar_fmt_money()` (German thousands-dots). Date
stays a window-stable constant (advances once per 7048-frame game day,
quirk #50 — live date formatting becomes relevant only when a session
spans a day boundary).

**Numeric verdict (studio `ingame-panel` recapture): the money digits
match retail on every label; the ENTIRE top bar is 0 px > 30 across
labels 1–23, maxAbs 8 (pure 565-class).** The top-bar band is closed.
Feed: "pm46 · money odometer LIVE" (retail|port 4× pairs at the
transition labels) — **pending user eyeball** (deferred).

### Next session — likely picks

1. **Minimap content** (markers/viewport box from live state) or the
   **minimap inner bevel** (needs user re-OK — touches confirmed-1:1 frame).
2. **User eyeball queue:** pm44 (V1.1), pm45 (coin glint), pm46 (odometer)
   feed items → verified-parity rows.
3. **S2 studio depth / S3 segtrace replay** (the big engine milestone).
4. **Detail-square interior** (the nothing-selected parchment) or the
   sidemenu roll anim (PlayAnim callers `0x440e50/0ed0` are RE'd).

---

## 2026-06-10 (pm45) — the coin GLINTS: CAnimButton playback ported (frame parity 23/23); `--animbtn-trace`; quirk #50 (the hourglass is the game clock)

Took the standing pick #2 (CAnimButton anim playback). The decisive lever
was another purpose-built trace, not static RE.

### `--animbtn-trace` (the third trace in the text-trace family)

Hooks the two CAnimButton anim-state setters (`0x4af740` PlayAnim,
`0x4af970` SetStaticFrame — both Ghidra-visible, unlike the gap-fn
Draw/stepper) and logs `this`, the raw args, the virtual clock and the
issuing ret. One idle-town run (`runs/animbtn2/`) rewrote the model:

- **PlayAnim semantics:** `(col, total_ms, start, repeat, force)` —
  **period = total_ms/(framecount·repeat)**, derived; `repeat 0` = set
  static frame; live-anim + `!force` = queue for the stepper's wrap.
- **The coin glints ONCE, not continuously** (corrects pm42b's
  session-window extrapolation): the GAMESCREEN0 builder fires
  `PlayAnim(col 0, 1500ms, start 0, repeat 1)` at town entry (ret
  `0x4240c9`, 34 virtual ms before the INGAME anchor) → **period 50 ms**,
  one 30-frame pass, then parks at frame 0. Idle town = no re-glint.
- **Quirk #50 — the hourglass is the game clock:** the screen tick (ret
  `0x423fed`) sets static sand frames 1..31 every ~3740 virtual ms, plus a
  200 ms col-1 **turn-over flip** (ret `0x423f97`) every 7048 engine
  frames (≈119.8 virtual s = one game day). "Static in retail" was true
  only of short windows.

### Port (`worldrender.c`)

All 30 konto frames load via the TEXCOL call; `coin_glint_step()` replays
the stepper faithfully (strict `elapsed > period` gate from the `0x4af600`
disasm, `round(elapsed/period)` steps, **re-anchor discards the residual**,
parks at 0 after the pass) on a 17 ms/frame virtual tick (= the harness
turbo default = the studio session cadence). Phase pinned empirically:
PRE_MS 17 stepped one captured frame early; 0 lands retail's measured
transitions (INGAME+2,5,8,…). Hourglass stays static frame 0 — exact for
the window (first sand step ~160 frames after entry).

**Numeric verdict (studio `ingame-panel`, `--only port` recapture):
template-match of the coin band gives the SAME glint frame on all 23
comparable labels (label 0 = the port's known pre-present black frame);
the only coin-band ≥30 residual is the rolling money TEXT at x≥1056
(quirk #49 — pick "date/money live formatting" addresses it).** Feed:
"pm45 · coin glint ANIMATED" comparison + a retail-top/port-bottom 3×
filmstrip — **pending user eyeball** (deferred; autonomous session).

Also: two `recapture --only port` runs hit a transient WSL interop flake
(`UtilAcceptVsock accept4 failed 110`, the exe never launched) — retries
succeeded; nothing to fix in the drive yet, but if it recurs a single
retry in `drive/port.py` is the move.

### Next session — likely picks

1. **Date/money live formatting** (month table + thousands-dots + the #49
   odometer stepper) — closes the last top-bar residual vs retail.
2. **Minimap content** (markers/viewport box from live state) or the
   **minimap inner bevel** (needs user re-OK — touches confirmed-1:1 frame).
3. **V1.1 follow-through:** user eyeball on pm44/pm45 feed items, then
   verified-parity rows.
4. **S2 studio depth / S3 segtrace replay** (the big engine milestone).

---

## 2026-06-10 (pm44) — menu V1.1 version string: bit-exact; the menu's last non-cursor diff closed

Autonomous session (user away; eyeball sign-offs deferred). Took pm43's
pick #3 — the `menu-idle` worklist's version-glyph diverge. Root cause was
simpler than the worklist guessed: the port didn't draw the version string
**at all** (the "draws differently" read was the diff's anti-aliased
fringe).

- **Harness fix first:** `--text-trace-from-frame 0` was silently swallowed
  — the agent's init gate was `cfg.text_from_frame > 0`, and the driver
  default was already 0, so "from the very first frame" was unexpressible.
  Driver default → −1 (unset = INGAME-gated), agent accepts ≥ 0. One
  re-run then pinned the draw in a single trace line.
- **The retail draw** (full RE in `main-menu.md` §"V1.1 version string"):
  menu-screen draw fn `0x42f280` (Ghidra export-gap, r2-recovered) does
  BG → `SetTextMode(2)` + font **slot 2** (`0x6dce78` = table+2·0xa8,
  tiepolo_black20) + white → `DrawText(780, 570, "V1.1")` (literal at
  `0x69719c`) → gold-hover blit. Same slot the top bar uses — the port
  already loads it at boot.
- **Port:** `main.c`, right after the menu-BG blit, mirroring retail's call
  order. **Numeric verdict: the version region is bit-exact (0 px > 0) on
  all 24 `menu-idle` frames; the entire menu is 0 px > 8** — the only
  remaining >0 residual is the known cursor-position delta (450 px,
  maxAbs 8). Worklist updated; feed: "pm44 · V1.1 version glyphs"
  (8× crop pair, 0 px differ) — **pending user eyeball** (deferred).

### Next session — likely picks

(unchanged from pm43, minus the version glyph): CAnimButton anim playback;
minimap content (markers/viewport box); date/money live formatting; S2
studio depth / S3 segtrace replay.

---

## 2026-06-10 (pm43) — top-bar TEXT lands 1:1: `--text-trace` harness, the font/text-widget path RE'd, einwohner/kontor icons, quirk #49 (the money odometer)

Took pm42b's pick #1 (the top-bar money/date text — the last gap in the
top-bar band). The band now diffs **maxAbs 8 / 0 px > 30** vs retail on the
comparison frame — 565-class only. **Pending user sign-off** (feed: "pm43 ·
top-bar TEXT + einwohner/kontor icons", `runs/topbar-text/topbar_text_cmp_zoom3.png`).

### The harness lever first: `--text-trace`

New agent trace (mirrors the minimap blit trace): hooks the `sgl_DrawText`
thunk `FUN_004bb3e0` — **all 920 static text call sites flow through it** —
plus the SetFont/SetConstantColor/SetTextMode/SetRenderDest state setters;
emits one event per in-game draw with `(x, y, str, font slot, color, mode,
dest, ret)` → `text_trace.jsonl`. One 30 s run answered position, font,
color, alignment AND string content for every top-bar widget at once —
massively cheaper than statically chasing the (Ghidra-gapped) formatters.
Also `--minimap-panel-x N`: the blit-trace x-filter, exposed (0 = log
everything; found the icon draws the right-panel filter had excluded).

### What the traces pinned (full RE in `ingame-ui-frame.md` §top-bar text)

- All five strings draw with **font slot 2** (`TopFontID=2`,
  tiepolo_black20), **black**, **y=3** (`TopBarYSpacing`), via
  `FUN_004285c0` → `FUN_004c1780` (the font-slot DrawString:
  SetRenderDest/SetFont/SetTextMode/DrawText/restore).
- **`sgl_SetTextMode` = x-anchor alignment** (DLL `FUN_0500edb0`): 2=right,
  3=center, else left. `FUN_004bba90` = `sgl_StrLen` (the SGL table's own
  name) — the measure behind the dirty-rect helpers `FUN_00428c70..f50`.
- Anchors @1280: money left @ coin right−2 (1056); date right @ hourglass+2
  (1250); town centered @ panel/2 (498); population left @ einwohner icon
  edge (72); kontor count right @ kontor icon edge (944).
- **Icons**: `[TEX16033]` = `images/einwohner_haus_TP.tga` (72×84 RGBA, 6
  cells 36×28); live draws blit the 32×27 neutral sub-rects at (40,0) and
  (944,0) once at town-load via the chrome channel. (`textures.ini` has a
  stray control byte — plain grep reads it as binary and silently matches
  nothing; `grep -a`. Cost a detour.)
- **Quirk #49 — the money odometer**: the readout *rolls* toward the live
  balance every `MoneyUpdateMS=60` of *virtual* time (+107/update real-time;
  +10.007/+1.007 chunks under turbo) — so the displayed money at the INGAME
  anchor depends on `--turbo`, not just seed/trace (10.007 turbo vs ~29.398
  real-time). Burned three trace runs as a phantom "start money mismatch";
  the studio's retail baseline was right all along, my CLI traces lacked
  turbo. **Comparison runs must match harness flags, not just RNG.**

### Port (`worldrender.c draw_topbar_icons` / `draw_topbar_text` + the font plumb)

Icons via `sgl_blit_alpha` (RGBA-over-wood, toolbar-style). Text mirrors
retail's exact call order with per-draw SetTextMode; font handle plumbed
from main.c's slot 2 via the new `worldrender_set_topbar_font`. Strings are
the INGAME-entry values of the canonical scenario (trace5: turbo + rng
0xC0FFEE + 1280) — minimap-box fidelity class; the money digits + coin glint
are the expected dynamic residuals on later window frames (f11: diffs
confined to x 1039..1109). Both session sides recaptured (retail baseline
re-pinned under today's P2.cfg); kept-count parity 24/24, verdict exit 0,
host suite green. `sgl.h`'s stale SetTextMode comment fixed (0/1 both left).

### Next session — likely picks

1. **Minimap content** (markers/viewport box from live state) or the
   **minimap inner bevel** (needs user re-OK — touches confirmed-1:1 frame).
2. **CAnimButton anim playback** (stepper RE'd pm42b; would make the coin
   glint + sand flow live; the money odometer #49 is the same family —
   pairs with S3 replay).
3. **V1.1 version-glyph diff** (menu-idle worklist) — small, isolated.
4. **S2 studio depth** (triage cmd, crop-zoom drill, feed-push button) or
   **S3 segtrace replay** (the big engine milestone).
5. **Date/money live formatting** (month-name table + thousands-dots +
   odometer stepper) — when simulation state starts feeding the HUD.

---

## 2026-06-10 (pm42) — detail-square LIP ported: pm40's "runtime-built" verdict overturned — it's `menuroll/AniRolleA.bmp`; CAnimButton RE'd; quirk #48 (the −2/−3 palettized LUT)

Took pm41's pick #1 (panel widgets, starting with the lip). The deferred
"runtime-built keyed surface" turned out to be a **shipped asset pm40's sweep
missed** — the sweep checked the `Pergament*` family but not
`images/menuroll/`.

### The discovery chain

1. `ret 0x4af5e2` sits in a **Ghidra export gap** (`0x4af4eb..0x4af740`) — r2
   `af @ 0x4af4f0` recovers the function; its only data xref is **vtable
   `0x670430` slot +0x9c** (the object model's "full animated draw"), ctor
   `FUN_004af090`, RTTI **`CAnimButton`**. So the lip is drawn by a generic
   INI-built widget, not a bespoke builder.
2. The widget resolves its texture from a **texcol subobject** (`this+0x94`,
   `FUN_004c5870` = `handles[col][frame]`) — i.e. the pixels come from a
   *loaded texture collection*, killing the "built at runtime" theory.
3. `sidemenu.ini`: **`[AnimButton1]` ("menu roll") → `[TEXCOL1]
   FileMask0=images/menuroll/AniRolle*.bmp`, `;Pos=540 338`** — y exactly the
   lip's 338, x = 540+480 = 1020 @1280 (quirk #44 shift). Two frames ship:
   **A = the steady-state lip (260×15, 8-bit palettized, fully opaque —
   matches retail maxAbs 3)**; B = the roll's alternate animation phase.
4. The ±3 residual is a **zero-ambiguity per-value LUT** retail applies to
   palettized texels: `v∈[6,129]→v−2, v∈[130,214]→v−3`; brute-force pins it
   to exactly **`retail = ((v−1)·254)>>8`** → **quirk #48** (mechanism open;
   suspected in the SGL ASSEG palette-upload kernels; the port draws the raw
   palette — same fidelity class as the global 565 gap).

### Port + the one real bug

`worldrender.c draw_detail_lip` now blits the lip (opaque `DrawBitmapRect`)
loaded with **retail's exact TEXCOL call** `sgl_LoadMemoryTexture(name, 3)`
(`FUN_004c58d0` → `FUN_004bca00`; UseAlpha defaults to 1 → flags 3). First
attempt rendered the band **black**: alpha-loaded textures **modulate by the
current constant color**, and a stale non-white value (the port doesn't reset
it between widget draws; retail's CAnimButton::Draw sets `this+0xe8`=white
before every blit) zeroed the texels. Fix = set white before the blit, like
retail. (Loader choice was isolated after: the slot loader also decodes the
BMP fine — the constant color was the whole bug. Kept the retail-call form.)

**Numbers:** lip band meanAbs **2.11** / maxAbs 6 vs retail, stable across all
23 live session frames (port = 565-trunc of the asset; retail = LUT'd asset).
Studio `ingame-panel` recaptured `--only port`; 4× zoom comparison
`runs/menuroll/lip_cmp_zoom4.png` (thresholded diff: **0 px**) + interactive
pair pushed to the feed — **pending user sign-off**, then a
`verified-parity.md` row.

### Also learned / fixed

- **Session-spec artifact:** `ingame-panel`'s port side captures INGAME+0 =
  engine frame 1 — **before the first present** → `frame_00000.png` is black.
  Diff frames 1+ (or shift the window start by 1 in the spec); my first two
  "no change" diffs were this red herring.
- `worldrender.c` keeps the init logger (`g_log`) for widget-load
  diagnostics now.
- Docs: `ingame-ui-frame.md` (lip ✅ + new **§CAnimButton** class RE: Draw
  anatomy, TEXCOL loader + flags formula, the second `0x4af5e2` user),
  `engine-quirks.md` **#48**, panel-map row updated.

### pm42b (same session) — top-bar coin + hourglass AnimButtons ported

Took next-pick #1 immediately. Both `screenGame.ini` `[AnimButton1/2]`
widgets land as static frame-0 alpha composites
(`worldrender.c draw_topbar_buttons`):

- **Coin/money button** — `TexCol=1` (buttons.ini) =
  `images/frames_konto/konto00*.tga`, 30×47 RGBA ×30 glint frames (+hover
  `konto01*` ×25, pressed `0201/0202` per `HoverSet=2 PressedSet=3`),
  `Pos=32 0` → (panel+32, 0). **Pos here is panel-relative** (the lip's
  sidemenu Pos was 800-screen-baseline — different parent view).
- **Hourglass** — `TexCol=2` = `images/frames_sanduhr/sanduhr00*.tga`,
  35×29 RGBA sand-flow frames, `Pos=252 0` → (panel+252, 0).
- **The anim stepper RE'd** (`vtbl+0xf4` = `0x4af600`, another Ghidra-gap
  fn): `frame += round(elapsed/period)` on the virtual clock
  `DAT_006dccf8`, repeat counter `+0xc8`, queued next-program
  `{+0xb8,+0xc0,+0xc4}`, frame count via `FUN_004c5850`. Documented in
  `ingame-ui-frame.md` §CAnimButton for the eventual widget-anim port.
- **Verification:** hourglass = static in retail, compares clean (its band's
  only ≥30 diffs are the *date-text* tail at x≤1248 — text still unported).
  Coin: retail **glints continuously** (steps every ~3 engine frames in the
  session) → static port frame 0 matches retail's glint start (maxAbs 7 @
  session frame 1) and is an **expected dynamic residual** on later frames
  (water-animation policy). Feed: `pm42b · top-bar coin + hourglass`
  (`runs/topbar/topbar_cmp_zoom4.png`) — pending user sign-off.
- **Methodology note:** numeric template-matching of the hourglass against
  the band kept failing because the *wood chrome itself* passes a naive
  gold-color predicate and the date text pollutes the window — the 8× visual
  + in-situ port render settled it immediately. Composite-then-compare in
  situ beats asset-vs-screen matching for small alpha widgets.

What's left in the top bar: the **money/date text** (TopFontID=2,
MoneyUpdateMS=60) and the coin's "10.007" label — the font/text-widget
subsystem, a fresh unit.

### Next session — likely picks

1. **Top-bar money/date TEXT** (the last gap in the top-bar band): the
   engine's font/text widget over chrome A/B — port already loads font
   atlases (main.c font specs), needs the glyph-layout RE + the two strings'
   sources (money = state, date = calendar).
2. **Minimap content** (markers/viewport box from live state) or the
   **minimap inner bevel** (needs user re-OK — touches confirmed-1:1 frame).
3. **CAnimButton anim playback in the port** (the stepper is RE'd —
   would make the coin glint + future widget anims live; pairs with S3).
4. **V1.1 version-glyph diff** (menu-idle worklist) — small, isolated.
5. **S2 studio depth** (triage cmd, crop-zoom drill, feed-push button) or
   **S3 segtrace replay** (the big engine milestone).

---

## 2026-06-10 (pm41) — TRACE STUDIO lands: the openrecet workhorse, ported; two live sessions; new-game scroll MEASURED (47,59)

User directive: bring OpenMare to openrecet's tooling standard with
**trace_studio as the main workhorse** — run retail and port side by side,
flag divergences, keep a live recapturable session the user can scrub.
Done in one session: plan, backend, SPA, two live sessions, and the loop
already caught real findings. Canonical plan: `docs/plans/trace-studio.md`
(phases S1–S4; S1 = this session, complete).

### What landed (commits 4080651..)

- **`tools/trace_studio/` package** (≈1.6k lines, adapted from openrecet):
  model (session **spec** / ops / segments / timeline / session / drill),
  drive (port via run-openmare.sh + grabs collection; retail via
  `frida_capture.run_capture`; **serial** — both targets sweep the same
  `<gamedir>/grabs/`), transport (convert + all-intra ffmpeg encode),
  analysis (label-keyed pixeldiff + **anchor-parity verdict**), edits
  (marks registry → `worklist.md`), record (`--record-input` wrap, recording
  streamed live so recovery is trivial), server (routes table, jobs registry,
  HTTP-Range), CLI (`capture|recapture|drill|serve|apply`).
- **`tools/trace_studio_web/` SPA** (Preact+htm, no build): Filmstrip,
  VideoStage (+box-select crop), DiffRibbon, ScrubBar, DrillBar, JobTray,
  registry-driven MarkBar, Record/Iterate panels, Verdict/State panels.
  TraceEditor deferred to S3 (no editable trace ops yet). Headless-verified:
  node --check ×19, every import path 200, /api/* 200.
- **The v1 trick:** a window `(anchor, start, count, stride)` lowers to
  repeated `--capture-at-anchor ANCHOR+label` on BOTH targets (zero new
  capture machinery); frames are renamed to the openrecet LABEL contract
  (`frame_<label>.png`, label = start + k·stride) so ordinal pairing, the
  diff ribbon, and drill math port unchanged. Sessions keep a `spec.json`
  (the working-trace stand-in until S3 segtrace replay).
- **Engine enablers:** `ANCHOR_CAP_MAX` 8→64; `--render-town` now reports
  `game_mode 10` → the port fires the INGAME anchor (one anchor spec drives
  both targets); `--scroll-cell R,C` scroll-origin override.
- **Tests:** `tools/test_trace_studio_spec.py` (labels/drill/verdict/relabel/
  crop) + `test_trace_studio_session.py` (v2 schema, ported verbatim).

### The two live sessions (runs/trace-studio/)

- **`menu-idle`** — TRUE both-sides-live: idle boot to MAIN_MENU, 24 frames
  @ stride 2. Port cropped to its 800x600 menu content (`port.crop` — the
  port's fixed 1280x1024 secondary is a real drop-in gap vs retail's true
  800x600 menu surface; flag for src). **Findings:** the menu is
  **pixel-exact except 601 px** — the cursor-position delta (known) and a
  **V1.1 version-glyph diff** (NEW, in the session worklist). Verdict clean,
  kept-count 24==24.
- **`ingame-panel`** — THE work-front session (M2 panel widgets): retail
  replays `new_game.jsonl`→INGAME@339 (rng 0xC0FFEE) at 1280x1024; port
  forces the state (`--render-town --scroll-cell 47,59`, FORCED STATE
  surfaced in manifest+verdict). **Scroll measured, not guessed:** phase
  correlation vs this capture → port at 47,59 is **pixel-exact aligned**
  (dx=dy=0; old live hardcode 48 ≈ a nudged view; worldcam derivation 44 —
  still-open provenance, now in save-load.md). **Expected residual:**
  retail's new-game town CONTENT (city wall/houses/stalls — game-state
  instantiation, a real unported layer), water animation, tree drift.
  The right-panel widget region compares cleanly — the session is the
  recapture surface for the panel work.

### The working loop from here

Fix a widget in src/ → `trace_studio.py recapture ingame-panel --only port`
(run-openmare rebuilds; retail capture reused; ~40 s) → user scrubs
`http://127.0.0.1:8781/?session=ingame-panel` → mark/confirm. Serve via
`nix develop --command python3 tools/trace_studio.py serve --session
ingame-panel` (background; kill by port, not pkill).

### Next session — likely picks

1. **Panel widgets through the studio** (the standing M2 front): detail-square
   lip (ret-0x4af5e2 keyed build), top-bar text, minimap content — each fix
   lands as a `--only port` recapture the user confirms in the studio.
2. **V1.1 version-glyph diff** (menu-idle worklist) — small, isolated.
3. **S2 studio depth**: triage command, crop-zoom drill (zoom-3to1 rule),
   feed-push button.
4. **S3 segtrace replay** (the big engine milestone — port-side
   `--input-trace`).

---

## 2026-06-04 (pm40) — THE ALPHA WALL FALLS: CPU source-alpha compositor (`sgl_blit_alpha`); toolbar rendered + user-confirmed

Took pm39's user-selected task — the **SGL-internal source-alpha blit** that four
widgets wait on (cursor, toolbar, minimap bevel, detail lip/shadow) — and landed
it. The decisive RE turn: **there is no lerp kernel to find or call.**

### Why "find the SGL lerp" was a dead end (the ASSEG discovery)

`sgl_DrawBitmapRect`'s worker `FUN_05014740` → `FUN_05014050` doesn't blend
inline; it computes a blend **index** and `switch`es into ~22 tiny kernels
(`FUN_0508d4XX` non-stretch / `FUN_05093XXX` stretch). Those addresses sit in the
SGL DLL's **`ASSEG` PE section** (`0x0508d000..0x0509b000`, perms **`-rwx`**) —
i.e. **runtime-generated code** (a JIT/compiled-sprite blitter emitted for the
live pixel format, which is *exactly* why quirk #22 saw the blend table "keyed on
bpp"). No static decompile, no fixed VA. The index `FUN_05014050` derives for a
32-bit RGBA source caps at *additive* (3) / *modulate* (5) — never a lerp — and
retail's `dst·(1−α)+src·α` runs through the DLL's internal **C2DAnimation** path
(a different generated kernel the EXE never selects). So neither calling nor
statically replicating the kernel is possible.

### The fix — CPU-composite into the secondary (the option §P0 already sanctioned)

`src/sgl_alpha.c` `sgl_blit_alpha(src_tex, sx,sy, dx,dy, w,h)`:
- dest = the SGL active-dest global **`DAT_0506e984`** (read via the new
  `sgl_module_base()`; on Win32 `HMODULE` *is* the base, so RVA `0x6e984`);
- `sgl_LockTexture` source (mode 1, read) + dest (mode 3, read+write — bit 2
  invalidates the cached upload so our CPU writes get presented);
- per pixel `out.rgb = dst.rgb + (src.rgb − dst.rgb)·a/255`, `a = src>>24`
  (straight alpha; channel order irrelevant — src & dst share ARGB). Clipped to
  both surfaces. The secondary is a plain 32-bpp CPU buffer, so this Just Works.

### Validated — the tool-button row (pm39's deferred render)

Wired pm39's toolbar through it (`worldrender.c draw_toolbar`): 6 `menu01.tga`
neutral cells over chrome-D wood, `dy=269`, `dx=panel+33+k·41`, atlas columns
`{224,128,64,0,192,160}`. Grab → feed (`runs/toolbtn/port_toolbar*`). **User
confirmed correct** — glyphs + soft drop-shadows + continuous wood all right (the
in-situ 3× matched; the 5× "border/crop" notes were my comparison framing, not the
render). Added to `verified-parity.md`.

### What changed in the tree

- Code: `src/sgl_alpha.{c,h}` (new compositor), `src/sgl.{c,h}`
  (`sgl_module_base()`), `src/worldrender.c` (`draw_toolbar` + call).
- Docs: `sgl-renderer.md` (new §"blend kernels are runtime-GENERATED"), quirk #22
  (FINAL RESOLUTION note), `ingame-ui-frame.md` (toolbar ✅), `verified-parity.md`
  (new row), this entry. Capture: `runs/toolbtn/port_toolbar*`.

### Title cursor — ✅ also landed + user-confirmed this session

Swapped the cursor's blown-out additive `sgl_DrawBitmapRect` for `sgl_blit_alpha`
(main.c). User confirmed "the cursor looks correct **finally**" — closes the
long-standing blown-white cursor diff (`verified-parity.md`). Two widgets down.

### Detail-square top — ✅ shadow landed 1:1; lip RE'd + deferred

Took the detail-square "top border" (user-selected). The blit trace split it into
two draws, and pm38's "multi-layer alpha composite" guess was **wrong**:
- **Shadow** (260×13 @ y353, `SchattenPergamentrolle.tga`, 32-bit RGBA, ret
  0x440d5b) — the genuine alpha-wall piece. Composited via `sgl_blit_alpha`
  (`worldrender.c draw_detail_lip`); **1:1 vs retail within ±1/channel** (numeric
  diff vs `bbfmt-retail-1280 anchor_INGAME`, rows y353..372). Done.
- **Lip** (260×15 @ y338, ret 0x4af5e2) — the trace shows it's **bpp1 palettized
  (keyed), NOT alpha**, so never the alpha wall. It's a surface the engine
  **builds at runtime**: retail's lip is a dark-light-dark rolled-scroll edge no
  shipped asset reproduces (Pergamentrolle.bmp top = uniformly light; overlay.tga
  = wrong gradient direction; Pergament_Line = wrong width). **Deferred** as a
  keyed-widget task (needs the ret-0x4af5e2 build-path RE); the 15px band stays
  gray rather than ship a wrong-light lip.

### Next

1. **Detail-square lip** — RE the ret-0x4af5e2 runtime build that produces the
   260×15 dark-light-dark keyed surface (independent of the alpha blit).
2. **Minimap inner bevel** — ⚠️ the carved frame border is user-confirmed 1:1
   *opaque*; switching its strips to alpha changes a confirmed element, so
   **re-confirm with the user first** (human-verified-parity rule).

---

## 2026-06-04 (pm39) — TOOL-BUTTON ROW fully RE'd; render deferred on the alpha wall (4 widgets now wait on one SGL blit)

Took pm38's pick #2 — the tool-button row, the last big gap on chrome D — and
**reverse-engineered it end-to-end**. The decode is complete and durable; the
render is **deferred** because it lands squarely on the additive-blit wall
(quirk #22), the same blocker as three other widgets. No code change this
session: shipping it additively would be the visibly-wrong hack pm38 declined
for the detail-square shadow. The win is the RE + a corrected map.

### The decode (from the live blit log, ctx=-1 screen surface)

- **Atlas:** `images/menu01.tga` = `[TEX16037]`, 256×128, `UseAlpha=true`,
  `Count=32` = **8 button columns × 4 state rows**, every cell 32×32. Columns
  (by `sx`, with `textures.ini`'s own `;` labels): Bau(0), Zoom(32),
  Nachrichten(64), NaechsterSpieler(96), Vorlauf(128), Optionen(160),
  StadtVerlassen(192), Schiffsliste(224). Rows (sy 0/32/64/96) = button states.
- **Draw:** 6 cells (all neutral, `sy=0`, 32×32) blit **once at town-load**
  (frame 339 only — a one-time composite like chrome D / the detail square) via
  the **chrome channel `ret 0x4ad829`**, at `dy=269`, `dx=1029..1234` pitch 41 →
  **`dx = panel+33 + k·41`** (panel = screen_w−284). L→R: ShipList, Vorlauf,
  Nachrichten, Bau, StadtVerlassen, Optionen. **Hidden** in single-player: Zoom +
  NaechsterSpieler.
- **Correction:** pm38 guessed the buttons drew via `FUN_00551f70`/dest=-4. They
  do **not** — that path is the **world-space NPC sprites**. The toolbar draws
  straight to screen through the chrome blit loop; it was just missing from the
  earlier *steady-frame* read because it only fires on the town-load frame.

### Why deferred — the alpha wall, quirk #22

The retail zoom (`runs/toolbtn/retail_toolbar_zoom.png`, pushed to the feed)
shows the wood grain running **continuously** behind the icons, each glyph
smaller than its cell and casting a **soft drop-shadow onto the wood** — true
source-alpha compositing. The exposed `sgl_DrawBitmapRect` only does opaque
box-overwrite (→ black boxes over the transparent surround) or additive (→ the
icons' dark outlines/shadows vanish). Quirk #22 already proved **no** exposed
blend yields `dst·(1−α)+src·α` (even the two-pass darken trick). So the toolbar
**joins the title cursor, the minimap inner bevel, and the detail-square
lip/shadow** — **four** widgets now blocked on the single **SGL-DLL internal
source-alpha blit**. That makes the SGL alpha blit the highest-leverage next
move: one RE unblocks all four at once.

### What changed in the tree

- Docs only: `findings/ingame-ui-frame.md` (new §"Tool-button row" with the full
  atlas/positions/states tables + the `FUN_00551f70` correction; panel map +
  deferred-widgets bullet updated), `ROADMAP.md` M2, this entry.
- Capture/feed: `runs/toolbtn/retail_toolbar_zoom.png` (retail icon row ×5);
  pushed to the feed as the deferred-widget reference.

### Next session — likely picks

1. **SGL-internal source-alpha blit (own-device / Inc 5)** — ✅ **USER-SELECTED
   2026-06-04 as the next session's task.** The high-leverage unblock: lands the
   **toolbar + cursor + minimap bevel + detail lip/shadow** all at once. Big
   scope (SGL DLL RE). Boot from `plans/sgl-impl-own-device.md` +
   `findings/sgl-renderer.md`; the `ddraw_Dll.dll` decompile is the
   `openmare-sgl` Ghidra project (functions at `0x05xxxxxx`). The concrete goal:
   implement `dst·(1−α)+src·α` for a 32-bit RGBA source over the secondary
   surface — the lerp the EXE's `sgl_DrawBitmapRect` can't reach (quirk #22). The
   live cursor blit probe `tools/analyze/cursor_blit_probe.py` and the
   `FUN_05014740` worker are the entry points.
2. **Top-bar money / town-name / date text** (`TopFontID=2`, `MoneyUpdateMS=60`)
   + the coin button (30×47 @ (1028,0), ret 0x4af5e2) and hourglass (35×29 @
   (1248,0)). Needs the font-glyph path; the coin/hourglass may also be alpha.
   The one remaining panel widget that *might* be non-alpha (the coin face) —
   check its asset before committing.
3. **32-bit texture path** (M2 #2) — snap the whole render (chrome + terrain)
   from 16-bit 565 to retail's 32-bit at once.
4. Deferred-with-alpha polish bucket (do alongside pick #1): toolbar render,
   detail-square 15px lip + 13px shadow, minimap bevel, title cursor.

Run: `runs/toolbtn/`. Feed: 1 toolbar reference image.

---

## 2026-06-04 (pm38) — carved DETAIL SQUARE ported + the whole panel mapped: the empty town-detail wood panel now fills its band

Took pm37's "other panel widgets" pick and landed the **carved detail square**
— the concentric-wood panel below the minimap that shows when nothing is
selected. It now renders in the drop-in (`--render-town`), turning the last big
gray gap in the right panel into the correct carved-wood square. Port meanAbs
**5.09** vs retail on the carved body (565-quant only; clean 1:1 otherwise).

### The keystone — mapped the *entire* panel composition first

Before touching code, swept the live blit log
(`runs/minimap/build-trace/minimap_blit.jsonl`) for **every** right-panel screen
draw on a steady in-game frame and built the canonical panel-composition table
(now in `findings/ingame-ui-frame.md` §"Panel composition map"). This pinned
exactly which bands the port already draws (chrome A–E + minimap) and which two
are left (the tool-button row + the detail square), and corrected the
ui-frame doc's earlier y-estimates with measured positions.

### The detail square — one opaque blit, town-load-once

The empty detail square is **not** a `GAMESCREEN0` anim. Retail draws it once at
town-load via the generic widget-bg helper `FUN_00440b20` (ret `0x440c3e`): a
single opaque **260×247** blit, src(0,0), no scale, that persists on the
composite surface (live trace: frame 339). Resolved the asset offline by
dimension + visual match — it's **`images/sidemenu/HauptscreenE.bmp`** (260×247),
distinct from root `HauptscreenE.bmp` (246×210, the ship relief base). Confirmed
at meanAbs **6.1** asset-vs-retail-crop before porting, **5.09** port-vs-retail
after.

### Deferred (documented, not hacked)

Two thin strips sit on the square's top edge: a **260×15** parchment-scroll lip
@ y338 (the rolled `Pergamentrolle` top) and a **260×13 alpha shadow**
(`images/sidemenu/SchattenPergamentrolle.tga`) @ y353. Both belong with the
*selected-detail* parchment feature, and the shadow can't be blitted faithfully
yet — SGL's blit is **additive-only** (quirk #22), so it would *brighten* where
it should darken. Porting them with the current blit would be visibly wrong, so
they're left as the documented top-edge residual (the bright line in the diff).

### What changed in the tree

- **`src/worldrender.c`**: `build_chrome` gains piece **F** (the detail square),
  `MAX_CHROME` 5→6, gated on `screen_h > 600` alongside chrome E. Slot 0x45
  (chrome range 0x40–0x45; minimap frame stays at 0x48/0x49). Big comment block
  documents the asset, the one-time-composite mechanism, and the deferred
  strips.
- Docs: `findings/ingame-ui-frame.md` (deferred-widgets section rewritten to
  PORTED + the full panel-composition map table), this entry, `ROADMAP.md` M2
  step.
- Capture/feed: `runs/detailsq/port/` (port grab + the port|retail|diffx3 crop);
  pushed the comparison to the feed.

### Next session — likely picks

1. **User visual-confirm** the pm38 detail square on the feed, then promote it in
   `findings/verified-parity.md` (pending sign-off).
2. **Tool-button row** — the remaining panel gap. Needs the per-button layout RE:
   `[BUTTON0..13]` carry no `Pos=`, so positions come from the `GAMESCREEN0`
   setup code. The buttons go through `FUN_00551f70` (ret `0x551ffb`) but the
   current build trace only caught world-space sprites on that path — a fresh
   panel-scoped capture (or static RE of the screen ctor) is the unblock.
3. **Top-bar money/town/date text** (`TopFontID=2`, `MoneyUpdateMS`) + the coin
   button (30×47 @ (1028,0), ret 0x4af5e2) — needs the font path + live
   game-state values.
4. Deferred detail-square polish: the 15px parchment lip + 13px shadow (with the
   selected-detail parchment feature, once additive-blit alpha is solved with
   the cursor — quirk #22).

Run: `runs/detailsq/port/`. Feed: 1 detail-square comparison.

---

## 2026-06-03 (pm37) — minimap CARVED FRAME ported: the wooden border (anims 59–62) now wraps the minimap

Took pm36's "next pick" #3 — the carved wooden minimap border — and landed it.
The `[GAMESCREEN0]` `*RandKarte=59..62` anims now draw around the minimap, so the
panel widget reads as a framed minimap instead of a bare colorized rectangle.
This is a static asset-driven unit in the shape of the pm28 chrome, and it
closes out the minimap's *appearance* (terrain from pm36 + frame now).

### The resolution — anim → atlas → bitmap

Resolved the four `*RandKarte` anim IDs offline through the extracted configs
(`runs/ui-frame/scripts/{screenGame,textures}.ini`, CRLF — strip `\r` before
grepping):

- `LinkerRandKarte=59`/`RechterRandKarte=60` → `[ANIM59/60]` → `Frame0=20 …` →
  **TEX20 = `images/Hauptscreen_RahmenHoch.tga`**, a **19×204 two-subframe**
  atlas (left = src(0,0) 9×204, right = src(9,0) 10×204).
- `ObererRandKarte=61`/`UntererRandKarte=62` → `[ANIM61/62]` → `Frame0=21 …` →
  **TEX21 = `images/Hauptscreen_RahmenQuer.tga`** (260×23: top = src(0,0) 260×11,
  bottom = src(0,11) 260×12).

The frame outer box is a **fixed 260×227 rect at (panel+24, 42)** wrapping the
minimap composite — resolution-independent off `panel = screen_w−284`. Confirmed
against the retail @1280 positions in `findings/ingame-minimap.md`.

### The alpha wall (no new RE, but it bounds the result)

Both TGAs are `UseAlpha=true` with a ~26% soft-alpha bevel on the inner edge
(extracted + measured: 74% opaque, 26% partial, **0% fully transparent**). But
`sgl_DrawBitmapRect` has no source-alpha lerp — it's additive-only (quirk #22,
the title-cursor wall). So the port blits the wood **opaque**: a crisp carved
edge vs retail's soft fade. With 0% fully-transparent texels there are no corner
under-RGB artifacts, and at a 9px strip the bevel diff is barely perceptible. A
1:1 frame needs the SGL-DLL internal alpha blit (deferred with the cursor).

### What changed in the tree

- **`src/minimap.c`**: new static `draw_frame(panel)` — lazily loads the two
  atlas TGAs (slots 0x48/0x49, `sgl_SetArchive(g_container)` bracket, cached) and
  blits the four edge strips with `sgl_DrawBitmapRect` (subframe src offsets),
  white `SetConstantColor`, called last in `minimap_draw` so it overlays the
  composite + viewport box. `minimap_build` now stashes `container` in a static
  for the loads; `minimap_shutdown` drops the cached handles.
- Docs: `findings/ingame-minimap.md` (frame section → ✅ PORTED + anim→tex table
  + port notes), this entry, `ROADMAP.md` M2 minimap step.
- Capture/feed: `runs/minimap/frame-port/` (port grab @ frame 60 + the
  port|retail|diffx3 crop); pushed the comparison to the feed.

### Next session — likely picks

1. **User visual-confirm** the pm36 terrain + pm37 frame on the feed, then
   promote the minimap rows in `findings/verified-parity.md` (pending sign-off).
2. **Other panel widgets** (the tile-type/frame unblock doesn't touch these):
   the **tool-button row** (`[BUTTON*]`/`AnimButton*`, draw routine `0x551ffb`
   already captured via `--minimap-trace`) and the **carved detail square**
   (`0x440c3e`) — both ini-driven like pm28 chrome.
3. **Top-bar money/town/date text** (`TopFontID=2`, `MoneyUpdateMS`) — needs the
   font path (already have `sgl_DrawText`) + live game-state values.
4. Deferred minimap polish: the `.aim` detail overlay (open render-context
   timing) + the viewport-box generalization (derive from live camera, not the
   hardcoded town-0 box) + the colored sim markers (live object list).

Run: `runs/minimap/frame-port/`. Feed: 1 minimap-frame comparison.

---

## 2026-06-03 (pm36) — minimap TERRAIN colorizer PORTED: `FUN_0059ca00` lands the green, structurally 1:1 with retail

Took pm35's "next pick" — port `FUN_0059ca00` — and landed it. The minimap now
renders real green terrain (roads, water, land masses, harbour, the ship dock)
that **structurally matches retail 1:1**, via a faithful CPU per-cell colorizer
over the two `.town` layers. The lingering per-pixel delta (mean-abs 22.3 over
the panel) is the documented deferrals — retail's `.aim` texture mottling, the
colored sim markers, and the wooden frame border — not a terrain error (port
mean RGB `[75,120,66]` vs retail `[83,118,64]`, both green-dominant).

### The keystone RE — `vtable[0x50]()` == the `.let` param (resolves the shared blocker)

pm35 flagged the colorizer's one unknown: `objtable[cell]->vtable[0x50]()`, the
terrain-type code, whose backing table `save-load.md` had marked **"loader
unidentified — the next RE target before real terrain can draw."** Resolved it
fully offline:

- `vtable[0x50]` for the terrain sprite class (`FUN_00552820`, vtable `0x673ec8`)
  is `FUN_00552ad0` = **`return *(byte*)(this-0xf)`** — a stored class byte. The
  cliff (`0x676ab0`) and tree (`FUN_00582f20`, which calls the base ctor) classes
  **share the same slot** — it's inherited.
- That byte is the **sprite-class `param`** the factory `FUN_0054f7e0(param,…)`
  dispatches on — which is exactly the **`.let` header @ offset 4** that
  `tools/analyze/tile_table.py` (and `worldrender.c`'s `parse_let`) already read.
- Decisive cross-check: mapping the params present in `0.town`
  (14/15/16/17/20/23/24/26/28/40) through the `FUN_0059ca00` switch gives
  water 14→blue, trees 20→dark-green, roads 16/23/24→tan, grass 40→default-green,
  param 15→passthrough — every case lands a sensible terrain color, and the
  render matches retail. So **`tile_type == .let param`**, no live-object table
  needed. This also unblocks the **main-view** terrain taxonomy (same `vtable[0x50]`
  table — see save-load.md update).

### What changed in the tree

- **`src/worldrender.{c,h}`**: `parse_let` now keeps `.let@4` as `param` (+ a
  `valid` flag); new export **`worldrender_tile_type(tile)`** → the type code
  (-1 if no descriptor). worldrender's tile table **is** the engine objtable
  (`this+0x98`), so this is the faithful `vtable[0x50]` accessor.
- **`src/minimap.{c,h}`**: rewrote `minimap_build` as the `FUN_0059ca00` port —
  create a **flag-0 32-bit** display surface (was wrongly 8-bit `0x5000010`),
  `Lock`, pre-clear to sea, CPU-colorize **both** `.town` layers with the
  transcribed type→ARGB switch (the iso diamond 2px/col + odd/even stagger),
  `Unlock`. Surface bpp inferred at lock-time (32/16/8). Dropped the `.aim`
  stretch+LUT placeholder (its work→display GPU blit can't run outside a render
  context — the abandoned pm34/35 path). Signature gained `layer0/layer1` +
  `tile_type` fn.
- **`src/main.c`**: `minimap_build_once` now runs `worldrender_init` first
  (idempotent) and passes `g_world.town.layer[0/1]` + `worldrender_tile_type`.
- Docs: `findings/ingame-minimap.md` §pm36, `findings/save-load.md` (vtable[0x50]
  resolution), `findings/engine-quirks.md`, `ROADMAP.md` M2 minimap step.
- Capture/feed: `runs/minimap/port-colorize/` (`minimap_build: 257x226
  colorized bpp=4`); pushed port-vs-retail minimap crop to the feed.

### Next session — likely picks

1. **User visual-confirm** the terrain match on the feed, then promote the
   minimap-terrain row in `findings/verified-parity.md` (pending sign-off).
2. **`.aim` detail overlay** — port the middle stretch+LUT+work→display blit so
   the harbour-water texture mottling matches (needs the blit to run with the
   right RT bound / inside a render context — the open timing problem).
3. **Minimap frame chrome** (the carved wooden border, anims 59–62) + the
   **viewport box** generalization (derive from live camera, not the hardcoded
   town-0 deltas).
4. Or pivot to the **other panel widgets** (tool-button row, top-bar text) — the
   tile-type unblock doesn't touch those; they're ini-driven like the pm28 chrome.

Run: `runs/minimap/port-colorize/`. Feed: 1 minimap comparison.

---

## 2026-06-03 (pm35) — minimap TERRAIN renderer found: `FUN_0059ca00`, a CPU per-cell colorizer (corrects pm34's internal attribution)

Picked pm34's "next session pick #1" — land the minimap green in the port via
the two-surface `.aim` build (working `0x5000010` → LUT → blit to a flag-0
display surface). **Implementing it disproved the model it rests on.** The
two-surface blit left the panel **black** (the work→display `DrawBitmapRect`
between offscreen surfaces doesn't flush outside a render context), which sent
me back to the build's own decompile — and that revealed the real terrain
renderer pm34/pm32/pm33 all missed.

### The finding — `FUN_0059ceb0` (build) calls `FUN_0059ca00` twice

`docs/decompiled/by-address/59ceb0.c` lines 31 + 54 bracket the `.aim`
stretch+LUT+blit (the part `src/minimap.c` reproduces) with two calls to
**`FUN_0059ca00`**, which is the actual minimap terrain renderer
(`docs/decompiled/by-address/59ca00.c`):

- **CPU per-grid-cell colorizer.** Locks the display surface
  `LockTexture(this+0x94, …)` — and `this+0x94` **is** `this[0x25]`, the build's
  displayed surface (`0x25*4 = 0x94`). Walks `DAT_006e51ac` grid (`+0xc318` rows
  × `+0xc314` cols, **2 px/col** = the `(grid_w*2+1)×grid_h` surface), reading
  one of the **two `.town` tile layers** (`+0xc308 + param_1*4`). Per cell:
  `objtable[cellval]->vtable[0x50]()` → terrain-type code `0x00–0x69` → ~106-case
  `switch` → fixed ARGB color (default `0xFF5A832D` green, `0xe`→`0xFF226192`
  water; `0x2a–0x69` via `FUN_005303c0`'s `0x650`-stride record table). Pokes
  `*p = color`; cells with layer value `0` are skipped. The **green terrain is
  this**, not the `.aim`.
- **Reconciles pm34, doesn't contradict it.** pm34's draw-census found "0 draws
  to the surface" because `FUN_0059ca00` writes by **CPU `Lock`+poke**, not a
  draw/blit export — the census never instrumented that path. pm34's "static,
  built once, green at f337" still holds (the colorize is part of that one-time
  build). The user-verified parity row (captured built surface == on-screen
  minimap) is **unaffected** — it confirmed the build's *output*, which includes
  this terrain.

### What changed in the tree

- **Reverted** the two-surface `.aim` change in `src/minimap.c` (it regressed
  the panel to black and was built on the wrong model). Refreshed the file
  header to state it renders only the `.aim` **overlay** (a placeholder) and
  that `FUN_0059ca00` is the terrain TODO.
- Docs: `findings/ingame-minimap.md` §pm35 (full writeup + reconciliation),
  `findings/verified-parity.md` (refined the minimap row's note — row still
  valid), `ROADMAP.md` M2 minimap step.

### Next session — likely pick

Port `FUN_0059ca00`: the one remaining unknown is the **tile→terrain-type
accessor** `objtable[cellval]->vtable[0x50]()` (the tile taxonomy the main-view
rasterizer `FUN_00586550` also uses) and `FUN_005303c0`'s record table; the two
grid layers are already loaded. Resolve the type code per tile from port-side
data, transcribe the color `switch`, CPU-colorize both layers into the display
surface, then composite via the existing `minimap_draw`. Verify the
`--render-town` minimap crop vs retail `anchor_INGAME` panel `(1021,42)+257×226`
on the feed.

Run: `runs/minimap/port-2/` (the black two-surface capture that triggered the
re-RE).

---

## 2026-06-03 (pm34) — minimap mechanism RE-RESOLVED: a STATIC town-load build product, NOT a live render (corrects pm33 + pm32)

Took pm33's "next thread" — trace the live SGL 3D world→minimap render — and in
the course of instrumenting it **disproved the premise**: there is no live
render. The minimap **terrain** is built **once** at town-load (`FUN_0059ceb0`)
and is **static** for the whole town session. pm33's "in-place GPU re-render
every frame" and pm32's "second green surface swapped in" are both wrong. A
clean, heavily-evidenced RE correction that makes the port far more tractable
(no SGL 3D renderer to reverse).

### What landed (harness — `tools/frida/openmare-agent.js`, gated by `--minimap-watch`)

- **SGL 3D-draw census**: hooks 23 SGL draw/blit/copy exports at their resolved
  DLL fn-pointers (installed at the build hook, when the DLL is loaded), gated
  three ways — active **clipper** == minimap clipper, **any arg** == the minimap
  surface or an inner pointer of its struct, or `SetRenderDest`==minimap. Plus an
  **active-clipper tracker** (dumps each clipper's 0x70 struct) and a **surface-
  struct dump** (collects inner D3D/DDraw pointers for arg-matching). Frida can't
  trampoline 1-byte stubs (`sgl_Begin3D`/`Finish3D`) — wrapped each attach in
  try/catch so one un-hookable export doesn't abort the install.
- **Green-flip mean-color sampler**: Locks `widget+0x94` at each
  `fn_end_of_frame`, 16×16 grid mean RGB, logs on change — pins *when* the
  surface goes green. New event kinds: `mm3d` / `mmclip` / `mmsurf` / `mmcolor`.

### The finding (corrects pm33 + pm32) — see `findings/ingame-minimap.md` §pm34

1. **Green at frame 337, never changes** (sampler: one event, `rgb=[70,118,67]`,
   0 changes through f400).
2. **Zero draws to the surface** across f337–400 (23-fn census, all 3 gates) —
   and 0 from the 2D thunks (31k blits/frame all hit the **main** RT, a
   different surface).
3. **Static surface == on-screen minimap**: mean-abs-diff **8.86**, 85.5 % px
   identical; the 11.8 % big-diff pixels are the box + markers the panel adds
   (matches pm32's own 8.9). Pushed `display+0x94 vs on-screen panel` to the feed.
4. **Build decompile** (`FUN_0059ceb0`): stretch `.aim` → working (`0x5000010`)
   → CPU LUT-recolor → **blit working→display (flag 0)**. The **working→display
   blit is the tan→green step** (the `0x5000010` format's palette applied on
   blit-out). Fires once at town-load.

### Port gap (precise)

`src/minimap.c` allocates the displayed surface with flag `0x5000010`
(`SRC_FLAGS`) and stretches+LUTs into it directly, **skipping** the
working→display blit — so it composites the **tan** working surface. Fix: mirror
`FUN_0059ceb0` — working (`0x5000010`) + separate display (flag **0**) +
`DrawBitmapRect(working→display)`. **Known blocker** (already noted in the file):
a prior two-surface attempt had the work→display blit land **all-zero** while the
per-frame `Begin3D` 3D target was held — the blit must run with the right RT
bound / outside `Begin3D`.

### Next session — likely picks

1. **Land the minimap green in the port**: implement the two-surface build in
   `src/minimap.c` (working `0x5000010` + display flag 0 + work→disp blit),
   solving the all-zero/`Begin3D`-target timing. Verify via a `--render-town`
   drop-in capture → port-vs-retail panel diff to the feed (target the 8.86
   terrain match, then add box; markers need the live sim object list).
2. If the work→disp blit stays stubborn, fall back to reading the build's
   green output offline and baking it, but prefer the faithful SGL path.
3. Then the **other dynamic panel widgets** (tool-button row, top-bar
   money/town/date text) — tractable, ini-driven, like the pm28 static chrome.

Runs: `runs/minimap/{greenflip,3d-census2..7}/`. Feed: 2 minimap visuals.

---

## 2026-06-03 (pm33) — minimap mechanism RESOLVED: in-place GPU re-render of the SAME surface (no swap); real renderer = SGL DLL 3D path

Took pm32's open thread ("find the live terrain→minimap renderer + where
`this+0x94` is reassigned"). Built a hardware-watchpoint probe and **answered it
— while disproving pm32's reassignment guess.** No new port code; a clean,
well-evidenced RE correction that redirects the port toward the right target.

### What landed (harness)

- **`--minimap-watch`** (`tools/frida_capture.py` + `openmare-agent.js`): arms a
  **hardware watchpoint** (frida-17 per-thread `setHardwareWatchpoint`, resolved
  at runtime — the old static `Thread.setHardwareWatchpoint` is gone) on the live
  minimap widget. Two modes proved out: watch `+0x94` (the display-surface
  pointer) and watch a **pixel byte inside** the surface's locked buffer. Plus
  `mmdestbt` (backtrace when the minimap surface is bound as render dest) and
  `mmkids` (enumerate a container-view's child draw fns). All gated, one-shot-ish.

### The finding (corrects pm32) — see `findings/ingame-minimap.md` §pm33

1. **`+0x94` is never reassigned** — HW write-watchpoint = **0 hits / 2377
   frames**. The build's `this[0x25]` pointer == the steady-state composite's
   `src94`. pm32's "second green surface swapped in" is **wrong**.
2. **Teal→green is a GPU render, not a CPU write** — HW watchpoint on a *pixel
   byte* of the surface = **0 hits**, yet the surface Locks back **green**
   (mean RGB 71/117/65) at f380. SGL `Lock` does a GPU→sysmem readback; the
   green lives in the GPU render target.
3. **The surface is bound as render target 4×/frame** (dest `-1/-3/-4` → the
   minimap surface) from `FUN_004b58c0` (`0x4b5a38`), `FUN_004285c0`
   (`0x428c04`), `FUN_004ad680` (`0x4ad86c`), `FUN_004b8ff0` (`0x4b9022`) — then
   drawn via the **SGL DLL 3D path** (`0x05xxxxxx`), **no 2D blit thunks**. So
   the real minimap is a **downscaled live SGL world render** into the widget's
   own surface, ~4 passes. `FUN_004b58c0` is the generic container-view render
   dispatcher (bind dest → child `vtable[0x9c]` draws → `vtable[0xdc]` present).
4. **Separate from the main view**: the main RT takes 37 879 tile blits/frame
   (`FUN_00586550` family); the minimap surface takes **zero** — it's its own
   small SGL render, not a downscale-copy.

Pushed the green render target (257×226, 3× zoom) to the feed: *"Minimap live
render target (retail, f380) — the GREEN surface we must reproduce."*

### Next

- **Trace the SGL DLL** (`openmare-sgl`, `0x05xxxxxx`) render-to-target +
  draw-primitive reached from `FUN_004b58c0`/`FUN_004285c0` to recover the
  terrain geometry submission into the minimap RT — that's the live downscaled
  world renderer to port. `--minimap-watch` probes are in place.
- The placeholder port (`src/minimap.c`) + composite/box/marker geometry stay
  1:1 and drop in once the real source renders.

Runs: `runs/minimap/{watch-94b,watch-pix,early335,destbt,kids,kids2}/`.

## 2026-06-03 (pm32) — minimap PORTED (build pipeline, byte-exact) → reveals pm30/pm31 source was the LOADING PLACEHOLDER, not the real minimap

Took pm31's next-pick #1 ("port the minimap, now fully de-risked"). Ported the
documented build+draw, then **byte-level-verified against retail** — which
proved the documented pipeline only paints the loading placeholder. A clean,
well-evidenced RE correction; the port is the correct foundation.

### What landed

- **`src/minimap.c` / `.h`** — faithful port of the build `FUN_0059ceb0`
  (load `iso/towns/<town>.aim` → `sgl_StretchBitmapRect` 272×155 → 257×226 into
  a lockable 32-bit surface → recolor every byte through the live-dumped LUT)
  and the draw `FUN_0059c590` (composite to panel (1021,42)/257×226 + gray
  viewport box (1139,90)–(1199,180)). Wired into `--render-town`
  (`render_town_dev` draws it; `minimap_build_once` builds it **before** the
  Begin3D bracket — vidmem-offscreen blits land all-zero inside it). New SGL
  typedefs (`sgl_CreateMemoryTexture`/`FreeMemoryTexture`/`GetTextureInfo`/
  `LockTexture`/`UnlockTexture`/`ChangeTextureFlags`) in `sgl.h`.
- **Live LUT capture** — the 256-entry recolor LUT (`minimap_widget+0xc4`) is
  runtime-built (not in the EXE image); dumped via the new `--minimap-trace`
  probe `mmlut` (`runs/minimap/lut-dump/minimap_lut.bin`) and baked into
  `MINIMAP_LUT`. It's a **contrast-compression tone curve** (+ alpha 255→172),
  not a teal→green recolor.
- **New harness probes** (`tools/frida/openmare-agent.js` + `frida_capture.py`,
  all under `--minimap-trace`): `mmlut` (LUT + widget fields), `mmlock` (build
  working-surface pitch/bpp), `mmwork` (full pre-LUT work surface blob),
  `mmdraw` (live draw-time fields), `mmdispsurf` (NativeFunction-locks the live
  composite source `this+0x94` and dumps its pixels).

### The finding (corrects pm30/pm31) — see `findings/ingame-minimap.md` §CORRECTION

The build fires **once** (f337) from the `.aim` and produces a **blurry teal**
surface. Our port reproduces it **byte-for-byte** (post-LUT mean-abs-diff
**0.0** vs retail's `mmwork` dump). But retail's **steady-state** displayed
surface (`this+0x94` @ f380, `mmdispsurf`) is a **sharp green opaque** render
that matches the on-screen minimap (diff **8.9**) and differs from the
placeholder by **~39**; the overlay slot `+0xc0` is 0. So `this+0x94` is
**reassigned** to a green surface after the build — the real minimap is a
**live downscaled terrain render** (pm29's model, wrongly discarded by pm30).
Same landmass shape confirms it's the same world rendered properly (with roads/
walls/buildings). 3-way visual ("placeholder | retail | real surface") on the
feed.

### Next

1. **Find the live terrain→minimap renderer** + where `this+0x94` is swapped.
   Lead: nothing draws into the *build's* `g_disp` after f337 (trace-verified),
   so a second surface is created+rendered elsewhere and assigned in. The
   `--minimap-trace` probes are in place to chase it.
2. Once the real source renders, the port's composite/box/geometry (all
   correct + 1:1) drop straight in; then markers (live sim object list) + the
   carved frame border (anims 59–62).

Runs: `runs/minimap/{lut-dump,work-dump,dispsurf,draw-probe,late-build,port-final}/`.

## 2026-06-03 (pm31) — minimap source hop CLOSED: `grid[+0xc32c]` = loaded asset `iso\towns\<idx>.aim` (272×155 RGB888), not a rasterizer

Picked up pm30's one remaining open ("what fills the 272×155 minimap-source
surface `grid[+0xc32c]` — authored asset or non-blit rasterizer?") and **closed
it: it's a loaded per-town asset, `iso\towns\<idx>.aim`.** Triple-confirmed
(static RE + live trace + byte decode).

### What landed

- **Static RE — the producer is `FUN_0058f1b0`** (the *only* writer of
  `grid[+0xc32c]`; the build `FUN_0059ceb0` only reads it). It frees any prior
  surface, sprintf's a per-town filename, and loads it via the SGL texture
  loader `FUN_004bb5c0` (`jmp [0x6da990]`, flags `0x5000010`):
  - normal `%s\%u.%s` → `<base>\<townidx>.<ext>`;
  - **seasonal** `%s\%u_Winter_%u.%s` → `<base>\<townidx>_Winter_<season>.<ext>`
    (season `grid+0x504`, fall back season→…→0) — a *filename* variant, which is
    itself proof it's a file load, not a render;
  - no-town sentinel `0xff` uses a different computed name; town id is remapped
    through `DAT_006de4e0` (quirk #39). Base path `grid+0x4c4` = same `iso\towns`
    dir as the `.town`/`.spawn`/`.nodes` readers; extension `grid+0x4a8` = `aim`.
- **Live trace — exact filename.** Extended `--minimap-trace` with a source
  probe (`tools/frida/openmare-agent.js`: hook `FUN_004bb5c0`, filter to a return
  addr inside the producer `FUN_0058f1b0`, capture arg0 = filename + the returned
  surface). New event `kind:"mmsrc"` in `frida_capture.py` (prints + logs).
  Caught **`iso\towns\0.aim`** at town-load (frame 337), flags `0x5000010`,
  valid surface — town 0, no-winter. (`runs/minimap/source-trace/`.)
- **Byte decode — confirms size + format.** `iso\towns\0.aim` (in
  `p2arch0_eng.cpr`, 126 539 B) = `AIM\0` magic + 59-byte header + **272×155×3 =
  126 480 B uncompressed RGB888** (AIM *NoAlpha*: `width1*3==width2`,
  `272*3=816`; no palette). **272×155 = the live source-surface size, exactly.**
  Rows are bottom-up. Decoded offline with no AIM.dll (skip `filesize−W*H*3`
  header, read R,G,B) → `runs/minimap/source-trace/town0_aim.bmp`; it's a
  recognizable iso town overview (teal water, tan coastline, green vegetation) —
  pm29's "the iso look lives *inside* the source" confirmed.
- **Feed:** pushed `town0_source_vs_retail.png` (raw 0.aim │ engine-stretch
  257×226 pre-LUT │ retail minimap post-LUT) + the 4× raw decode. Colors differ
  *only* by the build's `this+0xc4` LUT recolor (`*p=lut[*p]` on an 8-bit working
  surface); the source identity is proven by the trace, not by color-match.

### Learned / open

- The minimap palette is **LUT output**, not source RGB — the build stretches
  the 272×155 RGB888 source into an `0x5000010` 8-bit surface and remaps every
  byte through the 256-entry LUT at `minimap+0xc4`. Reproducing that recolor
  bit-exact is a **port** task (needs the live LUT dump + the SGL 32→8
  quantization), not part of closing the hop.
- `iso\towns\<idx>.aim` is a **shared low-res world overview**: the main view
  also stretches from a 272×155 surface (16× up, `FUN_00586550`).
- src/ already loads `.aim` via `sgl_LoadTexture`/`sgl_LoadMemoryTexture`
  (`src/main.c` fonts/atlas) — the port can reuse that path directly.

### Next session — likely picks (M2 dynamic widgets)

1. **Port the minimap** (now fully de-risked): load `iso\towns\<town>.aim`,
   stretch→257×226, recolor (grab the live `minimap+0xc4` LUT + the SGL 32→8
   quant), composite to panel (1021,42), draw viewport box + `DAT_006e2d50`
   markers; port|retail|diff atlas → feed. (`findings/ingame-minimap.md` §Next.)
2. **Tool-button row / detail square** — the other two panel bands; their draw
   routines are already in `runs/minimap/blit-trace/minimap_blit.jsonl`
   (`0x551ffb` button-icon blitter, `0x440c3e/0x440d5b` detail-square).
3. Carry-overs: **32-bit 565→888**; **scroll-row 44↔48 reconcile**; then the
   **sim-object render layer** (buildings/ships/NPCs).

Tooling this session: `tools/frida_capture.py --minimap-trace` (+ the new
`mmsrc` source probe); `tools/extract/cpr.py` (extract `0.aim`); artifacts in
`runs/minimap/source-trace/`.

## 2026-06-03 (pm30) — minimap display pipeline RE'd live: build/draw functions, sizes, projection + viewport box all pinned (geometry CONFIRMED; one source-bitmap hop left)

Picked up pm29's next-pick #1 (find the minimap builder live) and **fully
decoded the minimap display pipeline** from a new Frida trace — the two engine
functions, surface sizes, panel position, marker projection, and viewport box,
all visually confirmed against retail (user sign-off: "structurally correct").

### What landed (`376c274`)

- **New harness lever `--minimap-trace`** (`tools/frida_capture.py` +
  `openmare-agent.js` `installMinimapBlitTrace`): hooks the five EXE-side SGL
  panel-compose thunks (`DrawBitmapRect`/`StretchBitmapRect`/`FillSolidRect`/
  `SetRenderSource`/`SetRenderDest`) and logs every blit/fill landing in the
  right panel (or into an offscreen RT) while in-game, each carrying its
  **issuing EXE return address** + bound source surface →
  `runs/.../minimap_blit.jsonl`. `--minimap-trace-from-frame N` opens the
  window early to catch the town-load build (which runs before `game_mode==10`).
  The return addresses pinned the functions directly — no static xref hunt.
- **Build = `FUN_0059ceb0`** (once, town-load): stretch a **272×155** source
  surface (`grid[+0xc32c]`) → `(grid_w*2+1)×grid_h` = **257×226** (grid is
  128×226), recolor through a **256-byte LUT** baked in the widget object
  (`this+0xc4`, `*p=lut[*p]`), copy 1:1 → displayed surface. So the minimap
  size is **grid-derived** and its palette is **LUT output** — NOT a live
  per-tile iso walk. **This corrects pm29's mechanism claim** (the iso *look*
  lives inside the 272×155 source; the display path does no per-tile walk).
- **Draw = `FUN_0059c590`** (per frame): composite 257×226 → panel **(1021,42)**;
  viewport box **61×91 @ (1139,90)** gray `0x646464` (4× `FUN_004bd680` lines);
  per-town/ship **3×3 markers** from the `DAT_006e2d50` object list, projected
  **rectilinearly** (`mx≈panel_x+2·col`, `my≈panel_y+row`).
- **Visual confirm**: `tools/analyze/minimap_annotate.py` overlays the decoded
  rects/markers on retail `anchor_INGAME` (`runs/minimap/mm_decoded_annot.png`,
  pushed to feed) — every element lands on the real features. **Resolves the
  carved-frame "204 vs 136" puzzle** (interior is 204 tall).
- Full writeup: `findings/ingame-minimap.md` (rewritten, supersedes pm29);
  quirk #45; widget object layout table (off `this`: +0x94 src, +0x98/9c dst,
  +0xa4/a8 size, +0xac..b8 box corners, +0xc4 LUT, +0x25 surface).

### Learned / open

- **The one open hop:** `grid[+0xc32c]` (272×155, 32-bit) — the minimap's
  source — is **never a blit dest nor a `SetRenderDest` target** in the whole
  capture, so it's filled by a non-blit path: either a **loaded asset** (the
  fixed Hansa sea-map; named `[SEAMAP0] BGTexFile=images/hauptscreene.bmp`, but
  the extracted `HauptscreenE.bmp` is 246×210 8-bit, *not* 272×155 — so a
  different/derived surface) **or** a direct lock+write / 3D render (which would
  be pm29's live iso walk, one level down).
- Curiosity: the **main view** also stretches from a 272×155 surface (16× up,
  `FUN_00586550` family) → 272×155 may be a **shared low-res world overview**.

### Next session — likely picks (M2 dynamic widgets)

1. **Close the minimap source hop** — hook the SGL surface lock/create
   (`FUN_004bb2a0` alloc, or the lock in `FUN_0059ceb0`) / watch writes to the
   surface bound at `grid[+0xc32c]` in the town-load window. Confirms asset vs
   rasterizer + the per-tile color source. Then **port the minimap**: derive/grab
   the 272×155 source for town 0, apply the `this+0xc4` LUT, stretch→257×226,
   render into the panel at (1021,42) + viewport box + markers; port|retail|diff
   atlas to the feed for sign-off. (`findings/ingame-minimap.md`.)
2. **Tool-button row / detail square** — the other two panel bands. The blit
   trace already captured their draw routines (e.g. `0x551ffb` = button-icon
   blitter at dst ~ (986+,…), `0x440c3e/0x440d5b` = detail-square): mine
   `runs/minimap/blit-trace/minimap_blit.jsonl` for them next.
3. Carry-overs: **32-bit 565→888**; **scroll-row 44↔48 reconcile**; then the
   **sim-object render layer** (buildings/ships/NPCs).

Tooling this session: `tools/frida_capture.py --minimap-trace[-from-frame]`,
`tools/analyze/minimap_annotate.py`; artifacts in `runs/minimap/blit-trace/`,
`runs/minimap/build-trace/`.

## 2026-06-03 (pm29) — minimap RE survey: it's an iso-flattened downscaled terrain render (projection CONFIRMED; geometry/builder pinned to a follow-up)

Started M2's dynamic panel widgets (pm28 next-pick #1) with the **minimap** —
the most prominent gray band in the port's panel. This session is an RE survey,
not a port: it establishes *what the minimap is* and de-risks the eventual
render, stopping at a clean point before the live-trace + C-port phase.

### What landed (`docs/findings/ingame-minimap.md`)

- **Projection CONFIRMED — iso-flattened, downscaled terrain.** The panel
  minimap is the same `.town` layer-0 grid the main view renders, in the same
  isometric projection, scaled down — **not** a north-up top-down grid. Proven
  offline: rendered town 0 with `town_preview.py` (which uses `FUN_00590f30`'s
  exact iso walk), scaled it into the minimap band, and stacked it under the
  retail crop — the coastline, the water inlet right of the town, the gray town
  cluster, and the zig-zag roads all correspond (`runs/minimap/mm_compare.png`,
  `minimap_proj_cmp.png`). The axis-aligned viewport box is consistent with
  iso/screen space, not a top-down diamond.
- **Mapped the three dynamic panel bands**: minimap (top), tool-button row
  (~9 icons), carved detail square (`runs/minimap/panel_upper.png`).
- **Carved frame = karte-border anims 59–62** (`LinkerRandKarte`/`RechterRand`/
  `Oberer`/`Unterer` in `[GAMESCREEN0]`): 9×204 / 10×204 / 260×11 / 260×12. The
  260 width matches the measured map-content width; the 204 height does not
  match the ~136 content height (letterbox or baseline override — open).
- **Sampled the minimap palette** (water #2b7ebe / coast #004841 / land
  #1c5d19/#3d591f / road tan / town #39342d); the blended gradients say it's a
  downscale of a per-tile-colored buffer, not flat fills. Offline prototype
  (`runs/minimap/mm_proto.png`) reproduces the retail *look*.

### Learned / open

- The projection is right but the **scale/crop/centering differ** from a
  fit-to-box render (retail shows more water to the north, shorter vertical
  extent). Working hypothesis: **fixed pixels-per-tile, centred on the town
  centre (row 67/col 74), cropped to the band** — not fit-the-whole-grid. The
  builder function settles this *and* the exact per-tile color source.
- Decided **not** to guess the geometry into C. The authoritative path is a
  live trace of the EXE function that fills the minimap texture (static hunting
  is ≈56 fns referencing both grid dims — too broad). That's a fresh,
  clean-session effort.

### Next session — likely picks (M2 dynamic widgets, minimap first)

1. **Find the minimap builder fn live** — in-game, hook the write to the small
   (~260×136) minimap surface (texture lock / `UpdateSurface`, or writes keyed
   off world grid `DAT_006e51ac+0xc308`). Nails pixels-per-tile + centre/crop,
   the per-tile→color map, update cadence, and the viewport-box rule. Then
   port: offline-validated recipe → `src/` renderer into the panel band →
   port|retail|diff atlas to the feed for sign-off. (`findings/ingame-minimap.md`.)
2. **Tool-button row / detail square** — the other two panel bands, once the
   minimap path proves out the dynamic-widget integration.
3. Carry-overs: **32-bit 565→888** (early-boot AIM-decode trace,
   `findings/render-565-quantization.md`); **scroll-row 44↔48 reconcile**;
   then the **sim-object render layer** (buildings/ships/NPCs).

Tooling this session: reused `tools/analyze/town_preview.py` (iso walk) as the
offline minimap prototype base; artifacts in `runs/minimap/`.

## 2026-06-03 (pm28) — in-game UI frame chrome renders; terrain clipped to the map viewport; placement VERIFIED port↔retail

Picked up pm27's next-pick #1 (the in-game UI frame) and landed the **static
GAMESCREEN0 chrome** — the 42px top bar + the right 284px panel frame — in the
drop-in, then got a human placement sign-off. One commit.

### What landed (`c3985e8`)

- **RE'd the in-game HUD as INI-driven.** The frame is `scripts/screenGame.ini`
  `[GAMESCREEN0]` (a CPR member, *not* EXE strings — the bitmap names live in
  `textures.ini`, picked by per-resolution **anim IDs**, which is why the EXE has
  no `Hauptscreen` string). Five static anims compose it; resolved each to
  `images/Hauptscreen*.bmp` and **template-matched every piece against retail
  `anchor_INGAME`** (`HauptscreenE1280` ship-relief matched at **meanAbs 0.00**):
  A `HauptscreenA1280`(996×42)@(0,0) top-bar-over-map, B `B800`(284×42)@(996,0)
  top-bar-over-panel, C `C800`(24×558)@(996,42) panel-left-border, D
  `D800`(260×69)@(1020,269) divider, E `E1280`(284×424)@(996,600) ship relief.
- **Quirk #44 — the right-anchored bars are 800-authored, slid `(W−800)` right.**
  B/C/D are single "alle res" anims whose INI `Pos` is the 800-layout coord; the
  engine shifts them by `screen_w−800` (= +480 @1280, confirmed by the match).
  A/E pick per-res assets. `build_chrome` reproduces this keyed off
  `(screen_w,screen_h)` for 800/1024/1280; `draw_chrome` loads via
  `sgl_LoadTexture` from the tile container and blits after the terrain.
- **Terrain now clipped to the map viewport.** `blit_cell` trims each dest rect
  to `[0,screen_w−284) × [42,screen_h)` (shifting the src origin to match), so
  bottom-anchored / wide-overhang sprites no longer bleed into the chrome or the
  panel's (deferred) widget bands. The verified map region is byte-identical.
- **VERIFICATION.** Pushed a port|retail|diff atlas to the feed; user confirmed
  the chrome **placement/composition looks good** — recorded in
  `findings/verified-parity.md` (placement scope). Full RE in
  [`findings/ingame-ui-frame.md`](findings/ingame-ui-frame.md).

### Learned / cleared

- **The whole port render is 16-bit 565, retail's grab is 32-bit** — the diff
  isn't pure-black even on the chrome we *do* render (user caught this). A port
  pixel reads `(176,120,64)` where retail/the source BMP read `(176,122,70)`:
  R unchanged, G−2, B−6 = textbook 5/6/5 truncation. **100%** of the port's
  *terrain* pixels carry the same signature, and `flags∈{0,1}` to
  `sgl_LoadTexture` doesn't change it — so it's a global, pre-existing render
  property (the SGL texture store is 16-bit somewhere), hitting the already-
  verified terrain identically, **not** a chrome bug. It's NOT a scaling-filter
  difference (the E panel best-aligns at shift (0,0)). Tracked as its own item;
  a 32-bit fix snaps chrome **and** terrain to bit-exact at once.
- The panel's three remaining bands (minimap, tool-button row, carved detail
  square) and the top-bar money/date text are dynamic sub-views (not
  `GAMESCREEN0` anims) → render as the gray clear for now.

### Next session — likely picks (M2 → dynamic in-game widgets)

1. **Dynamic panel widgets** — fill the gray bands: the **minimap** (live
   top-down render; `[SEAMAP0]` `BGTexFile=images/hauptscreene.bmp`), the
   **tool-button row** (`[BUTTON*]`/`AnimButton*`), the **carved detail square**
   (town-detail sub-view), and the **top-bar text** (money/town/date,
   `TopFontID`/`MoneyUpdateMS`). These are the named `[GAMESCREEN0]` sub-views.
2. **32-bit texture path (565→888)** — find the format-depth flag / surface bpp
   the engine uses so the whole render goes bit-exact. The EXE calls
   `sgl_LoadTexture` (slot `0x006da97c`) through a wrapper, not a direct
   `call [imm]`, so trace it live rather than by static xref.
   (`findings/ingame-ui-frame.md` §565.)
3. **Scroll-row 44↔48 reconcile**, coastline-cliff seasonal blit (param 26),
   then the far-larger **sim-object render layer** (buildings/ships/NPCs).

Tooling this session: `runs/ui-frame/` (extracted INIs + chrome BMPs + the
template-match + atlas); `tools/extract/cpr.py` (pull `scripts/*.ini`);
`tools/comparison_page.build_capture_atlas`.

## 2026-06-03 (pm27) — 1280×1024 render resolution + exact in-game framing; terrain layout VERIFIED port↔retail

Picked up pm26's next-picks #1–#2 (the structural-parity prerequisites for the
in-game diff) and landed both, then got the **first human port↔retail sign-off
on the in-game scrollmap framing**. Three commits.

### What landed

- **Config-driven render resolution, default 1280×1024** (`d685007`). Wired the
  resolution through one path so the whole app keys off `g_rw/g_rh` (resolved
  from `gl.cfg Size`, else the compiled default): winhook swapchain,
  `sgl_InitScreen wh[]`, `sgl_SetScreenDimensions`, `AddClipRect`,
  `worldrender_draw`, `create_main_window`. Bumped the default 800×600→1280×1024
  (drop-in deviation — the framing ground-truth res). **Real-default bug fixed:**
  the `Size` parse used a hardcoded `"800 600"` fallback string that clobbered
  `apply_defaults` whenever the key was absent (the GOG `gl.cfg` has *no* Size
  line) → empty default now keeps 1280×1024. The 800×600-authored title/menu BG
  stays in its own `MENU_W/MENU_H` logical space. Verified headless: surface
  `+0x58/+0x5c` = 1280/1024, grab BMP = 1280×1024 (3,932,214 B exact). Host test
  `test_defaults_empty_dir` updated to the new default.
- **Exact in-game framing in `worldrender`** (`67085f1`). Replaced the
  approximate "centre on `.town` field_a/field_b + oy=48" with retail's measured
  ground truth: viewport (0,42,996,982), live scroll **(row 48, col 59)** used
  directly, screen origin ox = VP_X−half_w / oy = VP_Y. `draw_layer`/
  `draw_objects` take an x-origin. (`field_a=row, field_b=col` confirmed; the
  old `ccol=field_a` was the swap.)
- **Diff + VERIFICATION.** Built a port|retail|amplified-diff atlas
  (`tools/comparison_page.build_capture_atlas`) and pushed it to the feed. User
  confirmed **the terrain layout/framing is correct** — recorded as the first
  in-game `port↔retail` row in `findings/verified-parity.md`.

### Learned / cleared

- The whole-frame diff metric is **confounded** for this milestone: the port
  draws only `.town` terrain+vegetation, so buildings/ships/NPCs (sim objects)
  and the UI frame are legitimately absent and dominate any pixel metric. A
  best-fit offset search suggested dy=−12, but that was a **metric artifact of
  the missing layers**, not a real vertical offset (user confirmed layout good).
  Lesson: don't chase pixel-metric minima on a frame with large legitimate
  absences — get the human read.
- Open reconciliation item: `worldcam_place(centre 67,74)` derives scroll **row
  44**, but live = **48** (col matches at 59). Centre/visible-Y provenance still
  off by 4 rows; using the live value directly for now (noted inline + in
  save-load.md).

### Next session — likely picks (M2 → in-game UI frame)

1. **Build the in-game UI frame** — the big new subsystem and the bulk of the
   remaining in-game pixels: the **42px top status bar** + the **right 284px
   panel** (minimap, tool buttons, wood panels, ship relief). Find the retail
   UI-draw path (the scrollmap screen's sibling draws; `FUN_0058a4f0` subtree /
   the `CLightningView` HUD). This is what turns the "missing layers" diff into
   a real full-frame comparison.
2. **Reconcile the scroll-row derivation** (44 vs live 48) — pin the runtime
   centre source (`DAT_006de508+0x800` town record vs `.town` trailer) and/or
   the visible-Y, so framing isn't hardcoded to town 0. Lower priority than the
   UI frame; the hardcoded live scroll is correct for the current diff target.
3. **Coastline-cliff seasonal blit** (param 26, `FUN_00581710`) — the one
   terrain class still misrendered (RCA'd in pm-prior, not ported); revisit once
   the UI frame makes per-pixel terrain parity worth chasing.
4. **(stretch) Sim-object layer** — buildings/ships/NPCs are NOT in the `.town`;
   rendering them is a much larger milestone (the sim object store + their
   sprite draws), well beyond M2's terrain scope.

## 2026-06-03 (pm26) — LIVE scrollmap render in the drop-in: terrain + objects on screen; framing ground truth captured

Went down the rendering rabbit hole (user direction) and got **real Lübeck
terrain + objects rendering inside `openmare.exe`**, driving the SGL DLL the way
the game does, then captured the exact retail framing to start structural parity.
Eight commits; the render is in `src/worldrender.{c,h}` behind `--render-town`.

### What landed (in order)

- **Inc-0 — RE'd the tile load+blit recipe.** The bulk of terrain (grass param
  40, water 14, schwarz) is one sprite class `FUN_00552820`. LOAD (`vtable[0x34]`→
  `FUN_00551000`) parses the `.let` (header + sub-image records + `.aim` path);
  BLIT is `sgl_SetRenderSource` + `sgl_DrawBitmapRect(src, dst−src_h, w, h)` with
  an x-offset for wide-sprite overhangs. SGL exports: `sgl_SetColorKey` +
  `sgl_SetArchive` + `sgl_LoadMemoryTexture(aim, 7)` to load. (findings/save-load.md)
- **Inc-1/2 — ground pass.** `src/worldrender.c` ports `FUN_00589360`
  (`.let` loader — all 923 tiles parse) + `FUN_00590f30` ground pass. Real
  cobblestone, grass, teal water on screen.
- **Inc-3 — layer 1 + fixes.** The `.town` has **2 visual layers** (L0 terrain,
  L1 trees/market-goods/docks); **buildings/ships/NPCs are sim objects, not in
  the `.town`** (M3+). Fixed the "trees cut off / gray chevrons" = wide-sprite
  overhang offset (`if sub_id>=subA: dst_x+=rec.w`). Ported the object depth-sort
  pass (`FUN_00591440`) — verified a faithful **no-op** for iso geometry (the
  ground-pass row-order already *is* painter order; proof in the code comment).
- **Framing ground truth.** Added an auto scrollmap-geometry dump to the Frida
  agent (`dumpScrollmapGeom`, fires at INGAME) and ran retail: **viewport (0,42)
  996×982, tile 34×21/half 17×11, scroll (row48,col59), origin (2023,538), grid
  128×226 @ 1280×1024.** So retail's map = rect (0,42)–(996,1024); UI = 42px top
  bar + right 284px panel. Resolved `.town` centre axes: **field_a=row,
  field_b=col** (worldrender had col/row swapped). (findings/save-load.md table)

### Known remaining terrain deltas

- **Coastline cliffs** (param 26) — the one class with a truly different
  *seasonal* blit `FUN_00581710` (render-state globals + season→blend table);
  still misrendered at the map edge. RCA'd, not ported.
- Render still uses an approximate `oy=48` inset / centre, not the live framing.

### Next session — structural parity for diffing (user-directed)

1. **Render the port at 1280×1024** (change the M0b winhook's forced 800×600) so
   the 996×982 viewport fits — gates the 1:1 pixel diff vs retail `anchor_INGAME`.
   *(Open decision the user is weighing: target native 1280×1024 + make the port
   render-resolution configurable.)*
2. **Apply the exact framing** in `worldrender`: viewport rect (0,42,996,982),
   scroll (48,59), fix the col/row swap — drive off the live values, not `oy`.
3. **Build the in-game UI frame** — the 42px top status bar + the right 284px
   panel (minimap, tool buttons, wood panels, ship relief). The big new subsystem.
4. **Diff** port vs retail at 1280×1024; iterate on remaining terrain deltas
   (cliffs) once framing aligns.

Tooling: `tools/analyze/town_preview.py` (offline iso reference — keep),
`tile_table.build_aim_map`, the agent geometry dump. Run `runs/geom-dump/`.

## 2026-06-02 (pm25) — Offline iso-walk render VALIDATED visually; `.let` is a sprite descriptor; c640/c644 scroll fix

Took pm24 next-pick #2 (the `.let`/sprite-vtable decode) and, rather than sink a
session into a per-class `.let` byte-decoder (a rabbit hole the render doesn't
need — the port calls the SGL DLL's load), turned the completed render RE into a
**visual, offline validation** of the whole scrollmap pipeline. No Frida, no
user, no engine.

### What was learned / built

1. **`.let` is a per-class sprite *descriptor*, not pixels** (engine-quirk #43).
   `{magic=0x5200, tile_id@2, param@4, colorkey=0xffff00ff@8, …per-class header…,
   frame records each ending in `{u32 len, char[len] ".aim" path}`}`. The engine
   reads only tile_id+param; the SGL sprite's `vtable[0x34]` parses the rest and
   decodes the referenced `.aim` (the real image format — 3 409 in the archive).
   So reimplementing `.let`/`.aim` is **off the render's critical path** while the
   port calls `ddraw_Dll.dll`.
2. **Classify tiles by the embedded `.aim` basename, not the `.let` filename.**
   Numeric `.let` names (`1_1`, `2_9`, `8_1`, `5_8`) are all variants of one
   `.aim` (`wasser_neu` = harbour water). Filename-classification mislabels all
   **6 179 Lübeck water cells** as buildings; `.aim`-basename fixes it.
3. **Offline iso-walk preview — `tools/analyze/town_preview.py`** (KEEP — user
   asked; reused by the render port + the eventual retail diff). Renders a `.town`
   exactly as `FUN_00590f30` walks layer 0, placeholder-coloured by material.
   `0.town` → a **coherent Hanseatic iso town** (harbour, road net, walled city,
   shore cliffs over grass) that **structurally matches retail's INGAME frame**.
   Validates grid-parse + tile_id→material + iso projection end-to-end, offline.
   Pushed to the feed.
4. **Scroll-field fix (byte-verified):** `worldcam.h` had `+0xc640/0xc644` as
   "scroll x/y" — **reversed**. `FUN_00590f30` `imul [+0xc640],[grid_w]` ⇒
   `+0xc640` = ROW (y, + parity source), `+0xc644` = COLUMN (x). Fixed.

### Landed

- `tools/analyze/town_preview.py` — offline category-coloured iso render of a
  `.town` (the map visualization; **keep**).
- `tools/analyze/tile_table.py` — `+_first_aim` / `+build_aim_map` (tile_id →
  `.aim` basename), reusable by any tile classifier/decoder.
- `src/worldcam.h` — corrected c640/c644 = row/col (was reversed).
- `docs/findings/save-load.md` — `.let` descriptor format + offline-validation
  subsection + the scroll-field correction.
- `docs/findings/engine-quirks.md` #43 — `.let` is a descriptor; `.aim`-basename
  is the material, not the filename.
- This entry. No C/test changes; host suite unaffected.

### Next session — likely picks

1. **The scrollmap render visual checkpoint (M2 #1) — needs the user.** Read the
   live geometry off `DAT_006e51ac` at the INGAME anchor (vp origin/extent
   `+0x14/18/2c/30`, tile/half `+0x510/514/4d0/4d4`, scroll `+0xc640 row /
   +0xc644 col`, render origin `+0xc650/654`), feed `town_preview`'s walk to crop
   the exact retail viewport, and diff. The live read also pins the true per-map
   tile geometry (retail's INGAME is 1280×1024 and its tiles look larger than the
   iso.ini 34×21 base — confirm the live `+0x510/514`).
2. **Port the pure iso-walk of `FUN_00590f30`** into `src/` (mirror the
   `worldcam.c` pure/integration boundary): grid + camera → ordered blit list via
   an emit callback; SGL `vtable[0x18]` blit + `vtable[0x54]` height stay the
   integration's. Best done alongside the visual checkpoint so it's validated as
   written (the tall-pass depth-sort is intricate).
3. **Render-order/category model** (pm24 #3): decode the `sprite[-0x3c]+0x40`
   category byte + the `view+0x574` bucket prefix-sums into a layer model.

## 2026-06-02 (pm24) — RESOLVED the `+0x98` tile-sprite-table loader (`FUN_00589360`); render is offline-unblocked

Took pm23's next-pick #1 — the one remaining **offline-derivable** blocker for
the scrollmap terrain render — and closed it end to end with pure static RE plus
a data cross-check. No Frida, no visual session. The pm23 "key open dep" (how
the renderer's `view+0x98` per-tile-id sprite array is populated) is now fully
mapped, and the **tile_id → graphic mapping is recovered and validated at 100%
coverage** against a real town grid.

### What was learned (static-verified + data-validated)

1. **The loader is `FUN_00589360`** (a CLightningView `__thiscall`, reached from
   the Gamescreen init `FUN_00424d50` ~line 1282). It reads **`iso\let\files.lst`**
   (manifest of 923 `*.let` tiles), and per file: `arc_CreateFile` → **seek to
   off 2, read u16 = `tile_id`** (`FUN_00551300`) → seek off 4, read u32 param
   (`FUN_005512d0`) → create sprite (`FUN_0054f7e0`) → register at
   `table[tile_id]` (`FUN_00586d90`) → load graphic via `sprite->vt[0x34]`.
2. **Why the `+0x98` offset grep kept failing** (the headfake that blocked pm23):
   `+0x98` is **`container+0x04`** of a grow-able `Sprite*` vector embedded at
   **`view+0x94`** — byte-verified (`lea edi,[esi+0x94]; call FUN_00586d90`
   then `mov ecx,[esi+0x98]; mov ecx,[ecx+eax*4]`). No `view+0x98 =` write exists
   in source form; the base is written as `*(this+4)` in the vector helper. The
   vector grows by +100 (`cap = tile_id + 100`).
3. **The config is `scripts/iso.ini` `[LIGHTNINGVIEW0]`** (literally names the
   class) — `TileFormat=let`, `TilePath=iso\let\`, `TileSize=34 21`,
   `DownVector=17 11`, etc. Parsed by **`FUN_00587ed0`** into view fields.
4. **`.let` header** `{u16 magic=0x5200, u16 tile_id@2, u32 param@4}`. Filenames
   are cosmetic; the authoritative id is inside the file.
5. **Validation**: 923 `.let`, tile_ids a clean bijection over `1..923`; **all
   498 distinct grid tile_ids in `0.town` (range 1..904) resolve to a `.let`** —
   100% coverage. Names are the terrain/building set (1=schwarz/void,
   2-4=strasse, 5-7=klippen, 8=armenhauss1, 10=getreidehof, 14=gilde, …).

### Landed

- `tools/analyze/tile_table.py` — reconstructs the tile_id → (`.let`, param) map
  straight from the CPR; `--town` cross-checks coverage. Reusable by the render
  port (placeholder or real blit) and the eventual `.let` decoder.
- `docs/findings/save-load.md` — new "The `+0x98` tile-sprite-table loader is
  `FUN_00589360`" subsection (container layout at `view+0x94`, the loader steps,
  the `.let` header, the validated mapping); flipped the render-dependency table
  cell ❌→✅.
- `docs/findings/engine-quirks.md` #42 — the `container+0x04`/`view+0x94` headfake
  + the tile_id-baked-at-offset-2 / `0x5200` magic.
- This entry. No C/test changes; host suite unaffected.

### Next session — likely picks

1. **Scrollmap render of `g_world` — THE human visual checkpoint** (now fully
   unblocked offline). With the user present: launch the drop-in, read the six
   live viewport fields off `DAT_006e51ac` at the INGAME anchor
   (`+0x2c/30/4d0/4d4/510/514` + scroll `+0xc640/644` + render origin
   `+0xc650/654`), drive the iso walk of `FUN_00590f30` over `g_world`'s grid,
   blit each cell keyed by `tile_id` (placeholder sprite first, sourced from
   `tile_table.py`), and **diff against retail's `--capture-at-anchor INGAME`**.
2. **The `.let` graphic decode (SGL-side)** — to blit *real* terrain rather than
   placeholders: decode the `.let` payload (after the 8-byte header) and the
   sprite vtable (`0x18` blit+subid, `0x54` per-subid height@`+6+sub*8`,
   `0x50` category, `0x34` load). This is the one remaining piece between
   placeholder and faithful terrain; autonomous static RE on the asset format.
3. **The render-order/category model** — `FUN_00589360`'s sort uses the sprite
   category byte at `sprite[-0x3c]+0x40` and builds the `view+0x574` bucket
   prefix-sums; decode what those categories mean (likely terrain/road/building/
   water layering) when porting the draw order.

## 2026-06-02 (pm23) — Found the REAL terrain renderer (`FUN_00590f30`); pm22 "tile blit" was pointed at the wrong function

Continued de-risking the scrollmap render (next-pick #1) with pure static RE —
no Frida, no visual session needed. The pm22 blueprint mapped the camera + screen
bring-up but called the visible payoff "the tile blit" without nailing down
*which* function draws the terrain. Reading the scrollmap-class method cluster
(`0x58c000..0x591fff`) showed the prior implication — the small adjacent
`FUN_00590e20` — is **the wrong function**. That changes the render plan
materially, so it lands now before anyone ports a uniform-tint overlay thinking
it's the map.

### What was learned (all static-verified, in `findings/save-load.md`)

1. **`FUN_00590e20` (264 B) is a single-source OVERLAY**, not terrain: it walks
   a *byte* grid at `this+0x51c` and blits one fixed source rect per non-zero
   cell — the UI build/selection highlight. No per-tile texture lookup.
2. **`FUN_00590f30` (1208 B, immediately after) is the REAL terrain+object
   renderer.** It walks the layer-0 grid at `this+0xc308` (= our `world_t.town`
   layer 0), indexes a **per-tile-id sprite table at `this+0x98`**
   (`sprite[tile]->vtable[0x18](canvas, x, y, sub_id)`), runs the iso double-
   pass, and **depth-sorts tall sprites** (buildings) into a per-frame
   insertion-sorted scratch list before flushing them in painter order.
3. **Terrain cell format confirmed/upgraded** (was inferred `{u16 tile, u8 ?, u8
   flags}`): `+0` u16 tile_id, `+2` u8 sub_id (`0xff` = empty cell, skip), `+3`
   u8 **tall_count** = how many cells north form a tall structure rooted here —
   the byte that drives the depth-sort pass (quirk #41). No scene graph; the
   draw order falls out of one byte in the ground grid.
4. **`DAT_006e51ac` = the global live scrollmap-screen pointer** (deref'd 860×,
   e.g. `DAT_006e51ac+0xc324` = town selector). Supersedes pm22's "hook the
   object" hand-wave: the render integration and any live field-dump address the
   object through this global.
5. **Viewport ORIGIN `this+0x14/0x18`** (screen-px top-left of the map sub-rect,
   inset by UI panels) was undocumented — `worldcam.h` had only the extent
   `+0x2c/0x30`. The render needs both. Added.

### The one open dependency that still blocks a real render

The **`this+0x98` tile-sprite table** — an array of sprite/animation objects
keyed by tile id (vtable: `0x18` blit+subid, `0x54` per-subid height metadata).
It is **not** world data; it is an SGL resource built at screen/scenario init
from the tile texture set, and its **loader is unidentified**. That is the next
RE target before the port can draw faithful terrain. (A placeholder blit keyed
by tile id could still prove the iso walk + camera placement land 1:1 against
retail's first in-game frame, ahead of the real sprite set.)

### Landed

- `docs/findings/save-load.md` — new "The terrain renderer is `FUN_00590f30`"
  subsection: overlay-vs-terrain, cell format, the render dependency table, the
  `DAT_006e51ac` global, the viewport-origin correction.
- `docs/findings/engine-quirks.md` #41 — the look-alike overlay/terrain pair +
  the one-byte `tall_count` depth-sort encoding.
- `src/worldcam.h` — field-provenance comment expanded (vp origin `+0x14/0x18`,
  `+0x98` table, `+0xc308` grid, `+0xc640/c650` scroll/render origin; renderer is
  FUN_00590f30). Comment-only; host suite unaffected.
- This entry. No code/tests changed.

### Next session — likely picks

1. **RE the `this+0x98` tile-sprite-table loader** — the last offline-derivable
   blocker for the render. Signposts already in hand (save-load.md): the screen
   class is **`CLightningView`** (factory `FUN_00586ff0`), its ctor does NOT set
   `+0x98`, and `+0x98` **collides** with a separate minimap-widget class — so
   don't offset-grep it; trace from a tile-blit site (`sprite[tile]->vt[0x18]`)
   backward or from the tile-set load in the `FUN_0058a4f0` town-build subtree.
   Once the tile_id → texture mapping is known, the render can blit real terrain.
2. **Live viewport-geometry capture off retail** (now concretely targeted): read
   the six+ fields off `DAT_006e51ac` at the INGAME anchor via the existing
   Frida harness (`--input-trace traces/new_game.jsonl --capture-at-anchor
   INGAME`) — `+0x14/0x18/0x2c/0x30/0x510/0x514/0x4d0/0x4d4` + scroll
   `+0xc640/c644` + render origin `+0xc650/c654`. The one piece the port can't
   derive offline; read-only, autonomous.
3. **The render itself (THE human visual checkpoint)** — once #1+#2 are in hand:
   port `FUN_00590f30`'s iso walk into the drop-in (driven by `worldcam_place`
   for the camera, the live geometry for the viewport, the `+0x98` table for
   sprites), and diff against retail's `--capture-at-anchor INGAME`. A
   placeholder-sprite version can go first to validate the walk before the real
   tile set is wired.

## 2026-06-02 (pm22) — Scrollmap-screen bring-up MAPPED; pm21 worldcam Y-formula cross-verified; render teed up for the visual session

No new port this session — the next milestone (the scrollmap render, **= the
human visual checkpoint**) is the only substantial M2 move left, and every
remaining piece (the viewport-field bring-up, the tile blit, `FUN_00590ae0`'s
stateful tail, the `FUN_0058b490` teardown) is live-SGL-dependent and can't be
host-tested or ported blind. So this session did the **autonomous RE that
de-risks that session**: a static map of the scrollmap-screen object so the
render is blueprint-execution, not live discovery. Pure Ghidra/r2 + docs.

### What was learned (all static-verified, in `findings/save-load.md`)

1. **The render's true entry is `FUN_0058a4f0`** — the *switch-to-town*
   orchestrator, not a bare `worldcam_place` + blit. It tears down the previous
   town (`FUN_0058b490`), runs the world-load (`FUN_0058eb30`), recomputes the
   render pixel-origin `+0xc650/c654`, pushes the screen rect (`FUN_0058ad30`),
   runs the per-town subsystems, and clears the `+0xc1c4..c304` overlay band.
   The render integration drives *this*, passing `(townSel, …)`.
2. **pm21's `worldcam` Y-formula (quirk #40) is confirmed faithful.** The
   doubling comparison (`vy = trunc(r)+1` unless `trunc(r)==2r`) appears
   verbatim in the standalone helper `FUN_00593b70` *and* inline in
   `FUN_00590ae0` — two independent sites agreeing with our port. Named
   `FUN_00593a70` = `center_on_tile(cx,cy)` (exactly what `worldcam_place`
   models) and `FUN_0058e440` = the live arrow-key scroll stepper.
3. **Real scrollmap reset/init is `FUN_00587530`** (the doc's `~0x58e2xx` guess
   was wrong): it zeroes `+0x4d0/4d4/510/514` (viewport/tile px) + `+0xc314/318`
   (grid dims) + `+0xc640/644` (scroll). So those six viewport fields start at 0
   and are populated *after* reset — `+0x2c/30` from the MFC client rect,
   `+0x510/514`/`+0x4d0/4d4` from `scripts/scrollmaps.ini` tile geometry.
   **These must be read live off the object** for the render — the one piece
   the offline port cannot derive.
4. **Camera-centre source correction.** pm21's `worldcam.h` attributed the
   centre to the `.town` trailer (`field_a/field_b`). The orchestrator actually
   centres on the **global town record** `DAT_006de508[town]+0x800`, which the
   file load (`FUN_0058eb30`) never writes (~20 sim/economy fns do). They
   coincide for town 0 (`(67,74)`); the render must source the town-record
   centre to match retail. Fixed the comment in `worldcam.h`; `worldcam_place`
   itself stays correct (it takes the centre as an argument).

### Landed

- `docs/findings/save-load.md` — new "Scrollmap-screen object — bring-up map"
  subsection under the camera-tail section (entry `FUN_0058a4f0`, helpers
  `FUN_00593a70`/`00593b70`/`0058e440`, reset `FUN_00587530`, the six
  read-live viewport fields, the centre-source correction).
- `src/worldcam.h` — corrected the `worldcam_place` centre-provenance comment.
- This entry. No code/tests changed; host suite unaffected.

### Next session — likely picks

1. **Scrollmap render of `g_world` — THE human visual checkpoint, now fully
   blueprinted.** With the user present: launch the drop-in, read the six
   viewport fields (`+0x2c/30/4d0/4d4/510/514`) live off the scrollmap object,
   drive the render through `FUN_0058a4f0(town,…)`'s shape (world-load →
   `FUN_00593a70`-style centre on `DAT_006de508[town]+0x800` → render-origin
   `+0xc650/c654` → blit), and **diff against retail's first in-game frame**
   (`--capture-at-anchor INGAME`). Confirm the `.town`-trailer ↔ town-record
   centre relationship live while there.
2. **The `FUN_0058b490` teardown + 7 subsystems** (`FUN_0059b410`/`0058b5f0`/
   `00586d10`/`00568ab0`/`0058b3f0`/`00595c10` + sprite teardown vtable+0x3f8)
   — lands *with* #1; needs the live world object.
3. *(off the M2 front, autonomous)* the M3 sim-data record family
   (`FUN_005138b0`→`504230`, `FUN_00513a40`, the shared 0x6c sub-object
   `FUN_004f95c0`, generic record reader `FUN_004f9770`). These are versioned
   record deserializers with C++ exception frames; **off the render path** and
   fixtures are awkward (records live inside savegames, not standalone files),
   so deprioritized — only worth it if the visual session is blocked and an
   autonomous chip is wanted.

## 2026-06-02 (pm21) — M2 world-load camera/scroll tail PORTED (`src/worldcam.c`) + host-tested

Took the pm20 autonomous next-pick #2: the **engine-state tail** of
`FUN_0058eb30` — the camera placement that runs once the terrain grid is
assembled. The data half (`world.c`/`worldload.c`) was already live; this is
the pure arithmetic that sits on top of the grid and decides where the camera
starts. Fully autonomous — numeric ground truth, no visual session — so it
lands now; the *visible* payoff (the scrollmap render, next-pick #1) is the
human checkpoint and stays deferred.

### What it is

`src/worldcam.{c,h}` — the pure half of `FUN_0058eb30`'s tail + the pure core
of the scroll setter `FUN_00590ae0`. Five pieces, all pure functions over
(viewport geometry, grid, town centre):

1. `worldcam_resolve_index` — the town-index remap (`0xff` sentinel; table
   `DAT_006de4e0` gated by `DAT_006de4b0`; out-of-range → state-derived
   fallback `0xfe - (this[0xf]&3)`, **engine-quirk #39**). Shared by the head
   of `0058eb30` and `0058f1b0`.
2. `worldcam_visible_tiles` — iso-tile span across the viewport. X is a plain
   ceil; Y compares the truncated ratio against **2×** itself, an isometric
   half-row fossil that overscans by one tile on integer ratios (**quirk #40**).
3. `worldcam_clamp_scroll` — the scroll-cell clamp + even-row snap (the
   `& 0x80000001` sign-correct parity dance), the pure core of `FUN_00590ae0`.
4. `worldcam_extents` — map pixel extents `this+0xc31c = tile_w*grid_w`,
   `this+0xc320 = (grid_h>>1)*(tile_h+1)`.
5. `worldcam_place` — ties it together: requested origin = town centre (the
   `.town` trailer `field_a`/`field_b`) − visible/2, clamped, plus extents.

### Host-tested — the executable spec for the camera math

`tests/test_worldcam.c` (30 checks, in the green suite): every expected value
hand-derived from the disassembly. The remap (sentinel / table / high-bit
ride-through / out-of-range fallback / NULL table), the doubling y-formula
(incl. the `r=20.0 → vy=21` integer-boundary case), the extents `>>1` floor,
the clamp (negative→0, over-max, the `hi-1<=req` upper off-by-one, odd-y
snap→even), and `worldcam_place` against town-0's `(67,74)` centre on a clean
synthetic 800×600/64×32 viewport (→ scroll `(61,64)`, extent `(8192,3616)`,
visible `(13,20)`).

### Faithful boundary — what stays with the render (next-pick #1)

The viewport geometry (`this+0x2c/0x30` viewport px, `+0x510/0x514` tile px,
`+0x4d0/0x4d4` half-tile px) is the **live SGL scrollmap object's** runtime
state — zeroed in its constructor, set up per-scrollmap during screen
bring-up. The port takes it as a `worldcam_viewport_t` the caller fills;
**sourcing it live is the render's job** (it needs the visual session anyway),
so I did *not* fabricate viewport numbers into the `--load-town` path. Also
deferred to the render: `FUN_00590ae0`'s stateful tail (move-detection
early-out, render pixel-origin `+0xc650/c654`, screen push `FUN_004b9650`), the
`+0xc324` handle churn (`FUN_0058b490`), and the no-`.town` fallback
(`FUN_0058b680`).

### Landed

- `src/worldcam.{c,h}` — the pure camera tail (in the wildcard PE build; both
  PE targets build clean — it's unreferenced until the render wires it).
- `tests/test_worldcam.c` + Makefile wiring; full host suite green (30 new).
- Docs: `engine-quirks.md` #39 (state-derived fallback) + #40 (doubling
  y-formula), `save-load.md` (camera-tail section + chip status), `ROADMAP.md`
  M2, this entry.

### Next session — likely picks

1. **Scrollmap render of `g_world` — the visible M2 payoff** (the human visual
   checkpoint, unblocked on the math side now): source the live viewport
   geometry from the SGL scrollmap object, call `worldcam_place(g_world, …)`,
   run `FUN_00590ae0`'s stateful tail + the tile blit, and **diff against
   retail's first in-game frame** (pair with `--capture-at-anchor INGAME`).
   This is where the `worldcam` math gets its first real viewport numbers — and
   the first chance to confirm the camera lands where retail's does.
2. **The `+0xc324` handle churn + no-`.town` fallback** (`FUN_0058b490` /
   `FUN_0058b680`) — *not* an autonomous chip after all: `FUN_0058b490` is the
   **previous-town teardown** (frees the +0xc308 layers / +0xc69c spawn arrays,
   zeroes the world fields incl. the `+0xc31c/c320` extents worldcam computes,
   returns the old handle) and it drives ~7 engine subsystems
   (`FUN_0059b410`/`0058b5f0`/`00586d10`/`00568ab0`/`0058b3f0`/`00595c10`, sprite
   teardown via vtable `+0x3f8`). It needs the live world object + those
   subsystems, so it lands **with** #1, not before it.
3. *(off the M2 front)* the M3 sim-data record families
   (`FUN_005138b0`/`513a40` + the 0x6c sub-object `FUN_004f95c0`) — only worth
   it once a running world can exercise them.

## 2026-06-02 (pm20) — M2 world-load runs LIVE end-to-end (`--load-town N`)

Took the pm19 autonomous next-pick #1: the `FUN_0058eb30` Windows integration
— but only its **data half**, which is fully autonomous (numeric ground truth,
no visual session). The pure M2 decoders (town/spawn/nodes/world-core/navmap/
tow) were all host-tested against fixtures over the last four sessions; this
session feeds them **live, through the real CPR container**, proving the whole
M2 read+decode chain runs against the shipped archive.

### What it is

`src/worldload.{c,h}` — the live read+decode glue. Three entries
(`worldload_town` / `worldload_navmap` / `worldload_tow`) read members *by
name* out of the mounted `sgl2d` container via `arc_read_member` (src/arc.c)
and drive the ported decoders, logging a summary per member. A new
`--load-town N` dev flag in `main.c` fires them after the archive + asset
bring-up. The drop-in doesn't yet walk the menu→new-game flow that reaches the
loader naturally, so this is the dev trigger that exercises the chain now; the
loaded `world_t` is kept in `g_world` for the eventual scrollmap render.

This is **the data half** of FUN_0058eb30's integration. Deliberately still
TODO (the engine-state tail + the visible payoff): the `DAT_006de4e0`
town-index remap, the scroll-origin / camera math, the `+0xc324` handle churn,
and the **scrollmap render** of the decoded grid (the M2 visual checkpoint).

### Live result — every number matches the fixture ground truth

`tools/run-openmare.sh --load-town 0 --frames 5` (hidden window), against
`/mnt/c/GOG Games/Patrician 3` — read through container `48518704`:

- `iso/towns/0.town` 231 450 B → **grid 128×226**, overlay allocated.
- `iso/towns/0.spawn` 528 B → ids 0..4 pair counts **[17,15,1,10,18]**.
- `iso/towns/0.nodes` 2704 B → ids 0..4 node counts **[24,3,3,1,29]**, id-4
  `+flags` (the 29-byte all-active array).
- `navdata/nav_matrix.dat` 302 084 B + `nav_vec.dat` 1404 B +
  `matrix_int.dat` 735 000 B → navmap **640×472, 350 nav-points**.
- `iso/towns/stadtplatz00.tow` 29 028 B → square **128×226**, consumed all
  29 028 B.

All identical to the host-test ground truth — the live read+decode is correct
end-to-end, no visual confirmation needed for this half.

### Finding — archiver.dll normalizes separators *and* case

The CPR index stores member names **all-backslash, lowercase dir**
(`iso\towns\0.town`, `navdata\nav_matrix.dat` — confirmed via `cpr.py list`),
yet retail's loader formats the **forward-slash** form (`%s/%u.%s` @ 0x6c4d04
→ `iso/towns/0.town`) and reads them fine. The live run confirms why: passing
the forward-slash, mixed-case names resolved directly — **the backslash
fallback in `read_member` never fired**. So `arc_CreateFile` (Archiver.dll)
normalizes both `/`↔`\` and case. The pm17/18 trace docs that wrote
`iso\towns/N.town` / `NavData\…` were rendering the conceptual path; the
loader's actual argument is the all-forward, dir-as-stored-case form. Noted in
`save-load.md`.

### Landed

- `src/worldload.{c,h}` — live integration layer (in the wildcard PE build;
  not host-compiled — it's Win32 glue, validated by the live run like
  winhook/sgl, not the unit suite). `read_member` tries the retail
  forward-slash name, falls back to backslash, logs which hit.
- `src/main.c` — `--load-town N` flag + `g_world`/`g_world_loaded` (freed in
  `sgl_shutdown`); the trigger fires inside the `g_sgl_archive` block; `--help`
  updated.
- Both PE targets build clean; full host suite green (unchanged — no new host
  tests by design).
- Docs: `save-load.md` (live-integration status + the normalization finding),
  `ROADMAP.md` M2, this entry.

### Next session — likely picks

1. **Scrollmap render of `g_world` — the visible M2 payoff** (pm17–19's
   deferred item 3, now unblocked: the data is live in `g_world`). Draw the
   128×226 terrain grid through the SGL renderer and **diff against retail's
   first in-game frame** — *this is the human visual checkpoint.* Needs the
   scroll-origin / camera tail of FUN_0058eb30 (`FUN_00590ae0` set-scroll, the
   viewport-ratio floats, map-extent fields) to place the camera, then the
   tile blit. Pair with `--capture-at-anchor INGAME` on the retail side.
2. **The engine-state tail of FUN_0058eb30** (autonomous slice of #1): the
   `DAT_006de4e0` town-index remap + map-extent fields `+0xc31c/+0xc320` —
   pure-ish, can land + log before the render.
3. *(off the M2 front)* the M3 sim-data record families now that their shared
   parser is ported (`FUN_005138b0`/`513a40` + the 0x6c sub-object
   `FUN_004f95c0`); only worth it once a running world can exercise them.

## 2026-06-02 (pm19) — `.tow` town-square reader PORTED (`FUN_004f9770`) + host-tested

Took the pm18 autonomous next-pick #2: the `.tow` town-square layout reader,
`FUN_004f9b40`'s decode core `FUN_004f9770`. Pure-port chip — no live world
object, no visual session — landing the per-town square ("Stadtplatz") parser,
the same "walk an already-read whole-file image" pattern as town/spawn/nodes/
navmap.

### What it is

`src/tow.c` / `src/tow.h` — `tow_square_parse(out, buf, len, version)`. The
`.tow` files `iso/towns/stadtplatz%.2u.tow` (00..254, all **29 028 B**) are a
**100-byte header + a W·H = 128×226 = 28 928-byte cell grid** (1 B/cell — same
dims as the town's `.town` terrain grid). The loader `FUN_004f9b40`
(← `FUN_0051e8d0`) opens the member via CArcFile, reads it whole, then calls
`FUN_004f9770` with version constant **`0x85`**.

The catch: `FUN_004f9770` is **one parser shared by four call sites** with a
runtime `version` byte that grows the header field-by-field across the game's
format history. I ported the full ladder (`< 0x69` / `0x69..0x7b` / `0x7c` /
`>= 0x7d`) so all callers can reuse it, with the version→header-size math
verified against the disassembly (Ghidra dropped the size arg on the `>= 0x7d`
`hdr3` `memcpy` — r2 showed it's the `push 0x20` hoisted above the branch, i.e.
32 bytes). New engine-quirk **#38**.

### Decoded field map

Square object (`in_ECX`, embedded at `+0x6f4` in the town object
`FUN_0051e8d0` pre-zeroes): `+0x00` valid=1, `+0x04`/`+0x08` W/H (u32),
`+0x0c`/`+0x14`/`+0x1c`/`+0x2c`/`+0x4c` opaque header blobs (index/price lists
with `0xff` sentinels — copied verbatim), `+0x5c`/`+0x64` tail blobs, `+0x68`
the malloc'd W·H grid. Full table in `save-load.md`.

### The OOM soft-fail (quirk #38)

On a failed grid `malloc`, retail **zeroes W/H** (record looks empty) **but
still returns the cursor advanced past the un-read W·H bytes** — so a chained
record-list read (the three non-`.tow` callers) stays aligned for the next
record. The port mirrors it (host malloc never fails). The function returns the
**consumed byte count** for exactly this chaining.

### Deliberately deferred — the I/O

Same split as the rest of M2: the CArcFile read and retail's index→0 path
fall-back (`FUN_004f9b40` tries `stadtplatz%.2u.tow`, then index 0) are the
integration's job. The pure path-format helper `tow_member_path`
(`iso/towns/stadtplatz%.2u.tow`, forward slash, `%.2u` min-width) lives here,
host-tested.

### Landed

- `src/tow.c` / `src/tow.h` — `tow_square_parse` (full version ladder; returns
  bytes consumed) + `tow_square_free` + `tow_member_path`. Defensive deviation
  (house style): retail reads W·H past the header unchecked; we reject (return
  0, zeroed object) any buffer too short for the version's header or its
  declared grid. Both PE targets build clean; `tow.c` is in the wildcard build.
- `tests/test_tow.c` (+ Makefile wiring, `fixtures/tow/stadtplatz00.tow` rule,
  `.gitignore *.tow`) — host-tested against the **real** `stadtplatz00.tow`
  (128×226; header blob spot bytes; grid[0]/[14000]/[last]; consumed == filelen)
  plus synthetic edges covering the whole version ladder (`0x85` full blobs,
  `0x70`/`0x7c` partial blobs + memset defaults, `< 0x69` early-dup `tail1`),
  the W·H grid bound check / rejects, and the member-path formatter. **46
  checks**; full host suite **538/538** under ASan/UBSan. (Also fixed a latent
  `make -C tests fixtures` parse-order bug: the aggregate listed `*_FIXTURES`
  vars before their definitions — GNU make expands prereqs at parse time, so
  navmap/tow were silently dropped; moved the aggregate below the defs.)
- Docs: `save-load.md` (`.tow` section + field map + version-ladder table),
  `engine-quirks.md` #38, `ROADMAP.md` M2, this entry.

### Next session — likely picks

1. **`FUN_0058eb30` Windows integration** — the M2 chip that finally *runs* the
   load live: wire `world_load_town` (+ `navmap_load`, + now `tow_square_parse`)
   to a live world object in `main.c` via `arc_read_member` + `world_member_path`
   / `tow_member_path`, then the deferred engine-state tail (town-index remap
   `DAT_006de4e0`, scroll-origin math `FUN_00590ae0`, map-extent fields,
   `+0xc324` handle churn). **Likely a human visual checkpoint** (frida/visual
   session vs retail) — the autonomous pure-port frontier for M2 data decode is
   now essentially exhausted (town / spawn / nodes / world-core / navmap / tow
   all landed).
2. **`missions_addon/*.p2m` reader** (`FUN_005116f0`, ×66) — if another pure
   chip is wanted; independent of the live integration. Or the `FUN_005156xx` /
   `FUN_0058xxxx` record-list readers that *also* call `FUN_004f9770` (now that
   the shared parser is ported, those callers are de-risked).
3. *(deferred)* scrollmap render of the decoded grid — the visible M2 payoff,
   once the load runs live.

## 2026-06-02 (pm18) — navmap `.dat` readers PORTED (`FUN_00444d30`) + host-tested

Took the pm17 autonomous next-pick #2: the sea-navigation map loader
`FUN_00444d30`. Pure-port chip — no live world object, no visual session
needed — landing the three `navdata\*.dat` parsers as pure walks over
already-read whole-file images, the same pattern as town/spawn/nodes/world.

### What it is

`src/navmap.c` / `navmap.h` — `navmap_load(out, matrix, vec, mat_int buffers)`,
decoding the three members resolved (in retail) out of
`./scripts/scrollmaps.ini` section `Navmap%u` via `FUN_004be060`:

- **`nav_matrix.dat`** — `u16 W, u16 H` then **W·H region bytes** (1 B/cell).
  Real `0.*`: 640×472.
- **`nav_vec.dat`** — `u16 N, u16 (discarded)` then **N × u32** nav-point
  cells. Real `0.*`: N=350; the 2nd header word is always 0 and retail throws
  it away (quirk #37).
- **`matrix_int.dat`** — **no header**, `N×N` cells of **6 packed disk bytes**
  (`u32 a, u16 b`) read into 4-byte-aligned **8-byte slots**. The lone
  cell-by-cell file (quirk #33): 350² six-byte reads = the 122 500-read
  trace outlier. On-disk bytes are contiguous, so decoding the whole-file image
  by 6-byte strides is byte-identical to retail's per-cell stream.

Read order is fixed (matrix → vector → point-matrix): matrix_int's `N` comes
from the vector header, so the vector parses first.

### Decoded field map

The navmap object (`in_ECX`): `+0x04` matrix row-ptrs, `+0x0c` vec, `+0x14`
grid, `+0x18`/`+0x1a` W/H (u16), `+0x1c` N (u16), `+0x28` ready flag. Full
table in `save-load.md`. The `matrix_int` cell `a`/`b` split and the `nav_vec`
u32 meaning are *inferred* (self-diagonal `a` all 0 → cost/distance; vec
plausibly a packed `y·W+x` cell index) — the port copies bytes verbatim either
way.

### Deliberately deferred — the I/O

Same split as the rest of M2: the INI-keyed path resolution (`FUN_004be060`
over `scrollmaps.ini`) and the CArcFile reads are the integration's job
(`src/arc.c` already provides `arc_read_member`). This chip is the pure decode.

### Landed

- `src/navmap.c` / `navmap.h` — three pure parsers
  (`nav_matrix_parse`/`nav_vec_parse`/`matrix_int_parse`) + `navmap_load`
  (fixed read order, fully-freed fail paths) + `navmap_free`. The 2 pad bytes
  per matrix cell (indeterminate in retail — `0x64f7b9` is plain malloc) are
  zeroed in the port (documented deviation). Both PE targets build clean;
  `navmap.c` is in the wildcard build.
- `tests/test_navmap.c` (+ Makefile wiring, `fixtures/navmap/*.dat` rule,
  `.gitignore *.dat`) — host-tested against the **real** `0.*` navdata triplet
  (640×472 grid spot bytes; vec[0/1/349]; matrix cells [0][0]/[1][0]/[0][1]/
  [349][349]; pad zeroed) plus synthetic edges (short/zero/mismatched headers,
  the discarded nav_vec u16, N==0 empty map, the 6-in-8 cell decode, and the
  three navmap_load fail-paths — ASan proves each frees clean). **54 checks**;
  full host suite **492/492** under ASan/UBSan.
- Docs: `save-load.md` (navmap section rewritten ported + field map + format
  table), `engine-quirks.md` #37, `ROADMAP.md` M2, this entry.

### Next session — likely picks

1. **`FUN_0058eb30` Windows integration** — the M2 chip that finally *runs*
   the load live: wire `world_load_town` (and now `navmap_load`) to a live
   world object in `main.c` via `arc_read_member` + `world_member_path`, then
   the deferred engine-state tail (town-index remap `DAT_006de4e0`,
   scroll-origin math `FUN_00590ae0`, map-extent fields, `+0xc324` handle
   churn). **Likely a human visual checkpoint** (frida/visual session to
   confirm against retail) — the autonomous pure-port frontier for M2 data
   decode is now essentially exhausted.
2. **`.tow` squares reader** (`FUN_004f9b40`, `iso/towns/stadtplatzNN.tow` ×24)
   — another pure-parser chip if staying autonomous; independent of the live
   integration. `FUN_0051e8d0` is the caller.
3. *(deferred)* scrollmap render of the decoded grid — the visible M2 payoff,
   once the load runs live.

## 2026-06-02 (pm17) — world-load core PORTED (`FUN_0058eb30` data path) + host-tested end-to-end

Took pm16 next-pick #1: the `FUN_0058eb30` orchestrator. Mapped the whole
function, then split it at the natural seam — the **data assembly** (decode +
own the world) is pure and host-testable; the **scroll/camera tail** is coupled
to the live world object + engine globals. This chip lands the data half; the
tail is the Windows integration.

### What it is

`src/world.c` / `world.h` — `world_load_town(out, index, town/spawn/nodes
buffers)`:

1. `town_parse` the terrain grid (required), then mirror its dims.
2. allocate + zero the third `W·H` overlay grid (retail `this+0xc310`).
3. `spawn_parse` → scatter each flat bucket into `spawn_by_id[id]` (the retail
   `c688`/`c69c` tables, sized **5** from the table spacing).
4. `nodes_parse` → scatter into `nodes_by_id[id]` (`c658`/`c670`, sized **6**),
   and for the id-4 group allocate the `n_nodes`-byte all-1 flag array
   (`this+0xc59c`, engine-quirk #35).

The id tables are *views* into the parser-owned groups, not copies, so
`world_free` only frees the owned buffers (town layers, spawn/nodes groups,
overlay, flag array). Out-of-range ids are rejected (a defensive deviation from
retail's unchecked `table[id*4]` scatter, consistent with the parsers).

It also carries the pure **member-path** helper `world_member_path` →
`"%s/%u.%s"` (forward slash, host-tested), which retail's caller formats before
constructing the CArcFile.

### Deliberately deferred — the engine-state tail

`world_load_town` takes the **already-resolved** town index and decodes only
world *data*. Left to the Windows integration (it owns the live world object +
viewport state): the town-index remap (`DAT_006de4e0`, gated by
`DAT_006de4b0`), the scroll-origin math (`FUN_00590ae0` + float viewport ratios
over `+0x4d0/+0x4d4/+0x510/+0x514`, map extents `+0xc31c/+0xc320`), and the
`+0xc324` handle churn (`FUN_0058b490`) / no-`.town` fallback (`FUN_0058b680`).
The world-object field map (retail offsets → our fields) is documented in
`world.h`'s header + `save-load.md`.

### Landed

- `src/world.c` / `world.h` — the core above. Reuses the pm14/pm15 parsers
  (`town_parse`/`spawn_parse`/`nodes_parse`) unchanged. Both PE targets build
  clean; `world.c` is in the wildcard build.
- `tests/test_world.c` (+ Makefile wiring) — host-tested against the **real**
  town-0 triplet (128×226; spawn counts 17,15,1,10,18; node_counts
  24,3,3,1,29; id-4 flags ×29 all 1; overlay zeroed) plus synthetic edges
  (member-path format incl. truncation, town-only load, out-of-range spawn/node
  ids, id-4 present/absent/zero-node, malformed `.town`, double-free safety).
  **62 checks**; full host suite **438/438** under ASan/UBSan. (`world.c`
  references `FUN_0058eb30`/`FUN_0058e8c0`, already-touched by the parser
  chips, so the headline touched-count is unchanged — this chip is new
  host-tested *coverage*, not a new function.)
- Docs: `save-load.md` (world-load core ✅ + refined "Next M2 chips" to the
  Windows integration), `ROADMAP.md` M2, this entry.

### Next session — likely picks

1. **`FUN_0058eb30` Windows integration** — wire `world_load_town` to a live
   world object in `main.c`: `arc_read_member(g_sgl_archive,
   world_member_path("iso/towns", index, ext))` ×3, then the deferred remap +
   scroll-origin math + map-extent fields. This is the first chip that actually
   *runs* the M2 load in the drop-in (needs a frida/visual session to confirm
   against retail — a likely human-checkpoint).
2. **navmap `.dat` readers** (`FUN_00444d30`) — `nav_matrix`/`matrix_int`/
   `nav_vec`; `matrix_int` is the per-cell-read outlier (quirk #33). Pure
   parser slice like town/spawn/nodes; reads through `arc_read_member`.
   Independent of the town integration — a good pure-port chip if staying
   autonomous (no visual session needed).
3. *(deferred)* scrollmap render of the decoded grid — the visible M2 payoff,
   once the load runs live.

## 2026-06-02 (pm16) — `CArcFile` wrapper PORTED (the M2 reader's I/O plumbing)

Took pm15 next-pick #2: port the `CArcFile` wrapper
(`FUN_004027{40,60,80,a0,860}`), the per-member read path every M2 parser
(`town`/`spawn`/`nodes`) sits on. This is the smallest chip unblocking the
`FUN_0058eb30` orchestrator (pick #1): the three parsers already exist as
tested pure walks over buffers; this is how those buffers get read out of the
CPR container.

### What it is

`CArcFile` is a tiny `{vtable, handle}` RAII class wrapping four `Archiver.dll`
file exports. I disassembled all five EXE wrappers **and** the Archiver.dll
exports to pin the real signatures (Ghidra under-recovered two args):

- `arc_CreateFile(container, name)` → handle — **2 args**, container first.
  The `0x8000` "mode" the engine passes to `CArcFile::Open(name, mode)` is
  **discarded by the wrapper** and never reaches the export (the `ret 8`
  cleans it but the body drops it). New quirk **#36**.
- `arc_FileLength(file)` / `arc_Read(file, buf, size)` / `arc_ReleaseFile(file)`.

The byte-level catch (memory says reach for r2 here): the member path format is
`"%s/%u.%s"` with a **forward slash**, not the backslash an earlier doc note
implied — confirmed straight out of the EXE string table (`0x6c4d04`).

### Landed

- `src/arc.c` / `arc.h` — the `arc_file` object (`arc_file_init/open/length/
  read/close`, 1:1 with the wrappers) + `arc_read_member(container, name,
  &buf, &len)`, the whole-file idiom (`open → length → malloc → read →
  close`) shared by `FUN_0058e8c0`/`FUN_0058eb30`. `arc_load` now resolves all
  **7** Archiver.dll exports (3 container + 4 file); `arc_unload`/failure NULL
  all 7. Distinct from `cpr_read_whole` (direct single-`.cpr` open): this reads
  by name through the *container* so patch CPRs overlay base ones — the
  precedence the world-loader needs. Reads through `main.c`'s `g_sgl_archive`
  (its port of `DAT_006dccc8`). Both PE targets build clean; host suite
  unchanged at **376/376** (binding glue, not host-built — same status as
  `cpr.c`).
- Docs: `save-load.md` (CArcFile port note + the discarded-mode correction in
  the API table), `engine-quirks.md` #36 (the phantom flags arg), `ROADMAP.md`
  M2 "Next" (CArcFile plumbing → done), this entry.

### Scope note — path-build stays with the caller

pm15 lumped "path-build + whole-file read" into this chip, but the path is
built by the *caller* (`FUN_0058eb30` formats the `CString` name before
constructing `CArcFile`), not by `CArcFile` itself. So `arc_member_path` lands
with the orchestrator port, where it's also naturally host-testable; this chip
is the wrapper alone.

### Next session — likely picks

1. **`FUN_0058eb30` orchestrator** — now fully unblocked on the I/O side. Wrap
   `town_parse`/`spawn_parse`/`nodes_parse` + `arc_read_member` into the
   stateful world-load: build the member paths (`"%s/%u.%s"`, the host-testable
   `arc_member_path` chip), scatter records into the world object's id tables,
   allocate the id-4 all-1 flag array + the third `W·H` overlay grid, run the
   scroll-origin math (`FUN_00590ae0`) and the town-index remap (`DAT_006de4e0`,
   gated by `DAT_006de4b0`). Still wants the **world-object struct** sketched
   first (the `in_ECX + 0xc3xx`/`+0x4xx`/`+0xc6xx` field map).
2. **navmap `.dat` readers** (`FUN_00444d30`) — `nav_matrix`/`matrix_int`/
   `nav_vec`; `matrix_int` is the per-cell-read outlier (quirk #33). Independent
   of the town orchestrator; uses the same `arc_read_member`.
3. *(deferred)* cursor RGBA lerp (Inc-5, SGL DLL) + lingering gold-fade curve.

## 2026-06-02 (pm15) — `.spawn`/`.nodes` record-list parsers PORTED + a swapped-format doc bug fixed

Took the top pm14 next-pick: port the `.spawn`/`.nodes` readers (`FUN_0058eb30`,
the direct caller of the just-ported `town_parse`). Landed as two pure parsers
with a host test driven by **real extracted `0.spawn`/`0.nodes`**, matching the
pm14 `.town` pattern. While confirming the formats I found — and corrected — a
**latent contradiction the pm13 writeup left behind**.

### The doc bug: the two files' formats were swapped

pm13's `save-load.md` claimed `.spawn` and `.nodes` shared one flat format and
mapped `.nodes`→table `0xc69c` / `.spawn`→`0xc670`. That **contradicted the same
doc's trace annotation** (`+0x26d` reads `.spawn`, `+0x354` reads `.nodes`).
Settled it empirically: extracted both files and parsed each under both
candidate formats. Decisive — each parses cleanly to EOF under exactly one and
overruns under the other:

- **`.spawn`** (528 B) is **flat**: `{i32 id, i32 count, (a,b)×count}*`. 5
  buckets, ids 0..4, counts 17,15,1,10,18. Tables `0xc688`/`0xc69c`. The `(a,b)`
  look like spawn `(x,y)` (the y-column is sorted within a bucket).
- **`.nodes`** (2704 B) is **nested**: `{i32 id, i32 node_count, (i32
  pair_count, (a,b)×pair_count)×node_count}*`. 5 buckets, node_counts
  24,3,3,1,29. Tables `0xc658`/`0xc670`. Each node carries its own neighbour
  list — the town path-graph adjacency.

So the first read block (flat) reads `.spawn`; the second (nested) reads
`.nodes` — exactly opposite to the old prose. The trace annotation was right all
along; the format paragraph was backwards. Corrected in `save-load.md` with a
visible correction note.

### Landed

- `src/townrec.c` / `src/townrec.h` — `spawn_parse` (flat) + `nodes_parse`
  (nested): the two pure walks over already-read buffers, in file order, tagged
  by id. Faithful to `FUN_0058eb30`'s inner loops; defensive length checks added
  (like `town_parse`) so a truncated member fails cleanly instead of reading OOB
  / allocating on a wild count. The stateful rest of `FUN_0058eb30` (CArcFile
  read, id-indexed table scatter, the id-4 all-1 flag array, the third overlay
  grid, scroll-origin math, town-index remap) is left to the orchestrator port.
- `tests/test_townrec.c` (+ Makefile wiring, fixtures rule extended to the
  `0.town`/`0.spawn`/`0.nodes` triplet, `.gitignore`): real fixtures (values
  pinned from the dump) + synthetic edges (empty file, zero-count bucket,
  zero-node group, zero-pair node, every truncation point). 65 checks; full host
  suite **376/376** under ASan/UBSan. Ledger 43 touched / 23 tested.
- Docs: `save-load.md` (corrected + confirmed-format tables + fixture shas),
  `engine-quirks.md` #35 (depth mismatch + the id-4 all-1 flag array),
  `ROADMAP.md` M2 card, this entry.

### Engine quirk noted (#35)

`.spawn` and `.nodes` share an outer `{id, count}` header but differ by one
nesting level (flat vs nested), stored in separate table banks — the trap that
swapped the pm13 doc. And the `.nodes` bucket with **id exactly 4** gets a free
`node_count`-byte flag array (`[ECX+0xc59c]`) with every byte hand-set to 1 — a
runtime "all active" bitset, not file data, special-cased to one magic id.

### Next session — likely picks

1. **`FUN_0058eb30` orchestrator** — now that all three parsers
   (`town`/`spawn`/`nodes`) exist as tested units, wrap them into the real
   stateful world-load: the CArcFile path-build+read over the CPR, scatter
   records into the world object's id tables, allocate the id-4 flag array + the
   third `W*H` overlay grid, run the scroll-origin math (`FUN_00590ae0`) and the
   town-index remap (`DAT_006de4e0` table, gated by `DAT_006de4b0`). Blocked on
   first porting the world-object struct + the `CArcFile` wrapper
   (`FUN_004027{40,60,80,a0,860}` over `src/arc.c`).
2. **CArcFile wrapper** (`src/arc.c` extension) — the path-build + whole-file
   read shared by all three M2 parsers; the smallest unblocking chip for #1.
3. **navmap `.dat` readers** (`FUN_00444d30`) — `nav_matrix`/`matrix_int`/
   `nav_vec`; `matrix_int` is the per-cell-read outlier (quirk #33).
4. *(deferred)* cursor RGBA lerp (Inc-5, SGL DLL) + lingering gold-fade curve.

## 2026-06-02 (pm14) — `.town` terrain-grid reader PORTED + format confirmed

Took the top pm13 next-pick: port the `.town` reader (`FUN_0058e8c0`), the
smallest self-contained M2 slice — it yields the iso terrain grid (W, H, two
4-byte-per-cell tile layers + trailer) that feeds the eventual scrollmap render.
Landed as a pure parser with a host test driven by a **real extracted
`0.town`**, so the format is now confirmed end-to-end rather than inferred from
the decompile. RE-port + test + docs; first M2 *port* (M2 was RE-only before).

### Format confirmed against a real `0.town`

pm13 flagged the cell/trailer semantics as "wants a hex dump, blocked on
`cpr.py` choking on `p2arch*_eng.cpr`." **That block was stale** — `cpr.py
verify` passes all 6485 entries (0 bad, 0 overlap) and `list` walks all 86
chunks cleanly. Dumped `iso\towns\0.town` straight from its index offset
(`0x08fa0220`, 231 450 B) → `tests/fixtures/town/0.town` (sha256 `ea4c496c…21fa`).
Parsed: tag `0x0100`, **W=128, H=226** (28 928 cells), trailer
`{field_a=67, field_b=74, field_c=0, field_d=0}`. Matches `FUN_0058e8c0`'s reads
to the byte. Sample cells: `layer0[0]=0x142` (tile id), `layer1[3]=0x01000000`
(`flags=1`).

### Landed

- `src/town.c` / `src/town.h` — `town_parse(buf, len, town_index, &town)`: the
  pure parse (header → two verbatim 4-byte-cell layers → 4-i32 trailer →
  `index>0xC0` field gate) over an already-read buffer. Faithful to
  `FUN_0058e8c0`; the file-I/O plumbing (CArcFile path-build + read) and the
  grid-reuse / runtime third-overlay-grid bookkeeping (`FUN_0058eb30`) are left
  to the world-load orchestrator port. Both PE builds green; ledger now 42
  touched / 22 tested (only `FUN_0058e8c0` claimed — the caller mention is by
  bare VA so it doesn't false-attribute).
- `tests/test_town.c` (+ `tests/Makefile`, `tests/fixtures/town/0.town`): real
  fixture + synthetic edge cases (index>0xC0 gate incl. the 0xC0 boundary,
  8-byte short trailer, malformed/too-short/zero-dim). 33 checks; full host
  suite **312/312** under ASan/UBSan.
- Docs: `findings/save-load.md` (confirmed-format table + port note + stale-
  `cpr.py` correction), `engine-quirks.md` #34 (dead pre-zero + verbatim cell
  copy), `ROADMAP.md` M2 card (`.town` → PORTED; next chips), this entry.

### Engine quirk noted (#34)

`FUN_0058e8c0` `memset`s both grids to 0 then overwrites *every* cell — the
pre-zero is dead on a fresh allocation (load-bearing only on the grid-*reuse*
path, which shares the code). And the decompiler's `u16 tile; u8; u8` cell
writes are just `dst[0..3]=src[0..3]` — a verbatim 4-byte copy. Our port
collapses each layer to one bulk `memcpy` and drops the dead zero; byte-identical
because the copy is total.

### Next session — likely picks

1. **`.spawn`/`.nodes` reader** (`FUN_0058eb30`) — the direct caller; flat
   variable-length record lists (`{id, count, {a,b}×count}`) into the town
   path/zone arrays, **plus** the third runtime overlay grid + the W/H-change
   grid-reuse logic the `.town` slice deliberately omits. Natural next chip:
   it's the function that drives `town_parse`.
2. **navmap `.dat` readers** (`FUN_00444d30`) — `nav_matrix`/`matrix_int`/
   `nav_vec`; independent of the town grid. `matrix_int` is the per-cell-read
   outlier (quirk #33).
3. **Wrap `town_parse` into a real loader** — CArcFile path-build + whole-file
   read (`FUN_00402760`/`004027a0` over `src/arc.c`) → first on-disk `.town`
   read in the drop-in, toward the **scrollmap render** (the visible M2 payoff).
4. *(deferred)* cursor RGBA lerp (Inc-5, SGL DLL) + lingering gold-fade curve.

## 2026-06-02 (pm13) — M2 binary save/scenario deserializer LOCATED + decoded

Took on the top pm12 next-pick: M2's long-standing open item — *"the binary save
deserializer is NOT in the decompiled INI loaders; locate the town/ship/world
binary reader."* Now **resolved**, via the ROADMAP-suggested method (a Frida
trace of the load path) plus static cross-check. New durable doc
`findings/save-load.md`; ROADMAP M2 card updated from "TBD" to a mapped reader
set. RE + one new read-only harness probe; no port code yet (the `.town` reader
port is the next chip).

### New tooling — `--arc-file-trace`

`tools/frida/openmare-agent.js` + `frida_capture.py`: hooks the **`Archiver.dll`**
exports the engine's binary reader is built on (`arc_CreateFile`/`arc_Read`/
`arc_ReleaseFile`) and emits one `{arc_open}`/`{arc_close}` per `CArcFile` to
`arc_trace.jsonl`, each carrying the filename, total bytes/Read count, and the
**EXE-side open-site backtrace mapped to Ghidra VAs** — i.e. the deserializer
that read the file. Read-only. (JS + PY syntax-checked; C test suite 263/263.)

### What the trace + static check found

Replaying `traces/new_game.jsonl` (`MAIN_MENU@1→SUBSCREEN@216→INGAME@339`), the
world loads as a **burst at frames 336–337**, just before `INGAME`. The reader
is a tiny `CArcFile` class (`FUN_004027{40,60,80,a0,860}`, vtable `0x66a7dc`)
over the CPR container — **there is no separate `.sav` parser; the world is
binary CPR members.** Files + their (static-verified) deserializers:

| file | bytes | deserializer |
|---|---|---|
| `iso\towns/N.town` (terrain grid) | 231 KB | `FUN_0058e8c0` ← `FUN_0058eb30` |
| `iso\towns/N.spawn` / `N.nodes` | <3 KB | `FUN_0058eb30` |
| `NavData\{nav_matrix,matrix_int,nav_vec}.dat` | up to 735 KB | `FUN_00444d30` |
| `iso/towns/stadtplatzNN.tow` ×24 | 29 KB ea | `FUN_004f9b40` ← `FUN_0051e8d0` |
| `missions_addon/*.p2m` ×66 | ~700 B | `FUN_005116f0` ← `FUN_00511270` |
| `iso\let|lcr\*` sprites ×1300+ | tiny | `FUN_00589360` (generic) |

**Orchestrators (static):** `FUN_00498760` (new game) and `FUN_004335b0` (load
save — the `0x4335b0` ROADMAP flagged) both drive the same readers, confirming
saves and fresh scenarios share one world-load path.

**`.town` format decoded** (`FUN_0058e8c0` reads the whole file in one
`arc_Read`, parses in RAM): `u16 tag, i32 W, i32 H`, then two W·H tile layers
(4 bytes/cell), then origin trailer. `.spawn`/`.nodes` are flat
`{id, count, {a,b}×count}` record lists.

### Correctness note logged

The open-site backtraces use `Backtracer.FUZZY`, whose frames past the leaf are
stale-stack guesses — one reported `FUN_004b21a0` (actually the view
visible-flag setter, quirk #28) as a caller of the town loader. Every non-leaf
frame asserted in the doc was re-verified against static callers, *not* taken
from the trace. Captured as **engine-quirks #32** (FUZZY caveat) + **#33**
(`.town` whole-file read; index-gated trailer).

### Landed

- `tools/frida/openmare-agent.js`: `installArcFileTrace()` + `arc_file_trace`
  config; `tools/frida_capture.py`: `--arc-file-trace` flag → `arc_trace.jsonl`.
- `docs/findings/save-load.md` (new) + INDEX row; `docs/findings/engine-quirks.md`
  #32/#33; `docs/ROADMAP.md` M2 card (binary deserializer → RESOLVED).

### Next session — likely picks

1. **Port the `.town` reader** (`FUN_0058e8c0`): smallest self-contained M2
   slice — yields the terrain grid (W, H, two tile layers) that feeds the
   scrollmap render (the M2 milestone goal). `.spawn`/`.nodes`/navmap readers
   are independent and can follow.
2. **Dump a real `0.town`** to pin cell-field semantics (`{u16 tileId, u8, u8}`?)
   and the trailer fields — either fix `tools/extract/cpr.py` (it chokes on
   `p2arch*_eng.cpr` with a 12-byte index-tail truncation error) or read the
   in-RAM buffer via a Frida hook at `FUN_0058e8c0`'s post-`arc_Read` point.
3. *(deferred)* cursor RGBA lerp (Inc-5, SGL DLL) + the lingering gold-fade curve.

## 2026-06-02 (pm12) — Menu click → sub-screen dispatch FULLY RESOLVED (M1's last RE chip)

Closed the pm11 "next chip": the per-item menu→sub-screen dispatch. The pm11
hypothesis (colormap hit-test lives "inside a child control's methods") was
**refuted by measurement** and the real, end-to-end chain is now decoded — from
a mouse click to entering a sub-screen, with the full item→target table. No new
sub-screen renders yet (those are M2 territory), so this is RE + a port wiring-
map + doc; the only port change is enriching the click stub.

### Refuted: the menu has no child controls

Extended `--screen-input-probe` to walk the menu subobj's child array
(`subobj+0x94`, count `+0xc0`). At the resting menu: **`arr=NULL count=0`**. So
the base-CView container `FUN_004b5d60` (`vtable[0x13c]`) has nothing to
dispatch and falls through to its tail `this->vtable[0x18]` — the menu's **own**
handler. The colormap test is not in a child; it's the menu screen itself.
(Also corrected: `FUN_004b5a90` @ `vtable[0x138]` is a control border/focus-rect
**draw**, not the hover hit-tester.)

### The full chain (all VAs absent from the Ghidra export — decoded via r2)

- **`FUN_0042f9b0`** (menu `vtable[0x18]`, the own `OnLButton*`): bounding gate
  `x<427 && y>186` → `item = colormap[y*stride(+0x2c) + x]` (base ptr `+0x27c`)
  → store `+0x28c` (=`0x6cc6c0`). `mode=1` (down) records pressed item `+0x290`
  + plays click SFX `FUN_00443150`; `mode=-2` (up) over the **same** item sets
  the **activate latch `+0x2b4`** (=`0x6cc6e8`); `mode=2` clears to 255.
- **`FUN_0042f4f0`** (menu `vtable[0x12c]`, the dispatcher): consumes the latch,
  `cmp item,7; ja skip`, then **`jmp [item*4 + 0x42f960]`** — an 8-entry jump
  table. Each case calls scene-push `FUN_004b90e0(ctx=0x6da5f0, controller,
  scene_id)` (AddTail to the scene list `[ctx+0xc]`), runs the controller
  modally (`vtable[0x120]` until −2), then pops with `FUN_004b9150`.

### Item → (controller, sceneId)  [jump table @ `0x42f960`]

| item | label | controller | sceneId |
|---|---|---|---|
| 0 Tutorial | `[0x6d9594]` | 10 |
| 1 Campaign | `[0x6cbb6c]` | 11 |
| 2 Single Game | `[0x6d1c7c]`=`FUN_00496c90()` | 3 |
| 3 Multiplayer | `[0x6cbb94]`=`FUN_00436ad0()` | 5 |
| 4 Load Game | `[0x6cbb7c]` | 6 |
| 5 Options | `[0x6cbdf0]` | 2 |
| 6 Credits | `[0x6cbaa4]` | 9 |
| 7 **Exit** | — (returns exit code −5) | — |

Exit pushes no scene → matches the port (only Exit wired) and the confirmed
quit-on-Exit. **Single Game** (item 2, sceneId 3) is the New-Game/city-selection
path — the same SUBSCREEN the recorded `new_game.jsonl` playthrough reaches.

### Landed

- `tools/frida/openmare-agent.js`: `--screen-input-probe` now also dumps the
  menu subobj's child-control array + each child's dispatch slots (read-only).
- `docs/findings/main-menu.md`: new §"Click → sub-screen dispatch (pm12)" with
  the full decode, item table, scene push/pop primitives, subobj field map; the
  pm11 "next chip" note carries a ⛔ correction.
- `docs/findings/engine-quirks.md` #31: "menu has zero child controls — it is
  its own colormap hit-tester".
- `src/menu.c`: `menu_on_click` now carries the recovered `MENU_TARGET[8]`
  wiring map (controller VA + sceneId) and logs it on click. Exit still quits.
  Build green (mingw, both PEs).

### Next session — likely picks

1. **M2 save loader** — trace the binary save deserializer (ROADMAP M2 card).
   The menu dispatch is now fully mapped, so wiring item *i* → sub-screen is
   blocked only on the sub-screens existing; **Load Game** (item 4) and
   **Single Game** (item 2) both lead into M2 (save/scenario load) territory.
2. **Port a sub-screen** (e.g. city/scenario selection, sceneId 3) so item 2
   can be wired through the recovered scene-push primitive.
3. *(deferred)* cursor RGBA lerp (Inc-5, SGL DLL) and the lingering gold-fade
   curve (`openmare-sgl`).

## 2026-06-02 (pm11) — Main-menu click dispatcher RESOLVED + a contradicting findings doc corrected

Took on M1's last open RE item: the **main-menu click handler** (only Exit is
wired in the port; the other items were "vtable-dispatched, not located
statically"). Two findings docs *contradicted* each other on `FUN_0043d030` —
`main-menu.md` said it's the in-game convoy handler, `main-menu-scene-state.md`
(pm5) said it's the menu hover/transition driver. Settled both by measurement,
then positively identified the real chain. No port code yet (the per-item
transition is one chip deeper); this is RE + tooling + doc correction.

### Refuted: `FUN_0043d030` is NOT the menu driver (3 call-trace experiments)

Hooked `0x43d030` via `--call-trace` (armed `1/1`, confirmed). It fired **zero**
times in all three: resting menu (~71 800 frames), full hover-sweep + Exit click
(process cleanly quit at f1607), and the full `MAIN_MENU@1→SUBSCREEN@216→
INGAME@339` playthrough (anchors confirm every transition). So `0x43d030` never
runs at the menu — it's the **in-game convoy/tab** driver (`main-menu.md`'s
original correction was right). The pm5 doc's byte-level A/B `set_visible` decode
is real code, but it's the in-game convoy tabs; the menu just shares the same
normal/gold two-layer pattern, which fooled the attribution. `menu_scene.c` is
unaffected (it reimplements behaviour; it never called `0x43d030`).
`main-menu-scene-state.md` now carries a ⛔ correction header.

### Identified: the real click-dispatch chain

```
OnLButtonDown FUN_004c0c20  →  FUN_004b9320 (forwarder, this=scene ctx 0x6da5f0)
   →  screen=[ctx+0xc]; subobj=[screen+8]; subobj->vtable[0x13c](x,y)
   →  FUN_004b5d60  (base-CView container OnLButtonDown)
```

Method: parsed the **MFC message map** statically (`AFX_MSGMAP_ENTRY[]` at
`.rdata 0x671084`, anchored on the known `OnMouseMove` pfn `0x4c0d30`) → the
mouse trio incl. `OnLButtonDown=FUN_004c0c20`. Then a live per-frame walk of the
resident screen object (new `--screen-input-probe`) resolved the menu's input
subobj = the **static object at `0x6cc434`** (vtable `0x66ccf8`), `vtable[0x13c]
= FUN_004b5d60`.

**Key unlock:** every "`0x6cc***` click global" the mem-dump oracle found is a
**field of the `0x6cc434` subobj** (`+0x124`/`+0x128` = last-click X/Y — verified
against `FUN_004b5d60`'s own stores; `+0x54` = screen-W; `+0x28c` = clicked-item
`0x6cc6c0`). That's why a `/x` immediate search for any of them returns nothing —
they're never absolute-addressed, only `[esi+disp]`. New **engine-quirk #30**
(FLIRT'd handler → forwarder → resident vtable → invisible to hooks under
global-poke replay).

### Tooling added (reusable)

- `tools/frida/openmare-agent.js` + `frida_capture.py`: **`--screen-input-probe`**
  — walks the scene-ctx (`0x6da5f0`) chain each frame and logs the *active*
  screen's mouse-handler VAs (rebased to Ghidra image-base) to `agent.log`. Works
  for any screen (menu / subscreen / in-game), independent of how input is
  driven. Read-only.

### Next session — likely picks

1. **The per-item dispatch (next chip):** `FUN_004b5d60` is the generic container
   handler — it walks the child-control array at `subobj+0x94` (stride `0x10`)
   and dispatches child vtable slots `[+0x38]`(hit-test)/`[+0xb0]`/`[+0xbc]`/
   `[+0xc0]`(activate)/`[+0x158]`. The colormap hit-test → `0x6cc6c0` write →
   screen transition is in there. Decode a menu child control to finish the
   menu→subscreen dispatch. (Then the port can wire item 2 → setup screen.)
2. **M2 save loader** — the binary deserializer trace (ROADMAP M2 card, still TBD).
3. *(deferred)* the cursor RGBA lerp (Inc-5, needs more SGL DLL RE) and the
   lingering gold-fade curve (`openmare-sgl`).

## 2026-06-02 (pm10) — Cursor "blown-out white" ROOT-CAUSED (P0 done) + deferred: the EXE blit has no RGBA source-alpha lerp

Took on "make the feather cursor 1:1 with retail (currently blown solid white)."
Ran the long-deferred **P0 runtime probe** (`tools/analyze/cursor_blit_probe.py`,
new) and a battery of cheap local sweeps. Result: the cursor cannot be fixed
from the EXE side; **deferred by the user** until more of the SGL DLL is RE'd.
No fix code landed — only the probe tool + doc corrections. The render is
unchanged (additive blend, the closest visible stop-gap).

### What was proven (all local/non-disruptive except one windowed retail probe)

- **The bug:** the drop-in draws the cursor via `sgl_DrawBitmapRect` →
  DLL worker `FUN_05014740`. For a 32-bit RGBA source that blit's `+0x37`
  index 3 is **additive** (`dst += src.rgb·α·constColor`), so the near-white
  feather (RGB≈233) clamps to white and the soft drop-shadow/AA blows out.
  Measured over a clean BG at (600,300): port mean `[197,178,138]` vs a
  correct source-alpha REF `[167,144,100]` (REF = the real `feder0003.tga`
  α-composited in PIL). Pushed BG | REF | PORT to the feed.
- **Not the blend byte:** swept `+0x37` 0..6 live — only opaque (0,1,2,4,6) /
  additive (3) / modulate (5). **No lerp.** Closest is 3 (MAD 34 vs REF).
- **Not the constant color:** swept `SetConstantColor` before the blit —
  white→additive blow-out, black→cursor vanishes, grey→half. cc.alpha ignored.
- **Two-pass multiply+add fails:** no index does `dst·(1-α)` (the "darken"
  candidates are opaque box overwrites), so lerp can't be synthesized. MADs got
  *worse* (83–88).
- **Runtime probe (the P0 ask):** dest secondary is **32-bpp confirmed**
  (pitch 3200 = 800×4, fmt byte 0x40), source is 40×40 32-bit RGBA, blend 3.
  **Retail never calls `FUN_05014740`** (45 s windowed loose probe at the menu →
  0 calls): retail composites the cursor through the SGL DLL's internal
  C2DAnimation path — the lerp path the EXE can't reach. Retail also
  `ShowCursor(0)`s, so it's engine-drawn, not an OS cursor.

### Corrections to prior RE (these were wrong)

- engine-quirk #22 "secondary is 16-bpp → can't composite RGBA" → **RESOLVED:**
  the secondary is 32-bpp; the 16-bpp R5G6B5 banding is a present/grab artefact.
- `sgl-renderer.md` "`+0x37`=3 = true source-alpha @ 32bpp" → **additive**, not
  lerp. It only looked right because the feather is near-white.
- `plans/sgl-impl-own-device.md`: the own-device path's *cursor* rationale is
  void (secondary already 32-bpp). The cursor fix is **Inc-5** (own/replicate
  the internal alpha-blit, or CPU-composite into the secondary CPU buffer). The
  own-device path is still valid for true 800×600 windowed present.

### Next session — the deferred cursor fix (Inc-5)

When the SGL DLL is further reversed: either (a) reproduce the C2DAnimation
internal alpha-blit retail uses, or (b) the simpler **CPU-composite**: read the
active-dest secondary's CPU buffer (`DAT_0506e984` → `+0x18` base, `+0x28`
pitch=3200, 32-bit) and α-blend the 40×40 feather in directly before the
end-of-frame `Blt_RC`. Both are pixel-perfect; (b) is far less RE and stays in
the drop-in's direct-surface style. New tool `cursor_blit_probe.py` is the
re-entry point.

## 2026-06-02 (pm9) — Inc-3 Phase B + Inc-4 LANDED: scene-model-driven gold + fade, wired + fade mechanism resolved by measurement

The menu hover is now driven end-to-end by the **CView scene model**: the frame
loop calls `menu_scene_set_selected(menu_hit_test(...))` + `menu_scene_render()`
(replacing the old inline `menu_draw`), the walk drives the per-layer SGL blit
(`menu_gold_blit`), and de-select kicks an **autonomous gold fade-out**. Both
the mingw build and the host suite are green (`menu_scene` **189/189**, up from
102; ASan/UBSan clean). Visual parity pushed to the feed.

### Inc-4 fade mechanism — RESOLVED by direct measurement (was the open ①/② Q)

The pm8 finding left open whether the gold fade is System ① (mode/ms-stepper)
or System ② (`+0x294` frame-clocked alpha). A DLL-export Frida probe
(`installSglDllExportProbes`, hooks `sgl_SetConstantColor`/`DrawBitmapRect`/
`SetRenderSource` in `ddraw_Dll.dll`) over the **full** hover→leave→fade window
(`mainmenu_hover_leave_wp128.jsonl`, f59–105, `until_frame=130`) logged **zero**
per-frame color/blit calls — every `sgl_call` was at frame 0, with 169 EXE
thunks + all 3 DLL exports attached. So:

- **System ② is not the menu mechanism** (its `0x4bb330`/`0x4bb870` thunks never
  fire per frame → menu layers don't populate `+0x294`).
- Retail's whole per-frame menu render runs through `ddraw_Dll.dll`'s **internal
  C2DAnimation path**, bypassing the named SGL exports entirely. The fade curve
  is inside the SGL DLL — an `openmare-sgl` task, unobservable from the EXE and
  irrelevant to our explicit-draw drop-in.

→ The faithful *achievable* curve for the drop-in is a per-frame alpha ramp at
the blit layer. Decode + decision in `findings/main-menu-scene-state.md`
§"Inc-4 RE" (RESOLVED pm9) and `findings/main-menu.md` (TODO → RESOLVED).

### What landed

- `src/menu_scene.{c,h}`: per-item `gold_alpha`; `menu_scene_render` steps the
  fade (selected → 255; others ramp by `MENU_FADE_OUT_STEP=11`); `set_selected`
  snaps the new item to 255 and leaves the old to fade. Blit signature gains
  `alpha`. The fade rides the **sticky force-render latch (quirk #28)** — a
  de-selected gold layer keeps being walked while alpha ramps, blit skips ≤0.
- `src/menu.c`: `menu_draw` retired → `menu_gold_blit(item,is_gold,alpha,rect)`
  (the scene's blit sink); `menu.c` now owns only assets + hit-test + click.
- `src/main.c`: `menu_scene_init()` + `menu_scene_set_blit(menu_gold_blit)` at
  bring-up; frame loop drives `set_selected` + `render`.
- `tests/test_menu_scene.c`: +`test_fade_out` (snap-on 255, monotonic ramp,
  zero at ~frame 23, re-hover re-snaps), alpha-aware sink. 189 checks.

### Visual verification (feed — user-confirmed "pretty close", 1 known gap)

- **HOLD** (full gold, frame 70): port|retail cropped 4× — mean |Δ|/ch ≈ **5.7**,
  gold position/extent/peak (`maxRGBsum=748`) match. Near-1:1. ✅
- **FADE-OUT** (port, hover→26-frames-after-leave): gold fully clears; endpoints
  match retail (`748→616`).
- **Known gap (user-flagged, DEFERRED):** retail has **lingering gold** the port
  doesn't — retail's fade has a slower tail / holds longer (corroborated by the
  gold-pixel counts: retail f88→f95 = 302→**355** *rises* mid-fade, while the
  port's linear ramp falls 166→153). The port's clean 255/11 decay is faithful
  in endpoints + ~duration but not in curve shape. This is the internal-ddraw
  curve (an `openmare-sgl` task, not EXE-portable) — **explicitly deferred**, not
  a bug to chase now. Do NOT "fix" by guessing; it needs the SGL DLL curve.

### Next session — likely picks

1. **Confirm visual parity** (you) — if the gold reads 1:1, M1's last visible
   chip is done. The **click handler** (other items' target screens, dispatched
   via vtable; only Exit is wired) is the remaining M1 behaviour, and it's a
   transition into M2 territory.
2. **M2 save loader** — trace the binary save deserializer (ROADMAP M2 card).
3. *(deferred, low-priority)* the **byte-exact fade curve** is an `openmare-sgl`
   DLL RE task (the SGL decompile export is itself a TODO) — not EXE-port work,
   and the linear curve is faithful for the drop-in regardless.

## 2026-06-02 (pm8) — Inc-4 RE: the CView transition/animation state machine (static decode + a pm6 correction)

Drilled the four Inc-4 fade port targets — `0x42f280` (`+0x9c` draw),
`0x4b2360` (`+0xa8` hide), the `+0x2c` mode-setter (`0x4023e0`), and the
stepper `0x4c78b0` — purely read-only (r2 + decompile). New section in
`findings/main-menu-scene-state.md` §"Inc-4 RE"; **no code** (the port + the
gold-mechanism decision both want a live trace — see below). New
**engine-quirk #29**.

### The correction

The pm6 finding said the `+0xa8` hide-kick "sets an anim mode via `+0x2c` …
and the view draw `+0x9c` steps *that channel* by `DAT_006dccf0`." That
**conflated two independent timed systems** on the view, which the byte-level
read now separates:

- **System ① — the transition state machine** (mode at `+0x04`, `0..3`).
  What `set_visible`'s hide actually kicks. Mode-setter saves old→`+0x08`,
  invalidates the view (→ Inc-2 repaint), and **plays a per-mode sound**. The
  stepper `0x4c78b0` advances it on a **`var_total_ms` (`0x6dccf8`) ms-clock**
  deadline (`+0xd8`), with first/repeat intervals (`+0xe0`/`+0xdc`) and a step
  counter (`+0xe4`). It's the **generic engine-wide UI transition tick**
  (polled by `0x43ed40`/`0x43edb0` and hundreds of screen drivers), not
  menu-specific.
- **System ② — the sprite-alpha loop** (`+0x294`, 8 channels). The `0x42f280`
  draw computes `alpha = ((chan[0] - DAT_006dccf0) * 255) / 1000` against the
  **per-frame** clock — a 1000 ms linear alpha ramp, *unconditional on the
  mode*. This is the only explicit per-frame alpha curve in the view code.

### So which one is the gold fade?

Open, and **the static binary can't say** — it's a Frida read of a menu-item
layer's struct during a live hover. System ② (the 1000 ms/255 alpha curve, ≈
the measured ~23 frames) is the leading candidate for the *visible* fade;
System ① is what the hover *demonstrably kicks* (and may push the fade into the
`ddraw_Dll.dll` blit, consistent with quirk #27). Either way the port keeps the
snap-toggle (`anim_on_hide = NULL`) until the live session.

### Engine-quirk #29 — view transitions play sounds for free

Every CView show/hide transition can play an AIL/Miles sample from a 4-entry
per-mode table at `view+0x70` (`-1` = silent), gated by the global sound-enable
flag `DAT_006dccdc`. The menu UI's per-action "clicks" are a property of the
**view transition primitive**, not bespoke menu code — which is why no
"play-click-on-hover" call exists at the menu layer.

### Next session — likely picks

The two top menu picks have **converged on one user-present session** — when
the gold layer is actually blitting there is something to both *wire* and
*watch fade*, and the same Frida attach answers the System ①/② question:

1. **Inc-3 Phase B + Inc-4, together (needs a user-present visual/Frida
   session).** Wire the SGL gold-atlas blit into `menu_scene_set_blit`, call
   `menu_scene_set_selected(menu_hit_test(...))` + `menu_scene_render()` from
   `main.c` (replacing `menu.c`'s inline fade); **then** Frida-read a hovered
   item layer to pick System ①/② and the exact curve, port the fade as
   `anim_on_hide`, and retire `menu.c`. Live-verify (call-trace diff + windowed
   eyeball of the gold snap/ramp). The RE groundwork is now complete on both.
2. **M2 save loader** (the other open thread, Frida-drivable now) — trace the
   binary save deserializer (`findings`/ROADMAP M2 card; the INI loaders are
   mapped, the binary town/ship/world reader is not). A good *autonomous*
   pick if a visual session isn't imminent.

## 2026-06-02 (pm7) — Inc-3 PORT Phase A: the 8-item menu scene model, host-tested (`src/menu_scene.c`)

Ported the **main-menu scene's per-item two-layer view model** — the PORT half
of Inc-3, on top of Inc-2's `src/view.c`. New module `src/menu_scene.{c,h}` +
`tests/test_menu_scene.c` (**102 checks**, ASan/UBSan clean). Both the mingw
production build and the host suite are green. No `main.c` wiring yet (that's
Phase B, below) — so zero live-render change, exactly the way Inc-2 landed
`view.c` before wiring.

### A/B layer roles resolved **statically** (no Frida hook needed)

The pm5/pm6 RE left one open question: which of each item's two `CView` layers
(A `+0x1c14`, B `+0x2354`) is normal vs gold, and the exact `set_visible` args
— the finding said it needed a live `+0xcc` hook. It didn't: **Ghidra had just
dropped the call arguments.** r2 on `FUN_0043d030`'s hover swap
(`0x43d141`–`0x43d191`) shows them outright:

```
new.A.set_visible(0)  ; hide normal   (push 0 @ 0x43d13d)
new.B.set_visible(1)  ; show gold     (push 1 @ 0x43d14a)
old.B.set_visible(0)  ; hide gold     (push 0 @ 0x43d161)
old.A.set_visible(1)  ; show normal   (push 1 @ 0x43d183)
sel[old] &= 0x7f ; sel[new] |= 0x80
```

→ **A = normal text, B = gold/highlight.** Same pattern in the confirm and
auto-unhover branches. Mileage: closed `main-menu-scene-state.md` open-Q#1 +
plan Inc-3 #3 from the static binary alone.

### What landed

- `menu_scene_init` — 8 items × 2 base-`CView` layers under a root container
  view; resting state = all-normal-visible / all-gold-hidden.
- `menu_scene_set_selected(n)` — the byte-exact swap: new item A→0/B→1, old
  item B→0/A→1 (retail's new-then-old order), `+0x204` bit-`0x80` swap;
  `n = -1` and out-of-range = hover-leave.
- `menu_scene_render` — walks the view list via `view_render_children`; each
  visible/forced layer drives an **injected** blit (`menu_scene_set_blit`), so
  the model is host-tested headless and the SGL bridge drops in at Phase B.

### Engine-quirk #28 — the force-render flag (`+0x0c`) is sticky

Verified along the way that **nothing clears `+0x0c`**: `set_visible` sets it
to 1 on every change, and no per-render method (`FUN_004b1980` blit,
`FUN_004b1ba0` post-draw, `FUN_004b1b50` set-dirty — the last clears the
*dirty* byte `+0x49`, a different field) writes it back. So a hovered item's
layers pass the walk gate forever after; the empty-invalid-rect path keeps it
harmless (retail's `view_base_blit` still calls the terminal raster at
`0x4b1a5e` regardless — the `IsRectEmpty` check only skips the *offset*, so
**view.c's unconditional sink call is faithful, not an Inc-2 gap**). Logged as
quirk #28.

### Next session — likely picks

1. **Inc-3 PORT Phase B (needs a user-present visual session)** — inject the
   SGL gold-atlas blit into `menu_scene_set_blit` (gold layer →
   `sgl_DrawBitmapRect(ATLAS[i])`; normal layer = no-op, text baked in
   `Hauptmenu.jpg`), call `menu_scene_set_selected(menu_hit_test(...))` +
   `menu_scene_render()` from `main.c` in place of `menu_draw()`, and
   live-verify (call-trace diff + windowed eyeball of the gold snap). Keep
   `menu.c`'s fade for the hide direction (or land with Inc-4) so the
   ~23-frame ramp isn't regressed.
2. **Inc-4 fade** — port `0x42f280`/`0x4b2360`/`+0x2c`/`0x4c78b0` to reproduce
   the ~23-frame ramp; wire it as the layers' `anim_on_hide`; retire `menu.c`.
3. **M2 save loader** (other open thread) — Frida-trace the binary save
   deserializer (card in ROADMAP.md).

## 2026-06-02 (pm6) — Inc-3 RE: the menu hover mechanism, fully located + gold-fade source resolved

Drilled **`FUN_0043d030`** (4029 B, the title→main-menu scene driver) — the
Inc-3 RE that the gold-hover port was waiting on. Pure read-only decompile +
r2; new finding **`findings/main-menu-scene-state.md`**. No code.

### What the menu actually is (byte-verified)

- The scene object holds **8 items** in per-item parallel arrays:
  `+0x1c4` target screen id, `+0x1cc` attribute, `+0x1d4` id, `+0x1f4`
  active flag, and **`+0x204` = the selection bitfield** (bit `0x80` =
  selected/hovered, bit `0x02` = activated). The **selected-index writer**
  is the swap `+0x204[old] &= 0x7f; +0x204[new] |= 0x80`.
- Each item owns **two `CView` sub-objects** (A `+0x1c14`, B `+0x2354`,
  stride `0xe8`) — the normal-text vs gold-text layers.

### `+0xcc` (`0x4b21a0`) ties the whole thing back to Inc-2

The highlight setter is `vtable+0xcc` = a **visible-flag setter**: it writes
the view's `+0x48` flag and, *on change*, calls `+0xd4` (invalidate) **and**
sets `+0x0c` (force-render). So `+0xcc` is the single writer that produces
the exact two hooks Inc-2 ported this session — which is *why* the `+0x0c`
force gate (`FUN_004b2220`) exists: a just-toggled gold layer must render on
the transition frame. Hover = `goldView->+0xcc(1)` / `normalView->+0xcc(0)`.

### Open question resolved (plan Inc-3 / quirk #27)

**The fade is CPU-side, in the view's own animated draw — no `ddraw_Dll.dll`
trace needed.** Gold on/off is a discrete `+0xcc` visibility toggle
(instant-on, matching the M1 capture). Hide kicks a fade-*out*: `+0xcc(0)`
calls teardown `+0xa8` (`0x4b2360`) which sets an anim mode via `+0x2c(1|3)`
rather than snapping invisible; the view base draw `+0x9c` (`0x42f280`)
steps that channel by `DAT_006dccf0`, gated once-per-interval by `0x4c78b0`
(`DAT_006dccf8`) — the measured ~23-frame ramp. So the faithful fade is the
**Inc-4** view-anim port, not a ddraw dependency.

### Composition with existing findings

Detection (colormap hit-test, `main-menu.md`, sets `+0x204|0x80`) →
reaction (this driver toggles the two view layers via `+0xcc`) → render
(Inc-2 dirty-rect walk repaints). The `+0x204` bit-0x80 is **not** the
`WM_MOUSEMOVE wParam & 0x80` of quirk #26 — same constant, unrelated.

### Next session — likely picks

1. **Inc-3 PORT** — stand up the 8-item scene + two view layers per item,
   wire `+0xcc` to the selection flags, build the `+0x8` view list and call
   `view_render_children` (Inc-2) from the frame loop; live-verify via the
   call-trace diff + windowed eyeball.
2. **Inc-4 fade** — port `0x42f280`/`0x4b2360`/`+0x2c`/`0x4c78b0` to
   reproduce the ~23-frame ramp; retire `menu.c`'s inline gold approximation.
3. **A/B layer roles** — one `+0xcc` Frida hook resolves which of
   `+0x1c14`/`+0x2354` is gold vs normal (and confirms the `p_hmenu01.bmp`
   atlas is the gold layer's source).

## 2026-06-02 (pm5) — CView object model Inc-2: base view class + dirty-rect scene-graph walk ported (host-tested)

Landed **Inc-2 of `docs/plans/cview-object-model.md`** — the view base
class + the per-frame scene-graph walk that draws the menu/title screens,
the foundation Inc-0 (pm4) was the gate for. New module `src/view.{c,h}`
with `tests/test_view.c` (30 checks, ASan/UBSan clean); both the production
mingw build and the host suite are green. Commit `dc6325d`.

### What's ported (all byte-verified with r2 against the retail exe)

- **View base data layout + vtable** (`view_base_vtable`): origin
  (`+0x14`), extent (`+0x2c`), visible (`+0x48`)/dirty (`+0x49`) flags,
  invalid RECT (`+0x4c`), parent (`+0x5c`), children (`+0x94`)/count
  (`+0xc0`)/selected-index (`+0xd4`), once-per-frame draw latch (`+0x10`),
  and the newly-RE'd force-render flag (`+0x0c`).
- **The 4 dirty-rect methods**, each VA-cited:
  - `+0xd4` invalidate-self `0x4b1b10` → `InvalidateRect({0,0,w,h})`.
  - `+0xd8` invalidate-rect `0x4b1ad0` → copy rect to `this+0x4c`, then
    **tail-chain the same rect up the `+0x5c` parent chain** (MFC style,
    no per-level union/offset — every ancestor's invalid rect becomes the
    leaf's rect).
  - `+0xe0` set-dirty `0x4b1b50` → clear dirty; NULL→`SetRectEmpty`; else
    **DeflateRect** (`0x6592c2`, decoded this session: `l+=,t+=,r-=,b-=`)
    then `SetRectEmpty` if any edge went negative.
  - `+0xc8` should-render `0x4b2200` → the `+0x48` flag.
- dims/clip accessors (`+0x40` `0x402470`, `+0x44` `0x4bdac0`, `+0x48`
  `0x4bdae0`, `+0x60` `0x402530`) + post-draw (`+0xdc` `0x4b1ba0`).
- **The walk**: `view_render_children` (`FUN_004b57c0`) +
  `view_render_node` (`FUN_004b96c0`). Render self at `{0,0,0}`, then for
  each child: skip NULL / not-(should-render OR `+0x0c` force); if the
  child index == parent's selected index, `invalidate()` it (**this is the
  corrected hover-gold trigger, quirk #27**); render at
  `parent_origin + node delta`.

### New facts decoded this session (folded into the finding)

- `0x6592c2` = MFC **`CRect::DeflateRect`** (margin form), used by `+0xe0`.
- `FUN_004b2220` = the **second render gate**: returns `*(u8*)(view+0x0c)`,
  OR'd with `should_render()` in the walk. New struct field `force_render`.
- `+0x60` set-clip (`0x402530`) writes the view **origin** (`+0x14/18/1c`);
  `+0x40` get-dims (`0x402470`) writes the **extent** (`+0x2c/30/34`).
  Confirmed the child-position accumulation in `FUN_004b57c0` is
  `parent_origin + node delta` (the Ghidra decompile scrambled the
  overlapping stack slots; r2 disasm is self-consistent).

### Deferred (by design — needs a live ddraw trace, deferred-verification)

The terminal pixel raster `FUN_004b1980 (+0xa0) → FUN_004bb140` is an
indirect jump into the SGL renderer; it's abstracted behind a **raster
sink** (NULL by default, so production behaviour is unchanged and there
are no callers yet) plus a target-select hook + render-suppress gate. The
exact screen-space rect math in `view_base_blit` matches the decompile but
its pos/origin placement awaits the trace. Building the live `+0x8` view
list at the scene singleton and calling the walk from `FUN_004b8a40` is
held for Inc-3 (the menu node has to exist before the list is non-empty).

### Next session — likely picks

1. **Inc-3 RE — drill `FUN_0043d030`** (4029 B, the title→menu scene
   state): the menu node class, where the 8-item child array + the
   `+0x94/+0xc0/+0xd4` fields get populated, and the **selected-index
   writer** (the `OnMouseMove` / `& 0x80` hit-test path, quirk #26). Then
   decide the gold-fade source: CPU per-item alpha (stepped by
   `DAT_006dccf0`) vs the `ddraw_Dll.dll` buffered blit. Pure read-only RE
   — no live verification needed.
2. **Inc-3 wiring** — once the menu node exists, build the view list and
   call `view_render_children` from the frame loop, then live-verify the
   walk via the call-trace diff (ported VAs move retail-only → overlap)
   and a windowed eyeball of the gold snap/fade.
3. **M2 save loader** (other open thread) — locate the binary save
   deserializer (Frida trace of the load path; card in ROADMAP.md).

## 2026-06-02 (pm4) — CView object model Inc-0 (RE foundation): both vtables enumerated; "+0xd4 gold" retracted as dirty-rect invalidation

Completed **Inc-0 of `docs/plans/cview-object-model.md`** — the gate that
unblocks the faithful main-menu hover (the M1 gold animation shipped as a
flagged approximation; this is the RE it was waiting on). Pure read-only
decompile + r2 byte-level work against `vendor/original/Patrician3.exe`; no
new code. Full writeup: **`findings/menu-render-callgraph.md` §"CView object
model — Inc-0 RE foundation"**; correction logged as **engine-quirk #27**.

### Both vtables fully enumerated (byte-verified)

- **View base `0x0066ccf8`** (the `+0x8` view-list nodes) and **C2DAnimation
  `0x006702f0`** (the 2 cursor objects, embedded inline at scene `+0x20`/`+0xf8`,
  ctor `FUN_004acdd0`). Dumped both with r2 `pxw`; mapped every dispatched
  byte-offset to its target VA and decoded the role. Slots below `~+0xe0` are
  **identical pointers in both** (shared base class); render/anim slots are
  overridden per type. Several targets Ghidra's export dropped (`0x4b1ad0`,
  `0x4b8660`, `0x42f280`) — recovered via r2 `pdf`/`pdr`.
- Recovered the **view object data layout** (`+0x14/+0x18` origin, `+0x2c/+0x30`
  extent, `+0x48` visible byte, `+0x49` dirty byte, `+0x4c` invalid RECT, `+0x5c`
  parent ptr, `+0x294` anim channels stepped by virtual clock `DAT_006dccf0`)
  and the **child-node layout** in `FUN_004b57c0` (`+0x94` array, `+0xc0` count,
  `+0xd4` **selected index** data field, `0x10`-byte nodes `{view*,dx,dy,dz}`).

### The headline correction (quirk #27)

The slot earlier writeups (and the M1 commit `138f78c`) called "the gold draw"
— `vtable+0xd4`, dispatched on the selected child in `FUN_004b57c0` — is
**not a rasterizer**. `+0xd4` (`0x4b1b10`) builds rect `{0,0,w,h}` and calls
`+0xd8` (`0x4b1ad0`), which copies it into the view's **invalid RECT**
(`this+0x4c`) and **tail-chains up the parent pointer** (`this+0x5c`): an MFC
`InvalidateRect`-style propagation, pure CPU rect bookkeeping. The repaint is
`+0xa0` (`0x4b1980`), `IsRectEmpty`-gated on the dirty rect. So **the 1-frame
gold snap = "selection invalidates the item → it repaints next frame," and
there is no per-frame alpha-ramp method to port** — retracting the M1 claim
that "the exact per-frame decrement lives in the `vtable+0xd4` handler." This
also explains why the M1 SGL-export probes only saw init/teardown: the
`Patrician3.exe` side just marks rects dirty; the gold pixels replay through
the internal `ddraw_Dll.dll` buffered path (quirk #22/#25 territory).

> ⚠️ Disambiguation trap baked into the decompile: parent **data field** `+0xd4`
> (selected child index, `in_ECX[0x35]`) vs **vtable slot** `+0xd4` (the
> invalidate method) — same number, unrelated.

### Construction located (Inc-0c)

Cursor/scene array: `CWinApp::InitInstance` (`FUN_00463240`) → `FUN_004b8940`
(populates `+0x1e8[2]`, sets `+0x214=0`, `+0x228=1`). The **interactive menu
view-list is NOT built at title-init** — on the title screen the `+0x8` view is
the inert static `.data` object `0x6cc434` whose Render slot is a no-op
(`winmain-and-bootstrap.md`). The 8 menu items + their selected-index/hit-test
are stood up by the title→menu scene state **`FUN_0043d030`** (4029 B) — now
the explicit **Inc-3 RE target**.

### Increment plan re-pointed

- Inc-1 (cursor) stays retired (blow-out = 16-bpp secondary, quirk #22).
- **Inc-2** (view-list dispatch) is now fully specified: port `FUN_004b57c0` +
  the 4 dirty-rect base methods (`0x4b1b10/0x4b1ad0/0x4b1b50/0x4b1980`) + the
  small base view class. No DLL dependency.
- **Inc-3** (menu node + gold) must come from `FUN_0043d030`. Open question
  carried forward: is the un-hover fade a CPU-side per-item alpha (stepped by
  `DAT_006dccf0`) or entirely inside the ddraw buffered blit? If the latter,
  the faithful fade needs a ddraw-DLL trace, not more exe static RE.

### Next session — likely picks

1. **Inc-2 — port the base view + dirty-rect walk** (`FUN_004b57c0` +
   `0x4b1b10/0x4b1ad0/0x4b1b50/0x4b1980`). Self-contained, no DLL dep; verify
   via the Phase-1 call-trace diff (the ported VAs move retail-only → overlap).
2. **Inc-3 RE — drill `FUN_0043d030`** for the menu node class + the
   selected-index writer (the `OnMouseMove`/`& 0x80` hit-test path, quirk #26),
   then decide the gold-fade source (CPU alpha vs ddraw buffer) — possibly with
   a ddraw_Dll.dll draw trace.
3. **M2 save loader** (other open thread) — locate the binary save deserializer
   (Frida trace of the load path; card in ROADMAP.md).

## 2026-06-02 (pm3) — TAS P4: port↔retail convergence — the port self-captures at anchors; `title` is now a parity bed + window-hide fix

Landed the **port-side anchor mirror** (the consistently-listed "next pick") and
wired the scenario harness's `port` target, so `tests/scenarios/title` is now a
real **port↔retail comparison** pushed to the llm-feed — the convergence the TAS
framework was built for. Also fixed two issues the user flagged live: the port's
window was visible under `--hide-window`, and the first anchor capture was black.

### Port-side anchor emitter — `src/anchor_trace.{c,h}` (+ unit test)

Pure-C, Win32-free edge detector mirroring the retail Frida agent's `anchorTick`
**exactly** (same derivation order: `INGAME` if `game_mode==10` > `SUBSCREEN` if
a sub-screen ptr is live > `MAIN_MENU` if the resting menu is up; emit on
state-change). The caller (`main.c`) builds an `anchor_world` snapshot each frame
and ticks it; the module emits via a sink. The port only reaches `MAIN_MENU`
today, so `SUBSCREEN`/`INGAME` stay un-fireable (their snapshot fields are 0)
until the port grows those screens — the derivation is already correct for when
it does. Unit-tested (`tests/test_anchor_trace.c`, 16 checks; the host suite now
builds two test binaries — `run_glcfg` + `run_anchor`).

### Port self-capture — `--anchor-trace` + `--capture-at-anchor NAME[+k]` (main.c)

The port emits its anchor stream (stderr always; `--anchor-trace <file>` JSONL
when the path is Windows-accessible — a Linux `/tmp` path fails to open, by
design, since the port is a Windows process) and, on a matching anchor, grabs a
BMP at `anchor_frame + k` via `sgl_GrabScreen`, copying the SGL-named
`Grab_NNNN.bmp` to a label-addressable `grabs/anchor_<label>.bmp`. No Frida — the
port links the same SGL DLL and grabs directly. The retail side already had the
same-named flag (agent), so **one scenario spec drives both targets**.

### Scenario harness `port` target — `tools/scenario-test.py`

`--target port` (and `both`) now runs `build/openmare-debug.exe` via
`run-openmare.sh` with `--capture-at-anchor` per declared anchor, collects the
labelled grabs into the run dir, and pushes a **port↔retail click-to-reveal
comparison** (retail golden | port capture) to the feed. The port bit-exact
self-regression diff is opt-in (only when a `golden-port` has been blessed); the
port↔retail delta is visual-only (cursor blow-out + the 2-cursor delta are known
title diffs, findings/main-menu.md). `title/scenario.yaml` declares
`targets: [retail, port]`. **Validated**: `title --target port` captured the port
menu and pushed the comparison; retail re-blessed at the new offset.

### Two live fixes

1. **Window visible under `--hide-window`.** Skipping the port's own `ShowWindow`
   isn't enough — the GOG `ddraw.dll` wrapper's D3D9 windowed device-creation
   path re-shows the focus window (and our own restyle hook *added* `WS_VISIBLE`).
   `winhook_install_ddraw_windowed` gained a `hide` arg: in hidden mode it drops
   `WS_VISIBLE` from the style rewrite, strips `SWP_SHOWWINDOW`/adds
   `SWP_HIDEWINDOW` on the wrapper's `SetWindowPos`, and IAT-hooks
   `ddraw.dll!ShowWindow` → `SW_HIDE`. (`ddraw.dll` does import `ShowWindow`,
   confirmed via objdump.)
2. **Black first-anchor capture → engine-quirk #25.** The port's `sgl_GrabScreen`
   lags the render by one frame; grabbing the entry frame of a screen
   (`MAIN_MENU` fires at frame 1) yields an all-zero buffer, while `+2…+15` are
   all identical real content. Fix: the `title` scenario captures `MAIN_MENU+5`
   (the menu is byte-identical for ≥120 frames, so the offset doesn't change
   pixels). **Never anchor-capture at offset 0 for a freshly-entered screen.**

### Tests / housekeeping

Host suite green (glcfg 32/32, anchor 16/16). Clean port build. The stale
retail golden (`anchor_MAIN_MENU.bmp`, offset 0) was replaced by
`anchor_MAIN_MENU+5.bmp` on re-bless.

### Next session — likely picks

1. **Eyeball the port↔retail comparison on the feed** (human checkpoint) — BG
   should be ~identical; cursor differs (position + 16-bpp blow-out, quirk #22).
   Confirm no *other* discrepancy crept in.
2. **Fix the grab one-frame lag (quirk #25)** so `+0` works — pin which
   surface `sgl_GrabScreen` should read vs retail's `end_of_frame` path; removes
   the offset workaround and makes entry-frame captures honest.
3. **`golden-port` self-regression** — once the comparison is human-blessed,
   `scenario-test.py title --target port --bless` records a port golden so the
   port's own output is bit-exact-gated run-to-run (catches port regressions
   independent of the retail delta).
4. **CView object-model port** (the other open thread) — Inc-2/Inc-3
   (view-list dispatch + selected-index gold) for the menu gold snap/fade
   fidelity gaps; needs the view base vtable + scene-singleton construction RE
   first (docs/plans/cview-object-model.md). Inc-1 (cursor) is retired (the
   blow-out is the 16-bpp secondary, quirk #22, not the object model).

## 2026-06-02 (pm2) — TAS P3: scenario regression harness + in-game determinism (rand/clock/`var_total_ms` pinned; trees still open)

Landed the **scenario harness** (TAS plan P3, the "now unblocked" next-pick) and
then went deep on **in-game determinism** at the user's request. Three entropy
sources pinned (menu/setup is bit-exact); the in-game landscape trees remain a
4th, deferred until the scene is ported.

### Scenario harness — `tools/scenario-test.py` (P3)

Mirrors openrecet's `scenario-test.py`, adapted to OpenMare's earlier stage
(retail ground truth; the port reaches only title/main-menu). `scenario.yaml`
schema: `trace`, `captures.{anchors,frames}`, `reference:` (visual-only, not
gated), `rng_seed:`, `targets:`. Per scenario: drive retail via
`frida_capture.run_capture` with the trace + `--capture-at-anchor` specs,
bless → `golden-retail/` keyed by capture **label** (`anchor_INGAME`, …) — which
is robust to the run-to-run absolute-frame jitter that openrecet's cap-index
works around, the structural win of anchor-relative capture — and bit-exact
same-target diff. Feed auto-push: a per-scenario montage of the ground-truth
states **plus** a golden-vs-run click-to-reveal `comparison` for the reference
captures (so non-tree discrepancies stay spottable while the tree drift is
ignored). Seeded scenarios: `title` (MAIN_MENU, bit-exact 2/2) and `new-game`
(SUBSCREEN bit-exact + INGAME/INGAME+5 reference). Validated live (3 passed,
0 failed; feed pushed).

Plumbing: `run_capture(capture_at_anchor=, anchor_trace=, rng_seed=, …)` (was
CLI-only); a shared `parse_anchor_spec`; the early-exit relaxation — anchor
captures fire mid-run (INGAME@339) so requiring `last_engine_frame >= max_frames`
(360) stalled the run to the duration deadline; now it exits as soon as all
captures are grabbed.

### In-game determinism — 3 of 4 sources pinned (`--rng-seed N`)

The user flagged in-game non-determinism ("more fog than last push") and asked
to fix it for good. Full RE writeup: **`docs/findings/determinism.md`** + quirk
**#24**. In order of discovery:

1. **CRT `rand` seed.** The engine has no custom LCG — its sole RNG is CRT
   `_rand` (`0x639c03`, 346 sites), seeded `srand(timeGetTime())` (`srand` =
   `FUN_00639bf6`@`0x639bf6`) at init + new-game start (`FUN_00547f10`). Agent
   hooks `srand` and overwrites the seed arg → menu/setup deterministic.
2. **Turbo virtual-clock origin.** Was wall-clock-seeded → absolute virtual time
   (animation phase) drifted. Pinned to a fixed base in determinism mode.
3. **`var_total_ms` (0x006dccf8).** Found via mem-dump diff (two pinned runs,
   `--mem-dump 0x6c0000:0x30000@339`, diff the `.bin`s): the one timer global
   that differed (~50448 ms). The frame limiter accumulates it; the lazy
   main-thread clock latch left the boot `DAT_006dccf0 = timeGetTime()` reading
   **real** time, so the first virtual frame's delta `= virtual_base − real`
   (≈224M ms, run-varying) got baked in. Surgical fix in the existing
   frame-counter hook: zero it + pin prev on the first virtual frame. Verified
   bit-identical after (224269141→2873).

A WinMain main-thread latch was tried for #3 and **reverted** — an
`Interceptor.attach` on `fn_winmain` (never returns) hangs Frida's script
unload at teardown. The in-limiter scrub needs no new hook.

### Trees — the open 4th source (deferred)

With 1–3 pinned, in-game still drifts ~58–92k px, isolated (diff mask) to the
**landscape tree canopies**. It's not rand/clock/`var_total_ms` (pinning all
three didn't fix it; pairwise run diffs vary in magnitude → a continuous
per-launch value, not a missed seed). Leading hypothesis: heap-layout-dependent
`_rand` consumption count before the tree render. **User call:** ship now, mark
INGAME `reference` (diff still pushed to the feed to catch *non-tree*
discrepancies), and pin the tree-sway phase once the scene is ported and the
derivation lives in our own code.

### Tests / housekeeping

`node --check` + `py_compile` clean; no C changes (host suite untouched). The
harness shells out to the existing feed tooling (`feed.py`, `comparison_page`).
Several orphaned `Patrician3.exe` processes were left on the frida host by
mid-run task kills during iteration — reap with resume-then-kill over the remote
device (a plain `dev.kill` leaves suspended spawns).

### Next session — likely picks

1. **Port-side `anchorTick` mirror** (`src/anchor_trace.{c,h}`) — once the port
   navigates past the title, emit MAIN_MENU/SUBSCREEN/INGAME so
   `--capture-at-anchor` drives **port** grabs and the `title`/`new-game`
   scenarios become true port↔retail parity (add `port` to `targets:`). This is
   the convergence step the harness was built for.
2. **Tree-sway phase** — revisit once the terrain/vegetation renderer is mapped
   (likely in `ddraw_Dll.dll`/SGL); re-run the mem-dump-diff method
   (`findings/determinism.md` §4) to find the heap-flavoured source, or pin the
   phase in our own port code.
3. **More scenarios** — the harness makes adding ground-truth states cheap
   (one `scenario.yaml`); seed the menu sub-screens / options as they're needed
   for parity work.

## 2026-06-02 (pm) — Fixed the `new_game.jsonl` → INGAME stall: scripted click was landing on the IME window

Root-caused and fixed the regression flagged in the 06-02 entry below. The
`traces/new_game.jsonl` replay now reaches **INGAME@339 deterministically
(3/3)** again, and `--capture-at-anchor INGAME` yields the canonical first
in-game frame on demand.

### Diagnosis (the three hypotheses, resolved)

Bisected the determinism puzzle: an **identical, committed** trace
(`md5 dfc329…`, unchanged since commit `0bd4842`) replayed to `INGAME@339`
on 06-01 (`runs/newgame-canon`) but stalled at `SUBSCREEN@216` on 06-02 (3/3).
So it was neither the trace nor my capture change.

- **(a) persisted-setting layout drift — FALSIFIED.** The new-game setup screen
  (`Home town` / `Starting year` / `Level of difficulty`) is **pixel-identical**
  between a working run (`journey/02_singleplayer_f230`) and a stalled run
  (`anchor_SUBSCREEN.bmp`, f216): 1342/480000 px differ, and *all* of them are
  the feather cursor at two positions. The confirm button had not moved.
- **(b) coarse SUBSCREEN — not the cause.** The f216 anchor *is* the new-game
  setup page (visually confirmed), i.e. the right screen.
- **(c) the confirm click never reached the engine — CONFIRMED.** The baseline
  (unmodified agent) reproduced it live: early clicks dispatch to the
  `Afx:…/Patrician 3` frame and drive `SUBSCREEN`, but the f326 confirm click
  was sent to **`MSCTFIME UI`** (the Windows IME helper top-level) instead of
  the game — so the engine never saw it, and `INGAME` never fired.

### Root cause + fix (`tools/frida/openmare-agent.js`)

The input-replay path posts each scripted event to `g_dispatch_hwnd` = "the
last HWND seen in `DispatchMessage*`". But the *thread's* pump also services
the foreign top-levels the CRT/OLE/TSF spin up (`MSCTFIME UI`,
`CicMarshalWndClass`, `OleMainThreadWndName`). When the IME pumped a message
between the f205 and f326 clicks — on its own OS schedule — `g_dispatch_hwnd`
latched onto it and the confirm click went there. Hence the non-determinism.

Fix: **`hwndBelongsToGame()`** class-gates the latch — `g_dispatch_hwnd` only
follows the engine's own windows (`Afx:…` class; the MFC frame + child views),
never the foreign helpers. Verdict cached per-HWND (the pump runs it hundreds
of times/sec). Tried identity (`== g_create_hwnd_a`) and a `GetAncestor(GA_ROOT)`
ancestor-walk first — **both wrong**: the engine routes input to the Afx frame,
a *separate top-level* from the render child, and `GetAncestor` of a top-level
doesn't return the frame, so those approaches filtered the game frame itself and
dropped every click (`runs/ingame-fix-{1,2}`). Class-based is also robust to the
MFC frame being destroyed+recreated during init (a fresh Afx HWND still matches).

Full RE writeup + the live HWND/class evidence:
`docs/findings/input-trace.md` §"The `g_dispatch_hwnd` IME-window-clobber bug";
quirk **#23** (engine routes input to the Afx frame, which shares its pump with
foreign IME/OLE/TSF windows).

### Validated against retail (remote frida `cutestation.soy:27042`)

- `runs/ingame-fix-{3,4,5}`: `MAIN_MENU@1 → SUBSCREEN@216 → INGAME@339`, **3/3**.
  All six clicks (incl. the f326 confirm) target the **one** Afx frame; the IME
  window is filtered (one `input_force: ignoring non-game dispatch HWND` line).
- `anchor_INGAME+5.bmp` (f344) is the new-game **starting-city view** (harbor +
  HUD; visually confirmed), 1280×1024 — note the in-game backbuffer is larger
  than the 800×600 menu. Early-exit made it a 1.7–2.5 s turbo run.
- `node --check` clean. No C changes (JS-only harness fix), host suite untouched.

### Next session — likely picks

1. **Scenario harness + auto comparison gallery (P3)** — now unblocked: with
   `--capture-at-anchor INGAME` reliable, mirror openrecet's `scenario-test.py`
   (seed trace + anchor-capture specs → run → auto-push the comparison atlas to
   the feed). The stable capture primitive it needs is in place.
2. **Port-side `anchorTick` mirror** (`src/anchor_trace.{c,h}`) — emit the same
   anchors from the port once it navigates past the title, so anchor-relative
   captures drive *port* grabs and port↔retail diffs align on anchor frames.
3. **Re-record is no longer required** — the 06-02 (am) note said INGAME ground
   truth would have to be re-recorded; the replay is deterministic again, so the
   recorded `new_game.jsonl` stands.

## 2026-06-02 — TAS P2: `--capture-at-anchor NAME[+k]` (anchor-relative BMP capture)

Landed the next TAS framework piece from the 06-01 plan: **anchor-relative
capture**. `--capture-frames` pins an *absolute* engine-frame index, which the
06-01 work flagged as non-deterministic across runs. `--capture-at-anchor`
instead grabs a BMP at the frame the named screen-state anchor
(`MAIN_MENU`/`SUBSCREEN`/`INGAME`) is *entered*, plus an optional `+k` offset,
written `frames/anchor_<NAME[+k]>.bmp`.

### Implementation (agent + driver, one commit)

- **Reuses the existing screenshot path** — no new capture mechanism. The agent
  (`anchorTick`/`armCaptureAtAnchor`) detects the state-entry edge it already
  computes for `--anchor-trace`, computes `target = entry_frame + offset`, and
  splices it into the same sorted `g_screenshot_frames_remaining` list the
  built-in `sgl_GrabScreen(2,0)` trigger drains. So anchor-relative and
  absolute captures are the *same* code below the arming step.
- `anchorTick` now runs its state derivation when **either** `--anchor-trace`
  **or** `--capture-at-anchor` is active (the edge detect is shared); anchor
  emission to `anchors.jsonl` is still gated on `--anchor-trace` alone.
- The fired `screenshot_triggered` event carries a `label` (`INGAME`,
  `SUBSCREEN+5`, …); the driver's `_sweep_grabs` names labelled grabs
  `anchor_<label>.bmp` instead of `frame_<NNNNN>.bmp`. The early-exit
  trigger-count now includes anchor specs (so a fully-fired run exits fast),
  but an anchor the replay never reaches just never fires — the duration
  deadline ends the run, no hang.
- CLI validates the anchor name + a non-negative offset.

### Validated live against retail (remote frida, `traces/new_game.jsonl`)

`runs/capture-at-anchor-subscreen/` — `--capture-at-anchor MAIN_MENU+120`
(entered f1 → grab **f121**) + `--capture-at-anchor SUBSCREEN` (entered f216 →
grab **f216**) + absolute `--capture-frames 218`. All three landed with the
right names; arming logs show the exact target math; the early-exit made it an
**0.8 s** turbo run. `anchor_SUBSCREEN.bmp` (f216) vs `frame_00218.bmp` (f218)
differ in only **678 px in a 40×40 box at (299,271)** — the feather cursor; the
whole new-game-setup BG is bit-identical, confirming the anchor grab is the
right screen at the intended (entry) frame.

### `new_game.jsonl` replay regressed: reproducibly stalls at SUBSCREEN

While validating, the `INGAME` target produced no file — and a follow-up showed
why: **3/3 runs today reach only `SUBSCREEN`, never `INGAME`** (`anchors.jsonl`
= `MAIN_MENU@1 → SUBSCREEN@216`, full stop), including **two clean anchor-only
runs with no capture at all** (`runs/ingame-determinism-{1,2}/`). So this is
**not** my capture change perturbing the replay — it's a genuine regression of
the `traces/new_game.jsonl` replay vs 06-01's `INGAME@339` "deterministic to
the frame" claim. (Capture-at-anchor handled it correctly — `INGAME` produced
no file rather than mislabelling a SUBSCREEN frame as the goal, the
graceful-degradation win over blind absolute `--capture-frames 339`.)

Diagnostics banked for the next session (from `ingame-determinism-1/agent.log`):

- **All three recorded click-pairs fire**: seq 6/8 @ f60 (lparam x599,y349 —
  the main-menu Single-Player click → SUBSCREEN@216), seq 58/59 @ f205
  (x271,y298), seq 109/111 @ **f326** (x678,y555 — the late "New Game confirm"
  bottom-right click that *should* drive SUBSCREEN→INGAME@~339). All return
  `ok=0` (SendMessageA LRESULT; 0 = WindowProc handled, not necessarily a miss).
- **The dispatch HWND swaps mid-replay**: early clicks target `0x65d0916`, the
  f326 click targets `0x1a7a0884` — the engine switched its input window
  entering the deeper subscreen. The late click *is* going to the live window.
- **Yet no INGAME follows the f326 click.** Hypotheses to chase next time, in
  order: (a) the New-Game setup screen layout differs from the recording
  because the engine persists last-used settings (so the fixed-coord confirm
  click lands off-target now); (b) `SUBSCREEN` is coarse — f216 may be the
  single-player submenu, not the new-game setup page the recording assumed;
  (c) the confirm needs a message the `suppress_real_input` queue filter eats.
  Start by eyeballing `anchor_SUBSCREEN.bmp` vs the recording's setup screen,
  and by sub-distinguishing SUBSCREEN (the coarse-anchor open item).

**Tests green:** 32/32 host C suite + glcfg unchanged; the new paths are
Python/JS validated by the two live runs above. JS `node --check` clean.

### Next session — likely picks

1. **Fix the `new_game.jsonl` → INGAME stall** (now the concrete blocker, see
   the diagnostics above). The replay reaches SUBSCREEN@216 deterministically
   but the f326 New-Game-confirm click no longer transitions to INGAME. Chase
   the three hypotheses (persisted-setting layout drift / coarse SUBSCREEN /
   suppressed confirm message) starting from `anchor_SUBSCREEN.bmp`. Until this
   is fixed, INGAME ground truth must be **re-recorded** (the project's
   record-the-complicated-ones flow) rather than replayed. Then
   `--capture-at-anchor INGAME` yields the canonical first-in-game frame on
   demand. The cursor-pin every-frame-vs-event-frame hardening is a likely part
   of the fix (the pin at agent.js:1624 only fires while the trace drains).
2. **Scenario harness + auto comparison gallery** (P3) — mirror openrecet's
   `scenario-test.py`: a seed scenario list (trace + capture-at-anchor specs)
   → run → auto-push the openmare|retail (or retail-only) comparison atlas to
   the feed. `--capture-at-anchor` is the stable capture primitive it needs.
3. **Port-side `anchorTick` mirror** (`src/anchor_trace.{c,h}`) — once the port
   navigates past the title, emit the same anchors so `--capture-at-anchor`
   drives *port* grabs and port↔retail diffs align on anchor frames.

## 2026-06-01 — TAS framework foundation: visual diff + llm-feed, --watch probe, synth_trace; first retail ground truth

Mirrored the openrecet **TAS framework** verification backbone into OpenMare
and used it to probe retail ground truth for the title→new-game path. Plan:
`plans/tas-framework.md` (mirrors openrecet's, adapted to our earlier stage).

### Tooling landed (commit 6ac5eab)

- **Visual diff + llm-feed** (mirrored, project-agnostic): `frame_io`,
  `pixel_diff` (amplified white-diff, BLACK=identical), `montage_frames`,
  `comparison_page` (interactive click-to-reveal atlas), `push_comparison`,
  `compose_comparison`, `feed_push_run`. Plus `compare_pair.py` — push ONE
  openmare|retail pair to the feed without the scenario-harness layout.
- **`--watch NAME=0xVA:type`** — per-frame ground-truth state probe in the
  Frida agent (typed reads, emit-on-change) + driver → `watch.jsonl`.
- **`synth_trace.py`** — author deterministic WM_* traces (move/click/key)
  from high-level ops; mouse-safe (pins `var_mouse_x/y` via lparam coords).

### Validated against retail (all pushed to the llm-feed, user-confirmed)

- **Title parity: 99.77% pixel-identical.** openmare|retail title via
  `sgl_GrabScreen(2,0)` (both 800×600 24-bit) differ in only the **2 cursor
  sprites** (1109 px, two corner clusters); the port renders the cursor
  **blown out** (max per-px Δ 672/765). The whole BG is bit-identical. First
  parity bug the new pipeline surfaced on its own — corroborates the
  16-bpp secondary-cursor diagnosis (2026-05-29 entry below).
- **New-game click works.** `synth_trace` "click Single Game" @(303,283) f200
  drives retail menu→**new-game-setup screen** at f210 (477k/480k px change),
  static after. End-to-end: synth → drive → click → screen transition.

### Anchors + first in-game frame (same day, after a user recording)

- **State oracle** (`--mem-dump` + `memdiff_state.py`): dumped a 192 KB global
  region across menu/single-player/in-game; the discriminators are a **game-mode
  flag `0x006c3b18`** (1=menus, 10=in-game) + a **sub-screen ptr `0x006c7b20`**
  (0 on main menu). No flat screen enum exists. Also pinned the menu
  click-dispatch globals (`0x006cc6c0` hit-item, `0x006cc558/55c` last-click).
- **Retail anchor emission** (`anchorTick`, `--anchor-trace` → `anchors.jsonl`):
  `MAIN_MENU/SUBSCREEN/INGAME` on transition. Mirrors openrecet `anchor_trace`.
- **User recorded** the new-game playthrough; distilled to
  `traces/new_game.jsonl` (focus → Single Player → New Game, ≤f400). Replays
  **deterministic to the frame**: `MAIN_MENU@1 → SUBSCREEN@216 → INGAME@339`.
  **First in-game frame = INGAME anchor ≈ f339** (starting scenario loads ~5
  frames after the New-Game click — no heavy load). The full journey
  (MENU/SINGLEPLAYER/INGAME/ESC) is on the feed.

### Open (see plans/tas-framework.md)

- **Pixel parity beyond the menu is gated on porting.** The port renders only
  the title/main-menu (= 99.77% parity already). Single-player screen + in-game
  are unported, so they're retail-only ground truth until ported; the framework
  now makes those diffs cheap the moment the port reaches them.
- **`SUBSCREEN` is coarse** — single-player menu, new-game setup, and the
  in-game ESC→quit menu all share `mode==1 && subscreen!=0`. Sub-distinguish
  later if needed.
- **Next framework pieces:** `--capture-at-anchor NAME[+k]` (robust anchor-
  relative capture), port-side `anchorTick` mirror (once the port navigates),
  scenario harness + auto comparison gallery.
- **Cursor-global oscillation** during replay (pinned coords flip on alternate
  frames); didn't break clicks but harden before long multi-click drives.

## 2026-05-29 (pm #2) — CView Inc-0 RE: cursor gap is a 16-bpp surface bug, not the object model

Picked up the planned **CView object-model port** (`plans/cview-object-model.md`)
at its gate, Inc-0 RE. The RE falsified the plan's Inc-1 premise and
re-pointed the cursor gap at the windowed-mode bpp blocker. No code shipped
(one throwaway winhook experiment, reverted); the value is the diagnosis +
three doc corrections.

### Cursor object model — fully characterised (Inc-0)

- `FUN_004b8940` (cursor init) decoded against r2: builds **2 inline scene
  objects** at CMainFrame `+0x20`/`+0xf8` (stride `0xd8`), stores pointers in
  the `+0x1e8` table, zeroes hotspots at `+0x1f0` (stride `0xc`) with a backup
  copy at `+0x1d0`, sets active index `+0x214=0` and render-enable `+0x228=1`.
- These are the **CScreenList C2DAnimation scenes** already in
  `winmain-and-bootstrap.md`: **scene[0] = mouse cursor (`feder0003.tga`),
  scene[1] = text cursor (`edit_cursor.tga`)**. The plan's "cursor-object
  array with a shadow layer" was a misread of that table.
- Per-frame draw = `vtable[0x27]`=`FUN_004ad540`→`FUN_004ad680`: a 4-channel
  blit loop (`+0x98`=keyA, `+0x9c`=keyB, `+0xa0`=rect[x,y,w,h], `+0xa4`=count),
  **one `FUN_004bb330` blit per channel — no separate shadow pass**.
- The **shadow is baked into `feder0003.tga`** (40×40 32-bit RGBA, soft
  drop-shadow in the alpha; user-confirmed). `+0x228` ≠ shadow; it's the
  views' render-enable flag (gates `SetZoomFactor+ClearBuffer+Begin3D` and
  per-view `vtable[0x130]`).

### The actual cursor bug — 16-bpp secondary surface

Headless grabs (cursor seeded via `--mouse`, `--grab-frame`) show the port's
feather as an **opaque blown-out white silhouette** — no translucency, no
shadow. Confirmed real (not transient: frames 12/30/50 pixel-identical) and
rigorously (composited real `feder0003.tga` source-alpha "over" the same BG
region; the port is opaque where the reference is see-through; user-confirmed
"blown out").

Root cause: the SGL **secondary surface is 16-bpp R5G6B5** (banding analysis:
R/B low-3-bits=0, G low-2-bits=0), where engine-quirk #22 says *no* `+0x37`
index composites a 32-bit RGBA texture. The drop-in passes `dims[2]=32` and
`screen+0x60` reads 32, and the D3D9 backbuffer is 32-bpp
(`BackBufferFormat=21`); forcing it to fmt-22 left the secondary 16-bpp — so
the **secondary's format is set independently of the backbuffer**, in the
wrapper's DirectDraw surface-creation. A genuine 32-bpp SGL grab exists from
05-25 (`grabs/Grab_0006.tga`), *before* the windowed override (`2b1255f`) —
strong evidence that forcing D3D9 `Windowed=1` is what dropped the secondary
to 16-bpp.

### Consequence for the plan

- **Cursor gap (#3) is de-scoped from the CView object-model port** — it's the
  same windowed-mode / 32-bpp-secondary problem as the STATUS top blocker, not
  a render-code or object-model gap. `plans/cview-object-model.md` Inc-1
  retired; engine-quirk #22 + the plan header corrected.
- CView plan now covers **only gaps #1/#2** (gold snap + un-hover fade =
  view-list + selected-index dispatch, Inc-2/Inc-3).
- **Next decision (user):** confirm with a `--fullscreen` grab that the native
  wrapper path gives a 32-bpp secondary + correct cursor (display-takeover
  risk; "likely fails under WSLInterop"), then pick the fix: (a) fullscreen
  for cursor-accurate captures, (b) coerce a 32-bpp windowed secondary, or
  (c) the `src/sgl_impl/` own-D3D9-device path.

---

## 2026-05-29 (pm) — harness cleanup: host-cursor clip + windowed retail

Front-loaded quality-of-life cleanup before the next port task, both
user-confirmed live. Commit `c680675`.

### 1. Host-cursor dead-zone — FIXED (the user-reported bug)

Running retail (even hidden) trapped the host OS cursor against a ~240 px
**left-edge dead zone** until a virtual-desktop switch cleared it. Root
cause (call-traced): the GOG wrapper **`DDRAW.dll` calls
`user32!ClipCursor(&rect)`** to confine the cursor to the game's 4:3 area
(`ClipCursor(240,0,1680,1080)` on a 1920×1080 desktop) — and Windows only
drops the clip on a desktop switch. The agent now rewrites every
`ClipCursor(non-NULL)→NULL` (default on; `--allow-cursor-clip` opts back
into native behaviour). User-confirmed: cursor free to the edge.

### 2. `--window-rect WxH[+X+Y]` — movable, sized titled retail window

Caption-style + `SetWindowPos` size/pos override + the `Windowed=1` flip.
Content fills it cleanly at the **desktop aspect** (`1280x720` on 16:9 —
user-confirmed "correctly scales… good enough for interactive use"); a 4:3
`800x600` window squishes (the wrapper presents at desktop 4:3 geometry).
For pixel-exact frames keep using `--capture-frames` (pre-wrapper 800×600
SGL grab, always correct regardless of the display window).

### Findings correction (`findings/gog-ddraw-wrapper.md` §CORRECTION)

The prior **"proven 1:1" back-buffer-shrink recipe actually CROPS a real
scene** (zoom + left gutter) — it was judged on a blank early frame. The
wrapper computes its present quad as the 4:3 fit of the desktop
**internally**; verified NOT sourced from `GetSystemMetrics` /
`GetAdapterDisplayMode` / `GetDeviceCaps` / `GetClientRect` / `WM_SIZE`
(all hooked — none fire from `DDRAW.dll` or none redirect the quad). True
4:3 1:1 small-window content would need a `ddraw.dll` present-path
decompile — deferred (low payoff for a dev window). Same crop bug latent
in `src/winhook.c`'s back-buffer rewrite (re-test when the drop-in renders
a real menu). Memory `reference_gog_ddraw_wrapper.md` corrected too.

**Tests green:** 6/6; hidden smoke confirms the cursor-clip hook installs +
releases fire (caller=DDRAW.dll).

**Stop point** — clean `/clear` boundary: harness cleanup is a complete,
verified, committed unit. **Next:** resume the planned **CView object-model
port** (`docs/plans/cview-object-model.md`) — Inc-0 done; Inc-1 = cursor +
shadow, which still needs the cursor-object **constructor** (fills `+0x1e8`)
and the **view base vtable** REd (see the prior entry's "Still to RE").

---

## 2026-05-29 — parity-diff Phase 1 complete; gold/fade/cursor gaps root-caused

Continuation. Goal: finish the call-graph diff machinery and use it to
localise the user's eyeballed menu gaps (retail snaps to gold in 1 frame +
fades on un-hover; retail cursor has a shadow ours lacks) against the **real
retail call graph** — methodically, not by tunnel-vision tuning.

### Phase 1 machinery — DONE + validated end-to-end

- **`tools/bisect_call_trace_vas.py` (chip 6, `1133a12`)** — binary-searches
  the engine-proper set for Frida-unsafe addresses. Run: 19 min → **4132/4137
  safe** (`tools/calltrace_vas_frida_safe.json`), 5 excluded: `0x42ef89
  0x463d20 0x4645aa 0x464980` (CRT/MFC init) + **`0x4b70c0`** (the main-loop
  driver `do{FUN_004b8a40()}while(-1)` — hooking it hangs the engine).
- **Boot-phase tracing + bring-up annotations (`021808a`)** — the port tracer's
  gate only opened inside the frame loop, so the whole bring-up chain was
  invisible to the diff (retail tags boot calls frame 0). Open the boot phase
  as frame 0; annotate WinMain `0x64be10`, sgl_boot_hardware `0x4bc680`,
  create_main_window `0x4c0a20`, sgl_attach_window `0x4bccc0`,
  sgl_load_archives `0x4bc880`, end_of_frame `0x4b8ff0`.

### Applied: whole-engine call-graph diff of the menu hover-redraw frame

Key gotcha: `force_redraw=0` in gl.cfg ⇒ retail only redraws on state change.
A static menu is limiter-only; you must **replay a hover** trace
(`tests/traces/mainmenu_hover_exit.jsonl`) and capture frames in the dense-
move window (move frames 403/405/… = 41 calls, 415/425 = 70 = gold
transition). Diff (retail frame 415 vs port menu frame): **overlap=2,
retail-only=34** (17 SGL jmp-thunks the port reaches via its own pointers +
**18 real menu-logic fns**), port-only=1 (limiter bucketing).

Reconstructed the call tree from `ret_va`: ported `main_loop_body 0x4b8a40`
calls 13 fns/frame; the 6 non-thunk unported children
(`0x4b18c0/4b1b10/4b1ba0/4b57c0/4b6e80/4b7020`) + dispatch-driven update entry
`0x4ad680` are the next ports. (`0x4b70c0` shows as main_loop's caller via
ret_va — independently confirms the bisect's one render-band exclusion.)
Full result + method: **`findings/menu-render-callgraph.md`**.

### Root cause + direction decision

Decompile of `FUN_004b8a40`/`FUN_004b57c0` shows all three gaps share **one**
root cause: retail renders the menu through an **MFC CView scene graph**
(CMainFrame+0x8 view list → recursive child-node walk, selected index
`this[0x35]` → `vtable+0xd4` = gold highlight) + **cursor objects** with a
shadow layer (`this+0x1e8[idx]`, `vtable+0xa0/0x9c`, `+0x228` extra layer).
The port draws flat inline. **User chose the faithful object-model port** over
tuning the inline approx (it's the shared foundation for every later screen).

### Next: CView object-model port (planned, foundation started)

**`docs/plans/cview-object-model.md`** — 5 increments, each verified by
re-diff (retail-only→overlap) + live eyeball: Inc0 RE foundation → Inc1
cursor+shadow (self-contained, fixes cursor gap) → Inc2 view-list dispatch →
Inc3 menu view + selected-index gold (fixes snap/fade) → Inc4 generalise.
Inc-0 done so far: object layout + view vtable slots characterised;
`FUN_004b9540` = active-cursor getter. **Still to RE:** the cursor-object
**constructor** (who fills `+0x1e8` — in the scene-init region; callers of
`FUN_004b70c0` at all.c ~35098/35526/35917/36657 set `+0x214` then loop) and
the **view base vtable**. Then Inc-1 cursor port (will need a live eyeball:
cursor + shadow tracks 1:1).



Long autonomous session (user stepped away mid-way, asked to keep landing
chips + leave carry-forward). Three threads:

### 1. M1 main-menu interactivity — DONE, ported to `src/` (`a503c48`)

Hover gold overlay + colormap hit-test + Exit→quit, all in `src/menu.c` +
`src/cpr.c` (archiver.dll `cpr_*` binding for CPU asset reads). Verified
headless: colormap parse matches the raw BMP at every test point; gold
keys magenta, fades, tracks the hovered item; Exit click quits. Key gotcha:
the SGL texture color-key only applies with load `flags=7`, and the
loader's own `+0x37`=1 blend honours it (forcing 3 = the cursor's index
renders magenta opaque). See the commit + `findings/main-menu.md`.

### 2. Parity-diff machinery — PLANNED + Phase 1 building

User asked to mirror openrecet's call-graph + mem-intercept diff system
(it accelerated openrecet's render-port convergence). Full design:
**`docs/plans/parity-diff-machinery.md`** (5 phases, 10 chips). Landed so
far:
- **Port-side call tracer** (`src/call_trace.{c,h}`, `b3f61d4`):
  `--call-trace <path>` + `CALL_TRACE_ENTER(0xVA)` probes. Annotated
  `main_loop_body` (0x4b8a40) + `frame_limiter` (0x4bd180); add more as
  functions get cleanly ported.
- **Retail-side emitter** (`openmare-agent.js` + `frida_capture.py
  --call-trace`/`--call-trace-vas-file`/`--call-trace-frames`): hooks every
  VA in `tools/calltrace_vas.json`, streams `{va,ret_va,frame}` per frame.
- **`tools/gen_calltrace_vas.py`**: default VA list = render/menu/input
  band 0x4b0000–0x4c2000 (324 fns, cheap + Frida-safe to start; `--all`
  for the full engine-proper set once bisected).
- **`tools/analyze/call_trace_diff.py`** (overlap / retail-only=unported /
  port-only=divergence, with `--align-on-first 0xVA` anchoring) +
  **`call_trace_view.py`** (per-frame table + ported? hint).

**Validated end-to-end** (retail vs port, menu-render frame): `overlap=2`
(the two ported+probed fns), `port-only=0` (no divergence), **`retail-only=
114`** — 114 unported functions retail runs in that render frame, all
flagged `[UNPORTED]` = the next port chips. Usage note: scope
`--call-trace-frames` narrowly — the menu-render frame alone emitted ~587k
events (every hooked VA fires many times); set-based diff dedups so one
frame suffices.

### 3. Frame-anchor non-determinism (user-flagged)

Absolute frame counts aren't deterministic across runs. The diff tooling
anchors via `--align-on-first 0xVA` (frame 0 = first fire of an anchor fn).
Retail-side 1:1 frame pinning is deferred (nice-to-have; later scenarios
are inherently non-deterministic anyway) — set-overlap over a post-anchor
window is the fallback.

### Carry-forward for next session (human verification deferred)

- **VERIFY (needs you):** run a hidden+turbo replay and move your real
  mouse — confirm it doesn't perturb the test (real-input suppression).
  And eyeball the M1 port menu live (hover gold + Exit) — `build/openmare.exe`.
- **Parity machinery next chips** (per the plan, in order): `bisect_call_
  trace_vas.py` (vet the full Frida-safe VA set) → `mem_watch.py` (Phase 2)
  → port `--sgl-trace` emitter + `render_diff.py` (Phase 3) → `--target
  port` driving in the agent + `scenario-test.py` + seed scenarios (Phase 4).
- **Port-driving gap:** the agent's input-force is gated on
  `g_is_retail_target`; to drive the PORT (for scenarios/diff), arm it for
  the port module too + source frame timing from the port (it reads
  WM_MOUSEMOVE, so SendMessage works). Small agent change.
- **M1 follow-up:** the non-Exit menu items are click-stubbed; their target
  screens (Single Game / Load / Options / Credits) are the next port
  milestones once the parity machinery is driving.

## 2026-05-29 — Mouse-input path RE'd + mouse-safe replay (hover & Exit verified)

Picked up the user's constraint on the input-replay harness: **it must not
take over the physical mouse** while they use the machine. That forced the
real RE of how the engine ingests mouse input — and overturned the
previous session's `GetCursorPos` claim.

### What the engine actually reads (supersedes 2026-05-29 GetCursorPos note)

The engine's **sole** cursor-position source is two globals,
`DAT_006dab50`(x)/`DAT_006dab48`(y), in logical 800×600 space. They're
written **only** by `OnMouseMove` (`FUN_004c0d30`) and read by the
per-frame poll (`FUN_004b8a40`: hover, hit-test, feather-cursor draw) and
the button handlers. No `GetCursorPos` polling for position; the
`SetCursorPos` calls in `FUN_004bce..`/`_bd340` only re-confine the OS
cursor on resize (so the earlier "FUN_004bccc0 clamps the cursor" reading
was a mis-ID — `0x4bccc0` is the window resize fn).

The writers sit in a **Ghidra-unanalysed gap** (`0x4c0c20`–`0x4c0d80`,
between `FUN_004c0a20` and `FUN_004c0e80`) — which is exactly why earlier
greps of `all.c` found no writer for the globals. They're the `CWnd`
message-map handlers (table `0x671040`): WM_MOUSEMOVE→`0x4c0d30`,
L/R button down/up→`0x4c0c20/_c60/_ca0/_ce0`. The button handlers read the
globals and **ignore the lParam**. Full table in `findings/input-trace.md`
§"RESOLVED 2026-05-29".

### Mouse-safe replay — implemented + verified

`openmare-agent.js` new default replay path (`input_via_globals`;
`--input-via-messages` falls back to the legacy pure-message path):
**pin** `var_mouse_x/y` every frame (beats stray real moves), `SendMessage`
WM_MOUSEMOVE for moves (drives `OnMouseMove`'s gold-latch dispatch,
verbatim coords, no OS cursor move), `PostMessage` for clicks (engine's own
pump, non-reentrant; handler reads the pinned globals). The harness only
ever `Memory.writeS32`s the globals + `Send/PostMessage`s — never
`SetCursorPos`/`mouse_event`/`SendInput`.

Verified against `tests/traces/mainmenu_hover_exit.jsonl` (windowed retail):
- **Hover gold tracks the cursor** — captured frames show Campaign / Options
  / Credits gold in turn as the recorded sweep descends (zoom_compare).
- **Exit click cleanly quits** — Frida detaches `process-terminated` at
  engine frame 1609 (~18 s, not the 90 s ceiling).

Pure global-poke alone moves the feather cursor but **not** the gold
overlay — the `SendMessage` is load-bearing (the hover latch lives in
`OnMouseMove`'s screen-dispatch `→FUN_004b93e0`, not the per-frame poll).

This **supersedes** the "Replay-fidelity blocker — message replay drives
nothing" note. The `distill_trace.py` ddmin scaffold's blocker (1) is
cleared; blocker (2) (turbo+capture) is still open. New harness signals:
`engine_shutdown` (WM_QUIT flag watch) + Frida `detached` reason in
`run.json`, so a self-quit no longer masquerades as a duration-ceiling hang.

### Harness test-mode hardening (same session, after user feedback)

Standard test mode is now **headless + turbo + capture** (user pref:
invisible windows, turbo, eye-of-gnome contact sheets — see
`feedback_test_harness_conventions` memory). Landed:

- **Headless+turbo capture fixed** (`14d4832`). The "no BMPs / last frame
  drops" symptom was a sweep bug: the engine reuses `Grab_0000…` filenames
  each run, so the name-only diff missed the overwritten first grab and
  shifted every label. Now: snapshot `{path:mtime}`, detect name-new **or**
  mtime-advanced, order by the engine's numeric grab counter (not `/mnt/c`
  mtime, too coarse under turbo). Verified: 3/3 frames, correct labels
  (Tutorial/Campaign/Options gold), 1.8 s.
- **Real-input suppression** (`e4bfdfb`, `--suppress-real-input`, auto-on
  for hidden replays). Engine pumps `PeekMessageA(hwnd=NULL)`, so a hidden
  window still gets the user's real mouse/keyboard (their cursor lights up
  items). Agent rewrites real mouse/keyboard pump messages → `WM_NULL`;
  injected input (all `SendMessage` in this mode) bypasses the queue.
  Verified replay still drives hover+Exit; the subjective "live cursor no
  longer perturbs" check is pending a user session (can't synth OS input
  headless). Also confirmed SendMessage clicks cleanly quit (the earlier
  "freeze" was only an undetected process exit).

### Next session — likely picks

1. **Port M1 to `src/`** — now fully unblocked + the retail behavior is
   capturable for diffing: colormap hit-test + `p_hmenu01` gold overlay +
   Exit→quit (see `findings/main-menu.md` §"Port plan").
2. Replay window comes up **maximized**, not 800×600 (gold tracked fine via
   logical-coord pinning, but a fidelity note worth chasing).

---

## 2026-05-29 — M1 main-menu RE: hover/Exit fully spec'd + windowed input harness

Picked M1 (PROGRESS pick #1). Turned into an RE + infra session — the
implementation is now fully spec'd and teed up, not yet landed in `src/`.

### Re-scoped M1 after empirical findings (see `findings/main-menu.md`)

The menu is **already visible** — the items (Tutorial…Exit), logo, coins are
baked into `Hauptmenu.jpg`, which the drop-in already blits. So M1 is
*interactivity*, not a "transition." Two prior identifications were **wrong**
and are corrected in `findings/main-menu.md` + `ROADMAP.md`:

- A `scene0_channel_dump` of retail at the menu draws **only** BG (ext
  `0x6cc5d0`, key 6) + feather cursor (`scene[0]`, key 15000) + text cursor
  (`scene[1]`, key 15001). So **`scene[0]`/`scene[1]` are the cursor layers**,
  not title/menu scenes (supersedes `winmain-and-bootstrap.md`).
- **`FUN_0043d030` is not the menu dispatcher** — it's an in-game
  convoy/screen-tab handler (8 slots each with a town index, modal dialog,
  single/MP flag). The ROADMAP M1 card pointed here; fixed.

### Hover mechanism — fully RE'd (empirical, Frida on retail)

User confirmed hover "fades the text to bright gold." It's a **bitmap blit**,
not text (an `sgl_DrawText` trace caught 0 menu text draws; a `DrawBitmapRect`
trace caught it). Two assets, both `images/Options/`:

- **`hmenu_colormap.bmp`** (800×600, palette idx **0–7 = items, 255 = bg**) —
  the pixel-perfect **hit-test mask**. The on-screen item rects overlap in y
  (slanted ledger), so bbox testing is wrong; the colormap isn't.
- **`p_hmenu01.bmp`** (251×624, magenta color-key) — the gold-label **overlay
  atlas**. Per-item `(src_y,w,h,dst_x,dst_y)` table captured (in the finding).

Exit (item 7) just quits, no dialog. No globe on the main menu (`Kugel_*` is
sub-menu). **Validated:** mapping the recorded hover sweep through the
colormap recovers the exact item order (Tutorial→…→Exit).

### Infra built/verified (user requests this session)

- **Windowed retail harness** — `frida_capture.py --force-windowed
  --keep-window-style` runs retail in a window (forces D3D9 `Windowed=TRUE` +
  stops the wrapper's WS_POPUP restyle). Verified visually (frame 60 grab).
- **Input record/replay** — `--record-input` → `input.jsonl`; replay via
  `--input-trace … --force-input`. Headless replay (`--hide-window`) still
  captures frames. **Caveat:** message-only replay reproduces clicks but NOT
  hover (engine reads `GetCursorPos`; needs `SetCursorPos`). Trace fixture:
  `tests/traces/mainmenu_hover_exit.jsonl`.
- **`tools/analyze/zoom_compare.py`** — NEAREST zoom + side-by-side(+diff)
  for pixel-level inspection (openrecet `render_sidebyside_zoom` factored out;
  user rule: ≥3:1 for single-pixel detail).

### Next session — implement M1 (no user needed)

Port per `findings/main-menu.md` §"Port plan": load colormap (CPU hit-test) +
`p_hmenu01` (magenta-keyed texture); per-frame `item = colormap[my][mx]`,
per-item fade alpha, blit hovered item's atlas region via `SetConstantColor`;
`WM_LBUTTONDOWN` over Exit → `PostQuitMessage`. Then verify with the windowed
harness + zoom_compare against retail.

---

## 2026-05-29 — Title-cursor alpha fixed: bpp=32 + blend index 3

Picked the user-flagged cursor bug (PROGRESS pick #1). The in-engine
feather cursor rendered as an **opaque black box** with the feather
inside it — alpha-zero border pixels showing as black instead of the
parchment BG. User-confirmed the final fix renders "perfect."

### Root cause — two coupled pixel-format mistakes

1. **`sgl_attach_window` hardcoded `bpp=16`.** The 4-element dims[] commit
   (`b2f172d`, 2026-05-25) picked 16, landing *after* the session where
   the cursor last worked (`2c6f8d1`, 05:35 same day, which ran at an
   uninitialised bpp). gl.cfg and retail both run `col_depth=32`. A
   16-bpp secondary surface cannot composite the 32-bit RGBA cursor.
2. **The `+0x37` blend-mode byte is indexed by surface bpp.** It selects
   a rasterizer blend routine from a table keyed on the secondary
   surface's format, so the "source-alpha" index is *not* portable. The
   old `findings` reading of "index 2 = source-alpha" was taken at the
   uninitialised-bpp state and does **not** reproduce at 32 bpp.

### How it was pinned (empirical, not winhook/not bpp-alone)

- Reproduced the black box in a grab (pinned cursor at a fixed pos for a
  reliable capture). Confirmed it persists in **both** windowed and
  `--fullscreen` (no-winhook) paths → ruled out the M0b winhook change.
- Dumped the cursor texture struct: `+0x20`=`(40,40)`, `+0x28`=pitch
  `0xa0`=40×4 → confirmed 32-bit RGBA with alpha plane present; `+0x37`
  was correctly 2 at draw time. So the byte *was* set — the meaning was
  wrong.
- Swept `+0x37` 0..5 at forced **16 vs 32 bpp**, grabbing each. Result:
  at 32 bpp **index 3** is true source-alpha (correct colour + alpha);
  index 5 is colour-modulated; 0/1/2/4 opaque. At 16 bpp *no* index works
  (3 keeps alpha but blows colour to a white silhouette).

### Fix

`src/main.c`: pass `bpp = g_glcfg.col_depth` (32) to `sgl_InitScreen`, and
poke `g_tex_cursor[+0x37] = 3`. Documented as **engine-quirk #22** and a
rewritten `sgl-renderer.md` §"Texture blend-mode byte" with the per-bpp
table. Host suite 32/32. Committed `1a780ef`.

### Next session — likely picks

1. **M1 — title → main-menu transition** (the next visible milestone;
   fully scouted in `ROADMAP.md`: entry `FUN_0043d030`, scene index
   `CMainFrame+0x214`, scene[1] populate via `FUN_004acf90`). Cleanly
   diff-able now that the title renders 1:1 windowed with a correct cursor.
2. M2 save-load / M3 world tick (need Frida; see ROADMAP.md).

---

## 2026-05-29 — M0b root cause nailed: the GOG ddraw.dll wrapper owns the window

Picked M0b (true 800×600 windowed) since it was the milestone explicitly
blocked on a **user-present visual session**, and the user was present.
Ran the empirical investigation end-to-end with live confirmation.

### What we proved (durable — see `findings/gog-ddraw-wrapper.md`)

- **The window takeover is the GOG `ddraw.dll` wrapper, NOT the SGL DLL.**
  A user32 backtrace tracer (`tools/analyze/window_takeover_trace.py`)
  caught, during `sgl_InitScreen`, three calls from `DDRAW.dll`:
  `SetWindowLongA(GWL_STYLE, WS_POPUP)` + `SetWindowLongA(GWL_EXSTYLE,0)`
  + `SetWindowPos(0,0,1920,1080)` — turning our 800×600 caption window
  into a borderless desktop popup. The SGL's windowed path is provably
  benign (coop level `DDSCL_NORMAL`; `activate` takeover gated on
  `screen+0x50` which reads 0; its window subclass `FUN_05024850` merely
  resizes the back buffer on `WM_SIZE`). Back buffer is correctly 800×600.
- **The gate is the window CLASS NAME.** Decompiling the wrapper
  (`tools/ghidra-headless-ddraw.sh` → `docs/decompiled-ddraw/`,
  imagebase `0x18000000`): `FUN_1801c870` and the fn at `0x1801ec00` do
  `GetClassNameA(hwnd)` → `strcmp "VideoRenderer"`; **match** →
  reposition only, **else (the game window)** → the WS_POPUP +
  desktop-size takeover. `"VideoRenderer"` is the DirectShow video-window
  class (intro-movie special-casing), so the game window always gets
  borderless'd.
- **`dxcfg.ini` is read but can't decorate the game window (this build).**
  Wrapper reads `[dxcfg]` from the game-dir file via
  `GetPrivateProfileStringW`; valid value tokens are `desktop/windowed/
  fullscreen/application` (no resolution strings — `display=800x600` is
  rejected). With CRLF preserved (bare-LF edits silently mis-parse), the
  wrapper *does* read `display=windowed`/`presentation=windowed`, **but
  the window stays borderless**.
- **Working override (Frida-proven, user-confirmed windowed):** rewrite
  the wrapper's own `SetWindowLongA`(→`WS_CAPTION`)/`SetWindowPos`(→800×600)
  calls. Window becomes a real caption window — **but the BG renders
  scaled-down** because the D3D9 swapchain is still desktop-sized
  (`display=desktop`). A 1:1 windowed result also needs the swapchain at
  800×600. (Method noted in the findings doc + memory so it isn't lost.)

### Reusable harness fix

Frida `device.spawn` of a **console-subsystem mingw exe** hangs at CRT
init unless `stdio='pipe'` is passed (GUI retail doesn't need it) — this
was why both window probes saw "n=0". Fixed in
`initscreen_window_probe.py` + `window_takeover_trace.py`; both also stage
the drop-in next to the assets so the SGL DLL resolves under the env-less
spawn.

### M0b SOLVED — full 1:1 800×600 windowed recipe proven (user-confirmed)

Pushed past "understood" to a **working, user-confirmed** recipe ("perfect
800x600 window, 1:1"). It needs **two** runtime overrides of the wrapper,
together:
  1. **Window** — intercept the wrapper's `user32!SetWindowLongA`
     (GWL_STYLE → `WS_CAPTION`) + `SetWindowPos` (→ 800×600 client).
  2. **Swapchain** — intercept `d3d9!Direct3DCreate9` →
     `IDirect3D9::CreateDevice` (+ `IDirect3DDevice9::Reset`) and rewrite
     `D3DPRESENT_PARAMETERS.BackBufferWidth/Height` 1920×1080 → 800×600.
     The params already had `Windowed=1`; only the backbuffer size was
     desktop. Device creates `D3D_OK`, renders 1:1.

Reference impl + dev aid: `tools/analyze/force_windowed.py` (Frida).
Full RE + lever map: `findings/gog-ddraw-wrapper.md`.

### M0b CLOSED in-process — `src/winhook.c` (user-confirmed "that worked")

Ported the proven recipe into the drop-in itself, no Frida:
`src/winhook.c` `winhook_install_ddraw_windowed()`, called from `main.c`'s
SGL bring-up (windowed default; `--fullscreen` skips). It **IAT-patches the
loaded `ddraw.dll`** wrapper's imports of `user32!SetWindowLongA`/
`SetWindowPos`/`d3d9!Direct3DCreate9`, then patches the
`IDirect3D9::CreateDevice` + `IDirect3DDevice9::Reset` vtable slots
(index 16). Patching the wrapper's *own* IAT scopes the rewrites to its
calls only. Live run logs all four rewrites and comes up as a 1:1 800×600
caption window with no Frida attached. **M0b done.**

### Stop point — M0b done, clean `/clear` point

Four commits this session (root cause → lever map → proven recipe →
`src/winhook.c`). Host suite 32/32. M0b is the first milestone closed
end-to-end with a real in-`src/` implementation.

### Next session — likely picks (in order)

1. **Cursor bug** (user-flagged): the in-engine cursor renders as a black
   box with a transparent middle — looks like inverted-alpha / wrong blend
   mode. The cursor texture is loaded in `main.c` `sgl_load_title_assets`
   with `g_tex_cursor[0x37] = 2`; blend modes are RE'd in
   `findings/sgl-renderer.md`. Small, visible, needs a user eyeball — good
   to pair with a present session. Possibly clearer now in 1:1 windowed.
2. **M1 — title → main-menu transition** (the next visible milestone; fully
   scouted card in `ROADMAP.md`: entry `FUN_0043d030`, scene index
   `CMainFrame+0x214`, scene[1] populate via `FUN_004acf90`; mind quirks
   #8/#9/#10). Now cleanly diff-able thanks to the 1:1 window.
3. The wider forward path (M2 save-load, M3 world tick) per `ROADMAP.md`.



First session under Opus 4.8 (superseding 4.7). Goal from the user: audit
the project and set it up for an efficient run at the **full faithful port**,
mirroring the meta-infrastructure the openrecet / OpenLords2 siblings gained
in their own 4.7→4.8 audits, and use a workflow for the wide analysis.

### Part A — derived port-status infrastructure (commit `infra: …`)

OpenMare had strong findings but no orientation/derivation layer. Added,
matching the siblings and adapted for OpenMare's two differences (it's a
*drop-in* that links the CRT/MFC tail; it RE's *two* binaries):

- **`tools/gen_port_ledger.py`** → `STATUS.md` + `port-ledger.{json,md}`.
  Headline % is over **engine-proper** (4164 fns below `0x630000`); the
  ~5018-fn CRT/MSVCP60/MFC tail is excluded (linked, not ported). SGL-DLL
  (`0x05*`) refs bucketed as `orphan_refs_by_kind.sgl_dll`. Baseline:
  **22/4164 touched (0.5%)**, 3 tested.
- **`tools/gen_frontier.py`** → `port-frontier.md` (next chips from the call
  graph): 25 frontier fns, **15 portable-today leaves**. Filters the 6-byte
  SGL jmp-thunks Ghidra doesn't tag.
- **Enforced hooks** via `core.hooksPath` (wired in `setup.sh`): `commit-msg`
  pins the co-author trailer at the current model (auto-rewrites stale 4.x);
  `pre-commit` regen+stages the ledger/frontier and gates on the host suite.
  `.claude/settings.json` → `guard-paths.sh` hard-denies edits under `vendor/`
  + `ghidra/projects/`. All smoke-tested; host suite 32/32 green.
- **`findings/INDEX.md`** (map of the 6 writeups + quirk log);
  `AGENT-WORKFLOW.md` (session-start orientation, the survey-workflow
  carve-out, "get max mileage" + update-plan-then-`/clear` discipline);
  README + STATUS pointers.

### Part B — wide subsystem survey (commit `docs: …`)

Ran `openmare-subsystem-survey` — a **23-agent read-only Workflow** (15
mapping engine address bands → subsystems, 8 scouting forward port-path
milestones). The orchestrator synthesized the cards (the agents only
gathered — the sanctioned exception to the no-subagents rule). Output:

- **`ROADMAP.md` rewritten** with a full subsystem map (15 bands → subsystems
  → representative VAs) + 8 per-milestone port-readiness cards. Key structural
  finding: the **simulation is one contiguous block `0x4e****`–`0x62****`**
  (town economy, contract VM, ships, naval combat, mechanics), while the
  UI/menu shell is scattered across `0x40****`–`0x4a****` and the
  bootstrap+main-loop sit at `0x4b****`–`0x4c****`.
- **14 new engine quirks (#8–#21)** appended to `engine-quirks.md` — scene
  `0x28` sentinel, `0xd8` scene stride, button debounce, the struct-stride
  cheat-sheet (`0x9f8` towns / `0x650` merchants / `0x1024` ships), hand-rolled
  INI parser, Miles sample-rate fallback ladder + stream-slot ordering,
  byte-packed game clock, the **24 KB trade-contract bytecode VM**, iso
  fixed-point geometry, etc. Flagged decompile-grade (verify offsets before
  relying).
- **`gen_frontier.py` BANDS** relabeled with the surveyed subsystems.

### Headline findings worth not re-deriving

- **Input is NOT DirectInput** — pure Win32 `PeekMessageA`/`DispatchMessageA`
  through the MFC message map (`FUN_004b8a40`). A headless harness must inject
  `WM_*`, not `GetDeviceState`. `sgl_GetCursorData` is dead code.
- **Title→menu (M1) is fully scouted and is the next visible milestone** —
  entry `FUN_0043d030`, scene index `CMainFrame+0x214`, scene[1] populates via
  the same `FUN_004acf90` INI path as the title.
- **Two open RE targets need Frida** (not in the static export): the binary
  save-file deserializer (M2), and the game-world tick entry / `GAME_WORLD`
  @ `0x006DE4A0` vtable (M3).

### Stop point — good `/clear` here

- Two commits (infra + survey synthesis). Tests 32/32 green. All derived docs
  regenerate from the generators (pre-commit auto-stages).
- The next session boots cold from `STATUS.md` → this entry → `ROADMAP.md`.

### Next session — likely picks (in order of payoff)

1. **Port milestone M1 (title → main menu transition).** Fully scouted card
   in `ROADMAP.md`: entry `FUN_0043d030`, button query `FUN_004c78b0` (mind the
   debounce, quirk #10), scene index `+0x214` (mind the `0x28` sentinel, quirk
   #8), scene[1] populate via `FUN_004acf90`. First new visible frame — needs a
   human eyeball on the side-by-side.
2. **Unblock M0b (true 800×600 windowed)** — run `initscreen_window_probe`
   against the drop-in (user-present visual session) per the three hypotheses
   in PROGRESS 2026-05-26 + quirk #6.
3. **Frida-trace the save-load path (M2)** to find the binary deserializer the
   static export is missing; and the game-world tick entry (M3).

---

## 2026-05-26 — Open-carry-forward closeout (unattended-RE session)

Worked through the open carry-forwards stockpiled from the
2026-05-25 sessions.  Eight chips landed; six of them resolve
previously-open questions, two are tooling improvements.  None of
this work required user input — all results were Frida-driven or
pure-RE.

### What landed (commits, oldest → newest)

1. **`tools:` real Frida-transport probe + `--remote` in `smoke-test`**
   (`2245f18`).  `ensure_frida_server()` used to ping via raw TCP
   `connect()`; replaced with `frida.get_device_manager()
   .add_remote_device(remote).query_system_parameters()`.  Catches
   the case where SOME process is bound to 27042 but it isn't a
   `frida-server`.  Also wired `--remote` through `smoke-test.py`
   for the WSL2 → cutestation.soy override per
   `memory/reference_frida_remote.md`.

2. **`re+tools: sgl_GrabScreen formats enumerated`** (`e082eba`).
   `tools/analyze/grab_screen_formats.py` sweeps `(fmt, user_data)`
   via direct NativeFunction call from `end_of_frame`'s onEnter.
   Resolved: `fmt 0/7+` no-op; `1`=BMP8, `2`=BMP24 (retail),
   `3`=TGA8, `4`=TGA16, `5`=TGA24, `6`=TGA32.  `user_data` is a
   pointer (`= 1` segfaults).  All outputs sized to back-buffer
   (800×600), not primary surface — earlier "1920×1080" was a
   different fullscreen state.

3. **`re+tools: BG-instance dispatch chain RE'd`** (`c1eab6e`).
   `tools/analyze/bg_caller_trace.py` falsified the "60-frame
   cadence" hypothesis: `fcn.0042f280` fires EVERY frame from
   `main_loop_body`'s view-list iteration via a
   vtable[0x26]=`0x4b57b0` → JMP → `FUN_004b18c0` chain.  The BG
   *draw* (C2DAnimation vtable[0x27]) is gated inside `fcn.0042f280`
   by `vtable[0x32]()` + `sgl_IsRectInClippingRegion()` predicates;
   most frames it's a no-op.  Class layout uncovered: outer global
   @ `0x6cc3f0` (vtable `0x66e3c0`, ctor `0x00463180`) → inner view
   sub-object @ `0x6cc434` (vtable `0x66ccf8`) → embedded
   C2DAnimation @ `0x6cc5d0`.

4. **`re+tools: scene[0]/[1] channel writer IS FUN_004acf90`**
   (`71f06d2`).  `tools/analyze/scene0_writer_probe.py`
   (3-probe agent: snapshot, raw FUN_004acf90 hook, 1ms poll on
   `scene[0]+0x98`) caught what the previous
   `c2danim_init_trace.py` missed: the standard INI loader IS the
   writer, fired from `FUN_004b8940` at static call site
   `0x4b89ad`.  Both scenes init in <2ms via this path.  Earlier
   "scene[0] uses a different population path" claim retracted.

5. **`re+tools: texture-cache primary-insert Entry-builder RE'd`**
   (`36d632d`).  `tools/analyze/cache_entry_builder.py` (op_new
   tracker + cache.entries[] poll) pinned the allocator to
   `FUN_004b3c30 + 0x43`, op_new(0x2c) — a 44-byte Entry.  161/162
   entries match the operator-new caller.  Full chain:
   `FUN_004b3ea0` (find-or-insert wrapper, scans SECONDARY first
   for refcount bump) → `FUN_004b3c30` (primary-insert alloc) →
   `FUN_004b2cc0` (Entry::ctor, sets vtable `0x00670b28`) →
   `FUN_004b2de0` (Entry::load, calls FUN_004bca00 →
   sgl_LoadMemoryTexture, populates texture_ptr + meta blocks).
   The earlier "6 methods on the cache, none inserts into primary"
   claim was wrong-ish — these ARE cache-class methods, just not
   in the original 6-method survey.

6. **`re: WS_POPUP takeover lives in FUN_05024cb0`** (`08966b9`)
   and **`re+tools: empirical sgl_InitScreen probe — retail uses
   fullscreen=1`** (`f5edacb`).  The SGL DLL's window hijack is in
   `FUN_05024cb0` (sgl_screen::activate, vtable[51]) at offset
   ~0x102.  Gated by `screen+0x50 != 0` (= the "fullscreen" flag).
   Empirically confirmed via
   `tools/analyze/initscreen_window_probe.py`: **retail itself
   passes `fullscreen=1`**, so retail's WS_POPUP behavior is by
   design.  Our drop-in passes `fullscreen=0` so the gate should
   miss — but the carry-forward says the drop-in window still
   becomes 1920×1080 popup.  **Open**: three hypotheses recorded
   (wrapper DDraw cooperative-level, separate mode-set path,
   `flags` arg bits force fullscreen).  Resolving needs the same
   probe run against the drop-in, which needs visual context.

7. **`tools: fix Module.findExportByName for Frida 17+`**
   (`583be8d`).  Frida 17 removed the static-call form; updated
   `openmare-agent.js`, `tex_load_trace.py`, and
   `cache_entry_builder.py` to the instance form.  Smoke test
   passes — agent still wires up correctly.

### What needs human verification (carry-forward to user-present session)

1. **WS_POPUP behaviour on the drop-in.**  The empirical probe ran
   only against retail.  Run
   `nix develop -c python3 tools/analyze/initscreen_window_probe.py`
   AGAINST the drop-in (= the openmare-debug.exe path under
   `tools/run-openmare.sh`) to capture its screen+0x50, GWL_STYLE,
   and rect immediately after sgl_InitScreen.  Three outcomes:
   - `+0x50 == 0` AND `is_WS_POPUP == false` AND `rect != desktop`:
     no takeover.  The carry-forward note about 1920×1080 was a
     stale observation (maybe from a `--fullscreen` run).
   - `+0x50 == 0` AND `is_WS_POPUP == true`: the takeover is
     downstream of FUN_05024cb0's activate path — almost certainly
     wrapper DDraw cooperative-level enforcement.  Workaround
     would be to hook `IDirectDraw7::SetCooperativeLevel` from
     within src/.
   - `+0x50 != 0`: an upstream writer in the SGL DLL forced it
     non-zero.  Find via `/x 01000000` near the screen-ctor /
     vtable[0xbc] body and patch.

2. **Confirm sgl_GrabScreen TGA outputs visually.**  Six new
   format codes were RE'd (fmt 1-6).  `runs/grab_screen_formats.json`
   has the metadata; spot-check the actual TGA files in
   `vendor/original/grabs/` if any look broken (alpha/colour
   plausibility check).

3. **Re-run the cache_entry_builder probe with a quieter
   diagnostic.**  `sgl_LoadMemoryTexture` still wasn't caught even
   after the Frida 17 fix — `attachSGL()` probably races the
   init burst.  Wrapping `attachSGL` in a one-shot hook of
   `LdrLoadDll` would catch the SGL DLL load earlier; not gating
   anything but would close the secondary trace.

### Carry-forwards inherited from earlier sessions, still open

- **Replace `sgl_InitScreen` for true 800×600 windowed mode** —
  needs the human-verification probe above.
- **Identify the outer class @ `0x6cc3f0`** (vtable `0x66e3c0`,
  ctor `0x00463180`).  Now known to hold the title-screen BG view
  sub-object; surfacing the class name would let us label more
  decompile noise.  Pure RE, not gating anything.
- **Survey CScreenList vtable slots** — partially mapped via
  `scene_vtable_survey.py`, would unlock the scene-table
  dispatch in FUN_004b8940.

### Stop point

- 9 commits across `re/`, `re+tools/`, and `tools/`.  Tests untouched
  (32 C + 6 Py, all green per `tools/smoke-test.py`).
- All previously-open scene/render/cache carry-forwards are now
  either resolved or have empirical probes ready to fire against
  the drop-in.

---

## 2026-05-25 — First visible OpenMare frame: title screen renders

Carry-forward from the prior "title-screen render spec complete" entry.
With the 3-instance spec in hand (`Hauptmenu.jpg` BG + `feder0003.tga`
cursor + `edit_cursor.tga` text cursor, all single-channel
C2DAnimation blits), the drop-in just needed to issue the equivalent
`sgl_DrawBitmapRect` calls.  First end-to-end visible frame landed
this session.

### What was answered

The `src/` drop-in now renders the actual Patrician 3 title screen at
800×600 pixel-for-pixel: parchment-book BG with "Patrician III"
header, menu entries (Tutorial / Campaign / Single Game / Multiplayer
/ Load Game / Options / Credits / Exit), feather-quill cursor that
tracks the OS mouse with **proper source-alpha blending**.  Two of
three instances live (BG + mouse cursor); the text cursor is deferred
because the title has no focused edit field.

The asset-load flow that works:
- `sgl_LoadTexture("images/options/Hauptmenu.jpg", slot=0, flags=0)`
  for the BG (opaque JPEG).
- `sgl_LoadTexture("images/feder0003.tga", slot=1, flags=1)` for
  the cursor (RGBA TGA) — flags-bit-0 engages the SGL DLL's
  alpha-init path, then we **directly poke** texture `+0x37 = 2`
  to set blend mode "source-alpha".

### How it was found

- **Texture blend-mode byte at `+0x37`** is the load-bearing
  discovery: the blit worker `FUN_05014740` (secondary vtable[15])
  reads it from the bound source texture every blit (`DAT_0508d085 =
  source[+0x37]`).  `sgl_SetBlendMode` writes the *screen*'s `+0x37`,
  not the texture's — so it has no effect on bitmap blits despite
  retail wrapping draws with it.
- Enumerated blend values 0..5 by writing the byte directly post-
  load and visually inspecting a 40×40 cursor crop against the BG.
  Only **mode 2** produces source-alpha; mode 1 is opaque (the
  load-time alpha-init landing point), mode 3 source-alpha + tint,
  4/5 opaque again.  Full table in `docs/findings/sgl-renderer.md`
  §"Texture blend-mode byte at +0x37".
- `sgl_LoadTexture(name, slot, flags=0)` for the cursor + alpha
  blend mode set via `sgl_SetBlendMode(N)` failed across all values
  N=1..3 — the screen mode is read by `FUN_05014740` into a
  *different* global than the per-blit one.
- Same channel rect as retail (40×40 from feder0003.tga even though
  the source is 64×64 — the engine samples only the top-left 40
  pixels per the C2DAnimation channel `(0, 0, 40, 40)` spec).

### Window-size caveat — borderless 1920×1080, not true 800×600

`sgl_InitScreen` unconditionally hijacks our 800×600 caption window
into a WS_POPUP borderless desktop-sized surface.  Our title-screen
draws still happen at 800×600 within the back buffer, which appears
in the top-left of the 1920×1080 surface (the rest is whatever the
SGL DLL's clear color left it).  Things tried that didn't work:

- `forcewindow=1` flag (DAT_05080b8c poke) — no behavioural change
  despite the SGL DLL's gl.cfg parser writing here.
- `SetWindowLong(GWL_STYLE, WS_CAPTION|WS_SYSMENU) + SetWindowPos(...)`
  after `sgl_InitScreen` — SetWindowPos returns TRUE but the window
  stays 1920×1080 borderless.  Even when we restore our wndproc
  (sgl_InitScreen subclasses it to `FUN_05024af0` in the DLL), the
  resize is reverted.  Suggests the SGL DLL's underlying D3D
  device was created with Windowed=FALSE, which Windows enforces at
  the API level.
- Calling the resize again later from inside `main_loop_body` at
  frame 1 — same result.

True 800×600 windowed will likely require replacing `sgl_InitScreen`
entirely with a custom screen-object builder that calls
`IDirect3D9::CreateDevice(..., D3DPRESENT_PARAMETERS{Windowed=TRUE})`
— deferred to a follow-up.

### Files changed

- `src/main.c` — replaced the canary-sprite + multi-font test draw
  with the 2-blit title-screen render; added `sgl_load_title_assets()`.
- `src/sgl.h` — added `sgl_SetBlendMode_fn` typedef (kept for future
  use; not on the title-screen path).
- `docs/findings/sgl-renderer.md` — new "Texture blend-mode byte at
  +0x37" subsection with the 0..5 enumeration table.

### Stop point

- Title screen renders (`runs/`-comparable visual via
  `tools/run-openmare.sh --grab-frame 30 --allow-multi`).
- Tests untouched (32 C + 6 Py, all green).
- Visual verification: user confirmed BG + alpha cursor both visible.

### Next session — likely picks

1. **Replace `sgl_InitScreen` for true 800×600 windowed mode** — the
   user explicitly wants 1:1 pixel ratio in a true windowed surface.
   Path: bind D3D9's `CreateDevice` directly (or hook
   `FUN_05024af0` to neutralize its window-takeover behavior).
   Window currently runs as 1920×1080 WS_POPUP with content in the
   top-left.
2. **Identify the external BG instance's draw dispatch path** —
   `0x006cc5d0` fires once per ~60 frames in retail.  Hook
   `FUN_004ad540` with `this == 0x006cc5d0` to capture the caller
   VA.  Tells us which subsystem ticks the BG redraw (curiosity
   only; drop-in already renders the BG every frame).
3. **Find the scene[0] / scene[1] channel writers** — last open
   carry-forward from the C2DAnimation work.  Curiosity / engine
   fidelity; the drop-in can synthesize directly.
4. **Enumerate `sgl_GrabScreen` format codes** — `(2, 0)` captures
   the 1920×1080 primary surface; some other format code likely
   captures the back-buffer at 800×600 (would simplify A/B vs retail
   without post-cropping).

Other carry-forwards (unchanged):

- Identify the primary-insert Entry-builder for the texture cache.
- Fix `ensure_frida_server()` probe.
- Add `--remote` to `smoke-test.py`.

---

## 2026-05-25 — Title-screen render spec: 3 instances, complete

Carry-forward from the previous "scene[0] draws title" entry.  Open
question: what are scene[0]'s actual channel contents?  Read end-to-
end via `tools/analyze/scene0_channel_dump.py` (extends to track all
non-scene[0] C2DAnimation draws and dumps those too).

### What was answered

The visible title screen is produced by exactly **three**
C2DAnimation draws per frame.  All three are single-channel
(`frame_count=1`, `channel_count[0]=1`):

| instance VA      | key (a, b) | rect            | asset (from cache manifest) |
|------------------|------------|-----------------|------------------------------|
| scene[0] @ `0x006da610` | `(15000, 0)` | `(0, 0, 40, 40)`   | `feder0003.tga` (mouse cursor) |
| scene[1] @ `0x006da6e8` | `(15001, 0)` | `(0, 0, 18, 12)`   | `edit_cursor.tga` (text cursor) |
| external @ `0x006cc5d0` | `(6, 0)`     | `(0, 0, 800, 600)` | `Hauptmenu.jpg` (800×600 BG) |

This **corrects** the earlier reading that scene[0] held both BG +
cursor.  scene[0] is exclusively the mouse cursor; scene[1] is
the text cursor; the BG is a separate static-`.data` C2DAnimation
at `0x006cc5d0` — in the same `.data` neighbourhood as the
view-list object at `0x006cc434`.

This is the **complete title-screen render spec** the drop-in
needs to reproduce.  With this + the asset manifest, we can
literally code:

```c
sgl_DrawBitmapRect(0, 0, 0,           0,            800, 600);  // BG  (key=6)
sgl_DrawBitmapRect(0, 0, mouse_x,     mouse_y,      40,  40);   // cursor (key=15000)
// Plus the text cursor in active text fields.
```

### How it was found

1. **`tools/analyze/scene0_channel_dump.py`** (~250 lines) — walks
   the 4-pointer-of-pointers shape at `+0x98..+0xa4` for each
   scene VA, reads per-frame `channel_count`, then per-channel
   `(key_a, key_b, rect)`.  First pass dumped only scene[0]
   (40×40 cursor) — confirmed scene[0] is NOT the BG draw.
2. Extended the script to track every C2DAnimation that calls
   `FUN_004ad540` with non-empty channels (excluding scenes[0/1]
   we already dump explicitly).  Captured one such instance:
   `0x006cc5d0`.  Dump revealed `(6, 0)` / `(0, 0, 800, 600)` —
   the BG.

### Other findings

- The earlier "208 lookups over 600 frames" of FUN_004b3d50
  reading both `(15000, 0)` and `(6, 0)` is consistent: two
  scenes (cursor + BG) each calling vtable[0x27] per frame =
  two lookups per frame on average.  Wasn't two channels on one
  scene — was two scenes with one channel each.
- The external BG instance only fires its draw once per ~60
  frames in our sample, suggesting it's invalidation-driven
  (only redraws when needed).  scene[0]/scene[1] redraw every
  frame because cursor position changes.  Worth confirming
  later but doesn't change the spec.

### Stop point — clean `/clear`

- Title-screen render is **fully specified**: 3 single-channel
  C2DAnimation draws with concrete `(key, rect)` per channel
  and known asset filenames.
- Architecture across 4 sessions today:
  * asset manifest: 162 cache entries → cpr filenames
  * +0x8 view list: 1 view, Render = no-op (not the BG path)
  * C2DAnimation population: 396 widgets via vtable[2]; scene
    writer TBD (still open, no longer gating)
  * complete render spec: 3 instances, 1 channel each
- `runs/scene0_channels.json` (gitignored, regen with the dump
  tool) holds the precise per-channel values.
- Tests untouched (32 C + 5 Py, all green).

### Next session — likely picks (in order of payoff)

1. **Bring up a `src/` title-screen render**, validating against
   retail visuals via the harness.  Architecturally we now know
   every piece: cpr archive loader (exists), sgl_LoadMemoryTexture
   binding (exists), then three single-channel C2DAnimation
   instances with hardcoded `(key, rect)` per channel.  The
   drop-in can either go through the engine's C2DAnimation
   plumbing or just emit the three `sgl_DrawBitmapRect` calls
   directly.  This is the **first visible OpenMare output** —
   needs human eyeball on the side-by-side.
2. **Identify the external BG instance's draw dispatch path.**
   It fired once in 60 sampled frames.  Hook the call site of
   FUN_004ad540 with `this == 0x006cc5d0` and capture the
   caller VA — tells us which subsystem ticks the BG redraw.
3. **Find the scene[0] / scene[1] / external-BG channel
   writers** (still open from earlier — curiosity / engine
   fidelity, not blocking the port).

Other carry-forwards (unchanged):

- Identify the primary-insert Entry-builder for the texture cache.
- Fix `ensure_frida_server()` probe.
- Add `--remote` to `smoke-test.py`.
- Enumerate `sgl_GrabScreen` format codes.

---

## 2026-05-25 — C2DAnimation population shape mapped (scene[0] writer TBD)

Carry-forward: trace what populates C2DAnimation per-frame channels at
`+0x98..+0xa4`.  The reset helper `FUN_004acea0` is documented as
zeroing them; we hadn't yet found the writer.

### What was answered

- The standard population path is `vtable[0x08]` = `FUN_004acf90`
  (a 1230-byte INI loader keyed by `ANIM_<idx>`/`FrameCount_<idx>`/
  `Count` sections).  Each call resets the instance, reads
  `Count` for frame_count, mallocs four per-frame outer arrays
  at `+0x98..+0xa4`, and per-frame mallocs inner arrays for
  `channel_count[i]` channels.
- **396 external C2DAnimation instances** get constructed via this
  path in a single burst at +1050..+1057 ms post-spawn — all
  triggered by a recurring caller at `0x4c6f4c` with
  `(ini_ctx, section_idx)` args.  Each ends with `frame_count=1`
  and populated channels.  None are CMainFrame.scene[0]/[1].
- **CMainFrame.scene[0] IS the actively-drawing scene** (`vtable[0x27]`
  fires on it 59 of 60 sampled frames; ch_key_a is non-NULL by
  frame 1).  But its channels are NOT populated via
  `FUN_004acf90` — zero hits on that function with
  `this == 0x006da610` in the trace.
- So scene[0]'s channels are written by some other path before
  main_loop's first iteration.  Likely candidates: a direct field
  store from `FUN_004b8940` (which statically does contain the
  vtable[2] call sequence) that resolves to a different fn during
  early-construction, or a completely separate populate before
  FUN_004b8940 fires.  No longer gating: our drop-in can synthesize
  scene[0]'s state directly without mimicking the engine's init
  ordering.

### How it was found

1. **`tools/analyze/c2danim_init_trace.py`** — hooks
   `FUN_004acf90` (init) and `FUN_004acea0` (reset) with a
   CMainFrame-range filter on `this`.  Captures args, caller, and
   before/after snapshots of `+0x94..+0xa8`.  Result: 396 inits
   over 200 frames, all "external" (none on scene[0]/scene[1]).
2. **`tools/analyze/c2danim_draw_trace.py`** — hooks
   `FUN_004ad540` (vtable[0x27]) broadly, filters out early-exit
   cases (frame_count=0 OR ch_key_a=NULL), ranks instances by
   draw count.  Result: scene[0] dominates (59/60), with one
   one-shot external draw from `0x42f304`.
3. **`tools/analyze/scene0_populate_watch.py`** — frame-by-frame
   poll of `scene[0]+0x94..+0xa4`, plus a ring of recent
   `operator new` returns.  Confirms scene[0] is already
   populated by the time we observe frame 1 (no transition seen
   inside the main-loop window); the four channel pointers
   `0x3a89738`/`0x3a8ece0`/`0x3a8edc8`/`0x3a8ed58` are NOT in
   our recent-new ring, meaning they were allocated even earlier
   than the agent's first observation.

### What was updated

- `docs/findings/winmain-and-bootstrap.md` §"CScreenList /
  C2DAnimation" — added a "Live C2DAnimation population" sub-
  section: 396 widgets via vtable[2], scene[0] draws but populates
  via unknown path, explicit "follow-up if we need engine fidelity".

### Files added

- `tools/analyze/c2danim_init_trace.py` (~210 lines)
- `tools/analyze/c2danim_draw_trace.py` (~175 lines)
- `tools/analyze/scene0_populate_watch.py` (~180 lines) — frame
  poll + operator-new ring buffer.  General-purpose "what
  allocated this pointer?" probe; reusable for any
  populate-without-static-xrefs question.

### Stop point — clean `/clear`

- Architecture for the title screen is now precisely pinned:
  scene[0] draws every frame with 2 channels (BG key=6 + cursor
  key=15000), driven by main_loop_body lines 109..115 calling
  `scene[0]->vtable[0x27]` from caller `0x4b8e17`.
- The exact code that allocates scene[0]'s channel arrays is
  still TBD — but it isn't gating the port.  Our drop-in can
  populate them directly from the cpr archive without going
  through the engine's INI plumbing.
- Tests untouched (32 C + 5 Py, all green).

### Next session — likely picks (in order of payoff)

1. **Read scene[0]'s actual channel content end-to-end and capture
   the (key_a, key_b, rect) values per channel.**  We know
   frame_count=1 and ch_key_a is a heap ptr; reading the 1
   per-frame entry gives us the exact 2-channel descriptor used
   for the title BG + cursor draw.  Combined with the asset
   manifest, that's the complete title-screen render spec.
2. **Bring up a `src/` title-screen render.**  With the channel
   spec + asset map, we can either intercept `FUN_004ad540` on
   scene[0] and call our own blit (validates correctness against
   retail visuals), or port the full path end-to-end.
3. **Find the scene[0] channel writer** (curiosity / engine
   fidelity).  Hook a known-late point in InitInstance and
   periodically snapshot scene[0]+0x98 transitions, OR set a
   stalker on the InitInstance thread bracketed to writes within
   the scene[0] page.  Not blocking.

Other carry-forwards (unchanged):

- Identify the primary-insert Entry-builder for the texture cache
  (curiosity only).
- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping.
- Add `--remote` to `smoke-test.py`.
- Enumerate `sgl_GrabScreen` format codes.

---

## 2026-05-25 — +0x8 view-list mapped: 1 view, Render = `ret 4`

Carry-forward from the previous "asset manifest resolved" entry.  Open
scene-graph question: where does the title-screen-specific view get
added to the `+0x8` linked list, and what does it render?  The 5
pre-loaded cache assets that the C2DAnimation path never queries
(buttons atlas, globe atlas, colormap, edit cursor, 8-frame menu art)
all seemed like they should render through this list.

### What was answered

- The `+0x8` list has **exactly one view** at frame 1 onward; the
  head is also the `+0xc` doc pointer (= same heap-allocated
  3-pointer container).  Engine collapses "doc" and "view list head"
  into the same struct.
- That view is a **static `.data` object at `0x006cc434`** (vtable
  `0x0066ccf8`).  Different class from C2DAnimation.
- Its `vtable[0x4c]` (Render) is a **3-byte `ret 4` no-op**.  Update
  + post-render are real iterators over per-frame channels at
  `this[+0x94..+0xc0]` (very similar shape to C2DAnimation's
  channel arrays).
- Broad cache-lookup trace (`FUN_004b3dd0`, 200 frames) confirms:
  the view never queries the cache per-frame.  Other cache
  consumers are one-shot init code (5 widget-bind calls @ `0x42ecc0`
  ascending from key 12, plus mission + credits images), and the
  scrollbar renderer at `0x460d10` querying key 16012
  (`ScrollbalkenMitte.tga`) 10× in 200 frames.

So the title-screen pixels come **entirely** from `scene[0]->
vtable[0x27]` (C2DAnimation's per-frame draw, `FUN_004ad680`).  The
+0x8 view's role is non-visual (input tick / state machine), and the
5 pre-loaded main-menu assets are stashed in MFC widget structs by
init code, ready for the menu-transition that the title scene
doesn't trigger.

### How it was found

1. **`tools/analyze/view_list_survey.py`** — hooks main_loop_body
   onEnter, snapshots `CMainFrame[+0x8/+0x10/+0xc]` at frames
   1/5/30/120/600, walks the linked list, reads each view's vtable
   and selected slots (0x26/0x3d/0x3e/0x4b/0x4c/0x4d).  Single
   stable result across all snapshots: 1 view, vtable `0x66ccf8`.
2. **r2 disasm of the vtable slots**: `vtable[0x4c]` = literal
   `ret 4`; other slots are real functions.  Vtable byte-search
   surfaces the static .data view VA but no plain ctor path —
   construction comes through one of the static-init helpers in
   `0x42ecc0` (a long virtual-init chain on heap-allocated
   neighbours).
3. **`tools/analyze/cache_key_a_trace.py`** — hooks `FUN_004b3dd0`
   (cache lookup, 263 callers, 121 against the singleton) with a
   `this == 0x6da820` filter and a caller-VA capture from
   `[esp]`.  Output ranks lookups by `(key, caller)`; non-trivial
   hits go to scrollbar + Credits pre-bind paths, none to the
   `+0x8` view's per-frame methods.

### Files added

- `tools/analyze/view_list_survey.py` (~270 lines) — list walker
  with vtable-slot dumper; reusable for any "what's on this
  per-frame view list and what class is each" question.
- `tools/analyze/cache_key_a_trace.py` (~190 lines) — generic
  cache-lookup tracer with caller-VA buckets.  Generalises to any
  singleton-cache question via the `find_by_key_a` family of
  lookups.

### Files updated

- `docs/findings/winmain-and-bootstrap.md` — replaced the open
  "Where does the +0x8 view get added" question with the resolved
  layout; new "Live state on the title screen" subsection records
  the view's vtable + the cache-lookup steady-state.

### Stop point — clean `/clear`

- Last open scene-graph carry-forward (view-list inserter) is
  closed: the inserter doesn't matter because the inserted view
  renders nothing.
- The title-screen architecture is now fully pinned: one
  C2DAnimation scene with one BG + cursor channel each, dispatched
  per-frame via `vtable[0x27]`.  Five extra cache entries are
  pre-bound to widgets for the main-menu transition that we
  haven't reached yet.
- Tests untouched (32 C + 5 Py, all green).

### Next session — likely picks (in order of payoff)

1. **Hook FUN_004ad680 with --turbo** to capture the actual blit
   sequence the engine emits per title frame, and replicate it in
   a tiny `src/` test.  Combined with the asset map we have, this
   lets us render the title screen via our own SGL calls with
   real assets pulled from the cpr — first visible OpenMare output.
2. **Trace asset loading INTO C2DAnimation per-frame channels**
   (carry-forward, still open).  We know channels live at
   `this[+0x98..+0xa4]` and reset helper FUN_004acea0 zeroes them.
   Whatever writes them is the "load this scene's content" path.
   This unblocks transitioning from title to main-menu.
3. **Read the 0x42ecc0 init function end-to-end.**  It's a
   ~1.5KB function that allocates and wires up multiple
   MFC-shaped widgets pre-bound to cache entries 12, 14, 16014,
   16030, 16031.  Decoding it gives us the MFC dialog/control
   shape the engine uses, which we'll need for the main-menu
   port regardless.

Other carry-forwards (unchanged):

- Identify the primary-insert Entry-builder for the cache
  (curiosity only).
- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping.
- Add `--remote` to `smoke-test.py`.
- Enumerate `sgl_GrabScreen` format codes.

---

## 2026-05-25 — Texture-cache asset manifest fully resolved

Carry-forward from the previous session's stop point: cache subsystem
mapped end-to-end EXCEPT for the primary INSERT path and the asset
filenames behind the 162 entries.  Picked up the asset-filename half
of the open question (the insert seam is curiosity-only at this
point).

### What was answered

Every cache entry's `texture_ptr` is exactly the return value of
`FUN_004bca00(filename, mode)` (the engine's archive-bracketing
wrapper around `sgl_LoadMemoryTexture`).  Confirmed by
`tools/analyze/tex_load_trace.py`: of 168 FUN_004bca00 calls during
the 83ms phase-2 window, **all 162 cache entries' texture_ptrs are
present in the returned-value set** — the other 6 are the font .aim
files consumed by `sgl_MemoryFont_Create*`.

The title-screen-critical map (keys queried per frame by
C2DAnimation):

| key   | sub | filename                                  |
|-------|-----|-------------------------------------------|
| 6     | 1   | `images/options/Hauptmenu.jpg` (BG)       |
| 15000 | 1   | `images/feder0003.tga` (cursor)           |

Plus 5 more title-related entries (buttons atlas, globe atlas, colour
map, text-edit cursor, 8-frame menu art) that the C2DAnimation path
doesn't currently query but are pre-loaded for the main-menu chain.
Full 162-entry manifest: `runs/title_cache_manifest.json` (gitignored,
regenerate with `tools/analyze/tex_load_trace.py`).

### How it was found

1. **Hooked the SGL DLL texture-load exports** (sgl_LoadTexture,
   sgl_LoadTextureImage, sgl_LoadMemoryTexture, sgl_LoadTextureFromMem)
   via `Module.findExportByName('ddraw_Dll.dll', ...)`.  Zero
   loads went through these directly during startup — all texture I/O
   is mediated by the engine's two wrappers.
2. **Hooked the engine wrappers** FUN_004bcb90 (LoadTextureImage with
   archive-fallback) and FUN_004bca00 (LoadMemoryTexture with archive
   bracket).  FUN_004bcb90 fired zero times; FUN_004bca00 fired 168
   times in the right window.
3. **Snapshotted the cache** after main_loop's first call (count
   stable at 162) and joined `entries[i].texture_ptr` to the captured
   FUN_004bca00 retvals.  Exact 162-of-162 hit rate.
4. **Cross-validated against the cpr index** (`tools/extract/cpr.py
   list p2arch0_eng.cpr`): every filename in the cache resolves
   cleanly in `p2arch0_eng.cpr`; engine queries use lowercase
   `images/options/...` paths against `images\Options\...` cpr
   entries → archive lookup is case-insensitive (already an
   engine-quirk).

### Files added

- `tools/analyze/tex_load_trace.py` (~290 lines) — hooks the 6 SGL
  texture-load exports + 2 engine wrappers + cache snapshot.  Emits
  JSON with `{loads: [{fn, filename, retval, mode, t_ms}],
  snapshots: [{label, count, keys, entries}]}`.  Reusable for any
  "what filename produced this texture handle" question against
  similar subsystems (sounds, fonts, models).

### What was updated

- `docs/findings/winmain-and-bootstrap.md` §"Texture-cache class
  layout" — replaced the "Open mystery: insert path unidentified"
  block with the resolved load path + asset manifest table.  Refined
  the "what's missing" subsection: load is via FUN_004bca00; what's
  still unidentified is the Entry-allocator that wires (key,
  texture_ptr, meta) into the primary arrays.  No longer gating.

### Stop point — clean `/clear`

- Title-screen drop-in is now fully unblocked from the asset side:
  we know exactly which 2 files to ship (BG + cursor) for a literal
  title render, plus the 5 supporting files for the main-menu chain.
  A drop-in can populate its own texture map however it likes;
  matching the engine's cache shape is no longer load-bearing.
- Tests untouched (32 C + 5 Py, all green).

### Next session — likely picks (in order of payoff)

1. **Skeleton title-screen render in src/.**  With the asset map in
   hand and FUN_004ad680 / vtable[0x27] as the documented draw seam,
   we can either (a) intercept those hooks and call our own blit, or
   (b) walk the full path from WinMain through CMainFrame init, with
   stubs for everything except the title scene.  Option (b) is the
   eventual goal; option (a) is faster validation of "do we have the
   right BG/cursor".
2. **Identify the +0x8 view-list path** (last unresolved
   scene-graph question — the doc's view list at CMainFrame +0x8).
   The 5 non-C2DAnimation title assets (buttons, globe, colormap)
   probably render through this surface.  Same `scene_vtable_survey.py`
   template, but pointed at `*(theApp+0x8)`.
3. **Trace asset loading INTO C2DAnimation per-frame channels**
   (carry-forward from the previous session, still open).  We know
   the channels live at C2DAnimation +0x98..+0xa4 and the reset
   helper FUN_004acea0 zeroes them.  Find the writer.

Other carry-forwards (unchanged):

- Identify the primary-insert Entry-builder (curiosity only).
- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping.
- Add `--remote` to `smoke-test.py`.
- Enumerate `sgl_GrabScreen` format codes.

---

## 2026-05-25 — Texture-cache singleton RE'd end-to-end

Carry-forward from the prior "vtable[0x27] = per-frame draw" entry.
That session ended with FUN_004ad680 (the blit loop) calling
FUN_004b3d50 with `mov ecx, 0x6da820` — but the doc described that
cache as a singleton whose source "we haven't traced yet."  Picked up
to close that loop.

### What was answered

The "texture cache" at static VA `0x006da820` is now fully mapped —
fields, methods, vtable, entry layout, AND runtime data (validated
against a live launch).  Full details in
`docs/findings/winmain-and-bootstrap.md` §"Texture-cache class
layout".  Compressed summary:

```
Cache @ 0x006da820 (vtable @ 0x00670b30):
  +0x04 entries[]    Entry* per slot (primary)
  +0x08 keys[]       int per slot, linear-scanned by FUN_004b3d50
  +0x0c refcounts[]  int per slot, decremented by FUN_004b4550
  +0x10 count
  +0x14 secondary_a[]
  +0x18 secondary_b[]
  +0x1c secondary_count
  +0x20 flag (0xffffffff after clear)

Entry (all instances share vtable 0x00670b28):
  +0x00 vtable
  +0x04 texture_ptr  // SGL texture handle
  +0x0c meta_array[] (16 bytes per sub-frame, indexed by key_b)
  +0x14 sub_count

Meta block (16B): (src_x, src_y, width, height) — atlas src rect
```

Class methods enumerated from all 298 `mov ecx, 0x6da820` callers:
read (3d50, 3dd0, 3ea0), decref+remove (4550 inside 41f0 batch),
clear (39e0/39a0).  Notable absence: no primary INSERT method is
called via thiscall on the singleton — see "open mystery" below.

### How it was found

1. **Static**: r2 disasm of FUN_004ad680 at the `mov ecx`
   immediately before `call 0x4b3d50` — hardcoded literal 0x006da820,
   no pointer indirection.  Then byte-search for all `b9 20 a8 6d 00`
   call sites (298 total), decoded 5 unique direct-call targets.
2. **Live validation** (`tools/analyze/tex_cache_dump.py`):
   periodically snapshots the cache fields at known offsets, dumps
   key arrays and entry samples.  Confirmed:
   - Primary count = 162 at frame 1 and stays stable.
   - All Entry vtables = 0x00670b28 → single concrete class.
   - Active title scene queries exactly two keys per frame:
     `(key_a=15000, key_b=0)` → handle 0xe521020 (64×64, cursor)
     `(key_a=6,     key_b=0)` → handle 0xe5210d0 (800×600, BG)
   - Atlas entry (sub_count=22) decoded as 3-col × 8-row grid of
     29×28 tiles — meta layout (src_x, src_y, w, h) confirmed.
3. **Fill timeline** (`tools/analyze/cache_count_poll.py`):
   5ms polling pinned the fill window to **post-InitInstance,
   pre-main_loop**, ~83ms inside CWinApp::Run.  Five batched bursts
   (~26 / 77 / 15 / 19 / 23 entries at 5ms intervals) — likely 5
   manifest files.  Phase-1 (FUN_004b8940 inside InitInstance)
   adds 2 entries; phase-2 (CWinApp::Run message pump) adds 160.

### Open mystery — primary INSERT path unidentified

All instrumentation came up empty on the actual write site for the
160-entry phase-2 burst.  Failed approaches:
- 26 cache-vtable slots hooked → zero `this == singleton` hits in
  the window.
- 6 direct (non-vtable) methods hooked → all are reads/decrefs/clears.
- Byte-search for any non-`mov ecx` literal ref to 0x006da820
  (push, mov to all registers) → zero hits.
- Frida MemoryAccessMonitor → one-shot per page, de-arms after first
  access, lost the bursts.

Not blocking the eventual port: our drop-in `src/` doesn't need to
mimic the engine's cache shape — it can populate its own texture map
however it likes, as long as the title-screen draw seam resolves the
same keys to compatible bitmaps.  Deferred as a curiosity.

### Files added

- `tools/analyze/tex_cache_dump.py` (255 lines) — primary diagnostic;
  cache snapshots + sampled live lookups.  Re-usable for sibling
  caches at other VAs.
- `tools/analyze/cache_fill_trace.py` — InitInstance boundary scan
  (pinned phase 1 to FUN_004b8940).
- `tools/analyze/cache_vtable_trace.py` — every cache vtable slot
  hooked.  Currently no-op against the singleton; preserved because
  it'll fire against sibling caches at other VAs.
- `tools/analyze/cache_count_poll.py` — 5ms count poller; produced
  the fill timeline above.
- `tools/analyze/cache_memwatch.py` — Frida MAM probe; limited utility,
  kept for completeness.

### Stop point — clean `/clear`

- Cache subsystem documented to the point a portable abstraction
  could be written today.  Vtable, entry layout, method table, runtime
  data, fill timeline, secondary-buffer shape — all in
  `winmain-and-bootstrap.md`.
- Five new Frida diagnostics; the snapshot/poll/vtable-trace patterns
  generalise to any "what does this static object look like and who
  touches it?" question.
- Title-screen render path now has **three** precisely-targeted hook
  seams (sgl_DrawBitmapRect / FUN_004ad680 / vtable[0x27]) AND a
  concrete asset list (keys 15000 and 6 are the only two textures
  the title actually blits via C2DAnimation).
- Tests untouched (5/5 green).

### Next session — likely picks (in order of payoff)

1. **Identify asset filenames for keys 6 and 15000.**  Hook
   `sgl_LoadTexture` during the FUN_004b8940 window + phase-2 burst.
   Logging path/handle pairs gives us a key→file map for the entire
   162-entry cache.  Cross-reference with our cpr archive listing to
   pin which `images/*.bmp` or `images/*.tga` files are needed for
   the title screen.
2. **Title-screen drop-in.** With the asset filenames, we can either
   (a) ship our own loader that scans the cpr and registers
   `(key, texture)` pairs into the engine's cache via the cache's
   public interface (once we identify the insert seam), or
   (b) bypass the cache entirely and intercept `FUN_004ad680` /
   `vtable[0x27]` to draw using our own texture handles.  Option
   (b) sidesteps the open mystery and is the cleaner path for a
   src/ rewrite.
3. **Identify the cache INSERT path** (curiosity / completeness).
   Likely approach: Frida.Stalker on the thread during the 83ms
   phase-2 window, filtered to writes targeting 0x006da82c..30
   (refcounts / count fields).  More involved than this session's
   bounded scope justified.

Other carry-forwards (unchanged):

- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping.
- Add `--remote` to `smoke-test.py`.
- Enumerate `sgl_GrabScreen` format codes.

---

## 2026-05-25 — Scene class IDed: CScreenList + C2DAnimation

Carry-forward from the previous "scene-graph survey" entry.  Top open
question was "what class is at scene_table[0]?"  Resolved via two new
Frida diagnostic scripts and one Ghidra round-trip.

### What we found

The two "scene 0 / scene 1" subobjects at CMainFrame `+0x20` / `+0xf8`
are both **`C2DAnimation`** instances (vtable `0x006702f0`).  They're
held as an embedded array inside a **`CScreenList`** subobject at
CMainFrame `+0x18` (vtable `0x00670ca4`).  Class names are stored
verbatim in `.rdata` (`s_CScreenList_006bbbc4`, `s_C2DAnimation_006bb3c8`)
and passed to a CRuntimeClass-style class-name registration helper at
ctor time.

Hierarchy and offsets (full details in
`docs/findings/winmain-and-bootstrap.md` §"CScreenList / C2DAnimation"):

```
CMainFrame (theApp @ 0x006da5f0)
  +0x18 CScreenList
          +0x08 C2DAnimation[2]
                  [0] @ CMainFrame+0x20 (= 0x006da610)
                  [1] @ CMainFrame+0xf8 (= 0x006da6e8)
```

Construction is via the MSVC `__ehvec_ctor`-shaped helper
`FUN_00639e9c(begin=&array, stride=0xd8, count=2, ctor, dtor)` invoked
from `CScreenList::ctor` (`FUN_004b8740`).  Statics-init drives the
chain; no direct `mov ecx, 0x006da610` ever fires (which is why the
prior `lea reg,[reg+0x20]; call <ctor>` static-pattern search came up
empty).

### How we found it

1. **`tools/analyze/scene_vtable_survey.py`** — spawns the engine,
   hooks `FUN_004b8a40` onEnter, reads ECX (= CMainFrame) and dumps
   80 vtable slots from each embedded scene at `+0x20`, `+0xf8`.
   Output: both scenes share vtable `0x006702f0` (so same class).
2. **r2 byte-search** for the dword `0x006702f0` in `.rdata`/`.data`
   → exactly 2 hits, both `mov [esi], 0x006702f0` patterns inside
   `FUN_004acdd0` / `FUN_004ace40`.  Both functions call
   `FUN_004b15f0(s_C2DAnimation_006bb3c8)` first — class name fingerprint.
3. **`tools/analyze/c2danimation_ctor_trace.py`** — hooks both ctor
   variants and the array-ctor dispatcher `FUN_00639e9c`; filters
   for `this`/`begin` in the CMainFrame instance range.  Exactly one
   ehvec call matches: `begin=0x006da610 stride=0xd8 count=2
   ctor=0x004acdd0 ret=0x004b8798`.  Backtracking the return address
   surfaces `FUN_004b8740` = `CScreenList::ctor`.

### Bonus finding — what `vtable[0x28]` actually does

The per-frame draw slot (called from main_loop_body as
`scene_table[idx]->vtable[0x28](clip_rect)`) decompiles to **animation
timing + state machine**, not pure blitting:

```c
// FUN_004adc70 sketch:
//   fpu math on this[+0x94] (frame_count) and esp args
//   call FUN_004c6000, FUN_004c67c0   (timing helpers)
//   conditional vtable[0x35](this)    (re-init / animation tick)
//   call FUN_004b1980                  (actual draw — TBD)
//   ret 4
```

So `vtable[0x28]` orchestrates the frame; the actual pixel-touching
is in `FUN_004b1980` and possibly `vtable[0x35]`.  Both will need
porting for the title screen.  Asset-loading INTO a C2DAnimation
(the per-frame channel arrays at `+0x98..+0xa4`) is still TBD — we
only see them being freed and zeroed by the shared reset helper
`FUN_004acea0`.

### Files added

- `tools/analyze/scene_vtable_survey.py` (190 lines) — one-shot vtable
  dumper; can be re-run any time we suspect a class identity.
- `tools/analyze/c2danimation_ctor_trace.py` (180 lines) — ctor-call
  tracer; the `ehvec_cmf` filter generalises to any "find the array
  ctor that built object X at known VA" question.

### Stop point — clean `/clear`

- Top scene-graph question answered; CMainFrame layout doc updated
  with the CScreenList intermediate and the resolved-question status.
- C2DAnimation vtable map documented down to slot semantics for the
  9 slots called from the main loop.
- Two reusable Frida diagnostic scripts under `tools/analyze/`.
- Tests untouched (5/5 still green).

### Next session — likely picks (in order of payoff)

1. **Port `C2DAnimation::vtable[0x28]` (= `FUN_004adc70`).**  This is
   the per-frame draw orchestrator.  Reading it end-to-end (incl. the
   final `FUN_004b1980` call) tells us what `vtable[0x35]` and
   `FUN_004b1980` do, and gives us the title-screen render seam.
2. **Trace asset loading into C2DAnimation.**  The four parallel
   arrays at `+0x98..+0xa4` are populated by some other path.  Hook
   `FUN_004acea0` and watch where the next allocation happens — or
   grep the decompile for writes to `this[0x26..0x29]`.
3. **CScreenList vtable survey.**  Same script template
   (`scene_vtable_survey.py`); just point it at `*(theApp+0x18)`.
   Tells us what the per-screen-list dispatch (vs per-scene) does.
4. **`+0x8` list view inserter.**  Last unresolved scene-graph
   question — find the function that pushes the title-screen view
   onto the `CMainFrame+0x8` linked list.

Other carry-forwards (unchanged):

- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping.
- Add `--remote` to `smoke-test.py`.
- Enumerate `sgl_GrabScreen` format codes.

---

## 2026-05-25 — ClearBuffer fix + multi-font + scene-graph survey

Three loosely-coupled wins in one session, all bounded enough that
each landed as a single commit with live validation.

### 1. Scene-graph architecture surveyed (commit `ab5040f`)

Took the natural next-port question ("title screen") seriously enough
to survey what porting it actually requires.  Read `FUN_004b8a40`
(main_loop_body) all the way through, not just the message-pump
extract that was already documented.  Result: the engine's render
path is a hybrid CFrameWnd/CWinApp structure with **two parallel
dispatch surfaces**:

1. **Embedded scenes** at `+0x20` (= scene 0) and `+0xf8` (= scene 1),
   each 0xd8 bytes, with their own vtables.  Per frame, only the
   scene at index `+0x214` (initial value 0 = title) gets
   `vtable[0x28](clip_rect)` called.  Cursor draw at end of body
   calls `vtable[0x27]` + `vtable[0x37]` on the same scene.
2. **Dynamic view linked list** at `+0x8` (head pointer, length at
   `+0x10`).  Per frame iter calls `vtable[0x26]` (Update) +
   `vtable[0x4c]` (Render, gated by render-enable flag at `+0x228`)
   + `vtable[0x3e]` on every node.  A separate dispatch via
   `*(this+0xc)+8` (doc's view list) calls `vtable[0x3d]` +
   `vtable[0x4b]` on the doc's first view; falls back to global
   default view `DAT_006cbb40` when present.

The full CMainFrame class layout (every field 0x00..0x308 that's
touched in the main loop or InitInstance) is now in
`docs/findings/winmain-and-bootstrap.md` §"CMainFrame class layout"
with vtable-slot meanings inlined.  Three open questions block the
title-screen port: where scene 0's vtable gets installed (= scene
class identity), what scene 1 is for, and what inserts the title-
screen view into the +8 list.  Tried to chase the third
(searched `*(this+0x10) = N` writes + `FUN_004c00a0` insertion path)
but the inserts are tangled in RB-tree-shaped doc helpers — multi-
session work, not landable in one /clear cycle.

### 2. ClearBuffer mode=2 doesn't clear color (commit `919dbdd`)

Carry-forward from the prior session's "gray clear doesn't visibly
affect BG" puzzle.  Resolved by reading secondary's vtable[25] impl
(`FUN_05015440` @ SGL DLL `0x5015440`, 111 bytes, inlinable):

```c
void sgl_surface::ClearBuffer(this, uchar mode, int color) {
    save_blend = sgl_SetBlendMode(0);
    save_clip  = sgl_Set2dClippingMode(0);
    if ((mode & 1) != 0) {                                  // ← !!!
        sgl_SetConstantColor(color);
        this->vtable[24](0, 0, this->width, this->height);  // FillSolidRect
        sgl_SetConstantColor(saved);
    }
    sgl_SetBlendMode(save_blend);
    sgl_Set2dClippingMode(save_clip);
}
```

Retail passes `(2, 0, 1.0)` — `mode=2` skips the color branch
entirely.  Retail gets away with it because it redraws the whole UI
each frame (parchment full-window bg + buttons + text), making the
clear a deliberate no-op.  Our drop-in only blits one sprite, so
the rest of secondary stays as the zero-init from
`secondary->Resize()`.

Fix is one line: `(3, 0xFF808080, 1.0f)`.  `mode=3` = bit 0 (color)
+ bit 1 (depth, no-op on 2D), and `0xFF` in MSB so the rasterizer
doesn't drop the pixel on `A=0`.  User-confirmed live: gray BG
visible everywhere outside the sprite + text.

Spillover finding: secondary's full vtable slot map — pulled via
`r2 -B 0x5000000 -c 'pxw 0x180 @ 0x05050fc8' ddraw_Dll.dll` and
documented in `docs/findings/sgl-renderer.md` §"Secondary surface
vtable" (slots 1/2/5/15/19/23/24/25 mapped).

### 3. Multi-font loader (commit `5d4908a`)

Mechanical port of retail's inline font loop in `FUN_00463240`
(InitInstance lines 257–263):

```c
puVar11 = &DAT_006dcd28;
do { FUN_004c1230(); puVar11 += 0x2a; } while (puVar11 < 0x6dd118);
```

6 slots × 168 bytes = the 0x6dcd28..0x6dd118 region; our denser
`{tex, font}`-per-slot table is sufficient because the slot is
read-only post-init.  Each slot dispatches to the right
`sgl_MemoryFont_Create{Proportional,Kerning,Fixed}` based on the
spec's `kind` field — Font3 (elgreco24.aim) is the only `Type=Kerning`
slot, rest are proportional.

Per-frame draw block now exercises all 6 slots with one labelled
probe each, marching down by `cell_h + 4`.  Live: 6/6 slots load;
user-confirmed all 6 labels render legibly, including the 80×75
elgreco72 (Font5).

### Tests green

5/5 host gcc tests (no change to that suite).  The new code paths
are validated by the live runs above (gray BG visible + all 6 font
labels readable on the grab).

### Stop point — clean `/clear`

- Renderer subsystem: sprites + text + clear-color all work end-
  to-end against real game assets.
- All 6 production fonts loaded and drawing at their own sizes —
  next UI port can pick any of them.
- Scene-graph architecture documented down to vtable-slot
  granularity.  Three open questions identified for the title-
  screen port; none of them are quick wins.

### Next session — likely picks (in order of payoff)

1. **Title-screen scene class identification.**  The three open
   scene-graph questions need to converge on "what class is at
   scene_table[0]?"  Approach: find the call site that installs
   the vtable at `in_ECX + 0x20 + 0x00` during CMainFrame
   construction (static-init time, before InitInstance fires).
   Once found, that vtable's slot[0x28] is the title scene's
   per-frame render function — the next concrete port slice.
2. **CDocument-equivalent class layout.**  The `*(in_ECX+0xc)`
   doc has its own view list at `+8` and gets `+0xc`-incremented
   by `FUN_004c00a0` (= map/set insert).  Mapping its fields
   would let us understand what the doc-side dispatch does each
   frame, and whether it's the path to scene loading.
3. **Background sprite for the title screen.**  Even without the
   scene-graph port, blitting a known title-screen asset (need
   to find which one — `images\menu01.tga`?) at the centered
   position + drawing the 4 button labels (`New Game / Load Game
   / Options / Quit`) on top would visually approximate the title
   screen as a fixed-layout dev-loop target.  Decoupled from the
   scene-graph RE; mostly an asset-discovery + layout task.

Other carry-forwards (unchanged from prior sessions):

- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping.
- Add `--remote` to `smoke-test.py`.
- Enumerate `sgl_GrabScreen` format codes (we know `(2, 0)` = 24-bit
  BMP; other values TBD via injected shim).

---

## 2026-05-25 — Text-render legible; the "garbled" bug was an ABI mismatch

Carry-forward from the just-prior "charset RE deferred" entry.  Picked
up to RE `FUN_050124d0` (the `.aim` parser) on the assumption that the
`.aim`-embedded charset was the problem.  It wasn't.  Reading the asm
of the font constructor and lookup-builder revealed a **calling-
convention mismatch** in our drop-in that made the per-glyph widths
garbage, which made `sgl_DrawText` blit at wrong sizes.  Fixed in one
commit; text is now perfectly legible (user-confirmed).

### What was actually wrong

Two compounding Ghidra mis-decompiles:

1. **`sgl_MemoryFont_CreateProportional` is 6-arg, Ghidra says 4.**
   `FUN_0500e190` ends with `c2 18 00` (`ret 0x18`) — the callee pops
   **6 stack args**.  Ghidra's prototype `(this, charset, texture,
   cell_w, cell_h)` only sees 4 stack args; the 5th (`baseline_adjust`,
   → `font+0x120`) and 6th (`space_width`, → `font+0x124`) are missing.
   Same shape for `_CreateKerning` (`FUN_0500e210`, also `ret 0x18`).
   `_CreateFixed` is the only 5-arg one (`ret 0x14`).

   Our drop-in declared the 4-arg typedef, so every call left arg5/6
   as uninit stack values.  `font+0x120` and `+0x124` are read **as
   bytes** inside the width-scanner (`FUN_0500e7e0`):
   ```c
   widths[i] = font->baseline_adjust_byte + measured_width;
   if (widths[i] <= font->baseline_adjust_byte) widths[i] = font->space_width_byte;
   ```
   With garbage there, every `widths[i]` came out wildly wrong, and
   `sgl_DrawText` blitted each glyph at a bogus width — hence
   "scrambled."

2. **`FUN_0500ec60` (the char→glyph_idx lookup builder) is
   `__thiscall(this, charset)`, Ghidra says `__fastcall(this)`.**
   The previous "charset is unused" PROGRESS note followed Ghidra's
   `pcStack_4` painting — Ghidra read the stack-passed `charset` arg
   as if it were a field of the meta-struct populated by the texture's
   `vtable[1]`.  The asm clearly shows `mov esi, [esp+0x24]` reading
   the function's own stack arg, then iterating `charset[i] →
   lookup[charset[i]] = i`.  The charset IS used.

The first finding was the load-bearing fix; the second corrects the
mis-direction in last session's `.aim` deep-dive.

### What landed

**`src/sgl.h`** — `sgl_MemoryFont_CreateProportional_fn` and
`_CreateKerning_fn` typedefs now declare 6 args
`(charset, texture, cell_w, cell_h, baseline_adjust, space_width)`,
with a comment explaining the `ret 0x18` ABI and the consequence of
calling with the wrong arity.

**`src/main.c::sgl_load_test_font`** — call site updated to pass
`(OPENMARE_FONT_CHARSET, tex, 15, 16, 0, 4)`.  The `0` mirrors the
trailing third int in retail's `Params=15 16 0` (Font0); the `4` is
the `SpaceWidth` default from `FUN_004be0b0`.

**`docs/findings/sgl-renderer.md`** — engine call-chain block now
shows the 6-arg shape, with `baseline_adjust` / `space_width` field
roles documented.  New "Critical ABI gotcha" callout.  Old "Charset
is unused" subsection replaced with a `FUN_0500ec60` lookup-builder
asm walkthrough that explains why the prior decompile-reading was
wrong, and concludes that `.aim`-format RE is **not needed** for
the shipped GOG fonts (printable-ASCII charset matches the atlas
layout directly).

### Validation

- Build clean (host tests unaffected).
- Drop-in run with `--frames 100 --grab-frame 60` produces
  `/tmp/text-after-fix.bmp` showing three lines of clearly readable
  text:  `ABCDEFGHIJKLM` / `abcdefghijklm` / `0123456789!#A`.
- User confirmed live (cropped+zoomed PNG popped via eog).
- Boldness is the font choice (`tiepolo_black16.aim` is the **Black**
  weight, not the bug).  `tiepolo_bold16.aim` (same 15×16 cell, also
  in `p2arch0_eng.cpr`) renders lighter if a less-heavy probe is
  wanted next session.

### Why this took the route it did

The previous session ended with the hypothesis "the `.aim`-embedded
charset isn't printable-ASCII order, so chars miss the lookup," with
the next-step being a deep RE of `FUN_050124d0` (the `.aim` parser).
This session started down that route — got as far as identifying that
`FUN_050124d0 → FUN_05012500 (mem-mapped) or FUN_05012570 (file)` builds
a file-accessor object that then feeds `FUN_0501de60` (texture-build)
via the `AIM_GETFILEFORMAT_FROMMEM` / `AIM_CONVERT_MEMFILE` library
calls (AIM = a third-party image lib).  Then noticed that
`FUN_0500e190` ends with `ret 0x18` (6 args), not `ret 0x10` (4 args),
which falsified the "charset is the problem" hypothesis end-to-end
and pivoted the fix to the ABI mismatch.

The lesson worth saving for next session: **for any SGL constructor
or vtable method that touches a stack arg, verify the `ret N` byte
against Ghidra's declared arg count before trusting the signature.**
Both font ctors had the same Ghidra error mode.

### Tests green

5/5 host gcc tests (no change to that suite).  The visible text in
the live grab is the proof for this fix; nothing in `tests/` exercises
the SGL DLL.

### Stop point — clean `/clear`

- Text-render legible end-to-end against retail's shipped font atlas.
- All three font ctor variants (`Proportional`/`Kerning`/`Fixed`)
  have correct typedefs in `src/sgl.h`.
- The `.aim` parser RE detour is closed (not needed for the shipped
  GOG fonts).
- The previous session's incorrect "charset is unused" finding is
  corrected in `docs/findings/sgl-renderer.md`.

### Next session — likely picks (in order of payoff)

1. **Title-screen scene load.** Now that sprites + text both work,
   the natural next port is the actual main-menu (New Game / Load
   Game / Options / Quit).  Retail's title screen is loaded by a
   chain in `FUN_004bcccX..` that we already have mapped in
   `docs/findings/winmain-and-bootstrap.md`.  Expects the dispatch
   to be the larger lift — likely 3–5 commits including the MFC
   doc/view bridge.
2. **`sgl_ClearBuffer` color path.**  Outstanding from last session:
   our `0x808080` clear doesn't visibly affect the BG, suggesting
   the end-of-frame `Blt_RC` overrides the cleared pixels.  Small
   RE task to figure out which surface `ClearBuffer` writes to vs
   which one the present samples from.
3. **Multi-font support.**  Right now `sgl_load_test_font` loads
   only Font0.  Mirror retail's `FUN_004ba240` loop (6 slots at
   `&DAT_006dcd28`, stride 168 bytes) when a real UI port needs
   e.g. Font3 (elgreco24, kerning) for body text.

---

## 2026-05-25 — Text-render pipeline wired; .aim charset RE deferred

Carry-forward from the sprite-render milestone.  Wired
`sgl_LoadMemoryTexture → sgl_MemoryFont_CreateProportional →
sgl_SetFont → sgl_SetTextMode → sgl_DrawText` end-to-end in the
drop-in.  Pipeline is **alive** (no crashes, no NULL returns, glyph
pixels visibly hit the back buffer) but **chars are scrambled** —
the `.aim` font atlas embeds its own charset that doesn't match
the printable-ASCII order we assumed.  Resolving that is its own
RE rabbit hole and is filed for a follow-up session.

### What landed

**`src/sgl.h` typedefs** for the five new slots used by text-render:
`sgl_LoadMemoryTexture` (**2-arg**, not 1 — Ghidra mis-decompiled),
`sgl_MemoryFont_CreateProportional` / `_CreateKerning` /
`_CreateFixed`, `sgl_FreeFont`, `sgl_SetFont`, `sgl_SetTextMode`,
`sgl_DrawText`.

**`src/main.c::sgl_load_test_font`** mirrors retail's
`FUN_004c1230` collapsed to the Font0 case (one font is enough to
validate the path).  Loads `fonts/tiepolo_black16.aim` via
`sgl_LoadMemoryTexture(name, mode=3)` inside the canonical
`sgl_SetArchive(g_sgl_archive)` save/restore bracket, then calls
`sgl_MemoryFont_CreateProportional(charset, tex, 15, 16)`.

**Per-frame draw**: between sprite blit and `sgl_Finish3D`, calls
`sgl_SetFont(font) + sgl_SetTextMode(0) + sgl_SetConstantColor(white)
+ sgl_DrawText(...)` for three probe strings.

**Clear color** bumped from `0` (black) to `0x808080` (gray) so
dark-glyph text outside the parchment sprite area is visible.
Mostly a no-op as observed (BG composites stay black around the
sprite — the per-frame Blt_RC seems to overwrite); kept anyway as
a strictly-better dev-loop default.

### Open question — `.aim` embeds its own charset

The most-load-bearing finding of the session.  All three SGL-side
font constructors (`FUN_0500e190`, `FUN_0500e210`, `FUN_0500e100`)
**ignore the `charset` arg** retail dutifully passes — see
`docs/findings/sgl-renderer.md` §"Charset arg is unused".  The
real charset is read from the texture object's `vtable[1]`
metadata inside `FUN_0500ec60`, which then builds the per-char
glyph_idx lookup table from THAT.

So when we render `"ABCDEFGHI"`:

- The `.aim` parser puts SOME charset string at SOME byte offset
  in the loaded texture's metadata buffer.
- That charset's char positions are what `glyph_idx` resolves to.
- We see ~2-3 glyph fragments per line at the top-left of the
  screen, with the rest of the chars colliding at the same x
  because their `glyph_idx` defaulted to 0 (lookup table is
  zero-init).

Resolving this needs RE of `FUN_050124d0` (the `.aim` parser at
`ddraw_Dll.dll` RVA `0x124d0`).  `.aim` header bytes documented
in `sgl-renderer.md` §"`.aim` header bytes".

### Two engine surprises that ate ~half the session

1. **`sgl_LoadMemoryTexture` is 2-arg, not 1.**  Ghidra's decompile
   shows `(undefined4 param_1)` — 1 cdecl arg.  Asm at
   `ddraw_Dll.dll` RVA `0x1ce00` actually reads `[ebp+8]` AND
   `[ebp+0xc]`.  The 2nd arg (mode=3 in retail) reaches
   `FUN_0501de60` (texture-build) as a format flag.  Passing only
   1 arg leaves mode as uninit stack garbage, which produced a
   **black-rectangle-with-holes** render until I noticed.

2. **`FUN_004c1230`'s `unaff_ESI`** in Ghidra's decompile is just
   `this` — the function does `mov esi, ecx` early in the prologue
   (so ESI = `this` for the whole body), and Ghidra splits the two.
   The "engine passes `unaff_ESI` as cell_w to
   `sgl_MemoryFont_CreateProportional`" trail led me down a
   dead end before I read the asm and saw it's just stack-local
   ints from the `"15 16 0"` `Params` scanf.

Both written up in `docs/findings/sgl-renderer.md` §"Font loader".

### Validation (such as it is)

- Build clean (host tests still 32/32 in 90 ms).
- Drop-in boots, loads font, renders three probe strings.
  Visible-but-garbled — see screenshot in
  `/tmp/text-grab6.png` (gitignored; reproduce via
  `tools/run-openmare.sh --frames 100 --grab-frame 60` then
  `magick "$grabs/Grab_0000.bmp" -crop 400x100+0+0 -scale 400% out.png`).
- User-confirmed live: window briefly showed the framed sprite
  during a windowed run earlier in the session.

### Stop point — clean `/clear`

- Text-render call chain wired end-to-end; works as a foundation.
- `.aim` format unknowns now documented (header bytes, charset
  mechanism, FUN_050124d0 entry point) so the next session has
  a starting point.
- No carry-forward fragility: `sgl_load_test_font` fail-softs
  when the font slot is NULL or load returns 0; main_loop_body
  fall-through when `g_test_font` is NULL.

### Next session — likely picks (in order of payoff)

1. **RE `FUN_050124d0` (.aim parser).**  Either extract the
   embedded charset directly from the parsed texture object, OR
   bypass `.aim` entirely and synthesize a flat 15×16 glyph atlas
   from a bundled TTF (drop-in already loads `fonts/Tiepolo_bold.ttf`
   into the archive container — could feed it through FreeType
   to generate the atlas at boot).  The bypass path unblocks
   legible text faster but diverges from retail; the RE path
   keeps fidelity but is more work.
2. **Real UI scene loading** — once text works, the title-screen
   layout (`New Game / Load Game / Options / Quit`) is the first
   port that needs both sprite-blit AND text in real layouts.
3. **`sgl_ClearBuffer` color path investigation.**  Our `0x808080`
   change to the clear didn't visibly affect the BG.  Suggests
   the end-of-frame `Blt_RC` overwrites the clear's contribution,
   OR `sgl_ClearBuffer` operates on a different surface than
   what we end up composing.  Small RE task, blocks understanding
   of "what does the background fill actually do?"

---

## 2026-05-25 — First archive sprite rendered end-to-end

Carried the black-screen-FIXED follow-up forward: real game asset
loaded from `p2arch0_eng.cpr`, blitted via the renderer's bitmap-draw
primitive, captured via `sgl_GrabScreen`.  Sailing-ship panel
(`images\AutomatischerHandelBackground.bmp`, 424×560) appears in
the screenshot at the calculated centered position (188, 20).

### What landed

**Two commits** (the second is a follow-up that may not have
landed yet at the time you're reading this; check `git log`):

1. **`9492cc8` re: UI-draw thunk → sgl_* mapping.** Walked every
   `FUN_004bbXXX` candidate, matched the `FF 25 <slot_va>` opcode
   pattern, cross-referenced against `dump_sgl_table.py` output.
   Got 19 thunk→symbol mappings covering retail's convoy-action
   dialog (`FUN_0040cda0`), the dock-list draw (`FUN_004916e0`),
   and the main-menu render (`FUN_0043bbd0`).  Plus the wrappers
   `FUN_004bb260` = `sgl_ClearBuffer`, `FUN_004bba50` =
   `sgl_SetZoomFactor`, `FUN_004bcb90` = "load texture image with
   archive fallback."  Findings landed in
   `docs/findings/sgl-renderer.md` §"UI-draw thunks".

2. **Pending commit — sprite-draw wire-up + arg semantics resolved.**
   `sgl_DrawBitmapRect(src_x, src_y, dst_x, dst_y, w, h)` and
   `sgl_StretchBitmapRect(src_x, src_y, dst_x, dst_y, src_w,
   src_h, dst_w, dst_h)` semantics resolved by reading secondary's
   `vtable[15]` impl (`FUN_05014740` at `0x05014740`) directly via
   r2 — the clip-rect setup pins `param_3, param_4` as `dst_x, dst_y`
   and `param_7, param_8` as `dst_w, dst_h`.  `sgl_SetRenderSource`
   accepts either a magic index OR a direct texture pointer
   (resolves via `FUN_0500fd30`).  Drop-in calls
   `sgl_LoadTexture("images\\AutomatischerHandelBackground.bmp",
   100, 0)` after `sgl_attach_window`, then per-frame:
   `sgl_SetRenderSource(handle) + sgl_DrawBitmapRect(0, 0, 188,
   20, 424, 560)`.

### The live-trace dead end (logged for future)

Tried to capture per-frame `sgl_*` arg values from retail via
`tools/frida_capture.py --sgl-trace --sgl-trace-until-frame 1500`
against `cutestation.soy:27042`.  Result: `sgl_trace.jsonl` shows
the same 138 init+teardown events as four prior runs (boot calls
+ 128× `sgl_FreeOdinMesh` at t≈580–760 ms), zero per-frame draws,
even though the engine reached frame 26509 in 15 s of turbo run.

Hypothesis (unresolved): either (a) retail's per-frame main loop
doesn't actually dispatch sgl_* through the EXE-side thunks
post-init — the engine populates a scene-object graph and
per-frame draws happen entirely inside the SGL DLL via the scene
vtables; or (b) Frida's intercept on 6-byte `ff 25 xx xx xx xx`
thunks corrupts adjacent code such that post-attach calls bypass
the trampoline silently (would explain why we see init thunks
firing but not per-frame ones — the engine's pre-init thunks fire
in single-shot init paths, then the runtime never returns to them).

Either way, the static-RE path (read `vtable[15]` impl directly)
was faster and resolved the question without needing the trace.
Filed in PROGRESS for the next session that needs per-frame
arg-tracing — the existing `sgl_trace` plumbing isn't reliable
for that.

### Validation

- Drop-in built clean (host gcc tests still 32/32).
- Ran `nix develop -c bash -c 'cp ... ./build/openmare-launcher.exe
  -- ... --frames 100 --grab-frame 60'` without `--hide-window`
  (window visible).  Log: `sgl_LoadTexture(...) -> 0x032db608
  (424x560)`; `sgl_GrabScreen rc=0` at frame 60.
- Saved grab is 1920×1080 24bpp (SGL DLL captures the whole
  back-buffer regardless of window mode — `screen.activate` sizes
  secondary to match the swapchain).  Content bbox at (188..611,
  20..579) — exactly 424×560 starting at (188, 20), matching the
  drop-in's centered placement.
- Visual confirmation via `/tmp/sprite-vis-thumb.png`: parchment
  background with engraved sailing-ship illustration centered in
  a brown wooden frame — the real "AutomatischerHandel" UI panel
  from the loaded archive.  User-confirmation pending.

### What this unblocks

- **Text rendering** — same plumbing.  `sgl_DrawText(x, y, str)`
  needs `sgl_SetFont(font_handle)` first, which needs a font
  loaded via `sgl_MemoryFont_CreateProportional` /
  `sgl_MemoryFont_CreateKerning` / `sgl_MemoryFont_CreateFixed`
  (retail's `FUN_004c1230` is the engine-side wrapper that picks
  the variant based on font INI).  Two-three commit slice.
- **Stretch-blit calls** — already mapped (same vtable[15]),
  the arg semantics are pinned.  Will land naturally when a
  real port needs them (e.g. the 1024×1024 → 256×256 case from
  `FUN_0058fea0`).
- **The full retail title-screen layout** — once we can blit
  sprites + draw text, the title-menu render is "compose a scene
  by repeating these primitives at coords sourced from the
  in-game data structures."  The first big port that needs *both*
  is the title screen's "New Game / Load Game / Options / Quit"
  buttons.

### Stop point — clean `/clear`

- First archive asset on screen.  Drop-in's render path is no
  longer trafficking in placeholders.
- The `sgl_DrawBitmapRect` / `sgl_StretchBitmapRect` arg shapes
  are documented; future port work can call them directly without
  re-deriving.
- The live-trace failure is logged so the next person to try it
  doesn't re-discover the same dead end.

### Next session — likely picks (in order of payoff)

1. **Text rendering.**  Land `sgl_SetFont` + `sgl_DrawText` with a
   font loaded from the archive (`fonts\Tiepolo_bold.ttf` or one
   of the `.aim` font atlases).  Combined with the sprite-draw
   path, this is most of what UI rendering needs.
2. **Per-frame `sgl_ClearBuffer` background.**  Right now the
   back-buffer outside the sprite is black uninitialised.  Retail
   calls `ClearBuffer(2, 0, 1.0)` per frame; we already do too in
   the render bracket, but apparently the clear color (= 0) leaves
   the surface at black.  A non-black clear (e.g. retail's actual
   bg color, sampled from a frame capture) would frame the sprite
   in something more menu-like.
3. **Reaching the title screen.**  Eventually we'll want the
   engine's actual scene-load path, not a hand-placed sprite.
   Larger lift (involves MFC doc/view model) — defer until the
   primitive-set is fuller.

---

## 2026-05-24 — Input-poll surface RE'd; force_input next-step narrowed

Picked up the deferred carry-forward from the force_input session:
"find the engine's input-poll function."  Result is **negative** in
the literal sense (no per-frame poll exists), but conclusive enough
to rule out three competing hypotheses and pin down the actual
shape of the engine's input pipe.

### What was checked, what came up

| target                                     | hits | conclusion                                  |
|--------------------------------------------|-----:|---------------------------------------------|
| `GetCursorPos` in `Patrician3.exe`         |    1 | one-shot reset in MFC helper `FUN_00659d49` |
| `GetKeyState`  in `Patrician3.exe`         |    6 | Shift/Ctrl/Alt modifier guards only         |
| `GetCursorPos` in `ddraw_Dll.dll`          |    2 | `sgl_GetCursorData` + MFC-helper mirror     |
| `GetAsyncKeyState` in `ddraw_Dll.dll`      |    6 | Shift+Alt+ASDF debug-cancel chord, one func |
| `GetKeyState`  in `ddraw_Dll.dll`          |    5 | modifier guards + 1× `VK_LBUTTON` in dialog |
| `DirectInputCreate*`                       |    0 | engine doesn't use DirectInput              |

### `sgl_GetCursorData` is dead

The cleanest candidate for "engine asks renderer for cursor":
`sgl_GetCursorData` at `0x501a330` (SGL export #104, table slot
`0x006da9c4`, thunk `0x004bb4f0`).  Implementation does exactly what
the name suggests — `GetCursorPos → ScreenToClient(hwnd) → scale →
{x, y, flag}` triplet via out-pointer.  But **zero callers anywhere**.
Verified two ways:

- `r2 /ad/ call 0x4bb4f0` against `Patrician3.exe` → 0 hits.
- grep for the function name / address in both decompile dumps → only
  the definition.

The thunk exists because `FUN_004bad00`'s 180-slot resolver populates
every entry whether retail wires it up or not.

### The SGL DLL subclass is WM_SIZE-only, not a message thief

`ddraw_Dll.dll` subclasses the engine's main HWND
(`SetWindowLongA(hwnd, GWL_WNDPROC=-4, ...)`, saved-original stashed
at `screen->+0x78`).  Replacement WndProc is `FUN_05024850`
(`0x05024850`, 455 B).  Special-cases exactly two messages
(`DAT_05088904` and `WM_SIZE=5`); everything else is chained
unconditionally to the original WndProc via `CallWindowProcA`.
Hooks installed are `WH_MSGFILTER` (idHook=-1, scoped to dialog /
menu / scroll-bar messages) and `WH_CBT` (idHook=5, window-state
events) — neither broad enough to swallow main-window mouse input.

Wrapper `ddraw.dll` imports the same `SetWindowsHookExA` /
`CallWindowProcA` / `SetWindowLongA` surface; call sites not yet
mapped, but even if it adds another WndProc layer, the chain-through
pattern leaves engine dispatch intact.

### So why does PostMessage'd input not change UI?

Not because the wrapper is eating messages.  Falsified.  Real
candidates, in order of cheap-to-test:

1. **Focus / visibility gate in the engine's message handler.**
   Replay was done with `--hide-window`; many MFC apps gate
   `OnMouseMove` on `GetForegroundWindow() == m_hWnd`.  Cheapest
   test: replay against a SHOWN, foregrounded window.  If the menu
   reacts, the harness needs `SetForegroundWindow` from the driver
   (or a focus-spoof hook to keep `--hide-window` working).
2. **Coord-space mismatch.** Engine handler may read `MSG.pt` (screen
   coords) rather than `lParam` (client coords).
3. **wParam button-mask filtering.** The engine may require specific
   `MK_LBUTTON` bits we're not setting.

### Findings landed

`docs/findings/input-trace.md` §"Investigation 2026-05-24 —
falsified hypotheses, narrowed problem" documents all of the above
with the line / address evidence inline.

### Tests green

5/5 in 80 ms.  No `src/` or agent code touched this session — pure
RE + docs.

### Stop point — clean `/clear`

- Three hypotheses for "why doesn't replay change UI" reduced from
  fog to a one-line each, with the cheapest test (focus-spoof)
  explicitly identified.
- `sgl_GetCursorData` ruled out as a hook target (dead code,
  hooking it would emit no events).
- The "wrapper subclasses WndProc" lead is closed: it does, but
  passes input straight through.

### Next session picks one of (in order of likely payoff)

1. **Test the focus / visibility hypothesis.** Re-record a small
   menu-click scenario; replay WITHOUT `--hide-window` (or with a
   `SetForegroundWindow` driver-side ping post-spawn).  If menu
   reacts, land a `--force-focus` agent flag that pins the result
   of `GetForegroundWindow`/`GetFocus` to the engine's HWND under
   `--hide-window`.  ~15 min if hypothesis holds.
2. **Frida-stalker WindowProc trace.** Hook the engine's actual
   WindowProc entry, log every `(msg, wParam, lParam, MSG.pt)` it
   processes, A/B live-clicked vs replayed.  Diff exposes the
   filtering / coord-space issue if (1) doesn't pan out.
3. **Continue Phase-5 port** — pick up the carry-forward from the
   black-screen-FIXED session: actual UI loading, archive sprite
   draw, text rendering.  Higher payoff than #1/#2 if force_input
   isn't on the critical path for the next milestone.

---

## 2026-05-24 — Black screen FIXED; multi-session rabbit hole closed

Drop-in renders three nested coloured rects (magenta / yellow /
cyan) as written in the placeholder scene.  Visually confirmed
against `vendor/original/grabs/Grab_0000.bmp` via `eog`.

### The actual fix (two lines in `src/main.c`)

```c
// after sgl_SetActiveClipper(g_render_target), per frame:
((sgl_AddClipRect_4i_fn)sgl_AddClipRect_4i)(0, 0, DEFAULT_WIDTH, DEFAULT_HEIGHT);
// inside the FillSolidRect bracket, change 3 → 2:
saved_clip = ((sgl_Set2dClippingMode_fn)sgl_Set2dClippingMode)(2);
```

### How the gate kept moving

- Sessions 1–3: hypothesised coord-space / `Begin3D`/`Finish3D` /
  `sgl_FillSolidRect`-not-reaching-DLL.  All falsified by A/B.
- Session 4 (yesterday): scope shift to full RE of `ddraw_Dll.dll`.
  Static decomp identified `back_buffer + 0x48` (the renderer
  interface = IDirectDrawSurface7*) as the next likely gate —
  reads exist all over but no SGL-side writer.
- This session (Frida verification):
  - **`bb + 0x48` hypothesis FALSIFIED.**  The probe shows it IS
    set identically in retail and drop-in
    (= `DAT_050889b0`, the wrapper's back-buffer surface).  Set by
    some path Ghidra didn't surface; not worth chasing because
    not the bug.
  - **Real blocker found**: the active clipper had no rects.
    Secondary's buffer probe showed all zeros → every
    `sgl_FillSolidRect` was being silently dropped by
    `FUN_05001a90`'s clip validator before reaching the rasterizer.

### Why mode 3 → 2

Our drop-in's per-FillSolidRect bracket used
`Set2dClippingMode(3)` (from the comment about retail UI draws).
Mode 3 in `FUN_05001a90` adds a `active_clipper->vtable[11](rect)`
intersect test that returns 0 for the kind of clipper state we
have (a single full-window rect added via `sgl_AddClipRect_4i`).
Mode 2 takes the simpler "iterator only" path and matches our
state — retail likely populates the clipper with multiple
dirty-region rects per frame that make mode 3 viable, but we don't
replicate that accounting.

### Frida agent: new probe machinery (kept for future investigation)

`tools/frida/openmare-agent.js` (in `installSglInitTrace`) now
carries three probes useful beyond this bug:

1. `sgl_InitScreen` onLeave (both DLL-side and a retail-only
   EXE-thunk fallback at `0x4bb590`) dumping screen / back_buffer
   / +0x48 / +0x04 / +0x18 etc. + the four wrapper-surface
   globals.
2. `back_buffer::Blt_RC` entry (SGL DLL RVA 0x3c50, rate-limited
   to 5 hits) dumping the full this/src surface descriptors,
   clip-rect globals, active clipper internals, and sampled
   pixels from the source buffer at four spots.
3. The agent log pretty-prints the nested `probe`/`back_buffer_probe`
   payloads automatically.

### Known asymmetries vs retail (not blockers)

- retail does NOT call `sgl_AddClipRect_4i` (sgl_trace.jsonl: 0
  hits in 1037 frames).  How retail keeps the clipper populated
  remains TBD — likely UI-draw paths add per-element rects.
- The DLL-side `Interceptor.attach` on `sgl_InitScreen` and
  `back_buffer::Blt_RC` fails for retail (Frida regression on
  cross-module tail-jump targets?), but works fine for the drop-in
  whose call sites are normal indirect calls, not `jmp [slot]`
  thunks.  Worked around with EXE-side thunk hooks for retail.

### Carry-forward

- Phase-5 scope (full `src/sgl_impl/` reimplementation) still on
  the roadmap, but now unblocked from this dead end.
- Next-up port targets: actual UI loading, archive sprite draw,
  text rendering.  Pre-existing TODOs in `harness-roadmap.md`.

---

## 2026-05-24 — back_buffer +0x48 confirmed unwritten by SGL DLL; Frida probe armed

Continuation of the previous session's gate-hunt.  Last commit
(`8b19353`) ended at "back_buffer +0x48 = next gate" — slot reads
exist all over (Lock, Unlock, Blt_RC, Begin, End) but no writer in
the SGL DLL decomp.  This session closed that loop statically.

### Static sweep confirms zero writers in the DLL

Exhaustive grep across all 75 868 lines of `docs/decompiled-sgl/
all.c` for `(this + 0x48) = X` / `param_1[0x12] = X` patterns, both
in C-style pointer-arithmetic form and the unaff-register pseudonym
form Ghidra emits when `this` lives in EBP/ESI.  Four hits survive
filtering, three written up in `docs/findings/ddraw-dll.md`'s new
"Static-analysis sweep" subsection:

- `screen->+0x48 = DAT_050889ac` at line 26832 inside
  `sgl_screen::activate` — sets the SCREEN's renderer interface to
  the IDirectDrawSurface7 primary, but **does NOT propagate to
  screen->back_buffer (screen+0x6c) or its +0x48**.
- A state-snapshot helper writing `puVar7[0x12] = DAT_0506e8a4` —
  into a 0x100-byte buffer, not a surface.
- An unrelated texture descriptor copy.
- A CreateThread wrapper writing `lpParameter[0x12] = param_3`.

No writer touches a back_buffer-class instance.  Also verified that
back_buffer's vtable (PTR_FUN_05050d70 — dumped via `r2 pxq 0x100
@ 0x05050d70`) has no slot whose body initialises `+0x48`; the
`vtable[47]` call inside `sgl_screen::activate` (line 26837) that
might have plausibly been a deferred init turns out to be
`FUN_05016680`, a 6-byte `return 1` probe.

### Vtable shape identifies +0x48 as IDirectDrawSurface7*

The four readers of `back_buffer + 0x48` resolve to vtable slots
5 / 25 / 32, which are exactly DX7 `IDirectDrawSurface7::Blt` /
`::Lock` / `::Unlock`.  No ambiguity left on what the field *is*;
only on where it gets set.

### Wrapper-side cannot be the writer

Confirmed:
- `vendor/original/ddraw_Dll.dll` imports only `DirectDrawCreate`
  and `DirectDrawEnumerateA` from `DDRAW.dll`.  No private callback
  the wrapper could use to write back into SGL's struct.
- `vendor/original/ddraw.dll` (the Ascaron wrapper, 1.5 MB, base
  0x18000000) imports no d3d9 statically and exports only the
  standard DDraw API surface.  It sees SGL as a plain DDraw client.

So whoever sets `back_buffer + 0x48` either lives in
`Patrician3.exe` itself (very unusual — would require knowing SGL's
private struct layout) or the field genuinely stays NULL in retail
too and the composite path works differently than the doc currently
describes.

### Frida probe armed — `tools/frida/openmare-agent.js`

Extended the existing `installSglInitTrace` block (gated by
`--enable-sgl-init-trace`) with two new probes:

1. `sgl_InitScreen` onLeave now dumps a `back_buffer_probe` payload
   reading `DAT_05080b3c` → `screen + 0x6c` → `+0x48` and `+0x04`
   (flag_4), plus the four wrapper-surface globals at
   `DAT_050889ac/b0/b4/b8`.  All values arrive as hex pointer
   strings in the `sgl_init_call` message.

2. `back_buffer::Blt_RC` (RVA 0x3c50) entry hook, rate-limited to
   5 hits, that dumps `this+0x48` (dest) and `DAT_0506e980 + 0x48`
   (active source).  This catches the runtime values at exactly
   the call site that needs them non-NULL.

Run plan when next at the harness: capture retail and drop-in
side-by-side with the trace enabled, diff the JSON for these two
event types.  Three possible outcomes:

- Retail non-NULL, drop-in NULL → the value type/origin tells us
  which DDraw call retail makes that ours doesn't; mirror it.
- Both NULL → the doc's composite-path hypothesis is wrong;
  Blt_RC is silently no-op for everyone, and the wrapper's
  observable per-frame StretchRect feeds from a *different*
  surface.  Look there instead.
- Both non-NULL → our drop-in DOES have it set, so the black
  screen has another root cause and we go back to the d3d9 trace.

No `src/` logic changed this session; pure analysis + tooling.

---

## 2026-05-24 — Black-screen hypotheses falsified; scope shift to RE ddraw_Dll.dll

Short session, no commits to src/ logic.  Three diagnostic A/Bs in a
row, each falsifying a carry-forward hypothesis from yesterday's
"Eyeball-the-window session" entry.  Endgame: the user approved a
scope shift — instead of more Frida-side hypothesis-testing, fully
reverse-engineer `ddraw_Dll.dll` (the SGL renderer) and recreate it in
`src/` as we go.

### Hypothesis #2 (coord-space mismatch) — FALSIFIED

Changed the placeholder's first `sgl_FillSolidRect(0, 0, 800, 600)`
to `sgl_FillSolidRect(-10000, -10000, 20000, 20000)` — covers any
plausible coordinate system (pixel, NDC, UV, SetZoomFactor-scaled).
Rebuilt, ran with `--keep-window-style --force-windowed --grab-frame
30`.  Result: `runs/blackscreen-diag/eyeball-extreme-coord/frames/
frame_30.bmp` is **800x600 all-zero pixels**.  An extreme rect that
should cover *anything* still produces a black grab — coords aren't
the issue.

### A/B: does sgl_FillSolidRect contribute to the d3d9 trace? — NO

Commented out the FillSolidRect calls entirely (`runs/blackscreen-
diag/eyeball-no-fill`), kept the Begin3D/Finish3D bracket + the
Set2dClippingMode bracket.  Compared d3d9 method counts to the
extreme-coord run:

| method               | extreme-coord (182 frames) | no-fill (184 frames) | retail (925 frames) |
|----------------------|----------------------------|----------------------|---------------------|
| Clear                | 183                        | 185                  | 926                 |
| BeginScene           | 182                        | 184                  | 925                 |
| UpdateSurface        | 182                        | 184                  | 925                 |
| StretchRect          | 182                        | 184                  | 925                 |
| SetTexture           | 736 (= 4/frame)            | 744 (= 4/frame)      | 3708 (= 4/frame)    |
| DrawPrimitiveUP      | 182                        | 184                  | 925                 |
| EndScene             | 182                        | 184                  | 925                 |
| TestCooperativeLevel | 367                        | 369                  | 1851                |

**Per-frame totals are identical** across drop-in (with fills, without
fills) AND retail (which has 925 frames of actual UI rendering).  So
the 1×DrawPrimitiveUP + 4×SetTexture + 1×UpdateSurface + 1×StretchRect
per frame is **NOT user-content draws** — it's the SGL DLL's own
offscreen→swap-chain compositor, one quad/frame regardless of what
the engine asked the SGL DLL to draw.  Our `sgl_FillSolidRect` calls
either reach the DLL and produce no d3d9 output, or never get there
at all.

### `sgl_ClearBuffer(2, 0xFFFF00FF, 1.0)` — also produces all-black

Most informative test of the session.  Even setting the clear color
to bright magenta produced an all-black grab
(`runs/blackscreen-diag/clearbuf-magenta/frame_30.bmp`).  User
confirmed the visible window stayed black throughout.

This is the deciding signal: `sgl_ClearBuffer`'s color arg is being
ignored OR `sgl_ClearBuffer` affects a surface that isn't what
`sgl_GrabScreen` reads (and that the SGL DLL composites).  Both
options point at the same root cause: **our SGL render target is
mis-configured at init**.  Continuing to debug from the
`Patrician3.exe`-side guess-and-grab will keep producing one signal
per session.

### Decision: fully RE `ddraw_Dll.dll` (SGL renderer) before more port work

User answered "ddraw_Dll.dll (SGL renderer)" to the strategic
question and added: "we will try to recreate the wrapper as we RE
it, test it and tweak things that don't fit our purposes".  So Phase
5 work starts now, not after the harness milestone.

Steps landing this commit:

- **`tools/ghidra-headless-sgl.sh`** — sister script to
  `ghidra-headless.sh`, decompiles `vendor/original/ddraw_Dll.dll`
  (540 KB) into `docs/decompiled-sgl/` (gitignored), project name
  `openmare-sgl` to keep the existing Patrician3 project isolated.
- **`.gitignore`** — adds `docs/decompiled-sgl/`.

Carry-forwards:

1. **Survey the decompile**: locate `sgl_FillSolidRect`,
   `sgl_ClearBuffer`, `sgl_GetRectClipper`, `sgl_InitScreen`,
   `sgl_SwapBuffer`, `sgl_Blt_RC`, `sgl_Set2dClippingMode`.  Map each
   to its decompiled body + the .data globals it reads/writes.  New
   doc: `docs/findings/ddraw-dll.md`.
2. **Reconstruct the state machine**: which init calls bind a
   surface to which slot?  Which clipping-mode values mean what?
   What does `SetRenderDest(-1)` / `SetRenderDest(-3)` decode to?
3. **Recreate incrementally**: stand up a minimal SGL replacement
   in `src/sgl_impl/` (real D3D9 or DDraw7, TBD per what the RE
   reveals).  Test by booting Patrician3.exe with `gl.cfg`
   pointing to our `openmare_sgl.dll` instead of `ddraw_dll.dll`.
4. **Fix the drop-in's black screen** as a free byproduct: once we
   understand the state machine, the missing init call(s) will be
   obvious.

### Drop-in command (unchanged) — for the next session that wants a
### live eyeball

    nix develop -c python3 tools/frida_capture.py \
      --remote cutestation.soy:27042 \
      --exe build/openmare-debug.exe \
      --run-dir runs/blackscreen-diag/eyeball-NN \
      --duration-ms 15000 \
      --keep-window-style --force-windowed \
      --exe-args --frames 60000 --grab-frame 30

---

## 2026-05-24 — Eyeball-the-window session: real titled window, still black

Long session, six commits.  Two clear wins, one cleanly-bounded open
problem, two side-quests that paid off.

### Wins

**`sgl_Set2dClippingMode` pre-pump call landed** (commit `13cb74f`).
Retail's `main_loop_body` calls `sgl_Set2dClippingMode(uVar7)` between
`sgl_SetActiveClipper` and the message pump (`uVar7` = 1 in
fullscreen, 2 in windowed).  We were skipping it.  Adding the call
turned the drop-in's per-frame wrapper trace from "BeginScene + Clear
+ EndScene, zero actual draws" into the full retail-shape pattern:
1×`UpdateSurface` + 1×`StretchRect` + 4×`SetTexture` + 1×`DrawPrimitiveUP`
+ 1×`Clear` + 1×`BeginScene` + 1×`EndScene` + 2×`TestCooperativeLevel`
per frame.  User-confirmed: fullscreen now flashes the test scene
briefly before going black instead of being pure black from the start.
Findings doc updated (`docs/findings/sgl-renderer.md` §"Per-frame
render path" + new §"Wrapper per-frame d3d9 signature" table).

**`tests/Makefile` — host gcc + ASan + UBSan runner** (commit
`938454a`).  openrecet-style.  The src/glcfg.c + tests/test_glcfg.c
files are Win32-heavy, so the runner ships `tests/host_inc/{windows,
direct}.h` + `tests/host_compat.c` with a narrow Win32 shim
(types + macros + `GetCurrentDirectoryA` / `GetPrivateProfile{Int,
String}A` / `GetTempPathA` / `GetCurrentProcessId` / `_stricmp` /
`_mkdir`/`_chdir`/`_rmdir`).  The INI parser is a small one — case-
insensitive section/key match, trimming, `;`/`#` comments — enough
for glcfg's reads.  `tests/host_inc/` goes on the include path BEFORE
mingw sees the source, so production code is untouched and the mingw
test path (pytest tests/test_glcfg.py) still works.  Drop-in command:

    nix develop -c make -C tests run

32/32 pass under ASan + UBSan, zero leaks, zero UB.

### Open problem: 800×600 titled window stays all-black

User-visible state after the session's commits (with the test command
`--keep-window-style --force-windowed --exe-args --frames 60000
--grab-frame 0`): a real 800×600 titled window appears.  Contents are
all-black.  Mouse cursor over the window disappears (= our drop-in's
`ShowCursor(FALSE)` is working, but also means the wrapper hasn't
re-set the cursor).  Window starts MINIMISED + flashes in the taskbar
on launch — the user has to alt-tab to it.

The d3d9-trace confirms the wrapper IS rendering: 44 fps of the full
retail-shape per-frame pattern (UpdateSurface + StretchRect + 4×
SetTexture + DrawPrimitiveUP).  Yet the visible window stays black.
Three concrete hypotheses to test next session, in order of cheapness:

1. **`sgl_FillSolidRect` silently no-ops** — retail's UI draw funcs
   like `FUN_0040cda0` (lines 60 + 115) save the 2D clip mode and set
   MODE 3 around each draw.  We tried adding that bracket
   (`if (sgl_Set2dClippingMode) saved = sgl_Set2dClippingMode(3);
   ...draws...; sgl_Set2dClippingMode(saved);`) — kept the bracket for
   fidelity, BUT it alone wasn't enough.  Possible follow-up: hook
   the SGL DLL's `sgl_FillSolidRect` export by name and log every call
   so we know whether our calls actually reach it.  Then trace what
   it produces internally (DDraw `Lock`/`Unlock`/`Blt` on which
   surface?).
2. **Coordinate-space mismatch** — `sgl_SetZoomFactor(400, 400, 1.0)`
   suggests there's a logical coord space.  `sgl_FillSolidRect(0,0,
   800,600)` might map to a fraction or multiple of the actual surface
   coordinates.  Test: draw `sgl_FillSolidRect(-10000, -10000, 20000,
   20000)` to cover any reasonable surface size.  If still black,
   coords aren't the issue.
3. **Render-target / surface mismatch** — `sgl_GetRectClipper()` gives
   us ONE render target; we draw to it.  `sgl_SwapBuffer(2)` presents.
   The end-of-frame `sgl_SetRenderSource(-1)` + `sgl_SetRenderDest(-3)`
   + `sgl_Blt_RC(0)` save/restore is supposed to composite.  We may
   be drawing to the wrong target (e.g. the off-screen back buffer
   that never gets flipped to front).  Test: hook `sgl_SwapBuffer`
   + `sgl_Blt_RC` to see what they actually do under the hood.

### Side-quest #1: d3d9-trace force-load self-call

The original d3d9-trace hook armed on `kernel32!LoadLibrary*` onLeave
to find `Direct3DCreate9`.  The drop-in's wrapper pulls d3d9.dll via
a bypass loader (delay-load helper or `LdrLoadDll`), so our
LoadLibrary watch always missed the first `Direct3DCreate9` call (the
proof: `D3DProxyWindow` — created by Direct3DCreate9 — appears in
the CreateWindowExA track BEFORE our hook arms).  Fix (commit
`8eed24c`): at agent init, `Module.load('d3d9.dll')` then call
`Direct3DCreate9` ourselves to obtain an `IDirect3D9`, read its
vtable (process-global), patch `CreateDevice` statically.  The
wrapper's later `IDirect3D9` shares the vtable, so its `CreateDevice`
call hits our hook regardless of which loader pulled it in.  Released
our extra reference via the IUnknown::Release slot.  The same self-
call approach got applied to `--force-windowed`'s L2 hook in a
later commit, so `--force-windowed` actually intercepts CreateDevice
on the drop-in now (it was a no-op before).

### Side-quest #2: 14-method d3d9 + OutputDebugString capture

While we had the patch out, the d3d9 vtable patch grew from 2 slots
(Present, EndScene) to 14 (TestCooperativeLevel, Reset, Present,
UpdateSurface, StretchRect, ColorFill, BeginScene, EndScene, Clear,
SetTexture, DrawPrimitive, DrawIndexedPrimitive, DrawPrimitiveUP,
DrawIndexedPrimitiveUP).  That's the signal that nailed the "no draws
inside the BeginScene/EndScene bracket" diagnosis above.

`installOutputDebugStringCapture` hooks `kernel32!OutputDebugString
{A,W}` and routes captured strings into agent.log with the `[odbg]`
prefix.  The drop-in's `log_line()` goes through stderr +
`OutputDebugStringA`; stderr is dropped by Frida-spawned processes, so
without this we couldn't see the drop-in's own diagnostic prints.
First use confirmed `sgl_InitHardware ok / sgl_load_archives ok 2
archives / sgl_attach_window ok 800×600` — the drop-in's SGL bring-
up is correct.

`frida_capture.py` gained `--exe-args` (REMAINDER passthrough) so the
harness can drive the drop-in with its own CLI flags
(`--exe-args --fullscreen --frames 60000 --grab-frame 0`).

### Side-quest #3: `--keep-window-style` harness flag

When the eyeball test produced a borderless fullscreen black window,
the diagnosis path went: confirmed via `ddraw_vtable_trace` that
cooperative-level is NORMAL and `CreateDevice` Windowed=1 (so the
wrapper's d3d9 isn't going exclusive) — yet the visible result is
fullscreen-borderless.  The hide_window hooks caught the cause:
SGL DLL / wrapper calls `SetWindowLongA(GWL_STYLE, 0x80000000=WS_POPUP)`
to strip caption+sysmenu, then `SetWindowPos(flags=0x64 =
SHOWWINDOW|FRAMECHANGED|NOZORDER)` to resize.

New flag `--keep-window-style` (added to `installWindowHideHooks` —
shares the SetWindowPos + SetWindowLong intercepts with `--hide-window`)
forces SWP_NOSIZE|SWP_NOMOVE + clears SWP_FRAMECHANGED on SetWindowPos,
and on `SetWindowLong(GWL_STYLE)` ORs back WS_CAPTION|WS_SYSMENU + ANDs
out WS_POPUP.  Also strips WS_EX_TOPMOST on GWL_EXSTYLE.  With this on:
real 800×600 titled "Patrician 3" window appears.  See "Open problem"
above for what's still wrong.

### Drop-in commands for next session

Visual eyeball (windowed, no display takeover):

    nix develop -c python3 tools/frida_capture.py \
      --remote cutestation.soy:27042 \
      --exe build/openmare-debug.exe \
      --run-dir runs/blackscreen-diag/eyeball-NN \
      --duration-ms 15000 \
      --keep-window-style --force-windowed \
      --exe-args --frames 60000 --grab-frame 0

Diagnostic (windowed + traces):

    nix develop -c python3 tools/frida_capture.py \
      --remote cutestation.soy:27042 \
      --exe build/openmare-debug.exe \
      --run-dir runs/blackscreen-diag/diag-NN \
      --duration-ms 12000 \
      --hide-window --force-windowed \
      --d3d9-trace --d3d9-trace-until-frame 100000 \
      --ddraw-trace --ddraw-trace-until-frame 100000 \
      --exe-args --fullscreen --frames 60000 --grab-frame 30

Wrapper IDirectDraw vtable trace (fast, focused on init flow):

    OPENMARE_FRIDA_REMOTE=cutestation.soy:27042 nix develop -c \
      python3 tools/analyze/ddraw_vtable_trace.py --target dropin \
        --tag <label> --duration-ms 5000

ASan + UBSan unit tests:

    nix develop -c make -C tests run

### Carry-forwards

- Window starts MINIMISED + flashes in taskbar.  Side-effect of
  the wrapper's window-management calls; not blocking the eyeball
  once we have visible pixels, but worth fixing for a smooth UX.
  Probably needs intercepting `ShowWindow(SW_MINIMIZE)` or
  `SetForegroundWindow` calls.
- Mouse cursor invisible inside the window.  Drop-in calls
  `ShowCursor(FALSE)` in `create_main_window` (mirrors retail's
  `FUN_004c0a20`); SGL is supposed to render an in-engine sprite
  cursor.  Until we have visible pixels we don't know if the
  sprite cursor is also broken or just being drawn to the same
  black void as the rest.

---

## 2026-05-24 — Wrapper gate found: SGL's FULLSCREEN|EXCLUSIVE request

**6+ sessions of vtable archeology resolved.** The wrapper's
CreateDevice gate is `SetCooperativeLevel` called with
`DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE` (`0x11`) — and the drop-in was
calling it with `DDSCL_NORMAL` (`0x8`) because `src/main.c` defaults
`g_fullscreen=0` (the documented dev-loop default — see
`project_drop_in_defaults.md` memory).  The fix is one CLI flag:
`--fullscreen`.

### Tool — `tools/analyze/ddraw_vtable_trace.py` (commits `6bd3886`, `076d92c`)

Hooks all 143 vtable slots across the wrapper's eight COM interfaces
on the object returned by `DirectDrawCreate`:

| offset | vtable @  | iface         | slots |
|--------|-----------|---------------|-------|
| +0x00  | 0x1813d760 | IDirectDraw   |   23  |
| +0x04  | 0x1813d6ec | IDirectDraw2  |   24  |
| +0x08  | 0x1813d664 | IDirectDraw4  |   28  |
| +0x0c  | 0x1813d5d4 | IDirectDraw7  |   30  |
| +0x10  | 0x1813d5a8 | IDirect3D     |   10  |
| +0x14  | 0x1813d57c | IDirect3D2    |   11  |
| +0x18  | 0x1813d540 | IDirect3D3    |   13  |
| +0x1c  | 0x1813d518 | IDirect3D7    |    8  |

Per-method arg capture (IIDs for QueryInterface, hWnd+flags for
SetCooperativeLevel, WxHxBPP for SetDisplayMode, DDSURFACEDESC for
CreateSurface) means we see WHAT the engine asks for, not just WHICH
method.  Plus the d3d9 chain (Direct3DCreate9 → vtable[0x40] CreateDevice).

The vtable bases came from r2 on `vendor/original/ddraw.dll`:
`DirectDrawCreate @ 0x1800203b` jumps to body @ `0x18040b60`; body
calls factory `0x1800101e` → real ctor `0x1801a560` which writes
the 8 vtable pointers at `[esi+0x00..0x1c]`.

### Side-by-side timeline — the answer in plain sight

Retail vs drop-in vs drop-in-with-`--fullscreen`, first 5 s, sorted
by t_ms, `WaitForVerticalBlank` filtered out:

| event                       | retail              | drop-in            | drop-in+fullscreen |
|-----------------------------|---------------------|--------------------|--------------------|
| SetCooperativeLevel flags   | `0x11` FULLSCREEN\|EXCLUSIVE | `0x8` NORMAL | `0x11` FULLSCREEN\|EXCLUSIVE ✓ |
| SetDisplayMode WxHxBPP      | 800×600×16          | 1920×1080×16       | 800×600×16 ✓        |
| CreateClipper               | (never)             | called             | (never) ✓           |
| RestoreDisplayMode          | called              | (never)            | called ✓            |
| CreateSurface dwFlags       | `0x21` bb=1         | `0x1`  bb=0        | `0x21` bb=1 ✓       |
| **d3d9::Direct3DCreate9**   | fires               | fires              | **fires 3×** ✓      |
| **d3d9::CreateDevice**      | fires (Windowed=0)  | NEVER              | **fires (hWnd=0x270d54, Windowed=0)** ✓ |
| **user-visible**            | game UI             | menu drawn ok      | **fullscreen black screen** (wrapper engaged, no SGL composite) |

The drop-in is the SAME engine SGL DLL as retail; the SGL DLL's bring-up
just chooses NORMAL vs EXCLUSIVE based on the `fullscreen` flag the
engine's InitInstance passes in — and our drop-in passes 0.

### What the user can see — gate IS open, render is the next problem

User confirmed twice: with `--fullscreen [--hide-window]` the engine
takes over the display and presents a **black screen**.  Display takeover
means the wrapper's full state machine engaged (`CreateDevice` ran with
`Windowed=0`, present loop ticks at ~26 Hz visible via
`WaitForVerticalBlank` 128× / 5 s).  Black pixels means our per-frame
SGL draws (the magenta/yellow/cyan test scene in `main_loop_body`)
don't reach whatever surface the wrapper is presenting — same root cause
as the deferred "task #6: per-frame draws land in nothing".  In windowed
mode this was just a tiny BMP that came back zero; in fullscreen it's the
whole monitor going black, which is a much more useful signal.

### Diagnostic invocations

    OPENMARE_FRIDA_REMOTE=cutestation.soy:27042 nix develop -c \
      python3 tools/analyze/ddraw_vtable_trace.py --target retail --duration-ms 5000

    OPENMARE_FRIDA_REMOTE=cutestation.soy:27042 nix develop -c \
      python3 tools/analyze/ddraw_vtable_trace.py --target dropin \
        --tag fullscreen --exe-args --fullscreen --hide-window

### Stop point — clean `/clear`

Major unblock landed.  The 6-session investigation into "wrapper doesn't
engage for drop-in" closes here: the cause was self-inflicted (our
documented windowed-mode default), the diagnostic that proved it is
committed, and the user has subjectively confirmed the gate is now open
(display takeover, present loop active).

**Next session — three candidates, in order of payoff:**

1. **Make the wrapper present visible pixels (= solve task #6 in the
   fullscreen world).**  Now that the wrapper engages, we can trace
   `IDirect3DDevice9::Present` + `EndScene` (already plumbed via
   `--d3d9-trace`) to see whether the wrapper actually issues draws.
   Two sub-hypotheses to test: (a) the wrapper's render thread pulls
   from a buffer we never populate because our `sgl_*` draws go to a
   different surface; (b) the wrapper renders nothing because some
   engine "ready" flag stays 0 — find the flag.
2. **Add `--fullscreen` to the harness's smoke-test default for any
   integration test that depends on wrapper engagement.**  Otherwise
   future test runs will silently regress to the windowed (no-wrapper)
   path again.
3. **Wrapper RE groundwork** — DirectDrawCreate body is now decoded;
   the 8 vtables' contents are mapped.  Wiring this into a Ghidra
   import of `vendor/original/ddraw.dll` (separate project) gives us
   the reimplementation surface for the eventual ddraw.dll replacement.
   Lower urgency now that we have a working tracer.

---

## 2026-05-24 — IAT-patch hypothesis falsified; gate is post-IAT behavioural

Empirical test killed the IAT-patch hypothesis from yesterday.  Built
`tools/analyze/iat_inspect.py` — spawns drop-in (or retail), waits 3 s
for ddraw.dll's DllMain to complete, reads each USER32 IAT slot via the
agent's `readU32` RPC, and classifies the slot value's owning module.

**Drop-in result:** the wrapper IS patching our IAT.

| import                  | slot       | value      | owner     | patched |
|-------------------------|------------|------------|-----------|---------|
| CreateWindowExA         | 0x0041e3d8 | 0x18001122 | DDRAW.dll | YES     |
| ShowWindow              | 0x0041e40c | 0x18001f00 | DDRAW.dll | YES     |
| PeekMessageA            | 0x0041e3f8 | 0x180017c6 | DDRAW.dll | YES     |
| BeginPaint              | 0x0041e3d4 | 0x1800177b | DDRAW.dll | YES     |
| GetSystemMetrics        | 0x0041e3ec | 0x1800204f | DDRAW.dll | YES     |
| DefWindowProcA          | 0x0041e3dc | 0x76fb3c60 | ntdll.dll | YES     |
| AdjustWindowRect/...    | (13 more)  | (USER32)   | USER32    | no      |

13 slots stay in USER32 only because the wrapper doesn't target them
(not because our IAT is unreadable).  Retail's `CreateWindowExA` and
`ShowWindow` slots point at the SAME wrapper hook addresses
(0x18001122, 0x18001f00) — byte-identical patches.

**Conclusion:** mingw's 17-section layout doesn't trip up the wrapper's
import-walker.  The walker (fcn.18046a70, 27 KiB, takes one int arg N
dispatched per-N to a per-(target_module, target_dll, target_api)
block; .text has 142 inline `push N; call thunk` invocations covering
EXE main + `d3d_dll.dll` + `ddraw_dll.dll`) finds and patches just fine.

### Where the gate actually lives — Direct3DCreate9 never fires

Drop-in's `agent.log` shows:

```
[agent] force_windowed[L2]: Direct3DCreate9 hook armed (waiting for first call)
```

Retail's `agent.log` at the same boot phase:

```
[agent] force_windowed[L2]: IDirect3D9::CreateDevice intercepted @ 0x73570050
```

The retail log line means Direct3DCreate9 already ran (returned an
IDirect3D9 instance) and force_windowed attached its CreateDevice
intercept to the returned vtable.  Drop-in: the d3d9 module is loaded
but `Direct3DCreate9` is never called — the wrapper's
IDirectDraw → IDirect3D9 transition never happens.

**Where Direct3DCreate9 hides in the wrapper**: thunk @ 0x1804f2a0
(`jmp dword [d3d9!Direct3DCreate9]`), four direct callers at
0x1801b2ef, 0x1801cbbb, 0x1801e232, 0x1801f81f.  Each caller's pattern
is identical:

```c
if (g_idirect3d9 == NULL)
    g_idirect3d9 = Direct3DCreate9(D3D_SDK_VERSION);  // 0x1844e590
// ...use g_idirect3d9...
```

So these are the four IDirectDraw methods on the fake-DDraw object
that lazy-init D3D9.  The engine (`ddraw_dll.dll`) calls IDirectDraw
methods after `DirectDrawCreate`; retail enters one of these four,
drop-in doesn't.

### What sgl_init_trace + ddraw_trace say about the divergence

Retail ddraw_trace.jsonl (9 entries) — TWO invocations of the SGL
probe `fcn.05002eb0` (each does DirectDrawEnumerateA mode=1, mode=2,
DirectDrawCreate):

```
t=56  DirectDrawEnumerateA  retaddr=0x5002ee6   ← fcn.05002eb0 call #1, mode=1
t=56  DirectDrawEnumerateA  retaddr=0x5002f19   ← #1, mode=2
t=56  DirectDrawCreate      retaddr=0x5002fab   ← #1 mode-2 callback
t=222 DirectDrawEnumerateA  retaddr=0x5002ee6   ← fcn.05002eb0 call #2
t=224 DirectDrawEnumerateA  retaddr=0x5002f19   ← #2
t=224 DirectDrawCreate      retaddr=0x5002fab   ← #2
t=367 DirectDrawEnumerateA  retaddr=0x500333c   ← different probe path
t=367 DirectDrawCreate      retaddr=0x5003353   ← different
```

Drop-in v9 ddraw_trace.jsonl (6 entries) — only ONE invocation:

```
t=109 DirectDrawEnumerateA  retaddr=0x5002ee6
t=109 DirectDrawEnumerateA  retaddr=0x5002f19
t=109 DirectDrawCreate      retaddr=0x5002fab
t=292 DirectDrawEnumerateA  retaddr=0x500333c   ← group C present
t=292 DirectDrawCreate      retaddr=0x5003353
```

So drop-in is missing the "second invocation" of `fcn.05002eb0`.
Static xref of fcn.05002eb0 → 3 callers: `sgl_InitHardware`
(0x5019d50), `sgl_InitHardware_vid` (0x5019ca0), and an internal
helper @ 0x5019c80.  The agent hooks all three; retail's
`sgl_init_trace` log only ever shows ONE `sgl_InitHardware` entry,
yet ddraw_trace catches two `fcn.05002eb0` rounds — so the second
trip must be coming through a path the static analysis hasn't yet
named, or the hook is silently missing the second entry (Frida quirk
TBD).

### Untracked artifact

- `tools/analyze/iat_inspect.py` — the diagnostic script.  Commit
  `ac1285c`.  Run with `--target dropin` (auto-copies the debug
  binary to `/tmp/openmare-<pid>.exe` and spawns it under the game
  dir) or `--target retail` (spawns Patrician3.exe).

### Tests

No unit tests this session — pure-diagnostic.  All evidence is in the
two live runs above + the iat_inspect.py output table.

### Follow-up — Direct3DCreate9 fires for BOTH; gate is at CreateDevice

Built `tools/analyze/wrapper_d3d9_trigger.py` to hook all four
lazy-init sites + DirectDrawCreate body + Direct3DCreate9 +
IDirect3D9::CreateDevice (chained via Direct3DCreate9's onLeave).

Live run, side-by-side:

| t_ms | event                          | retail | drop-in |
|------|--------------------------------|--------|---------|
|   5  | sgl.InitHardware enter         | ✓      | ✓       |
|   5  | sgl.probe enter                | ✓      | ✓       |
|   6  | ddraw.DirectDrawCreate_body    | ✓      | ✓       |
|   6  | ddraw.site_A (lazy-init)       | ✓      | ✓       |
|   6  | d3d9.Direct3DCreate9           | ✓      | ✓       |
|  99  | site_A + Direct3DCreate9 (2nd) | ✓      | ✓       |
| 165  | sgl.probe LEAVE                | ✓      | ✓       |
| 200+ | IDirect3D9::CreateDevice       | (later, post-ShowWindow) | NEVER |

So `Direct3DCreate9` is NOT the divergence point — it fires
identically in both runs.  The actual gate is `CreateDevice` itself,
which retail eventually reaches and drop-in does not.  In retail it
fires AFTER `ShowWindow(hwnd, SW_SHOW)` (from `sgl-init-retail-v5`
agent.log: `force_windowed[L2]: CreateDevice Windowed 0 → 1` appears
right after the `[hide] ShowWindow ... original=0x00000005` line).
Drop-in's `--hide-window` rewrites SW_SHOW → SW_HIDE for the main
HWND, which may explain why the wrapper's state machine doesn't
advance — but the same `force_windowed` + `hide_window` combo was used
on the retail run and that one DID reach CreateDevice, so the gate
must be more nuanced than "window must be visible."

### Stop point — natural /clear

- IAT-patch hypothesis falsified (tool: `iat_inspect.py`).
- Direct3DCreate9-trigger hypothesis falsified (tool:
  `wrapper_d3d9_trigger.py`).
- True gate identified as IDirect3D9::CreateDevice but its precise
  trigger condition is undetermined.
- Two reusable diagnostic tools committed.

**Next session — choose one:**

1. **Trace fake-IDirectDraw vtable methods.**  Hook every method on
   the fake-DDraw object returned by `DirectDrawCreate` (vtable is
   set up inside the wrapper at construction).  Run retail vs
   drop-in for the first 500 ms.  The retail-only methods are the
   suspects.  Likely candidates: `SetCooperativeLevel`,
   `SetDisplayMode`, `CreateSurface`.

2. **Pivot to a re-implemented wrapper.**  We've confirmed the
   wrapper's IAT-patch + Direct3DCreate9 paths work fine on
   mingw-built EXEs; the deeper gate is unclear and may require
   weeks of vtable archeology.  An OpenMare-controlled
   `ddraw.dll` replacement (drop-in compatible with the engine
   `ddraw_dll.dll`'s static DDRAW imports) would sidestep the
   investigation entirely.  Scope: implement `DirectDrawCreate`
   returning a fake IDirectDraw, with a minimal vtable that
   forwards `EnumDisplayModes`/`SetDisplayMode`/`CreateSurface`
   to D3D9 ourselves.  Estimate: 2–3 sessions to a first working
   surface; reuses our existing window-creation + sgl init.

Suggest `/clear` before starting either path.

---

## 2026-05-24 — InitInstance fidelity pass + middle-probe still missing

Five small fidelity ports of retail's InitInstance bring-up, validated
side-by-side against retail with `sgl-init-trace`.  Together they bring
our drop-in to byte-for-byte identical window-creation shape — yet the
wrapper DDRAW.dll's CreateDevice path **still doesn't engage** for the
drop-in.  Final r2 finding rules out the WH_CALLWNDPROCRET hook as the
discriminator; the next hypothesis is IAT-patching of the host EXE.

### Ports landed (commits `272b2a7`, `490cc4f`, `e5887eb`, `40a69e9`, `2d015db`, `7f3978c`)

| commit    | port                                                       |
|-----------|------------------------------------------------------------|
| `272b2a7` | FUN_004c0a20 window-class fidelity (Afx:* class name, CS_HREDRAW|CS_VREDRAW, ShowCursor(0)) |
| `490cc4f` | FUN_004bc680 — SystemParametersInfoA(SPI_SETSCREENSAVEACTIVE/SPI_SETLOWPOWERACTIVE, 0) |
| `e5887eb` | WM_SETICON after CreateWindowEx                            |
| `40a69e9` | brush + title fix — GetStockObject(4) is BLACK_BRUSH (not WHITE); title is "Patrician 3" not "III" |
| `2d015db` | `--image-base 0x400000` + `--disable-dynamicbase` — match retail hInst |
| `7f3978c` | passive LoadLibrary mfc42.dll (presence-fidelity)          |

**Result of all 6 changes together** — drop-in's window-creation event
is now byte-for-byte identical to retail:

| field           | retail                       | drop-in v9 (after this session) |
|-----------------|------------------------------|---------------------------------|
| class name      | `Afx:400000:3:0:900011:0`    | `Afx:400000:3:0:900011:0` ✓     |
| title           | `Patrician 3`                | `Patrician 3` ✓                 |
| WM_SETICON      | fired (icon NULL for us)     | fired (icon NULL) ✓             |
| ShowCursor(0)   | fired                        | fired ✓                         |
| SPI screensaver | off                          | off ✓                           |
| mfc42 loaded    | yes (static import)          | yes (LoadLibrary) ✓             |
| hInstance       | 0x400000                     | 0x400000 ✓                      |

Yet the wrapper still doesn't engage:

| event                       | retail t_ms      | drop-in v9 t_ms |
|-----------------------------|------------------|-----------------|
| DDraw probe round 1         | 56               | 62              |
| sgl_InitHardware ret        | 219              | ≈228            |
| CreateWindowExA             | ≈221             | ≈230            |
| **DDraw probe round 2**     | **222 ⚠️**       | **MISSING**     |
| **CreateDevice intercept**  | **fires ⚠️**     | **never**       |
| DDraw probe round 3         | 367              | 247             |

So the wrapper's discriminator is **none of**: class name, title, icon,
ShowCursor, screensaver SPI broadcast, mfc42 presence, hInstance.

### Negative result — WH_CALLWNDPROCRET hook is a red herring

Investigated PROGRESS's previous hypothesis (wrapper's WH_GETMESSAGE
machinery is the discovery mechanism) by decompiling fcn at
`0x18044670` in r2:

```c
LRESULT __stdcall HookProc(int nCode, WPARAM wParam, CWPRETSTRUCT *p) {
    if (nCode == 0 && p != NULL && p->message == WM_ACTIVATE /*6*/) {
        EnumWindows(/*lpEnumFunc*/ 0x18001b9a, /*lParam*/ 0);
    }
    return CallNextHookEx(NULL, nCode, wParam, p);
}
```

The callback at `0x18001b9a` (which jumps to `0x18044640`) is just:

```c
BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lParam) {
    RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN);
    return TRUE;
}
```

So this whole hook is just "on WM_ACTIVATE, invalidate every window in
the system" — a DDraw repaint-loss workaround.  NOT a discovery
mechanism, not the wrapper's gate.  Hypothesis falsified.

### Next hypothesis — IAT-patching the host EXE

The PROGRESS-noted wrapper hook surface (CreateWindowEx{A,W},
ShowWindow, SetWindowPos, SetWindowLong{A,W}, MoveWindow,
GetWindowRect, GetWindowPlacement) is described as "classic
GetProcAddress + IAT-patch resolution".  If the wrapper walks the host
EXE's IAT (`.idata` section) looking for User32 entries to patch, and
mingw lays out its IAT differently than MSVC 6 — wrapper finds nothing
to patch, never sees our `CreateWindowExA` call, never advances its
state machine, never creates the D3D9 device.

Next session: compare drop-in vs retail IAT layout, instrument the
wrapper's IAT-walk code paths, find the discrimination point.

### Tests

No new unit tests this session — every port was Win32 surface
(window-class registration, OS API plumbing, build flags).  Smoke test:
the harness side-by-side IS the integration test, and it caught all
the regressions immediately.

### Stop point — clean /clear boundary

Six fidelity ports landed and validated.  Hypothesis falsified
cleanly: window-creation shape is identical to retail but doesn't move
the needle, so the wrapper keys on something deeper.  Fresh-scope
session start: IAT investigation, no overlap with this conversation's
window-class focus.  Suggest `/clear` before the next session.

---

## 2026-05-24 — sgl_init_trace works on drop-in + middle-probe mystery

Two QoL fixes that unblock the drop-in's wrapper-bypass diagnostic,
plus a new mystery surfaced now that the diagnostic actually works.

**Commit `42afaa0` — ungate `sgl_init_trace` LoadLibrary watch.**
Same trap `ddraw_trace` had (fixed in `02d2f1f`): name-gating the
LoadLibrary callback. Under retail the explicit
`LoadLibraryA("ddraw_dll.dll")` does match the `/ddraw_dll\.dll/i`
gate, so the watch fires and `sgl_init_trace` attaches. Under the
drop-in the SAME explicit call's arg-string read silently misses
(arg memory may be reused before onLeave fires, or the path goes
LoadLibraryEx{A,W} which we never watched). Result: drop-in's
sgl_init_trace logged `mode=pending → never attached`, completely
blind to the SGL init we needed to diff. Fix: re-poll the module
list on EVERY LoadLibrary* completion (incl. Ex variants), same
pattern as `installDdrawTrace`. Now drop-in surfaces the full
sgl_InitHardware entry+exit+probe timeline.

**Commit `be6662e` — `wslpath_w` pass-through for already-Windows
paths.** When --cwd is passed a windows-style string like
`C:\GOG Games\Patrician 3`, `wslpath -w` silently mangles it into
`CGOG GamesPatrician 3` (strips backslashes — the tool is for
Linux→Windows, not pass-through). `frida.spawn` then fails with
`NotSupportedError 0x10b` (ERROR_DIRECTORY). The error names the
corrupted cwd but nothing points at wslpath as the culprit. Lost
about 10 minutes of this session to it. Now we pass-through any
input that starts with a drive letter or UNC `\\`; only actual
Linux paths get fed to wslpath.

**Comparison run** — `runs/sgl-init-retail-v3/` vs
`runs/sgl-init-dropin-v3/` (both Patrician3 + drop-in side by side
with `--hide-window --force-windowed --ddraw-trace --d3d9-trace
--sgl-init-trace`):

| event                         | retail              | drop-in              |
|-------------------------------|---------------------|----------------------|
| sgl_InitHardware entry        | t=51ms              | t=85ms               |
| probe (fcn.05002eb0) entry    | t=55ms              | t=86ms               |
| sgl_InitHardware return       | t=219ms (flag=0)    | t=259ms (flag=0)     |
| DDraw probe round 1           | t=56-57 (in-fn 2eb0)| t=86 (in-fn 2eb0)    |
| DDraw probe round **2**       | **t=221-222 ⚠️**    | **MISSING ⚠️**       |
| DDraw probe round 3 (fn ~3280)| t=364               | t=274                |
| D3D9 CreateDevice intercept   | fires (Windowed→1)  | never fires          |
| sgl_GetRectClipper            | not called          | t=272 (we call it)   |
| sgl_InitScreen                | not called          | t=274 (we call it)   |
| Window class                  | `Afx:400000:3:0:...`| `OpenMareMain`       |

Hardware init succeeds identically (retval=0x1, flag=0x0 in both).
The drop-in IS reaching the same SGL bring-up. Both runs walk
probe rounds 1 + 3 (same code paths). What's MISSING in the drop-in
is the middle round (retail's round 2 at t=221-222), and downstream
of that the wrapper never invokes `Direct3DCreate9` → no D3D9 device.

**The middle-probe mystery — surface and pruning.** Round 2's
`retaddr=0x5002ee6` and `0x5002f19` are unambiguously inside
`fcn.05002eb0` (the two `DirectDrawEnumerateA` call sites at
offsets +0x31 and +0x64), so the function body fires twice in
retail. Yet our `Interceptor.attach` hook on the function entry
(0x5002eb0) fires **only once**. That's the mystery: how does
the body run a second time without the entry hook firing?

Hypotheses examined and pruned:

- **Other-caller theory** — would the second invocation come from
  the OTHER discovered caller (`fn.5019c80`, the helper that wraps
  the probe; or `sgl_InitHardware_vid` at 0x5019ca0)? Both ARE
  hooked under `SGL_PROBE_CALLER_RVAS`; neither fires in either
  run. Indirect via function-pointer table? Python-scanned for any
  `FF 15 <imm>` referencing a slot containing 0x5002eb0 — none.
- **Re-entry into sgl_InitHardware** — gate flag @ 0x5080f00 is 0
  on the captured InitHardware entry+exit, so a re-entry would NOT
  early-out at the gate check; it would run the full init body
  including the probe call. But Frida's hook on the export
  (`sgl_InitHardware` @ 0x5019d50) fires only once.
- **JMP-into-middle of fcn.05002eb0** — could explain the body
  firing without the entry hook tripping. The disasm shows
  fcn.05002eb0 is a single small basic block (137 bytes) with no
  internal labels that look like sensible jmp targets, so this
  would require a wrapper-side patch we haven't catalogued.
- **Stale Frida backtrace** — round 2's backtrace
  `[0x5002ee6, 0x18041190, 0x5002ee6, 0x5019dde]` has duplicate
  `0x5002ee6` entries, classic stale-frame signature. So the
  backtrace UPSTREAM of the call site is unreliable. But the
  `retaddr` field (`this.returnAddress` in onEnter) is read at
  the moment of the hook fire and IS authoritative — it tells us
  the call came from inside fcn.05002eb0 unambiguously.

So all the well-known callers of fcn.05002eb0 are accounted for
and none of them explain round 2. The wrapper DDRAW.dll itself
doesn't expose a path that would re-enter ddraw_Dll.dll's probe
(the dependency only goes ddraw_Dll → DDRAW, not the other way).
Most likely candidate left: **the wrapper subclasses or hooks
fcn.05002eb0 itself** as part of its DDraw-interception machinery
— this would route subsequent calls through a wrapper-side
trampoline that bypasses our entry hook. But that's speculation;
the next session needs to add a hook at EACH internal call site
within fcn.05002eb0 (0x5002ee1 and 0x5002f14) and compare entry-
vs-internal hit counts to confirm.

**Wrapper window-hook surface (from r2 on `ddraw.dll`).** Looking
at where the wrapper plugs into windows revealed the actual
machinery — useful background for the next session:

- **WH_GETMESSAGE hook installer at 0x180468cb.** Wrapper wraps
  `SetWindowsHookExA`: if `idHook==7` (WH_GETMESSAGE) the wrapper
  substitutes its own callback at 0x1800232e (= `jmp 0x18046740`,
  which calls `GetClientRect` + `ClientToScreen` and rewrites the
  message's x/y — i.e. a mouse-coordinate transformer for
  windowed-mode scaling). HHOOK is stashed at 0x1844dff0.
- **Window enumeration at 0x1804468f.** Wrapper imports
  `EnumWindows` + `GetWindowThreadProcessId` (5 callers) — uses
  these to find its target HWND, stashes it at 0x1844e5a0.
- **User32 IAT-hook surface.** Wrapper has `CreateWindowEx{A,W}`,
  `ShowWindow`, `SetWindowPos`, `SetWindowLong{A,W}`,
  `MoveWindow`, `GetWindowRect`, `GetWindowPlacement`, etc as
  strings in `.data` (not `.rdata`) — classic GetProcAddress +
  IAT-patch resolution. Wrapper intercepts these to capture and
  manipulate the host's window state.

None of these are dirty-marked as "Patrician3-only" — no exe-name
strings, no MFC-class-name strings in the binary. So the
window-class-name hypothesis (retail uses `Afx:400000:3:0:900011:0`,
drop-in uses `OpenMareMain`) is NOT confirmed by static analysis;
the wrapper doesn't appear to gate on class name. Whatever the
discriminator is, it's behavioural.

**Tests:** 6/6 green (CPR suite unchanged).

**Stop point** — clean `/clear` boundary:

- sgl_init_trace works for drop-in (was completely blind before).
- harness foot-gun (`--cwd "C:\…"`) fixed; reduces dropped time
  on future re-runs.
- Diagnostic surface is now apples-to-apples between retail and
  drop-in for SGL bring-up.

**Negative result tested live: internal-callsite hooks break the
probe.** I tried option 1 from the prior list inline this session —
added Interceptor.attach at 0x5002ee6 and 0x5002f19 (the
instructions immediately AFTER each `call DirectDrawEnumerateA`
inside fcn.05002eb0). The hooks DID fire once each, but ALL
subsequent execution diverged: round 2 + round 3 never happened,
sgl_InitHardware never returned an event, ddraw_trace.jsonl
truncated at t=59 (one DirectDrawCreate in), and the wrapper's
CreateDevice never fired. So the data was unusable AND it
confirmed that Frida's instruction-relocation at non-entry
addresses corrupts execution flow here (probably the displaced
3-byte `mov eax, [esp+0x10]` at 0x2ee6 doesn't relocate cleanly).
Reverted, didn't commit. Note for next session: a per-call-site
HIT COUNT needs a different mechanism — `Stalker` or a
`hardware-breakpoint`-style observer that doesn't patch the
instruction stream.

**Adjacent finding from the failed experiment.** Under the broken
retail-v4 run, ddraw_Dll.dll's probe stalled and the wrapper's
`Direct3DCreate9` STILL fired (hook armed), but
`IDirect3D9::CreateDevice` did NOT. So the wrapper's CreateDevice
appears gated on the probe completing successfully — same symptom
the drop-in has. Reinforces the hypothesis that drop-in's missing
middle-probe round is the actual cause of "wrapper doesn't create
a D3D9 device" (not e.g. window-class mismatch or window timing).

**Next session** picks one of (in order of likely payoff):

1. **Hook ddraw.dll's window-enumeration / hook-install paths
   directly.** Backtraces from `EnumWindows` + the wrapper's
   WH_GETMESSAGE installation tell us WHEN the wrapper decides it
   has the host's HWND. If retail fires it but drop-in doesn't,
   the difference is in what host-side event triggered it.
2. **Stalker-based body-trip counter.** Replace the instruction-
   patching approach with Frida's `Stalker.follow` on the SGL
   init thread bracketed around the probe; count hits at 0x5002ee6
   without modifying code. Less surgical, much heavier, but
   non-destructive — the only way to confirm the wrapper-trampoline
   hypothesis without forking the probe's behaviour.
3. **Window-class A/B test.** Change drop-in's class to
   `Afx:400000:3:0:900011:0` literally. If the wrapper engages,
   we have a (negative-to-prior-hypothesis) answer. If it doesn't,
   we've ruled out class-name gating live (the static analysis
   already says no).
4. **MFC bring-up minimal port.** Mirror retail's MFC
   InitInstance shape verbatim (instead of plain Win32). The
   wrapper probably keys on something MFC sets up — message
   pump topology, idle handler, window lifecycle — that we'd
   never replicate without going through MFC's machinery.

---

## 2026-05-24 — Backtrace of EndScene + drop-in DLL-search fix

Follow-up addition to today's earlier session (D3D9 trace + gl.cfg).
Two more commits landed; the wrapper-bypass story is now fully closed
end-to-end, and the drop-in's all-zero-grab puzzle has its first
concrete fix.

**EndScene backtrace (commit `367d41b`)** — extended `d3d9_call` events
with `Thread.backtrace` for the first 12 calls. The result tells us
the FULL story of where per-frame render comes from:

```
EndScene fired at DDRAW.dll+0x42963
  ↑ d3d9.dll+0x66530        (EndScene impl)
  ↑ DDRAW.dll+0x42963       (render dispatcher)
  ↑ DDRAW.dll+0x70213       (caller of dispatcher)
  ↑ DDRAW.dll+0x72ffd
  ↑ DDRAW.dll+0x43abd
  ↑ DDRAW.dll+0x43ac2       (likely the wrapper's WindowProc)
  ↑ 0x76f3b03b              (user32 message dispatch range)
```

**ZERO Patrician3.exe frames anywhere in the stack.** The wrapper
DDRAW.dll autonomously drives per-frame render, triggered by Windows
messages dispatched on the engine's window. The engine itself just
needs to be alive and have a window with a pumped message queue —
the wrapper subclasses or hooks the window proc and does the rendering
from there.

This finally explains hypothesis #1 in full: not only does the wrapper
bypass SGL post-init, the wrapper bypasses the ENGINE post-init for
render too. SGL/engine are the boot-time setup; the wrapper takes
over from there.

**Drop-in DLL-search fallback (commit `3bc3177`)** — direct
implication of the bypass finding: for our drop-in to behave like
retail, the WRAPPER MUST LOAD. Without it, no autonomous render, no
pixels in our sgl_GrabScreen.

Verified via the harness that the wrapper wasn't loading under Frida
spawns. Root cause: `init_game_dir()` in `src/main.c` bailed when
`OPENMARE_GAME_DIR` was unset, which is the case under Frida (its
`device.spawn()` doesn't propagate WSL env vars to the Windows-side
process). Without env, no `SetDllDirectoryA`, so the SGL DLL's static
`DDRAW.dll` import resolved to system32 ddraw.dll instead of the
wrapper.

Fix: when env is unset, use `GetCurrentDirectoryA()` as the game dir
(Frida DOES set cwd via `device.spawn(cwd=...)` so this is reliable).
Standalone runs unchanged. Now d3d9.dll loads correctly under harness
spawns (visible via the `Direct3DCreate9 hook armed` log line). The
wrapper still hasn't called `Direct3DCreate9` in the test window —
need to investigate why on the next session, but the search-path
plumbing is now correct.

**Cumulative session changes (5 commits across both sessions):**

1. `db95461` — D3D9 device tracer (--d3d9-trace) confirms hypothesis #1
2. `3951082` — inspectSglPath RPC + live-bytes thunk inspector
3. `ab72ec9` — wrapper module inspection + EndScene call-site decode
4. `1980c32` — gl.cfg + game.ini parser, 32 native + 1 pytest test
5. `367d41b` — d3d9_call events include backtrace (8 frames, first 12)
6. `3bc3177` — main: cwd fallback when OPENMARE_GAME_DIR is unset
7. `01146b5` — docs: session log (first half)

**Tests:** 6/6 green.

**Open puzzles for the next session:**

1. **Why doesn't the wrapper create its D3D9 device under our drop-in?**
   Under retail, the device is created during SGL init's first
   `sgl_InitHardware` call. Under our drop-in, SGL init runs (per the
   standalone smoke test that shows the full SGL chain succeeding) but
   the wrapper's Direct3DCreate9 isn't called. Possibilities:
   * SGL DLL is being loaded but its DllMain isn't running the
     wrapper's setup
   * Wrapper is loaded but waits for a specific config (gl.cfg key?
     window class?) before creating the device
   * Our window class differs enough that the wrapper's
     subclassing/hooking fails silently
   Quickest diagnostic: hook the wrapper's `DDRAW.dll!DllMain` and
   `DDRAW.dll!DirectDrawCreateEx` (DDraw API entry points) under the
   drop-in run, see what fires and what doesn't.

2. **Window-class parity.** Retail's MFC-generated class is
   `Afx:400000:3:0:900011:0`. Our drop-in uses `OpenMareMain`. The
   wrapper might key on the class atom or name. Match the class
   name and see if anything changes.

3. **Function start in DDRAW.dll for the EndScene dispatcher.**
   Offline objdump shows the dispatcher function spans at least
   0x18041410-0x18042970 (~5.6KB). No 0xCC inter-function padding in
   that range — it's a single very large function. Identify it more
   precisely with offline r2 + xref analysis if blocker.

**Stop point** — clean `/clear` point:
  * 6 commits landed across the two sessions.
  * Hypothesis #1 confirmed end-to-end (wrapper bypasses both SGL
    and engine for per-frame render).
  * Drop-in's missing wrapper-load issue fixed.
  * Next concrete unblock target: get the wrapper to create its D3D9
    device under the drop-in.

---

## 2026-05-24 — D3D9 wrapper bypass confirmed + gl.cfg parser

Unattended session. Picked up next-session candidates #1, #3, #4 from the
prior log. Three commits landed: a D3D9 device tracer, a diagnostic
suite that pins down where the bypass happens, and a port of retail's
gl.cfg + game.ini parser with a native test suite.

**Hypothesis #1 confirmed (commit `db95461`)** — Added `--d3d9-trace`
to the harness. Hooks `IDirect3DDevice9::Present` (vtable slot 17,
offset 0x44) and `::EndScene` (slot 42, offset 0xA8) on the wrapper's
D3D9 device by walking `Direct3DCreate9` → `CreateDevice` → device
vtable. LoadLibrary* watch defers install if d3d9.dll hasn't loaded
yet (mirrors the L2 force_windowed pattern).

Fullscreen retail run with both --sgl-trace and --d3d9-trace:
  * 138 sgl_* events, all at frame 0 (init + cleanup chain, t=552→727ms)
  * 0 sgl_* events after frame 1
  * 299 EndScene events, frames 5→601 (1 per frame, retaddr constant
    at 0x18042963)
  * 0 Present events — wrapper uses a different swap mechanism
    (IDirect3DSwapChain9::Present or D3D9Ex::PresentEx — TBD)

Hypothesis #1 from yesterday's puzzle confirmed: **the wrapper bypasses
SGL post-init for per-frame render.** The 173ms gap in the sgl_* trace
is the engine handing off to the wrapper's autonomous render path.

**Bonus puzzle (commit `3951082`)** — `inspectSglPath` RPC + the
`tools/analyze/inspect_thunk_live.py` driver read live bytes from the
running process. They reveal that Frida's `Interceptor.attach` on
6-byte `ff 25 imm32` thunks did NOT modify the thunks OR the slot
targets — yet 138 events fired during init. So Frida is using a
non-byte-visible mechanism (probably page guards / VEH). Then post-
init the mechanism stops working, OR the engine genuinely stops
calling sgl_* (everything routes through the wrapper). The 137
non-`sgl_InitHardware` events at frame 0 ALL had retaddrs inside the
SGL DLL (0x501****): they were DLL-internal cross-calls, not engine
→ DLL calls. So our coverage of "engine → SGL DLL" boundary was
always just 1 hit. The wrapper-handled per-frame work invisibility
is real.

**Wrapper module pinned (commit `ab72ec9`)** — Added two diagnostic
RPCs (`enumerateModules`, `readBytesAt`) and `tools/analyze/wrapper_inspect.py`.
Runtime module map of retail:

| module             | base       | size       | role                    |
|--------------------|------------|------------|-------------------------|
| Patrician3.exe     | 0x00400000 | 0x002f9000 | engine                  |
| ddraw_dll.dll      | 0x05000000 | 0x000a8000 | SGL DLL (180 exports)   |
| DDRAW.dll          | 0x18000000 | 0x00559000 | DirectDraw→D3D9 wrapper |
| nvd3dum.dll        | 0x65bc0000 | 0x03d96000 | NV user-mode driver     |
| d3d9.dll           | 0x73530000 | 0x0017a000 | real Windows D3D9       |

Two DLLs distinguishable by name: `ddraw_dll.dll` (SGL) vs `DDRAW.dll`
(wrapper) — both in the same process at different bases.

Read 256 bytes backward from retaddr 0x18042963 (= DDRAW.dll + 0x42963).
The 6-byte sequence ending exactly at the retaddr is
`ff 92 a8 00 00 00` = `call dword [edx + 0xA8]` = vtable slot 42
(EndScene). 16 bytes earlier in the same function is `ff 91 a4 00 00 00`
= `call dword [ecx + 0xA4]` = BeginScene. So one function in the
wrapper at offset ~0x42800-0x42980 brackets each frame's render with
BeginScene/EndScene plus multiple other indirect calls
(`ff 91 64 01 00 00`, `ff 92 4c 01 00 00`, `ff 92 50 01 00 00`). This
is the wrapper's per-frame render dispatcher; its caller (still TBD)
fires it once per main-loop iteration.

**gl.cfg + game.ini parser ported (commit `1980c32`)** — new
`src/glcfg.{c,h}` mirrors retail's `FUN_004bc010`. Loads:
  * gl.cfg keys: `DLL`, `FullScreen`, `ForceRedraw`, `UseFlip`
    (key=value lines, BEGIN/END blocks ignored, both `0/1` and
    `yes/true/on` truthy forms)
  * game.ini [SGL]: `SmpRate`, `SmpBits`, `SmpChannels`, `ColDepth`,
    `Size` — read via GetPrivateProfile*A, with retail's clamp +
    quantisation rules verbatim.
Both files resolved to absolute paths against cwd before parsing
(GetPrivateProfile* with relative paths searches `C:\Windows\` not
cwd — burned ~5 min on this).

`main.c` wires it in: `glcfg_load()` runs after auto-cd, prints values
to stderr, `sgl_boot_hardware()` uses `g_glcfg.dll` instead of the old
`DEFAULT_SGL_DLL` hardcode. GOG install behaviour unchanged (minimal
gl.cfg + no game.ini → all defaults).

`tests/test_glcfg.c` is a native mingw32 test binary; 32 assertions in
6 cases cover defaults, GOG layout, full key set, bool words, game.ini
reads, and clamp boundaries. `tests/test_glcfg.py` wraps it as a pytest
that builds the C test on demand and asserts pass. **6/6 green.**

**Tasks deferred (need human / setup):**

* Task #2 (manually-trampoline the 9 Frida-rejected sgl_* thunks) is
  demoted — our live-bytes evidence shows even the "successful"
  attaches don't visibly patch, so manual trampolines would target a
  problem that isn't where we thought.
* Task #3 (run `--sgl-trace` against the drop-in's own boot) needs
  spawning from the game dir so the SGL DLL's static DDRAW.dll import
  resolves to the wrapper, not system32 ddraw.dll. Either copy the
  drop-in into the game dir before spawn, or call
  `SetDllDirectoryA()` before sgl_load. Also needs the agent's
  Patrician3.exe-specific hooks to skip gracefully when the module
  isn't loaded.

**Open puzzle for the next session:** find what fires the wrapper's
render dispatcher (BeginScene/EndScene bracket function in DDRAW.dll
at offset ~0x42800-0x42980). Two angles:
  1. Find the function start by scanning backward for prologue, hook
     it, log this.returnAddress — gives the caller's address. If that
     caller is in the wrapper too, repeat one level up; eventually we
     should hit Patrician3.exe code that triggers it. THAT call site
     is what our drop-in is missing.
  2. Stalker the engine main thread for one frame and search for any
     wrapper-side (0x18000000+) call destinations. Heavyweight but
     gives a complete trace.

Either path leads to "what does retail call per-frame that our drop-in
doesn't" — the underlying blocker for the all-zero-grab bug.

**Stop point** — clean `/clear` point:
  * Three commits landed; 6/6 tests green.
  * Hypothesis #1 confirmed; wrapper module pinned; gl.cfg parser
    landed with full test coverage.
  * Two deferred tasks documented with the work needed to unblock.

---

## 2026-05-24 — Thunk-side sgl_* tracer + the post-init silence puzzle

Picked up the load-bearing follow-up from the prior session: rebuild the
sgl_* tracer to hook **EXE-side `jmp [slot]` thunks** instead of DLL-
side function pointers, so 171 Frida trampolines no longer corrupt the
SGL DLL.  Tracer rewrite landed and validated; the engine boots
normally under `--sgl-trace` for the first time.  But the trace
reveals a new puzzle that wasn't visible while the old tracer was
breaking init: **even with working thunk-side hooks, post-init
sgl_* calls don't fire our trace handlers — yet BMPs render
correctly.**  Something is dispatching steady-state SGL calls
through a path that bypasses our thunk hooks entirely.

**What landed (one commit, `edf673e`):**

`tools/frida/openmare-agent.js::installSglTraceProbes` rewritten:

1. Build a `slotVa(uint32) → {name, slotPtr}` map from the 180-entry
   table at `ADDR.sgl_table_base`.
2. `readByteArray(mod.size)` over the EXE module (Patrician3.exe,
   ~2.96 MB), single-pass linear scan for `ff 25 ?? ?? ?? ??`.
3. For each match, dword-decode the operand; if it's one of our 180
   slot VAs, `Interceptor.attach` to the thunk's EXE address.
4. Emit per-call events with `slot_va`, `thunk_va`, `fn_addr`
   (read lazily so re-binds would surface), `retaddr`, `args`.

The hand-rolled scan replaces an earlier `Memory.scanSync('ff 25 ?? ??
?? ??', ...)` attempt that Frida 17.5.1 rejected with "invalid match
pattern" — its parser wouldn't accept the wildcarded form even though
the docs say it should.  Reading the whole module as `Uint8Array` and
walking byte-by-byte is one-shot at install time, so the simplicity
wins.

Driver counterpart (`tools/frida_capture.py`):
- `sgl_trace_ready` log line now reports `installed`, `thunk_slots`,
  `thunkless`, `null_slots` (replaces the old single `installed/180`).
- `sgl_call` writer adds `thunk_va` alongside `slot_va` and `fn_addr`.

**Three runs validated against retail (all `runs/sgl-trace-boot/2026-*-fullscreen-*`)** —

| run                                        | sgl-trace | what it confirmed                                                                          |
|--------------------------------------------|-----------|--------------------------------------------------------------------------------------------|
| `20260524-070000-fullscreen-notrace`       | OFF       | retail-fullscreen-under-frida-agent boots cleanly → 800×600 main-menu BMPs, 6300+ colors  |
| `20260524-071804-fullscreen-thunktrace`    | ON        | engine *also* boots cleanly under `--sgl-trace` (BMPs identical to control)                |
| `20260524-072838-fullscreen-nogate`        | ON, gate=100k | rules out the `until_frame` gate closing prematurely — trace still stops at t=727ms     |

All three reached engine frame ~600 in ~7s.  The thunk-side rewrite
delivers the goal we set out to achieve in this session: **trace can
now be enabled without breaking boot**.  168/180 slots get probes
attached on each run (12 thunkless — exports the engine never calls
via the `ff 25` form; 9 short-prologue Frida rejections — same 9 as
before, e.g. sgl_Begin3D, sgl_Finish3D, sgl_GrabScreen is fine, see
list in earlier session).

**The new puzzle — every `--sgl-trace` run produces the EXACT SAME 138
events with the SAME histogram:**

```
  1 sgl_InitHardware
  1 sgl_SetActiveClipper
  1 sgl_SetRenderSource
  1 sgl_SetRenderDest
128 sgl_FreeOdinMesh
  1 sgl_FreeAllTextures
  2 sgl_DestroyActiveScreen
  2 sgl_CleanUp
  1 sgl_ShotDown
```

All 138 events fire in a 175ms window (t=552 → t=727), all tagged
`frame=0` (= before `fn_frame_limiter` first runs to populate
`g_manual_frame_counter`).  Then the trace is silent for the
remaining 6.8 seconds — even as BMPs at frames 100 and 300 land in
`vendor/original/grabs/`.

**Why this is paradoxical:** `FUN_004b8ff0` (end_of_frame) line 31 in
the decompile is `FUN_004bb550(2, 0)` = `sgl_GrabScreen` via the
thunk at `0x4bb550`.  Our scan finds that thunk, our agent.log
confirms it's attached (NOT in the 9 rejected, NOT in the 12
thunkless).  Yet not a single `sgl_GrabScreen` event ever fires.
Ditto for every other hot per-frame call:

```
fn  Begin3D  thunk_va=0x4bb200  (rejected — Frida short-prologue)
fn  ClearBuffer  thunk_va=0x4bb268  (hooked, never fires post-init)
fn  Blt_RC  thunk_va=0x4bb360  (hooked, never fires)
fn  FillSolidRect  thunk_va=0x4bb430  (hooked, never fires)
fn  Finish3D  thunk_va=0x4bb440  (rejected)
fn  SwapBuffer  thunk_va=0x4bb460  (hooked, never fires)
fn  GrabScreen  thunk_va=0x4bb550  (hooked, NEVER FIRES — but BMPs prove it gets called!)
fn  SetConstantColor  thunk_va=0x4bb870  (hooked, never fires)
fn  SetZoomFactor  thunk_va=0x4bba68  (hooked, never fires)
```

So the engine IS calling `sgl_GrabScreen` (BMPs land) but the call
**does not flow through the EXE thunk we hooked.**  A scan ruled out
the obvious alternative — `ff 15 [imm32]` (call indirect through
slot, inlined at call sites): only 2 such sites exist in the whole
EXE, both for `sgl_LoadZObject` and `sgl_LoadObject`, neither in
the hot path.

**Working hypotheses for the post-init silence** (in order of
plausibility, to be checked next session):

1. **The 128-FreeOdinMesh + DestroyActiveScreen + CleanUp + ShotDown
   chain IS a real cleanup, the SGL DLL gets `FreeLibrary`'d, and
   the engine then falls back to a different rendering DLL** (most
   likely the `<gamedir>/ddraw.dll` wrapper directly, NOT through
   the SGL slot table).  In this case the engine's "real" main-menu
   render happens via DirectDraw7-style direct calls on the wrapper
   that bypass `ddraw_Dll.dll` entirely.  Validates by: hooking the
   wrapper's `IDirect3DDevice9::Present` (which the `D3DProxyWindow`
   HWND class strongly implies exists) — those events should fire
   per-frame in the same windows where SGL events are silent.
2. **The SGL DLL has SELF-MODIFYING dispatch** — after init it copies
   the thunk targets into an internal dispatch table and stops
   calling through the EXE's thunks for hot operations.  Less likely
   for an MSVC 6 engine but possible.  Validates by: re-checking
   `FUN_004b8ff0`'s actual runtime bytes at the call site for
   `FUN_004bb550` — if it's been rewritten from `e8 <rel32>` to
   something else, that's the answer.
3. **An MFC subclass or message-pump injection takes over rendering
   per-frame and we're seeing the wrapper handle WM_PAINT directly**
   — would also bypass SGL entirely.  Validates by: hooking
   `user32!DispatchMessageA` (we already do for input recording) and
   checking what WindowProc is being called per-frame.

Hypothesis #1 is the most likely.  The `D3DProxyWindow` HWND class
(only seen in fullscreen runs) is a clear marker that the
`<gamedir>/ddraw.dll` wrapper is running its own D3D9 device
underneath, independent of whatever the SGL DLL does.  The 173ms
"unaccounted" gap between SGL init and SGL cleanup is plausibly
when the engine probes the wrapper, decides it's good enough, and
swaps render paths.

**Tests green:** 5/5 (no code changes to tested surfaces).

**Stop point** — clean `/clear` point:

- Thunk-side tracer landed and committed.  Engine boots normally
  under `--sgl-trace` for the first time — the previous "trace
  corrupts init" wall is gone.
- Three validation runs preserved under `runs/sgl-trace-boot/2026*-fullscreen-*/`
  (all gitignored) — control + with-trace + nogate-diag.
- New puzzle (post-init silence) documented with hypotheses;
  next session can pick any of the three diagnostic directions.

**Next session candidates** (in priority order):

1. **Hook the wrapper's `IDirect3DDevice9::Present`** to validate
   hypothesis #1.  We already have the `Direct3DCreate9` hook for
   `--force-windowed` (vtbl slot 0x40 = CreateDevice).  Add a
   similar onLeave that walks the returned device vtbl to slot
   `0x44` (= `EndScene`) or `0x11` (= `Present`) and attaches.  If
   it fires per-frame in the same windows where our SGL trace is
   silent, hypothesis #1 is confirmed and we know the real
   rendering path.
2. **Hook the 9 Frida-rejected thunks via a different mechanism**
   (Stalker, or manual `Memory.patchCode` trampolines).  Would
   close the visibility gap on Begin3D/Finish3D etc.  Independent
   of hypothesis-#1 work.
3. **Add `--sgl-trace` to the drop-in's own boot** (no `--remote`
   needed, just run our `openmare-debug.exe` under frida-server).
   Compare against the retail trace's init+cleanup chain; tells us
   if our drop-in is missing one of those 138 calls.
4. **`gl.cfg` parser** — unchanged from before, still independent of
   the trace work.

---

## 2026-05-24 — Fullscreen baseline + tracer-is-the-bug correction

Picked up queued candidate #1 from the previous session — "trace retail
in NORMAL (fullscreen) mode to get an accurate baseline `sgl_*` call
sequence."  Two takeovers, one with-trace and one no-trace control.
Result: the previous session's load-bearing conclusion (`sgl_InitHardware`
fails under `--force-windowed` because the wrapper rejects windowed
mode) **was wrong**.  The actual failure is that **the `--sgl-trace`
probes themselves corrupt the SGL DLL enough to crash init**.  In
fullscreen-without-trace the engine boots cleanly to the main menu and
`sgl_GrabScreen` returns real pixels.

**Runs landed (both gitignored under `runs/sgl-trace-boot/`):**

- `20260524-065810-fullscreen/` — `--sgl-trace --sgl-trace-until-frame
  600 --duration-ms 8000` (no `--force-windowed`, no `--hide-window`).
  Wrapper creates `D3DProxyWindow` + `SystemUserAdapterWindowClass`
  (new HWND classes vs the `--force-windowed` baseline; both are the
  wrapper's fullscreen-device proxies).  Frame counter rate 705/8s ≈
  88 FPS (vs 91/s under the gated `--force-windowed` run — fullscreen
  bypasses some Sleep gate).  Trace volume: **138 events, all bunched
  at frame 0 (t_ms 9 → 193ms)**.
- `20260524-070000-fullscreen-notrace/` — same flags MINUS `--sgl-trace`,
  PLUS `--capture-frames 100,300,500`.  Engine ran 601 frames in 7s,
  two BMPs landed.  Both are **800×600 24-bit, mean 101, 6300+ unique
  colors** — the actual Patrician III main menu, in fullscreen.

**Side-by-side of the two trace runs** (today's fullscreen vs the
previous `--force-windowed` from `runs/sgl-trace-boot/sgl_trace.jsonl`):

| metric                  | fullscreen | --force-windowed |
|-------------------------|------------|------------------|
| frames reached          | 705        | 525              |
| sgl_* call count        | 138        | 138              |
| call histogram          | identical  | identical        |
| first call              | sgl_InitHardware @ t=9ms | (same) |
| last init call          | sgl_SetRenderDest @ t=9ms | (same) |
| gap to first cleanup    | 173ms (no sgl_* calls) | (same) |
| cleanup pattern         | 128× FreeOdinMesh + 1× FreeAllTextures + 2× DestroyActiveScreen + 2× CleanUp + 1× ShotDown | (same) |
| display-mode HWNDs      | D3DProxyWindow, SystemUserAdapterWindowClass | (neither) |

The histograms being byte-for-byte identical was the tell.  If
display-mode were the load-bearing factor we'd expect *different*
failures in the two paths; instead they fail at the exact same point
in the exact same way.  The display-mode flip changed which HWNDs the
wrapper creates but not which sgl_* calls succeed.

**Correction to the previous session's decompile read of `FUN_004bc680`:**
the `iVar1 == 0` branch I claimed we were in (init-fail → cleanup ×2)
actually doesn't match the trace.  The previous trace shows
`sgl_InitHardware` then `sgl_SetActiveClipper` / `sgl_SetRenderSource`
/ `sgl_SetRenderDest` — three internal calls whose retaddrs land in
the SGL DLL's own `.text` (0x501****), not in `FUN_004bc680`'s
cleanup at `0x4bc6**`.  So `sgl_InitHardware` actually **succeeded**;
those 3 follow-up calls are its own internal state setup.

What ACTUALLY failed is some step further down `InitInstance` (in
`FUN_00463240`'s long success-chain at decompile line 55784 onwards:
`FUN_004c0a20` main-window → `FUN_004bc880` archive-load →
`FUN_004bccc0` resolution check → font loop → `FUN_004b8940` standard
settings).  The 173ms gap is the engine running those steps without
making any sgl_* call we can see, then the unwinder firing
`FUN_00463c60` (the destructor — see decompile line 56015) which
walks the full SGL teardown chain.  We don't know yet WHICH step
fails because the trace can't see non-sgl_* calls.

**The load-bearing finding: `--sgl-trace` corrupts boot.**  171
Frida `Interceptor.attach()` probes against an x86 SGL DLL — each
patching 5–7 bytes of prologue with a JMP trampoline — is too
invasive.  The 9 functions Frida already refused for "short prologue"
prove it's borderline; the 171 it *did* patch are still enough to
break something.  We don't know which probe(s) are the culprit yet.

**Implications:**

- The drop-in's all-zero grab is still a real bug, NOT a wrapper-
  windowed-mode artefact (the previous session implied this but was
  reasoning from the corrupted trace).  Retail-fullscreen-without-
  trace produces 800×600 real pixels, so the SGL DLL CAN render —
  whatever's missing in our drop-in init is a discrete step the
  trace can't help locate while it's enabled in this form.
- The persistent `sgl_*` tracer documented as "the go-to diagnostic"
  in the previous session is, as currently built, a **boot-killer**.
  It's still useful for runtime tracing of an *already-booted*
  engine, but its current "attach 171 probes during boot" wiring
  needs rethinking.
- The previous session's queued candidate #2 ("Fix the 9-fn tracer
  blind spot by hooking thunks in `Patrician3.exe`") is now
  **promoted from quality-of-life fix to load-bearing**:  the EXE-
  side thunks (`FUN_004bb240`-style 6-byte `jmp [slot]` stubs) are
  safe to patch because they're stable jump stubs.  Hooking those
  instead of DLL-side functions should sidestep the corruption.

**Workflow lesson — control runs:** when a diagnostic produces
results that confirm a prior hypothesis "perfectly", run the no-
diagnostic control.  Both yesterday's `--force-windowed` trace AND
today's fullscreen trace pointed at "wrapper rejects windowed mode";
the control proved that was a coincidence and the diagnostic itself
was the noise floor.

**Tests green:** 5/5 (no code changes).

**Stop point** — clean `/clear` point:

- New session log captures the correction.
- Two runs preserved under `runs/sgl-trace-boot/2026-*` (gitignored)
  for the next session to spot-check.
- The previous session's "Next session candidates" #1 is now resolved
  (no longer worth pursuing in its current form); #2 is promoted to
  the top of the next-session list.

**Next session candidates** (re-prioritised after this correction):

1. **EXE-side thunk tracer** (was #2).  Walk `0x4bb1d0`–`0x4bd000`
   for 6-byte `jmp [DAT_006da***]` patterns; attach the trampoline
   to the thunk's `0x4bb***` address, not to the DLL function the
   slot points at.  Bonus: lets us trace by caller-resolution
   (`FUN_004bb570` = sgl_InitHardware) which directly correlates
   with retail's decompile.
2. **Find the 173ms-gap failure** by tracing the InitInstance
   continuation steps (`FUN_004c0a20` / `FUN_004bc880` /
   `FUN_004bccc0` / font loop / `FUN_004b8940`) one at a time
   with `Interceptor.attach` directly on those EXE addresses.
   None of them have short prologues.  This is the path to
   answering "what does retail do per-frame that our drop-in
   doesn't?" since the InitInstance success path leads into the
   actual game loop.
3. **`gl.cfg` parser** (port of `FUN_004bc010`) — unchanged from
   before.  Independent of the trace investigation.

---

## 2026-05-24 — Archive port + persistent sgl_* call tracer

Continued investigating the all-zero grab from the previous task-#6
dig.  Two committable artefacts landed; the root cause of the
all-zero grab is now narrowed but not closed.

**Landed:**

- **`src/arc.{c,h}`** — minimal `archiver.dll` binding (3 exports:
  `arc_CreateContainerEx`, `arc_AppendArchive`, `arc_ReleaseContainer`).
  We'll need this anyway for fonts + sprites later.
- **`src/main.c::sgl_load_archives()`** — port of retail's
  `FUN_004bc880`: `arc_CreateContainerEx("sgl2d", 1)` → loop
  `arc_AppendArchive` against `p2arch0_eng.cpr`, `p2arch1_eng.cpr`,
  … until failure → `sgl_SetArchive(container)`.  Format string
  `"p2arch%d_eng.cpr"` recovered from VA 0x006bef10 (the asm at the
  call site is `mov ecx, [0x6bef24]; push ecx; call 0x4bc880` —
  Ghidra had missed the arg).  `--no-arc` flag opts out.
  Verified: loads 2 archives, `sgl_SetArchive` returns a handle —
  but **the grab is still all-zero**.  Ruled out the "SGL gates
  draws on an archive" hypothesis.

- **`tools/frida/openmare-agent.js` — persistent SGL call tracer**
  (`init({sgl_trace: true, sgl_trace_until_frame: N})`).  After
  `fn_sgl_load_dll` populates the 180-entry slot table, walks the
  table, resolves each `.data` slot's runtime DLL fn pointer, and
  `Interceptor.attach()` onEnter on each.  Each call emits a one-line
  `sgl_call` event streamed into `runs/<dir>/sgl_trace.jsonl`.
  Auto-stops past `until_frame` to keep volume bounded.  CLI:
  `--sgl-trace [--sgl-trace-until-frame N]`.  171/180 probes
  successfully install; 9 fail with Frida's "unable to intercept
  function — short prologue" error (significant blind spot: includes
  `sgl_Begin3D` + `sgl_Finish3D`).

**Findings from the first trace run (and why task #6 is harder than
hoped):**

Trace against retail (boot through ~5s) with `--force-windowed`
captured 138 sgl_* calls.  Crucial: the only calls captured were
boot-init (sgl_InitHardware, internal DLL setup) and CLEANUP
(sgl_CleanUp ×2, sgl_DestroyActiveScreen ×2, sgl_ShotDown, 128×
sgl_FreeOdinMesh, sgl_FreeAllTextures).  No `sgl_GetRectClipper`,
no `sgl_InitScreen`, no per-frame `sgl_FillSolidRect` /
`sgl_SwapBuffer` calls at all — yet the engine ran for 6 seconds
with 525 frame-pump ticks.

Decoded against `FUN_004bc680` (the sgl_init wrapper):

```c
DAT_006dccc4 = FUN_004bad00(*param_1);  // sgl_load
...
iVar1 = FUN_004bb570();                 // sgl_InitHardware
if (iVar1 == 0) {                        // INIT FAILED
    FUN_004bb240();  FUN_004bae80();    // cleanup ← THIS is what we saw
    bVar2 = false;                       // return false to caller
}
```

So **`sgl_InitHardware` failed** in this trace, FUN_004bc680
returned false, and InitInstance took its `Error_initialising_SGL`
branch.  Why didn't we see the MessageBox?  The error handler
`FUN_004649f0` formats + posts the modal, but calls `FUN_00463c60`
first which (per name + position) is most likely an `fwrite_stderr`
or in-process error-log path that may set a flag clearing the modal.
Either way: `PostQuitMessage(1)` is called — but the engine's main
loop kept iterating for 6s with no rendering.  Likely explanation:
MFC + AfxWinMain doesn't honor `WM_QUIT` until the next
`PeekMessage` after our hook injected the WM_QUIT via PostQuit, OR
the harness's MessageBox→IDOK redirect caused a different control
flow than retail's normal exit.

**The load-bearing finding: `sgl_InitHardware` failed under
`--force-windowed`.**  The wrapper's `IDirect3D9::CreateDevice` is
patched to force `d3dpp.Windowed=TRUE`, which fights with the SGL
DLL's request for `DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN` cooperative
level.  So retail-under-force-windowed exercises a *different code
path* than normal retail; the trace isn't representative of the
healthy boot.

**Implications for the drop-in:**

- Our drop-in's `sgl_InitHardware` *succeeds* (the log says
  `sgl_InitHardware() ok`).  Different failure mode than retail-
  under-force-windowed: our drop-in passes `fullscreen=0` to
  `sgl_InitScreen` (DDSCL_NORMAL), the wrapper accepts, allocates
  *something*, but the grabbed surface is all zeros.

- The two failure modes share a root cause hypothesis: **the DDraw
  wrapper at `<game-dir>/ddraw.dll` doesn't gracefully handle
  windowed mode.**  Retail in the GOG install always boots
  fullscreen (gl.cfg defaults), so the windowed path is untested
  territory in this asset bundle.  Either the wrapper allocates a
  back buffer that's never blitted to anything sgl_GrabScreen can
  read, or `DDSCL_NORMAL` returns a degraded surface entirely.

- To unblock visible-pixel validation we need either: (a) fullscreen
  testing (display takeover for ~6 s per run, intrusive), (b) a
  different DDraw provider for our drop-in (MS system32 — but
  retail's previous behavior on this same provider was *also*
  all-zero, so this is a different bug to chase), or (c) a different
  windowed-mode-capable ddraw.dll wrapper sourced from elsewhere.

**Workflow lesson:** persistent tools earn their keep.  The tracer
was built specifically for task #6 but is already documented as the
go-to "what's the engine doing inside the SGL DLL right now"
diagnostic — every future "is the engine even calling this fn"
question routes through it.

**Stop point:**

- Archive port + tracer committed.  Task #6 still open; root cause
  hypothesis (wrapper windowed-mode brokenness) needs validation
  via either fullscreen retail trace (intrusive) or alternate
  wrapper sourcing.

**Next session candidates** (in priority order, deferred):

1. **Trace retail in NORMAL (fullscreen) mode** to get an accurate
   baseline sgl_* call sequence.  Requires user buy-in for ~6-10s
   display takeover.  Will definitively answer "what does retail do
   per-frame that our drop-in doesn't?"  The trace will probably
   show many per-frame calls our --force-windowed run hid because
   sgl_InitHardware failed.

2. **Fix the 9-fn tracer blind spot.**  Frida's Interceptor refuses
   to attach to a few SGL exports (sgl_Begin3D/sgl_Finish3D/etc) due
   to short prologues.  Alternative: hook the *thunks* in
   Patrician3.exe (`jmp [slot]` 6-byte stubs) instead of the DLL
   functions.  Thunks always have at least 6 bytes of safe code.
   Would also let us trace by caller-side address (FUN_004bb4XX
   range), useful for correlating with retail's decompile.

3. **`gl.cfg` parser** (port of `FUN_004bc010`).  Independent of
   the task-#6 dig; gives us proper TextureCacheSize + Renderer-DLL
   name resolution and unblocks any future settings work.  Clean
   isolated commit.

4. **Pivot to Phase 2 extractor work** (CPR archives).  With
   `arc_AppendArchive` bindings now in place, we have a working
   reference implementation to cross-validate any Python extractor
   against.

---

## 2026-05-24 — Task #6 dig: per-frame draws land in nothing (deferred)

Investigated why our `sgl_FillSolidRect` / `sgl_ClearBuffer` calls
produce an all-zero `Grab_0000.bmp`.  Lots of structural learning, no
visible pixels yet; queued for a follow-up session with better tools.

**Landed (correct mirrors of retail's main_loop_body + end_of_frame):**

- **Typed signatures in `src/sgl.h`**: `sgl_SetConstantColor`,
  `sgl_FillSolidRect`, `sgl_Begin3D`, `sgl_Finish3D`, `sgl_ClearBuffer`,
  `sgl_SetZoomFactor`, `sgl_SetRenderSource`, `sgl_SetRenderDest`,
  `sgl_Blt_RC`.  Call shapes recovered from retail's
  `FUN_0043bbd0` (UI rect+text draw loop) and `FUN_004b8a40` /
  `FUN_004b8ff0` (main loop / end_of_frame).
- **Per-frame draw bracket in `main_loop_body`**, matching retail
  `FUN_004b8a40` lines 121–141 verbatim:
  ```c
  sgl_SetActiveClipper(rt);
  sgl_SetZoomFactor(400.0f, 400.0f, 1.0f);
  sgl_ClearBuffer(2, 0, 1.0f);          // mode=2, color=black, depth=1.0
  sgl_Begin3D();
    // — three nested SetConstantColor + FillSolidRect placeholders —
    // magenta border + yellow ring + cyan center
  sgl_Finish3D();
  ```
- **End-of-frame composite bracket**, matching retail `FUN_004b8ff0`:
  ```c
  saved_src = sgl_SetRenderSource(-1);
  saved_dst = sgl_SetRenderDest  (-3);
  sgl_Blt_RC(0);
  sgl_SetRenderSource(saved_src);
  sgl_SetRenderDest  (saved_dst);
  sgl_SwapBuffer(2);
  // optional grab
  sgl_ResetClipper();
  ```
- **Wndproc cleanups for DDraw-windowed-mode safety**: WM_ERASEBKGND
  returns 1 (suppress GDI background-erase), WM_PAINT acks without
  drawing, window class style = 0 (no CS_OWNDC / CS_HREDRAW /
  CS_VREDRAW), `hbrBackground = NULL`.

**Observed: all-zero pixels in the grab.** Tested every permutation
that came to mind:

| variant                                       | grab dimensions  | content     |
|-----------------------------------------------|------------------|-------------|
| `FillSolidRect` only                          | 800×600          | all zero    |
| + `Begin3D` / `Finish3D` bracket              | 800×600          | all zero    |
| + `SetRenderSource/Dest` + `Blt_RC` composite | 800×600          | all zero    |
| Grab before SwapBuffer (back buffer)          | 800×600          | all zero    |
| Grab after  SwapBuffer (front buffer)         | 800×600          | all zero    |
| `ClearBuffer(2, 0xFFFF00FF, 1.0f)` magenta    | 800×600          | all zero    |
| Wndproc neutralised (no BLACK_BRUSH)          | 800×600          | all zero    |
| Spawned as `Patrician3-impostor.exe` from game dir | **1920×1080** | all zero (+ desktop went fullscreen, undesirable) |

**The 1920×1080 finding is load-bearing.** It tells us:

- **Spawning from `/tmp` had us running on `system32/ddraw.dll`**, NOT
  the game-dir wrapper.  Even though we `SetCurrentDirectoryA` into
  the game dir, the SGL DLL's *static* `DDRAW.dll` import is resolved
  per the loading-module rules (`exe.app-dir → system32 → CWD`), so
  the wrapper at `<game-dir>/ddraw.dll` was getting skipped in favour
  of the OS MS-DDraw.  Different code path entirely.
- **Spawning from the game dir** (where retail's `Patrician3.exe`
  lives) makes the wrapper load — and the wrapper grabs the *full
  display*, not the window's client area, suggesting it's either
  in fullscreen-exclusive mode or its grab path captures the primary
  surface regardless of our windowed-flag request.
- Even with the wrapper engaged, our draws don't land in any surface
  the grab reads.  So the issue isn't *just* DDraw provider — there
  is a real SGL initialization step we're missing.

**Candidates for the missing init step** (in retail's `CYourApp::
InitInstance` between `sgl_attach_window`-equivalent and the first
frame):

1. **`FUN_004bc880`** — `arc_CreateContainerEx("sgl2d", 1)` +
   `sgl_SetArchive` — builds the UI sprite archive container.  Without
   this the SGL DLL may consider itself not-fully-initialised.
2. **Font loader loop** — `sgl_LoadMemoryTexture` per font in
   `scripts/fonts.ini` + `sgl_MemoryFont_CreateXxx`.  Drives 16
   `&DAT_006dcd28[N]` font slots.
3. **`FUN_004b8940`** — "Error loading standard settings" path.  TBD
   what it actually does.
4. **`FUN_004bf110`** — "final init" — last call in InitInstance,
   returns 1.  Most ominous-sounding candidate.
5. **`(**(this->vtbl[0xb8]))()`** — CWinApp virtual we don't reach
   because we have no MFC.

**Stop point:** code is in a clean state — debug magenta reverted,
grab back to canonical post-SwapBuffer position, placeholder fills
present so any future "did it work?" check has something to look for.
The renderer port is structurally complete from the engine's POV:
every call retail makes per frame is also made by our drop-in.  What's
missing is *boot-time* state, not per-frame state.

**Workflow lesson — DLL search path for the wrapper**: any future
attempt to validate visual output needs the wrapper loaded, which
needs our exe in the same directory as `<game-dir>/ddraw.dll`.
Either:

- Copy `openmare-debug.exe` into the game dir (and clean up after).
- Or call `SetDllDirectoryA("<game-dir>")` before `sgl_load()` so
  the SGL DLL's `DDRAW.dll` static import resolves to the wrapper
  even from a `/tmp` spawn.

Untried but listed for next time.

**Also fixed in passing:**

- Wndproc no longer GDI-black-fills the client area in WM_PAINT.  No
  visible effect today (no DDraw-via-wrapper content to fight with)
  but removes one foot-gun for when rendering does start landing.

**Next session candidates** (in priority order):

1. **Frida-trace the missing init**.  Spawn retail under the harness,
   `Interceptor.attach` `FUN_004bc880`, the font loader, `FUN_004b8940`,
   `FUN_004bf110`, dump everything they touch.  The
   `installMessageBoxRedirectHook` plumbing we just landed will catch
   any modal that fires during this.
2. **`gl.cfg` parser** (`FUN_004bc010`) — wasn't a blocker before but
   would let us read `TextureCacheSize = 48000000` properly + populate
   the third InitScreen arg from the cfg, ruling out "missing texture
   cache" as a co-contributor.
3. **`SetDllDirectoryA` for wrapper resolution** — see the workflow
   lesson above.  Cheap, would let visual debugging happen without
   moving the exe into the game dir (and triggering fullscreen).
4. **Harness orphan-cleanup** — `tools/frida_capture.py` doesn't kill
   the child when the driver exits cleanly.  Left a stray
   `Patrician3.exe` running ~10 min after a `--max-frames 60` test.
   Add `device.kill(pid)` in the driver's finally block.

---

## 2026-05-24 — SGL renderer alive end-to-end + MessageBox→stderr hook

Third SGL session.  Renderer is fully initialised through to a
back-buffer present, validated via the built-in `sgl_GrabScreen` BMP
dump.  Also a debugging-workflow primitive: a 5-byte trampoline hook
on `user32!MessageBoxA/W` so modals can't ever silently block the
process again.

**Landed:**

- **Typed SGL signatures in `src/sgl.h`** — `sgl_InitHardware`,
  `sgl_InitScreen`, `sgl_GetRectClipper`, `sgl_SetScreenDimensions`,
  `sgl_SetActiveClipper`, `sgl_ResetClipper`, `sgl_SwapBuffer`,
  `sgl_GrabScreen`, `sgl_ShotDown`.  The other 170 stay untyped
  `sgl_fn`; we add typedefs as each call site appears.  All __cdecl
  (the SGL DLL exports are undecorated — no `@N` suffix — which is
  the cdecl marker.  The original `sgl_fn = void(WINAPI*)(void)`
  typedef was wrong; changed to plain `void(*)(void)`.

- **`src/main.c` boot order rewritten to mirror retail's InitInstance:**
  ```
  1. sgl_load(DEFAULT_SGL_DLL)             // FUN_004bad00
  2. sgl_InitHardware()                    // FUN_004bb570 / FUN_004bc680
  3. RegisterClass + CreateWindowEx + ShowWindow
  4. sgl_GetRectClipper()                  // FUN_004bb520
  5. sgl_InitScreen(hwnd, 0, 0, &wh)       // FUN_004bb590 inside FUN_004bccc0
  6. sgl_SetScreenDimensions(0, 0, w, h, 1.0f, 1000.0f)  // FUN_004bb9d0
  ```
  Steps 4–6 live in `sgl_attach_window()`; step 2 in
  `sgl_boot_hardware()`.  `sgl_shutdown()` calls `sgl_ShotDown()` +
  `sgl_unload()`.  Fail-soft at each step — a window-only skeleton
  still boots if any SGL call fails.

- **Per-frame SGL bracket in `main_loop_body`** — `sgl_SetActiveClipper`
  before the message pump, `sgl_SwapBuffer(2)` + `sgl_ResetClipper`
  after the frame limiter.  Optional one-shot `sgl_GrabScreen(2, 0)`
  at frame N (controlled by `--grab-frame N`, default 30).  Matches
  the structure of retail's `end_of_frame` (`FUN_004b8ff0`), minus the
  scene-vtable render block we don't have yet.

- **`--fullscreen` flag** — passes `fullscreen=1` to `sgl_InitScreen`
  (default `0` for drop-in windowed semantics).  Useful for
  deliberately exercising the fullscreen error path.

- **`src/dev_hooks.{c,h}` + `--show-msgbox` opt-out** — install-time
  5-byte `jmp rel32` patch on `user32!MessageBoxA` and `MessageBoxW`.
  Hook formats the caption / body / type to stderr inside a loud
  `[!!! REDIRECTED MESSAGEBOX !!!]` banner (also via
  `OutputDebugStringA` for DbgView) and returns `IDOK` immediately,
  so the process never blocks on a modal.  Works because Win10+
  user32 exports start with the canonical 5-byte hot-patch pad
  (`8B FF 55 8B EC`).  Restored on shutdown.  Default ON; pass
  `--show-msgbox` to disable.

**Validated end-to-end** (`tools/run-openmare.sh` + visible window):

```
[dev_hooks] hooked MessageBoxA @ 745d6e60
[dev_hooks] hooked MessageBoxW @ 745d7380
[openmare] cwd → "C:\GOG Games\Patrician 3"
[openmare] OpenMare starting (hide_window=0, max_frames=100)
[sgl] loaded "ddraw_dll.dll" (180 symbols)
[openmare] sgl_InitHardware() ok
[openmare] sgl_attach_window ok — rt=0326a0b0, 800x600
[openmare] sgl_GrabScreen(2, 0) at frame 30 → grabs/ rc=0
[openmare] OpenMare exiting after 100 frames (2504 ms wall)
```

`grabs/Grab_0000.bmp` is a valid 800×600×24-bit BMP (1440054 bytes,
correct headers).  All pixels black (0,0,0) — expected: we never
draw anything between `SetActiveClipper` and `SwapBuffer`.  The
renderer pipeline is alive from end to end; "draw a known color to
prove the present path conclusively" is queued (task #6).

**Hook validation** (deliberately re-trigger the failure path with
`--fullscreen`):

```
[openmare] sgl_InitHardware() ok

================================================================================
[!!! REDIRECTED MESSAGEBOX !!!] MessageBoxA — auto-returning IDOK
  caption: SGL
  body:    SetDisplayMode failed
  type:    0x10
================================================================================

[openmare] sgl_InitScreen(hwnd=055701cc, fullscreen=1, flags=0, 800x600) returned 0
[openmare] OpenMare exiting after 50 frames (1021 ms wall)
[launcher] child exited (rc=0)
```

The exact "SGL → SetDisplayMode failed" textbox that burned ~30 min
mid-session (debugging via "user, what does it say on screen?") now
lands directly in agent-mode output.  Clean exit instead of hung
modal.

**Two foot-guns identified and documented (worth a re-read next
session):**

1. **X-macro index ≠ slot offset.**  The 180 entries in
   `SGL_FUNCTIONS(X)` are listed in *resolution iteration order* (the
   order the resolver walks the name table at VA 0x006bbc28), NOT in
   .data slot order.  Adjacent X-macro entries are NOT adjacent in
   .data — e.g. `sgl_InitHardware` (slot 0x006da9a0) and
   `sgl_InitHardware_vid` (slot 0x006da9a4) are 95 / 94 in the table
   but separated in the X-macro by `sgl_GrabScreen`, `sgl_SaveTexture`
   etc.  First port attempt got bitten by `_DAT_006da99c → "X-macro
   entry before sgl_InitHardware" → sgl_InitHardware_vid`, but
   `_DAT_006da99c` is actually `sgl_InitScreen`.  Always cross-check
   slot→name with `tools/analyze/dump_sgl_table.py`.

2. **Retail's hard-coded default is fullscreen.**
   `DAT_006dcb90 = 1` baked into InitInstance (right before
   `sgl_InitHardware`) means *fullscreen*.  `gl.cfg` in the GOG
   install has only `TextureCacheSize = 48000000` — no `[Renderer]`
   section — so retail boots fullscreen by default.  When we naively
   passed `windowed=1` (under the assumption that "windowed" was
   semantically the right name for that 1-bit), the SGL DLL tried
   `SetDisplayMode` against our windowed HWND and threw the
   `SetDisplayMode failed` modal.  Drop-in passes `0` here.

**Stop point:**

- SGL renderer brings up cleanly; first frame round-trips through
  `sgl_GrabScreen` to a valid BMP.
- MessageBox→stderr hook is in place.  Future modal failures are
  no longer agent-hostile.

**Next session candidates** (in priority order):

1. **Draw something** (task #6) — `sgl_FillSolidRect` with magenta
   before `sgl_SwapBuffer` so the BMP shows a known non-black color.
   Conclusively proves the present path is reading our output.
2. **Port `FUN_004bc010`** — gl.cfg + game.ini parser, removing the
   `DEFAULT_SGL_DLL` hardcode and giving us a real settings struct
   instead of guessing arg 3 to `sgl_InitScreen`.
3. **Live-validate hidden-window path** (`--hide-window`) — confirm
   `sgl_GrabScreen` still produces valid pixels when the HWND is
   never visible.  The harness flow depends on this.
4. **Hook `sgl_EnableMessageBoxes(0)`** — the SGL DLL exports this
   (slot 75 in `ddraw_Dll.dll`).  Complementary to the user32 hook:
   suppresses popups at the source rather than catching them at
   `MessageBoxA`.  Probably not necessary now that we have the
   `MessageBoxA` hook, but worth a one-line experiment.

---

## 2026-05-24 — Defensive dev-loop: job-object launcher + single-instance mutex

Cleanup pass on the dev-loop foot-guns from the SGL session.  Two new
primitives, both layered so either one alone is enough to keep things
sane; together they make orphaned .exes structurally impossible.

**Landed:**

- **`tools/launcher/openmare-launcher.c`** + Makefile — a tiny
  ~250-line Win32 console exe that wraps the child in a Job Object
  with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` (+
  `DIE_ON_UNHANDLED_EXCEPTION`).  When the launcher's handle to the
  job closes — for **any** reason, including `TerminateProcess` via
  WSL SIGKILL — the kernel atomically kills every process in the job.
  Descendants inherit the job (Win8+), nothing breaks away.  Built
  separately from `src/` because it's a dev tool, not part of the
  distributable; emits `build/openmare-launcher.exe`.

  Flags: `--timeout-ms N`, `--grace-ms N`, `--no-stdin-watch`,
  `--quiet`.  Anything after `--` is the child argv.  On timeout
  expiry: `PostMessage(WM_CLOSE)` to every top-level window owned by
  the child PID → wait `grace-ms` for the wndproc to do the clean
  exit dance → `TerminateJobObject` as the hard fallback.  Stdin EOF
  also triggers the graceful path, with a 500 ms startup grace
  window so `bash -c` invocations (where stdin is closed from the
  start) don't immediately self-terminate.

- **Single-instance mutex in the port itself** (`src/main.c`) —
  session-scoped named mutex `OpenMare-SingleInstance`.  Held for the
  whole process lifetime, refused with a loud, actionable error if
  another instance is already running:

  ```
  [openmare] FATAL: another OpenMare instance is already running.
  [openmare]   mutex "OpenMare-SingleInstance" is held — usually a stray .exe ...
  [openmare]   find it:   tasklist.exe /v | grep -i openmare
  [openmare]   kill it:   taskkill.exe /F /IM openmare-debug.exe
  [openmare]   override:  pass --allow-multi ...
  ```

  Lives in the port (not the launcher) so it works no matter how the
  .exe is invoked.  `--allow-multi` is the escape hatch for the rare
  case of running two on purpose.  Process death releases the mutex
  via kernel handle cleanup, so a SIGKILL'd .exe automatically frees
  its lock — the mutex isn't a recovery hazard, it's a tripwire.

- **`tools/run-openmare.sh`** — canonical dev-loop wrapper.  Builds
  `src/` + `tools/launcher/`, copies `openmare-debug.exe` to
  `/tmp/openmare-<pid>.exe` (the PE-image cache dodge from last
  session), execs `openmare-launcher.exe --timeout-ms 8000` around
  it.  Defaults to `--hide-window --frames 200`; child argv is
  pass-through.  Env knobs `OPENMARE_TIMEOUT_MS`, `OPENMARE_FRAMES`.

**Smoke-tested behavior** (`nix develop`):

1. Normal run via wrapper: voluntary exit, full stderr flush,
   launcher reports `child exited (rc=0)`.  ✓
2. Timeout expiry (`--timeout-ms 1500`): launcher posts WM_CLOSE at
   t=1.5s, child exits gracefully within the grace window, launcher
   exits 124.  Stderr is complete.  ✓
3. Concurrent launch: second instance hits the mutex, prints the
   loud FATAL block, exits 2.  First instance unaffected.  ✓
4. **SIGKILL via WSL `timeout --signal=KILL`**: the launcher's
   Windows-side process takes ~2 s to actually die (WSLInterop
   doesn't propagate SIGKILL synchronously), but the *child* dies
   instantly via `KILL_ON_JOB_CLOSE`.  Tasklist shows the launcher
   alone for ~3 s, then nothing.  No openmare-debug.exe orphan.  ✓
5. After SIGKILL, the mutex (held by the now-dead child, not the
   launcher) is already free — the next run starts immediately.

**Why both layers:**

- The launcher protects against **catastrophic launcher death**
  (SIGKILL, taskkill, crash) — the child cannot outlive it.
- The mutex protects against **plain-bash invocations** that bypass
  the launcher entirely.  If you ran `./build/openmare-debug.exe`
  directly and SIGKILL'd it, the orphan would still be caught by
  the next run trying to acquire the mutex.

The two together mean: there is no path by which a stray .exe
silently shadows a fresh build any more.  Either it can't survive
(launcher), or it's detected (mutex), or both.

**Stop point:**

- Defensive primitives in place.  Iterate-build-run is robust.
- Wrapper is the new canonical recipe — supersedes the by-hand
  `cp+exec+rm` pattern in the previous PROGRESS entry.

**Next session** (deferred from the prior list):

1. **`gl.cfg` + `game.ini` parser** — port of `FUN_004bc010`.
2. **`sgl_InitHardware` call** — first frame of real pixels.
3. **Match the window class + title to retail** via Frida hook.

---

## 2026-05-24 — SGL loader + auto-CD + WSL dev-loop fixes

Second port slice. The renderer DLL now loads end-to-end, all 180 sgl_*
symbols resolved, and the dev loop is solid after two day-killing
WSL/Windows quirks got pinned down.

**Landed:**

- **`tools/analyze/gen_sgl_table_h.py`** — codegen tool that reads the
  180-entry name table at VA `0x006bbc28` in `Patrician3.exe` and emits
  `src/sgl_table.h` as an X-macro `SGL_FUNCTIONS(X)`. Reuses the
  PE-section walker from the sibling `dump_sgl_table.py`. Header is
  checked in so the C build is Python-independent; re-run when
  targeting a different binary version.
- **`src/sgl_table.h`** — the X-macro list of all 180 `sgl_*` symbols
  in load order.
- **`src/sgl.{c,h}`** — loader. `sgl_load(dll_path)` does one
  `LoadLibraryA` + 180 `GetProcAddress` via the X-macro; failures get
  logged per-symbol. `sgl_unload()` is idempotent. Each symbol is
  declared as an untyped `sgl_fn` (= `void (WINAPI *)(void)`); call
  sites cast to the proper signature when we discover them.
- **`src/main.c`** updates:
  - **Auto-CD to game dir**. Reads `OPENMARE_GAME_DIR` from env, runs
    `SetCurrentDirectoryA`. Has client-side `/mnt/X/... → X:\...`
    translation as a fallback for runs that bypass `nix develop`.
    Override via `--no-cd`.
  - **`--frames N`** — voluntary-exit gate. Smoke tests pass `--frames
    100` (or 200) to get clean process termination so stderr flushes.
  - Cleaner WinMain flow + `--help` updated.
- **`flake.nix`** — adds `OPENMARE_GAME_DIR/p` to `WSLENV` so WSL
  auto-translates `/mnt/c/GOG Games/Patrician 3` → `C:\GOG Games\
  Patrician 3` when the .exe is launched. No client-side translation
  needed in the normal `nix develop` path.
- **`src/Makefile`** — single-TU build per output (one `gcc` invocation
  per `.exe`, all `.c` compiled together, no intermediate `.o`/`.d`).
  Plus an explicit `rm -f $@` before each link.

**Smoke run** (`nix develop`, fresh `/tmp` path, `--frames 200`):

```
[openmare] cwd → "C:\GOG Games\Patrician 3"
[openmare] OpenMare starting (hide_window=1, max_frames=200)
[sgl] loaded "ddraw_dll.dll" (180 symbols)
[openmare] OpenMare exiting after 200 frames (4041 ms wall)
```

200 frames in 4041 ms ≈ 49.5 FPS, dead on the engine's `0x14` ms / 50
FPS gate. The frame limiter port is doing the right thing.

**Two WSL/Windows dev-loop gotchas pinned down** (the hard half of
this session) — both documented because we'll forget them:

1. **`timeout`-killed Windows .exes orphan + lose buffered stderr.**
   Symptom A: only the first ~3 log lines surface when the .exe is
   killed with `timeout 3`, even with explicit `fflush(stderr)` after
   every `fprintf`. Symptom B: subsequent rebuilds of the same path
   appear to run "yesterday's code" — overwrite `build/openmare-debug
   .exe` with a totally different binary (different size, different
   md5), run it via `./build/openmare-debug.exe`, see the ORIGINAL
   binary's output. Confirmed root cause: SIGKILL from `timeout`
   kills the WSL bash launcher but leaves the Windows .exe alive as
   an orphan; `tasklist.exe` showed leftover `test-openmare.exe` and
   friends sticking around between runs. The orphans hold path/image
   state in a way that masks the new on-disk content from fresh
   CreateProcess calls. Fix: voluntary exit. Every smoke test passes
   `--frames N` so the process terminates on its own; reserve
   unbounded runs for interactive sessions you'll close manually.
   Wasted ~45 minutes on this one chasing a wrong "Windows caches PE
   image by path" theory before the user noticed the stray PIDs.
2. **Bash sub-process CWD doesn't persist across the tool's bash
   invocations** (the cosmetic version of the same problem). Each
   `cd /mnt/c/... && exe` is a fresh sub-shell; the cwd resets to
   `/opt/src/OpenMare` for the next call. Fix landed via auto-CD
   in `WinMain` — `OPENMARE_GAME_DIR` is read from env regardless of
   where the launcher is, so dev no longer needs to remember to cd.

**Dev-loop recipe** (the working pattern):

```
nix develop --command bash -c '
  make -C src &&
  cp build/openmare-debug.exe /tmp/openmare-$$.exe &&
  /tmp/openmare-$$.exe --hide-window --frames 200 ;
  rm -f /tmp/openmare-*.exe
'
```

The `$$` (bash PID) makes the path unique per run, dodging the WSL
binary-image cache. `--frames 200` ensures voluntary exit so all log
lines flush.

**Stop point** — clean `/clear` point before the next subsystem:

- SGL loader works end-to-end on retail's `ddraw_dll.dll`.
- Dev loop is debuggable again after the WSL gotchas.
- Skeleton + SGL committed.

**Next session** — first, defensive dev-loop measures (decided at the
end of this session, after the orphan-.exe wreck above):

1. **Always run smoke tests with a timeout** (openrecet pattern —
   `tools/smoke-test.py` there sets a hard ceiling). Belt-and-braces
   on top of `--frames N`: even if the engine path hangs before the
   frame counter starts ticking, the test still terminates.
2. **Reliable scoped kill** — a way to terminate openmare.exe
   *without* SIGKILL-ing the WSL bash and orphaning the Windows
   process. Likely shape: a custom `WM_USER+N` "quit" message posted
   to the engine's HWND by a helper tool. The engine's wndproc
   handles it → `PostQuitMessage(0)` → clean exit, no orphan, full
   stderr flush. Plays nice with `--frames N`: that gates time-
   bounded runs; this gates "shutdown now, on demand". Lets the
   harness drive end-of-run cleanup the same way openrecet does.

Then the actual subsystem work:

3. **`gl.cfg` + `game.ini` parser** — port of `FUN_004bc010`. Pure
   text-config; replaces our hardcoded `"ddraw_dll.dll"` with the
   gl.cfg-driven renderer-DLL name. Small isolated commit.
4. **`sgl_InitHardware` call** — figure out the signature (HWND +
   resolution + ?) and invoke it. Once that returns OK we can do
   `sgl_FillSolidRect` + `sgl_SwapBuffer(2)` per frame and actually
   *see* pixels coming out of our binary. The next big visual unlock.
5. **Match the window class + title to retail** via Frida hook on
   `RegisterClassA` against the live retail process.
6. **Helper script `tools/run-openmare.sh`** that wraps the dev-loop
   recipe (cp to /tmp + --frames + (eventual) scoped-kill helper).

---

## 2026-05-24 — First port slice: skeleton drop-in + frame limiter

First code lands in `src/`. Phase 0–3 (harness) is solid; Phase 4
("skeleton drop-in") starts here with the minimum useful slice: a
PE that boots, opens a window, runs the engine's 50 FPS message-pump
loop verbatim, exits cleanly on `WM_QUIT`.

**Landed:**

- **`src/Makefile`** — mingw-w64 i686 cross-compile, same shape as
  openrecet's. Two outputs from one `.o` set: `build/openmare.exe`
  (GUI subsystem, `-mwindows`) for the distributable; and
  `build/openmare-debug.exe` (console subsystem) for interactive dev
  runs where `fprintf(stderr, ...)` actually surfaces. Libs:
  `winmm gdi32 user32 kernel32 advapi32 shell32 ole32`. No MFC, no
  DDraw — both arrive runtime-resolved via `LoadLibraryA` later.
- **`src/main.c`** — 220 lines:
  - `WinMain` → `timeBeginPeriod(1)` → register class → create window
    → optional `ShowWindow` → loop → `timeEndPeriod`.
  - `frame_limiter()` — verbatim port of `FUN_004bd180`. Same `0x14`
    ms gate, same `Sleep(N)` catch-up + `Sleep(1)` fast-path. Globals
    `g_frame_counter/last_elapsed_ms/frame_delta_ms/total_ms/base_time_ms`
    map 1:1 to `DAT_006dccec/f0/f4/f8/fc`.
  - `main_loop_body()` — `PeekMessageA` drain → `DispatchMessageA` →
    `frame_limiter`. Mirrors the message-pump section of `FUN_004b8a40`
    minus the scene-vtable render fan-out, which fills in once SGL
    loads.
  - `wndproc` — `WM_CLOSE`/`WM_DESTROY`/`WM_PAINT` (black fill) +
    `DefWindowProcA` for everything else.
  - `create_main_window` — `AdjustWindowRect` for 800×600 client area,
    centered via `GetSystemMetrics(SM_CX/CYSCREEN)`. Window style is
    retail's `0xc00000` = `WS_CAPTION | WS_SYSMENU` (fixed-size, no
    resize/maximise).
  - `parse_cmdline` — `--help` (MessageBox), `--hide-window` (skip
    `ShowWindow`).
  - `log_line` — `fprintf(stderr, ...)` + `OutputDebugStringA`; the
    GUI build is silent on stderr, the debug build logs to console
    or any redirected file.

**Deliberate deviations from retail** (per `PLAN.md` §3 + the
drop-in-defaults memory):

1. **No MFC.** Retail uses `CWinApp::Run` + `AfxWinMain`; we use a
   plain Win32 `WinMain` + `PeekMessageA` loop. Behaviourally
   identical for everything downstream (the engine never touches MFC
   surface outside bootstrap + dialog boxes), and the C11 language
   choice from `PLAN.md` would force ugly manual vtable construction
   to interop with MFC's C++ classes. If we hit a load-bearing MFC
   dialog later, we'll link `mfc42.dll` then.
2. **Window class name is `OpenMareMain`.** Retail's class name is
   MFC-generated at runtime (`Afx:0xHHHHHHHH:...`) — we'll capture the
   exact string with a Frida `RegisterClassA` hook later and align.
   Not load-bearing for any code that just looks up "the engine's
   window" by HWND.

**Build + smoke-test (in `nix develop`):**

```
$ make -C src
$ file build/openmare.exe
PE32 executable for MS Windows 4.00 (GUI), Intel i386, 17 sections
$ file build/openmare-debug.exe
PE32 executable for MS Windows 4.00 (console), Intel i386, 17 sections
$ timeout 3 ./build/openmare-debug.exe
[openmare] OpenMare skeleton starting (hide_window=0)
exit=124   # SIGTERM at 3 s = 3 seconds of clean loop uptime
```

User-confirmed visually: the window opens and is interactable (close
via the X works → `WM_CLOSE` → `DestroyWindow` → `WM_QUIT` → clean
exit).

**Why this slice and not bigger:** wanted the simplest thing that
proves the build pipeline + frame-limiter port is real, before piling
on SGL loading (180 `GetProcAddress` calls), `gl.cfg` parser, and the
window-class-name matching dance. Each of those gets its own slice
and its own commit.

**Tests green:** 5/5 in 60 ms (CPR suite unchanged; the new C code has
no unit-test coverage yet — it's exercised end-to-end via the smoke
run above).

**Stop point** — clean `/clear` point before the next subsystem:

- First binary builds, boots, opens a window, runs the engine's
  frame limiter loop, exits cleanly.
- PROGRESS entry + Makefile + main.c committed.

**Next session** picks one of (in order of likely payoff):

1. **SGL loader** — `src/sgl.{c,h}` with a 180-entry table generated
   from `tools/analyze/dump_sgl_table.py`. `LoadLibraryA("ddraw_dll.dll")`
   + 180 `GetProcAddress`. Once loaded, `sgl_InitHardware` →
   `sgl_SwapBuffer(2)` per frame and we get pixels on the screen
   *via the retail renderer DLL*. Big unblock for visual parity.
2. **`gl.cfg` + `game.ini` parser** — port of `FUN_004bc010`.
   Plain text key/value, encoding must round-trip with retail.
3. **Match window class + title to retail.** Add a one-shot Frida
   hook on `RegisterClassA` against retail to capture the exact
   strings, then update `src/main.c`.
4. **Hook `WM_QUIT` from a `WM_KEYDOWN`/escape path** so the
   process can exit without the X button (needed for harness runs).

---

## 2026-05-23 — Project bootstrap

**Decisions made:**

- Project name **OpenMare** — Latin *mare* (sea), fitting for a Hanseatic
  trade game.
- Goal: drop-in replacement for the retail `Patrician3.exe`. Same shape as
  the sibling `openrecet` project but adapted for an engine that uses
  DirectDraw 7, Miles Sound System, and MFC 4.2 instead of DX8 +
  DirectMusic. See `PLAN.md` §3.
- C11 + mingw-w64 i686. No byte-equivalence target — MSVC 6 quirks are
  too costly to chase. See `PLAN.md` §1, §3.
- Behavioral fidelity over pixel-perfection; reproduce known engine
  quirks rather than fix them. See `PLAN.md` §2.
- **Subagents forbidden by default** for RE work. Even "mechanical"
  tasks end up rabbit-holing in practice — the orchestrator does the
  understanding. See `PLAN.md` §7 and `AGENT-WORKFLOW.md`.
- Harness-first: hidden window + turbo + silent audio from day 1. The
  harness is the foundation, not a verification afterthought. See
  `harness-roadmap.md`.

**Binary characterised:**

- `Patrician3.exe` (GOG) is **a clean 32-bit MSVC 6 PE**. No DRM
  wrapper (Rich header intact, no Steamless/UPX/Themida signature,
  the P3Modding modloader confirms this by simply appending a `.mod`
  section). Machine `0x014C`, ImageBase `0x00400000`,
  SizeOfImage `~3.0 MB`, 4 sections, entry RVA `0x00269000`, build
  timestamp `0x3F544D3C` (2003-09-03 — original release date).
- Companion: `Mapeditor.exe` (~600 KB) is the level editor — same engine,
  smaller surface. Potentially useful as a side-channel testbed (lower
  startup cost, narrower asset graph).
- No unpack step required. We point Ghidra straight at the GOG file.

**Reference repos cloned to `/opt/src/ref/`:**

- `p3modding.github.io` — community wiki: file formats, scheduled-task
  bytecode docs, town simulation math, sea battle math, known bugs,
  patches. Browse as plain markdown.
- `p3-lib` — Rust monorepo: modloader, `cprcli` (CPR archive parser),
  per-bug fix mods, and `p3-api/` which carries documented VAs +
  struct field offsets we can cross-reference (e.g.
  `GAME_WORLD_ADDRESS = 0x006DE4A0`, `TICKS_PER_YEAR = 93440`,
  `TICKS_PER_DAY = 256`).

**Bootstrap landed:**

- `flake.nix` — mingw32 cross-compiler, Ghidra, Frida 17.5.1, Python
  tooling (pillow / numpy / scikit-image / opencv4 / pytest / construct
  / rich / frida-python). Same shape as openrecet's flake; Steamless
  dropped (no DRM here), `$OPENMARE_GAME_DIR` defaults to
  `/mnt/c/GOG Games/Patrician 3`.
- `.gitignore`, `LICENSE` (MIT), `.editorconfig`, `README.md`.
- Skeleton dirs: `src/`, `tests/`, `tools/{frida,ghidra-scripts,analyze,extract}/`,
  `docs/findings/`, `vendor/`, `ghidra/`, `runs/`, `build/`.
- Docs: `docs/PLAN.md`, `docs/AGENT-WORKFLOW.md`, `docs/harness-roadmap.md`,
  `docs/PROGRESS.md`, `docs/findings/engine-quirks.md` (seeded empty).
- `tools/setup.sh` — symlink GOG install into `vendor/original/`,
  SHA256 + size of every key binary. Verified end-to-end (256 MB CPR
  archive + 16 binaries hashed).
- `tools/ghidra-headless.sh` + `tools/ghidra-scripts/ExportDecompiledC.java`
  — adapted from openrecet (Java post-script is binary-agnostic).
  Currently mid-run on first import; outputs land in
  `docs/decompiled/{all.c,by-address/,by-name/,functions.csv}` (all
  gitignored).
- `tools/frida/openmare-agent.js` — Phase A agent: `ShowWindow → SW_HIDE`
  hook on first call, message-pump tick counter as a frame proxy until
  DDraw hook lands, declarative `init({hide_window,turbo,silent_audio,
  force_input,force_resolution})` RPC surface, diagnostic
  `readMemory`/`readU32`/`writeU32` RPCs. Turbo / silent-audio / input-
  injection are wired as no-op stubs that log a warning — they get real
  hooks once Ghidra resolves engine clock + Miles AIL_* + input-poll
  addresses.
- `tools/frida_capture.py` — driver. Same shape as openrecet's: spawn
  via remote frida-server (auto-start helper with UAC prompt if not
  running), JSON event protocol, BMP frame writer matching openrecet's
  on-disk layout (so the same scenario-test diff path can eat both
  projects' outputs).
- `tools/smoke-test.py` — minimal end-to-end harness check: spawn
  Patrician3.exe under Frida, verify `[ready]` + `ShowWindow hook
  installed` + `[sw_hide]` events emit, tear down. First test the user
  should run after starting frida-server.
- `tools/contact-sheet.py` — copied from openrecet (engine-agnostic).

**String-probe findings on retail (pre-Ghidra):**

- Confirmed Miles Sound System surface: `AIL_startup`, `AIL_shutdown`,
  `AIL_set_digital_master_volume@8` (the silent-audio hook target),
  `AIL_start_sample` / `_stream` / `_pause_stream`, `AIL_set_preference`,
  `AIL_open_stream`, etc. — all stdcall (`@N` size suffix).
- Found `sgl_*` symbols (`sgl_AddDirectionalLight` and others) — a
  custom scene-graph library layered over DDraw, probably "Simple
  Graphics Library" or an Ascaron in-house name. Worth a dedicated
  finding once Ghidra's done.
- `CDirectTextureBtn` confirms MFC-derived UI classes.

**Next-milestone candidates** (pick one to land next, after Ghidra
finishes):

1. **First Ghidra read-through**: locate `WinMain`, the main message
   loop, and the engine's wall-clock reader. Land
   `docs/findings/winmain-and-bootstrap.md` mirroring openrecet's
   findings shape. With those addresses in hand the turbo + silent-audio
   stubs in the agent become live hooks (1–2 lines per address).
2. **Map the Miles surface** — every `AIL_*` call site, especially the
   master-volume / sample-volume / stream-volume calls. That's the
   silent-audio v1 target.
3. **CPR archive extractor** — `tools/extract/cpr.py`. Format is fully
   documented in `/opt/src/ref/p3modding.github.io/src/file-formats/cpr.md`
   and there's a reference parser in `/opt/src/ref/p3-lib/cprcli/`. Easy
   Phase 2 win that unblocks asset-level work.
4. **DDraw primary surface lock hook** — to grab frames out of retail
   for golden BMPs. Plays well with the message-pump tick counter
   already in the agent.

**Stop point.** Bootstrap is complete; harness has hidden-window +
ShowWindow + tick-counter hooks ready, all subsequent hooks lined up
for Ghidra-driven address resolution. Next interactive step: review +
commit the bootstrap (working tree is staged, no commit made — waiting
for sign-off).

---

## 2026-05-23 — Ghidra import + CPR extractor

**Ghidra full auto-analysis** of `Patrician3.exe` completed. Output landed
in `docs/decompiled/` (gitignored):

- **9 218 functions** decompiled (Patrician 3 is ~2× the Recettear
  codebase, per openrecet's ~5 000-function unpacked binary).
- `all.c` = 10.5 MB flat dump of every function with header banners.
- `by-address/<addr>.c` = 9 217 files, one per entry-point.
- `by-name/<name>.c` for named (non-`FUN_`) symbols.
- `functions.csv` index — `name, entry, size, is_thunk, calling_conv`.

**CPR extractor — `tools/extract/cpr.py`** landed and validated:

- Walks the 248 MB `p2arch0_eng.cpr` in **100 ms** via mmap (only index
  pages are touched; payload bytes only on `extract`).
- Bit-exact extraction confirmed against raw CPR bytes
  (sha256 round-trip on `p2arch1_eng.cpr`).
- 5 subcommands: `list` (csv), `stats` (chunk + extension histogram),
  `verify` (bounds + overlap checks), `extract` (zip-slip safe), and
  `hex-head` (annotated debug dump). The hex-head subcommand revealed
  the file magic is the ASCII string `ASCARON_ARCHIVE ` followed by
  a NUL-padded version string (`V0.9` in our archive).
- `tests/test_cpr_extract.py` — 5 tests, all green in 90 ms. Tests
  skip cleanly if `vendor/original/` isn't populated, so the repo is
  CI-friendly without the user's assets.

**Findings landed:**

- `docs/findings/cpr-archives.md` — full format spec with the
  6 485-file extension histogram, top-level path prefix counts, and
  three open questions (what `tag` means, what `used_bytes` is for,
  what `.aim` is). Path separators in CPRs are backslashes.
- `docs/findings/engine-quirks.md` — first quirk entry: CPR index
  pages are 4 KB-aligned (single I/O per chunk).

**Notable extension counts** that point to future work:
- `.aim` = 3 409 entries (108 MB) — almost certainly the consumer of
  `AIM.dll`. Could be the same bytecode language p3modding's
  scheduled-tasks docs describe.
- `.let` = 934 — story letters (p3modding has the format docs for these).
- `.nodes` = 48 — navigation node data, format documented at
  `/opt/src/ref/p3modding.github.io/src/file-formats/navigation-matrix.md`
  et al.
- `.locked` = 28 — naming hints at copy-protection; was an interesting
  find but irrelevant for the GOG release (DRM-free).

**Next milestones** (in order of likely payoff):

1. **First Ghidra read-through** — `WinMain` + main loop dispatcher +
   wall-clock reader. Once those VAs land in `tools/frida/openmare-agent.js`'s
   `ADDR` table, the turbo + hide-window pause-flag stubs become live
   hooks. Probably start by grepping `docs/decompiled/all.c` for
   `WinMain`, `LoadLibraryA` (DDraw / DInput / Miles load points), and
   `AIL_startup`.
2. **`AIM.dll` scout** — small DLL (128 KB) that 3 409 archive entries
   talk to. Worth a Ghidra import of its own — bigger story value than
   binary size.
3. **`.nodes` extractor** — pure data, no engine RE needed; format
   already documented at p3modding. Quick win.
4. **DDraw frame capture hook** — once we know the engine's
   `IDirectDraw7::Flip` or `Blt`-to-primary call site (likely findable
   from `docs/decompiled/all.c` via `IDirectDraw` string refs).

---

## 2026-05-23 — Bootstrap chain mapped + first live agent hooks

Walked the Ghidra decompile far enough to populate the agent's ADDR
table and turn the turbo + silent-audio stubs into real hooks. Full
diagnostic chain documented in
[`docs/findings/winmain-and-bootstrap.md`](findings/winmain-and-bootstrap.md);
key landings here:

**Entry chain** (CRT → MFC → game) is standard for MFC 4.2:
- `entry` @ `0x0063c947` — CRT init, calls `WinMain`
- `FUN_0064be10` @ `0x0064be10` — trampoline to AfxWinMain
- `FUN_00655732` @ `0x00655732` — MFC `AfxWinMain`; dispatches through
  the CWinApp vtable: slot `0x84/4` (InitInstance), slot `0x68/4` (Run),
  slot `0x54/4` (error path), slots `0x50/4` + `0x58/4` (idle / cleanup)
- `CYourApp::InitInstance` — **TBD** (lives behind the CWinApp vtable;
  next session)
- `FUN_004b70c0` @ `0x004b70c0` — main loop driver: `do/while(==-1)`
- `FUN_004b8a40` @ `0x004b8a40` — main loop body (1023 B): pump
  PeekMessageA → dispatch → call frame_limiter → render
- **`FUN_004bd180`** @ `0x004bd180` — the 50 FPS Sleep gate. Targets
  `0x14` ms per frame; the engine never busy-waits (even the fast path
  does `Sleep(1)`).

**Frame-state globals** identified at `0x006dcce*` (frame counter,
last-elapsed-ms, frame-delta-ms, total-ms-accumulator, base-time-ms).
The frame counter at `0x006dccec` is the scene-agnostic "what frame are
we on" oracle — bumped every frame_limiter call.

**Audio (Miles) init** is `FUN_00441e10`. Calls
`AIL_set_redist_directory("__win32")` → `AIL_startup` →
`AIL_set_preference(15, 0)` → `AIL_waveOutOpen`. **The engine never
calls `AIL_set_digital_master_volume`** (0 hits in full decompile);
audio volume is per-stream / per-sample.

**Agent ADDR table populated.** `tools/frida/openmare-agent.js`:

- `fn_winmain`, `fn_afx_winmain`, `fn_main_loop_driver`,
  `fn_main_loop_body`, `fn_frame_limiter`, `fn_audio_init`
- `var_frame_counter`, `var_last_elapsed_ms`, `var_frame_delta_ms`,
  `var_total_ms`, `var_base_time_ms`, `var_shutdown_flag`,
  `var_windowed_mode`, `var_render_target_ix`

**Three new hooks landed:**

1. **`installFrameCounterHook()`** — onLeave on `FUN_004bd180`, reads
   `var_frame_counter`, publishes as `g_manual_frame_counter`, emits
   `{kind:"frame_tick", frame, delta_ms, t_ms}`. Always on. Gives
   every downstream event a stable frame number.
2. **`installTurboSleepHook()`** — `kernel32!Sleep` replaced with a
   no-op when `init({turbo:true})`. Frame limiter still computes its
   `delta < 20 ms` check, but the Sleep is gone so the loop spins as
   fast as the host can. Tagged as v1 in the code; v2 (virtualised
   `timeGetTime` that bumps 20 ms per frame_limiter entry) is
   deferred. The trade-off is recorded in
   `findings/winmain-and-bootstrap.md` §"Action items".
3. **`installSilentAudioHooks()`** — hooks `mss32!_AIL_set_stream_volume@8`,
   `mss32!_AIL_set_sample_volume@8`, and (defensively) the master
   setter that the engine never calls; clamps every volume LONG to 0
   onEnter. Engine state machine and fade animations still tick;
   only the audible output is muted.

**Workflow convention added.** `docs/AGENT-WORKFLOW.md` now has a
"Suggest `/clear` at natural milestones" section: at every clean
stop-and-report point (a milestone is committed + documented + tested),
suggest the user run `/clear` to reset context. Ghidra reads otherwise
dominate context size (10 MB `all.c` alone), and the next session can
always pick up from cold by reading PROGRESS + the relevant findings doc.

**Tests green:** 5/5 in 90 ms (the CPR suite).

**Stop point** — natural place to `/clear` before the next subsystem:

- Bootstrap chain mapped + documented.
- Agent has 3 live hooks (frame_counter + turbo + silent_audio) wired
  to real engine addresses.
- Still untested live (frida-server.exe on Windows is not running this
  session); first smoke-test invocation needs UAC.

**Next session** picks one of:

1. **First live harness boot** — start frida-server.exe (UAC),
   `nix develop --command python3 tools/smoke-test.py --hide-window`,
   verify `[frame_tick]` events emit and turbo speeds the loop.
2. **`CYourApp::InitInstance`** — locate via the CWinApp vtable; this
   is where DirectDraw create / window registration / config load
   happens.
3. **DDraw frame capture** — find `IDirectDraw7::Flip` or `Blt` call
   site in `all.c`, add the hook so we can actually save golden BMPs.
4. **`.nodes` extractor** — pure-data win using the p3modding spec.

---

## 2026-05-23 — InitInstance + SGL renderer mapped

Walked the bootstrap chain forward from `AfxWinMain` to the engine's
own initialisation code, and surprise-mapped a whole renderer
architecture in the process. Full writeup in
[`docs/findings/sgl-renderer.md`](findings/sgl-renderer.md); key
landings here:

**`CYourApp::InitInstance` resolved** = `FUN_00463240` @ `0x00463240`
(2589 B). Located by grepping the decompile for `DirectDrawCreate`
(0 hits — clue #1), then `ddraw` (2 hits both inside `FUN_004bc010`,
the `gl.cfg` parser), then walking back through its single caller.
The call chain is documented in
[`docs/findings/winmain-and-bootstrap.md`](findings/winmain-and-bootstrap.md)
§"InitInstance call chain":

- `FUN_004bc010` @ `0x004bc010` — parses `gl.cfg` (`FullScreen`,
  `ForceRedraw`, `UseFlip`) and `game.ini` (`SmpRate`, `SmpBits`,
  `SmpChannels`, resolution, `ColDepth`)
- `FUN_004bc680` @ `0x004bc680` — SGL renderer init
- `FUN_004c0a20` @ `0x004c0a20` — main window creation
- `FUN_004bc880` @ `0x004bc880` — `arc_CreateContainerEx("sgl2d", 1)`
- `FUN_004bccc0` @ `0x004bccc0` — first window resize/render-target rebind
- 16-font loader loop reading `scripts/fonts.ini`

**The big architecture surprise:** `Patrician3.exe` does not statically
import `ddraw.dll`. It runtime-resolves a file called `ddraw_dll.dll`
(actual disk file: `ddraw_Dll.dll`, ~370 KB) which is **Ascaron's
custom SGL renderer DLL**, not Microsoft's DDraw. The resolver
(`FUN_004bad00` @ `0x004bad00`) is a generic `LoadLibrary +
GetProcAddress×180` driver, with each `sgl_*` function pointer stored
in a `.data` slot; thousands of 6-byte `jmp [_DAT_<slot>]` thunks in
`.text` dispatch through it. All actual DirectDraw 7 + Direct3D 7
calls (CreateSurface, Flip, Blt, Lock/Unlock, mode switching) live
inside `ddraw_Dll.dll` — a separate Ghidra import is needed to RE
that subsystem.

**SGL function table dumped:** 180 entries at VA `0x006bbc28`
(file offset `0x2bbc28`); format is `{u32 *out_ptr; char name[64];}`
records, 68 B each. Walker landed as
`tools/analyze/dump_sgl_table.py`. Key entries:

- slot `0x006da9ec` = `sgl_Flip` — **unreferenced** (0 hits in the
  decompile). The engine does not page-flip.
- slot `0x006da9e8` = `sgl_SwapBuffer` — the actual present, called
  via thunk `FUN_004bb460` from `FUN_004b8ff0` with arg 2.
- slot `0x006da9ac` = `sgl_GrabScreen` — engine's built-in BMP
  screenshot, called via thunk `FUN_004bb550` with args (2, 0)
  to write into `<game-dir>/grabs/`.

**`FUN_004b8ff0` @ `0x004b8ff0` = end-of-frame** (236 B). Bumps the
frame counter, restores SGL state, calls the present, then runs a
screenshot dump if both trigger bytes (`DAT_006dcbd1` and
`DAT_006dcc13`) are set. This is the perfect frame-boundary hook
target for the harness.

**Free frame-capture path identified.** Hook `FUN_004b8ff0` onEnter,
write `0xff` to both trigger bytes, and the engine itself dumps a
BMP per frame — no need to hook DDraw or build our own BGRA
extractor. To be wired in the next session after the live smoke
test validates the existing hooks.

**Dual frame-counter increment discovered.** `DAT_006dccec` ticks
TWICE per main loop iteration — once in `FUN_004bd180`
(frame_limiter, mid-frame) AND once in `FUN_004b8ff0` (end-of-frame,
post-present). The existing `installFrameCounterHook` reads the
mid-frame value; absolute frame index = `counter / 2`. Documented
in `docs/findings/winmain-and-bootstrap.md` §"Open questions".

**Agent ADDR table extended** with 20+ new entries: `fn_init_instance`,
`fn_end_of_frame`, the InitInstance sub-chain (`fn_sgl_load_dll`,
`fn_sgl_load_config`, `fn_sgl_init`, `fn_create_main_window`,
`fn_load_sgl_assets`, `fn_main_window_resize`), the SGL thunks
(`fn_thunk_swap_buffer`, `fn_thunk_grab_screen`, `fn_thunk_set_clipper`,
`fn_thunk_reset_clipper`, `fn_thunk_finish_3d`, `fn_thunk_init_hw`),
the SGL table base (`sgl_table_base`) and key slots, and the
screenshot trigger bytes (`var_screenshot_trigger_1`,
`var_screenshot_trigger_2`). **No new live hooks landed** — the
existing 3 are still unvalidated against retail, and adding more
blind would compound any breakage.

**Tests green:** 5/5 in 90 ms (CPR suite unchanged).

**Stop point** — natural place to `/clear` before the next subsystem:

- InitInstance + SGL renderer architecture documented.
- Agent has full address table for frame-capture wiring once live
  boot succeeds.
- All bootstrap-chain open questions from the prior session resolved.

**Next session** picks one of:

1. **First live harness boot** (highest leverage; still option 1 from
   last session). Validates 3 existing hooks before we add more.
   Needs: frida-server.exe up on Windows (UAC), `nix develop --command
   python3 tools/smoke-test.py --hide-window`.
2. **Frame-capture v1** — wire `installEndOfFrameHook()` that pokes
   the screenshot trigger bytes; drives BMP output into
   `runs/scenarios/<run>/golden-retail/`. Cheap (~10 LOC) but worth
   doing after #1.
3. **Separate Ghidra import of `ddraw_Dll.dll`** — to see the real
   DDraw surface/mode/Flip calls inside the SGL renderer. Probably
   smaller than Patrician3.exe; a single auto-analysis pass plus a
   findings doc.
4. **`.nodes` extractor** — pure-data win using the p3modding spec
   (carried forward from last session).

---

## 2026-05-24 — First live harness boot: all three Phase A hooks validated

The retail harness booted end-to-end against `Patrician3.exe` for the
first time, with every Phase A hook (frame_counter, turbo, silent_audio)
measurably working. Plus three operational findings that change the
boot path going forward.

**Three hooks confirmed live, with concrete numbers:**

| Hook | Without | With | Verdict |
|------|---------|------|---------|
| `frame_counter` | `delta_ms=20–21` (50 FPS Sleep gate) | n/a | ✓ counter wired to `var_frame_counter` (`0x006dccec`), advances +2 per loop iteration (matches the two-bump invariant from `sgl-renderer.md`) |
| `turbo` (`kernel32!Sleep` no-op) | n/a | `delta_ms=0–2`, ~1800 loop iters/sec | ✓ ~90× speedup vs the 50 FPS limiter |
| `silent_audio` (Miles `AIL_set_*_volume@8` clamps) | menu BGM audible | menu BGM **inaudible** (user-confirmed) | ✓ 3/3 setters hooked, post-Miles-init audio is muted |

ADDR table for `var_frame_counter`, `var_frame_delta_ms`, and
`fn_frame_limiter` all proved correct on the first try; the
runtime base is `0x00400000` (no ASLR — MSVC 6 PEs don't ship
/DYNAMICBASE), so RVA == VA throughout.

**Three operational findings that mattered more than the hook validations:**

1. **`/nointro` command-line flag skips intro Bink playback entirely.**
   `strings Patrician3.exe` revealed `/nointro` and `/lowintro` switches
   and a `binkplay.exe` invocation (`CreateProcessA`/`ShellExecuteA` in
   the imports — Bink intro plays in a **separate process**, which is
   why our in-process `PeekMessage`/`frame_limiter` hooks emitted nothing
   during the first ~12 s of every run). `tools/frida_capture.py` now
   defaults `exe_args=["/nointro"]` and the harness reaches the first
   `frame_tick` at **t=596 ms** (down from ~12 s). Bink files in the game
   dir: `Intro_1.bik`, `Intro_2.bik`, `Intro_3.bik`, `Trailer.bik`.

2. **WSL2 Hyper-V firewall blocks 127.0.0.1:27042 from WSL.** The
   default `OPENMARE_FRIDA_REMOTE=127.0.0.1:27042` doesn't work under
   Win11's per-vSwitch Hyper-V firewall (`DefaultInboundAction: Block`,
   no allow rule for 27042). Mirrors openrecet's documented workaround:
   use `cutestation.soy:27042` (the host's LAN hostname). Every command
   in this session prefixed with `OPENMARE_FRIDA_REMOTE=cutestation.soy:27042`.
   Permanent fix (deferred): export via direnv, or add a Hyper-V allow
   rule for 27042, or switch to mirrored networking.

3. **`ensure_frida_server()` auto-start is broken under WSL2 Hyper-V
   firewall.** Its preflight `_tcp_open` (raw `socket.create_connection`)
   gets blocked by the Hyper-V firewall even when `frida.get_device_manager`
   connects fine — Frida's transport path differs from a plain TCP
   socket. Symptom: auto-start always thinks the server is down, always
   spawns a UAC prompt, always times out the 15 s startup wait. The
   user starts `frida-server.exe` manually as a workaround.
   Action item: replace `_tcp_open` with a real `frida.get_device_manager().add_remote_device(remote).enumerate_processes()` probe.

**`hide_window` doesn't actually hide the window.** The first ShowWindow
call (nCmdShow=5) was rewritten to SW_HIDE per agent log, but the user
reported the engine's main window was still visible during a hidden
run. The latch `g_show_window_handled` ignores all subsequent
ShowWindow calls, and the engine likely re-shows via one of:
`CreateWindowEx(WS_VISIBLE)` (the window starts visible — our hide
hits afterward but a later ShowWindow re-shows), `SetWindowPos(SWP_SHOWWINDOW)`,
`ShowWindowAsync`, or `WM_SHOWWINDOW` dispatched directly. To fix in
the next session — needs a Stalker trace or a `WindowVisible` poll
around the first frame_tick to confirm the actual show path.

**`smoke-test.py` CLI lacks a `--remote` flag.** Worked around with
`$OPENMARE_FRIDA_REMOTE`. Trivial follow-up to add (one argparse line +
pass to `CaptureConfig`).

**Runs landed under `runs/smoke/` (gitignored):**

- `20260524-000421/` — first green smoke (`--hide-window`, 6 s); no
  frame_tick events (intro video monopolised the run).
- `hide-15s/` — re-run at 15 s, still no frame_tick (intro takes
  ~12 s + we re-counted from process start, not main-loop entry).
- `no-hide-8s/` — `--no-hide`, confirmed engine shows intro Bink full
  screen via `binkplay.exe` subprocess.
- `hide-mute-20s/` — first run that hit the engine's main loop;
  validated frame_counter + silent_audio (3/3 hooks installed).
- `full-combo-45s/` — added `--turbo`; counter 1→7979 in 4.4 s of
  main-loop time. User confirmed menu BGM was silent.
- `nointro-15s/` — `/nointro` patch in `frida_capture.py`: first
  frame_tick at 596 ms, 16867 ticks in 15 s. The new baseline.

**Tests green:** 5/5 in 90 ms (CPR suite unchanged).

**Stop point** — clean `/clear` point before the next subsystem:

- All Phase A live hooks validated against retail.
- Boot path now short-circuits the 12 s intro via `/nointro`.
- Two known issues (hide_window passthrough, ensure_frida_server probe)
  documented with reproducible failure modes.

**Next session** picks one of (in order of likely payoff):

1. **Frame-capture v1** — wire `installEndOfFrameHook()` that pokes
   `var_screenshot_trigger_1`/`_2` to `0xff` onEnter of `fn_end_of_frame`.
   The engine itself dumps a BMP per frame to `<gamedir>/grabs/`. Cheap
   (~10 LOC) and high-leverage: gives us golden-retail BMPs without
   hooking DDraw.
2. **Fix `hide_window`** — Stalker trace from `fn_init_instance`
   forward to find every show-path; pick the right intercept (ShowWindow
   on every call, or one of the alternatives). Required before
   long-running scenarios that capture frames silently.
3. **Fix `ensure_frida_server()` probe** — swap `_tcp_open` for a
   `frida.get_device_manager().enumerate_devices()` ping. Restores
   the auto-start path under Hyper-V firewall.
4. **Smoke-test `--remote` flag** — trivial, pairs naturally with #3.

---

## 2026-05-24 — Turbo v2 + force-windowed live

User-reported regression from the first live boot: turbo "validated"
by 1800 iters/sec was useless in practice — UI animations still played
at normal speed and Fraps still showed ~60 FPS, because the engine's
animation logic reads wall-clock and the wrapper present hits DWM
vsync. Plus a separate request: prevent the engine from taking the
display, so the openrecet harness can run in parallel on the same GPU.

Two landings, both user-confirmed live.

**Turbo v2 — virtualised `winmm!timeGetTime`.** Side-by-side with the
existing Sleep no-op (v1):

- `installVirtualClockHook()` in `tools/frida/openmare-agent.js` seeds
  a virtual clock from the real `timeGetTime()` at install, then uses
  `Interceptor.attach` + `retval.replace()` on `winmm!timeGetTime` to
  swap the return value for main-thread callers only (audio
  threads keep wall-clock). Sidesteps the `Interceptor.replace`
  recursion trap (calling `g_real_timeGetTime()` from inside a
  replacement re-enters the replacement → infinite loop).
- The `frame_limiter` interceptor gained an `onEnter`: captures the
  engine's main thread ID on first call, then bumps
  `g_virtual_now_ms += g_turbo_step_ms` per iteration. So each main
  loop tick advances the engine's perceived time by `turbo_step_ms`
  regardless of wall-clock elapsed.
- Total impact: ~10 `timeGetTime` call sites in `Patrician3.exe`
  (grep on the full decompile — zero `GetTickCount`/`QPC`/
  `GetSystemTimeAsFileTime` callers, so this hook is sufficient).
- User-confirmed: "now it runs as a borderless window and it is
  indeed turbo".

**Force-windowed — two-layer fix.** First-pass guess
(`user32!ChangeDisplaySettings*` stubs) wasn't enough on its own —
checked `vendor/original/ddraw.dll`'s import table, it imports
`d3d9.dll!Direct3DCreate9` and only `EnumDisplaySettingsA` from
user32. The retail install's `ddraw.dll` is a **DDraw → D3D9
wrapper**, not Microsoft's DirectDraw. So the mode-change chokepoint
is `IDirect3D9::CreateDevice` with `D3DPRESENT_PARAMETERS.Windowed =
FALSE`, not GDI. New wrapper finding documented at
`docs/findings/engine-quirks.md`.

`installForceWindowedHooks()` lands both layers:

- **L1 (defense)**: `Interceptor.replace` on
  `user32!ChangeDisplaySettings{A,W,ExA,ExW}` returning
  `DISP_CHANGE_SUCCESSFUL`. Belt-and-braces for engines that go
  through GDI; not strictly needed by Patrician 3's current wrapper.
- **L2 (actual fix)**: hook `d3d9!Direct3DCreate9` onLeave, read the
  returned `IDirect3D9*`, walk its vtable to slot `0x40`
  (`CreateDevice`), `Interceptor.attach` it onEnter, and overwrite
  `d3dpp.Windowed` (offset `0x20`) → `TRUE` plus
  `FullScreen_RefreshRateInHz` (offset `0x30`) → `0`. Includes a
  `LoadLibrary{A,W}` fallback that arms the hook if `d3d9.dll` isn't
  loaded at agent-attach time.

**Driver wiring.** `tools/frida_capture.py` gained:

- `CaptureConfig.force_windowed: bool`
- `run_capture(force_windowed=False)` keyword
- `--force-windowed` CLI flag
- `force_windowed` in the `init` RPC payload
- `fwin=…` field in the `[ready]` log line

**Findings doc.** `docs/findings/engine-quirks.md` gained a new entry:
*"`ddraw.dll` in the game install is a D3D9 wrapper"* — flags that
RE of `vendor/original/ddraw.dll` should treat it as a separate
subsystem (DDraw → D3D9 shim, ships its own `dxcfg.ini`, ~1.5 MB,
NOT Microsoft's DDraw). Mode-change goes through D3D9, not GDI nor
real DDraw.

**Action items resolved in
`docs/findings/winmain-and-bootstrap.md`:** the "turbo v2 deferred"
note is gone; v2 is now the default behaviour when `--turbo` is
passed.

**Tests green:** 5/5 in 90 ms (CPR suite unchanged).

**Stop point** — clean `/clear` point before the next subsystem:

- Turbo is now actually useful (sim fast-forwards, not just loop spin).
- Force-windowed lets the harness run cooperatively with openrecet.
- Saved as project memory: `--force-windowed` should default on for
  any test that might run in parallel.
- Saved as feedback memory: validate behavioural hooks against
  user-perceived behaviour, not just internal metrics (the turbo v1
  lesson).

**Next session** — agreed with user: **input trace recorder** first.
Plan: hook `user32!DispatchMessageA` in the agent, emit every
`WM_LBUTTONDOWN/UP / WM_RBUTTONDOWN/UP / WM_MOUSEMOVE / WM_KEYDOWN/UP`
as `{kind:"input_event", frame, msg, wparam, lparam, t_ms}`. Driver
writes lossless JSONL into `runs/<dir>/input.jsonl`; separate
extractor filters down to "presses + mouse pos at press time" (the
sparse trace I actually need to know where to click). Lossless trace
kept in case drag paths are ever needed.

Other queued items (carried forward):

1. **Frame-capture v1** via screenshot trigger bytes (still cheapest
   way to get golden-retail BMPs).
2. **Fix `hide_window`** — engine re-shows after our SW_HIDE; Stalker
   trace needed.
3. **Fix `ensure_frida_server()` probe** — swap `_tcp_open` for a
   real Frida-transport ping.
4. **Smoke-test `--remote` flag**.

---

## 2026-05-24 — Input trace recorder + sparse extractor

Landed the lossless-record + sparse-extract split agreed on at the end
of the previous session. Three commits, three logical units:

1. **Commit `b2486b9`** — `installInputRecorderHooks()` in the agent
   hooks `user32!DispatchMessage{A,W}` onEnter, reads the LPMSG arg
   on x86, filters by message code via `WM_RECORD_CODES` (keyboard +
   mouse + wheel, see the table in
   `docs/findings/input-trace.md`), and emits per-event
   `{frame, api, hwnd, msg, msg_name, wparam, lparam, msg_time,
    pt_x, pt_y, t_ms, v_ms, seq}` to the driver. Driver picks it up,
   serialises to `runs/<dir>/input.jsonl`. New `--record-input` CLI
   flag + `record_input` init RPC field + `rec_in=…` in the `[ready]`
   line. Gated by `g_input_record_enabled` so the cost when disabled
   is one branch per dispatched message.
2. **Commit `b633c2b`** — `tools/analyze/input_summary.py`. Reads
   `input.jsonl`, drops `WM_MOUSEMOVE` by default (a 30-s turbo run
   produces ~30k of them — useless to eyeball), keeps every
   press / char / wheel with the most-recent mouse position. Default
   output is a fixed-column text table; `--json` switches to lossless
   JSONL for replay-tool input; `--include-moves N` keeps every Nth
   move for drag-path debugging; `--include-ups` keeps releases for
   chord/drag scenarios. Decodes VK codes (`F1..F12`, arrows,
   modifiers, `A..Z`, `0..9`, NUMpad), `WM_CHAR` (printable + escapes),
   and `WM_MOUSEWHEEL` deltas (signed, in `WHEEL_DELTA=120` units).
   Validated against a synthetic 6-event JSONL covering each WM_*
   class.
3. **Commit (this)** — `docs/findings/input-trace.md` with the
   "why DispatchMessage and not the alternatives" rationale, the
   x86 MSG layout, the filtered WM_* table, the frame-counter
   double-bump caveat, and three open questions (`WM_TIMER`,
   synthetic posted messages, `DispatchMessageW` vs `A`). PROGRESS
   entry (this one).

**Not yet validated live.** Both the recorder and the extractor were
exercised only against synthetic JSONL — no run against retail yet.
The hook surface is small enough that I expect it to "just work" on
boot, but the actual numbers (events/sec, JSONL size for a 30s turbo
run, the distribution of WM_* codes the engine actually consumes)
won't land in `docs/findings/input-trace.md` until we run the harness.

**Tests green:** 5/5 in 90 ms (CPR suite unchanged; no new tests added
— the extractor's logic is exercised by the synthetic-data validation
in commit `b633c2b`).

**Stop point** — clean `/clear` point before the next subsystem:

- Input recorder + sparse extractor + findings doc all landed and
  pushed as three logical commits.
- Drop-in implementation default (windowed mode) saved as project
  memory for whenever `src/` starts.
- Feedback memory updated: commit autonomously in logical units (don't
  ask before each commit).

**Next session** — three obvious candidates:

1. **Live validation of the input recorder.** Boot the harness with
   `--record-input` against retail, click through a short menu
   sequence, run the extractor, sanity-check the trace. Will surface
   any holes in the WM_* filter set and give us real volume numbers
   for the findings doc.
2. **Frame-capture v1** via the screenshot trigger bytes
   (`var_screenshot_trigger_1/2` poke onEnter `fn_end_of_frame`).
   ~10 LOC; pairs perfectly with #1 — input + frames is a complete
   scenario recorder.
3. **Fix `hide_window` passthrough** — engine re-shows after our
   SW_HIDE; needs a Stalker trace from `fn_init_instance` forward
   to find the actual show path. Required before any silent
   long-running capture.

Other queued items (carried forward, unchanged):

- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping (restores auto-start under Hyper-V firewall).
- Add `--remote` to `smoke-test.py`.

---

## 2026-05-24 — Screenshot trigger + live validation of both subsystems

Picked up candidates #1 and #2 from the previous session together
since they pair so neatly: input recorder needs live validation
against retail, screenshot trigger needs live validation against
retail, and exercising both in one session gives a complete
"interactive scenario recorder" demo.

**What landed:**

1. **Commit `095bb82`** — `installScreenshotTriggerHook()` in the
   agent hooks `fn_end_of_frame` onEnter; when `frameNo() >= head
   of g_screenshot_frames_remaining`, writes `0xff` to both
   `var_screenshot_trigger_1` and `_2` and pops the head. The
   engine's own end-of-frame block then sees both as non-zero, runs
   `CreateDirectoryA("grabs", 0)` + `sgl_GrabScreen(2, 0)`, and
   clears them. Driver-side: `_snapshot_grabs()` pre-run captures
   the existing `grabs/` contents, `_sweep_grabs()` post-run pairs
   new BMPs (mtime-sorted) against the agent's in-order
   `screenshot_triggered` events and moves them into
   `runs/<dir>/frames/` renamed to `frame_<requested_frame:05d>.bmp`.
   Wired through the existing `--capture-frames N1,N2,…` CLI flag —
   no new flags needed. Logged a new `[shot]` event-line + an
   `[ready] … shot_frames=N` field for at-a-glance visibility.
2. **Commit `4ea890b`** — two real bugs surfaced by the first live
   run: (a) `Path.replace()` failed cross-FS with `EXDEV` because
   `grabs/` lives on `/mnt/c/...` (9p Windows mount) while
   `runs/<dir>/frames/` lives on `/opt/src/...` (WSL ext4); switched
   to `shutil.move()` which falls back to copy+unlink. (b) The
   wait-loop's early-exit was checking `len(captured)` but
   `captured` is now only populated post-loop by the sweep; switched
   to `len(screenshot_triggers)`, populated synchronously per-fire
   by the agent.
3. **Commit (this)** — findings docs updated with real numbers,
   PROGRESS entry, `[unhandled] frame_tick` log-spam fix in
   driver (the per-frame heartbeat from `installFrameCounterHook()`
   fires ~50/sec; was bloating agent.log without value — handle it
   as a no-op that updates `last_engine_frame`).

**Live validation — two sessions:**

Session 1 (`runs/input-shot-validation/20260524-020244/`): 45 s with
`--record-input --force-windowed --capture-frames 1000,2000,3000,4000`.
All 4 trigger fires landed perfectly (each one frame after requested
— the `≥`-match rule firing on the next `end_of_frame` after the
counter catches up). 4 BMPs in `grabs/` but the cross-device move
failed; only 1 WM_* event captured because the window came up
unfocused and I (the human) was distracted and never clicked. The
session surfaced both bugs above.

Session 2 (`runs/input-shot-validation/20260524-020726/`): same
parameters; user actually played this time — navigated main menu,
started a single-player game, hit ESC, exited. Results:

- **283 WM_* events** over 15.0 s = **18.8 events/sec**.
- Distribution: 267 `WM_MOUSEMOVE` (94.3 %), 7 `WM_LBUTTONDOWN`,
  7 `WM_LBUTTONUP`, 1 `WM_KEYDOWN` (ESC), 1 `WM_KEYUP` (ESC).
- Sparse extractor condensed 283 → 8 events (7 button presses +
  1 ESC) — the actual scenario-replay surface.
- **All in via `DispatchMessageA`**, none via `W` (matches the
  import-table observation).
- Frame counter rate: **91.0 ticks/sec = 45.5 visible FPS** (close
  to the 50-FPS cap; limiter Sleep gate is doing its job).
- 1 BMP swept successfully → `runs/<dir>/frames/frame_01000.bmp`.
  Shots 2–4 never fired because the user quit the engine before
  the counter reached 2000. The single BMP shows the actual game
  view (Luebeck map, year 1345, "very slow" speed) — confirms the
  trigger captures live engine state, not just menu screens.

Both `docs/findings/input-trace.md` (new §"Output volume in
practice" with the real table; corrected the "1000-2000 messages/sec
under turbo" claim — that was the engine's dispatch rate, not what
makes it past our filter) and `docs/findings/sgl-renderer.md` (new
§"Validated 2026-05-24" inside "Built-in BMP capture", answering
both prior open questions: format = 24-bit BMP, filename =
`Grab_NNNN.bmp` with process-lifetime counter) reflect this run.

**Tests green:** 5/5. No new tests — the new code paths
(`installScreenshotTriggerHook`, `_snapshot_grabs`, `_sweep_grabs`)
are validated by the live runs above; the failure modes that
testing would catch (cross-FS move, early-exit-during-sweep) only
manifest in the integrated environment anyway.

**Next session** — three obvious candidates:

1. **Fix `hide_window` passthrough.** Still the queued #3 from
   last time; required before any silent long-running capture
   (right now any session needs the human to focus the window for
   input to register, which doesn't scale to scenario testing).
2. **`tools/scenario-test.py`.** Now that we have both recording
   sides (input + frames) and a replay-input plumbing stub
   (`g_input_trace` in the agent, `--input-trace` in the CLI),
   the next step is the end-to-end "record once, replay against
   self, diff frames" loop. The agent's `force_input` path is
   marked "no-op for now (see PLAN.md §5)" — that's the gating
   piece; needs the input-poll address resolved in Ghidra first.
3. **Audio capture parity with input + frames.** AIL_* hooks
   exist (`installSilentAudioHooks` for the volume-clamp path)
   but no recorder — Miles emits via callback APIs; needs the
   same lossless-+-sparse split as input.

Other queued items (carried forward, unchanged):

- Fix `ensure_frida_server()` probe — swap `_tcp_open` for a real
  Frida-transport ping (restores auto-start under Hyper-V firewall).
- Add `--remote` to `smoke-test.py`.
- Open in `sgl_GrabScreen`: enumerate the format codes (we know `2`
  = 24-bit BMP from the engine's call; other values TBD via injected
  shim).

---

## 2026-05-24 — force_input wire-up + lParam-mystery finding

Picked up the queued "force_input" item. Implemented the full
record → filter → replay loop end-to-end; the harness wire-up is
solid but **the engine doesn't react to either PostMessage'd or
SendMessage'd input** — needs the engine's actual input-consume path
RE'd before scenario replay can work. Landed the working pieces and
the workflow doc; deferred the engine-side fix.

**What landed** (3 commits):

1. **`e7bfaa7` force_input v1: PostMessage replay of recorded WM_*
   trace.** Agent captures the first `CreateWindowExA` return as the
   game-main HWND; new `installInputForceHook` on `fn_frame_limiter`
   onLeave drains pending trace entries with `frame <= frameNo()` via
   `user32!PostMessageA`. Driver-side: parse JSONL traces with
   `{frame, msg, wparam, lparam}` (lossless input.jsonl OR the
   sparse `input_summary.py --json` output); auto-set `--force-input`
   when `--input-trace` is passed.
2. **`cfd90f0` force_input: use dispatch HWND, not CreateWindowExA.**
   First live run revealed `IsWindow(game_main_hwnd) == 0` for most
   replay fires — the MFC frame window the engine creates first gets
   destroyed during init (~60 ms after creation), and the engine's
   actual visible window is one we never see via CreateWindowEx (some
   other path, possibly inside the wrapper `ddraw.dll`). Fix: track the
   HWND the engine itself just dispatched a message to (from
   `DispatchMessage` onEnter, always-on when force_input is on);
   fallback to latest CreateWindowExA for the brief pre-dispatch window.
   Result: 16/16 PostMessage now succeed (was 1/16). Also: new
   `hwnd_owned_detail` event with class+title for every CreateWindowEx
   return, which clarifies the [hwnd] log massively (now shows MFC
   class name, OLE helper, CTF marshal windows etc).
3. **`2b31e9b` SendMessageA path + filter slicing + workflow doc.**
   Both replay paths plumbed via `g_input_force_sync` flag,
   `--force-input-async` opts back into PostMessage. `input_summary.py`
   gained `--min-frame`, `--max-frame`, `--drop NAMES`, `--keep-only
   CLASSES` for slicing recordings into replay-ready traces.
   `docs/findings/input-trace.md` got two new sections — the workflow
   recipe and the "neither API is enough yet" diagnosis.

**Live runs in `runs/scenarios/new-game/`** (all gitignored):
- `20260524-030642-record/` — first scenario recording, 19 sparse
  events including ALT+F4 mid-stream + 3 quit-clicks at end. User
  intended "click through new game → in-game".
- `scenario-new-game.jsonl` — 15-event sparse trace truncated at
  frame 2487 (the "before-quit" cutoff). Generated via
  `input_summary.py --json --include-ups`.
- `20260524-031138-replay-hidden/` — PostMessageA replay, 15/15
  ok=1, 6 BMP captures all showing the main menu screen
  unchanged. lParam mismatch confirmed: POST x=346,y=301 → engine
  receives x=59,y=167.
- `20260524-032137-replay-sendmsg/` — SendMessageA replay, all 15
  calls return 0 (WindowProc handled), but UI doesn't change either.

**Two findings, ordered by importance for the next session:**

1. **The engine's mouse-input path doesn't observably go through its
   registered WindowProc.** Both PostMessage (queue → pump →
   DispatchMessage → WindowProc) and SendMessage (direct WindowProc)
   produce no UI change despite the WindowProc returning 0 (= handled).
   Keyboard messages might be in the same boat — we couldn't tell from
   this trace because ESC at the main-menu has no effect. Hypothesis:
   the wrapper `ddraw.dll` subclasses or replaces the WindowProc and
   routes input through its own dispatch (maybe to MFC's message map
   directly), bypassing the standard Win32 flow. Or the engine polls
   `GetCursorPos` + `GetKeyState` per-frame and ignores window
   messages for actual input. Action: find the engine's per-frame
   input-poll function in Ghidra (grep for `GetCursorPos`,
   `GetAsyncKeyState`, `DirectInput8Create`, or `DirectInputCreate`)
   and hook the call site to inject state directly — openrecet-style.
2. **PostMessage'd WM_MOUSE_* lParam gets transformed before
   DispatchMessage.** POST `lparam=0x012D015A` (x=346, y=301) → engine
   sees `lparam=0x00A7003B` (x=59, y=167). The transform isn't a
   constant offset (different posts produce different deltas) and
   isn't a uniform scale either. Keyboard lParams round-trip
   verbatim. Likely candidates: Windows itself recomputing mouse
   coords from cursor position at GetMessage time (undocumented but
   plausible), or a `SetWindowsHookEx WH_GETMESSAGE` somewhere in the
   process. Once finding #1 is resolved this becomes moot for input
   injection, but it's still useful background for understanding the
   input pipeline.

**Tests green:** 5/5 in 60 ms (CPR suite unchanged; the new force_input
+ filter code is exercised by the three live runs above).

**Stop point** — natural place to `/clear`:

- force_input mechanism wired all the way through, both Send + Post
  message paths plumbed.
- Trace filter tool (`input_summary.py`) covers all the common slicing
  needs (frame range, class whitelist, name blacklist).
- Workflow doc says "record → filter → replay" with concrete
  invocations.
- Two findings logged for the next RE session.

**Next session** picks one of (in order of likely payoff):

1. **Find the engine's input-poll function.** Probably the highest
   leverage: unblocks scenario replay AND tells us how the engine
   structures per-frame input state. Start with a grep for input-related
   imports (`GetCursorPos`, `GetAsyncKeyState`, `GetKeyState`,
   `DirectInputCreate8`, `DirectInputCreateA`); if none of those, the
   wrapper does it and we need to RE `ddraw_Dll.dll` instead.
2. **Audio capture parity with input + frames.** Miles AIL_* has
   callback APIs (`AIL_register_EOS_callback` etc.); same lossless-record
   + sparse-extract split as input would land in 1–2 commits.
3. **Fix `ensure_frida_server()` probe + add `--remote` to smoke-test.**
   Small carry-forwards; pair well for a single quality-of-life commit.
4. **Enumerate `sgl_GrabScreen` format codes.** We know `(2, 0)` =
   24-bit BMP; other values TBD via injected shim.

---

## 2026-05-24 — hide_window v2: own-HWND-tracking multi-API hooks

Resolved the carry-forward "hide_window doesn't actually hide the
window" regression from the first live boot. The old hook used a
single-call latch on `user32!ShowWindow` (rewrite first call to
SW_HIDE, ignore the rest); live runs proved that's insufficient
because the engine drives at least **four** show-path calls on the
main HWND during init, and the wrapper `ddraw.dll`'s D3D9 device
init contributes more.

**New approach** (one commit, agent + driver + smoke-test in lock-step):

1. **Track owned HWNDs.** Hook `user32!CreateWindowEx{A,W}` onLeave,
   stash every non-null return in `g_owned_hwnds` (a hex-keyed map).
   `MessageBox` / system error popups take a kernel-internal create
   path that doesn't surface as a `user32!CreateWindowEx` return —
   they stay out of the set, so error dialogs remain visible during
   interactive runs.
2. **Intercept every show path against owned HWNDs.** Always-resident
   interceptors on `ShowWindow`, `ShowWindowAsync`, `SetWindowPos`,
   `SetWindowLong{A,W}`; each one early-outs when `!g_hide_window`
   or when the target HWND isn't owned. Otherwise: rewrite nCmdShow
   to SW_HIDE (ShowWindow / ShowWindowAsync), swap SWP_SHOWWINDOW
   for SWP_HIDEWINDOW (SetWindowPos), or strip WS_VISIBLE from
   the new style (SetWindowLong{A,W} on GWL_STYLE).

**Validated live against retail** —
`runs/smoke/hide-window-v2-15s/`:

- 7 owned HWNDs tracked (1 game-main via CreateWindowExA + 6
  utility windows from system DLLs via CreateWindowExW).
- **4 hide forces fired** on the main game HWND: 2× ShowWindow(5)
  and 2× SetWindowPos (flags `0x250` and `0x64`, both with
  SWP_SHOWWINDOW=0x40 set). The old latch caught only the first
  ShowWindow(5) — every other re-show slipped through.
- 15 s run reached engine frame 1401 (= 91 ticks/sec, the normal
  50 FPS gate). User-confirmed: window stayed fully hidden the
  entire run.

Second validation `runs/smoke/hide-window-v2-fullcombo-022617/`
combined `hide + turbo + silent_audio + force_windowed` for 20 s:
**34 711 engine frames = 1735 ticks/sec** (~19× the 50 FPS gate);
only 2 hide forces fired (vs 4 in the hide-only run), because
`--force-windowed`'s D3D9 wrapper short-circuits some of the
re-show paths the un-force-windowed flow walks.

**Findings updated.** `docs/findings/winmain-and-bootstrap.md`
§"Action items" item 5 ("Pause-flag flip for hidden window") is
now RESOLVED, with both the mechanism and the live numbers
inlined. The old TODO about WaitMessage-forever-on-never-shown
was unfounded — Patrician 3's main loop is `PeekMessage` in a
spin, no message-driven idle gate.

**Smoke-test contract updated.** New checks supersede the old
"first ShowWindow rewritten to SW_HIDE" assertion:

- `agent installed hide_window hooks`
- `agent tracked CreateWindowEx`
- `at least one HWND tracked` (only with `--hide-window`)
- `at least one hide forced` (only with `--hide-window`)

**Tests green:** 5/5 in 90 ms (CPR suite unchanged; the new hide
code is validated by the live runs above, not the unit tests —
the failure mode it catches is purely live behaviour).

**Stop point** — clean `/clear` point before the next subsystem:

- All Phase A harness flags (hide_window, turbo, silent_audio,
  force_windowed, record_input, capture_frames) now validated
  live against retail. The harness is operational end-to-end.
- Findings + PROGRESS reflect the resolved show-path question.

**Next session** picks one of (in order of likely payoff):

1. **`tools/scenario-test.py`** — now that hide_window works,
   unattended scenario runs are feasible. End-to-end loop:
   record-once → replay-against-self → diff-frames. Gating
   piece is `force_input`, which needs the engine's input-poll
   address resolved in Ghidra first (currently a no-op stub).
2. **Audio capture parity with input + frames.** Miles AIL_*
   has callback APIs (`AIL_register_EOS_callback` etc); same
   lossless-record + sparse-extract split as input would land
   in 1–2 commits.
3. **Fix `ensure_frida_server()` probe** + **add `--remote`
   to smoke-test.py**. Both small carry-forwards; pair well
   for a single quality-of-life commit.
4. **Enumerate `sgl_GrabScreen` format codes.** We know
   `(2, 0)` = 24-bit BMP; other values TBD via injected
   shim. Cheap experiment; useful for golden-frame tooling.
