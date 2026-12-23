/* ddraw.c: the DirectDraw below the renderer library: plain memory.
 *
 * Only what the library uses (docs/findings/gog-ddraw-wrapper.md, "DirectDraw surface used by retail"): one screen surface with one back buffer, locked by
 * the CPU, and one Blt per picture from the back buffer to the screen.  Every surface has 32 bits per pixel, whatever depth is asked for: the library draws
 * in 32 bits and would only lose colours in its last copy.  Screen and back buffer share one memory, so that Blt copies nothing and is the moment at
 * which a picture is finished.  Waiting for the vertical blank returns at once: the game's own limiter (20 ms) paces it. */
#include "display.h"
#include <initguid.h>
#include <ddraw.h>
#include <stdlib.h>

typedef struct { void **vt; LONG refs; } object;
typedef struct { void **vt1, **vt2; LONG refs; int w, h; } dd;
typedef struct surface { void **vt; LONG refs; DDSURFACEDESC d; uint8_t *bits; int own, screen; struct surface *back; void *clipper; } surface;
#define DD1(p) ((dd *)(p))
#define DD2(p) ((dd *)((void **)(p) - 1))
#define SF(p) ((surface *)(p))

/* the slots nobody uses, by their number of arguments */
static HRESULT unused(int n) { static int k; if (k++ < 8) om_log("ddraw: a call that is not supported (%d arguments)", n); return DDERR_UNSUPPORTED; }
static HRESULT WINAPI no2(void *a, void *b) { (void)a; (void)b; return unused(2); }
static HRESULT WINAPI no3(void *a, void *b, void *c) { (void)a; (void)b; (void)c; return unused(3); }
static HRESULT WINAPI no4(void *a, void *b, void *c, void *d) { (void)a; (void)b; (void)c; (void)d; return unused(4); }
static HRESULT WINAPI no5(void *a, void *b, void *c, void *d, void *e) { (void)a; (void)b; (void)c; (void)d; (void)e; return unused(5); }
static HRESULT WINAPI no6(void *a, void *b, void *c, void *d, void *e, void *f) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return unused(6); }
static HRESULT WINAPI ok1(void *a) { (void)a; return DD_OK; }
static HRESULT WINAPI ok2(void *a, void *b) { (void)a; (void)b; return DD_OK; }
static HRESULT WINAPI ok3(void *a, void *b, void *c) { (void)a; (void)b; (void)c; return DD_OK; }

/* ---- clipper and palette: only to exist ---- */
static HRESULT WINAPI ob_query(object *o, REFIID r, void **out) { (void)r; *out = o; o->refs++; return DD_OK; }
static ULONG WINAPI ob_addref(object *o) { return ++o->refs; }
static ULONG WINAPI ob_release(object *o) { ULONG n = --o->refs; if (!n) free(o); return n; }
static void *vt_clipper[] = { ob_query, ob_addref, ob_release, no4, no2, no3, no2, no3, ok3 };
static void *vt_palette[] = { ob_query, ob_addref, ob_release, no2, no5, no4, no5 };
static HRESULT object_new(void **vt, void **out)
{
    object *o = calloc(1, sizeof *o);
    if (!o) return DDERR_OUTOFMEMORY;
    o->vt = vt; o->refs = 1; *out = o;
    return DD_OK;
}

/* ---- surfaces ---- */
static const DDPIXELFORMAT XRGB = { .dwSize = sizeof(DDPIXELFORMAT), .dwFlags = DDPF_RGB, .dwRGBBitCount = 32, .dwRBitMask = 0xff0000, .dwGBitMask = 0xff00, .dwBBitMask = 0xff };

