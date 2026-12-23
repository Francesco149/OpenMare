# Weather and season: harbour ice, storms, the weather generator

Daily weather of `Patrician3.exe`: ports freezing over, the rotating "chosen town", storms, and the generator behind
them. Established from the disassembly; the winter walk-through at the end was observed in the running game.

The driver is scheduler type 13, `sched_run_season@0x4e4984`, once a day (see [`game-world-tick.md`](game-world-tick.md)).
`day` is the 0-based day of the year, `game_world+0x4`.

```
day < 59 or day > 332   sched_freeze_step@0x4e45c4
else                    season_thaw_step@0x4f34a4
day % 4 == 0            season_rotate_town@0x4f3354
authoritative machine only:
    day < 90 or day >= 334:   if (day + 2) % 3 == 0   sched_spawn_winter_storm@0x4e43e4
    else:                     if day % 3 == 0         sched_spawn_summer_storm@0x4e3f44
season_update_storm_flags@0x4f3264
next run = now + 256
```

## The weather generator (quirk #76)

A tiny generator object on the stack (`0x46c320`..`0x46c380`), not the CRT `rand`:

```
0x46c320  init:     state = 1234567890
0x46c340  seed(s):  state = s
0x46c350  next:     state = ror32(state * 0xBB40E64D + 0xA205B063, 1)
0x46c380  rand(n):  next; return state % n
```

It is seeded from game state, so every machine of a network game computes the same weather:

- freeze step: `town[0].stock[4] + town[3].f_2e0 + town[7].f_31c + (s16) town[9].f_304`
- town rotation: the dword at `town[0]+0x124`

The storm spawners use CRT `rand`. They change nothing directly: they submit operation `0x78`, which carries the result
to every machine.

## Harbour ice

Town fields:

| off | meaning |
|---|---|
| `+0x9b8` u32 | ice amount |
| `+0x9bd` u8 | ice level: 1 open water, else `(amount >> 9) + 2`; bit 7 set when the level exceeds 5 (frozen solid) |
| `+0x9bc` u8 | yesterday's level (a value with bit 7 is stored as 5); outside the freeze days, a season marker |
| `+0x9c0` u32 | ice warning countdown in ticks, -256 a day |
| `+0x9c4` u8 | bit 0 chosen town of the rotation, bit 1 storm near, bit 2 warning running |
| `+0x2c8` bit `0x4000000` | port closed by ice |

The freeze step, for every town. The climate rate is `rate = (x - 2*y + 3600) / 50`, where `x`, `y` are the town's
position in the map-site table (`g_map_sites@0x6ddbb0`, stride `0x34`). Northern and eastern towns freeze harder.

```
day >= 333 or day < 32:   amount += (rate + rand(60)) / 3
32 <= day < 58:           if amount: amount -= (rand(rate) + int(2.5 * rate)) / 3, clamped at 0
58 <= day <= 332:         amount = 0, warning = 0, clear bit 2
```

Then:

- The level is recomputed (1 when there is no ice outside the freeze days). Any ice clears bit 0 of `+0x9c4`.
- If the level rose since yesterday, `warning = rand(100) + 256 + 4*rate` ticks and bit 2 is set. With game speed
  setting 3 or 4 (`g_game_options+4`), it is rescaled: `((days, plus 1 if not 0) * 60 / table[setting]) << 8`, with the
  speed table at `0x66de7c`.
- A port frozen solid and still open closes with a chance of `0x180 / 0x6400` (1.5 %) a day: the flag is set, "The port
  of %s is frozen!" is shown, and a type-53 record is scheduled `(level & 0x7f) + 1` days ahead. The step clears the
  scheduler's running flag around that insertion.

Type 53, `sched_run_port_reopen@0x4e94a4`, clears the flag and shows "The port of %s is open again!".

## Thaw step

Days 59..332. It only acts on the 1st of a month, for every town:

| date | writes |
|---|---|
| 1 March | `+0x9bc = 6`, `+0x9bd = 1` |
| 1 May | `+0x9bc = 0` |
| 1 October | `+0x9bc = 1` |

## Town rotation

Every 4th day. In the sailing season (days 58..333) the flag on the previously chosen town is cleared, another town is
drawn, its index is kept in `game_world+0x8f` (`0xff` none) and bit 0 of its `+0x9c4` is set. Outside it the flag is
cleared and the index reset.

