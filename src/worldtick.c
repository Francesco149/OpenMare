/*
 * worldtick.c — GAME_WORLD's tick catch-up loop (FUN_00530e80) and STATIC_
 * OPERATIONS's real-time->tick accumulator (FUN_00546620). See worldtick.h
 * for the full boundary note + field provenance, and
 * docs/findings/game-world-tick.md.
 */
#include "worldtick.h"

void gameworld_init(gameworld_t *gw)
{
    gw->tick            = 0;
    gw->clockword       = 0;
    gw->merchant_count  = 0;
    gw->offices_count   = 0;
    gw->town_count      = 0;
    gw->cooldown        = 0;
    gw->merchants       = NULL;
    gw->towns           = NULL;
    gw->offices         = NULL;
}

void static_operations_init(static_operations_t *ops)
{
    ops->ms_per_tick_mode0 = 468;   /* pm77 live-confirmed constant */
    ops->ms_per_tick_mode1 = 2;     /* pm77 live-confirmed, in-game value */
    ops->speed_mode        = 0;
    ops->ticking_enabled   = 0;     /* retail: 0 until INGAME */
    ops->one_day_mode      = 0;
    ops->checkpoint_ms     = 0;
    ops->op_in_flight      = 0;
}

void gameworld_init_new_game(gameworld_t *gw)
{
    gameworld_init(gw);
    gw->tick = GAMEWORLD_NEWGAME_TICK;
}

/* ── FUN_005310d0 @ 0x5310d0 — tick -> calendar date ─────────────────────
 *
 * See worldtick.h for the full derivation + cross-validation. MONTH_CUMDAYS
 * is retail's DAT_00672d78, live-dumped via r2 (not guessed). */
static const uint16_t MONTH_CUMDAYS[13] = {
    0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365
};

gameworld_date_t gameworld_date_from_tick(uint32_t tick)
{
    gameworld_date_t d;
    uint32_t day_of_year = (tick >> 8) % 365u;
    int m;

    d.year = tick / GAMEWORLD_TICKS_PER_YEAR;
    for (m = 0; m < 12 && MONTH_CUMDAYS[m + 1] <= day_of_year; m++)
        ;
    d.month = (uint8_t)m;
    d.day   = (uint8_t)(day_of_year - MONTH_CUMDAYS[m] + 1);
    return d;
}

/* ── FUN_00546620 @ 0x546620 — real-time->tick accumulator ──────────────
 *
 * See worldtick.h for the full contract. Ports only the elapsed_ms ->
 * ticks_due conversion + the one-day one-shot mode; the 0xC2 "AUTO"
 * side-mechanism and the FUN_00612db0/FUN_00535740 bracket calls are
 * deliberately not ported (quirk #59). */
int worldtick_accumulate(static_operations_t *ops, uint32_t game_tick,
                         uint32_t now_ms, uint32_t *out_target_tick,
                         int *out_gate)
{
    if (!ops->ticking_enabled)
        return 0;

    if (ops->one_day_mode) {
        if (ops->op_in_flight)
            return 0;
        *out_target_tick = game_tick + GAMEWORLD_TICKS_PER_DAY;
        *out_gate = 1;
        ops->op_in_flight = 1;
        return 1;
    }

    if (ops->op_in_flight)
        return 0;

    {
        uint32_t elapsed = (now_ms > ops->checkpoint_ms)
                          ? now_ms - ops->checkpoint_ms : 0;
        uint32_t ms_per_tick, cap, ticks_due, remainder;

        if (ops->speed_mode == 0) {
            ms_per_tick = ops->ms_per_tick_mode0;
            cap = WORLDTICK_MODE0_CAP;
        } else if (ops->speed_mode == 1) {
            ms_per_tick = ops->ms_per_tick_mode1;
            cap = WORLDTICK_MODE1_CAP;
        } else {
            ms_per_tick = WORLDTICK_MODE_OTHER_MS;
            cap = WORLDTICK_MODE_OTHER_CAP;
        }

        ticks_due = elapsed / ms_per_tick;
        remainder = elapsed % ms_per_tick;
        if (ticks_due > cap)
            ticks_due = cap;

        /* remainder carried forward, not discarded — the drift-free part */
        ops->checkpoint_ms = now_ms - remainder;

        if (ticks_due == 0)
            return 0;

        *out_target_tick = game_tick + ticks_due;
        *out_gate = 0;
        ops->op_in_flight = 1;
        return 1;
    }
}

