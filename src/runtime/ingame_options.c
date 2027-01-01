/*
 * Native Snakes-Styled In-Game Options Menu
 *
 * Renders directly inside Snakes' OpenGL presentation pass (crisp over both
 * Upgraded HD 3D and Vanilla 176x208 software frames) using Snakes' authentic
 * cobalt pointed-hexagon geometry and FreeType vector typography.
 *
 * Navigable identically via Keyboard, Gamepad, Portrait Touch D-Pad, Mouse,
 * and direct Touch tap/drag/scroll on Desktop and Android.
 */
#include "ingame_options.h"
#include "hooks.h"
#include "mem.h"
#include "hle.h"
#include "interp.h"
#include "../audio/audio_hq.h"
#include "../renderer/gl_renderer.h"
#include "../platform/android_bridge.h"
#include "../decomp/engine.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* Guest function addresses matching view_menu_actions.c */
#define FN_ENGINE_APPLY_AUDIO      0x1000C85Cu
#define FN_ENGINE_SAVE_SETTINGS_L  0x10020948u
#define FN_MENU_PUSH_PAGE          0x100500B8u
#define FN_MENU_FIND_PAGE          0x100501E8u
#define FN_MIXER_STOP_GROOVE       0x1008F37Cu
#define FN_MIXER_PLAY_GROOVE       0x1008F40Cu

/* ================= Tab & Row Definitions ================= */

typedef enum OptTabId {
    OPT_TAB_VISUALS = 0,
    OPT_TAB_CONTROLS,
    OPT_TAB_AUDIO,
#ifdef __ANDROID__
    OPT_TAB_TOUCH,
#endif
    OPT_TAB_GAME,
    OPT_TAB_COUNT
} OptTabId;

typedef enum OptRowKind {
    ROW_SEG2 = 0,    /* 2-button preset bar (Vanilla | Upgraded) */
    ROW_SEG3,        /* 3-button preset bar (Original | Crisp | Arcade) */
    ROW_TOGGLE,      /* ON / OFF */
    ROW_CHOICE,      /* Multi-option selector (< Value >) */
    ROW_SLIDER,      /* Continuous slider bar with % or integer readout */
    ROW_ACTION       /* Full-width pointed-hex action button */
} OptRowKind;

typedef enum OptItemId {
    /* Visuals */
    ITEM_VIS_PRESET = 1,
    ITEM_VIS_HD_RENDERER,
    ITEM_VIS_WIDESCREEN,
    ITEM_VIS_HIGH_FPS,
    ITEM_VIS_HD_SHADERS,
    ITEM_VIS_HD_BLOOM,
    ITEM_VIS_HD_FOG,
    ITEM_VIS_MSAA,
    ITEM_VIS_SPRITES,
    ITEM_VIS_HD_FONT,
    ITEM_VIS_SHOW_FPS,
    ITEM_VIS_SKIP_INTRO,
    /* Controls */
    ITEM_CTRL_PRESET,
    ITEM_CTRL_STEER,
    ITEM_CTRL_LOW_LATENCY,
    ITEM_CTRL_TAP_LATCH,
    ITEM_CTRL_TURN_QUEUE,
    ITEM_CTRL_TURN_SNAP,
    ITEM_CTRL_CAM_STIFF,
    ITEM_CTRL_CORNER_GRACE,
    /* Audio */
    ITEM_AUD_HQ,
    ITEM_AUD_REVERB,
    ITEM_AUD_MASTER_VOL,
    ITEM_AUD_GAME_SFX,
    ITEM_AUD_GAME_MUSIC,
    /* Android Touch */
    ITEM_TOUCH_MODE,
    ITEM_TOUCH_LAYOUT,
    ITEM_TOUCH_SMART_DPAD,
    ITEM_TOUCH_EXTRA_BTNS,
    ITEM_TOUCH_SCALE,
    ITEM_TOUCH_OPACITY,
    ITEM_TOUCH_MIRROR,
    ITEM_TOUCH_HAPTICS,
    /* Game */
    ITEM_GAME_REBIND_KEYS,
    ITEM_GAME_LANGUAGE,
    ITEM_GAME_FILES,
    ITEM_GAME_RESUME
} OptItemId;

typedef struct OptRow {
    OptItemId   id;
    OptRowKind  kind;
    const char *label;
    const char *seg_labels[3];
    int         min_val;
    int         max_val;
    int         step_val;
} OptRow;

typedef struct OptRect {
    float x0, y0, x1, y1;
} OptRect;

static inline bool pt_in_rect(float x, float y, const OptRect *r) {
    return x >= r->x0 && x <= r->x1 && y >= r->y0 && y <= r->y1;
}

