# alderman-powers — what the Alderman can do: the office, weapons anywhere, an extraordinary Diet

start: save:649e03d79d3f

Load the in-game save **`candidate`** (load row 2, `cg:450,186`) — NOT `alderman` / `AUTO` (both older).

The end disk of rd-alderman-elected (wave 18): a free game, home Lübeck, **Alderman** (`0x6de52c+1` = 0x24 = us,
`+2` = 9 = Lübeck), Lord Mayor of Lübeck, home rank 7, Sep 1348. Load it from the main menu (DRIVER.md "Loading a
save"); check the date and `0x6de52c+1` first.

Read first: economy-records.md "The Diet = the Alderman election", "Alderman missions", "Alderman elected" (the
office in Lübeck's town hall at 1150,563 said "Nothing special has been happening of late."); game-guide.md §
"Candidate for Alderman, Alderman missions" (the Alderman line: weapons in any town; an **extraordinary Diet** only
after a reported town event — export taxes, extra taxes, warehouse looting, a town sending pirates; measures: fine,
boycott, blockade, pirate-hunt convoy; you may be asked for ships). The town status bits (DRIVER.md: 0x200 blockade,
0x400 boycott) are what a boycott / blockade should set — confirm or correct.

Plan:
1. The Alderman's office in Lübeck: `rd text` every page; `rd sched R` before / after (type 50 offers? new types?).
2. Weapons: buy one ship weapon or cutlasses at the weapon smith of a town where we have NO trading office (normally
   refused) — say which check lets it through (the Alderman byte?).
3. Wait (`rd wait R --until "parch_open == 1"` loops, or `--date`) for the office to report a town event. Then call the
   extraordinary Diet and impose a measure (a fine first; a boycott / blockade if offered). Report the record(s) it
   creates (`rd sched R`), the vote, the letters verbatim, what changed in the offending town (coffers +0x784,
   `+0x2c8` bits) and in the others. If nothing is reported by ~Mar 1349, say so with the office's text and stop there.
4. Keep money ≥ 0 (`rd pilot` with idle ships) and home reputation up (PLAYBOOK "Reputation").

steps:
- ticking == 1
forbid:
- money < 0

Report: the office's screens (coords for ui-map.md), each event / Diet / measure with the records and fields written,
letters verbatim, the weapon-smith check. Save IN GAME at the end (name it alderman2), `rd endsave` as the LAST command,
give the save SHA.
