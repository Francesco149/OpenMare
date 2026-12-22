/* rh_dev9.c — --headless: a fake Direct3D 9 under GOG's DirectDraw wrapper.
 *
 * Retail's SGL (ddraw_Dll.dll) talks DirectDraw 7 to GOG's wrapper (<game>\ddraw.dll), which implements it on
 * Direct3D 9. With --headless the wrapper's Direct3DCreate9 returns this fake instead of the system's: nothing
 * is drawn, no GPU / desktop session / X server is needed (a run starts straight from sshd on Windows, or under
 * wine with no display). What the wrapper uses is small (--d3d-census, rh_display.c, measured 2026-11-13 on
 * rh-newgame): DirectDraw surfaces are its own 16-bit memory; per present it locks a 32-bit SYSTEMMEM offscreen
 * surface, converts into it, UpdateSurface → a texture, StretchRect, one DrawPrimitiveUP with a pixel shader,
 * Present. So a surface here is plain memory (LockRect = its bytes, pitch = width × bytes per pixel, as the real
 * driver answered for SYSTEMMEM surfaces); copies (UpdateSurface / UpdateTexture / StretchRect / ColorFill) are
 * done on the CPU; draws, shaders and states are recorded or dropped.
 *
 * The adapter answers (display modes, CheckDeviceFormat, caps, the desktop mode) are the reference machine's
 * real ones (rh_dev9_ref.h, from a --d3d-census run: gen_dev9_ref.py), so the wrapper — and through its
 * DirectDraw enumeration, retail — decide as they do there.
 *
 * Determinism + savestates: every fake object and every byte it holds live in the DEV region (0x60000000..),
 * and so does every allocation the WRAPPER makes (its HeapAlloc / VirtualAlloc imports are rebound here when
 * --headless): a tick can then only change memory inside rhost's deterministic regions (rh_snap.c). The DEV
 * allocator's metadata is in-band (a snapshot of the region is a snapshot of the allocator).
 *
 * Method tables: tools/rhost/gen_dev9.py emits a counting default stub (S_OK, writes nothing) for every
 * method not written here (`<Iface>_x_<Method>`), the vtables, and a signature assert per hand-written
 * method. Default stubs the wrapper called are listed at exit (`dev9: defaulted ...`): review each.
 * (Allocator and generator from openrecet tools/rhost/rh_dev.c, gen_dev.py.) */
#define CINTERFACE
#define COBJMACROS
#include "rhost.h"
#include <initguid.h>
#include <d3d9.h>
#include "rh_dev9_ref.h"

/* ================= DEV region: deterministic allocator, metadata in-band ================= */
#define DEV_MAGIC 0x56454452u   /* "RDEV" */
#define DEV_NCLS 48
#define DEV_NVREG 256
typedef struct { uint32_t base, size, used; } vreg_t;
typedef struct {
    uint32_t magic, top, live, bytes, nalloc, nfree, bigfree, pad;
    uint32_t fl[DEV_NCLS];
    vreg_t vreg[DEV_NVREG];      /* the wrapper's VirtualAlloc regions (64 KB-aligned spans) */
    uint32_t vtop;               /* next free address of the VREG sub-area */
    uint32_t d3d, dev;           /* the fake IDirect3D9 / IDirect3DDevice9 */
} devhdr_t;
typedef struct { uint32_t cap, cls, magic, req; } dblk_t;
typedef struct { uint32_t next, size; } dspan_t;
#define DH ((devhdr_t *)(uintptr_t)RH_DEV_LO)
#define DBLK_LIVE 0xD0B10C4Bu
#define DCLS_BIG 0xFFFFu
#define DEV_VREG_LO 0x68000000u   /* [RH_DEV_LO, DEV_VREG_LO) = blocks, [DEV_VREG_LO, RH_DEV_HI) = VirtualAlloc spans */
static uint32_t g_dev_committed, g_vreg_committed = DEV_VREG_LO;

static void dev_commit_to(uint32_t *committed, uint32_t top, uint32_t limit)
{
    if (top <= *committed) return;
    uint32_t want = (top + 0xfffffu) & ~0xfffffu;
    if (want > limit) rh_fatal("rh_dev9: DEV region exhausted (top %08x, limit %08x)", top, limit);
    if (!VirtualAlloc((void *)(uintptr_t)*committed, want - *committed, MEM_COMMIT, PAGE_EXECUTE_READWRITE))
        rh_fatal("rh_dev9: commit %08x..%08x failed (err %lu)", *committed, want, GetLastError());
    rh_snap_committed(*committed, want);
    *committed = want;
}
static uint32_t dev_bump(uint32_t sz)
{
    uint32_t p = DH->top;
    dev_commit_to(&g_dev_committed, p + sz, DEV_VREG_LO);
    DH->top = p + sz;
    return p;
}
static uint32_t dev_class(uint32_t n, uint32_t *cap)
{
    if (n <= 256) { uint32_t c = n ? (n + 15u) & ~15u : 16u; *cap = c; return c / 16u - 1u; }
    int k = 31 - __builtin_clz(n - 1);
    uint32_t step = 1u << (k - 2), c = (n + step - 1) & ~(step - 1);
    *cap = c;
    return 16u + (uint32_t)(k - 8) * 4u + (c / step - 5u);
}
static void *dev_alloc(uint32_t n)
{
    dblk_t *b;
    if (n <= 0x10000u) {
        uint32_t cap, cls = dev_class(n, &cap), p = DH->fl[cls];
        if (p) { b = (dblk_t *)(uintptr_t)p; DH->fl[cls] = *(uint32_t *)(b + 1); }
        else { b = (dblk_t *)(uintptr_t)dev_bump(cap + sizeof *b); b->cap = cap; b->cls = cls; }
    } else {
        uint32_t chunk = (n + sizeof *b + 0xfffu) & ~0xfffu, *link = &DH->bigfree, p = 0;
        for (uint32_t s = *link; s; link = &((dspan_t *)(uintptr_t)s)->next, s = *link) {
            dspan_t *sp = (dspan_t *)(uintptr_t)s;
            if (sp->size < chunk) continue;
            if (sp->size == chunk) *link = sp->next;
            else { dspan_t *rest = (dspan_t *)(uintptr_t)(s + chunk); rest->next = sp->next; rest->size = sp->size - chunk; *link = s + chunk; }
            p = s; break;
        }
        if (!p) p = dev_bump(chunk);
        b = (dblk_t *)(uintptr_t)p; b->cap = chunk - sizeof *b; b->cls = DCLS_BIG;
    }
    b->magic = DBLK_LIVE; b->req = n;
    memset(b + 1, 0, b->cap);
    DH->live++; DH->bytes += b->cap; DH->nalloc++;
    return b + 1;
}
static int dev_is_block(const void *ptr)
{
    uint32_t a = (uint32_t)(uintptr_t)ptr;
    return a >= RH_DEV_LO + sizeof(devhdr_t) && a < DH->top && ((const dblk_t *)ptr - 1)->magic == DBLK_LIVE;
}
static void dev_free(void *ptr)
{
    if (!ptr) return;
    dblk_t *b = (dblk_t *)ptr - 1;
    if (b->magic != DBLK_LIVE) { rh_log("rh_dev9: free of a dead block %p (f%u)\n", ptr, g_frame); return; }
    b->magic = 0; DH->live--; DH->bytes -= b->cap; DH->nfree++;
    if (b->cls != DCLS_BIG) { *(uint32_t *)(b + 1) = DH->fl[b->cls]; DH->fl[b->cls] = (uint32_t)(uintptr_t)b; return; }
    uint32_t lo = (uint32_t)(uintptr_t)b, sz = b->cap + sizeof *b, *link = &DH->bigfree, prev = 0;
    while (*link && *link < lo) { prev = *link; link = &((dspan_t *)(uintptr_t)*link)->next; }
    dspan_t *n = (dspan_t *)(uintptr_t)lo; n->next = *link; n->size = sz; *link = lo;
    if (n->next && lo + n->size == n->next) { dspan_t *r = (dspan_t *)(uintptr_t)n->next; n->size += r->size; n->next = r->next; }
    if (prev) { dspan_t *l = (dspan_t *)(uintptr_t)prev; if (prev + l->size == lo) { l->size += n->size; l->next = n->next; } }
}
/* the tracked DEV ranges (rh_snap.c / rh_state.c): blocks, then VirtualAlloc spans */
int rh_dev_ranges(uint32_t (*out)[2], int max)
{
    int n = 0;
    if (!O.headless || !g_dev_committed) return 0;
    if (n < max) { out[n][0] = RH_DEV_LO; out[n][1] = (DH->top + 0xfffu) & ~0xfffu; n++; }
    if (n < max && DH->vtop > DEV_VREG_LO) { out[n][0] = DEV_VREG_LO; out[n][1] = DH->vtop; n++; }
    return n;
}
void *rh_dev_alloc(uint32_t n) { return dev_alloc(n); }   /* rh_ddraw.c: the own DirectDraw's objects + pixels */
void rh_dev_free(void *p) { dev_free(p); }
int rh_dev_in(uint32_t v) { return O.headless && v >= RH_DEV_LO && v < RH_DEV_HI; }
static void dev_init(void);
void rh_dev9_reserve(void) { if (O.headless) dev_init(); }   /* main(), first thing: before any system DLL can land there */
static void dev_init(void)
{
    if (g_dev_committed) return;
    if (VirtualAlloc((void *)(uintptr_t)RH_DEV_LO, RH_DEV_HI - RH_DEV_LO, MEM_RESERVE | (rh_port_wants_shadow() ? MEM_WRITE_WATCH : 0), PAGE_EXECUTE_READWRITE) != (void *)(uintptr_t)RH_DEV_LO) {
        for (uint32_t a = RH_DEV_LO; a < RH_DEV_HI; ) {
            MEMORY_BASIC_INFORMATION mi; if (!VirtualQuery((void *)(uintptr_t)a, &mi, sizeof mi)) break;
            if (mi.State != MEM_FREE) {
                char mod[MAX_PATH] = ""; GetModuleFileNameA((HMODULE)mi.AllocationBase, mod, sizeof mod);
                rh_log("rh_dev9: %08x+%lx state %lx type %lx alloc %p %s\n", a, (unsigned long)mi.RegionSize, (unsigned long)mi.State, (unsigned long)mi.Type, mi.AllocationBase, mod);
            }
            a = (uint32_t)(uintptr_t)mi.BaseAddress + (uint32_t)mi.RegionSize;
        }
        rh_fatal("rh_dev9: cannot reserve the DEV region %08x..%08x (err %lu)", RH_DEV_LO, RH_DEV_HI, GetLastError());
    }
    g_dev_committed = RH_DEV_LO;
    dev_commit_to(&g_dev_committed, RH_DEV_LO + sizeof(devhdr_t), DEV_VREG_LO);
    memset(DH, 0, sizeof *DH);
    DH->magic = DEV_MAGIC; DH->top = RH_DEV_LO + ((sizeof(devhdr_t) + 15u) & ~15u); DH->vtop = DEV_VREG_LO;
}

