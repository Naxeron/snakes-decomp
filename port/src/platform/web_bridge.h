#ifndef SNAKES_WEB_BRIDGE_H
#define SNAKES_WEB_BRIDGE_H

#include <stdbool.h>

#ifdef __EMSCRIPTEN__

/* Notify browser shell to flush IDBFS changes to IndexedDB (debounced in JS). */
void web_bridge_schedule_fs_sync(void);

/* Returns true once touch hardware or a touch event is detected on the browser. */
bool web_bridge_is_touch_device(void);

/* Mark touch input seen (e.g. when SDL_EVENT_FINGER_DOWN arrives). */
void web_bridge_mark_touch_seen(void);

/* Poll a pending canvas CSS-pixel resize from JS ResizeObserver. */
bool web_bridge_poll_resize(int *out_w, int *out_h);

/* True when an HTML modal dialog (e.g. Files/Saves) is open above the canvas. */
bool web_bridge_is_modal_open(void);

/* Request toggling browser fullscreen via the web shell. */
void web_bridge_request_fullscreen(bool enable);

/* Notify JS that the game loop exited cleanly. */
void web_bridge_on_exited(void);

/* Notify JS of runtime state flags / FPS / preset changes for subtle web HUD sync. */
void web_bridge_sync_runtime_ui(void);

#else

static inline void web_bridge_schedule_fs_sync(void) {}
static inline bool web_bridge_is_touch_device(void) { return false; }
static inline void web_bridge_mark_touch_seen(void) {}
static inline bool web_bridge_poll_resize(int *out_w, int *out_h) { (void)out_w; (void)out_h; return false; }
static inline bool web_bridge_is_modal_open(void) { return false; }
static inline void web_bridge_request_fullscreen(bool enable) { (void)enable; }
static inline void web_bridge_on_exited(void) {}
static inline void web_bridge_sync_runtime_ui(void) {}

#endif /* __EMSCRIPTEN__ */

#endif /* SNAKES_WEB_BRIDGE_H */
