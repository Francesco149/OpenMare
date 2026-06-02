/*
 * view.c — see view.h.
 *
 * Inc-2 of docs/plans/cview-object-model.md: the engine's CView base
 * object model + the per-frame scene-graph walk, ported from
 * vendor/original/Patrician3.exe. Each function below is byte-verified
 * (r2 disassembly) against the cited VA; the dirty-rect bookkeeping is
 * the heart of the corrected hover mechanism (engine-quirk #27: hover is
 * MFC-style InvalidateRect + dirty-driven repaint, not a bespoke "gold
 * draw" method).
 *
 * The only deferred piece is the terminal pixel raster at the bottom of
 * the self-blit (FUN_004b1980 → FUN_004bb140, an indirect jump into the
 * SGL renderer): abstracted behind view_set_raster_sink so the walk +
 * dirty-rect logic run + host-unit-test now, with SGL wiring dropping in
 * next session. The screen-space rect math in view_base_blit matches the
 * decompile but its exact origin/pos accumulation awaits a live trace
 * (deferred-verification, per this session's brief).
 */
#include "view.h"

#include <string.h>

/* ── live-path hooks (file-scope; set via the public setters) ── */

static view_raster_fn g_raster_sink   = NULL;   /* FUN_004bb140 terminal blit */
static view_target_fn g_target_hook   = NULL;   /* FUN_004bb780 surface select */
static int            g_render_suppressed = 0;  /* DAT_006dcb94 */

void view_set_raster_sink(view_raster_fn fn)   { g_raster_sink = fn; }
void view_set_target_hook(view_target_fn fn)   { g_target_hook = fn; }
void view_set_render_suppressed(int suppressed) { g_render_suppressed = suppressed; }

/* ── base-class methods ── */

/* FUN_00402470 (+0x40): fill an out[3] dims struct from the view extent. */
void view_base_get_dims(view_t *self, int32_t out[3])
{
    out[0] = self->extent_w;   /* this+0x2c */
    out[1] = self->extent_h;   /* this+0x30 */
    out[2] = self->extent_z;   /* this+0x34 */
}

/* FUN_004bdac0 (+0x44): width = (virtual) get_dims()[0]. */
int32_t view_base_get_width(view_t *self)
{
    int32_t d[3];
    self->vtable->get_dims(self, d);
    return d[0];
}

/* FUN_004bdae0 (+0x48): height = (virtual) get_dims()[1]. */
int32_t view_base_get_height(view_t *self)
{
    int32_t d[3];
    self->vtable->get_dims(self, d);
    return d[1];
}

/* FUN_00402530 (+0x60): fill an out[3] clip struct from the view origin. */
void view_base_set_clip(view_t *self, int32_t out[3])
{
    out[0] = self->origin_x;   /* this+0x14 */
    out[1] = self->origin_y;   /* this+0x18 */
    out[2] = self->origin_z;   /* this+0x1c */
}

/* FUN_004b2200 (+0xc8): should-render predicate = the +0x48 visible flag. */
int view_base_should_render(view_t *self)
{
    return self->visible;      /* this+0x48 */
}

/*
 * FUN_004b1b10 (+0xd4): invalidate the whole view. Builds {0,0,w,h} from
 * the (virtual) width/height accessors and routes it through
 * invalidate_rect. (Retail reads height before width; order is immaterial
 * — the rect is the same.)
 */
void view_base_invalidate(view_t *self)
{
    RECT r;
    r.left   = 0;
    r.top    = 0;
    r.right  = self->vtable->get_width(self);
    r.bottom = self->vtable->get_height(self);
    self->vtable->invalidate_rect(self, &r);
}

/*
 * FUN_004b1ad0 (+0xd8): copy the rect into this view's invalid rect, then
 * tail-chain the SAME rect up the parent pointer (MFC InvalidateRect-style
 * propagation — every ancestor's invalid rect is set to this rect; there
 * is no per-level union/offset).
 */
