# public-convoy — form a PUBLIC convoy as a guild member

start: save:c88972fbeaf5

The end save of rd-battle-won: the Reorganisation mission, Lübeck 3 Aug 1358, ~228k, a 6-ship convoy (5 armed crayers
+ the captured cog). The guide (game-guide.md §3: "Private or public (guild member; destination published 5 days;
joiners pay you on arrival; dissolving with joiners hurts reputation)"). Check the guild membership (`guild_member`
= Lübeck's bit of merchant+0x468; join if not — economy-records.md "The guild and a ship auction"), then make the
convoy PUBLIC with a destination (the guild's Convoys page, or the convoy window — find it), and sail it there: do AI
ships join and pay on arrival? Read the guild's Convoys list before and after.

steps:
- ticking == 1
forbid:
- money < 0

Name: the public flag (the convoy record +0x14 flags / +0x18 flags32 — ships-convoys.md lists the known bits; `rd ram
diff` the convoy record around the click), the published destination, joiners (ships of other owners in the member
list — `cv_head` chain), the arrival payment (money / letters verbatim). Predicates "convoy public", "a joiner",
"paid on arrival". Save IN GAME at the end, `rd endsave`. No joiner within the trip is a valid result: record it.
