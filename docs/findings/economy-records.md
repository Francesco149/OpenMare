# Economy records and rules: towns, merchants, offices, and what the game does with them

The records of `Patrician3.exe` (ImageBase `0x00400000`), their accessors, and the rules of trade, politics, buildings
and missions. Established from the disassembly; the numbers marked "measured" were read from the running game.

See also [`game-world-tick.md`](game-world-tick.md) (when each routine runs, the scheduler table),
[`trade-window.md`](trade-window.md) (the transaction), [`weather-season.md`](weather-season.md),
[`engine-actions.md`](engine-actions.md) (operations). Full layouts with every field: `kb/types.h`.

## Records

### `GAME_WORLD` (`0x006DE4A0`): the arrays

| off | meaning |
|---|---|
| `+0x08` | u16 `office_count`: allocated offices, the end marker of the office chains |
| `+0x0a` | u16 `merchant_count`; a merchant id at or above it means "none" or a citizen |
| `+0x10` | town count |
| `+0x68` | towns, stride `0x9f8` (the global `0x6de508`) |
| `+0x70` | businesses (production records), 20 bytes each |
| `+0x74` | offices, stride `0x44c`, grown as needed |
| `+0x78` | merchants, stride `0x650` |
| `+0x7e` | u16 head of the free office slots |
| `+0x8c` | u8 difficulty (the `+1` in the church pool cap) |
| `+0x8d` / `+0x8e` | the Alderman (merchant id, or a citizen placeholder) / his town |
| `+0x90` | 7 town-hall notices |
| `+0xe8`, `+0xb10` | news delay and Mediterranean towns ([game-world-tick.md](game-world-tick.md)) |

The goods array common to towns and offices (`storage_t`, first member of both): `+0x4` stock[24] (200 units per
barrel, 2000 per load), `+0x64` daily business consumption[24], `+0xc4` daily production[24], `+0x124` six ship-weapon
stocks in weight units (1000 light, 2000 heavy), `+0x2bc` cutlasses.

### Town record

| off | meaning |
|---|---|
| `+0x2c0` / `+0x2c1` | own index / map site |
| `+0x2c6` | u16 daily rate used for office charges |
| `+0x2c8` | status flags, below |
| `+0x2d0` | tick of the last feast with two or more goods |
| `+0x2d4` | population (the top bar); `+0x2d8` / `+0x2dc` / `+0x2e0` / `+0x2e4` rich / wealthy / poor / beggars |
| `+0x300`, `+0x302`, `+0x304` | mood of the rich, wealthy, poor |
| `+0x4f0 + 16*good` | four rising stock thresholds of the price curve |
| `+0x6d4..+0x6e7` | the four named citizens: name numbers, `+0x6dc` who bribed each, `+0x6e4` rank |
| `+0x6f0` | good with a 15 % surcharge (also the good of a boycott), `0xff` none |
| `+0x6f1` | mayor; an index at or above `merchant_count` is a citizen |
| `+0x6f3` | times the same mayor was re-elected in a row |
| `+0x6f8` | head tax in percent |
| `+0x700` | coffers; `+0x704` eleven ledger lines of this month (0..4 income, 5..10 expense), `+0x730` of last month |
| `+0x75c` | building entries, below; `+0x760` free head, `+0x762` town buildings, `+0x764` houses of types 31 / 47, `+0x766` wall pieces under construction, `+0x768` walls and towers, `+0x776` capacity of the array |
| `+0x76c` | which town buildings exist; `0x100` = the town trades |
| `+0x784` | head of the office chain |
| `+0x788` | u8 tower count |
| `+0x794` | church: `+0` donation pool, `+4` extension funds, `+8` day counter, `+0xf` level 0..3 |
| `+0x7a4` | site map (`town_map_t`); the tile pointer at `+0x80c` |
| `+0x810..+0x82b` | shipyard: experience, this week's work, quality, three ship lists, levels per type at `+0x824` |
| `+0x82c..+0x83f` | tavern, below; `+0x830` two contract slots |
| `+0x840 + 16*type` | 21 business kinds; u16 `+8` of each = productivity (1024 = normal) |
| `+0x990` / `+0x994` | pay of the patrol ship / the ship |
| `+0x996` | citizens arrived since the last statistics entry |
| `+0x998` / `+0x99c` / `+0x9a0` | militia on duty[4] / in training[4] / authorised |
| `+0x9a2` | scheduler index of the open auction, `0xffff` none |
| `+0x9b4` | list of production modifiers |
| `+0x9b8..+0x9c4` | harbour ice ([weather-season.md](weather-season.md)) |
| `+0x9c6` | six loan slots |

### Town status flags and sieges

`town+0x2c8`:

