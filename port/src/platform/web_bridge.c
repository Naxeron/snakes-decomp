#ifdef __EMSCRIPTEN__

#include "android_bridge.h"
#include "web_bridge.h"
#include "../runtime/hooks.h"
#include "../runtime/i18n.h"
#include "../runtime/hle.h"

#include <emscripten.h>
#include <stdio.h>
#include <string.h>

/* ================= JS Shell Hooks (CSP-safe EM_JS) ================= */

EM_JS(void, js_bridge_schedule_fs_sync, (void), {
    if (typeof window !== 'undefined' && window.SnakesWebBridge && window.SnakesWebBridge.scheduleFsSync) {
        window.SnakesWebBridge.scheduleFsSync();
    }
});

EM_JS(void, js_bridge_on_file_action, (int action), {
    if (typeof window !== 'undefined' && window.SnakesWebBridge && window.SnakesWebBridge.onFileAction) {
        window.SnakesWebBridge.onFileAction(action);
    }
});

EM_JS(void, js_bridge_on_prefs_changed, (int touch_mode, int touch_layout, int smart_dpad,
                                         int extra_buttons, int touch_scale, int touch_opacity,
                                         int touch_mirror, int haptics, const char *lang_code), {
    if (typeof window !== 'undefined' && window.SnakesWebBridge && window.SnakesWebBridge.onPrefsChanged) {
        window.SnakesWebBridge.onPrefsChanged({
            touch_mode: touch_mode,
            touch_layout: touch_layout,
            smart_dpad: !!smart_dpad,
            extra_buttons: !!extra_buttons,
            touch_scale: touch_scale,
            touch_opacity: touch_opacity,
            touch_mirror: !!touch_mirror,
            haptics: !!haptics,
            lang: UTF8ToString(lang_code)
        });
    }
});

EM_JS(void, js_bridge_haptic, (int event_id), {
    if (typeof window !== 'undefined' && window.SnakesWebBridge && window.SnakesWebBridge.onHaptic) {
        window.SnakesWebBridge.onHaptic(event_id);
    }
});

EM_JS(void, js_bridge_request_fullscreen, (int enable), {
    if (typeof window !== 'undefined' && window.SnakesWebBridge && window.SnakesWebBridge.requestFullscreen) {
        window.SnakesWebBridge.requestFullscreen(!!enable);
    }
});

EM_JS(void, js_bridge_on_exited, (void), {
    if (typeof window !== 'undefined' && window.SnakesWebBridge && window.SnakesWebBridge.onExited) {
        window.SnakesWebBridge.onExited();
    }
});

EM_JS(void, js_bridge_on_runtime_flags, (int flags, const char *lang_code), {
    if (typeof window !== 'undefined' && window.SnakesWebBridge && window.SnakesWebBridge.onRuntimeFlags) {
        window.SnakesWebBridge.onRuntimeFlags(flags, UTF8ToString(lang_code));
    }
});

/* ================= Ring Queue & Bridge State ================= */

#define WEB_KEY_Q_CAP 64

static AndroidKeyEvent    s_key_q[WEB_KEY_Q_CAP];
static int                s_key_head = 0;
static int                s_key_tail = 0;

static AndroidTouchConfig s_touch_cfg = {
    0,    /* touch_mode: Auto */
    0,    /* touch_layout: D-Pad */
    true, /* smart_dpad */
    true, /* extra_buttons */
    100,  /* touch_scale */
    72,   /* touch_opacity */
    false,/* touch_mirror */
    true  /* haptics */
};

static AndroidSafeInsets  s_safe_insets = { 0, 0, 0, 0, 1.0f };
static int                s_gamepad_count = 0;
static int                s_runtime_flags = 0;
static int                s_last_reported_flags = -1;
static int                s_last_reported_lang  = -1;

static bool               s_open_options_req = false;
static bool               s_quit_req         = false;
static bool               s_settings_paused  = false;
static bool               s_audio_muted      = false;
static float              s_audio_duck       = 1.0f;
static bool               s_touch_device     = false;
static bool               s_modal_open       = false;

