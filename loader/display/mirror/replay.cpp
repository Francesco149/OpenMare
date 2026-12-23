// replay.cpp: draws a stream of record.c with Direct3D 11 (mirror.hlsl) and compares every frame with the picture the SGL made on the CPU.
//   replay.exe STREAM [warp|hardware]      mirror.hlsl beside it. Exit 0 = every pixel of every frame is equal.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>
#include <algorithm>
#include "stream.h"
#undef min
#undef max
using std::vector; using std::min; using std::max;

struct Op { uint32_t kind, fetch, src, pitch; int32_t rect[4], at[2], step[2]; uint32_t colour, key, palette, mask; int32_t last[2]; uint32_t unused[2]; };
struct Tile { uint32_t target, pitch; int32_t x, y, w, h; uint32_t first, count; };
enum { KEY, BLEND, COPY, ADD, ADD_COLOUR, MUL, MUL_COLOUR, MUL2, FILL, FILL_ADD, FILL_MUL };
enum { PIXELS, INDEXED, MASKED, TARGET, SMOOTH };
struct Picture { uint32_t at, w, h, bpp; };
struct Target { uint32_t at, w, h; int written, read; };

static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static const uint32_t STORE = 96 << 20, TARGETS = 64 << 20;
static const uint32_t SCREEN = 1, SCRATCH = 2;
static ID3D11Buffer *store_b, *targets_b, *back_b, *constants;
static ID3D11ShaderResourceView *store_v; static ID3D11UnorderedAccessView *targets_v;
static uint32_t store_end, targets_end;
static std::map<uint32_t, Picture> pictures;
static std::map<uint32_t, uint32_t> palettes;
static std::map<uint32_t, Target> targets;
static vector<Op> ops;
struct Bin { uint32_t target; vector<vector<uint32_t>> tiles; };
static std::map<uint32_t, vector<vector<uint32_t>>> bins;
static struct { uint64_t ops, dispatches, tiles, entries, texture_bytes, op_bytes, skipped; double gpu_ms; } S;

