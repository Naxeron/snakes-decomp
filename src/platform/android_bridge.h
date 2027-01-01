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

#define ANDROID_RT_FLAG_IN_GAMEPLAY  (1 << 0)
#define ANDROID_RT_FLAG_HEX_ARENA    (1 << 1)
#define ANDROID_RT_FLAG_IN_MENU      (1 << 2)

#define ANDROID_FILE_ACT_NONE          0
#define ANDROID_FILE_ACT_EXPORT_SAVES  1
#define ANDROID_FILE_ACT_IMPORT_SAVES  2
#define ANDROID_FILE_ACT_IMPORT_PKG    3
#define ANDROID_FILE_ACT_IMPORT_FOLDER 4
#define ANDROID_FILE_ACT_REMOVE_FILES  5

#define ANDROID_FILES_TONE_NORMAL      0
#define ANDROID_FILES_TONE_OK          1
#define ANDROID_FILES_TONE_ERROR       2

struct PortConfig;

#ifdef __ANDROID__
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
bool android_bridge_poll_reload_saves(void);
bool android_bridge_get_viewport(int *x, int *y, int *w, int *h);
bool android_bridge_quit_requested(void);
bool android_bridge_is_settings_paused(void);
void android_bridge_get_audio_focus(bool *out_paused, float *out_duck);
void android_bridge_set_gamepad_count(int count);
void android_bridge_set_runtime_flags(int flags);
int  android_bridge_get_runtime_flags(void);
void android_bridge_push_haptic(int event_id);
#else
#include <stddef.h>
#include <string.h>

static inline void android_bridge_init(void) {}
static inline void android_bridge_shutdown(void) {}
static inline bool android_bridge_poll_key(AndroidKeyEvent *out) { (void)out; return false; }
static inline bool android_bridge_poll_config(AndroidConfigUpdate *out) { (void)out; return false; }
static inline bool android_bridge_poll_controls(AndroidControlConfig *out) { (void)out; return false; }
static inline bool android_bridge_poll_open_options(void) { return false; }
static inline void android_bridge_get_touch_config(AndroidTouchConfig *out) {
    if (!out) return;
    out->touch_mode    = 0;
    out->touch_layout  = 0;
    out->smart_dpad    = true;
    out->extra_buttons = true;
    out->touch_scale   = 100;
    out->touch_opacity = 72;
    out->touch_mirror  = false;
    out->haptics       = true;
}
static inline void android_bridge_set_touch_config(const AndroidTouchConfig *cfg) { (void)cfg; }
static inline void android_bridge_notify_prefs_changed(const struct PortConfig *cfg, const AndroidTouchConfig *touch) {
    (void)cfg; (void)touch;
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
static inline bool android_bridge_poll_reload_saves(void) { return false; }
static inline bool android_bridge_get_viewport(int *x, int *y, int *w, int *h) {
    (void)x; (void)y; (void)w; (void)h;
    return false;
}
static inline bool android_bridge_quit_requested(void) { return false; }
static inline bool android_bridge_is_settings_paused(void) { return false; }
static inline void android_bridge_get_audio_focus(bool *out_paused, float *out_duck) {
    if (out_paused) *out_paused = false;
    if (out_duck)   *out_duck   = 1.0f;
}
static inline void android_bridge_set_gamepad_count(int count) { (void)count; }
static inline void android_bridge_set_runtime_flags(int flags) { (void)flags; }
static inline int  android_bridge_get_runtime_flags(void) { return 0; }
static inline void android_bridge_push_haptic(int event_id) { (void)event_id; }
#endif

#endif /* SNAKES_ANDROID_BRIDGE_H */
