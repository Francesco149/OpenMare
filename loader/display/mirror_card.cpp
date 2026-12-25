/* mirror_card.cpp: draws the packets of mirror.c with Direct3D 11 (mirror.hlsl), on the thread that owns the device.
 *
 * Calls are collected into lists, one per tile of 16 x 16 pixels, until a surface is read that one of them has drawn into (or the other way round): then
 * one dispatch draws them all.  Every buffer has a fixed size; a full one only means a dispatch more.  tests/shader_check.cpp uses this file too.
 *
 * Scale N: the lists are drawn twice, into the targets of scale 1 (small, and what the CPU's picture is compared with) and into others N times as wide and high,
 * where a tile is N x N groups of the shader.  Nothing here or in the packets knows more of N than that.  Rows that the CPU sends are enlarged by the card.
 * With enlarged pictures (fine.cpp) the zoomed view has a third set of targets, at a scale of its own (g_view), and the ground of the town is kept without its light as well. */
#include "om.h"
#include "mirror.h"
#include <d3d11.h>
#include <stdlib.h>
#include <initializer_list>
#include "shaders.h"

struct Op { uint32_t kind, fetch, src, pitch; int32_t rect[4], at[2], step[2]; uint32_t colour, key, palette, mask; int32_t last[2]; uint32_t glyphs, white; int32_t bounds[4]; uint32_t fine[4]; };
struct Tile { uint32_t target, pitch; int32_t x, y, w, h; uint32_t first, count; };
enum { KEY, BLEND, COPY, ADD, ADD_COLOUR, MUL, MUL_COLOUR, MUL2, TINT, FILL, FILL_ADD, FILL_MUL };                     /* as in mirror.hlsl */
enum { PIXELS, INDEXED, MASKED, TARGET, SMOOTH, SMOOTH_TARGET, SWAPPED, WORLD, RIPPLE, LAYER, GROUND };
enum { LINE = 1, STEEP = 2, UP = 4, DIAGONAL = 8 };

enum { MAX_OPS = 8192, MAX_TILES = 65536, MAX_LINKS = 1 << 18, MAX_AREAS = 32 };       /* MAX_TILES: also what one dispatch can have (65,535) and two of the largest screens */
struct slot { uint32_t head, tail; uint16_t count, needs; };        /* needs: NEEDS_ of its calls */
struct link { uint32_t op, next; };
enum { NEEDS_LARGE = 1, NEEDS_BOTH = 2 };                /* the shader for enlarged pictures: in the larger targets only, or at scale 1 too */
struct area { uint32_t at, w, h, first; int written, read; };                            /* a target since the last dispatch; its tiles begin at g.slot[first] */
struct work { Op op[MAX_OPS]; slot tile_slot[MAX_TILES]; link node[MAX_LINKS + 1]; Tile tile[MAX_TILES]; uint32_t list[MAX_LINKS]; };
static work *g; static uint32_t g_ops, g_links, g_slots; static area g_area[MAX_AREAS]; static int g_areas; static uint32_t g_flushes;
static m_begin g_begin;
static uint8_t *g_fresh; static uint32_t g_fresh_n; static int g_fresh_all;         /* the tiles of the screen that have been drawn into since the last picture: only they go into the texture for present.hlsl */
card_state card;

static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static ID3D11Buffer *b_ops, *b_tiles, *b_lists, *b_store, *b_letters, *b_targets, *b_large, *b_result, *b_back, *b_const, *b_view;
static ID3D11ShaderResourceView *v_in[5], *v_picture, *v_view; static ID3D11UnorderedAccessView *u_targets, *u_large, *u_view, *u_result, *u_picture;      /* large: the targets of scale N */
static ID3D11SamplerState *s_between; static ID3D11ComputeShader *cs_draw, *cs_draw_fine, *cs_show, *cs_show_tiles, *cs_check, *cs_enlarge; static ID3D11Texture2D *t_picture; static ID3D11Query *q_ready;
static uint32_t g_room, g_room_large, g_room_scale, g_room_view;      /* what b_targets, b_large and b_view have */
static m_view g_view; static m_ground g_ground;         /* scale 1 = the zoomed view is drawn as everything else; w 0 = nothing is known of the ground */
enum : uint32_t { NOWHERE = ~0u, VIEW_SCRATCH = 0xfffffff0u };
static int in_view(uint32_t at) { return g_view.scale > 1 && (at == g_view.world || at == g_view.white || at == VIEW_SCRATCH); }
static uint32_t view_place(uint32_t at) { return at == g_view.world ? 0 : uint32_t(g_view.w) * g_view.h * (at == g_view.white ? 1 : 2); }      /* in b_view, as in the others in pixels of scale 1 */
static HRESULT g_hr;                                    /* the first failure since the packet began */

template <class T> static void drop(T *&p) { if (p) { p->Release(); p = NULL; } }
static int low(int a, int b) { return a < b ? a : b; }
static int high(int a, int b) { return a > b ? a : b; }
static ID3D11Buffer *buffer(uint32_t bytes, UINT bind, UINT misc, UINT stride)
{
    D3D11_BUFFER_DESC d = { bytes, D3D11_USAGE_DEFAULT, bind, 0, misc, stride };
    ID3D11Buffer *b = NULL;
    if (!bind) d.Usage = D3D11_USAGE_STAGING, d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    HRESULT hr = dev->CreateBuffer(&d, NULL, &b);
    if (FAILED(hr) && !FAILED(g_hr)) g_hr = hr;
    return b;
}
static void put(ID3D11Buffer *b, uint32_t at, const void *p, uint32_t n)
{
    D3D11_BOX x = { at, 0, 0, at + n, 1, 1 };
    ctx->UpdateSubresource(b, 0, &x, p, 0, 0);
    card.bytes += n;
}
static void targets(uint32_t pixels, ID3D11Buffer *&b, ID3D11UnorderedAccessView *&v, UINT more = 0)     /* room for so many */
{
    D3D11_UNORDERED_ACCESS_VIEW_DESC u = {}; u.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = pixels;
    drop(v); drop(b);
    if (!pixels) return;
    b = buffer(pixels * 4, D3D11_BIND_UNORDERED_ACCESS | more, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4);
    if (b) { HRESULT hr = dev->CreateUnorderedAccessView(b, &u, &v); if (FAILED(hr)) g_hr = hr; }
}
static ID3D11Buffer *bytes_to_read(uint32_t bytes, ID3D11ShaderResourceView *&v)
{
    D3D11_SHADER_RESOURCE_VIEW_DESC s = {};
    s.Format = DXGI_FORMAT_R32_TYPELESS; s.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX; s.BufferEx.NumElements = bytes / 4; s.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
    ID3D11Buffer *b = buffer(bytes, D3D11_BIND_SHADER_RESOURCE, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0);
    if (b) { HRESULT hr = dev->CreateShaderResourceView(b, &s, &v); if (FAILED(hr)) g_hr = hr; }
    return b;
}
struct numbers { uint32_t screen, reference, w, h, scale, from, at, first; };            /* cbuffer C */
/* The numbers are written before every dispatch, changed or not.  With DXVK 2.7.1 (Proton 11.0) a dispatch did not wait for the one that wrote the pixels it reads, if nothing else
 * happened between them: shader_check on a Steam Deck had 230,000 wrong pixels of 187 million, other ones in each run, and none with this (docs/findings/steam-deck.md) */
