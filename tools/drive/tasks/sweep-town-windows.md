# sweep-town-windows — every page of every building window that nobody has opened or pressed

start: save:a6ddc058987c

A rich free game (Lübeck home, Lord Mayor, 9 Oct 1347, ~626k, 7 ships parked in Bremen, overland route Cologne ↔ Bremen
with barns). Load row `overland` (main menu `cg:290,370` → the row → Load `cg:670,542`); check the date reads 9.10.1347.
Layouts: ui-map.md. Read each dialog with `rd text`, press every button once (including refusals), add new pages to your
report.

Checklist (matrix rows):
1. **Guild** (Lübeck): Members (every entry / scroll), Goods trading centres, Trade Contracts, Convoys; Auction hall if
   an auction is near (`rd sched R --type 10`, `--type 54`): bid.
2. **Church:** Pray; Feed the poor from office and from a ship; Extension again (level 2).
3. **Trading office:** every tab; Warehouse (build a warehouse, hire and dismiss guards); Stock of weapons; Personal;
   **Move** home town: read the price, cancel; then confirm a move to Bremen and move back if affordable.
4. **Town hall:** Cellar; Outrigger (post one of your ships); Notices (every page); Town info with candidature No → Yes;
   Coffers Last month.
5. **Money lender:** three loans, partial repayment, Granted loans list, refusal of a fourth.
6. **Barn** (Cologne or Bremen; needs your office in BOTH towns, build one): send carts both ways with minimum and
   maximum guards.
7. **Arsenal:** form a unit of each type you have weapons for, dismiss a unit in training and a serving one.
   **Weapon smith:** hand weapons, set the priority column, sell a weapon back.
8. **Statistics:** every tab, every sub-page, every period and arrow button; **chronicle** scroll; click citizens and a
   traveller on the road; click houses (each class) and change a rent; harbour master's sort buttons.
9. **Competition:** each rival office page.

steps:
- ticking == 1
- year >= 1347
forbid:
- money < 0

Should newly reach: `ui_guild` 0x5c6d00 0x5c3640 0x5c2f90 0x5c59d0, `ui_loading_shed` 0x5eaae0 0x5eb010 0x5ea520 0x5ea850,
`ui_office` 0x5db010 0x5dca70 0x5dbcd0 0x5dd520, `ui_church` 0x5c83c0, `ui_weapon_smith` 0x5ee740 0x5edbe0,
`ui_statistics_chart` 0x49e850, `ui_bank` 0x5b5260; ops 0x3e (move), 0x43 (dismiss), 0x44 (outrigger).

Report: a line per checklist item (done / refused with the text / not found), new layouts. Save IN GAME (`townsweep`),
`rd endsave` last. Run name: `sweep-town-windows`.
