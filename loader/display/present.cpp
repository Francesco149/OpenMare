/* present.cpp: the finished pictures on the screen, from a thread of its own.
 *
 * The game's thread copies its picture into one of three buffers and goes on; the thread here takes the newest one whenever the screen is ready for it.
 * So neither ever waits for the other, no picture is torn, and a game that is busy loading still has a window that can be moved and uncovered.
 * Direct3D 11 with a flip-model swap chain; where that fails, plain GDI. */
#define INITGUID
#include "display.h"
#include "mirror.h"
#include <d3d11.h>
#include <dxgi1_5.h>
#include <stdlib.h>
#include "shaders.h"

static LONG max(LONG a, LONG b) { return a > b ? a : b; }

struct frame { uint8_t *bits; size_t room; int w, h; unsigned serial; };
static frame g_frame[3];
static volatile LONG g_middle = 2;                      /* the buffer that waits; | FRESH: not shown yet */
#define FRESH 4
static int g_write = 0, g_read = 1;                     /* the game's thread / the thread here */
static HANDLE g_wake, g_thread; static volatile LONG g_quit, g_black, g_again;
static HWND g_hwnd;
static volatile LONG g_made_all, g_shown_all;
static volatile DWORD g_held;                           /* since when the screen does not take the next picture */
DWORD dp_present_held(void) { const DWORD t = g_held; return t ? GetTickCount() - t : 0; }
void dp_present_counts(LONG *made, LONG *shown) { *made = g_made_all; *shown = g_shown_all; }
static om_overlay_fn g_overlay;

