#include "hooks.h"
#include "i18n.h"
#include "mem.h"
#include "hle.h"
#include "../renderer/gl_renderer.h"
#include "../net/lan_comms.h"
#include "../platform/web_bridge.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>

PortConfig g_cfg;

#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdlib.h>

static int s_pending_haptic = HAPTIC_NONE;

void hooks_init_defaults(void) {
    g_cfg.hd_renderer       = true;
    g_cfg.widescreen        = true;
    g_cfg.hq_audio          = true;
    g_cfg.audio_reverb      = true;
    g_cfg.audio_volume      = 100;
    g_cfg.hd_font           = true;
    g_cfg.interp_60fps      = true;
    g_cfg.hd_fog            = true;
    g_cfg.hd_shaders        = true;
    g_cfg.hd_bloom          = true;
    g_cfg.msaa_samples      = 4;
    g_cfg.show_fps          = false;
    g_cfg.hd_sprites        = 2;
    g_cfg.smooth_sprites    = false;
    g_cfg.skip_intro        = false;
    g_cfg.dump_dl_stats     = false;
#ifdef __EMSCRIPTEN__
    /* Match Android default: Crisp controls (T0 low-latency pivot, tap latch, turn queue) */
    g_cfg.ctrl_tap_latch    = true;
    g_cfg.ctrl_turn_queue   = true;
    g_cfg.ctrl_corner_grace = 0;
    g_cfg.ctrl_steer_mode   = 0;
    g_cfg.ctrl_turn_snap    = 65;
    g_cfg.ctrl_cam_stiffness= 75;
    g_cfg.ctrl_low_latency  = true;
#else
    g_cfg.ctrl_tap_latch    = false;
    g_cfg.ctrl_turn_queue   = false;
    g_cfg.ctrl_corner_grace = 0;
    g_cfg.ctrl_steer_mode   = 0;
    g_cfg.ctrl_turn_snap    = 0;
    g_cfg.ctrl_cam_stiffness= 35;
    g_cfg.ctrl_low_latency  = false;
#endif
    snprintf(g_cfg.mp_player_name, sizeof(g_cfg.mp_player_name), "Snakes");
    g_cfg.mp_direct_ip[0]   = '\0';
    g_cfg.mp_port           = LAN_COMMS_DEFAULT_PORT;
    s_pending_haptic        = HAPTIC_NONE;
}

void hooks_apply_visual_preset(VisualPreset preset) {
    if (preset == VISUAL_PRESET_VANILLA) {
        g_cfg.hd_renderer    = false;
        g_cfg.widescreen     = false;
        g_cfg.interp_60fps   = false;
        g_cfg.hd_fog         = false;
        g_cfg.hd_shaders     = false;
        g_cfg.hd_bloom       = false;
        g_cfg.msaa_samples   = 0;
        g_cfg.hd_font        = false;
        g_cfg.hd_sprites     = 0;
        g_cfg.smooth_sprites = false;
    } else if (preset == VISUAL_PRESET_UPGRADED) {
        g_cfg.hd_renderer    = true;
        g_cfg.widescreen     = true;
        g_cfg.interp_60fps   = true;
        g_cfg.hd_fog         = true;
        g_cfg.hd_shaders     = true;
        g_cfg.hd_bloom       = true;
        g_cfg.msaa_samples   = 4;
        g_cfg.hd_font        = true;
        g_cfg.hd_sprites     = 2;
        g_cfg.smooth_sprites = false;
    }
}

VisualPreset hooks_get_visual_preset(void) {
    if (!g_cfg.hd_renderer && !g_cfg.widescreen && !g_cfg.interp_60fps &&
        !g_cfg.hd_fog && !g_cfg.hd_shaders && !g_cfg.hd_bloom &&
        g_cfg.msaa_samples == 0 && !g_cfg.hd_font && g_cfg.hd_sprites == 0) {
        return VISUAL_PRESET_VANILLA;
    }
    if (g_cfg.hd_renderer && g_cfg.widescreen && g_cfg.interp_60fps &&
        g_cfg.hd_fog && g_cfg.hd_shaders && g_cfg.hd_bloom &&
        g_cfg.msaa_samples == 4 && g_cfg.hd_font && g_cfg.hd_sprites == 2) {
        return VISUAL_PRESET_UPGRADED;
    }
    return VISUAL_PRESET_CUSTOM;
}

