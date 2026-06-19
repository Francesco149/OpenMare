/*
 * worldsim_snapshot.c — replay the baked in-game object-pass snapshot.
 * See worldsim_snapshot.h + docs/findings/ingame-sim-objects.md §pm64.
 *
 * The snapshot is an ORDERED entry list in retail painter order (the object
 * pass's grid-walk + depth-flush, which a building/creature split would break —
 * 34/97 creatures are occluded by a later building).  Two entry kinds interleave:
 *
 *   kind 1  BUILDING CELL — a C30C building tile {tile, sub, idx}.  Resolved at
 *           render time: the tile descriptor (worldsim_objtiles_data.h) gives the
 *           texture + the per-sub frame {src,w,h,flip}; worldsim_obj_cell_dst
 *           (worldsim_obj.h) gives the screen dst from the grid index + the iso
 *           transform (scroll 48/59, building anchor +HALF_H — quirk #54).  This
 *           is the faithful path: real grid + real tile resolution + real
 *           transform, validated pixel-identical to the captured dst (280/280,
 *           tests/test_worldsim_obj.c).
 *   kind 0  RAW BLIT — a creature / animated structure decoration the port has no
 *           grid for yet (NPCs, animals, ships, birds, Werft seagulls, …).
 *           WORLD-anchored (pm65): the entry carries wx,wy = captured dst + the
 *           object-layer scroll origin (SNAP_SCROLL_PX == scrollmap+0xc650/+0xc654);
 *           the render subtracts the origin back, so it is pixel-neutral at the
 *           captured framing but now scrolls with the building cells under one
 *           camera — retiring the last baked-absolute coordinates.
 *
 * All blits go through the port's own SGL pair (sgl_SetRenderSource +
 * sgl_DrawBitmapRect), the same recipe worldrender.c's terrain uses.  Textures
 * load once via sgl_SetColorKey + sgl_SetArchive + sgl_LoadMemoryTexture(aim,
 * key ? 7 : 3) (== the engine FUN_0054f330 recipe).
 */
#include <stdint.h>
#include <stdio.h>

#include "worldsim_snapshot.h"
#include "worldsim_obj.h"
#include "sgl.h"
#include "worldsim_objtiles_data.h"   /* OBJTILE[] / OBJFRAME[] (building tiles) */
#include "worldsim_snapshot_data.h"   /* SIMOBJ_TEX[] / SIMOBJ_ENTRY[] (ordered) */

typedef unsigned int (*setcolorkey_fn)(unsigned int);

static void *g_simobj_handles[SIMOBJ_TEX_COUNT];  /* creature/decoration textures */
static void *g_objtile_handles[OBJTILE_MAX];      /* building-tile textures (by id) */
static int   g_simobj_loaded;                     /* creature textures loaded once */

/* Load one texture via the engine recipe; returns the handle (or NULL). */
static void *load_tex(int container, const char *aim, unsigned int key)
{
    if (!aim || !sgl_LoadMemoryTexture) return NULL;
    ((setcolorkey_fn)sgl_SetColorKey)(key);
    int prior = 0;
    if (sgl_SetArchive) prior = ((sgl_SetArchive_fn)sgl_SetArchive)(container);
    int flags = (key ? 4 : 0) + 3;                /* 7 keyed, 3 opaque */
    void *tex = ((sgl_LoadMemoryTexture_fn)sgl_LoadMemoryTexture)(aim, flags);
    if (sgl_SetArchive) ((sgl_SetArchive_fn)sgl_SetArchive)(prior);
    return tex;
}

/* Load every distinct creature/decoration texture once, caching the handles. */
static void simobj_load_textures(int container)
{
    if (g_simobj_loaded) return;
    g_simobj_loaded = 1;
    for (int i = 0; i < SIMOBJ_TEX_COUNT; i++)
        g_simobj_handles[i] = load_tex(container, SIMOBJ_TEX[i].aim,
                                       SIMOBJ_TEX[i].key);
}

/* A building tile's texture, lazily loaded + cached by tile id. */
static void *objtile_tex(int container, unsigned tile)
{
    if (tile >= OBJTILE_MAX || OBJTILE[tile].nframe == 0) return NULL;
    if (!g_objtile_handles[tile])
        g_objtile_handles[tile] =
            load_tex(container, OBJTILE[tile].aim, OBJTILE[tile].key);
    return g_objtile_handles[tile];
}

/* Draw a list of kind-0 raw, WORLD-anchored blits via the GPU path (shared by
 * the shadow pre-pass + the terrain overlay).  The captured constant color
 * (0x64ffffff shadows, 0x0fffffff flood) carries the alpha through the SGL's
 * palettized blit — same call retail makes. */