void view_base_invalidate_rect(view_t *self, const RECT *r)
{
    self->invalid = *r;                         /* this+0x4c ← *r (16 bytes) */
    if (self->parent != NULL)                   /* this+0x5c */
        self->parent->vtable->invalidate_rect(self->parent, r);
}

/* FUN_004b1ba0 (+0xdc): post-draw → set_dirty(NULL) (clears the rect). */
void view_base_post_draw(view_t *self)
{
    self->vtable->set_dirty(self, NULL);
}

/*
 * FUN_004b1b50 (+0xe0): clear the dirty flag, then update the invalid
 * rect. NULL margins → SetRectEmpty. Non-NULL margins → DeflateRect (the
 * MFC margin form, FUN_006592c2: left+=l, top+=t, right-=r, bottom-=b);
 * if the result has any negative edge, empty it.
 */
void view_base_set_dirty(view_t *self, const RECT *margins)
{
    self->dirty = 0;                            /* this+0x49 ← 0 */
    if (margins == NULL) {
        SetRectEmpty(&self->invalid);
        return;
    }
    /* FUN_006592c2 — CRect::DeflateRect(margins). */
    self->invalid.left   += margins->left;
    self->invalid.top    += margins->top;
    self->invalid.right  -= margins->right;
    self->invalid.bottom -= margins->bottom;
    if (self->invalid.top    < 0 || self->invalid.bottom < 0 ||
        self->invalid.left   < 0 || self->invalid.right  < 0)
        SetRectEmpty(&self->invalid);
}

/*
 * FUN_004b1980 (+0xa0): dirty-driven self-blit. First draw of the frame
 * (drawn_latch < 1): blit the full view rect and bump the latch.
 * Thereafter: blit the invalid rect, IsRectEmpty-gated (an empty invalid
 * rect means nothing to repaint). Either rect is translated into screen
 * space by pos + the view's clip origin. The terminal raster call
 * (FUN_004bb140) is the raster sink.
 *
 * NOTE (deferred-verification): the exact +1 right/bottom adjustment and
 * the pos+origin accumulation match the decompile, but the precise
 * screen-space placement awaits a live ddraw trace; the raster sink is
 * NULL until that wiring lands, so production behaviour is unchanged.
 */
void view_base_blit(view_t *self, const int32_t pos[3])
{
    int32_t clip[3];
    int32_t dims[3];
    RECT rc;

    self->vtable->set_clip(self, clip);   /* clip = view origin */
    self->vtable->get_dims(self, dims);   /* dims = view extent  */

    if (self->drawn_latch < 1) {
        /* first draw this frame: the full view rect at pos+origin */
        rc.left   = pos[0] + clip[0];
        rc.top    = pos[1] + clip[1];
        rc.right  = pos[0] + clip[0] + dims[0];
        rc.bottom = pos[1] + clip[1] + dims[1];
        self->drawn_latch += 1;
    } else {
        rc = self->invalid;
        if (!IsRectEmpty(&rc)) {
            rc.left   += pos[0] + clip[0];
            rc.top    += pos[1] + clip[1];
            rc.right  += pos[0] + clip[0] + 1;
            rc.bottom += pos[1] + clip[1] + 1;
        }
    }

    if (g_raster_sink != NULL)
        g_raster_sink(self, pos, &rc);
}

