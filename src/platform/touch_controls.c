/*
 * Native In-Game Multi-Touch Controls for Snakes HD (100% C + OpenGL + SDL3)
 *
 * Renders Snakes-authentic pointed-hexagon utility chips, faceted octagonal D-pad,
 * horizontal-flat hexagonal action buttons, chamfered two-thumb L/R steer pads, and
 * fullscreen swipe/tap gesture feedback directly inside Snakes' OpenGL renderer using
 * the exact CRenderer3D RGB444 palette (#110066, #AAAAFF, #771111, #FFBBBB, #66FFAA)
 * and Snakes' own FreeType HD / Symbian pixel font.
 */
#include "touch_controls.h"
#include "android_bridge.h"
#include "../renderer/gl_renderer.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../decomp/menu_port_options.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Desktop fallback bridge storage (used when testing --touch-overlay on desktop) */
#ifndef __ANDROID__
AndroidTouchConfig g_desktop_touch_cfg = {
    0, 0, true, true, 100, 72, false, true
};
int g_desktop_runtime_flags = 0;
int g_desktop_gamepad_count = 0;
#endif

/* ================= Symbian S60 / N-Gage Key Constants ================= */
#define SCAN_LEFT      14
#define KEY_LEFT       0xF807
#define SCAN_RIGHT     15
#define KEY_RIGHT      0xF808
#define SCAN_UP        16
#define KEY_UP         0xF809
#define SCAN_DOWN      17
#define KEY_DOWN       0xF80A
#define SCAN_SELECT    167
#define KEY_SELECT     0xF845
#define SCAN_SOFT_L    164
#define KEY_SOFT_L     0xF842
#define SCAN_SOFT_R    165
#define KEY_SOFT_R     0xF843
#define SCAN_BOOST     '5'
#define KEY_BOOST      '5'
#define SCAN_SECONDARY '7'
#define KEY_SECONDARY  '7'
#define SCAN_SHARP     '2'
#define KEY_SHARP      '2'
#define SCAN_CAMERA    '3'
#define KEY_CAMERA     '3'
#define SCAN_BRAKE     '8'
#define KEY_BRAKE      '8'

/* ================= Control & Layout Structures ================= */
typedef enum TouchCtrlId {
    CTRL_NONE = 0,
    CTRL_DPAD,
    CTRL_PAD_LEFT,
    CTRL_PAD_RIGHT,
    CTRL_VIEWPORT_GESTURE,
    CTRL_BTN_BOOST,
    CTRL_BTN_OK,
    CTRL_BTN_ACT,
    CTRL_BTN_SHARP,
    CTRL_BTN_CAM,
    CTRL_BTN_BRAKE,
    CTRL_BTN_SOFT_L,
    CTRL_BTN_SOFT_R,
    CTRL_BTN_SETTINGS,
    CTRL_BTN_PROMPT
} TouchCtrlId;

enum {
    BTN_IDX_BOOST = 0,
    BTN_IDX_OK,
    BTN_IDX_ACT,
    BTN_IDX_SHARP,
    BTN_IDX_CAM,
    BTN_IDX_BRAKE,
    BTN_IDX_SOFT_L,
    BTN_IDX_SOFT_R,
    BTN_IDX_SETTINGS,
    BTN_IDX_PROMPT,
    BTN_COUNT
};

typedef struct TouchButton {
    TouchCtrlId id;
    const char *label;
    const char *sublabel;
    int         scan;
    int         key;
    bool        is_hex;
    bool        visible;
    float       x0, y0, x1, y1;
    float       cx, cy, radius;
    float       fill_r, fill_g, fill_b;
    float       rim_r, rim_g, rim_b;
} TouchButton;

typedef struct TouchSlot {
    bool         active;
    SDL_FingerID fid;
    TouchCtrlId  target;
    int          active_scan;
    int          active_key;
    float        anchor_x;
    float        anchor_y;
    int          last_gesture_dir;
} TouchSlot;

typedef struct KeyRef {
    int scan;
    int key;
    int count;
} KeyRef;

typedef struct GesturePulse {
    bool     active;
    int      scan;
    int      key;
    uint64_t release_us;
} GesturePulse;

#define MAX_TOUCH_SLOTS 12
#define MAX_KEY_REFS    16
#define MAX_PULSES      6

/* ================= Module State ================= */
static bool         s_force_enable = false;
static bool         s_inited = false;
static int          s_layout_w = 0, s_layout_h = 0;
static float        s_density = 2.0f;
static bool         s_is_portrait = false;
static int          s_ins_l = 0, s_ins_t = 0, s_ins_r = 0, s_ins_b = 0;

static AndroidTouchConfig s_cfg;
static bool         s_in_gameplay = false;
static bool         s_is_hex_arena = false;
static bool         s_in_menu = false;
static bool         s_prompt_continue = false;
static bool         s_prompt_back = false;
static bool         s_gamepad_present = false;
static int          s_prev_mode_sig = -1;

static bool         s_show_gameplay_controls = false;
static int          s_eff_layout = 0; /* 0=D-Pad, 1=L/R Pads, 2=Swipe/Tap */
static bool         s_smart_wide_dpad = false;

static float        s_dpad_cx = 0.0f, s_dpad_cy = 0.0f, s_dpad_r = 0.0f;
static bool         s_split_visible = false;
static float        s_pad_l[4]; /* x0, y0, x1, y1 */
static float        s_pad_r[4];
static float        s_top_bar_bottom_px = 0.0f;
static float        s_bottom_ctrl_top_px = 0.0f;

static TouchButton  s_btns[BTN_COUNT];
static TouchSlot    s_slots[MAX_TOUCH_SLOTS];
static KeyRef       s_keys[MAX_KEY_REFS];
static GesturePulse s_pulses[MAX_PULSES];

static uint64_t     s_now_us = 0;
static int          s_gesture_flash_scan = 0;
static uint64_t     s_gesture_flash_until_us = 0;

/* ================= Helpers ================= */
static inline float dp_px(float v) {
    return v * s_density;
}

static inline float clamp_f(float v, float lo, float hi) {
    return (v < lo) ? lo : (v > hi ? hi : v);
}

static inline float min_f(float a, float b) { return a < b ? a : b; }
static inline float max_f(float a, float b) { return a > b ? a : b; }

static void init_buttons_spec(void) {
    memset(s_btns, 0, sizeof(s_btns));

    /* Exact Snakes CRenderer3D RGB444 palette:
     * Profile-B crimson (#771111 / #FFBBBB), Profile-A cobalt (#110066 / #AAAAFF),
     * Emerald pickup crystal (#0C4628 / #66FFAA), Cyan hex accent (#66DDFF). */
    s_btns[BTN_IDX_BOOST] = (TouchButton){
        CTRL_BTN_BOOST, "BOOST", "5", SCAN_BOOST, KEY_BOOST, true, false,
        0, 0, 0, 0, 0, 0, 0,
        0.467f, 0.067f, 0.067f,  1.000f, 0.733f, 0.733f
    };
    s_btns[BTN_IDX_OK] = (TouchButton){
        CTRL_BTN_OK, "OK", NULL, SCAN_SELECT, KEY_SELECT, true, false,
        0, 0, 0, 0, 0, 0, 0,
        0.067f, 0.000f, 0.400f,  0.667f, 0.667f, 1.000f
    };
    s_btns[BTN_IDX_ACT] = (TouchButton){
        CTRL_BTN_ACT, "ITEM", "7", SCAN_SECONDARY, KEY_SECONDARY, true, false,
        0, 0, 0, 0, 0, 0, 0,
        0.047f, 0.275f, 0.157f,  0.400f, 1.000f, 0.667f
    };
    s_btns[BTN_IDX_SHARP] = (TouchButton){
        CTRL_BTN_SHARP, "HEX", "2", SCAN_SHARP, KEY_SHARP, true, false,
        0, 0, 0, 0, 0, 0, 0,
        0.067f, 0.000f, 0.400f,  0.400f, 0.867f, 1.000f
    };
    s_btns[BTN_IDX_CAM] = (TouchButton){
        CTRL_BTN_CAM, "Cam", NULL, SCAN_CAMERA, KEY_CAMERA, false, false,
        0, 0, 0, 0, 0, 0, 0,
        0.067f, 0.000f, 0.400f,  0.667f, 0.667f, 1.000f
    };
    s_btns[BTN_IDX_BRAKE] = (TouchButton){
        CTRL_BTN_BRAKE, "Brk", NULL, SCAN_BRAKE, KEY_BRAKE, false, false,
        0, 0, 0, 0, 0, 0, 0,
        0.290f, 0.071f, 0.110f,  1.000f, 0.733f, 0.733f
    };
    s_btns[BTN_IDX_SOFT_L] = (TouchButton){
        CTRL_BTN_SOFT_L, "Menu", NULL, SCAN_SOFT_L, KEY_SOFT_L, false, false,
        0, 0, 0, 0, 0, 0, 0,
        0.067f, 0.000f, 0.400f,  0.667f, 0.667f, 1.000f
    };
    s_btns[BTN_IDX_SOFT_R] = (TouchButton){
        CTRL_BTN_SOFT_R, "Pause", NULL, SCAN_SOFT_R, KEY_SOFT_R, false, false,
        0, 0, 0, 0, 0, 0, 0,
        0.067f, 0.000f, 0.400f,  0.667f, 0.667f, 1.000f
    };
    s_btns[BTN_IDX_SETTINGS] = (TouchButton){
        CTRL_BTN_SETTINGS, "", NULL, 0, 0, false, true,
        0, 0, 0, 0, 0, 0, 0,
        0.067f, 0.000f, 0.400f,  0.667f, 0.667f, 1.000f
    };
    s_btns[BTN_IDX_PROMPT] = (TouchButton){
        CTRL_BTN_PROMPT, "Continue", NULL, SCAN_SELECT, KEY_SELECT, false, false,
        0, 0, 0, 0, 0, 0, 0,
        0.067f, 0.000f, 0.400f,  0.667f, 0.667f, 1.000f
    };
}