/* ── FUN_00530e80 @ 0x530e80 — tick catch-up loop, this=GAME_WORLD ──────
 *
 * See worldtick.h for the gate/abort contract and the treasury-clamp
 * correction (quirk #59). */
void worldtick_advance(gameworld_t *gw, uint32_t target_tick, int gate,
                       const static_operations_t *ops,
                       const worldtick_hooks_t *hooks)
{
    uint32_t tick = gw->tick;

    while (tick < target_tick) {
        if (gate != 0 && ops->speed_mode != gate)
            break;   /* abort: no treasury clamp on this path */

        tick++;
        gw->tick = tick;

        {
            uint32_t day_bucket = tick & 0xffu;
            uint32_t bucket8    = day_bucket >> 3;

            switch (tick & 7u) {
            case 0:
                if (day_bucket == 0) {
                    int is_new_week = (tick % GAMEWORLD_TICKS_PER_WEEK) == 0;
                    if (hooks) {
                        if (hooks->fn_005310d0) hooks->fn_005310d0();
                        if (hooks->fn_005315c0) hooks->fn_005315c0(is_new_week);
                        if (hooks->fn_0054de90) hooks->fn_0054de90();
                        if (hooks->fn_00535450) hooks->fn_00535450(tick);
                    }
                    if (gw->cooldown != 0)
                        gw->cooldown--;
                }
                break;
            case 1:
                if (bucket8 < gw->merchant_count && hooks && hooks->fn_004f7bb0)
                    hooks->fn_004f7bb0(bucket8);
                break;
            case 3:
                if (((day_bucket + 0xffu) >> 3) < gw->town_count &&
                    hooks && hooks->fn_0051ba10)
                    hooks->fn_0051ba10((uint16_t)(gw->clockword & 0xffffu));
                break;
            case 4:
                if (bucket8 < 0xfu && hooks && hooks->fn_0052d7d0)
                    hooks->fn_0052d7d0(bucket8);
                break;
            case 6: {
                uint32_t bucket6 = (day_bucket + 0x100u) >> 3;
                if (bucket6 < gw->merchant_count && hooks && hooks->fn_004f7bb0)
                    hooks->fn_004f7bb0(bucket6);
                break;
            }
            case 7:
                if (bucket8 < gw->town_count && hooks) {
                    if (hooks->fn_0051ba10)
                        hooks->fn_0051ba10((uint16_t)(gw->clockword & 0xffffu));
                    if (hooks->fn_006349f0)
                        hooks->fn_006349f0(bucket8);
                }
                break;
            default:
                break;
            }
        }

        if (hooks) {
            if (hooks->fn_00506720) hooks->fn_00506720(tick);
            if (hooks->fn_004d85c0) hooks->fn_004d85c0(tick);
            if (hooks->fn_00613da0) hooks->fn_00613da0();
            if (hooks->fn_006127c0) hooks->fn_006127c0(1);
            if (hooks->fn_00633a90) {
                uint32_t i;
                for (i = 0; i < gw->town_count; i++)
                    hooks->fn_00633a90(i);
            }
        }
    }

    if (tick >= target_tick && gw->merchant_count != 0 && gw->merchants != NULL) {
        uint16_t i;
        for (i = 0; i < gw->merchant_count; i++) {
            int32_t *rec = (int32_t *)(gw->merchants +
                                       (size_t)i * GAMEWORLD_MERCHANT_STRIDE);
            if (*rec > 999999999)
                *rec = 999999999;
        }
    }
}

uint32_t worldtick_step(gameworld_t *gw, static_operations_t *ops,
                        const worldtick_hooks_t *hooks, uint32_t now_ms)
{
    uint32_t target;
    int gate;
    uint32_t before = gw->tick;

    if (!worldtick_accumulate(ops, gw->tick, now_ms, &target, &gate))
        return 0;

    worldtick_advance(gw, target, gate, ops, hooks);
    ops->op_in_flight = 0;

    return gw->tick - before;
}