## Storms

### Registry

16 entries of `storm_t` at `g_ships + 0x20` (`0x6dd7c0`), 12 bytes each:

| off | meaning |
|---|---|
| `+0x0` u16 | entity index in the ship array (storms are entities like ships), `0xffff` free |
| `+0x2` u16 | duration left, in ticks |
| `+0x4` / `+0x6` s16 | position at the spawn |
| `+0x8` u16 | type: 0 summer, 1 summer and harmless, 2 winter |
| `+0xa` u16 | countdown of the storm's map symbol, -4 per storm step |

### Daily proximity flag

`season_update_storm_flags`: bit 1 of a town's `+0x9c4` is set if a **type 0** storm's spawn position is within 150 of
the town in both axes, else cleared. The other types are ignored.

### Spawners

Both pick a position from a template `{x, y}` plus random jitter `{dx, dy}`, convert it to sea coordinates
(`t * 3536 / 1000`, plus a margin of 68), and require open water (`nav_is_open_water@0x4474d0`, on the navigation
grid `0x6cbdc8`, one cell = 3.536 units) and a squared distance of at least 5000 from every live storm. They then
submit operation `0x78 = {type, duration, x, y}` with a duration of `2560 + 1280 * rand() / 0x7fff` ticks
(10 to 15 days).

**Summer** (at most one storm per call, 5 position tries). Needs 5 free slots in the operation queue (52). Days divisible
by 9 give type 1 (templates at `0x672758`), all other days type 0 (templates at `0x6726e0`). The harmless type was meant for
the days before 144, but the test reads the low byte of a float (quirk #147). Records are
`{s16 x, y, dx, dy}`. The template is `14 * rand() / 0x8000`. It is used with probability:

| type | 1/3 | 1/2 | 1 |
|---|---|---|---|
| 1 | indices 0..1 | 2..9 | 10..13 |
| 0 | indices 0..4 | 5..12 | 13 |

**Winter** (type 2). The table at `0x6727d0` holds 6 records of 14 bytes,
`{s16 chance_in_1024, day_lo, day_hi, x, y, dx, dy}`; a record is skipped while `day_lo < day < day_hi`; positions and
jitter are multiplied by 3. **Retail bug (quirk #75):** the loop advances by 2 bytes instead of 14 and ends at
`0x6727e0`, so it reads six overlapping windows instead of the six records. Only the first window is a real record.

### Creation

Operation `0x78` calls `storm_create@0x5051e0` on `g_ships`: it takes a free registry slot, allocates an entity of
class 4 (`ships_alloc@0x507d60`), stores the position in both, appends it to the entity order list
(`0x50ce50`) and marks the sea map dirty (`g_ui_nav_map+0x2b22`). With all 16 slots busy the storm is dropped.

### Life

Storms do not move. Every eighth tick `ships_storm_tick@0x5053c0` handles each: ships within a squared distance of 784
take damage (type 0: 1/64 of maximum hit points; type 1: none; type 2: 1/32; convoy members keep at least 1 point). For
types 0 and 1 the code also tries to hold the ship in place, with hardly any effect; the duration falls by 8 and the storm is removed below 8. Details:
[`ships-convoys.md`](ships-convoys.md), quirk #77.

## Observed: a winter (January to March 1347)

- On 11 January all 24 towns carried ice (levels 3..5). Ladoga and Novgorod were frozen solid by day 18; Bergen, Oslo,
  Stockholm, Visby, Riga and Reval by day 29. The melt released them about one a day up to day 41. Every town was back
  to level 1 by day 59.
- Only Ladoga closed, from day 18 to 25, which is `(level & 0x7f) + 1` days. The message is a ticker line, and the sea
  map draws a snowflake next to the town.
- A ship ordered to a closed port is not refused and is not slowed by ice (movement never reads `+0x9bd`). On arrival it
  parks on the approach point with status 15, and stays there after the thaw until it gets a new order (quirk #108: it
  also takes a second step that tick).

## Related

The town's daily routine sets bit 1 of `state_flags` in December, January and February, independently of the ice.

## Open

- Who reads bit 0 (chosen town) and bit 1 (storm near) of `town+0x9c4`, and the season marker in `+0x9bc`.