static inline float clampf_opt(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int clampi_opt(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* ================= Module State ================= */

#define MAX_TAB_ROWS 16

static bool     s_open           = false;
static bool     s_from_pause     = false;
static uint32_t s_eng_va         = 0;
static int      s_tab            = OPT_TAB_VISUALS;
static int      s_focus_row      = 0; /* -1 = Tab bar focused, 0..n-1 = row focused */
static float    s_scroll_y       = 0.0f;
static float    s_scroll_target  = 0.0f;
static bool     s_visual_dirty   = false;
static bool     s_config_changed = false;
static uint32_t s_pending_nav_page = 0;

static AndroidTouchConfig s_touch_cfg;

/* Layout cache updated on render and reused for exact pointer hit-testing */
static bool    s_layout_valid = false;
static float   s_proj_l = 0.0f, s_proj_r = 176.0f, s_proj_t = 0.0f, s_proj_b = 208.0f;
static OptRect s_panel_rect;
static OptRect s_close_rect;
static OptRect s_list_rect;
static OptRect s_tab_rects[OPT_TAB_COUNT];
static OptRect s_row_rects[MAX_TAB_ROWS];
static OptRect s_slider_rects[MAX_TAB_ROWS];
static OptRect s_seg_rects[MAX_TAB_ROWS][3];
static int     s_row_count_cached = 0;
static float   s_content_h = 0.0f;

/* Pointer / Touch drag tracking */
static bool  s_ptr_down        = false;
static bool  s_ptr_dragging_slider = false;
static bool  s_ptr_scrolling   = false;
static int   s_ptr_slider_row  = -1;
static float s_ptr_start_x     = 0.0f;
static float s_ptr_start_y     = 0.0f;
static float s_ptr_last_y      = 0.0f;
static float s_ptr_scroll_acc  = 0.0f;

/* ================= Guest Engine Helpers ================= */

static bool engine_va_valid(uint32_t eng) {
    return eng >= GUEST_RAM_BASE &&
           (uint64_t)(eng - GUEST_RAM_BASE) + 0x18B30u <= GUEST_RAM_SIZE;
}

static bool engine_in_gameplay(void) {
    if (!engine_va_valid(s_eng_va)) return false;
    uint32_t st = mem_r32(s_eng_va + ENG_OFF_STATE);
    return (st == 2u);
}

static int read_game_sfx_vol(void) {
    if (!engine_va_valid(s_eng_va)) return 10;
    int v = (int)(int32_t)mem_r32(s_eng_va + ENG_OFF_SFX_VOL);
    return clampi_opt(v, 0, 10);
}

static int read_game_music_vol(void) {
    if (!engine_va_valid(s_eng_va)) return 10;
    int v = (int)(int32_t)mem_r32(s_eng_va + ENG_OFF_MUSIC_VOL);
    return clampi_opt(v, 0, 10);
}

static void call_guest_safe(Cpu *cpu, uint32_t fn, uint32_t r0, uint32_t r1, uint32_t r2) {
    if (!cpu) return;
    uint32_t saved[16];
    memcpy(saved, cpu->r, sizeof(saved));
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, fn);
    memcpy(cpu->r, saved, sizeof(saved));
}

static void write_game_sfx_vol(Cpu *cpu, int val) {
    if (!cpu || !engine_va_valid(s_eng_va)) return;
    val = clampi_opt(val, 0, 10);
    if ((int)(int32_t)mem_r32(s_eng_va + ENG_OFF_SFX_VOL) == val) return;
    mem_w32(s_eng_va + ENG_OFF_SFX_VOL, (uint32_t)val);
    mem_w8(s_eng_va + ENG_OFF_SFX_ON, (val > 0) ? 1 : 0);
    call_guest_safe(cpu, FN_ENGINE_APPLY_AUDIO, s_eng_va, 0, 0);
    /* Play UI tick click via sound observer vtable +0x20 */
    uint32_t obs = s_eng_va + 4u;
    uint32_t vtbl = mem_r32(obs);
    if (vtbl) {
        uint32_t fn = mem_r32(vtbl + 0x20u);
        if (fn) call_guest_safe(cpu, fn, obs, 0, 1);
    }
    call_guest_safe(cpu, FN_ENGINE_SAVE_SETTINGS_L, s_eng_va, 0, 0);
}

static void write_game_music_vol(Cpu *cpu, int val) {
    if (!cpu || !engine_va_valid(s_eng_va)) return;
    val = clampi_opt(val, 0, 10);
    if ((int)(int32_t)mem_r32(s_eng_va + ENG_OFF_MUSIC_VOL) == val) return;
    mem_w32(s_eng_va + ENG_OFF_MUSIC_VOL, (uint32_t)val);
    mem_w8(s_eng_va + ENG_OFF_MUSIC_ON, (val > 0) ? 1 : 0);
    call_guest_safe(cpu, FN_ENGINE_APPLY_AUDIO, s_eng_va, 0, 0);
    uint32_t mixer = mem_r32(s_eng_va + ENG_OFF_MIXER);
    if (mixer) {
        if (val <= 0) {
            call_guest_safe(cpu, FN_MIXER_STOP_GROOVE, mixer, 0, 0);
        } else if (!engine_in_gameplay()) {
            call_guest_safe(cpu, FN_MIXER_PLAY_GROOVE, mixer, mem_r32(s_eng_va + ENG_OFF_MENU_GROOVE), 0);
        }
    }
    call_guest_safe(cpu, FN_ENGINE_SAVE_SETTINGS_L, s_eng_va, 0, 0);
}

/* ================= Tab Row Builders ================= */

static const char *tab_title(int tab) {
    switch (tab) {
        case OPT_TAB_VISUALS:  return "VISUALS";
        case OPT_TAB_CONTROLS: return "CONTROLS";
        case OPT_TAB_AUDIO:    return "AUDIO";
#ifdef __ANDROID__
        case OPT_TAB_TOUCH:    return "TOUCH";
#endif
        case OPT_TAB_GAME:     return "GAME";
        default:               return "";
    }
}

static int build_tab_rows(int tab, OptRow *out, int cap) {
    int n = 0;
#define ADD_ROW(id_, kind_, lbl_, s0_, s1_, s2_, mn_, mx_, st_) do { \
    if (n < cap) { \
        out[n].id = (id_); out[n].kind = (kind_); out[n].label = (lbl_); \
        out[n].seg_labels[0] = (s0_); out[n].seg_labels[1] = (s1_); out[n].seg_labels[2] = (s2_); \
        out[n].min_val = (mn_); out[n].max_val = (mx_); out[n].step_val = (st_); \
        n++; \
    } } while (0)

    if (tab == OPT_TAB_VISUALS) {
        ADD_ROW(ITEM_VIS_PRESET,      ROW_SEG2,   "Visual Preset",   "VANILLA", "UPGRADED", NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_HD_RENDERER, ROW_TOGGLE, "HD OpenGL Renderer", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_WIDESCREEN,  ROW_TOGGLE, "Widescreen View", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_HIGH_FPS,    ROW_TOGGLE, "High-FPS Motion", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_HD_SHADERS,  ROW_TOGGLE, "HD Lighting & Sky", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_HD_BLOOM,    ROW_TOGGLE, "Neon Glow Bloom", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_HD_FOG,      ROW_TOGGLE, "Horizon Fog & Wrap", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_MSAA,        ROW_CHOICE, "Anti-Aliasing",   NULL, NULL, NULL, 0, 2, 1);
        ADD_ROW(ITEM_VIS_SPRITES,     ROW_CHOICE, "Sprite Upscaling", NULL, NULL, NULL, 0, 2, 1);
        ADD_ROW(ITEM_VIS_HD_FONT,     ROW_TOGGLE, "HD Vector Font",  NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_SHOW_FPS,    ROW_TOGGLE, "FPS Counter HUD", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_VIS_SKIP_INTRO,  ROW_TOGGLE, "Skip Intro Logos", NULL, NULL, NULL, 0, 1, 1);
    } else if (tab == OPT_TAB_CONTROLS) {
        ADD_ROW(ITEM_CTRL_PRESET,       ROW_SEG3,   "Controls Preset", "ORIGINAL", "CRISP", "ARCADE", 0, 2, 1);
        ADD_ROW(ITEM_CTRL_STEER,        ROW_CHOICE, "Steering Mode",   NULL, NULL, NULL, 0, 2, 1);
        ADD_ROW(ITEM_CTRL_LOW_LATENCY,  ROW_TOGGLE, "Low-Latency Turns", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_CTRL_TAP_LATCH,    ROW_TOGGLE, "Quick Tap Latch", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_CTRL_TURN_QUEUE,   ROW_TOGGLE, "2-Step Turn Queue", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_CTRL_TURN_SNAP,    ROW_SLIDER, "Turn Tightness",  NULL, NULL, NULL, 0, 100, 5);
        ADD_ROW(ITEM_CTRL_CAM_STIFF,    ROW_SLIDER, "Camera Follow",   NULL, NULL, NULL, 35, 100, 5);
        ADD_ROW(ITEM_CTRL_CORNER_GRACE, ROW_CHOICE, "Late-Turn Grace", NULL, NULL, NULL, 0, 2, 1);
    } else if (tab == OPT_TAB_AUDIO) {
        ADD_ROW(ITEM_AUD_HQ,         ROW_TOGGLE, "HD 44.1kHz Stereo", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_AUD_REVERB,     ROW_TOGGLE, "Studio Space Reverb", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_AUD_MASTER_VOL, ROW_SLIDER, "Master Volume",     NULL, NULL, NULL, 0, 100, 5);
        ADD_ROW(ITEM_AUD_GAME_SFX,   ROW_SLIDER, "Game SFX Volume",   NULL, NULL, NULL, 0, 10, 1);
        ADD_ROW(ITEM_AUD_GAME_MUSIC, ROW_SLIDER, "Game Music Volume", NULL, NULL, NULL, 0, 10, 1);
#ifdef __ANDROID__
    } else if (tab == OPT_TAB_TOUCH) {
        ADD_ROW(ITEM_TOUCH_MODE,       ROW_CHOICE, "Touch Controls",   NULL, NULL, NULL, 0, 2, 1);
        ADD_ROW(ITEM_TOUCH_LAYOUT,     ROW_CHOICE, "Touch Layout",     NULL, NULL, NULL, 0, 2, 1);
        ADD_ROW(ITEM_TOUCH_SMART_DPAD, ROW_TOGGLE, "Smart Wide L/R",   NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_TOUCH_EXTRA_BTNS, ROW_TOGGLE, "Extra Deck Keys",  NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_TOUCH_SCALE,      ROW_SLIDER, "Control Size",     NULL, NULL, NULL, 80, 125, 5);
        ADD_ROW(ITEM_TOUCH_OPACITY,    ROW_SLIDER, "Landscape Opacity", NULL, NULL, NULL, 30, 100, 5);
        ADD_ROW(ITEM_TOUCH_MIRROR,     ROW_TOGGLE, "Left-Hand Mirror", NULL, NULL, NULL, 0, 1, 1);
        ADD_ROW(ITEM_TOUCH_HAPTICS,    ROW_TOGGLE, "Haptic Rumble",    NULL, NULL, NULL, 0, 1, 1);
#endif
    } else if (tab == OPT_TAB_GAME) {
        if (engine_va_valid(s_eng_va)) {
            ADD_ROW(ITEM_GAME_REBIND_KEYS, ROW_ACTION, "Classic Key Rebinding...", NULL, NULL, NULL, 0, 0, 0);
            if (!engine_in_gameplay()) {
                ADD_ROW(ITEM_GAME_LANGUAGE, ROW_ACTION, "Game Language...", NULL, NULL, NULL, 0, 0, 0);
            }
        }
#ifdef __ANDROID__
        ADD_ROW(ITEM_GAME_FILES, ROW_ACTION, "Game Files & Save Backups...", NULL, NULL, NULL, 0, 0, 0);
#endif
        ADD_ROW(ITEM_GAME_RESUME, ROW_ACTION, s_from_pause ? "Back to Game" : "Close Options", NULL, NULL, NULL, 0, 0, 0);
    }
#undef ADD_ROW
    return n;
}

static void persist_changes(bool visual_changed) {
    s_config_changed = true;
    if (visual_changed) {
        s_visual_dirty = true;
    }
    audio_hq_set_reverb_enabled(g_cfg.audio_reverb);
    hooks_save_ini(g_rt.save_dir);
    android_bridge_notify_prefs_changed(&g_cfg, &s_touch_cfg);
    g_rt.frame_dirty = true;
}