void touch_controls_init(void) {
    init_buttons_spec();
    memset(s_slots, 0, sizeof(s_slots));
    memset(s_keys, 0, sizeof(s_keys));
    memset(s_pulses, 0, sizeof(s_pulses));
    s_prev_mode_sig = -1;
    s_gesture_flash_scan = 0;
    s_gesture_flash_until_us = 0;
    s_inited = true;
}

void touch_controls_set_force_enable(bool enable) {
    s_force_enable = enable;
}

bool touch_controls_is_enabled(void) {
#ifdef __ANDROID__
    return true;
#else
    return s_force_enable;
#endif
}

/* ================= Ref-Counted Direct Key Input ================= */
static bool is_key_held(int scan) {
    if (scan == 0) return false;
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].count > 0 && s_keys[i].scan == scan) return true;
    }
    return false;
}

static bool is_ctrl_pressed(TouchCtrlId id) {
    for (int i = 0; i < MAX_TOUCH_SLOTS; i++) {
        if (s_slots[i].active && s_slots[i].target == id) return true;
    }
    return false;
}

static void press_vkey(Cpu *cpu, int scan, int key) {
    if (scan == 0 || !cpu) return;
    int slot = -1;
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].count > 0 && s_keys[i].scan == scan) {
            s_keys[i].count++;
            return;
        }
        if (slot < 0 && s_keys[i].count == 0) slot = i;
    }
    if (slot >= 0) {
        s_keys[slot].scan = scan;
        s_keys[slot].key  = key;
        s_keys[slot].count = 1;
        rt_send_key(cpu, scan, key, 3);
        rt_send_key(cpu, scan, key, 1);
        g_rt.frame_dirty = true;
        if (s_cfg.haptics) {
            android_bridge_push_haptic(HAPTIC_UI_TAP);
        }
    }
}

static void release_vkey(Cpu *cpu, int scan, int key) {
    if (scan == 0 || !cpu) return;
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].count > 0 && s_keys[i].scan == scan) {
            s_keys[i].count--;
            if (s_keys[i].count <= 0) {
                s_keys[i].count = 0;
                rt_send_key(cpu, scan, key, 2);
                g_rt.frame_dirty = true;
            }
            return;
        }
    }
}

void touch_controls_release_all(Cpu *cpu) {
    for (int i = 0; i < MAX_PULSES; i++) {
        if (s_pulses[i].active) {
            int sc = s_pulses[i].scan, kc = s_pulses[i].key;
            s_pulses[i].active = false;
            if (cpu) release_vkey(cpu, sc, kc);
        }
    }
    for (int i = 0; i < MAX_TOUCH_SLOTS; i++) {
        if (s_slots[i].active) {
            if (cpu && s_slots[i].active_scan != 0) {
                release_vkey(cpu, s_slots[i].active_scan, s_slots[i].active_key);
            }
            s_slots[i].active = false;
        }
    }
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].count > 0) {
            int sc = s_keys[i].scan, kc = s_keys[i].key;
            s_keys[i].count = 0;
            if (cpu) rt_send_key(cpu, sc, kc, 2);
        }
    }
    s_gesture_flash_scan = 0;
    s_gesture_flash_until_us = 0;
}

static void fire_gesture_pulse(Cpu *cpu, int scan, int key) {
    if (!cpu || scan == 0) return;
    /* Cancel any existing pulse on the same direction so chained flicks re-trigger immediately */
    int free_idx = -1;
    for (int i = 0; i < MAX_PULSES; i++) {
        if (s_pulses[i].active && s_pulses[i].scan == scan) {
            s_pulses[i].active = false;
            release_vkey(cpu, scan, key);
            free_idx = i;
            break;
        }
        if (free_idx < 0 && !s_pulses[i].active) free_idx = i;
    }
    press_vkey(cpu, scan, key);
    if (free_idx >= 0) {
        s_pulses[free_idx].active = true;
        s_pulses[free_idx].scan = scan;
        s_pulses[free_idx].key  = key;
        s_pulses[free_idx].release_us = s_now_us + 55000ull; /* 55ms covers 21.3Hz Vanilla too */
    }
    s_gesture_flash_scan = scan;
    s_gesture_flash_until_us = s_now_us + 150000ull;
    g_rt.frame_dirty = true;
}

