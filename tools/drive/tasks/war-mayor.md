# war-mayor — long game W, leg 1: Lübeck besieged while we are Lord Mayor

start: save:1126afef9bfb

The end disk of rd-mayor-term: a free game, Lübeck, Lord Mayor, 14 Mar 1347; a port bombard ordered, one town watch
unit training. Check `year`, `money`, and `u8` mayor = `me` after the load (ui-map "Mayor / Alderman screens"). Goal:
play to 1350 and fight a siege of Lübeck as mayor, using all three war options.

Read first: manual §13.4 (land siege: ram, trebuchets, swordsmen; Attack / Surrender / Buy freedom, the lord mayor's
options at the gate); economy-records.md "Town status flags and sieges", "A land siege followed live", "A term as Lord
Mayor" (Lübeck = town 9; flags `town+0x2c8` bit 0x10 siege, 0x200 blockade; Prince mood u16
`[0x6df270] + 4132·9 + 0x1018`, falls ~45 / day; presents raise it); "The Prince's delivery agreements" (a missed date
costs 410 mood).

Plan:
1. Keep office: favour pump before each January election (PLAYBOOK).
2. **Provoke the Prince:** no presents; take delivery agreements at the gate and miss them; watch the mood and the
   gate's mood page. `rd sched R` shows a pending siege. Checkpoint before it starts.
3. **Prepare:** swords / bows / crossbows / muskets into your office, a unit of each type (arsenal), gate bombards and
   pitch shoots (Construction → Fortification), walls via a council motion, pitch in town.
4. **The siege** (view Lübeck while it runs, look often: troops and ram in the town view): from one checkpoint take, in
   turn, (a) Buy freedom with a derisory sum, then a fair one, (b) Surrender, (c) Attack (sortie). Keep the branch with
   the longest aftermath (the sortie or the defended assault) as the movie; report the other two from the checkpoints
   AND, if time allows, file each as its own short run from the same endsave.
5. Aftermath: repair, extra-tax letter, deliver into the town during a later siege if one comes (also as a mayor with a
   ship arriving from outside), pirates at the port with an outrigger posted.

steps:
- ticking == 1
- u32(u32(0x6de4a0 + 0x68) + 9 * 0x9f8 + 0x2c8) & 0x10
- year >= 1349
forbid:
- money < 0

Should newly reach: `ui_town_gate` 0x5f31c0 0x5f30b0 0x5f2f90 (op 0x90), `creatures_j` / `creatures_a` siege units
(0x570120 0x56fb20), `town_guard` 0x62c0a0, `ui_weapon_smith` 0x5ee740, ops 0x43 0x44, `town_buildings`.

Report: the mood over time, what started the siege, each option's dialog verbatim and outcome, the record through its
phases. Save IN GAME (`war1`), `rd endsave` last (leg W2 starts from it). Run name: `war-mayor`.
