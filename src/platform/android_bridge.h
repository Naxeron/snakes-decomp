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
    bool hd_font;
    bool interp_60fps;
    bool hd_fog;
    bool smooth_sprites;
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

#define ANDROID_RT_FLAG_IN_GAMEPLAY  (1 << 0)
#define ANDROID_RT_FLAG_HEX_ARENA    (1 << 1)

#ifdef __ANDROID__
void android_bridge_init(void);
void android_bridge_shutdown(void);

bool android_bridge_poll_key(AndroidKeyEvent *out);
bool android_bridge_poll_config(AndroidConfigUpdate *out);
bool android_bridge_poll_controls(AndroidControlConfig *out);
bool android_bridge_get_viewport(int *x, int *y, int *w, int *h);
bool android_bridge_quit_requested(void);
void android_bridge_set_gamepad_count(int count);
void android_bridge_set_runtime_flags(int flags);
#else
static inline void android_bridge_init(void) {}
static inline void android_bridge_shutdown(void) {}
static inline bool android_bridge_poll_key(AndroidKeyEvent *out) { (void)out; return false; }
static inline bool android_bridge_poll_config(AndroidConfigUpdate *out) { (void)out; return false; }
static inline bool android_bridge_poll_controls(AndroidControlConfig *out) { (void)out; return false; }
static inline bool android_bridge_get_viewport(int *x, int *y, int *w, int *h) {
    (void)x; (void)y; (void)w; (void)h;
    return false;
}
static inline bool android_bridge_quit_requested(void) { return false; }
static inline void android_bridge_set_gamepad_count(int count) { (void)count; }
static inline void android_bridge_set_runtime_flags(int flags) { (void)flags; }
#endif

#endif /* SNAKES_ANDROID_BRIDGE_H */
