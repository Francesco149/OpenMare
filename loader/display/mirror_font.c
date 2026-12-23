/* mirror_font.c: the game's fonts N times as large, for sharp text at scale N.  Same cells, same widths, same weight: only the edges are new.
 *
 * A letter of the game is a coverage picture: a pixel says how much of it is black.  Wanted is the shape that has this coverage and an even edge:
 *   1. the letter enlarged with a cubic curve (soft)
 *   2. six times: smooth it by a third of a pixel (corners of the pixel grid go), make it steeper (edges come back), and correct it until every pixel of the game has
 *      its own coverage again (nothing gets thinner, bolder or moves)
 * at twice the size that is needed, then two by two into one.  Nothing is kept on the disk: a font takes a tenth of a second or less, on a thread of low priority. */
#include "display.h"
#include "mirror.h"
#include <math.h>
#include <stdlib.h>

enum { PAD = 2 };                                       /* empty pixels around a cell, so that its edge is an edge like others */
typedef struct { m_font f; uint8_t *from, *made[SCALES + 1]; volatile LONG wanted[SCALES + 1], done[SCALES + 1]; } font;
static font g_font[FONTS];
static HANDLE g_wake;

static float clamp(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
/* each row of n (rows of them) from `in` to k times as many in `out`, with the columns and rows changed over: two times that is the picture enlarged */
static void stretch(const float *in, int n, int rows, int k, int cubic, float *out)
{
    for (int i = 0; i < n * k; i++) {
        const float at = (i + 0.5f) / k - 0.5f; const int a = (int)floorf(at); const float t = at - a, t2 = t * t, t3 = t2 * t;
        const float w[4] = { cubic ? -0.5f * t + t2 - 0.5f * t3 : 0, cubic ? 1 - 2.5f * t2 + 1.5f * t3 : 1 - t, cubic ? 0.5f * t + 2 * t2 - 1.5f * t3 : t, cubic ? 0.5f * t3 - 0.5f * t2 : 0 };
        int x[4];
        for (int j = 0; j < 4; j++) x[j] = a - 1 + j < 0 ? 0 : a - 1 + j >= n ? n - 1 : a - 1 + j;
        for (int y = 0; y < rows; y++) { const float *r = in + y * n; out[i * rows + y] = r[x[0]] * w[0] + r[x[1]] * w[1] + r[x[2]] * w[2] + r[x[3]] * w[3]; }
    }
}
static void smooth(const float *in, int n, int rows, const float *w, int r, float *out)         /* the same way over, not enlarged */
{
    for (int y = 0; y < rows; y++) for (int i = 0; i < n; i++) {
        float s = 0;
        for (int j = -r; j <= r; j++) if (i + j >= 0 && i + j < n) s += in[y * n + i + j] * w[j + r];
        out[i * rows + y] = s;
    }
}
static void shrink(const float *in, int w, int h, int k, float *out)     /* w x h: of the result */
{
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float s = 0;
        for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) s += in[(y * k + j) * w * k + x * k + i];
        out[y * w + x] = s / (k * k);
    }
}
static void cell(const float *in, int w, int h, int k, float *x, float *t, float *small)        /* x, t: w k x h k */
{
    const int W = w * k, H = h * k, n = W * H;
    stretch(in, w, h, k, 1, t); stretch(t, h, W, k, 1, x);
    for (int i = 0; i < n; i++) x[i] = clamp(x[i]);
    for (int turn = 0; turn < 6; turn++) {
        const float sigma = 0.35f * k * (turn < 3 ? 1 : 0.7f); const int r = (int)ceilf(sigma * 2.5f);
        float g[33], all = 0;
        for (int j = -r; j <= r; j++) all += g[j + r] = expf(-j * j / (2 * sigma * sigma));
        for (int j = 0; j <= 2 * r; j++) g[j] /= all;
        smooth(x, W, H, g, r, t); smooth(t, H, W, g, r, x);
        for (int i = 0; i < n; i++) x[i] = clamp((x[i] - 0.5f) * 1.8f + 0.5f);
        for (int again = 0; again < 2; again++) {
            shrink(x, w, h, k, small);
            for (int i = 0; i < w * h; i++) small[i] = in[i] - small[i];
            float *d = small + w * h, *e = d + n;
            stretch(small, w, h, k, 0, e); stretch(e, h, W, k, 0, d);
            for (int i = 0; i < n; i++) x[i] = clamp(x[i] + d[i]);
        }
    }
}
static int make(font *o, int scale)
{
    const m_font f = o->f; const int fine = f.cell_h > 40 ? 1 : 2, k = scale * fine, w = f.cell_w + 2 * PAD, h = f.cell_h + 2 * PAD, W = f.w * scale;
    uint8_t *to = VirtualAlloc(NULL, (W * f.h * scale + 3) & ~3, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    float *b = malloc((2 * w * h + 4 * w * h * k * k) * sizeof *b);
    if (!to || !b) { free(b); if (to) VirtualFree(to, 0, MEM_RELEASE); return 0; }
    float *in = b, *small = in + w * h, *x = small + w * h + 2 * w * h * k * k, *t = x + w * h * k * k;
    for (int c = 0; c + f.cell_w <= f.w; c += f.cell_w) {
        int any = 0;
        memset(in, 0, w * h * sizeof *in);
        for (int j = 0; j < f.cell_h && j < f.h; j++) for (int i = 0; i < f.cell_w; i++) { const int v = o->from[j * f.w + c + i]; any |= v; in[(j + PAD) * w + i + PAD] = v / 255.0f; }
        if (!any) continue;
        cell(in, w, h, k, x, t, small);
        shrink(x, w * scale, h * scale, fine, t);
        for (int j = 0; j < f.cell_h * scale && j < f.h * scale; j++) for (int i = 0; i < f.cell_w * scale; i++)
            to[j * W + c * scale + i] = (uint8_t)(t[(j + PAD * scale) * w * scale + i + PAD * scale] * 255 + 0.5f);
    }
    free(b);
    o->made[scale] = to;
    return 1;
}
static DWORD WINAPI work(void *u)
{
    (void)u;
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        for (int i = 0; i < FONTS; i++) for (int s = 2; s <= SCALES; s++) if (g_font[i].wanted[s] && !g_font[i].done[s]) {
            const DWORD t = GetTickCount();
            if (!make(&g_font[i], s)) { om_log("mirror: no memory for larger letters"); g_font[i].wanted[s] = 0; continue; }
            InterlockedExchange(&g_font[i].done[s], 1);
            om_log("mirror: font %d is there %d times as large, %lu ms", i, s, GetTickCount() - t);
            dp_present_wake();
        }
    }
    return 0;
}
void font_want(const m_font *f, int scale)
{
    font *o = &g_font[f->font];
    if (scale < 2 || scale > SCALES || !f->cell_w || !f->cell_h || f->cell_h > 100 || o->wanted[scale]) return;
    if (!o->from) {                                     /* the first time; the game never changes them */
        if (!(o->from = malloc(f->w * f->h))) return;
        memcpy(o->from, f + 1, f->w * f->h);
        o->f = *f;
    }
    if (f->w != o->f.w || f->h != o->f.h || memcmp(o->from, f + 1, f->w * f->h)) return;         /* another font than at first: stays as it is */
    if (!g_wake) {
        g_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
        HANDLE t = CreateThread(NULL, 0, work, NULL, 0, NULL);
        if (t) SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL), CloseHandle(t);
    }
    InterlockedExchange(&o->wanted[scale], 1);
    SetEvent(g_wake);
}
const uint8_t *font_made(int i, int scale, uint32_t *bytes)
{
    const font *o = &g_font[i];
    if (!o->done[scale]) return NULL;
    *bytes = (o->f.w * o->f.h * scale * scale + 3) & ~3;
    return o->made[scale];
}
