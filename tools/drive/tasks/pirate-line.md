# pirate-line — long game P, leg 1: every battle control, plunder at sea, a town raided

start: save:91d506b30781

The end disk of rd-hideout-won: home Lübeck, 25 Oct 1349, ~820k, a veteran war convoy, `+0x37` 5. In-game save
**`hideout2`**; check the date and `rd market R me`. Play about two game years as a pirate while the other ships trade
(`rd pilot` with `--ship` for the trading ones).

Read first: manual §13.2-13.3; game-guide.md §9 (town raids, being a pirate); ships-convoys.md battle sections
("battle-won", "manual sea battle"); economy-records.md "The town event … and the trial" and the piracy trial (crime
word u16 battle +0x1e94 = crime << 10 | trial chance; rolls from the tick: shift the attack to re-roll).

Plan:
1. A second war convoy (cogs / hulks, crayers as leads: weapon strength ≥ 67, captain, cutlasses).
2. At sea out of sight (Novgorod / Torun rivers, between Lübeck and Aalborg): Pirate button, attack AI merchants. Over
   several battles use every control: sail notches and PgUp / PgDn, steer by water clicks, Fire button, Space, Num-0,
   select all, **Plunder** (Del), Capture (Ins), Flee (Home), Quit, **White flag** (End) once, and one battle where the
   enemy strikes his.
3. Attack a foreign ship lying in a port (manual battle in the harbour view).
4. **Raid a weak town** (one harbour bombard: check the market / sea map): sink the outriggers, destroy the tower, take
   the coffers and goods. Aim for a success: a successful plunder is crime 15 (jail).
5. Stand the trials: one with no bribes (conviction: fine / captain jailed / trade ban), read every letter.
6. Hire a pirate with "all the Hanse"; buy a burglary; check the underworld reputation on the Personal tab.

steps:
- ticking == 1
- year >= 1351
forbid:
- money < 0

Should newly reach: `battle` 0x60234c 0x60130b, `battle_result` 0x6100d9 0x610579 0x610c09 (ops 0x98 0x9a),
`battle_route` 0x602ef0, `ships` 0x50cc90 0x50c9e0, `pirate_nest` 0x515d30.

Report: each control and its effect, each battle's result, crime words, verdicts. Save IN GAME (`pirate1`), `rd endsave`
last (leg P2 starts from it). Run name: `pirate-line`.
