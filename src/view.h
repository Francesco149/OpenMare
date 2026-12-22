/*
 * view.h — faithful port of the engine's CView base object + the
 * per-frame scene-graph walk (Inc-2 of docs/plans/cview-object-model.md).
 *
 * The retail menu/title screens are drawn through a small view hierarchy
 * (CMainFrame's scene singleton holds a view list at +0x8; each view owns
 * a flat child array). Per frame, FUN_004b8a40 walks the list and calls a
 * recursive per-view render (FUN_004b57c0 → FUN_004b96c0) that dispatches
 * each node's blit through its vtable. Hover highlight is *not* a bespoke
 * "gold draw" method — it is MFC-style dirty-rect repaint: a selected
 * child gets invalidated (vtable +0xd4), and the dirty node re-blits on
 * the next frame (engine-quirk #27, retraction of the earlier claim).
 *
 * This module ports the **base view class** + that dirty-rect bookkeeping
 * + the walk control flow. Every method here is byte-verified against
 * vendor/original/Patrician3.exe; the source VA is cited per function.
 * The vtable field names map to the retail vtable byte offsets (the full
 * slot→VA table lives in findings/menu-render-callgraph.md §"CView object
 * model — Inc-0 RE foundation").
 *
 * What is NOT ported here (deferred, needs a live ddraw_Dll.dll trace):
 * the actual pixel rasterization at the bottom of the self-blit
 * (FUN_004b1980 → FUN_004bb140, an indirect jump into the SGL renderer).
 * That terminal raster call is abstracted behind a sink hook
 * (view_set_raster_sink) so the walk + dirty-rect logic are exercised and
 * host-unit-tested now, and the SGL wiring drops in next session without
 * touching this control flow. See docs/plans/cview-object-model.md.
 *
 * Behavioral, not byte-identical (docs/archive/PLAN.md §3): the struct uses named fields
 * with the retail byte-offset noted in a comment, rather than a padded
 * binary-layout-exact struct.
 */
#ifndef OPENMARE_VIEW_H
#define OPENMARE_VIEW_H

#include <stdint.h>
#include <windows.h>   /* RECT / POINT / SetRectEmpty / IsRectEmpty */

struct view;
typedef struct view view_t;

/*
 * One child slot in a view's child array. Mirrors the 0x10-byte node
 * {view*, dx, dy, dz} that FUN_004b57c0 strides over at parent+0x94: a
 * child view pointer plus its position offset relative to the parent.
 */
typedef struct view_node {
    view_t *view;   /* node[0]: the child view (NULL slot = skipped) */
    int32_t dx;     /* node[1] */
    int32_t dy;     /* node[2] */
    int32_t dz;     /* node[3] */
} view_node_t;

/*
 * Polymorphic dispatch table. Field names carry the retail vtable byte
 * offset they correspond to. Only the slots the dirty-rect system + the
 * scene-graph walk actually dispatch through are modelled; add more per
 * type (e.g. the grid/table panel FUN_004ad680) as later screens reach
 * them. Shared base impls (identical pointer in both retail vtables) are
 * wired by view_base_vtable; a per-type vtable overrides the slots it
 * specialises (notably `blit`, +0xa0).
 */
typedef struct view_vtable {
    void    (*get_dims)(view_t *self, int32_t out[3]);        /* +0x40 */
    int32_t (*get_width)(view_t *self);                       /* +0x44 */
    int32_t (*get_height)(view_t *self);                      /* +0x48 */
    void    (*set_clip)(view_t *self, int32_t out[3]);        /* +0x60 → origin */
    void    (*blit)(view_t *self, const int32_t pos[3]);      /* +0xa0 dirty-driven self-blit */
    void    (*anim_on_hide)(view_t *self);                    /* +0xa8/+0xb4/+0xc0 anim teardown (Inc-4; NULL = snap-hide) */
    int     (*should_render)(view_t *self);                   /* +0xc8 */
    int     (*set_visible)(view_t *self, int v);              /* +0xcc visible-flag setter (returns old) */
    void    (*invalidate)(view_t *self);                      /* +0xd4 */
    void    (*invalidate_rect)(view_t *self, const RECT *r);  /* +0xd8 */
    void    (*post_draw)(view_t *self);                       /* +0xdc */
    void    (*set_dirty)(view_t *self, const RECT *margins);  /* +0xe0 */
} view_vtable_t;

