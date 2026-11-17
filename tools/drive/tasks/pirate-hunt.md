# pirate-hunt — an Alderman mission: hunt a notorious pirate (or raid a hideout)

start: alderman@8755

rd-alderman's run 5 frames BEFORE its Accept (frame 8760 accepted the overland route): Cologne, 1347, Lord Mayor,
the Alderman's office open with the five offers. **A merchant holds one Alderman mission at a time** (wave 18
pirate-hunt, from the later save: `0x4EC694` in the window `0x5E6730` and the Accept op `0x53B440`), so take the
pirate offer HERE instead of the overland route. Known from that probe: the pirate offer (record 129 then: +12 kind 2,
+16 u16 = the pirate's ship 117, crayer "Marys Dragon", +18 / +20 = its captain person's bytes; success check
`0x4EC864` when a status-0x12 ship is beaten: +22 := 1 if the taker is the victor; validity `0x532C50` case 2; whoever
beats him first kills the offer). Read first: economy-records.md "Toward Alderman" (offers = scheduler type-50 records: +12 kind 0 found a town,
1 overland route, 2 pirate, 3 pirate hideout, 4 not offered; +13 the taker, 0xff open; the Alderman's office in
Cologne's town hall, menu x 1150 y 563; offers paged < 391,736 / Accept 497,736 / > 603,736), ships-convoys.md on
battles + convoys (rd-battle-won captured a cog: firing is automatic; rd-sea-battle lost; the lead needs weapon strength
≥ 67), game-guide §2 mission types 4 + 5, PLAYBOOK. No load needed: the run starts in the office (`rd look` first; 
the save of the first attempt, for reference only: `save:d65b0ff5741c`).

Plan:
1. Page the offers (< / >) to the pirate (kind 2), read every offer verbatim, Accept it (kind 3 hideout if no
   kind 2). Then leave the office; the overland route stays untaken.
2. The accepted record: name every field that changed (mark / diff around Accept), the deadline, the pirate's id
   (the pirate / AI ship records: ships-convoys.md).
3. Find him: tavern informer (+0x82c informer, rd-tavern-people) — what he says verbatim, which state holds the last
   location; the black dots on the sea map. Build an armed convoy (weapons trader, outfitting, ship crews ≥ the battle
   minimum) and attack. Checkpoint before the battle; retry on a loss.
4. Success: the letter verbatim, what it wrote (the record, our merchant record: `+0x37` — the Diet admits a candidate at ≥ 4 —, reliability?
   reputation?), the prize. On failure, the failure path (letter, record kind := 5?).

steps:
- ticking == 1
forbid:
- money < 0

Report: the record + fields, the pirate's state,
the informer, the battle(s), the outcome and every field it wrote, UI coords for ui-map.md. Save IN GAME at the end
(name it pirate-hunt), `rd endsave` as the LAST command, give the save SHA.
