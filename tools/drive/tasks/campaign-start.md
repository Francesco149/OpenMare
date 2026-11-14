# campaign-start — start a campaign / scenario and save it in game (the AI-player block in a save)

start: fresh

The corpus has no save with an AI-player / pirate unit (the loader's `ws_aiplayers` block 0x611ae0 has never read
one: a hired pirate and a sea battle leave none, rd-hire-pirate). A campaign or scenario start may carry them. From
the main menu open **Campaign** (game-guide.md §2 "Campaigns and scenarios": 7 entries + tutorial), read the list,
start one that names pirates (a pirate-hunt / pirate story; otherwise the first), let it run a few days past its
intro popups, save IN GAME, and load that save back from the in-game Load (campaign tab) so the corpus exercises the
loader on it. If the first one carries no unit, try a second entry (cheaply: save + check, no long play).

steps:
- ticking == 1
forbid:

Name: which entry was started (title verbatim), the start town / date / money, whether pirates / AI players exist
(the AI-player block: `python3 tools/ida/show.py 0x611ae0` reads it — find its in-memory list and count; the pirate
object 0x6e55d0 per quirk #93 / rd-hire-pirate notes in docs/findings/ships-convoys.md), the campaign's goal text.
Predicates "in a campaign", "AI players present". `rd endsave` after the in-game save + load. If no entry carries a
unit, report what each one you tried had — a valid result.