/* ================= Fullscreen Portrait & Landscape Layout Engine ================= */
static void recompute_layout(int w, int h) {
    if (!s_inited) touch_controls_init();
    if (w <= 0 || h <= 0) return;

    s_layout_w = w;
    s_layout_h = h;
    s_is_portrait = (h > w);

    AndroidSafeInsets ins;
    android_bridge_get_safe_insets(&ins);
    s_ins_l = ins.left;
    s_ins_t = ins.top;
    s_ins_r = ins.right;
    s_ins_b = ins.bottom;
    if (ins.density >= 0.75f) {
        s_density = ins.density;
    } else {
        float short_side = (float)(w < h ? w : h);
        s_density = clamp_f(short_side / 390.0f, 1.0f, 4.0f);
    }

    android_bridge_get_touch_config(&s_cfg);
    int rt_flags = android_bridge_get_runtime_flags();
    s_in_gameplay     = (rt_flags & ANDROID_RT_FLAG_IN_GAMEPLAY) != 0;
    s_is_hex_arena    = (rt_flags & ANDROID_RT_FLAG_HEX_ARENA) != 0;
    s_in_menu         = (rt_flags & ANDROID_RT_FLAG_IN_MENU) != 0;
    s_prompt_continue = (rt_flags & ANDROID_RT_FLAG_PROMPT_CONTINUE) != 0;
    s_prompt_back     = (rt_flags & ANDROID_RT_FLAG_PROMPT_BACK) != 0;
    s_gamepad_present = (android_bridge_get_gamepad_count() > 0) || android_bridge_has_java_gamepad();

    bool want_controls;
    if (s_cfg.touch_mode == 1)      want_controls = true;  /* Always */
    else if (s_cfg.touch_mode == 2) want_controls = false; /* Hidden */
    else                            want_controls = !s_gamepad_present; /* Auto */

    /* During menus, splashes, game over, and credits, hide gameplay controls so direct touch works cleanly! */
    s_show_gameplay_controls = touch_controls_is_enabled() && want_controls && s_in_gameplay && !s_in_menu;

    s_eff_layout = s_cfg.touch_layout;
    if (s_eff_layout == 1 && g_cfg.ctrl_steer_mode == 1) {
        /* 4-Way Fixed Camera needs 4 directions -> fall back from L/R Pads to D-Pad */
        s_eff_layout = 0;
    }
    s_smart_wide_dpad = s_show_gameplay_controls && s_cfg.smart_dpad &&
                        (g_cfg.ctrl_steer_mode == 0) && (s_eff_layout == 0);

    for (int i = 0; i < BTN_COUNT; i++) {
        s_btns[i].visible = false;
        s_btns[i].radius = 0.0f;
        s_btns[i].x0 = s_btns[i].y0 = s_btns[i].x1 = s_btns[i].y1 = 0.0f;
    }
    s_dpad_r = 0.0f;
    s_split_visible = false;
    s_top_bar_bottom_px = (float)s_ins_t + dp_px(8.0f);
    s_bottom_ctrl_top_px = (float)(h - s_ins_b) - dp_px(10.0f);

    if (!touch_controls_is_enabled()) return;

    float fw = (float)w;
    float fh = (float)h;
    float scale = clamp_f((float)s_cfg.touch_scale / 100.0f, 0.80f, 1.25f);
    float left_edge   = (float)s_ins_l + dp_px(s_is_portrait ? 12.0f : 14.0f);
    float right_edge  = fw - (float)s_ins_r - dp_px(s_is_portrait ? 12.0f : 14.0f);
    float top_edge    = (float)s_ins_t + dp_px(s_is_portrait ? 8.0f : 10.0f);
    float bottom_edge = fh - (float)s_ins_b - dp_px(s_is_portrait ? 18.0f : 16.0f);

    if (!s_show_gameplay_controls) {
        /* Subtle top-right pointed-hex Gear chip so Port Options is always one tap away */
        float gear_w = dp_px(40.0f);
        float gear_h = dp_px(28.0f);
        s_btns[BTN_IDX_SETTINGS].visible = true;
        s_btns[BTN_IDX_SETTINGS].x0 = right_edge - gear_w;
        s_btns[BTN_IDX_SETTINGS].y0 = top_edge;
        s_btns[BTN_IDX_SETTINGS].x1 = right_edge;
        s_btns[BTN_IDX_SETTINGS].y1 = top_edge + gear_h;

        /* Native Snakes pointed-hex prompt pill on Tutorial Briefing (Continue) & Credits (Back) */
        if (want_controls && (s_prompt_continue || s_prompt_back)) {
            float safe_w = max_f(dp_px(160.0f), right_edge - left_edge);
            float pw = min_f(dp_px(s_is_portrait ? 200.0f : 188.0f), safe_w * 0.64f);
            float ph = dp_px(36.0f);
            float mid_x = (left_edge + right_edge) * 0.5f;
            float py1 = bottom_edge - dp_px(s_is_portrait ? 18.0f : 4.0f);
            s_btns[BTN_IDX_PROMPT].visible = true;
            s_btns[BTN_IDX_PROMPT].label   = s_prompt_continue ? "Continue" : "Back";
            s_btns[BTN_IDX_PROMPT].scan    = s_prompt_continue ? SCAN_SELECT : SCAN_SOFT_R;
            s_btns[BTN_IDX_PROMPT].key     = s_prompt_continue ? KEY_SELECT  : KEY_SOFT_R;
            s_btns[BTN_IDX_PROMPT].x0      = mid_x - pw * 0.5f;
            s_btns[BTN_IDX_PROMPT].y0      = py1 - ph;
            s_btns[BTN_IDX_PROMPT].x1      = mid_x + pw * 0.5f;
            s_btns[BTN_IDX_PROMPT].y1      = py1;
        }
        return;
    }

    bool show_extras = s_cfg.extra_buttons;
    bool show_hex    = s_cfg.extra_buttons && s_is_hex_arena;
    float pill_h = dp_px(s_is_portrait ? 28.0f : 26.0f);

    /* ---- 1. Top Utility Strip (tucked below camera cutout / status bar) ---- */
    s_btns[BTN_IDX_SOFT_L].visible   = true;
    s_btns[BTN_IDX_SOFT_R].visible   = true;
    s_btns[BTN_IDX_SETTINGS].visible = true;

    if (s_is_portrait) {
        float strip_w = max_f(dp_px(200.0f), right_edge - left_edge);
        if (show_extras) {
            s_btns[BTN_IDX_CAM].visible   = true;
            s_btns[BTN_IDX_BRAKE].visible = true;
            float gap = dp_px(5.0f);
            float gear_w  = dp_px(36.0f);
            float rem     = strip_w - gear_w - gap * 4.0f;
            float menu_w  = max_f(dp_px(48.0f), rem * 0.25f);
            float pause_w = max_f(dp_px(56.0f), rem * 0.29f);
            float extra_w = max_f(dp_px(42.0f), (rem - menu_w - pause_w) * 0.5f);

            float x = left_edge;
            s_btns[BTN_IDX_SOFT_L].x0 = x; s_btns[BTN_IDX_SOFT_L].y0 = top_edge;
            s_btns[BTN_IDX_SOFT_L].x1 = x + menu_w; s_btns[BTN_IDX_SOFT_L].y1 = top_edge + pill_h;
            x += menu_w + gap;

            s_btns[BTN_IDX_CAM].x0 = x; s_btns[BTN_IDX_CAM].y0 = top_edge;
            s_btns[BTN_IDX_CAM].x1 = x + extra_w; s_btns[BTN_IDX_CAM].y1 = top_edge + pill_h;
            x += extra_w + gap;

            s_btns[BTN_IDX_SETTINGS].x0 = x; s_btns[BTN_IDX_SETTINGS].y0 = top_edge;
            s_btns[BTN_IDX_SETTINGS].x1 = x + gear_w; s_btns[BTN_IDX_SETTINGS].y1 = top_edge + pill_h;
            x += gear_w + gap;

            s_btns[BTN_IDX_BRAKE].x0 = x; s_btns[BTN_IDX_BRAKE].y0 = top_edge;
            s_btns[BTN_IDX_BRAKE].x1 = x + extra_w; s_btns[BTN_IDX_BRAKE].y1 = top_edge + pill_h;
            x += extra_w + gap;

            s_btns[BTN_IDX_SOFT_R].x0 = x; s_btns[BTN_IDX_SOFT_R].y0 = top_edge;
            s_btns[BTN_IDX_SOFT_R].x1 = right_edge; s_btns[BTN_IDX_SOFT_R].y1 = top_edge + pill_h;
        } else {
            float soft_w = min_f(dp_px(86.0f), strip_w * 0.30f);
            float gear_w = dp_px(40.0f);
            float mid_x  = (left_edge + right_edge) * 0.5f;
            s_btns[BTN_IDX_SOFT_L].x0 = left_edge; s_btns[BTN_IDX_SOFT_L].y0 = top_edge;
            s_btns[BTN_IDX_SOFT_L].x1 = left_edge + soft_w; s_btns[BTN_IDX_SOFT_L].y1 = top_edge + pill_h;

            s_btns[BTN_IDX_SETTINGS].x0 = mid_x - gear_w * 0.5f; s_btns[BTN_IDX_SETTINGS].y0 = top_edge;
            s_btns[BTN_IDX_SETTINGS].x1 = mid_x + gear_w * 0.5f; s_btns[BTN_IDX_SETTINGS].y1 = top_edge + pill_h;

            s_btns[BTN_IDX_SOFT_R].x0 = right_edge - soft_w; s_btns[BTN_IDX_SOFT_R].y0 = top_edge;
            s_btns[BTN_IDX_SOFT_R].x1 = right_edge; s_btns[BTN_IDX_SOFT_R].y1 = top_edge + pill_h;
        }
        s_top_bar_bottom_px = top_edge + pill_h + dp_px(6.0f);
    } else {
        float soft_w  = dp_px(66.0f);
        float gear_w  = dp_px(34.0f);
        float extra_w = dp_px(46.0f);
        float gap     = dp_px(5.0f);

        s_btns[BTN_IDX_SOFT_L].x0 = left_edge; s_btns[BTN_IDX_SOFT_L].y0 = top_edge;
        s_btns[BTN_IDX_SOFT_L].x1 = left_edge + soft_w; s_btns[BTN_IDX_SOFT_L].y1 = top_edge + pill_h;

        float gx = left_edge + soft_w + gap;
        s_btns[BTN_IDX_SETTINGS].x0 = gx; s_btns[BTN_IDX_SETTINGS].y0 = top_edge;
        s_btns[BTN_IDX_SETTINGS].x1 = gx + gear_w; s_btns[BTN_IDX_SETTINGS].y1 = top_edge + pill_h;

        if (show_extras) {
            float cam_x = gx + gear_w + gap;
            s_btns[BTN_IDX_CAM].visible = true;
            s_btns[BTN_IDX_CAM].x0 = cam_x; s_btns[BTN_IDX_CAM].y0 = top_edge;
            s_btns[BTN_IDX_CAM].x1 = cam_x + extra_w; s_btns[BTN_IDX_CAM].y1 = top_edge + pill_h;

            float brk_r = right_edge - soft_w - gap;
            s_btns[BTN_IDX_BRAKE].visible = true;
            s_btns[BTN_IDX_BRAKE].x0 = brk_r - extra_w; s_btns[BTN_IDX_BRAKE].y0 = top_edge;
            s_btns[BTN_IDX_BRAKE].x1 = brk_r; s_btns[BTN_IDX_BRAKE].y1 = top_edge + pill_h;
        }

        s_btns[BTN_IDX_SOFT_R].x0 = right_edge - soft_w; s_btns[BTN_IDX_SOFT_R].y0 = top_edge;
        s_btns[BTN_IDX_SOFT_R].x1 = right_edge; s_btns[BTN_IDX_SOFT_R].y1 = top_edge + pill_h;
    }

    /* ---- 2. Bottom Translucent Gameplay Controls (both Portrait & Landscape fullscreen!) ---- */
    if (s_eff_layout == 2) {
        /* Layout 2: Swipe / Tap Fullscreen — minimal corner Item & Boost hexes */
        float boost_r = s_is_portrait
            ? min_f(dp_px(32.0f) * scale, fw * 0.098f)
            : min_f(dp_px(34.0f) * scale, fh * 0.130f);
        float act_r = boost_r * 0.80f;

        s_btns[BTN_IDX_ACT].visible   = true;
        s_btns[BTN_IDX_ACT].is_hex    = true;
        s_btns[BTN_IDX_ACT].cx        = left_edge + act_r + dp_px(4.0f);
        s_btns[BTN_IDX_ACT].cy        = bottom_edge - act_r - dp_px(4.0f);
        s_btns[BTN_IDX_ACT].radius    = act_r;

        s_btns[BTN_IDX_BOOST].visible = true;
        s_btns[BTN_IDX_BOOST].is_hex  = true;
        s_btns[BTN_IDX_BOOST].cx      = right_edge - boost_r - dp_px(4.0f);
        s_btns[BTN_IDX_BOOST].cy      = bottom_edge - boost_r - dp_px(4.0f);
        s_btns[BTN_IDX_BOOST].radius  = boost_r;

        float ctrl_top = s_btns[BTN_IDX_BOOST].cy - boost_r;
        if (show_hex) {
            float hex_r = boost_r * 0.65f;
            s_btns[BTN_IDX_SHARP].visible = true;
            s_btns[BTN_IDX_SHARP].is_hex  = true;
            s_btns[BTN_IDX_SHARP].cx      = s_btns[BTN_IDX_ACT].cx + act_r + hex_r + dp_px(10.0f);
            s_btns[BTN_IDX_SHARP].cy      = bottom_edge - hex_r - dp_px(6.0f);
            s_btns[BTN_IDX_SHARP].radius  = hex_r;
        }
        s_bottom_ctrl_top_px = ctrl_top - dp_px(10.0f);
    } else if (s_eff_layout == 1) {
        /* Layout 1: Two-Thumb L/R Steer Pads + floating Item / Boost hexes */
        float safe_w = max_f(dp_px(200.0f), right_edge - left_edge);
        float pad_w, pad_h;
        if (s_is_portrait) {
            pad_w = min_f(dp_px(142.0f) * scale, (safe_w - dp_px(16.0f)) * 0.46f);
            pad_h = min_f(dp_px(84.0f) * scale, fh * 0.120f);
        } else {
            pad_w = min_f(dp_px(126.0f) * scale, fw * 0.21f);
            pad_h = min_f(dp_px(92.0f) * scale, fh * 0.33f);
        }
        s_pad_l[0] = left_edge;
        s_pad_l[1] = bottom_edge - pad_h;
        s_pad_l[2] = left_edge + pad_w;
        s_pad_l[3] = bottom_edge;

        s_pad_r[0] = right_edge - pad_w;
        s_pad_r[1] = bottom_edge - pad_h;
        s_pad_r[2] = right_edge;
        s_pad_r[3] = bottom_edge;
        s_split_visible = true;

        float boost_r = s_is_portrait
            ? min_f(dp_px(30.0f) * scale, fw * 0.092f)
            : min_f(dp_px(32.0f) * scale, fh * 0.120f);
        float act_r = boost_r * 0.80f;

        s_btns[BTN_IDX_ACT].visible   = true;
        s_btns[BTN_IDX_ACT].is_hex    = true;
        s_btns[BTN_IDX_ACT].cx        = s_pad_l[0] + act_r + dp_px(6.0f);
        s_btns[BTN_IDX_ACT].cy        = s_pad_l[1] - act_r - dp_px(12.0f);
        s_btns[BTN_IDX_ACT].radius    = act_r;

        s_btns[BTN_IDX_BOOST].visible = true;
        s_btns[BTN_IDX_BOOST].is_hex  = true;
        s_btns[BTN_IDX_BOOST].cx      = s_pad_r[2] - boost_r - dp_px(6.0f);
        s_btns[BTN_IDX_BOOST].cy      = s_pad_r[1] - boost_r - dp_px(12.0f);
        s_btns[BTN_IDX_BOOST].radius  = boost_r;

        if (show_hex) {
            float hex_r = boost_r * 0.65f;
            s_btns[BTN_IDX_SHARP].visible = true;
            s_btns[BTN_IDX_SHARP].is_hex  = true;
            s_btns[BTN_IDX_SHARP].cx      = s_btns[BTN_IDX_ACT].cx + act_r + hex_r + dp_px(10.0f);
            s_btns[BTN_IDX_SHARP].cy      = s_btns[BTN_IDX_ACT].cy + dp_px(2.0f);
            s_btns[BTN_IDX_SHARP].radius  = hex_r;
        }
        s_bottom_ctrl_top_px = min_f(s_btns[BTN_IDX_ACT].cy - act_r, s_btns[BTN_IDX_BOOST].cy - boost_r) - dp_px(10.0f);
    } else {
        /* Layout 0: Classic Faceted Octagonal D-Pad + Hexagonal Action Cluster */
        if (s_is_portrait) {
            s_dpad_r = min_f(dp_px(62.0f) * scale, min_f(fw * 0.195f, fh * 0.120f));
        } else {
            s_dpad_r = min_f(dp_px(66.0f) * scale, min_f(fh * 0.26f, fw * 0.135f));
        }
        s_dpad_cx = left_edge + s_dpad_r + dp_px(4.0f);
        s_dpad_cy = bottom_edge - s_dpad_r - dp_px(4.0f);

        float boost_r = min_f(dp_px(33.0f) * scale, s_dpad_r * 0.53f);
        float ok_r    = min_f(dp_px(26.0f) * scale, s_dpad_r * 0.42f);
        float act_r   = min_f(dp_px(23.0f) * scale, s_dpad_r * 0.37f);
        float gap     = dp_px(s_is_portrait ? 9.0f : 12.0f) * min_f(1.1f, scale);

        s_btns[BTN_IDX_BOOST].visible = true;
        s_btns[BTN_IDX_BOOST].is_hex  = true;
        s_btns[BTN_IDX_BOOST].cx      = right_edge - boost_r - dp_px(4.0f);
        s_btns[BTN_IDX_BOOST].cy      = bottom_edge - boost_r - dp_px(4.0f);
        s_btns[BTN_IDX_BOOST].radius  = boost_r;

        float ok_dist = boost_r + ok_r + gap;
        s_btns[BTN_IDX_OK].visible    = true;
        s_btns[BTN_IDX_OK].is_hex     = true;
        s_btns[BTN_IDX_OK].cx         = s_btns[BTN_IDX_BOOST].cx - ok_dist * (s_is_portrait ? 0.88f : 0.92f);
        s_btns[BTN_IDX_OK].cy         = s_btns[BTN_IDX_BOOST].cy - ok_dist * 0.40f;
        s_btns[BTN_IDX_OK].radius     = ok_r;

        float act_dist = boost_r + act_r + gap;
        s_btns[BTN_IDX_ACT].visible   = true;
        s_btns[BTN_IDX_ACT].is_hex    = true;
        s_btns[BTN_IDX_ACT].cx        = s_btns[BTN_IDX_BOOST].cx - dp_px(3.0f);
        s_btns[BTN_IDX_ACT].cy        = s_btns[BTN_IDX_BOOST].cy - act_dist;
        s_btns[BTN_IDX_ACT].radius    = act_r;

        if (show_hex) {
            float hex_r = min_f(dp_px(20.0f) * scale, s_dpad_r * 0.32f);
            s_btns[BTN_IDX_SHARP].visible = true;
            s_btns[BTN_IDX_SHARP].is_hex  = true;
            if (s_is_portrait) {
                /* Tuck HEX cleanly below OK so portrait horizontal span stays compact */
                s_btns[BTN_IDX_SHARP].cx = s_btns[BTN_IDX_OK].cx;
                s_btns[BTN_IDX_SHARP].cy = bottom_edge - hex_r - dp_px(4.0f);
                if (s_btns[BTN_IDX_SHARP].cy < s_btns[BTN_IDX_OK].cy + ok_r + hex_r + dp_px(4.0f)) {
                    s_btns[BTN_IDX_OK].cy -= dp_px(6.0f);
                }
            } else {
                s_btns[BTN_IDX_SHARP].cx = s_btns[BTN_IDX_OK].cx - ok_r - hex_r - dp_px(8.0f);
                s_btns[BTN_IDX_SHARP].cy = bottom_edge - hex_r - dp_px(4.0f);
            }
            s_btns[BTN_IDX_SHARP].radius = hex_r;
        }

        float top_dpad = s_dpad_cy - s_dpad_r;
        float top_act  = s_btns[BTN_IDX_ACT].cy - act_r;
        s_bottom_ctrl_top_px = min_f(top_dpad, top_act) - dp_px(10.0f);
    }

    /* ---- 3. Left-Handed Mirroring (swaps D-Pad & action cluster around safe midpoint) ---- */
    if (s_cfg.touch_mirror) {
        float mid_x = ((float)s_ins_l + (fw - (float)s_ins_r)) * 0.5f;
        if (s_dpad_r > 0.0f) {
            s_dpad_cx = 2.0f * mid_x - s_dpad_cx;
        }
        static const int kMirrorIdx[4] = { BTN_IDX_BOOST, BTN_IDX_OK, BTN_IDX_ACT, BTN_IDX_SHARP };
        for (int i = 0; i < 4; i++) {
            TouchButton *b = &s_btns[kMirrorIdx[i]];
            if (!b->visible) continue;
            if (b->is_hex) {
                b->cx = 2.0f * mid_x - b->cx;
            } else {
                float ol = b->x0, or_ = b->x1;
                b->x0 = 2.0f * mid_x - or_;
                b->x1 = 2.0f * mid_x - ol;
            }
        }
    }
}

