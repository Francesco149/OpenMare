/*
 * glcfg.h — port of retail's FUN_004bc010 settings parser.
 *
 * Loads gl.cfg (the engine's renderer config, key=value lines wrapped in
 * decorative BEGIN/END blocks the parser doesn't actually use) and
 * game.ini (sound + display settings via GetPrivateProfile* APIs) into
 * a single config struct.
 *
 * Defaults match retail's behaviour with no files present (the GOG
 * install has a minimal gl.cfg and no game.ini at all):
 *   dll          = "ddraw_dll.dll"
 *   fullscreen   = 0
 *   force_redraw = 0
 *   use_flip     = 0
 *   smp_rate     = 22050    (clamped to {11025, 22050, 44100})
 *   smp_bits     = 16       (clamped to {8, 16})
 *   smp_channels = 2        (clamped to [1, 2])
 *   width        = 1280     (drop-in deviation; retail min is 800, override via gl.cfg `Size`)
 *   height       = 1024
 *   col_depth    = 32
 */
#ifndef OPENMARE_GLCFG_H
#define OPENMARE_GLCFG_H

#define GLCFG_DLL_MAX 128

typedef struct glcfg {
    /* renderer settings (gl.cfg) */
    char dll[GLCFG_DLL_MAX];   /* DLL key  → renderer DLL name */
    int  fullscreen;           /* FullScreen key */
    int  force_redraw;         /* ForceRedraw key */
    int  use_flip;             /* UseFlip key */

    /* sound + display settings (game.ini, [SGL] section) */
    int  smp_rate;             /* SmpRate     */
    int  smp_bits;             /* SmpBits     */
    int  smp_channels;         /* SmpChannels */
    int  col_depth;            /* ColDepth    */
    int  width;                /* Size first int  */
    int  height;               /* Size second int */

    /* system settings (read via SystemParametersInfoA in retail; we
     * include them for byte-compat with the struct retail builds, but
     * we don't currently use them in the drop-in) */
    int  screensaver_active;   /* SPI_GETSCREENSAVEACTIVE */
    int  lowpower_active;      /* SPI_GETLOWPOWERACTIVE   */
} glcfg_t;

/* Populate cfg with all defaults, then overlay any values present in
 * gl.cfg and game.ini in the current working directory. Always returns
 * 1 (failures are silent — defaults remain).  cfg must be non-NULL. */
int glcfg_load(glcfg_t *cfg);

#endif
