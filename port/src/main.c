#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime/cpu.h"
#include "runtime/mem.h"
#include "runtime/symbian.h"
#include "runtime/hle.h"
#include "runtime/hooks.h"
#include "runtime/i18n.h"
#include "runtime/interp.h"
#include "ui/menu_port_options.h"
#include "renderer/gl_renderer.h"
#include "audio/audio_hq.h"
#include "platform/android_bridge.h"
#include "platform/touch_controls.h"
#include "platform/web_bridge.h"
#include "platform/pc_send_game.h"
#include "net/lan_comms.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#ifdef __ANDROID__
#include <android/log.h>
#define APP_LOG(...) __android_log_print(ANDROID_LOG_INFO, "Snakes", __VA_ARGS__)
#else
#define APP_LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

/* Key entry points discovered in 6r45_1.app */
#define VMA_NEW_APPLICATION 0x1008A1E8u

static SDL_AudioStream *s_audio_stream = NULL;
static int s_audio_rate = 0;
static int s_audio_ch = 0;
static bool s_audio_dev_paused = false;
static bool s_audio_silent_pace = false;
static uint64_t s_last_silent_pcm_us = 0;
static float s_raw_host_gain = 1.0f;
static FILE *s_wav_file = NULL;
static uint32_t s_wav_bytes = 0;
static int s_wav_rate = 8000;
static int s_wav_ch = 1;

/* ================= SDL3 Gamepad State ================= */
#define MAX_GAMEPADS 4
static SDL_Gamepad *s_gamepads[MAX_GAMEPADS];
static bool s_stick_dir[4] = { false, false, false, false }; /* Left, Right, Up, Down */
static bool s_trig_state[2] = { false, false };              /* LT, RT */

static void gamepad_sync_count(void) {
    int count = 0;
    for (int i = 0; i < MAX_GAMEPADS; i++) {
        if (s_gamepads[i]) count++;
    }
    android_bridge_set_gamepad_count(count);
}

static void gamepad_open(SDL_JoystickID jid) {
    for (int i = 0; i < MAX_GAMEPADS; i++) {
        if (s_gamepads[i] && SDL_GetGamepadID(s_gamepads[i]) == jid) return;
    }
    for (int i = 0; i < MAX_GAMEPADS; i++) {
        if (!s_gamepads[i]) {
            s_gamepads[i] = SDL_OpenGamepad(jid);
            if (s_gamepads[i]) {
                APP_LOG("[INPUT] Gamepad connected: %s\n", SDL_GetGamepadName(s_gamepads[i]));
                gamepad_sync_count();
            }
            return;
        }
    }
}

static void gamepad_close(SDL_JoystickID jid) {
    for (int i = 0; i < MAX_GAMEPADS; i++) {
        if (s_gamepads[i] && SDL_GetGamepadID(s_gamepads[i]) == jid) {
            APP_LOG("[INPUT] Gamepad disconnected: %s\n", SDL_GetGamepadName(s_gamepads[i]));
            SDL_CloseGamepad(s_gamepads[i]);
            s_gamepads[i] = NULL;
            gamepad_sync_count();
            return;
        }
    }
}

static void gamepad_scan_initial(void) {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    if (ids) {
        for (int i = 0; i < count; i++) gamepad_open(ids[i]);
        SDL_free(ids);
    }
    gamepad_sync_count();
}

static void gamepad_shutdown(void) {
    for (int i = 0; i < MAX_GAMEPADS; i++) {
        if (s_gamepads[i]) { SDL_CloseGamepad(s_gamepads[i]); s_gamepads[i] = NULL; }
    }
    gamepad_sync_count();
}

static void gamepad_rumble_for_event(int ev) {
    uint16_t lo = 0, hi = 0;
    uint32_t ms = 0;
    switch (ev) {
        case HAPTIC_PICKUP: lo = 0x2400; hi = 0x5800; ms = 45;  break;
        case HAPTIC_BOOST:  lo = 0x1800; hi = 0x3800; ms = 40;  break;
        case HAPTIC_COMBO:  lo = 0x4800; hi = 0x9000; ms = 90;  break;
        case HAPTIC_WALL:   lo = 0xA000; hi = 0x6000; ms = 120; break;
        case HAPTIC_DEATH:  lo = 0xFFFF; hi = 0xC000; ms = 260; break;
        default: return;
    }
    for (int i = 0; i < MAX_GAMEPADS; i++) {
        if (s_gamepads[i]) {
            SDL_RumbleGamepad(s_gamepads[i], lo, hi, ms);
        }
    }
}

static bool map_gamepad_button(SDL_GamepadButton btn, int *out_scan, int *out_key) {
    switch (btn) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP:       *out_scan = 16;  *out_key = 0xF809; return true;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:     *out_scan = 17;  *out_key = 0xF80A; return true;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:     *out_scan = 14;  *out_key = 0xF807; return true;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:    *out_scan = 15;  *out_key = 0xF808; return true;
        case SDL_GAMEPAD_BUTTON_SOUTH:         *out_scan = 167; *out_key = 0xF845; return true; /* A / Cross -> Select */
        case SDL_GAMEPAD_BUTTON_EAST:          *out_scan = 165; *out_key = 0xF843; return true; /* B / Circle -> Back/Pause */
        case SDL_GAMEPAD_BUTTON_WEST:          *out_scan = '5'; *out_key = '5';    return true; /* X / Square -> Boost */
        case SDL_GAMEPAD_BUTTON_NORTH:         *out_scan = '7'; *out_key = '7';    return true; /* Y / Triangle -> Secondary */
        case SDL_GAMEPAD_BUTTON_START:         *out_scan = 165; *out_key = 0xF843; return true; /* Start -> Pause */
        case SDL_GAMEPAD_BUTTON_BACK:          *out_scan = 164; *out_key = 0xF842; return true; /* Back -> Left Softkey */
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: *out_scan = 164; *out_key = 0xF842; return true; /* LB -> Left Softkey */
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:*out_scan = 165; *out_key = 0xF843; return true; /* RB -> Right Softkey */
        default: return false;
    }
}

static void gamepad_handle_axis(Cpu *cpu, SDL_GamepadAxis axis, int16_t value) {
    const int16_t thresh_on  = 14000; /* ~43% tilt */
    const int16_t thresh_off = 10000; /* ~31% hysteresis */
    static const int dir_scan[4] = { 14, 15, 16, 17 };
    static const int dir_key[4]  = { 0xF807, 0xF808, 0xF809, 0xF80A };

    if (axis == SDL_GAMEPAD_AXIS_LEFTX || axis == SDL_GAMEPAD_AXIS_LEFTY) {
        int neg_i = (axis == SDL_GAMEPAD_AXIS_LEFTX) ? 0 : 2;
        int pos_i = neg_i + 1;
        bool want_neg = s_stick_dir[neg_i] ? (value < -thresh_off) : (value < -thresh_on);
        bool want_pos = s_stick_dir[pos_i] ? (value >  thresh_off) : (value >  thresh_on);
        if (want_neg != s_stick_dir[neg_i]) {
            s_stick_dir[neg_i] = want_neg;
            rt_send_key(cpu, dir_scan[neg_i], dir_key[neg_i], want_neg ? 3 : 2);
            if (want_neg) rt_send_key(cpu, dir_scan[neg_i], dir_key[neg_i], 1);
        }
        if (want_pos != s_stick_dir[pos_i]) {
            s_stick_dir[pos_i] = want_pos;
            rt_send_key(cpu, dir_scan[pos_i], dir_key[pos_i], want_pos ? 3 : 2);
            if (want_pos) rt_send_key(cpu, dir_scan[pos_i], dir_key[pos_i], 1);
        }
    } else if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        int ti = (axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) ? 1 : 0;
        int sc = (ti == 1) ? '5' : '7';
        bool want = s_trig_state[ti] ? (value > 6000) : (value > 11000);
        if (want != s_trig_state[ti]) {
            s_trig_state[ti] = want;
            rt_send_key(cpu, sc, sc, want ? 3 : 2);
            if (want) rt_send_key(cpu, sc, sc, 1);
        }
    }
}

/* ================= WAV & SDL3 Audio ================= */
static void wav_open(const char *path) {
    s_wav_file = fopen(path, "wb");
    if (!s_wav_file) return;
    uint8_t hdr[44] = {0};
    fwrite(hdr, 1, 44, s_wav_file);
    s_wav_bytes = 0;
}

static void wav_on_pcm(const int16_t *samples, int num_bytes, int rate, int ch) {
    if (!s_wav_file || num_bytes <= 0) return;
    if (g_cfg.hq_audio && ch == 1) {
        static int16_t hq_buf[16384 * 2];
        int frames = audio_hq_process(samples, num_bytes / 2, rate, hq_buf, 16384);
        s_wav_rate = AUDIO_HQ_RATE;
        s_wav_ch = AUDIO_HQ_CH;
        int out_bytes = frames * AUDIO_HQ_CH * 2;
        fwrite(hq_buf, 1, (size_t)out_bytes, s_wav_file);
        s_wav_bytes += (uint32_t)out_bytes;
        return;
    }
    s_wav_rate = rate;
    s_wav_ch = ch;
    fwrite(samples, 1, (size_t)num_bytes, s_wav_file);
    s_wav_bytes += (uint32_t)num_bytes;
}

static void wav_close(void) {
    if (!s_wav_file) return;
    uint32_t riff_sz = 36 + s_wav_bytes;
    uint16_t fmt = 1, ch = (uint16_t)s_wav_ch, bps = 16;
    uint32_t sr = (uint32_t)s_wav_rate;
    uint32_t br = sr * ch * 2;
    uint16_t ba = (uint16_t)(ch * 2);
    uint32_t fmt_sz = 16;
    fseek(s_wav_file, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, s_wav_file); fwrite(&riff_sz, 4, 1, s_wav_file);
    fwrite("WAVEfmt ", 1, 8, s_wav_file); fwrite(&fmt_sz, 4, 1, s_wav_file);
    fwrite(&fmt, 2, 1, s_wav_file); fwrite(&ch, 2, 1, s_wav_file);
    fwrite(&sr, 4, 1, s_wav_file); fwrite(&br, 4, 1, s_wav_file);
    fwrite(&ba, 2, 1, s_wav_file); fwrite(&bps, 2, 1, s_wav_file);
    fwrite("data", 1, 4, s_wav_file); fwrite(&s_wav_bytes, 4, 1, s_wav_file);
    fclose(s_wav_file);
    s_wav_file = NULL;
    fprintf(stderr, "[WAV] wrote %u bytes (%d Hz, %d ch, %.2fs)\n",
            s_wav_bytes, s_wav_rate, s_wav_ch, (double)s_wav_bytes / (double)(s_wav_rate * s_wav_ch * 2));
}

