# Engine action API — drive P3 by calling/poking, not clicking

> Added pm115 (2026-07-10). The strategy shift (user direction): instead of the
> live-probe harness pinpointing pixel click locations (brittle, and in-game
> clicks don't even actuate — see [`live-probe-harness.md`](live-probe-harness.md)),
> **RE the engine's action entry points so the MCP `call_function` / `poke_memory`
> tools drive gameplay semantically** — "buy 10 grain", "send convoy to town",
> "dismiss the news popup" — by calling the code that does the thing.

This doc is the map of *what to call*. Two layers:

## Layer 1 — direct function calls (reads + pure computation)

Any RE'd engine function can be called on the **engine thread** via the MCP
`call_function` (drains at the `fn_frame_limiter` pre-pump point — never races the
sim). Proven live (pm115): the **town price oracle** (`economy.h`, quirk #79/#80),
`__thiscall` on the fixed economy singleton `0x6de3d8`, stack args
`(good, town, amount)`, returns gold:

```
call_function(va=0x52e430 /*buy*/, args=["0x6de3d8", good, town, amount],
              argt=["pointer","int","int","int"], ret="int", abi="thiscall")
```

Dogfooded against live town-0 state: buy 2000 grain = **129**, sell = **124**
(the arbitrage spread), buy 2000 skins = **73**. (`0x52e1d0` = sell.) A tiny
amount returns 0 — grain base 0.055 × 10 = 0.55 → `ftol` → 0, correct.

Other useful accessors seen all over the dispatcher:
`FUN_005303c0(merchant)` → merchant record ptr (= `*(GW+0x78) + m*0x650`);
`FUN_005308a0(merchant, town, 0)` → that merchant's office record in a town, or 0.

## Layer 2 — the synced-Operation queue (mutating gameplay actions)

**Every** gameplay mutation (a trade, a ship order, a construction, an AI/network
decision) is a fixed **0x14-byte Operation record** (`op_queue.h`): dword[0] =
OPCODE, then typed fields. You submit one and the engine executes it on the next
world step. This is the universal "do a thing" transport — no UI needed.

- **Submit:** `FUN_0054aa70(container, op_ptr)` `__thiscall`, container =
  `0x6df2f0` (`STATIC_OPERATIONS`). Single-player is a **lock-free append**
  (`FUN_00543f10`); the `container[0] & 0xc` multiplayer spin is skipped. So:
  poke a 20-byte record into a scratch buffer, then
  `call_function(0x54aa70, ["0x6df2f0", <op_ptr>], abi="thiscall")`.
- **Dispatch:** once per world step the Operations manager `FUN_00546870` drains
  the queue; each opcode `< 0xc1` → **`FUN_00535760`** (the 0x0..0xc0 action
  switch, full decompile in ghidra `openmare.rep`); `0xc1..0xd4` are engine/net
  control (world tick = `0xc4`).
- **Record layout** (`op_queue.c op_make_*`): trade family = `{opcode, amount,
  good@8, partner@0xa, owner@0xc, town@0xe}`; a second transfer family and an
  outfitting family reorder the u16s (see `op_queue.h`).

### The action catalog — `FUN_00535760` opcode → handler (pm115)

Representative groups (✅ = already ported in `src/`, host-tested). The bare
`FUN_005xxxxx` are unported seams — decompile on demand to wire a new action.

| band | opcodes | what | notes |
|------|---------|------|-------|
| **trade** | 0x01/0x02 ✅ ship sell/buy · 0x19/0x1a ✅ convoy sell/buy · 0x58/0x59 ✅ office sell/buy · 0x00/0x04-0x07 helpers | goods ↔ gold at a town | handlers self-validate ids; price via the Layer-1 oracle |
| **warehouse xfer** | 0x08 ✅ ship · 0x09 ✅ outfit · 0x1b ✅ convoy | moneyless goods move office↔ship | second/outfit record families |
| **ship / convoy** | 0x03, 0x0a, **0x0c** (dock+unload, `FUN_00508660`), 0x0f, 0x15, 0x16, 0x18, 0x1c, 0x21/0x22, 0x99 | movement + state machine | the 0x505xxx–0x50axxx subsystem; **the "set a ship destination / route waypoint" ops live here** (next RE target — `FUN_00502110` convoy movement) |
| **town / economy** | 0x27 (coffers), 0x2c/0x2f/0x40/0x41, 0x55/0x57/0x79/0x7a/0x88 | poke town record (`DAT_006de508 + town*0x9f8`) fields | direct field writes, easy to script |
| **merchant / office** | 0x30-0x32 (embargo/relations), 0x37/0x39/0x45/0x65, 0x5a/0x62/0x63, 0xaa/0xab/0xb6 (flags) | per-merchant/office state | `FUN_005303c0` / `FUN_005308a0` accessors |
| **news / diplomacy** | 0x89-0x8e (`FUN_006356d0`/`635990`/`635b80`/`635cd0`/`635de0`/`633af0`) | logbook/news/relation entries | the `FUN_0054de90` neighbourhood (pm113 pick 2) |
| **player / session** | 0x94 (turn advance, walks players `DAT_006e55d0`), 0x96/0x9f/0xa0, **0xa6** (set active players → `DAT_006cbb94+0x1d4`, 500B ×4-stride; sets each merchant `+8`), 0xbd (network-failure dialog) | multiplayer / player-slot | 0xa6 is the descriptor player-id slot table (ties to `DAT_006dfc14`, the player index) |

### Worked example — "set a ship's route waypoint" (the user's example)

Pinned down (pm115): **opcode 0x15 → `FUN_00509b90`** IS the "send ship to town"
order. `__thiscall` on the SHIPS container (the fixed struct **`0x6dd7a0`**: `+4`
ship-view array `0x6dd7a4` stride 0x180, `+8` convoy array `0x6dd7a8` stride 0x3c,
`+0xf4` ship count `0x6dd894`). Args from the op record: `(ship_idx, mode, p4,
dest_town)`. With `mode==0` it writes `ship+0x38 = dest_town`, sets `ship+0x138`,
flips ship state `+0x134 → 1`, and departs via `FUN_00501680(ship, 0)` when the
dest differs from the current town `ship+0x39`. So either submit op
`{0x15, ship, 0, 0, dest}` or call directly:
`call_function(0x509b90, ["0x6dd7a0", ship, 0, 0, dest], abi="thiscall")`.

**Gate (learned live):** the body only runs if `FUN_00519c40(ship_record)` passes
— a **ship-readiness** check (`ship+0x40 ≥ 0x14` crew/hold, plus cargo/state at
`+0x120/+0x42/+0x15c`). A direct call on the player's first ship (idx 109, owner
36, docked at town 9 but with many `0xffff`/unprovisioned fields) **no-op'd** —
the guard rejected it. So the recipe is right but needs a *ready* ship (or a
convoy — the player commands convoys; the convoy-level order may be a sibling
opcode). Finding a ship that passes `FUN_00519c40` and re-issuing is the next
iteration — a textbook example of the call → find-the-guard → satisfy-it loop
this whole approach runs on. (Companion: 0x18 `FUN_00509d10` = attach ship to
convoy; 0x0c `FUN_00508660` = dock + unload.)

## `submit_op` — the primitive, LANDED + verified (pm116)

The Layer-2 transport is now a first-class MCP tool + daemon command + agent RPC,
verified live in-game. **One primitive unlocks the whole catalog** — `trade`,
`move_ship`, `set_route`, etc. are now thin wrappers over it.

- **agent** (`tools/frida/openmare-agent.js`, `probeSubmitOp(words)`): allocates a
  0x14-byte scratch record, pokes up to 5 dwords `[opcode, w1, w2, w3, w4]`, and
  enqueues `FUN_0054aa70(0x6df2f0, op_ptr)` `__thiscall` on the ENGINE thread
  (drained at `probeDrainTick` — never races the ops pump). The scratch buffer is
  kept alive on the call descriptor until the submit drains; the engine copies the
  record by value (`FUN_00543f10` memcpy of 0x14 bytes), so it's free immediately
  after — no lifetime coupling to dispatch. Auto-arms the **dispatch observer**.
- **dispatch observer** (`probeArmOpObserver` / `probeOpTrace`): a lazy
  `Interceptor.attach` on `FUN_00535760` (op record in **ECX**, opcode = `*ECX`)
  that records every op the engine actually executes into a bounded ring +
  a never-evicting per-opcode counter. This is the single-session hook that proves
  a submitted opcode arrived. Lazy so a plain replay/probe session is unperturbed.
- **daemon**: `submit_op {words:[…]}` (enqueues + waits for the submit call's
  result) and `op_trace {clear?}`. **MCP**: `submit_op` (words[] or opcode+w1..w4)
  and `op_trace`. (New MCP tools need a server reload to be callable from an agent
  session; the daemon+agent are live immediately — drive via the daemon socket or
  raw `call_function` until the reload.)

**Verified live (INGAME, missione-1 bootstrap, town-0):** submitting
`{0x27, 0, 7, 11, 13}` produced EXACT town-record deltas `town0+0x50 += 7`,
`+0x30 += 11`, `+0x34 += 13` (and `+0x48` unchanged — the `w1` sign bit was clear,
so the `+100000` branch didn't fire), with the fields otherwise stable frame-to-
frame (clean, not sim noise). The observer logged `counts[0x27]==1` with the exact
record `[39,0,7,11,13]`, alongside `counts[0x94]==24` from the sim's OWN op stream
(the turn-advance) — the observer is genuinely wired into the live drain, not just
our submits. Two distinct records fired back-to-back applied independently
(`+0x30 += 100` AND `+0x34 += 200`), confirming the scratch-buffer design under
concurrent submits.

**Handler reference — opcode 0x27 (town coffers poke), from `FUN_00535760`:**
`town = w1 & 0xff` (guarded `town < town_count`); if `(int32)w1 < 0` then
`town+0x48 += 100000`; then `town+0x50 += w2`, `town+0x30 += w3`, `town+0x34 += w4`.
Note the field overload: the town index sits in `w1`'s low byte while `w1`'s **sign
bit is a hidden "+100000 coffers" flag** — a `w1` of `0x80000000|town` both selects
the town and triggers the bonus.

## `trade` — semantic wrapper + LIVE cross-check of the port (pm117)

The first thin wrapper over `submit_op` LANDED, and — because the trade family
drives the already-PORTED handlers (`src/trade_op.c`) — it doubles as a **live,
byte-exact cross-check of the port against retail**. Result up front: **every
submitted trade produced deltas identical to `src/trade_op.c`'s prediction**,
down to the last gold piece — across **four of the six trade opcodes**
(office 0x58/0x59, ship 0x01/0x02) and every price-curve / clamp / solver path.

**The wrapper** (`tools/probe_daemon.py` `trade` command + `tools/openmare_mcp.py`
`trade` tool; the agent's generic `probeSubmitOp` stays the transport). Pure
arithmetic — `op_make_trade(opcode, amount, good, partner, owner, town)` packs
the 5-dword record, mirroring `src/op_queue.c` exactly. The record layout was
re-confirmed by decompiling all six handlers (`FUN_00537340`/`00537450` ship,
`FUN_00539300` convoy, `FUN_0053d2b0`/`0053d3c0` office): every one reads
`amount@+4, good@+8, partner@+0xa, owner@+0xc, town@+0xe` (`owner` read only by
the convoy ops). Opcode = f(via, side): ship 0x01/0x02, convoy 0x19/0x1a, office
0x58/0x59. `partner` = ship id / convoy id / **office-owning merchant id**; the
office lookup is `FUN_005308a0(this=GAME_WORLD, merchant, town, alloc=0)` — a
`__thiscall` hash-chained walk of the town's office chain (`town+0x784` head,
`office+0x2ca` next), returning the `0x44c` record ptr or 0.

**The cross-check method** (`tools/xcheck/` = `xtrade.py` + `xcheck.c` + `dctl.py`):
per trade — (1) read the retail PRE-state (town stock + the 4 price thresholds +
specialty + flags; the **holder's** stock — office warehouse or ship hold;
merchant gold; the sell-scarcity E64 at `0x6de43c`); (2) feed those exact numbers
to `xcheck`, a host build of the real `src/trade_op.c` + `economy.c` + `ships.c`,
to get the PORT's predicted `(amount, cost, Δgold, Δtown_stock, Δholder)`;
(3) submit the trade through the daemon `trade` command; (4) poll the dispatch
observer until the opcode fires, then read the POST-state; (5) compare. **The
holder-stock delta is a noise-free oracle** — only the player's own office/ship
touches it, so it's immune to the AI/economy sim running concurrently (town-9
measured 0 stock/gold drift over the read windows; merchant gold is likewise
clean between day boundaries). For a ship BUY, a small whole-unit amount + a
generously-modeled hold keeps both sides off the free-hold clamp, so the ship
model's exactness doesn't matter (live ship-109's real free-hold, 32000, and the
model's are both ≫ the amount).

Verified live (INGAME `new_game.seg.jsonl` rng 19937, player = merchant 36; its
sole office is in **town 9**, its one ship (idx 109) docked there):

| # | op (opcode) | good ×amount | region / clamp | PORT Δgold / Δtown / Δholder | RETAIL | match |
|--:|----|--------------|--------------|------------------------------|--------|:-----:|
| 1 | office_buy (0x59)  | beer ×2000    | spans T0 (12163→10163)      | −522 / −2000 / +2000    | same | ✅ |
| 2 | office_buy (0x59)  | skins ×400    | steep [0,T0]; also town-stock clamp (245→200) | −2596 / −200 / +200 | same | ✅ |
| 3 | office_sell (0x58) | beer ×2000    | sell curve + E64=2.2        | +485 / +2000 / −2000    | same | ✅ |
| 4 | office_buy (0x59)  | grain ×200000 | **affordability solver** (500 gold → 8000u) | −447 / −8000 / +8000 | same | ✅ |
| 5 | office_buy (0x59)  | timber ×200000 | solver (1500 gold → 50000u) | −1484 / −50000 / +50000 | same | ✅ |
| 6 | ship_buy (0x02)    | beer ×1000    | `ship_add_cargo`, no clamp  | −256 / −1000 / +1000    | same | ✅ |
| 7 | ship_sell (0x01)   | beer ×5000    | **cargo clamp** → 1000 held | +240 / +1000 / −1000    | same | ✅ |

This validates, against the live engine byte-for-byte: `econ_price_buy` /
`econ_price_sell` (the universal oracle, 25+39 call sites), `econ_area_curve`
(the trapezoidal piecewise integral, incl. a threshold-crossing span),
`econ_solve_affordable` (`FUN_0052f3e0`, the 64-bit inverse-solver — two cases),
`trade_op_office_buy` / `office_sell` / `trade_op_buy` / `trade_op_sell` (the
town-stock / cargo / affordability clamps, the gold/town/holder moves, the
operation order), `ships.c`'s `ship_add_cargo`/`ship_reweigh` (the ship-hold
path), and the whole transport chain `op_make_trade → submit_op → FUN_0054aa70 →
FUN_00546870 drain → FUN_00535760 → handler`. The dispatch observer independently
logged each opcode with the exact record submitted (e.g. `[0x59, 200000,
0x24000b, 0x90000, 0]` = buy 200000 timber(g11) via office of merchant 36 @ town
9; `[0x2, 1000, 0x6d0003, 0x90000, 0]` = ship-109 buy 1000 beer).

Subtlety banked (not a bug — the two are equal in normal use): `FUN_0053d3c0`
(office buy) reads/prices town stock via the **op's** town field (`+0xe`) but
DECREMENTS town stock via the **office's** own town byte (`office+0x2c6`); since
the office is resolved from `(partner, op_town)`, `op_town == office.town`
always, and the port (which carries only `office.town`) matches. Submit with
`town == office.town`.

## `trade` — the CONVOY cross-check completes the six-opcode set (pm118)

The last two trade opcodes (0x19 sell / 0x1a buy, handler `FUN_00539300`) are now
live-validated too, so **all six trade opcodes reproduce `src/trade_op.c` byte-for-
byte against the running engine**. Driver: `tools/xcheck/xtrade_convoy.py` (+ the
`op=convoy_buy|convoy_sell` case in `xcheck.c`, + `dctl.py` convoy readers).

**Getting a moored player convoy.** The convoy trade handler gates only on
`convoy.town (+0x1c) == op.town (+0xe)` — a moored convoy — and reads just
`convoy.members (+0x0a)` besides (it never checks convoy owner/status). The fresh
game gives the player (merchant 36) one **lone** ship (109, `convoy@+0x08 =
0xffff`, IDLE, docked at town 9) and no convoy. Rather than pixel-drive the convoy
UI, create one with the engine's own lone-ship→convoy wrapper:

```
call FUN_005062f0(this=SHIPS 0x6dd7a0, head=&convoy_head 0x6dd88c, ship=109)  __thiscall
```

`FUN_005062f0` pops a free convoy, copies the ship's town/dest/capacity/owner/type
into it, threads the ship as the sole member, backlinks `ship+0x08 = convoy`, and
inits convoy movement state via `FUN_00501680(convoy, ship, 2)` (that helper's ECX
is the CONVOY record — it writes leader/flags/payout, confirming it does NOT touch
the ship). Critically it copies `ship+0x39` (town) into `convoy+0x1c`, so wrapping
a **docked** ship yields a convoy **moored at that town** — and it does NOT send
the ship to sea (verified: ship 109 stayed status-0 at town 9). The result
(convoy 6: owner 36, cap 36000, member 109, town 9) sat stable across ticks — the
sim leaves an idle in-port single-ship convoy alone, so its member hold is a
noise-free oracle just like the office/ship cases.

**Verified live** (INGAME `new_game.seg.jsonl` rng 19937, convoy 6 = {member ship
109} moored @ town 9) — **3/3 exact**:

| # | op (opcode) | good ×amount | path exercised | PORT = RETAIL (Δgold / Δtown / Δholder) |
|--:|----|--------------|--------------|------------------------------|
| 1 | convoy_buy (0x1a)  | beer ×2000       | per-member buy + price-once | −522 / −2000 / +2000 |
| 2 | convoy_sell (0x19) | beer ×5000       | sell distribution + cargo clamp → 2000 held | +485 / +2000 / −2000 |
| 3 | convoy_buy (0x1a)  | beer ×1000000 on 500 gold | **quirk #83 inline 32-bit shrink** (12000-unit budget → 1000u) | −256 / −1000 / +1000 |

Test 3 staged low gold (poked merchant 36 to 500, restored after) so a whole-
town-stock buy cost more than the player held, engaging the convoy-unique
iterative shrink — distinct from the office/ship 64-bit `econ_solve_affordable`.
It shrank a 12000-unit budget to 1000 units/256 gold, matching the port exactly
(had the shrink not fired, the amount would have been 12000). This validates
`trade_op_convoy` end-to-end: the two-pass buy (total-hold → per-member), the
sell's dump-across-members + price-the-total-once, the cargo clamp, and quirk #83.

The complete six-opcode result (office + ship from pm117, convoy here) means the
whole ported trade slice — `econ_price_buy/sell`, `econ_area_curve`,
`econ_solve_affordable`, `trade_op_*` (all four handlers), `ships.c`'s
cargo/reweigh path, and the `op_make_trade → submit_op → FUN_00535760` transport —
is proven against the live engine.

## Roadmap — remaining semantic wrappers

With the primitive landed, the rest are thin `call_function`/`submit_op` recipes
or MCP wrappers, so the harness does things by name instead of by pixel:

1. ✅ **`submit_op`** — DONE (pm116). ✅ **`trade(good, amount, buy|sell, via)`**
   — DONE (pm117, section above): the daemon `trade` command + MCP `trade` tool,
   packing the family record via `op_make_trade` and submitting. Proven as a
   byte-exact live cross-check of `src/trade_op.c` vs retail — now **6/6 trade
   opcodes** (office + ship pm117, convoy pm118, section above), the whole trade
   slice proven against the live engine. Remaining wrappers `move_ship(ship,
   dest)` / `set_route(...)` follow the same shape (their handlers are unported
   seams — RE on demand).
2. **`dismiss_dialog`** — RE the news/event popup's close (it pauses the sim + eats
   probe input; a direct call fixes the modal blocker without the click fix).
3. **`open_screen(name)`** — RE the in-game screen-push (analogue of the menu's
   `FUN_004b90e0(controller, sceneId)`) so trade/office/shipyard open by name.
4. **`price(good, town, amount, buy|sell)`** — trivial wrapper over the proven
   Layer-1 oracle call; the visible half of the economy for diffing vs the port.

Cross-ref: [`live-probe-harness.md`](live-probe-harness.md) (the MCP tools),
[`trade-window.md`](trade-window.md) (op-queue RE + the trade slice port),
`op_queue.h` (record layout + the ported handlers).
