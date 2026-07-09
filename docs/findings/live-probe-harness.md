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
  set_ms_per_tick, activate (input lock), set_turbo, status, state.
- **daemon** — spawns retail (with `/nointro`, see below), bootstraps to a
  known state via an input trace (`traces/new_game.seg.jsonl` → INGAME@339),
  converts the engine's BMP grab → PNG, serves a line-JSON control socket
  (`runs/probe/daemon.json` for discovery).
- **MCP** — 23 stdlib tools skinning the daemon; registered as `openmare` in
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
| gold (merchant i) | `*(GW+0x78)` + i*0x650 + 0x00 | ✓ set_gold cheat round-trips |

`ms_per_tick@+0x8d8` and `ticking@+0x914` (from `worldtick.h`) both read **0**
live while the sim is demonstrably running (clockword advancing) — those two
offsets don't match the live object; exposed under `tick_raw`, not trusted.

## Open threads (harness RE targets)

1. **CWnd-button clicks need real-coord lParam.** Main-menu items hit-test on
   `var_menu_hititem` (set from the cursor globals by OnMouseMove), so probe
   clicks work there. The Campaign screen's Start/Back/Details are CWnd/owner-
   drawn buttons that hit-test on the raw `WM_LBUTTONDOWN` **lParam** client
   coords — which the probe reconstructs from LOGICAL 800×600, missing them
   when the hidden window's client rect differs. The proven trace replay is
   coordinate-faithful (it replays recorded lParams verbatim), which is why
   bootstrap works. **For probe-driven clicks on such screens:** either
   resolve the window's true client rect and scale, or record the click
   coords from a `--view` session. Until then, reach subscreens via a
   bootstrap trace.

3. **HUD gold odometer is cached (quirk #49).** `set_gold` changes the
   merchant record (read-back confirms) but the top-bar odometer still shows
   the pre-poke value until the engine snaps it on a gameplay event — expected
   per pm110f.
