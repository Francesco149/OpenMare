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

/* ══ the compressor: FUN_0054c410 → FUN_006381e0 (hand-written asm) ═════════
 *
 * The save writer FUN_005472f0 serializes the state into a buffer of `len`
 * bytes and packs it with FUN_0054c410(src, dst, len) into a `len + 4` buffer;
 * the file is exactly the returned byte count. FUN_0054c410 mallocs the two
 * work tables and calls FUN_006381e0, a pusha/popa asm routine over globals
 * @ 0x6c7b20..0x6c7cb8, register calling conventions:
 *   0x6382a4  init: the head table (0x10000 dwords @ [0x6c7b30], one chain per
 *             u16 key = in[i] | in[i+1] << 8) zeroed, cursors reset
 *   0x638434  insert(esi): a node of the 510-node ring @ [0x6c7b34] (12 bytes:
 *             {pos, next = older, prev = newer}) at the head of its key's
 *             chain; once 510 inserts are done the slot's old node — the
 *             oldest, i.e. a chain's tail — is unlinked first
 *   0x6384d4  one token at esi; returns ecx = how many positions to insert
 *   0x638728  the bit writer (eax = value, edx = bit count), LSB-first into
 *             32-bit words; a word store that brings the output to >= len
 *             unwinds into 0x638274: the STORED form (header = -len, raw bytes)
 *   0x638274  stored (also for len < 16)
 * Every distinctive choice below is the asm's: the run shortcut (in[i] ==
 * in[i+1] with >= 3 equal bytes → a literal + a distance-0 copy, no chain
 * search), the chain walk keeping the FIRST longest match (strictly longer
 * replaces) and stopping at a match that reaches the end, no length cap, the
 * trailing literal when one byte is left, and the final word always stored
 * (a zero word when the bit cursor sits on a word boundary).
 */
#define SGC_RING 510                    /* 0x1fe: nodes in the ring @ [0x6c7b34] */

typedef struct { size_t pos; int next, prev; } sgc_node_t;   /* -1 = retail's NULL */

typedef struct {
    const uint8_t *in;
    size_t         len;
    uint8_t       *out;
    size_t         written;             /* 0x6c7b2c */
    uint32_t       acc;                 /* 0x6c7b54 */
    unsigned       bitpos;              /* 0x6c7b50 */
    int           *heads;               /* [0x6c7b30], 0x10000 entries */
    sgc_node_t     ring[SGC_RING];      /* [0x6c7b34] */
    int            slot;                /* 0x6c7b48 */
    size_t         count;               /* 0x6c7b4c: inserts so far */
} sgc_t;

static void sgc_store32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* 0x638728; returns 0 when retail unwinds to the stored form */
static int sgc_put(sgc_t *c, uint32_t v, unsigned n)
{
    c->acc |= v << c->bitpos;           /* bitpos < 32 here */
    c->bitpos += n;
    if (c->bitpos < 32)
        return 1;
    sgc_store32(c->out + c->written, c->acc);
    c->written += 4;
    if (c->len <= c->written)
        return 0;
    if (c->bitpos == 32) {
        c->bitpos = 0;
        c->acc = 0;
    } else {
        c->bitpos -= 32;
        c->acc = v >> (n - c->bitpos);
    }
    return 1;
}

static unsigned sgc_key(const sgc_t *c, size_t i)
{
    /* retail word-loads [esi]; at i == len - 1 (only a node inserted by a match
     * that reaches the end, never searched afterwards) it reads one byte past the
     * input — any value is output-neutral */
    return c->in[i] | (i + 1 < c->len ? (unsigned)c->in[i + 1] << 8 : 0u);
}

/* 0x638434 (+ the caller's inc [0x6c7b4c]) */
static void sgc_insert(sgc_t *c, size_t i)
{
    if (c->count >= SGC_RING) {
        if (c->slot == SGC_RING)
            c->slot = 0;
        sgc_node_t *r = &c->ring[c->slot];
        if (r->prev >= 0)
            c->ring[r->prev].next = -1;
        else
            c->heads[sgc_key(c, r->pos)] = -1;
    }
    unsigned k = sgc_key(c, i);
    int old = c->heads[k];
    if (old >= 0)
        c->ring[old].prev = c->slot;
    c->heads[k] = c->slot;
    c->ring[c->slot].pos = i;
    c->ring[c->slot].next = old;
    c->ring[c->slot].prev = -1;
    c->slot++;
    c->count++;
}

