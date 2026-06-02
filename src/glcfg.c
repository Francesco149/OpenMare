/*
 * glcfg.c — port of retail's FUN_004bc010 settings parser.
 *
 * Parser behaviour (mirrored from retail Patrician3.exe, decompile of
 * FUN_004bc010):
 *
 * gl.cfg
 * ------
 *   fopen("<cwd>/gl.cfg", "r"), read lines up to 4096 chars, for each
 *   line strtok on " \t=\n":
 *     first token  = key   (matched against DLL/FullScreen/ForceRedraw/UseFlip)
 *     second token = value
 *   The BEGIN/END block headers + key=value pairs all get tokenised the
 *   same way; BEGIN/END themselves never match our keys so they're
 *   harmless.  TextureCacheSize is read elsewhere by the SGL DLL, not
 *   here.
 *
 *   FullScreen / ForceRedraw / UseFlip values are parsed as int via
 *   sscanf("%d"); if that fails, they're matched against a true-value
 *   string list (yes / true / on — implied by retail's ppuVar11
 *   comparison loop against a small string table at PTR_DAT_006beccc).
 *   For the drop-in we only do the numeric form — gl.cfg in practice
 *   uses 0/1.
 *
 * game.ini
 * --------
 *   GetPrivateProfileIntA / GetPrivateProfileStringA against the [SGL]
 *   section.  Keys: SmpRate, SmpBits, SmpChannels, ColDepth, Size.
 *   Each numeric key has clamps + quantisation rules that we mirror
 *   verbatim.
 *
 * Defaults
 * --------
 *   The GOG install ships a minimal gl.cfg ("BEGIN D3D /
 *   TextureCacheSize = 48000000 / END") with none of our 4 keys, and
 *   no game.ini.  So the practical result on a stock install is all
 *   defaults (see glcfg.h for the list).
 */

#include "glcfg.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define LINE_MAX 4096

/* Build "<cwd>\<name>" in `out`.  GetPrivateProfile* with a relative
 * path searches C:\Windows\ (legacy compat), not the cwd — so we always
 * resolve to absolute paths before calling it.  Retail does the same via
 * FUN_0064f49c (path concatenation against the game dir). */
static void cwd_path(char *out, size_t out_sz, const char *name)
{
    DWORD n = GetCurrentDirectoryA((DWORD)out_sz, out);
    if (n == 0 || n >= out_sz) {
        strncpy(out, name, out_sz - 1);
        out[out_sz - 1] = '\0';
        return;
    }
    size_t len = strlen(out);
    if (len > 0 && out[len - 1] != '\\' && out[len - 1] != '/' &&
        len + 1 < out_sz) {
        out[len++] = '\\';
        out[len] = '\0';
    }
    strncat(out, name, out_sz - len - 1);
}

static void apply_defaults(glcfg_t *cfg)
{
    strncpy(cfg->dll, "ddraw_dll.dll", sizeof cfg->dll - 1);
    cfg->dll[sizeof cfg->dll - 1] = '\0';
    cfg->fullscreen   = 0;
    cfg->force_redraw = 0;
    cfg->use_flip     = 0;
    cfg->smp_rate     = 22050;   /* retail default 0x5622 */
    cfg->smp_bits     = 16;
    cfg->smp_channels = 2;
    cfg->col_depth    = 32;
    /* Drop-in deviation: 1280x1024 (the in-game framing ground-truth res, so
     * the scrollmap diffs 1:1 vs retail's anchor_INGAME out of the box) rather
     * than retail's 800x600 minimum.  Override with gl.cfg `Size W H`.
     * See main.c DEFAULT_WIDTH/HEIGHT + drop_in_defaults. */
    cfg->width        = 1280;
    cfg->height       = 1024;
    cfg->screensaver_active = 0;
    cfg->lowpower_active    = 0;
}

/* True if str is one of {"yes", "true", "on"} case-insensitive — the
 * compact list retail walks via ppuVar11 in the FullScreen/ForceRedraw/
 * UseFlip blocks.  Used as the second-chance parse when "%d" fails. */
static int parse_bool_word(const char *s)
{
    static const char *truthy[] = {"yes", "true", "on", NULL};
    for (int i = 0; truthy[i]; i++) {
        if (_stricmp(s, truthy[i]) == 0) return 1;
    }
    return 0;
}

/* Match one gl.cfg line against `key`.  If the first token == key
 * (case-sensitive — retail uses strcmp), write the second token into
 * out (up to out_sz bytes, NUL-terminated) and return 1.  Otherwise 0.
 * `line` is consumed in place (strtok mutates). */
