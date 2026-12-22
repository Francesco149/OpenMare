# Playbook: making money and climbing the ranks in Patrician 3 with `rd`

For a driver (DRIVER.md first) whose task needs money, ships, rank, or a long stretch of game time. The point of
playing well here is coverage: a rich, well-ranked save reaches the parts of the game a poor one never sees (council,
mayor, Alderman, expeditions, sieges with a fleet, auctions you can afford). Facts below are measured in retail unless
marked **[guide]** (`docs/reference/game-guide.md`, community sources).

## 1. The tools

| command | what it gives you |
|---|---|
| `rd market R` (= `me`) | money, every own ship (where, hold free, crew, hp, captain / AUTO / convoy), its cargo and **where that cargo sells best**, your offices' stock |
| `rd market R plan [--town T] [--to T ..] [--space BBL] [--money M]` | from the docked ship's town: the best cargo per destination, ranked by profit per day (out + a return cargo) |
| `rd market R best [--good G ..]` | per good: the cheapest town to buy, the dearest to sell, the spread, the distance |
| `rd market R prices [--town T ..] [--good G ..]` | a town's market: stock, level vs the price breakpoints, buy / sell price for one barrel or load |
| `rd market R dist` | the sea-distance matrix (crayer days per port call ≈ 0.3 + 0.75·d) |
| `rd trade R buy iron:42 wine:35` / `sell all` / `sell fish:max` / `plan Malmo` | clicks it in the OPEN trade window (any mode: buy = left column / `<`, sell = right / `>`), reports what moved |
| `rd pilot R --calls N` | **the autopilot**: every docked own ship (not on a route, not in a convoy, hp > ½) sells what beats its cost basis, picks the next town by profit per day, buys, sails; F12 until the next ship docks; popups logged and closed. ~2 s per port call |

The prices are retail's own formulas (`src/economy.c`, rhost-verified): `rd market` quotes equal the trade window's to the
gold. **They are a snapshot**: AI traders, consumption and imports move stocks daily. Malmö had no wine on 12 Jul (480 a
barrel); 60 barrels had arrived by the time a ship got there two days later. The planner therefore never prices a sale
above its marginal curve, and the pilot sells only above cost basis × (1 + margin) — goods that would sell at a loss stay
aboard and go to the next town that pays.

## 2. The money engine (measured 2026-11-16)

- **One crayer, rd pilot, from Lübeck 12 Jul 1345:** 30,000 → 6.5k cash + cargo 2 days later → **68,113 cash on 26 Jul**
  (six calls Stettin / Lübeck / Rostock / Torun). The short Western-Baltic hops (Lübeck, Rostock, Stettin, Gdansk, Torun,
  Malmö: d 1–3) pay best per day early on: each call earns 3–15k.