| bit | meaning | bit | meaning |
|---|---|---|---|
| `0x08` | plague | `0x400` | boycott |
| `0x10` | under siege | `0x800` | pirates |
| `0x40` | may be a home town (a Hanse town) | `0x1000` | famine |
| `0x80` | has a guild | `0x8000` | fire |
| `0xe0` (any) | has a council | `0x10000` | weapons needed |
| `0x200` | harbour blockaded | `0x4000000` | port frozen |

Bits 18..22 hold the good the town asks for. The town routine also sets bit 1 in December to February. The sea-map
icons show a delayed copy of the word (`presence_town_flags@0x535300`).

### Merchant record

| off | meaning |
|---|---|
| `+0x000` | gold (capped at 999,999,999 after a world advance) |
| `+0x008` | AI flags, 0 for a human |
| `+0x00a` / `+0x00c` / `+0x00e` | first letter / first office / first ship |
| `+0x014` / `+0x015` | title points, the high byte read as a title level |
| `+0x016` | notoriety from crimes |
| `+0x019` | home town |
| `+0x01c` / `+0x01d` | name numbers (bit 7 of the first = a woman's name) |
| `+0x022` | reliability for contracts |
| `+0x028` / `+0x02c` | spouse's birth tick / wedding tick (`0xffffffff` single) |
| `+0x030` / `+0x031` | spouse name / spouse's home town (`0xff` single) |
| `+0x034` / `+0x036` | first child (person index) / number of children |
| `+0x037` | Alderman-candidate counter |
| `+0x0e1` | pirate hideout found, `0xff` none |
| `+0x0e8` | first-name text pointer |
| `+0x118` | stands as mayor |
| `+0x11c + 12*town` | reputation parts: **stable** `+0x11c`, **social** `+0x120`, **favour** (trade) `+0x124` |
| `+0x2fc + 4*town` | reputation, rebuilt daily; `+0x3c4` yesterday's |
| `+0x39c + town` | social rank per town |
| `+0x464` | factor for reputation gains (difficulty) |
| `+0x468` | guild membership, one bit per town |
| `+0x46c` | company value, rebuilt daily |
| `+0x478` | fleet size |
| `+0x480`, `+0x488`, `+0x490` | this week's wages, rent, ship costs |
| `+0x498` | open debt, rebuilt each day (`0x4d9080`) |
| `+0x49c` / `+0x4a0` | goods **sold** / **bought** by hand, in gold |
| `+0x4b0` / `+0x4b4` | goods sold / bought by managers, routes and expeditions |
| `+0x4bc` | miscellaneous spending this week |
| `+0x4c8` | freight from foreign ships and Prince deliveries |
| `+0x608` | towns where he may not trade (jail), one bit per town |

### Office record

| off | meaning |
|---|---|
| `+0x000` | u16: 1 after a producer was short of inputs |
| `+0x004..+0x2bc` | goods and weapons (`storage_t`) |
| `+0x2c0` | tick of the foundation |
| `+0x2c4` / `+0x2c6` | owner (`0xffff` = free) / town |
| `+0x2c8` / `+0x2ca` | next office of the merchant (or free list) / next office in the town |
| `+0x2cc` / `+0x2ce` / `+0x2d0` | first business / first business building / first house |
| `+0x2d2` / `+0x2d4` | business buildings / houses |
| `+0x2d6` | automation flags: bit 0 administrator orders, bits 1 and 4 AI trade |
| `+0x2de` | u16[3] staff of three kinds |
| `+0x2ec` | storage capacity in loads (0 while being built; 50 loads when ready) |
| `+0x2f2` | administrator (person index in `g_ships`) |
| `+0x2f4 + 4*good` | manager price limit, the sign is the action |
| `+0x354 + 4*good` | manager target stock |
| `+0x3b4` | goods whose minimum store is kept from automatic trade ships, bit per good |
| `+0x3b8 + 4*good` | f32 average purchase price |
| `+0x420` | manager's balance this week |
| `+0x438` | property tax of this week (`+0x43c` last week; `rent` / `rent_last` in `types.h`) |

### Buildings and businesses

A **building entry** (`town+0x75c`, 8 bytes): `+0` row, `+1` column, `+2` owner (`0xff` / `0xfe` town), `+3` type, `+4`
u16 next, `+6` construction left (5 a day; a house starts at 50), `+7` variant. A destroyed entry is all `0xff` and
goes to the free chain.

A **business** (production record, `GAME_WORLD+0x70`, 20 bytes, one per office and kind): `+0` productivity
(x1024), `+4` workers, `+6` kind, `+7` town, `+8` next, `+0xa` workers that fit in the finished buildings, `+0xc` in
all buildings, `+0x10` f32 load (the panel's percentage).

### Tavern and people

| town byte | who | values |
|---|---|---|
| `+0x82c` | informer | id 0..19 present, `0xff` none (20 informers over the towns) |
| `+0x83c` | burglar | `0xff` present, the merchant while talking, 0 none |
| `+0x83d` | weapons dealer | `0xff` present |
| `+0x83e` | trader | `0xff`, merchant, 0 after the deal |
| `+0x83f` | traveller | `0xff`, merchant |

`+0x834` traveller destination, `+0x836` pay, `+0x838` deadline. Captains and pirates are persons on the list
`+0x82e`. The person pool `g_ships` holds 16-byte records, used for captains and children alike.

### Scheduler records (`g_sched`, `0x6dd73c`)

24 bytes: `+0` due tick, `+4` next, `+6` type, `+8` payload. The type table is in
[game-world-tick.md](game-world-tick.md). Offsets below count from the start of the record.

| type | fields |
|---|---|
| 1 debt | `+8` amount to repay, `+12` taken tick, `+16` lender (at or above the merchant count = the town's lender), `+17` borrower (same = a citizen), `+18` interest per mille a week, `+19` weeks, `+20` town. A repaid loan sets the borrower to `0xff` |
| 2 election | `+8` day of year, `+14` town, `+15` day, `+16` month |
| 5 trial | `+8` accused, `+9` crime town, `+11` court town, crime, stage, two random rolls at `+18` / `+20` |
| 10 / 54 auction | `+8` ship or building, `+14` price / high bid, `+16` step, `+20` phase, `+21` town, `+22` invited mask, `+23` bidder |
| 17 contract | `+8` town, `+9` good, `+10` / `+11` broker name, `+12` deadline, `+16` loads left, `+18` total, `+20` price per load, `+22` taker, `+23` kind (0 price guarantee, 1 bonus) |
| 27 script job | `+8` script, `+12` variables (heap), `+16` script id, `+20` program counter |
| 32 Diet | `+8` four candidates, `+12` votes, `+16` uncast, `+20` voters, `+22` merchant seats, `+23` town |
| 33 Hanse Day | `+8` town, `+9` offender, `+10` kind, `+11` advice, `+14` measure, `+15` bribed seats, `+16..+19` votes, `+22` human voters |
| 46 council motion | `+8` gold, `+12` town, `+13` kind (0 extra tax, 1 walls, 2 military, 3 head tax), `+14..+18` yes / no to cast, yes / no / abstain cast, `+19` human councillors to vote, `+20` new rate, `+21` flag, `+22` proposer |
| 48 town event | `+8` event tick, `+12` advice, `+18` offender town, `+19` kind |
| 50 Alderman mission | `+8` deadline, `+12` kind, `+13` taker (`0xff` open), `+14` age, `+15` accepted, `+16..` per kind |

### Other tables

- **Town-hall notices**, `0x6de530`, 7 records of 12 bytes: `+0` town, `+1` good, `+2` kind, `+3` loads, `+4` deadline,
  `+8` price per load (u16). An eighth slot on screen is the Prince's decree.
- **Trade routes**, pool `0x6dd72c`, stride `0xdc`: per good an s32 limit at `+0x1c` whose sign is the action
  (0 none, `< 0` buy at most, `> 0` sell at least) and an amount at `+0x7c`; priorities from `+4`.
- **Prince / town side record**, `*0x6df270 + 4132*town`: `+4` town, `+8` siege, `+0x1010` the four goods he wants,
  `+0x1018` mood countdown (at most `0x4fff`), `+0x101b` weeks to his next purchase, `+0x101c` delivery agreements,
  `+0x1020` overland routes.
- **Delivery agreement** (12 bytes): good, deliveries left (6), deliveries made (`0xff` = skip the first date),
  merchant, u16 amount, u16 price, next.
- **Letters**: 16-byte records in the pool `0x6dd730`, chained from `merchant+0xa`: day, month, year, code, town, next,
  data.
- **Sites**: 40 town sites of 52 bytes at `0x6ddbb0` (x, y, region at `+0x10`).

## Accessors

- `merchant_at@0x5303c0(id)`: `merchants + id*0x650`, no bounds check (quirk #61).
- A town is `towns + id*0x9f8`, computed inline.
- `office_find@0x5308a0(town, merchant, create)`: offices are one linked chain per town, from `town+0x784` through
  `office+0x2ca`, ending at the first index `>= office_count`; returns the one with `office+0x2c4 == merchant`, at most
  one per merchant and town. With `create` set and none found it allocates one (grows the array, takes the free list,
  adds the minimap marker). `office_ctor@0x4febb0` = `storage_init@0x52de70` + `office_reset@0x4febd0` (quirk #89).

## The tick, in order

Which routine touches which record when: [game-world-tick.md](game-world-tick.md). The ones this file describes:

1. Every day, office charges, weekly books and monthly town accounts (day start).
2. `merchant_daily@0x4f7bb0` for each merchant: company value, reliability, reputation; the rank review on the 1st.
3. `town_daily_update@0x51ba10` for each town: consumption, production, managers (`office_daily@0x4fff20`), population,
   prices. Town N (N < 32) runs at `tick % 256 == 8N + 7` (Luebeck, town 9: 79).
4. The scheduler: everything with a date.

## Formulas and rules

### Trade and reputation

- Prices fall with the quantity sold and rise with the quantity bought; the window quotes the average over the selected
  quantity.
- **Favour** (trade): a sale raises it while the town's stock is below the good's first price threshold T1; a purchase
  lowers it only while the stock is below T1 / 2. Selling shortages is worth the most, and buying and selling the same
  goods with the stock between the two marks gains. It has no cap.
- **Reputation** (`merchant_daily`, once a day) = fleet (capacity / 100,000, at most 5) + company value * 1e-5 (at most
  5, times `+0x464`) + 1 for the patrol ship in that town + office staff * 0.003 (weights 1.0, 0.62, 0.42, `0x672df0`) +
  0.01 per building value + a bonus in the spouse's town + stable + social + favour. Social and favour lose 1 % a day;
  stable does not decay. Children add nothing.
- **Stable** rises with building orders (`town_build@0x521900`): hospital or chapel +1.0 while the population calls for
  it, school or mint +1.0, well +0.1.
- **Social** rises with:
  - a church donation: `amount * 0.0003 / (difficulty + 1) * factor` (`merchant_church_donation@0x4f8af0`). The pool
    `town+0x794` is capped at `12000 * (difficulty + 1) - 1` and drains 100 a day; only the part that fits counts,
    although all the money is taken. Filling the extension fund (20,000 at level 0) gave +6.0 (measured);
  - a bath-house bribe: `min(amount * 1e-4, 3)`, once per citizen;
  - a feast (below);
  - granting a loan: `(4 - rate level) * amount * 1.25e-5 * factor` at the grant (`0x4f8fe0`);
  - feeding the poor from office stock: the goods' sale price * 0.0003 (nothing for very small amounts).
- **Mayor's penalty**: taking gold from the coffers (see [game-world-tick.md](game-world-tick.md), mayor standing
  decay).

### Company value (`merchant+0x46c`)

Money + loans granted - loans taken (repayment sums, `0x4d9080`) + for every ship not in status 14 or 17 its cargo at
base price (table `0x673a18`) and `ship_get_value@0x52a7d0` (build value * hp / max) + for every office `0x500330`
(23,202 away from home, plus `0x51f220` per building of both chains, plus goods at base price). Buildings count at
cost. A granted loan counts its whole repayment at once.

### The monthly rank review; the Prince at the gate

`merchant_review_rank@0x4f75f0`, run for the home town on the 1st. One step per review.

| step | reputation | company value | guild |
|---|---|---|---|
| 0 to 1 | 7 | 100,000 | |
| 1 to 2 | 12 | 200,000 | |
| 2 to 3 | 20 | 300,000 | yes |
| 3 to 4 | 40 | 500,000 | yes |
| 4 to 5 | 60 | 900,000 | yes |

- There is no demotion for low reputation or value. Before the steps, the Alderman gets rank 7 in every town and a
  town's mayor rank 6. A former mayor drops 6 to 5; a former Alderman drops 7 to 5, or to 2 without the town's guild.
- A failed step because of value (home town, human) sends the rank letter once per level (`0x4f7510`).
- It identifies "self" by the owner of the merchant's first office, so a merchant without an office is compared as
  merchant 0.
- **The Prince** (town gate): presents (mayor), goods for sale, delivery agreements, loan (rank Patrician). Selling to
  him raises the mood countdown.

### Elections

- A town with an election record (type 2) votes once a year, then re-arms a year later at tick `0xfa`.
- **Candidates** (`town_mayor_candidates@0x528cf0`): standing (`+0x118`), in the town's guild, home town = the town,
  home rank at least 5. Score = the integer part of his reputation there. A top-four list starts with citizen
  placeholders `0xfc`..`0xff` scored 80, 70, 65, 59; a merchant enters only by beating one strictly.

### The mayor election

`town_mayor_election@0x528e60`. With no merchant listed, the placeholders get up to 31 points of noise and `0xfc`
always wins. Otherwise 120 votes: each bribed councillor naming a listed candidate gives him 3 and leaves the slot
empty; the rest is shared in proportion to score (integer division). Most votes wins, a tie goes to the earlier entry.
The winner is stored in `+0x6f1`, both the old and new mayor get a rank review, and `+0x6f3` counts re-elections. So a
merchant wins against the four citizens from reputation 81 without bribes, 75 with one, 67 with two, 60 with three. Op `0x46` can also seat a merchant
of home rank 5 or more while the post is vacant.

As mayor: the town coffers (give and take), one troop unit and tower orders, presents to the Prince, and motions.

### Toward Alderman

- `merchant+0x37` is the candidate counter. The review of a mayor sends the Hanse letter and sets it to 1 when
  `merchant_hanse_score@0x4f73d0 >= 120` (byte `0x6737b8`).
- The score is `2 * (rep[town 0] - stable[0] - favour[0] - social[0])` plus favour of all towns, plus stable and social
  of the towns with flags `& 0xc0`. The bracket is what `merchant_daily@0x4f7bb0` gives equally to every town (company
  value and ship capacity, times the difficulty factor) plus a local bonus (workers, spouse, patrol ship). The index is
  fixed at 0, so the first town's local bonus counts twice and the home town's not at all (quirk #111).

### The Diet = the Alderman election

Scheduler type 32, `0x4dbbd0`, the only writer of the Alderman byte. The phase is the low byte of the due tick.

- **Candidates** (`diet_candidates@0x529700`, four): the sitting Alderman's town first, then Hanse towns with a citizen
  mayor by population, then merchants with `+0x37 >= 4` whose home is a Hanse town, scored by the Hanse score. A citizen
  town counts 200, so a merchant needs more than that.
- **Votes**: 38. Human councillors with home rank 4 or more have 1, 2 (rank 6) or 3 (rank 7); merchant-held town seats
  vote too; the rest is shared among the candidates by weight. AI merchants do not vote. There is no vote dialog.
- **Result**: most votes. A town candidate makes its **current** mayor Alderman; if that is a merchant in a
  citizen-mayor slot the old one can stay. All council bribes are cleared, ranks are reviewed, and the record re-arms a
  year on (+93,440) with the new Alderman's town as the venue.
- Hanseatic info lists the four, and a fifth line for a qualified player who was not picked.

### Alderman missions

- Offers are type-50 records made by `alderman_offers_refresh@0x5326e0` (at the Hanse letter and when the Alderman's
  office is opened). One mission at a time per merchant (`0x4ec694`). Accept (op `0x4b`) needs `+0x37 != 0` and runs the
  set-up `0x4ebf54` once.
- An open offer ages 2 per 512 ticks; at 63 the lowest AI merchant with `0 < +0x37 < 4` takes it, or it is dropped.
- A success (`0x4ec354`) adds 1 to `+0x37` (2 for founding a town), with a letter but no money or reputation.
- A failure costs 1.0 stable reputation in every town with `+0x2c8 & 0xc0`, sends a letter, and keeps the office
  blocked for about four more weeks. A failed overland route is offered again.

| kind | task | terms |
|---|---|---|
| 0 | found a town | offered while there are fewer than 26 towns; deadline this month + 25 |
| 1 | overland route | deadline from the route table `0x672bf8` (days = d + d/2 + 20; d = 155 for other pairs); both towns get `+0x76c` bit `0x8000` |
| 2 | hunt a pirate | 30 days |
| 3 | destroy a hideout | 30 days from Accept |
| 4 | make a town prosper | one year; target population + 2000, rounded down to hundreds; checked every `0x700` ticks |

- **Overland route**: every 384 ticks one round is taken from the stock (3, 4, 1, 2 of timber, bricks, iron goods,
  hemp, bytes `0x672bf0`; 130 rounds for Cologne to Bremen). Goods are delivered at the town gate and drawn from all own
  ships in that town. A round the stock cannot cover costs nothing. If the stock covers all remaining rounds, the
  deadline is extended, so only the total matters. At 0 rounds a barn (type `0x27`) is built in both towns; success when
  both stand.
- **Pirate hunt**: sinking or boarding the named pirate both count (`0x4ec864`), if the captain still matches. The
  tavern informer names the waters.
- **Hideout**: a ship of the taker within distance² 200 discovers it (the reserve is topped up, `0x5144a0`). A sailing
  ship at distance 0 starts the battle against a defending convoy refitted to weapon strength
  `20 * type * (level + 1) + 50`. Success only when no fleet ship survives and no tower has less than 200 damage; fled
  ships do not block it, and the reserve keeps its hit points and crew between battles. The winner gets the loot.
  Boarding strength is crew + min(crew, cutlasses).
- **Founding a town**: Accept wakes the town at once on a free site (the one farthest from existing towns in the chosen
  region), with 38 people and businesses for three goods. The game picks the goods the Hanse lacks most and then reads
  the mask one place off, so each wish becomes the next business in the list (quirk #127). It succeeds when the town has 1000 people and
  its wall, which sets `+0x76c` bit `0x100` (`sched_run_town_growth@0x4ea0d4`); before that bit every price there is 0.
- The Alderman's name (`0x5333c0`): a citizen's comes from a placeholder slot of his town.

### Town events and Hanse Days

The Alderman's powers: the office, Hanse Days, weapons.

- **Town events** (type 48): kinds 0 export tax, 1 extra tax, 2 / 5 pirates despatched, 4 coffers plundered, 6 offices
  plundered. A human Alderman is reminded for 20 days, then loses 1.5 standing in every Hanse town unless the advice is
  "no action" (6) or the kind is 5 or 6. A citizen or AI Alderman calls a Hanse Day himself the next day.
- **Advice** (`+12`): 0 pirate fleet, 1 blockade, 2 boycott, 3 large fine, 4 moderate, 5 small, 6 no action. No writer
  ever advises 0, and a blockade is advised only after an extra tax of 200,000 or more in a town outside the Hanse, so
  the pirate-fleet measure (type 52) is not reachable in play.
- **Vote** (op 74, type 33, due 14 days later): AI votes = 38 - merchant seats - human rank votes; the "no" share is
  `(2*advice - 2*measure + 7 + (sum of towns + 4) mod 5) / 16`. Human votes and bribed seats go to yes. A tie fails.
- **Measures**: fine 80,000 / 120,000 / 160,000 (at most the offender's coffers), shared among the other towns; or the
  record becomes type 35 / 36 / 52.
- **Boycott and blockade** (`0x4e09d4`): boycott sets town flag `0x400`, blockade also `0x200`. A convoy is raised
  (`convoy_raise_hanse_fleet@0x50ac40`). Chosen humans must join; who does not loses 3.0 standing in every Hanse town and
  60 reliability (`merchant_break_measure@0x4f8ca0`). It ends by time or when the poor's mood (`+0x304`) falls below -10
  (boycott) or -20 (blockade). A ship that docks against a boycott is tried for smuggling.
- **Weapons**: ship weapons need your own office in the town; hand weapons need you to be its mayor, or Alderman with an
  office there.

### Extra tax and trials

- **Extra tax T** (type 49): each office owner pays `(T/2)/n + (T/2) * w / W` (w = buildings + houses + 1); what he
  cannot pay becomes forced loans. An outside payer in a non-Hanse trading town raises a type-48 event (advice
  `5 - T / 50,000`, at 200,000 and more: blockade).
- **Trial** (type 5): a verdict 8..15 days after the charge. The accused's bought council seats in the court town
  decide: 2 seats acquit, 1 acquits unless a roll exceeds 20,000. Conviction costs standing and a fine of
  `500 * (max(value, 5000) * t / 500,000 + 1)` (t = a term by crime), charged as a debt; the worst crime jails him
  (`+0x608`) for `7*t` days.

### Loans and debts

- **Offers**: three loan offers and three applicants per town (`+0x9c6`, stride 6: term in weeks, amount, name), rolled
  by the desk task (type 25). The lender offers `50 * ((base + value / 500) / 50)` at
  `3000 / sqrt(weeks * amount) + 15 - rank / 3` per mille a week, compounded; refused on a bad payment history or too
  much debt.
- **Granting**: the same record with the player as lender; the whole repayment comes on the due day. Rate levels 0..4:
  `int((8 + level) * (300 / sqrt(weeks * amount) + 1.2))` per mille a week.
- **Default is decided at the grant** (`0x51d270`): with repayment R above `L = 5000 * (class + 1)` it rolls
  `(rand() & 0x3ff) < 75 * ((R - L + 1250) / 1250)`; a hit is stored in the low byte of the record's taken tick. On the
  due day the lender may wait, release (reputation + R * 5e-5) or impound (reputation - R * 5e-5, the debt cut, and a
  ship seized if large).
- **Collection from a debtor** (`merchant_collect_debt@0x4f6570`): money, then his office in that town is emptied (goods
  sold at the current price), else the cargo of a docked ship, then the same at home. The rest is re-armed 10 days
  later, or dropped for an AI owing a town.

### Church, feast, bath house

- **Feast** (type 7): pct = clamp(reputation in the town + 39, 0, 99), guests = pct * population / 100. A good (grain 3,
  meat 2, fish 2, beer 2, honey 1, wine 2 per guest, `0x6734e8`) counts if `guests * factor` is in the office. What is
  then eaten is scaled by `clamp(pct * counted / 6, 2, 99)` % of the population (at least 5). Reputation by
  `counted / 2`; with two or more goods `town+0x2d0` is stamped.
- **Bribe** (op 66, refused op 67 costs 2.0): the four citizens appear with a 7 % roll each when the panel opens, and
  the roll is kept for a while. Accepted from `500 * (rand % 11 + 4k + 16)`, k from the home rank, doubled when another
  merchant holds the seat.

### Tavern offers

- A traveller appears about every 10 days in a random town; pay about distance * 256 * (32..46) / 40.
- Informers move about every 10 days. A tip costs about 220 and is text built from the current state.
- Side-room jobs (escort, smuggling, transport) are type-27 script records.
- **Smuggling**: offers of 4..43 loads, one week each. Caught with odds `max(space - cover, space/5) / (2*space)`, cover
  = barrel cargo in loads / 10 minus the packages. Success pays 150 a load and adds 32 notoriety; caught means a trial.

### The guild and auctions

- **Joining** costs a fee that grows with wealth (measured: 21,200 at about 15,000 of money and goods) and sets the
  town's bit in `+0x468`.
- A ship registered for auction has status 12. The auction is a type-10 record (building: type 54): the hall opens a day
  before, bids run on the day, the guild keeps 10 %. A building can be auctioned only by a member of that town's guild.
- Phases: 0 lot made, 1 wait, 2 hall open, 3 price (`0x4da860` / `0x4daf10`), 4..6 bids, 7 sale, 8 clean-up.
- About 1..3 town auctions a year are spawned (`sched_spawn_auctions@0x4dd400`).

### Town-hall notices and reliability

- Accept is refused while reliability (`+0x22`) is below 20. It drifts 1 a day toward `20 * home rank` (adjusted above
  rank 6, minus `+0x17`), so a Shopkeeper (rank 0) never gets a contract.
- An accepted contract is a type-17 record indexed from `town+0x830`. The broker is in the tavern (op `0x51` delivers).
- At the deadline, delivered in full: reliability +61 (cap 30,000), and a bonus pays `loads * price`. A bonus delivered
  in part: -66. A price guarantee pays each hand-over at once and gets +61 scaled by the share delivered. Unsold goods
  then enter the town's market one load a day.
- Convoy service and disbanding also change it (`0x4f9050`); a failed contract -60.

### The Prince and sieges

- **Mood**: falls daily (formula in [game-world-tick.md](game-world-tick.md)); goods, presents (`amount * 256 / 3125`,
  250,000 or more fills it) and weekly purchases raise it. At 0 a siege starts (op `0x8e`).
- **Delivery agreements** (op 138, run on the 8th and 22nd): 6 deliveries from the merchant's office in that town, paid
  `amount * price`; the mood rises by `amount (loads * 5) * 512 / 25`, and a missed delivery costs 410.
- **Siege**: a 0x650-byte record behind the side record; needs a walled town (`+0x76c` bit `0x100`) and buildings.
  Phases: approach, then fighting. Strengths: attackers 72/18/24/27/280 per unit of five kinds, defenders
  72/18/24/27 plus 432 or 1080 per defensive building. Attackers more than twice the defenders for half of the
  countdown take the town: coffers and goods are looted (`town_side_plunder@0x633db0`). Defenders more than three times
  the attackers end it. No letter is sent except to the home town's merchant or mayor.

### Town council

- A councillor's "Make offer" creates a type-46 motion (op `0x48`); a town without a council applies it directly.
- **Meeting** (`0x4e9a94`): 22 seats, minus bribed ones and the human councillors' weights (rank 4: 1, 5: 2, 6+: 3).
  The yes share depends on the kind: extra tax on population and amount, walls on their state, military on population
  (doubled under siege) and units, head tax on the distance from the current rate. Yes > no passes: extra tax (type 49),
  walls (`0x522b20`), +10 militia units authorised, or the new rate (`0x52a150`).
- Votes are cast any time on the meeting day. Casting gives 1 vote (rank 4 or less), 2 (5, 6) or 3 (7), so a mayor
  reserves 3 seats and casts 2.

### A term as Lord Mayor

- Ledger lines: 0, 1 taxes; 3 donations; 5 guard upkeep; 6 walls and towers; 9 withdrawals; 10 other (presents).
- A tower is paid from the coffers at the market's marginal prices; six weeks to build (type `0x30`..`0x33`).
- A militia unit needs weapons in the mayor's own office, 20 beggars and a free authorised place; one week of training.

### Production

- Once a day per business kind (`business_produce_day@0x4d3780`): full output is added to `office+0xc4`, input demand to
  `+0x64`; actual output is cut in proportion to the input in stock and `office+0x0` is set.
- At 30 workers, productivity 1024, per day: workshop 600 iron goods from 600 timber + 600 pig iron; iron smelter 1000
  pig iron; sawmill 4000 timber; cattle farm 500 meat + 200 leather from 145 salt + 40 timber; pitchmaker 200 pitch
  from 200 timber (units, 200 = a barrel).
- Productivity x1.03 / 1.06 / 1.10 at 3 / 6 / 9 buildings. Wages per day = `workers * byte_672a00[kind] / 3`. Weekly
  cost shown = `7 * (buildings * town+0x2c6 + wages)`.
- 30 workers per building (15 for pitchmaker and brickworks, `0x6729d0`). Workers are hired gradually. Office space
  does not limit production.

### The office administrator and routes

- Once a day inside the town routine (`office_manager_trade@0x4ff780`), goods 23 down to 0: buy up to the target while
  the price stays within the limit, sell down to it likewise. Buy price includes a skill factor `2 * (50 - b/43) / 100`;
  selling has none. Wage 10 a day.
- A route stop (`route_trade_at_stop@0x4d5200`): limit 0 means an office transfer by the sign of the amount; otherwise
  trade with the town at that limit. A locked minimum store (`+0x3b4`) is kept back (`0x500ec0`). In a convoy the lead's
  route drives all members.
- A route halts after a round in which nothing could be traded.

### Construction and population

- Town buildings set `+0x76c` bits: `0x1` market hall, `0x2` town hall, `0x4` weapon smith, `0x8` armoury, `0x10` wall
  complete; `0x100` trading town.
- Immigration is limited by buildings (`town_limit_immigration@0x51c0e0`): 400, 500 with the town hall, 1000 with the
  wall, more with further bits, unlimited with `0x200`. Beggars take free jobs.
- Immigrants (type 0): one record adds 12 people to a town; the next wave is sized by
  `40 * sum(town+0x328) - sum(town+0x1c)`, 10 days or more later, to one of the four towns nearest a map point.

### Marriage and children

- **Broker** (type 22): a single merchant with `min(value / 10,000, 30) + min(reputation, 30) >= 20`, adjusted by
  `+0x17`, and at least the threshold of the town. AI merchants never marry this way: the branch tests the address of a
  function, not its result (quirk #115). Fee 1000 * (3..8).
- The candidate letter gives 14 days. The wedding brings a dowry of 1..2 ships with cargo and a feast at home.
- **Children** (type 3 lottery, every 10 days): married, at least 279 days after the wedding and the last child, fewer
  than `name length % 3 + 2`.

### Plague and fire

- Plague (flag `0x8`): daily deaths of about population / 200 (type 28). No popup or letter, only the map icon.
- Fire (flag `0x8000`): a popup; destroyed buildings become free entries and their owners must rebuild.

### Periodic world steps

- **Every 10 days** (type 3, `0x4dda40`): trim the letters, `ships_scatter_captains@0x504970`, `0x4dcea0`; while
  merchants outnumber towns and not `one_player`, the traveller, informer and person steps (`0x4dc800`, `0x4dc6b0`,
  `0x4dcd90`, `0x5316e0`) and a three-phase counter (`0x4dca90`, `0x4dcbf0`); auctions in the first 10 days of a year;
  town events (`0x4dd530`, `0x4dd790`); the child lottery.
- **Shipyards** (type 6, weekly): `+0x810 += +0x814`, then `+0x814 = 0`; quality
  `+0x818 = f32(sum(ship values) / 2000 + week's work / 19,600) / 26 + old * 0.96153843`; the levels at `+0x824` step up
  at `2800 * word_673818[4*kind + level + 1]`.
- **Pirate spawner** (type 8): adds a captain or pirate to tavern lists at two rotating town cursors while there are too
  few of them.
- **Shortages** (type 34): refills 7 entries (town, good, price, amount, due) at `game_world+0x90`, the same block as the
  notices, from towns that ran out of one of goods {0, 3, 2, 11, 14, 1, 7, 8}, and rebuilds every town's u16
  out-of-stock mask at `+0x2c4`.
- **Town offences** (type 31, `sched_run_town_offence_start@0x4e0334`): picks a foreign town and its offence against
  the League: pirates against Hanseatic ships, a boycott or a 15 % export tax on one good (quirk #117). It creates a
  type-30 record, `sched_run_town_offence@0x4dfd44`: the pirate attacks a human's ship (letter 65), four captured ships
  earn 4,000 gold (letter 66, quirk #116), and in a boycott the player's office in the town is plundered (letter 67).
  These are not sieges (`siege_t`).
- **Demolition** (types 37, 38): progress starts at 100 (lower for a damaged building), falls 1 per 5 ticks below 50,
  else 51; at 0 the building is freed, or a type 50 / 51 one becomes a ruin (type 54).
- **Loan desks** (type 25) roll offers and applicants with operation 123, as fast as the operation queue allows.

### AI and scheduler housekeeping

- AI merchants: an own turn (type 4), office founding (type 42, at most 6, needs 40,000), ship orders (type 43), bids
  (type 45), buildings (type 44, its period rescaled by total population and the richest human).
- A raid on an office (type 15): caught means a trial; success takes up to 8 % of the money (at most 50,000, half to the
  client) and goods.
- A traveller's passage (type 16) pays in full on time, less when up to 4 days late.
