/*
 * Native Snakes CMenuPage Port Options & Direct Touch/Mouse Menu Input
 *
 * Uses Snakes' own Symbian UI widget classes (CLabelWidget, CMenuButton,
 * CMenuSelector, CSliderWidget, CMenuPage) inside the real CMenuSystem
 * hierarchy so visuals, animations, rails, pulse highlights, selector arrows,
 * gradient sliders, and SFX are 1:1 authentic in both Upgraded HD and Vanilla
 * 176x208 software modes.
 */
#include "menu_port_options.h"
#include "../game/ui.h"
#include "../game/engine.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/i18n.h"
#include "../runtime/interp.h"
#include "../audio/audio_hq.h"
#include "../renderer/gl_renderer.h"
#include "../platform/android_bridge.h"
#include "../platform/pc_send_game.h"
#include "../net/lan_comms.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Symbian / Guest Call Targets ================= */
#define IMP_VEC_NEW_L                0x10092E3Cu
#define IMP_CBASE_NEW_L              0x1009317Cu

#define FN_ENGINE_LOAD_SETTINGS_TRAP 0x10020660u
#define FN_ENGINE_SAVE_SETTINGS_L    0x10020948u
#define FN_ENGINE_OPEN_PAUSE_MENU    0x100212A4u
#define FN_ENGINE_REQUEST_PAUSE      0x1002145Cu
#define FN_ENGINE_ON_FOCUS_LOST      0x100215A8u
#define FN_MENU_PUSH_PAGE            0x100500B8u
#define FN_MENU_FIND_PAGE            0x100501E8u
#define FN_MENU_POP_PAGE             0x1005021Cu
#define FN_MENU_REFRESH              0x10050364u
#define FN_MENU_IS_ACTIVE            0x10050390u
#define FN_MENU_SET_FOCUSED_WIDGET   0x10050734u
#define FN_MENU_GET_TOP_PAGE         0x100507B4u
#define FN_MENU_HANDLE_KEY           0x10050800u
#define FN_PAGE_FIND_ITEM            0x10052878u
#define FN_SLIDER_SET_VALUE          0x10066738u
#define FN_SLIDER_GET_VALUE          0x100667ECu
#define FN_LOC_GET_STR               0x1008D7F4u

/* Widget Vtables (for direct touch/mouse dispatch across all Snakes pages) */
#define VTBL_SPRITE_DATE_EDIT        0x1009B214u
#define VTBL_SPRITE_EDIT             0x1009B270u
#define VTBL_KEYBIND                 0x1009B2F0u
#define VTBL_LISTBOX                 0x1009B6BCu
#define VTBL_HILITE_BTN              0x1009B8A0u
#define VTBL_SELECTOR                0x1009BA14u
#define VTBL_SIDETAB_BTN             0x1009BAB4u
#define VTBL_SIDETAB_SEL             0x1009BD40u
#define VTBL_BUTTON                  0x1009C2B8u
#define VTBL_SLIDER                  0x1009C3A0u

/* Original Localized String Resource IDs (apps/6r45_1/6r45_1.r01..r05) */
#define LOC_MP_TITLE                 0x5DED8016u
#define LOC_JOIN_GAME                0x5DED8033u
#define LOC_HOST_GAME                0x5DED8034u
#define LOC_OPTIONS                  0x5DED803Eu
#define LOC_SEND_GAME                0x5DED803Fu
#define LOC_CONTROLS                 0x5DED8040u
#define LOC_SOUND                    0x5DED8041u
#define LOC_LANGUAGE                 0x5DED8042u
#define LOC_LANG_TITLE               0x5DED8057u
#define LOC_LANG_EN                  0x5DED8059u
#define LOC_LANG_FR                  0x5DED805Au
#define LOC_LANG_IT                  0x5DED805Bu
#define LOC_LANG_DE                  0x5DED805Cu
#define LOC_LANG_ES                  0x5DED805Du
#define LOC_SOUND_TITLE              0x5DED805Eu
#define LOC_SOUNDS                   0x5DED8060u
#define LOC_MUSIC                    0x5DED8061u
#define LOC_VOLUME                   0x5DED8062u
#define LOC_OK                       0x5DED8063u
#define LOC_SETTINGS_TITLE           0x5DED81F8u
#define LOC_BACK                     0x5DED81FCu
#define LOC_YES                      0x5DED81FDu
#define LOC_NO                       0x5DED81FEu
#define LOC_BLUETOOTH                0x5DED8258u

/* Port Widget IDs (0x0210..0x026F) */
#define ITEM_VIS_PRESET              0x0210u
#define ITEM_VIS_RENDERER            0x0211u
#define ITEM_VIS_ASPECT              0x0212u
#define ITEM_VIS_MOTION              0x0213u
#define ITEM_VIS_SKIP_INTRO          0x0214u
#define ITEM_VIS_HD_EFFECTS          0x0215u

#define ITEM_HD_LIGHTING             0x0216u
#define ITEM_HD_BLOOM                0x0217u
#define ITEM_HD_FOG                  0x0218u
#define ITEM_HD_MSAA                 0x0219u
#define ITEM_HD_SPRITES              0x021Au
#define ITEM_HD_FONT                 0x021Bu
#define ITEM_HD_FPS                  0x021Cu

#define ITEM_CTRL_PRESET             0x0230u
#define ITEM_CTRL_STEER              0x0231u
#define ITEM_CTRL_LOW_LAT            0x0232u
#define ITEM_CTRL_TUNING             0x0233u
#define ITEM_CTRL_KEYBINDS           0x0234u

#define ITEM_TUNE_TAP_LATCH          0x0235u
#define ITEM_TUNE_TURN_QUEUE         0x0236u
#define ITEM_TUNE_SNAP               0x0237u
#define ITEM_TUNE_CAM                0x0238u
#define ITEM_TUNE_GRACE              0x0239u

#define ITEM_TOUCH_MODE              0x0240u
#define ITEM_TOUCH_LAYOUT            0x0241u
#define ITEM_TOUCH_WIDE_LR           0x0242u
#define ITEM_TOUCH_HAPTICS           0x0243u
#define ITEM_TOUCH_DECK_STYLE        0x0244u

#define ITEM_DECK_EXTRA_KEYS         0x0245u
#define ITEM_DECK_MIRROR             0x0246u
#define ITEM_DECK_SIZE               0x0247u
#define ITEM_DECK_ALPHA              0x0248u

#define ITEM_FILES_EXPORT_SAVES      0x0251u
#define ITEM_FILES_IMPORT_SAVES      0x0252u
#define ITEM_FILES_IMPORT_PKG        0x0253u
#define ITEM_FILES_IMPORT_FOLDER     0x0254u
#define ITEM_FILES_REMOVE            0x0255u
#define ITEM_FILES_REMOVE_YES        0x0256u
#define ITEM_FILES_REMOVE_NO         0x0257u

#define ITEM_MP_NAME                 0x0260u
#define ITEM_MP_DIRECT_IP            0x0261u
#define ITEM_MP_PORT                 0x0262u

#define ITEM_SEND_PROGBAR            0x0270u
#define ITEM_SEND_SHARE              0x0271u
#define ITEM_SEND_SAVE               0x0272u
#define ITEM_SEND_ALT                0x0273u

/* ================= Symbian Guest EBufC String Pool ================= */
/* Symbian TDesC16 EBufC (type 0): uint32_t len; uint16_t utf16[len+1]; */
enum {
    STR_VISUALS = 0,
    STR_CONTROLS,
    STR_TOUCH,
    STR_GAME_FILES,
    STR_HD_EFFECTS,
    STR_TUNING,
    STR_CONTROL_TUNING,
    STR_DECK_STYLE,
    STR_EXPORT_SAVES,
    STR_IMPORT_SAVES,
    STR_IMPORT_PKG,
    STR_IMPORT_FOLDER,
    STR_REMOVE_FILES,
    STR_REMOVE_TITLE,
    STR_REMOVE_SUB,
    STR_LAN_SETUP,
    STR_LAN_MP_TITLE,
    STR_SEND_SUB,
    STR_SEND_SHARE_APK,
    STR_SEND_SAVE_ZIP,
    STR_LANG_RU,

    /* Dynamic Sound page selectors */
    STR_DYN_HD_AUDIO,
    STR_DYN_REVERB,

    /* Dynamic Visuals page selectors */
    STR_DYN_VIS_PRESET,
    STR_DYN_RENDERER,
    STR_DYN_ASPECT,
    STR_DYN_MOTION,
    STR_DYN_SKIP_INTRO,

    /* Dynamic HD Effects selectors */
    STR_DYN_LIGHTING,
    STR_DYN_BLOOM,
    STR_DYN_FOG,
    STR_DYN_MSAA,
    STR_DYN_SPRITES,
    STR_DYN_HD_FONT,
    STR_DYN_FPS_HUD,

    /* Dynamic Controls & Tuning */
    STR_DYN_CTRL_PRESET,
    STR_DYN_STEER,
    STR_DYN_LOW_LAT,
    STR_DYN_TAP_LATCH,
    STR_DYN_TURN_QUEUE,
    STR_DYN_SNAP,
    STR_DYN_CAM,
    STR_DYN_GRACE,

    /* Dynamic Touch & Deck Style */
    STR_DYN_TOUCH_MODE,
    STR_DYN_TOUCH_LAYOUT,
    STR_DYN_WIDE_LR,
    STR_DYN_HAPTICS,
    STR_DYN_EXTRA_KEYS,
    STR_DYN_LEFT_HAND,
    STR_DYN_DECK_SIZE,
    STR_DYN_DECK_ALPHA,

    /* Dynamic Game Files status line */
    STR_DYN_FILES_STATUS,

    /* Dynamic LAN Multiplayer labels */
    STR_DYN_MP_LOCAL_IP,
    STR_DYN_MP_NAME,
    STR_DYN_MP_DIRECT_IP,
    STR_DYN_MP_PORT,

    /* Dynamic Send Game labels */
    STR_DYN_SEND_SUB,
    STR_DYN_SEND_STATUS,
    STR_DYN_SEND_PRIMARY,
    STR_DYN_SEND_ALT,

    STR_SLOT_COUNT
};

#define STR_SLOT_CHARS 64u
#define STR_SLOT_BYTES (4u + STR_SLOT_CHARS * 2u) /* 132 bytes per EBufC */

/* ================= Module State ================= */
static uint32_t s_str_pool_va        = 0;
static uint32_t s_eng_va             = 0;
static uint32_t s_files_status_lbl   = 0;
static uint32_t s_send_sub_lbl       = 0;
static uint32_t s_send_status_lbl    = 0;
static uint32_t s_send_progbar       = 0;
static int      s_last_i18n_lang     = 0;
static bool     s_force_enable       = false;
static bool     s_cfg_changed        = false;
static AndroidTouchConfig s_touch_cfg;

/* Direct Touch / Mouse tracking state */
static uint32_t s_ptr_page           = 0;
static uint32_t s_ptr_item           = 0;
static uint32_t s_ptr_slider         = 0;
static uint32_t s_ptr_empty_page     = 0;
static bool     s_ptr_splash_down    = false;

/* ================= Guest Call Helpers ================= */
static inline uint32_t gcall1(Cpu *cpu, uint32_t fn, uint32_t a0) {
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    cpu->r[0] = a0;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, fn);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, s, sizeof(s));
    return ret;
}

static inline uint32_t gcall2(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1) {
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    cpu->r[0] = a0;
    cpu->r[1] = a1;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, fn);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, s, sizeof(s));
    return ret;
}

static inline uint32_t gcall3(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2) {
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    cpu->r[0] = a0;
    cpu->r[1] = a1;
    cpu->r[2] = a2;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, fn);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, s, sizeof(s));
    return ret;
}

static inline uint32_t gcall4(Cpu *cpu, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    cpu->r[0] = a0;
    cpu->r[1] = a1;
    cpu->r[2] = a2;
    cpu->r[3] = a3;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, fn);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, s, sizeof(s));
    return ret;
}

static inline uint32_t vcall0(Cpu *cpu, uint32_t obj, uint32_t voff) {
    return gcall1(cpu, mem_r32(mem_r32(obj) + voff), obj);
}

static inline uint32_t vcall2(Cpu *cpu, uint32_t obj, uint32_t voff, uint32_t a1, uint32_t a2) {
    return gcall3(cpu, mem_r32(mem_r32(obj) + voff), obj, a1, a2);
}