- **Two ships (rd-shipyard's end, 15k cash):** net worth 15k → ~53k in 11 days (the second ship parks while money is
  short, then sails as soon as the first ship's sales come in).
- **A driver playing this playbook from a new game (rd-fleet-build, 2026-11-16):** 30k on 12 Jul 1345 → **Councillor,
  7 ships, company value 1.04M, 642k cash on 1 Jan 1346**. Trader 1 Sep, Merchant 1 Oct, Travelling merchant 1 Nov,
  Councillor 1 Jan (reputation 41.25 vs 40 needed). The pilot's gain grew ~+3k/day (1 crayer) → +6k (2) → +9–12k (5–6).
  Its end: `save:e921011bae07` — start here for anything that needs a rich Councillor.

| 1st of | money | company value | reputation | rank |
|---|---|---|---|---|
| Sep 1345 | 115k | 189k | 15.8 | Trader |
| Oct | 243k | 343k | 20.2 | Merchant |
| Nov | 400k | 618k | 33.3 | Travelling merchant |
| Dec | 535k | 850k | 32.1 | — |
| Jan 1346 | 642k | 1,040k | 41.25 | Councillor |
- **Company value** (`company_value`, merchant +0x46c, rebuilt daily) = money + loans (+ repayment sums of loans you
  GRANTED, − of loans taken) + per ship its build value × hp% (snaikka 13.2k, crayer 26.9k, cog 24.3k, hulk 37.7k) +
  cargo × base price + offices (23.2k each away from home) + buildings at cost + office goods × base price
  (economy-records.md). Cargo counts at BASE price, not what it will fetch: a hold full of cheap-bought goods is worth
  little on the 1st of the month; sell before the review if the value is close to a threshold.

### The levers, in order
**Company value is easy, reputation is the gate.** Value adds at most +5 to reputation (value / 100k) and fleet capacity
at most +5; a trade-only player reached 1.5M value by month 10 [P3M/forum] while stuck below Councillor. Plan the
reputation from the start. Measured: the pilot alone took Lübeck reputation 1.3 → 2.4 in 11 days (Trader needs 7).

1. **Keep every ship moving with cargo** (`rd pilot`; `--home-bias` (default 0.3) weights up trips that sell what the
   home town is short of — the favour term). An idle ship earns nothing and costs crew wages.
2. **More hulls** — the main lever. Snaikkas (~12–14k) pay best per gold early; later ones come with a 190-barrel hold.
   Crayer ~23.5k, cog ~22.5k (1.6× a crayer's hold, but **no rivers**: Cologne, Torun, Novgorod, Riga — the pilot skips
   them for cogs / hulks). The yard takes **one order at a time** ("will be free on …") and delivers well before its
   promised date (real builds 35–50 % of nominal; the nominal time falls as the yard levels: crayer 106 → 47 days).
   **Materials, not money, gate orders**: pitch (snaikka 20, crayer 30, cog 40), cloth (crayer 5) — Execute greys out
   with the short material in red; the yard counts the office's stock and the cargo of your ships docked there. Run the
   pilot with `--reserve "Luebeck:pitch=40,cloth=5"` so it does not buy the yard's materials, or bring pitch in and move
   it ship → office (mode 1150,487). Crew: tavern Hire sailors (no fee; min snaikka 5, crayer 8, cog 10, hulk 12) — a
   delivered ship has 0 crew and the pilot cannot hire. Guild auctions are rare.
3. **Reputation, cheapest first** (home town; the formulas are p3modding's read of this exe [P3M, 1 source — verify in
   IDA before relying on a number]; "measured" = rhost):
   - **The favour pump — by far the cheapest (measured, rd-patrician-free: 41 → 70 in January for ~1.3k gold):** in the
     home market, buy 10 then sell 10 back of goods whose stock lies between T1/2 and T1 (salt, beer, wine in Lübeck):
     favour rises on a sale while the stock is below the first price threshold T1 and falls on a purchase only below
     T1/2, so each round nets +0.43 for ~53 gold. Buying 40 at once dips below T1/2 and loses favour.
     **Bigger rounds (rd-mayor):** the gain per cycle is N/T1 · w(g), w = Σ class population × W[g][c] / population
     (W at 0x672e10), so pick a good with a big w and stock ≈ T1 and pump in larger N: **timber in Lübeck** (w 3.33)
     `rd trade R buy timber:46` then `sell timber:46` = **+1.57 per cycle for ~100 gold** (favour 1.39 → 80.6 in two
     days). Lübeck's w: grain 3.94, fish / beer 3.50, timber 3.33, meat 2.71, whale oil 2.47, cloth 1.94, bricks 1.61.
     T1 = `s32(town + 16·g + 0x4f4)`, stock `s32(town + 4 + 4·g)`. Favour decays ×0.99 / day: pump just before the
     review / election it is for.
   - **Lord Mayor (rd-mayor):** the election `0x528e60` splits 120 votes by int(rep_home) against the placeholders (80,
     70, 65); each bath bribe of a listed candidate's citizen = +3 votes. No bribe: int(rep_home) ≥ 81; one bribe ≥ 75.
     Pump the week before the election day (Town info shows it).
   - **Church Extension** (church menu): 20,000 at level 0 = +6.0 (3.0 per 10k, the real church lever). A Church
     **Donation** only counts up to `12000 − pool` (pool `town+0x794`, drains 100 / day): the dialog takes 45.5k and
     keeps all of it, but only the pool's room counts — donate ≤ 2k at a time.
   - **Grant a loan at very LOW interest**: reputation + amount / 80,000 × {very low 4, low 3, normal 2, high 1, very
     high 0} [P3M; IDA `0x4f8fe0`: (4 − rate) × amount × 1.25e-5, credited at the grant — measured 19,913 → +0.996] — 80k at very low = +4. (At very HIGH interest the repayment sum counts as company value instead:
     measured, +0.7..+1.07 value per gold.) A borrower's safe repayment sum is 5k (Shopkeeper) .. 30k (Patrician);
     above it defaults get likely [P3M]. The repayment is capped at 65k.
   - **Church donation**: + 0.0003 per gold (measured); the dialog took up to 45.5k in Dec 1345 (500 per + click).
   - Reputation from loans and donations **lands days later** (45.5k donated + 29k lent: −0.26 the next day, +1.9 three
     days later) — act a week before the 1st. The pilot's own selling (`--home-bias 1.0`) moved it as much.
   - **Guild membership** +1 [P3M] — and it is required from Travelling merchant on. Join in the first weeks: 14.4k on
     26 Jul 1345 (rd-fleet-build), ~21k in another early save; it rises with wealth (cap ~75k [guide]).
   - **Sell goods the town lacks** (favour, measured: 10 loads of meat into a short market +2.0; decays 1 %/day, so keep
     supplying: steady state ≈ 100 × the daily gain).
   - **Buildings**: Hospital / Chapel / School / Mint +1.0 each, Well +0.1 (measured; School 47.6k, Mint 64.4k, Hospital
     34.2k, Chapel 29.2k, each 80 bricks + timber + iron goods; Hospital / Chapel only OUTSIDE the first walls); **tenants**: count × rent factor ×
     0.003 (no rent 1.0 .. very high 0) [P3M] — 1,000 rent-free tenants +3.
   - Feast +1.5 (measured); feeding the poor = the goods' value (home sale price) × 0.0003, office stock only, and a batch under an internal value of 10 earns nothing (measured: 7 loads of fish +0.99, 1 load 0); a bath bribe min(amount·1e-4, 3)
     (measured), a failed one −2 [P3M].
