// The packer of the save games: retail's machine code and manual/lzss.c on the same input; packed bytes, all variables, chains and heads must be equal.
// images: p3
// ports: lzss.c
// further arguments: files to pack whole (saves)
#include "nrt.h"
extern void lzss_compress(void);

#define STATE 0x6c7b20u
#define STATE_SIZE 0x19cu
#define HEADS_SIZE 0x40000u
#define NODES_SIZE 0x17e8u
#define MAXN 0x4000000u
static uint8_t *src, *dst[2], *heads, *nodes, *heads1;
static uint8_t nodes1[NODES_SIZE], state0[STATE_SIZE], state1[STATE_SIZE];
static uint32_t packed, stored;

static int one(uint32_t n, const char *what, uint32_t seed)
{
    uint32_t *z = (uint32_t *)STATE;
    for (int side = 0; side < 2; side++) {
        memcpy(z, state0, STATE_SIZE);
        z[0] = (uint32_t)src; z[1] = (uint32_t)dst[0]; z[2] = n; z[4] = (uint32_t)heads; z[5] = (uint32_t)nodes;
        memset(nodes, 0xcd, NODES_SIZE);
        memset(heads, 0xcd, HEADS_SIZE);
        memset(dst[0], 0xcd, n + 64);
        if (side) lzss_compress();
        else {
            __asm__ volatile("push %%ebp; call *%0; pop %%ebp" :: "a"(0x6381e0) : "ebx", "ecx", "edx", "esi", "edi", "memory", "cc");
            memcpy(state1, z, STATE_SIZE); memcpy(nodes1, nodes, NODES_SIZE); memcpy(heads1, heads, HEADS_SIZE); memcpy(dst[1], dst[0], n + 64);
        }
    }
    const char *d = memcmp(dst[0], dst[1], n + 64) ? "output" : memcmp(z, state1, STATE_SIZE) ? "state" :
                    memcmp(nodes, nodes1, NODES_SIZE) ? "nodes" : memcmp(heads, heads1, HEADS_SIZE) ? "heads" : 0;
    if (*(int32_t *)dst[1] < 0) stored++; else packed++;
    if (d) out("DIFF %s: %s n=%u round %u\n", d, what, n, seed);
    return d != 0;
}

static int oracle(uint32_t rounds, int argc, char **argv)
{
    static const char *const KIND[] = { "random", "one byte", "two letters", "copies", "long runs", "text-like", "sparse" };
    int bad = 0;
    src = map_at(0, MAXN + 0x1000); dst[0] = map_at(0, MAXN + 0x1000); dst[1] = map_at(0, MAXN + 0x1000);
    heads = map_at(0, HEADS_SIZE); heads1 = map_at(0, HEADS_SIZE); nodes = map_at(0, 0x2000);
    memcpy(state0, (void *)STATE, STATE_SIZE);
    for (int i = 0; i < argc; i++) {
        int32_t fd = file_open(argv[i]);
        if (fd < 0) { out("no file %s\n", argv[i]); return 1; }
        uint32_t n = file_read(fd, src, MAXN); file_close(fd);
        if (n) bad += one(n, argv[i], 0);
        out("file %s: %u -> %u bytes%s\n", argv[i], n, ((uint32_t *)STATE)[3], *(int32_t *)dst[0] < 0 ? " (stored)" : "");
    }
    for (uint32_t r = 0; r < rounds && bad < 10; r++) {
        uint32_t kind = r % 7, n, i = 0;
        switch (rnd_below(4)) {
        case 0: n = 1 + rnd_below(40); break;                    /* around the shortest packed size */
        case 1: n = 490 + rnd_below(560); break;                 /* around one and two windows */
        case 2: n = 1 + rnd_below(5000); break;
        default: n = 1 + rnd_below(r % 50 ? 3000 : 200000);
        }
        uint32_t letters = 1 + rnd_below(6), stretch = 1 + rnd_below(600);
        while (i < n + 2) {                                      /* two bytes more: retail reads one behind the end */
            uint32_t k = 1;
            switch (kind) {
            case 0: src[i++] = (uint8_t)rnd(); break;
            case 1: src[i++] = (uint8_t)r; break;
            case 2: src[i++] = (uint8_t)rnd_below(1 + letters); break;
            case 3:
                k = 1 + rnd_below(stretch);
                if (i < 3 || !rnd_below(4)) { while (k-- && i < n + 2) src[i++] = (uint8_t)rnd(); }
                else { uint32_t back = 1 + rnd_below(i < 700 ? i : 700); while (k-- && i < n + 2) { src[i] = src[i - back]; i++; } }
                break;
            case 4: { uint8_t c = (uint8_t)rnd_below(3); k = 1 + rnd_below(stretch * 3); while (k-- && i < n + 2) src[i++] = c; break; }
            case 5: src[i++] = (uint8_t)("etaoin shrdlu"[rnd_below(1 + rnd_below(13))]); break;
            default: src[i++] = rnd_below(1 + letters * 4) ? 0 : (uint8_t)rnd();
            }
        }
        bad += one(n, KIND[kind], r);
    }
    out("lzss: %u packed, %u stored, %d differences\n", packed, stored, bad);
    return bad;
}
