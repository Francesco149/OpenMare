/* lzss.c — the packer of the save games (0x6381e0..0x6387e0), in retail one unit of hand-written assembler with its arguments in registers.
 *
 * The packed block: a dword with the length of the data, then a bit stream in little-endian dwords, lowest bit first:
 *   literal   0, 8 bits                                         a byte
 *   match     1, class (3 bits), offset (1, 2, 3 .. 8 bits)     how far back, 0 = the byte before; class c covers 2^(c+1) distances
 *             then the length - 2 in groups of 2, 3, 4 .. bits: a group of ones says that a longer group follows
 * A block that would not get smaller is stored: a dword with the negative length, then the bytes.
 *
 * A match is looked for through hash chains over the last 510 positions (key = the two bytes at the position). */
#include "../p3rt.h"

PORT_MANUAL(0x6381e0)   /* lzss_compress */
PORT_MANUAL(0x638274)   /* lzss_emit_stored */
PORT_MANUAL(0x6382a4)   /* lzss_compress_init */
PORT_MANUAL(0x638434)   /* lzss_insert */
PORT_MANUAL(0x6384d4)   /* lzss_next_token */
PORT_MANUAL(0x638728)   /* lzss_write_bits */

enum {
    MIN_PACKED = 16,                    /* shorter input is always stored */
    WINDOW     = 510,                   /* positions the chains hold */
    HASH_HEADS = 0x10000,
    LITERAL_BITS = 9,
    LENGTH_BITS_FIRST = 2,              /* the first group of a length */
    LENGTH_CLASSES = 9,
};

/* one position of the window; the chain runs from the newest to the oldest */
typedef struct lzss_node { const uint8_t *pos; struct lzss_node *older, *newer; } lzss_node;

/* the packer's variables, where retail has them; the caller (archive_compress) fills in src, dst, src_size, heads and nodes */
typedef struct {
    const uint8_t *src;                 /* 6c7b20 */
    uint32_t *dst;                      /* 6c7b24 */
    int32_t src_size;                   /* 6c7b28 */
    int32_t packed_size;                /* 6c7b2c: the result, in bytes */
    lzss_node **heads;                  /* 6c7b30: HASH_HEADS entries */
    lzss_node *nodes;                   /* 6c7b34: a ring of WINDOW nodes */
    const uint8_t *end, *last;          /* 6c7b38: behind the last byte, the last byte */
    uint32_t *out;                      /* 6c7b40 */
    lzss_node *nodes_copy;              /* 6c7b44: never read */
    int32_t next_node;                  /* 6c7b48 */
    int32_t inserted;                   /* 6c7b4c: positions entered so far */
    int32_t bit_count;                  /* 6c7b50: bits waiting in `bits` */
    uint32_t bits;                      /* 6c7b54 */
    const uint8_t *match;               /* 6c7b58 */
    int32_t match_len, match_total;     /* 6c7b5c: the first is used up while the length is written */
    uint32_t unused_64[25];
    int32_t group_bits;                 /* 6c7bc8 */
    int32_t group_max[32];              /* 6c7bcc: 2^n - 1 */
    int32_t length_histogram[LENGTH_CLASSES];   /* 6c7c4c: matches by the number of length groups; nobody reads it */
    uint32_t cleared[19];               /* 6c7c70: set to 0 and never used */
} lzss_state;
_Static_assert(offsetof(lzss_state, group_bits) == 0xa8 && offsetof(lzss_state, length_histogram) == 0x12c && sizeof(lzss_state) == 0x19c, "retail's layout");
#define Z (*(lzss_state *)0x6c7b20)

/* clears the chains and the cursors */
static void lzss_compress_init(void)
{
    P3_memset32(Z.heads, 0, HASH_HEADS);
    Z.nodes_copy = Z.nodes;
    Z.next_node = 0;
    Z.end = Z.src + Z.src_size;
    Z.last = Z.end - 1;
    Z.inserted = 0;
    Z.out = Z.dst;
    Z.packed_size = 0;
    Z.bit_count = 0;
    Z.bits = 0;
    P3_memset32(Z.cleared, 0, 19);
    P3_memset32(Z.length_histogram, 0, LENGTH_CLASSES);
}

/* the uncompressed form: negative length, then the bytes (at least one: retail's loop tests at its end) */
void lzss_emit_stored(void)
{
    const uint8_t *s = Z.src;
    uint8_t *d = (uint8_t *)(Z.dst + 1);
    uint32_t n = (uint32_t)Z.src_size;
    Z.packed_size = (int32_t)(n + 4);
    *Z.dst = 0u - n;
    do *d++ = *s++; while (--n);
}

/* appends the low `count` bits of v.  False when the output has reached the size of the input: packing does not pay.
 * (Retail then rewrites return addresses on the stack so that the packer goes on at "store it".) */