static void sdl_on_pcm(const int16_t *samples, int num_bytes, int rate, int ch) {
    if (s_audio_silent_pace) {
        s_last_silent_pcm_us = rt_now_us();
        return;
    }

    int out_rate = (g_cfg.hq_audio && ch == 1) ? AUDIO_HQ_RATE : rate;
    int out_ch   = (g_cfg.hq_audio && ch == 1) ? AUDIO_HQ_CH   : ch;

    if (!s_audio_stream || out_rate != s_audio_rate || out_ch != s_audio_ch) {
        if (s_audio_stream) SDL_DestroyAudioStream(s_audio_stream);
        SDL_AudioSpec spec = { SDL_AUDIO_S16, out_ch, out_rate };
        s_audio_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
        if (s_audio_stream) {
            if (!s_audio_dev_paused) {
                SDL_ResumeAudioStreamDevice(s_audio_stream);
            }
            s_audio_rate = out_rate;
            s_audio_ch = out_ch;
        }
    }
    if (!s_audio_stream || num_bytes <= 0) return;

    if (g_cfg.hq_audio && ch == 1) {
        static int16_t hq_buf[16384 * 2];
        int frames = audio_hq_process(samples, num_bytes / 2, rate, hq_buf, 16384);
        if (frames > 0) {
            SDL_PutAudioStreamData(s_audio_stream, hq_buf, frames * AUDIO_HQ_CH * 2);
        }
    } else if (!g_cfg.hq_audio && s_raw_host_gain < 0.999f) {
        static int16_t raw_scaled[4096];
        int total = num_bytes / 2;
        int pos = 0;
        while (pos < total) {
            int chunk = total - pos;
            if (chunk > 4096) chunk = 4096;
            for (int i = 0; i < chunk; i++) {
                float v = (float)samples[pos + i] * s_raw_host_gain;
                if (v > 32767.0f) v = 32767.0f;
                if (v < -32768.0f) v = -32768.0f;
                raw_scaled[i] = (int16_t)v;
            }
            SDL_PutAudioStreamData(s_audio_stream, raw_scaled, chunk * 2);
            pos += chunk;
        }
    } else {
        SDL_PutAudioStreamData(s_audio_stream, samples, num_bytes);
    }
}

static bool sdl_can_accept_pcm(void) {
    if (s_audio_silent_pace) {
        /* Keep CAudioMixer & SFX state advancing at real-time 48 ms chunk cadence while muted/unfocused */
        uint64_t now = rt_now_us();
        return (s_last_silent_pcm_us == 0) || (now - s_last_silent_pcm_us >= 48000ull);
    }
    if (!s_audio_stream) return true;
    int sr = s_audio_rate > 0 ? s_audio_rate : 8000;
    int ch = s_audio_ch > 0 ? s_audio_ch : 1;
#ifdef __EMSCRIPTEN__
    /* Keep Web Audio SFX snappy (~60 ms queue, just over one 48 ms Symbian chunk) */
    int target = (sr * ch * 2 * 60) / 1000;
#else
    /* ~55 ms queue target (just over one 48 ms Symbian chunk) for snappy SFX latency */
    int target = (sr * ch * 2 * 55) / 1000;
#endif
    return SDL_GetAudioStreamQueued(s_audio_stream) < target;
}

static const char *desktop_preset_label(void) {
    return hooks_controls_preset_name(hooks_get_controls_preset());
}

static void cycle_desktop_controls_preset(void) {
    ControlsPreset cur = hooks_get_controls_preset();
    if (cur == CTRL_PRESET_ORIGINAL)      hooks_apply_controls_preset(CTRL_PRESET_CRISP);
    else if (cur == CTRL_PRESET_CRISP)    hooks_apply_controls_preset(CTRL_PRESET_ARCADE);
    else                                  hooks_apply_controls_preset(CTRL_PRESET_ORIGINAL);
}

static void update_window_title(SDL_Window *win) {
    char title[384];
    const char *vis_lbl = hooks_visual_preset_name(hooks_get_visual_preset());
    const char *spr_lbl = hooks_sprite_mode_name(g_cfg.hd_renderer ? g_cfg.hd_sprites : SPRITE_MODE_PIXEL);
    const char *aud_lbl = !g_cfg.hq_audio ? "8kHz" : (g_cfg.audio_reverb ? "44kHz+Rev" : "44kHz");
    snprintf(title, sizeof(title),
             "Snakes HD  |  F2:Options  Visuals:%s  Sprites:%s  Ctrl(F3):%s  Audio(F7):%s  F11:Full",
             vis_lbl,
             spr_lbl,
             desktop_preset_label(),
             aud_lbl);
    SDL_SetWindowTitle(win, title);
}

/* Map SDL scancodes to Symbian S60 / N-Gage scan codes & key codes */
static bool map_sdl_key(SDL_Scancode sc, int *out_scan, int *out_key) {
    switch (sc) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_W:      *out_scan = 16;  *out_key = 0xF809; return true;
        case SDL_SCANCODE_DOWN:
        case SDL_SCANCODE_S:      *out_scan = 17;  *out_key = 0xF80A; return true;
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_A:      *out_scan = 14;  *out_key = 0xF807; return true;
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_D:      *out_scan = 15;  *out_key = 0xF808; return true;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
        case SDL_SCANCODE_SELECT:
        case SDL_SCANCODE_SPACE:  *out_scan = 167; *out_key = 0xF845; return true;
        case SDL_SCANCODE_Z:
        case SDL_SCANCODE_5:      *out_scan = '5'; *out_key = '5';    return true;
        case SDL_SCANCODE_X:
        case SDL_SCANCODE_7:      *out_scan = '7'; *out_key = '7';    return true;
        case SDL_SCANCODE_Q:
        case SDL_SCANCODE_MENU:
        case SDL_SCANCODE_F1:     *out_scan = 164; *out_key = 0xF842; return true;
        case SDL_SCANCODE_E:
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_AC_BACK:
        case SDL_SCANCODE_F2:     *out_scan = 165; *out_key = 0xF843; return true;
        case SDL_SCANCODE_BACKSPACE: *out_scan = 1; *out_key = 8;     return true;
        case SDL_SCANCODE_MINUS:  *out_scan = 42;  *out_key = '*';    return true;
        case SDL_SCANCODE_EQUALS: *out_scan = 127; *out_key = '#';    return true;
        case SDL_SCANCODE_0:      *out_scan = '0'; *out_key = '0';    return true;
        case SDL_SCANCODE_1:      *out_scan = '1'; *out_key = '1';    return true;
        case SDL_SCANCODE_2:      *out_scan = '2'; *out_key = '2';    return true;
        case SDL_SCANCODE_3:      *out_scan = '3'; *out_key = '3';    return true;
        case SDL_SCANCODE_4:      *out_scan = '4'; *out_key = '4';    return true;
        case SDL_SCANCODE_6:      *out_scan = '6'; *out_key = '6';    return true;
        case SDL_SCANCODE_8:      *out_scan = '8'; *out_key = '8';    return true;
        case SDL_SCANCODE_9:      *out_scan = '9'; *out_key = '9';    return true;
        default: return false;
    }
}

static bool boot_symbian_app(Cpu *cpu) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->r[13] = GUEST_STACK_TOP;

    APP_LOG("[BOOT] Calling NewApplication() @ 0x%08X...\n", VMA_NEW_APPLICATION);
    uint32_t app = guest_call(cpu, VMA_NEW_APPLICATION, 0, 0, 0, 0);
    APP_LOG("[BOOT] CSnakesApplication = 0x%08X (vtbl=0x%08X)\n", app, mem_r32(app));
    g_rt.app_addr = app;

    APP_LOG("[BOOT] Calling CSnakesApplication::CreateDocumentL()...\n");
    uint32_t doc = guest_vcall(cpu, app, 56, 0, 0, 0);
    APP_LOG("[BOOT] CSnakesDocument = 0x%08X (vtbl=0x%08X)\n", doc, mem_r32(doc));
    g_rt.doc_addr = doc;

    APP_LOG("[BOOT] Calling CSnakesDocument::CreateAppUiL()...\n");
    uint32_t appui = guest_vcall(cpu, doc, 76, 0, 0, 0);
    APP_LOG("[BOOT] CSnakesAppUi = 0x%08X (vtbl=0x%08X)\n", appui, mem_r32(appui));
    g_rt.appui_addr = appui;
    mem_w32(g_rt.coe_env_addr + 0x18, appui);

    APP_LOG("[BOOT] Calling CSnakesAppUi::ConstructL()...\n");
    guest_vcall(cpu, appui, 60, 0, 0, 0);
    APP_LOG("[BOOT] ConstructL() succeeded! Active objects registered: %d\n", g_rt.num_actives);

    APP_LOG("[BOOT] Calling CSnakesAppUi::HandleForegroundEventL(ETrue)...\n");
    guest_vcall(cpu, appui, 36, 1, 0, 0);
    return true;
}