static void format_row_value(const OptRow *row, char *buf, size_t cap, int *out_seg_active, float *out_slider_frac) {
    if (out_seg_active) *out_seg_active = -1;
    if (out_slider_frac) *out_slider_frac = 0.0f;
    buf[0] = '\0';

    switch (row->id) {
        case ITEM_VIS_PRESET: {
            VisualPreset vp = hooks_get_visual_preset();
            if (out_seg_active) *out_seg_active = (vp == VISUAL_PRESET_VANILLA) ? 0 : (vp == VISUAL_PRESET_UPGRADED ? 1 : -1);
            snprintf(buf, cap, "%s", hooks_visual_preset_name(vp));
            break;
        }
        case ITEM_VIS_HD_RENDERER:
            snprintf(buf, cap, "%s", g_cfg.hd_renderer ? "ON" : "OFF (176x208)");
            break;
        case ITEM_VIS_WIDESCREEN:
            snprintf(buf, cap, "%s", g_cfg.widescreen ? "ON" : "OFF (4:5)");
            break;
        case ITEM_VIS_HIGH_FPS:
            snprintf(buf, cap, "%s", g_cfg.interp_60fps ? "ON (60+)" : "OFF (21)");
            break;
        case ITEM_VIS_HD_SHADERS:
            snprintf(buf, cap, "%s", g_cfg.hd_shaders ? "ON" : "OFF");
            break;
        case ITEM_VIS_HD_BLOOM:
            snprintf(buf, cap, "%s", g_cfg.hd_bloom ? "ON" : "OFF");
            break;
        case ITEM_VIS_HD_FOG:
            snprintf(buf, cap, "%s", g_cfg.hd_fog ? "ON" : "OFF");
            break;
        case ITEM_VIS_MSAA:
            snprintf(buf, cap, "%s", g_cfg.msaa_samples >= 4 ? "4x MSAA" : (g_cfg.msaa_samples >= 2 ? "2x MSAA" : "OFF"));
            break;
        case ITEM_VIS_SPRITES:
            snprintf(buf, cap, "%s", g_cfg.hd_sprites >= 2 ? "4xBRZ" : (g_cfg.hd_sprites == 1 ? "Smooth" : "Pixel"));
            break;
        case ITEM_VIS_HD_FONT:
            snprintf(buf, cap, "%s", g_cfg.hd_font ? "ON" : "OFF");
            break;
        case ITEM_VIS_SHOW_FPS:
            snprintf(buf, cap, "%s", g_cfg.show_fps ? "ON" : "OFF");
            break;
        case ITEM_VIS_SKIP_INTRO:
            snprintf(buf, cap, "%s", g_cfg.skip_intro ? "ON" : "OFF");
            break;
        case ITEM_CTRL_PRESET: {
            ControlsPreset cp = hooks_get_controls_preset();
            if (out_seg_active) {
                if (cp == CTRL_PRESET_ORIGINAL) *out_seg_active = 0;
                else if (cp == CTRL_PRESET_CRISP) *out_seg_active = 1;
                else if (cp == CTRL_PRESET_ARCADE) *out_seg_active = 2;
            }
            snprintf(buf, cap, "%s", hooks_controls_preset_name(cp));
            break;
        }
        case ITEM_CTRL_STEER:
            snprintf(buf, cap, "%s", g_cfg.ctrl_steer_mode == 1 ? "4-Way Fixed" :
                                      (g_cfg.ctrl_steer_mode == 2 ? "4-Way Chase" : "Relative L/R"));
            break;
        case ITEM_CTRL_LOW_LATENCY:
            snprintf(buf, cap, "%s", g_cfg.ctrl_low_latency ? "ON" : "OFF");
            break;
        case ITEM_CTRL_TAP_LATCH:
            snprintf(buf, cap, "%s", g_cfg.ctrl_tap_latch ? "ON" : "OFF");
            break;
        case ITEM_CTRL_TURN_QUEUE:
            snprintf(buf, cap, "%s", g_cfg.ctrl_turn_queue ? "ON" : "OFF");
            break;
        case ITEM_CTRL_TURN_SNAP:
            snprintf(buf, cap, "%d%%", g_cfg.ctrl_turn_snap);
            if (out_slider_frac) *out_slider_frac = (float)g_cfg.ctrl_turn_snap / 100.0f;
            break;
        case ITEM_CTRL_CAM_STIFF:
            snprintf(buf, cap, "%d%%", g_cfg.ctrl_cam_stiffness);
            if (out_slider_frac) *out_slider_frac = (float)(g_cfg.ctrl_cam_stiffness - 35) / 65.0f;
            break;
        case ITEM_CTRL_CORNER_GRACE:
            snprintf(buf, cap, "%s", g_cfg.ctrl_corner_grace == 0 ? "OFF" :
                                      (g_cfg.ctrl_corner_grace == 1 ? "1 Step" : "2 Steps"));
            break;
        case ITEM_AUD_HQ:
            snprintf(buf, cap, "%s", g_cfg.hq_audio ? "ON" : "OFF (8kHz)");
            break;
        case ITEM_AUD_REVERB:
            snprintf(buf, cap, "%s", g_cfg.audio_reverb ? "ON" : "OFF");
            break;
        case ITEM_AUD_MASTER_VOL:
            if (g_cfg.audio_volume <= 0) snprintf(buf, cap, "MUTE");
            else snprintf(buf, cap, "%d%%", g_cfg.audio_volume);
            if (out_slider_frac) *out_slider_frac = (float)g_cfg.audio_volume / 100.0f;
            break;
        case ITEM_AUD_GAME_SFX: {
            int v = read_game_sfx_vol();
            snprintf(buf, cap, "%d/10", v);
            if (out_slider_frac) *out_slider_frac = (float)v / 10.0f;
            break;
        }
        case ITEM_AUD_GAME_MUSIC: {
            int v = read_game_music_vol();
            snprintf(buf, cap, "%d/10", v);
            if (out_slider_frac) *out_slider_frac = (float)v / 10.0f;
            break;
        }
        case ITEM_TOUCH_MODE:
            snprintf(buf, cap, "%s", s_touch_cfg.touch_mode == 1 ? "Always" :
                                      (s_touch_cfg.touch_mode == 2 ? "Hidden" : "Auto"));
            break;
        case ITEM_TOUCH_LAYOUT:
            snprintf(buf, cap, "%s", s_touch_cfg.touch_layout == 1 ? "L/R Pads" :
                                      (s_touch_cfg.touch_layout == 2 ? "Swipe/Tap" : "D-Pad"));
            break;
        case ITEM_TOUCH_SMART_DPAD:
            snprintf(buf, cap, "%s", s_touch_cfg.smart_dpad ? "ON" : "OFF");
            break;
        case ITEM_TOUCH_EXTRA_BTNS:
            snprintf(buf, cap, "%s", s_touch_cfg.extra_buttons ? "ON" : "OFF");
            break;
        case ITEM_TOUCH_SCALE:
            snprintf(buf, cap, "%d%%", s_touch_cfg.touch_scale);
            if (out_slider_frac) *out_slider_frac = (float)(s_touch_cfg.touch_scale - 80) / 45.0f;
            break;
        case ITEM_TOUCH_OPACITY:
            snprintf(buf, cap, "%d%%", s_touch_cfg.touch_opacity);
            if (out_slider_frac) *out_slider_frac = (float)(s_touch_cfg.touch_opacity - 30) / 70.0f;
            break;
        case ITEM_TOUCH_MIRROR:
            snprintf(buf, cap, "%s", s_touch_cfg.touch_mirror ? "ON" : "OFF");
            break;
        case ITEM_TOUCH_HAPTICS:
            snprintf(buf, cap, "%s", s_touch_cfg.haptics ? "ON" : "OFF");
            break;
        default:
            break;
    }
}

static bool row_is_bool_on(const OptRow *row) {
    switch (row->id) {
        case ITEM_VIS_HD_RENDERER:   return g_cfg.hd_renderer;
        case ITEM_VIS_WIDESCREEN:    return g_cfg.widescreen;
        case ITEM_VIS_HIGH_FPS:      return g_cfg.interp_60fps;
        case ITEM_VIS_HD_SHADERS:    return g_cfg.hd_shaders;
        case ITEM_VIS_HD_BLOOM:      return g_cfg.hd_bloom;
        case ITEM_VIS_HD_FOG:        return g_cfg.hd_fog;
        case ITEM_VIS_HD_FONT:       return g_cfg.hd_font;
        case ITEM_VIS_SHOW_FPS:      return g_cfg.show_fps;
        case ITEM_VIS_SKIP_INTRO:    return g_cfg.skip_intro;
        case ITEM_CTRL_LOW_LATENCY:  return g_cfg.ctrl_low_latency;
        case ITEM_CTRL_TAP_LATCH:    return g_cfg.ctrl_tap_latch;
        case ITEM_CTRL_TURN_QUEUE:   return g_cfg.ctrl_turn_queue;
        case ITEM_AUD_HQ:            return g_cfg.hq_audio;
        case ITEM_AUD_REVERB:        return g_cfg.audio_reverb;
        case ITEM_TOUCH_SMART_DPAD:  return s_touch_cfg.smart_dpad;
        case ITEM_TOUCH_EXTRA_BTNS:  return s_touch_cfg.extra_buttons;
        case ITEM_TOUCH_MIRROR:      return s_touch_cfg.touch_mirror;
        case ITEM_TOUCH_HAPTICS:     return s_touch_cfg.haptics;
        default: return false;
    }
}

static const char *get_footer_hint(void) {
    if (s_tab == OPT_TAB_VISUALS) {
        VisualPreset vp = hooks_get_visual_preset();
        if (vp == VISUAL_PRESET_VANILLA) {
            return "VANILLA: Classic 2005 Nokia N-Gage 176x208, 21 FPS & flat shading";
        }
        if (vp == VISUAL_PRESET_UPGRADED) {
            return "UPGRADED: Full HD 3D, Widescreen, 60+ FPS, 4x MSAA, 4xBRZ & Bloom";
        }
        return "CUSTOM: Pick Vanilla or Upgraded above to reset visuals anytime";
    }
    if (s_tab == OPT_TAB_CONTROLS) {
        ControlsPreset cp = hooks_get_controls_preset();
        if (cp == CTRL_PRESET_ORIGINAL) return "ORIGINAL: Authentic 2005 N-Gage timing & camera stiffness";
        if (cp == CTRL_PRESET_CRISP)    return "CRISP: Zero-lag L/R turns, 2-step queue & snappy chase camera";
        if (cp == CTRL_PRESET_ARCADE)   return "ARCADE: North-up 4-way steering with instant turn response";
        return "CUSTOM: Fine-tune steering, camera & queue settings live";
    }
    if (s_tab == OPT_TAB_AUDIO) {
        return g_cfg.hq_audio ? "44.1 kHz 15-voice stereo DSP mixer with optional space reverb"
                              : "Authentic 8 kHz mono N-Gage PCM sound engine";
    }
#ifdef __ANDROID__
    if (s_tab == OPT_TAB_TOUCH) {
        return "Touch layout & deck appearance update live while playing";
    }
#endif
    return "D-Pad/Arrows navigate  |  Left/Right adjust  |  Back closes";
}

/* ================= Mutating Settings ================= */

