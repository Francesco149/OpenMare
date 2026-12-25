// mirror.hlsl: the SGL's drawing code for the graphics card (shaders.h is made from this by tools/shaders.py).  A pixel walks through the list of calls that
// touch its tile of 16 x 16, in the game's order, in whole numbers: the formulas of src/p3/manual/sgl_blit.c, sgl_stretch.c and sgl_fill.c, so the same result.
// mirror_card.cpp makes the lists; one dispatch draws everything up to the next place where a surface is read that has been drawn into.
// At scale N the same lists are drawn a second time into targets N times as wide and high: a pixel there is pixel p = P / N of the game with a place `sub` inside it.
// Everything is reckoned for p, so the picture is that of scale 1 with every pixel repeated; N x N values of their own have glyphs, and with [display] pictures = fine what has `fine`.
struct Op { uint kind, fetch, src, pitch; int4 rect; int2 at, step; uint colour, key, palette, mask; int2 last; uint glyphs, white; int4 bounds; uint4 fine; };     // glyphs: place of the font's larger letters + 1
// fine: only looked at in targets larger than the game's.  x: 0 = the old pixel repeated; else 1 | 2 for a stretched one | weight << 8 of the enlarged picture (0 .. 256) over the cubic curve; y: its page | K << 16, so many times as large; z: its place there, x | y << 16;
// w: a mark for the bare ground, + 1.  bounds: the part of the picture that belongs together (x0, y0, x1, y1): nothing beyond is looked at.  The ground: where the block begins in its buffer
struct Tile { uint target, pitch; int2 place, size; uint first, count; };
StructuredBuffer<Op> ops : register(t0);
StructuredBuffer<Tile> tiles : register(t1);
StructuredBuffer<uint> lists : register(t2);
ByteAddressBuffer store : register(t3);           // pictures and palettes
ByteAddressBuffer letters : register(t4);         // the fonts N times as large, 8 bits of coverage
StructuredBuffer<uint> zoomed_view : register(t5); // the targets of the zoomed town and sea map, where they have a scale of their own
Texture2DArray<float4> pages : register(t6);      // the enlarged pictures: fine.cpp
SamplerState between : register(s0);
RWStructuredBuffer<uint> targets : register(u0);  // the surfaces that are drawn into, one behind the other
RWStructuredBuffer<uint> plain : register(u3);    // those of scale 1, where `targets` are the larger ones
cbuffer C : register(b0) { uint screen, reference; uint2 size; uint scale, from, at, first; };       // first: of the tiles that are meant
static uint2 sub;
uint place_of(uint first, uint pitch, uint2 q) { return first * scale * scale + (q.y * scale + sub.y) * pitch * scale + q.x * scale + sub.x; }

// FINE: draw() for as long as enlarged pictures are wanted.  At scale 1 it gives what the other gives, and `check` proves it.
#define KEY 0
#define BLEND 1
#define COPY 2
#define ADD 3
#define ADD_COLOUR 4
#define MUL 5
#define MUL_COLOUR 6
#define MUL2 7
#define TINT 8
#define FILL 9
#define FILL_ADD 10
#define FILL_MUL 11
#define PIXELS 0
#define INDEXED 1
#define MASKED 2
#define TARGET 3
#define SMOOTH 4
#define SMOOTH_TARGET 5
#define SWAPPED 6
#define WORLD 7
#define RIPPLE 8
#define LAYER 9
#define GROUND 10
#define LINE 1
#define STEEP 2
#define UP 4
#define DIAGONAL 8

uint4 split(uint p) { return uint4(p, p >> 8, p >> 16, p >> 24) & 255; }
uint join(uint4 c) { c = min(c, 255); return c.x | c.y << 8 | c.z << 16 | c.w << 24; }
uint byte_at(uint a) { return store.Load(a & ~3u) >> (a & 3) * 8 & 255; }

