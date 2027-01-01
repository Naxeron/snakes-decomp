/*
 * Minimal standalone host runner for the original bit-exact Snakes (6r45_1.app)
 * C11 decompilation: authentic 176x208 software rasterizer + 8 kHz mono audio.
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime/cpu.h"
#include "runtime/mem.h"
#include "runtime/symbian.h"
#include "runtime/hle.h"

/* Entry point in 6r45_1.app */
#define VMA_NEW_APPLICATION 0x1008A1E8u

static SDL_AudioStream *s_audio_stream = NULL;
static int s_audio_rate = 0;
static int s_audio_ch = 0;
static FILE *s_wav_file = NULL;
static uint32_t s_wav_bytes = 0;
static int s_wav_rate = 8000;
static int s_wav_ch = 1;

static void wav_open(const char *path) {
    s_wav_file = fopen(path, "wb");
    if (!s_wav_file) return;
    uint8_t hdr[44] = {0};
    fwrite(hdr, 1, 44, s_wav_file);
    s_wav_bytes = 0;
}

static void wav_on_pcm(const int16_t *samples, int num_bytes, int rate, int ch) {
    if (!s_wav_file || num_bytes <= 0) return;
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
            s_wav_bytes, s_wav_rate, s_wav_ch,
            (double)s_wav_bytes / (double)(s_wav_rate * s_wav_ch * 2));
}

static void sdl_on_pcm(const int16_t *samples, int num_bytes, int rate, int ch) {
    if (!s_audio_stream || rate != s_audio_rate || ch != s_audio_ch) {
        if (s_audio_stream) SDL_DestroyAudioStream(s_audio_stream);
        SDL_AudioSpec spec = { SDL_AUDIO_S16, ch, rate };
        s_audio_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
        if (s_audio_stream) {
            SDL_ResumeAudioStreamDevice(s_audio_stream);
            s_audio_rate = rate;
            s_audio_ch = ch;
        }
    }
    if (s_audio_stream && num_bytes > 0) {
        SDL_PutAudioStreamData(s_audio_stream, samples, num_bytes);
    }
}

static bool sdl_can_accept_pcm(void) {
    if (!s_audio_stream) return true;
    int queued = SDL_GetAudioStreamQueued(s_audio_stream);
    int limit = (s_audio_rate > 0 ? s_audio_rate : 8000) * (s_audio_ch > 0 ? s_audio_ch : 1) * 2 / 4;
    return queued < limit;
}

/* Map SDL scancodes to Symbian S60 / N-Gage scan codes & key codes */
static bool map_sdl_key(SDL_Scancode sc, int *out_scan, int *out_key) {
    switch (sc) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_W:         *out_scan = 16;  *out_key = 0xF809; return true;
        case SDL_SCANCODE_DOWN:
        case SDL_SCANCODE_S:         *out_scan = 17;  *out_key = 0xF80A; return true;
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_A:         *out_scan = 14;  *out_key = 0xF807; return true;
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_D:         *out_scan = 15;  *out_key = 0xF808; return true;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_SPACE:     *out_scan = 167; *out_key = 0xF845; return true;
        case SDL_SCANCODE_Z:
        case SDL_SCANCODE_5:         *out_scan = '5'; *out_key = '5';    return true;
        case SDL_SCANCODE_X:
        case SDL_SCANCODE_7:         *out_scan = '7'; *out_key = '7';    return true;
        case SDL_SCANCODE_Q:
        case SDL_SCANCODE_F1:        *out_scan = 164; *out_key = 0xF842; return true;
        case SDL_SCANCODE_E:
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_F2:        *out_scan = 165; *out_key = 0xF843; return true;
        case SDL_SCANCODE_BACKSPACE: *out_scan = 1;   *out_key = 8;      return true;
        case SDL_SCANCODE_MINUS:     *out_scan = 42;  *out_key = '*';    return true;
        case SDL_SCANCODE_EQUALS:    *out_scan = 127; *out_key = '#';    return true;
        case SDL_SCANCODE_0:         *out_scan = '0'; *out_key = '0';    return true;
        case SDL_SCANCODE_1:         *out_scan = '1'; *out_key = '1';    return true;
        case SDL_SCANCODE_2:         *out_scan = '2'; *out_key = '2';    return true;
        case SDL_SCANCODE_3:         *out_scan = '3'; *out_key = '3';    return true;
        case SDL_SCANCODE_4:         *out_scan = '4'; *out_key = '4';    return true;
        case SDL_SCANCODE_6:         *out_scan = '6'; *out_key = '6';    return true;
        case SDL_SCANCODE_8:         *out_scan = '8'; *out_key = '8';    return true;
        case SDL_SCANCODE_9:         *out_scan = '9'; *out_key = '9';    return true;
        default: return false;
    }
}

