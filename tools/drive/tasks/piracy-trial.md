# piracy-trial — attack an AI merchant's ship at sea and stand trial for it (crimes 10–15; jail)

start: save:468ce304f709

The end disk of rd-trial-acquit (wave 21): a free game, home Lübeck, Lord Mayor, 22 Feb 1350; an armed cog (the
hideout veteran) and other ships. In-game save **`acquit`** (DRIVER.md "Loading a save"); check the date first.

Why: the trial handler `0x4e5b84` (scheduler type 5) is ported; the corpus has seen crime 8 (smuggling: a fine, an
acquittal) and the boycott breach. Sea crimes are unexercised. Read from the code: a battle object (0x6e55d0 pool)
keeps a dword at +0x3d28 = (crime << 10) | the per-mille chance of a trial; as a battle escalates the crime rises
(≥ 10 when attacking, 12 / 14 on captures/boardings, and higher, up to 15); at the battle's end `0x50cb80` rolls the
chance and writes a type-5 record (+16 = the crime; crimes ≥ 13: +9 = the victim's town, +10 = 0xff). **Crime 15 =
jail** in the trial: merchant +0x608 |= 1 << town, the record becomes type 55 for 7·t days (t = (+20 & 7) + 10);
crimes 3 / 14 put a 60–80-day term into the fine; 13 a 10–20-day one.

Read first: economy-records.md "A pirate hideout destroyed" + "A sea battle" sections (how battles start: the
pirate-attack recipe in DRIVER.md — park on the path, right-click the target, ~18 units starts the battle; capture
mode Ins in the manual view), "The town event …, the extra tax … and the trial `0x4e5b84` ported" (the trial spec);
ui-map.md (the battle popup: Steer manually 477,593, Select all 1042,285).

Plan:
1. Load; pick an armed ship / convoy with a captain; find an AI MERCHANT's ship (not a pirate: ship +0x134 status ≠
   18; owner < the merchant count, merchant +8 ≠ 0) sailing alone near you (`rd ram`, ship records 0x180 bytes at
   [0x6dd7a4]).
2. `rd ck` before attacking. Attack it; prefer SINKING it (crime 15 is the likely jail). Read the battle object's
   +0x3d28 during the battle (crime and chance). After the battle: `rd sched R --type 5` — a trial? If none (the
   chance roll failed), `rd undo` to the checkpoint and try another victim / another way (capture vs sink); the roll
   may be tick- or rand-derived: vary the attack tick if the same outcome repeats.
3. When tried: follow the type-5 record (stage 0 → the verdict 8–15 days later; +16 crime, +18 / +20 rolls), the
   verdict letter (F7 → Official letters 1045,317) verbatim, money / standing / +0x608 after; for jail: the type-55
   record and what jail does to you (can you trade? sail? the release date).
4. Keep money ≥ 0. Stop after one verdict (ideally a jail term) or ~3 game months.

steps:
- ticking == 1
forbid:
- money < 0

Host: run on **bunker** (`RD_HOST=bunker`).

Report: the victim, each battle (+0x3d28's crime / chance), the type-5 record through its stages, the verdict, the
type-55 record if jailed, letters verbatim. Save IN GAME at the end (name it piracy), `rd endsave` as the LAST command,
give the save SHA. Run name: `piracy-trial`.