static bool               s_resize_dirty     = false;
static int                s_resize_w         = 0;
static int                s_resize_h         = 0;

static char               s_files_status[128] = "Ready";
static int                s_files_tone        = ANDROID_FILES_TONE_NORMAL;
static bool               s_files_status_dirty = false;
static int                s_send_state         = ANDROID_SEND_STATE_IDLE;
static int                s_send_pct           = 0;
static char               s_send_status[128]   = "";
static bool               s_send_dirty         = false;
static bool               s_reload_saves_req   = false;

/* ================= C-Side Android-Compatible Bridge API ================= */

void android_bridge_init(void) {
    s_key_head = s_key_tail = 0;
    s_open_options_req = false;
    s_quit_req = false;
    s_settings_paused = false;
    s_send_state = ANDROID_SEND_STATE_IDLE;
    s_send_pct   = 0;
    s_send_dirty = false;
    s_reload_saves_req = false;
    s_last_reported_flags = -1;
    s_last_reported_lang  = -1;
}

void android_bridge_shutdown(void) {
    s_key_head = s_key_tail = 0;
}

bool android_bridge_poll_key(AndroidKeyEvent *out) {
    if (s_key_head == s_key_tail) return false;
    if (out) *out = s_key_q[s_key_head];
    s_key_head = (s_key_head + 1) % WEB_KEY_Q_CAP;
    return true;
}

bool android_bridge_poll_config(AndroidConfigUpdate *out) {
    (void)out;
    return false;
}

bool android_bridge_poll_controls(AndroidControlConfig *out) {
    (void)out;
    return false;
}

bool android_bridge_poll_open_options(void) {
    bool req = s_open_options_req;
    s_open_options_req = false;
    return req;
}

void android_bridge_get_touch_config(AndroidTouchConfig *out) {
    if (out) *out = s_touch_cfg;
}

void android_bridge_set_touch_config(const AndroidTouchConfig *cfg) {
    if (cfg) s_touch_cfg = *cfg;
}

void android_bridge_notify_prefs_changed(const struct PortConfig *cfg, const AndroidTouchConfig *touch) {
    (void)cfg;
    if (touch) s_touch_cfg = *touch;
    js_bridge_on_prefs_changed(
        s_touch_cfg.touch_mode,
        s_touch_cfg.touch_layout,
        s_touch_cfg.smart_dpad ? 1 : 0,
        s_touch_cfg.extra_buttons ? 1 : 0,
        s_touch_cfg.touch_scale,
        s_touch_cfg.touch_opacity,
        s_touch_cfg.touch_mirror ? 1 : 0,
        s_touch_cfg.haptics ? 1 : 0,
        i18n_lang_code(i18n_get_lang())
    );
}

void android_bridge_request_file_action(int action) {
    js_bridge_on_file_action(action);
}

void android_bridge_get_files_status(char *out_buf, size_t buf_sz, int *out_tone) {
    if (out_buf && buf_sz > 0) {
        snprintf(out_buf, buf_sz, "%s", s_files_status);
    }
    if (out_tone) *out_tone = s_files_tone;
}

bool android_bridge_poll_files_status_dirty(void) {
    bool d = s_files_status_dirty;
    s_files_status_dirty = false;
    return d;
}

void android_bridge_get_send_game_status(int *out_state, int *out_pct, char *out_buf, size_t buf_sz) {
    if (out_state) *out_state = s_send_state;
    if (out_pct)   *out_pct   = s_send_pct;
    if (out_buf && buf_sz > 0) snprintf(out_buf, buf_sz, "%s", s_send_status);
}

bool android_bridge_poll_send_game_dirty(void) {
    bool d = s_send_dirty;
    s_send_dirty = false;
    return d;
}

bool android_bridge_poll_reload_saves(void) {
    bool r = s_reload_saves_req;
    s_reload_saves_req = false;
    return r;
}

bool android_bridge_poll_mp_config(char *name_out, size_t name_cap,
                                   char *ip_out, size_t ip_cap, int *port_out) {
    (void)name_out; (void)name_cap; (void)ip_out; (void)ip_cap; (void)port_out;
    return false;
}