/* ================= the wrapper's memory (its heap + VirtualAlloc imports, --headless) ================= */
#define FAKE_WHEAP ((HANDLE)(uintptr_t)0x6EA70000u)
static HANDLE WINAPI wh_GetProcessHeap(void) { return FAKE_WHEAP; }
static HANDLE WINAPI wh_HeapCreate(DWORD o, SIZE_T i, SIZE_T m) { (void)o; (void)i; (void)m; return FAKE_WHEAP; }
static BOOL WINAPI wh_HeapDestroy(HANDLE h) { (void)h; return TRUE; }
static LPVOID WINAPI wh_HeapAlloc(HANDLE h, DWORD f, SIZE_T n) { (void)h; (void)f; return dev_alloc((uint32_t)n); }
static SIZE_T WINAPI wh_HeapSize(HANDLE h, DWORD f, LPCVOID p)
{ (void)h; (void)f; if (!dev_is_block(p)) { rh_log("dev9: wrapper HeapSize(%p) not ours\n", p); return (SIZE_T)-1; } return ((const dblk_t *)p - 1)->req; }
static BOOL WINAPI wh_HeapFree(HANDLE h, DWORD f, LPVOID p)
{
    (void)h; (void)f;
    if (!p) return TRUE;
    if (!dev_is_block(p)) { rh_log("dev9: wrapper HeapFree(%p) not ours\n", p); return FALSE; }
    dev_free(p); return TRUE;
}
static LPVOID WINAPI wh_HeapReAlloc(HANDLE h, DWORD f, LPVOID p, SIZE_T n)
{
    (void)h;
    if (!p) return dev_alloc((uint32_t)n);
    if (!dev_is_block(p)) { rh_log("dev9: wrapper HeapReAlloc(%p) not ours\n", p); return NULL; }
    dblk_t *b = (dblk_t *)p - 1;
    if (n <= b->cap) { if (n > b->req) memset((uint8_t *)p + b->req, 0, n - b->req); b->req = (uint32_t)n; return p; }
    if (f & HEAP_REALLOC_IN_PLACE_ONLY) return NULL;
    void *q = dev_alloc((uint32_t)n);
    memcpy(q, p, b->req);
    dev_free(p);
    return q;
}
static vreg_t *vreg_of(uint32_t a)
{
    for (int i = 0; i < DEV_NVREG; i++) { vreg_t *r = &DH->vreg[i]; if (r->used && a >= r->base && a < r->base + r->size) return r; }
    return NULL;
}
static LPVOID WINAPI wh_VirtualAlloc(LPVOID addr, SIZE_T size, DWORD type, DWORD prot)
{
    (void)prot;
    uint32_t a = (uint32_t)(uintptr_t)addr;
    if (a) {                                     /* commit inside a span we handed out (the CRT's small-block heap) */
        vreg_t *r = vreg_of(a);
        if (r && a + size <= r->base + r->size) return (void *)(uintptr_t)(a & ~0xfffu);
        rh_log("dev9: wrapper VirtualAlloc(%p, %lx, %lx) outside its spans: refused\n", addr, (unsigned long)size, (unsigned long)type);
        SetLastError(ERROR_INVALID_ADDRESS); return NULL;
    }
    uint32_t sz = ((uint32_t)size + 0xffffu) & ~0xffffu;
    vreg_t *slot = NULL;
    for (int i = 0; i < DEV_NVREG; i++) if (!DH->vreg[i].used && DH->vreg[i].size == sz) { slot = &DH->vreg[i]; break; }   /* reuse an exact fit */
    if (!slot) {
        for (int i = 0; i < DEV_NVREG; i++) if (!DH->vreg[i].used && !DH->vreg[i].size) { slot = &DH->vreg[i]; break; }
        if (!slot) rh_fatal("rh_dev9: wrapper VirtualAlloc: span table full");
        slot->base = DH->vtop; slot->size = sz;
        DH->vtop += sz;
        dev_commit_to(&g_vreg_committed, DH->vtop, RH_DEV_HI);
    }
    slot->used = 1;
    memset((void *)(uintptr_t)slot->base, 0, slot->size);
    return (void *)(uintptr_t)slot->base;
}
static BOOL WINAPI wh_VirtualFree(LPVOID addr, SIZE_T size, DWORD type)
{
    uint32_t a = (uint32_t)(uintptr_t)addr;
    vreg_t *r = vreg_of(a);
    if (!r) { rh_log("dev9: wrapper VirtualFree(%p) not ours\n", addr); return FALSE; }
    if (type & MEM_RELEASE) { memset((void *)(uintptr_t)r->base, 0, r->size); r->used = 0; return TRUE; }
    uint32_t lo = a & ~0xfffu, hi = (uint32_t)((a + size + 0xfffu) & ~0xfffu);   /* decommit: reads as zeros here */
    if (hi > r->base + r->size) hi = r->base + r->size;
    memset((void *)(uintptr_t)lo, 0, hi - lo);
    return TRUE;
}
static MMRESULT WINAPI wh_timeSetEvent(UINT d, UINT res, LPTIMECALLBACK cb, DWORD_PTR u, UINT f)
{ (void)res; (void)cb; (void)u; rh_log("dev9: wrapper timeSetEvent(%u ms, flags %x): not run (headless)\n", d, f); return 0x77; }
static MMRESULT WINAPI wh_timeKillEvent(UINT id) { (void)id; return TIMERR_NOERROR; }

void *rh_dev9_wrapper_import(const char *name)
{
    if (!O.headless) return NULL;
    dev_init();
    static const struct { const char *n; void *f; } T[] = {
        { "GetProcessHeap", (void *)wh_GetProcessHeap }, { "HeapCreate", (void *)wh_HeapCreate }, { "HeapDestroy", (void *)wh_HeapDestroy },
        { "HeapAlloc", (void *)wh_HeapAlloc }, { "HeapFree", (void *)wh_HeapFree }, { "HeapReAlloc", (void *)wh_HeapReAlloc },
        { "HeapSize", (void *)wh_HeapSize }, { "VirtualAlloc", (void *)wh_VirtualAlloc }, { "VirtualFree", (void *)wh_VirtualFree },
        { "timeSetEvent", (void *)wh_timeSetEvent }, { "timeKillEvent", (void *)wh_timeKillEvent },
    };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(name, T[i].n)) return T[i].f;
    return NULL;
}

/* ================= the fake Direct3D 9 ================= */

