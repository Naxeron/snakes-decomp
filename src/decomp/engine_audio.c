/*
 * Clean-room C decompilation of Snakes (6r45_1.app) CgameEngine Audio Subsystem
 * & CGameLoopActive (0x1000AAA4..0x1000B963 + thunk 0x10094F5C, 25 hooks).
 */
#include "engine.h"
#include "audio_groove.h"
#include "scene3d.h"
#include "../audio/audio_hq.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Guest Call Helpers ================= */

static uint32_t call_guest_fn(Cpu *cpu, uint32_t target,
                              uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved[5] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[14] };
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    uint32_t ret = cpu->r[0];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[14] = saved[4];
    return ret;
}

static uint32_t call_guest_fn_stack(Cpu *cpu, uint32_t target,
                                    uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3,
                                    const uint32_t *stk_args, int num_stk) {
    uint32_t saved[6] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[13], cpu->r[14] };
    uint32_t sp = cpu->r[13] - (uint32_t)(num_stk * 4);
    for (int i = 0; i < num_stk; i++)
        mem_w32(sp + (uint32_t)(i * 4), stk_args[i]);
    cpu->r[13] = sp;
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    uint32_t ret = cpu->r[0];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[13] = saved[4];
    cpu->r[14] = saved[5];
    return ret;
}

static inline void call_vdtor(Cpu *cpu, uint32_t obj_va, uint32_t flags) {
    uint32_t vtbl = mem_r32(obj_va);
    call_guest_fn(cpu, mem_r32(vtbl + 8u), obj_va, flags, 0, 0);
}

static inline void pak_unload_u16_lit(Cpu *cpu, uint32_t eng_va, uint32_t u16_lit_va) {
    uint32_t sp = cpu->r[13] - 16u;
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] = sp;
    call_guest_fn(cpu, 0x1009312Cu, sp, u16_lit_va, 0, 0); /* TPtrC16(const TUint16*) */
    call_guest_fn(cpu, 0x1006F5D0u, eng_va, sp, 0, 0);     /* CPakManager::UnloadPak */
    cpu->r[13] = saved_sp;
}

static inline void make_tptr8_words(uint32_t data_va, uint32_t sz, uint32_t out[3]) {
    if (data_va != 0) {
        out[0] = (2u << 28) | (sz & 0x0FFFFFFFu);
        out[1] = sz;
        out[2] = data_va;
    } else {
        out[0] = (2u << 28);
        out[1] = 0u;
        out[2] = 0u;
    }
}

/* ================= Standalone Audio Implementation ================= */

