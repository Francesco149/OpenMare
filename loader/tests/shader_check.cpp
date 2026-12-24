/* shader_check.cpp: does the system's Direct3D take our shaders (display/shaders.h), and do they draw what they should?  Needs no window: it draws
 * a 4 x 4 picture into a texture of 12 x 12 and reads it back; then the mirror's shader (mirror_check.h).  For Windows over ssh, with pictures.dat beside it:
 *   nix develop --command make -C loader shader-check      ->  build/loader/shader_check.exe [FRAMES to time, 300] [hardware | warp] */
#define INITGUID
#include <windows.h>
#include <d3d11.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "mirror_check.h"

static uint32_t src(int x, int y) { return 0xff000000 | (x * 60 + 20) << 16 | (y * 60 + 20) << 8 | ((x ^ y) & 1) * 200; }
static int run(D3D_DRIVER_TYPE type, const char *name, int frames)
{
    ID3D11Device *d = NULL; ID3D11DeviceContext *c = NULL; D3D_FEATURE_LEVEL level;
    auto create = (PFN_D3D11_CREATE_DEVICE)(void *)GetProcAddress(LoadLibraryA("d3d11.dll"), "D3D11CreateDevice");
    HRESULT hr = create ? create(NULL, type, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &d, &level, &c) : E_FAIL;
    if (FAILED(hr)) { printf("%s: no device, %08lx\n", name, (unsigned long)hr); return 1; }
    ID3D11VertexShader *vs = NULL; ID3D11PixelShader *ps = NULL;
    HRESULT h1 = d->CreateVertexShader(vs_code, sizeof vs_code, NULL, &vs), h2 = d->CreatePixelShader(ps_code, sizeof ps_code, NULL, &ps);
    printf("%s: level %x, vertex shader %08lx, pixel shader %08lx\n", name, level, (unsigned long)h1, (unsigned long)h2);
    if (FAILED(h1) || FAILED(h2)) return 1;
    int bad = 0;
    for (int sharp = 1; sharp >= 0; sharp--) {
        uint32_t px[16];
        for (int i = 0; i < 16; i++) px[i] = src(i & 3, i >> 2);
        D3D11_TEXTURE2D_DESC t = {}; D3D11_SUBRESOURCE_DATA s = { px, 16, 0 };
        t.Width = t.Height = 4; t.MipLevels = t.ArraySize = 1; t.Format = DXGI_FORMAT_B8G8R8X8_UNORM; t.SampleDesc.Count = 1; t.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ID3D11Texture2D *in = NULL, *out = NULL, *back = NULL; ID3D11ShaderResourceView *srv = NULL; ID3D11RenderTargetView *rtv = NULL; ID3D11SamplerState *smp = NULL; ID3D11Buffer *cb = NULL;
        d->CreateTexture2D(&t, &s, &in); d->CreateShaderResourceView(in, NULL, &srv);
        t.Width = t.Height = 12; t.Format = DXGI_FORMAT_B8G8R8A8_UNORM; t.BindFlags = D3D11_BIND_RENDER_TARGET;
        d->CreateTexture2D(&t, NULL, &out); d->CreateRenderTargetView(out, NULL, &rtv);
        t.BindFlags = 0; t.Usage = D3D11_USAGE_STAGING; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        d->CreateTexture2D(&t, NULL, &back);
        D3D11_SAMPLER_DESC sd = {}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.ComparisonFunc = D3D11_COMPARISON_NEVER; sd.MaxLOD = D3D11_FLOAT32_MAX;
        d->CreateSamplerState(&sd, &smp);
        float k[8] = { 0, 0, 12, 12, 4, 4, (float)sharp, 0 }; D3D11_BUFFER_DESC bd = {}; D3D11_SUBRESOURCE_DATA ks = { k, 0, 0 };
        bd.ByteWidth = 32; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        d->CreateBuffer(&bd, &ks, &cb);
        D3D11_VIEWPORT v = { 0, 0, 12, 12, 0, 1 };
        c->OMSetRenderTargets(1, &rtv, NULL); c->RSSetViewports(1, &v); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(vs, NULL, 0); c->PSSetShader(ps, NULL, 0); c->PSSetConstantBuffers(0, 1, &cb); c->PSSetShaderResources(0, 1, &srv); c->PSSetSamplers(0, 1, &smp);
        c->Draw(3, 0); c->CopyResource(back, out);
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(hr = c->Map(back, 0, D3D11_MAP_READ, 0, &m))) { printf("  map %08lx\n", (unsigned long)hr); return 1; }
        int wrong = 0, most = 0;
        for (int y = 0; y < 12; y++) for (int x = 0; x < 12; x++) {
            uint32_t p = ((uint32_t *)((uint8_t *)m.pData + y * m.RowPitch))[x], q = src(x / 3, y / 3);
            if (!sharp && (x % 3 != 1 || y % 3 != 1)) continue;     /* three times as large: sharp = every pixel a square, smooth = right in the middles */
            int off = 0;
            for (int b = 0; b < 24; b += 8) { int e = abs((int)(p >> b & 255) - (int)(q >> b & 255)); if (e > off) off = e; }
            if (off > most) most = off;
            wrong += off > 2;                           /* the sampler's fractions have 8 bits: a step or two beside a seam cannot be seen */
        }
        c->Unmap(back, 0);
        printf("  %s: %d of %d pixels wrong, largest difference %d of 255\n", sharp ? "sharp" : "smooth", wrong, sharp ? 144 : 16, most);
        bad += wrong != 0;
    }
    c->ClearState();
    bad += mirror(d, c, frames);
    fflush(stdout);
    return bad;
}
int main(int n, char **v)
{
    const int frames = n > 1 ? atoi(v[1]) : 300; const char *only = n > 2 ? v[2] : "";
    int bad = 0;
    take_arguments();
    if (strcmp(only, "warp")) bad += run(D3D_DRIVER_TYPE_HARDWARE, "hardware", frames);
    if (strcmp(only, "hardware")) bad += run(D3D_DRIVER_TYPE_WARP, "warp", frames);
    printf(bad ? "FAILED\n" : "OK\n");
    return bad != 0;
}
