# trial-acquit — a smuggler caught while holding bribed council seats: the trial ACQUITS

start: save:4dd8081c7f78

The end disk of rd-extra-tax (wave 21): a free game, home Lübeck, Lord Mayor (rank 6), 11 Nov 1349, ~800k gold.
In-game save **`extratax`** (DRIVER.md "Loading a save"); check the date reads 11.11.1349 first.

Why: the trial handler `0x4e5b84` (scheduler type 5) has just been ported; the corpus has only ever seen it CONVICT
(rd-hanse-measure: a fine of 24,500). Its other branches are unexercised. Read from the code: after the announcement
(stage 0: a letter, the record's +18 / +20 rolled), the accused merchant's council seats are removed — every seat of
the COURT town (+11: town +0x6dc..+0x6df holding his merchant index → 0xff), and unless that made 2, the seats of the
crime's town (+9) too. **Holding 2 seats acquits; 1 seat acquits unless the roll +18 > 20,000; none convicts.**
Seats are what a bath-house bribe buys (60,000 each; 30,000 refused): town +0x6dc..+0x6df = our merchant index.

Read first: economy-records.md "A smuggling job" (the tavern side-room offers = type-27 records; pickup, delivery and
the caught odds: no cover cargo → 50 %), "The Alderman's powers" / "A blockade forced through" (bath-house bribes; the
7 % citizen roll reused for 256 ticks after leaving), "The town event `0x4ea594`, the extra tax `0x4eab94` and the
trial `0x4e5b84` ported" (the trial spec); tools/drive/tasks/smuggler.md for how the earlier run took a job.

Plan:
1. Load; find a smuggler offer (tavern side room, `rd sched R --type 27`); note the offering town and the destination
   (script variables: 0 offering town, 5 destination). Take one whose load ask fits a ship you have.
2. Before delivering: bribe **two** councillors of the DESTINATION town (bath house there, 60,000 each) — check town
   +0x6dc..+0x6df shows our index (0x24) twice. (If you can find out which town is the court town +11 for a smuggling
   trial from the type-5 record after a first catch, bribe there.)
3. Deliver with NO cover cargo (50 % caught). `rd ck` before entering the port; if not caught, `rd undo` and retry
   (or take another job). When caught: `rd sched R --type 5` at once (+8 merchant, +9 town, +10, +11, +16 crime, +17
   stage, +18 / +20 rolls), then follow it day by day: the stage-0 letter, the seats after the verdict, the verdict
   letter (F7, Official letters 1045,317) verbatim, money / standing before and after, the record freed.
4. If time allows (cheap): a second catch with exactly ONE seat (+18 decides: > 20,000 convicts), or none (a fine as a
   type-1 debt — the fine = 500·(company value·t / 500,000 + 1)).
5. Keep money ≥ 0. Stop after the acquittal (+ the optional second trial) or ~3 game months.

steps:
- ticking == 1
forbid:
- money < 0

Host: run on **bunker** (`RD_HOST=bunker`).

Report: the job, the bribes (seats before / after), the type-5 record through every stage, the verdict, letters
verbatim. Save IN GAME at the end (name it acquit), `rd endsave` as the LAST command, give the save SHA. Run name:
`trial-acquit`.