static inline int32_t fx12_trunc(int32_t v) {
    if (v < 0) return ((v - 1) >> 12) + 1;
    return v >> 12;
}

static inline int clamp_i(int v, int lo, int hi) {
    return (v < lo) ? lo : (v > hi ? hi : v);
}

/* ================= EBufC String Pool Management ================= */
static void ensure_str_pool(void) {
    if (s_str_pool_va != 0) return;
    s_str_pool_va = guest_alloc_zero((uint32_t)STR_SLOT_COUNT * STR_SLOT_BYTES);
}

static uint32_t str_slot_va(int slot) {
    ensure_str_pool();
    return s_str_pool_va + (uint32_t)slot * STR_SLOT_BYTES;
}

static void str_slot_set(int slot, const char *utf8) {
    uint32_t va = str_slot_va(slot);
    if (va == 0 || !utf8) return;
    uint16_t tmp[STR_SLOT_CHARS];
    uint32_t len = (uint32_t)i18n_utf8_to_u16(utf8, tmp, STR_SLOT_CHARS - 1u);
    for (uint32_t i = 0; i < len; i++) {
        mem_w16(va + 4u + i * 2u, tmp[i]);
    }
    mem_w16(va + 4u + len * 2u, 0);
    mem_w32(va, len); /* EBufC type=0, length=len */
}

static void init_static_strings(void) {
    str_slot_set(STR_VISUALS,        i18n_ui("visuals"));
    str_slot_set(STR_CONTROLS,       i18n_ui("controls"));
    str_slot_set(STR_TOUCH,          i18n_ui("touch"));
    str_slot_set(STR_GAME_FILES,     i18n_ui("game_files"));
    str_slot_set(STR_HD_EFFECTS,     i18n_ui("hd_effects"));
    str_slot_set(STR_TUNING,         i18n_ui("tuning"));
    str_slot_set(STR_CONTROL_TUNING, i18n_ui("control_tuning"));
    str_slot_set(STR_DECK_STYLE,     i18n_ui("deck_style"));
    str_slot_set(STR_EXPORT_SAVES,   i18n_ui("export_saves"));
    str_slot_set(STR_IMPORT_SAVES,   i18n_ui("import_saves"));
    str_slot_set(STR_IMPORT_PKG,     i18n_ui("import_pkg"));
    str_slot_set(STR_IMPORT_FOLDER,  i18n_ui("import_folder"));
    str_slot_set(STR_REMOVE_FILES,   i18n_ui("remove_files"));
    str_slot_set(STR_REMOVE_TITLE,   i18n_ui("remove_title"));
    str_slot_set(STR_REMOVE_SUB,     i18n_ui("remove_sub"));
    str_slot_set(STR_LAN_SETUP,      i18n_ui("lan_setup"));
    str_slot_set(STR_LAN_MP_TITLE,   i18n_ui("lan_mp_title"));
    str_slot_set(STR_SEND_SUB,       i18n_ui("send_sub"));
    str_slot_set(STR_SEND_SHARE_APK, i18n_ui("send_share_apk"));
    str_slot_set(STR_SEND_SAVE_ZIP,  i18n_ui("send_pc_save_zip"));
    str_slot_set(STR_LANG_RU,        i18n_lang_name(I18N_LANG_RU));
    s_last_i18n_lang = i18n_get_lang();
}

/* ================= Native Widget Builders (1:1 Symbian) ================= */
static uint32_t get_loc_str(Cpu *cpu, uint32_t menu_sys, uint32_t loc_id) {
    return gcall2(cpu, FN_LOC_GET_STR, mem_r32(menu_sys + 0x28Cu), loc_id);
}

static uint32_t make_label_colored(Cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h,
                                   uint32_t str_va, uint32_t rgb444) {
    uint32_t obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x144u);
    if (obj == 0) return 0;
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x18u;
    mem_w32(cpu->r[13] + 0x00u, (uint32_t)h);
    mem_w32(cpu->r[13] + 0x04u, str_va);
    mem_w32(cpu->r[13] + 0x08u, 0x1000u); /* scale 1.0 */
    mem_w32(cpu->r[13] + 0x0Cu, rgb444);
    mem_w32(cpu->r[13] + 0x10u, 1u);      /* center align */
    mem_w32(cpu->r[13] + 0x14u, 0u);
    cpu->r[0] = obj;
    cpu->r[1] = (uint32_t)x;
    cpu->r[2] = (uint32_t)y;
    cpu->r[3] = (uint32_t)w;
    decomp_label_ctor1(cpu);
    obj = cpu->r[0];
    cpu->r[13] = sp_save;
    memcpy(cpu->r, s, sizeof(s));
    return obj;
}

static uint32_t make_label(Cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t str_va) {
    return make_label_colored(cpu, x, y, w, h, str_va, 0x0FFFu);
}

static uint32_t make_button(Cpu *cpu, uint32_t id, int32_t x, int32_t y, int32_t w, int32_t h,
                            uint32_t str_va) {
    uint32_t obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x13Cu);
    if (obj == 0) return 0;
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x10u;
    mem_w32(cpu->r[13] + 0x0u, (uint32_t)w);
    mem_w32(cpu->r[13] + 0x4u, (uint32_t)h);
    mem_w32(cpu->r[13] + 0x8u, str_va);
    mem_w32(cpu->r[13] + 0xCu, 1u);
    cpu->r[0] = obj;
    cpu->r[1] = id;
    cpu->r[2] = (uint32_t)x;
    cpu->r[3] = (uint32_t)y;
    decomp_button_ctor_des(cpu);
    obj = cpu->r[0];
    cpu->r[13] = sp_save;
    memcpy(cpu->r, s, sizeof(s));
    return obj;
}

static uint32_t make_selector(Cpu *cpu, uint32_t id, int32_t x, int32_t y, int32_t w, int32_t h,
                              uint32_t str_va) {
    uint32_t obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x144u);
    if (obj == 0) return 0;
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x10u;
    mem_w32(cpu->r[13] + 0x0u, (uint32_t)w);
    mem_w32(cpu->r[13] + 0x4u, (uint32_t)h);
    mem_w32(cpu->r[13] + 0x8u, str_va);
    mem_w32(cpu->r[13] + 0xCu, 1u);
    cpu->r[0] = obj;
    cpu->r[1] = id;
    cpu->r[2] = (uint32_t)x;
    cpu->r[3] = (uint32_t)y;
    decomp_button_ctor_des(cpu);
    cpu->r[13] = sp_save;
    mem_w32(obj, VTBL_SELECTOR);
    mem_w32(obj + 0x13Cu, 0u);
    mem_w8(obj + 0x140u, 0u); /* single-step per press, matches 0x442 */
    memcpy(cpu->r, s, sizeof(s));
    return obj;
}

static uint32_t make_slider(Cpu *cpu, uint32_t menu_sys, uint32_t id,
                            int32_t x, int32_t y, int32_t w, int32_t h,
                            uint32_t str_va, uint32_t min_fp, uint32_t max_fp, uint32_t step_fp) {
    uint32_t obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x158u);
    if (obj == 0) return 0;
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x20u;
    mem_w32(cpu->r[13] + 0x00u, step_fp);
    mem_w32(cpu->r[13] + 0x04u, (uint32_t)x);
    mem_w32(cpu->r[13] + 0x08u, (uint32_t)y);
    mem_w32(cpu->r[13] + 0x0Cu, (uint32_t)w);
    mem_w32(cpu->r[13] + 0x10u, (uint32_t)h);
    mem_w32(cpu->r[13] + 0x14u, str_va);
    mem_w32(cpu->r[13] + 0x18u, mem_r32(menu_sys + 0x284u));
    mem_w32(cpu->r[13] + 0x1Cu, 1u);
    cpu->r[0] = obj;
    cpu->r[1] = id;
    cpu->r[2] = min_fp;
    cpu->r[3] = max_fp;
    decomp_slider_ctor(cpu);
    obj = cpu->r[0];
    cpu->r[13] = sp_save;
    memcpy(cpu->r, s, sizeof(s));
    return obj;
}

static uint32_t make_progbar(Cpu *cpu, uint32_t id, int32_t x, int32_t y,
                             uint32_t max_fp, uint32_t rgb444) {
    uint32_t obj = gcall1(cpu, IMP_CBASE_NEW_L, 0x25Cu);
    if (obj == 0) return 0;
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    uint32_t sp_save = cpu->r[13];
    cpu->r[13] -= 0x08u;
    mem_w32(cpu->r[13] + 0x0u, (uint32_t)y);
    mem_w32(cpu->r[13] + 0x4u, rgb444);
    cpu->r[0] = obj;
    cpu->r[1] = id;
    cpu->r[2] = max_fp;
    cpu->r[3] = (uint32_t)x;
    decomp_ui_progbar_ctor(cpu);
    obj = cpu->r[0];
    cpu->r[13] = sp_save;
    memcpy(cpu->r, s, sizeof(s));
    return obj;
}

static void add_page(Cpu *cpu, uint32_t menu_sys, uint32_t page_id, uint32_t layout,
                     const uint32_t *widgets, uint32_t count) {
    uint32_t arr = gcall1(cpu, IMP_VEC_NEW_L, (count + 1u) * 4u);
    if (arr == 0) return;
    for (uint32_t i = 0; i < count; i++) {
        mem_w32(arr + i * 4u, widgets[i]);
    }
    mem_w32(arr + count * 4u, 0u);

    uint32_t pg = gcall1(cpu, IMP_CBASE_NEW_L, 0x13Cu);
    if (pg != 0) {
        uint32_t s[16];
        memcpy(s, cpu->r, sizeof(s));
        uint32_t sp_save = cpu->r[13];
        cpu->r[13] -= 0x14u;
        mem_w32(cpu->r[13] + 0x00u, 176u);
        mem_w32(cpu->r[13] + 0x04u, 208u);
        mem_w32(cpu->r[13] + 0x08u, arr);
        mem_w32(cpu->r[13] + 0x0Cu, 0u);
        mem_w32(cpu->r[13] + 0x10u, layout);
        cpu->r[0] = pg;
        cpu->r[1] = page_id;
        cpu->r[2] = 0u;
        cpu->r[3] = 0u;
        decomp_menu_page_ctor(cpu);
        pg = cpu->r[0];
        cpu->r[13] = sp_save;
        cpu->r[0] = menu_sys;
        cpu->r[1] = pg;
        decomp_menu_sys_add_page(cpu);
        memcpy(cpu->r, s, sizeof(s));
    }
}

/* ================= Public Lifecycle ================= */
void menu_port_init(void) {
    s_str_pool_va      = 0;
    s_eng_va           = 0;
    s_files_status_lbl = 0;
    s_send_sub_lbl     = 0;
    s_send_status_lbl  = 0;
    s_send_progbar     = 0;
    s_last_i18n_lang   = 0;
    s_cfg_changed      = false;
    s_ptr_page         = 0;
    s_ptr_item         = 0;
    s_ptr_slider       = 0;
    s_ptr_empty_page   = 0;
    s_ptr_splash_down  = false;
    android_bridge_get_touch_config(&s_touch_cfg);
}

void menu_port_set_force_enable(bool enable) {
    s_force_enable = enable;
}

bool menu_port_is_enabled(void) {
    return !g_rt.use_virtual_time || s_force_enable;
}

void menu_port_set_engine_va(uint32_t eng_va) {
    s_eng_va = eng_va;
}

bool menu_port_consume_config_changed(void) {
    bool c = s_cfg_changed;
    s_cfg_changed = false;
    return c;
}

bool menu_port_is_menu_active(Cpu *cpu) {
    if (s_eng_va == 0) return false;
    uint32_t mgr = mem_r32(s_eng_va + ENG_OFF_MENU_MGR);
    if (mgr == 0) return false;
    return (gcall1(cpu, FN_MENU_IS_ACTIVE, mgr) & 0xFFu) != 0;
}

