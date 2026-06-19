/*
 * test_creature.c — the `.lcr` creature-sprite parser (src/creature.c).
 *
 * Two tiers (mirrors test_town.c):
 *   1. a hand-built minimal `.lcr` exercises the cursor walk + the
 *      {x1,y1,x2,y2} → {src,wh,off} record transform with exact expectations;
 *   2. the real markt.lcr / armbrust.lcr fixtures (SKIP when absent — they're
 *      gitignored game bytes; `make -C tests fixtures` extracts them) prove the
 *      byte-walk stays aligned through the optional shadow/flag blocks: the
 *      trailing main `.aim` path lands exactly, which only happens if every
 *      preceding block was consumed correctly.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "creature.h"

static int failures = 0;
static int total = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

/* --- tiny little-endian byte-buffer builder for the synthetic .lcr --- */
static uint8_t  buf[256];
static int      bp;
static void u8_(uint8_t v)  { buf[bp++] = v; }
static void u16_(uint16_t v){ buf[bp++] = v & 0xff; buf[bp++] = v >> 8; }
static void u32_(uint32_t v){ for (int i = 0; i < 4; i++) buf[bp++] = (v >> (8*i)) & 0xff; }

static void test_synthetic(void)
{
    bp = 0;
    /* header (0x1d bytes) */
    u16_(0x0600);          /* @0x00 magic                       */
    u16_(0);               /* @0x02 unread                      */
    u32_(7);               /* @0x04 type                        */
    u32_(0xffff00ff);      /* @0x08 colorkey                    */
    u32_(0);               /* @0x0c aux                         */
    u32_(0);               /* @0x10 aux                         */
    u32_(1);               /* @0x14 rotcount = 1                */
    u32_(10);              /* @0x18 rate = 10  → 100 ms/frame   */
    u8_(0);                /* @0x1c flag = 0                    */
    /* body */
    u32_(0);               /* sub-parse N = 0                   */
    u32_(0);               /* N0 = 0 aux records                */
    u32_(0);               /* Lshadow = 0 (no shadow)           */
    u32_(1);               /* rotation 0: framecount = 1        */
    u32_(2); u32_(3);      /* frame 0 anchor (ax=2, ay=3)       */
    u32_(5); u32_(7);      /* main x1=5, y1=7 ...               */
    u32_(14); u32_(26);    /*      x2=14, y2=26 → w=10,h=20     */
    u32_(9);               /* Lmain = 9                         */
    memcpy(buf + bp, "test.aim", 9); bp += 9;   /* path + NUL   */

    lcr_anim_t a; memset(&a, 0, sizeof a);
    int ok = lcr_parse(buf, bp, &a);
    EXPECT(ok == 1, "synthetic parse failed");
    EXPECT(a.type == 7, "type=%u", a.type);
    EXPECT(a.colorkey == 0xffff00ff, "key=0x%08x", a.colorkey);
    EXPECT(a.rotcount == 1, "rotcount=%d", a.rotcount);
    EXPECT(a.ms_per_frame == 100, "ms=%d", a.ms_per_frame);
    EXPECT(a.has_shadow == 0, "has_shadow=%d", a.has_shadow);
    EXPECT(a.flag == 0, "flag=%d", a.flag);
    EXPECT(a.frame_count && a.frame_count[0] == 1, "fc[0]=%d",
           a.frame_count ? a.frame_count[0] : -1);
    const lcr_frame_t *f = lcr_frame(&a, 0, 0);
    EXPECT(f != NULL, "frame(0,0) NULL");
    if (f) {
        EXPECT(f->src_x == 5 && f->src_y == 7, "src=(%d,%d)", f->src_x, f->src_y);
        EXPECT(f->w == 10 && f->h == 20, "wh=(%d,%d)", f->w, f->h);
        EXPECT(f->off_x == 3 && f->off_y == 4, "off=(%d,%d)", f->off_x, f->off_y);
    }
    EXPECT(a.aim && strcmp(a.aim, "test.aim") == 0, "aim=%s",
           a.aim ? a.aim : "(null)");
    lcr_anim_free(&a);

    /* magic guard: a .let-magic blob must be rejected. */
    buf[0] = 0x00; buf[1] = 0x52;
    lcr_anim_t b; memset(&b, 0, sizeof b);
    EXPECT(lcr_parse(buf, bp, &b) == 0, "accepted .let magic");
    lcr_anim_free(&b);
}

