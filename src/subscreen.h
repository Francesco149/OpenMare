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
 * tail (PLAN §3), not something we reconstruct.  As with the in-game chrome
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

/* Release the module's hold on the BG texture (the SGL renderer owns the
 * texture memory and frees it on teardown — this just drops our pointer). */
void subscreen_newgame_shutdown(void);

#endif /* OPENMARE_SUBSCREEN_H */
