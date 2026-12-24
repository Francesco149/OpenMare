// net.hlsl: one layer of a small network as a compute shader of level 11.0 (cs_5_0), nothing else needed.  Test program: net_test.cpp.
// Values lie in an array of textures, 4 a texel (16 bits each).  The weights of one dispatch come as constants: 2,304 rows of 4 at most, so 32 features go in one step, 64 in four.
//   IN, OUT: groups of 4 channels read and written by one dispatch; LAST: no slope behind it; HALF: 16 bits where the card has them
#ifdef HALF
#define REAL4 min16float4
#else
#define REAL4 float4
#endif
Texture2DArray<float4> from : register(t0);
RWTexture2DArray<float4> to : register(u0);
cbuffer W : register(b0) { float4 w[OUT * 9 * IN * 4]; };
cbuffer B : register(b1) { float4 bias[OUT]; float4 slope[OUT]; uint first; uint3 unused; };

[numthreads(8, 8, 1)]
void layer(uint3 id : SV_DispatchThreadID)
{
    REAL4 a[OUT];
    uint o;
    [unroll] for (o = 0; o < OUT; o++) a[o] = (REAL4)bias[o];
    [unroll] for (uint t = 0; t < 9; t++) {
        const int2 p = int2(id.xy) + int2(t % 3, t / 3) - 1;
        [unroll] for (uint i = 0; i < IN; i++) {
            const REAL4 v = (REAL4)from.Load(int4(p, i, 0));        // outside: 0, as the network has learnt it
            [unroll] for (o = 0; o < OUT; o++) {
                const uint k = ((o * 9 + t) * IN + i) * 4;
                a[o] += v.x * (REAL4)w[k] + v.y * (REAL4)w[k + 1] + v.z * (REAL4)w[k + 2] + v.w * (REAL4)w[k + 3];
            }
        }
    }
    [unroll] for (o = 0; o < OUT; o++) {
#ifndef LAST
        a[o] = max(a[o], 0) + (REAL4)slope[o] * min(a[o], 0);
#endif
        to[uint3(id.xy, first + o)] = a[o];
    }
}
