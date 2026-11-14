# convoy-leave — a member leaves the convoy, then the convoy is dissolved

start: save:d3f695679db1

The end save of rd-convoy: the player's private convoy (crayer lead + the snaikka) docked in Rostock. Make the
snaikka LEAVE the convoy (select it; read the ship menu / the convoy window for "Leave convoy"), check it is a free
ship again, then DISSOLVE the convoy (the lead's menu), so both ships are single. Optionally re-form it to show the
cycle is clean. ships-convoys.md has the convoy record (+0x0a members, +0x10 leader, +0x1c town, status 0x14 in
battle) and the ship's +0x08 convoy link; rd-convoy's notes in DRIVER.md say how joining was done.

steps:
- ticking == 1
forbid:
- money < 0

Name: what changes on leave (ship +0x08, the member list, the convoy's capacity / speed), on dissolve (the convoy
record freed? SHIPS+0xe4 free list, +0xec convoy head), the ops queued for each (op_queue.h opcodes; `rd ram diff`
around the click). Predicates "snaikka in a convoy", "convoy exists". Save IN GAME at the end, `rd endsave`.