/* 0x6384d4: one token at *pi (the run shortcut advances it by one); returns the
 * number of positions the caller inserts, 0 = unwind to stored */
static size_t sgc_token(sgc_t *c, size_t *pi)
{
    const uint8_t *in = c->in;
    size_t i = *pi, src = 0, mlen = 0;

    if (in[i] == in[i + 1]) {
        size_t n = 1;
        for (size_t p = i + 2; p < c->len && in[p] == in[i + n]; p++)
            n++;
        if (n >= 2) {
            src = i;
            mlen = n;
            if (!sgc_put(c, (uint32_t)in[i] << 1, 9))
                return 0;
            sgc_insert(c, i);
            *pi = ++i;
            goto encode;
        }
    }
    int node = c->heads[sgc_key(c, i)];
    if (node < 0)
        return sgc_put(c, (uint32_t)in[i] << 1, 9) ? 1 : 0;
    do {
        size_t p0 = c->ring[node].pos, n = 2;
        for (size_t p = i + 2;; p++, n++) {
            if (p >= c->len) {
                src = p0;
                mlen = n;
                goto encode;
            }
            if (in[p] != in[p0 + n])
                break;
        }
        if (mlen < n) {
            src = p0;
            mlen = n;
        }
        node = c->ring[node].next;
    } while (node >= 0);

encode:;
    /* distance d = i - src - 1 → flag 1, type t (3 bits), t + 1 raw bits above base 2^(t+1) - 2 */
    uint32_t d = (uint32_t)(i - src - 1);
    unsigned t = 0;
    while (t < 7 && d > (2u << (t + 1)) - 3u)   /* 1, 5, 13, 29, 61, 125, 253 */
        t++;
    uint32_t base = (2u << t) - 2u;
    if (!sgc_put(c, ((d - base) << 4) | (t << 1) | 1u, 5 + t))
        return 0;
    /* count - 2 as all-ones groups of e = 2, 3, … bits (masks @ 0x6c7bcc) */
    uint32_t rest = (uint32_t)(mlen - 2);
    unsigned e = 2;
    while (rest >= (1u << e) - 1u) {
        rest -= (1u << e) - 1u;
        if (!sgc_put(c, (1u << e) - 1u, e))
            return 0;
        e++;
    }
    if (!sgc_put(c, rest, e))
        return 0;
    return mlen;
}

static size_t sgc_stored(const uint8_t *src, size_t len, uint8_t *dst)
{
    sgc_store32(dst, (uint32_t)-(int32_t)len);  /* 0x638274 */
    for (size_t i = 0; i < len; i++)
        dst[4 + i] = src[i];
    return len + 4;
}

size_t savegame_compress(const uint8_t *src, size_t len, uint8_t *dst)
{
    if (len < 16)
        return sgc_stored(src, len, dst);
    sgc_t *c = malloc(sizeof *c);
    int *heads = malloc(0x10000 * sizeof *heads);
    if (!c || !heads) {
        free(c);
        free(heads);
        return 0;
    }
    for (size_t k = 0; k < 0x10000; k++)
        heads[k] = -1;
    *c = (sgc_t){ .in = src, .len = len, .out = dst, .heads = heads };

    size_t i = 0;
    if (!sgc_put(c, (uint32_t)len, 32) || !sgc_put(c, (uint32_t)src[0] << 1, 9))
        goto stored;
    sgc_insert(c, i++);
    do {
        size_t n = sgc_token(c, &i);
        if (!n)
            goto stored;
        while (n--)
            sgc_insert(c, i++);
    } while (i < len - 1);
    if (i != len && !sgc_put(c, (uint32_t)src[i] << 1, 9))
        goto stored;
    sgc_store32(c->out + c->written, c->acc);   /* always one more word */
    size_t w = c->written + 4;
    free(heads);
    free(c);
    return w;

stored:
    free(heads);
    free(c);
    return sgc_stored(src, len, dst);
}
