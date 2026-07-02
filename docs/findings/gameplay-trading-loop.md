# Finding: The core trading gameplay loop (manual + strategy-guide research)

> Last revised: 2026-07-02 (initial — research pass for the M3 gameplay-trace
> campaign).
> Sources: the official Patrician 3 manual (Steam CDN PDF, 64 pp — hotkey
> appendix §17.1, quick-start §4.2–4.3, trade §8), the Steam guides
> "A Guide to Trading in Patrician III" (id 275838607) and "Patrician III —
> How to start" (id 463659359), patrician3.fandom.com "Newbie Aid".
> Purpose: ground the **incremental gameplay trace** (extend
> `traces/new_game.seg.jsonl` past INGAME) in what the game actually asks the
> player to do, so each trace increment exercises a real, meaningful engine
> subsystem. Ship combat is deliberately OUT of scope (skippable gameplay;
> user decision 2026-07-02).

## The loop (what a player does, in engine-relevant terms)

1. **Start in town view** (home town, default Lübeck; the new game from our
   canon trace starts here = the INGAME@339 anchor). One snaikka is moored
   in port.
2. **Select the ship** (left-click on it; F6 opens the ship list; TAB cycles
   + centres own ships). With no ship selected, trade goes against your
   trading office — and you have none at game start, so an **error message**
   window is the no-ship/no-office path.
3. **Open the trade window**: left-click the **dock crane** in town view, or
   **Space bar** ("Open trade window", hotkey appendix). If the town hosts
   your trading office too, a **selection window** first asks town-trade vs
   office-transfer.
4. **Trade window**: list of ~20 goods; per-good town stock + buy/sell price
   (per load = 10 barrels / per barrel); right column = goods aboard the
   selected ship + your average purchase price; bottom row sets the
   **quantity per click** (hotkeys 1/2/3/4 select the units; "Max." = all).
   Clicking a good's **price button** executes one buy/sell of that quantity;
   money moves immediately; each unit bought raises the town price, each unit
   sold lowers it (live price feedback).
5. **Leave town** (**F8**, toolbar button, or the mini-sea-map click) → the
   **sea map** (whole Hansa region; ships, storms, pirates visible).
6. **Send the ship**: with the ship selected, **right-click a town** on the
   sea map (or mini-map) → ship sails there and calls at the port;
   right-click open water → sail-to-position-and-wait. Travel takes game
   days (the worldtick domain: `src/ships.c` movement/wear, storms).
7. **Arrive** → entering the destination via the sea-map **town button**
   (needs own ship or office there); the trade window opens directly when
   the anchored ship trades (manual: right-click flow "trading window opens
   (if selected ship is at anchor)"). Sell high, buy the local produce,
   repeat from 5.

Economically the guides converge: buy the **high-profit goods** (iron goods,
furs/skins, cloth, leather, wine, train oil, beer) in producer towns (e.g.
Lübeck iron goods, Riga/Reval skins, Stettin beer), sell in non-producers;
stay within one basin (east: Lübeck–Rostock–Stettin–Gdansk–Riga–Reval).
Later mechanics (not needed for the first trace arcs): tavern (hire captain
→ enables **auto-trade routes**, up to 10 towns with per-town goods+price
rules), town hall notices, trading office + manager, building production,
guild, church, loans.

## Hotkey appendix (§17.1) — the trace-authoring vocabulary

Keyboard (town view + sea map):

| key | action |
|-----|--------|
| `Pause` | stop time |
| `+` / `-` | game speed faster / slower |
| `ESC` | close window; Options menu when nothing open |
| arrow keys | scroll the main view |
| `F5` | toggle mini-map |
| `F6` | ship list |
| `F7` | news menu |
| `F8` | leave town (town → sea map) |
| `F12` | fast forward |
| `Space` | **open trade window** |
| `1` `2` `3` `4` | units-per-click in the trade window |
| `TAB` | switch + centre own ships |
| `Del` | delete selected message |

(The sea-battle block — Space/Num-0 fire, PgUp/PgDn sails, Ins seize,
Del loot, Pos1 escape, End white-flag — recorded for completeness; combat is
out of scope.)

Mouse:

| gesture | action |
|---------|--------|
| L-click own ship | select (drag square = multi; +Ctrl adds) |
| L-click other ship / facility / town house | info window |
| L-click water | deselect |
| L-click **action building** | enter building (market hall, tavern, town hall, church, shipyard, guild…) |
| L-click **dock crane** | trade window (ship↔town, or office↔town if no ship selected) |
| L-click citizens | reputation gossip |
| L-click town button (sea map) | enter town (own ship/office there) else town info |
| R-click (any window open) | close window |
| R-click town (sea map) | selected ship sails there + calls at port |
| R-click position (sea map) | ship sails there and waits |
| R-click enemy ship | attack (out of scope) |
| R-click own convoy/ship | transfer window |

## Trade-window mechanics worth porting faithfully (§4.3.1, §8.1.4)

- Two units: **load = 10 barrels**; snaikka ≈ 15 loads. Capacity gate: a buy
  silently no-ops if the ship lacks hold space or the player lacks money
  (manual FAQ calls this out — the "nothing happens" case is engine behavior,
  not a bug).
- Price dynamics are **per-transaction**: town stock down → price up, and the
  displayed unit price for an N-per-click setting is the *average* over the N
  (manual: "when you set a large number of items per transaction the average
  price sinks").
- Right margin shows **your average purchase price** per good — state carried
  on the ship/office cargo record.
- Buy/sell differential < 10% ⇒ goods plentiful; the differential is the
  player's arbitrage signal (needs the town supply/demand model).

## Trace-increment plan (the campaign this doc serves)

Each increment: (a) append authored rows to a **copy** of the canon segtrace
(`traces/trade_loop.seg.jsonl`; never mutate `new_game.seg.jsonl` — it's the
proven INGAME@339 fixture), (b) replay against retail, capture frames,
verify the expected screen visually, (c) RE the input→screen path it
exercised, (d) port, (e) commit. In loop order:

1. **Space at INGAME** → trade window (or the ship-selection prerequisite —
   the capture will tell us which; even the error window is a portable UI).
2. Trade-window interaction: `1`-key units, one **buy** click on a good
   (needs the goods/price model — the missing town/merchant data models from
   STATUS are exactly this).
3. **ESC** close → back to town view.
4. **F8** → sea map (a whole new main-view renderer; big arc).
5. **Right-click a nearby town** (Rostock?) + **F12/`+`** fast-forward →
   at-sea ticks (exercises `src/ships.c` live: movement, wear, possibly a
   storm), arrival at the destination port.
6. Destination trade: sell the cargo (round-trips the price model).
7. Later arcs: F5/F6/F7 panel widgets, tavern captain hire, auto-trade route
   (the `0x6dd728` trade-route pool from pm95), office build.

Keyboard replay note: keys go through the same message-map path as the
mouse (`WM_KEYDOWN`/`WM_KEYUP` via `DispatchMessageA` — engine reads
modifiers only via `GetKeyState`, findings/input-trace.md), so authored
`WM_KEYDOWN(VK_SPACE)` rows replay through the existing segtrace machinery
unchanged.