int4 corner(Op o, int2 p)
{
    return (int4)split(o.fetch == SMOOTH ? store.Load(o.src + (p.y * o.pitch + p.x) * 4) : targets[place_of(o.src, o.pitch, p)]) << 7;
}
uint4 smooth(Op o, int2 n)                        // positions with 15 bits of fraction, every product cut
{
    int2 at = o.at + n * o.step, p = at >> 15, f = at & 0x7fff;
    if (o.step.x > 0x8000) {                      // a smaller picture: the original fetches the corners again only when the fraction did not grow
        uint start = o.at.x & 0x7fff, step = o.step.x & 0x7fff, turns = (start + n.x * step) >> 15;
        if (step) p.x = (o.at.x + (turns ? ((turns << 15) - start + step - 1) / step : 0) * o.step.x) >> 15;
    }
    int2 q = int2(p.x == o.last.x ? p.x : p.x + 1, p.y < o.last.y ? p.y + 1 : p.y);
    int4 a = corner(o, p), b = corner(o, int2(q.x, p.y)), c = corner(o, int2(p.x, q.y)), d = corner(o, q);
    int4 left = ((c - a) * f.y >> 16) + (a >> 1), right = ((d - b) * f.y >> 16) + (b >> 1);
    return (uint4)(((right - left) * f.x >> 16) + (left >> 1) >> 5) & 0xffff;
}
float3 world_at(Op o, uint src, int2 q)           // a pixel of the town's own target; white: its scale, where it has one of its own
{
#ifdef FINE
    [branch] if (o.white > 1) {
        q = clamp(q, int2(o.colour, o.key) * (int)o.white, o.last * (int)o.white + (int)o.white - 1);
        const uint z = zoomed_view[src * o.white * o.white + q.y * o.pitch * o.white + q.x];
        return float3(z >> 16 & 255, z >> 8 & 255, z & 255);
    }
#endif
    q = clamp(q, int2(o.colour, o.key), o.last);
    uint k = src + q.y * o.pitch + q.x, s = scale > 1 ? plain[k] : targets[k];
    return float3(s >> 16 & 255, s >> 8 & 255, s & 255);
}
float4 cubic(float f) { return float4(((-0.5 * f + 1) * f - 0.5) * f, (1.5 * f - 2.5) * f * f + 1, ((-1.5 * f + 2) * f + 0.5) * f, (0.5 * f - 0.5) * f * f); }
float3 world(Op o, uint src, int2 n)              // the zoomed town: at: the corner of what is seen; step: pixels of the town for one of the game's
{
#ifdef FINE
    const uint its = max(o.white, 1);
#else
    const uint its = 1;
#endif
    float step = asfloat(o.step.x) * its, one = step / scale;                 // one: .. for one of this target
    float2 x = asfloat(o.at) * its + (n + (sub + 0.5) / scale) * step;
    float3 c = 0;
#ifdef FINE
    if (o.white > 1 && abs(one - 1) < 0.001) return world_at(o, src, (int2)floor(x));     // a pixel for a pixel
#endif
    if (one > 1.001) {                            // smaller: every pixel counts with the area it has in this one
        float2 lo = x - one * 0.5, hi = x + one * 0.5; int2 a = (int2)floor(lo); float all = 0;
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
            float2 w = saturate(min(hi, a + int2(i, j) + 1) - max(lo, a + int2(i, j)));
            if (w.x * w.y > 0) c += world_at(o, src, a + int2(i, j)) * w.x * w.y, all += w.x * w.y;
        }
        c /= all;
    } else if (o.mask == 1) {                     // larger, 1: sharp squares with mixed seams
        float2 f = x - 0.5; int2 a = (int2)floor(f); f = saturate((frac(f) - 0.5) / one + 0.5);
        c = lerp(lerp(world_at(o, src, a), world_at(o, src, a + int2(1, 0)), f.x), lerp(world_at(o, src, a + int2(0, 1)), world_at(o, src, a + int2(1, 1)), f.x), f.y);
    } else {                                      // 0: a cubic curve that stays between the four pixels around it
        float2 f = x - 0.5; int2 a = (int2)floor(f); f = frac(f);
        float4 u = cubic(f.x), v = cubic(f.y); float3 lo = 255, hi = 0;
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
            float3 s = world_at(o, src, a + int2(i, j) - 1);
            c += s * u[i] * v[j];
            if ((i == 1 || i == 2) && (j == 1 || j == 2)) lo = min(lo, s), hi = max(hi, s);
        }
        c = clamp(c, lo, hi);
    }
    return c;
}
uint whole(float3 c) { uint3 r = (uint3)(clamp(c, 0, 255) + 0.5); return r.x << 16 | r.y << 8 | r.z | 0xff000000; }
uint zoomed(Op o, int2 n, uint d)                 // LAYER: the same calls drawn over black (src) and over white (palette): what they add, and how much of the picture below still shows
{
    float3 add = 0, white = 0;
    [loop] for (uint i = 0; i < (o.fetch == LAYER ? 2 : 1); i++) { float3 c = world(o, i ? o.palette : o.src, n); if (i) white = c; else add = c; }
    return whole(o.fetch == LAYER ? add + float3(d >> 16 & 255, d >> 8 & 255, d & 255) * (white - add) / 255 : add);
}
uint ripple(Op o, int2 n)                         // 59e8e0 for one pixel of a block; at: the block's corner in the town's target, mask: its 9 x 9 heights.  Unlike the original it never reads what it has just written
{
    uint k = o.mask + n.y * 9 + n.x;
    int h = byte_at(k), down = (int)byte_at(k + 9) - h, right = (int)byte_at(k + 1) - h;
    int2 q = clamp(o.at + n + int2(right / 4 * 2, down / 2), int2(o.colour, o.key), o.last);
    uint i = o.src + q.y * o.pitch + q.x;
#ifdef FINE
    if (o.white > 1) i = place_of(o.src, o.pitch, q);
    int4 c = (int4)split(scale > 1 && o.white < 2 ? plain[i] : targets[i]);
#else
    int4 c = (int4)split(scale > 1 ? plain[i] : targets[i]);
#endif
    return join(uint4(max(c.xyz - down, 0), c.w));
}
#ifdef FINE
// ---- pictures with more pixels than the game's
float4 texel(Op o, int2 q)                        // r g b times coverage, 0 .. 255; coverage, 0 .. 1
{
    q = clamp(q, o.bounds.xy, o.bounds.zw - 1);
    const uint k = q.y * o.pitch + q.x, s = o.fetch == PIXELS ? store.Load(o.src + k * 4) : store.Load(o.palette + byte_at(o.src + k) * 4);
    const float a = o.kind == KEY || o.fetch == MASKED ? s != o.key : o.kind == BLEND ? (s >> 24) / 255.0 : 1;
    return float4(float3(s >> 16 & 255, s >> 8 & 255, s & 255) * a, a);
}
float4 curve(Op o, float2 x)                      // the cubic one, between the four pixels around it
{
    const float2 f = x - 0.5; const int2 a = (int2)floor(f); const float4 u = cubic(f.x - a.x), v = cubic(f.y - a.y);
    float4 c = 0; float3 lo = 255, hi = 0;
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
        const float4 s = texel(o, a + int2(i, j) - 1);
        c += s * u[i] * v[j];
        if ((i == 1 || i == 2) && (j == 1 || j == 2) && s.w > 0) lo = min(lo, s.xyz / s.w), hi = max(hi, s.xyz / s.w);
    }
    c.xyz = clamp(c.xyz / max(c.w, 0.01), lo, max(lo, hi));
    c.w = saturate(o.kind == KEY || o.fetch == MASKED ? (c.w - 0.5) * 1.7 + 0.5 : c.w);
    return c;
}
float4 enlarged(Op o, float2 x)                   // from its page; x: from the piece's corner, in the game's pixels
{
    const float k = o.fine.y >> 16; const float2 size = (o.bounds.zw - o.bounds.xy) * k;
    const float4 c = pages.SampleLevel(between, float3((float2(o.fine.z & 0xffff, o.fine.z >> 16) + clamp(x * k, 0.5, size - 0.5)) / 2048, o.fine.y & 0xffff), 0);
    return float4(c.xyz * 255, c.w);
}
float masked(Op o, float2 x)                      // the mask alone, between the four pixels around: only those count that the picture has
{
    const float2 f = x - 0.5; const int2 a = (int2)floor(f); const float2 r = f - a; float s = 0, all = 0;
    for (int k = 0; k < 4; k++) {
        const int2 q = clamp(a + int2(k & 1, k >> 1), o.bounds.xy, o.bounds.zw - 1); const float w = ((k & 1 ? r.x : 1 - r.x) * (k >> 1 ? r.y : 1 - r.y) + 0.001) * texel(o, q).w;
        s += byte_at(o.mask + q.y * o.pitch + q.x) * w; all += w;
    }
    return all > 0 ? s / all / 255 : 0;
}
float4 fine_picture(Op o, float2 x)
{
    const float w = (o.fine.x >> 8) / 256.0; float4 c = 0;
    [branch] if (w < 1) c = curve(o, x);
    [branch] if (w > 0) { const float4 e = enlarged(o, x - o.bounds.xy); c = w < 1 ? float4(lerp(c.xyz, e.xyz, c.w > 0 ? w : 1), lerp(c.w, e.w, w)) : e; }
    if (o.fetch == MASKED) c.w *= masked(o, x);
    return c;
}
float3 rgb(uint s) { return float3(s >> 16 & 255, s >> 8 & 255, s & 255); }
uint around(Op o, uint place, int2 q) { const int2 r = int2(o.pitch, o.key); q += q < 0 ? r : 0; q -= q >= r ? r : 0; return plain[place + q.y * r.x + q.x]; }        // the ground's buffer goes round
float3 ground(Op o, int2 q)                       // the town's ground: enlarged as one picture without its light (palette: its place), then the light (mask) on it.  mark 1: a tile that moves
{
    float w = (o.fine.x >> 8) / 256.0; float3 c = 0, l = 0;
    const float2 x = q + (sub + 0.5) / scale, f = x - 0.5; const int2 a = (int2)floor(f); const float2 r = f - a;
    if (around(o, o.palette, q) >> 24 == 1) w = 0;
    [branch] if (w < 1) {
        const float4 u = cubic(r.x), v = cubic(r.y); float3 lo = 255, hi = 0;
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
            const float3 s = rgb(around(o, o.palette, a + int2(i, j) - 1));
            c += s * u[i] * v[j];
            if ((i == 1 || i == 2) && (j == 1 || j == 2)) lo = min(lo, s), hi = max(hi, s);
        }
        c = clamp(c, lo, hi);
    }
    [branch] if (w > 0) c = lerp(c, enlarged(o, x - o.bounds.xy).xyz, w);
    for (int k = 0; k < 4; k++) l += rgb(around(o, o.mask, a + int2(k & 1, k >> 1))) * (k & 1 ? r.x : 1 - r.x) * (k >> 1 ? r.y : 1 - r.y);
    return c * l / 128;
}
#endif
bool on_line(Op o, int2 p)                        // at: the first pixel; pitch: how many; src: the fraction of the minor axis there; step.x: what a step adds to it
{
    int2 d = p - o.at;
    if (o.fetch & UP) d.y = -d.y;
    uint n = o.fetch & STEEP ? d.y : d.x, side = o.fetch & STEEP ? d.x : d.y;
    if (n >= o.pitch) return false;
    if (o.fetch & DIAGONAL) return side == n;
    uint s = o.step.x, low = n * (s & 0xffff), mid = n * (s >> 16) + (low >> 16), sum = (mid << 16 | low & 0xffff) + o.src;
    return side == (mid >> 16) + (sum < o.src ? 1 : 0);
}

