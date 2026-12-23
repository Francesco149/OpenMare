# More than 50 turns a second

What changes when the main loop turns 60, 120, 144 or 240 times a second instead of 50 (quirk #102), and what the loader does about it (`loader/core/pace.c`, `[display] fps`).
Source: the disassembly and the emitted C of every function that reads a clock (54 files) or draws `rand()` once per turn; runs of 2026-12-23 in rhost with a shorter limiter.

**Verdict.** The game may turn as fast as it likes. The world's result does not depend on it, nearly everything moves by milliseconds and gets smoother by itself. Five kinds of things need a hook,
two more are worth smoothing. No function has to be rewritten.

## The clocks
`frame_limiter@0x4bd180` sets `g_now_ms@0x6dccf0`, `g_frame_ms@0x6dccf4`, `g_total_ms@0x6dccf8`. `g_frame_count@0x6dccec` has no reader that matters. All messages waiting are handled in every turn, so more turns
also shorten the way from the mouse to the picture.

## The simulation
| what | how it keeps time | at more turns |
|---|---|---|
| world ticks, `session_pace_world@0x546620` | `g_total_ms - f_938` / ms per tick, remainder kept | same number of ticks; one is noticed up to 20 ms earlier |
| sea battle, `battle_mgr_frame@0x612db0` | 40 ms per tick, remainder kept (`last_ms`, +0xc44) | same |
| siege, `siege_tick@0x6281f0` | world ticks; the retreat order and the towers' reloading (500, 5,000 ms) use `g_total_ms` | same |
| autosave, network heartbeat, server send | `g_total_ms` | same |

**The random numbers.** The CRT's `rand` is one stream for pictures and rules: people, spray, clouds and rooms draw from it every turn, and so do children, patrols, missions, princes (`merchant_try_child@0x4f69b0`,
`convoy_ai_patrol@0x503b50`, `player_mission_offers_check@0x5316e0`, `prince_daily_tick@0x6349f0`). More turns therefore give *other* numbers to the rules, as any two runs of the original do (the seed is the time, and
turns are never exactly 20 ms). The odds stay the same. With a stream of its own for `game_world_advance@0x530e80` (`rhost --sim-rng`) the world is the same at both rates; see Evidence.

## What needs a hook
| what | why | hook |
|---|---|---|
| **Dice per turn.** `rand()/32768 > 0.99` (or > 0.9, > 0.995, < 0.01) in every turn starts a figure in the rooms: bath `0x5a05c0`, money lender `0x5a2e80`, guild `0x5a3c00`, office `0x5a4ad0`, tavern `0x5a66c0`, town hall `0x5a9340`, market hall `0x5acc30`; and the animals of the sea map, `ui_nav_map_tick_animals@0x458050` | figures fidget 2.9 times as often at 144 | `_rand@0x639c03`: 26 call sites get 0.5, which fails every one of these tests, in turns that do not begin a 20 ms slice |
| **Sea map scrolling**, `ui_nav_map_tick@0x44dce0`: `(int)(ms / 1500.0 * 2400)` px a turn across, 1800 up and down | the fraction is lost: 2 % / 5 % slower at 144, 5 % / 13 % at 240, 1 % / 2 % at 60 | is given a time that makes whole pixels; the rest is carried |
| **Steps per turn.** `ui_anim_button_tick@0x4af600` without a period steps once per turn, with one it drops the rest of the division | faster | runs once per slice |
| **List scrolling**, `ui_sgl_scrollbar_tick@0x4b9dd0`: the countdown restarts at `1000 / rate` and drops what was over | up to 20 ms a step faster | runs once per slice |
| **"Next step = now + N"**, about 40 places: `anim_player_step@0x557340` (all creatures), `town_view_animate_tiles@0x592000` (buildings, trees), surf `0x581890`, flags `0x568ea0`, signs `0x57feb0`, interiors `0x46b530`, waves / clouds / storms of the sea map `0x44b630` `0x44b970` `0x459380`, held buttons `0x4c78b0` | a step waits for the next turn, so N is rounded up to 20 ms: 142 ms is 160 at 50 turns and 146 at 144. Legs would move up to 10 % faster than in the original while the walk does not | they run on the **slice clock**: the three clock variables show the time of the last 20 ms slice during the call |

Left alone, because the error cannot be seen: the caret's fade; fades of windows by 15 ms steps (`ui_trade_window_tick`: one step per 15 instead of 20 ms); blinking marks with 35 ms (minimap, sea map); the first
dolphin after a pause; `creature_cloud_update@0x580520` (new random drift more often, about 3 px/s); `creature_soldier_update_with@0x55e8c0` rounds its steps to whole numbers (within 4 %, both ways); birds and fish
re-spawn a few ms earlier (one attempt per turn until the number is right).

Right at any rate: creatures' movement (16.16 pixels from `creatures.elapsed_ms`), rolling menus, tooltips, double clicks (500 ms), sliders (2 per ms), music and sound timers (`g_now_ms`), letters, tutorial, loading shed, credits,
population, weather, rain and snow, ripples (`(total << 16) / period`), spray (catches up in a loop).

