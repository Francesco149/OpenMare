# sea-battle — take the armed convoy to sea until pirates attack (or it attacks them), and let a battle resolve

start: save:d3f695679db1

The end save of rd-convoy: the player's private convoy (armed crayer lead, weapon strength >= 67, crew >= 20 + a
captain; a snaikka) in Rostock. Pirates roam the Baltic from the start ("Beneke has struck again" popups; black
squares on the minimap / sea map = pirates, game-guide.md § Pirates and sea battles). Goal: a sea battle. Ways, in
order of cost: (1) watch the sea map for a black square and send the convoy at it (right-click the pirate with the
convoy selected — read what the game offers); (2) an informer (Torun's tavern has one, ui-map.md) sells the pirates'
whereabouts; (3) sail back and forth on a busy lane (Lübeck - Rostock - Stettin - Malmö) on F12, resuming after each
popup, until a battle starts. When the game asks whether to fight manually, let it AUTO-resolve the first time (do
not answer; read the result message). If you get a second battle, try manual (Space fires, PgUp / PgDn sail; X out
when done) only if it stays cheap.

steps:
- ticking == 1
forbid:
- money < 0

Name: the battle state (a battle record or a ship status — ships-convoys.md lists 0x12 = pirate cruise; find what the
player's ships and the pirate's ship carry during and after the fight: hp, crew, status, the pirate ship's owner
byte >= merchant count), the "fight manually?" popup and its timer, the result message verbatim, damage done (ship hp
before / after), pirates sunk / captured / fled. Predicates "a battle started", "the battle is over". Save IN GAME
right after the battle (pirates are about: a save with them is the first the corpus has — the loader's AI-player /
pirate block), `rd endsave`. If 60 game days pass without a battle, stop and report what you saw of the pirates
(where, which ships, why no contact) — a valid result.
