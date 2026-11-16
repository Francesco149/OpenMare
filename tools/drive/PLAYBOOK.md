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
2. **More hulls** as soon as cash allows a ship AND its first cargo (~25k): the Lübeck shipyard builds a snaikka for
   ~13k, a crayer ~27k, a cog ~26.5k for ~1.6× a crayer's hold (rd-shipyard: ordered 12 Jul, delivered 13 Aug); crew from
   the tavern (Hire sailors, no fee; snaikka min 5, crayer 8, cog 10, hulk 12). New ships join `rd pilot` automatically.
   The yard levels up with orders (a hulk needs ~2 cogs ordered first [guide, 2 src]). Guild auctions are rare.
3. **Reputation, cheapest first** (home town; the formulas are p3modding's read of this exe [P3M, 1 source — verify in
   IDA before relying on a number]; "measured" = rhost):
   - **Grant a loan at very LOW interest**: reputation + amount / 80,000 × {very low 4, low 3, normal 2, high 1, very
     high 0} [P3M] — 80k at very low = +4. (At very HIGH interest the repayment sum counts as company value instead:
     measured, +0.7..+1.07 value per gold.) A borrower's safe repayment sum is 5k (Shopkeeper) .. 30k (Patrician);
     above it defaults get likely [P3M]. The repayment is capped at 65k.
   - **Church donation**: + 0.0003 per gold (measured), the pool caps it (~12k a fill ⇒ +3.6).
   - **Guild membership** +1 [P3M] — and it is required from Travelling merchant on. Join early: the fee rises with
     wealth (~21k measured for a small merchant; ~25k → 75k cap [guide]); it drops (≈5k) while company value is low.
   - **Sell goods the town lacks** (favour, measured: 10 loads of meat into a short market +2.0; decays 1 %/day, so keep
     supplying: steady state ≈ 100 × the daily gain).
   - **Buildings**: Hospital / Chapel / School / Mint +1.0 each, Well +0.1 (measured); **tenants**: count × rent factor ×
     0.003 (no rent 1.0 .. very high 0) [P3M] — 1,000 rent-free tenants +3.
   - Feast +1.5 (measured); feeding the poor = the goods' value × 0.0003 [P3M]; a bath bribe min(amount·1e-4, 3)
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
- **Pirates** leave a low-rank player alone (0x515360); from Councillor on, arm ships or sail in convoys. Trading ships
  are better unarmed [guide, 2 src]: auto-battles lose armed traders.
- **Captains:** dismissing one sets your sailor reputation to 0 — below 4 no tavern hires sailors for you [P3M]. Don't.
- **Storage:** goods beyond an office's space cost rent (1 per load per day, or per barrel per week — sources conflict):
  leave surplus aboard an idle ship instead.
- Save IN GAME at milestones and `rd endsave`: a rich save is a starting point other probes can reuse — name it in your
  report with its money, company value, fleet and rank.

## 4. What the pilot does not do (yet)
- Office stock: it never loads from / unloads to an office, and does not use managers.
- Convoys, routes, captains: ships on a route or in a convoy are left alone.
- Repairs, crew, buying ships, loans, the guild: yours to do (ui-map.md has every panel).
- One cost basis per ship and good (pilot.json in the run dir); goods aboard before the pilot started have basis 0 (sold
  at the first town that the plan prefers).