static void update_files_status_string(void) {
    char status_buf[128];
    int tone = ANDROID_FILES_TONE_NORMAL;
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    android_bridge_get_files_status(status_buf, sizeof(status_buf), &tone);
#else
    snprintf(status_buf, sizeof(status_buf), "%s", i18n_ui("files_ready_desktop"));
#endif
    str_slot_set(STR_DYN_FILES_STATUS, status_buf);
    if (s_files_status_lbl != 0) {
        uint32_t col = 0x0AAFu; /* Snakes periwinkle */
        if (tone == ANDROID_FILES_TONE_OK)    col = 0x06FAu; /* emerald */
        if (tone == ANDROID_FILES_TONE_ERROR) col = 0x0F77u; /* soft coral */
        mem_w32(s_files_status_lbl + 0x134u, col);
    }
}

static void update_send_game_widgets(void) {
    int state = ANDROID_SEND_STATE_IDLE;
    int pct   = 0;
    char status_buf[128];
    status_buf[0] = '\0';

#ifdef __ANDROID__
    android_bridge_get_send_game_status(&state, &pct, status_buf, sizeof(status_buf));
#elif defined(__EMSCRIPTEN__)
    android_bridge_get_send_game_status(&state, &pct, status_buf, sizeof(status_buf));
    if (status_buf[0] == '\0') {
        snprintf(status_buf, sizeof(status_buf), "%s", i18n_ui("send_web_ready"));
    }
    str_slot_set(STR_DYN_SEND_SUB, i18n_ui("send_web_sub"));
    str_slot_set(STR_DYN_SEND_PRIMARY, i18n_ui("send_web_share"));
#else
    char url_buf[96];
    bool lan_active = false;
    int downloads = 0;
    url_buf[0] = '\0';
    pc_send_game_get_status(&state, &pct, status_buf, sizeof(status_buf),
                            url_buf, sizeof(url_buf), &lan_active, &downloads);
    (void)downloads;
    if (status_buf[0] == '\0') {
        snprintf(status_buf, sizeof(status_buf), "%s", i18n_ui("send_pc_checking"));
    }
    if (lan_active && url_buf[0] != '\0') {
        str_slot_set(STR_DYN_SEND_SUB, url_buf);
        if (s_send_sub_lbl != 0) mem_w32(s_send_sub_lbl + 0x134u, 0x06FAu); /* bright emerald URL */
        str_slot_set(STR_DYN_SEND_PRIMARY, i18n_ui("send_pc_lan_stop"));
        str_slot_set(STR_DYN_SEND_ALT, i18n_ui("send_pc_copy_link"));
    } else {
        str_slot_set(STR_DYN_SEND_SUB, i18n_ui("send_pc_sub"));
        if (s_send_sub_lbl != 0) mem_w32(s_send_sub_lbl + 0x134u, 0x0AAFu); /* Snakes periwinkle */
        str_slot_set(STR_DYN_SEND_PRIMARY, i18n_ui("send_pc_lan_start"));
        str_slot_set(STR_DYN_SEND_ALT, i18n_ui("send_pc_open_dir"));
    }
#endif

    str_slot_set(STR_DYN_SEND_STATUS, status_buf);
    if (s_send_status_lbl != 0) {
        uint32_t col = 0x0FFFu; /* white while preparing */
        if (state == ANDROID_SEND_STATE_READY) col = 0x06FAu; /* emerald */
        if (state == ANDROID_SEND_STATE_ERROR) col = 0x0F77u; /* soft coral */
        mem_w32(s_send_status_lbl + 0x134u, col);
    }
    if (s_send_progbar != 0) {
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        uint32_t val = (uint32_t)(((uint64_t)(uint32_t)pct * 0x400000u) / 100u);
        mem_w32(s_send_progbar + 0x244u, val);
        mem_w32(s_send_progbar + 0x258u, 1u);
    }
}

/* ================= Dynamic Label Formatting ================= */
static void update_all_dynamic_strings(void) {
    char buf[128];
    if (s_last_i18n_lang != i18n_get_lang()) {
        init_static_strings();
    }
    android_bridge_get_touch_config(&s_touch_cfg);

    /* Sound extras */
    str_slot_set(STR_DYN_HD_AUDIO, g_cfg.hq_audio     ? i18n_ui("hd_audio_44") : i18n_ui("hd_audio_8"));
    str_slot_set(STR_DYN_REVERB,   g_cfg.audio_reverb ? i18n_ui("reverb_on")   : i18n_ui("reverb_off"));

    /* Visuals */
    snprintf(buf, sizeof(buf), i18n_ui("preset_fmt"), hooks_visual_preset_name(hooks_get_visual_preset()));
    str_slot_set(STR_DYN_VIS_PRESET, buf);
    str_slot_set(STR_DYN_RENDERER,   g_cfg.hd_renderer  ? i18n_ui("renderer_gl")    : i18n_ui("renderer_sw"));
    str_slot_set(STR_DYN_ASPECT,     g_cfg.widescreen   ? i18n_ui("aspect_full")    : i18n_ui("aspect_45"));
    str_slot_set(STR_DYN_MOTION,     g_cfg.interp_60fps ? i18n_ui("motion_high")    : i18n_ui("motion_21"));
    str_slot_set(STR_DYN_SKIP_INTRO, g_cfg.skip_intro   ? i18n_ui("skip_intro_on")  : i18n_ui("skip_intro_off"));

    /* HD Effects */
    str_slot_set(STR_DYN_LIGHTING, g_cfg.hd_shaders ? i18n_ui("lighting_on") : i18n_ui("lighting_off"));
    str_slot_set(STR_DYN_BLOOM,    g_cfg.hd_bloom   ? i18n_ui("bloom_on")    : i18n_ui("bloom_off"));
    str_slot_set(STR_DYN_FOG,      g_cfg.hd_fog     ? i18n_ui("fog_on")      : i18n_ui("fog_off"));
    if (g_cfg.msaa_samples >= 4)      str_slot_set(STR_DYN_MSAA, i18n_ui("msaa_4x"));
    else if (g_cfg.msaa_samples >= 2) str_slot_set(STR_DYN_MSAA, i18n_ui("msaa_2x"));
    else                              str_slot_set(STR_DYN_MSAA, i18n_ui("msaa_off"));

    snprintf(buf, sizeof(buf), i18n_ui("sprites_fmt"), hooks_sprite_mode_name(g_cfg.hd_sprites));
    str_slot_set(STR_DYN_SPRITES, buf);

    str_slot_set(STR_DYN_HD_FONT, g_cfg.hd_font  ? i18n_ui("hd_font_on") : i18n_ui("hd_font_off"));
    str_slot_set(STR_DYN_FPS_HUD, g_cfg.show_fps ? i18n_ui("fps_hud_on") : i18n_ui("fps_hud_off"));

    /* Controls */
    snprintf(buf, sizeof(buf), i18n_ui("preset_fmt"), hooks_controls_preset_name(hooks_get_controls_preset()));
    str_slot_set(STR_DYN_CTRL_PRESET, buf);
    if (g_cfg.ctrl_steer_mode == 1)      str_slot_set(STR_DYN_STEER, i18n_ui("steer_4way"));
    else if (g_cfg.ctrl_steer_mode == 2) str_slot_set(STR_DYN_STEER, i18n_ui("steer_chase"));
    else                                 str_slot_set(STR_DYN_STEER, i18n_ui("steer_rel"));
    str_slot_set(STR_DYN_LOW_LAT, g_cfg.ctrl_low_latency ? i18n_ui("low_lat_on") : i18n_ui("low_lat_off"));

    /* Control Tuning */
    str_slot_set(STR_DYN_TAP_LATCH,  g_cfg.ctrl_tap_latch  ? i18n_ui("tap_latch_on")  : i18n_ui("tap_latch_off"));
    str_slot_set(STR_DYN_TURN_QUEUE, g_cfg.ctrl_turn_queue ? i18n_ui("turn_queue_on") : i18n_ui("turn_queue_off"));
    snprintf(buf, sizeof(buf), i18n_ui("snap_fmt"), g_cfg.ctrl_turn_snap);
    str_slot_set(STR_DYN_SNAP, buf);
    snprintf(buf, sizeof(buf), i18n_ui("cam_fmt"), g_cfg.ctrl_cam_stiffness);
    str_slot_set(STR_DYN_CAM, buf);
    if (g_cfg.ctrl_corner_grace == 1)      str_slot_set(STR_DYN_GRACE, i18n_ui("grace_1"));
    else if (g_cfg.ctrl_corner_grace >= 2) str_slot_set(STR_DYN_GRACE, i18n_ui("grace_2"));
    else                                   str_slot_set(STR_DYN_GRACE, i18n_ui("grace_off"));

    /* Touch & Deck Style */
    if (s_touch_cfg.touch_mode == 1)      str_slot_set(STR_DYN_TOUCH_MODE, i18n_ui("touch_always"));
    else if (s_touch_cfg.touch_mode == 2) str_slot_set(STR_DYN_TOUCH_MODE, i18n_ui("touch_hidden"));
    else                                  str_slot_set(STR_DYN_TOUCH_MODE, i18n_ui("touch_auto"));

    if (s_touch_cfg.touch_layout == 1)      str_slot_set(STR_DYN_TOUCH_LAYOUT, i18n_ui("layout_lr"));
    else if (s_touch_cfg.touch_layout == 2) str_slot_set(STR_DYN_TOUCH_LAYOUT, i18n_ui("layout_swipe"));
    else                                    str_slot_set(STR_DYN_TOUCH_LAYOUT, i18n_ui("layout_dpad"));

    str_slot_set(STR_DYN_WIDE_LR,    s_touch_cfg.smart_dpad    ? i18n_ui("wide_lr_on")    : i18n_ui("wide_lr_off"));
    str_slot_set(STR_DYN_HAPTICS,    s_touch_cfg.haptics       ? i18n_ui("haptics_on")    : i18n_ui("haptics_off"));
    str_slot_set(STR_DYN_EXTRA_KEYS, s_touch_cfg.extra_buttons ? i18n_ui("extra_keys_on") : i18n_ui("extra_keys_off"));
    str_slot_set(STR_DYN_LEFT_HAND,  s_touch_cfg.touch_mirror  ? i18n_ui("left_hand_on")  : i18n_ui("left_hand_off"));
    snprintf(buf, sizeof(buf), i18n_ui("size_fmt"), s_touch_cfg.touch_scale);
    str_slot_set(STR_DYN_DECK_SIZE, buf);
    snprintf(buf, sizeof(buf), i18n_ui("alpha_fmt"), s_touch_cfg.touch_opacity);
    str_slot_set(STR_DYN_DECK_ALPHA, buf);

    /* Game Files live status */
    update_files_status_string();
    update_send_game_widgets();

    /* LAN Multiplayer dynamic labels */
    {
        char lip[40];
        lan_comms_get_local_ip(lip, sizeof(lip));
        snprintf(buf, sizeof(buf), i18n_ui("mp_ip_fmt"), lip);
        str_slot_set(STR_DYN_MP_LOCAL_IP, buf);

        const char *nm = g_cfg.mp_player_name[0] ? g_cfg.mp_player_name : "Snakes";
        snprintf(buf, sizeof(buf), i18n_ui("mp_name_fmt"), nm);
        str_slot_set(STR_DYN_MP_NAME, buf);

        if (g_cfg.mp_direct_ip[0] != '\0') {
            snprintf(buf, sizeof(buf), i18n_ui("mp_direct_fmt"), g_cfg.mp_direct_ip);
        } else {
            snprintf(buf, sizeof(buf), "%s", i18n_ui("mp_direct_auto"));
        }
        str_slot_set(STR_DYN_MP_DIRECT_IP, buf);

        snprintf(buf, sizeof(buf), i18n_ui("mp_port_fmt"), g_cfg.mp_port);
        str_slot_set(STR_DYN_MP_PORT, buf);
    }
}

