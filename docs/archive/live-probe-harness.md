# Live-probe harness — drive & probe live retail Patrician 3

> Binary: `Patrician3.exe` (ImageBase 0x00400000). Added pm113
> (2026-07-10). Mirrors openrecet's probe layer, adapted to P3's
> mouse-driven input model.

The RE workhorse for things static analysis and deterministic traces can't
easily crack: a **persistent** frida session that spawns retail ONCE and
drives it interactively — synthetic mouse/keyboard, on-demand screenshots,
typed memory read/poke, and engine-thread function calls — so state persists
across many commands. An LLM plays and probes the running game; findings feed
back into deterministic traces later.

## The three layers

```
LLM  ──MCP(stdio)──▶  tools/openmare_mcp.py
                          │  line-JSON over 127.0.0.1:27200
                          ▼
                     tools/probe_daemon.py   (persistent frida session)
                          │  script.exports_sync.probe*  (RPC)
                          ▼
                     tools/frida/openmare-agent.js  "live-probe layer"
                          │  drains at fn_frame_limiter onLeave (engine thread)
                          ▼
                     retail Patrician3.exe  (spawned via cutestation.soy frida)
```

- **agent (`probe_mode`)** — a per-frame op queue drained at the
  `fn_frame_limiter` onLeave point (the engine thread, pre-pump — the ONLY
  safe place to call sim-touching functions). Input ops use the SAME
  `var_mouse_x/y`-poke + `Send/PostMessage` path the proven trace replay uses
  (`dispatchRow`), so probe input exercises identical engine code to a real
  player's. Exposes `probe*` RPCs: move/click/drag/wheel/key/text,
  read/reads/read_bytes/read_chain/poke, enqueue_call, shot, set_gold,
  set_ms_per_tick, activate (input lock), set_turbo, status, state, and the
  **action API** (pm116): submit_op (submit a synced-Operation record →
  `FUN_00535760`, the universal "do a thing" transport) + op_trace /
  arm_op_observer (the dispatch observer that proves an opcode arrived). See
  [`engine-actions.md`](../findings/engine-actions.md).
- **daemon** — spawns retail (with `/nointro`, see below), bootstraps to a
  known state via an input trace (`traces/new_game.seg.jsonl` → INGAME@339),
  converts the engine's BMP grab → PNG, serves a line-JSON control socket
  (`runs/probe/daemon.json` for discovery).
- **MCP** — 25 stdlib tools skinning the daemon (added pm116: `submit_op`,
  `op_trace`); registered as `openmare` in
  `.mcp.json` via a GC-pinned raw python
  (`~/.local/state/openmare/mcp-python`, NOT `nix develop -c python3` whose
  banner corrupts the JSON-RPC stream). The sibling `ghidra` MCP serves
  decompile/xrefs on demand — run as a SHARED HTTP daemon
  (`systemd --user ghidra-openmare.service` on :8201, `tools/ghidra-mcp.sh` →
  pyghidra-mcp over `openmare.rep`), registered in `.mcp.json` as
  `http://127.0.0.1:8201/mcp`. NOT stdio: a `.gpr` is single-writer, so a
  stdio registration would make every session fight the project lock (the 2nd
  gets zero ghidra tools). Per-project port (openlords2 8199 / openrecet 8200 /
  openmare 8201) → no contention. See slopstudio `docs/INFRA.md`.
  Ops: `systemctl --user {status,restart} ghidra-openmare`.

## Usage

```bash
# menu session (hidden, turbo, muted):
nix develop --command python3 tools/probe_daemon.py
# boot straight into the game world (Lübeck shopkeeper, mission 1):
nix develop --command python3 tools/probe_daemon.py \
    --trace traces/new_game.seg.jsonl --rng-seed 19937 --run-id ingame
```

Then drive it over `127.0.0.1:27200` (see the MCP tool list) or via the
`openmare` MCP from an agent session. `--view` shows the window on the
Windows host; `--interactive` / MCP `set_interactive` hands input to the
human (and drops to 1×).

**HARD RULE — killing the daemon must target THIS project's probe** (user
rule, 2026-07-10, applies to all sibling projects too). Parallel projects
(OpenLords2, openrecet, …) run their own `probe_daemon.py` with
near-identical cmdlines (relative paths, no project discriminator), so a
blanket `pkill -f probe_daemon` kills their live sessions. Resolve the pid
by cwd first:

```bash
for p in $(pgrep -f probe_daemon.py); do
  [ "$(readlink /proc/$p/cwd)" = "/opt/src/OpenMare" ] && kill "$p"
done
```