extern void *const vt_IDirect3D9[], *const vt_IDirect3DDevice9[], *const vt_IDirect3DSwapChain9[], *const vt_IDirect3DSurface9[],
            *const vt_IDirect3DTexture9[], *const vt_IDirect3DVertexBuffer9[], *const vt_IDirect3DIndexBuffer9[],
            *const vt_IDirect3DVertexDeclaration9[], *const vt_IDirect3DVertexShader9[], *const vt_IDirect3DPixelShader9[],
            *const vt_IDirect3DStateBlock9[], *const vt_IDirect3DQuery9[];

enum { K_D3D = 1, K_DEV, K_SWAP, K_SURF, K_TEX, K_VB, K_IB, K_DECL, K_VS, K_PS, K_SB, K_QUERY };
typedef struct obj { void *const *vt; LONG ref; uint32_t kind; struct obj *owner; } obj_t;   /* owner: refcount goes to it */
typedef struct surf { obj_t o; D3DSURFACE_DESC d; uint32_t pitch, bpp; uint8_t *bits; uint32_t level, locked; } surf_t;
typedef struct { obj_t o; UINT w, h, levels; DWORD usage; D3DFORMAT fmt; D3DPOOL pool; surf_t *lv[14]; } tex_t;
typedef struct { obj_t o; UINT len; DWORD usage, fvf; D3DFORMAT fmt; D3DPOOL pool; uint8_t *bits; } buf_t;
typedef struct { obj_t o; struct dev *dev; surf_t *bb; } swap_t;
typedef struct { obj_t o; uint32_t n; } blob_t;   /* shaders, declarations, state blocks, queries */
typedef struct dev {
    obj_t o; D3DPRESENT_PARAMETERS pp; HWND focus; DWORD flags; swap_t *sc; surf_t *rt[4], *ds;
    DWORD rs[256]; DWORD ss[16][14]; DWORD tss[8][33]; obj_t *tex[16]; D3DMATRIX xf[260]; D3DVIEWPORT9 vp; D3DMATERIAL9 mat;
    D3DGAMMARAMP gamma; obj_t *decl, *vs, *ps, *ib; obj_t *vb[4]; UINT vboff[4], vbstride[4]; DWORD fvf; RECT scissor;
    uint32_t presents, scenes, draws, in_sb;
} dev_t;

static void *obj_new(uint32_t size, void *const *vt, uint32_t kind, obj_t *owner)
{
    obj_t *o = dev_alloc(size);
    o->vt = vt; o->ref = 1; o->kind = kind; o->owner = owner;
    return o;
}
static ULONG obj_addref(obj_t *o) { return o->owner ? (ULONG)InterlockedIncrement(&o->owner->ref) : (ULONG)InterlockedIncrement(&o->ref); }
static void obj_destroy(obj_t *o);
static void dev_destroy(obj_t *o);
static ULONG obj_release(obj_t *o)
{
    if (o->owner) return obj_release(o->owner);   /* a texture level / the back buffer: lives with its owner */
    LONG r = InterlockedDecrement(&o->ref);
    if (r == 0 && o->kind == K_DEV) dev_destroy(o);   /* each screen-mode switch makes a new device: free the old (~18 MB) */
    else if (r == 0 && o->kind != K_D3D) obj_destroy(o);
    return r < 0 ? 0 : (ULONG)r;
}
static void surf_free(surf_t *s) { if (s) { dev_free(s->bits); dev_free(s); } }
static void obj_destroy(obj_t *o)
{
    switch (o->kind) {
    case K_SURF: surf_free((surf_t *)o); return;
    case K_TEX: { tex_t *t = (tex_t *)o; for (UINT i = 0; i < t->levels; i++) surf_free(t->lv[i]); dev_free(t); return; }
    case K_VB: case K_IB: dev_free(((buf_t *)o)->bits); dev_free(o); return;
    case K_SWAP: surf_free(((swap_t *)o)->bb); dev_free(o); return;
    default: dev_free(o); return;
    }
}
/* A device binding: AddRef the new, Release the old. A child of the binding device itself (its back buffer as a
 * render target) is an internal reference, as in real d3d9 — counting it kept every device alive forever. */
static void ref_set_dev(obj_t *dev, obj_t **slot, void *nw)
{
    obj_t *n = nw, *old = *slot;
    *slot = n;
    if (n && n->owner != dev) obj_addref(n);
    if (old && old->owner != dev) obj_release(old);
}
/* QueryInterface: IUnknown or the object's own interface only (a real d3d9 object answers E_NOINTERFACE to IID_IDirect3D9Ex:
 * a yes made the wrapper call D3D9Ex methods past the end of the vtable) */
static int qi_ok(const obj_t *o, REFIID riid)
{
    static const GUID iunk = { 0x00000000, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    if (IsEqualGUID(riid, &iunk)) return 1;
    switch (o->kind) {
    case K_D3D: return IsEqualGUID(riid, &IID_IDirect3D9);
    case K_DEV: return IsEqualGUID(riid, &IID_IDirect3DDevice9);
    case K_SWAP: return IsEqualGUID(riid, &IID_IDirect3DSwapChain9);
    case K_SURF: return IsEqualGUID(riid, &IID_IDirect3DSurface9) || IsEqualGUID(riid, &IID_IDirect3DResource9);
    case K_TEX: return IsEqualGUID(riid, &IID_IDirect3DTexture9) || IsEqualGUID(riid, &IID_IDirect3DBaseTexture9) || IsEqualGUID(riid, &IID_IDirect3DResource9);
    case K_VB: return IsEqualGUID(riid, &IID_IDirect3DVertexBuffer9) || IsEqualGUID(riid, &IID_IDirect3DResource9);
    case K_IB: return IsEqualGUID(riid, &IID_IDirect3DIndexBuffer9) || IsEqualGUID(riid, &IID_IDirect3DResource9);
    case K_DECL: return IsEqualGUID(riid, &IID_IDirect3DVertexDeclaration9);
    case K_VS: return IsEqualGUID(riid, &IID_IDirect3DVertexShader9);
    case K_PS: return IsEqualGUID(riid, &IID_IDirect3DPixelShader9);
    case K_SB: return IsEqualGUID(riid, &IID_IDirect3DStateBlock9);
    case K_QUERY: return IsEqualGUID(riid, &IID_IDirect3DQuery9);
    }
    return 0;
}
#define QI_BODY(This) do { if (!ppv) return E_POINTER; \
    if (!qi_ok((obj_t *)(This), riid)) { *ppv = NULL; return E_NOINTERFACE; } \
    obj_addref((obj_t *)(This)); *ppv = (This); return S_OK; } while (0)

static uint32_t fmt_bpp(D3DFORMAT f)   /* bytes per pixel; 0 = block-compressed (DXTn) */
{
    switch ((uint32_t)f) {
    case 20: return 3;
    case 21: case 22: case 31: case 32: case 33: case 34: case 35: case 62: case 63: case 64: case 67: case 71: case 75: case 77: case 79:
    case 82: case 83: case 102: case 112: case 114: return 4;
    case 23: case 24: case 25: case 26: case 29: case 30: case 40: case 51: case 60: case 61: case 70: case 73: case 80: case 81: case 101: case 111: return 2;
    case 27: case 28: case 41: case 50: case 52: return 1;
    case 36: case 110: case 113: case 115: return 8;
    case 116: return 16;
    default: return 0;
    }
}
static surf_t *surf_new(dev_t *d, UINT w, UINT h, D3DFORMAT fmt, D3DPOOL pool, DWORD usage, D3DRESOURCETYPE type, obj_t *owner, uint32_t level)
{
    (void)d;
    surf_t *s = obj_new(sizeof *s, vt_IDirect3DSurface9, K_SURF, owner);
    s->d.Format = fmt; s->d.Type = type; s->d.Usage = usage; s->d.Pool = pool; s->d.Width = w; s->d.Height = h;
    s->bpp = fmt_bpp(fmt); s->level = level;
    if (s->bpp) s->pitch = w * s->bpp;
    else { uint32_t bw = (w + 3) / 4, blk = (uint32_t)fmt == MAKEFOURCC('D', 'X', 'T', '1') ? 8 : 16; s->pitch = bw * blk; h = (h + 3) / 4; }
    s->bits = dev_alloc(s->pitch * (h ? h : 1));
    return s;
}