static bool file_exists(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

typedef struct AppProbeCtx {
    const char *dir;
    char       *out;
    size_t      out_sz;
    bool        found;
} AppProbeCtx;

static SDL_EnumerationResult SDLCALL find_app_cb(void *userdata, const char *dirname, const char *fname) {
    (void)dirname;
    AppProbeCtx *ctx = (AppProbeCtx *)userdata;
    if (SDL_strcasecmp(fname, "6r45_1.app") == 0) {
        snprintf(ctx->out, ctx->out_sz, "%s/%s", ctx->dir, fname);
        ctx->found = true;
        return SDL_ENUM_SUCCESS;
    }
    return SDL_ENUM_CONTINUE;
}

static bool find_app_file(const char *dir, char *out, size_t out_sz) {
    snprintf(out, out_sz, "%s/6r45_1.app", dir);
    if (file_exists(out)) return true;
    snprintf(out, out_sz, "%s/6R45_1.APP", dir);
    if (file_exists(out)) return true;

    AppProbeCtx ctx = { dir, out, out_sz, false };
    SDL_EnumerateDirectory(dir, find_app_cb, &ctx);
    if (ctx.found) return true;
    if (out_sz > 0) out[0] = '\0';
    return false;
}

static SDL_EnumerationResult SDLCALL dir_has_assets_cb(void *userdata, const char *dirname, const char *fname) {
    (void)dirname;
    bool *found = (bool *)userdata;
    if (SDL_strcasecmp(fname, "6r45_1.app") == 0 ||
        SDL_strcasecmp(fname, "6r45-zz01.pak") == 0 ||
        SDL_strcasecmp(fname, "6r45-zz01.pakc") == 0) {
        *found = true;
        return SDL_ENUM_SUCCESS;
    }
    return SDL_ENUM_CONTINUE;
}

static bool dir_has_game_assets(const char *dir) {
    bool found = false;
    SDL_EnumerateDirectory(dir, dir_has_assets_cb, &found);
    return found;
}

typedef struct AssetCheckCtx {
    const char *dir;
    bool        has_pak[5];
} AssetCheckCtx;

static SDL_EnumerationResult SDLCALL validate_assets_cb(void *userdata, const char *dirname, const char *fname) {
    (void)dirname;
    AssetCheckCtx *ctx = (AssetCheckCtx *)userdata;
    char full[768];
    snprintf(full, sizeof(full), "%s/%s", ctx->dir, fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(full, &info) || info.type != SDL_PATHTYPE_FILE || info.size == 0) {
        return SDL_ENUM_CONTINUE;
    }

    for (int i = 0; i < 5; i++) {
        char pak[32], pakc[32];
        snprintf(pak, sizeof(pak), "6r45-zz0%d.pak", i + 1);
        snprintf(pakc, sizeof(pakc), "6r45-zz0%d.pakc", i + 1);
        if (SDL_strcasecmp(fname, pak) == 0 || SDL_strcasecmp(fname, pakc) == 0) {
            ctx->has_pak[i] = true;
            return SDL_ENUM_CONTINUE;
        }
    }
    return SDL_ENUM_CONTINUE;
}

static bool validate_game_assets(const char *dir, char *missing_out, size_t missing_sz) {
    if (missing_out && missing_sz > 0) missing_out[0] = '\0';

    SDL_PathInfo dir_info;
    if (!dir || !dir[0] || !SDL_GetPathInfo(dir, &dir_info) || dir_info.type != SDL_PATHTYPE_DIRECTORY) {
        if (missing_out && missing_sz > 0) {
            snprintf(missing_out, missing_sz, "directory not found");
        }
        return false;
    }

    AssetCheckCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.dir = dir;
    SDL_EnumerateDirectory(dir, validate_assets_cb, &ctx);

    bool ok = true;
    size_t pos = 0;
    for (int i = 0; i < 5; i++) {
        if (!ctx.has_pak[i]) {
            ok = false;
            if (missing_out && pos + 1 < missing_sz) {
                int n = snprintf(missing_out + pos, missing_sz - pos, "%s6r45-zz0%d.pak",
                                 pos > 0 ? ", " : "", i + 1);
                if (n > 0) pos += (size_t)n;
                if (pos >= missing_sz) pos = missing_sz - 1;
            }
        }
    }
    return ok;
}

static void resolve_dirs(const char *explicit_app_dir, char *app_out, size_t app_sz,
                         char *save_out, size_t save_sz) {
    if (explicit_app_dir) {
        snprintf(app_out, app_sz, "%s", explicit_app_dir);
#ifdef __ANDROID__
        const char *internal = SDL_GetAndroidInternalStoragePath();
        if (internal && internal[0]) {
            snprintf(save_out, save_sz, "%s/saves", internal);
            return;
        }
#elif defined(__EMSCRIPTEN__)
        snprintf(save_out, save_sz, "/snakes/saves");
        return;
#endif
        snprintf(save_out, save_sz, "saves");
        return;
    }
#ifdef __ANDROID__
    {
        const char *internal = SDL_GetAndroidInternalStoragePath();
        if (internal && internal[0]) {
            snprintf(app_out, app_sz, "%s/apps/6r45_1", internal);
            snprintf(save_out, save_sz, "%s/saves", internal);
            return;
        }
    }
#elif defined(__EMSCRIPTEN__)
    snprintf(app_out, app_sz, "/snakes/apps/6r45_1");
    snprintf(save_out, save_sz, "/snakes/saves");
    return;
#endif
    if (dir_has_game_assets("apps/6r45_1")) {
        snprintf(app_out, app_sz, "apps/6r45_1");
        snprintf(save_out, save_sz, "saves");
        return;
    }
    if (dir_has_game_assets("../apps/6r45_1")) {
        snprintf(app_out, app_sz, "../apps/6r45_1");
        snprintf(save_out, save_sz, "../saves");
        return;
    }
    if (dir_has_game_assets("../../apps/6r45_1")) {
        snprintf(app_out, app_sz, "../../apps/6r45_1");
        snprintf(save_out, save_sz, "../../saves");
        return;
    }
    const char *base = SDL_GetBasePath();
    if (base && base[0]) {
        char exe[480];
        snprintf(exe, sizeof(exe), "%s", base);
        size_t len = strlen(exe);
        while (len > 1 && (exe[len - 1] == '/' || exe[len - 1] == '\\')) {
            exe[--len] = '\0';
        }
        char dir_probe[560];
        snprintf(dir_probe, sizeof(dir_probe), "%s/apps/6r45_1", exe);
        if (dir_has_game_assets(dir_probe)) {
            snprintf(app_out, app_sz, "%s/apps/6r45_1", exe);
            snprintf(save_out, save_sz, "%s/saves", exe);
            return;
        }
        snprintf(dir_probe, sizeof(dir_probe), "%s/../apps/6r45_1", exe);
        if (dir_has_game_assets(dir_probe)) {
            snprintf(app_out, app_sz, "%s/../apps/6r45_1", exe);
            snprintf(save_out, save_sz, "%s/../saves", exe);
            return;
        }
        snprintf(dir_probe, sizeof(dir_probe), "%s/../../apps/6r45_1", exe);
        if (dir_has_game_assets(dir_probe)) {
            snprintf(app_out, app_sz, "%s/../../apps/6r45_1", exe);
            snprintf(save_out, save_sz, "%s/../../saves", exe);
            return;
        }
    }
    snprintf(app_out, app_sz, "apps/6r45_1");
    snprintf(save_out, save_sz, "saves");
}

static void set_gl_attributes(void) {
#if defined(__ANDROID__) || defined(SNAKES_USE_GLES3)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
#ifdef __EMSCRIPTEN__
    /* FBO 0 only composites 2D/fullscreen present; all 3D depth lives in our offscreen FBOs */
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);
#endif
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
}

static void apply_gl_swap_interval(bool vsync) {
#ifdef __EMSCRIPTEN__
    (void)vsync;
#else
    if (vsync) {
        /* Try adaptive VSync first, fall back to standard VSync */
        if (!SDL_GL_SetSwapInterval(-1)) {
            SDL_GL_SetSwapInterval(1);
        }
    } else {
        SDL_GL_SetSwapInterval(0);
    }
#endif
}

static SDL_GLContext create_gl_context(SDL_Window *win, bool vsync) {
    set_gl_attributes();
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        APP_LOG("[GL] SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        return NULL;
    }
    SDL_GL_MakeCurrent(win, ctx);
    apply_gl_swap_interval(vsync);
    return ctx;
}

/* Verify that the EGL/GL surface & context are bound and all GPU objects are alive.
 * Handles Android app-switch EGLSurface recreation, EGL context loss (SDL_EVENT_RENDER_DEVICE_RESET),
 * and SwapWindow failures without black-screening. */
static bool ensure_gl_ready(SDL_Window *win, SDL_GLContext *p_glctx, void **p_last_surface,
                            bool vsync, int vp_x, int vp_y, int vp_w, int vp_h,
                            int *p_draw_w, int *p_draw_h,
                            bool *p_need_rebind, bool *p_need_rebuild) {
    bool context_replaced = *p_need_rebuild;
    bool need_rebind = *p_need_rebind;

#ifdef __ANDROID__
    SDL_PropertiesID wprops = SDL_GetWindowProperties(win);
    void *cur_native_win = SDL_GetPointerProperty(wprops, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, NULL);
    void *cur_surface    = SDL_GetPointerProperty(wprops, SDL_PROP_WINDOW_ANDROID_SURFACE_POINTER, NULL);
    if (!cur_native_win || !cur_surface) {
        /* Android SurfaceView is currently destroyed; skip GL work until surfaceChanged recreates it */
        *p_last_surface = NULL;
        *p_need_rebind = true;
        return false;
    }
    if (cur_surface != *p_last_surface) {
        need_rebind = true;
    }
#else
    (void)p_last_surface;
#endif

    SDL_GLContext cur_ctx = SDL_GL_GetCurrentContext();
    SDL_Window   *cur_win = SDL_GL_GetCurrentWindow();

    if (cur_ctx && cur_ctx != *p_glctx) {
        APP_LOG("[GL] Detected replaced GL context (%p -> %p)\n", (void *)*p_glctx, (void *)cur_ctx);
        *p_glctx = cur_ctx;
        context_replaced = true;
    }

    if (!*p_glctx || !cur_ctx || cur_win != win) {
        need_rebind = true;
    }

    if (need_rebind) {
        /* Force unbind first so SDL_GL_MakeCurrent does not short-circuit if the underlying EGLSurface changed */
        SDL_GL_MakeCurrent(win, NULL);
        if (!*p_glctx || !SDL_GL_MakeCurrent(win, *p_glctx)) {
            APP_LOG("[GL] MakeCurrent failed (%s); recreating GL context\n", SDL_GetError());
            SDL_GLContext fresh = create_gl_context(win, vsync);
            if (!fresh) {
                APP_LOG("[GL] Failed to recreate GL context\n");
                return false;
            }
            *p_glctx = fresh;
            context_replaced = true;
        } else {
            apply_gl_swap_interval(vsync);
        }
#ifdef __ANDROID__
        *p_last_surface = cur_surface;
#endif
    }

    SDL_GetWindowSizeInPixels(win, p_draw_w, p_draw_h);
    if (*p_draw_w <= 0 || *p_draw_h <= 0) {
        return false;
    }

    int fb_w = (vp_w > 0 && vp_h > 0 && vp_w <= *p_draw_w && vp_h <= *p_draw_h) ? vp_w : *p_draw_w;
    int fb_h = (vp_w > 0 && vp_h > 0 && vp_w <= *p_draw_w && vp_h <= *p_draw_h) ? vp_h : *p_draw_h;

    if (context_replaced || ((need_rebind || !gl_renderer_is_ready()) && !gl_renderer_verify_context())) {
        APP_LOG("[GL] Reinitializing renderer after context/surface reset (replaced=%d, fb=%dx%d, win=%dx%d)\n",
                context_replaced ? 1 : 0, fb_w, fb_h, *p_draw_w, *p_draw_h);
        if (context_replaced) {
            gl_renderer_on_context_lost();
        } else {
            gl_renderer_shutdown();
        }
        if (!gl_renderer_init(fb_w, fb_h)) {
            APP_LOG("[GL] Renderer reinit failed\n");
            return false;
        }
        if (vp_w > 0 && vp_h > 0) {
            gl_renderer_set_present_rect(vp_x, vp_y, vp_w, vp_h);
        }
        interp_reset_timing();
        g_rt.frame_dirty = true;
        g_rt.gl_frame_ready = false;
    }

    *p_need_rebind  = false;
    *p_need_rebuild = false;
    return true;
}