(or match this repo's `runs/probe/daemon.json` port against `ss -tlnp`).
Apply the same cwd filter to `pgrep`-based liveness checks.

Screens are LOGICAL **800×600** regardless of window size, and every
screenshot is that exact surface — coordinates you read off a screenshot are
the coordinates you click.

## `/nointro` is mandatory (pm113)

The daemon spawns retail with `/nointro`. Without it, `Intro_*.bik` /
`Trailer.bik` play via a SEPARATE `binkplay.exe` process that the agent's
window-hide hooks can't catch, so the intro runs **fullscreen on the host
monitor** before the menu. `/nointro` skips it (boot-to-menu 14s → 0.8s).
Mirrors `frida_capture.py`'s default; `--exe-arg` extends the argv.

## Curated state — VAs (GAME_WORLD@0x6de4a0, quirk #57)

Dogfood-confirmed live (2026-07-10):

| field | source | note |
|-------|--------|------|
| screen | `var_game_mode` 0x6c3b18 (==10 INGAME) + `var_subscreen_ptr` 0x6c7b20 | MAIN_MENU/SUBSCREEN/INGAME |
| mouse_x/y | 0x6dab50 / 0x6dab48 | logical cursor globals |
| town/office/merchant counts | GW +0x10 (u32) / +0x08 (u16) / +0x0a (u16) | ✓ 24 / 64 / 37 at mission-1 |
| day_of_year (clockword) | GW +0x04 low u16 | ✓ 193 ≈ day-of-year for 13.Jul |
| **tick** | GW +0x14 (u32) | ✓ CONFIRMED by date rollover: clockword 195→196 came with a +253≈256 (TICKS_PER_DAY) tick delta. **Looks like a pointer** (0x077e____) only because the world heap shares that range. |
| day_abs | tick / 256 | days since a ~year-0 epoch (491117 ≈ 1345y); with day_of_year reproduces the HUD's "13.Jul 1345" — NOT day-of-current-year |
| week_phase | tick % 1792 | 0 = week boundary |
| **player_idx** | `DAT_006dfc14` (u8) | ✓ the LOCAL HUMAN player's merchant index — 36 (of 37) at mission-1, **NOT 0**. Confirmed live: `merchant+0x8` (u16) `== 0` marks the active player; AI slots have `+8 != 0` (`src/ships.h:257`). |
| **gold** | player merchant: `*(GW+0x78)` + `player_idx`*0x650 + 0x00 | ✓ `merchant+0` IS cash. `merchant[36]+0 == 29808 == the HUD odometer`; `set_gold merchant=36` snapped the odometer to 777.777 (on the next gameplay event, quirk #49). |

**pm114 correction — curated `gold` was reading an AI merchant.** The prior code
hardcoded `merchant 0`, which is an **AI competitor** (~964 K gold at mission-1),
NOT the player. That is why pm113's `set_gold` "round-trip" never moved the HUD —
it wasn't quirk #49 caching, it poked the wrong merchant. Fixed: curated `gold`
and `set_gold`'s default now resolve the player via `DAT_006dfc14`
(`probePlayerIdx()`); `set_gold merchant=N` still targets slot N explicitly.
(The MCP-server default fix only lands on the next MCP reload — the registered
`openmare` server process doesn't hot-reload `openmare_mcp.py`; the agent +
daemon fixes are live immediately.)

`ms_per_tick@+0x8d8` and `ticking@+0x914` (from `worldtick.h`) read the value
`set_sim_speed` writes but **do NOT gate the tick pacing** — with `+0x8d8`
poked to 60000 the sim still advanced ~3 days in a minute of wall time. The
fixed-timestep accumulator (quirk #58) runs off real elapsed ms via
`STATIC_OPERATIONS@0x6df2f0`, not this GW field; exposed under `tick_raw`, not
trusted for pacing. **To actually slow/freeze the sim, poke the accumulator's
ms-per-tick, not `GW+0x8d8`** (open harness item).

## Coordinate space — CORRECTED (pm114, 2026-07-10)

The doc's "logical **800×600**" was **stale for this config**. Dogfooded live:

- The engine BMP grab and the cursor globals are both **1280×1024** — the render
  resolution (`gl.cfg Size`), 1:1 with what a screenshot shows. Proof: the
  post-bootstrap cursor reads (925,838) — impossible in 800×600; a `move` to
  (1100,500) drew the feather sprite exactly at pixel (1100,500) in the grab.
  **Screenshot pixel == click coord, 1:1, at 1280×1024.** (Older captures were
  800×600; the value depends on `gl.cfg`, so read `DAT_006dcce0/e4` to be sure.)
- The engine's client→logical scaler (`FUN_004c0d30`, input-trace.md) is
  **identity** here: `DAT_006dcce0/e4` (logical W/H) `== DAT_006dab4c/44`
  (client W/H) `== 1280×1024`. So the probe's lParam is already in the space the
  engine expects — the pm113 "reconstructs from 800×600" scale theory does NOT
  apply.
- **BUT** the actual OS window is a single **1920×1080** hidden MFC frame
  (`GetClientRect` via a side-channel enum: one window `Afx:400000:...`, no child
  dialogs; the GOG ddraw wrapper subclasses its WNDPROC at `0x18000000`). So the
  engine renders 1280×1024 into a backbuffer presented (stretched) to a 1920×1080
  window. The engine's scaler thinking client==1280 while the window is 1920 is
  internally inconsistent, but it doesn't matter for the probe because the probe
  pins the **globals** directly.

## In-game probe CLICKS do not actuate (pm114) — the real blocker

> **Largely SIDESTEPPED by the action API (pm116).** The strategic answer to
> this blocker (user steer, pm115) is not to fix clicking but to **drive gameplay
> by calling/submitting engine actions** — `submit_op` (now landed + verified) +
> `call_function` reach any RE'd action without a click. The click fix still
> matters only for UI a call can't reach; the recipes below stay valid but are no
> longer the critical path. See [`engine-actions.md`](../findings/engine-actions.md).

Dogfooded: probe **moves** work (globals-pin drives the cursor + hover), but
probe **clicks have no effect in-game**. Tested in a clean, non-modal, sim-frozen
state at pixel-exact button centres: the ledger tool button, a minimap click, and
the **Options gears** all did **nothing** (verified via crop+zoom that the coords
were dead-on the icons). Menu clicks *did* work (pm113) — because the menu
hit-tests the **pinned globals** in its frame-loop poll, while in-game click
*actions* require the click **event** to be actuated by the screen's
`OnLButtonDown`, which the current path does not trigger.

- Root-cause direction: probe clicks go via **reentrant `SendMessage(suppress)`
  from inside the `fn_frame_limiter` onLeave drain**. That reaches globals-polled
  UI but not in-game click handlers. (Cross-session frida hooks were unreliable —
  the daemon's `NativeFunction` path bypasses a 2nd-session Interceptor, so
  `SendMessageA`/handler "0 hits" are NOT trustworthy; `PeekMessageA` hooks did
  fire, ~1328/14s, confirming the engine pumps its own queue.)
- **FIX DIRECTION (next session, scoped agent change):** deliver in-game clicks
  via **PostMessage into the engine's own queue** (processed at its `PeekMessage`
  pump, like a real click) instead of reentrant SendMessage — and reconcile with
  the real-input **suppress filter** so probe-posted `WM_*` are not dropped
  (that filter is why the current code chose SendMessage). Verify with
  **single-session agent instrumentation** (log inside the agent, not a 2nd
  session). This is the key unblock for extending the play-through recipe past a
  bootstrap trace; do it carefully — the replay path is proven.

## Event/news popups PAUSE the sim + eat no probe input (pm114)

A news/event popup (observed: *"Beneke has struck again"*, a pirate attack)
**freezes the sim tick** (frame counter keeps climbing, `GW+0x14` tick frozen)
and runs a **nested modal loop** that renders but consumes **no** probe input —
ESC, Enter, and clicks on its `X` all failed to dismiss it. Once up, the session
is stuck for sim-advancing work until it's closed. This is the same
click-actuation gap as above, worse (modal). Mitigation until the click fix
lands: keep the sim from reaching an event (they fire on sim-day boundaries) — but
note `set_sim_speed`/`GW+0x8d8` does NOT reliably slow it (see the tick note
above), so a fresh bootstrap gives only a short clean window.

## `read_chain` semantics (pm114)

`read_chain(va, offsets[])` **dereferences `va` first**, then for each offset does
`p = *(p) ; p += offset`, reading the value after the last offset. So `va` must be
the **address that HOLDS the first pointer**, not the struct base. For the
GW arrays pass the pointer-slot VA directly:
`merchant[i].gold = read_chain(0x6de518 /*GW+0x78*/, [i*0x650])`;
`office[i]+off = read_chain(0x6de514 /*GW+0x74*/, [i*0x44c + off])`;
`town[i]+off = read_chain(0x6de508 /*GW+0x68*/, [i*0x9f8 + off])`. (The tool's
own doc string, which implies `va=GW, offsets=[0x78,…]`, is misleading — that
double-derefs and faults.)

## Open threads (harness RE targets)

1. **In-game click actuation** — the recipe blocker above. Land the PostMessage
   fix so probe clicks reach `OnLButtonDown` in-game and can dismiss modal
   popups. Until then, in-game interaction is limited to keyboard-independent
   memory pokes + bootstrap traces; **build named waypoints only after the fix.**

2. **Sim freeze** — find the accumulator's real ms-per-tick (on
   `STATIC_OPERATIONS@0x6df2f0`, quirk #58) so `set_sim_speed` can genuinely
   pause the sim and hold a clean, event-free state for probing.

3. **HUD gold odometer is cached (quirk #49).** `set_gold` changes the merchant
   record; the top-bar odometer snaps to it on the next gameplay event (verified
   pm114: an event fired and the odometer jumped to the poked 777.777).