4. **Company value**: money + granted loans' repayment sums + ships + offices + buildings at cost + goods at base price.
   Cheap once trade runs; the big rank steps need 300k / 500k / 900k.
5. Production pays less than trading until there are many ships to move the goods [guide, several]: worth it for iron
   goods (Lübeck: pig iron + timber in, sells 400+), wine, beer, skins; rarely bricks / pitch / hemp / salt. Workers come
   from beggars (~4 per worker); houses for them. Land tax is paid on idle buildings. Offices with managers and
   automatic routes are coverage targets more than money makers for an agent: the pilot sees every market.

### Rank thresholds (the monthly review on the 1st, home town; economy-records.md)
| step | reputation | company value | guild |
|---|---|---|---|
| Shopkeeper → Trader | 7 | 100k | |
| → Merchant | 12 | 200k | |
| → Travelling merchant | 20 | 300k | member |
| → Councillor | 40 | 500k | member |
| → Patrician | 60 | 900k | member |

Checked on the 1st of the month for the home town, one step per review. The binding term from Travelling merchant on is
reputation 20 / 40 / 60, not value.

## 3. Running a long build-up

- Start: a new game (`--from rh-newgame@2000`, Lübeck 12 Jul 1345, 30k, one crayer) or any save. Check `rd market R me`.
- Loop: `rd pilot R --calls 30` → read its log (each port call: sold, bought, destination; popups verbatim) →
  `rd market R me` → decide (buy a ship, hire sailors, grant a loan, join the guild, repair) → checkpoint → repeat.
  `--until-date 1.9.1345` stops at a month (the review); `--stop-money 60000` when you want cash for a purchase.
- Before a purchase that needs cash in hand, stop the pilot with ships docked (their cargo is money too: `rd market R me`
  shows where it sells best).
- Keep `--keep` above a week of running costs (wages, the office charge): the pilot never spends it on cargo.
- **Repair** when `rd market R me` shows hp < 70 % (shipyard; the pilot drops ships at hp ≤ ½).
- **Winter** (Nov–Mar): northern ports freeze (status bit 0x4000000; the pilot skips frozen towns, but a ship already
  heading to one waits at sea). Prefer the western Baltic and the North Sea in winter.
- **Pirates** leave a low-rank player alone (0x515360) — attacks began at Travelling merchant (rank 3, Nov 1345): the
  "Sea battle: … attacked by Beneke" message; the pilot closes it (X 626,592 = auto battle) and logs it. Losses were
  small. Trading ships are better unarmed [guide, 2 src].
- **Mutiny** ("The crew is mutinous and refuses to sail. Provide more shore leave"): the pilot leaves the ship in port
  and says so; give it time in port / more crew.
- A ship can end up **at sea with no destination** (after a battle?): the pilot reports it at the end — send it by hand
  (select it, F8, right-click a town).
- **Captains:** dismissing one sets your sailor reputation to 0 — below 4 no tavern hires sailors for you [P3M]. Don't.
- **Storage:** goods beyond an office's space cost rent (1 per load per day, or per barrel per week — sources conflict):
  leave surplus aboard an idle ship instead.
- Save IN GAME at milestones and `rd endsave`: a rich save is a starting point other probes can reuse — name it in your
  report with its money, company value, fleet and rank.