static int lzss_write_bits(uint32_t v, int32_t count)
{
    Z.bits |= v << Z.bit_count;
    Z.bit_count += count;
    if (Z.bit_count < 32) return 1;
    *Z.out++ = Z.bits;
    Z.packed_size += 4;
    if (Z.src_size <= Z.packed_size) return 0;
    Z.bit_count -= 32;
    Z.bits = Z.bit_count ? v >> (count - Z.bit_count) : 0;
    return 1;
}

static inline uint32_t hash_at(const uint8_t *p) { return *(const uint16_t *)p; }     /* at the last byte this reads one byte behind the data, as retail does */

/* enters a position at the head of its chain; when the ring is full, the oldest position leaves (it is the last of its chain) */
static void lzss_insert(const uint8_t *pos)
{
    if (Z.inserted >= WINDOW) {
        if (Z.next_node == WINDOW) Z.next_node = 0;
        lzss_node *old = &Z.nodes[Z.next_node];
        if (old->newer) old->newer->older = 0;
        else Z.heads[hash_at(old->pos)] = 0;
    }
    lzss_node **head = &Z.heads[hash_at(pos)], *n = &Z.nodes[Z.next_node], *next = *head;
    if (next) next->newer = n;
    *head = n;
    n->pos = pos;
    n->older = next;
    n->newer = 0;
    Z.next_node++;
}

static int lzss_write_literal(uint8_t c) { return lzss_write_bits((uint32_t)c << 1, LITERAL_BITS); }

/* match, distance and length as bits */
static int lzss_write_match(const uint8_t *pos)
{
    int32_t dist = (int32_t)(pos - Z.match) - 1, class = 0;
    while (class < 7 && dist >= (4 << class) - 2) class++;               /* the classes begin at 0, 2, 6, 14, 30, 62, 126, 254 */
    if (!lzss_write_bits((uint32_t)(dist - ((2 << class) - 2)) << 4 | (uint32_t)class << 1 | 1, 5 + class)) return 0;

    Z.group_bits = LENGTH_BITS_FIRST;
    Z.match_total = Z.match_len;
    Z.match_len -= 2;
    while (Z.match_len >= Z.group_max[Z.group_bits]) {
        uint32_t ones = (uint32_t)Z.group_max[Z.group_bits];
        Z.match_len -= (int32_t)ones;
        if (!lzss_write_bits(ones, Z.group_bits)) return 0;
        Z.group_bits++;
    }
    if (!lzss_write_bits((uint32_t)Z.match_len, Z.group_bits)) return 0;
    Z.length_histogram[Z.group_bits - 1 > 7 ? 8 : Z.group_bits - 1]++;
    return 1;
}

/* writes the next literal, run or match; returns how many positions it covers (0: packing does not pay).
 * A run writes its first byte as a literal and enters it itself, so *pos moves by one. */
static int32_t lzss_next_token(const uint8_t **pos)
{
    const uint8_t *p = *pos;
    if (p[0] == p[1]) {                                                 /* a run: the match is the byte before */
        int32_t n = 1;
        while (p + n + 1 < Z.end && p[n + 1] == p[n]) n++;
        if (n >= 2) {
            Z.match = p;
            Z.match_len = n;
            if (!lzss_write_literal(*p)) return 0;
            lzss_insert(p);
            *pos = ++p;
            Z.inserted++;
            return lzss_write_match(p) ? Z.match_total : 0;
        }
    }
    const lzss_node *c = Z.heads[hash_at(p)];
    if (!c) return lzss_write_literal(*p) ? 1 : 0;
    Z.match_len = 0;
    for (; c; c = c->older) {                                           /* the longest, among equals the nearest */
        int32_t n = 2;
        while (p + n < Z.end && p[n] == c->pos[n]) n++;
        if (p + n >= Z.end) {                                           /* reaches the end of the data: taken even when a nearer one was as long */
            Z.match = c->pos;
            Z.match_len = n;
            break;
        }
        if (Z.match_len < n) {
            Z.match = c->pos;
            Z.match_len = n;
        }
    }
    return lzss_write_match(p) ? Z.match_total : 0;
}

static int lzss_pack(void)
{
    if (!lzss_write_bits((uint32_t)Z.src_size, 32)) return 0;
    const uint8_t *p = Z.src;
    if (!lzss_write_literal(*p)) return 0;
    lzss_insert(p++);
    Z.inserted++;
    do {
        int32_t n = lzss_next_token(&p);
        if (!n) return 0;
        do {
            lzss_insert(p++);
            Z.inserted++;
        } while (--n);
    } while ((int32_t)p < (int32_t)Z.last);
    if (p != Z.end && !lzss_write_literal(*p)) return 0;
    *Z.out = Z.bits;                                                    /* the last dword, written even when no bit is waiting */
    Z.packed_size += 4;
    return 1;
}

/* packs src into dst, which must have room for the data and four bytes more */
void lzss_compress(void)
{
    lzss_compress_init();
    if (Z.src_size < MIN_PACKED || !lzss_pack()) lzss_emit_stored();
}
