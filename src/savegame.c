/*
 * savegame.c — the binary save-game (de)serialization port.
 *
 * Ports the container codec FUN_006387e0 (@ 0x006387e0), the engine's
 * bitstream LZSS used for every `.pat`/`.pst` save member and every `.rou`
 * trade-route file. See savegame.h for the API contract and the stream layout,
 * docs/findings/save-game-format.md for the load-save chain, and
 * engine-quirks.md #90 for the codec quirk.
 *
 * The algorithm is transcribed byte-for-byte from FUN_006387e0's disassembly
 * (r2: `pdf @ 0x6387e0`); the two lookup tables are dumped from the binary
 * (DEC @ 0x6c7b68 stride 8 = {bits, base}; the all-ones masks @ 0x6c7bcc are
 * just 2^n-1 and are folded into the code). It agrees with the independent
 * p3-lib/p3-rou reference (which has a transcription typo in its second mask
 * table, index 13 — avoided here by deriving the masks arithmetically).
 */
#include "savegame.h"

#include <stdlib.h>

/* DEC[t] = {number of raw offset bits, offset base}, retail table @ 0x6c7b68
 * (stride 8: field_0 @ +0, field_4 @ +4). base[t] = 2^(t+1)-2; bits[t] = t+1. */
static const struct { uint8_t bits; uint8_t base; } DEC[8] = {
    {1, 0x00}, {2, 0x02}, {3, 0x06}, {4, 0x0e},
    {5, 0x1e}, {6, 0x3e}, {7, 0x7e}, {8, 0xfe},
};

/*
 * Bit cursor over the stored byte stream. Retail loads 32-bit little-endian
 * words and shifts right (consuming the LSB first); reading LSB-first from the
 * byte stream is bit-identical and never over-reads the word padding. `ok`
 * clears on any read past the end (the defensive bound retail omits).
 */
typedef struct {
    const uint8_t *data;
    size_t         nbits;   /* total readable bits = srclen*8 */
    size_t         pos;     /* current bit position */
    int            ok;
} bitreader_t;

static uint32_t br_get(bitreader_t *br, unsigned n)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < n; i++) {
        if (br->pos >= br->nbits) { br->ok = 0; return 0; }
        v |= (uint32_t)((br->data[br->pos >> 3] >> (br->pos & 7)) & 1u) << i;
        br->pos++;
    }
    return v;
}

int savegame_decompress(const uint8_t *src, size_t srclen,
                        uint8_t **out, size_t *outlen)
{
    if (out)    *out = NULL;
    if (outlen) *outlen = 0;
    if (!src || !out || !outlen || srclen < 4)
        return 0;

    /* Little-endian int32 header, endianness-independent. */
    uint32_t uh = (uint32_t)src[0] | ((uint32_t)src[1] << 8) |
                  ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
    int32_t header = (int32_t)uh;

    if (header <= 0) {
        /* STORED (`-header` raw bytes) or empty (header == 0). */
        size_t n = (header == 0) ? 0 : (size_t)(-(int64_t)header);
        if (srclen - 4 < n)
            return 0;                       /* truncated stored payload */
        uint8_t *buf = malloc(n ? n : 1);   /* always a free-able allocation */
        if (!buf)
            return 0;
        for (size_t i = 0; i < n; i++)
            buf[i] = src[4 + i];
        *out = buf;
        *outlen = n;
        return 1;
    }

    /* COMPRESSED: `header` is the exact decompressed length. */
    size_t len = (size_t)header;
    uint8_t *buf = malloc(len);
    if (!buf)
        return 0;

    bitreader_t br = { src, srclen * 8u, 32, 1 };   /* stream starts past hdr */
    size_t o = 0;
    while (o < len) {
        if (br_get(&br, 1) == 0) {                  /* literal byte */
            uint32_t byte = br_get(&br, 8);
            if (!br.ok)
                goto fail;
            buf[o++] = (uint8_t)byte;
            continue;
        }
        /* back-reference */
        uint32_t t   = br_get(&br, 3);
        uint32_t raw = br_get(&br, DEC[t].bits);
        if (!br.ok)
            goto fail;
        uint32_t off_mag = (uint32_t)DEC[t].base + raw;

        /* Copy length: 2 + a run of e-bit groups (e from 2), continuing while
         * a group reads all-ones (2^e-1). */
        size_t   count = 2;
        unsigned e = 2;
        for (;;) {
            uint32_t v = br_get(&br, e);
            if (!br.ok)
                goto fail;
            count += v;
            if (v != ((1u << e) - 1u))
                break;
            if (++e > 31)                           /* defensive: absurd run */
                goto fail;
        }

        /* Source = o - off_mag - 1; copy byte-at-a-time so an overlapping run
         * (source inside the copied span) replicates, as in LZ77. */
        if ((size_t)off_mag + 1 > o)                /* underflow guard */
            goto fail;
        if (count > len - o)                        /* overrun guard */
            goto fail;
        size_t srcpos = o - (size_t)off_mag - 1;
        for (size_t i = 0; i < count; i++)
            buf[o + i] = buf[srcpos + i];
        o += count;
    }

    *out = buf;
    *outlen = o;
    return 1;

fail:
    free(buf);
    return 0;
}