/* 0x1000ABD8: Parse grooveMaster.txt and load all level CGroove tracks */
static void engine_load_groove_master(Cpu *cpu, uint32_t eng_va,
                                      uint32_t des_w0, uint32_t des_w2) {
    mem_w32(eng_va + ENG_OFF_NUM_LEVEL_GROOVES, 0u);
    if (des_w2 == 0) return;

    uint32_t len = des_w0 & 0x0FFFFFFFu;
    uint32_t start = des_w2;
    uint32_t end = start + len;

    int32_t count = 0;
    for (int pass = 0; pass <= 1; pass++) {
        uint32_t cursor = start;
        int32_t idx = 0;

        while (cursor < end) {
            uint32_t line_start = cursor;
            while (cursor < end && mem_r8(cursor) != 0x0Au)
                cursor++;

            uint32_t line_end = cursor;
            cursor++; /* advance past '\n' */

            while (line_end > line_start && mem_r8(line_end) <= 0x20u)
                line_end--;

            while (line_start < line_end && line_start < end && mem_r8(line_start) <= 0x20u)
                line_start++;

            if (line_start >= end) continue;
            uint8_t first = mem_r8(line_start);
            if (first == ';' || first <= 0x1Fu) continue;

            if (pass != 0) {
                /* Parse signed decimal level ID */
                uint32_t p = line_start;
                uint8_t ch = first;
                while (ch == '\t' || ch == ' ') {
                    p++;
                    ch = mem_r8(p);
                }
                uint8_t sign_ch = ch;
                p++;
                if (sign_ch == '+' || sign_ch == '-') {
                    ch = mem_r8(p);
                    p++;
                }
                int32_t val = 0;
                while ((uint32_t)(ch - '0') <= 9u) {
                    val = val * 10 + (int32_t)(ch - '0');
                    ch = mem_r8(p);
                    p++;
                }
                if (sign_ch == '-') val = -val;

                uint32_t ids_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVE_IDS);
                mem_w32(ids_arr + (uint32_t)(idx * 4), (uint32_t)val);

                /* Advance past ':' */
                uint32_t q = line_start;
                while (q < line_end && q < end) {
                    uint8_t c = mem_r8(q++);
                    if (c == ':') break;
                }

                /* Read filename token (> 0x20) */
                char fname[128];
                int fn_len = 0;
                while (q <= line_end && mem_r8(q) > 0x20u && fn_len < 127) {
                    fname[fn_len++] = (char)mem_r8(q++);
                }
                fname[fn_len] = '\0';

                uint32_t data_va = 0, data_sz = 0;
                pak_find_entry(eng_va, fname, &data_va, &data_sz);
                uint32_t tptr[3];
                make_tptr8_words(data_va, data_sz, tptr);

                uint32_t mixer = mem_r32(eng_va + ENG_OFF_MIXER);
                uint32_t stk[1] = { mixer };
                uint32_t groove = call_guest_fn_stack(cpu, 0x1008FC5Cu,
                                                      3u, tptr[0], tptr[1], tptr[2],
                                                      stk, 1);
                uint32_t grooves_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVES);
                mem_w32(grooves_arr + (uint32_t)(idx * 4), groove);
            }
            idx++;
        }

        if (pass == 0) {
            count = idx;
            uint32_t bytes = (uint32_t)count * 4u;
            uint32_t grooves_arr = guest_alloc_zero(bytes);
            uint32_t ids_arr = guest_alloc_zero(bytes);
            mem_w32(eng_va + ENG_OFF_LEVEL_GROOVES, grooves_arr);
            mem_w32(eng_va + ENG_OFF_LEVEL_GROOVE_IDS, ids_arr);
            mem_w32(eng_va + ENG_OFF_NUM_LEVEL_GROOVES, (uint32_t)count);
        }
    }
}

/* 0x1000AE2C: Load all 21 ADPCM sound effects in exact guest order */
static void engine_load_sfx(Cpu *cpu, uint32_t eng_va) {
    static const struct { const char *name; int32_t id; } kSfxLoadOrder[21] = {
        { "Boost2_2.adp",          12 },
        { "Boost_Expired2_2.adp",   7 },
        { "Break_Wall3_2.adp",      9 },
        { "Die2_1.adp",             1 },
        { "Hyperspace2_2.adp",     14 },
        { "Invincible1_2.adp",      2 },
        { "Page_Change2_1.adp",    10 },
        { "Pickup1_2.adp",          0 },
        { "PPath_Collect3_1.adp",   6 },
        { "PPath_Comp1_3.adp",      5 },
        { "Score1_2.adp",          15 },
        { "Select2_1.adp",         13 },
        { "Solid_Wall4_2.adp",     11 },
        { "Take_Lead1_1.adp",       3 },
        { "Time_Low1_2.adp",        4 },
        { "Tunnel2_2.adp",          8 },
        { "Continue_Count1_1.adp", 16 },
        { "Extra_Life1_1.adp",     17 },
        { "Word_Complete1_1.adp",  18 },
        { "Level_Complete2_1.adp", 19 },
        { "Spawn2_1.adp",          20 }
    };

    uint32_t mixer = mem_r32(eng_va + ENG_OFF_MIXER);
    for (int i = 0; i < 21; i++) {
        uint32_t sample = audio_mixer_load_adpcm_l(cpu, mixer, kSfxLoadOrder[i].name, kSfxLoadOrder[i].id);
        mem_w32(eng_va + ENG_OFF_SFX_ARRAY + (uint32_t)(kSfxLoadOrder[i].id * 4), sample);
    }
}

