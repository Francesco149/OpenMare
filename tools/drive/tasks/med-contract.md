# med-contract — deliver the Mediterranean Contracts expedition's Pisa skins contract

start: save:81decd5b3fb9

The end disk of rd-expedition-trade: a free game, Lübeck, Patrician, a Contracts expedition SIGNED a Pisa contract
(skins, 1,088 by 22 Nov 1346). Read first: ships-convoys.md / economy-records.md on expeditions (grep "expedition",
"contract", "0x52c6c0", "type-18") and ui-map.md's expedition dialog. The load: main menu `cg:290,370` → the row →
Load `cg:670,542` (DRIVER.md); check the date + money first, and find the contract in state (where rd-expedition-trade
said it lives; else mark / diff).

Plan: buy the skins (where they are cheap: `rd market R best --good Skins` / game-guide "Who produces what"), send a
convoy (lead weapon strength ≥ 67) on a Mediterranean expedition that delivers them (the Contracts / Trade order with
Pisa, per the dialog) before the deadline, the rest of the fleet on `rd pilot`. Long waits: `rd wait R --until EXPR`.
Checkpoint at the send.

steps:
- ticking == 1
forbid:
- money < 0

Find in state: how a delivery is matched to the signed contract (quantity, deadline, price), the settlement (the code
from the type-18 return record's handler: `0x52c6c0` and its callers) — the letter verbatim, gold / reputation deltas;
what happens on a short or late delivery if that is what occurs. Save IN GAME at the end (name it med-contract),
`rd endsave` as the LAST command, give the save SHA.