static bool boot_symbian_app(Cpu *cpu) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->r[13] = GUEST_STACK_TOP;

    uint32_t app = guest_call(cpu, VMA_NEW_APPLICATION, 0, 0, 0, 0);
    g_rt.app_addr = app;

    uint32_t doc = guest_vcall(cpu, app, 56, 0, 0, 0);
    g_rt.doc_addr = doc;

    uint32_t appui = guest_vcall(cpu, doc, 76, 0, 0, 0);
    g_rt.appui_addr = appui;
    mem_w32(g_rt.coe_env_addr + 0x18, appui);

    guest_vcall(cpu, appui, 60, 0, 0, 0); /* ConstructL() */
    guest_vcall(cpu, appui, 36, 1, 0, 0); /* HandleForegroundEventL(ETrue) */
    return true;
}

static bool file_exists(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

static void resolve_dirs(const char *explicit_app_dir, char *app_out, size_t app_sz,
                         char *save_out, size_t save_sz) {
    if (explicit_app_dir) {
        snprintf(app_out, app_sz, "%s", explicit_app_dir);
        snprintf(save_out, save_sz, "saves");
        return;
    }
    static const char *kPrefixes[] = { ".", "..", "../.." };
    char probe[600];
    for (size_t i = 0; i < sizeof(kPrefixes) / sizeof(kPrefixes[0]); i++) {
        snprintf(probe, sizeof(probe), "%s/apps/6r45_1/6r45_1.app", kPrefixes[i]);
        if (file_exists(probe)) {
            snprintf(app_out, app_sz, "%s/apps/6r45_1", kPrefixes[i]);
            snprintf(save_out, save_sz, "%s/saves", kPrefixes[i]);
            return;
        }
    }
    const char *base = SDL_GetBasePath();
    if (base && base[0]) {
        for (size_t i = 0; i < sizeof(kPrefixes) / sizeof(kPrefixes[0]); i++) {
            snprintf(probe, sizeof(probe), "%s%s/apps/6r45_1/6r45_1.app", base, kPrefixes[i]);
            if (file_exists(probe)) {
                snprintf(app_out, app_sz, "%s%s/apps/6r45_1", base, kPrefixes[i]);
                snprintf(save_out, save_sz, "%s%s/saves", base, kPrefixes[i]);
                return;
            }
        }
    }
    snprintf(app_out, app_sz, "apps/6r45_1");
    snprintf(save_out, save_sz, "saves");
}

int main(int argc, char **argv) {
    int headless_steps = 0;
    int demo_keys = 0;
    int trace = 0;
    const char *wav_path = NULL;
    const char *dump_dir = "analysis";
    const char *explicit_app_dir = NULL;
    const char *explicit_save_dir = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0 && i + 1 < argc) {
            headless_steps = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo_keys = 1;
        } else if (strcmp(argv[i], "--dump-dir") == 0 && i + 1 < argc) {
            dump_dir = argv[++i];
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
        }
    }

    char app_dir[512], save_dir[512], app_path[600];
    resolve_dirs(explicit_app_dir, app_dir, sizeof(app_dir), save_dir, sizeof(save_dir));
    if (explicit_save_dir) snprintf(save_dir, sizeof(save_dir), "%s", explicit_save_dir);
    snprintf(app_path, sizeof(app_path), "%s/6r45_1.app", app_dir);

    if (!file_exists(app_path)) {
        fprintf(stderr,
                "[ERROR] Original N-Gage binary not found at '%s'.\n"
                "Place your own 6r45_1 files in apps/6r45_1/ or pass --app-dir <path>.\n",
                app_path);
        return 1;
    }

    if (!mem_init(app_path)) return 1;
    hle_init(app_dir, save_dir);
    g_rt.trace_hle = trace;

    Cpu cpu;
    if (headless_steps > 0) {
        if (wav_path) {
            wav_open(wav_path);
            g_rt.audio.on_pcm = wav_on_pcm;
        }
        g_rt.use_virtual_time = true;
        g_rt.virtual_time_us = 1000000ull;
        boot_symbian_app(&cpu);

        SDL_CreateDirectory(dump_dir);
        for (int step = 0; step < headless_steps && !g_rt.quit_requested; step++) {
            if (demo_keys) {
                if (step == 950 || step == 1080 || step == 1200 || step == 1320 || step == 1440) {
                    rt_send_key(&cpu, 167, 0xF845, 3);
                } else if (step == 953 || step == 1083 || step == 1203 || step == 1323 || step == 1443) {
                    rt_send_key(&cpu, 167, 0xF845, 2);
                } else if (step == 1560 || step == 1620) {
                    rt_send_key(&cpu, 14, 0xF807, 3);
                } else if (step == 1563 || step == 1623) {
                    rt_send_key(&cpu, 14, 0xF807, 2);
                } else if (step == 1720) {
                    rt_send_key(&cpu, '5', '5', 3);
                } else if (step == 1735) {
                    rt_send_key(&cpu, '5', '5', 2);
                } else if (step == 1800) {
                    rt_send_key(&cpu, 165, 0xF843, 3);
                } else if (step == 1803) {
                    rt_send_key(&cpu, 165, 0xF843, 2);
                }
            }
            g_rt.virtual_time_us += 33333ull;
            rt_pump_actives(&cpu);
            if (g_rt.frame_dirty && (step >= 900 ? (step % 40 == 0) : (step % 150 == 0))) {
                char fn[512];
                snprintf(fn, sizeof(fn), "%s/frame_%04d.ppm", dump_dir, step);
                rt_dump_ppm(fn);
                g_rt.frame_dirty = false;
            }
        }
        wav_close();
        mem_shutdown();
        return 0;
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fprintf(stderr, "[SDL] Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window *win = SDL_CreateWindow("Snakes (Original Decompile — 176x208)",
                                       SCREEN_W * 4, SCREEN_H * 4, SDL_WINDOW_RESIZABLE);
    if (!win) {
        fprintf(stderr, "[SDL] CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_Renderer *ren = SDL_CreateRenderer(win, NULL);
    if (!ren) {
        fprintf(stderr, "[SDL] CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderLogicalPresentation(ren, SCREEN_W, SCREEN_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

    g_rt.audio.on_pcm = sdl_on_pcm;
    g_rt.audio.can_accept_pcm = sdl_can_accept_pcm;
    boot_symbian_app(&cpu);

    bool is_fullscreen = false;
    while (!g_rt.quit_requested) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                g_rt.quit_requested = true;
            } else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
                if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat &&
                    (ev.key.scancode == SDL_SCANCODE_F11 ||
                     (ev.key.scancode == SDL_SCANCODE_RETURN && (ev.key.mod & SDL_KMOD_ALT)))) {
                    is_fullscreen = !is_fullscreen;
                    SDL_SetWindowFullscreen(win, is_fullscreen);
                    continue;
                }
                int sc, kc;
                if (map_sdl_key(ev.key.scancode, &sc, &kc)) {
                    if (ev.type == SDL_EVENT_KEY_DOWN) {
                        if (!ev.key.repeat) rt_send_key(&cpu, sc, kc, 3);
                        rt_send_key(&cpu, sc, kc, 1);
                    } else {
                        rt_send_key(&cpu, sc, kc, 2);
                    }
                }
            }
        }

        rt_pump_actives(&cpu);
        rt_drain_ready_actives(&cpu);

        if (g_rt.frame_dirty) {
            SDL_UpdateTexture(tex, NULL, g_rt.screen_rgba, SCREEN_W * (int)sizeof(uint32_t));
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
            SDL_RenderTexture(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren);
            g_rt.frame_dirty = false;
        } else {
            SDL_Delay(2);
        }
    }

    if (s_audio_stream) SDL_DestroyAudioStream(s_audio_stream);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    mem_shutdown();
    return 0;
}