#define CHECK(x) do { HRESULT r_ = (x); if (FAILED(r_)) { printf("line %d: %08lx\n", __LINE__, (unsigned long)r_); exit(2); } } while (0)
static ID3D11Buffer *buffer(uint32_t bytes, UINT bind, UINT misc, UINT stride, const void *data, D3D11_USAGE u = D3D11_USAGE_DEFAULT, UINT cpu = 0)
{
    D3D11_BUFFER_DESC d = { bytes, u, bind, cpu, misc, stride }; D3D11_SUBRESOURCE_DATA s = { data, 0, 0 };
    ID3D11Buffer *b; CHECK(dev->CreateBuffer(&d, data ? &s : nullptr, &b)); return b;
}
static void update(ID3D11Buffer *b, uint32_t at, const void *p, uint32_t n)
{
    D3D11_BOX x = { at, 0, 0, at + n, 1, 1 };
    ctx->UpdateSubresource(b, 0, &x, p, 0, 0);
}
static uint32_t keep(const void *p, uint32_t n)              // puts bytes into the store
{
    n = (n + 3) & ~3u;
    if (store_end + n > STORE) { printf("the store is full\n"); exit(2); }
    vector<uint8_t> v((const uint8_t *)p, (const uint8_t *)p + n);
    update(store_b, store_end, v.data(), n);
    S.texture_bytes += n; store_end += n;
    return store_end - n;
}
static Target &target(uint32_t id, uint32_t w, uint32_t h)
{
    auto i = targets.find(id);
    if (i != targets.end()) return i->second;
    if (targets_end + w * h * 4 > TARGETS) { printf("no room for targets\n"); exit(2); }
    Target t = { targets_end, w, h, 0, 0 }; targets_end += w * h * 4;
    return targets[id] = t;
}
static void flush()
{
    vector<Tile> tiles; vector<uint32_t> lists;
    for (auto &b : bins) {
        Target &t = targets[b.first]; const uint32_t across = (t.w + 15) / 16;
        for (uint32_t i = 0; i < b.second.size(); i++) if (!b.second[i].empty()) {
            tiles.push_back({ t.at / 4, t.w, int(i % across * 16), int(i / across * 16), int(t.w), int(t.h), uint32_t(lists.size()), uint32_t(b.second[i].size()) });
            lists.insert(lists.end(), b.second[i].begin(), b.second[i].end());
        }
    }
    bins.clear();
    for (auto &t : targets) t.second.written = t.second.read = 0;
    if (tiles.empty()) { ops.clear(); return; }
    const uint32_t across = 256, down = (uint32_t(tiles.size()) + across - 1) / across;
    S.dispatches++; S.tiles += tiles.size(); S.entries += lists.size(); S.op_bytes += ops.size() * sizeof(Op) + tiles.size() * sizeof(Tile) + lists.size() * 4;
    tiles.resize(across * down, Tile{});
    ID3D11Buffer *b[3] = { buffer(ops.size() * sizeof(Op), D3D11_BIND_SHADER_RESOURCE, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, sizeof(Op), ops.data()),
                           buffer(tiles.size() * sizeof(Tile), D3D11_BIND_SHADER_RESOURCE, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, sizeof(Tile), tiles.data()),
                           buffer(lists.size() * 4, D3D11_BIND_SHADER_RESOURCE, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4, lists.data()) };
    ID3D11ShaderResourceView *v[4]; v[3] = store_v;
    for (int i = 0; i < 3; i++) CHECK(dev->CreateShaderResourceView(b[i], nullptr, &v[i]));
    const uint32_t c[4] = { 0, across, 0, 0 };
    ctx->UpdateSubresource(constants, 0, nullptr, c, 0, 0);
    ctx->CSSetShaderResources(0, 4, v); ctx->CSSetUnorderedAccessViews(0, 1, &targets_v, nullptr); ctx->CSSetConstantBuffers(0, 1, &constants);
    ctx->Dispatch(across, down, 1);
    for (int i = 0; i < 3; i++) v[i]->Release(), b[i]->Release();
    ops.clear();
}
static void draw(uint32_t to, const Op &o)
{
    Target &t = targets[to];
    const int x0 = max(o.rect[0], 0), y0 = max(o.rect[1], 0), x1 = min(o.rect[2], int(t.w)), y1 = min(o.rect[3], int(t.h));
    if (x0 >= x1 || y0 >= y1) return;
    auto &v = bins[to]; const uint32_t across = (t.w + 15) / 16;
    if (v.empty()) v.resize(across * ((t.h + 15) / 16));
    for (int y = y0 / 16; y <= (y1 - 1) / 16; y++) for (int x = x0 / 16; x <= (x1 - 1) / 16; x++) v[y * across + x].push_back(ops.size());
    ops.push_back(o); t.written = 1; S.ops++;
}
static void copy(uint32_t from, uint32_t to, int sx, int sy, int dx, int dy, int w, int h)
{
    if (targets[from].written || targets[to].read) flush();
    Op o = {}; o.kind = COPY; o.fetch = TARGET; o.src = targets[from].at / 4; o.pitch = targets[from].w;
    o.rect[0] = dx, o.rect[1] = dy, o.rect[2] = dx + w, o.rect[3] = dy + h; o.at[0] = sx << 16, o.at[1] = sy << 16; o.step[0] = o.step[1] = 65536;
    targets[from].read = 1; draw(to, o);
}

