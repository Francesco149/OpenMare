/* pointer.c: the game's pointer as a real one of Windows.
 *
 * The game draws its feather (texture 15000) or text cursor (15001) into the picture, so it moves 50 times a second and one picture late.  Here the same
 * texture becomes a cursor of Windows in the size it would have in the picture; it then follows the mouse at once, also while the game is busy.
 * The way in is anim2d_draw_frame@0x4ad680, which the main loop calls for the pointer last of all: not called means there is none to be seen. */
#include "display.h"

typedef struct { uint32_t vt, cls, key, node[3]; uint8_t *pixels; uint32_t *palette; uint16_t w, h; uint8_t bytes, pad[3]; int32_t stride; uint32_t gap[2], flags; } sgl_surface;      /* docs/findings/ddraw-dll.md */
typedef struct { const sgl_surface *tex; int32_t r[4], hx, hy; int vw, w; } look;       /* what a cursor was made from: texture, rectangle, hot spot, scale */
#define LIST 0x6da5f0u
static look g_made; static int g_draws; static HCURSOR g_cursor;

static int (__attribute__((thiscall)) *real_draw)(uint8_t *, int, int, int, int, int);
static char (__attribute__((thiscall)) *const get_picture)(void *, int, int, const sgl_surface **, int32_t *) = (void *)0x4b3d50;

static int describe(uint8_t *a, int frame, int x, int y, look *l)
{
    int which = AT(int32_t, LIST + 0x214);
    if (which < 0 || which > 1 || a != AT(uint8_t *, LIST + 0x1e8 + 4 * which) || !*(int32_t *)(a + 0x94)) return 0;
    int layers = (*(int32_t **)(a + 0xa4))[frame], *id = (*(int32_t ***)(a + 0x98))[frame], *pic = (*(int32_t ***)(a + 0x9c))[frame], *at = (*(int32_t ***)(a + 0xa0))[frame];
    memset(l, 0, sizeof *l);
    if (layers != 1 || !get_picture((void *)0x6da820, id[0], pic[0], &l->tex, l->r) || !l->tex || !l->tex->pixels || l->tex->bytes != 4) return 0;
    l->r[2] = at[2]; l->r[3] = at[3];
    if (l->r[2] < 1 || l->r[3] < 1 || l->r[2] > 256 || l->r[3] > 256 || l->r[0] + l->r[2] > l->tex->w || l->r[1] + l->r[3] > l->tex->h) return 0;
    l->hx = AT(int32_t, 0x6dab50) - x - at[0]; l->hy = AT(int32_t, 0x6dab48) - y - at[1];
    return 1;
}

/* Every pixel of the cursor is the average of the area it covers in the game's: at scale 1 the same, else as sharp as the picture (present.hlsl) */
static HCURSOR make(const look *l, double s)
{
    int w = max(1, (int)(l->r[2] * s + 0.999)), h = max(1, (int)(l->r[3] * s + 0.999));
    BITMAPV5HEADER b = { .bV5Size = sizeof b, .bV5Width = w, .bV5Height = -h, .bV5Planes = 1, .bV5BitCount = 32, .bV5Compression = BI_BITFIELDS, .bV5RedMask = 0xff0000, .bV5GreenMask = 0xff00, .bV5BlueMask = 0xff,
        .bV5AlphaMask = 0xff000000 };
    uint32_t *out; HDC dc = GetDC(NULL);
    ICONINFO ii = { .fIcon = FALSE, .xHotspot = min(max((int)((l->hx + 0.5) * s), 0), w - 1), .yHotspot = min(max((int)((l->hy + 0.5) * s), 0), h - 1) };
    ii.hbmColor = CreateDIBSection(dc, (BITMAPINFO *)&b, DIB_RGB_COLORS, (void **)&out, NULL, 0);
    ReleaseDC(NULL, dc);
    if (!ii.hbmColor) return NULL;
    ii.hbmMask = CreateBitmap(w, h, 1, 1, NULL);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        double x0 = x / s, x1 = min((x + 1) / s, (double)l->r[2]), y0 = y / s, y1 = min((y + 1) / s, (double)l->r[3]), c[3] = { 0 }, al = 0;
        for (int v = (int)y0; v < y1; v++) for (int u = (int)x0; u < x1; u++) {
            uint32_t p = *(const uint32_t *)(l->tex->pixels + (l->r[1] + v) * l->tex->stride + (l->r[0] + u) * 4);
            double k = (min(u + 1.0, x1) - max((double)u, x0)) * (min(v + 1.0, y1) - max((double)v, y0)) * (p >> 24);
            al += k;
            for (int i = 0; i < 3; i++) c[i] += k * (p >> 8 * i & 255);
        }
        uint32_t q = (uint32_t)(al * s * s + 0.5) << 24;
        if (al > 0) for (int i = 0; i < 3; i++) q |= (uint32_t)(c[i] / al + 0.5) << 8 * i;
        out[y * w + x] = q;
    }
    HCURSOR r = CreateIconIndirect(&ii);
    DeleteObject(ii.hbmColor); DeleteObject(ii.hbmMask);
    return r;
}

static int __attribute__((thiscall)) my_draw(uint8_t *a, int frame, int dest, int x, int y, int z)
{
    look l;
    if (dest != -1 || !dp.hwnd || !describe(a, frame, x, y, &l)) return real_draw(a, frame, dest, x, y, z);
    RECT c;
    GetClientRect(dp.hwnd, &c);
    RECT v = dp_view(c.right, c.bottom, dp.w, dp.h);
    l.vw = v.right - v.left; l.w = dp.w;
    if (l.vw < 1) l.vw = l.w;                           /* minimized */
    if (memcmp(&l, &g_made, sizeof l)) {
        HCURSOR n = make(&l, (double)l.vw / l.w);
        if (!n) return real_draw(a, frame, dest, x, y, z);
        if (!g_cursor) om_log("display: the pointer is a cursor of Windows, %d x %d at scale %d/%d, hot spot %d,%d", l.r[2], l.r[3], l.vw, l.w, l.hx, l.hy);
        dp_cursor(n);
        if (g_cursor) DestroyCursor(g_cursor);
        g_cursor = n; g_made = l;
    }
    g_draws++;
    return 0;
}
static void tick(void)                                  /* between two frames: was there a pointer in the last one? */
{
    static int none;
    if (g_draws) { none = 0; dp_cursor(g_cursor); } else if (++none > 2) dp_cursor(NULL);
    g_draws = 0;
}
void dp_pointer_init(void)
{
    if (om_hook(0x4ad680, (void *)my_draw, (void **)&real_draw)) om_on_frame(tick);
    else dp.pointer = 0;
}