float touch_controls_get_reserved_top_px(int win_w, int win_h) {
    if (!touch_controls_is_enabled() || win_w <= 0 || win_h <= 0 || win_h <= win_w) return 0.0f;
    recompute_layout(win_w, win_h);
    return s_top_bar_bottom_px;
}

float touch_controls_get_reserved_bottom_px(int win_w, int win_h) {
    if (!touch_controls_is_enabled() || win_w <= 0 || win_h <= 0 || win_h <= win_w) return 0.0f;
    recompute_layout(win_w, win_h);
    if (!s_show_gameplay_controls) {
        return (float)s_ins_b + dp_px(10.0f);
    }
    float res = (float)win_h - s_bottom_ctrl_top_px;
    return res > 0.0f ? res : 0.0f;
}

bool touch_controls_is_gameplay_visible(int win_w, int win_h) {
    if (!touch_controls_is_enabled() || win_w <= 0 || win_h <= 0) return false;
    recompute_layout(win_w, win_h);
    return s_show_gameplay_controls;
}

/* ================= Per-Frame Update & Pulse Release ================= */
void touch_controls_update(Cpu *cpu, int win_w, int win_h, uint64_t now_us) {
    s_now_us = now_us;
    if (!touch_controls_is_enabled()) return;
    if (win_w > 0 && win_h > 0) {
        recompute_layout(win_w, win_h);
    }

    int mode_sig = (s_show_gameplay_controls ? 1 : 0) |
                   ((s_eff_layout & 3) << 1) |
                   (s_is_portrait ? 8 : 0) |
                   (s_cfg.touch_mirror ? 16 : 0);
    if (s_prev_mode_sig != -1 && mode_sig != s_prev_mode_sig) {
        touch_controls_release_all(cpu);
    }
    s_prev_mode_sig = mode_sig;

    for (int i = 0; i < MAX_PULSES; i++) {
        if (s_pulses[i].active && now_us >= s_pulses[i].release_us) {
            int sc = s_pulses[i].scan, kc = s_pulses[i].key;
            s_pulses[i].active = false;
            release_vkey(cpu, sc, kc);
        }
    }
    if (s_gesture_flash_scan != 0 && now_us >= s_gesture_flash_until_us) {
        s_gesture_flash_scan = 0;
        g_rt.frame_dirty = true;
    }
}

