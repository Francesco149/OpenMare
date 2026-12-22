# ASSEG: the blitters of the SGL (0x508d000..0x509a2ba)

Hand-written assembler, writable and self-modifying. Every entry is `pushad; call clip; jmp body`; the operand of the `jmp` is rewritten once, at the start, by a
patcher per family (0x508d1e1, 0x5092fdf, 0x5097bd6, 0x5092dd0, 0x5092174; caller 0x5028bb0) after a look at the CPU flags in 0x506850c (bit 0x800000 MMX, 0x2000000 SSE).
**0x5002560 always clears the SSE bit, so the SSE bodies never run**; the plain ones run where an entry has no MMX body, or everywhere when the options file sets
0x5080bd4 ("no MMX"). The port has one body per entry, equal to what runs by default (MMX, else plain). No registers are handed over: arguments are globals.

What the MMX code does to a channel: products are cut, never rounded (`s c >> 8`), alpha takes the same formula as the colours (the plain code writes 255 there),
and a blend is `d + ((s - d) a >> 8)`, rounded down.

Checked by `native.py sgl_blit`: random surfaces, odd widths, strides and starts, clipping on and off, the whole target surface and the argument block compared.

## Entries

| entry | draws | source | plain | MMX (runs) | SSE (dead) | reached | C |
|---|---|---|---|---|---|---|---|
| 508d410 | copy but for the key | 32 | 508d750 | 508d7ca | - | no | `sgl_blit.c` |
| 508d422 | blend by the source alpha, times colour | 32 | 508d890 | 508ddc9 | 508deba | yes | `sgl_blit.c` |
| 508d434 | as 422 (plain code: colour only, no alpha) | 32 | 508da5c | 508ddc9 | 508deba | no | `sgl_blit.c` |
| 508d446 | as 422 | 32 | 508db85 | 508ddc9 | 508deba | yes | `sgl_blit.c` |
| 508d458 | copy but for the key | 8 + palette | 508e12b | 508e1d8 | - | yes | `sgl_blit.c` |
| 508d46a | blend, times colour | 8 + palette | 508e2b7 | 508e523 | 508e626 | yes | `sgl_blit.c` |
| 508d47c | as 46a | 8 + palette | 508e74c | 508e523 | - | no | `sgl_blit.c` |
| 508d48e | as 46a | 8 + palette | 508e892 | 508e523 | - | yes | `sgl_blit.c` |
| 508d4a0 | add colour x source, saturated | 32 | 508ea86 | 508ec23 | 508ecff | no | `sgl_blit.c` |
| 508d4b2 | add, saturated | 32 | 508ede5 | 508ef28 | 508efbd | no | `sgl_blit.c` |
| 508d4c4 | add colour x source | 8 + palette | 508f062 | 508f21b | 508f318 | no | `sgl_blit.c` |
| 508d4d6 | add | 8 + palette | 508f41f | 508f581 | 508f637 | yes | `sgl_blit.c` |
| 508d4e8 | copy | 32 | 508d58a | 508d5b6 | 508d636 | yes | `sgl_blit.c` |
| 508d4fa | copy | 8 + palette | 508dfef | 508e07c | - | yes | `sgl_blit.c` |
| 508d50c | multiply by colour x source | 32 | 508f6f7 | 508f87e | 508f9a8 | no | `sgl_blit.c` |
| 508d51e | multiply | 32 | 508fadc | 508fbeb | 508fcd9 | no | `sgl_blit.c` |
| 508d530 | multiply x 2, saturated | 32 | 508fdd1 | 508ff3a | 5090028 | yes | `sgl_blit.c` |
| 508d542 | multiply by colour x source | 8 + palette | 5090120 | 50902d0 | 5090416 | no | `sgl_blit.c` |
| 508d554 | multiply | 8 + palette | 5090566 | 509069e | 50907b0 | no | `sgl_blit.c` |
| 508d566 | blend by a separate 8-bit alpha plane, times colour | 8 + palette + mask | 50908cc | 5090f45 | - | no | `sgl_blit.c` |
| 508d578 | as 566 | 8 + palette + mask | 5090afc | 5090f45 | - | yes | `sgl_blit.c` |
| 50931ff | to read |  | 509352d | 5093629 | - | no | open |
| 5093211 | to read |  | 5093752 | 5093de5 | 5093f36 | no | open |
| 5093223 | to read |  | 5093984 | 5093de5 | 5093f36 | no | open |
| 5093235 | to read |  | 5093b2c | 5093de5 | 5093f36 | no | open |
| 5093247 | to read |  | 50942e2 | 509440c | - | no | open |
| 5093259 | to read |  | 5094567 | 509488c | 50949f3 | yes | open |
| 509326b | to read |  | 5094ba9 | 509488c | 50949f3 | yes | open |
| 509327d | to read |  | 5094db5 | 509488c | 50949f3 | yes | open |
| 509328f | to read |  | 509504b | 509522f | 509536f | no | open |
| 50932a1 | to read |  | 50954b8 | 509565e | 5095768 | no | open |
| 50932b3 | to read |  | 509587b | 5095aae | 5095c39 | no | open |
| 50932c5 | to read |  | 5095dcd | 5095f91 | 50960cc | no | open |
| 50932d7 | to read |  | 5093355 | 5093432 | - | yes | open |
| 50932e9 | to read |  | 50940d1 | 50941b6 | - | no | open |
| 50932fb | to read |  | 5096218 | 50963de | 5096563 | no | open |
| 509330d | to read |  | 50966f1 | 5096830 | 5096980 | no | open |
| 509331f | to read |  | 5096ad9 | 5096c72 | 5096dc2 | no | open |
| 5093331 | to read |  | 5096f1b | 509712a | 50972f2 | no | open |
| 5093343 | to read |  | 50974c3 | 509764b | 50977de | no | open |
| 5097c4a | to read |  | 5098a5c | 5098d9e | 5098f48 | no | open |
| 5097c5c | to read |  | 5097c80 | 5097fe9 | 50981a0 | no | open |
| 5097c6e | to read |  | 5098365 | 50986e0 | 5098897 | yes | open |

## The rest of the section

| VA | what | state |
|---|---|---|
| 5091154, 5091490, 50920c0 | filled triangle: 5091490 clips and sets up a line of the edge walk; fill mode at 0x508d085 (2, 3, else) and alpha at 0x508d083 choose the loop (opaque, blend, add, ..) | open, reached |
| 5092174, 5092238, 5092679..5092a71 | a family with its own patcher (four `jmp`s inside one function, by the byte at 0x508d085 and the alpha) | open, reached |
| 5092dd0, 5092e18 | a patcher (or stub) and a set-up / clip function | open, reached |
| 5092e18 .. 50977de | second family of rectangles, entries 50931ff..5093343, patcher 5092fdf, clip 5092e18 | open, reached: 5093355, 509488c, 5097a1c |
| 5097bd6 .. 5099049 | third family, entries 5097c4a, 5097c5c, 5097c6e | open, reached: 50986e0 |
| 5099994 .. 509a2ba | not read yet | open |
| AIM 515d000..515dec6 | 8 functions of the image library | open, 1 reached |
