/* OpenMare native Trace Studio — resident SGL replay core (see replay_core.h).
 *
 * Brings up a real SGL screen exactly as the port does (sgl.c + winhook.c, the
 * proven windowed override), recreates every captured source bitmap as an SGL
 * memory texture, then re-issues a frame's recorded sgl_* call section into the
 * live secondary surface and reads it back. SGL is a CPU software rasterizer ⇒
 * deterministic ⇒ the readback is bit-exact vs the captured reference.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "sgl.h"        /* -I../../../src : function-pointer table + typedefs */
#include "winhook.h"
#include "sgltrace_format.h"   /* -I../format */
#include "replay_core.h"

#define MAXRES 65536
#define MAXFONT 256
#define RVA_SECONDARY 0x80b38

struct OmReplay {
    uint8_t *data; size_t len;
    HWND hwnd; HINSTANCE hinst;
    void *rt;                 /* the single render-target clipper (shared by all SetActiveClipper) */
    uint32_t devW, devH;      /* DEV_PARAMS render res (the readback region) */
    uint32_t W, H;            /* actual readback dims (render region clamped to secondary) */
    void *tex[MAXRES];        /* tex resid -> SGL memory-texture ptr */
    void *font[MAXFONT];      /* font resid -> SGL font ptr (unused; text via RawBlit) */
    struct { const uint8_t *px; uint32_t w, h; } raw[MAXRES];  /* resid -> pixel-delta region (zero-copy into data) */
    struct { uint32_t start, end, draws, calls; } *frames;
    int nframes;
    uint8_t *buf;             /* last readback (malloc'd) */
};

typedef struct { const uint8_t *p, *end; } Cur;
static uint32_t cu(Cur *c){ uint32_t v; if (c->p+4>c->end) return 0xffffffffu; memcpy(&v,c->p,4); c->p+=4; return v; }
static int32_t  ci(Cur *c){ return (int32_t)cu(c); }
static float    cf(Cur *c){ uint32_t b=cu(c); float f; memcpy(&f,&b,4); return f; }

/* dispatch shorthands for the untyped sgl_fn table */
#define SGL(T, name) ((T)name)
#define VV(name)      ((void(*)(void))name)

static int op_is_draw(uint32_t op){
    return op==SGLT_FillSolidRect||op==SGLT_DrawBitmapRect||op==SGLT_StretchBitmapRect
        || op==SGLT_DrawBitmapAlphaMask||op==SGLT_Blt_RC||op==SGLT_Blt||op==SGLT_DrawText
        || op==SGLT_DrawLine||op==SGLT_OffscreenToFront;
}

/* Walk ONE record; create the resource iff do_res; issue the call iff do_calls.
 * Returns the op (Present/EOF terminate a walk). */
