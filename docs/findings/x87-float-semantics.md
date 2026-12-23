# x87 float semantics: what retail computes, and how the C must be written

Float behaviour of `Patrician3.exe` (MSVC6) and the rules that make gcc reproduce it bit for bit. Established from the
disassembly, and checked by calling retail's functions in the in-process host on the same inputs.

## Retail

- The x87 control word is **0x027F** (53-bit precision, round to nearest), measured every frame.
- Intermediates stay in ST0 and are rounded **only where they are spilled**. The spill width (m32 or m64) differs from
  function to function, and the decompiler does not show it for typed stack variables
  (`tools/analyze/x87_ops.py VA` reads it from the opcodes). Examples:
  - `ship_add_cargo@0x517fe0` and `office_add_cargo@0x5007a0` keep doubles and round to float32 once, at the end;
  - `ship_stow_cargo@0x5180c0` spills the integers to m32 and stores the weighted sum in the record (float32) before
    dividing;
  - `office_stow_cargo@0x4ff6f0` mixes an m32 amount with m64 partial sums;
  - `merchant_decay_mayor_standing@0x4f9220` uses m32 constants (10.0f, 0.0001f) and spills the amount to m32.
- Constants are m32 or m64 memory operands. `fild` loads integers exactly. `__ftol` truncates the unrounded ST0 and
  callers keep the low dword, so an out-of-range value wraps instead of saturating (quirk #106).
- A float to integer store (`fistp`) outside `__ftol` rounds by the control word. The decompiler shows `(int)` for both.

## The control word in our programs

mingw's startup code leaves **0x037F** (64-bit precision). The product loads 0x027F before any float code
(`tools/product/product.c`). A Direct3D 9 device created without `D3DCREATE_FPU_PRESERVE` would drop the thread to
24-bit precision; the GOG graphics wrapper creates its device with that flag (behaviour flags `0x82`).

## The generated port

The C in `src/p3/` is compiled with `-mfpmath=387 -mno-sse -fexcess-precision=standard -frounding-math`
(`P3_FLAGS` in `tools/rhost/build.py`, the same in `tools/port/lockstep.py`). Rounding instructions are emitted through
`F2IR` of `src/p3/p3rt.h`; `tools/port/fistp_check.py` compares every float to integer store of the machine code with
the C. The C runtime's float helpers that no syntax tree can express are in `src/p3/manual/crt_fp.c`.

## Writing float code by hand (`src/x87.h`)

Work from the disassembly (`tools/ida/show.py VA --asm` and `x87_ops.py VA`), never from the pseudocode:

| retail | C |
|---|---|
| a chain in ST0 | a `long double` expression |
| `fstp m32` / `fstp m64` | `spill32()` / `spill64()` (a volatile round trip, rounds under any flag) |
| an m32 constant operand | a `static const float` object |
| `__ftol` | `x87_ftol()` |

Neither gcc default matches retail: `-std=c11` evaluates `0.6f` or `0.0001` as long double and rounds at every float
assignment; `-std=gnu11` keeps literals but may drop float casts and assignments. Code written with the primitives
above behaves the same under both.

Then check it against retail: an oracle for a function that only touches its record (`rhost.py oracle`), a shadow hook
for the rest.
