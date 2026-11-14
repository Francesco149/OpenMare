# missions-survey — start each remaining campaign entry, save it in game, load it back

start: fresh

The corpus has saves from a free game and from "Mission: The Black Death" (rd-campaign-blackdeath: the pirate
controller, count 1 for the first ~3 days) and has seen "Rise of the Hanseatic League" start with count 0. The save
loader (`ws_aiplayers` 0x611ae0, `ws_gw` in 0x627ad0) has never read the other entries' worlds. From the main menu
open **Campaign** (game-guide.md §2 "Campaigns and scenarios": 7 entries + the tutorial), and for EACH of: The
advancement (1), The flying trader (2), Mission: Reorganisation (4), Mission: Poor Harvest (5), Mission: The Fire (6),
and Tutorial part 1: start it, close its intro popups, play ~1 game day (`.300` at least, then a little F12), save
IN GAME under a distinct name, return to the main menu (or load the next from in game), and at the end load each
save back once from the in-game Load (campaign tab). Keep it cheap: no long play, one save per entry. If an entry
cannot be started or saved (the tutorial may have no save), record that and move on.

steps:
- ticking == 1
forbid:

Name, per entry: the title verbatim, start town / date / money / rank, the goal text, the AI-player count u8
0x6e59d4 and the class / vtable of each player (engine-quirks.md #93 "Runtime-observed" says how they were read for
mission 7), the pirate ships present (owner 0xff, status 0x12), whether AI traders own buildings (the `ws_gw` walk —
save-game-format.md). Predicates "in a campaign", "AI players present". `rd endsave` once, after the last save
(every save is on that disk). If the movie grows past ~60,000 frames, stop, endsave, and report the entries left.