/* ================= Hit Testing & Multi-Touch Dispatch ================= */
static bool hit_button(const TouchButton *b, float x, float y, float slop) {
    if (!b->visible) return false;
    if (b->is_hex) {
        if (b->radius <= 0.0f) return false;
        float dx = x - b->cx, dy = y - b->cy;
        float r = b->radius + slop;
        return (dx * dx + dy * dy) <= (r * r);
    }
    if (b->x1 <= b->x0 || b->y1 <= b->y0) return false;
    return (x >= b->x0 - slop && x <= b->x1 + slop &&
            y >= b->y0 - slop && y <= b->y1 + slop);
}

static bool hit_rect4(const float r[4], float x, float y, float slop) {
    return (x >= r[0] - slop && x <= r[2] + slop &&
            y >= r[1] - slop && y <= r[3] + slop);
}

static bool hit_dpad(float x, float y) {
    if (s_dpad_r <= 0.0f) return false;
    float dx = x - s_dpad_cx, dy = y - s_dpad_cy;
    float r = s_dpad_r * 1.20f;
    return (dx * dx + dy * dy) <= (r * r);
}

static int compute_dpad_dir(float x, float y, int *out_key) {
    float dx = x - s_dpad_cx;
    float dy = y - s_dpad_cy;
    float dist_sq = dx * dx + dy * dy;
    float dead = s_dpad_r * (s_smart_wide_dpad ? 0.12f : 0.20f);
    if (dist_sq < dead * dead) {
        *out_key = 0;
        return 0;
    }
    /* Smart Wide L/R widens horizontal sectors from +/-45 deg to +/-68 deg in Relative Steer */
    float h_bias = s_smart_wide_dpad ? 2.45f : 1.0f;
    if (fabsf(dx) * h_bias >= fabsf(dy)) {
        if (dx < 0.0f) { *out_key = KEY_LEFT;  return SCAN_LEFT; }
        else           { *out_key = KEY_RIGHT; return SCAN_RIGHT; }
    } else {
        if (dy < 0.0f) { *out_key = KEY_UP;    return SCAN_UP; }
        else           { *out_key = KEY_DOWN;  return SCAN_DOWN; }
    }
}

static TouchSlot *find_slot(SDL_FingerID fid) {
    for (int i = 0; i < MAX_TOUCH_SLOTS; i++) {
        if (s_slots[i].active && s_slots[i].fid == fid) return &s_slots[i];
    }
    return NULL;
}

static TouchSlot *alloc_slot(SDL_FingerID fid) {
    TouchSlot *existing = find_slot(fid);
    if (existing) return existing;
    for (int i = 0; i < MAX_TOUCH_SLOTS; i++) {
        if (!s_slots[i].active) {
            memset(&s_slots[i], 0, sizeof(s_slots[i]));
            s_slots[i].active = true;
            s_slots[i].fid = fid;
            return &s_slots[i];
        }
    }
    return NULL;
}

bool touch_controls_handle_finger(Cpu *cpu, int ev_type, SDL_FingerID fid,
                                  float norm_x, float norm_y, int win_w, int win_h) {
    if (!touch_controls_is_enabled() || win_w <= 0 || win_h <= 0) return false;
    recompute_layout(win_w, win_h);

    float px = norm_x * (float)win_w;
    float py = norm_y * (float)win_h;

    if (ev_type == 3) { /* CANCELED */
        touch_controls_release_all(cpu);
        return false;
    }

    if (ev_type == 0) { /* FINGER DOWN */
        /* 0. Corner Settings Gear chip works in BOTH gameplay and menus */
        if (hit_button(&s_btns[BTN_IDX_SETTINGS], px, py, dp_px(8.0f))) {
            TouchSlot *sl = alloc_slot(fid);
            if (sl) {
                sl->target = CTRL_BTN_SETTINGS;
                g_rt.frame_dirty = true;
            }
            return true;
        }

        /* 0b. Interstitial Continue / Back pointed-hex prompt pill (Tutorial Briefing / Credits) */
        if (hit_button(&s_btns[BTN_IDX_PROMPT], px, py, dp_px(10.0f))) {
            TouchSlot *sl = alloc_slot(fid);
            if (sl) {
                sl->target      = CTRL_BTN_PROMPT;
                sl->active_scan = s_btns[BTN_IDX_PROMPT].scan;
                sl->active_key  = s_btns[BTN_IDX_PROMPT].key;
                g_rt.frame_dirty = true;
            }
            return true;
        }

        /* When not in active gameplay (or controls hidden), let finger pass cleanly to menu direct touch! */
        if (!s_show_gameplay_controls) {
            return false;
        }

        /* 1. Action & utility buttons first (so Swipe/Tap never steals button taps) */
        float slop = dp_px(8.0f);
        for (int i = 0; i < BTN_COUNT; i++) {
            if (i == BTN_IDX_SETTINGS || i == BTN_IDX_PROMPT) continue;
            if (hit_button(&s_btns[i], px, py, slop)) {
                TouchSlot *sl = alloc_slot(fid);
                if (sl) {
                    sl->target      = s_btns[i].id;
                    sl->active_scan = s_btns[i].scan;
                    sl->active_key  = s_btns[i].key;
                    press_vkey(cpu, sl->active_scan, sl->active_key);
                }
                return true;
            }
        }

        /* 2. Two-Thumb L/R Steer Pads */
        if (s_split_visible) {
            if (hit_rect4(s_pad_l, px, py, dp_px(6.0f))) {
                TouchSlot *sl = alloc_slot(fid);
                if (sl) {
                    sl->target      = CTRL_PAD_LEFT;
                    sl->active_scan = SCAN_LEFT;
                    sl->active_key  = KEY_LEFT;
                    press_vkey(cpu, sl->active_scan, sl->active_key);
                }
                return true;
            }
            if (hit_rect4(s_pad_r, px, py, dp_px(6.0f))) {
                TouchSlot *sl = alloc_slot(fid);
                if (sl) {
                    sl->target      = CTRL_PAD_RIGHT;
                    sl->active_scan = SCAN_RIGHT;
                    sl->active_key  = KEY_RIGHT;
                    press_vkey(cpu, sl->active_scan, sl->active_key);
                }
                return true;
            }
        }

        /* 3. Classic Octagonal D-Pad */
        if (hit_dpad(px, py)) {
            TouchSlot *sl = alloc_slot(fid);
            if (sl) {
                int k = 0;
                int sc = compute_dpad_dir(px, py, &k);
                sl->target      = CTRL_DPAD;
                sl->active_scan = sc;
                sl->active_key  = k;
                if (sc != 0) press_vkey(cpu, sc, k);
                g_rt.frame_dirty = true;
            }
            return true;
        }

        /* 4. Fullscreen Viewport Tap / Swipe Steering (Layout 2) */
        if (s_eff_layout == 2) {
            TouchSlot *sl = alloc_slot(fid);
            if (sl) {
                sl->target   = CTRL_VIEWPORT_GESTURE;
                sl->anchor_x = px;
                sl->anchor_y = py;
                sl->last_gesture_dir = 0;
                if (g_cfg.ctrl_steer_mode == 0) {
                    /* Instant 0ms tap-left / tap-right steering on fullscreen halves */
                    if (px < (float)win_w * 0.5f) {
                        sl->last_gesture_dir = SCAN_LEFT;
                        fire_gesture_pulse(cpu, SCAN_LEFT, KEY_LEFT);
                    } else {
                        sl->last_gesture_dir = SCAN_RIGHT;
                        fire_gesture_pulse(cpu, SCAN_RIGHT, KEY_RIGHT);
                    }
                }
            }
            return true;
        }

        return false;
    }

    TouchSlot *sl = find_slot(fid);
    if (!sl) return false;

    if (ev_type == 1) { /* FINGER MOTION */
        if (sl->target == CTRL_DPAD) {
            int new_k = 0;
            int new_sc = compute_dpad_dir(px, py, &new_k);
            if (new_sc != sl->active_scan) {
                if (sl->active_scan != 0) release_vkey(cpu, sl->active_scan, sl->active_key);
                sl->active_scan = new_sc;
                sl->active_key  = new_k;
                if (new_sc != 0) press_vkey(cpu, new_sc, new_k);
                g_rt.frame_dirty = true;
            }
        } else if (sl->target == CTRL_VIEWPORT_GESTURE) {
            float dx = px - sl->anchor_x;
            float dy = py - sl->anchor_y;
            float thresh = dp_px(g_cfg.ctrl_steer_mode == 0 ? 28.0f : 22.0f);
            if (g_cfg.ctrl_steer_mode == 0) {
                if (fabsf(dx) >= thresh && fabsf(dx) >= fabsf(dy)) {
                    int sc = (dx < 0.0f) ? SCAN_LEFT : SCAN_RIGHT;
                    int kc = (dx < 0.0f) ? KEY_LEFT  : KEY_RIGHT;
                    if (sc != sl->last_gesture_dir || fabsf(dx) >= thresh * 1.45f) {
                        sl->last_gesture_dir = sc;
                        sl->anchor_x = px;
                        sl->anchor_y = py;
                        fire_gesture_pulse(cpu, sc, kc);
                    }
                }
            } else {
                float dist_sq = dx * dx + dy * dy;
                if (dist_sq >= thresh * thresh) {
                    int sc, kc;
                    if (fabsf(dx) >= fabsf(dy)) {
                        sc = (dx < 0.0f) ? SCAN_LEFT : SCAN_RIGHT;
                        kc = (dx < 0.0f) ? KEY_LEFT  : KEY_RIGHT;
                    } else {
                        sc = (dy < 0.0f) ? SCAN_UP   : SCAN_DOWN;
                        kc = (dy < 0.0f) ? KEY_UP    : KEY_DOWN;
                    }
                    sl->anchor_x = px;
                    sl->anchor_y = py;
                    if (sc != sl->last_gesture_dir || g_cfg.ctrl_steer_mode == 2) {
                        sl->last_gesture_dir = sc;
                        fire_gesture_pulse(cpu, sc, kc);
                    }
                }
            }
        }
        return true;
    }

    if (ev_type == 2) { /* FINGER UP */
        TouchCtrlId target = sl->target;
        int sc = sl->active_scan, kc = sl->active_key;
        sl->active = false;
        if (target == CTRL_BTN_SETTINGS) {
            if (hit_button(&s_btns[BTN_IDX_SETTINGS], px, py, dp_px(14.0f))) {
                if (s_cfg.haptics) android_bridge_push_haptic(HAPTIC_UI_TAP);
                touch_controls_release_all(cpu);
                menu_port_open_settings(cpu);
            }
            g_rt.frame_dirty = true;
        } else if (target == CTRL_BTN_PROMPT) {
            if (hit_button(&s_btns[BTN_IDX_PROMPT], px, py, dp_px(16.0f)) && sc != 0) {
                if (s_cfg.haptics) android_bridge_push_haptic(HAPTIC_UI_TAP);
                rt_send_key(cpu, sc, kc, 3);
                rt_send_key(cpu, sc, kc, 1);
                rt_send_key(cpu, sc, kc, 2);
            }
            g_rt.frame_dirty = true;
        } else if (sc != 0) {
            release_vkey(cpu, sc, kc);
        }
        return true;
    }

    return false;
}

