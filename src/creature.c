/*
 * creature.c — the `.lcr` animated-sprite parser (FUN_00558770).
 *
 * Walks the `.lcr` body with a single forward cursor, mirroring the engine's
 * consumption EXACTLY (the cursor must stay aligned through the optional
 * shadow/flag blocks or the per-rotation frame records and the trailing main
 * `.aim` path land at the wrong offset). Stores the primary render path; the
 * shadow/flag/child blocks are consumed-and-discarded.
 *
 * Cursor discipline note: the engine reads u32 fields and advances either by
 * whole u32 words (`p++` on a uint*) or by raw byte counts (`(int)p + n`); the
 * two are mixed deliberately (the `.aim` path blocks are byte-counted, the
 * record blocks word-counted). Each NEED() below guards a read against the
 * blob end so a misunderstanding fails cleanly instead of reading OOB.
 *
 * See docs/findings/ingame-sim-objects.md §"The `.lcr` format + the `anim`
 * object" for the field-by-field map and the parser↔blit cross-validation.
 */
#include "creature.h"

#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Copy a length-prefixed `.aim` path block (raw bytes, NUL-terminated within
 * the block) to a fresh C string. */
static char *dup_path(const uint8_t *p, uint32_t blocklen)
{
    uint32_t n = 0;
    while (n < blocklen && p[n] != '\0') n++;   /* bounded strnlen */
    char *s = (char *)malloc(n + 1);
    if (!s) return NULL;
    memcpy(s, p, n);
    s[n] = '\0';
    return s;
}

int lcr_parse(const uint8_t *d, int len, lcr_anim_t *out)
{
    if (len < 0x1d || d[0] != 0x00 || d[1] != 0x06)     /* magic 0x0600 */
        return 0;

    out->type         = rd32(d + 4);
    out->colorkey     = rd32(d + 8);
    out->rotcount     = (int)rd32(d + 0x14);
    uint32_t rate     = rd32(d + 0x18);
    out->ms_per_frame = rate ? (int)(1000u / rate) : 0;
    if (out->ms_per_frame == 0) out->ms_per_frame = 1;
    out->flag         = d[0x1c];

    int rc = out->rotcount;
    if (rc < 1 || rc > 4096) return 0;                  /* sane bank count */

    const uint8_t *p = d + 0x1d, *end = d + len;
    /* Guard a read of `n` bytes against the blob end. Compares against the
     * remaining byte count (end-p stays >= 0 by induction: p only advances by
     * an already-NEED-checked amount), so it also rejects a negative int `n`
     * (which casts to a huge size_t) without overflowing the pointer. */
#define NEED(n) do { if ((size_t)(n) > (size_t)(end - p)) goto fail; } while (0)

    /* 1. anim-class vtable[1] sub-parse (FUN_00558e90): read N, skip N u32s
     *    — the same idiom as the .let sub-parse FUN_005512a0. */
    NEED(4);
    uint32_t n_skip = rd32(p); p += 4;
    NEED((size_t)n_skip * 4); p += (size_t)n_skip * 4;

    /* 2. anim+0x28 aux records: N0, then N0 × {u32,u32,u32}. */
    NEED(4);
    uint32_t n0 = rd32(p); p += 4;
    NEED((size_t)n0 * 12); p += (size_t)n0 * 12;

    /* 3. shadow block: byte length; if non-zero, the shadow `.aim` path. */
    NEED(4);
    uint32_t lshadow = rd32(p); p += 4;
    out->has_shadow = (lshadow != 0);
    if (lshadow) {
        NEED(lshadow);
        out->aim_shadow = dup_path(p, lshadow);
        p += lshadow;
    }

    /* 4. per-rotation banks of animation frames. */
    out->frame_count = (int *)calloc((size_t)rc, sizeof(int));
    out->frames      = (lcr_frame_t **)calloc((size_t)rc, sizeof(lcr_frame_t *));
    if (!out->frame_count || !out->frames) goto fail;

    for (int r = 0; r < rc; r++) {
        NEED(4);
        uint32_t fc = rd32(p); p += 4;
        out->frame_count[r] = (int)fc;
        if (fc) {
            out->frames[r] = (lcr_frame_t *)calloc((size_t)fc, sizeof(lcr_frame_t));
            if (!out->frames[r]) goto fail;
        }
        for (uint32_t f = 0; f < fc; f++) {
            /* per-frame anchor (read, not yet advanced past) */
            NEED(8);
            int16_t ax = (int16_t)rd32(p);
            int16_t ay = (int16_t)rd32(p + 4);

            /* anchor + optional shadow sub-rect are consumed together:
             * +2 words (anchor only) or +8 words (anchor + 6-word shadow). */
            if (out->has_shadow) { NEED(32); p += 32; }
            else                 { NEED(8);  p += 8;  }

            /* optional flag sub-animation: K, then K × {x1,y1,x2,y2}. */
            if (out->flag) {
                NEED(4);
                uint32_t k = rd32(p); p += 4;
                NEED((size_t)k * 16); p += (size_t)k * 16;
            }

            /* the main record: {x1,y1,x2,y2} → {src,wh,off}. */
            NEED(16);
            int32_t x1 = (int32_t)rd32(p),     y1 = (int32_t)rd32(p + 4);
            int32_t x2 = (int32_t)rd32(p + 8), y2 = (int32_t)rd32(p + 12);
            p += 16;

            lcr_frame_t *fr = &out->frames[r][f];
            fr->src_x = (int16_t)x1;
            fr->src_y = (int16_t)y1;
            fr->w     = (int16_t)(x2 - x1 + 1);
            fr->h     = (int16_t)(y2 - y1 + 1);
            fr->off_x = (int16_t)(x1 - ax);
            fr->off_y = (int16_t)(y1 - ay);
        }
    }

    /* 5. main texture block: byte length, then the `.aim` path. (The trailing
     *    child-sprite list after this is not needed for v1.) */
    NEED(4);
    uint32_t lmain = rd32(p); p += 4;
    if (lmain) {
        NEED(lmain);
        out->aim = dup_path(p, lmain);
        p += lmain;
    }

    return 1;

fail:
    lcr_anim_free(out);
    memset(out, 0, sizeof *out);
    return 0;
#undef NEED
}

int lcr_rot_for_orient(const lcr_anim_t *a, uint8_t orient)
{
    if (a->rotcount <= 1) return 0;
    return (((int)orient * a->rotcount + 0x80) >> 8) & (a->rotcount - 1);
}

const lcr_frame_t *lcr_frame(const lcr_anim_t *a, uint8_t orient, uint8_t sub)
{
    int r = lcr_rot_for_orient(a, orient);
    if (r < 0 || r >= a->rotcount || !a->frames) return NULL;
    int fc = a->frame_count[r];
    if (fc <= 0 || !a->frames[r]) return NULL;
    int s = sub;
    if (s >= fc) s = fc - 1;
    return &a->frames[r][s];
}

void lcr_anim_free(lcr_anim_t *a)
{
    if (!a) return;
    if (a->frames) {
        for (int r = 0; r < a->rotcount; r++)
            free(a->frames[r]);
        free(a->frames);
        a->frames = NULL;
    }
    free(a->frame_count); a->frame_count = NULL;
    free(a->aim);         a->aim = NULL;
    free(a->aim_shadow);  a->aim_shadow = NULL;
}