static void apply_row_delta(Cpu *cpu, const OptRow *row, int delta) {
    bool visual = false;

    switch (row->id) {
        case ITEM_VIS_PRESET: {
            VisualPreset cur = hooks_get_visual_preset();
            VisualPreset next;
            if (cur == VISUAL_PRESET_VANILLA) next = VISUAL_PRESET_UPGRADED;
            else if (cur == VISUAL_PRESET_UPGRADED) next = VISUAL_PRESET_VANILLA;
            else next = (delta < 0) ? VISUAL_PRESET_VANILLA : VISUAL_PRESET_UPGRADED;
            hooks_apply_visual_preset(next);
            visual = true;
            break;
        }
        case ITEM_VIS_HD_RENDERER:
            g_cfg.hd_renderer = !g_cfg.hd_renderer;
            visual = true;
            break;
        case ITEM_VIS_WIDESCREEN:
            g_cfg.widescreen = !g_cfg.widescreen;
            if (g_cfg.widescreen) g_cfg.hd_renderer = true;
            visual = true;
            break;
        case ITEM_VIS_HIGH_FPS:
            g_cfg.interp_60fps = !g_cfg.interp_60fps;
            if (g_cfg.interp_60fps) g_cfg.hd_renderer = true;
            visual = true;
            break;
        case ITEM_VIS_HD_SHADERS:
            g_cfg.hd_shaders = !g_cfg.hd_shaders;
            if (g_cfg.hd_shaders) g_cfg.hd_renderer = true;
            visual = true;
            break;
        case ITEM_VIS_HD_BLOOM:
            g_cfg.hd_bloom = !g_cfg.hd_bloom;
            if (g_cfg.hd_bloom) g_cfg.hd_renderer = true;
            visual = true;
            break;
        case ITEM_VIS_HD_FOG:
            g_cfg.hd_fog = !g_cfg.hd_fog;
            if (g_cfg.hd_fog) g_cfg.hd_renderer = true;
            visual = true;
            break;
        case ITEM_VIS_MSAA: {
            int idx = (g_cfg.msaa_samples >= 4) ? 2 : (g_cfg.msaa_samples >= 2 ? 1 : 0);
            idx = (idx + (delta >= 0 ? 1 : 2)) % 3;
            g_cfg.msaa_samples = (idx == 0) ? 0 : (idx == 1 ? 2 : 4);
            if (g_cfg.msaa_samples > 0) g_cfg.hd_renderer = true;
            visual = true;
            break;
        }
        case ITEM_VIS_SPRITES: {
            int idx = (g_cfg.hd_sprites + (delta >= 0 ? 1 : 2)) % 3;
            g_cfg.hd_sprites = idx;
            g_cfg.smooth_sprites = (idx == 1);
            if (idx > 0) g_cfg.hd_renderer = true;
            visual = true;
            break;
        }
        case ITEM_VIS_HD_FONT:
            g_cfg.hd_font = !g_cfg.hd_font;
            if (g_cfg.hd_font) g_cfg.hd_renderer = true;
            visual = true;
            break;
        case ITEM_VIS_SHOW_FPS:
            g_cfg.show_fps = !g_cfg.show_fps;
            visual = true;
            break;
        case ITEM_VIS_SKIP_INTRO:
            g_cfg.skip_intro = !g_cfg.skip_intro;
            break;

        case ITEM_CTRL_PRESET: {
            ControlsPreset cur = hooks_get_controls_preset();
            int idx = (cur == CTRL_PRESET_ORIGINAL) ? 0 : (cur == CTRL_PRESET_CRISP ? 1 : (cur == CTRL_PRESET_ARCADE ? 2 : 0));
            idx = (idx + (delta >= 0 ? 1 : 2)) % 3;
            hooks_apply_controls_preset((ControlsPreset)idx);
            if (idx == CTRL_PRESET_ORIGINAL) s_touch_cfg.smart_dpad = false;
            else s_touch_cfg.smart_dpad = true;
            if (idx == CTRL_PRESET_ARCADE && s_touch_cfg.touch_layout == 1) s_touch_cfg.touch_layout = 0;
            break;
        }
        case ITEM_CTRL_STEER:
            g_cfg.ctrl_steer_mode = (g_cfg.ctrl_steer_mode + (delta >= 0 ? 1 : 2)) % 3;
            break;
        case ITEM_CTRL_LOW_LATENCY:
            g_cfg.ctrl_low_latency = !g_cfg.ctrl_low_latency;
            break;
        case ITEM_CTRL_TAP_LATCH:
            g_cfg.ctrl_tap_latch = !g_cfg.ctrl_tap_latch;
            break;
        case ITEM_CTRL_TURN_QUEUE:
            g_cfg.ctrl_turn_queue = !g_cfg.ctrl_turn_queue;
            break;
        case ITEM_CTRL_TURN_SNAP:
            g_cfg.ctrl_turn_snap = clampi_opt(g_cfg.ctrl_turn_snap + delta * row->step_val, 0, 100);
            break;
        case ITEM_CTRL_CAM_STIFF:
            g_cfg.ctrl_cam_stiffness = clampi_opt(g_cfg.ctrl_cam_stiffness + delta * row->step_val, 35, 100);
            break;
        case ITEM_CTRL_CORNER_GRACE:
            g_cfg.ctrl_corner_grace = (g_cfg.ctrl_corner_grace + (delta >= 0 ? 1 : 2)) % 3;
            break;

        case ITEM_AUD_HQ:
            g_cfg.hq_audio = !g_cfg.hq_audio;
            audio_hq_reset();
            break;
        case ITEM_AUD_REVERB:
            g_cfg.audio_reverb = !g_cfg.audio_reverb;
            break;
        case ITEM_AUD_MASTER_VOL:
            g_cfg.audio_volume = clampi_opt(g_cfg.audio_volume + delta * row->step_val, 0, 100);
            break;
        case ITEM_AUD_GAME_SFX:
            write_game_sfx_vol(cpu, read_game_sfx_vol() + delta);
            g_rt.frame_dirty = true;
            return;
        case ITEM_AUD_GAME_MUSIC:
            write_game_music_vol(cpu, read_game_music_vol() + delta);
            g_rt.frame_dirty = true;
            return;

        case ITEM_TOUCH_MODE:
            s_touch_cfg.touch_mode = (s_touch_cfg.touch_mode + (delta >= 0 ? 1 : 2)) % 3;
            break;
        case ITEM_TOUCH_LAYOUT:
            s_touch_cfg.touch_layout = (s_touch_cfg.touch_layout + (delta >= 0 ? 1 : 2)) % 3;
            if (s_touch_cfg.touch_layout == 1 && g_cfg.ctrl_steer_mode == 1) {
                g_cfg.ctrl_steer_mode = 0;
            }
            break;
        case ITEM_TOUCH_SMART_DPAD:
            s_touch_cfg.smart_dpad = !s_touch_cfg.smart_dpad;
            break;
        case ITEM_TOUCH_EXTRA_BTNS:
            s_touch_cfg.extra_buttons = !s_touch_cfg.extra_buttons;
            break;
        case ITEM_TOUCH_SCALE:
            s_touch_cfg.touch_scale = clampi_opt(s_touch_cfg.touch_scale + delta * row->step_val, 80, 125);
            break;
        case ITEM_TOUCH_OPACITY:
            s_touch_cfg.touch_opacity = clampi_opt(s_touch_cfg.touch_opacity + delta * row->step_val, 30, 100);
            break;
        case ITEM_TOUCH_MIRROR:
            s_touch_cfg.touch_mirror = !s_touch_cfg.touch_mirror;
            break;
        case ITEM_TOUCH_HAPTICS:
            s_touch_cfg.haptics = !s_touch_cfg.haptics;
            break;

        case ITEM_GAME_REBIND_KEYS:
            s_pending_nav_page = 0x3EEu;
            ingame_options_close(cpu);
            return;
        case ITEM_GAME_LANGUAGE:
            s_pending_nav_page = 0x3EFu;
            ingame_options_close(cpu);
            return;
        case ITEM_GAME_FILES:
            android_bridge_request_open_files();
            ingame_options_close(cpu);
            return;
        case ITEM_GAME_RESUME:
            ingame_options_close(cpu);
            return;
    }

    persist_changes(visual);
}

static void apply_seg_pick(const OptRow *row, int seg_idx) {
    if (row->id == ITEM_VIS_PRESET) {
        hooks_apply_visual_preset(seg_idx == 0 ? VISUAL_PRESET_VANILLA : VISUAL_PRESET_UPGRADED);
        persist_changes(true);
    } else if (row->id == ITEM_CTRL_PRESET) {
        if (seg_idx < 0 || seg_idx > 2) return;
        hooks_apply_controls_preset((ControlsPreset)seg_idx);
        s_touch_cfg.smart_dpad = (seg_idx != 0);
        if (seg_idx == 2 && s_touch_cfg.touch_layout == 1) s_touch_cfg.touch_layout = 0;
        persist_changes(false);
    }
}

static void apply_slider_frac(Cpu *cpu, const OptRow *row, float frac) {
    frac = clampf_opt(frac, 0.0f, 1.0f);
    int span = row->max_val - row->min_val;
    int raw  = row->min_val + (int)lroundf(frac * (float)span);
    int st   = (row->step_val > 0) ? row->step_val : 1;
    int snapped = row->min_val + ((raw - row->min_val + st / 2) / st) * st;
    snapped = clampi_opt(snapped, row->min_val, row->max_val);

    switch (row->id) {
        case ITEM_CTRL_TURN_SNAP:
            if (g_cfg.ctrl_turn_snap != snapped) { g_cfg.ctrl_turn_snap = snapped; persist_changes(false); }
            break;
        case ITEM_CTRL_CAM_STIFF:
            if (g_cfg.ctrl_cam_stiffness != snapped) { g_cfg.ctrl_cam_stiffness = snapped; persist_changes(false); }
            break;
        case ITEM_AUD_MASTER_VOL:
            if (g_cfg.audio_volume != snapped) { g_cfg.audio_volume = snapped; persist_changes(false); }
            break;
        case ITEM_AUD_GAME_SFX:
            write_game_sfx_vol(cpu, snapped);
            g_rt.frame_dirty = true;
            break;
        case ITEM_AUD_GAME_MUSIC:
            write_game_music_vol(cpu, snapped);
            g_rt.frame_dirty = true;
            break;
        case ITEM_TOUCH_SCALE:
            if (s_touch_cfg.touch_scale != snapped) { s_touch_cfg.touch_scale = snapped; persist_changes(false); }
            break;
        case ITEM_TOUCH_OPACITY:
            if (s_touch_cfg.touch_opacity != snapped) { s_touch_cfg.touch_opacity = snapped; persist_changes(false); }
            break;
        default:
            break;
    }
}