static void rescale_sample_pcm(uint32_t sample_va, int32_t vol) {
    CSample *smp = GUEST_PTR(CSample, sample_va);
    if (smp->iOrigPcmPtr != 0 && smp->iScaledPcmPtr != 0) {
        const uint8_t *src = mem_ptr(smp->iOrigPcmPtr);
        uint8_t *dst = mem_ptr(smp->iScaledPcmPtr);
        int32_t n = smp->iAdpcmBytes * 2;
        for (int32_t i = 0; i < n; i++) {
            int16_t s = (int16_t)((uint16_t)src[i * 2] | ((uint16_t)src[i * 2 + 1] << 8));
            int32_t v = (int32_t)s * vol;
            int16_t out = (int16_t)((v < 0 ? v + 7 : v) >> 3);
            dst[i * 2]     = (uint8_t)(out & 0xFF);
            dst[i * 2 + 1] = (uint8_t)((out >> 8) & 0xFF);
        }
    }
    smp->iVolApplied = 1;
}

void engine_apply_audio_settings(Cpu *cpu, uint32_t eng_va) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0) return;

    int32_t sfx_vol = (int32_t)mem_r32(eng_va + ENG_OFF_SFX_VOL);
    for (int i = 0; i <= 20; i++) {
        uint32_t smp_va = mem_r32(eng_va + ENG_OFF_SFX_ARRAY + (uint32_t)(i * 4));
        rescale_sample_pcm(smp_va, sfx_vol);
    }

    CAudioMixer *mixer = GUEST_PTR(CAudioMixer, mixer_va);
    uint32_t bank_va = mixer->iSampleBank;
    CSampleBank *bank = GUEST_PTR(CSampleBank, bank_va);
    int32_t music_vol = (int32_t)mem_r32(eng_va + ENG_OFF_MUSIC_VOL);
    for (int32_t i = 0; i < bank->iCount; i++) {
        uint32_t smp_va = mem_r32(bank->iSamples + (uint32_t)(i * 4));
        rescale_sample_pcm(smp_va, music_vol);
    }

    uint8_t sfx_on = mem_r8(eng_va + ENG_OFF_SFX_ON);
    uint8_t music_on = mem_r8(eng_va + ENG_OFF_MUSIC_ON);
    int32_t master_vol = (int32_t)mem_r32(eng_va + ENG_OFF_MASTER_VOL);
    audio_hq_set_game_volumes(music_on ? music_vol : 0, sfx_on ? sfx_vol : 0, master_vol);

    uint32_t view_va = mem_r32(eng_va + ENG_OFF_VIEW);
    if (view_va != 0) {
        uint32_t p30 = mem_r32(view_va + 0x30u);
        if (mem_r32(p30 + 0x38u) != 0) return;
    }

    if (mixer->iStreamState == 2) {
        if ((!sfx_on && !music_on) || master_vol == 1) {
            if (master_vol == 1) {
                mem_w8(eng_va + ENG_OFF_SFX_ON, 0);
                mem_w8(eng_va + ENG_OFF_MUSIC_ON, 0);
                audio_hq_set_game_volumes(0, 0, master_vol);
            }
            audio_mixer_stop(cpu, mixer_va);
        }
    } else {
        if ((sfx_on || music_on) && master_vol > 1) {
            uint8_t new_sfx_on = (sfx_vol > 1) ? 1 : 0;
            uint8_t new_mus_on = (music_vol > 1) ? 1 : 0;
            mem_w8(eng_va + ENG_OFF_SFX_ON, new_sfx_on);
            mem_w8(eng_va + ENG_OFF_MUSIC_ON, new_mus_on);
            audio_hq_set_game_volumes(new_mus_on ? music_vol : 0, new_sfx_on ? sfx_vol : 0, master_vol);
            audio_mixer_resume(cpu, mixer_va);
            audio_mixer_set_volume(cpu, mixer_va, master_vol);
        }
    }
}

