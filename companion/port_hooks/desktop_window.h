#ifndef ECLIPSE_DS_DESKTOP_WINDOW_H
#define ECLIPSE_DS_DESKTOP_WINDOW_H

#ifdef __cplusplus
extern "C" {
#endif

struct SDL_Window;
union SDL_Event;

void eclipse_ds_desktop_set_enabled(int enabled);
void eclipse_ds_desktop_init(struct SDL_Window* mainWindow);
void eclipse_ds_desktop_present(void);
int eclipse_ds_desktop_handle_event(const union SDL_Event* ev);
void eclipse_ds_desktop_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif  /* ECLIPSE_DS_DESKTOP_WINDOW_H */
