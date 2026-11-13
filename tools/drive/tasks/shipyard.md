# shipyard — order a new ship, hire its crew, see it delivered

start: fresh

New Single Game with the defaults. Open the shipyard (ui-map.md: 700,510; "Building contract" 501). Order the
cheapest ship type the yard builds (guide §3: snaikka / crayer / cog / hulk; the yard's skill limits the types), note
its price and the delivery date the dialog shows. Fast-forward (F12 + `--until`) until it is delivered. Then hire
sailors for it in the tavern (ui-map.md: Sailors 1150,464) and bring it to a crew the game accepts for sailing.
Finally `rd endsave` (a two-ship save is the start for convoy probes).

steps:
- ticking == 1
- money < 30000                # the contract paid (or its deposit)
forbid:
- money < 0

Name: the ship count / the player's ship list (ships-convoys.md, `myship`, SHIPS stride 0x180), the build-contract
record (where the order lives until delivery: type, yard town, due date), the new ship's type / crew fields. Add the
predicates "an order is pending", "the player owns 2 ships", "ship 2 has >= N sailors" with frames. Record the
shipyard dialogs (ui-map style). If the money does not reach any type, try "Repair ship" / "Improve ship" instead and
report what each costs. Report the end save's `save:SHA`.