static uint8_t *slurp(const char *path, int *len_out)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (n <= 0) { fclose(fp); return NULL; }
    uint8_t *b = (uint8_t *)malloc((size_t)n);
    if (b && fread(b, 1, (size_t)n, fp) != (size_t)n) { free(b); b = NULL; }
    fclose(fp);
    if (len_out) *len_out = (int)n;
    return b;
}

/* Parse a real .lcr fixture; assert the header + that the cursor walk reaches
 * the expected trailing main `.aim`. */
static void test_real(const char *name, int exp_type, uint32_t exp_key,
                      int exp_rot, int exp_shadow, const char *aim_needle)
{
    char path[512];
    snprintf(path, sizeof path, "%s/tests/fixtures/lcr/%s", OPENMARE_ROOT, name);
    int len = 0;
    uint8_t *blob = slurp(path, &len);
    if (!blob) {
        printf("  SKIP real %s fixture (absent; `make -C tests fixtures`)\n", name);
        return;
    }
    lcr_anim_t a; memset(&a, 0, sizeof a);
    int ok = lcr_parse(blob, len, &a);
    EXPECT(ok == 1, "%s: parse failed", name);
    if (ok) {
        EXPECT(a.type == (uint32_t)exp_type, "%s: type=%u (want %d)",
               name, a.type, exp_type);
        EXPECT(a.colorkey == exp_key, "%s: key=0x%08x (want 0x%08x)",
               name, a.colorkey, exp_key);
        EXPECT(a.rotcount == exp_rot, "%s: rotcount=%d (want %d)",
               name, a.rotcount, exp_rot);
        /* rotcount must be a power of two (the blit masks & (rotcount-1)). */
        EXPECT((a.rotcount & (a.rotcount - 1)) == 0, "%s: rotcount %d not pow2",
               name, a.rotcount);
        EXPECT(a.has_shadow == exp_shadow, "%s: has_shadow=%d (want %d)",
               name, a.has_shadow, exp_shadow);
        /* the cursor-alignment proof: the main texture is the LAST thing read,
         * so a correct path here means every preceding block was consumed. */
        EXPECT(a.aim && strstr(a.aim, aim_needle) != NULL,
               "%s: main aim=%s (want substring '%s')",
               name, a.aim ? a.aim : "(null)", aim_needle);
        /* at least one populated bank with a sane frame. */
        int nonempty = 0;
        for (int r = 0; r < a.rotcount; r++) {
            if (a.frame_count[r] > 0) {
                nonempty++;
                const lcr_frame_t *f = &a.frames[r][0];
                EXPECT(f->w > 0 && f->h > 0 && f->w < 4096 && f->h < 4096,
                       "%s: bank %d frame0 wh=(%d,%d)", name, r, f->w, f->h);
                break;
            }
        }
        EXPECT(nonempty > 0, "%s: no populated rotation banks", name);
    }
    lcr_anim_free(&a);
    free(blob);
}

int main(void)
{
    printf("test_creature: .lcr creature-sprite parser\n");
    test_synthetic();
    /* markt: type 5, magenta key, 8 banks, has shadow, main `_X_markt_tp_8.aim`. */
    test_real("markt.lcr",    5,  0xffff00ff, 8, 1, "markt_tp");
    /* armbrust (crossbowman NPC): type 10, no colorkey, 8 banks. */
    test_real("armbrust.lcr", 10, 0x00000000, 8, 1, "armbrust");

    printf("%d/%d checks passed\n", total - failures, total);
    if (failures) { fprintf(stderr, "FAILED (%d)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