typedef struct HeldVKey {
    int  scan;
    int  key;
    bool held;
} HeldVKey;

typedef struct AppLoopCtx {
    Cpu          cpu;
    SDL_Window  *win;
    SDL_GLContext glctx;
    void        *last_egl_surface;
    int          draw_w, draw_h;
    int          vp_x, vp_y, vp_w, vp_h;
    bool         vsync;
    bool         use_ini;
    bool         cli_touch_overlay;
    char         save_dir[512];
    HeldVKey     held_vkeys[32];
    bool         is_fullscreen;
    bool         app_paused;
    bool         prev_settings_paused;
    bool         prev_hq_audio;
    bool         prev_hd_renderer;
    bool         need_gl_rebind;
    bool         need_gl_rebuild;
    SDL_FingerID menu_finger_id;
    bool         menu_finger_active;
} AppLoopCtx;

static AppLoopCtx s_app;

static void app_loop_shutdown(AppLoopCtx *app) {
    pc_send_game_shutdown();
    lan_comms_shutdown();
    gamepad_shutdown();
    android_bridge_shutdown();
    if (s_audio_stream) { SDL_DestroyAudioStream(s_audio_stream); s_audio_stream = NULL; }
    gl_renderer_shutdown();
    if (app->glctx) { SDL_GL_DestroyContext(app->glctx); app->glctx = NULL; }
    if (app->win)   { SDL_DestroyWindow(app->win);       app->win = NULL; }
    SDL_Quit();
    i18n_shutdown();
    mem_shutdown();
    web_bridge_on_exited();
}