/* ================= Snakes-Native Geometry Builders & Drawing ================= */
static void build_reg_poly(float *out_xy, float cx, float cy, float r, int sides, float start_deg) {
    for (int i = 0; i < sides; i++) {
        float rad = (start_deg + (360.0f / (float)sides) * (float)i) * (float)(M_PI / 180.0);
        out_xy[i * 2 + 0] = cx + cosf(rad) * r;
        out_xy[i * 2 + 1] = cy + sinf(rad) * r;
    }
}

static void build_pointed_hex(float *out_xy, float x0, float y0, float x1, float y1) {
    float w = x1 - x0, h = y1 - y0;
    float cy = (y0 + y1) * 0.5f;
    float tip = min_f(h * 0.44f, w * 0.22f);
    out_xy[0]  = x0 + tip; out_xy[1]  = y0;
    out_xy[2]  = x1 - tip; out_xy[3]  = y0;
    out_xy[4]  = x1;       out_xy[5]  = cy;
    out_xy[6]  = x1 - tip; out_xy[7]  = y1;
    out_xy[8]  = x0 + tip; out_xy[9]  = y1;
    out_xy[10] = x0;       out_xy[11] = cy;
}

static void build_chamfer_rect(float *out_xy, float x0, float y0, float x1, float y1, float chamfer) {
    float c = min_f(chamfer, min_f((x1 - x0) * 0.28f, (y1 - y0) * 0.28f));
    out_xy[0]  = x0 + c; out_xy[1]  = y0;
    out_xy[2]  = x1 - c; out_xy[3]  = y0;
    out_xy[4]  = x1;     out_xy[5]  = y0 + c;
    out_xy[6]  = x1;     out_xy[7]  = y1 - c;
    out_xy[8]  = x1 - c; out_xy[9]  = y1;
    out_xy[10] = x0 + c; out_xy[11] = y1;
    out_xy[12] = x0;     out_xy[13] = y1 - c;
    out_xy[14] = x0;     out_xy[15] = y0 + c;
}

static void draw_chevron(float cx, float cy, float sz, float deg, float r, float g, float b, float a) {
    float rad = deg * (float)(M_PI / 180.0);
    float cs = cosf(rad), sn = sinf(rad);
    const float lx[3] = { 0.0f,  sz * 0.90f, -sz * 0.90f };
    const float ly[3] = { -sz,   sz * 0.64f,  sz * 0.64f };
    float pts[6];
    for (int i = 0; i < 3; i++) {
        pts[i * 2 + 0] = cx + lx[i] * cs - ly[i] * sn;
        pts[i * 2 + 1] = cy + lx[i] * sn + ly[i] * cs;
    }
    gl_ui_fill_poly(pts, 3, r, g, b, a, false);
}

static void draw_gear_icon(float cx, float cy, float radius, float r, float g, float b, float a) {
    float ring[24];
    build_reg_poly(ring, cx, cy, radius * 0.54f, 12, 0.0f);
    gl_ui_stroke_poly(ring, 12, dp_px(1.8f), r, g, b, a);
    float in_r  = radius * 0.62f;
    float out_r = radius * 0.98f;
    float tooth_w = dp_px(2.1f);
    for (int i = 0; i < 8; i++) {
        float ang = (float)i * (float)(M_PI / 4.0);
        float cs = cosf(ang), sn = sinf(ang);
        gl_ui_line(cx + cs * in_r, cy + sn * in_r,
                   cx + cs * out_r, cy + sn * out_r,
                   tooth_w, r, g, b, a);
    }
}

static inline void blend_press_flash(float br, float bg, float bb, float *or_, float *og, float *ob) {
    /* Mirrors Snakes' lerp_rgb444_white(bg_col, fade) click flash */
    *or_ = min_f(1.0f, (br + 0.667f) * 0.5f);
    *og  = min_f(1.0f, (bg + 0.667f) * 0.5f);
    *ob  = min_f(1.0f, (bb + 0.922f) * 0.5f);
}

static void draw_ui_label(const char *txt, float cx, float cy, float px_h,
                          float r, float g, float b, float a) {
    float off = dp_px(0.95f);
    gl_ui_text_centered(txt, cx + off, cy + off, px_h, 0.0f, 0.0f, 0.0f, a * 0.85f);
    gl_ui_text_centered(txt, cx, cy, px_h, r, g, b, a);
}