/* ================= Scroll Helpers ================= */

static float row_height_for(const OptRow *row, bool compact) {
    if (row->kind == ROW_SEG2 || row->kind == ROW_SEG3) return compact ? 23.0f : 25.0f;
    return compact ? 15.5f : 16.5f;
}

static void ensure_focus_visible(void) {
    if (!s_layout_valid || s_focus_row < 0) return;
    OptRow rows[MAX_TAB_ROWS];
    int n = build_tab_rows(s_tab, rows, MAX_TAB_ROWS);
    if (n <= 0) return;
    if (s_focus_row >= n) s_focus_row = n - 1;

    bool compact = ((s_proj_r - s_proj_l) < 215.0f);
    float gap = 2.6f;
    float y = 0.0f;
    float row_top = 0.0f, row_bot = 0.0f;
    for (int i = 0; i < n; i++) {
        float rh = row_height_for(&rows[i], compact);
        if (i == s_focus_row) {
            row_top = y;
            row_bot = y + rh;
        }
        y += rh + gap;
    }
    float view_h = s_list_rect.y1 - s_list_rect.y0;
    float max_scroll = y - view_h;
    if (max_scroll < 0.0f) max_scroll = 0.0f;

    if (row_top < s_scroll_target + 2.0f) {
        s_scroll_target = row_top - 2.0f;
    } else if (row_bot > s_scroll_target + view_h - 2.0f) {
        s_scroll_target = row_bot - view_h + 2.0f;
    }
    s_scroll_target = clampf_opt(s_scroll_target, 0.0f, max_scroll);
    s_scroll_y = s_scroll_target;
}

static void switch_tab(int new_tab) {
    if (new_tab < 0) new_tab = OPT_TAB_COUNT - 1;
    if (new_tab >= OPT_TAB_COUNT) new_tab = 0;
    s_tab = new_tab;
    s_scroll_y = 0.0f;
    s_scroll_target = 0.0f;
    if (s_focus_row >= 0) s_focus_row = 0;
    g_rt.frame_dirty = true;
}

/* ================= Public Lifecycle ================= */

void ingame_options_init(void) {
    s_open = false;
    s_from_pause = false;
    s_eng_va = 0;
    s_tab = OPT_TAB_VISUALS;
    s_focus_row = 0;
    s_scroll_y = 0.0f;
    s_scroll_target = 0.0f;
    s_visual_dirty = false;
    s_config_changed = false;
    s_pending_nav_page = 0;
    s_layout_valid = false;
    s_ptr_down = false;
    s_ptr_dragging_slider = false;
    s_ptr_scrolling = false;
    android_bridge_get_touch_config(&s_touch_cfg);
}

void ingame_options_set_engine_va(uint32_t eng_va) {
    if (engine_va_valid(eng_va)) {
        s_eng_va = eng_va;
    }
}

bool ingame_options_is_open(void) {
    return s_open;
}

void ingame_options_open(uint32_t eng_va, bool from_pause) {
    if (engine_va_valid(eng_va)) s_eng_va = eng_va;
    android_bridge_get_touch_config(&s_touch_cfg);
    s_open = true;
    s_from_pause = from_pause || engine_in_gameplay();
    s_focus_row = 0;
    s_scroll_y = 0.0f;
    s_scroll_target = 0.0f;
    s_ptr_down = false;
    s_ptr_dragging_slider = false;
    s_ptr_scrolling = false;
    s_pending_nav_page = 0;
    /* Update Android runtime flag immediately so landscape touch HUD yields to Options */
    int rf = android_bridge_get_runtime_flags();
    android_bridge_set_runtime_flags(rf | ANDROID_RT_FLAG_IN_OPTIONS);
    g_rt.frame_dirty = true;
}

void ingame_options_close(Cpu *cpu) {
    if (!s_open) return;
    s_open = false;
    s_ptr_down = false;
    s_ptr_dragging_slider = false;
    s_ptr_scrolling = false;
    int rf = android_bridge_get_runtime_flags();
    android_bridge_set_runtime_flags(rf & ~ANDROID_RT_FLAG_IN_OPTIONS);
    interp_reset_timing();
    if (cpu && engine_va_valid(s_eng_va)) {
        call_guest_safe(cpu, FN_ENGINE_SAVE_SETTINGS_L, s_eng_va, 0, 0);
    }
    hooks_save_ini(g_rt.save_dir);
    android_bridge_notify_prefs_changed(&g_cfg, &s_touch_cfg);
    g_rt.frame_dirty = true;
}

void ingame_options_toggle(Cpu *cpu, bool from_pause) {
    if (s_open) ingame_options_close(cpu);
    else ingame_options_open(s_eng_va, from_pause);
}

bool ingame_options_consume_visual_dirty(void) {
    bool d = s_visual_dirty;
    s_visual_dirty = false;
    return d;
}

bool ingame_options_consume_config_changed(void) {
    bool d = s_config_changed;
    s_config_changed = false;
    return d;
}

void ingame_options_run_pending_nav(Cpu *cpu) {
    if (!s_pending_nav_page || s_open || !cpu || !engine_va_valid(s_eng_va)) return;
    uint32_t page_id = s_pending_nav_page;
    s_pending_nav_page = 0;
    uint32_t mgr = mem_r32(s_eng_va + ENG_OFF_MENU_MGR);
    if (!mgr) return;
    uint32_t saved[16];
    memcpy(saved, cpu->r, sizeof(saved));
    cpu->r[0] = mgr; cpu->r[1] = page_id; cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, FN_MENU_FIND_PAGE);
    uint32_t pg = cpu->r[0];
    if (pg) {
        cpu->r[0] = mgr; cpu->r[1] = pg; cpu->r[2] = 1u; cpu->r[14] = 0xDEAD0000u;
        recomp_call(cpu, FN_MENU_PUSH_PAGE);
    }
    memcpy(cpu->r, saved, sizeof(saved));
    g_rt.frame_dirty = true;
}

/* ================= Keyboard / D-Pad / Gamepad Navigation ================= */

static void nav_move_vertical(int dir) {
    OptRow rows[MAX_TAB_ROWS];
    int n = build_tab_rows(s_tab, rows, MAX_TAB_ROWS);
    if (n <= 0) {
        s_focus_row = -1;
        return;
    }
    if (dir < 0) {
        if (s_focus_row <= -1) s_focus_row = n - 1;
        else s_focus_row--;
    } else {
        if (s_focus_row >= n - 1) s_focus_row = -1;
        else s_focus_row++;
    }
    if (s_focus_row >= 0) ensure_focus_visible();
    else { s_scroll_y = 0.0f; s_scroll_target = 0.0f; }
    g_rt.frame_dirty = true;
}

static void nav_move_horizontal(Cpu *cpu, int dir) {
    if (s_focus_row < 0) {
        switch_tab(s_tab + dir);
        return;
    }
    OptRow rows[MAX_TAB_ROWS];
    int n = build_tab_rows(s_tab, rows, MAX_TAB_ROWS);
    if (s_focus_row >= 0 && s_focus_row < n) {
        if (rows[s_focus_row].kind == ROW_ACTION) {
            switch_tab(s_tab + dir);
        } else {
            apply_row_delta(cpu, &rows[s_focus_row], dir);
        }
    }
}

static void nav_activate(Cpu *cpu) {
    if (s_focus_row < 0) {
        s_focus_row = 0;
        ensure_focus_visible();
        g_rt.frame_dirty = true;
        return;
    }
    OptRow rows[MAX_TAB_ROWS];
    int n = build_tab_rows(s_tab, rows, MAX_TAB_ROWS);
    if (s_focus_row >= 0 && s_focus_row < n) {
        apply_row_delta(cpu, &rows[s_focus_row], +1);
    }
}

bool ingame_options_handle_symbian_key(Cpu *cpu, int scan_code, bool pressed) {
    if (!s_open) return false;
    if (!pressed) return true; /* Swallow releases cleanly while open */

    switch (scan_code) {
        case 16:  /* Up */
            nav_move_vertical(-1);
            return true;
        case 17:  /* Down */
            nav_move_vertical(+1);
            return true;
        case 14:  /* Left */
            nav_move_horizontal(cpu, -1);
            return true;
        case 15:  /* Right */
            nav_move_horizontal(cpu, +1);
            return true;
        case 167: /* Select / OK */
        case 164: /* Left Softkey */
        case '5':
            nav_activate(cpu);
            return true;
        case 165: /* Right Softkey / Pause / Back */
        case 1:   /* Backspace */
            ingame_options_close(cpu);
            return true;
        case '1':
        case '*':
            switch_tab(s_tab - 1);
            return true;
        case '3':
        case '#':
            switch_tab(s_tab + 1);
            return true;
        default:
            return true;
    }
}