static void app_loop_step(AppLoopCtx *app) {
#ifdef __EMSCRIPTEN__
    int req_w = 0, req_h = 0;
    if (web_bridge_poll_resize(&req_w, &req_h) && req_w > 0 && req_h > 0) {
        SDL_SetWindowSize(app->win, req_w, req_h);
        SDL_GetWindowSizeInPixels(app->win, &app->draw_w, &app->draw_h);
        g_rt.frame_dirty = true;
    }
    bool modal_open = web_bridge_is_modal_open();
#else
    bool modal_open = false;
#endif

    int pres_x = (app->vp_w > 0 && app->vp_h > 0 && app->vp_w <= app->draw_w && app->vp_h <= app->draw_h) ? app->vp_x : 0;
    int pres_y = (app->vp_w > 0 && app->vp_h > 0 && app->vp_w <= app->draw_w && app->vp_h <= app->draw_h) ? app->vp_y : 0;
    int pres_w = (app->vp_w > 0 && app->vp_h > 0 && app->vp_w <= app->draw_w && app->vp_h <= app->draw_h) ? app->vp_w : app->draw_w;
    int pres_h = (app->vp_w > 0 && app->vp_h > 0 && app->vp_w <= app->draw_w && app->vp_h <= app->draw_h) ? app->vp_h : app->draw_h;

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_TERMINATING) {
            g_rt.quit_requested = true;
        } else if (ev.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
            for (int i = 0; i < 32; i++) {
                if (app->held_vkeys[i].held) {
                    rt_send_key(&app->cpu, app->held_vkeys[i].scan, app->held_vkeys[i].key, 2);
                    app->held_vkeys[i].held = false;
                }
            }
            touch_controls_release_all(&app->cpu);
            app->menu_finger_active = false;
            /* Auto-pause active gameplay cleanly before backgrounding */
            if (!android_bridge_is_settings_paused() &&
                (android_bridge_get_runtime_flags() & ANDROID_RT_FLAG_IN_GAMEPLAY) != 0) {
                rt_send_key(&app->cpu, 165, 0xF843, 3);
                rt_send_key(&app->cpu, 165, 0xF843, 1);
                rt_send_key(&app->cpu, 165, 0xF843, 2);
            }
            app->app_paused = true;
            app->need_gl_rebind = true;
            s_audio_dev_paused = true;
            if (s_audio_stream) SDL_PauseAudioStreamDevice(s_audio_stream);
        } else if (ev.type == SDL_EVENT_WILL_ENTER_FOREGROUND) {
            app->app_paused = false;
            app->need_gl_rebind = true;
        } else if (ev.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
            app->app_paused = false;
            app->need_gl_rebind = true;
            interp_reset_timing();
            g_rt.frame_dirty = true;
        } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            touch_controls_release_all(&app->cpu);
            app->menu_finger_active = false;
        } else if (ev.type == SDL_EVENT_RENDER_DEVICE_RESET || ev.type == SDL_EVENT_RENDER_TARGETS_RESET) {
            APP_LOG("[GL] Received render reset event (type=0x%X)\n", ev.type);
            app->need_gl_rebind = true;
            app->need_gl_rebuild = true;
            g_rt.frame_dirty = true;
        } else if (ev.type == SDL_EVENT_WINDOW_RESTORED ||
                   ev.type == SDL_EVENT_WINDOW_EXPOSED ||
                   ev.type == SDL_EVENT_WINDOW_RESIZED ||
                   ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
#ifdef __ANDROID__
            app->need_gl_rebind = true;
#endif
            g_rt.frame_dirty = true;
        } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
            gamepad_open(ev.gdevice.which);
        } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
            gamepad_close(ev.gdevice.which);
        } else if (modal_open) {
            /* Browser HTML dialog is open; don't forward input into the game */
            continue;
        } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            bool down = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
            int sc, kc;
            if (map_gamepad_button((SDL_GamepadButton)ev.gbutton.button, &sc, &kc)) {
                if (down) {
                    rt_send_key(&app->cpu, sc, kc, 3);
                    rt_send_key(&app->cpu, sc, kc, 1);
                } else {
                    rt_send_key(&app->cpu, sc, kc, 2);
                }
            }
        } else if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
            gamepad_handle_axis(&app->cpu, (SDL_GamepadAxis)ev.gaxis.axis, ev.gaxis.value);
        } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            if (ev.button.button == SDL_BUTTON_LEFT &&
                ev.button.which != SDL_TOUCH_MOUSEID && pres_w > 0 && pres_h > 0) {
                int log_w = app->draw_w, log_h = app->draw_h;
                SDL_GetWindowSize(app->win, &log_w, &log_h);
                float sx = (log_w > 0) ? ((float)app->draw_w / (float)log_w) : 1.0f;
                float sy = (log_h > 0) ? ((float)app->draw_h / (float)log_h) : 1.0f;
                float px = ev.button.x * sx;
                float py = ev.button.y * sy;
                int ev_t = (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) ? 0 : 2;
                bool handled = false;
                bool allow_mouse_touch = app->cli_touch_overlay;
#ifdef __EMSCRIPTEN__
                {
                    AndroidTouchConfig tc;
                    android_bridge_get_touch_config(&tc);
                    if (tc.touch_mode == 1) allow_mouse_touch = true;
                }
#endif
                if (allow_mouse_touch && app->draw_w > 0 && app->draw_h > 0) {
                    handled = touch_controls_handle_finger(&app->cpu, ev_t, (SDL_FingerID)0x7FFFFFFFu,
                                                           px / (float)app->draw_w, py / (float)app->draw_h,
                                                           app->draw_w, app->draw_h);
                }
                if (!handled) {
                    float nx = (px - (float)pres_x) / (float)pres_w;
                    float ny = (py - (float)pres_y) / (float)pres_h;
                    menu_port_handle_pointer(&app->cpu, ev_t, nx, ny, pres_w, pres_h);
                }
            }
        } else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
            if ((ev.motion.state & SDL_BUTTON_LMASK) &&
                ev.motion.which != SDL_TOUCH_MOUSEID && pres_w > 0 && pres_h > 0) {
                int log_w = app->draw_w, log_h = app->draw_h;
                SDL_GetWindowSize(app->win, &log_w, &log_h);
                float sx = (log_w > 0) ? ((float)app->draw_w / (float)log_w) : 1.0f;
                float sy = (log_h > 0) ? ((float)app->draw_h / (float)log_h) : 1.0f;
                float px = ev.motion.x * sx;
                float py = ev.motion.y * sy;
                bool handled = false;
                bool allow_mouse_touch = app->cli_touch_overlay;
#ifdef __EMSCRIPTEN__
                {
                    AndroidTouchConfig tc;
                    android_bridge_get_touch_config(&tc);
                    if (tc.touch_mode == 1) allow_mouse_touch = true;
                }
#endif
                if (allow_mouse_touch && app->draw_w > 0 && app->draw_h > 0) {
                    handled = touch_controls_handle_finger(&app->cpu, 1, (SDL_FingerID)0x7FFFFFFFu,
                                                           px / (float)app->draw_w, py / (float)app->draw_h,
                                                           app->draw_w, app->draw_h);
                }
                if (!handled) {
                    float nx = (px - (float)pres_x) / (float)pres_w;
                    float ny = (py - (float)pres_y) / (float)pres_h;
                    menu_port_handle_pointer(&app->cpu, 1, nx, ny, pres_w, pres_h);
                }
            }
        } else if (ev.type == SDL_EVENT_FINGER_DOWN ||
                   ev.type == SDL_EVENT_FINGER_MOTION ||
                   ev.type == SDL_EVENT_FINGER_UP ||
                   ev.type == SDL_EVENT_FINGER_CANCELED) {
            if (ev.type == SDL_EVENT_FINGER_DOWN) {
                web_bridge_mark_touch_seen();
            }
            int ev_t = (ev.type == SDL_EVENT_FINGER_DOWN) ? 0
                     : (ev.type == SDL_EVENT_FINGER_MOTION ? 1
                     : (ev.type == SDL_EVENT_FINGER_UP ? 2 : 3));
            bool handled_by_touch = false;
            if (app->draw_w > 0 && app->draw_h > 0) {
                handled_by_touch = touch_controls_handle_finger(
                    &app->cpu, ev_t, ev.tfinger.fingerID,
                    ev.tfinger.x, ev.tfinger.y, app->draw_w, app->draw_h);
            }
            if (ev_t == 3 && app->menu_finger_active) {
                app->menu_finger_active = false;
                menu_port_handle_pointer(&app->cpu, 2, -10.0f, -10.0f, pres_w, pres_h);
            } else if (!handled_by_touch && pres_w > 0 && pres_h > 0) {
                float px = ev.tfinger.x * (float)app->draw_w;
                float py = ev.tfinger.y * (float)app->draw_h;
                float nx = (px - (float)pres_x) / (float)pres_w;
                float ny = (py - (float)pres_y) / (float)pres_h;
                if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    if (!app->menu_finger_active &&
                        px >= (float)pres_x && px <= (float)(pres_x + pres_w) &&
                        py >= (float)pres_y && py <= (float)(pres_y + pres_h)) {
                        if (menu_port_handle_pointer(&app->cpu, 0, nx, ny, pres_w, pres_h)) {
                            app->menu_finger_active = true;
                            app->menu_finger_id = ev.tfinger.fingerID;
                        }
                    }
                } else if (app->menu_finger_active && ev.tfinger.fingerID == app->menu_finger_id) {
                    if (ev.type == SDL_EVENT_FINGER_UP) {
                        app->menu_finger_active = false;
                        menu_port_handle_pointer(&app->cpu, 2, nx, ny, pres_w, pres_h);
                    } else {
                        menu_port_handle_pointer(&app->cpu, 1, nx, ny, pres_w, pres_h);
                    }
                }
            }
        } else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
            bool down = (ev.type == SDL_EVENT_KEY_DOWN);
            if (down && !ev.key.repeat) {
                if (ev.key.scancode == SDL_SCANCODE_F11 ||
                    (ev.key.scancode == SDL_SCANCODE_RETURN && (ev.key.mod & SDL_KMOD_ALT))) {
                    app->is_fullscreen = !app->is_fullscreen;
#ifdef __EMSCRIPTEN__
                    web_bridge_request_fullscreen(app->is_fullscreen);
#else
                    SDL_SetWindowFullscreen(app->win, app->is_fullscreen);
#endif
                    continue;
                }
                if (ev.key.scancode == SDL_SCANCODE_F2) {
                    menu_port_open_settings(&app->cpu);
                    continue;
                }
                bool cfg_changed = false;
                if (ev.key.scancode == SDL_SCANCODE_F3) {
                    cycle_desktop_controls_preset();
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F4) {
                    g_cfg.show_fps = !g_cfg.show_fps;
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F5 && (ev.key.mod & SDL_KMOD_SHIFT)) {
                    g_cfg.msaa_samples = (g_cfg.msaa_samples >= 4) ? 2 : (g_cfg.msaa_samples == 2 ? 0 : 4);
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F5) {
                    VisualPreset next = (hooks_get_visual_preset() == VISUAL_PRESET_VANILLA)
                        ? VISUAL_PRESET_UPGRADED : VISUAL_PRESET_VANILLA;
                    hooks_apply_visual_preset(next);
                    interp_reset_timing();
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F6) {
                    g_cfg.widescreen = !g_cfg.widescreen;
                    if (g_cfg.widescreen) g_cfg.hd_renderer = true;
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F7 && (ev.key.mod & SDL_KMOD_SHIFT)) {
                    g_cfg.audio_reverb = !g_cfg.audio_reverb;
                    audio_hq_set_reverb_enabled(g_cfg.audio_reverb);
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F7) {
                    g_cfg.hq_audio = !g_cfg.hq_audio;
                    audio_hq_reset();
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F8 && (ev.key.mod & SDL_KMOD_SHIFT)) {
                    g_cfg.hd_sprites = (g_cfg.hd_sprites + 1) % SPRITE_MODE_COUNT;
                    g_cfg.smooth_sprites = (g_cfg.hd_sprites == SPRITE_MODE_SMOOTH);
                    if (g_cfg.hd_sprites > 0) g_cfg.hd_renderer = true;
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F8) {
                    g_cfg.hd_font = !g_cfg.hd_font;
                    if (g_cfg.hd_font) g_cfg.hd_renderer = true;
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F9) {
                    g_cfg.interp_60fps = !g_cfg.interp_60fps;
                    if (g_cfg.interp_60fps) g_cfg.hd_renderer = true;
                    interp_reset_timing();
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F10 && (ev.key.mod & SDL_KMOD_SHIFT)) {
                    g_cfg.hd_shaders = !g_cfg.hd_shaders;
                    if (g_cfg.hd_shaders) g_cfg.hd_renderer = true;
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F10) {
                    g_cfg.hd_fog = !g_cfg.hd_fog;
                    if (g_cfg.hd_fog) g_cfg.hd_renderer = true;
                    cfg_changed = true;
                } else if (ev.key.scancode == SDL_SCANCODE_F12) {
                    g_cfg.hd_bloom = !g_cfg.hd_bloom;
                    if (g_cfg.hd_bloom) g_cfg.hd_renderer = true;
                    cfg_changed = true;
                }
                if (cfg_changed) {
                    g_rt.frame_dirty = true;
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
                    update_window_title(app->win);
#endif
#ifndef __ANDROID__
                    if (app->use_ini) hooks_save_ini(app->save_dir);
#endif
                    continue;
                }
            }
            int sc, kc;
            if (map_sdl_key(ev.key.scancode, &sc, &kc)) {
                if (down) {
                    if (!ev.key.repeat) rt_send_key(&app->cpu, sc, kc, 3);
                    rt_send_key(&app->cpu, sc, kc, 1);
                } else {
                    rt_send_key(&app->cpu, sc, kc, 2);
                }
            }
        }
    }

    if (android_bridge_quit_requested()) {
        g_rt.quit_requested = true;
        return;
    }

    if (app->app_paused) {
#ifndef __EMSCRIPTEN__
        SDL_Delay(20);
#endif
        return;
    }

    if (android_bridge_poll_open_options()) {
        menu_port_open_settings(&app->cpu);
    }
    menu_port_poll_bridge(&app->cpu);

    /* Drain Android / Web bridge updates (touch keys, live HD toggles, viewport rect) */
    AndroidKeyEvent akev;
    while (android_bridge_poll_key(&akev)) {
        if (akev.release_all) {
            touch_controls_release_all(&app->cpu);
            for (int i = 0; i < 32; i++) {
                if (app->held_vkeys[i].held) {
                    rt_send_key(&app->cpu, app->held_vkeys[i].scan, app->held_vkeys[i].key, 2);
                    app->held_vkeys[i].held = false;
                }
            }
        } else if (akev.pressed) {
            bool already = false;
            for (int i = 0; i < 32; i++) {
                if (app->held_vkeys[i].held && app->held_vkeys[i].scan == akev.scan_code) {
                    already = true;
                    break;
                }
            }
            if (!already) {
                for (int i = 0; i < 32; i++) {
                    if (!app->held_vkeys[i].held) {
                        app->held_vkeys[i].scan = akev.scan_code;
                        app->held_vkeys[i].key = akev.key_code;
                        app->held_vkeys[i].held = true;
                        break;
                    }
                }
                rt_send_key(&app->cpu, akev.scan_code, akev.key_code, 3);
                rt_send_key(&app->cpu, akev.scan_code, akev.key_code, 1);
            }
        } else {
            for (int i = 0; i < 32; i++) {
                if (app->held_vkeys[i].held && app->held_vkeys[i].scan == akev.scan_code) {
                    app->held_vkeys[i].held = false;
                    break;
                }
            }
            rt_send_key(&app->cpu, akev.scan_code, akev.key_code, 2);
        }
    }

    AndroidConfigUpdate acfg;
    if (android_bridge_poll_config(&acfg)) {
        bool need_interp_reset = (g_cfg.hd_renderer != acfg.hd_renderer ||
                                  g_cfg.interp_60fps != acfg.interp_60fps);
        bool need_audio_reset  = (g_cfg.hq_audio != acfg.hq_audio);
        g_cfg.hd_renderer    = acfg.hd_renderer;
        g_cfg.widescreen     = acfg.widescreen;
        g_cfg.hq_audio       = acfg.hq_audio;
        g_cfg.audio_reverb   = acfg.audio_reverb;
        g_cfg.audio_volume   = acfg.audio_volume < 0 ? 0 : (acfg.audio_volume > 100 ? 100 : acfg.audio_volume);
        g_cfg.hd_font        = acfg.hd_font;
        g_cfg.interp_60fps   = acfg.interp_60fps;
        g_cfg.hd_fog         = acfg.hd_fog;
        g_cfg.hd_shaders     = acfg.hd_shaders;
        g_cfg.hd_bloom       = acfg.hd_bloom;
        g_cfg.msaa_samples   = (acfg.msaa_samples <= 0) ? 0 : (acfg.msaa_samples <= 2 ? 2 : 4);
        g_cfg.show_fps       = acfg.show_fps;
        g_cfg.hd_sprites     = acfg.hd_sprites < 0 ? 0 : (acfg.hd_sprites >= SPRITE_MODE_COUNT ? SPRITE_MODE_4XBRZ : acfg.hd_sprites);
        g_cfg.smooth_sprites = (g_cfg.hd_sprites == SPRITE_MODE_SMOOTH);
        audio_hq_set_reverb_enabled(g_cfg.audio_reverb);
        if (need_interp_reset) interp_reset_timing();
        if (need_audio_reset)  audio_hq_reset();
        g_rt.frame_dirty = true;
    }

    AndroidControlConfig actrl;
    if (android_bridge_poll_controls(&actrl)) {
        g_cfg.ctrl_tap_latch     = actrl.tap_latch;
        g_cfg.ctrl_turn_queue    = actrl.turn_queue;
        g_cfg.ctrl_corner_grace  = actrl.corner_grace;
        g_cfg.ctrl_steer_mode    = actrl.steer_mode;
        g_cfg.ctrl_turn_snap     = actrl.turn_snap;
        g_cfg.ctrl_cam_stiffness = actrl.cam_stiffness;
        g_cfg.ctrl_low_latency   = actrl.low_latency;
        g_rt.frame_dirty = true;
    }

    if (android_bridge_get_viewport(&app->vp_x, &app->vp_y, &app->vp_w, &app->vp_h)) {
        gl_renderer_set_present_rect(app->vp_x, app->vp_y, app->vp_w, app->vp_h);
        g_rt.frame_dirty = true;
    }

    if (g_cfg.hq_audio != app->prev_hq_audio) {
        app->prev_hq_audio = g_cfg.hq_audio;
        audio_hq_reset();
    }
    if (g_cfg.hd_renderer != app->prev_hd_renderer) {
        app->prev_hd_renderer = g_cfg.hd_renderer;
        g_rt.frame_dirty = true;
        g_rt.gl_frame_ready = false;
        if (gl_renderer_is_ready() && interp_has_snapshot()) {
            interp_render_frame(&app->cpu, 1.0f);
        }
    }
    if (menu_port_consume_config_changed()) {
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        update_window_title(app->win);
#endif
    }

    bool settings_paused = android_bridge_is_settings_paused();
    if (settings_paused != app->prev_settings_paused) {
        app->prev_settings_paused = settings_paused;
        if (!settings_paused) {
            interp_reset_timing();
            g_rt.frame_dirty = true;
        }
    }

    /* Unified audio focus, host volume, and hardware stream pause/resume */
    bool focus_paused = false;
    float focus_duck = 1.0f;
    android_bridge_get_audio_focus(&focus_paused, &focus_duck);
    float user_vol = (float)g_cfg.audio_volume / 100.0f;
    bool want_silent_pace = focus_paused || (g_cfg.audio_volume <= 0);
    bool want_dev_paused  = app->app_paused || settings_paused || want_silent_pace;

    audio_hq_set_host_gain(user_vol, focus_paused ? 0.0f : focus_duck);
    s_raw_host_gain = user_vol * (focus_paused ? 0.0f : focus_duck);

    if (want_silent_pace != s_audio_silent_pace) {
        s_audio_silent_pace = want_silent_pace;
        s_last_silent_pcm_us = rt_now_us();
        if (want_silent_pace && s_audio_stream) {
            SDL_ClearAudioStream(s_audio_stream);
        }
    }
    if (want_dev_paused != s_audio_dev_paused) {
        s_audio_dev_paused = want_dev_paused;
        if (s_audio_stream) {
            if (s_audio_dev_paused) SDL_PauseAudioStreamDevice(s_audio_stream);
            else                    SDL_ResumeAudioStreamDevice(s_audio_stream);
        }
    }

    /* Ensure EGL surface & GL context/objects are valid before any GPU draw or tick */
    if (!ensure_gl_ready(app->win, &app->glctx, &app->last_egl_surface, app->vsync,
                         app->vp_x, app->vp_y, app->vp_w, app->vp_h, &app->draw_w, &app->draw_h,
                         &app->need_gl_rebind, &app->need_gl_rebuild)) {
#ifndef __EMSCRIPTEN__
        SDL_Delay(16);
#endif
        return;
    }

    int fb_w = (app->vp_w > 0 && app->vp_h > 0 && app->vp_w <= app->draw_w && app->vp_h <= app->draw_h) ? app->vp_w : app->draw_w;
    int fb_h = (app->vp_w > 0 && app->vp_h > 0 && app->vp_w <= app->draw_w && app->vp_h <= app->draw_h) ? app->vp_h : app->draw_h;

    if (settings_paused) {
#ifndef __EMSCRIPTEN__
        SDL_Delay(16);
#endif
        return;
    }

    uint64_t frame_us = rt_now_us();
    touch_controls_update(&app->cpu, app->draw_w, app->draw_h, frame_us);
    rt_pump_actives_at(&app->cpu, frame_us);
    rt_drain_ready_actives(&app->cpu);
    web_bridge_sync_runtime_ui();

    int haptic_ev = hooks_pop_haptic();
    if (haptic_ev != HAPTIC_NONE) {
        gamepad_rumble_for_event(haptic_ev);
        android_bridge_push_haptic(haptic_ev);
    }

    if (gl_renderer_is_ready() && interp_can_render()) {
        /* True 3D engine-level high-FPS (60/120/144+ Hz / uncapped) */
        gl_renderer_resize(fb_w, fb_h);
        interp_render_frame_at(&app->cpu, frame_us);
        gl_renderer_present(app->draw_w, app->draw_h, NULL, gl_renderer_has_valid_frame());
        if (!SDL_GL_SwapWindow(app->win)) {
            APP_LOG("[GL] SwapWindow failed: %s\n", SDL_GetError());
            app->need_gl_rebind = true;
            g_rt.frame_dirty = true;
        } else {
            g_rt.frame_dirty = false;
        }
    } else if (g_rt.frame_dirty) {
        gl_renderer_resize(fb_w, fb_h);
        if (gl_renderer_is_ready() && !g_rt.gl_frame_ready && interp_has_snapshot()) {
            interp_render_frame(&app->cpu, 1.0f);
        }
        gl_renderer_present(app->draw_w, app->draw_h, NULL, gl_renderer_has_valid_frame());
        if (!SDL_GL_SwapWindow(app->win)) {
            APP_LOG("[GL] SwapWindow failed: %s\n", SDL_GetError());
            app->need_gl_rebind = true;
        } else {
            g_rt.frame_dirty = false;
        }
    } else {
#ifndef __EMSCRIPTEN__
        SDL_Delay(2);
#endif
    }
}