static void desc_out(const surface *s, DDSURFACEDESC *o)        /* also into the newer, longer record: the older one is its beginning but for the last field */
{
    DWORD n = o->dwSize;
    if (n == sizeof(DDSURFACEDESC2)) { memset(o, 0, n); memcpy(o, &s->d, offsetof(DDSURFACEDESC, ddsCaps)); ((DDSURFACEDESC2 *)o)->ddsCaps.dwCaps = s->d.ddsCaps.dwCaps; }
    else *o = s->d;
    o->dwSize = n;
}
static HRESULT WINAPI sf_query(surface *s, REFIID r, void **out)
{
    if (!IsEqualGUID(r, &IID_IUnknown) && !IsEqualGUID(r, &IID_IDirectDrawSurface)) { *out = NULL; return E_NOINTERFACE; }      /* it asks for the gamma ramp */
    *out = s; s->refs++;
    return DD_OK;
}
static ULONG WINAPI sf_release(surface *s)
{
    ULONG n = --s->refs;
    if (n) return n;
    if (s->back) sf_release(s->back);
    if (s->own) VirtualFree(s->bits, 0, MEM_RELEASE);
    free(s);
    return 0;
}
static HRESULT WINAPI sf_attached(surface *s, DDSCAPS *c, void **out)
{
    if (!s->back || !(c->dwCaps & (DDSCAPS_BACKBUFFER | DDSCAPS_FLIP))) { *out = NULL; return DDERR_NOTFOUND; }
    s->back->refs++; *out = s->back;
    return DD_OK;
}
static HRESULT WINAPI sf_caps(surface *s, DDSCAPS *c) { *c = s->d.ddsCaps; return DD_OK; }
static HRESULT WINAPI sf_format(surface *s, DDPIXELFORMAT *f) { *f = s->d.ddpfPixelFormat; return DD_OK; }
static HRESULT WINAPI sf_desc(surface *s, DDSURFACEDESC *o)
{
    if (o->dwSize != sizeof(DDSURFACEDESC) && o->dwSize != sizeof(DDSURFACEDESC2)) return DDERR_INVALIDPARAMS;
    desc_out(s, o);
    return DD_OK;
}
static HRESULT WINAPI sf_lock(surface *s, RECT *r, DDSURFACEDESC *o, DWORD f, HANDLE e)
{
    (void)f; (void)e;
    if (sf_desc(s, o) != DD_OK) return DDERR_INVALIDPARAMS;
    if (r) o->lpSurface = s->bits + r->top * s->d.lPitch + r->left * 4;
    return DD_OK;
}
static HRESULT WINAPI sf_set_clipper(surface *s, void *c) { s->clipper = c; return DD_OK; }
static HRESULT WINAPI sf_get_clipper(surface *s, void **c)
{
    if (!s->clipper) return DDERR_NOCLIPPERATTACHED;
    *c = s->clipper; ((object *)*c)->refs++;
    return DD_OK;
}
static void show(surface *s) { dp_present_picture(s->bits, s->d.lPitch, s->d.dwWidth, s->d.dwHeight); }
static HRESULT WINAPI sf_flip(surface *s, void *to, DWORD f) { (void)to; (void)f; if (!s->back) return DDERR_NOTFLIPPABLE; show(s); return DD_OK; }

