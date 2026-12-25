// present.hlsl: the picture on the screen.  shaders.h is made from this by tools/shaders.py.
// c: the picture's place in the target (x0, y0, x1, y1); d: its size in its own pixels; sharp 1 = sharp-bilinear; area 1 = the picture was drawn N times as large.
cbuffer C : register(b0) { float4 c; float2 d; float sharp; float area; };
Texture2D t : register(t0);
SamplerState s : register(s0);

float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }      // one triangle over everything; the viewport is the picture's place

// A pixel of the picture stays a sharp square; only the screen pixel in which two of them meet is mixed.  At whole scales that is the exact enlargement,
// at scale 1 the picture itself.  Below scale 1 (and for "smooth") plain bilinear.
float4 ps(float4 p : SV_Position) : SV_Target
{
    float2 scale = (c.zw - c.xy) / d, x = (p.xy - c.xy) / scale;
    if (area > 0 && any(scale < 0.999)) {         // each pixel of the picture counts with the area it has in this one of the screen: where all N x N are alike, that is what `sharp` shows at scale 1
        float2 lo = max(x - 0.5 / scale, 0), hi = min(x + 0.5 / scale, d); float4 sum = 0;
        const float2 from = floor(lo), n = min(ceil(hi) - from, 6);      // 3 x 3 at two thirds of the size
        for (float j = 0; j < n.y; j++) for (float i = 0; i < n.x; i++) {
            float2 a = from + float2(i, j), w = saturate(min(hi, a + 1) - max(lo, a));
            if (w.x > 0 && w.y > 0) sum += float4(t.Load(int3(a, 0)).rgb, 1) * w.x * w.y;
        }
        return float4(sum.rgb / max(sum.a, 1e-6), 1);
    }
    if (sharp > 0) {
        float2 k = max(scale, 1), f = frac(x) - 0.5, r = 0.5 - 0.5 / k;
        x = floor(x) + 0.5 + (f - clamp(f, -r, r)) * k;
    }
    return float4(t.SampleLevel(s, x / d, 0).rgb, 1);
}