const char *hooks_visual_preset_name(VisualPreset preset) {
    switch (preset) {
        case VISUAL_PRESET_VANILLA:  return i18n_ui("preset_vanilla");
        case VISUAL_PRESET_UPGRADED: return i18n_ui("preset_upgraded");
        default:                     return i18n_ui("preset_custom");
    }
}

void hooks_apply_controls_preset(ControlsPreset preset) {
    if (preset == CTRL_PRESET_ORIGINAL) {
        g_cfg.ctrl_tap_latch     = false;
        g_cfg.ctrl_turn_queue    = false;
        g_cfg.ctrl_corner_grace  = 0;
        g_cfg.ctrl_steer_mode    = 0;
        g_cfg.ctrl_turn_snap     = 0;
        g_cfg.ctrl_cam_stiffness = 35;
        g_cfg.ctrl_low_latency   = false;
    } else if (preset == CTRL_PRESET_CRISP) {
        g_cfg.ctrl_tap_latch     = true;
        g_cfg.ctrl_turn_queue    = true;
        g_cfg.ctrl_corner_grace  = 0;
        g_cfg.ctrl_steer_mode    = 0;
        g_cfg.ctrl_turn_snap     = 65;
        g_cfg.ctrl_cam_stiffness = 75;
        g_cfg.ctrl_low_latency   = true;
    } else if (preset == CTRL_PRESET_ARCADE) {
        g_cfg.ctrl_tap_latch     = true;
        g_cfg.ctrl_turn_queue    = true;
        g_cfg.ctrl_corner_grace  = 0;
        g_cfg.ctrl_steer_mode    = 1;
        g_cfg.ctrl_turn_snap     = 100;
        g_cfg.ctrl_cam_stiffness = 95;
        g_cfg.ctrl_low_latency   = true;
    }
}

ControlsPreset hooks_get_controls_preset(void) {
    if (!g_cfg.ctrl_tap_latch && !g_cfg.ctrl_turn_queue && g_cfg.ctrl_corner_grace == 0 &&
        g_cfg.ctrl_steer_mode == 0 && g_cfg.ctrl_turn_snap == 0 &&
        g_cfg.ctrl_cam_stiffness == 35 && !g_cfg.ctrl_low_latency) {
        return CTRL_PRESET_ORIGINAL;
    }
    if (g_cfg.ctrl_tap_latch && g_cfg.ctrl_turn_queue && g_cfg.ctrl_corner_grace == 0 &&
        g_cfg.ctrl_steer_mode == 0 && g_cfg.ctrl_turn_snap == 65 &&
        g_cfg.ctrl_cam_stiffness == 75 && g_cfg.ctrl_low_latency) {
        return CTRL_PRESET_CRISP;
    }
    if (g_cfg.ctrl_tap_latch && g_cfg.ctrl_turn_queue && g_cfg.ctrl_corner_grace == 0 &&
        g_cfg.ctrl_steer_mode == 1 && g_cfg.ctrl_turn_snap == 100 &&
        g_cfg.ctrl_cam_stiffness == 95 && g_cfg.ctrl_low_latency) {
        return CTRL_PRESET_ARCADE;
    }
    return CTRL_PRESET_CUSTOM;
}

const char *hooks_controls_preset_name(ControlsPreset preset) {
    switch (preset) {
        case CTRL_PRESET_ORIGINAL: return i18n_ui("preset_original");
        case CTRL_PRESET_CRISP:    return i18n_ui("preset_crisp");
        case CTRL_PRESET_ARCADE:   return i18n_ui("preset_arcade");
        default:                   return i18n_ui("preset_custom");
    }
}

const char *hooks_sprite_mode_name(int mode) {
    switch (mode) {
        case SPRITE_MODE_PIXEL:   return i18n_ui("sprite_pixel");
        case SPRITE_MODE_SMOOTH:  return i18n_ui("sprite_smooth");
        case SPRITE_MODE_4XBRZ:   return i18n_ui("sprite_4xbrz");
        case SPRITE_MODE_6XBRZ:   return i18n_ui("sprite_6xbrz");
        case SPRITE_MODE_BICUBIC: return i18n_ui("sprite_bicubic");
        case SPRITE_MODE_JINC:    return i18n_ui("sprite_jinc");
        case SPRITE_MODE_MMPX:    return i18n_ui("sprite_mmpx");
        default:                  return i18n_ui("sprite_4xbrz");
    }
}