/*
 * FUN_004b21a0 (+0xcc): set the view's visible flag (+0x48). On a *change*
 * of value: invalidate self (+0xd4 — the dirty-rect repaint trigger) and
 * raise the force-render flag (+0x0c, the FUN_004b2220 gate) so the walk
 * renders the view on the transition frame. When hiding (v == 0) the retail
 * code additionally runs an animation teardown (+0xa8/+0xb4/+0xc0, which
 * kick the fade-out anim, not a hard hide) — modelled here by the optional
 * anim_on_hide vtable slot (NULL = snap-hide; the faithful fade is Inc-4).
 * Returns the previous visible value.
 *
 * This is the bridge the menu hover uses: showing the gold layer / hiding
 * the normal layer is a pair of set_visible() calls, and the invalidate +
 * force-render it raises here are exactly the hooks the Inc-2 walk consumes
 * (findings/main-menu-scene-state.md, engine-quirk #27 addendum).
 *
 * NOTE: retail also calls FUN_004b92c0 (a global render-context refresh on
 * 0x6da5f0) on change; that touches global render state and is deferred
 * with the live raster wiring — omitted here, no effect on the dirty-rect
 * contract.
 */
int view_base_set_visible(view_t *self, int v)
{
    int old = self->visible;          /* +0x48 */
    self->visible = (uint8_t)(v != 0);
    if ((old != 0) != (v != 0)) {     /* changed */
        self->vtable->invalidate(self);   /* +0xd4 */
        self->force_render = 1;           /* +0x0c */
        if (v == 0 && self->vtable->anim_on_hide != NULL)
            self->vtable->anim_on_hide(self);
    }
    return old;
}

const view_vtable_t view_base_vtable = {
    .get_dims        = view_base_get_dims,
    .get_width       = view_base_get_width,
    .get_height      = view_base_get_height,
    .set_clip        = view_base_set_clip,
    .blit            = view_base_blit,
    .anim_on_hide    = NULL,            /* Inc-4: +0xa8/+0xb4/+0xc0 fade-out */
    .should_render   = view_base_should_render,
    .set_visible     = view_base_set_visible,
    .invalidate      = view_base_invalidate,
    .invalidate_rect = view_base_invalidate_rect,
    .post_draw       = view_base_post_draw,
    .set_dirty       = view_base_set_dirty,
};

/* ── the scene-graph walk ── */

/*
 * FUN_004b96c0: render one node. Gated on the global render-suppress flag
 * and a non-NULL view. Retail selects a draw target (FUN_004bb780) around
 * a single blit, then restores it; we model that select/restore via the
 * target hook (concrete DAT_006dcd20 target indices are live-path detail,
 * deferred). The 1-iteration do/while in retail is a degenerate loop.
 */
void view_render_node(view_t *view, const int32_t pos[3])
{
    if (g_render_suppressed != 0 || view == NULL)
        return;

    if (g_target_hook != NULL) g_target_hook(0);    /* select node target */
    view->vtable->blit(view, pos);
    if (g_target_hook != NULL) g_target_hook(-1);   /* restore target */
}

/*
 * FUN_004b57c0: recursive per-view render. Render self at the origin, then
 * for each child: skip NULL/should-not-render nodes; invalidate the child
 * iff it is the parent's selected child (this is the hover gold trigger —
 * quirk #27); render the child at parent_origin + node delta.
 */
void view_render_children(view_t *self)
{
    int32_t self_pos[3] = { 0, 0, 0 };
    int32_t clip[3];
    int32_t i;

    /* render self at {0,0,0} (its own blit applies the view origin) */
    view_render_node(self, self_pos);

    /* clip = self origin, used to position the children */
    self->vtable->set_clip(self, clip);

    for (i = 0; i < self->child_count; i++) {
        view_node_t *node = &self->children[i];
        view_t *cv = node->view;
        int32_t cpos[3];

        if (cv == NULL)
            continue;
        /* render gate: vtable should-render OR the +0x0c force flag */
        if (!(cv->vtable->should_render(cv) || cv->force_render))
            continue;

        /* the selected child gets invalidated → repaints (gold) next frame */
        if (i == self->selected)
            cv->vtable->invalidate(cv);

        cpos[0] = clip[0] + node->dx;
        cpos[1] = clip[1] + node->dy;
        cpos[2] = clip[2] + node->dz;
        view_render_node(cv, cpos);
    }
}