## 3b. Building an empire (rd-builder-tycoon, 1347-1348)
- **Offices:** reputation ~8 (never traded there) is enough. 50 bricks, 20 timber, 20 iron goods; the town market rarely
  has all of it, so sail a ship in with the short good (cargo aboard a docked ship counts). Bricks are 10 barrels a load:
  one cog, not a snaikka. 6 weeks to build; then managers, barn and route transfers work.
- **Sites:** allowed tiles are green on screen AND small green squares on the minimap (click one to go there). A click is
  8..56 px under the tile's centre, by building size; rain and snow darken the green.
- **Materials run out, not money:** brickworks first (1,000 gold, in brick towns), then carry bricks by barn
  (Bremen -> Cologne: 10 loads a delivery, 500 gold, 5 days) or by ship.
- **Upkeep:** ~30 businesses cost 30k+ a week and managers' sales earn much less: keep 60k+ cash and 4-5 pilot ships
  (one round +80..120k). Stop building when cash is under 40k.
- **Routes for captains:** default price limits (= base price) with Max amounts trade well. A route that can trade nothing
  switches itself off (ship full of goods the stop does not take): send the ship elsewhere and tick `active` again.
- **Favour pump:** sell FIRST, then buy the same amount back, keeping the town's stock between T1/2 and T1 (buy-first below
  T1/2 loses favour). Lubeck: grain (+1.1 per 25 loads) and timber; favour 10 -> 79 in one sitting = re-elected, no bribe.
- **Time is cheap:** `rd wait --date` costs ~26 frames a day; port calls cost ~400 frames each.

## 4. What the pilot does not do (yet)
- Crew (hire / shore leave), repairs, ships at sea without a destination, a per-ship `--avoid`.
- Navigation helpers the driver wanted: `rd goto R TOWN`, `rd send R SHIP TOWN`, `rd wait R --ship ID`, `rd trade R
  tooffice GOOD:N` (FRONT). Meanwhile: Lübeck's minimap dot (1124,208) enters Lübeck from the sea map; a town where
  you have no ship or office cannot be entered ("Information about X"); F8 re-centres the sea map on the selected ship.
- Office stock: it never loads from / unloads to an office, and does not use managers.
- Convoys, routes, captains: ships on a route or in a convoy are left alone.
- Repairs, crew, buying ships, loans, the guild: yours to do (ui-map.md has every panel).
- One cost basis per ship and good (pilot.json in the run dir); goods aboard before the pilot started have basis 0 (sold
  at the first town that the plan prefers).

## Piracy (pirate-line, 2026-12-22)

- Town raids (rd-pirate-line-2; 0x5fbfe0 / 0x624950): the defence is ONLY the port towers (town +0x75c list, bombard
  196,000 hp, cannon 490,000) plus outriggers; the watch plays no part; tower hp is fresh every battle. Ships fire at a
  tower only within 480 units, the tower fires within 720: standing off does not work, bring hulls. Against Groningen's one
  bombard tower: 5 ships lost, 6 cogs / hulks + a crayer (weapon strength ~900, bombards / cannons) auto-resolve wins on
  most arrival ticks (idle a few hundred ticks before ordering the attack to re-roll). Loot 475,000; 4 cogs sunk.
- The crime-15 sentence is a port ban: Buy / Sell greyed in that town for 10-17 weeks (the ship still docks).
- Ship orders: materials count from the Kontor AND own ships' cargo in the town; pitch (40 per cog) is the bottleneck.
- A damaged convoy is slower than the AI merchants: a chase never ends. Take ships that come head-on
  (`near` / predicted routes from RAM) and right-click the sprite at under ~40 units; battle starts at ~20.
- Raising the flag needs an empty horizon: `rd play R ".600" --until "u16(B+0x50)==65535 and u16(B+0x52)==65535"`
  (B = the lead's record), then click Pirate at once.

## Feeding many towns (rd-poor-harvest, 1357-58)

- Read every town's mood and stock before choosing a voyage: poor mood `s16(town+0x304)`, half its target
  `s16(town+0x30c)`, stock `town+4+4G`, first price threshold `town+0x4f0+16G`, daily demand `town+0x314+4G`. A town
  needs help when the target is below 0; fill each good up to twice the threshold.
- A small queue per ship (go, load from the office, sell up to the need) driven from Python through `pilot.Pilot`
  (`open_trade`, `click_orders`, `send`) runs six ships for months in a few calls; about 2,500 frames a game week.
- Deliver early and in full: waiting until a town turns hungry loses more than it saves (the ships are days away).
- Before believing a plan, try it: checkpoint, `rd wait` to the deadline, read the result, load the checkpoint.