void hooks_push_haptic(int event_id) {
    if (event_id > s_pending_haptic) {
        s_pending_haptic = event_id;
    }
}

int hooks_pop_haptic(void) {
    int ev = s_pending_haptic;
    s_pending_haptic = HAPTIC_NONE;
    return ev;
}

static int clamp_int(int v, int lo, int hi) {
    return (v < lo) ? lo : (v > hi ? hi : v);
}

static int sanitize_msaa(int v) {
    if (v <= 0) return 0;
    if (v <= 2) return 2;
    return 4;
}

static bool parse_ini_bool(const char *val) {
    return (val[0] == '1' || val[0] == 't' || val[0] == 'T' || val[0] == 'y' || val[0] == 'Y');
}

bool hooks_load_ini(const char *save_dir) {
    if (!save_dir || !save_dir[0]) return false;
    char path[600];
    snprintf(path, sizeof(path), "%s/snakes.ini", save_dir);
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool saw_hd_sprites = false;
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0' || *p == '#' || *p == ';' || *p == '[') continue;
        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = p;
        char *ke = eq - 1;
        while (ke >= k && isspace((unsigned char)*ke)) *ke-- = '\0';
        char *v = eq + 1;
        while (*v && isspace((unsigned char)*v)) v++;
        char *ve = v + strlen(v) - 1;
        while (ve >= v && isspace((unsigned char)*ve)) *ve-- = '\0';

        if      (SDL_strcasecmp(k, "hd_renderer") == 0)        g_cfg.hd_renderer       = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "widescreen") == 0)         g_cfg.widescreen        = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "hq_audio") == 0)           g_cfg.hq_audio          = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "audio_reverb") == 0)       g_cfg.audio_reverb      = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "audio_volume") == 0)       g_cfg.audio_volume      = clamp_int(atoi(v), 0, 100);
        else if (SDL_strcasecmp(k, "hd_font") == 0)            g_cfg.hd_font           = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "interp_60fps") == 0)       g_cfg.interp_60fps      = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "hd_fog") == 0)             g_cfg.hd_fog            = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "hd_shaders") == 0)         g_cfg.hd_shaders        = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "hd_bloom") == 0)           g_cfg.hd_bloom          = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "msaa_samples") == 0)       g_cfg.msaa_samples      = sanitize_msaa(atoi(v));
        else if (SDL_strcasecmp(k, "show_fps") == 0)           g_cfg.show_fps          = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "hd_sprites") == 0) {
            g_cfg.hd_sprites = clamp_int(atoi(v), 0, SPRITE_MODE_COUNT - 1);
            g_cfg.smooth_sprites = (g_cfg.hd_sprites == SPRITE_MODE_SMOOTH);
            saw_hd_sprites = true;
        } else if (SDL_strcasecmp(k, "smooth_sprites") == 0) {
            g_cfg.smooth_sprites = parse_ini_bool(v);
            if (!saw_hd_sprites && g_cfg.smooth_sprites) g_cfg.hd_sprites = SPRITE_MODE_SMOOTH;
        }
        else if (SDL_strcasecmp(k, "skip_intro") == 0)         g_cfg.skip_intro        = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "ctrl_tap_latch") == 0)     g_cfg.ctrl_tap_latch    = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "ctrl_turn_queue") == 0)    g_cfg.ctrl_turn_queue   = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "ctrl_corner_grace") == 0)  g_cfg.ctrl_corner_grace = clamp_int(atoi(v), 0, 2);
        else if (SDL_strcasecmp(k, "ctrl_steer_mode") == 0)    g_cfg.ctrl_steer_mode   = clamp_int(atoi(v), 0, 2);
        else if (SDL_strcasecmp(k, "ctrl_turn_snap") == 0)     g_cfg.ctrl_turn_snap    = clamp_int(atoi(v), 0, 100);
        else if (SDL_strcasecmp(k, "ctrl_cam_stiffness") == 0) g_cfg.ctrl_cam_stiffness= clamp_int(atoi(v), 35, 100);
        else if (SDL_strcasecmp(k, "ctrl_low_latency") == 0)   g_cfg.ctrl_low_latency  = parse_ini_bool(v);
        else if (SDL_strcasecmp(k, "mp_player_name") == 0 && v[0]) {
            snprintf(g_cfg.mp_player_name, sizeof(g_cfg.mp_player_name), "%s", v);
        } else if (SDL_strcasecmp(k, "mp_direct_ip") == 0) {
            snprintf(g_cfg.mp_direct_ip, sizeof(g_cfg.mp_direct_ip), "%s", v);
        } else if (SDL_strcasecmp(k, "mp_port") == 0) {
            g_cfg.mp_port = clamp_int(atoi(v), 1024, 65535);
        }
    }
    fclose(f);
    web_bridge_schedule_fs_sync();
    return true;
}