static uint32_t step(Cur *c, OmReplay *R, int do_res, int do_calls)
{
    uint32_t op = cu(c);
    if (op==0xffffffffu || op==SGLT_EOF) return SGLT_EOF;
    switch (op) {
    case SGLT_RES_TEX: {
        uint32_t id=cu(c), w=cu(c), h=cu(c), bpp=cu(c), blend=cu(c), flags=cu(c), colorkey=cu(c);
        uint32_t pallen=cu(c); const uint8_t *pal=c->p; c->p+=pallen;
        uint32_t datalen=cu(c); const uint8_t *data=c->p; c->p+=datalen;
        if (do_res && id<MAXRES) {
            /* recreate the native format: flags&0x20 selects 8-bit in Resize, so
             * force bit 5 to match bpp; the rest of flags_34 (colorkey-enable etc.)
             * carries through so the blit's keyed/blended kernel matches the original. */
            uint32_t fmt = (bpp==1) ? (flags | 0x20u) : (flags & ~0x20u);
            void *tex = SGL(sgl_CreateMemoryTexture_fn,sgl_CreateMemoryTexture)((int)w,(int)h, fmt);
            if (tex) {
                uint32_t out[8]={0};
                if (SGL(sgl_LockTexture_fn,sgl_LockTexture)(tex,out,3)) {
                    uint8_t *db=(uint8_t*)(uintptr_t)out[0]; uint32_t pitch=out[4], rb=w*bpp;
                    for (uint32_t r=0;r<h;r++) memcpy(db+(size_t)r*pitch, data+(size_t)r*rb, rb);
                    SGL(sgl_UnlockTexture_fn,sgl_UnlockTexture)(tex);
                }
                if (bpp==1 && pallen>=1024 && sgl_ChangePalette)   /* restore the 8-bit palette via vtable[11] */
                    ((int(*)(void*,const void*))sgl_ChangePalette)(tex, pal);
                *((uint8_t*)tex + 0x37) = (uint8_t)blend;   /* blend-mode byte */
                *(uint32_t*)((uint8_t*)tex + 0x08) = colorkey;   /* per-texture colorkey (+0x8) */
                R->tex[id]=tex;
            }
        }
        break; }
    case SGLT_RES_CLIPPER: { cu(c); break; }   /* id only; replay shares R->rt */
    case SGLT_RES_FONT: {                       /* fonts are captured for studio info; replay renders text via RawBlit */
        cu(c); for(int i=0;i<6;i++) cu(c); uint32_t cl=cu(c); c->p+=cl; break; }
    case SGLT_RES_RAW: {
        uint32_t id=cu(c), w=cu(c), h=cu(c), dl=cu(c); const uint8_t *px=c->p; c->p+=dl;
        if (do_res && id<MAXRES) { R->raw[id].px=px; R->raw[id].w=w; R->raw[id].h=h; }
        break; }
    case SGLT_SetRenderSource: { uint32_t tag=cu(c); int32_t v=ci(c);
        if (do_calls){ int h=(tag==0)?(int)(intptr_t)((v>=0&&v<MAXRES)?R->tex[v]:NULL):v;
            SGL(sgl_SetRenderSource_fn,sgl_SetRenderSource)(h);} break; }
    case SGLT_SetRenderDest: { uint32_t tag=cu(c); int32_t v=ci(c);
        if (do_calls){ int h=(tag==0)?(int)(intptr_t)((v>=0&&v<MAXRES)?R->tex[v]:NULL):v;
            SGL(sgl_SetRenderDest_fn,sgl_SetRenderDest)(h);} break; }
    case SGLT_SetConstantColor: { uint32_t v=cu(c); if(do_calls)SGL(sgl_SetConstantColor_fn,sgl_SetConstantColor)(v); break; }
    case SGLT_SetBlendMode: { uint32_t v=cu(c); if(do_calls)SGL(sgl_SetBlendMode_fn,sgl_SetBlendMode)(v); break; }
    case SGLT_Set2dClippingMode: { int32_t v=ci(c); if(do_calls)SGL(sgl_Set2dClippingMode_fn,sgl_Set2dClippingMode)(v); break; }
    case SGLT_SetActiveClipper: { ci(c); if(do_calls)SGL(sgl_SetActiveClipper_fn,sgl_SetActiveClipper)(R->rt); break; }
    case SGLT_SetColorKey: { uint32_t v=cu(c); if(do_calls)((void(*)(uint32_t))sgl_SetColorKey)(v); break; }
    case SGLT_SetTextMode: { int32_t v=ci(c); if(do_calls)SGL(sgl_SetTextMode_fn,sgl_SetTextMode)(v); break; }
    case SGLT_SetFont: { ci(c); break; }   /* no-op: text replays via RawBlit, not the font path */
    case SGLT_SetZoomFactor: { float a=cf(c),b=cf(c),d=cf(c); if(do_calls)((void(*)(float,float,float))sgl_SetZoomFactor)(a,b,d); break; }
    case SGLT_SetScreenDimensions: { int32_t x=ci(c),y=ci(c),w=ci(c),h=ci(c); float zn=cf(c),zf=cf(c);
        if(do_calls)SGL(sgl_SetScreenDimensions_fn,sgl_SetScreenDimensions)(x,y,w,h,zn,zf); break; }
    case SGLT_ResetClipper: if(do_calls)SGL(sgl_ResetClipper_fn,sgl_ResetClipper)(); break;
    case SGLT_AddClipRect4i: { int32_t l=ci(c),t=ci(c),r=ci(c),b=ci(c); if(do_calls)SGL(sgl_AddClipRect_4i_fn,sgl_AddClipRect_4i)(l,t,r,b); break; }
    case SGLT_SetClipRect4i: { int32_t l=ci(c),t=ci(c),r=ci(c),b=ci(c); if(do_calls)((void(*)(int,int,int,int))sgl_SetClipRect_4i)(l,t,r,b); break; }
    case SGLT_SubClipRect4i: { int32_t l=ci(c),t=ci(c),r=ci(c),b=ci(c); if(do_calls)((void(*)(int,int,int,int))sgl_SubClipRect_4i)(l,t,r,b); break; }
    case SGLT_FillSolidRect: { int32_t x=ci(c),y=ci(c),w=ci(c),h=ci(c); if(do_calls)SGL(sgl_FillSolidRect_fn,sgl_FillSolidRect)(x,y,w,h); break; }
    case SGLT_ClearBuffer: { int32_t m=ci(c),col=ci(c); float d=cf(c); if(do_calls)SGL(sgl_ClearBuffer_fn,sgl_ClearBuffer)(m,col,d); break; }
    case SGLT_DrawBitmapRect: { int32_t sx=ci(c),sy=ci(c),dx=ci(c),dy=ci(c),w=ci(c),h=ci(c);
        if(do_calls)SGL(sgl_DrawBitmapRect_fn,sgl_DrawBitmapRect)(sx,sy,dx,dy,w,h); break; }
    case SGLT_StretchBitmapRect: { int32_t sx=ci(c),sy=ci(c),dx=ci(c),dy=ci(c),sw=ci(c),sh=ci(c),dw=ci(c),dh=ci(c);
        if(do_calls)SGL(sgl_StretchBitmapRect_fn,sgl_StretchBitmapRect)(sx,sy,dx,dy,sw,sh,dw,dh); break; }
    case SGLT_DrawBitmapAlphaMask: { int32_t sx=ci(c),sy=ci(c),dx=ci(c),dy=ci(c),w=ci(c),h=ci(c);
        if(do_calls)((void(*)(int,int,int,int,int,int))sgl_DrawBitmapRectWithAlphaMask)(sx,sy,dx,dy,w,h); break; }
    case SGLT_Blt_RC: { int32_t a=ci(c); if(do_calls)SGL(sgl_Blt_RC_fn,sgl_Blt_RC)(a); break; }
    case SGLT_Blt: { int32_t a=ci(c); if(do_calls)((void(*)(int))sgl_Blt)(a); break; }
    case SGLT_Begin3D: if(do_calls)SGL(sgl_Begin3D_fn,sgl_Begin3D)(); break;
    case SGLT_Finish3D: if(do_calls)SGL(sgl_Finish3D_fn,sgl_Finish3D)(); break;
    case SGLT_OffscreenToFront: { int32_t a=ci(c); if(do_calls)((void(*)(int))sgl_OffscreenToFront)(a); break; }
    case SGLT_DrawText: { ci(c); ci(c); uint32_t ln=cu(c); c->p+=ln; break; }   /* semantic only; pixels via RawBlit */
    case SGLT_RawBlit: { uint32_t resid=cu(c); int32_t dx=ci(c), dy=ci(c);
        if (do_calls && resid<MAXRES && R->raw[resid].px) {
            uint8_t *base=(uint8_t*)sgl_module_base();
            void *sec = base ? *(void**)(base+RVA_SECONDARY) : NULL;
            uint32_t out[8]={0};
            if (sec && SGL(sgl_LockTexture_fn,sgl_LockTexture)(sec,out,3)) {
                uint8_t *db=(uint8_t*)(uintptr_t)out[0]; uint32_t pitch=out[4];
                uint32_t rw=R->raw[resid].w, rh=R->raw[resid].h; const uint8_t *src=R->raw[resid].px;
                for (uint32_t yy=0; yy<rh; yy++)
                    memcpy(db+(size_t)(dy+yy)*pitch+(size_t)dx*4, src+(size_t)yy*rw*4, (size_t)rw*4);
                SGL(sgl_UnlockTexture_fn,sgl_UnlockTexture)(sec);
            }
        } break; }
    case SGLT_DrawLine: { ci(c);ci(c);ci(c);ci(c); break; }
    case SGLT_UNSUPPORTED: { cu(c); return 0xfffffffeu; }
    case SGLT_Present: cu(c); return SGLT_Present;
    default: return 0xfffffffeu;
    }
    return op;
}