#ifdef __EMSCRIPTEN__
static void em_main_loop(void *arg) {
    AppLoopCtx *app = (AppLoopCtx *)arg;
    if (g_rt.quit_requested) {
        emscripten_cancel_main_loop();
        app_loop_shutdown(app);
        return;
    }
    app_loop_step(app);
    if (g_rt.quit_requested) {
        emscripten_cancel_main_loop();
        app_loop_shutdown(app);
    }
}
#endif

int main(int argc, char **argv) {
    const char *explicit_app_dir = NULL;
    const char *explicit_save_dir = NULL;
    const char *wav_path = NULL;
    const char *script_arg = NULL;
    int headless_steps = 0;
    int gl_headless = 0;
    int headless_realtime = 0;
    const char *dump_prefix = NULL;
    int demo_keys = 0;
    int trace = 0;
    int cli_win_w = 0;
    int cli_win_h = 0;
    bool cli_touch_overlay = false;
    bool vsync = true;
    bool use_ini = true;

    s_audio_stream = NULL;
    s_audio_rate = 0;
    s_audio_ch = 0;
    s_audio_dev_paused = false;
    s_audio_silent_pace = false;
    s_last_silent_pcm_us = 0;
    s_raw_host_gain = 1.0f;
    memset(s_gamepads, 0, sizeof(s_gamepads));
    memset(s_stick_dir, 0, sizeof(s_stick_dir));
    memset(s_trig_state, 0, sizeof(s_trig_state));

    android_bridge_init();
    pc_send_game_init();
    hooks_init_defaults();
    interp_reset();
    audio_hq_reset();

    /* First pass: locate directories & headless/ini flags before loading desktop snakes.ini */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0 && i + 1 < argc) {
            headless_steps = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--app-dir") == 0 && i + 1 < argc) {
            explicit_app_dir = argv[++i];
        } else if (strcmp(argv[i], "--save-dir") == 0 && i + 1 < argc) {
            explicit_save_dir = argv[++i];
        } else if (strcmp(argv[i], "--no-ini") == 0) {
            use_ini = false;
        }
    }

    char app_dir[512], save_dir[512], app_path[640];
    resolve_dirs(explicit_app_dir, app_dir, sizeof(app_dir), save_dir, sizeof(save_dir));
    if (explicit_save_dir) snprintf(save_dir, sizeof(save_dir), "%s", explicit_save_dir);

#ifndef __ANDROID__
    if (headless_steps <= 0 && use_ini) {
        hooks_load_ini(save_dir);
    }