/*
 * The base view instance. Field offsets (in the comment) are the verified
 * byte offsets within a retail 0x66ccf8-vtable instance
 * (findings/menu-render-callgraph.md §"View object data layout"). Zero-
 * initialize, then set the vtable + geometry before use.
 */
struct view {
    const view_vtable_t *vtable;    /* +0x00 */
    uint8_t force_render;           /* +0x0c second render gate (FUN_004b2220 reads this; OR'd with should_render) */
    int32_t drawn_latch;            /* +0x10 once-per-frame "full rect" latch */
    int32_t origin_x;               /* +0x14 view origin x (parent-relative) */
    int32_t origin_y;               /* +0x18 view origin y */
    int32_t origin_z;               /* +0x1c view origin z */
    int32_t extent_w;               /* +0x2c view extent width */
    int32_t extent_h;               /* +0x30 view extent height */
    int32_t extent_z;               /* +0x34 view extent depth */
    uint8_t visible;                /* +0x48 should-render flag (+0xc8 returns this) */
    uint8_t dirty;                  /* +0x49 dirty flag (+0xe0 clears it) */
    RECT    invalid;                /* +0x4c invalid rect {l,t,r,b} */
    view_t *parent;                 /* +0x5c parent view (invalidation walks up this) */
    view_node_t *children;          /* +0x94 child node array */
    int32_t child_count;            /* +0xc0 child count */
    int32_t selected;               /* +0xd4 selected child index (DATA field, not the +0xd4 vtable slot) */
};

/* ── Base-class method implementations (byte-verified; VA cited). ──
 * These are the "shared" slots — identical pointers in both retail
 * vtables. Exposed individually so per-type vtables can reuse them. */

void    view_base_get_dims(view_t *self, int32_t out[3]);       /* FUN_00402470 */
int32_t view_base_get_width(view_t *self);                      /* FUN_004bdac0 */
int32_t view_base_get_height(view_t *self);                     /* FUN_004bdae0 */
void    view_base_set_clip(view_t *self, int32_t out[3]);       /* FUN_00402530 */
int     view_base_should_render(view_t *self);                  /* FUN_004b2200 */
void    view_base_invalidate(view_t *self);                     /* FUN_004b1b10 */
void    view_base_invalidate_rect(view_t *self, const RECT *r); /* FUN_004b1ad0 */
void    view_base_post_draw(view_t *self);                      /* FUN_004b1ba0 */
void    view_base_set_dirty(view_t *self, const RECT *margins); /* FUN_004b1b50 */
void    view_base_blit(view_t *self, const int32_t pos[3]);     /* FUN_004b1980 */
int     view_base_set_visible(view_t *self, int v);            /* FUN_004b21a0 (+0xcc) */

/* The base view vtable wiring all of the above. A view with no per-type
 * overrides points its `vtable` here. */
extern const view_vtable_t view_base_vtable;

/* ── The scene-graph walk. ── */

/*
 * Render one node and its dispatched self-blit. Mirror of FUN_004b96c0:
 * gated on the global render-suppress flag (see view_set_render_suppressed),
 * selects the draw target via the target hook, dispatches `view->blit(pos)`,
 * then restores the target. No-op when suppressed or view is NULL.
 */
void view_render_node(view_t *view, const int32_t pos[3]);

/*
 * Recursive per-view render. Mirror of FUN_004b57c0: render self, then for
 * each child whose view is non-NULL and should-render, invalidate it iff
 * it is the selected child (parent->selected), and recurse. `self` must be
 * non-NULL.
 */
void view_render_children(view_t *self);

/* ── Live-path hooks (so the walk is testable now, SGL-wired later). ── */

/*
 * The terminal raster call at the bottom of view_base_blit (retail
 * FUN_004bb140). NULL by default (no raster). `rect` is the computed blit
 * rect in screen space; `self`/`pos` are passed for context. Set this to
 * the SGL blit bridge when wiring the live render path.
 */
typedef void (*view_raster_fn)(view_t *self, const int32_t pos[3], const RECT *rect);
void view_set_raster_sink(view_raster_fn fn);

/*
 * Draw-target select hook (retail FUN_004bb780): called by view_render_node
 * around the blit with a target index. NULL by default (no-op). Models the
 * engine's per-node surface select/restore.
 */
typedef void (*view_target_fn)(int target);
void view_set_target_hook(view_target_fn fn);

/*
 * Global render-suppress gate (retail DAT_006dcb94): when set non-zero,
 * view_render_node renders nothing. Zero (the default) = render.
 */
void view_set_render_suppressed(int suppressed);

#endif /* OPENMARE_VIEW_H */
