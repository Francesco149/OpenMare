// mirror.hlsl: the SGL's drawing code for the graphics card (shaders.h is made from this by tools/shaders.py).  A pixel walks through the list of calls that
// touch its tile of 16 x 16, in the game's order, in whole numbers: the formulas of src/p3/manual/sgl_blit.c, sgl_stretch.c and sgl_fill.c, so the same result.
// mirror_card.cpp makes the lists; one dispatch draws everything up to the next place where a surface is read that has been drawn into.
struct Op { uint kind, fetch, src, pitch; int4 rect; int2 at, step; uint colour, key, palette, mask; int2 last; uint2 unused; };
struct Tile { uint target, pitch; int2 place, size; uint first, count; };
StructuredBuffer<Op> ops : register(t0);
StructuredBuffer<Tile> tiles : register(t1);
StructuredBuffer<uint> lists : register(t2);
ByteAddressBuffer store : register(t3);           // pictures and palettes
RWStructuredBuffer<uint> targets : register(u0);  // the surfaces that are drawn into, one behind the other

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
#define LINE 1
#define STEEP 2
#define UP 4
#define DIAGONAL 8

uint4 split(uint p) { return uint4(p, p >> 8, p >> 16, p >> 24) & 255; }
uint join(uint4 c) { c = min(c, 255); return c.x | c.y << 8 | c.z << 16 | c.w << 24; }
uint byte_at(uint a) { return store.Load(a & ~3u) >> (a & 3) * 8 & 255; }

int4 corner(Op o, int2 p)
{
    uint n = p.y * o.pitch + p.x;
    return (int4)split(o.fetch == SMOOTH ? store.Load(o.src + n * 4) : targets[o.src + n]) << 7;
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
void draw(uint3 group : SV_GroupID, uint3 l : SV_GroupThreadID)
{
    Tile t = tiles[group.x];
    int2 p = t.place + int2(l.xy);
    if (any(p >= t.size)) return;
    uint a = t.target + p.y * t.pitch + p.x, old = targets[a], d = old;
    for (uint i = 0; i < t.count; i++) {
        Op o = ops[lists[t.first + i]];
        if (any(p < o.rect.xy) || any(p >= o.rect.zw)) continue;
        uint s = o.colour;
        uint4 v = 0, c = split(o.colour), e = split(d);
        if (o.kind < FILL) {
            int2 n = p - o.rect.xy;
            if (o.fetch >= SMOOTH && o.fetch != SWAPPED) v = smooth(o, n);
            else {
                if (o.fetch == SWAPPED) {         // of every four pixels the middle two change places, in whole groups of four from column `at` on (engine quirk 119)
                    int first = (o.at.x + n.y * o.at.y) & 1, k = n.x - first, all = o.rect.z - o.rect.x - first;
                    if (all > 4 && k >= 0 && k < (all & ~3)) n.x += (k & 3) == 1 ? 1 : (k & 3) == 2 ? -1 : 0;
                    s = targets[o.src + n.y * o.pitch + n.x];
                } else {
                    int2 q = o.at + n * o.step >> 16;
                    uint k = q.y * o.pitch + q.x;
                    if (o.fetch == PIXELS) s = store.Load(o.src + k * 4);
                    else if (o.fetch == TARGET) s = targets[o.src + k];
                    else {
                        s = store.Load(o.palette + byte_at(o.src + k) * 4);
                        if (o.fetch == MASKED) s = s & 0xffffff | byte_at(o.mask + k) << 24;
                    }
                }
                v = split(s);
            }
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

cbuffer C : register(b0) { uint screen, reference; uint2 size; };
RWTexture2D<unorm float4> picture : register(u1);
RWStructuredBuffer<uint> result : register(u2);   // pixels that differ; the smallest x, y; the largest x, y

[numthreads(16, 16, 1)]
void show(uint3 p : SV_DispatchThreadID)          // the finished screen as a texture, for present.hlsl
{
    if (any(p.xy >= size)) return;
    picture[p.xy] = float4(split(targets[screen + p.y * size.x + p.x]).zyx / 255.0, 1);
}
[numthreads(16, 16, 1)]
void check(uint3 p : SV_DispatchThreadID)         // against the CPU's picture; its highest byte means nothing on a screen
{
    if (any(p.xy >= size)) return;
    uint n = p.y * size.x + p.x;
    if (((targets[screen + n] ^ targets[reference + n]) & 0xffffff) == 0) return;
    InterlockedAdd(result[0], 1);
    InterlockedMin(result[1], p.x); InterlockedMin(result[2], p.y); InterlockedMax(result[3], p.x); InterlockedMax(result[4], p.y);
}