/* ---- IDirect3D9 ---- */
static HRESULT WINAPI IDirect3D9_x_QueryInterface(IDirect3D9 *This, REFIID riid, void **ppv) { QI_BODY(This); }
static ULONG WINAPI IDirect3D9_x_AddRef(IDirect3D9 *This) { return obj_addref((obj_t *)This); }
static ULONG WINAPI IDirect3D9_x_Release(IDirect3D9 *This) { return obj_release((obj_t *)This); }
static UINT WINAPI IDirect3D9_x_GetAdapterCount(IDirect3D9 *This) { (void)This; return 1; }
static HRESULT WINAPI IDirect3D9_x_GetAdapterIdentifier(IDirect3D9 *This, UINT a, DWORD f, D3DADAPTER_IDENTIFIER9 *id)
{ (void)This; (void)a; (void)f; memset(id, 0, sizeof *id); strcpy(id->Driver, "rhost-dev9"); strcpy(id->Description, "rhost headless Direct3D 9"); return S_OK; }
static UINT WINAPI IDirect3D9_x_GetAdapterModeCount(IDirect3D9 *This, UINT a, D3DFORMAT f)
{ (void)This; (void)a; for (int i = 0; i < REF_NFMT; i++) if (REF_MODECOUNT[i].fmt == (uint32_t)f) return REF_MODECOUNT[i].n; return 0; }
static HRESULT WINAPI IDirect3D9_x_EnumAdapterModes(IDirect3D9 *This, UINT a, D3DFORMAT f, UINT m, D3DDISPLAYMODE *out)
{
    (void)This; (void)a;
    for (int i = 0; i < REF_NMODES; i++)
        if (REF_MODES[i].fmt == (uint32_t)f && REF_MODES[i].i == m) {
            out->Width = REF_MODES[i].w; out->Height = REF_MODES[i].h; out->RefreshRate = REF_MODES[i].hz; out->Format = (D3DFORMAT)REF_MODES[i].mfmt;
            return S_OK;
        }
    return D3DERR_INVALIDCALL;
}
static HRESULT WINAPI IDirect3D9_x_GetAdapterDisplayMode(IDirect3D9 *This, UINT a, D3DDISPLAYMODE *m) { (void)This; (void)a; *m = REF_MODE; return S_OK; }
static HRESULT WINAPI IDirect3D9_x_CheckDeviceType(IDirect3D9 *This, UINT a, D3DDEVTYPE t, D3DFORMAT df, D3DFORMAT bf, WINBOOL w)
{ (void)This; (void)a; (void)t; (void)df; (void)bf; (void)w; return S_OK; }
static int g_cdf_unknown;
static HRESULT WINAPI IDirect3D9_x_CheckDeviceFormat(IDirect3D9 *This, UINT a, D3DDEVTYPE t, D3DFORMAT af, DWORD u, D3DRESOURCETYPE rt, D3DFORMAT f)
{
    (void)This; (void)a;
    for (int i = 0; i < REF_NCDF; i++)
        if (REF_CDF[i].devtype == (uint32_t)t && REF_CDF[i].adfmt == (uint32_t)af && REF_CDF[i].usage == u && REF_CDF[i].rtype == (uint32_t)rt &&
            REF_CDF[i].fmt == (uint32_t)f) return (HRESULT)REF_CDF[i].hr;
    if (g_cdf_unknown++ < 32) rh_log("dev9: CheckDeviceFormat(%u, %u, %lx, %u, %u) not in the reference: NOTAVAILABLE\n", (unsigned)t, (unsigned)af, (unsigned long)u, (unsigned)rt, (unsigned)f);
    return D3DERR_NOTAVAILABLE;
}
static HRESULT WINAPI IDirect3D9_x_CheckDeviceMultiSampleType(IDirect3D9 *This, UINT a, D3DDEVTYPE t, D3DFORMAT f, WINBOOL w, D3DMULTISAMPLE_TYPE ms, DWORD *q)
{ (void)This; (void)a; (void)t; (void)f; (void)w; if (q) *q = 1; return ms == D3DMULTISAMPLE_NONE ? S_OK : D3DERR_NOTAVAILABLE; }
static HRESULT WINAPI IDirect3D9_x_GetDeviceCaps(IDirect3D9 *This, UINT a, D3DDEVTYPE t, D3DCAPS9 *c)
{ (void)This; (void)a; (void)t; _Static_assert(sizeof REF_CAPS == sizeof *c, "caps size"); memcpy(c, REF_CAPS, sizeof *c); return S_OK; }
static HMONITOR WINAPI IDirect3D9_x_GetAdapterMonitor(IDirect3D9 *This, UINT a) { (void)This; (void)a; return (HMONITOR)(uintptr_t)0x10001; }
static void dev_backbuffer(dev_t *d)
{
    UINT w = d->pp.BackBufferWidth ? d->pp.BackBufferWidth : O.screen_w, h = d->pp.BackBufferHeight ? d->pp.BackBufferHeight : O.screen_h;
    D3DFORMAT f = d->pp.BackBufferFormat != D3DFMT_UNKNOWN ? d->pp.BackBufferFormat : REF_MODE.Format;
    d->pp.BackBufferWidth = w; d->pp.BackBufferHeight = h; d->pp.BackBufferFormat = f;
    if (!d->pp.BackBufferCount) d->pp.BackBufferCount = 1;
    if (d->sc->bb) {
        for (int i = 0; i < 4; i++) if (d->rt[i] == d->sc->bb) d->rt[i] = NULL;
        surf_free(d->sc->bb);
    }
    d->sc->bb = surf_new(d, w, h, f, D3DPOOL_DEFAULT, D3DUSAGE_RENDERTARGET, D3DRTYPE_SURFACE, &d->o, 0);
    ref_set_dev(&d->o, (obj_t **)&d->rt[0], d->sc->bb);
}
static HRESULT WINAPI IDirect3D9_x_CreateDevice(IDirect3D9 *This, UINT a, D3DDEVTYPE t, HWND focus, DWORD fl, D3DPRESENT_PARAMETERS *pp, struct IDirect3DDevice9 **out)
{
    (void)a; (void)t;
    dev_t *d = obj_new(sizeof *d, vt_IDirect3DDevice9, K_DEV, NULL);
    d->pp = *pp; d->focus = focus; d->flags = fl;
    d->sc = obj_new(sizeof *d->sc, vt_IDirect3DSwapChain9, K_SWAP, &d->o); d->sc->dev = d;
    dev_backbuffer(d);
    d->vp.Width = d->pp.BackBufferWidth; d->vp.Height = d->pp.BackBufferHeight; d->vp.MaxZ = 1.0f;
    for (int i = 0; i < 256; i++) d->gamma.red[i] = d->gamma.green[i] = d->gamma.blue[i] = (WORD)(i * 257);
    for (int k = 0; k < 260; k++) for (int i = 0; i < 4; i++) d->xf[k].m[i][i] = 1.0f;
    obj_addref((obj_t *)This);
    DH->dev = (uint32_t)(uintptr_t)d;
    rh_log("dev9: CreateDevice %ux%u fmt %u windowed %d hwnd %p -> %p (headless)\n", d->pp.BackBufferWidth, d->pp.BackBufferHeight,
           (unsigned)d->pp.BackBufferFormat, pp->Windowed, (void *)focus, (void *)d);
    *out = (IDirect3DDevice9 *)d;
    return S_OK;
}

static void dev_destroy(obj_t *o)
{
    dev_t *d = (dev_t *)o;
    obj_t **slots[] = { (obj_t **)&d->rt[0], (obj_t **)&d->rt[1], (obj_t **)&d->rt[2], (obj_t **)&d->rt[3], (obj_t **)&d->ds,
                        &d->decl, &d->vs, &d->ps, &d->ib, &d->vb[0], &d->vb[1], &d->vb[2], &d->vb[3] };
    for (unsigned i = 0; i < sizeof slots / sizeof *slots; i++) ref_set_dev(o, slots[i], NULL);
    for (int i = 0; i < 16; i++) ref_set_dev(o, &d->tex[i], NULL);
    if (d->sc) { surf_free(d->sc->bb); dev_free(d->sc); }
    if (DH->dev == (uint32_t)(uintptr_t)d) DH->dev = 0;
    rh_log("dev9: device %p destroyed (frame %u; DEV live %u blocks, %u bytes, top +%uK)\n", (void *)d, g_frame, DH->live, DH->bytes, (DH->top - RH_DEV_LO) >> 10);
    dev_free(d);
    if (DH->d3d) obj_release((obj_t *)(uintptr_t)DH->d3d);   /* CreateDevice's AddRef */
}

