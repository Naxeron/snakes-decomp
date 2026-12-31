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

static int  s_vp_x = 0, s_vp_y = 0, s_vp_w = 0, s_vp_h = 0;
static bool s_vp_dirty = false;

static bool s_quit_req = false;
static int  s_gamepad_count = 0;

void android_bridge_init(void) {
    pthread_mutex_lock(&s_lock);
    s_key_head = 0;
    s_key_tail = 0;
    s_quit_req = false;
    s_gamepad_count = 0;
    /* Keep any initial viewport/config pushed by Java before SDL_main started */
    pthread_mutex_unlock(&s_lock);
}

void android_bridge_shutdown(void) {
    pthread_mutex_lock(&s_lock);
    s_key_head = 0;
    s_key_tail = 0;
    s_gamepad_count = 0;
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

void android_bridge_set_gamepad_count(int count) {
    pthread_mutex_lock(&s_lock);
    s_gamepad_count = count;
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
        jboolean hd_font, jboolean high_fps, jboolean hd_fog, jboolean smooth_sprites) {
    (void)env;
    (void)clazz;
    pthread_mutex_lock(&s_lock);
    s_cfg_pending.hd_renderer    = (hd_renderer == JNI_TRUE);
    s_cfg_pending.widescreen     = (widescreen == JNI_TRUE);
    s_cfg_pending.hq_audio       = (hq_audio == JNI_TRUE);
    s_cfg_pending.hd_font        = (hd_font == JNI_TRUE);
    s_cfg_pending.interp_60fps   = (high_fps == JNI_TRUE);
    s_cfg_pending.hd_fog         = (hd_fog == JNI_TRUE);
    s_cfg_pending.smooth_sprites = (smooth_sprites == JNI_TRUE);
    s_cfg_dirty = true;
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

#endif /* __ANDROID__ */