static HRESULT WINAPI sf_blt(surface *d, RECT *dr, surface *s, RECT *sr, DWORD f, DDBLTFX *fx)
{
    RECT all = { 0, 0, d->d.dwWidth, d->d.dwHeight }, D = dr ? *dr : all, S;
    if (f & DDBLT_COLORFILL) {
        if (!IntersectRect(&D, &D, &all)) return DD_OK;
        for (int y = D.top; y < D.bottom; y++) for (int x = D.left; x < D.right; x++) ((DWORD *)(d->bits + y * d->d.lPitch))[x] = fx ? fx->dwFillColor : 0;
        dp_mirror_written(d->bits);
    } else {
        if (!s) return DDERR_INVALIDPARAMS;
        SetRect(&S, 0, 0, s->d.dwWidth, s->d.dwHeight);
        if (sr) S = *sr;
        int w = D.right - D.left, h = D.bottom - D.top;
        if (S.right - S.left != w || S.bottom - S.top != h) return DDERR_UNSUPPORTED;
        int cut = max(0, max(-D.left, -S.left)), cuty = max(0, max(-D.top, -S.top));
        D.left += cut; S.left += cut; w -= cut; D.top += cuty; S.top += cuty; h -= cuty;
        w = min(w, min((int)d->d.dwWidth - D.left, (int)s->d.dwWidth - S.left)); h = min(h, min((int)d->d.dwHeight - D.top, (int)s->d.dwHeight - S.top));
        if (w <= 0 || h <= 0) return DD_OK;
        uint8_t *to = d->bits + D.top * d->d.lPitch + D.left * 4, *from = s->bits + S.top * s->d.lPitch + S.left * 4;
        if (to != from) for (int i = 0; i < h; i++) { int y = to > from ? h - 1 - i : i; memmove(to + y * d->d.lPitch, from + y * s->d.lPitch, w * 4); }
        if (s->bits != d->bits) dp_mirror_written(d->bits);
        else if (to != from) dp_mirror_moved(d->bits, S.left, S.top, D.left, D.top, w, h);
    }
    if (d->screen) show(d);
    return DD_OK;
}
static HRESULT WINAPI sf_bltfast(surface *d, DWORD x, DWORD y, surface *s, RECT *sr, DWORD f)
{
    RECT S = { 0, 0, s->d.dwWidth, s->d.dwHeight };
    (void)f;
    if (sr) S = *sr;
    RECT D = { x, y, x + S.right - S.left, y + S.bottom - S.top };
    return sf_blt(d, &D, s, &S, 0, NULL);
}
static void *vt_surface[36] = { sf_query, ob_addref, sf_release, no2, no2, sf_blt, no4, sf_bltfast, no3, no3, no4, sf_flip, sf_attached, ok2, sf_caps, sf_get_clipper, no3, no2, ok2, no3, no2,
    sf_format, sf_desc, no3, ok1, sf_lock, no2, ok1, sf_set_clipper, ok3, no3, ok2, ok2, no6, no2, no3 };

static surface *surface_new(int w, int h, DWORD caps, uint8_t *bits)
{
    surface *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->vt = vt_surface; s->refs = 1; s->own = !bits;
    s->bits = bits ? bits : VirtualAlloc(NULL, w * h * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!s->bits) { free(s); return NULL; }
    s->d = (DDSURFACEDESC){ .dwSize = sizeof s->d, .dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_LPSURFACE, .dwWidth = w, .dwHeight = h, .lPitch = w * 4,
        .lpSurface = s->bits, .ddpfPixelFormat = XRGB, .ddsCaps = { caps } };
    return s;
}

/* ---- the DirectDraw object: version 1 and 2 are two method tables of one object ---- */
static HRESULT query(dd *d, REFIID r, void **out)
{
    *out = IsEqualGUID(r, &IID_IUnknown) || IsEqualGUID(r, &IID_IDirectDraw) ? (void *)&d->vt1 : IsEqualGUID(r, &IID_IDirectDraw2) ? (void *)&d->vt2 : NULL;
    if (!*out) return E_NOINTERFACE;
    d->refs++;
    return DD_OK;
}
static ULONG release(dd *d) { ULONG n = --d->refs; if (!n) free(d); return n; }
static HRESULT WINAPI d1_query(void *p, REFIID r, void **o) { return query(DD1(p), r, o); }
static HRESULT WINAPI d2_query(void *p, REFIID r, void **o) { return query(DD2(p), r, o); }
static ULONG WINAPI d1_addref(void *p) { return ++DD1(p)->refs; }
static ULONG WINAPI d2_addref(void *p) { return ++DD2(p)->refs; }
static ULONG WINAPI d1_release(void *p) { return release(DD1(p)); }
static ULONG WINAPI d2_release(void *p) { return release(DD2(p)); }
static HRESULT WINAPI d_clipper(void *p, DWORD f, void **o, void *u) { (void)p; (void)f; (void)u; return object_new(vt_clipper, o); }
static HRESULT WINAPI d_palette(void *p, DWORD f, void *e, void **o, void *u) { (void)p; (void)f; (void)e; (void)u; return object_new(vt_palette, o); }