bool android_bridge_get_viewport(int *x, int *y, int *w, int *h) {
    (void)x; (void)y; (void)w; (void)h;
    return false;
}

void android_bridge_get_safe_insets(AndroidSafeInsets *out) {
    if (out) *out = s_safe_insets;
}

bool android_bridge_has_java_gamepad(void) {
    return false;
}

bool android_bridge_quit_requested(void) {
    return s_quit_req;
}

bool android_bridge_is_settings_paused(void) {
    return s_settings_paused;
}

void android_bridge_get_audio_focus(bool *out_paused, float *out_duck) {
    if (out_paused) *out_paused = s_audio_muted;
    if (out_duck)   *out_duck   = s_audio_duck;
}

void android_bridge_set_gamepad_count(int count) {
    s_gamepad_count = count;
}

int android_bridge_get_gamepad_count(void) {
    return s_gamepad_count;
}

void android_bridge_set_runtime_flags(int flags) {
    s_runtime_flags = flags;
}

int android_bridge_get_runtime_flags(void) {
    return s_runtime_flags;
}

void android_bridge_push_haptic(int event_id) {
    if (s_touch_cfg.haptics && event_id != HAPTIC_NONE) {
        js_bridge_haptic(event_id);
    }
}

/* ================= Web-Specific Helpers ================= */

void web_bridge_schedule_fs_sync(void) {
    js_bridge_schedule_fs_sync();
}

bool web_bridge_is_touch_device(void) {
    return s_touch_device;
}

void web_bridge_mark_touch_seen(void) {
    s_touch_device = true;
}

bool web_bridge_poll_resize(int *out_w, int *out_h) {
    if (!s_resize_dirty) return false;
    s_resize_dirty = false;
    if (out_w) *out_w = s_resize_w;
    if (out_h) *out_h = s_resize_h;
    return true;
}

bool web_bridge_is_modal_open(void) {
    return s_modal_open;
}

void web_bridge_request_fullscreen(bool enable) {
    js_bridge_request_fullscreen(enable ? 1 : 0);
}

void web_bridge_on_exited(void) {
    js_bridge_on_exited();
}

void web_bridge_sync_runtime_ui(void) {
    int lang = i18n_get_lang();
    if (s_runtime_flags != s_last_reported_flags || lang != s_last_reported_lang) {
        s_last_reported_flags = s_runtime_flags;
        s_last_reported_lang  = lang;
        js_bridge_on_runtime_flags(s_runtime_flags, i18n_lang_code(lang));
    }
}

/* ================= Exported JS -> C Entry Points ================= */

EMSCRIPTEN_KEEPALIVE void web_set_touch_device(int is_touch) {
    s_touch_device = (is_touch != 0);
    g_rt.frame_dirty = true;
}

EMSCRIPTEN_KEEPALIVE void web_set_touch_config(int touch_mode, int touch_layout, int smart_dpad,
                                               int extra_buttons, int touch_scale, int touch_opacity,
                                               int touch_mirror, int haptics) {
    s_touch_cfg.touch_mode    = (touch_mode < 0 || touch_mode > 2) ? 0 : touch_mode;
    s_touch_cfg.touch_layout  = (touch_layout < 0 || touch_layout > 2) ? 0 : touch_layout;
    s_touch_cfg.smart_dpad    = (smart_dpad != 0);
    s_touch_cfg.extra_buttons = (extra_buttons != 0);
    s_touch_cfg.touch_scale   = (touch_scale < 80) ? 80 : (touch_scale > 125 ? 125 : touch_scale);
    s_touch_cfg.touch_opacity = (touch_opacity < 30) ? 30 : (touch_opacity > 100 ? 100 : touch_opacity);
    s_touch_cfg.touch_mirror  = (touch_mirror != 0);
    s_touch_cfg.haptics       = (haptics != 0);
    g_rt.frame_dirty = true;
}

