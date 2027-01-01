/*
 * Native In-Game Multi-Touch Controls for Snakes HD (100% C + OpenGL + SDL3)
 *
 * Built strictly from Snakes' own native UI design language:
 *   - Exact 12-vertex CMenuItem / CSideTabButton / CMenuHighlightButton beveled-octagon geometry
 *     (flat vertical nose = 2/9 height, 45-deg bevels = 1/3 height, welded horizontal rails)
 *   - 100% flat CRenderer3D RGB444 fills (zero fake glass/gloss):
 *       Profile A cobalt  (#110066 fill, #AAAAFF active, #666699 idle, #444466 dim)
 *       Profile B crimson (#771111 fill, #FFBBBB active, #AA7777 idle)
 *       Selector green    (#00EE55 / #007700)
 *   - Exact 0.90-virt-px WING1/WING2 open top & bottom polylines with smooth focus breathing
 *     and lerp_rgb444_white click-flash decay
 *   - Exact Snakes FreeType bold menu typography (or Symbian bitmap pixel font in Vanilla mode)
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

/* ================= Exact Snakes Official RGB444 Palette (camera3d.c) ================= */
/* Profile A: Standard Menus & Controls (0x0106 / 0x0AAF / 0x0669 / 0x0446) */
#define PAL_A_BG_R   0.0667f
#define PAL_A_BG_G   0.0000f
#define PAL_A_BG_B   0.4000f

#define PAL_A_HI_R   0.6667f
#define PAL_A_HI_G   0.6667f
#define PAL_A_HI_B   1.0000f

#define PAL_A_MID_R  0.4000f
#define PAL_A_MID_G  0.4000f
#define PAL_A_MID_B  0.6000f

#define PAL_A_DIM_R  0.2667f
#define PAL_A_DIM_G  0.2667f
#define PAL_A_DIM_B  0.4000f

/* Profile B: Crimson Accent (0x0711 / 0x0FBB / 0x0A77) */
#define PAL_B_BG_R   0.4667f
#define PAL_B_BG_G   0.0667f
#define PAL_B_BG_B   0.0667f

#define PAL_B_HI_R   1.0000f
#define PAL_B_HI_G   0.7333f
#define PAL_B_HI_B   0.7333f

#define PAL_B_MID_R  0.6667f
#define PAL_B_MID_G  0.4667f
#define PAL_B_MID_B  0.4667f

/* Selector / Pickup Green (ui_widgets.c: 0x00F0 / 0x0070) */
#define PAL_GRN_HI_R 0.2000f
#define PAL_GRN_HI_G 0.9333f
#define PAL_GRN_HI_B 0.4667f

#define PAL_GRN_MD_R 0.1333f
#define PAL_GRN_MD_G 0.6000f
#define PAL_GRN_MD_B 0.3333f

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

typedef enum RailAttach {
    RAIL_NONE  = 0,  /* Standalone CMenuHighlightButton beveled octagon */
    RAIL_LEFT  = 1,  /* CSideTabButton welded to left screen edge */
    RAIL_RIGHT = 2,  /* CSideTabButton welded to right screen edge */
    RAIL_BOTH  = 3,  /* Full CMenuButton with rails to both screen edges */
    RAIL_STRIP = 4   /* Mounted on shared top utility horizontal rail */
} RailAttach;

typedef struct TouchButton {
    TouchCtrlId id;
    const char *label;
    int         scan;
    int         key;
    RailAttach  rail;
    bool        visible;
    float       x0, y0, x1, y1;
    float       fill_r, fill_g, fill_b;
    float       hi_r, hi_g, hi_b;
    float       mid_r, mid_g, mid_b;
    float       rim_r, rim_g, rim_b; /* optional distinct hairline accent (e.g. selector green on Item) */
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
static float        s_virt_px = 3.0f; /* exact px per 176x208 virtual unit */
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
static float        s_btn_flash[BTN_COUNT];
static float        s_pad_flash[2];
static TouchSlot    s_slots[MAX_TOUCH_SLOTS];
static KeyRef       s_keys[MAX_KEY_REFS];
static GesturePulse s_pulses[MAX_PULSES];

static uint64_t     s_now_us = 0;
static uint64_t     s_prev_update_us = 0;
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

/* Exact Snakes lerp_rgb444_white (ui_menu_mgr.c:164) */
static inline void lerp_to_white(float r, float g, float b, float fade,
                                 float *or_, float *og, float *ob) {
    float inv = 1.0f - fade;
    *or_ = r * inv + fade;
    *og  = g * inv + fade;
    *ob  = b * inv + fade;
}

static void init_buttons_spec(void) {
    memset(s_btns, 0, sizeof(s_btns));
    memset(s_btn_flash, 0, sizeof(s_btn_flash));
    memset(s_pad_flash, 0, sizeof(s_pad_flash));

    /* All buttons use Snakes' exact official Profile A (#110066) and Profile B (#771111) */
    s_btns[BTN_IDX_BOOST] = (TouchButton){
        CTRL_BTN_BOOST, "Boost", SCAN_BOOST, KEY_BOOST, RAIL_RIGHT, false,
        0, 0, 0, 0,
        PAL_B_BG_R, PAL_B_BG_G, PAL_B_BG_B,
        PAL_B_HI_R, PAL_B_HI_G, PAL_B_HI_B,
        PAL_B_MID_R, PAL_B_MID_G, PAL_B_MID_B,
        PAL_B_HI_R, PAL_B_HI_G, PAL_B_HI_B
    };
    s_btns[BTN_IDX_OK] = (TouchButton){
        CTRL_BTN_OK, "OK", SCAN_SELECT, KEY_SELECT, RAIL_NONE, false,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B
    };
    s_btns[BTN_IDX_ACT] = (TouchButton){
        CTRL_BTN_ACT, "Item", SCAN_SECONDARY, KEY_SECONDARY, RAIL_RIGHT, false,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B
    };
    s_btns[BTN_IDX_SHARP] = (TouchButton){
        CTRL_BTN_SHARP, "Hex", SCAN_SHARP, KEY_SHARP, RAIL_NONE, false,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B
    };
    s_btns[BTN_IDX_CAM] = (TouchButton){
        CTRL_BTN_CAM, "Cam", SCAN_CAMERA, KEY_CAMERA, RAIL_STRIP, false,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B
    };
    s_btns[BTN_IDX_BRAKE] = (TouchButton){
        CTRL_BTN_BRAKE, "Brake", SCAN_BRAKE, KEY_BRAKE, RAIL_STRIP, false,
        0, 0, 0, 0,
        PAL_B_BG_R, PAL_B_BG_G, PAL_B_BG_B,
        PAL_B_HI_R, PAL_B_HI_G, PAL_B_HI_B,
        PAL_B_MID_R, PAL_B_MID_G, PAL_B_MID_B,
        PAL_B_MID_R, PAL_B_MID_G, PAL_B_MID_B
    };
    s_btns[BTN_IDX_SOFT_L] = (TouchButton){
        CTRL_BTN_SOFT_L, "Menu", SCAN_SOFT_L, KEY_SOFT_L, RAIL_STRIP, false,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B
    };
    s_btns[BTN_IDX_SOFT_R] = (TouchButton){
        CTRL_BTN_SOFT_R, "Pause", SCAN_SOFT_R, KEY_SOFT_R, RAIL_STRIP, false,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B
    };
    s_btns[BTN_IDX_SETTINGS] = (TouchButton){
        CTRL_BTN_SETTINGS, "", 0, 0, RAIL_RIGHT, true,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B
    };
    s_btns[BTN_IDX_PROMPT] = (TouchButton){
        CTRL_BTN_PROMPT, "Continue", SCAN_SELECT, KEY_SELECT, RAIL_BOTH, false,
        0, 0, 0, 0,
        PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
        PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B,
        PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B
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
    s_prev_update_us = 0;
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

/* ================= Ref-Counted Virtual Key Dispatch ================= */
static bool is_key_held(int scan) {
    if (scan == 0) return false;
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].scan == scan && s_keys[i].count > 0) return true;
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
    if (!cpu || scan == 0) return;
    int free_idx = -1;
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].scan == scan && s_keys[i].count > 0) {
            s_keys[i].count++;
            return;
        }
        if (s_keys[i].count <= 0 && free_idx < 0) free_idx = i;
    }
    if (free_idx >= 0) {
        s_keys[free_idx].scan  = scan;
        s_keys[free_idx].key   = key;
        s_keys[free_idx].count = 1;
        rt_send_key(cpu, scan, key, 3);
        rt_send_key(cpu, scan, key, 1);
        if (s_cfg.haptics) {
            android_bridge_push_haptic(HAPTIC_UI_TAP);
        }
        g_rt.frame_dirty = true;
    }
}