#endif

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0 && i + 1 < argc) {
            headless_steps = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--gl-headless") == 0) {
            gl_headless = 1;
        } else if (strcmp(argv[i], "--win-w") == 0 && i + 1 < argc) {
            cli_win_w = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--win-h") == 0 && i + 1 < argc) {
            cli_win_h = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--touch-overlay") == 0) {
            cli_touch_overlay = true;
            touch_controls_set_force_enable(true);
        } else if (strcmp(argv[i], "--touch-layout") == 0 && i + 1 < argc) {
            int tl = atoi(argv[++i]);
            if (tl < 0) tl = 0;
            if (tl > 2) tl = 2;
            AndroidTouchConfig tc;
            android_bridge_get_touch_config(&tc);
            tc.touch_layout = tl;
            android_bridge_set_touch_config(&tc);
        } else if (strcmp(argv[i], "--vanilla") == 0) {
            hooks_apply_visual_preset(VISUAL_PRESET_VANILLA);
        } else if (strcmp(argv[i], "--upgraded") == 0) {
            hooks_apply_visual_preset(VISUAL_PRESET_UPGRADED);
        } else if (strcmp(argv[i], "--software") == 0) {
            g_cfg.hd_renderer = false;
        } else if (strcmp(argv[i], "--no-widescreen") == 0) {
            g_cfg.widescreen = false;
        } else if (strcmp(argv[i], "--raw-audio") == 0) {
            g_cfg.hq_audio = false;
        } else if (strcmp(argv[i], "--no-reverb") == 0) {
            g_cfg.audio_reverb = false;
        } else if (strcmp(argv[i], "--reverb") == 0) {
            g_cfg.audio_reverb = true;
        } else if (strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            g_cfg.audio_volume = v < 0 ? 0 : (v > 100 ? 100 : v);
        } else if (strcmp(argv[i], "--pixel-font") == 0) {
            g_cfg.hd_font = false;
        } else if (strcmp(argv[i], "--no-interp") == 0 || strcmp(argv[i], "--no-high-fps") == 0) {
            g_cfg.interp_60fps = false;
        } else if (strcmp(argv[i], "--no-fog") == 0) {
            g_cfg.hd_fog = false;
        } else if (strcmp(argv[i], "--no-hd-shaders") == 0) {
            g_cfg.hd_shaders = false;
        } else if (strcmp(argv[i], "--hd-shaders") == 0) {
            g_cfg.hd_shaders = true;
        } else if (strcmp(argv[i], "--no-bloom") == 0) {
            g_cfg.hd_bloom = false;
        } else if (strcmp(argv[i], "--bloom") == 0) {
            g_cfg.hd_bloom = true;
        } else if (strcmp(argv[i], "--msaa") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            g_cfg.msaa_samples = (v <= 0) ? 0 : (v <= 2 ? 2 : 4);
        } else if (strcmp(argv[i], "--fps") == 0) {
            g_cfg.show_fps = true;
        } else if (strcmp(argv[i], "--pixel-sprites") == 0) {
            g_cfg.hd_sprites = SPRITE_MODE_PIXEL;
            g_cfg.smooth_sprites = false;
        } else if (strcmp(argv[i], "--smooth-sprites") == 0 || strcmp(argv[i], "--sharp-sprites") == 0) {
            g_cfg.hd_sprites = SPRITE_MODE_SMOOTH;
            g_cfg.smooth_sprites = true;
        } else if (strcmp(argv[i], "--hd-sprites") == 0 || strcmp(argv[i], "--4xbrz-sprites") == 0) {
            g_cfg.hd_sprites = SPRITE_MODE_4XBRZ;
            g_cfg.smooth_sprites = false;
        } else if (strcmp(argv[i], "--6xbrz-sprites") == 0) {
            g_cfg.hd_sprites = SPRITE_MODE_6XBRZ;
            g_cfg.smooth_sprites = false;
        } else if (strcmp(argv[i], "--bicubic-sprites") == 0) {
            g_cfg.hd_sprites = SPRITE_MODE_BICUBIC;
            g_cfg.smooth_sprites = false;
        } else if (strcmp(argv[i], "--jinc-sprites") == 0) {
            g_cfg.hd_sprites = SPRITE_MODE_JINC;
            g_cfg.smooth_sprites = false;
        } else if (strcmp(argv[i], "--mmpx-sprites") == 0) {
            g_cfg.hd_sprites = SPRITE_MODE_MMPX;
            g_cfg.smooth_sprites = false;
        } else if (strcmp(argv[i], "--skip-intro") == 0) {
            g_cfg.skip_intro = true;
        } else if (strcmp(argv[i], "--ctrl-tap-latch") == 0) {
            g_cfg.ctrl_tap_latch = true;
        } else if (strcmp(argv[i], "--ctrl-turn-queue") == 0) {
            g_cfg.ctrl_turn_queue = true;
        } else if (strcmp(argv[i], "--ctrl-corner-grace") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            g_cfg.ctrl_corner_grace = v < 0 ? 0 : (v > 2 ? 2 : v);
        } else if (strcmp(argv[i], "--ctrl-steer-mode") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            g_cfg.ctrl_steer_mode = v < 0 ? 0 : (v > 2 ? 2 : v);
        } else if (strcmp(argv[i], "--ctrl-turn-snap") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            g_cfg.ctrl_turn_snap = v < 0 ? 0 : (v > 100 ? 100 : v);
        } else if (strcmp(argv[i], "--ctrl-cam-stiffness") == 0 && i + 1 < argc) {
            int v = atoi(argv[++i]);
            g_cfg.ctrl_cam_stiffness = v < 35 ? 35 : (v > 100 ? 100 : v);
        } else if (strcmp(argv[i], "--ctrl-low-latency") == 0) {
            g_cfg.ctrl_low_latency = true;
        } else if (strcmp(argv[i], "--no-vsync") == 0) {
            vsync = false;
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo_keys = 1;
        } else if (strcmp(argv[i], "--dl-stats") == 0) {
            g_cfg.dump_dl_stats = true;
        } else if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) {
            script_arg = argv[++i];
        } else if (strcmp(argv[i], "--port-menus") == 0) {
            menu_port_set_force_enable(true);
        } else if (strcmp(argv[i], "--dump-wav") == 0 && i + 1 < argc) {
            wav_path = argv[++i];
        } else if (strcmp(argv[i], "--trace") == 0) {
            trace = 1;
        } else if (strcmp(argv[i], "--trace-all") == 0) {
            trace = 2;
        } else if (strcmp(argv[i], "--app-dir") == 0 && i + 1 < argc) {
            explicit_app_dir = argv[++i];
        } else if (strcmp(argv[i], "--save-dir") == 0 && i + 1 < argc) {
            explicit_save_dir = argv[++i];
        } else if (strcmp(argv[i], "--mp-name") == 0 && i + 1 < argc) {
            snprintf(g_cfg.mp_player_name, sizeof(g_cfg.mp_player_name), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--mp-host") == 0 && i + 1 < argc) {
            snprintf(g_cfg.mp_direct_ip, sizeof(g_cfg.mp_direct_ip), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--mp-port") == 0 && i + 1 < argc) {
            int p = atoi(argv[++i]);
            if (p >= 1024 && p <= 65535) g_cfg.mp_port = p;
        } else if (strcmp(argv[i], "--headless-realtime") == 0) {
            headless_realtime = 1;
        } else if (strcmp(argv[i], "--dump-prefix") == 0 && i + 1 < argc) {
            dump_prefix = argv[++i];
        } else if (strcmp(argv[i], "--no-ini") == 0) {
            use_ini = false;
        } else if (strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
            const char *lcode = argv[++i];
            int lid = i18n_lang_from_code(lcode);
            if (lid > 0) {
                i18n_set_cli_lang(lid);
            } else {
                APP_LOG("[I18N] unknown --lang '%s' (expected en, fr, de, es, it, ru)\n", lcode);
            }
        }
    }

    i18n_init(save_dir, app_dir);

    audio_hq_set_reverb_enabled(g_cfg.audio_reverb);
    s_raw_host_gain = (float)g_cfg.audio_volume / 100.0f;
    audio_hq_set_host_gain(s_raw_host_gain, 1.0f);
    lan_comms_set_player_name(g_cfg.mp_player_name);
    lan_comms_set_direct_ip(g_cfg.mp_direct_ip);
    lan_comms_set_port(g_cfg.mp_port);

    char missing_assets[256];
    if (!validate_game_assets(app_dir, missing_assets, sizeof(missing_assets))) {
        char err_msg[1024];
        snprintf(err_msg, sizeof(err_msg),
                 "Snakes game files were not found in '%s' (%s).\n\n"
                 "This build does not bundle copyrighted Nokia game files.\n"
                 "Copy your own Nokia N-Gage (6r45_1) or Symbian S60 Snakes files into:\n"
                 "  apps/6r45_1/\n"
                 "or pass the folder path via:\n"
                 "  snakeshd --app-dir <path-to-game-files>",
                 app_dir, missing_assets[0] ? missing_assets : "missing required assets");
        APP_LOG("[ERROR] %s\n", err_msg);
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
        if (headless_steps <= 0) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
                                     "Snakes HD - Missing Game Files",
                                     err_msg, NULL);
        }