static HRESULT create_surface(dd *d, DDSURFACEDESC *in, void **out)
{
    DWORD caps = in->dwSize == sizeof(DDSURFACEDESC2) ? ((DDSURFACEDESC2 *)in)->ddsCaps.dwCaps : in->ddsCaps.dwCaps;
    surface *s;
    if (!(in->dwFlags & DDSD_CAPS)) caps = 0;
    if (caps & DDSCAPS_PRIMARYSURFACE) {
        s = surface_new(d->w, d->h, caps | DDSCAPS_FRONTBUFFER | DDSCAPS_VISIBLE, NULL);
        if (!s) return DDERR_OUTOFMEMORY;
        s->screen = 1;
        if (in->dwFlags & DDSD_BACKBUFFERCOUNT && in->dwBackBufferCount) {
            s->d.dwFlags |= DDSD_BACKBUFFERCOUNT; s->d.dwBackBufferCount = 1;
            s->back = surface_new(d->w, d->h, (caps & ~DDSCAPS_PRIMARYSURFACE) | DDSCAPS_BACKBUFFER, s->bits);
            if (!s->back) { sf_release(s); return DDERR_OUTOFMEMORY; }
        }
    } else {
        if (caps & DDSCAPS_ZBUFFER || !(in->dwFlags & DDSD_WIDTH) || !(in->dwFlags & DDSD_HEIGHT)) return DDERR_UNSUPPORTED;
        s = surface_new(in->dwWidth, in->dwHeight, caps | (caps & DDSCAPS_VIDEOMEMORY ? 0 : DDSCAPS_SYSTEMMEMORY), NULL);
        if (!s) return DDERR_OUTOFMEMORY;
    }
    *out = s;
    return DD_OK;
}
static HRESULT WINAPI d1_surface(void *p, DDSURFACEDESC *in, void **o, void *u) { (void)u; return create_surface(DD1(p), in, o); }
static HRESULT WINAPI d2_surface(void *p, DDSURFACEDESC *in, void **o, void *u) { (void)u; return create_surface(DD2(p), in, o); }