[numthreads(16, 16, 1)]
void draw(uint3 group : SV_GroupID, uint3 l : SV_GroupThreadID)      // group.x: the tile; group.y: which of the N x N parts of it
{
    Tile t = tiles[first + group.x];
    uint2 large = t.place * scale + uint2(group.y % scale, group.y / scale) * 16 + l.xy;
    int2 p = large / scale;
    sub = large - p * scale;
    if (any(p >= t.size)) return;
    uint a = place_of(t.target, t.pitch, p), old = targets[a], d = old;
    for (uint i = 0; i < t.count; i++) {
        Op o = ops[lists[t.first + i]];
        if (any(p < o.rect.xy) || any(p >= o.rect.zw)) continue;
        uint s = o.colour;
        uint4 v = 0, c = split(o.colour), e = split(d);
        if (o.kind < FILL) {
            int2 n = p - o.rect.xy;
#ifdef FINE
            if (o.fetch == WORLD && !from) continue;                    // the zoomed view, where nobody looks at scale 1
#endif
            if (o.fetch == WORLD || o.fetch == LAYER) { d = zoomed(o, n, d); continue; }
            if (o.fetch == RIPPLE) { d = ripple(o, n); continue; }
#ifdef FINE
            [branch] if (o.fetch == GROUND) { d = scale > 1 ? whole(ground(o, (o.at >> 16) + n)) : targets[place_of(o.src, o.pitch, (o.at >> 16) + n)]; continue; }
            [branch] if (o.fine.x && scale > 1) {
                const float4 f = fine_picture(o, o.fine.x & 2 ? (o.at + (n + (sub + 0.5) / scale - 0.5) * o.step) / 65536 : (o.at >> 16) + n + (sub + 0.5) / scale);
                if (o.kind == KEY) { d = whole(lerp(rgb(d), f.xyz, f.w)); continue; }
                v = uint4(f.zyx + 0.5, f.w * 255 + 0.5); s = join(v);
            }
            else
#endif
            if (o.fetch >= SMOOTH && o.fetch != SWAPPED) v = smooth(o, n);
            else {
                if (o.fetch == SWAPPED) {         // of every four pixels the middle two change places, in whole groups of four from column `at` on (engine quirk 119)
                    int first = (o.at.x + n.y * o.at.y) & 1, k = n.x - first, all = o.rect.z - o.rect.x - first;
                    if (all > 4 && k >= 0 && k < (all & ~3)) n.x += (k & 3) == 1 ? 1 : (k & 3) == 2 ? -1 : 0;
                    s = targets[place_of(o.src, o.pitch, n)];
                } else {
                    int2 q = o.at + n * o.step >> 16;
                    uint k = q.y * o.pitch + q.x;
                    if (o.fetch == PIXELS) {
                        s = store.Load(o.src + k * 4);
                        if (o.glyphs && scale > 1) {
                            uint b = o.glyphs - 1 + (q.y * scale + sub.y) * o.pitch * scale + q.x * scale + sub.x;
                            s = (o.white ? 0xffffff : s & 0xffffff) | (letters.Load(b & ~3u) >> (b & 3) * 8) << 24;
                        }
                    }
                    else if (o.fetch == TARGET) s = targets[place_of(o.src, o.pitch, q)];
                    else {
                        s = store.Load(o.palette + byte_at(o.src + k) * 4);
                        if (o.fetch == MASKED) s = s & 0xffffff | byte_at(o.mask + k) << 24;
                    }
                }
                v = split(s);
            }
#ifdef FINE
            if (o.fine.w) {                       // the bare ground: its highest byte is the mark
                if (o.kind == KEY ? s != o.key : o.kind == COPY) d = s & 0xffffff | (o.fine.w - 1) << 24;
                else if (o.kind == BLEND) { v = v * c >> 8; d = join((v * v.w + e * (256 - v.w) & 0xffff) >> 8) & 0xffffff | e.w << 24; }
                continue;
            }
#endif
            if (o.kind == KEY) { if (s != o.key) d = s; }
            else if (o.kind == COPY) d = o.fetch >= SMOOTH ? join(v & 0x8000 ? 0 : v) : s;
            else if (o.kind == BLEND) { v = v * c >> 8; d = join((v * v.w + e * (256 - v.w) & 0xffff) >> 8); }
            else if (o.kind == ADD) d = join(v + e);
            else if (o.kind == ADD_COLOUR) d = join((v * c >> 8) + e);
            else if (o.kind == MUL) d = join((v * e & 0xffff) >> 8);
            else if (o.kind == MUL_COLOUR) d = join((v * c >> 8) * e >> 8);
            else if (o.kind == MUL2) d = join((v * e & 0xffff) >> 7);
            else d = join(v * c >> 8);
        } else {
            if (o.fetch & LINE && !on_line(o, p)) continue;
            if (o.kind == FILL) { uint4 plus = c * c.w >> 8; plus.w = 255; d = c.w == 255 ? o.colour : join((e * (255 - c.w) >> 8) + plus); }
            else if (o.kind == FILL_ADD) d = join(e + uint4(c.rgb, 255));
            else d = join(e * c >> 8);
        }
    }
    if (d != old) targets[a] = d;
}