static const uint8_t *read_secondary(OmReplay *R)
{
    uint8_t *base = (uint8_t*)sgl_module_base();
    if (!base) return NULL;
    void *sec = *(void**)(base + RVA_SECONDARY);
    if (!sec) return NULL;
    uint8_t *buf = *(uint8_t**)((uint8_t*)sec + 0x18);
    uint32_t w = *(uint16_t*)((uint8_t*)sec + 0x20);
    uint32_t h = *(uint16_t*)((uint8_t*)sec + 0x22);
    uint32_t pitch = *(uint32_t*)((uint8_t*)sec + 0x28);
    uint8_t  bpp = *((uint8_t*)sec + 0x24);
    if (!buf || !w || !h || bpp != 4) return NULL;
    uint32_t rw = R->devW && R->devW < w ? R->devW : w;   /* render region, clamped */
    uint32_t rh = R->devH && R->devH < h ? R->devH : h;
    free(R->buf); R->buf = malloc((size_t)rw*rh*4);
    if (!R->buf) return NULL;
    for (uint32_t r=0;r<rh;r++) memcpy(R->buf+(size_t)r*rw*4, buf+(size_t)r*pitch, (size_t)rw*4);
    R->W=rw; R->H=rh;
    return R->buf;
}

OmReplay *omreplay_open(const char *cap_path, const char *dll_path, char *err, int errlen)
{
    #define FAIL(m) do{ if(err)snprintf(err,errlen,"%s",m); omreplay_close(R); return NULL; }while(0)
    OmReplay *R = calloc(1,sizeof *R);
    if (!R) return NULL;
    FILE *f = fopen(cap_path,"rb");
    if (!f) FAIL("open container");
    fseek(f,0,SEEK_END); R->len=ftell(f); fseek(f,0,SEEK_SET);
    R->data = malloc(R->len);
    if (!R->data || fread(R->data,1,R->len,f)!=R->len){ fclose(f); FAIL("read container"); }
    fclose(f);

    Cur c = { R->data, R->data+R->len };
    if (cu(&c)!=SGLT_MAGIC) FAIL("bad magic");
    cu(&c);                                  /* version */
    if (cu(&c)!=SGLT_DEV_PARAMS) FAIL("expected DEV_PARAMS");
    uint32_t W=cu(&c), H=cu(&c), bpp=cu(&c), refresh=cu(&c), fullscreen=cu(&c), flags=cu(&c);
    (void)fullscreen; (void)flags;
    R->devW=W; R->devH=H;     /* readback region = the render res (top-left of the secondary) */

    /* hidden window */
    R->hinst = GetModuleHandleA(NULL);
    WNDCLASSA wc = {0}; wc.lpfnWndProc=DefWindowProcA; wc.hInstance=R->hinst; wc.lpszClassName="omreplaycore";
    RegisterClassA(&wc);
    R->hwnd = CreateWindowExA(0,"omreplaycore","omreplay",WS_OVERLAPPEDWINDOW,0,0,(int)W,(int)H,NULL,NULL,R->hinst,NULL);
    if (!R->hwnd) FAIL("CreateWindow");

    /* SGL bring-up (mirror the port: load+InitHardware, winhook, InitScreen) */
    if (!sgl_load(dll_path)) FAIL("sgl_load");
    if (sgl_InitHardware) SGL(sgl_InitHardware_fn,sgl_InitHardware)();
    winhook_install_ddraw_windowed((int)W,(int)H,1,NULL);   /* windowed + hidden */
    if (!sgl_GetRectClipper||!sgl_InitScreen||!sgl_SetScreenDimensions) FAIL("sgl slot NULL");
    R->rt = SGL(sgl_GetRectClipper_fn,sgl_GetRectClipper)();
    int wh[4] = { (int)W,(int)H,(int)bpp,(int)(refresh?refresh:60) };
    if (!SGL(sgl_InitScreen_fn,sgl_InitScreen)(R->hwnd, /*windowed*/0, /*flags*/0, wh)) FAIL("sgl_InitScreen");
    SGL(sgl_SetScreenDimensions_fn,sgl_SetScreenDimensions)(0,0,(int)W,(int)H,1.0f,1000.0f);

    /* pass 1: create every resource + index each kept frame's [start,end) */
    int cap=16; R->frames=malloc(cap*sizeof *R->frames); R->nframes=0;
    uint32_t sect=(uint32_t)(c.p-R->data);
    for(;;){
        uint32_t op = step(&c,R,1,0);
        if (op==SGLT_EOF) break;
        if (op==0xfffffffeu) FAIL("unsupported/unknown op in container");
        if (op==SGLT_Present){
            if (R->nframes==cap){ cap*=2; R->frames=realloc(R->frames,cap*sizeof *R->frames); }
            uint32_t end=(uint32_t)(c.p-R->data);
            R->frames[R->nframes].start=sect; R->frames[R->nframes].end=end;
            R->frames[R->nframes].draws=0; R->frames[R->nframes].calls=0;
            R->nframes++; sect=end;
        }
    }
    if (R->nframes==0) FAIL("no kept frames");
    /* warm-up render frame 0: the secondary is resized to its final (desktop)
     * size during the first frame's calls, so this stabilizes R->W/R->H (the
     * readback dims the viewer/CLI query) before any verification render. */
    omreplay_render(R, 0);
    if (!R->W || !R->H) FAIL("secondary readback dims unresolved");
    return R;
    #undef FAIL
}

int omreplay_count (const OmReplay *r){ return r?r->nframes:0; }
int omreplay_width (const OmReplay *r){ return r?(int)r->W:0; }
int omreplay_height(const OmReplay *r){ return r?(int)r->H:0; }
int omreplay_draws (const OmReplay *r,int i){ (void)i; return r?0:-1; }
int omreplay_calls (const OmReplay *r,int i){ (void)i; return r?0:-1; }

const uint8_t *omreplay_render(OmReplay *r, int idx)
{
    if (!r||idx<0||idx>=r->nframes) return NULL;
    Cur c = { r->data+r->frames[idx].start, r->data+r->frames[idx].end };
    for(;;){
        uint32_t op = step(&c,r,0,1);
        if (op==SGLT_EOF||op==SGLT_Present) break;
        if (op==0xfffffffeu) return NULL;
    }
    return read_secondary(r);
}

void omreplay_close(OmReplay *r)
{
    if (!r) return;
    /* note: SGL textures are freed by sgl_ShotDown / process exit; the replay
     * core is process-lived so we skip per-texture frees here. */
    if (r->hwnd) DestroyWindow(r->hwnd);
    free(r->frames); free(r->buf); free(r->data); free(r);
}