/* Any size can be shown, so the list has the sizes the game knows and the usual ones above, not what the monitor can do */
static HRESULT WINAPI d_modes(void *p, DWORD f, void *like, void *ctx, LPDDENUMMODESCALLBACK cb)
{
    static const WORD size[][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1152, 864 }, { 1280, 720 }, { 1280, 800 }, { 1280, 960 }, { 1280, 1024 }, { 1366, 768 }, { 1440, 900 }, { 1600, 900 },
        { 1600, 1200 }, { 1680, 1050 }, { 1920, 1080 }, { 1920, 1200 }, { 2560, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 } };
    (void)p; (void)like;
    for (unsigned i = 0; i < sizeof size / sizeof *size; i++) for (int bits = 16; bits <= 32; bits += 16) {
        DDSURFACEDESC d = { .dwSize = sizeof d, .dwFlags = DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE, .dwWidth = size[i][0], .dwHeight = size[i][1], .lPitch = size[i][0] * bits / 8,
            .dwRefreshRate = f & DDEDM_REFRESHRATES ? 60 : 0, .ddpfPixelFormat = XRGB };
        if (bits == 16) { DDPIXELFORMAT *x = &d.ddpfPixelFormat; x->dwRGBBitCount = 16; x->dwRBitMask = 0xf800; x->dwGBitMask = 0x7e0; x->dwBBitMask = 0x1f; }
        if (cb(&d, ctx) == DDENUMRET_CANCEL) return DD_OK;
    }
    return DD_OK;
}
static HRESULT WINAPI d_caps(void *p, DDCAPS *a, DDCAPS *b)
{
    (void)p;
    for (int i = 0; i < 2; i++, a = b) if (a) {
        DWORD n = a->dwSize; DDCAPS c;
        if (n < 4 || n > sizeof c) return DDERR_INVALIDPARAMS;
        memset(&c, 0, sizeof c);
        c.dwCaps = DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_GDI; c.dwCaps2 = DDCAPS2_CANRENDERWINDOWED | DDCAPS2_WIDESURFACES; c.dwVidMemTotal = c.dwVidMemFree = 64 << 20;
        c.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_BACKBUFFER | DDSCAPS_COMPLEX | DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER | DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY | DDSCAPS_VIDEOMEMORY;
        memcpy(a, &c, n); a->dwSize = n;
    }
    return DD_OK;
}
static HRESULT get_mode(dd *d, DDSURFACEDESC *o)
{
    surface s = { .d = { .dwFlags = DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT, .dwWidth = d->w, .dwHeight = d->h, .lPitch = d->w * 4, .ddpfPixelFormat = XRGB } };
    return sf_desc(&s, o);
}
static HRESULT WINAPI d1_get_mode(void *p, DDSURFACEDESC *o) { return get_mode(DD1(p), o); }
static HRESULT WINAPI d2_get_mode(void *p, DDSURFACEDESC *o) { return get_mode(DD2(p), o); }
static HRESULT WINAPI d_frequency(void *p, DWORD *hz) { (void)p; *hz = 60; return DD_OK; }
static HRESULT set_mode(dd *d, int w, int h)
{
    if (w < 1 || h < 1 || w > 16384 || h > 16384) return DDERR_UNSUPPORTEDMODE;
    d->w = w; d->h = h;
    dp_set_mode(w, h);
    return DD_OK;
}
static HRESULT WINAPI d1_set_mode(void *p, DWORD w, DWORD h, DWORD bits) { (void)bits; return set_mode(DD1(p), w, h); }
static HRESULT WINAPI d2_set_mode(void *p, DWORD w, DWORD h, DWORD bits, DWORD hz, DWORD f) { (void)bits; (void)hz; (void)f; return set_mode(DD2(p), w, h); }
static HRESULT WINAPI d_memory(void *p, void *c, DWORD *all, DWORD *left) { (void)p; (void)c; if (all) *all = 64 << 20; if (left) *left = 64 << 20; return DD_OK; }

static void *vt_dd1[] = { d1_query, d1_addref, d1_release, ok1, d_clipper, d_palette, d1_surface, no3, d_modes, no5, ok1, d_caps, d1_get_mode, no3, no2, d_frequency, no2, no2, ok2, ok1, ok3, d1_set_mode, ok3 };
static void *vt_dd2[] = { d2_query, d2_addref, d2_release, ok1, d_clipper, d_palette, d2_surface, no3, d_modes, no5, ok1, d_caps, d2_get_mode, no3, no2, d_frequency, no2, no2, ok2, ok1, ok3, d2_set_mode, ok3, d_memory };

HRESULT WINAPI dp_DirectDrawCreate(GUID *g, void **out, void *outer)
{
    dd *d = calloc(1, sizeof *d);
    (void)g; (void)outer;
    if (!d) return DDERR_OUTOFMEMORY;
    d->vt1 = vt_dd1; d->vt2 = vt_dd2; d->refs = 1; d->w = dp.w; d->h = dp.h;
    *out = &d->vt1;
    return DD_OK;
}
HRESULT WINAPI dp_DirectDrawEnumerateA(void *cb, void *ctx) { ((LPDDENUMCALLBACKA)cb)(NULL, "Primary Display Driver", "display", ctx); return DD_OK; }
