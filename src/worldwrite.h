/*
 * worldwrite — the save WRITER: the `.pat` main state (FUN_00549cc0 + its sizer FUN_00549c60) and the `.pst`
 * logbook (FUN_0054d870 + sizer FUN_0054d7f0), each the inverse of a worldsave.c reader.
 *
 *   FUN_00549cc0  header (0x85AFFE + the 0x4c settings image + 3 dwords), then seven sub-writers, each followed by
 *                 the 0xAFFE dword:
 *     FUN_0052f870  GAME_WORLD     (sizer FUN_0052f760)  → towns FUN_0051b330, townext FUN_006335a0 (+ the AI
 *                                   trader FUN_00627920), gw70 FUN_004d3250, offices FUN_004fed50, merchants
 *                                   FUN_004f4010, the +0xe8 blob FUN_00535160, slots FUN_0052bb30, nodes FUN_00533d10
 *     FUN_00504010  SHIPS          (FUN_00503f70)        → siderecs FUN_004fde30, ships FUN_005177d0 / FUN_005162d0,
 *                                   convoys FUN_005013d0, fleets FUN_005137e0 (+ map FUN_004f9680)
 *     FUN_004d62b0  pending ops    (FUN_004d6270)        → FUN_0051a8d0
 *     FUN_004d4b60  route ring     (FUN_004d4b40)
 *     FUN_004d80f0  scheduler      (FUN_004d8080)        → opcode 27 waypoints, 52 → FUN_004f39e0
 *     FUN_00611950  AI players     (FUN_006118f0)        → vtbl+0xc: FUN_00604220 (class 0x67ad44) / FUN_005fbea0
 *                                   (0x67aaa0); units FUN_0061a790 + FUN_00626310; routes FUN_00602e20
 *     FUN_00511c60  names          (FUN_00511b90)
 *
 * Retail-layout form (the same seam as src/stats.c): every object is a retail record addressed by its 32-bit
 * retail address and read through env->mem; retail's globals are read at their retail addresses too. A host whose
 * records ARE retail memory (rhost) runs the writers in place; a host test builds an arena with retail's layout
 * (tests/test_worldwrite.c: the adapter from worldsave.c's ws_* images). Writers emit into a host buffer `d` and
 * return the end — the thiscall(obj, dst) → end shape, so each one is hooked on its own.
 *
 * Writers and sizers are NOT pure — transcribed as retail does them: the GAME_WORLD writer marks every free office
 * slot (+0x2c4 := 0xffff), the names writer NUL-terminates each list entry in its pool, the extended AI class sets
 * +0x5e; the blob sizer FUN_005350f0 drops (frees) slot blocks of departed merchants, the ship sizer FUN_00516280
 * clears +0x36 of route-less ships, the .pst sizer recounts its record / chain counts. Retail always runs the
 * sizer first (FUN_005472f0).
 */
#ifndef OPENMARE_WORLDWRITE_H
#define OPENMARE_WORLDWRITE_H

#include <stdint.h>

/* retail singletons / globals the writers read */
#define WW_GW        0x6de4a0u   /* GAME_WORLD */
#define WW_SHIPS     0x6dd7a0u   /* SHIPS container */
#define WW_PENDOPS   0x6dd730u
#define WW_RING      0x6dd728u   /* the 0xdc-record ring (the .pat's fourth block) */
#define WW_SCHED     0x6dd73cu   /* the scheduler / timer wheel */
#define WW_AIMGR     0x6e55d0u   /* the AI-player manager (the object itself) */
#define WW_NAMES     0x6ddaa0u
#define WW_PST       0x6dfc90u   /* the logbook / statistics singleton */
#define WW_TOWNEXT_P 0x6df270u   /* -> the per-town 0x1024 side array */
#define WW_SETTINGS_P 0x6cc3e8u  /* -> the save-header settings record (0x4c bytes go to the file) */
#define WW_CUR_MERCHANT 0x6dfc14u/* the player's merchant index */
#define WW_TOWN_NAMES 0x6dda00u  /* char *[40]: per-slot town names */
#define WW_VT_AIP    0x67ad44u   /* AI player, base class (vtbl+0x28 → 0) */
#define WW_VT_AIP_X  0x67aaa0u   /* AI player, extended class (vtbl+0x28 → 1) */

