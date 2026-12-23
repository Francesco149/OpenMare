# ASSEG: the drawing code of the SGL (0x508d000..0x509a2ba) and of AIM (0x515d000..0x515dec6)

The hand-written blitters of `ddraw_Dll.dll` and `AIM.dll`, from the disassembly, checked against retail's code on random input. The objects around them:
[`ddraw-dll.md`](ddraw-dll.md).

Hand-written assembler, writable and self-modifying. Every entry is `pushad; call clip; jmp body`; the operand of the `jmp` is rewritten once, at the start, by a
patcher per family (0x508d1e1, 0x5092fdf, 0x5097bd6, 0x5092dd0, 0x5092174; caller 0x5028bb0) after a look at the CPU flags in 0x506850c (bit 0x800000 MMX, 0x2000000 SSE).
**0x5002560 always clears the SSE bit, so the SSE bodies never run**; the plain ones run where an entry has no MMX body, or everywhere when the options file sets
0x5080bd4 ("no MMX"). Our C (`src/p3/manual/sgl_*.c`, `aim_pixels.c`) has one body per entry, equal to what runs by default (MMX, else plain). No registers are handed over: arguments are globals.

What the MMX code does to a channel: products are cut, never rounded (`s c >> 8`), alpha takes the same formula as the colours (the plain code writes 255 there),
and a blend is `d + ((s - d) a >> 8)`, rounded down.

Checked by `native.py sgl_blit | sgl_stretch | sgl_fill | aim_pixels`: random surfaces, odd widths, strides and starts, clipping on and off, the whole target
surface and the argument block compared; 0 differences. The section's own scratch (loop counters, prepared colours) is not reproduced; `rhs.py` PATCHED_CODE names it.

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
| 50931ff | copy but for the key | 32 | 509352d | - | 5093629 | no | `sgl_stretch.c` |
| 5093211 | blend by the source alpha, times colour | 32 | 5093752 | 5093de5 | 5093f36 | no | `sgl_stretch.c` |
| 5093223 | as 211 | 32 | 5093984 | 5093de5 | 5093f36 | no | `sgl_stretch.c` |
| 5093235 | as 211 | 32 | 5093b2c | 5093de5 | 5093f36 | no | `sgl_stretch.c` |
| 5093247 | copy but for the key | 8 + palette | 50942e2 | - | 509440c | no | `sgl_stretch.c` |
| 5093259 | blend, times colour | 8 + palette | 5094567 | 509488c | 50949f3 | yes | `sgl_stretch.c` |
| 509326b | as 259 | 8 + palette | 5094ba9 | 509488c | 50949f3 | yes | `sgl_stretch.c` |
| 509327d | as 259 | 8 + palette | 5094db5 | 509488c | 50949f3 | yes | `sgl_stretch.c` |
| 509328f | add colour x source | 32 | 509504b | 509522f | 509536f | no | `sgl_stretch.c` |
| 50932a1 | add | 32 | 50954b8 | 509565e | 5095768 | no | `sgl_stretch.c` |
| 50932b3 | add colour x source | 8 + palette | 509587b | 5095aae | 5095c39 | no | `sgl_stretch.c` |
| 50932c5 | add | 8 + palette | 5095dcd | 5095f91 | 50960cc | no | `sgl_stretch.c` |
| 50932d7 | copy | 32 | 5093355 | - | 5093432 | yes | `sgl_stretch.c` |
| 50932e9 | copy | 8 + palette | 50940d1 | - | 50941b6 | no | `sgl_stretch.c` |
| 50932fb | multiply by colour x source | 32 | 5096218 | 50963de | 5096563 | no | `sgl_stretch.c` |
| 509330d | multiply | 32 | 50966f1 | 5096830 | 5096980 | no | `sgl_stretch.c` |
| 509331f | multiply x 2, saturated | 32 | 5096ad9 | 5096c72 | 5096dc2 | no | `sgl_stretch.c` |
| 5093331 | multiply by colour x source | 8 + palette | 5096f1b | 509712a | 50972f2 | no | `sgl_stretch.c` |
| 5093343 | multiply | 8 + palette | 50974c3 | 509764b | 50977de | no | `sgl_stretch.c` |
| 5097c4a | smooth copy | 32 | 5098a5c | 5098d9e | 5098f48 | no | `sgl_stretch.c` |
| 5097c5c | smooth multiply | 32 | 5097c80 | 5097fe9 | 50981a0 | no | `sgl_stretch.c` |
| 5097c6e | smooth multiply x 2 | 32 | 5098365 | 50986e0 | 5098897 | yes | `sgl_stretch.c` |