#endif
        return 1;
    }

    find_app_file(app_dir, app_path, sizeof(app_path));
    APP_LOG("[BOOT] app_dir=%s save_dir=%s app_path=%s\n", app_dir, save_dir, app_path);
    if (!mem_init(app_path)) return 1;
    hle_init(app_dir, save_dir);
    menu_port_init();
    touch_controls_init();
    g_rt.trace_hle = trace;

    Cpu cpu;
    if (headless_steps > 0) {
        SDL_Window *hwin = NULL;
        SDL_GLContext hctx = NULL;
        int cap_w = (cli_win_w > 0) ? cli_win_w : (g_cfg.widescreen ? 1280 : (SCREEN_W * 3));
        int cap_h = (cli_win_h > 0) ? cli_win_h : (g_cfg.widescreen ? 720  : (SCREEN_H * 3));
        if (gl_headless) {
            if (SDL_Init(SDL_INIT_VIDEO)) {
                set_gl_attributes();
                hwin = SDL_CreateWindow("Snakes Headless GL", cap_w, cap_h, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
                if (hwin) {
                    hctx = create_gl_context(hwin, false);
                    if (hctx) gl_renderer_init(cap_w, cap_h);
                }
            }
        }
        if (wav_path) {
            wav_open(wav_path);
            g_rt.audio.on_pcm = wav_on_pcm;
        }
        g_rt.use_virtual_time = !headless_realtime;
        g_rt.virtual_time_us = 1000000ull;
        boot_symbian_app(&cpu);

        struct { int step; int kind; int scan; float nx, ny; } script[96];
        int nscript = 0;
        if (script_arg) {
            const char *p = script_arg;
            while (*p && nscript < 96) {
                int st = 0, sc = 0;
                char act = 0;
                float nx = 0.0f, ny = 0.0f;
                if (sscanf(p, "%d:%c%f:%f", &st, &act, &nx, &ny) == 4 &&
                    (act == 't' || act == 'd' || act == 'm' || act == 'u')) {
                    script[nscript].step = st;
                    script[nscript].kind = (act == 't') ? 1 : (act == 'd' ? 2 : (act == 'm' ? 3 : 4));
                    script[nscript].scan = 0;
                    script[nscript].nx = nx;
                    script[nscript].ny = ny;
                    nscript++;
                } else if (sscanf(p, "%d:%d", &st, &sc) == 2) {
                    script[nscript].step = st;
                    script[nscript].kind = 0;
                    script[nscript].scan = sc;
                    script[nscript].nx = 0.0f;
                    script[nscript].ny = 0.0f;
                    nscript++;
                }
                const char *c = strchr(p, ',');
                if (!c) break;
                p = c + 1;
            }
        }

        for (int step = 0; step < headless_steps && !g_rt.quit_requested; step++) {
            for (int k = 0; k < nscript; k++) {
                if (script[k].kind == 0) {
                    if (step == script[k].step) {
                        fprintf(stderr, "[SCRIPT] step=%d press scan=%d\n", step, script[k].scan);
                        rt_send_key(&cpu, script[k].scan, script[k].scan, 3);
                        rt_send_key(&cpu, script[k].scan, script[k].scan, 1);
                    } else if (step == script[k].step + 2) {
                        rt_send_key(&cpu, script[k].scan, script[k].scan, 2);
                    }
                } else if (script[k].kind == 1) {
                    if (step == script[k].step) {
                        fprintf(stderr, "[SCRIPT] step=%d tap (%.3f, %.3f)\n", step, script[k].nx, script[k].ny);
                        if (!touch_controls_handle_finger(&cpu, 0, (SDL_FingerID)1, script[k].nx, script[k].ny, cap_w, cap_h)) {
                            menu_port_handle_pointer(&cpu, 0, script[k].nx, script[k].ny, cap_w, cap_h);
                        }
                    } else if (step == script[k].step + 1) {
                        if (!touch_controls_handle_finger(&cpu, 2, (SDL_FingerID)1, script[k].nx, script[k].ny, cap_w, cap_h)) {
                            menu_port_handle_pointer(&cpu, 2, script[k].nx, script[k].ny, cap_w, cap_h);
                        }
                    }
                } else if (step == script[k].step) {
                    int ev_t = (script[k].kind == 2) ? 0 : (script[k].kind == 3 ? 1 : 2);
                    fprintf(stderr, "[SCRIPT] step=%d ptr ev=%d (%.3f, %.3f)\n", step, ev_t, script[k].nx, script[k].ny);
                    if (!touch_controls_handle_finger(&cpu, ev_t, (SDL_FingerID)1, script[k].nx, script[k].ny, cap_w, cap_h)) {
                        menu_port_handle_pointer(&cpu, ev_t, script[k].nx, script[k].ny, cap_w, cap_h);
                    }
                }
            }
            if (demo_keys) {
                if (step == 950 || step == 1080 || step == 1200 || step == 1320 || step == 1440) {
                    fprintf(stderr, "[DEMO] step=%d press SELECT (167)\n", step);
                    rt_send_key(&cpu, 167, 0xF845, 3);
                } else if (step == 953 || step == 1083 || step == 1203 || step == 1323 || step == 1443) {
                    rt_send_key(&cpu, 167, 0xF845, 2);
                } else if (step == 1560 || step == 1620) {
                    fprintf(stderr, "[DEMO] step=%d press LEFT (14)\n", step);
                    rt_send_key(&cpu, 14, 0xF807, 3);
                } else if (step == 1563 || step == 1623) {
                    rt_send_key(&cpu, 14, 0xF807, 2);
                } else if (step == 1720) {
                    fprintf(stderr, "[DEMO] step=%d press BOOST ('5')\n", step);
                    rt_send_key(&cpu, '5', '5', 3);
                } else if (step == 1735) {
                    rt_send_key(&cpu, '5', '5', 2);
                } else if (step == 1800) {
                    fprintf(stderr, "[DEMO] step=%d press PAUSE (165)\n", step);
                    rt_send_key(&cpu, 165, 0xF843, 3);
                } else if (step == 1803) {
                    rt_send_key(&cpu, 165, 0xF843, 2);
                }
            }
            if (headless_realtime) {
                SDL_Delay(20);
                uint64_t now_us = rt_now_us();
                menu_port_poll_bridge(&cpu);
                touch_controls_update(&cpu, cap_w, cap_h, now_us);
                rt_pump_actives_at(&cpu, now_us);
                rt_drain_ready_actives(&cpu);
            } else {
                g_rt.virtual_time_us += 33333ull;
                menu_port_poll_bridge(&cpu);
                touch_controls_update(&cpu, cap_w, cap_h, g_rt.virtual_time_us);
                rt_pump_actives(&cpu);
            }
            if (g_rt.frame_dirty && (headless_realtime ? (step % 25 == 0) : (step >= 900 ? (step % 40 == 0) : (step % 150 == 0)))) {
                char fn[256];
                bool use_gl_dump = (gl_headless && gl_renderer_is_ready() &&
                                    (g_rt.gl_frame_ready || cli_touch_overlay || pc_send_game_is_lan_active()));
                const char *pfx = dump_prefix ? dump_prefix : (use_gl_dump ? "hd" : "frame");
                snprintf(fn, sizeof(fn), "analysis/%s_%04d.ppm", pfx, step);
                if (use_gl_dump) {
                    if (headless_realtime && interp_has_snapshot()) {
                        interp_render_frame(&cpu, 1.0f);
                    }
                    if (cli_touch_overlay || pc_send_game_is_lan_active()) {
                        gl_renderer_present(cap_w, cap_h, NULL, g_rt.gl_frame_ready);
                        gl_renderer_dump_window_ppm(cap_w, cap_h, fn);
                    } else {
                        gl_renderer_dump_ppm(fn);
                    }
                    /* Dump true 3D interpolated sub-frames at t=0.0, 0.5, 1.0 for visual inspection */
                    if (!cli_touch_overlay && !headless_realtime && g_cfg.hd_renderer &&
                        (step == 1640 || step == 1760) && interp_has_snapshot()) {
                        char sfn[256];
                        interp_render_frame(&cpu, 0.0f);
                        snprintf(sfn, sizeof(sfn), "analysis/hd_%04d_t00.ppm", step);
                        gl_renderer_dump_ppm(sfn);
                        interp_render_frame(&cpu, 0.5f);
                        snprintf(sfn, sizeof(sfn), "analysis/hd_%04d_t05.ppm", step);
                        gl_renderer_dump_ppm(sfn);
                        interp_render_frame(&cpu, 1.0f);
                        snprintf(sfn, sizeof(sfn), "analysis/hd_%04d_t10.ppm", step);
                        gl_renderer_dump_ppm(sfn);
                    }
                } else {
                    rt_dump_ppm(fn);
                }
                fprintf(stderr, "[HEADLESS] step=%d frames=%llu pcm_bytes=%llu -> %s\n",
                        step, (unsigned long long)g_rt.frame_count,
                        (unsigned long long)g_rt.audio.total_pcm_bytes, fn);
                g_rt.frame_dirty = false;
            }
        }
        wav_close();
        hooks_print_stats();
        fprintf(stderr, "[HEADLESS] done! steps=%d total_frames=%llu total_pcm=%llu total_calls=%llu\n",
                headless_steps, (unsigned long long)g_rt.frame_count,
                (unsigned long long)g_rt.audio.total_pcm_bytes, (unsigned long long)cpu.calls);
        pc_send_game_shutdown();
        lan_comms_shutdown();
        if (gl_renderer_is_ready()) gl_renderer_shutdown();
        if (hctx) SDL_GL_DestroyContext(hctx);
        if (hwin) SDL_DestroyWindow(hwin);
        if (hwin) SDL_Quit();
        i18n_shutdown();
        mem_shutdown();
        return 0;
    }

#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown");
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "1");
#elif defined(__EMSCRIPTEN__)
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_CANVAS_SELECTOR, "#canvas");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    /* SDL3 Emscripten doubles sample frames (512 -> 1024 = ~21 ms @ 48 kHz) for crisp SFX latency */
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
#endif

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        APP_LOG("[SDL] Init failed: %s\n", SDL_GetError());
        return 1;
    }

    /* Must set GL attributes BEFORE SDL_CreateWindow so Android's initial EGLSurface
     * chooses the exact same EGLConfig that onNativeSurfaceChanged() picks on resume. */
    set_gl_attributes();

    int init_w = (cli_win_w > 0) ? cli_win_w : (g_cfg.widescreen ? 1280 : (SCREEN_W * 4));
    int init_h = (cli_win_h > 0) ? cli_win_h : (g_cfg.widescreen ? 720  : (SCREEN_H * 4));
#ifdef __EMSCRIPTEN__
    {
        int web_w = 0, web_h = 0;
        if (web_bridge_poll_resize(&web_w, &web_h) && web_w > 0 && web_h > 0) {
            init_w = web_w;
            init_h = web_h;
        }
    }
#endif
    SDL_WindowFlags win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef __ANDROID__
    win_flags |= SDL_WINDOW_FULLSCREEN;
#endif
    SDL_Window *win = SDL_CreateWindow("Snakes HD", init_w, init_h, win_flags);
    if (!win) {
        APP_LOG("[SDL] CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }
    pc_send_game_set_window(win);
    SDL_GLContext glctx = create_gl_context(win, vsync);
    void *last_egl_surface = NULL;
#ifdef __ANDROID__
    last_egl_surface = SDL_GetPointerProperty(
        SDL_GetWindowProperties(win), SDL_PROP_WINDOW_ANDROID_SURFACE_POINTER, NULL);
#endif
    int draw_w = init_w, draw_h = init_h;
    SDL_GetWindowSizeInPixels(win, &draw_w, &draw_h);

    int vp_x = 0, vp_y = 0, vp_w = 0, vp_h = 0;
    android_bridge_get_viewport(&vp_x, &vp_y, &vp_w, &vp_h);
    int init_fb_w = (vp_w > 0 && vp_h > 0 && vp_w <= draw_w && vp_h <= draw_h) ? vp_w : draw_w;
    int init_fb_h = (vp_w > 0 && vp_h > 0 && vp_w <= draw_w && vp_h <= draw_h) ? vp_h : draw_h;
    if (!glctx || !gl_renderer_init(init_fb_w, init_fb_h)) {
        APP_LOG("[GL] OpenGL init failed, falling back to software mode\n");
        g_cfg.hd_renderer = false;
    } else if (vp_w > 0 && vp_h > 0) {
        gl_renderer_set_present_rect(vp_x, vp_y, vp_w, vp_h);
    }
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    update_window_title(win);
#endif
    gamepad_scan_initial();

    g_rt.audio.on_pcm = sdl_on_pcm;
    g_rt.audio.can_accept_pcm = sdl_can_accept_pcm;

    memset(&s_app, 0, sizeof(s_app));
    s_app.win                  = win;
    s_app.glctx                = glctx;
    s_app.last_egl_surface     = last_egl_surface;
    s_app.draw_w               = draw_w;
    s_app.draw_h               = draw_h;
    s_app.vp_x                 = vp_x;
    s_app.vp_y                 = vp_y;
    s_app.vp_w                 = vp_w;
    s_app.vp_h                 = vp_h;
    s_app.vsync                = vsync;
    s_app.use_ini              = use_ini;
    s_app.cli_touch_overlay    = cli_touch_overlay;
    snprintf(s_app.save_dir, sizeof(s_app.save_dir), "%s", save_dir);
    s_app.prev_hq_audio        = g_cfg.hq_audio;
    s_app.prev_hd_renderer     = g_cfg.hd_renderer;

    boot_symbian_app(&s_app.cpu);

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(em_main_loop, &s_app, 0, 0);
    return 0;
#else
    while (!g_rt.quit_requested) {
        app_loop_step(&s_app);
    }
    app_loop_shutdown(&s_app);
    return 0;
#endif
}
