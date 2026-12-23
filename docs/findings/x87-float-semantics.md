# x87 float semantics: port vs retail (2026-10-23 audit, the c11 → gnu11 switch)

Owner decision: "audit gnu11" (openrecet made the same move on 2026-10-13, its
`docs/findings/x87-float-semantics.md`). Result: the port builds **`-std=gnu11`**, and every
float function that has been checked against retail is written flag-independently with
`src/x87.h`.

## Facts
- Retail (MSVC6) runs with x87 CW **0x027F (53-bit)**, measured by rhost every frame
  (`frame N ... cw=027f`).
- Retail keeps intermediates in ST0 and rounds **only where it spills**. Spill widths vary
  function by function, and IDA does not show them for typed stack variables
  (`tools/analyze/x87_ops.py VA` reads them from the opcode bytes):
  - `ship_add_cargo@0x517fe0` (ship add-cargo) and `office_add_cargo@0x5007a0` (office add-cargo) spill to **m64**: their
    intermediates are doubles, with one float32 rounding at the end;
  - `ship_stow_cargo@0x5180c0` (ship stow-cargo) spills the ints to **m32**, and stores the weighted SUM into the
    record (float32) before dividing;
  - `office_stow_cargo@0x4ff6f0` (office stow-cargo) mixes the two: an m32 amount and m64 partial sums;
  - `merchant_decay_mayor_standing@0x4f9220` (favour decay) uses **m32 constants** (10.0f, 0.0001f) and an m32 spill of the
    amount.
- Constants are m32 (or m64) memory operands. `fild` loads ints exactly; `__ftol` truncates the
  unrounded ST0.
- GCC on i686 x87 matches neither convention by default:
  - `-std=c11` (`-fexcess-precision=standard`) evaluates `0.6f` / `0.0001` as long double, and
    rounds at every float assignment, cast and parameter;
  - `-std=gnu11` (fast) keeps literals at their own value, but elides float casts and assignments.
