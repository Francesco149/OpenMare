// net_test.cpp: net.hlsl with real weights: right or wrong (against torch, export.py's CHECK) and how long.
//   net.hlsl (loader/display/) lies beside it.   net_test.exe NET CHECK [w h] [min16float]       w x h: small pixels in one go, 512 x 256 unless given
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>
#undef min
#undef max
using std::vector; using std::min; using std::max;
#define CHECK(x) do { HRESULT r_ = (x); if (FAILED(r_)) { printf("line %d: %08lx\n", __LINE__, (unsigned long)r_); exit(2); } } while (0)
static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static vector<uint8_t> file(const char *n) { FILE *f = fopen(n, "rb"); if (!f) { printf("no %s\n", n); exit(2); } fseek(f, 0, SEEK_END); vector<uint8_t> v(ftell(f)); rewind(f); fread(v.data(), 1, v.size(), f); fclose(f); return v; }
static float half(uint16_t h) { const int e = h >> 10 & 31, m = h & 1023; const float v = e ? ldexpf(1024 + m, e - 25) : ldexpf(m, -24); return h & 0x8000 ? -v : v; }
struct Tex { ID3D11Texture2D *t; ID3D11ShaderResourceView *s; ID3D11UnorderedAccessView *u; };
static Tex tex(int w, int h, int n, const void *data = nullptr, DXGI_FORMAT f = DXGI_FORMAT_R16G16B16A16_FLOAT)
{
    D3D11_TEXTURE2D_DESC d = { UINT(w), UINT(h), 1, UINT(n), f, { 1, 0 }, D3D11_USAGE_DEFAULT, UINT(D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS), 0, 0 };
    D3D11_SUBRESOURCE_DATA i = { data, UINT(w * 16), 0 }; Tex x;
    CHECK(dev->CreateTexture2D(&d, data ? &i : nullptr, &x.t));
    D3D11_SHADER_RESOURCE_VIEW_DESC s = {}; s.Format = f; s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; s.Texture2DArray.MipLevels = 1; s.Texture2DArray.ArraySize = n;
    D3D11_UNORDERED_ACCESS_VIEW_DESC u = {}; u.Format = f; u.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY; u.Texture2DArray.ArraySize = n;
    CHECK(dev->CreateShaderResourceView(x.t, &s, &x.s)); CHECK(dev->CreateUnorderedAccessView(x.t, &u, &x.u));
    return x;
}
static ID3D11Buffer *constants(const vector<float> &v)
{
    D3D11_BUFFER_DESC d = { UINT(v.size() * 4 + 15) & ~15u, D3D11_USAGE_IMMUTABLE, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 }; vector<float> p(v); p.resize(d.ByteWidth / 4); D3D11_SUBRESOURCE_DATA s = { p.data(), 0, 0 };
    ID3D11Buffer *b; CHECK(dev->CreateBuffer(&d, &s, &b)); return b;
}
static std::string source; static const char *real = "float";
static ID3D11ComputeShader *shader(int in, int out, bool last)
{
    static struct { int in, out; bool last; ID3D11ComputeShader *s; } made[8]; static int n;
    for (int i = 0; i < n; i++) if (made[i].in == in && made[i].out == out && made[i].last == last) return made[i].s;
    const std::string a = std::to_string(in), b = std::to_string(out);
    const D3D_SHADER_MACRO m[] = { { "IN", a.c_str() }, { "OUT", b.c_str() }, { real[0] == 'm' ? "HALF" : "FULL", "1" }, { last ? "LAST" : "MIDDLE", "1" }, { nullptr, nullptr } };
    ID3DBlob *c = nullptr, *e = nullptr; const DWORD t = GetTickCount();
    if (FAILED(D3DCompile(source.data(), source.size(), "net.hlsl", m, nullptr, "layer", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &c, &e))) { printf("%s\n", e ? (char *)e->GetBufferPointer() : "?"); exit(2); }
    ID3D11ComputeShader *s; CHECK(dev->CreateComputeShader(c->GetBufferPointer(), c->GetBufferSize(), nullptr, &s));
    printf("shader %d -> %d: %u bytes, compiled in %lu ms\n", in * 4, out * 4, unsigned(c->GetBufferSize()), GetTickCount() - t);
    made[n++] = { in, out, last, s };
    return s;
}
struct Step { ID3D11ComputeShader *s; ID3D11Buffer *b[2]; bool last_of_layer; };
int main(int n, char **a)
{
    if (n < 3) return 2;
    const vector<uint8_t> net = file(a[1]), ck = file(a[2]), src = file("net.hlsl");
    source.assign(src.begin(), src.end());
    int W = n > 4 ? atoi(a[3]) : 512, H = n > 4 ? atoi(a[4]) : 256;
    if (!strcmp(a[n - 1], "min16float")) real = "min16float";
    D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0;
    CHECK(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &want, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
    IDXGIDevice *g; IDXGIAdapter *ad; DXGI_ADAPTER_DESC ds; dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&g); g->GetAdapter(&ad); ad->GetDesc(&ds); printf("%ls\n", ds.Description);
    const uint32_t *head = (const uint32_t *)net.data(); const int F = head[0], L = head[1], K = head[2]; const uint16_t *p = (const uint16_t *)(head + 4);
    vector<Step> steps; double macs = 0;
    for (int l = 0; l < L + 2; l++) {
        const bool last = l == L + 1; const int in = l ? F / 4 : 1, out = last ? (3 * K * K + 3) / 4 : F / 4, part = min(min(out, 2304 / (36 * in)), getenv("PART") ? atoi(getenv("PART")) : 8);         // PART: groups of 4 a dispatch, to find what a card likes
        const uint16_t *w = p, *b = w + out * 9 * in * 16, *s = b + out * 4;
        for (int o = 0; o < out; ) {
            int k = part; while (o + k > out) k--;
            vector<float> c(size_t(k * 9 * in * 16)), d;
            for (size_t i = 0; i < c.size(); i++) c[i] = half(w[size_t(o) * 9 * in * 16 + i]);
            for (int i = 0; i < k * 4; i++) d.push_back(half(b[o * 4 + i]));
            for (int i = 0; i < k * 4; i++) d.push_back(last ? 0 : half(s[o * 4 + i]));
            float f; memcpy(&f, &o, 4); d.push_back(f); d.insert(d.end(), 3, 0.f);
            steps.push_back({ shader(in, k, last), { constants(c), constants(d) }, o + k == out });
            o += k;
        }
        macs += out * 4.0 * in * 4 * 9; p = last ? s : s + out * 4;
    }
    const uint32_t *ch = (const uint32_t *)ck.data(); const int cw = ch[0], chh = ch[1]; const float *x = (const float *)(ch + 2), *y = x + cw * chh * 3;
    for (int turn = 0; turn < 2; turn++) {                 // 0: right or wrong; 1: how long
        const int w = turn ? W : cw, h = turn ? H : chh;
        vector<float> in(size_t(w * h * 4));
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) for (int k = 0; k < 3; k++) in[(j * w + i) * 4 + k] = x[(j % chh * cw + i % cw) * 3 + k];
        const int slices = max(F / 4, (3 * K * K + 3) / 4);
        Tex t[3] = { tex(w, h, 1, in.data(), DXGI_FORMAT_R32G32B32A32_FLOAT), tex(w, h, slices), tex(w, h, slices) };
        D3D11_QUERY_DESC q0 = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, q1 = { D3D11_QUERY_TIMESTAMP, 0 };
        double best = 1e9;
        for (int again = 0; again < (turn ? 5 : 1); again++) {
            ID3D11Query *q[3]; CHECK(dev->CreateQuery(&q0, &q[0])); CHECK(dev->CreateQuery(&q1, &q[1])); CHECK(dev->CreateQuery(&q1, &q[2]));
            ctx->Begin(q[0]); ctx->End(q[1]);
            int from = 0, to = 1; ID3D11UnorderedAccessView *none = nullptr; ID3D11ShaderResourceView *nos = nullptr;
            for (const Step &s : steps) {
                ctx->CSSetUnorderedAccessViews(0, 1, &none, nullptr); ctx->CSSetShaderResources(0, 1, &nos);
                ctx->CSSetShader(s.s, nullptr, 0); ctx->CSSetConstantBuffers(0, 2, s.b); ctx->CSSetShaderResources(0, 1, &t[from].s); ctx->CSSetUnorderedAccessViews(0, 1, &t[to].u, nullptr);
                ctx->Dispatch((w + 7) / 8, (h + 7) / 8, 1);
                if (s.last_of_layer) from = to, to = 3 - to;
            }
            ctx->End(q[2]); ctx->End(q[0]); ctx->Flush();
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj; UINT64 t0, t1;
            while (ctx->GetData(q[0], &dj, sizeof dj, 0) != S_OK) Sleep(1);
            while (ctx->GetData(q[1], &t0, 8, 0) != S_OK) Sleep(1);
            while (ctx->GetData(q[2], &t1, 8, 0) != S_OK) Sleep(1);
            best = min(best, double(t1 - t0) / dj.Frequency * 1000);
            if (!turn) {
                D3D11_TEXTURE2D_DESC d; t[from].t->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                ID3D11Texture2D *r; CHECK(dev->CreateTexture2D(&d, nullptr, &r)); ctx->CopyResource(r, t[from].t);
                double most = 0, sum = 0; const int c = 3 * K * K;
                for (int s = 0; s < (c + 3) / 4; s++) {
                    D3D11_MAPPED_SUBRESOURCE m; CHECK(ctx->Map(r, s, D3D11_MAP_READ, 0, &m));
                    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) for (int k = 0; k < 4 && s * 4 + k < c; k++) { const double e = fabs(half(((uint16_t *)((char *)m.pData + j * m.RowPitch))[i * 4 + k]) - y[(j * w + i) * c + s * 4 + k]); most = max(most, e); sum += e; }
                    ctx->Unmap(r, s);
                }
                printf("against torch, of 255: mean %.3f, most %.2f\n", sum / (w * h * c) * 255, most * 255);
            }
        }
        if (turn) printf("%d features, %d layers: %.0f multiplications a pixel; %d x %d in %.1f ms = %.2f million pixels a second, %.3f T multiplications a second (%s)\n", F, L, macs, W, H, best, W * H / best / 1000, macs * W * H / best / 1e9, real);
    }
}
