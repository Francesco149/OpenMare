/*
 * worldsim_snapshot.c — replay the baked in-game object-pass snapshot.
 * See worldsim_snapshot.h + docs/findings/ingame-sim-objects.md.
 *
 * Mirrors worldrender.c's ensure_tex (texture load recipe) + blit pair: per
 * distinct texture, sgl_SetColorKey(key) + sgl_SetArchive(container) +
 * sgl_LoadMemoryTexture(aim, flags) with flags = (key ? 4 : 0) + 3 (== the
 * engine FUN_0054f330 recipe). Per blit, sgl_SetRenderSource(tex) +
 * (optional) sgl_SetConstantColor(color) + sgl_DrawBitmapRect, in the captured
 * painter order. The blit dst coords are retail's exact on-screen positions at
 * the captured framing (town 0, scroll row 48 / col 59, 1280x1024) — which the
 * port's worldrender pins to the same cell, so they land on the port terrain.
 */
#include <stdint.h>
#include <stdio.h>

#include "worldsim_snapshot.h"
#include "sgl.h"
#include "worldsim_snapshot_data.h"

typedef unsigned int (*setcolorkey_fn)(unsigned int);

static void *g_simobj_handles[SIMOBJ_TEX_COUNT];
static int   g_simobj_loaded;   /* 1 after the one-time texture load pass */

/* Load every distinct snapshot texture once, caching the handles. */
static void simobj_load_textures(int container)
{
    if (g_simobj_loaded) return;
    g_simobj_loaded = 1;
    if (!sgl_LoadMemoryTexture) return;

    int prior = 0;
    for (int i = 0; i < SIMOBJ_TEX_COUNT; i++) {
        const simobj_tex_t *t = &SIMOBJ_TEX[i];
        ((setcolorkey_fn)sgl_SetColorKey)(t->key);
        if (sgl_SetArchive)
            prior = ((sgl_SetArchive_fn)sgl_SetArchive)(container);
        int flags = (t->key ? 4 : 0) + 3;   /* 7 keyed, 3 opaque */
        g_simobj_handles[i] =
            ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(t->aim, flags);
        if (sgl_SetArchive)
            ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
    }
}

void worldsim_snapshot_draw(int container)
{
    if (!sgl_SetRenderSource || !sgl_DrawBitmapRect || !sgl_LoadMemoryTexture)
        return;

    simobj_load_textures(container);

    uint32_t cur_color = 0xffffffffu;   /* track to minimise SetConstantColor */
    for (int i = 0; i < SIMOBJ_BLIT_COUNT; i++) {
        const simobj_blit_t *b = &SIMOBJ_BLIT[i];
        void *tex = g_simobj_handles[b->tex];
        if (!tex) continue;

        if (b->color != cur_color && sgl_SetConstantColor) {
            ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(b->color);
            cur_color = b->color;
        }
        ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)tex);
        ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(b->sx, b->sy, b->dx, b->dy,
                                                    b->w, b->h);
    }

    /* Leave the constant color white so the next widget isn't tinted (the
     * draw_detail_lip lesson in worldrender.c). */
    if (cur_color != 0xffffffffu && sgl_SetConstantColor)
        ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
}
