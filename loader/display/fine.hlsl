// fine.hlsl: around the network that enlarges the game's pictures (net.hlsl): cutting the pieces out, giving colour to what has none, and putting the result where mirror.hlsl reads it.
// fine.cpp runs these.  What each step is for: docs/findings/larger-pictures.md.  A sheet holds several windows: a piece with its surroundings each.
cbuffer J : register(b0) {
    int4 window;                                  // in the sheet: x, y, w, h
    int4 piece;                                   // in its picture: x, y, w, h; the ground: the part of the map that is there
    int2 from; uint kind, fetch;                  // from: the picture's pixel at the window's corner; kind: 0 key, 1 blend, 2 all of it.  fetch: 0 32 bits, 1 with a palette, 2 the ground
    uint place, pitch, palette, key;
    int2 ring, origin;                            // the ground: size of the buffer; what to add to a place of the map
    int4 to;                                      // in the page: x, y, page, K = 2 or 4 times as large
    int4 part;                                    // which of the window's pixels go there: x, y, w, h
    uint goes_on, outline, shadow, none;               // goes_on: 1 to the side, 2 down: there the piece itself begins again.  outline: it has a hard one, `edge` knows it.  shadow: black, so nothing but the outline was made
};
ByteAddressBuffer store : register(t0);
Texture2DArray<float4> colours : register(t1);    // [0]: r g b, seen
Texture2DArray<float4> covers : register(t2);     // [0]: coverage, [1]: 1 - coverage
Texture2DArray<float4> net : register(t3);        // 48 numbers a pixel: r, g, b of 4 x 4 each, less the pixel itself
Texture2DArray<float4> edge : register(t4);       // 2 x 16: the outline's network for coverage and for 1 - coverage
Texture2DArray<float4> drift : register(t5);
RWTexture2DArray<float4> out0 : register(u0);
RWTexture2DArray<float4> out1 : register(u1);
RWStructuredBuffer<uint> targets : register(u2);
RWTexture2DArray<unorm float4> pages : register(u3);

float4 split(uint p) { return float4(p >> 16 & 255, p >> 8 & 255, p & 255, p >> 24) / 255; }
[numthreads(8, 8, 1)]
void cut(uint3 id : SV_DispatchThreadID)          // the piece and its surroundings
{
    if (any(int2(id.xy) >= window.zw)) return;
    int2 p = from + int2(id.xy), q = p - piece.xy;
    int2 c = clamp(q, 0, piece.zw - 1);
    if (goes_on & 1) c.x = (q.x % piece.z + piece.z) % piece.z;
    if (goes_on & 2) c.y = (q.y % piece.w + piece.w) % piece.w;
    p = piece.xy + c;
    float4 v;
    if (fetch == 2) {
        p = ((p + origin) % ring + ring) % ring;
        v = float4(split(targets[place + p.y * pitch + p.x]).xyz, 1);
    } else {
        const uint k = p.y * pitch + p.x;
        const uint s = store.Load(fetch ? palette + (store.Load(place + k & ~3u) >> (place + k & 3) * 8 & 255) * 4 : place + k * 4);
        v = split(s);
        if (kind == 0) v.w = s == key ? 0 : 1;
        if (kind == 2) v.w = 1;
    }
    const int3 at = int3(window.xy + int2(id.xy), 0);
    out0[at] = v.w > 0 ? float4(v.xyz, 1) : 0;
    out1[at] = v.w; out1[at + int3(0, 0, 1)] = 1 - v.w;
}
[numthreads(8, 8, 1)]
void spread(uint3 id : SV_DispatchThreadID)       // one ring of colour more around what has one; from.x: how far the neighbours are.  window: the part of the sheet in use
{
    const int3 p = int3(id.xy, 0);
    if (any(p.xy >= window.zw)) return;
    float4 v = colours.Load(int4(p, 0));
    if (v.w == 0) {
        float4 s = 0;
        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
            const int2 q = p.xy + int2(x, y) * from.x;
            if (all(q >= 0) && all(q < window.zw)) s += colours.Load(int4(q, 0, 0)) * (x && y ? 0.7 : 1);
        }
        if (s.w > 0) v = float4(s.xyz / s.w, 1);
    }
    out0[p] = v;
}
float3 large(int2 p, int2 sub)                    // the network's answer
{
    const uint k = sub.y * 4 + sub.x; float3 c;
    [unroll] for (uint i = 0; i < 3; i++) c[i] = net.Load(int4(p, i * 4 + k / 4, 0))[k % 4];
    return saturate(c + colours.Load(int4(p, 0, 0)).xyz);
}
[numthreads(8, 8, 1)]
void settle(uint3 id : SV_DispatchThreadID)       // what the network has changed on average
{
    if (any(int2(id.xy) >= window.zw)) return;
    float3 s = 0;
    for (int k = 0; k < 16; k++) s += large(id.xy, int2(k & 3, k >> 2));
    out0[int3(id.xy, 0)] = float4(colours.Load(int4(id.xy, 0, 0)).xyz - s / 16, 0);
}
[numthreads(8, 8, 1)]
void blur(uint3 id : SV_DispatchThreadID)         // from: the way
{
    if (any(int2(id.xy) >= window.zw)) return;
    float3 s = 0; float all = 0;
    for (int i = -5; i <= 5; i++) { const float w = exp(-i * i / 4.5); s += drift.Load(int4(clamp(int2(id.xy) + from * i, 0, window.zw - 1), 0, 0)).xyz * w; all += w; }
    out0[int3(id.xy, 0)] = float4(s / all, 0);
}
float4 cubic(float f) { return float4(((-0.5 * f + 1) * f - 0.5) * f, (1.5 * f - 2.5) * f * f + 1, ((-1.5 * f + 2) * f + 0.5) * f, (0.5 * f - 0.5) * f * f); }
float4 finished(int2 p, int2 sub)                 // one of the 4 x 4
{
    const float2 f = (sub + 0.5) / 4 - 0.5; const int2 a = p + (int2)floor(f); const float2 r = frac(f);
    const int2 hi = window.xy + window.zw - 1; float3 d = 0; float al = 0;
    for (int k = 0; k < 4; k++) { const int2 o = int2(k & 1, k >> 1); d += drift.Load(int4(clamp(a + o, window.xy, hi), 0, 0)).xyz * (o.x ? r.x : 1 - r.x) * (o.y ? r.y : 1 - r.y); }
    if (kind == 2) al = 1;
    else if (outline) { const uint i = sub.y * 4 + sub.x; al = 0.5 + (edge.Load(int4(p, i / 4, 0))[i % 4] - edge.Load(int4(p, 4 + i / 4, 0))[i % 4]) * 0.5; }
    else {
        const float4 u = cubic(r.x), v = cubic(r.y);
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) al += covers.Load(int4(clamp(a + int2(x, y) - 1, window.xy, hi), 0, 0)).x * u[x] * v[y];
    }
    return float4(shadow ? 0 : saturate(large(p, sub) + d), saturate(al));
}
[numthreads(8, 8, 1)]
void finish(uint3 id : SV_DispatchThreadID)       // into its page
{
    if (any(int2(id.xy) >= part.zw * to.w)) return;
    const int2 p = window.xy + part.xy + int2(id.xy) / to.w, sub = int2(id.xy) % to.w; float4 c = 0;
    if (to.w == 4) c = finished(p, sub);
    else for (int k = 0; k < 4; k++) c += finished(p, sub * 2 + int2(k & 1, k >> 1)) / 4;
    pages[int3(to.xy + int2(id.xy), to.z)] = c;
}