// The pixels of a line as rectangles, one per run. The game walks from the left, the minor axis in a fraction of 32 bits that begins at one half with clipping and
// at 0 without (sgl_fill.c); pixel n lies at (n * step + start) >> 32.
static void line(const s_op &s, Op o)
{
    int x0 = s.sx, y0 = s.sy, x1 = s.sw, y1 = s.sh;
    if (x0 > x1) std::swap(x0, x1), std::swap(y0, y1);
    const int dx = x1 - x0, dy = abs(y1 - y0), up = y1 < y0 ? -1 : 1, steep = dy > dx, length = max(dx, dy), minor = min(dx, dy);
    const uint64_t step = minor == length ? 0 : (uint64_t(minor) << 32) / uint32_t(length), start = s.clip ? 0x80000000u : 0;
    auto put = [&](int first, int last, int side) {
        int l = x0 + (steep ? side : first), r = x0 + (steep ? side : last) + 1, t = y0 + up * (steep ? first : side), b = y0 + up * (steep ? last : side);
        if (t > b) std::swap(t, b);
        b++;
        if (s.clip) l = max(l, s.cx), t = max(t, s.cy), r = min(r, s.cx + s.cw), b = min(b, s.cy + s.ch);
        o.rect[0] = l, o.rect[1] = t, o.rect[2] = r, o.rect[3] = b;
        if (l < r && t < b) draw(s.dst, o);
    };
    for (int n = 0, first = 0; n <= length; n++) {
        const auto side = [&](int k) { return minor == length ? k : int((k * step + start) >> 32); };
        if (n == length || side(n + 1) != side(n)) put(first, n, side(n)), first = n + 1;
    }
}
static void call(const s_op &s)
{
    static const uint8_t kinds[21] = { KEY, BLEND, BLEND, BLEND, KEY, BLEND, BLEND, BLEND, ADD_COLOUR, ADD, ADD_COLOUR, ADD, COPY, COPY, MUL_COLOUR, MUL, MUL2, MUL_COLOUR, MUL, BLEND, BLEND };
    Op o = {}; o.colour = s.colour; o.key = s.key & 0xffffff; o.last[0] = s.last_column, o.last[1] = s.last_row; o.step[0] = o.step[1] = 65536;
    if (targets[s.dst].read) flush();
    if (s.entry >= E_FILL) {
        o.kind = s.mode == 2 ? FILL_MUL : s.mode == 3 ? FILL_ADD : FILL;
        if (s.entry == E_LINE) { line(s, o); return; }
        if (o.kind == FILL_MUL) S.skipped++;                 // two pixels of every four change places (quirk 119): not done here
        int x0 = s.dx, y0 = s.dy, x1 = s.dx + s.w, y1 = s.dy + s.h;
        if (s.clip) x0 = max(x0, s.cx), y0 = max(y0, s.cy), x1 = min(x1, s.cx + s.cw), y1 = min(y1, s.cy + s.ch);
        o.rect[0] = x0, o.rect[1] = y0, o.rect[2] = x1, o.rect[3] = y1;
        if (x0 < x1 && y0 < y1) draw(s.dst, o);
        return;
    }
    if (s.w <= 0 || s.h <= 0) return;
    const bool stretch = s.entry >= E_STRETCH, smooth = s.entry >= E_SMOOTH;
    static const uint8_t smooth_kinds[3] = { COPY, MUL, MUL2 };
    o.kind = smooth ? smooth_kinds[s.entry - E_SMOOTH] : kinds[stretch ? s.entry - E_STRETCH : s.entry];
    int x0 = s.dx, y0 = s.dy, x1 = s.dx + s.w, y1 = s.dy + s.h, skip_x = 0, skip_y = 0;
    if (s.clip) {
        if (x0 < s.cx) skip_x = s.cx - x0, x0 = s.cx;
        if (y0 < s.cy) skip_y = s.cy - y0, y0 = s.cy;
        x1 = min(x1, s.cx + s.cw), y1 = min(y1, s.cy + s.ch);
    }
    if (x0 >= x1 || y0 >= y1) return;
    if (stretch) o.step[0] = int((uint32_t(s.sw) << 16) / uint32_t(s.w)), o.step[1] = int((uint32_t(s.sh) << 16) / uint32_t(s.h));
    o.at[0] = o.step[0] * skip_x + (s.sx << 16) + (stretch ? o.step[0] >> 1 : 0);
    o.at[1] = o.step[1] * skip_y + (s.sy << 16) + (stretch ? o.step[1] >> 1 : 0);
    if (smooth) for (int i = 0; i < 2; i++) o.at[i] = int(uint32_t(o.at[i]) >> 1), o.step[i] >>= 1;
    o.rect[0] = x0, o.rect[1] = y0, o.rect[2] = x1, o.rect[3] = y1;
    auto t = targets.find(s.src);
    if (t != targets.end()) {
        if (t->second.written) flush();
        t->second.read = 1; o.fetch = TARGET; o.src = t->second.at / 4; o.pitch = t->second.w;
        if (smooth || s.palette) { printf("a target as a source of entry %u\n", s.entry); S.skipped++; return; }
    } else {
        const Picture &p = pictures.at(s.src);
        o.src = p.at; o.pitch = p.w; o.fetch = smooth ? SMOOTH : s.mask ? MASKED : s.palette ? INDEXED : PIXELS;
        if (p.bpp == 1 && p.w % 4) o.pitch = p.w;
        if (s.palette) o.palette = palettes.at(s.palette);
        if (s.mask) o.mask = pictures.at(s.mask).at;
    }
    draw(s.dst, o);
}
static vector<uint32_t> read_back(uint32_t id)
{
    flush();
    Target &t = targets[id]; D3D11_BOX b = { t.at, 0, 0, t.at + t.w * t.h * 4, 1, 1 };
    ctx->CopySubresourceRegion(back_b, 0, 0, 0, 0, targets_b, 0, &b);
    D3D11_MAPPED_SUBRESOURCE m; CHECK(ctx->Map(back_b, 0, D3D11_MAP_READ, 0, &m));
    vector<uint32_t> v((uint32_t *)m.pData, (uint32_t *)m.pData + t.w * t.h); ctx->Unmap(back_b, 0);
    return v;
}
static uint64_t total, wrong, by_entry[E_COUNT];
static vector<s_op> frame_ops;
static void compare(const char *what, uint32_t frame, uint32_t id, const uint32_t *want)
{
    Target &t = targets[id]; vector<uint32_t> got = read_back(id);
    uint32_t n = 0, colour = 0, most = 0; int x0 = t.w, y0 = t.h, x1 = -1, y1 = -1, fx = -1, fy = -1;
    for (uint32_t i = 0; i < t.w * t.h; i++) if (got[i] != want[i]) {
        const int x = i % t.w, y = i / t.w; n++;
        if ((got[i] ^ want[i]) & 0xffffff) { colour++; if (fx < 0) fx = x, fy = y; }
        for (int k = 0; k < 24; k += 8) most = max(most, uint32_t(abs(int(got[i] >> k & 255) - int(want[i] >> k & 255))));
        x0 = min(x0, x), y0 = min(y0, y), x1 = max(x1, x), y1 = max(y1, y);
    }
    total += t.w * t.h; wrong += n;
    if (!n) return;
    printf("frame %u %s %ux%u: %u pixels differ (%u in colour, by up to %u) in %d,%d..%d,%d\n", frame, what, t.w, t.h, n, colour, most, x0, y0, x1, y1);
    if (fx < 0) return;
    printf("  first at %d,%d: %08x, the SGL %08x; calls there:", fx, fy, got[fy * t.w + fx], want[fy * t.w + fx]);
    for (auto &o : frame_ops) if (o.dst == id && fx >= o.dx && fx < o.dx + o.w && fy >= o.dy && fy < o.dy + o.h && (!o.clip || (fx >= o.cx && fx < o.cx + o.cw && fy >= o.cy && fy < o.cy + o.ch))) printf(" %u@%x", o.entry, o.caller);
    printf("\n");
}

