# smuggler — take a tavern side-room smuggling job and deliver it

start: save:3943a165d3c9

The end disk of rd-tavern-people (Visby, 15 Feb 1347, crayer "Hero in the Sun"): Rostock's side room offered a smuggler
("Bring a ship with 38 of free storage space to Rostock harbour within 10 days… take unnoticed to Ladoga within 10 days").
Side-room jobs land in the player's mission list (16-byte pool 0x6dd730, head merchant +0xa; scheduler type-27 records —
economy-records.md "Tavern burglar / traveller / informer"). Go to a tavern with a smuggler (Rostock first; else look in
others), accept, load the goods as told, deliver, and record what happens (pay, a chance of being caught — game-guide.md
says being seen with outlaws can get you charged). Ladoga freezes in winter (rd-winter-ice): check the date.

steps:
- ticking == 1
forbid:
- money < 0

Name: the mission record (pool 0x6dd730 / merchant +0xa chain: fields), the goods (which ware, where they sit on the
ship), the deadline, payment, any penalty / reputation change, messages verbatim. Predicates "smuggling job taken",
"delivered". Save IN GAME at the end, `rd endsave` as the LAST command.
