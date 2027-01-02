#ifndef SNAKES_HOOKS_H
#define SNAKES_HOOKS_H

#include <stdbool.h>
#include <stdint.h>
#include "cpu.h"

/* Runtime feature toggles for Hybrid Phase 2 (live-toggleable via F5-F9 / Android Controls Lab) */
typedef struct PortConfig {
    bool hd_renderer;     /* F5: OpenGL 3.3 HD MSAA renderer vs original 176x208 software */
    bool widescreen;      /* F6: expand 3D frustum horizontally to fill window aspect */
    bool hq_audio;        /* F7: 44.1 kHz 15-voice stereo DSP audio vs raw 8 kHz mono */
    bool audio_reverb;    /* Shift+F7: stereo cyber-arcade room reverb (HQ audio mode) */
    int  audio_volume;    /* 0..100%: host master output volume */
    bool hd_font;         /* F8: FreeType native-HD TTF text vs crisp pixel font */
    bool interp_60fps;    /* F9: smooth 60/120/144+ Hz 3D engine-level high-FPS mode */
    bool hd_fog;          /* F10: smooth per-pixel GPU horizon fog & seamless toroidal wrap */
    bool hd_shaders;      /* Shift+F10: 24-bit 3D lighting, specular/rim & cyber-glass tiles */
    bool hd_bloom;        /* F12: dual-scale neon bloom on 3D arena/wireframes */
    int  msaa_samples;    /* Shift+F5: 0 (Off), 2 (2x), or 4 (4x) MSAA on HD FBO */
    bool show_fps;        /* F4: compact FPS & frame-time HUD overlay */
    int  hd_sprites;      /* Shift+F8: 0=Pixel, 1=Sharp AA, 2=4xBRZ, 3=6xBRZ, 4=Bicubic, 5=Jinc, 6=MMPX */
    bool smooth_sprites;  /* Legacy alias kept synced with hd_sprites >= 1 */
    bool skip_intro;      /* Skip ~22s boot splash logos while still running staged asset loaders */
    bool dump_dl_stats;   /* Diagnostic: log display-list opcode statistics */

    /* Experimental Controls Lab (default values preserve 100% authentic original behavior) */
    bool ctrl_tap_latch;    /* Latch quick taps (<47ms) pressed & released between 21.3Hz ticks */
    bool ctrl_turn_queue;   /* Buffer up to 2 pending turns (hairpin L->L & weave L->R) */
    int  ctrl_corner_grace; /* 0=Off, 1..2=late-turn snap substeps just past tile center */
    int  ctrl_steer_mode;   /* 0=Classic Relative L/R, 1=4-Way Fixed Cam, 2=4-Way Chase Cam */
    int  ctrl_turn_snap;    /* 0..100%: tighten corner spline & speed up head turn rotation */
    int  ctrl_cam_stiffness;/* 35..100%: chase camera angular follow stiffness (35=original 0x599) */
    bool ctrl_low_latency;  /* Visual-synced center turns & zero-lag 60/120 Hz camera lead */

    /* Local Wi-Fi / LAN Multiplayer */
    char mp_player_name[32];
    char mp_direct_ip[64];
    int  mp_port;
} PortConfig;

/* Visual & Controls preset identifiers */
typedef enum VisualPreset {
    VISUAL_PRESET_VANILLA  = 0,
    VISUAL_PRESET_UPGRADED = 1,
    VISUAL_PRESET_CUSTOM   = 2
} VisualPreset;

typedef enum ControlsPreset {
    CTRL_PRESET_ORIGINAL = 0,
    CTRL_PRESET_CRISP    = 1,
    CTRL_PRESET_ARCADE   = 2,
    CTRL_PRESET_CUSTOM   = 3
} ControlsPreset;

typedef enum SpriteUpscaleMode {
    SPRITE_MODE_PIXEL   = 0,
    SPRITE_MODE_SMOOTH  = 1,
    SPRITE_MODE_4XBRZ   = 2,
    SPRITE_MODE_6XBRZ   = 3,
    SPRITE_MODE_BICUBIC = 4,
    SPRITE_MODE_JINC    = 5,
    SPRITE_MODE_MMPX    = 6,
    SPRITE_MODE_COUNT   = 7
} SpriteUpscaleMode;

/* Gameplay & touch haptic events emitted by native runtime (host-only) */
enum {
    HAPTIC_NONE   = 0,
    HAPTIC_PICKUP = 1,
    HAPTIC_BOOST  = 2,
    HAPTIC_COMBO  = 3,
    HAPTIC_WALL   = 4,
    HAPTIC_DEATH  = 5,
    HAPTIC_UI_TAP = 6
};

extern PortConfig g_cfg;

void         hooks_init_defaults(void);
void         hooks_apply_visual_preset(VisualPreset preset);
VisualPreset hooks_get_visual_preset(void);
const char  *hooks_visual_preset_name(VisualPreset preset);
void         hooks_apply_controls_preset(ControlsPreset preset);
ControlsPreset hooks_get_controls_preset(void);
const char  *hooks_controls_preset_name(ControlsPreset preset);
const char  *hooks_sprite_mode_name(int mode);
void         hooks_print_stats(void);
bool         hooks_load_ini(const char *save_dir);
bool         hooks_save_ini(const char *save_dir);

void hooks_push_haptic(int event_id);
int  hooks_pop_haptic(void);

#endif /* SNAKES_HOOKS_H */
