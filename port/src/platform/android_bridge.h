#ifndef SNAKES_ANDROID_BRIDGE_H
#define SNAKES_ANDROID_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct AndroidKeyEvent {
    int  scan_code;
    int  key_code;
    bool pressed;
    bool release_all;
} AndroidKeyEvent;

typedef struct AndroidConfigUpdate {
    bool hd_renderer;
    bool widescreen;
    bool hq_audio;
    bool audio_reverb;
    int  audio_volume;
    bool hd_font;
    bool interp_60fps;
    bool hd_fog;
    bool hd_shaders;
    bool hd_bloom;
    int  msaa_samples;
    bool show_fps;
    int  hd_sprites;
} AndroidConfigUpdate;

typedef struct AndroidControlConfig {
    bool tap_latch;
    bool turn_queue;
    int  corner_grace;
    int  steer_mode;
    int  turn_snap;
    int  cam_stiffness;
    bool low_latency;
} AndroidControlConfig;

typedef struct AndroidTouchConfig {
    int  touch_mode;     /* 0=Auto, 1=Always, 2=Hidden */
    int  touch_layout;   /* 0=D-Pad, 1=L/R Pads, 2=Swipe/Tap */
    bool smart_dpad;
    bool extra_buttons;
    int  touch_scale;    /* 80..125% */
    int  touch_opacity;  /* 30..100% */
    bool touch_mirror;
    bool haptics;
} AndroidTouchConfig;

#define ANDROID_RT_FLAG_IN_GAMEPLAY      (1 << 0)
#define ANDROID_RT_FLAG_HEX_ARENA        (1 << 1)
#define ANDROID_RT_FLAG_IN_MENU          (1 << 2)
#define ANDROID_RT_FLAG_PROMPT_CONTINUE  (1 << 3)
#define ANDROID_RT_FLAG_PROMPT_BACK      (1 << 4)

#define ANDROID_FILE_ACT_NONE          0
#define ANDROID_FILE_ACT_EXPORT_SAVES  1
#define ANDROID_FILE_ACT_IMPORT_SAVES  2
#define ANDROID_FILE_ACT_IMPORT_PKG    3
#define ANDROID_FILE_ACT_IMPORT_FOLDER 4
#define ANDROID_FILE_ACT_REMOVE_FILES  5
#define ANDROID_FILE_ACT_EDIT_MP_NAME  6
#define ANDROID_FILE_ACT_EDIT_MP_IP    7
#define ANDROID_FILE_ACT_SEND_GAME     8

#define ANDROID_FILES_TONE_NORMAL      0
#define ANDROID_FILES_TONE_OK          1
#define ANDROID_FILES_TONE_ERROR       2

#define ANDROID_SEND_STATE_IDLE        0
#define ANDROID_SEND_STATE_WORKING     1
#define ANDROID_SEND_STATE_READY       2
#define ANDROID_SEND_STATE_ERROR       3

typedef struct AndroidSafeInsets {
    int   left;
    int   top;
    int   right;
    int   bottom;
    float density;
} AndroidSafeInsets;

struct PortConfig;

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
#include <stddef.h>

void android_bridge_init(void);
void android_bridge_shutdown(void);

bool android_bridge_poll_key(AndroidKeyEvent *out);
bool android_bridge_poll_config(AndroidConfigUpdate *out);
bool android_bridge_poll_controls(AndroidControlConfig *out);
bool android_bridge_poll_open_options(void);
void android_bridge_get_touch_config(AndroidTouchConfig *out);
void android_bridge_set_touch_config(const AndroidTouchConfig *cfg);
void android_bridge_notify_prefs_changed(const struct PortConfig *cfg, const AndroidTouchConfig *touch);
void android_bridge_request_file_action(int action);
void android_bridge_get_files_status(char *out_buf, size_t buf_sz, int *out_tone);
bool android_bridge_poll_files_status_dirty(void);
void android_bridge_get_send_game_status(int *out_state, int *out_pct, char *out_buf, size_t buf_sz);
bool android_bridge_poll_send_game_dirty(void);
bool android_bridge_poll_reload_saves(void);
bool android_bridge_poll_mp_config(char *name_out, size_t name_cap,
                                   char *ip_out, size_t ip_cap, int *port_out);