/* what stats = on writes into the log */
static LARGE_INTEGER g_hz; static volatile LONG g_shown; static LONG g_made, g_us, g_us_max; static DWORD g_since;
static void stats(LONG us)
{
    typedef struct { DWORD cb, faults; SIZE_T peak, now, r[6]; } memory;
    static BOOL (WINAPI *mem)(HANDLE, memory *, DWORD);
    DWORD t = GetTickCount();
    if (!g_since) { g_since = t; *(void **)&mem = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32GetProcessMemoryInfo"); }
    g_made++; g_us += us; g_us_max = max(g_us_max, us);
    if (t - g_since < 10000) return;
    memory m = {}; m.cb = sizeof m;
    if (mem) mem(GetCurrentProcess(), &m, sizeof m);
    om_log("stats: %.1f pictures/s, %.1f shown/s, the game's thread spends %ld us on one (most %ld), %d x %d, private %lu KB, working set %lu KB", g_made * 1000.0 / (t - g_since), InterlockedExchange(&g_shown, 0) * 1000.0 / (t - g_since),
        g_us / g_made, g_us_max, dp.w, dp.h, (unsigned long)(m.r[4] / 1024), (unsigned long)(m.now / 1024));
    g_since = t; g_made = g_us = g_us_max = 0;
}

void dp_present_picture(const void *bits, int pitch, int w, int h)
{
    frame *f = &g_frame[g_write]; size_t n = (size_t)w * h * 4;
    LARGE_INTEGER a, b;
    static unsigned serial;
    g_made_all++;
    if (dp.stats) QueryPerformanceCounter(&a);
    if (dp_mirror_frame(bits, pitch, w, h, ++serial)) goto done;
    if ((dp_zoom.on && !dp_zoom.test) || dp_sea.on || dp_zoom_hide() || dp_sea_hide()) goto done;           /* the CPU has not drawn this one, or it would only flash up */
    if (f->room < n) {
        if (f->bits) VirtualFree(f->bits, 0, MEM_RELEASE);
        f->bits = (uint8_t *)VirtualAlloc(NULL, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        f->room = f->bits ? n : 0;
        if (!f->bits) return;
    }
    if (pitch == w * 4) memcpy(f->bits, bits, n);
    else for (int y = 0; y < h; y++) memcpy(f->bits + y * w * 4, (const uint8_t *)bits + y * pitch, w * 4);
    f->w = w; f->h = h; f->serial = serial;
    g_write = InterlockedExchange(&g_middle, g_write | FRESH) & 3;
    SetEvent(g_wake);
done:
    if (dp.stats) { QueryPerformanceCounter(&b); if (!g_hz.QuadPart) QueryPerformanceFrequency(&g_hz); stats((LONG)((b.QuadPart - a.QuadPart) * 1000000 / g_hz.QuadPart)); }
}
static int take(void)                                   /* 1 = there is a newer picture */
{
    if (!(g_middle & FRESH)) return 0;
    g_read = InterlockedExchange(&g_middle, g_read) & 3;
    return 1;
}
void dp_present_wake(void) { if (g_wake) SetEvent(g_wake); }
void dp_present_again(void) { InterlockedExchange(&g_again, 1); dp_present_wake(); }
void dp_present_black(int on) { g_black = on; dp_present_wake(); }
void om_overlay(om_overlay_fn fn) { g_overlay = fn; dp_present_wake(); }

/* ---- Direct3D 11 ---- */
template <class T> static void drop(T *&p) { if (p) { p->Release(); p = NULL; } }
static ID3D11Device *g_dev; static ID3D11DeviceContext *g_ctx; static IDXGISwapChain *g_swap; static ID3D11RenderTargetView *g_rtv;
static ID3D11VertexShader *g_vs; static ID3D11PixelShader *g_ps; static ID3D11SamplerState *g_linear; static ID3D11Buffer *g_cb;
static ID3D11Texture2D *g_tex; static ID3D11ShaderResourceView *g_srv;
static HANDLE g_ready;                                  /* set when the screen can take a picture: keeps the way from mouse to screen short */
static float g_c[8];                                    /* what is in g_cb */
static int g_stale;                                     /* the texture g_tex is older than the frame it is made from */
static UINT g_flags; static int g_tw, g_th, g_cw, g_ch, g_tearing;

/* ---- the picture drawn on the card (mirror_card.cpp) ---- */
int dp_mirror_off;
static int g_mirror, g_strikes; static DWORD g_struck[3];        /* 1 = the card's side is open; differences, and when: the third within two minutes is the last */
static int g_soft;                                      /* the device is Windows' own program, not a graphics card */
static int g_warming;                                   /* the card is not ready yet: nobody listens, the CPU's picture is shown */
static void mirror_open(void)
{
    if (!dp.renderer || dp_mirror_off) return;
    if (dp.renderer == AUTO && g_soft) { om_log("mirror: no graphics card here, only a program that plays one: the picture of the CPU is shown"); dp_mirror_off = 1; return; }
    if (dp.renderer == AUTO && *dp_slow_card && !lstrcmpA(dp_slow_card, dp_card)) {
        static int said;
        if (!said++) om_log("mirror: %s was too slow for it (slow-card in settings.ini): the picture of the CPU is shown", dp_card);
        return;
    }
    const char *no = card_open(g_dev, g_ctx);
    if (no) { om_log("mirror: %s: the picture of the CPU is shown", no); card_close(); dp_mirror_off = 1; return; }
    g_mirror = g_warming = 1;
}
static void mirror_close(void) { if (g_mirror) dp_mirror_want(0); g_mirror = g_warming = 0; card_close(); }
static HRESULT mirror_draw(void)                        /* what has arrived; not without end, a slow card has to show something in between */
{
    const uint8_t *p; uint32_t n;
    if (g_dev && !dp.renderer != !g_mirror) { if (dp.renderer) mirror_open(); else mirror_close(); }         /* the player has switched it */
    static int asked; uint32_t room, large, scale, view; int fine; const int limit = card.limit;
    if (g_mirror && !g_warming) if (const int k = dp_mirror_asked(&room, &large, &scale, &view, &fine)) card_prepare(room, large, scale, view, fine), asked = k;
    if (asked && g_mirror && card_ready()) dp_mirror_ready(asked), asked = 0;
    if (g_warming && card_ready()) g_warming = 0, dp_mirror_want(1);
    if (card.limit != limit) om_log("mirror: no room on the graphics card for %d times the size", card.limit + 1);
    for (int i = 0; dp_mirror_next(&p, &n); i++) {
        if (i == 3) { SetEvent(g_wake); break; }
        if (g_mirror && !card_free()) {                 /* it is still busy with the last two: the packet waits, and in the end the game notices */
            card.late = card.late + 1;
            for (DWORD t = GetTickCount(); !card_free() && GetTickCount() - t < 50; ) Sleep(1);
            if (!card_free()) { SetEvent(g_wake); break; }
        }
        const uint32_t compared = card.compared; const int limit = card.limit;
        const HRESULT hr = g_mirror ? card_draw(p, n) : S_OK;
        if (FAILED(hr)) { dp_mirror_drawn(); return hr; }
        if (g_mirror) card_handed();
        if (card.limit != limit) om_log("mirror: no room on the graphics card for %d times the size", card.limit + 1), dp_mirror_want(1);
        if (card.different) {
            const DWORD now = GetTickCount();
            dp_mirror_off = g_strikes >= 2 && now - g_struck[(g_strikes + 1) % 3] < 120000;
            g_struck[g_strikes++ % 3] = now;
            om_log("mirror: %u pixels differ from the CPU's picture in %d,%d..%d,%d of picture %u: %s", card.bad_pixels, card.bad[0], card.bad[1], card.bad[2], card.bad[3], card.serial, dp_mirror_off ? "it stays off until the next start" : "it begins anew");
            card_tell(om_log);
            card.different = 0;
            dp_mirror_want(!dp_mirror_off);
        } else if (compared != card.compared) dp_mirror_trust();
        dp_mirror_drawn();                              /* last: a new beginning waits for it, and takes the trust back */
    }
    return S_OK;
}

static void close(void)
{
    mirror_close();
    if (g_ctx) g_ctx->ClearState();
    drop(g_srv); drop(g_tex); drop(g_cb); drop(g_linear); drop(g_ps); drop(g_vs); drop(g_rtv);
    if (g_ready) { CloseHandle(g_ready); g_ready = NULL; }
    drop(g_swap);
    if (g_ctx) g_ctx->Flush();
    drop(g_ctx); drop(g_dev);
    g_tw = g_th = 0; g_c[2] = 0;
}
static const char *open(void)                           /* NULL = done, else what did not work */
{
    static HMODULE lib;
    if (!lib) lib = LoadLibraryA("d3d11.dll");
    PFN_D3D11_CREATE_DEVICE create = lib ? (PFN_D3D11_CREATE_DEVICE)(void *)GetProcAddress(lib, "D3D11CreateDevice") : NULL;
    if (!create) return "no d3d11.dll";
    static const D3D_FEATURE_LEVEL level[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_SINGLETHREADED, level, 3, D3D11_SDK_VERSION, &g_dev, NULL, &g_ctx);
    g_soft = FAILED(hr);
    if (FAILED(hr)) hr = create(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_SINGLETHREADED, level, 3, D3D11_SDK_VERSION, &g_dev, NULL, &g_ctx);
    if (FAILED(hr)) return "no device";

    IDXGIDevice1 *dx = NULL; IDXGIAdapter *ad = NULL; IDXGIFactory1 *f1 = NULL; IDXGIFactory2 *f2 = NULL; IDXGIFactory5 *f5 = NULL;
    g_dev->QueryInterface(IID_IDXGIDevice1, (void **)&dx);
    if (dx) dx->GetAdapter(&ad);
    if (ad) ad->GetParent(IID_IDXGIFactory1, (void **)&f1);
    if (!f1) { drop(ad); drop(dx); return "no factory"; }
    DXGI_ADAPTER_DESC d; ad->GetDesc(&d);
    WideCharToMultiByte(CP_ACP, 0, d.Description, -1, dp_card, sizeof dp_card - 1, NULL, NULL);
    if (d.VendorId == 0x1414 && d.DeviceId == 0x8c) g_soft = 1;                          /* "Microsoft Basic Render Driver" */
    f1->QueryInterface(IID_IDXGIFactory2, (void **)&f2);
    BOOL tear = FALSE;
    if (SUCCEEDED(f1->QueryInterface(IID_IDXGIFactory5, (void **)&f5))) { if (FAILED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tear, sizeof tear))) tear = FALSE; drop(f5); }
    g_tearing = tear && !dp.vsync;
    const char *how = "copy";
    if (f2) {                                           /* the newest way first; each older Windows knows less */
        static const struct { DXGI_SWAP_EFFECT e; UINT flags; const char *how; } way[] = { { DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT, "flip" },
            { DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT, "flip, sequential" }, { DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 0, "flip, sequential, no wait" } };
        for (auto &w : way) {
            DXGI_SWAP_CHAIN_DESC1 s = {};
            s.Width = g_cw; s.Height = g_ch; s.Format = DXGI_FORMAT_B8G8R8A8_UNORM; s.SampleDesc.Count = 1; s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; s.BufferCount = 2;
            s.Scaling = DXGI_SCALING_NONE; s.SwapEffect = w.e; s.AlphaMode = DXGI_ALPHA_MODE_IGNORE; s.Flags = w.flags | (g_tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
            IDXGISwapChain1 *c = NULL;
            hr = f2->CreateSwapChainForHwnd(g_dev, g_hwnd, &s, NULL, NULL, &c);
            if (FAILED(hr)) { s.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED; s.Scaling = DXGI_SCALING_STRETCH; hr = f2->CreateSwapChainForHwnd(g_dev, g_hwnd, &s, NULL, NULL, &c); }
            if (SUCCEEDED(hr)) { g_swap = c; g_flags = s.Flags; how = w.how; break; }
        }
    }
    if (!g_swap) {
        DXGI_SWAP_CHAIN_DESC s = {};
        s.BufferDesc.Width = g_cw; s.BufferDesc.Height = g_ch; s.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; s.SampleDesc.Count = 1; s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        s.BufferCount = 1; s.OutputWindow = g_hwnd; s.Windowed = TRUE;
        hr = f1->CreateSwapChain(g_dev, &s, &g_swap); g_flags = 0; g_tearing = 0;
    }
    f1->MakeWindowAssociation(g_hwnd, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
    IDXGISwapChain2 *s2 = NULL;
    if (g_swap && g_flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT && SUCCEEDED(g_swap->QueryInterface(IID_IDXGISwapChain2, (void **)&s2))) {
        s2->SetMaximumFrameLatency(1);
        g_ready = s2->GetFrameLatencyWaitableObject();
        drop(s2);
    } else dx->SetMaximumFrameLatency(1);
    drop(f2); drop(f1); drop(ad); drop(dx);
    if (!g_swap) return "no swap chain";

    if (FAILED(g_dev->CreateVertexShader(vs_code, sizeof vs_code, NULL, &g_vs)) || FAILED(g_dev->CreatePixelShader(ps_code, sizeof ps_code, NULL, &g_ps))) return "no shaders";
    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.ComparisonFunc = D3D11_COMPARISON_NEVER; sd.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(g_dev->CreateSamplerState(&sd, &g_linear)) || FAILED(g_dev->CreateBuffer(&bd, NULL, &g_cb))) return "no buffers";
    mirror_open();
    om_log("display: Direct3D 11 on %ls, level %x, %s%s, %d x %d", d.Description, g_dev->GetFeatureLevel(), how, g_tearing ? ", may tear" : "", g_cw, g_ch);
    return NULL;
}
/* A test: OpenMareShot("FILE.bmp", what), from the dev server; what 0 = the picture as the card has drawn it, 1 = the window with everything in it, 2 = as 0 with the letters of scale 1.  Also where no window can be seen */
static char g_shot[MAX_PATH]; static volatile LONG g_shot_wanted;
extern "C" __declspec(dllexport) int OpenMareShot(const char *file, int what)
{
    if (g_shot_wanted) return 0;
    lstrcpynA(g_shot, file, sizeof g_shot);
    InterlockedExchange(&g_shot_wanted, what + 1); dp_present_wake();
    return 1;
}
static void shot(void)
{
    const LONG what = g_shot_wanted;
    ID3D11Resource *from = NULL; ID3D11Texture2D *t = NULL, *back = NULL; D3D11_MAPPED_SUBRESOURCE m;
    if (!what) return;
    if (what == 3 && g_mirror) card_plain(1);
    if (what == 2) g_rtv->GetResource(&from); else if (g_mirror && card_picture()) card_picture()->GetResource(&from);
    if (from && SUCCEEDED(from->QueryInterface(IID_ID3D11Texture2D, (void **)&t))) {
        D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
        const int swap = d.Format == DXGI_FORMAT_R8G8B8A8_UNORM;
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (SUCCEEDED(g_dev->CreateTexture2D(&d, NULL, &back))) {
            g_ctx->CopyResource(back, t);
            const HANDLE f = CreateFileA(g_shot, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
            if (f != INVALID_HANDLE_VALUE && SUCCEEDED(g_ctx->Map(back, 0, D3D11_MAP_READ, 0, &m))) {
                const DWORD bytes = d.Width * d.Height * 4; DWORD n;
                uint8_t *row = (uint8_t *)malloc(d.Width * 4);
#pragma pack(push, 2)
                struct { char bm[2]; DWORD size, zero, at; BITMAPINFOHEADER i; } h = { { 'B', 'M' }, 54 + bytes, 0, 54, { 40, (LONG)d.Width, -(LONG)d.Height, 1, 32, 0, bytes, 0, 0, 0, 0 } };
#pragma pack(pop)
                WriteFile(f, &h, 54, &n, NULL);
                for (UINT y = 0; row && y < d.Height; y++) {
                    memcpy(row, (uint8_t *)m.pData + y * m.RowPitch, d.Width * 4);
                    if (swap) for (UINT x = 0; x < d.Width; x++) { const uint8_t k = row[x * 4]; row[x * 4] = row[x * 4 + 2]; row[x * 4 + 2] = k; }
                    WriteFile(f, row, d.Width * 4, &n, NULL);
                }
                free(row); g_ctx->Unmap(back, 0);
            }
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        }
    }
    drop(back); drop(t); drop(from);
    if (what == 3 && g_mirror) card_plain(0);
    InterlockedExchange(&g_shot_wanted, 0);
}
static HRESULT draw(int fresh)                           /* fresh: there is a newer frame of the CPU */
{
    HRESULT hr;
    const frame *f = &g_frame[g_read];
    static int by_card;
    by_card = g_mirror && card.serial > f->serial;     /* the newer one */
    if (!g_rtv) {
        ID3D11Texture2D *b = NULL;
        if (FAILED(hr = g_swap->GetBuffer(0, IID_ID3D11Texture2D, (void **)&b))) return hr;
        hr = g_dev->CreateRenderTargetView(b, NULL, &g_rtv);
        drop(b);
        if (FAILED(hr)) return hr;
    }
    if (!by_card && f->bits && (g_tw != f->w || g_th != f->h)) {
        drop(g_srv); drop(g_tex);
        D3D11_TEXTURE2D_DESC t = {};
        t.Width = f->w; t.Height = f->h; t.MipLevels = t.ArraySize = 1; t.Format = DXGI_FORMAT_B8G8R8X8_UNORM; t.SampleDesc.Count = 1;
        t.Usage = D3D11_USAGE_DYNAMIC; t.BindFlags = D3D11_BIND_SHADER_RESOURCE; t.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(hr = g_dev->CreateTexture2D(&t, NULL, &g_tex)) || FAILED(hr = g_dev->CreateShaderResourceView(g_tex, NULL, &g_srv))) return hr;
        g_tw = f->w; g_th = f->h; fresh = 1;
    }
    if (!by_card && (fresh || g_stale) && g_tex) {
        g_stale = 0;
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(hr = g_ctx->Map(g_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return hr;
        for (int y = 0; y < f->h; y++) memcpy((uint8_t *)m.pData + y * m.RowPitch, f->bits + y * f->w * 4, f->w * 4);
        g_ctx->Unmap(g_tex, 0);
    }
    static const float black[4] = { 0, 0, 0, 1 };
    if (by_card) g_stale = 1;
    const int pw = by_card ? card.w : g_tw, ph = by_card ? card.h : g_th, large = by_card ? card.scale : 1;
    ID3D11ShaderResourceView *srv = by_card ? card_picture() : g_srv;
    RECT v = dp_view(g_cw, g_ch, pw, ph);
    g_ctx->OMSetRenderTargets(1, &g_rtv, NULL);
    g_ctx->ClearRenderTargetView(g_rtv, black);
    if (srv && !g_black) {
        float c[8] = { (float)v.left, (float)v.top, (float)v.right, (float)v.bottom, (float)(pw * large), (float)(ph * large), dp.filter == SMOOTH ? 0.f : 1.f, large > 1 ? 1.f : 0.f };
        D3D11_VIEWPORT p = { c[0], c[1], c[2] - c[0], c[3] - c[1], 0, 1 };
        if (memcmp(c, g_c, sizeof c)) { memcpy(g_c, c, sizeof c); g_ctx->UpdateSubresource(g_cb, 0, NULL, c, 0, 0); }
        g_ctx->RSSetViewports(1, &p);
        g_ctx->IASetInputLayout(NULL);
        g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        g_ctx->VSSetShader(g_vs, NULL, 0); g_ctx->PSSetShader(g_ps, NULL, 0);
        g_ctx->PSSetConstantBuffers(0, 1, &g_cb); g_ctx->PSSetShaderResources(0, 1, &srv); g_ctx->PSSetSamplers(0, 1, &g_linear);
        g_ctx->Draw(3, 0);
        if (g_overlay) g_overlay(g_dev, g_ctx, g_rtv, g_cw, g_ch, &v);
    }
    shot();
    static int n, lost_at = -1;                         /* a test: OM_TEST_LOST=N treats the Nth picture as the loss of the device */
    if (lost_at < 0) { char e[16]; lost_at = GetEnvironmentVariableA("OM_TEST_LOST", e, sizeof e) ? atoi(e) : 0; }
    if (++n == lost_at) return DXGI_ERROR_DEVICE_REMOVED;
    if (!g_held) g_held = GetTickCount() | 1;
    hr = g_swap->Present(dp.vsync ? 1 : 0, g_tearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
    g_held = 0;
    InterlockedIncrement(&g_shown); g_shown_all++;
    return hr;
}
static HRESULT resize(int w, int h)
{
    if (w == g_cw && h == g_ch) return S_OK;
    g_cw = w; g_ch = h;
    g_ctx->OMSetRenderTargets(0, NULL, NULL);
    drop(g_rtv);
    return g_swap->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, g_flags);
}

/* ---- without Direct3D ---- */
static void draw_gdi(int w, int h)
{
    const frame *f = &g_frame[g_read];
    HDC dc = GetDC(g_hwnd);
    if (!dc) return;
    RECT v = { 0, 0, 0, 0 };
    if (f->bits && !g_black) {
        BITMAPINFO b = {};
        b.bmiHeader.biSize = sizeof b.bmiHeader; b.bmiHeader.biWidth = f->w; b.bmiHeader.biHeight = -f->h; b.bmiHeader.biPlanes = 1; b.bmiHeader.biBitCount = 32;
        v = dp_view(w, h, f->w, f->h);
        SetStretchBltMode(dc, (v.right - v.left) % f->w ? HALFTONE : COLORONCOLOR);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchDIBits(dc, v.left, v.top, v.right - v.left, v.bottom - v.top, 0, 0, f->w, f->h, f->bits, &b, DIB_RGB_COLORS, SRCCOPY);
    }
    PatBlt(dc, 0, 0, w, v.top, BLACKNESS); PatBlt(dc, 0, v.bottom, w, h - v.bottom, BLACKNESS);
    PatBlt(dc, 0, v.top, v.left, v.bottom - v.top, BLACKNESS); PatBlt(dc, v.right, v.top, w - v.right, v.bottom - v.top, BLACKNESS);
    ReleaseDC(g_hwnd, dc);
    InterlockedIncrement(&g_shown);
}

static DWORD WINAPI run(void *)
{
    int gdi = dp.gdi, bad = 0, worked = 0;
    if (gdi) om_log("display: GDI, as the settings say");
    while (WaitForSingleObject(g_wake, bad ? 500 : INFINITE), !g_quit) {
        RECT c;
        const HRESULT drawn = mirror_draw();            /* also while nothing can be shown: the game would wait for it */
        if (IsIconic(g_hwnd) || !GetClientRect(g_hwnd, &c) || c.right < 1 || c.bottom < 1) continue;
        if (gdi) { take(); draw_gdi(c.right, c.bottom); continue; }
        if (InterlockedExchange(&g_again, 0)) close();
        if (!g_dev) {
            g_cw = c.right; g_ch = c.bottom;
            const char *no = open();
            if (no) {
                close();
                if (++bad >= 10) { om_log("display: Direct3D 11 does not work (%s): GDI", no); gdi = 1; bad = 0; SetEvent(g_wake); }
                else { if (bad == 1) om_log("display: %s, trying again", no); if (!worked) bad = 9; }     /* it never did: one more try is enough */
                continue;
            }
        }
        HRESULT hr = drawn;
        if (g_ready) {                                  /* packets go on being drawn while the screen is busy */
            const HANDLE either[2] = { g_ready, g_wake };
            g_held = GetTickCount() | 1;
            for (DWORD t = GetTickCount(); SUCCEEDED(hr) && GetTickCount() - t < 200 && WaitForMultipleObjects(g_mirror ? 2 : 1, either, FALSE, 200) == WAIT_OBJECT_0 + 1; ) hr = mirror_draw();
        }
        if (SUCCEEDED(hr)) hr = resize(c.right, c.bottom);
        if (SUCCEEDED(hr)) hr = draw(take());
        g_held = 0;
        if (SUCCEEDED(hr) && g_mirror && !g_warming) card_after();
        if (SUCCEEDED(hr)) { bad = 0; worked = 1; continue; }
        om_log("display: the device is lost (%08lx, reason %08lx), a new one is made", (unsigned long)hr, (unsigned long)(g_dev ? g_dev->GetDeviceRemovedReason() : 0));
        close();
        bad++;
        SetEvent(g_wake);
    }
    close();
    return 0;
}
static DWORD WINAPI run_mirror(void *)                  /* in a host: draws and compares, shows nothing */
{
    HMODULE lib = LoadLibraryA("d3d11.dll");
    PFN_D3D11_CREATE_DEVICE create = lib ? (PFN_D3D11_CREATE_DEVICE)(void *)GetProcAddress(lib, "D3D11CreateDevice") : NULL;
    static const D3D_FEATURE_LEVEL level[] = { D3D_FEATURE_LEVEL_11_0 };
    if (!create || (FAILED(create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, level, 1, D3D11_SDK_VERSION, &g_dev, NULL, &g_ctx)) && FAILED(create(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, level, 1, D3D11_SDK_VERSION, &g_dev, NULL, &g_ctx)))) {
        om_log("mirror: no device");
        return 0;
    }
    for (mirror_open(); WaitForSingleObject(g_wake, 20) != WAIT_FAILED; ) {
        const HRESULT hr = mirror_draw();
        if (FAILED(hr)) { om_log("mirror: %08lx", (unsigned long)hr); mirror_close(); return 0; }
        if (g_mirror && !g_warming) card_after();
    }
    return 0;
}
void dp_present_mirror_only(void)
{
    g_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    CreateThread(NULL, 0, run_mirror, NULL, 0, NULL);
}
void dp_present_start(HWND h)
{
    g_hwnd = h;
    g_wake = CreateEventA(NULL, FALSE, TRUE, NULL);
    g_thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
    SetThreadPriority(g_thread, THREAD_PRIORITY_ABOVE_NORMAL);
}
void dp_present_stop(void)                              /* Direct3D may send the window a message as it closes, so those are answered while we wait */
{
    if (!g_thread) return;
    InterlockedExchange(&g_quit, 1);
    SetEvent(g_wake);
    for (DWORD t = GetTickCount(); GetTickCount() - t < 3000; ) {
        if (MsgWaitForMultipleObjects(1, &g_thread, FALSE, 100, QS_SENDMESSAGE) == WAIT_OBJECT_0) { CloseHandle(g_thread); g_thread = NULL; return; }
        MSG m;
        PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
    om_log("display: the thread for the screen does not end");
}