static void draw_utility_chip(const TouchButton *b, bool pressed, float opacity_mul) {
    float hex[12];
    build_pointed_hex(hex, b->x0, b->y0, b->x1, b->y1);

    float fr = b->fill_r, fg = b->fill_g, fb = b->fill_b;
    float fill_a, rim_r, rim_g, rim_b, rim_a, stroke_w;
    if (pressed) {
        blend_press_flash(fr, fg, fb, &fr, &fg, &fb);
        fill_a   = min_f(1.0f, 0.94f * opacity_mul);
        rim_r = 1.0f; rim_g = 1.0f; rim_b = 1.0f;
        rim_a    = min_f(1.0f, 1.00f * opacity_mul);
        stroke_w = dp_px(1.55f);
    } else {
        fill_a   = 0.72f * opacity_mul;
        if (b->id == CTRL_BTN_BRAKE) {
            rim_r = b->rim_r; rim_g = b->rim_g; rim_b = b->rim_b;
        } else {
            rim_r = 0.320f; rim_g = 0.320f; rim_b = 0.620f;
        }
        rim_a    = 0.76f * opacity_mul;
        stroke_w = dp_px(1.10f);
    }

    gl_ui_fill_poly(hex, 6, fr, fg, fb, fill_a, true);
    gl_ui_stroke_poly(hex, 6, stroke_w, rim_r, rim_g, rim_b, rim_a);

    float cx = (b->x0 + b->x1) * 0.5f;
    float cy = (b->y0 + b->y1) * 0.5f;
    float w  = b->x1 - b->x0;
    float tr = pressed ? 1.0f : b->rim_r;
    float tg = pressed ? 1.0f : b->rim_g;
    float tb = pressed ? 1.0f : b->rim_b;
    float ta = min_f(1.0f, (pressed ? 1.0f : 0.96f) * opacity_mul);

    if (b->id == CTRL_BTN_SETTINGS) {
        draw_gear_icon(cx, cy, dp_px(6.2f), tr, tg, tb, ta);
    } else if (b->id == CTRL_BTN_SOFT_R) {
        bool compact = (w < dp_px(76.0f));
        float text_h = dp_px(compact ? 8.2f : 9.2f);
        float icon_x = cx - dp_px(compact ? 19.5f : 23.0f);
        float bar_h  = dp_px(6.8f);
        float bar_w  = dp_px(1.7f);
        gl_ui_fill_rect(icon_x - dp_px(2.3f), cy - bar_h * 0.5f,
                        icon_x - dp_px(2.3f) + bar_w, cy + bar_h * 0.5f, tr, tg, tb, ta);
        gl_ui_fill_rect(icon_x + dp_px(0.9f), cy - bar_h * 0.5f,
                        icon_x + dp_px(0.9f) + bar_w, cy + bar_h * 0.5f, tr, tg, tb, ta);
        draw_ui_label(b->label, cx + dp_px(compact ? 6.0f : 6.5f), cy, text_h, tr, tg, tb, ta);
    } else {
        float text_h = dp_px(w < dp_px(56.0f) ? 8.4f : 9.4f);
        draw_ui_label(b->label, cx, cy, text_h, tr, tg, tb, ta);
    }
}

static void draw_hex_action(const TouchButton *b, float opacity_mul) {
    bool pressed = is_key_held(b->scan) || is_ctrl_pressed(b->id);
    float hex[12];
    float hex_r = b->radius * 1.04f;
    build_reg_poly(hex, b->cx, b->cy, hex_r, 6, 0.0f);

    float fr = b->fill_r, fg = b->fill_g, fb = b->fill_b;
    float fill_a, rim_r, rim_g, rim_b, rim_a, stroke_w;
    if (pressed) {
        blend_press_flash(fr, fg, fb, &fr, &fg, &fb);
        fill_a   = min_f(1.0f, 0.90f * opacity_mul);
        rim_r = 1.0f; rim_g = 1.0f; rim_b = 1.0f;
        rim_a    = min_f(1.0f, 1.00f * opacity_mul);
        stroke_w = dp_px(1.9f);
    } else {
        fill_a   = 0.72f * opacity_mul;
        rim_r = b->rim_r; rim_g = b->rim_g; rim_b = b->rim_b;
        rim_a    = 0.82f * opacity_mul;
        stroke_w = dp_px(1.30f);
    }

    gl_ui_fill_poly(hex, 6, fr, fg, fb, fill_a, true);
    gl_ui_stroke_poly(hex, 6, stroke_w, rim_r, rim_g, rim_b, rim_a);

    if (pressed) {
        float inner[12];
        build_reg_poly(inner, b->cx, b->cy, hex_r * 0.84f, 6, 0.0f);
        gl_ui_stroke_poly(inner, 6, dp_px(0.9f), 1.0f, 1.0f, 1.0f, 0.58f * opacity_mul);
    }

    float tr = pressed ? 1.0f : b->rim_r;
    float tg = pressed ? 1.0f : b->rim_g;
    float tb = pressed ? 1.0f : b->rim_b;
    float ta = min_f(1.0f, (pressed ? 1.0f : 0.96f) * opacity_mul);

    size_t slen = strlen(b->label);
    float label_h = b->radius * (slen >= 5 ? 0.255f : (slen > 3 ? 0.295f : 0.39f));
    if (b->sublabel) {
        draw_ui_label(b->label, b->cx, b->cy - b->radius * 0.11f, label_h, tr, tg, tb, ta);
        draw_ui_label(b->sublabel, b->cx, b->cy + b->radius * 0.36f,
                      b->radius * 0.23f, b->rim_r, b->rim_g, b->rim_b, 0.68f * opacity_mul);
    } else {
        draw_ui_label(b->label, b->cx, b->cy, label_h, tr, tg, tb, ta);
    }
}

static void draw_dpad_dir(int scan, float cx, float cy, float deg, float opacity_mul, bool dimmed) {
    bool active = is_key_held(scan);
    if (active) {
        gl_ui_radial_glow(cx, cy, s_dpad_r * 0.34f, 0.667f, 0.667f, 1.0f, 0.78f * opacity_mul);
        draw_chevron(cx, cy, s_dpad_r * 0.125f, deg, 1.0f, 1.0f, 1.0f, min_f(1.0f, 1.0f * opacity_mul));
    } else if (dimmed) {
        draw_chevron(cx, cy, s_dpad_r * 0.115f, deg, 0.400f, 0.400f, 0.600f, 0.30f * opacity_mul);
    } else {
        draw_chevron(cx, cy, s_dpad_r * 0.120f, deg, 0.667f, 0.667f, 1.0f, 0.90f * opacity_mul);
    }
}

static void draw_dpad(float opacity_mul) {
    if (s_dpad_r <= 0.0f) return;

    /* 8-sided octagonal Snakes cyber housing */
    float oct[16];
    build_reg_poly(oct, s_dpad_cx, s_dpad_cy, s_dpad_r * 1.03f, 8, 22.5f);
    gl_ui_fill_poly(oct, 8, 0.027f, 0.016f, 0.133f, 0.62f * opacity_mul, false);
    gl_ui_stroke_poly(oct, 8, dp_px(1.25f), 0.300f, 0.300f, 0.580f, 0.74f * opacity_mul);

    /* Chamfered Snakes cobalt cross (#110066) */
    float arm_w   = s_dpad_r * 0.42f;
    float arm_len = s_dpad_r * 0.80f;
    float tip_c   = dp_px(5.0f);
    float arm[16];

    build_chamfer_rect(arm, s_dpad_cx - arm_w * 0.5f, s_dpad_cy - arm_len,
                       s_dpad_cx + arm_w * 0.5f, s_dpad_cy + arm_len, tip_c);
    gl_ui_fill_poly(arm, 8, 0.067f, 0.000f, 0.400f, 0.74f * opacity_mul, true);
    gl_ui_stroke_poly(arm, 8, dp_px(1.0f), 0.350f, 0.350f, 0.720f, 0.60f * opacity_mul);

    build_chamfer_rect(arm, s_dpad_cx - arm_len, s_dpad_cy - arm_w * 0.5f,
                       s_dpad_cx + arm_len, s_dpad_cy + arm_w * 0.5f, tip_c);
    gl_ui_fill_poly(arm, 8, 0.067f, 0.000f, 0.400f, 0.74f * opacity_mul, true);
    gl_ui_stroke_poly(arm, 8, dp_px(1.0f), 0.350f, 0.350f, 0.720f, 0.60f * opacity_mul);

    /* Seamless inner cross center fill */
    float ih = arm_w * 0.5f - dp_px(0.8f);
    gl_ui_fill_rect(s_dpad_cx - ih, s_dpad_cy - ih, s_dpad_cx + ih, s_dpad_cy + ih,
                    0.067f, 0.000f, 0.400f, 0.74f * opacity_mul);

    /* Directional chevrons */
    draw_dpad_dir(SCAN_UP,    s_dpad_cx, s_dpad_cy - s_dpad_r * 0.55f,   0.0f, opacity_mul, s_smart_wide_dpad);
    draw_dpad_dir(SCAN_DOWN,  s_dpad_cx, s_dpad_cy + s_dpad_r * 0.55f, 180.0f, opacity_mul, s_smart_wide_dpad);
    draw_dpad_dir(SCAN_LEFT,  s_dpad_cx - s_dpad_r * 0.55f, s_dpad_cy, -90.0f, opacity_mul, false);
    draw_dpad_dir(SCAN_RIGHT, s_dpad_cx + s_dpad_r * 0.55f, s_dpad_cy,  90.0f, opacity_mul, false);

    /* Faceted diamond center thumb well */
    float well[8];
    build_reg_poly(well, s_dpad_cx, s_dpad_cy, s_dpad_r * 0.165f, 4, 0.0f);
    gl_ui_fill_poly(well, 4, 0.027f, 0.016f, 0.133f, 0.74f * opacity_mul, false);
    gl_ui_stroke_poly(well, 4, dp_px(1.0f), 0.400f, 0.400f, 0.698f, 0.54f * opacity_mul);
}