void engine_play_level_groove(uint32_t eng_va, int32_t level_flag) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0 || mem_r8(eng_va + ENG_OFF_MUSIC_ON) == 0) return;

    uint32_t grooves_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVES);
    uint32_t ids_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVE_IDS);
    int32_t count = (int32_t)mem_r32(eng_va + ENG_OFF_NUM_LEVEL_GROOVES);
    uint32_t chosen = mem_r32(grooves_arr);

    if (level_flag & 0x2000) {
        for (int32_t i = 0; i < count; i++) {
            if ((int32_t)mem_r32(ids_arr + (uint32_t)(i * 4)) == 0x50) {
                chosen = mem_r32(grooves_arr + (uint32_t)(i * 4));
                break;
            }
        }
    } else {
        for (int32_t i = 0; i < count; i++) {
            int32_t gid = (int32_t)mem_r32(ids_arr + (uint32_t)(i * 4));
            if (gid > 100 || gid > level_flag) break;
            chosen = mem_r32(grooves_arr + (uint32_t)(i * 4));
        }
    }

    if (chosen != 0)
        audio_mixer_set_groove(mixer_va, chosen);
}

void engine_play_mp_groove(uint32_t eng_va, int32_t mp_level) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0 || mem_r8(eng_va + ENG_OFF_MUSIC_ON) == 0) return;

    uint32_t grooves_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVES);
    uint32_t ids_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVE_IDS);
    int32_t count = (int32_t)mem_r32(eng_va + ENG_OFF_NUM_LEVEL_GROOVES);
    uint32_t chosen = mem_r32(grooves_arr);

    for (int32_t i = 0; i < count; i++) {
        int32_t gid = (int32_t)mem_r32(ids_arr + (uint32_t)(i * 4));
        if (gid > 100) {
            if ((gid - 100) > mp_level) break;
            chosen = mem_r32(grooves_arr + (uint32_t)(i * 4));
        }
    }

    if (chosen != 0)
        audio_mixer_set_groove(mixer_va, chosen);
}

void engine_sync_master_volume(Cpu *cpu, uint32_t eng_va) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0) return;
    if (mem_r8(eng_va + ENG_OFF_SFX_ON) == 0 && mem_r8(eng_va + ENG_OFF_MUSIC_ON) == 0) return;
    audio_mixer_set_volume(cpu, mixer_va, (int32_t)mem_r32(eng_va + ENG_OFF_MASTER_VOL));
}

void engine_stop_all_audio(uint32_t eng_va) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0) return;
    if (mem_r8(eng_va + ENG_OFF_MUSIC_ON) != 0)
        audio_mixer_stop_groove(mixer_va);
    if (mem_r8(eng_va + ENG_OFF_SFX_ON) != 0)
        audio_mixer_stop_all_sfx(mixer_va);
}

void engine_play_sfx(uint32_t eng_va, int32_t sfx_id, uint8_t loops) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0) return;
    if (mem_r8(eng_va + ENG_OFF_SFX_ON) == 0) return;
    if (sfx_id > 20) return;
    uint32_t smp_va = mem_r32(eng_va + ENG_OFF_SFX_ARRAY + (uint32_t)(sfx_id * 4));
    audio_mixer_play_sample(mixer_va, smp_va, loops);
}

void engine_stop_sfx(uint32_t eng_va, int32_t sfx_id) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0) return;
    if (mem_r16(eng_va + ENG_OFF_SFX_ON) == 0) return;
    audio_mixer_stop_sample_id(mixer_va, sfx_id);
}

int32_t engine_is_sfx_playing(uint32_t eng_va, int32_t sfx_id) {
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0) return 0;
    if (mem_r16(eng_va + ENG_OFF_SFX_ON) == 0) return 0;
    return audio_mixer_is_sample_playing(mixer_va, sfx_id);
}

void engine_stop_looping_sfx(uint32_t eng_va) {
    engine_stop_sfx(eng_va, 4);
    engine_stop_sfx(eng_va, 15);
    engine_stop_sfx(eng_va, 6);
    engine_stop_sfx(eng_va, 2);
}

/* ================= ARM ABI Bridge Wrappers ================= */

/* 0x1000AAA4: CgameEngine::SetAudioMixer */
bool decomp_engine_set_mixer(Cpu *cpu) {
    mem_w32(cpu->r[0] + ENG_OFF_MIXER, cpu->r[1]);
    return true;
}

