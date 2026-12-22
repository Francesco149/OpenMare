/*
 * subscreen.h — the ported main-menu sub-screens (the targets of the
 * scene_push recovered pm12; see findings/main-menu.md §"Click → sub-screen
 * dispatch" + findings/subscreen-newgame.md).
 *
 * Today this covers the FIRST one: SINGLE GAME (menu item 2, retail sceneId
 * 3) — the new-game setup screen, retail's "Game settings" dialog (trader
 * name / world map / home town / starting year / difficulty / game speed,
 * with Back + Start).  Verified against retail (the studio newgame-subscreen
 * session); see docs/findings/subscreen-newgame.md.
 *
 * Why explicit-draw, not a controller port: retail's Single-Game controller
 * (FUN_00496c90, vtable 0x66f6c8) is a large MFC object graph — the linked
 * tail (docs/archive/PLAN.md §3), not something we reconstruct.  As with the in-game chrome
 * (worldrender.c draw_chrome), we render the screen's VISIBLE payload
 * directly.  The first ported piece is the full-screen backdrop
 * images/Background/spieleinstellungen.jpg (the dark wood-panel scene; one of
 * the per-sub-screen JPG backdrops under images/Background).  The settings panel
 * (parchment + field rows + values), the Back/Start buttons, and the field
 * text render ON TOP and are deferred (text + alpha widgets, engine-quirk
 * #22) — a later increment.
 */
#ifndef OPENMARE_SUBSCREEN_H
#define OPENMARE_SUBSCREEN_H

/* Load the New-Game/city-selection assets (the BG texture).  Idempotent and
 * lazy — call when the screen is first entered (SGL must be up by then).
 * Returns 1 if the BG loaded (renderable), 0 on failure (render is a no-op). */
int  subscreen_newgame_init(void);

/* Blit the city-selection BG full-screen, in the 800x600 logical menu space
 * (the sub-screen runs at the menu resolution — [SCREEN0] Size=800 600), the
 * same space the menu BG draws in.  No-op if the BG failed to load.  Call
 * inside the per-frame Begin3D/Finish3D bracket, in place of the menu render,
 * while the screen is up. */
void subscreen_newgame_render(void);

/* Hand the module the three loaded SGL font handles it draws the "Game
 * settings" dialog text with (main.c g_fonts[]):
 *   f_value  = slot 2 (tiepolo_black20) — field values + Back/Start labels
 *   f_label  = slot 4 (tiepolo_bold24)  — the field-row labels
 *   f_banner = slot 5 (elgreco72)       — the ornate "Game settings" title
 * Call once after the fonts are built (sgl_load_test_font).  NULL handles are
 * tolerated (those draws are skipped). */
void subscreen_newgame_set_fonts(void *f_value, void *f_label, void *f_banner);

/* Draw the "Game settings" dialog TEXT on top of the backdrop: the title
 * banner, the field-row labels, the field values, and the Back/Start button
 * labels.  Every draw (position, font slot, color, alignment mode, string) is
 * RE'd live from retail's scene-3 text trace (runs/scene3-oracle/, SUBSCREEN
 * frame 216); see docs/findings/subscreen-newgame.md §"Game-settings text".
 * Call right after subscreen_newgame_render(), inside the Begin3D bracket.
 * No-op if the text exports / fonts are unavailable. */
void subscreen_newgame_render_text(void);

/* Classification of a left-click inside the new-game-setup screen.  The setup
 * fields aren't ported, so only the two bottom buttons are WIRED widgets; a
 * click anywhere else is inert (NONE). */
enum {
    SUBSCREEN_HIT_NONE  = 0,
    SUBSCREEN_HIT_BACK  = 1,   /* Back  → pop back to the main menu          */
    SUBSCREEN_HIT_START = 2,   /* Start → load the world, enter the in-game  */
};

/* Hit-test a left-click at (x,y) — in the 800x600 menu logical space, the
 * coordinate space the replay's client coords arrive in — against the Back /
 * Start gold-pill buttons.  Geometry recovered from retail (studio
 * newgame-subscreen, frame_00034 gold borders): Back x[456,600], Start
 * x[617,761], both y[547,577]; the recorded Start click (678,555) lands
 * squarely in Start.  Returns one of SUBSCREEN_HIT_*. */
int  subscreen_newgame_hit(int x, int y);

/* Release the module's hold on the BG texture (the SGL renderer owns the
 * texture memory and frees it on teardown — this just drops our pointer). */
void subscreen_newgame_shutdown(void);

#endif /* OPENMARE_SUBSCREEN_H */
