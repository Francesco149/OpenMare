/*
 * stats — the daily statistics roll, FUN_0054de90 (this = the STATISTICS object 0x6dfc90), and its callees:
 *   FUN_0054d010 node ctor · FUN_0054d1d0 town snapshot · FUN_0054d390 snapshot average · FUN_0054d6c0 push /
 *   FUN_0054d660 cut / FUN_0054d710 chain free · FUN_0054ca20 merchant-record ctor · FUN_0054ce20 merchant step ·
 *   FUN_0054c4c0 / 0054c520 / 0054c810 / 0054c940 the 112-byte entry (clear / capture / add / average).
 * Spec + quirks: docs/findings/game-world-tick.md §"FUN_0054de90".
 *
 * The records are retail heap records linked by 32-bit addresses; the port works on their byte images through
 * stats_env_t.mem (address -> bytes) and allocates / frees through the env, in retail's order, so a host whose
 * records ARE retail memory (rhost) runs it in place. x87: every float op is an m32 spill (x87_ops.py).
 */
#ifndef OPENMARE_STATS_H
#define OPENMARE_STATS_H

#include <stdint.h>
#include "worldtick.h"   /* gameworld_t */

#define STATS_ENTRY       0x70u    /* a merchant history entry (+0x6c = the back / list link) */
#define STATS_ENTRY_DATA  0x6cu    /* what FUN_0054c4c0 clears */
#define STATS_MREC        0x2310u  /* a merchant history record */
#define STATS_TOWN_REC    516u     /* one town in a snapshot node */
#define STATS_NODE        12u      /* {u32 n_towns, u32 data, u32 next} */

typedef struct {
    void     *ctx;
    uint8_t *(*mem)(void *ctx, uint32_t addr);          /* an address -> its bytes (NULL for 0) */
    uint32_t (*alloc)(void *ctx, uint32_t size);        /* retail operator new (0x64f7b9); 0 = failed */
    void     (*free)(void *ctx, uint32_t addr);         /* retail operator delete (0x64f7e2) */
    int16_t  (*merchant_4f9580)(void *ctx, uint8_t m, uint8_t home);   /* FUN_004f9580(merchant, home) */
    int16_t  (*merchant_4f73d0)(void *ctx, uint8_t m);  /* FUN_004f73d0(merchant) */
    const uint8_t *pool20;      /* GAME_WORLD+0x70: 20-byte records (FUN_005303b0) */
    uint16_t pool20_count;      /* GAME_WORLD+0x6 */
    uint16_t side_count;        /* SHIPS+0xf2 (word_6dd892) */
} stats_env_t;

/* FUN_0054de90 — one game day. `obj` = the STATISTICS object's bytes (0x6dfc90). Returns retail's year flag. */
int stats_daily(uint8_t *obj, gameworld_t *gw, const stats_env_t *env);

/* the entry primitives (exposed for host tests) */
void stats_entry_capture(uint8_t *e, gameworld_t *gw, const stats_env_t *env, uint16_t m);   /* FUN_0054c520 */
void stats_entry_add(uint8_t *e, const uint8_t *src);                                          /* FUN_0054c810 */
void stats_entry_average(uint8_t *e, uint16_t n);                                              /* FUN_0054c940 */

#endif