/* 0x1000AAAC: CgameEngine::InitAudioL */
bool decomp_engine_init_audio(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);

    if (mixer_va != 0) {
        audio_mixer_set_volume(cpu, mixer_va, (int32_t)mem_r32(eng_va + ENG_OFF_MASTER_VOL));

        uint32_t data_va = 0, data_sz = 0;
        uint32_t tptr[3];

        pak_find_entry(eng_va, "grooveBank.txt", &data_va, &data_sz);
        make_tptr8_words(data_va, data_sz, tptr);
        call_guest_fn(cpu, 0x10091D08u, mixer_va, tptr[0], tptr[1], tptr[2]);

        pak_find_entry(eng_va, "grooveMaster.txt", &data_va, &data_sz);
        make_tptr8_words(data_va, data_sz, tptr);
        engine_load_groove_master(cpu, eng_va, tptr[0], tptr[2]);

        pak_find_entry(eng_va, "menu_1.txt", &data_va, &data_sz);
        make_tptr8_words(data_va, data_sz, tptr);
        uint32_t stk[1] = { mixer_va };
        uint32_t g_menu = call_guest_fn_stack(cpu, 0x1008FC5Cu, 3u, tptr[0], tptr[1], tptr[2], stk, 1);
        mem_w32(eng_va + ENG_OFF_MENU_GROOVE, g_menu);

        pak_find_entry(eng_va, "game_end_1.txt", &data_va, &data_sz);
        make_tptr8_words(data_va, data_sz, tptr);
        uint32_t g_end = call_guest_fn_stack(cpu, 0x1008FC5Cu, 3u, tptr[0], tptr[1], tptr[2], stk, 1);
        mem_w32(eng_va + ENG_OFF_GAME_END_GROOVE, g_end);

        engine_load_sfx(cpu, eng_va);
        engine_apply_audio_settings(cpu, eng_va);
    }

    pak_unload_u16_lit(cpu, eng_va, 0x1009655Cu); /* "6R45-ZZ04.PAK" */
    pak_unload_u16_lit(cpu, eng_va, 0x10096578u); /* "6R45-ZZ05.PAK" */
    return true;
}

/* 0x1000ABD8: CgameEngine::LoadGrooveMasterL */
bool decomp_engine_load_groove_master(Cpu *cpu) {
    engine_load_groove_master(cpu, cpu->r[0], cpu->r[1], cpu->r[3]);
    return true;
}

/* 0x1000AE2C: CgameEngine::LoadSfxL */
bool decomp_engine_load_sfx(Cpu *cpu) {
    engine_load_sfx(cpu, cpu->r[0]);
    return true;
}

/* 0x1000B13C: CgameEngine::FreeAudio */
bool decomp_engine_free_audio(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    audio_hq_stop_all_sfx();
    audio_hq_clear_groove_stems();

    for (int i = 0; i <= 20; i++) {
        uint32_t slot = eng_va + ENG_OFF_SFX_ARRAY + (uint32_t)(i * 4);
        uint32_t smp = mem_r32(slot);
        if (smp != 0) call_vdtor(cpu, smp, 3u);
        mem_w32(slot, 0u);
    }

    uint32_t grooves_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVES);
    if (grooves_arr != 0) {
        int32_t count = (int32_t)mem_r32(eng_va + ENG_OFF_NUM_LEVEL_GROOVES);
        for (int32_t i = 0; i < count; i++) {
            uint32_t g = mem_r32(grooves_arr + (uint32_t)(i * 4));
            if (g != 0) {
                call_vdtor(cpu, g, 3u);
                mem_w32(grooves_arr + (uint32_t)(i * 4), 0u);
            }
        }
        guest_free(grooves_arr);
        mem_w32(eng_va + ENG_OFF_LEVEL_GROOVES, 0u);
    }

    uint32_t ids_arr = mem_r32(eng_va + ENG_OFF_LEVEL_GROOVE_IDS);
    if (ids_arr != 0) {
        guest_free(ids_arr);
        mem_w32(eng_va + ENG_OFF_LEVEL_GROOVE_IDS, 0u);
    }

    uint32_t g_menu = mem_r32(eng_va + ENG_OFF_MENU_GROOVE);
    if (g_menu != 0) call_vdtor(cpu, g_menu, 3u);
    mem_w32(eng_va + ENG_OFF_MENU_GROOVE, 0u);

    uint32_t g_end = mem_r32(eng_va + ENG_OFF_GAME_END_GROOVE);
    if (g_end != 0) call_vdtor(cpu, g_end, 3u);
    mem_w32(eng_va + ENG_OFF_GAME_END_GROOVE, 0u);
    return true;
}