bool hooks_save_ini(const char *save_dir) {
    if (!save_dir || !save_dir[0]) return false;
    SDL_CreateDirectory(save_dir);
    char path[600];
    snprintf(path, sizeof(path), "%s/snakes.ini", save_dir);
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# Snakes HD desktop configuration (CLI flags override these values)\n");
    fprintf(f, "[video]\n");
    fprintf(f, "hd_renderer=%d\n", g_cfg.hd_renderer ? 1 : 0);
    fprintf(f, "widescreen=%d\n", g_cfg.widescreen ? 1 : 0);
    fprintf(f, "hd_font=%d\n", g_cfg.hd_font ? 1 : 0);
    fprintf(f, "interp_60fps=%d\n", g_cfg.interp_60fps ? 1 : 0);
    fprintf(f, "hd_fog=%d\n", g_cfg.hd_fog ? 1 : 0);
    fprintf(f, "hd_shaders=%d\n", g_cfg.hd_shaders ? 1 : 0);
    fprintf(f, "hd_bloom=%d\n", g_cfg.hd_bloom ? 1 : 0);
    fprintf(f, "msaa_samples=%d\n", sanitize_msaa(g_cfg.msaa_samples));
    fprintf(f, "show_fps=%d\n", g_cfg.show_fps ? 1 : 0);
    fprintf(f, "hd_sprites=%d\n", clamp_int(g_cfg.hd_sprites, 0, SPRITE_MODE_COUNT - 1));
    fprintf(f, "smooth_sprites=%d\n", (g_cfg.hd_sprites == SPRITE_MODE_SMOOTH) ? 1 : 0);
    fprintf(f, "skip_intro=%d\n", g_cfg.skip_intro ? 1 : 0);
    fprintf(f, "\n[audio]\n");
    fprintf(f, "hq_audio=%d\n", g_cfg.hq_audio ? 1 : 0);
    fprintf(f, "audio_reverb=%d\n", g_cfg.audio_reverb ? 1 : 0);
    fprintf(f, "audio_volume=%d\n", clamp_int(g_cfg.audio_volume, 0, 100));
    fprintf(f, "\n[controls]\n");
    fprintf(f, "ctrl_tap_latch=%d\n", g_cfg.ctrl_tap_latch ? 1 : 0);
    fprintf(f, "ctrl_turn_queue=%d\n", g_cfg.ctrl_turn_queue ? 1 : 0);
    fprintf(f, "ctrl_corner_grace=%d\n", clamp_int(g_cfg.ctrl_corner_grace, 0, 2));
    fprintf(f, "ctrl_steer_mode=%d\n", clamp_int(g_cfg.ctrl_steer_mode, 0, 2));
    fprintf(f, "ctrl_turn_snap=%d\n", clamp_int(g_cfg.ctrl_turn_snap, 0, 100));
    fprintf(f, "ctrl_cam_stiffness=%d\n", clamp_int(g_cfg.ctrl_cam_stiffness, 35, 100));
    fprintf(f, "ctrl_low_latency=%d\n", g_cfg.ctrl_low_latency ? 1 : 0);
    fprintf(f, "\n[multiplayer]\n");
    fprintf(f, "mp_player_name=%s\n", g_cfg.mp_player_name[0] ? g_cfg.mp_player_name : "Snakes");
    fprintf(f, "mp_direct_ip=%s\n", g_cfg.mp_direct_ip);
    fprintf(f, "mp_port=%d\n", clamp_int(g_cfg.mp_port, 1024, 65535));
    fclose(f);
    web_bridge_schedule_fs_sync();
    return true;
}

void hooks_print_stats(void) {
}