- **The standalone port sets retail's CW** (2026-11-16, `x87_set_cw` in `src/x87.h`): WinMain loads
  0x027F before any float code (mingw's startup word is **0x037F**, 64-bit precision — measured: the
  log line `x87 CW: startup 0x037f -> retail 0x027f`), and `main_loop_body` re-asserts it every frame,
  logging the first change (`x87 CW changed to 0x.... before frame N`) — a D3D9 device created
  without `D3DCREATE_FPU_PRESERVE` drops the thread to 24-bit precision. **Settled on the Windows desktop
  (2026-11-16, hidden window, 300 frames):** GOG's wrapper creates the device with flags **0x82**
  (`D3DCREATE_MIXED_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE`): CW 0x027F right after CreateDevice,
  and the per-frame check never fired. (Logged by `winhook.c`'s CreateDevice hook.) Every result rhost verified was computed at retail's CW (port code inside retail's thread).

## Sweep — `tools/analyze/cstd_diff.py`
Every `src/*.c` is compiled for i686 under both flags (`-ffunction-sections`), and the
disassembly is diffed per function. Identical code cannot behave differently.

| | before | after | pm127 |
|---|---|---|---|
| functions | 282 | 283 | 284 |
| identical | 265 | 272 | 276 |
| differing | 17 + 1 data | 11 | 8 |

The 8 that still differ are listed in `x87-affected-functions.tsv` (regenerate with
`--tsv`). ship_reweigh, book_favour and worldsave_ships_read are spill-explicit now, so their code
no longer depends on the flag (rows kept below for the evidence):

| function | class | status |
|---|---|---|
| econ_price_sell / econ_price_buy / econ_walk | round, x87-other | spill-explicit; the double chains between spills are equal at CW 0x027F. rhost shadow: 72,919 / 5,213 calls, 0 divergences; hybrid PASS (built gnu11) |
| econ_area_curve | ldbl-literal | the IDEALIZED reference curve (`economy.h`), not a retail path |
| ship_reweigh (`ship_reweigh@0x5182b0`) | round | spill-explicit (`fild; fstp m32; fld; fmul m32; __ftol`) + `x87_ftol` fixed to MSVC6's low-dword semantics (quirk #106). Oracle `ship_reweigh` 1M records (whole 0x180-byte record compared), 0 mismatches; the old double fold: 1M/1M; without the m32 spill: 264,187 |
| book_favour (trade_book, `merchant_book_sale@0x4f8690` / `merchant_book_purchase@0x4f8840`) | round | spill-explicit (every frac step m32; the 3 demand terms summed in ST0, one spill; fadd / fsubr into the record). rhost full-state shadow `trade_op_sell` / `trade_op_buy` (rh-trade-1): the old double chain was 1 ULP off on 33 of 280 calls → 0 / 280; hybrid PASS |
| worldsave_ships_read (its reweigh, `ship_reweigh@0x5182b0` on the raw record: `worldsave_ship_reweigh`) | round | was a second, double-product transcription with saturation; now ships.c's spill-explicit arithmetic. Oracle `ws_ship_reweigh` 1M raw records (whole record), 0 mismatches; the old arithmetic: 1M / 1M. The loader check (`rh_wscheck.c`) matched every live ship of the corpus saves either way (their values stay in range) |
| ship_launch (`ship_launch@0x5090e0`), worldcam_clamp_scroll / worldcam_visible_tiles (`town_view_load_town_map@0x58eb30` / `pirate_fleet_town_map@0x515d20`) | round | **unconverted, unverified.** gnu11 behaviour now; convert per `x87.h` when each one gets an oracle or hook |
| worldrender_init | non-float | GCC knows `strnlen` as a builtin only under gnu11 (`-fno-builtin-strnlen` makes the code identical): same call, different register allocation |

## Oracle evidence — retail called in-process (`rhost.py oracle NAME|all`)
Each oracle runs at frame 2 under retail's own CW (0x027F). Retail's function and the port's
are called on the same inputs (a fixed xorshift stream, 1,000,000 each) and the results are
compared bit-exactly. These functions only touch the record they are handed, so a host buffer
stands in for retail's record.

| function | retail | old port, c11 | old port, gnu11 | x87.h port, c11 and gnu11 |
|---|---|---|---|---|
| econ_merchant_favour_decay | `merchant_decay_mayor_standing@0x4f9220` | 135,850 | 135,850 | **0** |
| ship_add_cargo | `ship_add_cargo@0x517fe0` | 193,741 | 0 | **0** (13,211 skipped: retail divides by zero, the port guards — documented DEVIATION) |
| ship_stow_cargo | `ship_stow_cargo@0x5180c0` | 173,565 | 211,758 | **0** |
| office_add_cargo | `office_add_cargo@0x5007a0` | 227,723 | 0 | **0** |
| office_stow_cargo | `office_stow_cargo@0x4ff6f0` | 63,769 | 25,939 | **0** |
| ship_reweigh | `ship_reweigh@0x5182b0` | — | 1,000,000 (saturating ftol) | **0** (whole record; `x87_ftol` = MSVC6's low dword, quirk #106) |

Neither flag is retail-exact in general. gnu11 is less wrong on this sample (2 of 5 functions
exact as written, vs 0 of 5 under c11), so the port switched. Two of the five were wrong under
**both** flags: the favour decay used a double constant where retail uses `0.0001f`, and ship
stow-cargo missed retail's intermediate float32 store. Those are port bugs, not flag effects.

## Rule (`src/x87.h`, the same primitives as openrecet's)
Read the retail **disassembly** (`tools/ida/show.py VA --asm` plus `tools/analyze/x87_ops.py VA`
for the spill widths), never the pseudocode, and mirror it:
- an ST0 chain → a `long double` expression;
- `fstp m32` / `fstp m64` → `spill32()` / `spill64()` (a volatile round-trip: it rounds under any
  flag);
- an m32 constant operand → a `static const float` object;
- `__ftol` → `x87_ftol()`.

Then verify with an oracle (`rh_hooks.c` ORACLES) for functions that only touch their record, or
with a shadow hook for the rest. The commit's evidence line names both.

## Side finding
The port's `ship_t` (`src/ships.h`) has no member at `+0x4c`: `eta_tick` (+0x48) is followed by
`target`, which the comments call `+0x050`. Every later member actually sits 4 bytes below its
comment and below retail's record (wares at 0x50, not 0x54; avg_price at 0xb0, not 0xb4;
sizeof 0x150). The port accesses fields by name and `worldsave` reads retail records into
`ws_ship_t`, so nothing depends on it today. But `ship_t` is not a byte mirror, and the oracle
translates the layout.