/* ================= Native Menu Page Creation ================= */
void menu_port_create_pages(Cpu *cpu, uint32_t menu_sys) {
    if (!menu_port_is_enabled()) return;

    ensure_str_pool();
    init_static_strings();
    update_all_dynamic_strings();

    uint32_t s_back = get_loc_str(cpu, menu_sys, LOC_BACK);
    uint32_t s_keys = get_loc_str(cpu, menu_sys, LOC_CONTROLS);
    uint32_t s_ctrl = str_slot_va(STR_CONTROLS);
    uint32_t s_snd  = get_loc_str(cpu, menu_sys, LOC_SOUND);
    uint32_t s_lang = get_loc_str(cpu, menu_sys, LOC_LANGUAGE);
    uint32_t s_yes  = get_loc_str(cpu, menu_sys, LOC_YES);
    uint32_t s_no   = get_loc_str(cpu, menu_sys, LOC_NO);

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    bool show_mobile = true;
#else
    bool show_mobile = s_force_enable;
#endif

    /* ---- 1. Enhanced 0x03EB (Settings) ---- */
    {
        uint32_t w[10];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 30, 176, 20, get_loc_str(cpu, menu_sys, LOC_SETTINGS_TITLE));
        w[n++] = make_button(cpu, MENU_ITEM_PORT_VISUALS, 37, 55, 100, 20, str_slot_va(STR_VISUALS));
        w[n++] = make_button(cpu, 0x10u, 37, 80, 100, 20, s_ctrl);
        w[n++] = make_button(cpu, 0x11u, 37, 105, 100, 20, s_snd);
        if (show_mobile) {
            w[n++] = make_button(cpu, MENU_ITEM_PORT_TOUCH, 37, 130, 100, 20, str_slot_va(STR_TOUCH));
        } else {
            w[n++] = make_button(cpu, 0xADu, 37, 130, 100, 20, str_slot_va(STR_LAN_SETUP));
        }
        w[n++] = make_button(cpu, 0x12u, 37, 155, 100, 20, s_lang);
        if (show_mobile) {
            w[n++] = make_button(cpu, MENU_ITEM_PORT_GAME_FILES, 37, 180, 100, 20, str_slot_va(STR_GAME_FILES));
        }
        w[n++] = make_button(cpu, 7u, 37, 180, 100, 20, s_back);
        add_page(cpu, menu_sys, 0x03EBu, 2u, w, n);
    }

    /* ---- 2. Enhanced 0x040A (Pause -> Options) ---- */
    {
        uint32_t w[8];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 30, 176, 20, get_loc_str(cpu, menu_sys, LOC_OPTIONS));
        w[n++] = make_button(cpu, MENU_ITEM_PORT_VISUALS, 37, 55, 100, 20, str_slot_va(STR_VISUALS));
        w[n++] = make_button(cpu, 0x10u, 37, 80, 100, 20, s_ctrl);
        w[n++] = make_button(cpu, 0x11u, 37, 105, 100, 20, s_snd);
        if (show_mobile) {
            w[n++] = make_button(cpu, MENU_ITEM_PORT_TOUCH, 37, 130, 100, 20, str_slot_va(STR_TOUCH));
        }
        w[n++] = make_button(cpu, 7u, 37, 155, 100, 20, s_back);
        add_page(cpu, menu_sys, 0x040Au, 2u, w, n);
    }

    /* ---- 3. Enhanced 0x03F0 (Sound) ---- */
    {
        uint32_t w[7];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 22, 176, 20, get_loc_str(cpu, menu_sys, LOC_SOUND_TITLE));
        w[n++] = make_slider(cpu, menu_sys, 0x22u, 18, 46, 140, 20,
                             get_loc_str(cpu, menu_sys, LOC_SOUNDS), 0x1000u, 0x8000u, 0x1000u);
        w[n++] = make_slider(cpu, menu_sys, 0x23u, 18, 70, 140, 20,
                             get_loc_str(cpu, menu_sys, LOC_MUSIC), 0x1000u, 0x8000u, 0x1000u);
        w[n++] = make_slider(cpu, menu_sys, 0x24u, 18, 94, 140, 20,
                             get_loc_str(cpu, menu_sys, LOC_VOLUME), 0x1000u, 0x8000u, 0x1000u);
        w[n++] = make_selector(cpu, MENU_ITEM_PORT_HD_AUDIO, 18, 118, 140, 20, str_slot_va(STR_DYN_HD_AUDIO));
        w[n++] = make_selector(cpu, MENU_ITEM_PORT_REVERB,   18, 142, 140, 20, str_slot_va(STR_DYN_REVERB));
        w[n++] = make_button(cpu, 0x0Cu, 37, 166, 100, 20, get_loc_str(cpu, menu_sys, LOC_OK));
        add_page(cpu, menu_sys, 0x03F0u, 2u, w, n);
    }

    /* ---- 3b. Enhanced 0x03EF (Language: EN, FR, DE, ES, IT, RU + Back) ---- */
    {
        uint32_t w[8];
        uint32_t n = 0;
        w[n++] = make_label(cpu,  0,  10, 176, 20, get_loc_str(cpu, menu_sys, LOC_LANG_TITLE));
        w[n++] = make_button(cpu, 0x1Du, 37,  34, 100, 20, get_loc_str(cpu, menu_sys, LOC_LANG_EN));
        w[n++] = make_button(cpu, 0x1Eu, 37,  58, 100, 20, get_loc_str(cpu, menu_sys, LOC_LANG_FR));
        w[n++] = make_button(cpu, 0x20u, 37,  82, 100, 20, get_loc_str(cpu, menu_sys, LOC_LANG_DE));
        w[n++] = make_button(cpu, 0x21u, 37, 106, 100, 20, get_loc_str(cpu, menu_sys, LOC_LANG_ES));
        w[n++] = make_button(cpu, 0x1Fu, 37, 130, 100, 20, get_loc_str(cpu, menu_sys, LOC_LANG_IT));
        w[n++] = make_button(cpu, MENU_ITEM_LANG_RU, 37, 154, 100, 20, str_slot_va(STR_LANG_RU));
        w[n++] = make_button(cpu, 7u,    37, 178, 100, 20, s_back);
        add_page(cpu, menu_sys, 0x03EFu, 2u, w, n);
    }

    /* ---- 4. 0x0501: Visuals (8 items, layout=2, y=10..178) ---- */
    {
        uint32_t w[8];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 10, 176, 20, str_slot_va(STR_VISUALS));
        w[n++] = make_selector(cpu, ITEM_VIS_PRESET,     14, 34, 148, 20, str_slot_va(STR_DYN_VIS_PRESET));
        w[n++] = make_selector(cpu, ITEM_VIS_RENDERER,   14, 58, 148, 20, str_slot_va(STR_DYN_RENDERER));
        w[n++] = make_selector(cpu, ITEM_VIS_ASPECT,     14, 82, 148, 20, str_slot_va(STR_DYN_ASPECT));
        w[n++] = make_selector(cpu, ITEM_VIS_MOTION,     14, 106, 148, 20, str_slot_va(STR_DYN_MOTION));
        w[n++] = make_selector(cpu, ITEM_VIS_SKIP_INTRO, 14, 130, 148, 20, str_slot_va(STR_DYN_SKIP_INTRO));
        w[n++] = make_button(cpu,   ITEM_VIS_HD_EFFECTS, 37, 154, 100, 20, str_slot_va(STR_HD_EFFECTS));
        w[n++] = make_button(cpu,   7u,                  37, 178, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_VISUALS, 2u, w, n);
    }

    /* ---- 5. 0x0502: HD Effects (9 items, layout=1, h=18, step=21, y=10..178) ---- */
    {
        uint32_t w[9];
        uint32_t n = 0;
        w[n++] = make_label(cpu,    0,  10, 176, 18, str_slot_va(STR_HD_EFFECTS));
        w[n++] = make_selector(cpu, ITEM_HD_LIGHTING, 14,  31, 148, 18, str_slot_va(STR_DYN_LIGHTING));
        w[n++] = make_selector(cpu, ITEM_HD_BLOOM,    14,  52, 148, 18, str_slot_va(STR_DYN_BLOOM));
        w[n++] = make_selector(cpu, ITEM_HD_FOG,      14,  73, 148, 18, str_slot_va(STR_DYN_FOG));
        w[n++] = make_selector(cpu, ITEM_HD_MSAA,     14,  94, 148, 18, str_slot_va(STR_DYN_MSAA));
        w[n++] = make_selector(cpu, ITEM_HD_SPRITES,  14, 115, 148, 18, str_slot_va(STR_DYN_SPRITES));
        w[n++] = make_selector(cpu, ITEM_HD_FONT,     14, 136, 148, 18, str_slot_va(STR_DYN_HD_FONT));
        w[n++] = make_selector(cpu, ITEM_HD_FPS,      14, 157, 148, 18, str_slot_va(STR_DYN_FPS_HUD));
        w[n++] = make_button(cpu,   7u,               37, 178, 100, 18, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_HD_EFFECTS, 1u, w, n);
    }

    /* ---- 6. 0x0503: Controls (7 items, layout=2, y=22..166) ---- */
    {
        uint32_t w[7];
        uint32_t n = 0;
        w[n++] = make_label(cpu,    0,  22, 176, 20, s_ctrl);
        w[n++] = make_selector(cpu, ITEM_CTRL_PRESET,   14,  46, 148, 20, str_slot_va(STR_DYN_CTRL_PRESET));
        w[n++] = make_selector(cpu, ITEM_CTRL_STEER,    14,  70, 148, 20, str_slot_va(STR_DYN_STEER));
        w[n++] = make_selector(cpu, ITEM_CTRL_LOW_LAT,  14,  94, 148, 20, str_slot_va(STR_DYN_LOW_LAT));
        w[n++] = make_button(cpu,   ITEM_CTRL_TUNING,   37, 118, 100, 20, str_slot_va(STR_TUNING));
        w[n++] = make_button(cpu,   ITEM_CTRL_KEYBINDS, 37, 142, 100, 20, s_keys);
        w[n++] = make_button(cpu,   7u,                 37, 166, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_CONTROLS, 2u, w, n);
    }

    /* ---- 7. 0x0504: Control Tuning (7 items, layout=2, y=22..166) ---- */
    {
        uint32_t w[7];
        uint32_t n = 0;
        w[n++] = make_label(cpu,    0,  22, 176, 20, str_slot_va(STR_CONTROL_TUNING));
        w[n++] = make_selector(cpu, ITEM_TUNE_TAP_LATCH,  14,  46, 148, 20, str_slot_va(STR_DYN_TAP_LATCH));
        w[n++] = make_selector(cpu, ITEM_TUNE_TURN_QUEUE, 14,  70, 148, 20, str_slot_va(STR_DYN_TURN_QUEUE));
        /* Snap: 0..20 (5% steps -> 0..100%) */
        w[n++] = make_slider(cpu, menu_sys, ITEM_TUNE_SNAP, 14,  94, 148, 20,
                             str_slot_va(STR_DYN_SNAP), 0x0000u, 0x14000u, 0x1000u);
        /* Cam: 0..13 (5% steps -> 35..100%) */
        w[n++] = make_slider(cpu, menu_sys, ITEM_TUNE_CAM,  14, 118, 148, 20,
                             str_slot_va(STR_DYN_CAM),  0x0000u, 0x0D000u, 0x1000u);
        w[n++] = make_selector(cpu, ITEM_TUNE_GRACE,      14, 142, 148, 20, str_slot_va(STR_DYN_GRACE));
        w[n++] = make_button(cpu,   7u,                   37, 166, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_CTRL_TUNING, 2u, w, n);
    }

    /* ---- 8. 0x0505: Touch (Android, 7 items, layout=2) ---- */
    {
        uint32_t w[7];
        uint32_t n = 0;
        w[n++] = make_label(cpu,    0,  22, 176, 20, str_slot_va(STR_TOUCH));
        w[n++] = make_selector(cpu, ITEM_TOUCH_MODE,       14,  46, 148, 20, str_slot_va(STR_DYN_TOUCH_MODE));
        w[n++] = make_selector(cpu, ITEM_TOUCH_LAYOUT,     14,  70, 148, 20, str_slot_va(STR_DYN_TOUCH_LAYOUT));
        w[n++] = make_selector(cpu, ITEM_TOUCH_WIDE_LR,    14,  94, 148, 20, str_slot_va(STR_DYN_WIDE_LR));
        w[n++] = make_selector(cpu, ITEM_TOUCH_HAPTICS,    14, 118, 148, 20, str_slot_va(STR_DYN_HAPTICS));
        w[n++] = make_button(cpu,   ITEM_TOUCH_DECK_STYLE, 37, 142, 100, 20, str_slot_va(STR_DECK_STYLE));
        w[n++] = make_button(cpu,   7u,                    37, 166, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_TOUCH, 2u, w, n);
    }

    /* ---- 9. 0x0506: Deck Style (Android, 6 items, layout=2) ---- */
    {
        uint32_t w[6];
        uint32_t n = 0;
        w[n++] = make_label(cpu,    0,  34, 176, 20, str_slot_va(STR_DECK_STYLE));
        w[n++] = make_selector(cpu, ITEM_DECK_EXTRA_KEYS, 14,  58, 148, 20, str_slot_va(STR_DYN_EXTRA_KEYS));
        w[n++] = make_selector(cpu, ITEM_DECK_MIRROR,     14,  82, 148, 20, str_slot_va(STR_DYN_LEFT_HAND));
        /* Size: 0..9 (5% steps -> 80..125%) */
        w[n++] = make_slider(cpu, menu_sys, ITEM_DECK_SIZE,  14, 106, 148, 20,
                             str_slot_va(STR_DYN_DECK_SIZE),  0x0000u, 0x09000u, 0x1000u);
        /* Alpha: 0..14 (5% steps -> 30..100%) */
        w[n++] = make_slider(cpu, menu_sys, ITEM_DECK_ALPHA, 14, 130, 148, 20,
                             str_slot_va(STR_DYN_DECK_ALPHA), 0x0000u, 0x0E000u, 0x1000u);
        w[n++] = make_button(cpu,   7u,                   37, 154, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_DECK_STYLE, 2u, w, n);
    }

    /* ---- 10. 0x0507: Game Files & Save Backups (8 items, layout=2, y=10..178) ---- */
    {
        uint32_t w[8];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 10, 176, 20, str_slot_va(STR_GAME_FILES));
        s_files_status_lbl = make_label_colored(cpu, 0, 34, 176, 20,
                                                str_slot_va(STR_DYN_FILES_STATUS), 0x0AAFu);
        w[n++] = s_files_status_lbl;
        w[n++] = make_button(cpu, ITEM_FILES_EXPORT_SAVES,  18,  58, 140, 20, str_slot_va(STR_EXPORT_SAVES));
        w[n++] = make_button(cpu, ITEM_FILES_IMPORT_SAVES,  18,  82, 140, 20, str_slot_va(STR_IMPORT_SAVES));
        w[n++] = make_button(cpu, ITEM_FILES_IMPORT_PKG,    18, 106, 140, 20, str_slot_va(STR_IMPORT_PKG));
        w[n++] = make_button(cpu, ITEM_FILES_IMPORT_FOLDER, 18, 130, 140, 20, str_slot_va(STR_IMPORT_FOLDER));
        w[n++] = make_button(cpu, ITEM_FILES_REMOVE,        18, 154, 140, 20, str_slot_va(STR_REMOVE_FILES));
        w[n++] = make_button(cpu, 7u,                       37, 178, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_GAME_FILES, 2u, w, n);
        update_files_status_string();
    }

    /* ---- 11. 0x0508: Remove Game Files Confirm (4 items, layout=2, y=58..130) ---- */
    {
        uint32_t w[4];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 58, 176, 20, str_slot_va(STR_REMOVE_TITLE));
        w[n++] = make_label_colored(cpu, 0, 82, 176, 20, str_slot_va(STR_REMOVE_SUB), 0x0AAFu);
        w[n++] = make_button(cpu, ITEM_FILES_REMOVE_NO,  37, 106, 100, 20, s_no);
        w[n++] = make_button(cpu, ITEM_FILES_REMOVE_YES, 37, 130, 100, 20, s_yes);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_REMOVE_CONFIRM, 2u, w, n);
    }

    /* ---- 12. Enhanced 0x0408 (Multi Player: Join / Host / LAN Setup / Back) ---- */
    {
        uint32_t w[5];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 40, 176, 20, get_loc_str(cpu, menu_sys, LOC_MP_TITLE));
        w[n++] = make_button(cpu, 21u, 27, 68, 120, 20, get_loc_str(cpu, menu_sys, LOC_JOIN_GAME));
        w[n++] = make_button(cpu, 2u,  27, 94, 120, 20, get_loc_str(cpu, menu_sys, LOC_HOST_GAME));
        w[n++] = make_button(cpu, MENU_ITEM_PORT_MP_SETUP, 27, 120, 120, 20, str_slot_va(STR_LAN_SETUP));
        w[n++] = make_button(cpu, 7u,  27, 146, 120, 20, s_back);
        add_page(cpu, menu_sys, 0x0408u, 2u, w, n);
    }

    /* ---- 13. 0x0509: LAN Multiplayer Setup (6 items, layout=2) ---- */
    {
        uint32_t w[6];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 16, 176, 20, str_slot_va(STR_LAN_MP_TITLE));
        w[n++] = make_label_colored(cpu, 0, 40, 176, 18, str_slot_va(STR_DYN_MP_LOCAL_IP), 0x0AAFu);
        w[n++] = make_button(cpu,   ITEM_MP_NAME,      14,  66, 148, 20, str_slot_va(STR_DYN_MP_NAME));
        w[n++] = make_button(cpu,   ITEM_MP_DIRECT_IP, 14,  92, 148, 20, str_slot_va(STR_DYN_MP_DIRECT_IP));
        w[n++] = make_selector(cpu, ITEM_MP_PORT,      14, 118, 148, 20, str_slot_va(STR_DYN_MP_PORT));
        w[n++] = make_button(cpu,   7u,                37, 156, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_MULTIPLAYER, 2u, w, n);
    }

    /* ---- 14. 0x050A: Send Game (Android APK / PC Portable ZIP + LAN / Web Assets ZIP) ---- */
    {
#ifdef __ANDROID__
        uint32_t w[6];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 18, 176, 20, get_loc_str(cpu, menu_sys, LOC_SEND_GAME));
        s_send_sub_lbl = make_label_colored(cpu, 0, 44, 176, 18, str_slot_va(STR_SEND_SUB), 0x0AAFu);
        w[n++] = s_send_sub_lbl;
        s_send_status_lbl = make_label_colored(cpu, 0, 68, 176, 20,
                                               str_slot_va(STR_DYN_SEND_STATUS), 0x0FFFu);
        w[n++] = s_send_status_lbl;
        s_send_progbar = make_progbar(cpu, ITEM_SEND_PROGBAR, 15, 105, 0x400000u, 0x0FF0u);
        w[n++] = s_send_progbar;
        w[n++] = make_button(cpu, ITEM_SEND_SHARE, 27, 140, 120, 20, str_slot_va(STR_SEND_SHARE_APK));
        w[n++] = make_button(cpu, 7u,              37, 168, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_SEND_GAME, 2u, w, n);