static void release_vkey(Cpu *cpu, int scan, int key) {
    if (!cpu || scan == 0) return;
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].scan == scan && s_keys[i].count > 0) {
            s_keys[i].count--;
            if (s_keys[i].count <= 0) {
                s_keys[i].count = 0;
                s_keys[i].scan  = 0;
                s_keys[i].key   = 0;
                rt_send_key(cpu, scan, key, 2);
                g_rt.frame_dirty = true;
            }
            return;
        }
    }
}

static void fire_gesture_pulse(Cpu *cpu, int scan, int key) {
    if (!cpu || scan == 0) return;
    uint64_t now = (s_now_us > 0) ? s_now_us : rt_now_us();
    uint64_t rel = now + 55000ull; /* 55ms guarantees >= 1 full 46.8ms Snakes tick */

    for (int i = 0; i < MAX_PULSES; i++) {
        if (s_pulses[i].active && s_pulses[i].scan == scan) {
            s_pulses[i].release_us = rel;
            s_gesture_flash_scan = scan;
            s_gesture_flash_until_us = now + 150000ull;
            g_rt.frame_dirty = true;
            return;
        }
    }
    int slot = -1;
    for (int i = 0; i < MAX_PULSES; i++) {
        if (!s_pulses[i].active) { slot = i; break; }
    }
    if (slot < 0) slot = 0;
    if (s_pulses[slot].active) {
        release_vkey(cpu, s_pulses[slot].scan, s_pulses[slot].key);
    }
    s_pulses[slot].active     = true;
    s_pulses[slot].scan       = scan;
    s_pulses[slot].key        = key;
    s_pulses[slot].release_us = rel;
    press_vkey(cpu, scan, key);
    s_gesture_flash_scan = scan;
    s_gesture_flash_until_us = now + 150000ull;
    g_rt.frame_dirty = true;
}

void touch_controls_release_all(Cpu *cpu) {
    for (int i = 0; i < MAX_TOUCH_SLOTS; i++) {
        s_slots[i].active = false;
        s_slots[i].target = CTRL_NONE;
        s_slots[i].active_scan = 0;
        s_slots[i].active_key  = 0;
    }
    for (int i = 0; i < MAX_PULSES; i++) {
        s_pulses[i].active = false;
    }
    for (int i = 0; i < MAX_KEY_REFS; i++) {
        if (s_keys[i].count > 0) {
            int sc = s_keys[i].scan, kc = s_keys[i].key;
            s_keys[i].count = 0;
            s_keys[i].scan  = 0;
            s_keys[i].key   = 0;
            if (cpu && sc != 0) rt_send_key(cpu, sc, kc, 2);
        }
    }
    g_rt.frame_dirty = true;
}

