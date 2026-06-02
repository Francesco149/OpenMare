/*
 * test_glcfg.c — minimal native test for src/glcfg.c.
 *
 * Build + run:
 *   cd src && i686-w64-mingw32-gcc -I . ../tests/test_glcfg.c glcfg.c \
 *     -DUNICODE=0 -D_UNICODE=0 -DWINVER=0x0500 -D_WIN32_WINNT=0x0500 \
 *     -o /tmp/test_glcfg.exe && /tmp/test_glcfg.exe
 *
 * Each TEST writes a controlled gl.cfg / game.ini into a temp dir,
 * chdirs into it, calls glcfg_load, then asserts on the parsed
 * fields.  Exits 0 on full pass, 1 on first failure.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <direct.h>

#include "glcfg.h"

static int failures = 0;
static int total    = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

static void write_file(const char *path, const char *content)
{
    FILE *fp = fopen(path, "w");
    if (!fp) { perror(path); exit(2); }
    fputs(content, fp);
    fclose(fp);
}

static void rm_if(const char *path) { remove(path); }

static char g_tmpdir[MAX_PATH];

static void setup_tmpdir(void)
{
    char tmp[MAX_PATH];
    GetTempPathA(sizeof tmp, tmp);
    sprintf(g_tmpdir, "%sopenmare-glcfg-test-%u", tmp, (unsigned)GetCurrentProcessId());
    _mkdir(g_tmpdir);
    if (_chdir(g_tmpdir) != 0) { perror("chdir tmpdir"); exit(2); }
}

static void teardown_tmpdir(void)
{
    rm_if("gl.cfg");
    rm_if("game.ini");
    _rmdir(g_tmpdir);
}

static void test_defaults_empty_dir(void)
{
    fprintf(stderr, "test_defaults_empty_dir\n");
    rm_if("gl.cfg");
    rm_if("game.ini");
    glcfg_t cfg = {0};
    glcfg_load(&cfg);
    EXPECT(strcmp(cfg.dll, "ddraw_dll.dll") == 0, "dll=%s", cfg.dll);
    EXPECT(cfg.fullscreen   == 0, "fullscreen=%d",   cfg.fullscreen);
    EXPECT(cfg.force_redraw == 0, "force_redraw=%d", cfg.force_redraw);
    EXPECT(cfg.use_flip     == 0, "use_flip=%d",     cfg.use_flip);
    EXPECT(cfg.smp_rate     == 22050, "smp_rate=%d", cfg.smp_rate);
    EXPECT(cfg.smp_bits     == 16,    "smp_bits=%d", cfg.smp_bits);
    EXPECT(cfg.smp_channels == 2,     "smp_channels=%d", cfg.smp_channels);
    EXPECT(cfg.col_depth    == 32,    "col_depth=%d",    cfg.col_depth);
    /* Drop-in default is 1280x1024 (the in-game framing ground-truth res);
     * a Size-less gl.cfg keeps it (an absent Size key no longer forces
     * 800x600). Override path is covered by test_full_glcfg's Size=1024 768. */
    EXPECT(cfg.width        == 1280,  "width=%d",   cfg.width);
    EXPECT(cfg.height       == 1024,  "height=%d",  cfg.height);
}

static void test_gog_minimal_glcfg(void)
{
    fprintf(stderr, "test_gog_minimal_glcfg\n");
    write_file("gl.cfg",
               "BEGIN D3D\n"
               "TextureCacheSize = 48000000\n"
               "END\n");
    rm_if("game.ini");
    glcfg_t cfg = {0};
    glcfg_load(&cfg);
    /* GOG install has no DLL/FullScreen/ForceRedraw/UseFlip keys —
     * all defaults should hold. */
    EXPECT(strcmp(cfg.dll, "ddraw_dll.dll") == 0, "dll=%s", cfg.dll);
    EXPECT(cfg.fullscreen == 0, "fullscreen=%d", cfg.fullscreen);
}

static void test_full_glcfg(void)
{
    fprintf(stderr, "test_full_glcfg\n");
    write_file("gl.cfg",
               "BEGIN D3D\n"
               "DLL = my_renderer.dll\n"
               "FullScreen = 1\n"
               "ForceRedraw = 1\n"
               "UseFlip = 1\n"
               "TextureCacheSize = 48000000\n"
               "END\n");
    rm_if("game.ini");
    glcfg_t cfg = {0};
    glcfg_load(&cfg);
    EXPECT(strcmp(cfg.dll, "my_renderer.dll") == 0, "dll=%s", cfg.dll);
    EXPECT(cfg.fullscreen   == 1, "fullscreen=%d", cfg.fullscreen);
    EXPECT(cfg.force_redraw == 1, "force_redraw=%d", cfg.force_redraw);
    EXPECT(cfg.use_flip     == 1, "use_flip=%d", cfg.use_flip);
}