static void draw_steer_pad(const float r[4], bool is_left, bool pressed, float opacity_mul) {
    float poly[16];
    build_chamfer_rect(poly, r[0], r[1], r[2], r[3], dp_px(13.0f));

    float fr = 0.067f, fg = 0.000f, fb = 0.400f;
    float fill_a, rim_r, rim_g, rim_b, rim_a, stroke_w;
    if (pressed) {
        blend_press_flash(fr, fg, fb, &fr, &fg, &fb);
        fill_a = min_f(1.0f, 0.88f * opacity_mul);
        rim_r = 1.0f; rim_g = 1.0f; rim_b = 1.0f;
        rim_a = min_f(1.0f, 1.0f * opacity_mul);
        stroke_w = dp_px(1.8f);
    } else {
        fill_a = 0.68f * opacity_mul;
        rim_r = 0.300f; rim_g = 0.300f; rim_b = 0.600f;
        rim_a = 0.76f * opacity_mul;
        stroke_w = dp_px(1.25f);
    }
    gl_ui_fill_poly(poly, 8, fr, fg, fb, fill_a, true);
    gl_ui_stroke_poly(poly, 8, stroke_w, rim_r, rim_g, rim_b, rim_a);

    /* Snakes horizontal side-rail accent along outer edge */
    float cx = (r[0] + r[2]) * 0.5f;
    float cy = (r[1] + r[3]) * 0.5f;
    float rail_h = dp_px(2.0f);
    float rail_w = dp_px(10.0f);
    float ar = pressed ? 1.0f : 0.400f;
    float ag = pressed ? 1.0f : 0.400f;
    float ab = pressed ? 1.0f : 0.698f;
    float aa = pressed ? min_f(1.0f, 0.94f * opacity_mul) : (0.56f * opacity_mul);
    if (is_left) {
        gl_ui_fill_rect(r[0] + dp_px(2.0f), cy - rail_h, r[0] + rail_w, cy + rail_h, ar, ag, ab, aa);
    } else {
        gl_ui_fill_rect(r[2] - rail_w, cy - rail_h, r[2] - dp_px(2.0f), cy + rail_h, ar, ag, ab, aa);
    }

    float pw = r[2] - r[0], ph = r[3] - r[1];
    float chev_sz = min_f(dp_px(14.0f), min_f(pw, ph) * 0.17f);
    float cr = pressed ? 1.0f : 0.667f;
    float cg = pressed ? 1.0f : 0.667f;
    float cb = pressed ? 1.0f : 1.000f;
    float ca = pressed ? min_f(1.0f, 1.0f * opacity_mul) : (0.94f * opacity_mul);
    draw_chevron(cx + dp_px(1.0f), cy - dp_px(6.0f), chev_sz, is_left ? -90.0f : 90.0f, 0.0f, 0.0f, 0.0f, ca * 0.55f);
    draw_chevron(cx, cy - dp_px(7.0f), chev_sz, is_left ? -90.0f : 90.0f, cr, cg, cb, ca);
    draw_ui_label(is_left ? "LEFT" : "RIGHT", cx, cy + dp_px(15.0f), dp_px(10.0f),
                  cr, cg, cb, ca);
}

static void draw_swipe_hints(int win_w, int win_h, float opacity_mul) {
    float fw = (float)win_w, fh = (float)win_h;
    bool flash_active = (s_gesture_flash_scan != 0 && s_now_us < s_gesture_flash_until_us);
    float edge_y = fh * 0.5f;
    float margin = max_f(dp_px(14.0f), (float)max_f((float)s_ins_l, (float)s_ins_r) + dp_px(10.0f));

    if (g_cfg.ctrl_steer_mode == 0) {
        bool flash_l = flash_active && (s_gesture_flash_scan == SCAN_LEFT);
        bool flash_r = flash_active && (s_gesture_flash_scan == SCAN_RIGHT);
        if (flash_l) {
            gl_ui_gradient_rect_h(0.0f, 0.0f, fw * 0.16f, fh, 0.667f, 0.667f, 1.0f, 0.28f * opacity_mul, 0.0f);
        }
        if (flash_r) {
            gl_ui_gradient_rect_h(fw * 0.84f, 0.0f, fw, fh, 0.667f, 0.667f, 1.0f, 0.0f, 0.28f * opacity_mul);
        }
        draw_chevron(margin + dp_px(6.0f), edge_y, dp_px(7.5f), -90.0f,
                     flash_l ? 1.0f : 0.667f, flash_l ? 1.0f : 0.667f, 1.0f,
                     flash_l ? 0.94f : (0.24f * opacity_mul));
        draw_chevron(fw - margin - dp_px(6.0f), edge_y, dp_px(7.5f), 90.0f,
                     flash_r ? 1.0f : 0.667f, flash_r ? 1.0f : 0.667f, 1.0f,
                     flash_r ? 0.94f : (0.24f * opacity_mul));
    } else if (flash_active) {
        float cx = fw * 0.5f, cy = edge_y, deg = 0.0f;
        if      (s_gesture_flash_scan == SCAN_LEFT)  { cx = margin + dp_px(18.0f); deg = -90.0f; }
        else if (s_gesture_flash_scan == SCAN_RIGHT) { cx = fw - margin - dp_px(18.0f); deg = 90.0f; }
        else if (s_gesture_flash_scan == SCAN_UP)    { cy = (float)s_ins_t + dp_px(44.0f); deg = 0.0f; }
        else if (s_gesture_flash_scan == SCAN_DOWN)  { cy = fh - (float)s_ins_b - dp_px(30.0f); deg = 180.0f; }
        draw_chevron(cx, cy, dp_px(10.0f), deg, 0.667f, 0.667f, 1.0f, 0.90f);
    }
}

void touch_controls_render(int win_w, int win_h) {
    if (!touch_controls_is_enabled() || win_w <= 0 || win_h <= 0) return;
    recompute_layout(win_w, win_h);

    gl_ui_begin(win_w, win_h);

    float opacity_mul = clamp_f((float)s_cfg.touch_opacity / 100.0f, 0.30f, 1.00f);

    if (!s_show_gameplay_controls) {
        /* Subtle corner Gear chip during menus / gamepad / hidden mode */
        draw_utility_chip(&s_btns[BTN_IDX_SETTINGS], is_ctrl_pressed(CTRL_BTN_SETTINGS),
                          min_f(opacity_mul, 0.62f));

        /* Native Snakes pointed-hex prompt bar on Tutorial Briefing ("Continue") & Credits ("Back") */
        if (s_btns[BTN_IDX_PROMPT].visible) {
            const TouchButton *pb = &s_btns[BTN_IDX_PROMPT];
            bool pressed = is_ctrl_pressed(CTRL_BTN_PROMPT);
            float cy = (pb->y0 + pb->y1) * 0.5f;
            float rail_h = dp_px(3.2f);
            gl_ui_fill_rect(0.0f, cy - rail_h, pb->x0 + dp_px(8.0f), cy + rail_h,
                            0.067f, 0.000f, 0.400f, 0.85f);
            gl_ui_fill_rect(pb->x1 - dp_px(8.0f), cy - rail_h, (float)win_w, cy + rail_h,
                            0.067f, 0.000f, 0.400f, 0.85f);
            float hex[12];
            build_pointed_hex(hex, pb->x0, pb->y0, pb->x1, pb->y1);
            float fr = pb->fill_r, fg = pb->fill_g, fb = pb->fill_b;
            if (pressed) blend_press_flash(fr, fg, fb, &fr, &fg, &fb);
            gl_ui_fill_poly(hex, 6, fr, fg, fb, pressed ? 0.96f : 0.90f, true);
            gl_ui_stroke_poly(hex, 6, dp_px(pressed ? 2.0f : 1.5f),
                              pressed ? 1.0f : 0.667f,
                              pressed ? 1.0f : 0.667f,
                              1.0f,
                              pressed ? 1.0f : 0.92f);
            draw_ui_label(pb->label, (pb->x0 + pb->x1) * 0.5f, cy, dp_px(12.2f),
                          1.0f, 1.0f, 1.0f, 0.98f);
        }

        gl_ui_end();
        return;
    }

    /* Subtle Snakes horizontal cobalt rail threading through the Portrait top utility strip */
    if (s_is_portrait && s_btns[BTN_IDX_SETTINGS].visible) {
        float rail_cy = (s_btns[BTN_IDX_SETTINGS].y0 + s_btns[BTN_IDX_SETTINGS].y1) * 0.5f;
        float rail_h  = dp_px(1.8f);
        gl_ui_fill_rect(0.0f, rail_cy - rail_h, (float)win_w, rail_cy + rail_h,
                        0.067f, 0.000f, 0.400f, 0.45f * opacity_mul);
    }

    if (s_eff_layout == 2) {
        draw_swipe_hints(win_w, win_h, opacity_mul);
    }
    if (s_dpad_r > 0.0f) {
        draw_dpad(opacity_mul);
    }
    if (s_split_visible) {
        draw_steer_pad(s_pad_l, true,  is_ctrl_pressed(CTRL_PAD_LEFT)  || is_key_held(SCAN_LEFT),  opacity_mul);
        draw_steer_pad(s_pad_r, false, is_ctrl_pressed(CTRL_PAD_RIGHT) || is_key_held(SCAN_RIGHT), opacity_mul);
    }

    for (int i = 0; i < BTN_COUNT; i++) {
        const TouchButton *b = &s_btns[i];
        if (!b->visible) continue;
        if (b->is_hex) {
            draw_hex_action(b, opacity_mul);
        } else if (b->id == CTRL_BTN_SETTINGS) {
            draw_utility_chip(b, is_ctrl_pressed(CTRL_BTN_SETTINGS), opacity_mul);
        } else {
            draw_utility_chip(b, is_key_held(b->scan) || is_ctrl_pressed(b->id), opacity_mul);
        }
    }

    gl_ui_end();
}
