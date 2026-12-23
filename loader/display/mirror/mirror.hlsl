// mirror.hlsl: the SGL's drawing code for the graphics card. A pixel walks through the list of calls that touch its tile of 16 x 16, in the game's order, in
// whole numbers: the same formulas as src/p3/manual/sgl_blit.c, sgl_stretch.c, sgl_fill.c, so the same result. One dispatch draws everything up to the next
// place where a surface is read that has been drawn into (replay.cpp makes the lists).
struct Op { uint kind, fetch, src, pitch; int4 rect; int2 at, step; uint colour, key, palette, mask; int2 last; uint2 unused; };
struct Tile { uint target, pitch; int2 place, size; uint first, count; };
StructuredBuffer<Op> ops : register(t0);
StructuredBuffer<Tile> tiles : register(t1);
StructuredBuffer<uint> lists : register(t2);
ByteAddressBuffer store : register(t3);           // pictures and palettes
RWStructuredBuffer<uint> targets : register(u0);  // the surfaces that are drawn into, one behind the other
cbuffer C : register(b0) { uint first_tile, across, unused0, unused1; };

#define KEY 0
#define BLEND 1
#define COPY 2
#define ADD 3
#define ADD_COLOUR 4
#define MUL 5
#define MUL_COLOUR 6
#define MUL2 7
#define FILL 8
#define FILL_ADD 9
#define FILL_MUL 10
#define PIXELS 0
#define INDEXED 1
#define MASKED 2
#define TARGET 3
#define SMOOTH 4

uint4 split(uint p) { return uint4(p, p >> 8, p >> 16, p >> 24) & 255; }
uint join(uint4 c) { c = min(c, 255); return c.x | c.y << 8 | c.z << 16 | c.w << 24; }
uint byte_at(uint a) { return store.Load(a & ~3u) >> (a & 3) * 8 & 255; }

int4 corner(Op o, int2 p) { return (int4)split(store.Load(o.src + (p.y * o.pitch + p.x) * 4)) << 7; }
uint4 smooth(Op o, int2 at)                        // positions with 15 bits of fraction, every product cut
{
    int2 p = at >> 15, f = at & 0x7fff, n = min(p + 1, max(o.last, p));
    int4 a = corner(o, p), b = corner(o, int2(n.x, p.y)), c = corner(o, int2(p.x, n.y)), d = corner(o, n);
    int4 left = ((c - a) * f.y >> 16) + (a >> 1), right = ((d - b) * f.y >> 16) + (b >> 1);
    return (uint4)(((right - left) * f.x >> 16) + (left >> 1) >> 5) & 0xffff;
}

[numthreads(16, 16, 1)]
void cs(uint3 group : SV_GroupID, uint3 l : SV_GroupThreadID)
{
    Tile t = tiles[first_tile + group.y * across + group.x];
    int2 p = t.place + int2(l.xy);
    if (t.count == 0 || any(p >= t.size)) return;
    uint a = t.target + p.y * t.pitch + p.x, old = targets[a], d = old;
    for (uint i = 0; i < t.count; i++) {
        Op o = ops[lists[t.first + i]];
        if (any(p < o.rect.xy) || any(p >= o.rect.zw)) continue;
        uint s = o.colour;
        uint4 v = 0, c = split(o.colour), e = split(d);
        if (o.kind < FILL) {
            int2 at = o.at + (p - o.rect.xy) * o.step, q = at >> 16;
            uint n = q.y * o.pitch + q.x;
            if (o.fetch == SMOOTH) v = smooth(o, at);
            else {
                if (o.fetch == PIXELS) s = store.Load(o.src + n * 4);
                else if (o.fetch == TARGET) s = targets[o.src + n];
                else {
                    s = store.Load(o.palette + byte_at(o.src + n) * 4);
                    if (o.fetch == MASKED) s = s & 0xffffff | byte_at(o.mask + n) << 24;
                }
                v = split(s);
            }
            if (o.kind == KEY) { if (s != o.key) d = s; }
            else if (o.kind == COPY) d = o.fetch == SMOOTH ? join(v & 0x8000 ? 0 : v) : s;
            else if (o.kind == BLEND) { v = v * c >> 8; d = join((v * v.w + e * (256 - v.w) & 0xffff) >> 8); }
            else if (o.kind == ADD) d = join(v + e);
            else if (o.kind == ADD_COLOUR) d = join((v * c >> 8) + e);
            else if (o.kind == MUL) d = join((v * e & 0xffff) >> 8);
            else if (o.kind == MUL_COLOUR) d = join((v * c >> 8) * e >> 8);
            else d = join((v * e & 0xffff) >> 7);
        }
        else if (o.kind == FILL) { uint4 plus = c * c.w >> 8; plus.w = 255; d = join((e * (255 - c.w) >> 8) + plus); if (c.w == 255) d = o.colour | 0xff000000; }
        else if (o.kind == FILL_ADD) d = join(e + uint4(c.rgb, 255));
        else d = join(e * c >> 8);
    }
    if (d != old) targets[a] = d;
}