static void run(ID3D11ComputeShader *cs, const numbers &n, ID3D11UnorderedAccessView *u0, ID3D11UnorderedAccessView *u1, ID3D11UnorderedAccessView *u2, ID3D11UnorderedAccessView *u3, uint32_t x, uint32_t y)
{
    ctx->UpdateSubresource(b_const, 0, NULL, &n, 0, 0);
    ID3D11UnorderedAccessView *u[4] = { u0, u1, u2, u3 }, *none[4] = {};
    ctx->CSSetShader(cs, NULL, 0); ctx->CSSetConstantBuffers(0, 1, &b_const); ctx->CSSetUnorderedAccessViews(0, 4, u, NULL);
    ctx->Dispatch(x, y, 1);
    ctx->CSSetUnorderedAccessViews(0, 4, none, NULL);
}
/* [display] stats = on: how long the card needs for what, every 10 s in the log */
enum { T_SMALL, T_LARGE, T_VIEW, T_SHOW, T_KINDS };
static struct { ID3D11Query *whole, *q[T_KINDS + 1]; int used, busy; } g_time[32]; static int g_time_n = -1, g_timing; static double g_took[T_KINDS], g_card_ms; static int g_took_n;      /* g_card_ms: since the last picture; fine.cpp gives the rest of the time to its network */
static void time_begin(void)
{
    static int stats = -1;
    if (stats < 0) stats = om_get_int("display", "stats", 0);
    if (!stats && !g_begin.fine) return;
    static DWORD said;
    if (!stats) g_took_n = 0;
    else if (GetTickCount() - said >= 10000) {
        said = GetTickCount();
        if (g_took_n) om_log("mirror: the card needs for a picture: %.2f ms at scale 1, %.2f at the screen's, %.2f for the zoomed view, %.2f to show it", g_took[0] / g_took_n, g_took[1] / g_took_n, g_took[2] / g_took_n, g_took[3] / g_took_n);
        g_took_n = 0; memset(g_took, 0, sizeof g_took);
    }
    g_time_n = (g_time_n + 1) % 32; auto &t = g_time[g_time_n];
    if (t.busy) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d; UINT64 v[T_KINDS + 1];
        if (ctx->GetData(t.whole, &d, sizeof d, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) return;
        for (int i = 0; i <= T_KINDS; i++) if (ctx->GetData(t.q[i], &v[i], 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) return;
        t.busy = 0;
        if (!d.Disjoint) { for (int i = 0; i < T_KINDS; i++) { const double ms = double(v[i + 1] - v[i]) * 1e3 / d.Frequency; g_took[i] += ms; g_card_ms += ms; } }
    }
    const D3D11_QUERY_DESC a = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, b = { D3D11_QUERY_TIMESTAMP, 0 };
    if (!t.whole) { dev->CreateQuery(&a, &t.whole); for (auto &q : t.q) dev->CreateQuery(&b, &q); }
    ctx->Begin(t.whole); ctx->End(t.q[0]); g_timing = 1;
}
static void time_mark(int kind) { if (g_timing) ctx->End(g_time[g_time_n].q[kind + 1]); }
static void time_end(void) { if (g_timing) ctx->End(g_time[g_time_n].whole), g_time[g_time_n].busy = 1, g_timing = 0; }
static numbers all(uint32_t scale) { return { g_begin.screen, g_begin.reference, g_begin.w, g_begin.h, scale, scale, 0, 0 }; }
static uint32_t groups(uint32_t n) { return (n + 15) / 16; }

/* the larger letters: one buffer with a place for each font, filled as they are finished */
static struct { uint32_t at, bytes; int known, there, white; } g_letters[FONTS]; static uint32_t g_letters_end;
enum { LETTERS = 1 << 20 };                             /* bytes for each of the N x N; the six atlases together have 953,784 pixels */
static void letters(void)
{
    if (g_begin.scale < 2) return;
    for (int i = 0; i < FONTS; i++) {
        auto &l = g_letters[i];
        if (!l.known || l.there) continue;
        uint32_t n; const uint8_t *p = font_made(i, g_begin.scale, &n);
        const uint32_t room = LETTERS * g_begin.scale * g_begin.scale;
        if (!p || g_letters_end + n > room) continue;
        if (!b_letters && !(b_letters = bytes_to_read(room, v_in[4]))) return;
        put(b_letters, g_letters_end, p, n);
        l.at = g_letters_end; l.there = 1; g_letters_end += n;
        card.fonts = g_begin.epoch << 8 | (card.fonts & 255) | 1 << i;
    }
}

static int g_fine;                                      /* the shaders and sheets of fine.cpp: 0 not yet, 1 there, -1 no */
static ID3D11Query *q_done[2]; static uint32_t g_handed;       /* the last two packets */
void card_close(void)
{
    fine_close(); drop(u_view); drop(v_view); drop(b_view); drop(s_between); drop(cs_draw_fine); g_view = {}; g_ground = {}; g_room_view = 0; g_fine = 0;
    for (auto &t : g_time) { drop(t.whole); for (auto &q : t.q) drop(q); t.busy = 0; }
    drop(u_picture); drop(v_picture); drop(t_picture); drop(u_targets); drop(u_large); drop(u_result);
    for (auto &v : v_in) drop(v);
    drop(cs_draw); drop(cs_show); drop(cs_show_tiles); drop(cs_check); drop(cs_enlarge); drop(q_ready); for (auto &q : q_done) drop(q);
    drop(b_ops); drop(b_tiles); drop(b_lists); drop(b_store); drop(b_letters); drop(b_targets); drop(b_large); drop(b_result); drop(b_back); drop(b_const);
    if (g) VirtualFree(g, 0, MEM_RELEASE);
    g = NULL; dev = NULL; ctx = NULL; g_begin = {}; card.serial = 0; card.w = card.h = card.scale = 0; g_room = 0;
    g_ops = g_links = g_slots = 0; g_areas = 0;
}
static void ask(void) { const D3D11_QUERY_DESC q = { D3D11_QUERY_EVENT, 0 }; drop(q_ready); if (SUCCEEDED(dev->CreateQuery(&q, &q_ready))) ctx->End(q_ready), ctx->Flush(); }
const char *card_open(ID3D11Device *d, ID3D11DeviceContext *c)
{
    if (d->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return "the graphics card has no level 11.0";
    dev = d; ctx = c; g_hr = S_OK;
    g = (work *)VirtualAlloc(NULL, sizeof *g, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g) return "no memory";
    if (FAILED(d->CreateComputeShader(draw_code, sizeof draw_code, NULL, &cs_draw)) || FAILED(d->CreateComputeShader(show_code, sizeof show_code, NULL, &cs_show)) || FAILED(d->CreateComputeShader(show_tiles_code, sizeof show_tiles_code, NULL, &cs_show_tiles)) ||
        FAILED(d->CreateComputeShader(check_code, sizeof check_code, NULL, &cs_check)) || FAILED(d->CreateComputeShader(enlarge_code, sizeof enlarge_code, NULL, &cs_enlarge))) return "the shaders are not taken";
    const UINT in = D3D11_BIND_SHADER_RESOURCE, rows = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    b_ops = buffer(sizeof g->op, in, rows, sizeof(Op)); b_tiles = buffer(sizeof g->tile, in, rows, sizeof(Tile)); b_lists = buffer(sizeof g->list, in, rows, 4);
    b_result = buffer(32, D3D11_BIND_UNORDERED_ACCESS, rows, 4); b_back = buffer(32, 0, 0, 0); b_const = buffer(sizeof(numbers), D3D11_BIND_CONSTANT_BUFFER, 0, 0);
    if (FAILED(g_hr)) return "no room for the buffers";
    if (FAILED(d->CreateShaderResourceView(b_ops, NULL, &v_in[0])) || FAILED(d->CreateShaderResourceView(b_tiles, NULL, &v_in[1])) || FAILED(d->CreateShaderResourceView(b_lists, NULL, &v_in[2])) ||
        FAILED(d->CreateUnorderedAccessView(b_result, NULL, &u_result))) return "no views of the buffers";
    D3D11_FEATURE_DATA_D3D11_OPTIONS2 o = {}; const int want = om_get_int("dev", "frugal", -1);
    char deck[4]; const int on_deck = GetEnvironmentVariableA("SteamDeck", deck, sizeof deck) == 1 && *deck == '1';         /* there DXVK says no to the question below: a part of the memory is set aside for the chip */
    card.frugal = want >= 0 ? want : on_deck || (SUCCEEDED(d->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &o, sizeof o)) && o.UnifiedMemoryArchitecture);
    if (card.frugal) om_log("mirror: a chip that shares its memory with the processor: it draws no more than the screen can show");
    /* The driver makes its own program of a shader when it is used for the first time (40 ms on a fast machine, seconds are possible): a dispatch of each with nothing bound, which draws nothing */
    for (auto s : { cs_draw, cs_show, cs_show_tiles, cs_check, cs_enlarge }) ctx->CSSetShader(s, NULL, 0), ctx->Dispatch(1, 1, 1);
    ask();
    return NULL;
}
static void open_fine(void)                             /* when it is wanted for the first time: some 60 MB for the sheets, 128 or 256 for the pictures */
{
    if (g_fine) return;
    D3D11_SAMPLER_DESC s = {}; s.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; s.ComparisonFunc = D3D11_COMPARISON_NEVER; s.MaxLOD = D3D11_FLOAT32_MAX;
    const char *no = FAILED(dev->CreateComputeShader(draw_fine_code, sizeof draw_fine_code, NULL, &cs_draw_fine)) || FAILED(dev->CreateSamplerState(&s, &s_between)) ? "the shader is not taken" : fine_open(dev, ctx);
    g_fine = no ? -1 : 1;
    if (!no) ctx->CSSetShader(cs_draw_fine, NULL, 0), ctx->Dispatch(1, 1, 1);
    if (no) om_log("pictures: %s: they stay as they are", no), fine_close(), fine_off = 1;
}
static int make_room(uint32_t pixels, uint32_t large, uint32_t scale, uint32_t view)     /* 0 = the card has not enough for this scale */
{
    if (view != g_room_view) {
        drop(v_view); targets(view, b_view, u_view, D3D11_BIND_SHADER_RESOURCE);
        if (view && (FAILED(g_hr) || FAILED(dev->CreateShaderResourceView(b_view, NULL, &v_view)))) { drop(u_view); drop(b_view); g_begin = {}; card.no_view = 1; g_hr = S_OK; g_room_view = 0; return 0; }
        g_room_view = view;
    }
    if (!b_store) b_store = bytes_to_read(M_STORE_BYTES, v_in[3]);
    if (pixels == g_room && large == g_room_large && scale == g_room_scale) return 1;
    g_room = 0;
    targets(pixels, b_targets, u_targets);
    if (SUCCEEDED(g_hr)) targets(scale > 1 ? large * scale * scale : 0, b_large, u_large);
    drop(b_letters); drop(v_in[4]);
    if (FAILED(g_hr) && pixels > large && g_fine > 0 && !card.no_view) { drop(u_large); drop(b_large); drop(u_targets); drop(b_targets); g_begin = {}; card.no_view = 1; g_hr = S_OK; return 0; }
    if (FAILED(g_hr) && pixels > large && !card.no_world) { drop(u_large); drop(b_large); drop(u_targets); drop(b_targets); g_begin = {}; card.no_world = 1; g_hr = S_OK; return 0; }
    if (g_hr == E_OUTOFMEMORY && scale > 1) { drop(u_large); drop(b_large); g_begin = {}; card.limit = scale - 1; g_hr = S_OK; return 0; }
    if (SUCCEEDED(g_hr)) g_room = pixels, g_room_large = large, g_room_scale = scale;
    return 1;
}
void card_prepare(uint32_t pixels, uint32_t large, uint32_t scale, uint32_t view, int fine)
{
    static const UINT zero[4] = {};
    g_hr = S_OK;
    if (fine) open_fine();
    if (make_room(pixels, large, scale, view) && SUCCEEDED(g_hr)) for (auto u : { u_targets, u_large, u_view }) if (u) ctx->ClearUnorderedAccessViewUint(u, zero);      /* only now Windows looks for the memory */
    ask();
}
int card_ready(void)
{
    if (q_ready && ctx->GetData(q_ready, NULL, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_FALSE) return 0;
    drop(q_ready);
    return 1;
}
/* A driver takes work without end and copies every upload into the memory of this process until the card gets to it: a slow card (wine's software one: 1.2 GB in 10 s) used up
 * the 2 GB, and the SGL stopped with "Out of memory".  So a packet is only handed on when the last but one is finished */
void card_handed(void)
{
    const D3D11_QUERY_DESC q = { D3D11_QUERY_EVENT, 0 }; auto &d = q_done[g_handed % 2];
    if (!d && FAILED(dev->CreateQuery(&q, &d))) { d = NULL; return; }
    ctx->End(d); g_handed++;
}
int card_free(void)                                     /* 0 = it still has two packets to draw */
{
    ID3D11Query *d = q_done[g_handed % 2];
    return !d || ctx->GetData(d, NULL, 0, 0) != S_FALSE;
}
ID3D11ShaderResourceView *card_picture(void) { return v_picture; }
static void flush(void);
static int g_half;                                      /* a frame has begun and is not finished: it came in several packets */
void card_after(void)
{
    if (!g_begin.targets || !g_begin.fine || g_fine <= 0) return;
    flush();
    fine_work(u_targets, v_in[3], !g_half, g_card_ms, g_view.scale);
    g_card_ms = 0;
}

/* ---- the lists ---- */
static uint32_t g_mark;                                 /* not 0: what is drawn goes into the bare ground, this into its highest byte */
static void flush(void)
{
    /* The tiles in this order: of the targets that exist at scale N too, of those at scale 1 only, of the zoomed view at its own scale; in each of the three first those that the plain shader
     * can draw at any scale, then at scale 1 only, then not at all.  It gives the same in two thirds of the time */
    uint32_t tiles = 0, lists = 0, end[3][3] = {};
    const int fine = g_begin.fine && g_fine > 0;
    if (g_ops) for (int k = 0; k < 9; k++) {
        const int where = k / 3, class_ = k % 3;
        for (int j = 0; j < g_areas; j++) {
            const area &a = g_area[j]; const int view = in_view(a.at);
            if (!a.written || (view ? 2 : a.at >= g_begin.large) != where) continue;
            const uint32_t across = (a.w + 15) / 16, n = across * ((a.h + 15) / 16);
            for (uint32_t i = 0; i < n; i++) {
                const slot &s = g->tile_slot[a.first + i];
                if (!s.count || (s.needs & NEEDS_BOTH ? 2 : s.needs) != class_) continue;
                g->tile[tiles++] = { view ? view_place(a.at) : a.at, a.w, int(i % across * 16), int(i / across * 16), int(a.w), int(a.h), lists, s.count };
                for (uint32_t j = s.head; j; j = g->node[j].next) g->list[lists++] = g->node[j].op;
                if (a.at == g_begin.screen && i < g_fresh_n) g_fresh[i] = 1;
            }
        }
        end[where][class_] = tiles;
    }
    if (tiles) {
        put(b_ops, 0, g->op, g_ops * sizeof(Op)); put(b_tiles, 0, g->tile, tiles * sizeof(Tile)); put(b_lists, 0, g->list, lists * 4);
        ctx->CSSetShaderResources(0, 5, v_in);
        ID3D11ShaderResourceView *more[2] = { v_view, fine ? fine_pages() : NULL }, *none[2] = {};
        if (fine) ctx->CSSetShaderResources(5, 2, more), ctx->CSSetSamplers(0, 1, &s_between);
        auto part = [&](numbers n, uint32_t from, uint32_t to, int plain, ID3D11UnorderedAccessView *u, ID3D11UnorderedAccessView *small) {
            if (to > from) n.first = from, run(plain || !fine ? cs_draw : cs_draw_fine, n, u, NULL, NULL, small, to - from, n.scale * n.scale);
        };
        time_begin();
        numbers one = all(1);
        if (fine && g_begin.scale > 1) one.from = 0;                       /* the zoomed view is not drawn at scale 1 then: nothing is compared while it is on, and after it everything is drawn anew */
        part(one, 0, end[0][1], 1, u_targets, NULL); part(one, end[0][1], end[0][2], 0, u_targets, NULL);
        part(one, end[0][2], end[1][1], 1, u_targets, NULL); part(one, end[1][1], end[1][2], 0, u_targets, NULL);
        time_mark(T_SMALL);
        if (g_begin.scale > 1) part(all(g_begin.scale), 0, end[0][0], 1, u_large, u_targets), part(all(g_begin.scale), end[0][0], end[0][2], 0, u_large, u_targets);
        time_mark(T_LARGE);
        if (end[2][2] > end[1][2]) {
            ctx->CSSetShaderResources(5, 1, none);
            part(all(g_view.scale), end[1][2], end[2][0], 1, u_view, u_targets); part(all(g_view.scale), end[2][0], end[2][2], 0, u_view, u_targets);
        }
        time_mark(T_VIEW); time_mark(T_SHOW); time_end();
        if (fine) ctx->CSSetShaderResources(5, 2, none);
        card.dispatches++;
    }
    g_ops = g_links = g_slots = 0; g_areas = 0; g_flushes++;
}
static area *open_area(uint32_t at, uint32_t w, uint32_t h)     /* h = 0: only to be read.  NULL = no room: flush, and ask again */
{
    area *a = NULL;
    for (int i = 0; i < g_areas; i++) if (g_area[i].at == at) a = &g_area[i];
    if (a && a->w != w) return NULL;
    if (a && a->h >= h) return a;
    const uint32_t n = ((w + 15) / 16) * ((h + 15) / 16);
    if ((a && a->written) || (!a && g_areas == MAX_AREAS) || g_slots + n >= MAX_TILES) return NULL;
    if (!a) a = &g_area[g_areas++], a->read = a->written = 0;
    a->at = at; a->w = w; a->h = h; a->first = g_slots;
    memset(g->tile_slot + g_slots, 0, n * sizeof(slot));
    g_slots += n;
    return a;
}
static area *open_or_flush(uint32_t at, uint32_t w, uint32_t h) { area *a = open_area(at, w, h); if (!a) { flush(); a = open_area(at, w, h); } return a; }
static void enter(const area *a, int x, int y, int covers, int needs)
{
    slot *s = &g->tile_slot[a->first + y * ((a->w + 15) / 16) + x];
    const uint32_t n = ++g_links;
    g->node[n] = { g_ops, 0 };
    if (covers || !s->count) *s = { n, n, 1, uint16_t(needs) };           /* nothing below it can be seen */
    else g->node[s->tail].next = n, s->tail = n, s->count++, s->needs |= needs;
}
static int cut(Op *o, const m_call &c)                  /* to the target; 0 = nothing left */
{
    o->rect[2] = low(o->rect[2], c.dst_w); o->rect[3] = low(o->rect[3], c.dst_h);
    return o->rect[0] >= 0 && o->rect[1] >= 0 && o->rect[0] < o->rect[2] && o->rect[1] < o->rect[3];
}
/* source: the target it reads, or NULL */
static int scale_at(uint32_t at) { return in_view(at) ? g_view.scale : at < g_begin.large ? g_begin.scale : 1; }
static void draw(const m_call &c, Op &o, const m_call *source)
{
    if (!cut(&o, c)) return;
    const int x0 = o.rect[0] >> 4, y0 = o.rect[1] >> 4, x1 = (o.rect[2] - 1) >> 4, y1 = (o.rect[3] - 1) >> 4;
    if (g_ops == MAX_OPS || g_links + (x1 - x0 + 1) * (y1 - y0 + 1) > MAX_LINKS) flush();
    area *from = NULL, *to = NULL;
    for (int k = 0; ; k++) {
        const uint32_t before = g_flushes;
        if (source) from = open_or_flush(source->src, source->src_w, 0);
        to = open_or_flush(c.dst, c.dst_w, c.dst_h);
        if (!to || (source && !from) || (source && from == to) || k == 3) { card.skipped++; return; }
        if (before != g_flushes) continue;              /* `from` is gone */
        if (!to->read && !(from && from->written)) break;
        flush();
    }
    if (from) from->read = 1;
    to->written = 1;
    const int whole = (o.kind == COPY && o.fetch != SMOOTH && o.fetch != SMOOTH_TARGET && o.fetch != LAYER) || (o.kind == FILL && !(o.fetch & LINE) && o.colour >> 24 == 255);
    if (g_mark) o.fine[3] = g_mark;
    const int zoomed = (o.fetch == WORLD || o.fetch == LAYER || o.fetch == RIPPLE) && (g_begin.scale > 1 || g_view.scale > 1), needs = o.fine[3] || o.fetch == GROUND || zoomed ? NEEDS_BOTH : o.fine[0] ? NEEDS_LARGE : 0;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++)
        enter(to, x, y, whole && x * 16 >= o.rect[0] && y * 16 >= o.rect[1] && x * 16 + 16 <= o.rect[2] && y * 16 + 16 <= o.rect[3], needs);
    g->op[g_ops++] = o;
}

/* ---- lines: where they begin and how they go on is set_up_line of src/p3/manual/sgl_fill.c ---- */
static const uint32_t HALF = 0x80000000u;
static uint32_t steps_to(uint32_t minor, uint32_t rounding, uint32_t step) { return step ? uint32_t(((uint64_t)minor << 32 | rounding) / step) : 0; }
static void line(const m_call &c, Op &o)
{
    int x0 = c.sx, y0 = c.sy, x1 = c.sw, y1 = c.sh;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    const int up = y0 > y1, dx = x1 - x0, dy = up ? y0 - y1 : y1 - y0, steep = dy > dx, diagonal = dx == dy, main = steep ? dy : dx, minor = steep ? dx : dy;
    const uint32_t step = diagonal ? 0 : uint32_t(((uint64_t)minor << 32) / main);
    int skip = 0, aside = 0, stop = 0; uint32_t fraction = 0;
    if (c.clip) {
        const int right = c.cx + c.cw - 1, bottom = c.cy + c.ch - 1;
        const int begin_x = c.cx - x0, begin_y = up ? y0 - bottom : c.cy - y0, end_x = x1 - right, end_y = up ? c.cy - y1 : y1 - bottom;
        if (begin_x > dx || end_x > dx || begin_y > dy || end_y > dy) return;
        const int begin_main = steep ? begin_y : begin_x, begin_minor = steep ? begin_x : begin_y, end_main = steep ? end_y : end_x, end_minor = steep ? end_x : end_y;
        if (diagonal) skip = aside = high(high(begin_x, begin_y), 0), stop = high(high(end_x, end_y), 0);
        else {
            auto go = [&](int n) { const uint64_t moved = (uint64_t)uint32_t(n) * step + HALF; fraction = uint32_t(moved); skip = n; aside = int(moved >> 32); };
            fraction = HALF;
            if (!(steep && up) && begin_main > 0) go(begin_main);
            if (begin_minor > aside) go(steps_to(uint32_t(begin_minor) - 1, HALF, step) + 1);
            if (steep && up && begin_main > skip) go(begin_main);
            if (end_minor > 0) stop = main - int(steps_to(uint32_t(minor - end_minor), HALF - 1, step));
            stop = high(stop, end_main);
        }
    }
    const int count = main - skip - stop + 1;
    if (count <= 0) return;
    const int x = x0 + (steep ? aside : skip), y = up ? y0 - (steep ? skip : aside) : y0 + (steep ? skip : aside);
    o.at[0] = x; o.at[1] = y; o.step[0] = int(step); o.src = fraction;
    o.fetch = LINE | (steep ? STEEP : 0) | (up ? UP : 0) | (diagonal ? DIAGONAL : 0);
    /* in pieces of 16 steps, so that a sloped line does not fill the lists of every tile of its rectangle */
    o.pitch = count;
    for (int n = 0; n < count; n += 16) {
        const int last = low(n + 15, count - 1), a = diagonal ? n : int(((uint64_t)uint32_t(n) * step + fraction) >> 32), b = diagonal ? last : int(((uint64_t)uint32_t(last) * step + fraction) >> 32);
        const int l = x + (steep ? a : n), r = x + (steep ? b : last), t = steep ? n : a, u = steep ? last : b;
        o.rect[0] = l; o.rect[2] = r + 1; o.rect[1] = up ? y - u : y + t; o.rect[3] = (up ? y - t : y + u) + 1;
        if (o.rect[0] < 0) o.rect[0] = 0;
        if (o.rect[1] < 0) o.rect[1] = 0;
        draw(c, o, NULL);
    }
}

/* ---- a call of the SGL ---- */
static void copy(uint32_t src, int src_w, const m_call &to, int sx, int sy, int dx, int dy, int w, int h)      /* from one target to another */
{
    m_call c = to; Op o = {};
    c.src = src; c.src_w = src_w;
    o.kind = COPY; o.fetch = TARGET; o.src = in_view(src) ? view_place(src) : src; o.pitch = src_w; o.step[0] = o.step[1] = 65536; o.at[0] = sx << 16; o.at[1] = sy << 16;
    o.rect[0] = dx; o.rect[1] = dy; o.rect[2] = dx + w; o.rect[3] = dy + h;
    draw(c, o, &c);
}
static m_call scratch(int view = 0) { m_call c = {}; c.dst = view ? uint32_t(VIEW_SCRATCH) : g_begin.scratch; c.dst_w = g_begin.w; c.dst_h = g_begin.h; return c; }

static void fill(const m_call &c, Op &o)
{
    int x0 = c.dx, y0 = c.dy, w = c.w, h = c.h;
    if (c.clip) {
        const int x1 = low(x0 + w, c.cx + c.cw), y1 = low(y0 + h, c.cy + c.ch);
        x0 = high(x0, c.cx); y0 = high(y0, c.cy); w = x1 - x0; h = y1 - y0;
        if (w <= 0 || h <= 0) return;
    } else {                                            /* what the original does with an empty one */
        if (h <= 0) h = 1;
        if (w < 1 && o.kind == FILL_ADD) {
            for (int i = 0; i < h; i++) { const int x = x0 + i * (1 - w); o.rect[0] = x; o.rect[1] = y0 + i; o.rect[2] = x + 1; o.rect[3] = y0 + i + 1; draw(c, o, NULL); }
            return;
        }
        if (w <= 0) return;
    }
    o.rect[0] = x0; o.rect[1] = y0; o.rect[2] = x0 + w; o.rect[3] = y0 + h;
    if (o.kind == FILL_MUL && w > 4 && !in_view(c.dst)) {                  /* quirk 119: some pixels change places, so it is drawn from a copy */
        m_call s = scratch();
        if (w > s.dst_w || h > s.dst_h || !cut(&o, c)) { card.skipped++; return; }
        copy(c.dst, c.dst_w, s, x0, y0, 0, 0, w, h);
        o.kind = TINT; o.fetch = SWAPPED; o.src = s.dst; o.pitch = s.dst_w;
        o.at[0] = (c.odd & ODD_START ? 1 : 0) + x0 + (c.odd & ODD_PITCH ? y0 : 0); o.at[1] = c.odd & ODD_PITCH ? 1 : 0;
        s.src = s.dst; s.src_w = s.dst_w;
        draw(c, o, &s);
        return;
    }
    draw(c, o, NULL);
}
/* the calls of this frame, for the line in the log after a difference */
static struct { uint8_t entry; uint32_t dst, caller; int x, y, w, h; } g_last[4096]; static uint32_t g_told;
void card_tell(void (*log)(const char *, ...))
{
    const int *b = card.bad; int n = 0;
    for (uint32_t i = g_told > 4096 ? g_told - 4096 : 0; i < g_told && n < 16; i++) {
        const auto &l = g_last[i & 4095];
        if (l.x < b[2] + 1 && l.y < b[3] + 1 && l.x + l.w > b[0] && l.y + l.h > b[1]) n++, log("mirror:   entry %d into %x from %x: %d,%d %d x %d", l.entry, l.dst, l.caller, l.x, l.y, l.w, l.h);
    }
}
/* the same call with the game's pictures enlarged, or the ground; 0 = as ever */
static int call_fine(const m_call &c, const Op &o, const m_call *source)
{
    static fine_op part[256]; const int scale = scale_at(c.dst), on_screen = !in_view(c.dst) && c.dst_w == g_begin.w && c.dst_h == g_begin.h && c.dst != g_begin.scratch;
    if (!g_begin.fine || g_fine <= 0 || scale < 2) return 0;
    const int x0 = o.rect[0], y0 = o.rect[1], x1 = low(o.rect[2], c.dst_w), y1 = low(o.rect[3], c.dst_h); int n = 0;
    if (x0 < 0 || y0 < 0 || x0 >= x1 || y0 >= y1) return 0;
    if (source) {
        if (!g_ground.w || c.src != g_ground.at || c.entry != E_COPY) return 0;
        for (int i = 0; i < g_areas; i++) if (g_area[i].written && (g_area[i].at == g_ground.bare || g_area[i].at == g_ground.light)) { flush(); break; }     /* draw() knows of the ground itself only */
        n = fine_ground_copy(o.at[0] >> 16, o.at[1] >> 16, x0, y0, x1, y1, scale, on_screen, part, 256);
    } else if (c.entry < E_SMOOTH && !c.mode) n = fine_call(&c, o.fetch == MASKED ? int(KEY) : o.kind == KEY || o.kind == BLEND || o.kind == COPY ? int(o.kind) : 3, scale, on_screen, x0, y0, x1, y1, part, 256);
    for (int i = 0; i < n; i++) {
        const fine_op &f = part[i]; Op p = o;
        p.rect[0] = f.x0; p.rect[1] = f.y0; p.rect[2] = f.x1; p.rect[3] = f.y1; p.at[0] += (f.x0 - x0) * p.step[0]; p.at[1] += (f.y0 - y0) * p.step[1];
        memcpy(p.bounds, f.bounds, sizeof p.bounds); memcpy(p.fine, f.fine, sizeof p.fine);
        if (source) p.fetch = GROUND, p.palette = g_ground.bare, p.mask = g_ground.light, p.key = g_ground.h;
        draw(c, p, source);
    }
    return n;
}
static void call(const m_call &c)
{
    if (g_ground.w && c.dst == g_ground.at && !g_mark) {         /* the ground once more: without its light, and the light */
        const m_ground g = g_ground; m_call t = c;
        g_ground.w = 0; call(c); g_ground = g;
        if (c.entry == E_SMOOTH_MUL2) t.entry = E_SMOOTH, t.dst = g.light; else t.dst = g.bare, g_mark = fine_tile(&c) + 1;
        call(t);
        g_mark = 0;
        return;
    }
    if (c.dst != g_begin.screen) g_last[g_told++ & 4095] = { c.entry, c.dst, c.caller, c.entry == E_LINE ? low(c.sx, c.sw) : c.dx, c.entry == E_LINE ? low(c.sy, c.sh) : c.dy,
        c.entry == E_LINE ? abs(c.sw - c.sx) + 1 : c.w, c.entry == E_LINE ? abs(c.sh - c.sy) + 1 : c.h };
    static const uint8_t kinds[21] = { KEY, BLEND, BLEND, BLEND, KEY, BLEND, BLEND, BLEND, ADD_COLOUR, ADD, ADD_COLOUR, ADD, COPY, COPY, MUL_COLOUR, MUL, MUL2, MUL_COLOUR, MUL, BLEND, BLEND };
    static const uint8_t smooth_kinds[3] = { COPY, MUL, MUL2 };
    Op o = {};
    card.calls++;
    o.colour = c.colour; o.key = c.key & 0xffffff; o.last[0] = c.last_column; o.last[1] = c.last_row; o.step[0] = o.step[1] = 65536;
    if (c.entry >= E_FILL) {
        o.kind = c.mode == 2 ? FILL_MUL : c.mode == 3 ? FILL_ADD : FILL;
        if (c.entry == E_LINE) line(c, o); else fill(c, o);
        return;
    }
    if (c.w <= 0 || c.h <= 0) return;
    const int stretch = c.entry >= E_STRETCH, smooth = c.entry >= E_SMOOTH;
    o.kind = smooth ? smooth_kinds[c.entry - E_SMOOTH] : kinds[stretch ? c.entry - E_STRETCH : c.entry];
    int x0 = c.dx, y0 = c.dy, x1 = c.dx + c.w, y1 = c.dy + c.h, skip_x = 0, skip_y = 0;
    if (c.clip) {
        if (x0 < c.cx) skip_x = c.cx - x0, x0 = c.cx;
        if (y0 < c.cy) skip_y = c.cy - y0, y0 = c.cy;
        x1 = low(x1, c.cx + c.cw); y1 = low(y1, c.cy + c.ch);
    }
    if (x0 >= x1 || y0 >= y1) return;
    if (stretch) o.step[0] = int((uint32_t(c.sw) << 16) / uint32_t(c.w)), o.step[1] = int((uint32_t(c.sh) << 16) / uint32_t(c.h));
    uint32_t src = c.src, src_w = c.src_w; int sx = c.sx, sy = c.sy;
    m_call s = c;
    if (c.from == FROM_TARGET && c.src == c.dst) {      /* into itself (the town scrolls): by way of the scratch target */
        const int w = stretch ? c.sw : c.w, h = stretch ? c.sh : c.h;
        const m_call t = scratch();
        if (in_view(c.dst)) { card.skipped++; return; }
        int fx = high(sx, 0), fy = high(sy, 0), tx = low(sx + w + 1, c.src_w), ty = low(sy + h + 1, c.dst_h);
        if (tx - fx > t.dst_w || ty - fy > t.dst_h || t.dst == c.dst) { card.skipped++; return; }
        copy(c.src, c.src_w, t, fx, fy, 0, 0, tx - fx, ty - fy);
        src = s.src = t.dst; src_w = s.src_w = t.dst_w; sx -= fx; sy -= fy; o.last[0] -= fx; o.last[1] -= fy;
    }
    o.at[0] = int(uint32_t(o.step[0]) * skip_x + (uint32_t(sx) << 16) + (stretch ? uint32_t(o.step[0]) >> 1 : 0));
    o.at[1] = int(uint32_t(o.step[1]) * skip_y + (uint32_t(sy) << 16) + (stretch ? uint32_t(o.step[1]) >> 1 : 0));
    if (smooth) for (int i = 0; i < 2; i++) o.at[i] = int(uint32_t(o.at[i]) >> 1), o.step[i] >>= 1;
    o.rect[0] = x0; o.rect[1] = y0; o.rect[2] = x1; o.rect[3] = y1;
    o.src = src; o.pitch = src_w; o.palette = c.palette; o.mask = c.mask;
    if (c.from == FROM_TARGET) {
        o.fetch = smooth ? SMOOTH_TARGET : TARGET;
        if (!call_fine(c, o, &s)) draw(c, o, &s);
    } else {
        if (!stretch && c.mode && c.mode <= FONTS && g_letters[c.mode - 1].there) o.glyphs = g_letters[c.mode - 1].at + 1, o.white = g_letters[c.mode - 1].white;
        o.fetch = smooth ? SMOOTH : c.entry == E_PAL_MASK || c.entry == E_PAL_MASK_578 ? MASKED : c.palette ? INDEXED : PIXELS;
        if (!call_fine(c, o, NULL)) draw(c, o, NULL);
    }
}

static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static void world(const m_world &w)
{
    m_call c = {}; Op o = {};
    c.dst = w.dst; c.dst_w = w.dst_w; c.dst_h = w.dst_h; c.src = w.src; c.src_w = w.src_w;
    o.kind = COPY; o.fetch = w.over ? LAYER : WORLD; o.palette = w.over; o.src = w.src; o.pitch = w.src_w; o.mask = w.filter;
    o.rect[0] = w.x; o.rect[1] = w.y; o.rect[2] = w.x + w.w; o.rect[3] = w.y + w.h;
    o.at[0] = int(bits(w.cx)); o.at[1] = int(bits(w.cy)); o.step[0] = o.step[1] = int(bits(w.step));
    o.colour = w.x0; o.key = w.y0; o.last[0] = w.x1 - 1; o.last[1] = w.y1 - 1;
    if (in_view(w.src)) o.white = g_view.scale, o.src = view_place(w.src), o.palette = w.over ? view_place(w.over) : 0;
    draw(c, o, &c);
}

/* The blocks are drawn into the scratch target, one behind the other, and only then put where they belong: so all of them read the ground as it was, and no seam between two can be seen */
static void ripples(const m_ripples &r)
{
    const int16_t *b = (const int16_t *)(&r + 1); const int across = g_begin.w / 8, count = low(r.count, across * (g_begin.h / 8));      /* the game has 4,000 at most, 800 x 600 room for 7,500 */
    const int view = in_view(r.dst);
    m_call s = scratch(view), c = {};
    s.src = c.dst = r.dst; s.src_w = c.dst_w = r.dst_w; c.dst_h = r.dst_h;
    for (int i = 0; i < count; i++) {
        Op o = {}; const int x = i % across * 8, y = i / across * 8;
        o.kind = COPY; o.fetch = RIPPLE; o.src = view ? view_place(r.dst) : r.dst; o.white = view ? g_view.scale : 0; o.pitch = r.dst_w; o.mask = r.heights + 81 * i; o.at[0] = b[2 * i]; o.at[1] = b[2 * i + 1];
        o.rect[0] = x; o.rect[1] = y; o.rect[2] = x + 8; o.rect[3] = y + 8;
        o.colour = r.x0; o.key = r.y0; o.last[0] = r.x1 - 1; o.last[1] = r.y1 - 1;
        draw(s, o, &s);
    }
    for (int i = 0; i < count; i++) {
        const int x = b[2 * i], y = b[2 * i + 1], x0 = high(x, r.x0), y0 = high(y, r.y0), x1 = low(x + 8, r.x1), y1 = low(y + 8, r.y1);
        if (x0 < x1 && y0 < y1) copy(s.dst, s.dst_w, c, i % across * 8 + x0 - x, i / across * 8 + y0 - y, x0, y0, x1 - x0, y1 - y0);
    }
}

/* ---- the finished picture ---- */
static void show(int plain = 0)                        /* plain: that of scale 1 */
{
    const uint32_t scale = g_begin.scale;
    if (card.w != int(g_begin.w) || card.h != int(g_begin.h) || card.scale != int(scale) || !t_picture) {
        drop(u_picture); drop(v_picture); drop(t_picture);
        D3D11_TEXTURE2D_DESC t = {};
        t.Width = g_begin.w * scale; t.Height = g_begin.h * scale; t.MipLevels = t.ArraySize = 1; t.Format = DXGI_FORMAT_R8G8B8A8_UNORM; t.SampleDesc.Count = 1; t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        HRESULT hr = dev->CreateTexture2D(&t, NULL, &t_picture);
        if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(t_picture, NULL, &v_picture);
        if (SUCCEEDED(hr)) hr = dev->CreateUnorderedAccessView(t_picture, NULL, &u_picture);
        if (FAILED(hr)) { g_hr = hr; return; }
        card.w = g_begin.w; card.h = g_begin.h; card.scale = scale; g_fresh_all = 1;
    }
    ID3D11ShaderResourceView *no = NULL;
    ctx->PSSetShaderResources(0, 1, &no);
    numbers n = all(scale);
    if (card.different) n.screen = n.reference;         /* the CPU's picture */
    if (card.different || plain) n.from = 1;
    const uint32_t across = (g_begin.w + 15) / 16; uint32_t count = 0;
    if (card.different || plain) g_fresh_all = 2;       /* this one, and the next, which takes all of it back */
    for (uint32_t i = 0; i < g_fresh_n; i++) if (g_fresh[i]) g->list[count++] = i % across | i / across << 16;
    ID3D11UnorderedAccessView *u = n.from == 1 ? u_targets : u_large;
    time_begin(); time_mark(T_SMALL); time_mark(T_LARGE); time_mark(T_VIEW);
    if (g_fresh_all) run(cs_show, n, u, u_picture, NULL, NULL, groups(g_begin.w * scale), groups(g_begin.h * scale));
    else if (count) put(b_lists, 0, g->list, count * 4), ctx->CSSetShaderResources(0, 5, v_in), run(cs_show_tiles, n, u, u_picture, NULL, NULL, count, scale * scale);
    time_mark(T_SHOW); time_end();
    if (g_fresh_all) g_fresh_all--;
    memset(g_fresh, 0, g_fresh_n);
}
void card_plain(int on) { if (g_begin.targets && t_picture) show(on); }
static void check(uint32_t scale)                               /* waits for the card: a millisecond or two of the thread that shows pictures */
{
    static const uint32_t start[8] = { 0, ~0u, ~0u, 0, 0 };
    static int every = -1;                              /* a test: OM_TEST_WRONG=N spoils a pixel before each Nth comparison */
    if (every < 0) { char e[16]; every = GetEnvironmentVariableA("OM_TEST_WRONG", e, sizeof e) ? atoi(e) : 0; }
    if (every && card.compared % every == uint32_t(every) - 1) { const uint32_t p = 0x123456; put(b_targets, (g_begin.screen + g_begin.w * 100 + 100) * 4, &p, 4); }
    ctx->UpdateSubresource(b_result, 0, NULL, start, 0, 0);
    run(cs_check, all(scale), scale == 1 ? u_targets : u_large, NULL, u_result, scale == 1 ? NULL : u_targets, groups(g_begin.w * scale), groups(g_begin.h * scale));
    ctx->CopyResource(b_back, b_result);
    D3D11_MAPPED_SUBRESOURCE m;
    HRESULT hr = ctx->Map(b_back, 0, D3D11_MAP_READ, 0, &m);
    if (FAILED(hr)) { g_hr = hr; return; }
    const uint32_t *r = (const uint32_t *)m.pData;
    card.compared++; card.bad_pixels = r[0];
    if (r[0]) card.wrong++, card.different = 1, card.bad[0] = r[1], card.bad[1] = r[2], card.bad[2] = r[3], card.bad[3] = r[4];
    ctx->Unmap(b_back, 0);
}

long card_draw(const uint8_t *p, uint32_t bytes)
{
    g_hr = S_OK;
    for (const uint8_t *end = p + bytes; p < end && SUCCEEDED(g_hr); ) {
        if (*p == M_BEGIN) {
            const m_begin b = *(const m_begin *)p;
            g_ops = g_links = g_slots = 0; g_areas = 0;
            if (b.fine) open_fine();
            if (!make_room(b.targets, b.large, b.scale, b.view)) return S_OK;                             /* the rest of the packet is for nobody */
            memset(g_letters, 0, sizeof g_letters); g_letters_end = 0; card.fonts = b.epoch << 8;
            g_begin = b; card.different = 0; card.serial = 0; g_view = {}; g_ground = {}; fine_begin();
            g_fresh_n = ((b.w + 15) / 16) * ((b.h + 15) / 16); g_fresh = (uint8_t *)realloc(g_fresh, g_fresh_n); g_fresh_all = 1;
            if (!g_fresh) return E_OUTOFMEMORY;
            p += sizeof b;
        } else if (!g_begin.targets) return E_UNEXPECTED;
        else if (*p == M_STORE) {
            const m_store *s = (const m_store *)p;
            if (s->flush) flush();
            put(b_store, s->at, s + 1, s->bytes);
            if (g_begin.fine) fine_store(s->at, (const uint8_t *)(s + 1), s->bytes);
            p += sizeof *s + s->bytes;
        } else if (*p == M_TARGET) {
            const m_store *s = (const m_store *)p;
            flush();
            put(b_targets, s->at * 4, s + 1, s->bytes);
            if (s->at < g_begin.screen + g_begin.w * g_begin.h) g_fresh_all |= 1;
            if (g_begin.scale > 1 && s->w && s->at < g_begin.large && (s->at < g_begin.reference || s->at >= g_begin.reference + g_begin.w * g_begin.h)) {
                const uint32_t rows = s->bytes / 4 / s->w;
                run(cs_enlarge, { 0, 0, s->w, rows, g_begin.scale, 1, s->at, 0 }, u_large, NULL, NULL, u_targets, groups(s->w * g_begin.scale), groups(rows * g_begin.scale));
            }
            p += sizeof *s + s->bytes;
        } else if (*p == M_WORLD) { world(*(const m_world *)p); p += sizeof(m_world); }
        else if (*p == M_RIPPLES) { const m_ripples *r = (const m_ripples *)p; ripples(*r); p += sizeof *r + r->count * 4; }
        else if (*p == M_PICTURE) { fine_picture((const m_picture *)p); p += sizeof(m_picture); }
        else if (*p == M_VIEW) { flush(); g_view = *(const m_view *)p; p += sizeof(m_view); }
        else if (*p == M_GROUND) { g_ground = *(const m_ground *)p; fine_ground(&g_ground); p += sizeof(m_ground); }
        else if (*p == M_CALL) { g_half = 1; call(*(const m_call *)p); p += sizeof(m_call); }
        else if (*p == M_FONT) {
            const m_font *f = (const m_font *)p;
            if (f->font < FONTS) g_letters[f->font].known = 1, g_letters[f->font].white = f->cell_h < 40, font_want(f, g_begin.scale), letters();
            p += sizeof *f + f->bytes;
        } else if (*p == M_CHECK) { flush(); check(1); if (g_begin.scale > 1 && ((const m_frame *)p)->large && !card.different) check(g_begin.scale); p += sizeof(m_frame); }
        else if (*p == M_FRAME) { g_half = 0; g_took_n++; flush(); if (g_begin.fine) fine_frame(); letters(); show(); if (!card.different) g_told = 0; card.frames++; card.serial = ((const m_frame *)p)->serial; p += sizeof(m_frame); }
        else return E_UNEXPECTED;
    }
    return g_hr;
}
