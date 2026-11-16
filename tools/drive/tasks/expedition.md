# expedition — a convoy sent on a Mediterranean expedition, and its result letter

start: save:e921011bae07

A free game, Lübeck, Councillor, 1 Jan 1346, ~642k gold, 7 ships, guild member (rd-fleet-build). game-guide.md
"Expeditions": select a **convoy**, click the sea arm at the south-west of the big sea map → the expedition map: up to 4
destinations (known town or coast to search), goods to sell, gold to take, per-good buying on/off, an order (Explore /
Trade / Contracts); a letter reports the result (~3 months for Explore). A convoy lead needs weapon strength ≥ 67
(ships-convoys.md "convoy"; rd-convoy): buy weapons at the weapon smith / a ship with weapons, crew it, form a private
convoy (rd-convoy's steps), load goods the Mediterranean wants (cloth, furs, … — guess, then read what the expedition
map offers). Keep the rest of the fleet on `rd pilot` meanwhile; money ≥ 0.

Find in state: the convoy's expedition order (where the destinations / goods / gold / order land: `rd ram mark` / `diff`
around the send; then `python3 tools/ida/show.py VA --xrefs` on what you find), the convoy's status while away (off the
sea lists?), and the result: the letter verbatim, the gold / goods / reputation it brought (rep_home and the other
towns' reputation floats), any Mediterranean town now known.

steps:
- ticking == 1
forbid:
- money < 0

Name the expedition state (`rd ram R define`), predicate "an expedition under way" and "the expedition returned". Look
at the expedition map (rd look) and record its screen layout (buttons, coords) for ui-map.md. Save IN GAME at the end
(name it expedition), `rd endsave` as the LAST command, give the save SHA.