static int line_get_value(char *line, const char *key,
                          char *out, size_t out_sz)
{
    const char *delim = " \t=\n\r";
    /* strtok mutates global state but the parser is single-threaded
     * (called from WinMain init only).  Same pattern as the retail
     * decompile (FUN_0063bd1a is strtok). */
    char *k = strtok(line, delim);
    if (!k || strcmp(k, key) != 0) return 0;
    char *v = strtok(NULL, delim);
    if (!v) return 0;
    strncpy(out, v, out_sz - 1);
    out[out_sz - 1] = '\0';
    return 1;
}

/* Scan gl.cfg once looking for `key`.  Returns 1 + writes into `out`
 * if found; 0 otherwise.  Caller is responsible for any clamping or
 * post-parse interpretation of the value. */
static int gl_cfg_lookup(const char *path, const char *key,
                         char *out, size_t out_sz)
{
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    char line[LINE_MAX];
    int found = 0;
    while (fgets(line, sizeof line, fp)) {
        /* line_get_value mutates line, so work on a copy each iter */
        char buf[LINE_MAX];
        strncpy(buf, line, sizeof buf - 1);
        buf[sizeof buf - 1] = '\0';
        if (line_get_value(buf, key, out, out_sz)) {
            found = 1;
            break;
        }
    }
    fclose(fp);
    return found;
}

static int parse_int_or_bool(const char *s)
{
    int v;
    if (sscanf(s, "%d", &v) == 1) return v != 0;
    return parse_bool_word(s);
}

int glcfg_load(glcfg_t *cfg)
{
    apply_defaults(cfg);

    /* gl.cfg + game.ini, both resolved to absolute paths against the
     * current working directory.  fopen tolerates either form but
     * GetPrivateProfile* requires absolute. */
    char gl_cfg_path[MAX_PATH];
    char game_ini_path[MAX_PATH];
    cwd_path(gl_cfg_path,  sizeof gl_cfg_path,  "gl.cfg");
    cwd_path(game_ini_path, sizeof game_ini_path, "game.ini");

    const char *path = gl_cfg_path;
    char buf[LINE_MAX];

    if (gl_cfg_lookup(path, "DLL", buf, sizeof buf)) {
        strncpy(cfg->dll, buf, sizeof cfg->dll - 1);
        cfg->dll[sizeof cfg->dll - 1] = '\0';
    }
    if (gl_cfg_lookup(path, "FullScreen", buf, sizeof buf)) {
        cfg->fullscreen = parse_int_or_bool(buf);
    }
    if (gl_cfg_lookup(path, "ForceRedraw", buf, sizeof buf)) {
        cfg->force_redraw = parse_int_or_bool(buf);
    }
    if (gl_cfg_lookup(path, "UseFlip", buf, sizeof buf)) {
        cfg->use_flip = parse_int_or_bool(buf);
    }

    /* game.ini [SGL] section.  Missing file → defaults. */
    const char *ini = game_ini_path;
    const char *section = "SGL";

    UINT r = GetPrivateProfileIntA(section, "SmpRate", 22050, ini);
    /* Retail clamp: [11025, 44100], and within range, prefer multiples
     * of 11025 (else snap to 22050).  Reproduces the asm at 0x4bcf?? */
    if ((int)r < 11025)      r = 11025;
    else if ((int)r > 44100) r = 44100;
    else if (r % 11025 != 0) r = 22050;
    cfg->smp_rate = (int)r;

    r = GetPrivateProfileIntA(section, "SmpBits", 16, ini);
    if      ((int)r < 8)                 r = 8;
    else if ((int)r > 16 || (r & 7) != 0) r = 16;
    cfg->smp_bits = (int)r;

    r = GetPrivateProfileIntA(section, "SmpChannels", 2, ini);
    if      ((int)r < 1) r = 1;
    else if ((int)r > 2) r = 2;
    cfg->smp_channels = (int)r;

    r = GetPrivateProfileIntA(section, "ColDepth", 32, ini);
    cfg->col_depth = (int)r;

    /* Size = "WIDTH HEIGHT" (two ints, space-separated).  Empty default so an
     * absent key leaves the apply_defaults value (the 1280x1024 drop-in
     * default) intact rather than silently forcing 800x600. */
    char size_buf[64];
    GetPrivateProfileStringA(section, "Size", "",
                             size_buf, sizeof size_buf, ini);
    int w, h;
    if (sscanf(size_buf, "%d %d", &w, &h) == 2) {
        cfg->width  = w;
        cfg->height = h;
    }

    /* Screen-power state via SystemParametersInfoA — retail reads these
     * to gate against the screensaver kicking in during a long fullscreen
     * session.  We capture them for parity but ignore in the drop-in. */
    UINT ss = 0xffffffff, lp = 0xffffffff;
    if (SystemParametersInfoA(SPI_GETSCREENSAVEACTIVE, 0, &ss, 0)) {
        cfg->screensaver_active = (int)ss;
    }
    if (SystemParametersInfoA(SPI_GETLOWPOWERACTIVE, 0, &lp, 0)) {
        cfg->lowpower_active = (int)lp;
    }

    return 1;
}