#elif defined(__EMSCRIPTEN__)
        uint32_t w[6];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 18, 176, 20, get_loc_str(cpu, menu_sys, LOC_SEND_GAME));
        s_send_sub_lbl = make_label_colored(cpu, 0, 44, 176, 18, str_slot_va(STR_DYN_SEND_SUB), 0x0AAFu);
        w[n++] = s_send_sub_lbl;
        s_send_status_lbl = make_label_colored(cpu, 0, 68, 176, 20,
                                               str_slot_va(STR_DYN_SEND_STATUS), 0x0FFFu);
        w[n++] = s_send_status_lbl;
        s_send_progbar = make_progbar(cpu, ITEM_SEND_PROGBAR, 15, 105, 0x400000u, 0x0FF0u);
        w[n++] = s_send_progbar;
        w[n++] = make_button(cpu, ITEM_SEND_SHARE, 18, 140, 140, 20, str_slot_va(STR_DYN_SEND_PRIMARY));
        w[n++] = make_button(cpu, 7u,              37, 168, 100, 20, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_SEND_GAME, 2u, w, n);
#else
        uint32_t w[8];
        uint32_t n = 0;
        w[n++] = make_label(cpu, 0, 8, 176, 18, get_loc_str(cpu, menu_sys, LOC_SEND_GAME));
        s_send_sub_lbl = make_label_colored(cpu, 0, 28, 176, 16, str_slot_va(STR_DYN_SEND_SUB), 0x0AAFu);
        w[n++] = s_send_sub_lbl;
        s_send_status_lbl = make_label_colored(cpu, 0, 46, 176, 18,
                                               str_slot_va(STR_DYN_SEND_STATUS), 0x0FFFu);
        w[n++] = s_send_status_lbl;
        s_send_progbar = make_progbar(cpu, ITEM_SEND_PROGBAR, 15, 70, 0x400000u, 0x0FF0u);
        w[n++] = s_send_progbar;
        w[n++] = make_button(cpu, ITEM_SEND_SHARE, 18, 102, 140, 18, str_slot_va(STR_DYN_SEND_PRIMARY));
        w[n++] = make_button(cpu, ITEM_SEND_SAVE,  18, 124, 140, 18, str_slot_va(STR_SEND_SAVE_ZIP));
        w[n++] = make_button(cpu, ITEM_SEND_ALT,   18, 146, 140, 18, str_slot_va(STR_DYN_SEND_ALT));
        w[n++] = make_button(cpu, 7u,              37, 168, 100, 18, s_back);
        add_page(cpu, menu_sys, MENU_PAGE_PORT_SEND_GAME, 1u, w, n);
#endif
        update_send_game_widgets();
    }
}

/* ================= Page Refresh ================= */
void menu_port_refresh_page(Cpu *cpu, uint32_t eng, uint32_t page, uint32_t page_id) {
    (void)eng;
    if (!menu_port_is_enabled() || page == 0) return;

    if (page_id != 0x03F0u &&
        (page_id < MENU_PAGE_PORT_VISUALS || page_id > MENU_PAGE_PORT_SEND_GAME)) {
        return;
    }

    update_all_dynamic_strings();

    if (page_id == MENU_PAGE_PORT_CTRL_TUNING) {
        uint32_t w_snap = gcall2(cpu, FN_PAGE_FIND_ITEM, page, ITEM_TUNE_SNAP);
        if (w_snap != 0) {
            int step = clamp_i((g_cfg.ctrl_turn_snap + 2) / 5, 0, 20);
            gcall2(cpu, FN_SLIDER_SET_VALUE, w_snap, (uint32_t)(step << 12));
        }
        uint32_t w_cam = gcall2(cpu, FN_PAGE_FIND_ITEM, page, ITEM_TUNE_CAM);
        if (w_cam != 0) {
            int step = clamp_i((g_cfg.ctrl_cam_stiffness - 35 + 2) / 5, 0, 13);
            gcall2(cpu, FN_SLIDER_SET_VALUE, w_cam, (uint32_t)(step << 12));
        }
    } else if (page_id == MENU_PAGE_PORT_DECK_STYLE) {
        uint32_t w_sz = gcall2(cpu, FN_PAGE_FIND_ITEM, page, ITEM_DECK_SIZE);
        if (w_sz != 0) {
            int step = clamp_i((s_touch_cfg.touch_scale - 80 + 2) / 5, 0, 9);
            gcall2(cpu, FN_SLIDER_SET_VALUE, w_sz, (uint32_t)(step << 12));
        }
        uint32_t w_al = gcall2(cpu, FN_PAGE_FIND_ITEM, page, ITEM_DECK_ALPHA);
        if (w_al != 0) {
            int step = clamp_i((s_touch_cfg.touch_opacity - 30 + 2) / 5, 0, 14);
            gcall2(cpu, FN_SLIDER_SET_VALUE, w_al, (uint32_t)(step << 12));
        }
    }
}

/* ================= Config Persistence & Immediate Visual Sync ================= */
static void persist_port_prefs(bool renderer_or_fps_changed) {
    s_cfg_changed = true;
    g_rt.frame_dirty = true;
    if (renderer_or_fps_changed) {
        g_rt.gl_frame_ready = false;
        interp_reset_timing();
    }
#ifndef __ANDROID__
    if (!g_rt.use_virtual_time && g_rt.save_dir[0] != '\0') {
        hooks_save_ini(g_rt.save_dir);
    }
#endif
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    android_bridge_set_touch_config(&s_touch_cfg);
    android_bridge_notify_prefs_changed(&g_cfg, &s_touch_cfg);
#endif
}

static void push_page_id(Cpu *cpu, uint32_t eng, uint32_t page_id) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    uint32_t pg  = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, page_id);
    if (pg != 0) {
        gcall3(cpu, FN_MENU_PUSH_PAGE, mgr, pg, 1u);
    }
}

static void pop_page(Cpu *cpu, uint32_t eng) {
    uint32_t mgr = mem_r32(eng + ENG_OFF_MENU_MGR);
    gcall2(cpu, FN_MENU_POP_PAGE, mgr, 0u);
}

