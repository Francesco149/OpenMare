/*
 * savegame.h — the binary save-game (de)serialization port.
 *
 * Patrician 3 saves the world as a pair of CPR members per slot:
 *   <prefix>\<name>.pat   — the main game/economy state
 *   <prefix>\<name>.pst   — the second state half
 * where <prefix> selects the save class (retail strings):
 *   Save_Ein\  single-player   Save_Mehr\ multiplayer
 *   Save_Kam\  campaign         MISSAV\    mission/scenario
 * The shipped scenarios live in the base archive as MISSAV members
 * (`missav\1.pat`+`missav\Tut0.pst`, …) — the ready-made fixtures this port
 * validates against, since a *fresh* game generates its economy procedurally
 * (RNG-seeded, non-deterministic — see docs/findings/determinism.md #4).
 *
 * Both members are stored through one container codec — the engine's
 * bitstream LZSS, FUN_006387e0 (@ 0x006387e0), the same routine that packs the
 * `.rou` trade-route files (reproduced independently in p3-lib/p3-rou). Every
 * `.pat`/`.pst` (and `.rou`) begins with the codec's 4-byte length header, so
 * decompression is the gate to reading any of them. That codec is what this
 * module ports first (savegame_decompress); the two record deserializers
 * (the `.pat`/`.pst` decoders @ 0x549f40 / 0x54da60) and the version-gated
 * descriptor header (@ 0x547be0) land on top of it (scoped, not yet ported).
 *
 * Full RE + the load-save chain (0x4335b0 entry → 0x547be0 header → 0x5476e0
 * loader → the two deserializers) + the record field maps:
 * docs/findings/save-game-format.md, docs/findings/economy-records.md. Codec
 * quirk: docs/findings/engine-quirks.md #90.
 */
#ifndef OPENMARE_SAVEGAME_H
#define OPENMARE_SAVEGAME_H

#include <stddef.h>
#include <stdint.h>

/*
 * savegame_decompress — the container codec (FUN_006387e0).
 *
 * Decodes one whole codec stream (`src`, `srclen` bytes) into a freshly
 * malloc'd buffer returned via `*out` (`*outlen` bytes). The caller owns and
 * frees `*out`. Returns 1 on success, 0 on a malformed/short input or malloc
 * failure (with `*out = NULL`, `*outlen = 0`).
 *
 * Stream layout (byte 0):
 *   int32 header:
 *     > 0  → COMPRESSED; `header` is the exact decompressed byte count. The
 *            LZSS bitstream follows at byte 4.
 *     < 0  → STORED; `-header` raw bytes follow at byte 4, copied verbatim.
 *     == 0 → empty (0-byte output; `*out` is a valid free-able allocation).
 *   (Retail's loader @ 0x5476e0 pre-sizes its output buffer from
 *    `header & 0x3fffffff` — the top two bits are codec flags, always clear in
 *    the shipped saves — and only routes header>0 through the codec; the
 *    stored/empty forms it reads inline. This function honours all three the
 *    way FUN_006387e0 itself does, so it is a faithful drop-in for any caller.)
 *
 * The LZSS bitstream is read LSB-first (retail loads 32-bit little-endian words
 * and shifts right; that is bit-for-bit identical to walking the byte stream
 * LSB-first, so this port does the simpler, over-read-free byte walk). Tokens:
 *   1 bit == 0 → literal: the next 8 bits are one output byte.
 *   1 bit == 1 → back-reference:
 *       3 bits            = chunk type t (0..7)
 *       DEC[t].bits bits  = raw; distance = ~(DEC[t].base + raw) as int32,
 *                           i.e. copy source = out_len - (DEC[t].base+raw) - 1
 *       count            = 2 + a run of all-ones groups: with e starting at 2,
 *                           read e bits `v`, add to count, and while v is the
 *                           e-bit all-ones (2^e-1) bump e and read again.
 *       then copy `count` bytes from the source, one at a time so overlapping
 *       (source within the copied span) runs replicate — classic LZ77.
 * The (bits,base) table DEC and the copy semantics are byte-verified against
 * FUN_006387e0's disassembly (tables @ 0x6c7b68 / masks @ 0x6c7bcc). Quirk #90.
 *
 * Defensive deviation (house style): retail trusts the archive and never
 * bounds-checks the input cursor (it word-loads, over-reading up to 3 bytes of
 * the compressor's word padding). This port returns 0 rather than read past
 * `srclen`, and rejects a back-reference whose source underflows the output —
 * neither fires on well-formed streams.
 */
int savegame_decompress(const uint8_t *src, size_t srclen,
                        uint8_t **out, size_t *outlen);

/*
 * savegame_compress — the compressor side of the codec: FUN_0054c410 →
 * FUN_006381e0 (hand-written asm, 0x6381e0..0x6387dc).
 *
 * Packs `len` bytes of `src` into `dst`, which must hold `len + 4` bytes (the
 * save writer FUN_005472f0 allocates exactly that), and returns the stream's
 * byte count — the file retail writes. Inputs under 16 bytes, and inputs whose
 * packed form would reach `len` bytes, come out STORED (header -len + the raw
 * bytes); everything else as the LZSS bitstream above, with retail's exact
 * token choices (a 510-position window over u16-keyed hash chains, the
 * equal-byte run shortcut, first-longest match), so the output is retail's
 * byte for byte. Returns 0 only on malloc failure.
 */
size_t savegame_compress(const uint8_t *src, size_t len, uint8_t *dst);

#endif /* OPENMARE_SAVEGAME_H */
