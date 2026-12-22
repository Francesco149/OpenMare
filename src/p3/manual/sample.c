/* sample.c — hand-written port functions in src/p3's contract (tools/rhost/rh_port.c), one per way a function can be
 * called: they test the machinery (replace, shadow, hookbisect), not the emitter. Each is to go once the generated
 * function at its VA has a row. */
#include <stdint.h>
#define THISCALL __attribute__((thiscall))
#define STDCALL  __attribute__((stdcall))
#define CDECL    __attribute__((cdecl))

extern int32_t g_smp_origin_x, g_smp_origin_y, g_smp_off_x, g_smp_off_y, g_smp_w, g_smp_h;   /* 0x6cbbb0.. */
extern uint8_t *g_smp_towns;
extern uint16_t g_smp_day_max[2];
extern int32_t g_smp_no_dirty, g_smp_layer, g_smp_layers[];
extern const int32_t g_smp_nlayers;
int CDECL smp_sgl_set_mode(int), smp_sgl_rect(int, int, int), smp_view_select(int), smp_view_dirty(int);

/* 0x40a8f0, 4 bytes: a getter (its entry patch runs into the padding) */
int THISCALL smp_get14(const uint8_t *self) { return *(const int32_t *)(self + 0x14); }

/* 0x621750, 1 byte */
void CDECL smp_nothing(void) { }

/* 0x515d20 */
int THISCALL smp_storage_kind(const uint8_t *self) { return 254 - (self[15] & 3); }

/* 0x519c40: bool in al */
uint8_t THISCALL smp_ship_is_ready(const uint8_t *s)
{
    if (*(const uint16_t *)(s + 0x40) < 0x14) return 0;
    if (*(const uint16_t *)(s + 8) >= g_smp_day_max[1] && *(const int32_t *)(s + 0x18) < *(const int32_t *)(s + 0x14) >> 1) return 0;
    if (*(const int32_t *)(s + 0x120) < 0x43) return 0;
    if (*(const uint16_t *)(s + 0x42) >= g_smp_day_max[0]) return 0;
    return s[0x15c] == 0;
}

/* 0x4fcfe0: thiscall + one stack argument, bool in al */
uint8_t THISCALL smp_slot_below(const uint8_t *self, uint32_t slot)
{
    if (slot > 3) return 0;
    return self[slot * 2 + 12] < *(const int32_t *)(self + 4) && self[slot * 2 + 13] < *(const int32_t *)(self + 8);
}

/* 0x4b29a0: writes the object */
uint8_t THISCALL smp_set_word(uint8_t *self, uint32_t i, int16_t v)
{
    if (i > 2) return 0;
    *(int16_t *)(self + 2 * (i + 74)) = v;
    return 1;
}

/* 0x4b2060: in nine vtables, no direct caller */
int THISCALL smp_edge(const uint8_t *self, int32_t i) { return i < 0 || i >= 4 ? -1 : *(const int32_t *)(self + 0x80 + 4 * i); }

/* 0x4417d0: stdcall, the argument points at a caller's local */
int STDCALL smp_origin(int32_t *out)
{
    out[0] = g_smp_origin_x + g_smp_w;
    out[1] = g_smp_origin_y + g_smp_h;
    out[2] = g_smp_off_x + g_smp_off_y;
    return out[0];
}

/* 0x52e960: stdcall, the result in st0 */
static float spill(long double v) { volatile float f = (float)v; return f; }
long double STDCALL smp_stock_level(int good, int town)
{
    const uint8_t *t = g_smp_towns + 2552 * town;
    const int32_t *lv = (const int32_t *)(t + 16 * (good + 79));
    int32_t have = *(const int32_t *)(t + 4 * good + 4);
    if (have < lv[0]) return (long double)spill(have) / spill(lv[0]);
    if (have < lv[1]) return (long double)spill(have - lv[0]) / spill(lv[1] - lv[0]) + 1.0f;
    if (have < lv[2]) return (long double)spill(have - lv[1]) / spill(lv[2] - lv[1]) + 2.0f;
    if (have < lv[3]) return (long double)spill(have - lv[2]) / spill(lv[3] - lv[2]) + 3.0f;
    return (long double)spill(have) / spill(lv[3]) + 3.0f;
}

/* 0x40eb50: cdecl, draws through the renderer */
int CDECL smp_shadow_rect(int x, int y, int tex)
{
    int old = smp_sgl_set_mode((int)0x90000000);
    smp_sgl_rect(x + 2, y + 2, tex);
    smp_sgl_set_mode(old);
    return smp_sgl_rect(x, y, tex);
}

/* 0x4b9650: stdcall, 305 callers, calls other rows' VAs */
int STDCALL smp_mark_dirty(int32_t *rc)
{
    int r = g_smp_no_dirty;
    if (r) return r;
    if ((r = rc[3] - rc[1]) == 0) return r;
    if ((r = rc[2] - rc[0]) == 0) return rc[0];
    for (int i = 0; i < g_smp_nlayers; i++) { smp_view_select(g_smp_layers[i]); smp_view_dirty((int)(intptr_t)rc); }
    return smp_view_select(g_smp_layers[g_smp_layer]);
}

/* ---- deliberately wrong (PORT_ROW_TEST: only when named): the self-test must catch both ---- */
uint8_t THISCALL smp_wrong_bool(const uint8_t *self, uint32_t slot)      /* 0x4fcfe0: <= for < */
{
    if (slot > 3) return 0;
    return self[slot * 2 + 12] <= *(const int32_t *)(self + 4) && self[slot * 2 + 13] < *(const int32_t *)(self + 8);
}
uint8_t THISCALL smp_wrong_state(uint8_t *self, uint32_t i, int16_t v)   /* 0x4b29a0: one too much */
{
    if (i > 2) return 0;
    *(int16_t *)(self + 2 * (i + 74)) = (int16_t)(v + 1);
    return 1;
}
int STDCALL smp_wrong_local(int32_t *out)                                /* 0x4417d0: a wrong value into the caller's frame */
{
    out[0] = g_smp_origin_x + g_smp_w;
    out[1] = g_smp_origin_y + g_smp_h + 1;
    out[2] = g_smp_off_x + g_smp_off_y;
    return out[0];
}
int THISCALL smp_wrong_crash(const uint8_t *self) { (void)self; return *(volatile int32_t *)8; }    /* 0x40a8f0 */
int THISCALL smp_wrong_hang(const uint8_t *self) { (void)self; for (volatile int i = 0;; i++) ; }     /* 0x515d20 */
