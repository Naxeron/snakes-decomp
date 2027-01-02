#ifndef SNAKES_PC_SEND_GAME_H
#define SNAKES_PC_SEND_GAME_H

#include <stdbool.h>
#include <stddef.h>
#include <SDL3/SDL.h>

#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)

void pc_send_game_init(void);
void pc_send_game_shutdown(void);
void pc_send_game_set_window(SDL_Window *win);

/* Starts (or reuses cached) background build of portable PC ZIP + clean 6r45_1.zip */
void pc_send_game_prepare(void);

/* LAN Wi-Fi HTTP share server controls */
void pc_send_game_toggle_lan(void);
void pc_send_game_stop_lan(void);
void pc_send_game_copy_url(void);
bool pc_send_game_is_lan_active(void);

/* Local file export controls */
void pc_send_game_save_zip_dialog(void);
void pc_send_game_open_folder(void);

/* Status polling & menu visibility lifecycle */
void pc_send_game_get_status(int *out_state, int *out_pct,
                             char *out_status, size_t status_cap,
                             char *out_url, size_t url_cap,
                             bool *out_lan_active, int *out_downloads);
bool pc_send_game_poll_dirty(void);
void pc_send_game_set_page_visible(bool visible);

/* Native-resolution crisp QR code overlay rendered when Send Game LAN share is active */
void pc_send_game_render_qr_overlay(int win_w, int win_h);

#else

static inline void pc_send_game_init(void) {}
static inline void pc_send_game_shutdown(void) {}
static inline void pc_send_game_set_window(SDL_Window *win) { (void)win; }
static inline void pc_send_game_prepare(void) {}
static inline void pc_send_game_toggle_lan(void) {}
static inline void pc_send_game_stop_lan(void) {}
static inline void pc_send_game_copy_url(void) {}
static inline bool pc_send_game_is_lan_active(void) { return false; }
static inline void pc_send_game_save_zip_dialog(void) {}
static inline void pc_send_game_open_folder(void) {}
static inline void pc_send_game_get_status(int *out_state, int *out_pct,
                                           char *out_status, size_t status_cap,
                                           char *out_url, size_t url_cap,
                                           bool *out_lan_active, int *out_downloads) {
    if (out_state) *out_state = 0;
    if (out_pct) *out_pct = 0;
    if (out_status && status_cap > 0) out_status[0] = '\0';
    if (out_url && url_cap > 0) out_url[0] = '\0';
    if (out_lan_active) *out_lan_active = false;
    if (out_downloads) *out_downloads = 0;
}
static inline bool pc_send_game_poll_dirty(void) { return false; }
static inline void pc_send_game_set_page_visible(bool visible) { (void)visible; }
static inline void pc_send_game_render_qr_overlay(int win_w, int win_h) { (void)win_w; (void)win_h; }

#endif

#endif /* SNAKES_PC_SEND_GAME_H */