The entries from 50931ff on stretch: they also take the size in the source (0x508d060) and walk it in 16.16 steps, cut, from half a step in. The last three
interpolate between four pixels (17.15). Their quirk: the four corners are fetched again only when the fraction did not grow, so a picture that is made smaller
is drawn here and there from the column before.

## Which entry a blit takes (`0x5014050`)

Inputs: the source's blend mode (`+0x37`, copied to `0x508d085`), its flags (`+0x34`), the constant colour, and whether it has a palette.
"White" is a constant colour of `0xffffffff`; modes 2 and 3 and 5 compare only the RGB part.

| mode | source flags (first match) | colour | 32-bit entry | with palette |
|---|---|---|---|---|
| 1 | `flags & 7 == 7` | white | 508d410 (keyed copy) | 508d458 |
| 1 | `flags & 7 == 7` | other | 508d446 | 508d48e |
| 1 | `flags & 3 == 3`, or `flags & 0x8000` | white | 508d422 (source alpha) | 508d47c |
| 1 | `flags & 3 == 3`, or `flags & 0x8000` | other | 508d446 | 508d48e |
| 1 | bit 0 clear | white | 508d4e8 (copy) | 508d4fa |
| 1 | bit 0 clear | other | 508d434 | 508d46a |
| 1 | else (bit 0 set) | white | 508d4e8 | 508d4fa |
| 1 | else | alpha `0xff` | 508d434 | 508d46a |
| 1 | else | alpha below `0xff`, RGB not white / white | 508d446 / 508d422 | 508d48e / 508d47c |
| 2 | any | RGB not white / white | 508d50c / 508d51e | 508d542 / 508d554 |
| 3 | any | RGB not white / white | 508d4a0 / 508d4b2 | 508d4c4 / 508d4d6 |
| 5 | any | any | 508d530 | 508d4fa (plain copy) |
| other | any | any | 508d4e8 | 508d4fa |

When source and destination sizes differ, the same choice is made among the stretch entries (`50931ff` on, same order). If the source also has flag
`0x10` and neither side shrinks, copy, multiply and multiply x 2 of 32-bit sources take the smooth entries (`5097c4a`, `5097c5c`, `5097c6e`).

## The rest of the section

| VA | what | C |
|---|---|---|
| 5091154, 5091490 | a **line** (IDA's notes call it a triangle): clips, sets up a 32-bit fraction walk; mode at 0x508d085 (2 multiply, 3 add, else blend by the alpha of the colour, 255 = opaque) | `sgl_fill.c`, reached |
| 5092174, 50921fb, 50920c0 | a filled rectangle, same modes; arguments y, x, h, w at 0x5063de0 | `sgl_fill.c`, reached |
| 5092fdf, 5097bd6, 5092dd0 | patchers for the processor; 5092dd0 is empty | `sgl_stretch.c` |
| 5091c65..50920b3 | a second line clipper | not needed: no caller, no pointer, no export |
| 5092b80..5092dc0 | halving a picture for mipmaps (AIM has its own copy) | not needed: no caller |
| 5099774..509a2ba | a text drawer for bitmap fonts of 16-bit pixels | not needed: no caller; only its alignment variable 0x5099534 is used by the emitted code |

Quirks: a multiplied rectangle has the two middle pixels of every four changed places ([engine-quirks](engine-quirks.md) 119); clipped lines begin with half a step in the fraction,
unclipped ones with none, so the two differ by a pixel here and there.

## AIM (`aim_pixels.c`)

| entry | what | reached |
|---|---|---|
| 515d024, 515d04a, 515d04f | halves a picture (colours weighted by alpha), one row, one column | - |
| 515d630 | patcher | yes |
| 515d667, 515dde0 | 32 and 24 bits to 16 without alpha; 5-6-5 and 5-5-5 have a loop of their own | - |
| 515dad7, 515dbe3 | 32 and 24 bits to 16 with alpha | - |

Not needed, no caller: 515d029 (MMX halving), 515d418 (doubling), 515dcc8 (between two 16-bit formats).