bool android_bridge_get_viewport(int *x, int *y, int *w, int *h);
void android_bridge_get_safe_insets(AndroidSafeInsets *out);
bool android_bridge_has_java_gamepad(void);
bool android_bridge_quit_requested(void);
bool android_bridge_is_settings_paused(void);
void android_bridge_get_audio_focus(bool *out_paused, float *out_duck);
void android_bridge_set_gamepad_count(int count);
int  android_bridge_get_gamepad_count(void);
void android_bridge_set_runtime_flags(int flags);
int  android_bridge_get_runtime_flags(void);
void android_bridge_push_haptic(int event_id);
#else
#include <stddef.h>
#include <string.h>

extern AndroidTouchConfig g_desktop_touch_cfg;
extern int                g_desktop_runtime_flags;
extern int                g_desktop_gamepad_count;

static inline void android_bridge_init(void) {}
static inline void android_bridge_shutdown(void) {}
static inline bool android_bridge_poll_key(AndroidKeyEvent *out) { (void)out; return false; }
static inline bool android_bridge_poll_config(AndroidConfigUpdate *out) { (void)out; return false; }
static inline bool android_bridge_poll_controls(AndroidControlConfig *out) { (void)out; return false; }
static inline bool android_bridge_poll_open_options(void) { return false; }
static inline void android_bridge_get_touch_config(AndroidTouchConfig *out) {
    if (out) *out = g_desktop_touch_cfg;
}
static inline void android_bridge_set_touch_config(const AndroidTouchConfig *cfg) {
    if (cfg) g_desktop_touch_cfg = *cfg;
}
static inline void android_bridge_notify_prefs_changed(const struct PortConfig *cfg, const AndroidTouchConfig *touch) {
    (void)cfg;
    if (touch) g_desktop_touch_cfg = *touch;
}
static inline void android_bridge_request_file_action(int action) { (void)action; }
static inline void android_bridge_get_files_status(char *out_buf, size_t buf_sz, int *out_tone) {
    if (out_buf && buf_sz > 0) {
        const char *msg = "N-Gage 6R45 (Ready)";
        size_t n = strlen(msg);
        if (n >= buf_sz) n = buf_sz - 1;
        memcpy(out_buf, msg, n);
        out_buf[n] = '\0';
    }
    if (out_tone) *out_tone = ANDROID_FILES_TONE_NORMAL;
}
static inline bool android_bridge_poll_files_status_dirty(void) { return false; }
static inline void android_bridge_get_send_game_status(int *out_state, int *out_pct,
                                                       char *out_buf, size_t buf_sz) {
    if (out_state) *out_state = ANDROID_SEND_STATE_IDLE;
    if (out_pct)   *out_pct   = 0;
    if (out_buf && buf_sz > 0) {
        const char *msg = "Android Only";
        size_t n = strlen(msg);
        if (n >= buf_sz) n = buf_sz - 1;
        memcpy(out_buf, msg, n);
        out_buf[n] = '\0';
    }
}
static inline bool android_bridge_poll_send_game_dirty(void) { return false; }
static inline bool android_bridge_poll_reload_saves(void) { return false; }
static inline bool android_bridge_poll_mp_config(char *name_out, size_t name_cap,
                                                 char *ip_out, size_t ip_cap, int *port_out) {
    (void)name_out; (void)name_cap; (void)ip_out; (void)ip_cap; (void)port_out;
    return false;
}
static inline bool android_bridge_get_viewport(int *x, int *y, int *w, int *h) {
    (void)x; (void)y; (void)w; (void)h;
    return false;
}
static inline void android_bridge_get_safe_insets(AndroidSafeInsets *out) {
    if (!out) return;
    out->left = 0; out->top = 0; out->right = 0; out->bottom = 0; out->density = 0.0f;
}
static inline bool android_bridge_has_java_gamepad(void) { return false; }
static inline bool android_bridge_quit_requested(void) { return false; }
static inline bool android_bridge_is_settings_paused(void) { return false; }
static inline void android_bridge_get_audio_focus(bool *out_paused, float *out_duck) {
    if (out_paused) *out_paused = false;
    if (out_duck)   *out_duck   = 1.0f;
}
static inline void android_bridge_set_gamepad_count(int count) { g_desktop_gamepad_count = count; }
static inline int  android_bridge_get_gamepad_count(void) { return g_desktop_gamepad_count; }
static inline void android_bridge_set_runtime_flags(int flags) { g_desktop_runtime_flags = flags; }
static inline int  android_bridge_get_runtime_flags(void) { return g_desktop_runtime_flags; }
static inline void android_bridge_push_haptic(int event_id) { (void)event_id; }
#endif

#endif /* SNAKES_ANDROID_BRIDGE_H */
