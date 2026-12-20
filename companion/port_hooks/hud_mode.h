#ifndef ECLIPSE_DS_PORT_HUD_MODE_H
#define ECLIPSE_DS_PORT_HUD_MODE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Returns live bitmask (ECLIPSE_DS_HUD_*) of top-screen TGCConsole2 elements
 * currently hidden in Clean Top mode. Automatically returns 0 on pause menus,
 * outside active gameplay, in Classic Top mode, or when single-screen. */
unsigned eclipse_ds_hud_hidden(void);

/* Brackets TGCConsole2::perform's drawConsole() pass (afterDraw=0 before,
 * afterDraw=1 after) so hidden HUD panes are skipped for rendering only while
 * preserving all game HUD animations, FLUDD dialogue, subtitles, and audio. */
void eclipse_ds_hud_draw(void* console, int afterDraw);

#ifdef __cplusplus
}
#endif

#endif  /* ECLIPSE_DS_PORT_HUD_MODE_H */