/* ================= Dynamic Fullscreen Layout Computation ================= */
static void recompute_layout(int w, int h) {
    if (!s_inited) touch_controls_init();
    if (w <= 0 || h <= 0) return;

    s_layout_w = w;
    s_layout_h = h;
    s_is_portrait = (h > w);
    s_virt_px = gl_ui_virt_scale(w, h);
    if (s_virt_px < 1.0f) s_virt_px = 1.0f;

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
    float left_edge   = (float)s_ins_l + dp_px(s_is_portrait ? 10.0f : 12.0f);
    float right_edge  = fw - (float)s_ins_r - dp_px(s_is_portrait ? 10.0f : 12.0f);
    float top_edge    = (float)s_ins_t + dp_px(s_is_portrait ? 8.0f : 10.0f);
    float bottom_edge = fh - (float)s_ins_b - dp_px(s_is_portrait ? 18.0f : 14.0f);

    if (!s_show_gameplay_controls) {
        /* Top-right CSideTabButton Gear tab welded cleanly to the right screen edge */
        float gear_h = clamp_f(15.0f * s_virt_px, dp_px(24.0f), dp_px(32.0f));
        float gear_w = gear_h * 1.48f;
        float tab_r  = fw - max_f((float)s_ins_r + dp_px(6.0f), 4.0f * s_virt_px);
        s_btns[BTN_IDX_SETTINGS].visible = true;
        s_btns[BTN_IDX_SETTINGS].rail    = RAIL_RIGHT;
        s_btns[BTN_IDX_SETTINGS].x0      = tab_r - gear_w;
        s_btns[BTN_IDX_SETTINGS].y0      = top_edge;
        s_btns[BTN_IDX_SETTINGS].x1      = tab_r;
        s_btns[BTN_IDX_SETTINGS].y1      = top_edge + gear_h;

        /* 1:1 Snakes CMenuButton ("Continue" on Tutorial Briefing, "Back" on Credits)
         * Exact same proportions as Main Menu "Start Game" (box=120x18, bevel=6 -> total 132x18 virt px) */
        if (want_controls && (s_prompt_continue || s_prompt_back)) {
            float btn_h = 18.0f * s_virt_px;
            float btn_w = min_f(132.0f * s_virt_px, (right_edge - left_edge) - 16.0f * s_virt_px);
            if (btn_w < 84.0f * s_virt_px) btn_w = min_f(84.0f * s_virt_px, fw * 0.80f);
            float mid_x = fw * 0.5f;
            float py1   = bottom_edge - dp_px(s_is_portrait ? 18.0f : 4.0f);
            s_btns[BTN_IDX_PROMPT].visible = true;
            s_btns[BTN_IDX_PROMPT].rail    = RAIL_BOTH;
            s_btns[BTN_IDX_PROMPT].label   = s_prompt_continue ? "Continue" : "Back";
            s_btns[BTN_IDX_PROMPT].scan    = s_prompt_continue ? SCAN_SELECT : SCAN_SOFT_R;
            s_btns[BTN_IDX_PROMPT].key     = s_prompt_continue ? KEY_SELECT  : KEY_SOFT_R;
            s_btns[BTN_IDX_PROMPT].x0      = mid_x - btn_w * 0.5f;
            s_btns[BTN_IDX_PROMPT].y0      = py1 - btn_h;
            s_btns[BTN_IDX_PROMPT].x1      = mid_x + btn_w * 0.5f;
            s_btns[BTN_IDX_PROMPT].y1      = py1;
        }
        return;
    }

    bool show_extras = s_cfg.extra_buttons;
    bool show_hex    = s_cfg.extra_buttons && s_is_hex_arena;
    float pill_h     = dp_px(s_is_portrait ? 27.0f : 25.0f);

    /* ---- 1. Top Snakes Rail-Mounted Utility Strip ---- */
    s_btns[BTN_IDX_SOFT_L].visible   = true;
    s_btns[BTN_IDX_SOFT_L].rail      = RAIL_STRIP;
    s_btns[BTN_IDX_SOFT_R].visible   = true;
    s_btns[BTN_IDX_SOFT_R].rail      = RAIL_STRIP;
    s_btns[BTN_IDX_SETTINGS].visible = true;
    s_btns[BTN_IDX_SETTINGS].rail    = RAIL_STRIP;

    if (s_is_portrait) {
        float strip_w = max_f(dp_px(200.0f), right_edge - left_edge);
        if (show_extras) {
            s_btns[BTN_IDX_CAM].visible   = true;
            s_btns[BTN_IDX_CAM].rail      = RAIL_STRIP;
            s_btns[BTN_IDX_BRAKE].visible = true;
            s_btns[BTN_IDX_BRAKE].rail    = RAIL_STRIP;
            float gap     = dp_px(6.0f);
            float gear_w  = dp_px(36.0f);
            float rem     = strip_w - gear_w - gap * 4.0f;
            float menu_w  = max_f(dp_px(48.0f), rem * 0.24f);
            float pause_w = max_f(dp_px(58.0f), rem * 0.29f);
            float extra_w = max_f(dp_px(44.0f), (rem - menu_w - pause_w) * 0.5f);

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
        float soft_w  = dp_px(72.0f);
        float gear_w  = dp_px(34.0f);
        float extra_w = dp_px(50.0f);
        float gap     = dp_px(6.0f);

        s_btns[BTN_IDX_SOFT_L].x0 = left_edge; s_btns[BTN_IDX_SOFT_L].y0 = top_edge;
        s_btns[BTN_IDX_SOFT_L].x1 = left_edge + soft_w; s_btns[BTN_IDX_SOFT_L].y1 = top_edge + pill_h;

        float gx = left_edge + soft_w + gap;
        s_btns[BTN_IDX_SETTINGS].x0 = gx; s_btns[BTN_IDX_SETTINGS].y0 = top_edge;
        s_btns[BTN_IDX_SETTINGS].x1 = gx + gear_w; s_btns[BTN_IDX_SETTINGS].y1 = top_edge + pill_h;

        if (show_extras) {
            float cam_x = gx + gear_w + gap;
            s_btns[BTN_IDX_CAM].visible = true;
            s_btns[BTN_IDX_CAM].rail    = RAIL_STRIP;
            s_btns[BTN_IDX_CAM].x0 = cam_x; s_btns[BTN_IDX_CAM].y0 = top_edge;
            s_btns[BTN_IDX_CAM].x1 = cam_x + extra_w; s_btns[BTN_IDX_CAM].y1 = top_edge + pill_h;

            float brk_r = right_edge - soft_w - gap;
            s_btns[BTN_IDX_BRAKE].visible = true;
            s_btns[BTN_IDX_BRAKE].rail    = RAIL_STRIP;
            s_btns[BTN_IDX_BRAKE].x0 = brk_r - extra_w; s_btns[BTN_IDX_BRAKE].y0 = top_edge;
            s_btns[BTN_IDX_BRAKE].x1 = brk_r; s_btns[BTN_IDX_BRAKE].y1 = top_edge + pill_h;
        }

        s_btns[BTN_IDX_SOFT_R].x0 = right_edge - soft_w; s_btns[BTN_IDX_SOFT_R].y0 = top_edge;
        s_btns[BTN_IDX_SOFT_R].x1 = right_edge; s_btns[BTN_IDX_SOFT_R].y1 = top_edge + pill_h;
    }

    /* ---- 2. Bottom Snakes-Native Gameplay Controls ---- */
    float side_gap = dp_px(s_is_portrait ? 8.0f : 10.0f);
    float side_l   = (float)s_ins_l + side_gap;
    float side_r   = fw - (float)s_ins_r - side_gap;

    if (s_eff_layout == 2) {
        /* Layout 2: Swipe / Tap Fullscreen — left-edge Item + right-edge Boost CSideTabButtons */
        float bw = min_f(dp_px(84.0f) * scale, fw * (s_is_portrait ? 0.25f : 0.14f));
        float bh = min_f(dp_px(40.0f) * scale, fh * (s_is_portrait ? 0.058f : 0.115f));
        float iw = bw * 0.88f;
        float ih = bh * 0.88f;

        s_btns[BTN_IDX_ACT].visible = true;
        s_btns[BTN_IDX_ACT].rail    = RAIL_LEFT;
        s_btns[BTN_IDX_ACT].x0      = side_l;
        s_btns[BTN_IDX_ACT].y0      = bottom_edge - ih;
        s_btns[BTN_IDX_ACT].x1      = side_l + iw;
        s_btns[BTN_IDX_ACT].y1      = bottom_edge;

        s_btns[BTN_IDX_BOOST].visible = true;
        s_btns[BTN_IDX_BOOST].rail    = RAIL_RIGHT;
        s_btns[BTN_IDX_BOOST].x0      = side_r - bw;
        s_btns[BTN_IDX_BOOST].y0      = bottom_edge - bh;
        s_btns[BTN_IDX_BOOST].x1      = side_r;
        s_btns[BTN_IDX_BOOST].y1      = bottom_edge;

        float ctrl_top = s_btns[BTN_IDX_BOOST].y0;
        if (show_hex) {
            float hw = iw * 0.86f, hh = ih * 0.88f;
            s_btns[BTN_IDX_SHARP].visible = true;
            s_btns[BTN_IDX_SHARP].rail    = RAIL_LEFT;
            s_btns[BTN_IDX_SHARP].x0      = side_l;
            s_btns[BTN_IDX_SHARP].y0      = s_btns[BTN_IDX_ACT].y0 - dp_px(10.0f) - hh;
            s_btns[BTN_IDX_SHARP].x1      = side_l + hw;
            s_btns[BTN_IDX_SHARP].y1      = s_btns[BTN_IDX_ACT].y0 - dp_px(10.0f);
            ctrl_top = min_f(ctrl_top, s_btns[BTN_IDX_SHARP].y0);
        }
        s_bottom_ctrl_top_px = ctrl_top - dp_px(12.0f);
    } else if (s_eff_layout == 1) {
        /* Layout 1: Two-Thumb Left / Right CSideTabButton Steer Pads + Item / Boost side tabs */
        float safe_w = max_f(dp_px(200.0f), side_r - side_l);
        float pad_w, pad_h;
        if (s_is_portrait) {
            pad_w = min_f(dp_px(142.0f) * scale, (safe_w - dp_px(22.0f)) * 0.45f);
            pad_h = min_f(dp_px(64.0f) * scale, fh * 0.092f);
        } else {
            pad_w = min_f(dp_px(132.0f) * scale, fw * 0.21f);
            pad_h = min_f(dp_px(70.0f) * scale, fh * 0.24f);
        }
        s_pad_l[0] = side_l;
        s_pad_l[1] = bottom_edge - pad_h;
        s_pad_l[2] = side_l + pad_w;
        s_pad_l[3] = bottom_edge;

        s_pad_r[0] = side_r - pad_w;
        s_pad_r[1] = bottom_edge - pad_h;
        s_pad_r[2] = side_r;
        s_pad_r[3] = bottom_edge;
        s_split_visible = true;

        float bw = min_f(dp_px(86.0f) * scale, pad_w * 0.72f);
        float bh = min_f(dp_px(36.0f) * scale, fh * (s_is_portrait ? 0.052f : 0.106f));
        float iw = bw * 0.88f;
        float ih = bh * 0.90f;
        float gap_y = dp_px(12.0f);

        s_btns[BTN_IDX_ACT].visible = true;
        s_btns[BTN_IDX_ACT].rail    = RAIL_LEFT;
        s_btns[BTN_IDX_ACT].x0      = side_l;
        s_btns[BTN_IDX_ACT].y0      = s_pad_l[1] - gap_y - ih;
        s_btns[BTN_IDX_ACT].x1      = side_l + iw;
        s_btns[BTN_IDX_ACT].y1      = s_pad_l[1] - gap_y;

        s_btns[BTN_IDX_BOOST].visible = true;
        s_btns[BTN_IDX_BOOST].rail    = RAIL_RIGHT;
        s_btns[BTN_IDX_BOOST].x0      = side_r - bw;
        s_btns[BTN_IDX_BOOST].y0      = s_pad_r[1] - gap_y - bh;
        s_btns[BTN_IDX_BOOST].x1      = side_r;
        s_btns[BTN_IDX_BOOST].y1      = s_pad_r[1] - gap_y;

        if (show_hex) {
            float hw = dp_px(56.0f) * scale;
            s_btns[BTN_IDX_SHARP].visible = true;
            s_btns[BTN_IDX_SHARP].rail    = RAIL_NONE;
            s_btns[BTN_IDX_SHARP].x0      = s_btns[BTN_IDX_ACT].x1 + dp_px(8.0f);
            s_btns[BTN_IDX_SHARP].y0      = s_btns[BTN_IDX_ACT].y0;
            s_btns[BTN_IDX_SHARP].x1      = s_btns[BTN_IDX_SHARP].x0 + hw;
            s_btns[BTN_IDX_SHARP].y1      = s_btns[BTN_IDX_ACT].y1;
        }
        s_bottom_ctrl_top_px = min_f(s_btns[BTN_IDX_ACT].y0, s_btns[BTN_IDX_BOOST].y0) - dp_px(12.0f);
    } else {
        /* Layout 0: Classic Snakes Octagonal D-Pad + Clean Right-Edge CSideTabButton Action Stack */
        if (s_is_portrait) {
            s_dpad_r = min_f(dp_px(60.0f) * scale, min_f(fw * 0.190f, fh * 0.114f));
        } else {
            s_dpad_r = min_f(dp_px(64.0f) * scale, min_f(fh * 0.245f, fw * 0.130f));
        }
        s_dpad_cx = left_edge + s_dpad_r + dp_px(2.0f);
        s_dpad_cy = bottom_edge - s_dpad_r - dp_px(2.0f);

        float bw = min_f(dp_px(90.0f) * scale, s_dpad_r * 1.50f);
        float bh = min_f(dp_px(42.0f) * scale, s_dpad_r * 0.70f);
        float iw = min_f(dp_px(80.0f) * scale, bw * 0.90f);
        float ih = min_f(dp_px(36.0f) * scale, bh * 0.86f);
        float vgap = dp_px(12.0f) * min_f(1.1f, scale);

        /* Boost: primary Profile-B CSideTabButton aligned neatly along lower-right */
        s_btns[BTN_IDX_BOOST].visible = true;
        s_btns[BTN_IDX_BOOST].rail    = RAIL_RIGHT;
        s_btns[BTN_IDX_BOOST].x0      = side_r - bw;
        s_btns[BTN_IDX_BOOST].y0      = bottom_edge - bh - dp_px(8.0f);
        s_btns[BTN_IDX_BOOST].x1      = side_r;
        s_btns[BTN_IDX_BOOST].y1      = bottom_edge - dp_px(8.0f);

        /* Item: secondary Profile-A CSideTabButton stacked cleanly above Boost */
        s_btns[BTN_IDX_ACT].visible = true;
        s_btns[BTN_IDX_ACT].rail    = RAIL_RIGHT;
        s_btns[BTN_IDX_ACT].x0      = side_r - iw;
        s_btns[BTN_IDX_ACT].y0      = s_btns[BTN_IDX_BOOST].y0 - vgap - ih;
        s_btns[BTN_IDX_ACT].x1      = side_r;
        s_btns[BTN_IDX_ACT].y1      = s_btns[BTN_IDX_BOOST].y0 - vgap;

        float top_act = s_btns[BTN_IDX_ACT].y0;
        if (show_hex) {
            float hw = min_f(dp_px(68.0f) * scale, iw * 0.86f);
            float hh = min_f(dp_px(32.0f) * scale, ih * 0.88f);
            s_btns[BTN_IDX_SHARP].visible = true;
            s_btns[BTN_IDX_SHARP].rail    = RAIL_RIGHT;
            s_btns[BTN_IDX_SHARP].x0      = side_r - hw;
            s_btns[BTN_IDX_SHARP].y0      = s_btns[BTN_IDX_ACT].y0 - vgap - hh;
            s_btns[BTN_IDX_SHARP].x1      = side_r;
            s_btns[BTN_IDX_SHARP].y1      = s_btns[BTN_IDX_ACT].y0 - vgap;
            top_act = s_btns[BTN_IDX_SHARP].y0;
        }

        float top_dpad = s_dpad_cy - s_dpad_r;
        s_bottom_ctrl_top_px = min_f(top_dpad, top_act) - dp_px(12.0f);
    }

    /* ---- 3. Left-Handed Mirroring (swaps D-Pad, action cluster & rail edges cleanly) ---- */
    if (s_cfg.touch_mirror) {
        float mid_x = ((float)s_ins_l + (fw - (float)s_ins_r)) * 0.5f;
        if (s_dpad_r > 0.0f) {
            s_dpad_cx = 2.0f * mid_x - s_dpad_cx;
        }
        static const int kMirrorIdx[4] = { BTN_IDX_BOOST, BTN_IDX_OK, BTN_IDX_ACT, BTN_IDX_SHARP };
        for (int i = 0; i < 4; i++) {
            TouchButton *b = &s_btns[kMirrorIdx[i]];
            if (!b->visible) continue;
            float ol = b->x0, or_ = b->x1;
            b->x0 = 2.0f * mid_x - or_;
            b->x1 = 2.0f * mid_x - ol;
            if (b->rail == RAIL_RIGHT)      b->rail = RAIL_LEFT;
            else if (b->rail == RAIL_LEFT)  b->rail = RAIL_RIGHT;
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

/* ================= Per-Frame Update, Flash Decay & Pulse Release ================= */
void touch_controls_update(Cpu *cpu, int win_w, int win_h, uint64_t now_us) {
    float dt_s = 0.016f;
    if (s_prev_update_us > 0 && now_us > s_prev_update_us) {
        dt_s = (float)(now_us - s_prev_update_us) / 1000000.0f;
        if (dt_s > 0.10f) dt_s = 0.10f;
    }
    s_prev_update_us = now_us;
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

    /* Smooth CMenuItem click-flash decay (~135ms) */
    float decay = dt_s / 0.135f;
    for (int i = 0; i < BTN_COUNT; i++) {
        bool held = is_ctrl_pressed(s_btns[i].id) ||
                    (s_btns[i].scan != 0 && s_btns[i].id != CTRL_BTN_PROMPT && is_key_held(s_btns[i].scan));
        if (held) {
            s_btn_flash[i] = 1.0f;
        } else if (s_btn_flash[i] > 0.0f) {
            s_btn_flash[i] -= decay;
            if (s_btn_flash[i] < 0.0f) s_btn_flash[i] = 0.0f;
            g_rt.frame_dirty = true;
        }
    }
    for (int p = 0; p < 2; p++) {
        bool held = (p == 0)
            ? (is_ctrl_pressed(CTRL_PAD_LEFT)  || is_key_held(SCAN_LEFT))
            : (is_ctrl_pressed(CTRL_PAD_RIGHT) || is_key_held(SCAN_RIGHT));
        if (held) {
            s_pad_flash[p] = 1.0f;
        } else if (s_pad_flash[p] > 0.0f) {
            s_pad_flash[p] -= decay;
            if (s_pad_flash[p] < 0.0f) s_pad_flash[p] = 0.0f;
            g_rt.frame_dirty = true;
        }
    }

    /* Keep Continue / Back focus hairline breathing smoothly */
    if (!s_show_gameplay_controls && s_btns[BTN_IDX_PROMPT].visible) {
        g_rt.frame_dirty = true;
    }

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
    if (!b->visible || b->x1 <= b->x0 || b->y1 <= b->y0) return false;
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
        /* 0. Corner Settings Gear tab works in BOTH gameplay and menus */
        if (hit_button(&s_btns[BTN_IDX_SETTINGS], px, py, dp_px(8.0f))) {
            TouchSlot *sl = alloc_slot(fid);
            if (sl) {
                sl->target = CTRL_BTN_SETTINGS;
                s_btn_flash[BTN_IDX_SETTINGS] = 1.0f;
                g_rt.frame_dirty = true;
            }
            return true;
        }

        /* 0b. Interstitial Continue / Back CMenuButton (Tutorial Briefing / Credits) */
        if (hit_button(&s_btns[BTN_IDX_PROMPT], px, py, dp_px(10.0f))) {
            TouchSlot *sl = alloc_slot(fid);
            if (sl) {
                sl->target      = CTRL_BTN_PROMPT;
                sl->active_scan = s_btns[BTN_IDX_PROMPT].scan;
                sl->active_key  = s_btns[BTN_IDX_PROMPT].key;
                s_btn_flash[BTN_IDX_PROMPT] = 1.0f;
                g_rt.frame_dirty = true;
            }
            return true;
        }

        /* Outside active gameplay, let finger pass cleanly to menu direct touch! */
        if (!s_show_gameplay_controls) {
            return false;
        }

        /* 1. Action & utility buttons first */
        float slop = dp_px(8.0f);
        for (int i = 0; i < BTN_COUNT; i++) {
            if (i == BTN_IDX_SETTINGS || i == BTN_IDX_PROMPT) continue;
            if (hit_button(&s_btns[i], px, py, slop)) {
                TouchSlot *sl = alloc_slot(fid);
                if (sl) {
                    sl->target      = s_btns[i].id;
                    sl->active_scan = s_btns[i].scan;
                    sl->active_key  = s_btns[i].key;
                    s_btn_flash[i]  = 1.0f;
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
                    s_pad_flash[0]  = 1.0f;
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
                    s_pad_flash[1]  = 1.0f;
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
            }
            return true;
        }

        /* 4. Swipe / Tap Fullscreen steering gesture */
        if (s_eff_layout == 2) {
            TouchSlot *sl = alloc_slot(fid);
            if (sl) {
                sl->target           = CTRL_VIEWPORT_GESTURE;
                sl->anchor_x         = px;
                sl->anchor_y         = py;
                sl->last_gesture_dir = 0;
                if (g_cfg.ctrl_steer_mode == 0) {
                    float mid_x = (float)win_w * 0.5f;
                    int sc = (px < mid_x) ? SCAN_LEFT : SCAN_RIGHT;
                    int kc = (px < mid_x) ? KEY_LEFT  : KEY_RIGHT;
                    sl->last_gesture_dir = sc;
                    fire_gesture_pulse(cpu, sc, kc);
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
            int k = 0;
            int sc = compute_dpad_dir(px, py, &k);
            if (sc != sl->active_scan) {
                int old_sc = sl->active_scan, old_kc = sl->active_key;
                if (sc != 0) press_vkey(cpu, sc, k);
                if (old_sc != 0) release_vkey(cpu, old_sc, old_kc);
                sl->active_scan = sc;
                sl->active_key  = k;
            }
        } else if (sl->target == CTRL_VIEWPORT_GESTURE) {
            float dx = px - sl->anchor_x;
            float dy = py - sl->anchor_y;
            float thresh = dp_px(22.0f);
            if (g_cfg.ctrl_steer_mode == 0) {
                if (fabsf(dx) >= thresh) {
                    int sc = (dx < 0.0f) ? SCAN_LEFT : SCAN_RIGHT;
                    int kc = (dx < 0.0f) ? KEY_LEFT  : KEY_RIGHT;
                    sl->anchor_x = px;
                    sl->anchor_y = py;
                    if (sc != sl->last_gesture_dir) {
                        sl->last_gesture_dir = sc;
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

/* ================= 1:1 Snakes Native UI Geometry & Renderers ================= */

/* Exact 12-vertex CMenuItem / CSideTabButton / CMenuHighlightButton beveled-octagon bar:
 *   Box [bx0..bx1] x [y0..y1], angled 45-deg bevels of width bevel_x = h/3,
 *   flat vertical noses of height 2*rh = 2*h/9, optional welded horizontal rails
 *   extending to rail_l / rail_r, and exact WING1/WING2 hairlines that cleanly close
 *   any free/inboard nose (close_l / close_r) with zero outline gaps! */
static void draw_snakes_cmenu_bar(float x0, float y0, float x1, float y1,
                                  float rail_l, float rail_r,
                                  bool close_l, bool close_r,
                                  float max_bevel, float max_rh,
                                  float fr, float fg, float fb, float fill_a,
                                  bool draw_wings, float wing_t,
                                  float wr, float wg, float wb, float wing_a) {
    float w  = x1 - x0;
    float h  = y1 - y0;
    if (w < 4.0f || h < 4.0f) return;

    float cy      = (y0 + y1) * 0.5f;
    float bevel_x = min_f(h / 3.0f, w * 0.26f);
    if (max_bevel > 0.0f && bevel_x > max_bevel) bevel_x = max_bevel;
    float rh      = max_f(1.5f, h / 9.0f); /* flat nose half-height = 2/18 of button height */
    if (max_rh > 0.0f && rh > max_rh) rh = max_rh;
    float bx0     = x0 + bevel_x;
    float bx1     = x1 - bevel_x;

    bool has_rl = (rail_l >= 0.0f && rail_l < x0);
    bool has_rr = (rail_r >= 0.0f && rail_r > x1);

    /* 1. Welded left/right horizontal rails (same exact flat fill, edge-to-edge flush with flat noses!) */
    if (has_rl) {
        gl_ui_fill_rect(rail_l, cy - rh, x0, cy + rh, fr, fg, fb, fill_a);
    }
    if (has_rr) {
        gl_ui_fill_rect(x1, cy - rh, rail_r, cy + rh, fr, fg, fb, fill_a);
    }

    /* 2. Flat 8-vertex Snakes beveled-octagon body (100% flat mat=0, zero fake gloss!) */
    float oct[16] = {
        x0,  cy - rh,
        bx0, y0,
        bx1, y0,
        x1,  cy - rh,
        x1,  cy + rh,
        bx1, y1,
        bx0, y1,
        x0,  cy + rh
    };
    gl_ui_fill_poly(oct, 8, fr, fg, fb, fill_a, false);

    /* 3. Exact Snakes WING1/WING2 hairlines or closed-nose CSideTabButton / CMenuHighlightButton frame */
    if (!draw_wings || wing_a <= 0.002f || wing_t <= 0.05f) return;

    if (close_l && close_r && !has_rl && !has_rr) {
        /* Standalone CMenuHighlightButton: closed 8-vertex beveled-octagon frame */
        gl_ui_stroke_poly(oct, 8, wing_t, wr, wg, wb, wing_a);
        return;
    }

    if (close_l && !close_r && !has_rl) {
        /* Right-attached CSideTabButton or right-cluster strip start:
         * Single unbroken mitered contour wrapping cleanly around the free left nose! */
        float pts[20];
        int n = 0;
        if (has_rr) { pts[n*2+0] = rail_r; pts[n*2+1] = cy - rh; n++; }
        pts[n*2+0] = x1;  pts[n*2+1] = cy - rh; n++;
        pts[n*2+0] = bx1; pts[n*2+1] = y0;      n++;
        pts[n*2+0] = bx0; pts[n*2+1] = y0;      n++;
        pts[n*2+0] = x0;  pts[n*2+1] = cy - rh; n++;
        pts[n*2+0] = x0;  pts[n*2+1] = cy + rh; n++;
        pts[n*2+0] = bx0; pts[n*2+1] = y1;      n++;
        pts[n*2+0] = bx1; pts[n*2+1] = y1;      n++;
        pts[n*2+0] = x1;  pts[n*2+1] = cy + rh; n++;
        if (has_rr) { pts[n*2+0] = rail_r; pts[n*2+1] = cy + rh; n++; }
        gl_ui_stroke_polyline(pts, n, wing_t, wr, wg, wb, wing_a);
        return;
    }

    if (close_r && !close_l && !has_rr) {
        /* Left-attached CSideTabButton or left-cluster strip end:
         * Single unbroken mitered contour wrapping cleanly around the free right nose! */
        float pts[20];
        int n = 0;
        if (has_rl) { pts[n*2+0] = rail_l; pts[n*2+1] = cy - rh; n++; }
        pts[n*2+0] = x0;  pts[n*2+1] = cy - rh; n++;
        pts[n*2+0] = bx0; pts[n*2+1] = y0;      n++;
        pts[n*2+0] = bx1; pts[n*2+1] = y0;      n++;
        pts[n*2+0] = x1;  pts[n*2+1] = cy - rh; n++;
        pts[n*2+0] = x1;  pts[n*2+1] = cy + rh; n++;
        pts[n*2+0] = bx1; pts[n*2+1] = y1;      n++;
        pts[n*2+0] = bx0; pts[n*2+1] = y1;      n++;
        pts[n*2+0] = x0;  pts[n*2+1] = cy + rh; n++;
        if (has_rl) { pts[n*2+0] = rail_l; pts[n*2+1] = cy + rh; n++; }
        gl_ui_stroke_polyline(pts, n, wing_t, wr, wg, wb, wing_a);
        return;
    }

    /* Full CMenuButton or interior strip node: exact WING1 (top) & WING2 (bottom) open polylines */
    float top_pts[12], bot_pts[12];
    int tn = 0, bn = 0;

    if (has_rl) {
        top_pts[tn * 2 + 0] = rail_l; top_pts[tn * 2 + 1] = cy - rh; tn++;
        bot_pts[bn * 2 + 0] = rail_l; bot_pts[bn * 2 + 1] = cy + rh; bn++;
    }
    top_pts[tn * 2 + 0] = x0;  top_pts[tn * 2 + 1] = cy - rh; tn++;
    top_pts[tn * 2 + 0] = bx0; top_pts[tn * 2 + 1] = y0;      tn++;
    top_pts[tn * 2 + 0] = bx1; top_pts[tn * 2 + 1] = y0;      tn++;
    top_pts[tn * 2 + 0] = x1;  top_pts[tn * 2 + 1] = cy - rh; tn++;

    bot_pts[bn * 2 + 0] = x0;  bot_pts[bn * 2 + 1] = cy + rh; bn++;
    bot_pts[bn * 2 + 0] = bx0; bot_pts[bn * 2 + 1] = y1;      bn++;
    bot_pts[bn * 2 + 0] = bx1; bot_pts[bn * 2 + 1] = y1;      bn++;
    bot_pts[bn * 2 + 0] = x1;  bot_pts[bn * 2 + 1] = cy + rh; bn++;

    if (has_rr) {
        top_pts[tn * 2 + 0] = rail_r; top_pts[tn * 2 + 1] = cy - rh; tn++;
        bot_pts[bn * 2 + 0] = rail_r; bot_pts[bn * 2 + 1] = cy + rh; bn++;
    }

    gl_ui_stroke_polyline(top_pts, tn, wing_t, wr, wg, wb, wing_a);
    gl_ui_stroke_polyline(bot_pts, bn, wing_t, wr, wg, wb, wing_a);
}

static void build_reg_poly(float *out_xy, float cx, float cy, float r, int sides, float start_deg) {
    for (int i = 0; i < sides; i++) {
        float rad = (start_deg + (360.0f / (float)sides) * (float)i) * (float)(M_PI / 180.0);
        out_xy[i * 2 + 0] = cx + cosf(rad) * r;
        out_xy[i * 2 + 1] = cy + sinf(rad) * r;
    }
}

/* Crisp CMenuSelector-style solid geometric directional triangle (ui_widgets.c:872) */
static void draw_selector_tri(float cx, float cy, float half_w, float half_h, float deg,
                              float r, float g, float b, float a) {
    float rad = deg * (float)(M_PI / 180.0);
    float cs = cosf(rad), sn = sinf(rad);
    float lx[3] = {  0.0f,  half_w, -half_w };
    float ly[3] = { -half_h, half_h,  half_h };
    float pts[6];
    for (int i = 0; i < 3; i++) {
        pts[i * 2 + 0] = cx + lx[i] * cs - ly[i] * sn;
        pts[i * 2 + 1] = cy + lx[i] * sn + ly[i] * cs;
    }
    gl_ui_fill_poly(pts, 3, r, g, b, a, false);
}

static void draw_gear_icon(float cx, float cy, float r, float cr, float cg, float cb, float ca) {
    float oct[16];
    float ring_r  = r * 0.68f;
    float ring_w  = max_f(1.2f, r * 0.24f);
    float tooth_w = max_f(1.3f, r * 0.26f);
    float in_r    = r * 0.72f;
    float out_r   = r * 1.06f;

    build_reg_poly(oct, cx, cy, ring_r, 8, 22.5f);
    gl_ui_stroke_poly(oct, 8, ring_w, cr, cg, cb, ca);

    for (int i = 0; i < 8; i++) {
        float ang = (float)i * (float)(M_PI * 0.25);
        float cs = cosf(ang), sn = sinf(ang);
        gl_ui_line(cx + cs * in_r, cy + sn * in_r,
                   cx + cs * out_r, cy + sn * out_r,
                   tooth_w, cr, cg, cb, ca);
    }
}

/* Smooth 0.55 .. 1.00 breathing pulse matching CMenuItem::Update (ui_menu_mgr.c:998) */
static float focus_pulse_factor(void) {
    uint64_t t_ms = (s_now_us / 1000ull) % 900ull;
    float phase = (float)t_ms / 450.0f;
    float tri = (phase <= 1.0f) ? phase : (2.0f - phase);
    return 0.55f + 0.45f * tri;
}

static float top_strip_hairline_t(float bar_h) {
    float t = max_f(1.25f, 0.90f * s_virt_px);
    if (bar_h < 16.0f * s_virt_px) t = max_f(1.10f, t * 0.78f);
    return t;
}

static void draw_rail_gap_segment(float x0, float x1, float cy, float rh,
                                  float fill_a, float hairline_t, float wing_a) {
    if (x1 <= x0 + 0.5f) return;
    gl_ui_fill_rect(x0, cy - rh, x1, cy + rh, PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B, fill_a);
    gl_ui_line(x0, cy - rh, x1, cy - rh, hairline_t, PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B, wing_a);
    gl_ui_line(x0, cy + rh, x1, cy + rh, hairline_t, PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B, wing_a);
}

static void draw_button_native(int idx, int win_w, float opacity_mul) {
    const TouchButton *b = &s_btns[idx];
    if (!b->visible) return;

    float flash = s_btn_flash[idx];
    bool pressed = (flash > 0.02f);

    float h  = b->y1 - b->y0;
    float cx = (b->x0 + b->x1) * 0.5f;
    float cy = (b->y0 + b->y1) * 0.5f;

    /* Exact Snakes 0.90 virt-px hairline thickness (matches gl_renderer.c op == 16!) */
    float hairline_t = top_strip_hairline_t(h);

    float rail_l = -1.0f, rail_r = -1.0f;
    bool close_l = false, close_r = false;
    if (b->rail == RAIL_LEFT) {
        rail_l = 0.0f;
        close_r = true;
    } else if (b->rail == RAIL_RIGHT) {
        rail_r = (float)win_w;
        close_l = true;
    } else if (b->rail == RAIL_BOTH) {
        rail_l = 0.0f;
        rail_r = (float)win_w;
    } else if (b->rail == RAIL_NONE) {
        close_l = true;
        close_r = true;
    } else if (b->rail == RAIL_STRIP && !s_is_portrait) {
        /* Landscape top bar has two clusters flanking the score: close the two inner ends cleanly */
        bool is_left_end = (s_btns[BTN_IDX_CAM].visible && idx == BTN_IDX_CAM) ||
                           (!s_btns[BTN_IDX_CAM].visible && idx == BTN_IDX_SETTINGS);
        bool is_right_start = (s_btns[BTN_IDX_BRAKE].visible && idx == BTN_IDX_BRAKE) ||
                              (!s_btns[BTN_IDX_BRAKE].visible && idx == BTN_IDX_SOFT_R);
        if (is_left_end)    close_r = true;
        if (is_right_start) close_l = true;
    }

    /* Flat RGB444 fill with exact lerp_rgb444_white click flash */
    float fr, fg, fb;
    lerp_to_white(b->fill_r, b->fill_g, b->fill_b, flash * 0.48f, &fr, &fg, &fb);

    float a_scale = 0.56f + 0.44f * opacity_mul;
    float fill_a;
    if (b->id == CTRL_BTN_PROMPT) {
        /* Full-screen tutorial/credits prompt is 100% opaque just like real CMenuButton */
        fill_a = 1.0f;
    } else if (b->id == CTRL_BTN_SETTINGS && !s_show_gameplay_controls) {
        fill_a = 0.96f;
    } else {
        /* Rich flat Snakes fill stays unmistakably #110066 / #771111 even over bright yellow tiles */
        float base_a = 0.91f + 0.07f * flash;
        fill_a = clamp_f(base_a * a_scale, 0.36f, 0.98f);
    }

    /* Wing hairline color & alpha */
    float wr, wg, wb, wing_a;
    if (b->id == CTRL_BTN_PROMPT) {
        float pf = focus_pulse_factor();
        lerp_to_white(b->hi_r * pf, b->hi_g * pf, b->hi_b * pf, flash * 0.85f, &wr, &wg, &wb);
        wing_a = 1.0f;
    } else if (pressed) {
        lerp_to_white(b->rim_r, b->rim_g, b->rim_b, flash * 0.85f, &wr, &wg, &wb);
        wing_a = min_f(1.0f, 0.98f * a_scale);
    } else {
        wr = b->rim_r; wg = b->rim_g; wb = b->rim_b;
        float idle_wa = (b->rail == RAIL_STRIP) ? 0.80f : 0.90f;
        wing_a = clamp_f(idle_wa * a_scale, 0.34f, 0.96f);
    }

    draw_snakes_cmenu_bar(b->x0, b->y0, b->x1, b->y1, rail_l, rail_r, close_l, close_r,
                          0.0f, 0.0f, fr, fg, fb, fill_a, true, hairline_t, wr, wg, wb, wing_a);

    /* Text / Icon — exact Snakes CMenuButton typography (NO drop shadow in Vanilla, subtle navy in HD) */
    float tr, tg, tb;
    if (b->id == CTRL_BTN_PROMPT) {
        lerp_to_white(b->hi_r, b->hi_g, b->hi_b, flash, &tr, &tg, &tb);
    } else {
        lerp_to_white(b->hi_r, b->hi_g, b->hi_b, flash * 0.90f, &tr, &tg, &tb);
    }
    float ta = (b->id == CTRL_BTN_PROMPT) ? 1.0f : clamp_f(0.96f * (0.60f + 0.40f * opacity_mul), 0.44f, 1.0f);

    if (b->id == CTRL_BTN_SETTINGS) {
        draw_gear_icon(cx, cy, min_f(h * 0.28f, dp_px(6.4f)), tr, tg, tb, ta);
    } else if (b->id == CTRL_BTN_SOFT_R) {
        float text_h = clamp_f(h * 0.35f, dp_px(7.8f), dp_px(9.6f));
        float bar_h  = text_h * 0.78f;
        float bar_w  = max_f(1.4f, text_h * 0.16f);
        float icon_x = cx - text_h * 2.38f;
        gl_ui_fill_rect(icon_x - bar_w * 1.45f, cy - bar_h * 0.5f,
                        icon_x - bar_w * 0.45f, cy + bar_h * 0.5f, tr, tg, tb, ta);
        gl_ui_fill_rect(icon_x + bar_w * 0.45f, cy - bar_h * 0.5f,
                        icon_x + bar_w * 1.45f, cy + bar_h * 0.5f, tr, tg, tb, ta);
        gl_ui_text_centered(b->label, cx + text_h * 0.62f, cy, text_h, tr, tg, tb, ta);
    } else if (b->id == CTRL_BTN_PROMPT) {
        /* Exact CMenuButton cap_h = 7.8 virt px inside an 18 virt px button! */
        float text_h = 7.8f * s_virt_px;
        gl_ui_text_centered(b->label, cx, cy, text_h, tr, tg, tb, ta);
    } else {
        float text_h = clamp_f(h * 0.38f, dp_px(8.2f), dp_px(13.2f));
        gl_ui_text_centered(b->label, cx, cy, text_h, tr, tg, tb, ta);
    }
}

/* Snakes-Native Octagonal Vector D-Pad (matches Snakes' Countdown Clock octagon + CMenuSelector arrows) */
static void draw_dpad_native(float opacity_mul) {
    if (s_dpad_r <= 0.0f) return;

    float a_scale  = 0.56f + 0.44f * opacity_mul;
    float fill_a   = clamp_f(0.88f * a_scale, 0.34f, 0.96f);
    float rim_t    = max_f(1.25f, 0.90f * s_virt_px);
    float thin_t   = max_f(1.00f, 0.55f * s_virt_px);

    bool hold_u = is_key_held(SCAN_UP);
    bool hold_d = is_key_held(SCAN_DOWN);
    bool hold_l = is_key_held(SCAN_LEFT);
    bool hold_r = is_key_held(SCAN_RIGHT);
    bool any_hold = hold_u || hold_d || hold_l || hold_r;

    /* 1. Flat Snakes Profile-A (#110066) regular octagon housing (100% flat mat=0!) */
    float oct[16];
    build_reg_poly(oct, s_dpad_cx, s_dpad_cy, s_dpad_r, 8, 22.5f);
    gl_ui_fill_poly(oct, 8, PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B, fill_a, false);

    /* 2. Active direction crisp geometric wedge highlight (exact lerp_rgb444_white — NO blurry blob!) */
    float in_r = s_dpad_r * 0.24f;
    float out_r = s_dpad_r * 0.985f;
    /* Sector half-angles match actual hit-testing (wide +/-67.5 deg for L/R in smart mode, +/-45 deg otherwise) */
    float lr_half = s_smart_wide_dpad ? 67.5f : 45.0f;
    float ud_half = 90.0f - lr_half;

    const struct { bool active; float a0; float a1; } wedges[4] = {
        { hold_r, -lr_half,        lr_half        },
        { hold_d,  90.0f - ud_half, 90.0f + ud_half },
        { hold_l, 180.0f - lr_half, 180.0f + lr_half },
        { hold_u, 270.0f - ud_half, 270.0f + ud_half }
    };
    for (int i = 0; i < 4; i++) {
        if (!wedges[i].active) continue;
        float r0 = wedges[i].a0 * (float)(M_PI / 180.0);
        float r1 = wedges[i].a1 * (float)(M_PI / 180.0);
        float rm = 0.5f * (r0 + r1);
        float hr, hg, hb;
        lerp_to_white(PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B, 0.44f, &hr, &hg, &hb);
        /* 5-point fan slice from inner ring to outer octagon edge */
        float slice[10] = {
            s_dpad_cx + cosf(r0) * in_r,  s_dpad_cy + sinf(r0) * in_r,
            s_dpad_cx + cosf(r0) * out_r, s_dpad_cy + sinf(r0) * out_r,
            s_dpad_cx + cosf(rm) * out_r, s_dpad_cy + sinf(rm) * out_r,
            s_dpad_cx + cosf(r1) * out_r, s_dpad_cy + sinf(r1) * out_r,
            s_dpad_cx + cosf(r1) * in_r,  s_dpad_cy + sinf(r1) * in_r
        };
        gl_ui_fill_poly(slice, 5, hr, hg, hb, min_f(0.98f, fill_a + 0.14f), false);
    }

    /* 3. Crisp diagonal sector divider lines (match actual hit zones!) */
    float div_angles[4] = { lr_half, 180.0f - lr_half, 180.0f + lr_half, 360.0f - lr_half };
    for (int i = 0; i < 4; i++) {
        float rad = div_angles[i] * (float)(M_PI / 180.0);
        float cs = cosf(rad), sn = sinf(rad);
        gl_ui_line(s_dpad_cx + cs * in_r,  s_dpad_cy + sn * in_r,
                   s_dpad_cx + cs * out_r, s_dpad_cy + sn * out_r,
                   thin_t, PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B, 0.68f * a_scale);
    }

    /* 4. Concentric inner octagon ring (echoes Snakes' Countdown Clock) */
    float inner_oct[16];
    build_reg_poly(inner_oct, s_dpad_cx, s_dpad_cy, in_r, 8, 22.5f);
    gl_ui_fill_poly(inner_oct, 8, PAL_A_BG_R * 0.65f, PAL_A_BG_G, PAL_A_BG_B * 0.65f, fill_a, false);
    gl_ui_stroke_poly(inner_oct, 8, thin_t, PAL_A_MID_R, PAL_A_MID_G, PAL_A_MID_B, 0.78f * a_scale);

    /* 5. Outer 0.90-virt-px wireframe octagon rim (matches Snakes #AAAAFF active buttons) */
    gl_ui_stroke_poly(oct, 8, rim_t,
                      any_hold ? 1.0f : PAL_A_HI_R,
                      any_hold ? 1.0f : PAL_A_HI_G,
                      any_hold ? 1.0f : PAL_A_HI_B,
                      clamp_f((any_hold ? 0.98f : 0.88f) * a_scale, 0.36f, 0.98f));

    /* 6. Four crisp CMenuSelector-style geometric directional triangles */
    float tri_off = s_dpad_r * 0.60f;
    float tri_w   = s_dpad_r * 0.145f;
    float tri_h   = s_dpad_r * 0.135f;

    const struct { bool active; bool dim; float dx; float dy; float deg; } dirs[4] = {
        { hold_u, s_smart_wide_dpad,  0.0f,    -tri_off,   0.0f },
        { hold_d, s_smart_wide_dpad,  0.0f,     tri_off, 180.0f },
        { hold_l, false,             -tri_off,  0.0f,    -90.0f },
        { hold_r, false,              tri_off,  0.0f,     90.0f }
    };
    for (int i = 0; i < 4; i++) {
        float cr, cg, cb, ca;
        if (dirs[i].active) {
            cr = 1.0f; cg = 1.0f; cb = 1.0f; ca = min_f(1.0f, 1.0f * a_scale);
        } else if (dirs[i].dim) {
            /* Official Snakes unfocused #666699 so Up/Down stay cleanly visible yet secondary to L/R */
            cr = PAL_A_MID_R; cg = PAL_A_MID_G; cb = PAL_A_MID_B; ca = 0.82f * a_scale;
        } else {
            cr = PAL_A_HI_R; cg = PAL_A_HI_G; cb = PAL_A_HI_B; ca = 0.96f * a_scale;
        }
        draw_selector_tri(s_dpad_cx + dirs[i].dx, s_dpad_cy + dirs[i].dy,
                          tri_w, tri_h, dirs[i].deg, cr, cg, cb, ca);
    }
}

/* Snakes CSideTabButton Left / Right Steer Pads (Layout 1) */
static void draw_steer_pad_native(const float r[4], bool is_left, int win_w,
                                  float flash, float opacity_mul) {
    float a_scale  = 0.56f + 0.44f * opacity_mul;
    float fill_a   = clamp_f((0.91f + 0.07f * flash) * a_scale, 0.36f, 0.98f);
    float wing_t   = max_f(1.25f, 0.90f * s_virt_px);

    float fr, fg, fb;
    lerp_to_white(PAL_A_BG_R, PAL_A_BG_G, PAL_A_BG_B, flash * 0.48f, &fr, &fg, &fb);

    float wr, wg, wb;
    lerp_to_white(PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B, flash * 0.85f, &wr, &wg, &wb);

    float pw = r[2] - r[0], ph = r[3] - r[1];
    float max_bevel = min_f(ph * 0.25f, 9.5f * s_virt_px);
    float max_rh    = min_f(ph * 0.13f, 3.8f * s_virt_px);

    float rail_l = is_left ? 0.0f : -1.0f;
    float rail_r = is_left ? -1.0f : (float)win_w;
    bool close_l = !is_left;
    bool close_r = is_left;
    draw_snakes_cmenu_bar(r[0], r[1], r[2], r[3], rail_l, rail_r, close_l, close_r,
                          max_bevel, max_rh, fr, fg, fb, fill_a, true, wing_t,
                          wr, wg, wb, clamp_f((0.90f + 0.10f * flash) * a_scale, 0.36f, 1.0f));

    float cx = (r[0] + r[2]) * 0.5f;
    float cy = (r[1] + r[3]) * 0.5f;
    float tr, tg, tb;
    lerp_to_white(PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B, flash * 0.90f, &tr, &tg, &tb);
    float ta = clamp_f(0.96f * (0.60f + 0.40f * opacity_mul), 0.44f, 1.0f);

    float tri_sz = min_f(dp_px(10.5f), min_f(pw, ph) * 0.16f);
    draw_selector_tri(cx, cy - dp_px(8.5f), tri_sz, tri_sz * 0.90f,
                      is_left ? -90.0f : 90.0f, tr, tg, tb, ta);
    gl_ui_text_centered(is_left ? "Left" : "Right", cx, cy + dp_px(12.5f),
                        clamp_f(ph * 0.18f, dp_px(9.8f), dp_px(12.5f)),
                        tr, tg, tb, ta);
}

static void draw_swipe_hints(int win_w, int win_h, float opacity_mul) {
    float fw = (float)win_w, fh = (float)win_h;
    bool flash_active = (s_gesture_flash_scan != 0 && s_now_us < s_gesture_flash_until_us);
    float edge_y = fh * 0.5f;
    float margin = max_f(dp_px(14.0f), max_f((float)s_ins_l, (float)s_ins_r) + dp_px(10.0f));
    float tri_sz = dp_px(8.0f);

    if (g_cfg.ctrl_steer_mode == 0) {
        bool flash_l = flash_active && (s_gesture_flash_scan == SCAN_LEFT);
        bool flash_r = flash_active && (s_gesture_flash_scan == SCAN_RIGHT);
        if (flash_l) {
            gl_ui_gradient_rect_h(0.0f, 0.0f, fw * 0.14f, fh, PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
                                  0.22f * opacity_mul, 0.0f);
        }
        if (flash_r) {
            gl_ui_gradient_rect_h(fw * 0.86f, 0.0f, fw, fh, PAL_A_HI_R, PAL_A_HI_G, PAL_A_HI_B,
                                  0.0f, 0.22f * opacity_mul);
        }
        draw_selector_tri(margin + dp_px(6.0f), edge_y, tri_sz, tri_sz * 0.85f, -90.0f,
                          flash_l ? PAL_GRN_HI_R : PAL_A_HI_R,
                          flash_l ? PAL_GRN_HI_G : PAL_A_HI_G,
                          flash_l ? PAL_GRN_HI_B : PAL_A_HI_B,
                          flash_l ? 0.96f : (0.34f * opacity_mul));
        draw_selector_tri(fw - margin - dp_px(6.0f), edge_y, tri_sz, tri_sz * 0.85f, 90.0f,
                          flash_r ? PAL_GRN_HI_R : PAL_A_HI_R,
                          flash_r ? PAL_GRN_HI_G : PAL_A_HI_G,
                          flash_r ? PAL_GRN_HI_B : PAL_A_HI_B,
                          flash_r ? 0.96f : (0.34f * opacity_mul));
    } else if (flash_active) {
        float cx = fw * 0.5f, cy = edge_y, deg = 0.0f;
        if      (s_gesture_flash_scan == SCAN_LEFT)  { cx = margin + dp_px(18.0f); deg = -90.0f; }
        else if (s_gesture_flash_scan == SCAN_RIGHT) { cx = fw - margin - dp_px(18.0f); deg = 90.0f; }
        else if (s_gesture_flash_scan == SCAN_UP)    { cy = (float)s_ins_t + dp_px(44.0f); deg = 0.0f; }
        else if (s_gesture_flash_scan == SCAN_DOWN)  { cy = fh - (float)s_ins_b - dp_px(30.0f); deg = 180.0f; }
        draw_selector_tri(cx, cy, dp_px(10.0f), dp_px(9.0f), deg,
                          PAL_GRN_HI_R, PAL_GRN_HI_G, PAL_GRN_HI_B, 0.92f);
    }
}

void touch_controls_render(int win_w, int win_h) {
    if (!touch_controls_is_enabled() || win_w <= 0 || win_h <= 0) return;
    recompute_layout(win_w, win_h);

    gl_ui_begin(win_w, win_h);

    float opacity_mul = clamp_f((float)s_cfg.touch_opacity / 100.0f, 0.30f, 1.00f);

    if (!s_show_gameplay_controls) {
        /* 1. Top-right CSideTabButton Gear tab */
        draw_button_native(BTN_IDX_SETTINGS, win_w, min_f(opacity_mul, 0.85f));
        /* 2. Exact 1:1 Snakes CMenuButton ("Continue" on Tutorial / "Back" on Credits) */
        if (s_btns[BTN_IDX_PROMPT].visible) {
            draw_button_native(BTN_IDX_PROMPT, win_w, 1.0f);
        }
        gl_ui_end();
        return;
    }

    /* 1. Gap-only Snakes #110066 horizontal rails + matching top/bottom hairlines linking top utility strip
     *    (zero double-blended overlap inside translucent buttons!) */
    if (s_btns[BTN_IDX_SETTINGS].visible) {
        float rail_cy = (s_btns[BTN_IDX_SETTINGS].y0 + s_btns[BTN_IDX_SETTINGS].y1) * 0.5f;
        float bar_h   = s_btns[BTN_IDX_SETTINGS].y1 - s_btns[BTN_IDX_SETTINGS].y0;
        float rh      = max_f(1.5f, bar_h / 9.0f);
        float a_scale = 0.56f + 0.44f * opacity_mul;
        float rail_a  = clamp_f(0.91f * a_scale, 0.36f, 0.98f);
        float wing_a  = clamp_f(0.80f * a_scale, 0.34f, 0.96f);
        float ht      = top_strip_hairline_t(bar_h);

        if (s_is_portrait) {
            int order[5];
            int count = 0;
            order[count++] = BTN_IDX_SOFT_L;
            if (s_btns[BTN_IDX_CAM].visible) order[count++] = BTN_IDX_CAM;
            order[count++] = BTN_IDX_SETTINGS;
            if (s_btns[BTN_IDX_BRAKE].visible) order[count++] = BTN_IDX_BRAKE;
            order[count++] = BTN_IDX_SOFT_R;

            float cur_x = 0.0f;
            for (int i = 0; i < count; i++) {
                draw_rail_gap_segment(cur_x, s_btns[order[i]].x0, rail_cy, rh, rail_a, ht, wing_a);
                cur_x = s_btns[order[i]].x1;
            }
            draw_rail_gap_segment(cur_x, (float)win_w, rail_cy, rh, rail_a, ht, wing_a);
        } else {
            /* Left cluster: 0 -> Menu -> Gear [-> Cam] */
            int l_ord[3] = { BTN_IDX_SOFT_L, BTN_IDX_SETTINGS, BTN_IDX_CAM };
            int l_cnt = s_btns[BTN_IDX_CAM].visible ? 3 : 2;
            float cur_x = 0.0f;
            for (int i = 0; i < l_cnt; i++) {
                draw_rail_gap_segment(cur_x, s_btns[l_ord[i]].x0, rail_cy, rh, rail_a, ht, wing_a);
                cur_x = s_btns[l_ord[i]].x1;
            }

            /* Right cluster: [Brake ->] Pause -> win_w */
            int r_ord[2];
            int r_cnt = 0;
            if (s_btns[BTN_IDX_BRAKE].visible) r_ord[r_cnt++] = BTN_IDX_BRAKE;
            r_ord[r_cnt++] = BTN_IDX_SOFT_R;
            for (int i = 0; i + 1 < r_cnt; i++) {
                draw_rail_gap_segment(s_btns[r_ord[i]].x1, s_btns[r_ord[i + 1]].x0, rail_cy, rh, rail_a, ht, wing_a);
            }
            draw_rail_gap_segment(s_btns[r_ord[r_cnt - 1]].x1, (float)win_w, rail_cy, rh, rail_a, ht, wing_a);
        }
    }

    if (s_eff_layout == 2) {
        draw_swipe_hints(win_w, win_h, opacity_mul);
    }
    if (s_dpad_r > 0.0f) {
        draw_dpad_native(opacity_mul);
    }
    if (s_split_visible) {
        draw_steer_pad_native(s_pad_l, true,  win_w, s_pad_flash[0], opacity_mul);
        draw_steer_pad_native(s_pad_r, false, win_w, s_pad_flash[1], opacity_mul);
    }

    for (int i = 0; i < BTN_COUNT; i++) {
        if (!s_btns[i].visible) continue;
        draw_button_native(i, win_w, opacity_mul);
    }

    gl_ui_end();
}