/* ---- IDirect3DDevice9 ---- */
#define D(This) ((dev_t *)(This))
static HRESULT WINAPI IDirect3DDevice9_x_QueryInterface(IDirect3DDevice9 *This, REFIID riid, void **ppv) { QI_BODY(This); }
static ULONG WINAPI IDirect3DDevice9_x_AddRef(IDirect3DDevice9 *This) { return obj_addref((obj_t *)This); }
static ULONG WINAPI IDirect3DDevice9_x_Release(IDirect3DDevice9 *This) { return obj_release((obj_t *)This); }
static HRESULT WINAPI IDirect3DDevice9_x_TestCooperativeLevel(IDirect3DDevice9 *This) { (void)This; return S_OK; }
static UINT WINAPI IDirect3DDevice9_x_GetAvailableTextureMem(IDirect3DDevice9 *This) { (void)This; return 0x7ff00000u; }
static HRESULT WINAPI IDirect3DDevice9_x_GetDirect3D(IDirect3DDevice9 *This, IDirect3D9 **p)
{ (void)This; obj_t *o = (obj_t *)(uintptr_t)DH->d3d; obj_addref(o); *p = (IDirect3D9 *)o; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetDeviceCaps(IDirect3DDevice9 *This, D3DCAPS9 *c)
{ (void)This; _Static_assert(sizeof REF_DEVCAPS == sizeof *c, "devcaps size"); memcpy(c, REF_DEVCAPS, sizeof *c); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetDisplayMode(IDirect3DDevice9 *This, UINT sc, D3DDISPLAYMODE *m) { (void)This; (void)sc; *m = REF_MODE; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetCreationParameters(IDirect3DDevice9 *This, D3DDEVICE_CREATION_PARAMETERS *p)
{ p->AdapterOrdinal = 0; p->DeviceType = D3DDEVTYPE_HAL; p->hFocusWindow = D(This)->focus; p->BehaviorFlags = D(This)->flags; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetSwapChain(IDirect3DDevice9 *This, UINT i, IDirect3DSwapChain9 **p)
{ if (i) return D3DERR_INVALIDCALL; obj_addref(&D(This)->sc->o); *p = (IDirect3DSwapChain9 *)D(This)->sc; return S_OK; }
static UINT WINAPI IDirect3DDevice9_x_GetNumberOfSwapChains(IDirect3DDevice9 *This) { (void)This; return 1; }
static HRESULT WINAPI IDirect3DDevice9_x_Reset(IDirect3DDevice9 *This, D3DPRESENT_PARAMETERS *pp)
{
    dev_t *d = D(This);
    d->pp = *pp;
    dev_backbuffer(d);
    *pp = d->pp;
    rh_log("dev9: Reset %ux%u fmt %u (frame %u)\n", d->pp.BackBufferWidth, d->pp.BackBufferHeight, (unsigned)d->pp.BackBufferFormat, g_frame);
    return S_OK;
}
static HRESULT WINAPI IDirect3DDevice9_x_Present(IDirect3DDevice9 *This, const RECT *s, const RECT *dr, HWND w, const RGNDATA *rg)
{ (void)s; (void)dr; (void)w; (void)rg; D(This)->presents++; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetBackBuffer(IDirect3DDevice9 *This, UINT sc, UINT i, D3DBACKBUFFER_TYPE t, IDirect3DSurface9 **p)
{ (void)sc; (void)i; (void)t; obj_addref(&D(This)->sc->bb->o); *p = (IDirect3DSurface9 *)D(This)->sc->bb; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetRasterStatus(IDirect3DDevice9 *This, UINT sc, D3DRASTER_STATUS *r) { (void)This; (void)sc; memset(r, 0, sizeof *r); r->InVBlank = TRUE; return S_OK; }
static void WINAPI IDirect3DDevice9_x_SetGammaRamp(IDirect3DDevice9 *This, UINT sc, DWORD f, const D3DGAMMARAMP *g) { (void)sc; (void)f; D(This)->gamma = *g; }
static void WINAPI IDirect3DDevice9_x_GetGammaRamp(IDirect3DDevice9 *This, UINT sc, D3DGAMMARAMP *g) { (void)sc; *g = D(This)->gamma; }
static HRESULT WINAPI IDirect3DDevice9_x_CreateTexture(IDirect3DDevice9 *This, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IDirect3DTexture9 **out, HANDLE *sh)
{
    (void)sh;
    if (!w || !h) return D3DERR_INVALIDCALL;
    UINT maxl = 1; for (UINT x = w > h ? w : h; x > 1; x >>= 1) maxl++;
    if (!levels || levels > maxl) levels = maxl;
    if (usage & D3DUSAGE_AUTOGENMIPMAP) levels = 1;
    if (levels > 14) levels = 14;
    tex_t *t = obj_new(sizeof *t, vt_IDirect3DTexture9, K_TEX, NULL);
    t->w = w; t->h = h; t->levels = levels; t->usage = usage; t->fmt = fmt; t->pool = pool;
    for (UINT i = 0; i < levels; i++) {
        UINT lw = w >> i, lh = h >> i;
        t->lv[i] = surf_new(D(This), lw ? lw : 1, lh ? lh : 1, fmt, pool, usage, D3DRTYPE_SURFACE, &t->o, i);
    }
    *out = (IDirect3DTexture9 *)t;
    return S_OK;
}
static HRESULT buf_create(UINT len, DWORD usage, DWORD fvf, D3DFORMAT fmt, D3DPOOL pool, void *const *vt, uint32_t kind, void **out)
{
    buf_t *b = obj_new(sizeof *b, vt, kind, NULL);
    b->len = len; b->usage = usage; b->fvf = fvf; b->fmt = fmt; b->pool = pool; b->bits = dev_alloc(len ? len : 1);
    *out = b;
    return S_OK;
}
static HRESULT WINAPI IDirect3DDevice9_x_CreateVertexBuffer(IDirect3DDevice9 *This, UINT len, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9 **out, HANDLE *sh)
{ (void)This; (void)sh; return buf_create(len, usage, fvf, D3DFMT_VERTEXDATA, pool, vt_IDirect3DVertexBuffer9, K_VB, (void **)out); }
static HRESULT WINAPI IDirect3DDevice9_x_CreateIndexBuffer(IDirect3DDevice9 *This, UINT len, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IDirect3DIndexBuffer9 **out, HANDLE *sh)
{ (void)This; (void)sh; return buf_create(len, usage, 0, fmt, pool, vt_IDirect3DIndexBuffer9, K_IB, (void **)out); }
static HRESULT WINAPI IDirect3DDevice9_x_CreateRenderTarget(IDirect3DDevice9 *This, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, DWORD q, WINBOOL lk, IDirect3DSurface9 **out, HANDLE *sh)
{ (void)ms; (void)q; (void)lk; (void)sh; *out = (IDirect3DSurface9 *)surf_new(D(This), w, h, f, D3DPOOL_DEFAULT, D3DUSAGE_RENDERTARGET, D3DRTYPE_SURFACE, NULL, 0); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_CreateDepthStencilSurface(IDirect3DDevice9 *This, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, DWORD q, WINBOOL disc, IDirect3DSurface9 **out, HANDLE *sh)
{ (void)ms; (void)q; (void)disc; (void)sh; *out = (IDirect3DSurface9 *)surf_new(D(This), w, h, f, D3DPOOL_DEFAULT, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, NULL, 0); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_CreateOffscreenPlainSurface(IDirect3DDevice9 *This, UINT w, UINT h, D3DFORMAT f, D3DPOOL pool, IDirect3DSurface9 **out, HANDLE *sh)
{ (void)sh; *out = (IDirect3DSurface9 *)surf_new(D(This), w, h, f, pool, 0, D3DRTYPE_SURFACE, NULL, 0); return S_OK; }

/* CPU copies between surfaces of one format (nearest-neighbour when the sizes differ) */
static void rect_or_full(const RECT *r, const surf_t *s, RECT *out)
{ if (r) *out = *r; else { out->left = out->top = 0; out->right = (LONG)s->d.Width; out->bottom = (LONG)s->d.Height; } }
static void surf_blit(surf_t *src, const RECT *sr, surf_t *dst, const RECT *dr)
{
    if (!src || !dst || src->d.Format != dst->d.Format || !src->bpp) return;
    RECT a, b; rect_or_full(sr, src, &a); rect_or_full(dr, dst, &b);
    int sw = a.right - a.left, sh = a.bottom - a.top, dw = b.right - b.left, dh = b.bottom - b.top;
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    if (a.right > (LONG)src->d.Width || a.bottom > (LONG)src->d.Height || b.right > (LONG)dst->d.Width || b.bottom > (LONG)dst->d.Height || a.left < 0 || a.top < 0 || b.left < 0 || b.top < 0) return;
    uint32_t bp = src->bpp;
    for (int y = 0; y < dh; y++) {
        const uint8_t *srow = src->bits + (size_t)(a.top + (sh == dh ? y : y * sh / dh)) * src->pitch + (size_t)a.left * bp;
        uint8_t *drow = dst->bits + (size_t)(b.top + y) * dst->pitch + (size_t)b.left * bp;
        if (sw == dw) memcpy(drow, srow, (size_t)dw * bp);
        else for (int x = 0; x < dw; x++) memcpy(drow + (size_t)x * bp, srow + (size_t)(x * sw / dw) * bp, bp);
    }
}
static HRESULT WINAPI IDirect3DDevice9_x_UpdateSurface(IDirect3DDevice9 *This, IDirect3DSurface9 *src, const RECT *sr, IDirect3DSurface9 *dst, const POINT *dp)
{
    (void)This;
    surf_t *s = (surf_t *)src, *d = (surf_t *)dst;
    RECT a; rect_or_full(sr, s, &a);
    RECT b = { dp ? dp->x : 0, dp ? dp->y : 0, 0, 0 };
    b.right = b.left + (a.right - a.left); b.bottom = b.top + (a.bottom - a.top);
    surf_blit(s, &a, d, &b);
    return S_OK;
}
static HRESULT WINAPI IDirect3DDevice9_x_UpdateTexture(IDirect3DDevice9 *This, IDirect3DBaseTexture9 *src, IDirect3DBaseTexture9 *dst)
{
    (void)This;
    tex_t *s = (tex_t *)src, *d = (tex_t *)dst;
    if (s->o.kind != K_TEX || d->o.kind != K_TEX) return D3DERR_INVALIDCALL;
    for (UINT i = 0; i < s->levels && i < d->levels; i++) surf_blit(s->lv[i], NULL, d->lv[i], NULL);
    return S_OK;
}
static HRESULT WINAPI IDirect3DDevice9_x_GetRenderTargetData(IDirect3DDevice9 *This, IDirect3DSurface9 *rt, IDirect3DSurface9 *dst)
{ (void)This; surf_blit((surf_t *)rt, NULL, (surf_t *)dst, NULL); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_StretchRect(IDirect3DDevice9 *This, IDirect3DSurface9 *src, const RECT *sr, IDirect3DSurface9 *dst, const RECT *dr, D3DTEXTUREFILTERTYPE f)
{ (void)This; (void)f; surf_blit((surf_t *)src, sr, (surf_t *)dst, dr); return S_OK; }
static void surf_fill(surf_t *s, const RECT *r, D3DCOLOR c)
{
    if (!s || !s->bpp) return;
    RECT a; rect_or_full(r, s, &a);
    if (a.left < 0) a.left = 0;
    if (a.top < 0) a.top = 0;
    if (a.right > (LONG)s->d.Width) a.right = (LONG)s->d.Width;
    if (a.bottom > (LONG)s->d.Height) a.bottom = (LONG)s->d.Height;
    uint32_t v = c;
    if (s->bpp == 2) v = s->d.Format == D3DFMT_R5G6B5 ? ((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 0x001f)
                                                    : ((c >> 16) & 0x8000) | ((c >> 9) & 0x7c00) | ((c >> 6) & 0x03e0) | ((c >> 3) & 0x001f);
    for (LONG y = a.top; y < a.bottom; y++) {
        uint8_t *row = s->bits + (size_t)y * s->pitch;
        for (LONG x = a.left; x < a.right; x++)
            if (s->bpp == 4) ((uint32_t *)row)[x] = v; else if (s->bpp == 2) ((uint16_t *)row)[x] = (uint16_t)v; else if (s->bpp == 1) row[x] = (uint8_t)v;
    }
}
static HRESULT WINAPI IDirect3DDevice9_x_ColorFill(IDirect3DDevice9 *This, IDirect3DSurface9 *s, const RECT *r, D3DCOLOR c) { (void)This; surf_fill((surf_t *)s, r, c); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetRenderTarget(IDirect3DDevice9 *This, DWORD i, IDirect3DSurface9 *rt)
{ if (i >= 4) return D3DERR_INVALIDCALL; ref_set_dev(&D(This)->o, (obj_t **)&D(This)->rt[i], rt); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetRenderTarget(IDirect3DDevice9 *This, DWORD i, IDirect3DSurface9 **out)
{ if (i >= 4 || !D(This)->rt[i]) { *out = NULL; return D3DERR_NOTFOUND; } obj_addref(&D(This)->rt[i]->o); *out = (IDirect3DSurface9 *)D(This)->rt[i]; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetDepthStencilSurface(IDirect3DDevice9 *This, IDirect3DSurface9 *s) { ref_set_dev(&D(This)->o, (obj_t **)&D(This)->ds, s); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetDepthStencilSurface(IDirect3DDevice9 *This, IDirect3DSurface9 **out)
{ if (!D(This)->ds) { *out = NULL; return D3DERR_NOTFOUND; } obj_addref(&D(This)->ds->o); *out = (IDirect3DSurface9 *)D(This)->ds; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_BeginScene(IDirect3DDevice9 *This) { D(This)->scenes++; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_EndScene(IDirect3DDevice9 *This) { (void)This; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_Clear(IDirect3DDevice9 *This, DWORD n, const D3DRECT *r, DWORD fl, D3DCOLOR c, float z, DWORD st)
{
    (void)z; (void)st;
    if (!(fl & D3DCLEAR_TARGET)) return S_OK;
    if (!n || !r) surf_fill(D(This)->rt[0], NULL, c);
    else for (DWORD i = 0; i < n; i++) { RECT rc = { r[i].x1, r[i].y1, r[i].x2, r[i].y2 }; surf_fill(D(This)->rt[0], &rc, c); }
    return S_OK;
}
static HRESULT WINAPI IDirect3DDevice9_x_SetTransform(IDirect3DDevice9 *This, D3DTRANSFORMSTATETYPE s, const D3DMATRIX *m)
{ if ((uint32_t)s < 260) D(This)->xf[s] = *m; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetTransform(IDirect3DDevice9 *This, D3DTRANSFORMSTATETYPE s, D3DMATRIX *m)
{ if ((uint32_t)s >= 260) return D3DERR_INVALIDCALL; *m = D(This)->xf[s]; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetViewport(IDirect3DDevice9 *This, const D3DVIEWPORT9 *v) { D(This)->vp = *v; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetViewport(IDirect3DDevice9 *This, D3DVIEWPORT9 *v) { *v = D(This)->vp; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetMaterial(IDirect3DDevice9 *This, const D3DMATERIAL9 *m) { D(This)->mat = *m; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetMaterial(IDirect3DDevice9 *This, D3DMATERIAL9 *m) { *m = D(This)->mat; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetRenderState(IDirect3DDevice9 *This, D3DRENDERSTATETYPE s, DWORD v) { if ((uint32_t)s < 256) D(This)->rs[s] = v; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetRenderState(IDirect3DDevice9 *This, D3DRENDERSTATETYPE s, DWORD *v) { *v = (uint32_t)s < 256 ? D(This)->rs[s] : 0; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_CreateStateBlock(IDirect3DDevice9 *This, D3DSTATEBLOCKTYPE t, IDirect3DStateBlock9 **out)
{ (void)This; (void)t; *out = obj_new(sizeof(blob_t), vt_IDirect3DStateBlock9, K_SB, NULL); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_BeginStateBlock(IDirect3DDevice9 *This) { D(This)->in_sb = 1; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_EndStateBlock(IDirect3DDevice9 *This, IDirect3DStateBlock9 **out)
{ D(This)->in_sb = 0; *out = obj_new(sizeof(blob_t), vt_IDirect3DStateBlock9, K_SB, NULL); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetTexture(IDirect3DDevice9 *This, DWORD st, IDirect3DBaseTexture9 **out)
{ if (st >= 16) { *out = NULL; return D3DERR_INVALIDCALL; } obj_t *t = D(This)->tex[st]; if (t) obj_addref(t); *out = (IDirect3DBaseTexture9 *)t; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetTexture(IDirect3DDevice9 *This, DWORD st, IDirect3DBaseTexture9 *t)
{ if (st < 16) ref_set_dev(&D(This)->o, &D(This)->tex[st], t); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetTextureStageState(IDirect3DDevice9 *This, DWORD st, D3DTEXTURESTAGESTATETYPE t, DWORD *v)
{ *v = st < 8 && (uint32_t)t < 33 ? D(This)->tss[st][t] : 0; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetTextureStageState(IDirect3DDevice9 *This, DWORD st, D3DTEXTURESTAGESTATETYPE t, DWORD v)
{ if (st < 8 && (uint32_t)t < 33) D(This)->tss[st][t] = v; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetSamplerState(IDirect3DDevice9 *This, DWORD s, D3DSAMPLERSTATETYPE t, DWORD *v)
{ *v = s < 16 && (uint32_t)t < 14 ? D(This)->ss[s][t] : 0; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetSamplerState(IDirect3DDevice9 *This, DWORD s, D3DSAMPLERSTATETYPE t, DWORD v)
{ if (s < 16 && (uint32_t)t < 14) D(This)->ss[s][t] = v; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_ValidateDevice(IDirect3DDevice9 *This, DWORD *n) { (void)This; *n = 1; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetScissorRect(IDirect3DDevice9 *This, const RECT *r) { D(This)->scissor = *r; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetScissorRect(IDirect3DDevice9 *This, RECT *r) { *r = D(This)->scissor; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_DrawPrimitiveUP(IDirect3DDevice9 *This, D3DPRIMITIVETYPE t, UINT n, const void *data, UINT stride)
{ (void)t; (void)n; (void)data; (void)stride; D(This)->draws++; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_DrawPrimitive(IDirect3DDevice9 *This, D3DPRIMITIVETYPE t, UINT s, UINT n) { (void)t; (void)s; (void)n; D(This)->draws++; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_DrawIndexedPrimitive(IDirect3DDevice9 *This, D3DPRIMITIVETYPE t, INT b, UINT mi, UINT nv, UINT si, UINT pc)
{ (void)t; (void)b; (void)mi; (void)nv; (void)si; (void)pc; D(This)->draws++; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_CreateVertexDeclaration(IDirect3DDevice9 *This, const D3DVERTEXELEMENT9 *e, IDirect3DVertexDeclaration9 **out)
{ (void)This; (void)e; *out = obj_new(sizeof(blob_t), vt_IDirect3DVertexDeclaration9, K_DECL, NULL); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetVertexDeclaration(IDirect3DDevice9 *This, IDirect3DVertexDeclaration9 *d) { ref_set_dev(&D(This)->o, &D(This)->decl, d); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetVertexDeclaration(IDirect3DDevice9 *This, IDirect3DVertexDeclaration9 **out)
{ obj_t *o = D(This)->decl; if (o) obj_addref(o); *out = (IDirect3DVertexDeclaration9 *)o; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetFVF(IDirect3DDevice9 *This, DWORD f) { D(This)->fvf = f; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetFVF(IDirect3DDevice9 *This, DWORD *f) { *f = D(This)->fvf; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_CreateVertexShader(IDirect3DDevice9 *This, const DWORD *bc, IDirect3DVertexShader9 **out)
{ (void)This; (void)bc; *out = obj_new(sizeof(blob_t), vt_IDirect3DVertexShader9, K_VS, NULL); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetVertexShader(IDirect3DDevice9 *This, IDirect3DVertexShader9 *s) { ref_set_dev(&D(This)->o, &D(This)->vs, s); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetVertexShader(IDirect3DDevice9 *This, IDirect3DVertexShader9 **out)
{ obj_t *o = D(This)->vs; if (o) obj_addref(o); *out = (IDirect3DVertexShader9 *)o; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetStreamSource(IDirect3DDevice9 *This, UINT n, IDirect3DVertexBuffer9 *b, UINT off, UINT stride)
{ if (n >= 4) return D3DERR_INVALIDCALL; ref_set_dev(&D(This)->o, &D(This)->vb[n], b); D(This)->vboff[n] = off; D(This)->vbstride[n] = stride; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetStreamSource(IDirect3DDevice9 *This, UINT n, IDirect3DVertexBuffer9 **b, UINT *off, UINT *stride)
{ if (n >= 4) return D3DERR_INVALIDCALL; obj_t *o = D(This)->vb[n]; if (o) obj_addref(o); *b = (IDirect3DVertexBuffer9 *)o; *off = D(This)->vboff[n]; *stride = D(This)->vbstride[n]; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetIndices(IDirect3DDevice9 *This, IDirect3DIndexBuffer9 *b) { ref_set_dev(&D(This)->o, &D(This)->ib, b); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetIndices(IDirect3DDevice9 *This, IDirect3DIndexBuffer9 **out)
{ obj_t *o = D(This)->ib; if (o) obj_addref(o); *out = (IDirect3DIndexBuffer9 *)o; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_CreatePixelShader(IDirect3DDevice9 *This, const DWORD *bc, IDirect3DPixelShader9 **out)
{ (void)This; (void)bc; *out = obj_new(sizeof(blob_t), vt_IDirect3DPixelShader9, K_PS, NULL); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_SetPixelShader(IDirect3DDevice9 *This, IDirect3DPixelShader9 *s) { ref_set_dev(&D(This)->o, &D(This)->ps, s); return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_GetPixelShader(IDirect3DDevice9 *This, IDirect3DPixelShader9 **out)
{ obj_t *o = D(This)->ps; if (o) obj_addref(o); *out = (IDirect3DPixelShader9 *)o; return S_OK; }
static HRESULT WINAPI IDirect3DDevice9_x_CreateQuery(IDirect3DDevice9 *This, D3DQUERYTYPE t, IDirect3DQuery9 **out)
{ (void)This; (void)t; if (!out) return S_OK; *out = obj_new(sizeof(blob_t), vt_IDirect3DQuery9, K_QUERY, NULL); return S_OK; }

/* ---- IDirect3DSwapChain9 ---- */
#define SC(This) ((swap_t *)(This))
static HRESULT WINAPI IDirect3DSwapChain9_x_QueryInterface(IDirect3DSwapChain9 *This, REFIID riid, void **ppv) { QI_BODY(This); }
static ULONG WINAPI IDirect3DSwapChain9_x_AddRef(IDirect3DSwapChain9 *This) { return obj_addref((obj_t *)This); }
static ULONG WINAPI IDirect3DSwapChain9_x_Release(IDirect3DSwapChain9 *This) { return obj_release((obj_t *)This); }
static HRESULT WINAPI IDirect3DSwapChain9_x_Present(IDirect3DSwapChain9 *This, const RECT *s, const RECT *d, HWND w, const RGNDATA *r, DWORD f)
{ (void)s; (void)d; (void)w; (void)r; (void)f; SC(This)->dev->presents++; return S_OK; }
static HRESULT WINAPI IDirect3DSwapChain9_x_GetBackBuffer(IDirect3DSwapChain9 *This, UINT i, D3DBACKBUFFER_TYPE t, IDirect3DSurface9 **p)
{ (void)i; (void)t; obj_addref(&SC(This)->bb->o); *p = (IDirect3DSurface9 *)SC(This)->bb; return S_OK; }
static HRESULT WINAPI IDirect3DSwapChain9_x_GetRasterStatus(IDirect3DSwapChain9 *This, D3DRASTER_STATUS *r) { (void)This; memset(r, 0, sizeof *r); r->InVBlank = TRUE; return S_OK; }
static HRESULT WINAPI IDirect3DSwapChain9_x_GetDisplayMode(IDirect3DSwapChain9 *This, D3DDISPLAYMODE *m) { (void)This; *m = REF_MODE; return S_OK; }
static HRESULT WINAPI IDirect3DSwapChain9_x_GetDevice(IDirect3DSwapChain9 *This, IDirect3DDevice9 **d) { obj_addref(&SC(This)->dev->o); *d = (IDirect3DDevice9 *)SC(This)->dev; return S_OK; }
static HRESULT WINAPI IDirect3DSwapChain9_x_GetPresentParameters(IDirect3DSwapChain9 *This, D3DPRESENT_PARAMETERS *pp) { *pp = SC(This)->dev->pp; return S_OK; }

/* ---- IDirect3DSurface9 ---- */
#define SF(This) ((surf_t *)(This))
static dev_t *the_dev(void) { return (dev_t *)(uintptr_t)DH->dev; }
static HRESULT WINAPI IDirect3DSurface9_x_QueryInterface(IDirect3DSurface9 *This, REFIID riid, void **ppv) { QI_BODY(This); }
static ULONG WINAPI IDirect3DSurface9_x_AddRef(IDirect3DSurface9 *This) { return obj_addref((obj_t *)This); }
static ULONG WINAPI IDirect3DSurface9_x_Release(IDirect3DSurface9 *This) { return obj_release((obj_t *)This); }
static HRESULT WINAPI IDirect3DSurface9_x_GetDevice(IDirect3DSurface9 *This, IDirect3DDevice9 **d) { (void)This; obj_addref(&the_dev()->o); *d = (IDirect3DDevice9 *)the_dev(); return S_OK; }
static D3DRESOURCETYPE WINAPI IDirect3DSurface9_x_GetType(IDirect3DSurface9 *This) { (void)This; return D3DRTYPE_SURFACE; }
static HRESULT WINAPI IDirect3DSurface9_x_GetContainer(IDirect3DSurface9 *This, REFIID riid, void **c)
{ (void)riid; obj_t *o = SF(This)->o.owner ? SF(This)->o.owner : &the_dev()->o; obj_addref(o); *c = o; return S_OK; }
static HRESULT WINAPI IDirect3DSurface9_x_GetDesc(IDirect3DSurface9 *This, D3DSURFACE_DESC *d) { *d = SF(This)->d; return S_OK; }
static HRESULT WINAPI IDirect3DSurface9_x_LockRect(IDirect3DSurface9 *This, D3DLOCKED_RECT *lr, const RECT *r, DWORD f)
{
    (void)f;
    surf_t *s = SF(This);
    size_t off = 0;
    if (r) off = s->bpp ? (size_t)r->top * s->pitch + (size_t)r->left * s->bpp : (size_t)(r->top / 4) * s->pitch + (size_t)(r->left / 4) * (s->pitch / ((s->d.Width + 3) / 4));
    lr->Pitch = (INT)s->pitch; lr->pBits = s->bits + off; s->locked++;
    return S_OK;
}
static HRESULT WINAPI IDirect3DSurface9_x_UnlockRect(IDirect3DSurface9 *This) { if (SF(This)->locked) SF(This)->locked--; return S_OK; }
static HRESULT WINAPI IDirect3DSurface9_x_GetDC(IDirect3DSurface9 *This, HDC *dc) { (void)This; *dc = NULL; rh_log("dev9: Surface GetDC refused (headless)\n"); return D3DERR_INVALIDCALL; }

/* ---- IDirect3DTexture9 ---- */
#define TX(This) ((tex_t *)(This))
static HRESULT WINAPI IDirect3DTexture9_x_QueryInterface(IDirect3DTexture9 *This, REFIID riid, void **ppv) { QI_BODY(This); }
static ULONG WINAPI IDirect3DTexture9_x_AddRef(IDirect3DTexture9 *This) { return obj_addref((obj_t *)This); }
static ULONG WINAPI IDirect3DTexture9_x_Release(IDirect3DTexture9 *This) { return obj_release((obj_t *)This); }
static HRESULT WINAPI IDirect3DTexture9_x_GetDevice(IDirect3DTexture9 *This, IDirect3DDevice9 **d) { (void)This; obj_addref(&the_dev()->o); *d = (IDirect3DDevice9 *)the_dev(); return S_OK; }
static D3DRESOURCETYPE WINAPI IDirect3DTexture9_x_GetType(IDirect3DTexture9 *This) { (void)This; return D3DRTYPE_TEXTURE; }
static DWORD WINAPI IDirect3DTexture9_x_GetLevelCount(IDirect3DTexture9 *This) { return TX(This)->levels; }
static HRESULT WINAPI IDirect3DTexture9_x_GetLevelDesc(IDirect3DTexture9 *This, UINT l, D3DSURFACE_DESC *d)
{ if (l >= TX(This)->levels) return D3DERR_INVALIDCALL; *d = TX(This)->lv[l]->d; return S_OK; }
static HRESULT WINAPI IDirect3DTexture9_x_GetSurfaceLevel(IDirect3DTexture9 *This, UINT l, IDirect3DSurface9 **s)
{ if (l >= TX(This)->levels) return D3DERR_INVALIDCALL; obj_addref(&TX(This)->lv[l]->o); *s = (IDirect3DSurface9 *)TX(This)->lv[l]; return S_OK; }
static HRESULT WINAPI IDirect3DTexture9_x_LockRect(IDirect3DTexture9 *This, UINT l, D3DLOCKED_RECT *lr, const RECT *r, DWORD f)
{ if (l >= TX(This)->levels) return D3DERR_INVALIDCALL; return IDirect3DSurface9_x_LockRect((IDirect3DSurface9 *)TX(This)->lv[l], lr, r, f); }
static HRESULT WINAPI IDirect3DTexture9_x_UnlockRect(IDirect3DTexture9 *This, UINT l)
{ if (l >= TX(This)->levels) return D3DERR_INVALIDCALL; return IDirect3DSurface9_x_UnlockRect((IDirect3DSurface9 *)TX(This)->lv[l]); }

/* ---- vertex / index buffers ---- */
#define BF(This) ((buf_t *)(This))
static HRESULT WINAPI IDirect3DVertexBuffer9_x_QueryInterface(IDirect3DVertexBuffer9 *This, REFIID riid, void **ppv) { QI_BODY(This); }
static ULONG WINAPI IDirect3DVertexBuffer9_x_AddRef(IDirect3DVertexBuffer9 *This) { return obj_addref((obj_t *)This); }
static ULONG WINAPI IDirect3DVertexBuffer9_x_Release(IDirect3DVertexBuffer9 *This) { return obj_release((obj_t *)This); }
static HRESULT WINAPI IDirect3DVertexBuffer9_x_Lock(IDirect3DVertexBuffer9 *This, UINT off, UINT n, void **p, DWORD f)
{ (void)n; (void)f; *p = BF(This)->bits + (off < BF(This)->len ? off : 0); return S_OK; }
static HRESULT WINAPI IDirect3DVertexBuffer9_x_GetDesc(IDirect3DVertexBuffer9 *This, D3DVERTEXBUFFER_DESC *d)
{ d->Format = D3DFMT_VERTEXDATA; d->Type = D3DRTYPE_VERTEXBUFFER; d->Usage = BF(This)->usage; d->Pool = BF(This)->pool; d->Size = BF(This)->len; d->FVF = BF(This)->fvf; return S_OK; }
static HRESULT WINAPI IDirect3DIndexBuffer9_x_QueryInterface(IDirect3DIndexBuffer9 *This, REFIID riid, void **ppv) { QI_BODY(This); }
static ULONG WINAPI IDirect3DIndexBuffer9_x_AddRef(IDirect3DIndexBuffer9 *This) { return obj_addref((obj_t *)This); }
static ULONG WINAPI IDirect3DIndexBuffer9_x_Release(IDirect3DIndexBuffer9 *This) { return obj_release((obj_t *)This); }
static HRESULT WINAPI IDirect3DIndexBuffer9_x_Lock(IDirect3DIndexBuffer9 *This, UINT off, UINT n, void **p, DWORD f)
{ (void)n; (void)f; *p = BF(This)->bits + (off < BF(This)->len ? off : 0); return S_OK; }
static HRESULT WINAPI IDirect3DIndexBuffer9_x_GetDesc(IDirect3DIndexBuffer9 *This, D3DINDEXBUFFER_DESC *d)
{ d->Format = BF(This)->fmt; d->Type = D3DRTYPE_INDEXBUFFER; d->Usage = BF(This)->usage; d->Pool = BF(This)->pool; d->Size = BF(This)->len; return S_OK; }

/* ---- the IUnknown-only objects ---- */
#define SIMPLE_UNK(I) \
static HRESULT WINAPI I##_x_QueryInterface(I *This, REFIID riid, void **ppv) { QI_BODY(This); } \
static ULONG WINAPI I##_x_AddRef(I *This) { return obj_addref((obj_t *)This); } \
static ULONG WINAPI I##_x_Release(I *This) { return obj_release((obj_t *)This); }
SIMPLE_UNK(IDirect3DVertexDeclaration9)
SIMPLE_UNK(IDirect3DVertexShader9)
SIMPLE_UNK(IDirect3DPixelShader9)
SIMPLE_UNK(IDirect3DStateBlock9)
SIMPLE_UNK(IDirect3DQuery9)
static HRESULT WINAPI IDirect3DQuery9_x_GetData(IDirect3DQuery9 *This, void *d, DWORD n, DWORD f) { (void)This; (void)f; if (d && n) memset(d, 0, n); return S_OK; }

/* the wrapper's Direct3DCreate9 (rh_display.c, --headless) */
void *rh_dev9_create(UINT v)
{
    dev_init();
    if (!DH->d3d) DH->d3d = (uint32_t)(uintptr_t)obj_new(sizeof(obj_t), vt_IDirect3D9, K_D3D, NULL);
    else obj_addref((obj_t *)(uintptr_t)DH->d3d);
    rh_log("dev9: Direct3DCreate9(%u) -> %08x (headless)\n", v, DH->d3d);
    return (void *)(uintptr_t)DH->d3d;
}

/* the generated stubs, vtables and signature asserts (gen_dev9.py) */
static void dev_note(int i);
#include "rh_dev9_gen.h"
static void dev_note(int i) { g_note_calls[i]++; }

void rh_dev9_report(void)
{
    if (!O.headless) return;
    dev_t *d = the_dev();
    rh_log("dev9: live=%u bytes=%u allocs=%u frees=%u top=+%uK vreg=+%uK presents=%u draws=%u\n", DH->live, DH->bytes, DH->nalloc, DH->nfree,
           (DH->top - RH_DEV_LO) >> 10, (DH->vtop - DEV_VREG_LO) >> 10, d ? d->presents : 0, d ? d->draws : 0);
    for (int i = 0; i < DEV_NOTE_COUNT; i++) if (g_note_calls[i]) rh_log("dev9: defaulted %s x%u\n", g_note_names[i], g_note_calls[i]);
}