static void draw_raw_entries(const simobj_entry_t *list, int count)
{
    uint32_t cur_color = 0xffffffffu;
    for (int i = 0; i < count; i++) {
        const simobj_entry_t *e = &list[i];
        void *tex = g_simobj_handles[e->tile];
        if (!tex) continue;
        int dx = e->wx - SNAP_SCROLL_PX_X, dy = e->wy - SNAP_SCROLL_PX_Y;
        if (e->color != cur_color && sgl_SetConstantColor) {
            ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(e->color);
            cur_color = e->color;
        }
        ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)tex);
        ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(e->sx, e->sy, dx, dy, e->w, e->h);
    }
    if (cur_color != 0xffffffffu && sgl_SetConstantColor)
        ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
}

/* Terrain-pass runtime overlays (pm68): klippen_flut, the coastal cliff
 * flood/water shimmer the .town doesn't carry (so draw_layer can't regenerate
 * it).  Called right after the terrain pass — it overlays the cliff tiles —
 * before the shadow pre-pass, mirroring its place in retail's terrain pass. */
void worldsim_terrain_overlay_draw(int container)
{
    if (!sgl_SetRenderSource || !sgl_DrawBitmapRect || !sgl_LoadMemoryTexture)
        return;
    simobj_load_textures(container);
    draw_raw_entries(SIMOBJ_TERRAIN_OVERLAY, SIMOBJ_TERRAIN_OVERLAY_COUNT);
}

/* Structure/veg shadow pre-pass (pm67): the 0x551ffb shadows retail draws as an
 * early block BEFORE the trees/buildings.  Called between the terrain pass and
 * draw_objects so the shadows land on the bare ground UNDER the vegetation +
 * snapshot objects (not on top of them). */
void worldsim_shadow_prepass_draw(int container)
{
    if (!sgl_SetRenderSource || !sgl_DrawBitmapRect || !sgl_LoadMemoryTexture)
        return;
    simobj_load_textures(container);
    draw_raw_entries(SIMOBJ_SHADOW_PRE, SIMOBJ_SHADOW_PRE_COUNT);
}

void worldsim_snapshot_draw(int container)
{
    if (!sgl_SetRenderSource || !sgl_DrawBitmapRect || !sgl_LoadMemoryTexture)
        return;

    simobj_load_textures(container);

    uint32_t cur_color = 0xffffffffu;   /* track to minimise SetConstantColor */
    for (int i = 0; i < SIMOBJ_ENTRY_COUNT; i++) {
        const simobj_entry_t *e = &SIMOBJ_ENTRY[i];
        void *tex;
        int sx, sy, dx, dy, w, h;
        uint32_t color;

        if (e->kind == 1) {                 /* building cell — grid-driven */
            if (e->tile >= OBJTILE_MAX) continue;
            const objtile_t *ot = &OBJTILE[e->tile];
            if (e->sub >= ot->nframe) continue;
            const objframe_t *f = &OBJFRAME[ot->frame0 + e->sub];
            if (f->w == 0) continue;        /* gap (sub not captured) */
            tex = objtile_tex(container, e->tile);
            sx = f->sx; sy = f->sy; w = f->w; h = f->h;
            worldsim_obj_cell_dst(e->idx, w, h, f->flip,
                                  SNAP_SCROLL_ROW, SNAP_SCROLL_COL, &dx, &dy);
            color = 0xffffffffu;            /* buildings captured pure white */
        } else {                            /* raw creature / decoration blit */
            tex = g_simobj_handles[e->tile];
            sx = e->sx; sy = e->sy;
            /* WORLD-anchored (pm65): subtract the object-layer scroll origin so
             * creatures scroll with the building cells.  At the captured framing
             * (SNAP_SCROLL_PX) this is exactly the captured dst — pixel-neutral. */
            dx = e->wx - SNAP_SCROLL_PX_X; dy = e->wy - SNAP_SCROLL_PX_Y;
            w = e->w; h = e->h; color = e->color;
        }
        if (!tex) continue;

        if (color != cur_color && sgl_SetConstantColor) {
            ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(color);
            cur_color = color;
        }
        ((sgl_SetRenderSource_fn)sgl_SetRenderSource)((int)(intptr_t)tex);
        ((sgl_DrawBitmapRect_fn)sgl_DrawBitmapRect)(sx, sy, dx, dy, w, h);
    }

    /* Leave the constant color white so the next widget isn't tinted (the
     * draw_detail_lip lesson in worldrender.c). */
    if (cur_color != 0xffffffffu && sgl_SetConstantColor)
        ((sgl_SetConstantColor_fn)sgl_SetConstantColor)(0xffffffffu);
}