typedef struct {
    void     *ctx;
    uint8_t *(*mem)(void *ctx, uint32_t addr);   /* a retail address -> its bytes */
    void     (*free)(void *ctx, uint32_t addr);  /* retail operator delete (FUN_005350f0's drops) */
    /* FUN_0054d870's fallback for a record missing from the chain: operator new(0x2310) + FUN_0054ca20(rec,
     * 0xffff), returns its address (retail leaks it). Unreachable after the sizer's recount; NULL = write zeros. */
    uint32_t (*new_mrec)(void *ctx);
    int       err;                               /* set on an unknown AI-player vtable */
} ww_env_t;

/* the whole `.pat` main state: FUN_00549cc0 (this = the save-request object FUN_005472f0 runs on) / FUN_00549c60 */
uint8_t *ww_pat(ww_env_t *e, uint32_t self, uint8_t *d);
uint32_t ww_pat_size(ww_env_t *e);

/* the sub-writers (obj = the retail address of the object retail passes as `this`) and their sizers */
uint8_t *ww_gw(ww_env_t *e, uint32_t gw, uint8_t *d);          /* FUN_0052f870 */
uint32_t ww_gw_size(ww_env_t *e, uint32_t gw);                 /* FUN_0052f760 */
uint8_t *ww_town(ww_env_t *e, uint32_t town, uint8_t *d);      /* FUN_0051b330 */
uint8_t *ww_townext(ww_env_t *e, uint32_t x, uint8_t *d);      /* FUN_006335a0 */
uint8_t *ww_office(ww_env_t *e, uint32_t o, uint8_t *d);       /* FUN_004fed50 */
uint8_t *ww_merchant(ww_env_t *e, uint32_t m, uint8_t *d);     /* FUN_004f4010 */
uint8_t *ww_ships(ww_env_t *e, uint32_t sh, uint8_t *d);       /* FUN_00504010 */
uint32_t ww_ships_size(ww_env_t *e, uint32_t sh);              /* FUN_00503f70 */
uint8_t *ww_ship(ww_env_t *e, uint32_t s, uint8_t *d);         /* FUN_005177d0 */
uint8_t *ww_pendops(ww_env_t *e, uint32_t p, uint8_t *d);      /* FUN_004d62b0 */
uint32_t ww_pendops_size(ww_env_t *e, uint32_t p);             /* FUN_004d6270 */
uint8_t *ww_ring(ww_env_t *e, uint32_t r, uint8_t *d);         /* FUN_004d4b60 */
uint32_t ww_ring_size(ww_env_t *e, uint32_t r);                /* FUN_004d4b40 */
uint8_t *ww_sched(ww_env_t *e, uint32_t s, uint8_t *d);        /* FUN_004d80f0 */
uint32_t ww_sched_size(ww_env_t *e, uint32_t s);               /* FUN_004d8080 */
uint8_t *ww_aimgr(ww_env_t *e, uint32_t m, uint8_t *d);        /* FUN_00611950 */
uint32_t ww_aimgr_size(ww_env_t *e, uint32_t m);               /* FUN_006118f0 */
uint8_t *ww_aiplayer(ww_env_t *e, uint32_t p, uint8_t *d);     /* vtbl+0xc: FUN_00604220 / FUN_005fbea0 */
uint8_t *ww_names(ww_env_t *e, uint32_t n, uint8_t *d);        /* FUN_00511c60 */
uint32_t ww_names_size(ww_env_t *e, uint32_t n);               /* FUN_00511b90 */

/* the `.pst`: FUN_0054d870 / FUN_0054d7f0 (obj = 0x6dfc90) */
uint8_t *ww_pst(ww_env_t *e, uint32_t o, uint8_t *d);
uint32_t ww_pst_size(ww_env_t *e, uint32_t o);

#endif