static void test_bool_words(void)
{
    fprintf(stderr, "test_bool_words\n");
    write_file("gl.cfg",
               "FullScreen = yes\n"
               "ForceRedraw = TRUE\n"
               "UseFlip = on\n");
    rm_if("game.ini");
    glcfg_t cfg = {0};
    glcfg_load(&cfg);
    EXPECT(cfg.fullscreen   == 1, "fullscreen=%d (yes)", cfg.fullscreen);
    EXPECT(cfg.force_redraw == 1, "force_redraw=%d (TRUE)", cfg.force_redraw);
    EXPECT(cfg.use_flip     == 1, "use_flip=%d (on)", cfg.use_flip);
}

static void test_game_ini(void)
{
    fprintf(stderr, "test_game_ini\n");
    rm_if("gl.cfg");
    write_file("game.ini",
               "[SGL]\n"
               "SmpRate = 44100\n"
               "SmpBits = 8\n"
               "SmpChannels = 1\n"
               "ColDepth = 16\n"
               "Size = 1024 768\n");
    glcfg_t cfg = {0};
    glcfg_load(&cfg);
    EXPECT(cfg.smp_rate     == 44100, "smp_rate=%d", cfg.smp_rate);
    EXPECT(cfg.smp_bits     == 8,     "smp_bits=%d", cfg.smp_bits);
    EXPECT(cfg.smp_channels == 1,     "smp_channels=%d", cfg.smp_channels);
    EXPECT(cfg.col_depth    == 16,    "col_depth=%d", cfg.col_depth);
    EXPECT(cfg.width        == 1024,  "width=%d",     cfg.width);
    EXPECT(cfg.height       == 768,   "height=%d",    cfg.height);
}

static void test_game_ini_clamps(void)
{
    fprintf(stderr, "test_game_ini_clamps\n");
    rm_if("gl.cfg");
    write_file("game.ini",
               "[SGL]\n"
               "SmpRate = 99999\n"     /* clamp to 44100 */
               "SmpBits = 99\n"        /* clamp to 16 */
               "SmpChannels = 99\n");  /* clamp to 2 */
    glcfg_t cfg = {0};
    glcfg_load(&cfg);
    EXPECT(cfg.smp_rate     == 44100, "smp_rate=%d", cfg.smp_rate);
    EXPECT(cfg.smp_bits     == 16,    "smp_bits=%d", cfg.smp_bits);
    EXPECT(cfg.smp_channels == 2,     "smp_channels=%d", cfg.smp_channels);

    write_file("game.ini",
               "[SGL]\n"
               "SmpRate = 100\n"       /* clamp up to 11025 */
               "SmpBits = 3\n"         /* clamp up to 8 */
               "SmpChannels = 0\n");   /* clamp up to 1 */
    memset(&cfg, 0, sizeof cfg);
    glcfg_load(&cfg);
    EXPECT(cfg.smp_rate     == 11025, "smp_rate=%d", cfg.smp_rate);
    EXPECT(cfg.smp_bits     == 8,     "smp_bits=%d", cfg.smp_bits);
    EXPECT(cfg.smp_channels == 1,     "smp_channels=%d", cfg.smp_channels);

    write_file("game.ini",
               "[SGL]\n"
               "SmpRate = 30000\n");  /* not a multiple of 11025 → snap to 22050 */
    memset(&cfg, 0, sizeof cfg);
    glcfg_load(&cfg);
    EXPECT(cfg.smp_rate     == 22050, "smp_rate=%d (snap)", cfg.smp_rate);
}

int main(void)
{
    setup_tmpdir();
    test_defaults_empty_dir();
    test_gog_minimal_glcfg();
    test_full_glcfg();
    test_bool_words();
    test_game_ini();
    test_game_ini_clamps();
    teardown_tmpdir();

    fprintf(stderr, "\n%d/%d passed (%d failed)\n",
            total - failures, total, failures);
    return failures > 0 ? 1 : 0;
}