int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : nullptr;
    if (!f) { printf("replay.exe STREAM [warp|hardware]\n"); return 2; }
    const D3D_DRIVER_TYPE type = argc > 2 && !strcmp(argv[2], "hardware") ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
    const D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0;
    HRESULT r = D3D11CreateDevice(nullptr, type, nullptr, 0, &want, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    if (FAILED(r)) { printf("no device: %08lx, trying hardware\n", (unsigned long)r); CHECK(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &want, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx)); }
    char path[MAX_PATH]; GetModuleFileNameA(nullptr, path, MAX_PATH); strcpy(strrchr(path, '\\') + 1, "mirror.hlsl");
    static char src[65536]; FILE *h = fopen(path, "rb"); if (!h) { printf("no mirror.hlsl\n"); return 2; }
    const size_t n = fread(src, 1, sizeof src, h); fclose(h);
    ID3DBlob *code, *err = nullptr;
    if (FAILED(D3DCompile(src, n, nullptr, nullptr, nullptr, "cs", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) { printf("%s\n", err ? (char *)err->GetBufferPointer() : "?"); return 2; }
    ID3D11ComputeShader *cs; CHECK(dev->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &cs)); ctx->CSSetShader(cs, nullptr, 0);
    store_b = buffer(STORE, D3D11_BIND_SHADER_RESOURCE, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0, nullptr);
    targets_b = buffer(TARGETS, D3D11_BIND_UNORDERED_ACCESS, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4, nullptr);
    back_b = buffer(32 << 20, 0, 0, 0, nullptr, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
    constants = buffer(16, D3D11_BIND_CONSTANT_BUFFER, 0, 0, nullptr);
    D3D11_SHADER_RESOURCE_VIEW_DESC sd = {}; sd.Format = DXGI_FORMAT_R32_TYPELESS; sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX; sd.BufferEx.NumElements = STORE / 4; sd.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
    CHECK(dev->CreateShaderResourceView(store_b, &sd, &store_v));
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {}; ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; ud.Buffer.NumElements = TARGETS / 4;
    CHECK(dev->CreateUnorderedAccessView(targets_b, &ud, &targets_v));

    uint32_t head[2], frame = 0, frames = 0, secondary = 0; vector<uint8_t> b; vector<uint32_t> screen, second; uint64_t uploads = 0;
    while (fread(head, 4, 2, f) == 2) {
        b.resize(head[1] + 4);
        if (fread(b.data(), 1, head[1], f) != head[1]) break;
        const uint8_t *p = b.data();
        if (head[0] == T_FRAME) {
            if (frames && !screen.empty()) compare("screen", frame, SCREEN, screen.data());
            frame = ((s_frame *)p)->frame; frames++; frame_ops.clear();
        } else if (head[0] == T_PIXELS) {
            const s_pixels s = *(s_pixels *)p; if (targets.count(s.id)) { flush(); targets.erase(s.id); if (s.id == secondary) secondary = 0; }
            const uint32_t at = keep(p + sizeof s, s.w * s.h * s.bpp);
            pictures[s.id] = { at, s.w, s.h, s.bpp };
        } else if (head[0] == T_PALETTE) palettes[*(uint32_t *)p] = keep(p + 4, 1024);
        else if (head[0] == T_OP) {
            const s_op &s = *(s_op *)p;
            if (!targets.count(s.dst)) {                       // its content from before is in the store: copied in
                const Picture q = pictures.at(s.dst); target(s.dst, q.w, q.h);
                Op o = {}; o.kind = COPY; o.src = q.at; o.pitch = q.w; o.rect[2] = q.w, o.rect[3] = q.h; o.step[0] = o.step[1] = 65536; draw(s.dst, o);
            }
            frame_ops.push_back(s); by_entry[s.entry]++; call(s);
        } else if (head[0] == T_UPLOAD) {
            const s_upload &u = *(s_upload *)p; uploads += u.w * u.h * 4;
            if (!targets.count(u.id)) { const Picture q = pictures.at(u.id); target(u.id, q.w, q.h); }
            if (targets[u.id].read) flush();
            Op o = {}; o.kind = COPY; o.src = keep(p + sizeof u, u.w * u.h * 4); o.pitch = u.w; o.step[0] = o.step[1] = 65536;
            o.rect[0] = u.x, o.rect[1] = u.y, o.rect[2] = u.x + u.w, o.rect[3] = u.y + u.h; draw(u.id, o);
        } else if (head[0] == T_PICTURE) {
            const s_pixels &s = *(s_pixels *)p; const uint32_t *want = (const uint32_t *)(p + sizeof s);
            if (!targets.count(s.id)) continue;
            if (!secondary) secondary = s.id;                  // (the first one drawn into may be the scroll buffer; the largest is the secondary)
            if (s.w * s.h > targets[secondary].w * targets[secondary].h) secondary = s.id;
            compare(s.id == secondary ? "secondary" : "other", frame, s.id, want);
            if (s.id == secondary) second.assign(want, want + s.w * s.h);
        } else if (head[0] == T_SHOW && secondary && targets.count(secondary)) {
            const s_shift &s = *(s_shift *)p; const Target m = targets[secondary];
            if (second.size() != m.w * m.h || s.dx + s.w > int(m.w) || s.dy + s.h > int(m.h)) continue;        // the screen mode is changing
            if (screen.size() != m.w * m.h) { flush(); screen.clear(); targets.erase(SCREEN); targets.erase(SCRATCH); }
            if (screen.empty()) { screen.assign(m.w * m.h, 0); target(SCREEN, m.w, m.h); target(SCRATCH, m.w, m.h); }
            for (int y = 0; y < s.h; y++) memcpy(&screen[(s.dy + y) * m.w + s.dx], &second[(s.sy + y) * m.w + s.sx], s.w * 4);
            copy(secondary, SCREEN, s.sx, s.sy, s.dx, s.dy, s.w, s.h);
        } else if (head[0] == T_SHIFT && !screen.empty()) {
            const s_shift &s = *(s_shift *)p; const uint32_t w = targets[SCREEN].w; vector<uint32_t> old = screen;
            for (int y = 0; y < s.h; y++) memcpy(&screen[(s.dy + y) * w + s.dx], &old[(s.sy + y) * w + s.sx], s.w * 4);
            copy(SCREEN, SCRATCH, s.sx, s.sy, s.sx, s.sy, s.w, s.h); copy(SCRATCH, SCREEN, s.sx, s.sy, s.dx, s.dy, s.w, s.h);
        }
    }
    if (!frames) return 2;
    printf("%u frames, %llu pixels compared, %llu differ; per frame: %llu calls, %.1f dispatches, %llu tiles, %.1f calls per tile, %llu bytes of lists; %llu bytes of pictures, %llu uploaded around the entries, %llu calls not drawn\n",
           frames, total, wrong, S.ops / frames, double(S.dispatches) / frames, S.tiles / frames, double(S.entries) / double(S.tiles ? S.tiles : 1), S.op_bytes / frames, S.texture_bytes, uploads, S.skipped);
    printf("entries (stream.h) and calls:");
    for (int i = 0; i < E_COUNT; i++) if (by_entry[i]) printf(" %d:%llu", i, by_entry[i]);
    printf("\n");
    return wrong != 0;
}