static int selector_delta(Cpu *cpu, uint32_t item) {
    uint32_t act = vcall0(cpu, item, 0x5Cu);
    if (act == 3u) return -1;
    if (act == 4u || act == 1u) return 1;
    return 0;
}

/* ================= Action Dispatch ================= */
bool menu_port_handle_action(Cpu *cpu, uint32_t eng, uint32_t page, uint32_t item,
                             uint32_t page_id, uint32_t item_id) {
    if (!menu_port_is_enabled()) return false;

    /* Main Menu (0x03E8) -> "Send Game" (0x0F): Android APK / PC Portable ZIP + LAN / Web Assets ZIP */
    if (page_id == 0x03E8u && item_id == 0x0Fu) {
        if (s_send_progbar != 0) {
            mem_w32(s_send_progbar + 0x244u, 0u);
            mem_w32(s_send_progbar + 0x248u, 0u);
            mem_w32(s_send_progbar + 0x258u, 1u);
        }
#ifdef __ANDROID__
        str_slot_set(STR_DYN_SEND_STATUS, i18n_ui("preparing_apk"));
        if (s_send_status_lbl != 0) mem_w32(s_send_status_lbl + 0x134u, 0x0FFFu);
        push_page_id(cpu, eng, MENU_PAGE_PORT_SEND_GAME);
        android_bridge_request_file_action(ANDROID_FILE_ACT_SEND_GAME);
#elif defined(__EMSCRIPTEN__)
        str_slot_set(STR_DYN_SEND_STATUS, i18n_ui("send_web_packing"));
        if (s_send_status_lbl != 0) mem_w32(s_send_status_lbl + 0x134u, 0x0FFFu);
        push_page_id(cpu, eng, MENU_PAGE_PORT_SEND_GAME);
        android_bridge_request_file_action(ANDROID_FILE_ACT_SEND_GAME);
#else
        str_slot_set(STR_DYN_SEND_STATUS, i18n_ui("send_pc_checking"));
        if (s_send_status_lbl != 0) mem_w32(s_send_status_lbl + 0x134u, 0x0FFFu);
        push_page_id(cpu, eng, MENU_PAGE_PORT_SEND_GAME);
        pc_send_game_prepare();
        update_send_game_widgets();
#endif
        return true;
    }

    /* New LAN Setup button on Multi Player menu (0x0408) */
    if (page_id == 0x0408u) {
        if (item_id == MENU_ITEM_PORT_MP_SETUP) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_MULTIPLAYER);
            return true;
        }
        return false;
    }

    /* New items on stock Settings (0x03EB) and Pause Options (0x040A) */
    if (page_id == 0x03EBu || page_id == 0x040Au) {
        if (item_id == MENU_ITEM_PORT_VISUALS) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_VISUALS);
            return true;
        }
        if (item_id == 0x10u) { /* Controls -> native port Controls page (links to 0x03EE Key Bindings) */
            push_page_id(cpu, eng, MENU_PAGE_PORT_CONTROLS);
            return true;
        }
        if (item_id == MENU_ITEM_PORT_TOUCH) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_TOUCH);
            return true;
        }
        if (item_id == 0xADu) { /* Desktop Settings -> LAN Setup */
            push_page_id(cpu, eng, MENU_PAGE_PORT_MULTIPLAYER);
            return true;
        }
        if (item_id == MENU_ITEM_PORT_GAME_FILES) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_GAME_FILES);
            return true;
        }
        return false;
    }

    /* New items on stock Sound (0x03F0) */
    if (page_id == 0x03F0u) {
        if (item_id == MENU_ITEM_PORT_HD_AUDIO) {
            if (selector_delta(cpu, item) != 0) {
                g_cfg.hq_audio = !g_cfg.hq_audio;
                audio_hq_reset();
                persist_port_prefs(false);
                menu_port_refresh_page(cpu, eng, page, page_id);
            }
            return true;
        }
        if (item_id == MENU_ITEM_PORT_REVERB) {
            if (selector_delta(cpu, item) != 0) {
                g_cfg.audio_reverb = !g_cfg.audio_reverb;
                audio_hq_set_reverb_enabled(g_cfg.audio_reverb);
                persist_port_prefs(false);
                menu_port_refresh_page(cpu, eng, page, page_id);
            }
            return true;
        }
        if (item_id == 0x24u) {
            /* Keep host volume mute synced with Symbian Master Volume (1=mute, 2..8=audible) */
            int32_t val = fx12_trunc((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            int new_host_vol = (val <= 1) ? 0 : 100;
            if (g_cfg.audio_volume != new_host_vol) {
                g_cfg.audio_volume = new_host_vol;
                persist_port_prefs(false);
            }
            return false; /* Let stock 0x03F0 handler apply Symbian mixer volume & SFX */
        }
        return false;
    }

    if (page_id < MENU_PAGE_PORT_VISUALS || page_id > MENU_PAGE_PORT_SEND_GAME) {
        return false;
    }

    /* Common Back / Right-Softkey handler on all port subpages */
    if (item_id == 1u || item_id == 7u) {
        if (page_id == MENU_PAGE_PORT_SEND_GAME) {
            pc_send_game_set_page_visible(false);
        }
        pop_page(cpu, eng);
        return true;
    }

    switch (page_id) {
    case MENU_PAGE_PORT_VISUALS: {
        if (item_id == ITEM_VIS_HD_EFFECTS) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_HD_EFFECTS);
            return true;
        }
        int d = selector_delta(cpu, item);
        if (d == 0) return true;
        bool old_hd  = g_cfg.hd_renderer;
        bool old_fps = g_cfg.interp_60fps;

        switch (item_id) {
        case ITEM_VIS_PRESET: {
            VisualPreset cur = hooks_get_visual_preset();
            VisualPreset next = (cur == VISUAL_PRESET_UPGRADED)
                                ? VISUAL_PRESET_VANILLA : VISUAL_PRESET_UPGRADED;
            hooks_apply_visual_preset(next);
            break;
        }
        case ITEM_VIS_RENDERER:
            g_cfg.hd_renderer = !g_cfg.hd_renderer;
            break;
        case ITEM_VIS_ASPECT:
            g_cfg.widescreen = !g_cfg.widescreen;
            if (g_cfg.widescreen) g_cfg.hd_renderer = true;
            break;
        case ITEM_VIS_MOTION:
            g_cfg.interp_60fps = !g_cfg.interp_60fps;
            if (g_cfg.interp_60fps) g_cfg.hd_renderer = true;
            break;
        case ITEM_VIS_SKIP_INTRO:
            g_cfg.skip_intro = !g_cfg.skip_intro;
            break;
        default:
            break;
        }
        persist_port_prefs(old_hd != g_cfg.hd_renderer || old_fps != g_cfg.interp_60fps);
        menu_port_refresh_page(cpu, eng, page, page_id);
        return true;
    }

    case MENU_PAGE_PORT_HD_EFFECTS: {
        int d = selector_delta(cpu, item);
        if (d == 0) return true;
        bool old_hd = g_cfg.hd_renderer;

        switch (item_id) {
        case ITEM_HD_LIGHTING:
            g_cfg.hd_shaders = !g_cfg.hd_shaders;
            if (g_cfg.hd_shaders) g_cfg.hd_renderer = true;
            break;
        case ITEM_HD_BLOOM:
            g_cfg.hd_bloom = !g_cfg.hd_bloom;
            if (g_cfg.hd_bloom) g_cfg.hd_renderer = true;
            break;
        case ITEM_HD_FOG:
            g_cfg.hd_fog = !g_cfg.hd_fog;
            if (g_cfg.hd_fog) g_cfg.hd_renderer = true;
            break;
        case ITEM_HD_MSAA: {
            int idx = (g_cfg.msaa_samples >= 4) ? 2 : (g_cfg.msaa_samples >= 2 ? 1 : 0);
            idx = (idx + d + 3) % 3;
            g_cfg.msaa_samples = (idx == 2) ? 4 : (idx == 1 ? 2 : 0);
            if (g_cfg.msaa_samples > 0) g_cfg.hd_renderer = true;
            break;
        }
        case ITEM_HD_SPRITES: {
            int idx = (g_cfg.hd_sprites + d + SPRITE_MODE_COUNT) % SPRITE_MODE_COUNT;
            g_cfg.hd_sprites = idx;
            g_cfg.smooth_sprites = (idx == SPRITE_MODE_SMOOTH);
            if (idx > 0) g_cfg.hd_renderer = true;
            break;
        }
        case ITEM_HD_FONT:
            g_cfg.hd_font = !g_cfg.hd_font;
            if (g_cfg.hd_font) g_cfg.hd_renderer = true;
            break;
        case ITEM_HD_FPS:
            g_cfg.show_fps = !g_cfg.show_fps;
            break;
        default:
            break;
        }
        persist_port_prefs(old_hd != g_cfg.hd_renderer);
        menu_port_refresh_page(cpu, eng, page, page_id);
        return true;
    }

    case MENU_PAGE_PORT_CONTROLS: {
        if (item_id == ITEM_CTRL_TUNING) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_CTRL_TUNING);
            return true;
        }
        if (item_id == ITEM_CTRL_KEYBINDS) {
            push_page_id(cpu, eng, 0x03EEu);
            return true;
        }
        int d = selector_delta(cpu, item);
        if (d == 0) return true;

        switch (item_id) {
        case ITEM_CTRL_PRESET: {
            ControlsPreset cur = hooks_get_controls_preset();
            int idx = (cur == CTRL_PRESET_ORIGINAL) ? 0 :
                      (cur == CTRL_PRESET_CRISP)    ? 1 :
                      (cur == CTRL_PRESET_ARCADE)   ? 2 : 0;
            if (cur == CTRL_PRESET_CUSTOM) {
                idx = (d > 0) ? 1 : 0;
            } else {
                idx = (idx + d + 3) % 3;
            }
            hooks_apply_controls_preset((ControlsPreset)idx);
            break;
        }
        case ITEM_CTRL_STEER:
            g_cfg.ctrl_steer_mode = (g_cfg.ctrl_steer_mode + d + 3) % 3;
            break;
        case ITEM_CTRL_LOW_LAT:
            g_cfg.ctrl_low_latency = !g_cfg.ctrl_low_latency;
            break;
        default:
            break;
        }
        persist_port_prefs(false);
        menu_port_refresh_page(cpu, eng, page, page_id);
        return true;
    }

    case MENU_PAGE_PORT_CTRL_TUNING: {
        if (item_id == ITEM_TUNE_SNAP) {
            int32_t step = fx12_trunc((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            g_cfg.ctrl_turn_snap = clamp_i(step * 5, 0, 100);
            persist_port_prefs(false);
            menu_port_refresh_page(cpu, eng, page, page_id);
            return true;
        }
        if (item_id == ITEM_TUNE_CAM) {
            int32_t step = fx12_trunc((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            g_cfg.ctrl_cam_stiffness = clamp_i(35 + step * 5, 35, 100);
            persist_port_prefs(false);
            menu_port_refresh_page(cpu, eng, page, page_id);
            return true;
        }
        int d = selector_delta(cpu, item);
        if (d == 0) return true;
        if (item_id == ITEM_TUNE_TAP_LATCH) {
            g_cfg.ctrl_tap_latch = !g_cfg.ctrl_tap_latch;
        } else if (item_id == ITEM_TUNE_TURN_QUEUE) {
            g_cfg.ctrl_turn_queue = !g_cfg.ctrl_turn_queue;
        } else if (item_id == ITEM_TUNE_GRACE) {
            g_cfg.ctrl_corner_grace = (g_cfg.ctrl_corner_grace + d + 3) % 3;
        }
        persist_port_prefs(false);
        menu_port_refresh_page(cpu, eng, page, page_id);
        return true;
    }

    case MENU_PAGE_PORT_TOUCH: {
        if (item_id == ITEM_TOUCH_DECK_STYLE) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_DECK_STYLE);
            return true;
        }
        int d = selector_delta(cpu, item);
        if (d == 0) return true;
        android_bridge_get_touch_config(&s_touch_cfg);
        if (item_id == ITEM_TOUCH_MODE) {
            s_touch_cfg.touch_mode = (s_touch_cfg.touch_mode + d + 3) % 3;
        } else if (item_id == ITEM_TOUCH_LAYOUT) {
            s_touch_cfg.touch_layout = (s_touch_cfg.touch_layout + d + 3) % 3;
        } else if (item_id == ITEM_TOUCH_WIDE_LR) {
            s_touch_cfg.smart_dpad = !s_touch_cfg.smart_dpad;
        } else if (item_id == ITEM_TOUCH_HAPTICS) {
            s_touch_cfg.haptics = !s_touch_cfg.haptics;
        }
        persist_port_prefs(false);
        menu_port_refresh_page(cpu, eng, page, page_id);
        return true;
    }

    case MENU_PAGE_PORT_DECK_STYLE: {
        android_bridge_get_touch_config(&s_touch_cfg);
        if (item_id == ITEM_DECK_SIZE) {
            int32_t step = fx12_trunc((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            s_touch_cfg.touch_scale = clamp_i(80 + step * 5, 80, 125);
            persist_port_prefs(false);
            menu_port_refresh_page(cpu, eng, page, page_id);
            return true;
        }
        if (item_id == ITEM_DECK_ALPHA) {
            int32_t step = fx12_trunc((int32_t)gcall1(cpu, FN_SLIDER_GET_VALUE, item));
            s_touch_cfg.touch_opacity = clamp_i(30 + step * 5, 30, 100);
            persist_port_prefs(false);
            menu_port_refresh_page(cpu, eng, page, page_id);
            return true;
        }
        int d = selector_delta(cpu, item);
        if (d == 0) return true;
        if (item_id == ITEM_DECK_EXTRA_KEYS) {
            s_touch_cfg.extra_buttons = !s_touch_cfg.extra_buttons;
        } else if (item_id == ITEM_DECK_MIRROR) {
            s_touch_cfg.touch_mirror = !s_touch_cfg.touch_mirror;
        }
        persist_port_prefs(false);
        menu_port_refresh_page(cpu, eng, page, page_id);
        return true;
    }

    case MENU_PAGE_PORT_GAME_FILES: {
        if (item_id == ITEM_FILES_EXPORT_SAVES) {
            gcall1(cpu, FN_ENGINE_SAVE_SETTINGS_L, eng);
            android_bridge_request_file_action(ANDROID_FILE_ACT_EXPORT_SAVES);
            return true;
        }
        if (item_id == ITEM_FILES_IMPORT_SAVES) {
            android_bridge_request_file_action(ANDROID_FILE_ACT_IMPORT_SAVES);
            return true;
        }
        if (item_id == ITEM_FILES_IMPORT_PKG) {
            android_bridge_request_file_action(ANDROID_FILE_ACT_IMPORT_PKG);
            return true;
        }
        if (item_id == ITEM_FILES_IMPORT_FOLDER) {
            android_bridge_request_file_action(ANDROID_FILE_ACT_IMPORT_FOLDER);
            return true;
        }
        if (item_id == ITEM_FILES_REMOVE) {
            push_page_id(cpu, eng, MENU_PAGE_PORT_REMOVE_CONFIRM);
            return true;
        }
        return true;
    }

    case MENU_PAGE_PORT_REMOVE_CONFIRM: {
        if (item_id == ITEM_FILES_REMOVE_YES) {
            android_bridge_request_file_action(ANDROID_FILE_ACT_REMOVE_FILES);
            return true;
        }
        pop_page(cpu, eng);
        return true;
    }

    case MENU_PAGE_PORT_MULTIPLAYER: {
        if (item_id == ITEM_MP_NAME) {
#ifdef __ANDROID__
            android_bridge_request_file_action(ANDROID_FILE_ACT_EDIT_MP_NAME);
#else
            static const char *const k_presets[] = {
                "Snakes", "Player 1", "Player 2", "N-Gage", "Nokia"
            };
            int cur = -1;
            for (int i = 0; i < 5; i++) {
                if (strcmp(g_cfg.mp_player_name, k_presets[i]) == 0) { cur = i; break; }
            }
            const char *next = k_presets[(cur + 1) % 5];
            snprintf(g_cfg.mp_player_name, sizeof(g_cfg.mp_player_name), "%s", next);
            lan_comms_set_player_name(g_cfg.mp_player_name);
            if (eng != 0) mem_w8(eng + 0x9C1u, 0u);
            persist_port_prefs(false);
            menu_port_refresh_page(cpu, eng, page, page_id);
#endif
            return true;
        }
        if (item_id == ITEM_MP_DIRECT_IP) {
#ifdef __ANDROID__
            android_bridge_request_file_action(ANDROID_FILE_ACT_EDIT_MP_IP);
#else
            if (g_cfg.mp_direct_ip[0] != '\0') {
                g_cfg.mp_direct_ip[0] = '\0';
            } else {
                snprintf(g_cfg.mp_direct_ip, sizeof(g_cfg.mp_direct_ip), "127.0.0.1");
            }
            lan_comms_set_direct_ip(g_cfg.mp_direct_ip);
            persist_port_prefs(false);
            menu_port_refresh_page(cpu, eng, page, page_id);
#endif
            return true;
        }
        if (item_id == ITEM_MP_PORT) {
            int d = selector_delta(cpu, item);
            if (d != 0) {
                static const int k_ports[] = { 26450, 26451, 26452, 26453 };
                int idx = 0;
                for (int i = 0; i < 4; i++) {
                    if (g_cfg.mp_port == k_ports[i]) { idx = i; break; }
                }
                idx = (idx + d + 4) % 4;
                g_cfg.mp_port = k_ports[idx];
                lan_comms_set_port(g_cfg.mp_port);
                persist_port_prefs(false);
                menu_port_refresh_page(cpu, eng, page, page_id);
            }
            return true;
        }
        return true;
    }

    case MENU_PAGE_PORT_SEND_GAME: {
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
        if (item_id == ITEM_SEND_SHARE) {
            int state = ANDROID_SEND_STATE_IDLE;
            android_bridge_get_send_game_status(&state, NULL, NULL, 0);
            if (state != ANDROID_SEND_STATE_WORKING) {
                android_bridge_request_file_action(ANDROID_FILE_ACT_SEND_GAME);
            }
            return true;
        }
#else
        if (item_id == ITEM_SEND_SHARE) {
            pc_send_game_toggle_lan();
            update_send_game_widgets();
            g_rt.frame_dirty = true;
            return true;
        }
        if (item_id == ITEM_SEND_SAVE) {
            pc_send_game_save_zip_dialog();
            update_send_game_widgets();
            g_rt.frame_dirty = true;
            return true;
        }
        if (item_id == ITEM_SEND_ALT) {
            if (pc_send_game_is_lan_active()) {
                pc_send_game_copy_url();
            } else {
                pc_send_game_open_folder();
            }
            update_send_game_widgets();
            g_rt.frame_dirty = true;
            return true;
        }
#endif
        return true;
    }

    default:
        return false;
    }
}

/* ================= Async Platform Bridge Sync ================= */
void menu_port_poll_bridge(Cpu *cpu) {
    if (!menu_port_is_enabled()) return;
    bool dirty = false;

    if (android_bridge_poll_reload_saves() && s_eng_va != 0) {
        gcall1(cpu, FN_ENGINE_LOAD_SETTINGS_TRAP, s_eng_va);
        dirty = true;
    }
    if (android_bridge_poll_files_status_dirty()) {
        update_files_status_string();
        dirty = true;
    }
    if (android_bridge_poll_send_game_dirty()) {
        update_send_game_widgets();
        dirty = true;
    }
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    {
        bool send_visible = false;
        if (s_eng_va != 0) {
            uint32_t mgr = mem_r32(s_eng_va + ENG_OFF_MENU_MGR);
            if (mgr != 0 && mem_r32(mgr + 0x14u) == 0 &&
                (gcall1(cpu, FN_MENU_IS_ACTIVE, mgr) & 0xFFu) != 0) {
                uint32_t top_pg = gcall1(cpu, FN_MENU_GET_TOP_PAGE, mgr);
                if (top_pg != 0 && mem_r32(top_pg + 0x1Cu) == MENU_PAGE_PORT_SEND_GAME &&
                    mem_r8(top_pg + 0x120u) == 0) {
                    send_visible = true;
                }
            }
        }
        pc_send_game_set_page_visible(send_visible);
    }
    if (pc_send_game_poll_dirty()) {
        update_send_game_widgets();
        dirty = true;
    }
#endif
    {
        char mp_name[32], mp_ip[64];
        int  mp_port = g_cfg.mp_port;
        if (android_bridge_poll_mp_config(mp_name, sizeof(mp_name), mp_ip, sizeof(mp_ip), &mp_port)) {
            if (mp_name[0]) {
                snprintf(g_cfg.mp_player_name, sizeof(g_cfg.mp_player_name), "%s", mp_name);
                lan_comms_set_player_name(g_cfg.mp_player_name);
                if (s_eng_va != 0) mem_w8(s_eng_va + 0x9C1u, 0u);
            }
            snprintf(g_cfg.mp_direct_ip, sizeof(g_cfg.mp_direct_ip), "%s", mp_ip);
            lan_comms_set_direct_ip(g_cfg.mp_direct_ip);
            if (mp_port >= 1024 && mp_port <= 65535) {
                g_cfg.mp_port = mp_port;
                lan_comms_set_port(g_cfg.mp_port);
            }
            update_all_dynamic_strings();
            dirty = true;
        }
    }
    if (dirty) {
        g_rt.frame_dirty = true;
    }
}

/* ================= Gear Button / F2 Shortcut ================= */
static bool is_settings_page_id(uint32_t id) {
    return id == 0x03EBu || id == 0x040Au || id == 0x03F0u || id == 0x03EEu ||
           (id >= MENU_PAGE_PORT_VISUALS && id <= MENU_PAGE_PORT_MULTIPLAYER);
}

void menu_port_open_settings(Cpu *cpu) {
    if (!menu_port_is_enabled() || s_eng_va == 0) return;
    uint32_t mgr = mem_r32(s_eng_va + ENG_OFF_MENU_MGR);
    if (mgr == 0) return;

    if ((gcall1(cpu, FN_MENU_IS_ACTIVE, mgr) & 0xFFu) != 0) {
        if (mem_r32(mgr + 0x14u) != 0) return; /* mid-transition */
        uint32_t top_pg = gcall1(cpu, FN_MENU_GET_TOP_PAGE, mgr);
        uint32_t top_id = (top_pg != 0) ? mem_r32(top_pg + 0x1Cu) : 0u;
        if (is_settings_page_id(top_id)) {
            if (top_id == 0x03EBu || top_id == 0x040Au) {
                gcall1(cpu, FN_ENGINE_SAVE_SETTINGS_L, s_eng_va);
            }
            pop_page(cpu, s_eng_va);
        } else if (top_id == 0x03F1u || top_id == 0x045Cu) {
            push_page_id(cpu, s_eng_va, 0x040Au);
        } else {
            push_page_id(cpu, s_eng_va, 0x03EBu);
        }
        g_rt.frame_dirty = true;
        return;
    }

    uint32_t state = mem_r32(s_eng_va + ENG_OFF_STATE);
    if (state == 2u) {
        /* Pause active gameplay via Snakes' real pause routine, then push Pause Options (0x040A) */
        gcall1(cpu, FN_ENGINE_REQUEST_PAUSE, s_eng_va);
        uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, 0x040Au);
        if (pg != 0) {
            gcall3(cpu, FN_MENU_PUSH_PAGE, mgr, pg, 0u);
            uint32_t s[16];
            memcpy(s, cpu->r, sizeof(s));
            cpu->r[0] = pg;
            decomp_menu_page_start_enter_all(cpu);
            memcpy(cpu->r, s, sizeof(s));
        }
        g_rt.frame_dirty = true;
    } else if (state == 19u) {
        /* Attract demo -> drop cleanly to Main Menu and open Settings */
        gcall2(cpu, FN_ENGINE_ON_FOCUS_LOST, s_eng_va, 0u);
        uint32_t pg = gcall2(cpu, FN_MENU_FIND_PAGE, mgr, 0x03EBu);
        if (pg != 0) {
            gcall3(cpu, FN_MENU_PUSH_PAGE, mgr, pg, 0u);
            uint32_t s[16];
            memcpy(s, cpu->r, sizeof(s));
            cpu->r[0] = pg;
            decomp_menu_page_start_enter_all(cpu);
            memcpy(cpu->r, s, sizeof(s));
        }
        g_rt.frame_dirty = true;
    }
}

/* ================= Direct Touch / Mouse Input Across ALL Menus ================= */
static uint32_t hit_test_page_widget(uint32_t page, float vx, float vy, float pad_x, float pad_y) {
    uint32_t arr = mem_r32(page + 0x130u);
    if (arr == 0) return 0;

    uint32_t best = 0;
    float best_dy = 1e9f;
    for (uint32_t idx = 0; idx < 64u; idx++) {
        uint32_t it = mem_r32(arr + idx * 4u);
        if (it == 0) break;
        if (mem_r8(it + 0x18u) == 0 || mem_r8(it + 0x19u) == 0) continue;

        float x = (float)(int32_t)mem_r32(it + 0xECu);
        float y = (float)(int32_t)mem_r32(it + 0xE8u);
        float w = (float)(int32_t)mem_r32(it + 0xF0u);
        float h = (float)(int32_t)mem_r32(it + 0xF4u);
        if (w <= 0.0f || h <= 0.0f) continue;

        if (vx >= x - pad_x && vx <= x + w + pad_x &&
            vy >= y - pad_y && vy <= y + h + pad_y) {
            float cy = y + h * 0.5f;
            float dy = fabsf(vy - cy);
            if (dy < best_dy) {
                best_dy = dy;
                best = it;
            }
        }
    }
    return best;
}

static void apply_slider_pointer(Cpu *cpu, uint32_t mgr, uint32_t page, uint32_t slider, float vx) {
    float x = (float)(int32_t)mem_r32(slider + 0xECu);
    float w = (float)(int32_t)mem_r32(slider + 0xF0u);
    int32_t num_steps = (int32_t)mem_r32(slider + 0x12Cu);
    int32_t min_fp    = (int32_t)mem_r32(slider + 0x130u);
    int32_t max_fp    = (int32_t)mem_r32(slider + 0x134u);
    int32_t step_fp   = (int32_t)mem_r32(slider + 0x138u);
    if (num_steps <= 0 || step_fp <= 0) return;

    float bar_x0 = x + w * 0.5f;
    float bar_x1 = x + w - 4.0f;
    float bar_w  = bar_x1 - bar_x0;
    if (bar_w <= 1.0f) return;

    float t = (vx - bar_x0) / bar_w;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    int step_idx = (int)floorf(t * (float)num_steps);
    if (step_idx >= num_steps) step_idx = num_steps - 1;
    if (step_idx < 0) step_idx = 0;

    int32_t new_val = min_fp + step_idx * step_fp;
    if (new_val < min_fp) new_val = min_fp;
    if (new_val > max_fp) new_val = max_fp;

    int32_t old_val = (int32_t)mem_r32(slider + 0x13Cu);
    if (new_val == old_val) return;

    gcall2(cpu, FN_SLIDER_SET_VALUE, slider, (uint32_t)new_val);
    uint32_t obs = mem_r32(mgr + 0x1Cu);
    if (obs != 0) {
        vcall2(cpu, obs, 0x20u, 0x0Du, 1u); /* native menu click SFX */
        vcall2(cpu, obs, 0x08u, page, slider); /* CgameEngine::OnButtonPressed */
    }
    g_rt.frame_dirty = true;
}

static void send_menu_key_tap(Cpu *cpu, uint32_t mgr, uint32_t sym_key) {
    gcall4(cpu, FN_MENU_HANDLE_KEY, mgr, sym_key, 1u, 0u);
    gcall4(cpu, FN_MENU_HANDLE_KEY, mgr, sym_key, 0u, 0u);
    g_rt.frame_dirty = true;
}

static void clear_pointer_state(void) {
    s_ptr_page        = 0;
    s_ptr_item        = 0;
    s_ptr_slider      = 0;
    s_ptr_empty_page  = 0;
    s_ptr_splash_down = false;
}

bool menu_port_handle_pointer(Cpu *cpu, int ev_type, float norm_x, float norm_y,
                              int vp_w, int vp_h) {
    if (s_eng_va == 0 || vp_w <= 0 || vp_h <= 0) {
        if (ev_type == 2) clear_pointer_state();
        return false;
    }

    uint32_t mgr = mem_r32(s_eng_va + ENG_OFF_MENU_MGR);
    if (mgr == 0) {
        if (ev_type == 2) clear_pointer_state();
        return false;
    }

    uint32_t exiting  = mem_r32(mgr + 0x14u);
    uint32_t stack    = mem_r32(mgr + 0x10u);
    uint32_t top_node = (stack != 0) ? mem_r32(stack + 4u) : 0u;
    uint32_t page     = (top_node != 0) ? mem_r32(top_node + 0x10u) : 0u;

    /* No menu active -> allow tap-to-continue on Boot Splash / Tutorial Briefing / Level Intro / Complete / Life Lost / Game Over / Credits / Attract Demo */
    if (exiting == 0 && page == 0) {
        uint32_t state = mem_r32(s_eng_va + ENG_OFF_STATE);
        bool tap_screen = (state == 0u || state == 5u || state == 6u || state == 7u ||
                           state == 8u || state == 9u || state == 10u ||
                           state == 13u || state == 14u || state == 15u ||
                           state == 16u || state == 17u || state == 18u || state == 19u);
        if (!tap_screen) {
            clear_pointer_state();
            return false;
        }
        if (ev_type == 0) {
            s_ptr_splash_down = true;
            return true;
        }
        if (ev_type == 2 && s_ptr_splash_down) {
            s_ptr_splash_down = false;
            AndroidTouchConfig tc;
            android_bridge_get_touch_config(&tc);
            if (tc.haptics) android_bridge_push_haptic(HAPTIC_UI_TAP);
            if (state == 18u) {
                /* Credits exits on Right Softkey (0xA5) / '7' */
                rt_send_key(cpu, 165, 0xF843, 3);
                rt_send_key(cpu, 165, 0xF843, 1);
                rt_send_key(cpu, 165, 0xF843, 2);
            } else {
                rt_send_key(cpu, 167, 0xF845, 3);
                rt_send_key(cpu, 167, 0xF845, 1);
                rt_send_key(cpu, 167, 0xF845, 2);
            }
            return true;
        }
        return s_ptr_splash_down;
    }

    /* Consume pointer while page slide animation is in progress */
    if (exiting != 0 || (page != 0 && mem_r8(page + 0x120u) != 0)) {
        if (ev_type == 2) clear_pointer_state();
        return true;
    }

    float pl, pr, pt, pb;
    gl_renderer_get_proj_rect(vp_w, vp_h, &pl, &pr, &pt, &pb);
    float vx = pl + norm_x * (pr - pl);
    float vy = pt + norm_y * (pb - pt);

    if (ev_type == 0) { /* DOWN */
        clear_pointer_state();
        uint32_t focused = mem_r32(mgr + 0x20u);
        if (focused == 0) {
            /* Info/confirmation screen with no selectable widgets -> tap anywhere advances */
            s_ptr_empty_page = page;
            return true;
        }

        uint32_t hit = hit_test_page_widget(page, vx, vy, 10.0f, 1.5f);
        if (hit == 0) return true;

        if (hit != focused) {
            gcall2(cpu, FN_MENU_SET_FOCUSED_WIDGET, mgr, hit);
            g_rt.frame_dirty = true;
        }

        s_ptr_page = page;
        s_ptr_item = hit;

        uint32_t vtbl = mem_r32(hit);
        if (vtbl == VTBL_SLIDER) {
            float x = (float)(int32_t)mem_r32(hit + 0xECu);
            float w = (float)(int32_t)mem_r32(hit + 0xF0u);
            if (vx >= x + w * 0.5f - 8.0f) {
                s_ptr_slider = hit;
                apply_slider_pointer(cpu, mgr, page, hit, vx);
            }
        }
        return true;
    }

    if (ev_type == 1) { /* MOVE / DRAG */
        if (s_ptr_slider != 0 && s_ptr_page == page) {
            apply_slider_pointer(cpu, mgr, page, s_ptr_slider, vx);
            return true;
        }
        return (s_ptr_item != 0 || s_ptr_empty_page != 0);
    }

    if (ev_type == 2) { /* UP */
        uint32_t down_page   = s_ptr_page;
        uint32_t down_item   = s_ptr_item;
        uint32_t down_slider = s_ptr_slider;
        uint32_t empty_page  = s_ptr_empty_page;
        clear_pointer_state();

        if (empty_page == page && mem_r32(mgr + 0x20u) == 0) {
            uint32_t stk = mem_r32(mgr + 0x10u);
            uint32_t before_top = (stk != 0) ? mem_r32(stk + 4u) : 0u;
            send_menu_key_tap(cpu, mgr, 0xA7u);
            uint32_t after_top = (stk != 0) ? mem_r32(stk + 4u) : 0u;
            if (after_top == before_top && mem_r32(mgr + 0x14u) == 0) {
                send_menu_key_tap(cpu, mgr, 0xA5u);
            }
            return true;
        }
        if (down_slider != 0 && down_page == page) {
            float x = (float)(int32_t)mem_r32(down_slider + 0xECu);
            float w = (float)(int32_t)mem_r32(down_slider + 0xF0u);
            if (vx >= x + w * 0.5f - 6.0f) {
                apply_slider_pointer(cpu, mgr, page, down_slider, vx);
            }
            return true;
        }
        if (down_item == 0 || down_page != page) return true;
        if (mem_r8(down_item + 0x18u) == 0 || mem_r8(down_item + 0x19u) == 0) return true;

        float x = (float)(int32_t)mem_r32(down_item + 0xECu);
        float y = (float)(int32_t)mem_r32(down_item + 0xE8u);
        float w = (float)(int32_t)mem_r32(down_item + 0xF0u);
        float h = (float)(int32_t)mem_r32(down_item + 0xF4u);

        if (vx < x - 16.0f || vx > x + w + 16.0f || vy < y - 8.0f || vy > y + h + 8.0f) {
            return true; /* Finger dragged off button -> cancel tap */
        }

        if (mem_r32(mgr + 0x20u) != down_item) {
            gcall2(cpu, FN_MENU_SET_FOCUSED_WIDGET, mgr, down_item);
        }

        uint32_t vtbl = mem_r32(down_item);
        if (vtbl == VTBL_SELECTOR || vtbl == VTBL_SIDETAB_SEL) {
            uint32_t page_id = mem_r32(page + 0x1Cu);
            uint32_t item_id = mem_r32(down_item + 0x1Cu);
            if (page_id == 0x410u && item_id == 0x54u) {
                /* SP Level Select: left/right arrows cycle levels, center starts level! */
                if (vx < x + 26.0f)           send_menu_key_tap(cpu, mgr, 0x0Eu);
                else if (vx > x + w - 26.0f)  send_menu_key_tap(cpu, mgr, 0x0Fu);
                else                          send_menu_key_tap(cpu, mgr, 0xA7u);
            } else {
                /* Option / Lobby selectors: left arrow goes back, center/right goes forward */
                if (vx < x + 32.0f)           send_menu_key_tap(cpu, mgr, 0x0Eu);
                else                          send_menu_key_tap(cpu, mgr, 0x0Fu);
            }
            return true;
        }

        if (vtbl == VTBL_LISTBOX) {
            /* Select tapped row inside CMenuListBox */
            uint32_t list = mem_r32(down_item + 0x13Cu);
            if (list != 0) {
                int32_t scroll = (int32_t)mem_r32(down_item + 0x130u);
                int32_t row = (int32_t)((vy - y) / 20.0f);
                if (row < 0) row = 0;
                int32_t target = scroll + row;
                uint32_t node = mem_r32(list + 8u);
                int32_t cur = 0;
                while (node != 0 && cur < target) {
                    node = mem_r32(node + 8u);
                    cur++;
                }
                if (node != 0) {
                    mem_w32(down_item + 0x144u, node);
                    mem_w8(down_item + 0x138u, 1u);
                    send_menu_key_tap(cpu, mgr, 0xA7u);
                }
            }
            return true;
        }

        /* Standard buttons, hilite buttons, sidetab buttons, keybinds, edit fields */
        if (vtbl == VTBL_BUTTON || vtbl == VTBL_HILITE_BTN ||
            vtbl == VTBL_SIDETAB_BTN || vtbl == VTBL_KEYBIND ||
            vtbl == VTBL_SPRITE_EDIT || vtbl == VTBL_SPRITE_DATE_EDIT) {
            send_menu_key_tap(cpu, mgr, 0xA7u);
        }
        return true;
    }

    return true;
}
