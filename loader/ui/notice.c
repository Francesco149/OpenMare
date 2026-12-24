/* notice.c: a line in the game's own font at the upper left, where the game says "Game speed"; gone after a few seconds.  For the loader and for mods (mod.ui.notice).
 * The game keeps up to five of them in the game screen.  A new one of ours takes the place of our last one, if that stands alone: else the lines would pile up. */
#include "ui.h"

#define TC __attribute__((thiscall))
#define SCREEN    AT(uint8_t *, 0x6cbb40)               /* the game screen */
#define COUNT(s)  (s)[0x488]
#define UNTIL(s)  ((uint32_t *)((s) + 0x7d0))           /* until when each line stays */
static uint32_t g_mine;                                 /* that of our last line; 0 = none */

static int running(void)                                /* a game is on the screen: no menu, options, film */
{
    const uint32_t top = AT(uint32_t, 0x6da5f0 + 0xc);
    return SCREEN && AT(void *, 0x6e51ac) && top && AT(uint8_t *, top + 8) == SCREEN;
}
int om_notice_shown(void)
{
    if (!g_mine || !running()) return 0;
    for (int i = 0; i < COUNT(SCREEN); i++) if (UNTIL(SCREEN)[i] == g_mine) return 1;
    return 0;
}
int om_notice(const char *text)                         /* 0 = there is no game to show it in */
{
    if (!running()) return 0;
    uint8_t *s = SCREEN;
    if (COUNT(s) == 1 && om_notice_shown()) UNTIL(s)[0] = 0, ((char (TC *)(void *))0x42b920)(s);
    char *str;                                          /* a CString; the function destroys it */
    ((void *(TC *)(void *, const char *))0x64f2c1)(&str, text);
    ((void (TC *)(void *, char *))0x42b4c0)(s, str);
    g_mine = COUNT(s) ? UNTIL(s)[COUNT(s) - 1] : 0;
    return 1;
}