## What still moves in steps, most visible first
| what | original | now |
|---|---|---|
| **Town and harbour scrolling.** `town_view_tick@0x58b7f0`: every `Scrolldelay` = 25 ms it calls `town_view_scroll_step@0x58e440` once more than due, so twice; a step is a tile, 34 px across, two rows down | 40 jumps of 68 px a second | done: the second step comes 12 ms later, about 80 of 34 px, same way, same speed |
| **Ships in a sea battle**, 25 ticks a second | 25 positions a second | done: `battle_unit_update_sprite@0x62018b` sees a place between the last two; up to 40 ms behind, the record is restored after the call |
| Shots in a battle: placed by `battle_view_tick@0x60ed39` from records that move in `battle_shot_tick@0x603130` | 25 | the same remedy, at the sprite's position |
| Ships on the sea map: `ui_nav_map_update_visible_ships@0x4516b0` takes `ship.x.p.whole`, which changes once per world tick (468 to 78 ms) | 2 to 13 | not done. Positions have a fraction: keep the last two per ship, draw at `last + (next - last) * (g_total_ms - f_938) / ms_per_tick`; the picture is built from dirty rectangles of whole pixels, and a ship makes about one pixel per tick, so the gain is small |
| Ripples behind ships: a step every max(20, ms per tick / 6) ms | 13 to 50 | leave; the step is part of the effect |
| Town scrolling by the pixel | - | the grid is drawn from whole cells (`+0xc640` row, `+0xc644` column). It needs one more row and column drawn and all blits of the view shifted by the rest: a job for the renderer (draw the view larger, move the finished picture) |
| Ships entering and leaving a harbour | 32 steps per tick (`ship_view_frame@0x614080`, 15 ms at normal speed) | fine; at the slowest zoom of time the original interpolates here itself |
| Walk cycles, buildings, waves | 6 to 12 pictures drawn by hand a second | leave |

## The pace
Turns stand on a grid of exact 1/fps seconds; the game is told the grid's time (at 144: 7 7 7 .. 6), so rounding never adds up and a late wake-up does not shake the movement. Waiting: a high-resolution waitable timer, else an
ordinary one; no spinning. A turn that comes late does not sleep; more than four turns late starts a new grid. `fps = 50` hooks nothing; `auto` is 50 until `om_pace_set_auto(hz)` is called. `[display] pace_log = on` writes
the real pace to the log every 10 seconds.

## Evidence (2026-12-23, wine)
Same input at the same time, 20 ms against 5 ms per turn (4 times the turns), with and without `pace.c` at `fps = 200`. One scenario each, unless noted.

| measured | 20 ms | 5 ms | 5 ms, `pace.c` |
|---|---|---|---|
| `rd-views-survey` at 40 s, same tick: words of towns, businesses, offices, merchants, ships, convoys that differ (61,268) | - | **0** | **0** |
| the same at 20, 60, 72 s: the tick itself | 0x..915d, 928c, 92de | 915c, 9284, 92d7 | as 5 ms |
| creatures in town at 40 s, without spray | 148 | 147 | 147 |
| `rd-battle-manual` at 100 s: world tick; place of three ships in the battle | same | within 0.45 px | as 5 ms |
| `rd-town-hall`, 53 to 55 s: figures started (`ui_picture_start_anim@0x466490`) | 370 | **1,369** | 337 |
| town, mouse at the edge for 1 s, then two more edges: end position | 2261, 714 | 2261, 714 | 2261, 714 |
| .. size of a jump | 68 px | 68 px | 34 px |

- The tick lags by up to 8 of 300 at the high rate under fast forward (2 ms per tick): the operation that advances the world is posted in one turn and done in the next, and the scenario switches the speed in between (the likely cause, not traced). The difference
  does not grow (8 at 60 s, 7 at 72 s).
- `fps = 50` with the loader inside `rd-views-survey`: random state and state hash equal the run without it, and 0 of 294,000 words behind the world's pointers differ.
- Spray differs by chance: 212, 272, 219 plumes at 20 ms, 300, 350, 276 at 5 ms, but 513 against 419 in the battle.
- Sea map, 10 s of scrolling to one side, formula run with the real hook: 60 / 120 / 144 / 240 turns give 15,800 / 15,200 / 15,680 / 15,200 px as is, 16,000 (within 3) with the hook; up and down 11,800 / 11,200 / 11,440 / 10,400
  against 12,000 (within 1). Not yet seen in a recorded game.
- The pacer alone, 5 s each on a machine with a load of 87 on 20 cores: 720 turns at 144 in 5,000.1 ms, 4,999 ms told to the game, 249 slices, off the grid by 1.65 ms rms, 20 ms of processor time; 1,200 at 240 in 5,003.9 ms.
- **Not measured:** the whole game at 144. In the hidden wine display GOG's wrapper presents 15 to 21 pictures a second in the main menu, with or without `pace.c`. That needs the new renderer, or Windows.