RWTexture2D<unorm float4> picture : register(u1);
RWStructuredBuffer<uint> result : register(u2);   // pixels that differ; the smallest x, y; the largest x, y

[numthreads(16, 16, 1)]
void show(uint3 p : SV_DispatchThreadID)          // the finished screen as a texture, for present.hlsl; from: the scale of what is in `targets`
{
    if (any(p.xy >= size * scale)) return;
    uint2 q = from == 1 ? p.xy / scale : p.xy;
    picture[p.xy] = float4(split(targets[screen * from * from + q.y * size.x * from + q.x]).zyx / 255.0, 1);
}
[numthreads(16, 16, 1)]
void show_tiles(uint3 group : SV_GroupID, uint3 l : SV_GroupThreadID)       // .. only the tiles that have been drawn into since the last one: `lists` has their places, x | y << 16
{
    const uint t = lists[group.x];
    const uint2 p = uint2(t & 0xffff, t >> 16) * 16 * scale + uint2(group.y % scale, group.y / scale) * 16 + l.xy;
    if (any(p >= size * scale)) return;
    picture[p] = float4(split(targets[screen * scale * scale + p.y * size.x * scale + p.x]).zyx / 255.0, 1);
}
[numthreads(16, 16, 1)]
void enlarge(uint3 l : SV_DispatchThreadID)       // size: of rows that the CPU has sent, `at`: where they are in the targets of scale 1
{
    if (any(l.xy >= size * scale)) return;
    targets[at * scale * scale + l.y * size.x * scale + l.x] = plain[at + l.y / scale * size.x + l.x / scale];
}
[numthreads(16, 16, 1)]
void check(uint3 l : SV_DispatchThreadID)         // scale 1: against the CPU's picture; its highest byte means nothing on a screen.  Larger: against the screen of scale 1
{
    if (any(l.xy >= size * scale)) return;
    uint2 p = l.xy / scale;
    uint n = p.y * size.x + p.x, other = scale == 1 ? targets[reference + n] : plain[screen + n];
    if (((targets[screen * scale * scale + l.y * size.x * scale + l.x] ^ other) & 0xffffff) == 0) return;
    InterlockedAdd(result[0], 1);
    InterlockedMin(result[1], p.x); InterlockedMin(result[2], p.y); InterlockedMax(result[3], p.x); InterlockedMax(result[4], p.y);
}
