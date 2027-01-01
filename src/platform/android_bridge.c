#ifdef __ANDROID__

#include "android_bridge.h"
#include <jni.h>
#include <pthread.h>
#include <string.h>

#define KEY_QUEUE_CAP 128

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;

static AndroidKeyEvent s_key_queue[KEY_QUEUE_CAP];
static int s_key_head = 0;
static int s_key_tail = 0;

static AndroidConfigUpdate s_cfg_pending;
static bool s_cfg_dirty = false;

static AndroidControlConfig s_ctrl_pending;
static bool s_ctrl_dirty = false;

static int  s_vp_x = 0, s_vp_y = 0, s_vp_w = 0, s_vp_h = 0;
static bool s_vp_dirty = false;

static bool s_quit_req = false;
static bool s_settings_paused = false;
static bool s_audio_focus_paused = false;
static float s_audio_focus_duck = 1.0f;
static int  s_gamepad_count = 0;
static int  s_runtime_flags = 0;
static int  s_pending_haptic = 0;

void android_bridge_init(void) {
    pthread_mutex_lock(&s_lock);
    s_key_head = 0;
    s_key_tail = 0;
    s_quit_req = false;
    s_settings_paused = false;
    s_gamepad_count = 0;
    s_runtime_flags = 0;
    s_pending_haptic = 0;
    /* Keep any initial viewport/config/controls/audio-focus pushed by Java before SDL_main started */
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_shutdown(void) {
    pthread_mutex_lock(&s_lock);
    s_key_head = 0;
    s_key_tail = 0;
    s_settings_paused = false;
    s_audio_focus_paused = false;
    s_audio_focus_duck = 1.0f;
    s_gamepad_count = 0;
    s_runtime_flags = 0;
    s_pending_haptic = 0;
    pthread_mutex_unlock(&s_lock);
}

bool android_bridge_poll_key(AndroidKeyEvent *out) {
    bool has = false;
    pthread_mutex_lock(&s_lock);
    if (s_key_head != s_key_tail) {
        *out = s_key_queue[s_key_head];
        s_key_head = (s_key_head + 1) % KEY_QUEUE_CAP;
        has = true;
    }
    pthread_mutex_unlock(&s_lock);
    return has;
}

bool android_bridge_poll_config(AndroidConfigUpdate *out) {
    bool dirty = false;
    pthread_mutex_lock(&s_lock);
    if (s_cfg_dirty) {
        *out = s_cfg_pending;
        s_cfg_dirty = false;
        dirty = true;
    }
    pthread_mutex_unlock(&s_lock);
    return dirty;
}

bool android_bridge_poll_controls(AndroidControlConfig *out) {
    bool dirty = false;
    pthread_mutex_lock(&s_lock);
    if (s_ctrl_dirty) {
        *out = s_ctrl_pending;
        s_ctrl_dirty = false;
        dirty = true;
    }
    pthread_mutex_unlock(&s_lock);
    return dirty;
}

bool android_bridge_get_viewport(int *x, int *y, int *w, int *h) {
    bool dirty = false;
    pthread_mutex_lock(&s_lock);
    if (x) *x = s_vp_x;
    if (y) *y = s_vp_y;
    if (w) *w = s_vp_w;
    if (h) *h = s_vp_h;
    if (s_vp_dirty) {
        s_vp_dirty = false;
        dirty = true;
    }
    pthread_mutex_unlock(&s_lock);
    return dirty;
}

bool android_bridge_quit_requested(void) {
    pthread_mutex_lock(&s_lock);
    bool q = s_quit_req;
    pthread_mutex_unlock(&s_lock);
    return q;
}

bool android_bridge_is_settings_paused(void) {
    pthread_mutex_lock(&s_lock);
    bool p = s_settings_paused;
    pthread_mutex_unlock(&s_lock);
    return p;
}

void android_bridge_get_audio_focus(bool *out_paused, float *out_duck) {
    pthread_mutex_lock(&s_lock);
    if (out_paused) *out_paused = s_audio_focus_paused;
    if (out_duck)   *out_duck   = s_audio_focus_duck;
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_set_gamepad_count(int count) {
    pthread_mutex_lock(&s_lock);
    s_gamepad_count = count;
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_set_runtime_flags(int flags) {
    pthread_mutex_lock(&s_lock);
    s_runtime_flags = flags;
    pthread_mutex_unlock(&s_lock);
}

int android_bridge_get_runtime_flags(void) {
    pthread_mutex_lock(&s_lock);
    int f = s_runtime_flags;
    pthread_mutex_unlock(&s_lock);
    return f;
}

void android_bridge_push_haptic(int event_id) {
    if (event_id <= 0) return;
    pthread_mutex_lock(&s_lock);
    if (event_id > s_pending_haptic) {
        s_pending_haptic = event_id;
    }
    pthread_mutex_unlock(&s_lock);
}

static void push_key_locked(AndroidKeyEvent ev) {
    int next = (s_key_tail + 1) % KEY_QUEUE_CAP;
    if (next == s_key_head) {
        /* Drop oldest event if queue ever overflows */
        s_key_head = (s_key_head + 1) % KEY_QUEUE_CAP;
    }
    s_key_queue[s_key_tail] = ev;
    s_key_tail = next;
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSendKey(
        JNIEnv *env, jclass clazz, jint scan_code, jint key_code, jboolean pressed) {
    (void)env;
    (void)clazz;
    AndroidKeyEvent ev;
    ev.scan_code = (int)scan_code;
    ev.key_code = (int)key_code;
    ev.pressed = (pressed == JNI_TRUE);
    ev.release_all = false;
    pthread_mutex_lock(&s_lock);
    push_key_locked(ev);
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeReleaseAllKeys(
        JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    AndroidKeyEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.release_all = true;
    pthread_mutex_lock(&s_lock);
    push_key_locked(ev);
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetConfig(
        JNIEnv *env, jclass clazz,
        jboolean hd_renderer, jboolean widescreen, jboolean hq_audio,
        jboolean audio_reverb, jint audio_volume,
        jboolean hd_font, jboolean high_fps, jboolean hd_fog,
        jboolean hd_shaders, jboolean hd_bloom, jint msaa_samples,
        jboolean show_fps, jint hd_sprites) {
    (void)env;
    (void)clazz;
    int msaa = (int)msaa_samples;
    if (msaa <= 0) msaa = 0;
    else if (msaa <= 2) msaa = 2;
    else msaa = 4;
    int vol = (int)audio_volume;
    if (vol < 0) vol = 0;
    else if (vol > 100) vol = 100;
    int spr = (int)hd_sprites;
    if (spr < 0) spr = 0;
    else if (spr > 2) spr = 2;
    pthread_mutex_lock(&s_lock);
    s_cfg_pending.hd_renderer  = (hd_renderer == JNI_TRUE);
    s_cfg_pending.widescreen   = (widescreen == JNI_TRUE);
    s_cfg_pending.hq_audio     = (hq_audio == JNI_TRUE);
    s_cfg_pending.audio_reverb = (audio_reverb == JNI_TRUE);
    s_cfg_pending.audio_volume = vol;
    s_cfg_pending.hd_font      = (hd_font == JNI_TRUE);
    s_cfg_pending.interp_60fps = (high_fps == JNI_TRUE);
    s_cfg_pending.hd_fog       = (hd_fog == JNI_TRUE);
    s_cfg_pending.hd_shaders   = (hd_shaders == JNI_TRUE);
    s_cfg_pending.hd_bloom     = (hd_bloom == JNI_TRUE);
    s_cfg_pending.msaa_samples = msaa;
    s_cfg_pending.show_fps     = (show_fps == JNI_TRUE);
    s_cfg_pending.hd_sprites   = spr;
    s_cfg_dirty = true;
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetControls(
        JNIEnv *env, jclass clazz,
        jboolean tap_latch, jboolean turn_queue, jint corner_grace,
        jint steer_mode, jint turn_snap, jint cam_stiffness, jboolean low_latency) {
    (void)env;
    (void)clazz;
    int cg = (int)corner_grace; if (cg < 0) cg = 0; else if (cg > 2) cg = 2;
    int sm = (int)steer_mode;   if (sm < 0) sm = 0; else if (sm > 2) sm = 2;
    int ts = (int)turn_snap;    if (ts < 0) ts = 0; else if (ts > 100) ts = 100;
    int cs = (int)cam_stiffness;if (cs < 35) cs = 35; else if (cs > 100) cs = 100;
    pthread_mutex_lock(&s_lock);
    s_ctrl_pending.tap_latch     = (tap_latch == JNI_TRUE);
    s_ctrl_pending.turn_queue    = (turn_queue == JNI_TRUE);
    s_ctrl_pending.corner_grace  = cg;
    s_ctrl_pending.steer_mode    = sm;
    s_ctrl_pending.turn_snap     = ts;
    s_ctrl_pending.cam_stiffness = cs;
    s_ctrl_pending.low_latency   = (low_latency == JNI_TRUE);
    s_ctrl_dirty = true;
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetViewportRect(
        JNIEnv *env, jclass clazz, jint x, jint y, jint w, jint h) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    if (s_vp_x != (int)x || s_vp_y != (int)y || s_vp_w != (int)w || s_vp_h != (int)h) {
        s_vp_x = (int)x;
        s_vp_y = (int)y;
        s_vp_w = (int)w;
        s_vp_h = (int)h;
        s_vp_dirty = true;
    }
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetSettingsPaused(
        JNIEnv *env, jclass clazz, jboolean paused) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    s_settings_paused = (paused == JNI_TRUE);
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetAudioFocus(
        JNIEnv *env, jclass clazz, jboolean paused, jfloat duck_gain) {
    (void)env;
    (void)clazz;
    float d = (float)duck_gain;
    if (d < 0.0f) d = 0.0f;
    else if (d > 1.0f) d = 1.0f;
    pthread_mutex_lock(&s_lock);
    s_audio_focus_paused = (paused == JNI_TRUE);
    s_audio_focus_duck   = d;
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeRequestQuit(
        JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    s_quit_req = true;
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT jint JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeGetGamepadCount(
        JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    int c = s_gamepad_count;
    pthread_mutex_unlock(&s_lock);
    return (jint)c;
}

JNIEXPORT jint JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeGetRuntimeFlags(
        JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    int f = s_runtime_flags;
    pthread_mutex_unlock(&s_lock);
    return (jint)f;
}

JNIEXPORT jint JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativePollHapticEvent(
        JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    int ev = s_pending_haptic;
    s_pending_haptic = 0;
    pthread_mutex_unlock(&s_lock);
    return (jint)ev;
}

#endif /* __ANDROID__ */