EMSCRIPTEN_KEEPALIVE void web_set_safe_insets(int left, int top, int right, int bottom, float density) {
    s_safe_insets.left    = left > 0 ? left : 0;
    s_safe_insets.top     = top > 0 ? top : 0;
    s_safe_insets.right   = right > 0 ? right : 0;
    s_safe_insets.bottom  = bottom > 0 ? bottom : 0;
    s_safe_insets.density = density > 0.5f ? density : 1.0f;
    g_rt.frame_dirty = true;
}

EMSCRIPTEN_KEEPALIVE void web_set_viewport_size(int css_w, int css_h) {
    if (css_w > 0 && css_h > 0) {
        s_resize_w = css_w;
        s_resize_h = css_h;
        s_resize_dirty = true;
    }
}

EMSCRIPTEN_KEEPALIVE void web_set_audio_muted(int muted) {
    s_audio_muted = (muted != 0);
}

EMSCRIPTEN_KEEPALIVE void web_set_paused(int paused) {
    s_settings_paused = (paused != 0);
    if (!s_settings_paused) {
        g_rt.frame_dirty = true;
    }
}

EMSCRIPTEN_KEEPALIVE void web_set_modal_open(int open) {
    s_modal_open = (open != 0);
    if (s_modal_open) {
        int next = (s_key_tail + 1) % WEB_KEY_Q_CAP;
        if (next != s_key_head) {
            s_key_q[s_key_tail].scan_code = 0;
            s_key_q[s_key_tail].key_code  = 0;
            s_key_q[s_key_tail].pressed   = false;
            s_key_q[s_key_tail].release_all = true;
            s_key_tail = next;
        }
    }
}

EMSCRIPTEN_KEEPALIVE void web_open_options(void) {
    s_open_options_req = true;
}

EMSCRIPTEN_KEEPALIVE void web_send_vkey(int scan_code, int key_code, int pressed) {
    int next = (s_key_tail + 1) % WEB_KEY_Q_CAP;
    if (next == s_key_head) return;
    s_key_q[s_key_tail].scan_code   = scan_code;
    s_key_q[s_key_tail].key_code    = key_code;
    s_key_q[s_key_tail].pressed     = (pressed != 0);
    s_key_q[s_key_tail].release_all = false;
    s_key_tail = next;
}

EMSCRIPTEN_KEEPALIVE void web_release_all_keys(void) {
    int next = (s_key_tail + 1) % WEB_KEY_Q_CAP;
    if (next == s_key_head) return;
    s_key_q[s_key_tail].scan_code   = 0;
    s_key_q[s_key_tail].key_code    = 0;
    s_key_q[s_key_tail].pressed     = false;
    s_key_q[s_key_tail].release_all = true;
    s_key_tail = next;
}

EMSCRIPTEN_KEEPALIVE void web_set_files_status(const char *msg, int tone) {
    if (msg) {
        snprintf(s_files_status, sizeof(s_files_status), "%s", msg);
    }
    s_files_tone = tone;
    s_files_status_dirty = true;
}

EMSCRIPTEN_KEEPALIVE void web_set_send_game_status(int state, int progress_pct, const char *msg) {
    if (state < ANDROID_SEND_STATE_IDLE || state > ANDROID_SEND_STATE_ERROR) {
        state = ANDROID_SEND_STATE_IDLE;
    }
    if (progress_pct < 0) progress_pct = 0;
    else if (progress_pct > 100) progress_pct = 100;
    s_send_state = state;
    s_send_pct   = progress_pct;
    if (msg) {
        snprintf(s_send_status, sizeof(s_send_status), "%s", msg);
    }
    s_send_dirty = true;
}

EMSCRIPTEN_KEEPALIVE void web_trigger_reload_saves(void) {
    s_reload_saves_req = true;
}

EMSCRIPTEN_KEEPALIVE void web_request_quit(void) {
    s_quit_req = true;
}

EMSCRIPTEN_KEEPALIVE const char *web_get_lang_code(void) {
    return i18n_lang_code(i18n_get_lang());
}

#endif /* __EMSCRIPTEN__ */