bool ingame_options_handle_sdl_key(Cpu *cpu, SDL_Scancode sc, bool pressed) {
    if (!s_open) return false;
    if (!pressed) return true;

    switch (sc) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_W:
            nav_move_vertical(-1);
            return true;
        case SDL_SCANCODE_DOWN:
        case SDL_SCANCODE_S:
            nav_move_vertical(+1);
            return true;
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_A:
            nav_move_horizontal(cpu, -1);
            return true;
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_D:
            nav_move_horizontal(cpu, +1);
            return true;
        case SDL_SCANCODE_Q:
        case SDL_SCANCODE_PAGEUP:
            switch_tab(s_tab - 1);
            return true;
        case SDL_SCANCODE_E:
        case SDL_SCANCODE_PAGEDOWN:
        case SDL_SCANCODE_TAB:
            switch_tab(s_tab + 1);
            return true;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
        case SDL_SCANCODE_SPACE:
            nav_activate(cpu);
            return true;
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_BACKSPACE:
        case SDL_SCANCODE_F2:
            ingame_options_close(cpu);
            return true;
        default:
            return true;
    }
}

/* ================= Mouse & Direct Touch Interaction ================= */

bool ingame_options_handle_wheel(float dy) {
    if (!s_open || !s_layout_valid) return false;
    float view_h = s_list_rect.y1 - s_list_rect.y0;
    float max_scroll = s_content_h - view_h;
    if (max_scroll < 0.0f) max_scroll = 0.0f;
    s_scroll_target = clampf_opt(s_scroll_target - dy * 14.0f, 0.0f, max_scroll);
    s_scroll_y = s_scroll_target;
    g_rt.frame_dirty = true;
    return true;
}

bool ingame_options_handle_pointer(Cpu *cpu, int ev_type, float norm_x, float norm_y) {
    if (!s_open || !s_layout_valid) return false;

    float vx = s_proj_l + norm_x * (s_proj_r - s_proj_l);
    float vy = s_proj_t + norm_y * (s_proj_b - s_proj_t);

    OptRow rows[MAX_TAB_ROWS];
    int n = build_tab_rows(s_tab, rows, MAX_TAB_ROWS);
    if (n > s_row_count_cached) n = s_row_count_cached;

    if (ev_type == 0) { /* DOWN */
        s_ptr_down = true;
        s_ptr_dragging_slider = false;
        s_ptr_scrolling = false;
        s_ptr_slider_row = -1;
        s_ptr_start_x = vx;
        s_ptr_start_y = vy;
        s_ptr_last_y  = vy;
        s_ptr_scroll_acc = 0.0f;

        /* Check slider grab immediately if inside list clip rect */
        if (pt_in_rect(vx, vy, &s_list_rect)) {
            for (int i = 0; i < n; i++) {
                if (rows[i].kind == ROW_SLIDER && pt_in_rect(vx, vy, &s_row_rects[i])) {
                    /* Grab slider if tapping inside slider track area (right half of row) */
                    OptRect grab = s_slider_rects[i];
                    grab.x0 -= 4.0f; grab.x1 += 4.0f;
                    grab.y0 -= 4.0f; grab.y1 += 4.0f;
                    if (pt_in_rect(vx, vy, &grab)) {
                        s_focus_row = i;
                        s_ptr_dragging_slider = true;
                        s_ptr_slider_row = i;
                        float w = s_slider_rects[i].x1 - s_slider_rects[i].x0;
                        float f = (w > 1.0f) ? ((vx - s_slider_rects[i].x0) / w) : 0.0f;
                        apply_slider_frac(cpu, &rows[i], f);
                        return true;
                    }
                }
            }
        }
        return true;
    }

    if (ev_type == 1) { /* MOVE */
        if (!s_ptr_down) return true;
        if (s_ptr_dragging_slider && s_ptr_slider_row >= 0 && s_ptr_slider_row < n) {
            float w = s_slider_rects[s_ptr_slider_row].x1 - s_slider_rects[s_ptr_slider_row].x0;
            float f = (w > 1.0f) ? ((vx - s_slider_rects[s_ptr_slider_row].x0) / w) : 0.0f;
            apply_slider_frac(cpu, &rows[s_ptr_slider_row], f);
            return true;
        }
        float dy = vy - s_ptr_last_y;
        s_ptr_last_y = vy;
        s_ptr_scroll_acc += fabsf(vy - s_ptr_start_y);
        if (fabsf(vy - s_ptr_start_y) > 4.5f && pt_in_rect(s_ptr_start_x, s_ptr_start_y, &s_list_rect)) {
            s_ptr_scrolling = true;
        }
        if (s_ptr_scrolling) {
            float view_h = s_list_rect.y1 - s_list_rect.y0;
            float max_scroll = s_content_h - view_h;
            if (max_scroll < 0.0f) max_scroll = 0.0f;
            s_scroll_target = clampf_opt(s_scroll_target - dy, 0.0f, max_scroll);
            s_scroll_y = s_scroll_target;
            g_rt.frame_dirty = true;
        }
        return true;
    }

    if (ev_type == 2) { /* UP */
        bool was_drag = s_ptr_dragging_slider || s_ptr_scrolling;
        s_ptr_down = false;
        s_ptr_dragging_slider = false;
        s_ptr_scrolling = false;
        s_ptr_slider_row = -1;
        if (was_drag) return true;

        /* Close button */
        if (pt_in_rect(vx, vy, &s_close_rect)) {
            ingame_options_close(cpu);
            return true;
        }
        /* Click outside panel closes Options cleanly */
        if (!pt_in_rect(vx, vy, &s_panel_rect)) {
            ingame_options_close(cpu);
            return true;
        }
        /* Tab bar clicks */
        for (int t = 0; t < OPT_TAB_COUNT; t++) {
            if (pt_in_rect(vx, vy, &s_tab_rects[t])) {
                switch_tab(t);
                return true;
            }
        }
        /* List row clicks */
        if (pt_in_rect(vx, vy, &s_list_rect)) {
            for (int i = 0; i < n; i++) {
                if (!pt_in_rect(vx, vy, &s_row_rects[i])) continue;
                s_focus_row = i;
                if (rows[i].kind == ROW_SEG2 || rows[i].kind == ROW_SEG3) {
                    int nseg = (rows[i].kind == ROW_SEG2) ? 2 : 3;
                    for (int s = 0; s < nseg; s++) {
                        if (pt_in_rect(vx, vy, &s_seg_rects[i][s])) {
                            apply_seg_pick(&rows[i], s);
                            return true;
                        }
                    }
                    return true;
                }
                if (rows[i].kind == ROW_CHOICE) {
                    float mid_x = (s_row_rects[i].x0 + s_row_rects[i].x1) * 0.5f;
                    /* Tapping the left half of the value pill decrements; right half increments */
                    float val_mid = s_row_rects[i].x0 + (s_row_rects[i].x1 - s_row_rects[i].x0) * 0.72f;
                    int delta = (vx >= mid_x && vx < val_mid) ? -1 : +1;
                    apply_row_delta(cpu, &rows[i], delta);
                    return true;
                }
                if (rows[i].kind == ROW_SLIDER) {
                    float w = s_slider_rects[i].x1 - s_slider_rects[i].x0;
                    float f = (w > 1.0f) ? ((vx - s_slider_rects[i].x0) / w) : 0.0f;
                    apply_slider_frac(cpu, &rows[i], f);
                    return true;
                }
                apply_row_delta(cpu, &rows[i], +1);
                return true;
            }
        }
        return true;
    }

    return true;
}

/* ================= Snakes-Authentic OpenGL Rendering ================= */

