# hanse-measure-2 — a Hanse Day that PASSES a BLOCKADE or a PIRATE FLEET, followed to its end

start: save:7a8902d33741

The end disk of rd-hanse-measure (wave 20): a free game, home Lübeck, **Alderman** (`0x6de52c+1` = 0x24 = us,
`+2` = 9 = Lübeck), 3 Jun 1349, ~275k gold. In-game save **`measure`** (DRIVER.md "Loading a save"); check the date
and `0x6de52c+1` first. rd-hanse-measure already passed a BOYCOTT (type 35, Bergen: advice 2 → our 3 votes carried
it 23–15; we were the one participant, letter "Ensure your ship joins the boycott convoy by …" — join the convoy in
that port via Create convoy 1168,318 → "Join convoy …"). This run needs the OTHER two: a **blockade (type 36,
advice 1)** or a **pirate fleet (type 52, advice 0; the measure button reads "Pirate fleet" when the offender is
not a town)** — either one; both if time allows.

Why: the follow-up handler `0x4e09d4` (scheduler types **35 boycott, 36 blockade, 52 pirate fleet**) has never run
in the corpus. A Hanse Day whose measure is a boycott / blockade / pirate fleet rewrites its own type-33 record in
place into one of those types (economy-records.md "The Diet … and the Hanse Day … ported"). We need a trace in which
that record runs through ALL its phases (the record's phase is +21; the due tick +0).

Read first: economy-records.md "The Alderman's powers: the office, Hanse Days, weapons" (town events = type-48
records, +12 the advisor's recommendation 0 pirate fleet / 1 blockade / 2 boycott / 3–5 fines / 6 no action; the
Hanse Day = a type-33 record; the vote formula); ui-map.md "Alderman's office, Hanse Day, weapon smith gate" (the
measure buttons: Boycott 497,736 — "Pirate fleet" when the offender is not a town — Blockade 636,736).

**How to win the vote.** AI seats vote "no" with share k/16, k = min(16, 2·recommendation − 2·measure + 7 + (Σ town
dword +4) mod 5). So a measure that MATCHES the advice gives k = 7..11 and passes with our 3 votes alone; a measure
against "no action" (6) needs ~17 bribed seats (bath house, 60,000 each; 4 seats per town, town `+0x6dc..+0x6df`).
**Wait for an event whose advice is 0 or 1 and pick exactly that measure** (skip advice-2 boycotts this time). `rd sched R --type 48` lists the
events (+12 the advice, +18 the offender, +19 the kind).

Plan:
1. Load; `rd sched R --type 48`. Wait (`rd wait R --date …` in month strides, `rd pilot` with idle ships to keep money
   up) until an event with advice 0 or 1 is listed and the office offers it. Checkpoint (`rd ck`) before calling.
2. Call the Hanse Day with the matching measure, vote (Council Chamber, Accept 380,650, Cast vote 497,737), see it
   pass. `rd sched R` right after: the record is now type 35 / 36 / 52.
3. **Follow it to the end** (it frees itself): `rd sched R --type 35|36|52` every few days; note each phase change
   (+21), the due tick, the slots +8..+15 (participating merchants), +16, +22 (a convoy index for 36 / 52). Report
   the letters / notices verbatim (F7), any request for OUR ships, the offender's `+0x2c8` bits (0x200 / 0x400),
   town `+0x304` (int16), what happens to ships in / near the offending town. If the measure asks for ships, give
   them. Stop after the record is gone, or after ~6 game months, whichever first.
4. If no event with advice 0 or 1 appears by ~Mar 1350, bribe seats and force a blockade against the
   advice instead (say so in the report). Keep money ≥ 0.

steps:
- ticking == 1
forbid:
- money < 0

Report: the event chosen, the vote, the follow-up record through every phase (frames + dates), letters verbatim,
what changed in the offending town and for the participating merchants. Save IN GAME at the end (name it measure2),
`rd endsave` as the LAST command, give the save SHA. Run name: `hanse-measure-2`.
