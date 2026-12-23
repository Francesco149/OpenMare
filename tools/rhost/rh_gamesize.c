/* rh_gamesize.c — --game-size WxH: the options' third mode (1280x1024) becomes W x H.
 *
 * A development switch for the mod loader (docs/findings/screen-modes.md has the mechanism and the list). Nothing is
 * patched without it. Menus stay 800x600. Every site is checked before it is written. */
#include "rhost.h"

#define GP(a) ((uint8_t *)(uintptr_t)(a))

/* the 32-bit immediates that mean "1280 wide" / "1024 high" (address of the immediate itself) */
static const uint32_t W_AT[] = { 0x42d16cu, 0x432d3au, 0x45fe6cu, 0x463ff1u, 0x423bf4u,   /* option -> size, before set_display_mode */
                                 0x429adcu,                                     /* ui_game_screen_enter_game: case 1280 */
                                 0x429ffdu,                                     /* ui_game_screen_layout: case 1280 */
                                 0x401472u };                                   /* ui_player_list_draw: which picture */
static const uint32_t H_AT[] = { 0x42d174u, 0x432d42u, 0x45fe74u, 0x463ff9u, 0x423bfcu };

static uint8_t g_enter[16];
typedef int (__attribute__((thiscall)) *enter_fn)(uint8_t *screen);

/* A picture's size is the box around its layers: anim2d_t.frame_x[0][layer] = {x, y, w, h}. A layer draws its texture from
 * the top left corner without stretching (past the picture: padding), so a longer bar is several layers with the same texture, the last
 * one flush with the end. The arrays belong to the game: its operator new makes them, its destructor frees them. */
static void extend(uint8_t *anim, int axis, int32_t len)
{
    int32_t *cnt = *(int32_t **)(anim + 0xa4), n, own;
    int32_t ***arr = (int32_t ***)(anim + 0x98);                       /* frame_tex, frame_pic, frame_x */
    if (!cnt || *cnt != 1) return;                                    /* done before */
    int32_t box[4]; memcpy(box, arr[2][0], sizeof box);
    own = box[2 + axis];
    if (len <= own) { arr[2][0][2 + axis] = len; return; }
    n = (len + own - 1) / own;
    for (int k = 0; k < 3; k++) {
        int sz = k == 2 ? 16 : 4;
        int32_t *q = ((int32_t *(__cdecl *)(uint32_t))(uintptr_t)0x64f7b9u)((uint32_t)(n * sz)), *was = arr[k][0];
        for (int i = 0; i < n; i++) memcpy((uint8_t *)q + i * sz, was, (size_t)sz);
        arr[k][0] = q;
        ((void (__cdecl *)(void *))(uintptr_t)0x64f7e2u)(was);
    }
    for (int i = 0; i < n; i++) arr[2][0][4 * i + axis] = i == n - 1 ? len - own : i * own;
    *cnt = n;
}

/* ui_game_screen_enter_game@0x429a40 places the panel where the top-left bar ends: that bar has to be W - 284 wide.
 * The relief below the panel (y 600..1024) keeps the place of its ini section: it moves with W and grows with H. */
static int __attribute__((thiscall)) enter_game(uint8_t *screen)
{
    if (G32(0x6dcce0u) == O.game_w) {
        extend(screen + 0xa90, 0, (int32_t)O.game_w - 284);
        *(int32_t *)(screen + 0xdf0 + 0x20) = (int32_t)O.game_w - 284;       /* view_t.off_x: taken over when the view is added */
        extend(screen + 0xdf0, 1, O.game_h > 601 ? (int32_t)O.game_h - 600 : 1);
    }
    int r = ((enter_fn)(void *)g_enter)(screen);
    /* a map height of 11 k + 1 leaves black holes along the lower edge of the town view (1440 is one): one row more, off the screen */
    uint8_t *town = (uint8_t *)(uintptr_t)G32(0x6e51acu);
    if (G32(0x6dcce0u) == O.game_w && town && *(int32_t *)(town + 0x30) % 11 == 1)
        ((int (__attribute__((thiscall)) *)(uint8_t *, int32_t, int32_t, int32_t))(uintptr_t)G32(G32(town) + 0x4c))
            (town, *(int32_t *)(town + 0x2c), *(int32_t *)(town + 0x30) + 1, *(int32_t *)(town + 0x34));
    return r;
}

void rh_gamesize_install(void)
{
    if (!O.game_w) return;
    for (size_t i = 0; i < sizeof W_AT / 4; i++) { if (G32(W_AT[i]) != 1280) rh_fatal("--game-size: %08x", W_AT[i]); G32(W_AT[i]) = O.game_w; }
    for (size_t i = 0; i < sizeof H_AT / 4; i++) { if (G32(H_AT[i]) != 1024) rh_fatal("--game-size: %08x", H_AT[i]); G32(H_AT[i]) = O.game_h; }
    static const uint8_t PRO[6] = { 0x51, 0x53, 0x55, 0x56, 0x8b, 0xf1 };   /* push ecx, ebx, ebp, esi; mov esi, ecx */
    if (memcmp(GP(0x429a40u), PRO, 6)) rh_fatal("--game-size: 00429a40");
    DWORD old;
    memcpy(g_enter, PRO, 6);
    g_enter[6] = 0xe9; *(int32_t *)(g_enter + 7) = (int32_t)(0x429a46u - ((uint32_t)(uintptr_t)g_enter + 11));
    VirtualProtect(g_enter, sizeof g_enter, PAGE_EXECUTE_READWRITE, &old);
    rh_entry_jmp(0x429a40u, enter_game, 6);
    rh_log("game-size: the 1280x1024 mode is %ux%u\n", O.game_w, O.game_h);
}