/* 0x1000B248: CgameEngine::RestartAudio */
bool decomp_engine_restart_audio(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t mixer_va = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer_va == 0) return true;
    if (mem_r8(eng_va + ENG_OFF_SFX_ON) == 0 && mem_r8(eng_va + ENG_OFF_MUSIC_ON) == 0)
        return true;
    audio_mixer_stop(cpu, mixer_va);
    audio_mixer_resume(cpu, mixer_va);
    return true;
}

/* 0x1000B2C4: CgameEngine::PlayLevelGroove */
bool decomp_engine_play_level_groove(Cpu *cpu) {
    engine_play_level_groove(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

/* 0x1000B388: CgameEngine::PlayMpGroove */
bool decomp_engine_play_mp_groove(Cpu *cpu) {
    engine_play_mp_groove(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

/* 0x1000B408: CgameEngine::ApplyAudioSettings */
bool decomp_engine_apply_audio_settings(Cpu *cpu) {
    engine_apply_audio_settings(cpu, cpu->r[0]);
    return true;
}

/* 0x1000B640: CgameEngine::IsAudioEnabled */
bool decomp_engine_is_audio_enabled(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    if ((int32_t)mem_r32(eng_va + ENG_OFF_MASTER_VOL) == 1) {
        cpu->r[0] = 0u;
        return true;
    }
    cpu->r[0] = (mem_r8(eng_va + ENG_OFF_SFX_ON) != 0 || mem_r8(eng_va + ENG_OFF_MUSIC_ON) != 0) ? 1u : 0u;
    return true;
}

/* 0x1000B678: CgameEngine::SyncMasterVolume */
bool decomp_engine_sync_master_volume(Cpu *cpu) {
    engine_sync_master_volume(cpu, cpu->r[0]);
    return true;
}

/* 0x1000B6AC: CgameEngine::StopAllAudio */
bool decomp_engine_stop_all_audio(Cpu *cpu) {
    engine_stop_all_audio(cpu->r[0]);
    return true;
}

/* 0x10094F5C -> 0x1000B6E4: MUiAudioCallback::PlaySfx thunk on CgameEngine */
bool decomp_engine_play_sfx_thunk(Cpu *cpu) {
    engine_play_sfx(cpu->r[0] - 4u, (int32_t)cpu->r[1], (uint8_t)(cpu->r[2] & 0xFFu));
    return true;
}

/* 0x1000B718: CgameEngine::StopSfx */
bool decomp_engine_stop_sfx(Cpu *cpu) {
    engine_stop_sfx(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

/* 0x1000B738: CgameEngine::IsSfxPlaying */
bool decomp_engine_is_sfx_playing(Cpu *cpu) {
    cpu->r[0] = (uint32_t)engine_is_sfx_playing(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

/* 0x1000B764: CgameEngine::StopLoopingSfx */
bool decomp_engine_stop_looping_sfx(Cpu *cpu) {
    engine_stop_looping_sfx(cpu->r[0]);
    return true;
}

/* ================= CGameLoopActive (0x1000B7A0..0x1000B8F8) ================= */

/* 0x1000B7A0: CGameLoopActive::CGameLoopActive(MGameLoopObserver*) */
bool decomp_gameloop_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t obs = cpu->r[1];
    call_guest_fn(cpu, 0x1009316Cu, self, (uint32_t)-20, 0, 0); /* CActive(-20) */
    mem_w32(self + 0x00u, VTABLE_CGAMELOOPACTIVE);
    mem_w32(self + 0x18u, obs);
    cpu->r[0] = self;
    return true;
}

/* 0x1000B7D4: CGameLoopActive::NewLC(MGameLoopObserver*) */
bool decomp_gameloop_new_lc(Cpu *cpu) {
    uint32_t obs = cpu->r[0];
    uint32_t self = call_guest_fn(cpu, 0x1009317Cu, 0x1Cu, 0, 0, 0); /* CBase::newL */
    if (self != 0) {
        call_guest_fn(cpu, 0x1009316Cu, self, (uint32_t)-20, 0, 0);
        mem_w32(self + 0x00u, VTABLE_CGAMELOOPACTIVE);
        mem_w32(self + 0x18u, obs);
    }
    call_guest_fn(cpu, 0x1009318Cu, self, 0, 0, 0); /* CleanupStack::PushL */
    call_guest_fn(cpu, 0x100931ACu, self, 0, 0, 0); /* CActiveScheduler::Add */
    cpu->r[0] = self;
    return true;
}

/* 0x1000B818: CGameLoopActive::NewL(MGameLoopObserver*) */
bool decomp_gameloop_new_l(Cpu *cpu) {
    decomp_gameloop_new_lc(cpu);
    uint32_t self = cpu->r[0];
    call_guest_fn(cpu, 0x10092E5Cu, 0, 0, 0, 0); /* CleanupStack::Pop */
    cpu->r[0] = self;
    return true;
}

/* 0x1000B834: CGameLoopActive::~CGameLoopActive */
bool decomp_gameloop_dtor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t flags = cpu->r[1];
    mem_w32(self + 0x00u, VTABLE_CGAMELOOPACTIVE);
    call_guest_fn(cpu, 0x10092E9Cu, self, 0, 0, 0);     /* CActive::Cancel */
    call_guest_fn(cpu, 0x1009319Cu, self, flags, 0, 0); /* CActive::~CActive */
    return true;
}

/* 0x1000B868: CGameLoopActive::ConstructL */
bool decomp_gameloop_construct_l(Cpu *cpu) {
    call_guest_fn(cpu, 0x100931ACu, cpu->r[0], 0, 0, 0); /* CActiveScheduler::Add */
    return true;
}

static void gameloop_run_l(Cpu *cpu, uint32_t self) {
    if (mem_r32(self + 8u) != 0) return; /* iStatus != KErrNone */
    uint32_t obs = mem_r32(self + 0x18u);
    uint32_t vtbl = mem_r32(obs);
    uint32_t cont = call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), obs, 0, 0, 0);
    if ((cont & 0xFFu) != 0) {
        uint32_t sp = cpu->r[13] - 4u;
        uint32_t saved_sp = cpu->r[13];
        cpu->r[13] = sp;
        mem_w32(sp, self + 4u); /* &iStatus */
        call_guest_fn(cpu, 0x1009314Cu, sp, 0u, 0, 0); /* User::RequestComplete */
        cpu->r[13] = saved_sp;
        call_guest_fn(cpu, 0x100931BCu, self, 0, 0, 0); /* CActive::SetActive */
    }
}

/* 0x1000B86C: CGameLoopActive::RunL */
bool decomp_gameloop_run_l(Cpu *cpu) {
    gameloop_run_l(cpu, cpu->r[0]);
    return true;
}

/* 0x1000B8C8: CGameLoopActive::Start */
bool decomp_gameloop_start(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t obs = mem_r32(self + 0x18u);
    uint32_t vtbl = mem_r32(obs);
    uint32_t skip = call_guest_fn(cpu, mem_r32(vtbl + 8u), obs, 0, 0, 0);
    if ((skip & 0xFFu) == 0)
        gameloop_run_l(cpu, self);
    return true;
}

/* 0x1000B8F8: CGameLoopActive::DoCancel */
bool decomp_gameloop_do_cancel(Cpu *cpu) {
    (void)cpu;
    return true;
}

/* 0x1000B8FC: CgameEngine::ClearMpBuffers */
bool decomp_engine_clear_mp_buffers(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    memset(mem_ptr(eng_va + 0x1819Eu), 0, 0x100u);
    memset(mem_ptr(eng_va + 0x186A0u), 0, 0x400u);
    memset(mem_ptr(eng_va + 0x1829Eu), 0, 0x400u);
    mem_w8(eng_va + 0x1819Du, 0);
    mem_w8(eng_va + 0x1819Cu, 0);
    engine_mp_reset_input_state();
    return true;
}
