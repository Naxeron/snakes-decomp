#ifdef __ANDROID__

#include "android_bridge.h"
#include "../runtime/hooks.h"
#include "../runtime/i18n.h"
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

static AndroidTouchConfig s_touch_cfg = {
    0, 0, true, true, 100, 72, false, true
};

static bool s_open_options_req = false;
static int  s_file_action_req = ANDROID_FILE_ACT_NONE;
static char s_files_status[128] = "Game Files Ready";
static int  s_files_status_tone = ANDROID_FILES_TONE_NORMAL;
static bool s_files_status_dirty = false;
static int  s_send_state = ANDROID_SEND_STATE_IDLE;
static int  s_send_pct   = 0;
static char s_send_status[128] = "Preparing APK...";
static bool s_send_dirty = false;
static bool s_reload_saves_req = false;
static bool s_saved_prefs_dirty = false;
static int  s_saved_prefs[32];

static char s_mp_name[32]      = "Snakes";
static char s_mp_direct_ip[64] = "";
static int  s_mp_port          = 26450;
static bool s_mp_dirty         = false;

static int  s_vp_x = 0, s_vp_y = 0, s_vp_w = 0, s_vp_h = 0;
static bool s_vp_dirty = false;
static AndroidSafeInsets s_safe_insets = { 0, 0, 0, 0, 0.0f };
static bool s_java_gamepad_present = false;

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
    s_open_options_req = false;
    s_file_action_req = ANDROID_FILE_ACT_NONE;
    s_send_state = ANDROID_SEND_STATE_IDLE;
    s_send_pct   = 0;
    s_send_dirty = false;
    s_reload_saves_req = false;
    s_saved_prefs_dirty = false;
    s_gamepad_count = 0;
    s_runtime_flags = 0;
    s_pending_haptic = 0;
    /* Keep any initial viewport/insets/config/controls/touch/files-status/audio-focus pushed by Java */
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_shutdown(void) {
    pthread_mutex_lock(&s_lock);
    s_key_head = 0;
    s_key_tail = 0;
    s_settings_paused = false;
    s_open_options_req = false;
    s_file_action_req = ANDROID_FILE_ACT_NONE;
    s_send_state = ANDROID_SEND_STATE_IDLE;
    s_send_pct   = 0;
    s_send_dirty = false;
    s_reload_saves_req = false;
    s_saved_prefs_dirty = false;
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

void android_bridge_get_safe_insets(AndroidSafeInsets *out) {
    if (!out) return;
    pthread_mutex_lock(&s_lock);
    *out = s_safe_insets;
    pthread_mutex_unlock(&s_lock);
}

bool android_bridge_has_java_gamepad(void) {
    pthread_mutex_lock(&s_lock);
    bool gp = s_java_gamepad_present;
    pthread_mutex_unlock(&s_lock);
    return gp;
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

int android_bridge_get_gamepad_count(void) {
    pthread_mutex_lock(&s_lock);
    int c = s_gamepad_count;
    pthread_mutex_unlock(&s_lock);
    return c;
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

static int haptic_priority(int event_id) {
    if (event_id == HAPTIC_NONE)   return 0;
    if (event_id == HAPTIC_UI_TAP) return 1;
    return event_id + 1; /* Gameplay events (1..5) always win over light UI taps */
}

void android_bridge_push_haptic(int event_id) {
    if (event_id <= 0) return;
    pthread_mutex_lock(&s_lock);
    if (haptic_priority(event_id) > haptic_priority(s_pending_haptic)) {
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
    else if (spr >= SPRITE_MODE_COUNT) spr = SPRITE_MODE_4XBRZ;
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

bool android_bridge_poll_open_options(void) {
    pthread_mutex_lock(&s_lock);
    bool req = s_open_options_req;
    s_open_options_req = false;
    pthread_mutex_unlock(&s_lock);
    return req;
}

void android_bridge_get_touch_config(AndroidTouchConfig *out) {
    if (!out) return;
    pthread_mutex_lock(&s_lock);
    *out = s_touch_cfg;
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_set_touch_config(const AndroidTouchConfig *cfg) {
    if (!cfg) return;
    pthread_mutex_lock(&s_lock);
    s_touch_cfg = *cfg;
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_notify_prefs_changed(const struct PortConfig *cfg, const AndroidTouchConfig *touch) {
    if (!cfg) return;
    pthread_mutex_lock(&s_lock);
    if (touch) s_touch_cfg = *touch;
    s_saved_prefs[0]  = cfg->hd_renderer ? 1 : 0;
    s_saved_prefs[1]  = cfg->widescreen ? 1 : 0;
    s_saved_prefs[2]  = cfg->hq_audio ? 1 : 0;
    s_saved_prefs[3]  = cfg->audio_reverb ? 1 : 0;
    s_saved_prefs[4]  = cfg->audio_volume;
    s_saved_prefs[5]  = cfg->hd_font ? 1 : 0;
    s_saved_prefs[6]  = cfg->interp_60fps ? 1 : 0;
    s_saved_prefs[7]  = cfg->hd_fog ? 1 : 0;
    s_saved_prefs[8]  = cfg->hd_shaders ? 1 : 0;
    s_saved_prefs[9]  = cfg->hd_bloom ? 1 : 0;
    s_saved_prefs[10] = cfg->msaa_samples;
    s_saved_prefs[11] = cfg->show_fps ? 1 : 0;
    s_saved_prefs[12] = cfg->hd_sprites;
    s_saved_prefs[13] = cfg->skip_intro ? 1 : 0;
    s_saved_prefs[14] = cfg->ctrl_tap_latch ? 1 : 0;
    s_saved_prefs[15] = cfg->ctrl_turn_queue ? 1 : 0;
    s_saved_prefs[16] = cfg->ctrl_corner_grace;
    s_saved_prefs[17] = cfg->ctrl_steer_mode;
    s_saved_prefs[18] = cfg->ctrl_turn_snap;
    s_saved_prefs[19] = cfg->ctrl_cam_stiffness;
    s_saved_prefs[20] = cfg->ctrl_low_latency ? 1 : 0;
    s_saved_prefs[21] = s_touch_cfg.touch_mode;
    s_saved_prefs[22] = s_touch_cfg.touch_layout;
    s_saved_prefs[23] = s_touch_cfg.smart_dpad ? 1 : 0;
    s_saved_prefs[24] = s_touch_cfg.extra_buttons ? 1 : 0;
    s_saved_prefs[25] = s_touch_cfg.touch_scale;
    s_saved_prefs[26] = s_touch_cfg.touch_opacity;
    s_saved_prefs[27] = s_touch_cfg.touch_mirror ? 1 : 0;
    s_saved_prefs[28] = s_touch_cfg.haptics ? 1 : 0;
    s_saved_prefs[29] = cfg->mp_port;
    s_saved_prefs_dirty = true;
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_request_file_action(int action) {
    pthread_mutex_lock(&s_lock);
    s_file_action_req = action;
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_get_files_status(char *out_buf, size_t buf_sz, int *out_tone) {
    pthread_mutex_lock(&s_lock);
    if (out_buf && buf_sz > 0) {
        size_t n = strlen(s_files_status);
        if (n >= buf_sz) n = buf_sz - 1;
        memcpy(out_buf, s_files_status, n);
        out_buf[n] = '\0';
    }
    if (out_tone) *out_tone = s_files_status_tone;
    pthread_mutex_unlock(&s_lock);
}

bool android_bridge_poll_files_status_dirty(void) {
    pthread_mutex_lock(&s_lock);
    bool d = s_files_status_dirty;
    s_files_status_dirty = false;
    pthread_mutex_unlock(&s_lock);
    return d;
}

void android_bridge_get_send_game_status(int *out_state, int *out_pct, char *out_buf, size_t buf_sz) {
    pthread_mutex_lock(&s_lock);
    if (out_state) *out_state = s_send_state;
    if (out_pct)   *out_pct   = s_send_pct;
    if (out_buf && buf_sz > 0) {
        size_t n = strlen(s_send_status);
        if (n >= buf_sz) n = buf_sz - 1;
        memcpy(out_buf, s_send_status, n);
        out_buf[n] = '\0';
    }
    pthread_mutex_unlock(&s_lock);
}

bool android_bridge_poll_send_game_dirty(void) {
    pthread_mutex_lock(&s_lock);
    bool d = s_send_dirty;
    s_send_dirty = false;
    pthread_mutex_unlock(&s_lock);
    return d;
}

bool android_bridge_poll_reload_saves(void) {
    pthread_mutex_lock(&s_lock);
    bool r = s_reload_saves_req;
    s_reload_saves_req = false;
    pthread_mutex_unlock(&s_lock);
    return r;
}

bool android_bridge_poll_mp_config(char *name_out, size_t name_cap,
                                   char *ip_out, size_t ip_cap, int *port_out) {
    bool dirty = false;
    pthread_mutex_lock(&s_lock);
    if (s_mp_dirty) {
        if (name_out && name_cap > 0) {
            size_t n = strlen(s_mp_name);
            if (n >= name_cap) n = name_cap - 1;
            memcpy(name_out, s_mp_name, n);
            name_out[n] = '\0';
        }
        if (ip_out && ip_cap > 0) {
            size_t n = strlen(s_mp_direct_ip);
            if (n >= ip_cap) n = ip_cap - 1;
            memcpy(ip_out, s_mp_direct_ip, n);
            ip_out[n] = '\0';
        }
        if (port_out) *port_out = s_mp_port;
        s_mp_dirty = false;
        dirty = true;
    }
    pthread_mutex_unlock(&s_lock);
    return dirty;
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeRequestOpenOptions(
        JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    s_open_options_req = true;
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetTouchConfig(
        JNIEnv *env, jclass clazz,
        jint touch_mode, jint touch_layout, jboolean smart_dpad, jboolean extra_buttons,
        jint touch_scale, jint touch_opacity, jboolean touch_mirror, jboolean haptics) {
    (void)env;
    (void)clazz;
    int tm = (int)touch_mode;    if (tm < 0) tm = 0; else if (tm > 2) tm = 2;
    int tl = (int)touch_layout;  if (tl < 0) tl = 0; else if (tl > 2) tl = 2;
    int ts = (int)touch_scale;   if (ts < 80) ts = 80; else if (ts > 125) ts = 125;
    int to = (int)touch_opacity; if (to < 30) to = 30; else if (to > 100) to = 100;
    pthread_mutex_lock(&s_lock);
    s_touch_cfg.touch_mode    = tm;
    s_touch_cfg.touch_layout  = tl;
    s_touch_cfg.smart_dpad    = (smart_dpad == JNI_TRUE);
    s_touch_cfg.extra_buttons = (extra_buttons == JNI_TRUE);
    s_touch_cfg.touch_scale   = ts;
    s_touch_cfg.touch_opacity = to;
    s_touch_cfg.touch_mirror  = (touch_mirror == JNI_TRUE);
    s_touch_cfg.haptics       = (haptics == JNI_TRUE);
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetMultiplayerConfig(
        JNIEnv *env, jclass clazz, jstring player_name, jstring direct_ip, jint port) {
    (void)clazz;
    const char *utf_name = (player_name != NULL) ? (*env)->GetStringUTFChars(env, player_name, NULL) : NULL;
    const char *utf_ip   = (direct_ip   != NULL) ? (*env)->GetStringUTFChars(env, direct_ip,   NULL) : NULL;
    int p = (int)port;
    if (p < 1024 || p > 65535) p = 26450;

    pthread_mutex_lock(&s_lock);
    if (utf_name != NULL && utf_name[0] != '\0') {
        size_t n = strlen(utf_name);
        if (n >= sizeof(s_mp_name)) n = sizeof(s_mp_name) - 1;
        memcpy(s_mp_name, utf_name, n);
        s_mp_name[n] = '\0';
    }
    if (utf_ip != NULL) {
        size_t n = strlen(utf_ip);
        if (n >= sizeof(s_mp_direct_ip)) n = sizeof(s_mp_direct_ip) - 1;
        memcpy(s_mp_direct_ip, utf_ip, n);
        s_mp_direct_ip[n] = '\0';
    } else {
        s_mp_direct_ip[0] = '\0';
    }
    s_mp_port  = p;
    s_mp_dirty = true;
    pthread_mutex_unlock(&s_lock);

    if (utf_name != NULL) (*env)->ReleaseStringUTFChars(env, player_name, utf_name);
    if (utf_ip   != NULL) (*env)->ReleaseStringUTFChars(env, direct_ip,   utf_ip);
}

JNIEXPORT jintArray JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativePollSavedPrefs(
        JNIEnv *env, jclass clazz) {
    (void)clazz;
    int local[30];
    bool dirty = false;
    pthread_mutex_lock(&s_lock);
    if (s_saved_prefs_dirty) {
        memcpy(local, s_saved_prefs, sizeof(local));
        s_saved_prefs_dirty = false;
        dirty = true;
    }
    pthread_mutex_unlock(&s_lock);
    if (!dirty) return NULL;
    jintArray arr = (*env)->NewIntArray(env, 30);
    if (!arr) return NULL;
    jint jbuf[30];
    for (int i = 0; i < 30; i++) jbuf[i] = (jint)local[i];
    (*env)->SetIntArrayRegion(env, arr, 0, 30, jbuf);
    return arr;
}

JNIEXPORT jint JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativePollFileActionRequest(
        JNIEnv *env, jclass clazz) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    int act = s_file_action_req;
    s_file_action_req = ANDROID_FILE_ACT_NONE;
    pthread_mutex_unlock(&s_lock);
    return (jint)act;
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetFilesStatus(
        JNIEnv *env, jclass clazz, jstring status, jint tone, jboolean reload_saves) {
    (void)clazz;
    const char *utf = NULL;
    if (status != NULL) {
        utf = (*env)->GetStringUTFChars(env, status, NULL);
    }
    int t = (int)tone;
    if (t < ANDROID_FILES_TONE_NORMAL || t > ANDROID_FILES_TONE_ERROR) {
        t = ANDROID_FILES_TONE_NORMAL;
    }
    pthread_mutex_lock(&s_lock);
    if (utf != NULL) {
        size_t n = strlen(utf);
        if (n >= sizeof(s_files_status)) n = sizeof(s_files_status) - 1;
        memcpy(s_files_status, utf, n);
        s_files_status[n] = '\0';
    }
    s_files_status_tone = t;
    s_files_status_dirty = true;
    if (reload_saves == JNI_TRUE) {
        s_reload_saves_req = true;
    }
    pthread_mutex_unlock(&s_lock);
    if (utf != NULL) {
        (*env)->ReleaseStringUTFChars(env, status, utf);
    }
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetSendGameStatus(
        JNIEnv *env, jclass clazz, jint state, jint progress_pct, jstring status) {
    (void)clazz;
    const char *utf = NULL;
    if (status != NULL) {
        utf = (*env)->GetStringUTFChars(env, status, NULL);
    }
    int st = (int)state;
    if (st < ANDROID_SEND_STATE_IDLE || st > ANDROID_SEND_STATE_ERROR) {
        st = ANDROID_SEND_STATE_IDLE;
    }
    int pct = (int)progress_pct;
    if (pct < 0) pct = 0;
    else if (pct > 100) pct = 100;

    pthread_mutex_lock(&s_lock);
    s_send_state = st;
    s_send_pct   = pct;
    if (utf != NULL) {
        size_t n = strlen(utf);
        if (n >= sizeof(s_send_status)) n = sizeof(s_send_status) - 1;
        memcpy(s_send_status, utf, n);
        s_send_status[n] = '\0';
    }
    s_send_dirty = true;
    pthread_mutex_unlock(&s_lock);

    if (utf != NULL) {
        (*env)->ReleaseStringUTFChars(env, status, utf);
    }
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetSafeInsets(
        JNIEnv *env, jclass clazz,
        jint left, jint top, jint right, jint bottom, jfloat density) {
    (void)env;
    (void)clazz;
    int l = (int)left;   if (l < 0) l = 0;
    int t = (int)top;    if (t < 0) t = 0;
    int r = (int)right;  if (r < 0) r = 0;
    int b = (int)bottom; if (b < 0) b = 0;
    float d = (float)density;
    if (d < 0.75f) d = 0.75f;
    if (d > 6.0f)  d = 6.0f;
    pthread_mutex_lock(&s_lock);
    s_safe_insets.left    = l;
    s_safe_insets.top     = t;
    s_safe_insets.right   = r;
    s_safe_insets.bottom  = b;
    s_safe_insets.density = d;
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeSetJavaGamepadPresent(
        JNIEnv *env, jclass clazz, jboolean present) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    s_java_gamepad_present = (present == JNI_TRUE);
    pthread_mutex_unlock(&s_lock);
}

JNIEXPORT jstring JNICALL
Java_com_snakesdecomp_android_SnakesNative_nativeGetLangCode(
        JNIEnv *env, jclass clazz) {
    (void)clazz;
    const char *code = i18n_lang_code(i18n_get_lang());
    return (*env)->NewStringUTF(env, code ? code : "en");
}

#endif /* __ANDROID__ */