void ingame_options_render(int vp_x, int vp_y_gl, int vp_w, int vp_h) {
    if (!s_open || vp_w <= 0 || vp_h <= 0) return;

    float pl, pr, pt, pb;
    gl_ui_begin(vp_x, vp_y_gl, vp_w, vp_h, &pl, &pr, &pt, &pb);
    s_proj_l = pl; s_proj_r = pr; s_proj_t = pt; s_proj_b = pb;

    float vw = pr - pl;
    float vh = pb - pt;
    bool compact = (vw < 215.0f);

    /* Subtle dark scrim over live 3D arena / software frame */
    gl_ui_fill_rect(pl, pt, pr, pb, 0.01f, 0.02f, 0.07f, 0.66f);

    /* Centered Snakes chamfered container panel */
    float panel_w = compact ? (vw - 8.0f) : ((vw - 26.0f < 264.0f) ? (vw - 26.0f) : 264.0f);
    float panel_h = compact ? (vh - 6.0f) : (vh - 10.0f);
    if (panel_h > 202.0f) panel_h = 202.0f;
    float px0 = (pl + pr - panel_w) * 0.5f;
    float py0 = (pt + pb - panel_h) * 0.5f;
    float px1 = px0 + panel_w;
    float py1 = py0 + panel_h;
    s_panel_rect = (OptRect){ px0, py0, px1, py1 };

    /* Panel body (deep cyber navy) + crisp electric cobalt-cyan chamfered octagon border */
    gl_ui_panel(px0, py0, px1, py1, 5.5f,
                0.03f, 0.05f, 0.16f,
                0.02f, 0.02f, 0.09f, 0.93f,
                0.36f, 0.72f, 1.00f, 0.88f, 1.0f);

    /* Header bar */
    float hdr_y0 = py0 + 3.0f;
    float hdr_h  = 15.0f;
    float pad_x  = compact ? 6.0f : 8.5f;

    /* Subtle title accent bar */
    gl_ui_line(px0 + 6.0f, hdr_y0 + hdr_h + 0.5f, px1 - 6.0f, hdr_y0 + hdr_h + 0.5f,
               0.28f, 0.58f, 1.00f, 0.45f, 0.6f);

    gl_ui_text("OPTIONS", px0 + pad_x, hdr_y0, panel_w - pad_x * 2.0f, hdr_h,
               1, 0, 1.05f, 0.96f, 0.99f, 1.00f, 1.0f);

    /* Visual preset live pill on top-left of header (always shows VANILLA / UPGRADED / CUSTOM!) */
    VisualPreset vp_cur = hooks_get_visual_preset();
    const char *vp_badge = (vp_cur == VISUAL_PRESET_VANILLA) ? "VANILLA" :
                           (vp_cur == VISUAL_PRESET_UPGRADED ? "UPGRADED" : "CUSTOM");
    float bdg_w = compact ? 42.0f : 52.0f;
    float bdg_x0 = px0 + pad_x;
    float bdg_y0 = hdr_y0 + 1.8f;
    float bdg_y1 = hdr_y0 + hdr_h - 1.8f;
    float bdg_pad = 3.8f;
    if (vp_cur == VISUAL_PRESET_UPGRADED) {
        gl_ui_hex_bar(bdg_x0, bdg_y0, bdg_x0 + bdg_w, bdg_y1, 3.0f,
                      0.07f, 0.30f, 0.46f, 0.04f, 0.16f, 0.30f, 0.92f,
                      0.32f, 0.94f, 1.00f, 0.90f, 0.7f, false);
        gl_ui_text(vp_badge, bdg_x0 + bdg_pad, bdg_y0, bdg_w - bdg_pad * 2.0f, bdg_y1 - bdg_y0,
                   1, 0, 0.64f, 0.55f, 0.98f, 1.00f, 1.0f);
    } else if (vp_cur == VISUAL_PRESET_VANILLA) {
        gl_ui_hex_bar(bdg_x0, bdg_y0, bdg_x0 + bdg_w, bdg_y1, 3.0f,
                      0.26f, 0.20f, 0.08f, 0.14f, 0.10f, 0.04f, 0.92f,
                      0.96f, 0.76f, 0.34f, 0.90f, 0.7f, false);
        gl_ui_text(vp_badge, bdg_x0 + bdg_pad, bdg_y0, bdg_w - bdg_pad * 2.0f, bdg_y1 - bdg_y0,
                   1, 0, 0.64f, 1.00f, 0.86f, 0.48f, 1.0f);
    } else {
        gl_ui_hex_bar(bdg_x0, bdg_y0, bdg_x0 + bdg_w, bdg_y1, 3.0f,
                      0.14f, 0.14f, 0.34f, 0.08f, 0.08f, 0.22f, 0.92f,
                      0.64f, 0.72f, 1.00f, 0.80f, 0.7f, false);
        gl_ui_text(vp_badge, bdg_x0 + bdg_pad, bdg_y0, bdg_w - bdg_pad * 2.0f, bdg_y1 - bdg_y0,
                   1, 0, 0.64f, 0.82f, 0.88f, 1.00f, 1.0f);
    }

    /* Close / Done pointed-hex button on top-right */
    float cls_w = compact ? 32.0f : 38.0f;
    s_close_rect = (OptRect){ px1 - pad_x - cls_w, bdg_y0, px1 - pad_x, bdg_y1 };
    gl_ui_hex_bar(s_close_rect.x0, s_close_rect.y0, s_close_rect.x1, s_close_rect.y1, 3.0f,
                  0.16f, 0.18f, 0.46f, 0.08f, 0.10f, 0.28f, 0.95f,
                  0.58f, 0.78f, 1.00f, 0.85f, 0.7f, false);
    gl_ui_text("DONE", s_close_rect.x0 + 3.5f, s_close_rect.y0, cls_w - 7.0f, s_close_rect.y1 - s_close_rect.y0,
               1, 0, 0.66f, 0.92f, 0.97f, 1.00f, 1.0f);

    /* Tab Bar (pointed-hex tabs!) */
    float tab_y0 = hdr_y0 + hdr_h + 3.0f;
    float tab_h  = 14.0f;
    float tab_gap = 2.2f;
    float tabs_total_w = panel_w - pad_x * 2.0f;
    float tab_w = (tabs_total_w - tab_gap * (float)(OPT_TAB_COUNT - 1)) / (float)OPT_TAB_COUNT;
    float tab_pad = compact ? 3.8f : 4.5f;
    bool tab_bar_focused = (s_focus_row < 0);

    for (int t = 0; t < OPT_TAB_COUNT; t++) {
        float tx0 = px0 + pad_x + (float)t * (tab_w + tab_gap);
        float tx1 = tx0 + tab_w;
        s_tab_rects[t] = (OptRect){ tx0, tab_y0, tx1, tab_y0 + tab_h };
        bool active = (t == s_tab);
        if (active) {
            float br_r = tab_bar_focused ? 0.40f : 0.48f;
            float br_g = tab_bar_focused ? 1.00f : 0.84f;
            float br_b = 1.00f;
            gl_ui_hex_bar(tx0, tab_y0, tx1, tab_y0 + tab_h, 3.2f,
                          0.16f, 0.34f, 0.84f, 0.08f, 0.16f, 0.52f, 0.98f,
                          br_r, br_g, br_b, 1.0f, tab_bar_focused ? 1.15f : 0.85f, false);
            gl_ui_text(tab_title(t), tx0 + tab_pad, tab_y0, tab_w - tab_pad * 2.0f, tab_h,
                       1, 0, compact ? 0.62f : 0.74f, 1.00f, 1.00f, 1.00f, 1.0f);
        } else {
            gl_ui_hex_bar(tx0, tab_y0, tx1, tab_y0 + tab_h, 3.2f,
                          0.07f, 0.09f, 0.24f, 0.04f, 0.05f, 0.15f, 0.90f,
                          0.30f, 0.40f, 0.70f, 0.55f, 0.6f, false);
            gl_ui_text(tab_title(t), tx0 + tab_pad, tab_y0, tab_w - tab_pad * 2.0f, tab_h,
                       0, 0, compact ? 0.60f : 0.72f, 0.68f, 0.76f, 0.94f, 0.95f);
        }
    }

    /* Footer hint strip */
    float foot_h  = 12.5f;
    float foot_y0 = py1 - foot_h - 2.0f;
    gl_ui_line(px0 + 6.0f, foot_y0 - 1.0f, px1 - 6.0f, foot_y0 - 1.0f,
               0.25f, 0.50f, 0.95f, 0.38f, 0.55f);
    gl_ui_text(get_footer_hint(), px0 + pad_x, foot_y0, panel_w - pad_x * 2.0f, foot_h,
               0, 0, compact ? 0.56f : 0.66f, 0.68f, 0.82f, 0.98f, 0.95f);

    /* Scrollable rows viewport */
    float list_y0 = tab_y0 + tab_h + 4.0f;
    float list_y1 = foot_y0 - 3.0f;
    s_list_rect = (OptRect){ px0 + pad_x, list_y0, px1 - pad_x, list_y1 };

    OptRow rows[MAX_TAB_ROWS];
    int n = build_tab_rows(s_tab, rows, MAX_TAB_ROWS);
    s_row_count_cached = n;
    if (s_focus_row >= n) s_focus_row = n - 1;

    float gap = 2.6f;
    float total_h = 0.0f;
    for (int i = 0; i < n; i++) total_h += row_height_for(&rows[i], compact) + gap;
    if (total_h > gap) total_h -= gap;
    s_content_h = total_h;

    float view_h = list_y1 - list_y0;
    float max_scroll = total_h - view_h;
    if (max_scroll < 0.0f) max_scroll = 0.0f;
    s_scroll_target = clampf_opt(s_scroll_target, 0.0f, max_scroll);
    s_scroll_y = s_scroll_target;

    float sb_reserve = (max_scroll > 0.5f) ? 4.5f : 0.0f;
    float row_x0 = s_list_rect.x0;
    float row_x1 = s_list_rect.x1 - sb_reserve;
    float row_w  = row_x1 - row_x0;

    gl_ui_set_scissor(true, s_list_rect.x0 - 1.0f, s_list_rect.y0, s_list_rect.x1 + 1.0f, s_list_rect.y1);

    float cur_y = list_y0 - s_scroll_y;
    for (int i = 0; i < n; i++) {
        const OptRow *row = &rows[i];
        float rh = row_height_for(row, compact);
        float ry0 = cur_y;
        float ry1 = cur_y + rh;
        cur_y += rh + gap;

        s_row_rects[i] = (OptRect){ row_x0, ry0, row_x1, ry1 };
        memset(s_seg_rects[i], 0, sizeof(s_seg_rects[i]));
        s_slider_rects[i] = (OptRect){ 0, 0, 0, 0 };

        if (ry1 < list_y0 - 2.0f || ry0 > list_y1 + 2.0f) continue;

        bool focused = (s_focus_row == i);
        char val_str[48];
        int seg_active = -1;
        float slider_frac = 0.0f;
        format_row_value(row, val_str, sizeof(val_str), &seg_active, &slider_frac);

        if (row->kind == ROW_SEG2 || row->kind == ROW_SEG3) {
            /* Prominent Preset Bar with header label + segmented pointed-hex buttons */
            float lbl_h = 8.5f;
            float seg_y0 = ry0 + lbl_h + 1.2f;
            float seg_y1 = ry1;
            float seg_h  = seg_y1 - seg_y0;

            gl_ui_text(row->label, row_x0 + 3.0f, ry0, row_w * 0.65f, lbl_h,
                       1, 1, compact ? 0.66f : 0.76f,
                       focused ? 0.55f : 0.72f, focused ? 0.96f : 0.82f, 1.00f, 1.0f);
            gl_ui_text(val_str, row_x0 + row_w * 0.55f, ry0, row_w * 0.45f - 3.0f, lbl_h,
                       1, 2, compact ? 0.64f : 0.74f,
                       seg_active == 1 ? 0.45f : (seg_active == 0 ? 1.00f : 0.82f),
                       seg_active == 1 ? 0.96f : (seg_active == 0 ? 0.84f : 0.88f),
                       seg_active == 1 ? 1.00f : (seg_active == 0 ? 0.44f : 1.00f), 1.0f);

            int nseg = (row->kind == ROW_SEG2) ? 2 : 3;
            float sgap = 3.5f;
            float sw = (row_w - sgap * (float)(nseg - 1)) / (float)nseg;
            for (int s = 0; s < nseg; s++) {
                float sx0 = row_x0 + (float)s * (sw + sgap);
                float sx1 = sx0 + sw;
                s_seg_rects[i][s] = (OptRect){ sx0, seg_y0, sx1, seg_y1 };
                bool is_on = (seg_active == s);
                if (is_on) {
                    bool is_vanilla = (row->id == ITEM_VIS_PRESET && s == 0);
                    if (is_vanilla) {
                        gl_ui_hex_bar(sx0, seg_y0, sx1, seg_y1, 4.0f,
                                      0.56f, 0.38f, 0.10f, 0.32f, 0.20f, 0.05f, 0.98f,
                                      1.00f, 0.82f, 0.38f, 1.0f, focused ? 1.25f : 0.95f, false);
                    } else {
                        gl_ui_hex_bar(sx0, seg_y0, sx1, seg_y1, 4.0f,
                                      0.12f, 0.46f, 0.88f, 0.06f, 0.24f, 0.56f, 0.98f,
                                      0.38f, 0.96f, 1.00f, 1.0f, focused ? 1.25f : 0.95f, false);
                    }
                    gl_ui_text(row->seg_labels[s], sx0, seg_y0, sw, seg_h,
                               1, 0, compact ? 0.72f : 0.84f, 1.00f, 1.00f, 1.00f, 1.0f);
                } else {
                    gl_ui_hex_bar(sx0, seg_y0, sx1, seg_y1, 4.0f,
                                  0.08f, 0.10f, 0.28f, 0.04f, 0.06f, 0.17f, 0.92f,
                                  focused ? 0.48f : 0.32f, focused ? 0.68f : 0.42f, 0.88f, 0.75f, 0.7f, false);
                    gl_ui_text(row->seg_labels[s], sx0, seg_y0, sw, seg_h,
                               0, 0, compact ? 0.68f : 0.80f, 0.74f, 0.82f, 0.96f, 0.95f);
                }
            }
        } else if (row->kind == ROW_ACTION) {
            /* Authentic Snakes pointed-hexagon full-width action bar with side rails */
            if (focused) {
                gl_ui_hex_bar(row_x0 + 4.0f, ry0, row_x1 - 4.0f, ry1, 5.0f,
                              0.18f, 0.36f, 0.88f, 0.10f, 0.18f, 0.54f, 0.98f,
                              0.44f, 0.96f, 1.00f, 1.0f, 1.05f, true);
            } else {
                gl_ui_hex_bar(row_x0 + 4.0f, ry0, row_x1 - 4.0f, ry1, 5.0f,
                              0.09f, 0.11f, 0.32f, 0.05f, 0.07f, 0.20f, 0.94f,
                              0.36f, 0.48f, 0.84f, 0.72f, 0.70f, true);
            }
            gl_ui_text(row->label, row_x0 + 8.0f, ry0, row_w - 16.0f, rh,
                       1, 0, compact ? 0.72f : 0.82f,
                       1.0f, 1.0f, 1.0f, 1.0f);
        } else {
            /* Standard Toggle / Choice / Slider pointed-hex row */
            if (focused) {
                gl_ui_hex_bar(row_x0, ry0, row_x1, ry1, 4.0f,
                              0.14f, 0.28f, 0.76f, 0.08f, 0.15f, 0.48f, 0.96f,
                              0.42f, 0.94f, 1.00f, 1.0f, 1.05f, false);
            } else {
                gl_ui_hex_bar(row_x0, ry0, row_x1, ry1, 4.0f,
                              0.07f, 0.09f, 0.25f, 0.04f, 0.05f, 0.16f, 0.88f,
                              0.26f, 0.36f, 0.68f, 0.55f, 0.60f, false);
            }

            float lbl_w = row_w * (row->kind == ROW_SLIDER ? 0.46f : 0.56f);
            gl_ui_text(row->label, row_x0 + 6.0f, ry0, lbl_w - 6.0f, rh,
                       focused ? 1 : 0, 1, compact ? 0.70f : 0.80f,
                       focused ? 1.00f : 0.88f, focused ? 1.00f : 0.92f, 1.00f, 1.0f);

            if (row->kind == ROW_TOGGLE) {
                bool on = row_is_bool_on(row);
                float pill_w = compact ? 52.0f : 66.0f;
                float px_r   = row_x1 - 5.5f;
                float px_l   = px_r - pill_w;
                float py_t   = ry0 + 2.3f;
                float py_b   = ry1 - 2.3f;
                if (on) {
                    gl_ui_hex_bar(px_l, py_t, px_r, py_b, 3.0f,
                                  0.08f, 0.46f, 0.64f, 0.05f, 0.26f, 0.42f, 0.96f,
                                  0.36f, 0.98f, 0.94f, 0.95f, 0.75f, false);
                    gl_ui_text(val_str, px_l + 4.0f, py_t, pill_w - 8.0f, py_b - py_t,
                               1, 0, compact ? 0.66f : 0.74f, 0.88f, 1.00f, 0.98f, 1.0f);
                } else {
                    gl_ui_hex_bar(px_l, py_t, px_r, py_b, 3.0f,
                                  0.09f, 0.10f, 0.20f, 0.05f, 0.06f, 0.13f, 0.92f,
                                  0.36f, 0.42f, 0.60f, 0.65f, 0.65f, false);
                    gl_ui_text(val_str, px_l + 4.0f, py_t, pill_w - 8.0f, py_b - py_t,
                               0, 0, compact ? 0.62f : 0.72f, 0.68f, 0.74f, 0.86f, 0.95f);
                }
            } else if (row->kind == ROW_CHOICE) {
                float pill_w = compact ? 60.0f : 78.0f;
                float px_r   = row_x1 - 5.5f;
                float px_l   = px_r - pill_w;
                float py_t   = ry0 + 2.3f;
                float py_b   = ry1 - 2.3f;
                gl_ui_hex_bar(px_l, py_t, px_r, py_b, 3.0f,
                              0.10f, 0.22f, 0.56f, 0.06f, 0.12f, 0.36f, 0.95f,
                              0.46f, 0.84f, 1.00f, 0.85f, 0.70f, false);
                char decorated[64];
                snprintf(decorated, sizeof(decorated), "< %s >", val_str);
                gl_ui_text(decorated, px_l + 4.2f, py_t, pill_w - 8.4f, py_b - py_t,
                           1, 0, compact ? 0.64f : 0.74f, 0.92f, 0.98f, 1.00f, 1.0f);
            } else if (row->kind == ROW_SLIDER) {
                float val_w   = compact ? 25.0f : 31.0f;
                float trk_x1  = row_x1 - val_w - 6.0f;
                float trk_x0  = row_x0 + lbl_w + 2.0f;
                float trk_cy  = (ry0 + ry1) * 0.5f;
                float trk_y0  = trk_cy - 2.2f;
                float trk_y1  = trk_cy + 2.2f;
                s_slider_rects[i] = (OptRect){ trk_x0, ry0 + 1.0f, trk_x1, ry1 - 1.0f };

                /* Track background */
                gl_ui_fill_rect(trk_x0, trk_y0, trk_x1, trk_y1, 0.03f, 0.05f, 0.14f, 0.95f);
                /* Filled neon bar */
                float fill_x1 = trk_x0 + (trk_x1 - trk_x0) * clampf_opt(slider_frac, 0.0f, 1.0f);
                if (fill_x1 > trk_x0 + 0.5f) {
                    gl_ui_fill_rect(trk_x0, trk_y0, fill_x1, trk_y1, 0.18f, 0.86f, 0.96f, 0.96f);
                }
                /* Track outline */
                gl_ui_line(trk_x0, trk_y0, trk_x1, trk_y0, 0.40f, 0.72f, 1.00f, 0.75f, 0.55f);
                gl_ui_line(trk_x0, trk_y1, trk_x1, trk_y1, 0.40f, 0.72f, 1.00f, 0.75f, 0.55f);
                /* Diamond thumb knob */
                float kn = focused ? 3.5f : 2.9f;
                gl_ui_hex_bar(fill_x1 - kn, trk_cy - kn, fill_x1 + kn, trk_cy + kn, kn * 0.7f,
                              0.65f, 0.98f, 1.00f, 0.25f, 0.75f, 1.00f, 1.0f,
                              1.00f, 1.00f, 1.00f, 0.95f, 0.65f, false);

                /* Value readout */
                gl_ui_text(val_str, trk_x1 + 2.0f, ry0, val_w + 1.0f, rh,
                           1, 2, compact ? 0.64f : 0.74f, 0.78f, 0.96f, 1.00f, 1.0f);
            }
        }
    }

    gl_ui_set_scissor(false, 0, 0, 0, 0);

    /* Scrollbar track & thumb when tab overflows */
    if (max_scroll > 0.5f) {
        float sb_x0 = s_list_rect.x1 - 2.6f;
        float sb_x1 = s_list_rect.x1 - 0.6f;
        gl_ui_fill_rect(sb_x0, list_y0, sb_x1, list_y1, 0.14f, 0.20f, 0.44f, 0.50f);
        float thumb_h = view_h * (view_h / (total_h > 1.0f ? total_h : 1.0f));
        if (thumb_h < 14.0f) thumb_h = 14.0f;
        if (thumb_h > view_h) thumb_h = view_h;
        float frac = s_scroll_y / max_scroll;
        float ty0 = list_y0 + frac * (view_h - thumb_h);
        gl_ui_fill_rect(sb_x0, ty0, sb_x1, ty0 + thumb_h, 0.36f, 0.88f, 1.00f, 0.92f);
    }

    s_layout_valid = true;
    gl_ui_end();
}
