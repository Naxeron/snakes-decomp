/*
 * Clean-room C decompilation of Snakes (6r45_1.app) CgameEngine High Scores,
 * Key Mapping, Encrypted Save/Load (sno.bin/sts.bin), Pause Menu, Scrolling
 * Menu Background & HUD Banner Animations (0x1001FAAC..0x10022344, 27 funcs).
 */
#include "engine.h"
#include "audio_groove.h"
#include "camera3d.h"
#include "sprite_loc.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/i18n.h"
#include "../runtime/interp.h"
#include "../renderer/gl_renderer.h"
#include <math.h>

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

#define LIT_STS_BIN_PATH  0x10097B2Cu /* "C:\\SYSTEM\\apps\\6R45\\sts.bin" */
#define LIT_SNO_BIN_PATH  0x10097B68u /* "C:\\SYSTEM\\apps\\6R45\\sno.bin" */
#define LIT_SAVE_DIR_PATH 0x10097BA4u /* "C:\\SYSTEM\\apps\\6R45\\" */

/* ================= Guest Call & Trap Helpers ================= */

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

static int32_t trap_call(Cpu *cpu, uint32_t target,
                         uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3,
                         uint32_t *ret_out) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t err_va = saved_sp - 4u;
    cpu->r[13] = err_va;
    TrapFrame *tf = hle_trap_push(cpu, err_va, err_va);
    if (setjmp(tf->env) == 0) {
        uint32_t ret = call_guest_fn(cpu, target, r0, r1, r2, r3);
        hle_trap_pop(cpu);
        if (ret_out) *ret_out = ret;
        cpu->r[13] = saved_sp;
        return 0;
    } else {
        hle_trap_caught(cpu, tf);
        int32_t err = (int32_t)mem_r32(err_va);
        if (ret_out) *ret_out = 0u;
        cpu->r[13] = saved_sp;
        return err;
    }
}

static inline bool engine_is_mp_active(uint32_t eng_va) {
    uint8_t mode = mem_r8(eng_va + ENG_OFF_GAME_MODE);
    if (mode == 0 || mode == 1) return false;
    return (int32_t)mem_r32(eng_va + ENG_OFF_PREV_STATE) != 0x11;
}

static inline void stream_read_block(Cpu *cpu, uint32_t stream_va, uint32_t dst_va, uint32_t len) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t des_va = saved_sp - 16u;
    cpu->r[13] = des_va;
    call_guest_fn(cpu, 0x10092FBCu, des_va, dst_va, len, len); /* TPtr8(dst, len, len) */
    call_guest_fn(cpu, 0x10093ACCu, stream_va, des_va, 0, 0);  /* RReadStream::ReadL */
    cpu->r[13] = saved_sp;
}

static inline void stream_write_block(Cpu *cpu, uint32_t stream_va, uint32_t src_va, uint32_t len) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t des_va = saved_sp - 16u;
    cpu->r[13] = des_va;
    call_guest_fn(cpu, 0x10092FBCu, des_va, src_va, len, len); /* TPtr8(src, len, len) */
    call_guest_fn(cpu, 0x10093ADCu, stream_va, des_va, 0, 0);  /* RWriteStream::WriteL */
    cpu->r[13] = saved_sp;
}

/* ================= Key Code Conversion Helper ================= */

static int32_t engine_scancode_to_idx(uint32_t key) {
    switch (key) {
        case 0x01u: return 21;
        case 0x0Eu: return 3;
        case 0x0Fu: return 4;
        case 0x10u: return 1;
        case 0x11u: return 2;
        case 0x12u: return 20;
        case 0x13u: return 22;
        case 0x2Au: return 16;
        case 0x30u: return 6;
        case 0x31u: return 7;
        case 0x32u: return 8;
        case 0x33u: return 9;
        case 0x34u: return 10;
        case 0x35u: return 11;
        case 0x36u: return 12;
        case 0x37u: return 13;
        case 0x38u: return 14;
        case 0x39u: return 15;
        case 0x7Fu: return 17;
        case 0xA4u: return 18;
        case 0xA5u: return 19;
        case 0xA7u: return 5;
        case 0xC4u: return 23;
        default:    return 0;
    }
}

/* ================= High Scores & Winners ================= */

/* 0x1001FAAC: CgameEngine::ComputeMpWinner */
bool decomp_engine_compute_mp_winner(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    mem_w32(eng_va + 0x17F5Cu, 0u);
    mem_w32(eng_va + 0x17F60u, 0u);
    mem_w32(eng_va + 0x17F64u, 0u);
    mem_w32(eng_va + 0x17F68u, 0u);
    mem_w32(eng_va + 0x17F6Cu, 0u);

    for (uint32_t i = 1; i <= 3; i++) {
        uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
        if (mem_r8(s_va + 0xCFFu) == 0) continue;

        uint32_t best_idx = mem_r32(eng_va + 0x17F5Cu);
        uint32_t best_va = mem_r32(eng_va + ENG_OFF_SNAKES + best_idx * 4u);

        int32_t w_cur  = (int32_t)mem_r32(s_va + 0xC3Cu);
        int32_t w_best = (int32_t)mem_r32(best_va + 0xC3Cu);
        if (w_cur != w_best) {
            if (w_cur > w_best)
                mem_w32(eng_va + 0x17F5Cu, i);
            continue;
        }

        uint32_t k_cur  = mem_r32(s_va + 0xC58u);
        uint32_t k_best = mem_r32(best_va + 0xC58u);
        if (k_cur != k_best) {
            if (k_cur > k_best)
                mem_w32(eng_va + 0x17F5Cu, i);
            continue;
        }

        uint32_t d_cur  = mem_r32(s_va + 0xC50u);
        uint32_t d_best = mem_r32(best_va + 0xC50u);
        if (d_cur < d_best) {
            mem_w32(eng_va + 0x17F5Cu, i);
        } else if (d_cur == d_best) {
            uint32_t tie_cnt = mem_r32(eng_va + 0x17F6Cu);
            mem_w32(eng_va + 0x17F5Cu + tie_cnt * 4u, i);
            mem_w32(eng_va + 0x17F6Cu, tie_cnt + 1u);
        }
    }
    return true;
}

static void engine_insert_highscore(Cpu *cpu, uint32_t eng_va, int32_t rank,
                                    uint32_t score, uint32_t level, uint32_t mult) {
    for (int32_t i = 9; i > rank; i--) {
        uint32_t cur = (uint32_t)i * 0x2CCu;
        uint32_t prv = (uint32_t)(i - 1) * 0x2CCu;
        call_guest_fn(cpu, 0x1007DAB4u, eng_va + 0x839Cu + cur, eng_va + 0x839Cu + prv, 0, 0);
        call_guest_fn(cpu, 0x1007DAB4u, eng_va + 0x9F94u + cur, eng_va + 0x9F94u + prv, 0, 0);
        call_guest_fn(cpu, 0x1007DAB4u, eng_va + 0xBB8Cu + cur, eng_va + 0xBB8Cu + prv, 0, 0);
    }
    uint32_t off = (uint32_t)rank * 0x2CCu;
    mem_w32(eng_va + 0x839Cu + off, score);
    mem_w32(eng_va + 0x9F94u + off, level);
    mem_w32(eng_va + 0xBB8Cu + off, mult);
    call_guest_fn(cpu, 0x10020948u, eng_va, 0, 0, 0); /* SaveSettingsL */
}

/* 0x1001FC18: CgameEngine::CheckHighScore */
bool decomp_engine_check_highscore(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    int32_t rank = -1;

    uint32_t cur_score = mem_r32(eng_va + 0x8380u);
    uint32_t cur_mult  = mem_r32(eng_va + 0x8384u);
    uint32_t lvl_idx   = mem_r32(eng_va + 0x1D94u);
    uint32_t cur_lvl   = mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + lvl_idx * 4u);

    for (int32_t i = 0; i <= 9 && rank == -1; i++) {
        uint32_t s_i = mem_r32(eng_va + 0x839Cu + (uint32_t)i * 0x2CCu);
        if (s_i < cur_score) {
            rank = i;
            break;
        }
        if (s_i == cur_score) {
            for (int32_t j = i; j <= 9; j++) {
                uint32_t m_j = mem_r32(eng_va + 0xBB8Cu + (uint32_t)j * 0x2CCu);
                if (m_j < cur_mult) {
                    rank = j;
                    break;
                }
                if (m_j == cur_mult) {
                    for (int32_t k = j; k <= 9; k++) {
                        uint32_t l_k = mem_r32(eng_va + 0x9F94u + (uint32_t)k * 0x2CCu);
                        if (l_k < cur_lvl) {
                            rank = k;
                            break;
                        }
                    }
                }
            }
        }
    }

    if (rank != -1) {
        engine_insert_highscore(cpu, eng_va, rank, cur_score, cur_lvl, cur_mult);
        mem_w8(eng_va + 0x1994u, 1);
    } else {
        mem_w8(eng_va + 0x1994u, 0);
    }
    return true;
}

/* 0x1001FDE0: CgameEngine::InsertHighScore */
bool decomp_engine_insert_highscore(Cpu *cpu) {
    uint32_t mult = mem_r32(cpu->r[13]);
    engine_insert_highscore(cpu, cpu->r[0], (int32_t)cpu->r[1], cpu->r[2], cpu->r[3], mult);
    return true;
}

/* 0x1001FEB8: CgameEngine::ResetHighScores */
bool decomp_engine_reset_highscores(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    for (uint32_t i = 0; i <= 9; i++) {
        uint32_t off = i * 0x2CCu;
        call_guest_fn(cpu, 0x1007DB04u, eng_va + 0x839Cu + off, 0, 0, 0);
        call_guest_fn(cpu, 0x1007DB04u, eng_va + 0x9F94u + off, 0, 0, 0);
        call_guest_fn(cpu, 0x1007DB04u, eng_va + 0xBB8Cu + off, 0, 0, 0);
    }
    return true;
}

/* 0x1001FF18: CgameEngine::SetMenuZOrder */
bool decomp_engine_set_menu_zorder(Cpu *cpu) {
    uint32_t rend_va = mem_r32(cpu->r[0] + ENG_OFF_RENDERER);
    call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-1000, 0, 0);
    return true;
}

/* 0x1001FF30: CgameEngine::ReturnToMainMenu */
bool decomp_engine_return_to_main_menu(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t mixer = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer != 0) {
        if (mem_r8(eng_va + ENG_OFF_SFX_ON) != 0)
            audio_mixer_stop_all_sfx(mixer);
        if (mem_r8(eng_va + ENG_OFF_MUSIC_ON) != 0)
            audio_mixer_stop_groove(mixer);
    }
    if (engine_is_mp_active(eng_va)) {
        call_guest_fn(cpu, 0x1000E7FCu, eng_va, 0, 0, 0);
    } else {
        uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
        call_guest_fn(cpu, 0x100503D0u, menu_mgr, 0u, 0, 0);
        uint32_t page = call_guest_fn(cpu, 0x100501E8u, menu_mgr, 0x3E8u, 0, 0);
        call_guest_fn(cpu, 0x100500B8u, menu_mgr, page, 1u, 0);
    }
    return true;
}

/* 0x1001FFF8: CgameEngine::ClearInputState */
bool decomp_engine_clear_input_state(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    memset(mem_ptr(eng_va + 0x1D18u), 0, 0x18u);
    memset(mem_ptr(eng_va + 0x1D30u), 0, 0x18u);
    memset(mem_ptr(eng_va + 0x1D48u), 0, 9u);
    memset(mem_ptr(eng_va + 0x1D51u), 0, 9u);
    memset(mem_ptr(eng_va + 0x1D5Au), 0, 9u);
    memset(mem_ptr(eng_va + 0x1819Eu), 0, 0x100u);
    memset(mem_ptr(eng_va + 0x1829Eu), 0, 0x400u);
    call_guest_fn(cpu, 0x1000B8FCu, eng_va, 0, 0, 0);
    return true;
}

/* ================= Key Bindings ================= */

/* 0x10020088: CgameEngine::ScanCodeToKeyIndex */
bool decomp_engine_scancode_to_idx(Cpu *cpu) {
    cpu->r[0] = (uint32_t)engine_scancode_to_idx(cpu->r[1]);
    return true;
}

/* 0x10020468: CgameEngine::KeyToAction */
bool decomp_engine_key_to_action(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    int32_t idx = engine_scancode_to_idx(cpu->r[1]);
    cpu->r[0] = mem_r32(eng_va + 0x190Cu + (uint32_t)idx * 4u);
    return true;
}

static void engine_init_default_keys(uint32_t eng_va) {
    for (uint32_t i = 0; i <= 0x17; i++)
        mem_w32(eng_va + 0x190Cu + i * 4u, 0xFFFFFFFFu);
    for (uint32_t i = 0; i <= 8; i++)
        mem_w32(eng_va + 0x196Cu + i * 4u, i);

    mem_w32(eng_va + 0x1918u, 0u);
    mem_w32(eng_va + 0x191Cu, 1u);
    mem_w32(eng_va + 0x1938u, 2u);
    mem_w32(eng_va + 0x1940u, 3u);
    mem_w32(eng_va + 0x1934u, 6u);
    mem_w32(eng_va + 0x193Cu, 7u);
    mem_w32(eng_va + 0x1944u, 5u);
    mem_w32(eng_va + 0x192Cu, 4u);
    mem_w32(eng_va + 0x1930u, 8u);

    mem_w32(eng_va + 0x196Cu, 3u);
    mem_w32(eng_va + 0x1970u, 4u);
    mem_w32(eng_va + 0x1974u, 11u);
    mem_w32(eng_va + 0x1978u, 13u);
    mem_w32(eng_va + 0x1984u, 10u);
    mem_w32(eng_va + 0x1988u, 12u);
    mem_w32(eng_va + 0x197Cu, 8u);
    mem_w32(eng_va + 0x198Cu, 9u);
    mem_w32(eng_va + 0x1980u, 14u);
}

/* 0x10020488: CgameEngine::InitDefaultKeyBindings */
bool decomp_engine_init_default_keys(Cpu *cpu) {
    engine_init_default_keys(cpu->r[0]);
    return true;
}

/* 0x100205D0: CgameEngine::RebindKey */
bool decomp_engine_rebind_key(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t action = cpu->r[2];
    int32_t kidx = engine_scancode_to_idx(cpu->r[1]);

    uint32_t old_kidx = mem_r32(eng_va + 0x196Cu + action * 4u);
    mem_w32(eng_va + 0x190Cu + old_kidx * 4u, 0xFFFFFFFFu);

    for (uint32_t i = 0; i <= 8; i++) {
        if ((int32_t)mem_r32(eng_va + 0x196Cu + i * 4u) == kidx) {
            uint32_t prev_act = mem_r32(eng_va + 0x190Cu + (uint32_t)kidx * 4u);
            mem_w32(eng_va + 0x190Cu + (uint32_t)kidx * 4u, 0xFFFFFFFFu);
            mem_w32(eng_va + 0x196Cu + prev_act * 4u, 0u);
        }
    }

    mem_w32(eng_va + 0x190Cu + (uint32_t)kidx * 4u, action);
    mem_w32(eng_va + 0x196Cu + action * 4u, (uint32_t)kidx);
    return true;
}

/* ================= Save / Load (sno.bin & sts.bin) ================= */

/* 0x10020660: CgameEngine::LoadSettingsTrap */
bool decomp_engine_load_settings_trap(Cpu *cpu) {
    trap_call(cpu, 0x100206A0u, cpu->r[0], 0, 0, 0, NULL);
    return true;
}

/* 0x100206A0: CgameEngine::LoadSettingsL */
bool decomp_engine_load_settings_l(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t rfs_va = eng_va + ENG_OFF_RFS;
    uint32_t stream_va = 0;

    int32_t err = trap_call(cpu, 0x1004A4B0u, eng_va, rfs_va, LIT_SNO_BIN_PATH, 0, &stream_va);
    if (stream_va == 0 || err != 0) {
        call_guest_fn(cpu, 0x1004A700u, eng_va, rfs_va, stream_va, 0);
        if (err != -1) {
            mem_w32(eng_va + 0x1998u, 1u);
            call_guest_fn(cpu, 0x10093CBCu, rfs_va, LIT_SNO_BIN_PATH, 0, 0);
        }
        return true;
    }

    uint32_t saved_sp = cpu->r[13];
    uint32_t ver_va = saved_sp - 4u;
    cpu->r[13] = ver_va;
    stream_read_block(cpu, stream_va, ver_va, 4u);
    uint32_t ver = mem_r32(ver_va);
    cpu->r[13] = saved_sp;

    if (ver != 5u) {
        call_guest_fn(cpu, 0x1004A700u, eng_va, rfs_va, stream_va, 0);
        call_guest_fn(cpu, 0x10093CBCu, rfs_va, LIT_SNO_BIN_PATH, 0, 0);
        return true;
    }

    for (uint32_t i = 0; i <= 9; i++) {
        uint32_t off = i * 0x2CCu;
        call_guest_fn(cpu, 0x1007DC80u, eng_va + 0x839Cu + off, stream_va, 0, 0);
        call_guest_fn(cpu, 0x1007DC80u, eng_va + 0x9F94u + off, stream_va, 0, 0);
        call_guest_fn(cpu, 0x1007DC80u, eng_va + 0xBB8Cu + off, stream_va, 0, 0);
    }

    stream_read_block(cpu, stream_va, eng_va + 0x006Cu, 0x22Cu);
    stream_read_block(cpu, stream_va, eng_va + 0x190Cu, 0x60u);
    stream_read_block(cpu, stream_va, eng_va + 0x196Cu, 0x24u);

    uint32_t saved_lang = mem_r32(eng_va + 0x80u);
    if (saved_lang > (uint32_t)I18N_LANG_COUNT) saved_lang = 1u;
    if (i18n_get_cli_lang() > 0) saved_lang = (uint32_t)i18n_get_cli_lang();
    mem_w32(eng_va + ENG_OFF_LANG_ID, saved_lang);
    mem_w8(eng_va + 0x09C1u, mem_r8(eng_va + 0x84u));
    call_guest_fn(cpu, 0x10092F0Cu, eng_va + 0x09C4u, eng_va + 0x0088u, 0, 0);

    uint32_t arena_online = mem_r32(eng_va + ENG_OFF_ARENA_ONLINE);
    if (arena_online != 0) {
        uint32_t cfg_va = eng_va + 0x19B8u;
        stream_read_block(cpu, stream_va, cfg_va, 0x40u);
        stream_read_block(cpu, stream_va, cfg_va + 0x40u, 0x40u);
        uint32_t vtbl = mem_r32(arena_online);
        call_guest_fn(cpu, mem_r32(vtbl + 0x3Cu), arena_online, cfg_va, 0, 0);
    }

    mem_w32(eng_va + 0x1998u, 0u);
    call_guest_fn(cpu, 0x1004A700u, eng_va, rfs_va, stream_va, 0);
    return true;
}

/* 0x10020948: CgameEngine::SaveSettingsL */
bool decomp_engine_save_settings_l(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    if ((call_guest_fn(cpu, 0x10020C34u, eng_va, 0x4000u, 0, 0) & 0xFFu) == 0)
        return true;

    uint32_t rfs_va = eng_va + ENG_OFF_RFS;
    uint32_t stream_va = 0;
    int32_t err = trap_call(cpu, 0x1004A2F0u, eng_va, rfs_va, LIT_SNO_BIN_PATH, 0, &stream_va);

    if (stream_va != 0 && err == 0) {
        uint32_t saved_sp = cpu->r[13];
        uint32_t ver_va = saved_sp - 4u;
        cpu->r[13] = ver_va;
        mem_w32(ver_va, 5u);
        stream_write_block(cpu, stream_va, ver_va, 4u);
        cpu->r[13] = saved_sp;

        for (uint32_t i = 0; i <= 9; i++) {
            uint32_t off = i * 0x2CCu;
            call_guest_fn(cpu, 0x1007DBD8u, eng_va + 0x839Cu + off, stream_va, 0, 0);
            call_guest_fn(cpu, 0x1007DBD8u, eng_va + 0x9F94u + off, stream_va, 0, 0);
            call_guest_fn(cpu, 0x1007DBD8u, eng_va + 0xBB8Cu + off, stream_va, 0, 0);
        }

        mem_w32(eng_va + 0x80u, mem_r32(eng_va + ENG_OFF_LANG_ID));
        mem_w8(eng_va + 0x84u, mem_r8(eng_va + 0x09C1u));
        call_guest_fn(cpu, 0x10092F0Cu, eng_va + 0x0088u, eng_va + 0x09C4u, 0, 0);

        stream_write_block(cpu, stream_va, eng_va + 0x006Cu, 0x22Cu);
        stream_write_block(cpu, stream_va, eng_va + 0x190Cu, 0x60u);
        stream_write_block(cpu, stream_va, eng_va + 0x196Cu, 0x24u);

        uint32_t arena_online = mem_r32(eng_va + ENG_OFF_ARENA_ONLINE);
        if (arena_online != 0) {
            uint32_t cfg_va = eng_va + 0x19B8u;
            uint32_t vtbl = mem_r32(arena_online);
            call_guest_fn(cpu, mem_r32(vtbl + 0x38u), arena_online, cfg_va, 0, 0);
            stream_write_block(cpu, stream_va, cfg_va, 0x40u);
            stream_write_block(cpu, stream_va, cfg_va + 0x40u, 0x40u);
        }
    }

    call_guest_fn(cpu, 0x1004A394u, eng_va, rfs_va, stream_va, 0);
    return true;
}

/* 0x10020B80: CgameEngine::DeleteSavedGame */
bool decomp_engine_delete_saved_game(Cpu *cpu) {
    uint32_t rfs_va = cpu->r[0] + ENG_OFF_RFS;
    cpu->r[0] = call_guest_fn(cpu, 0x10093CBCu, rfs_va, LIT_STS_BIN_PATH, 0, 0);
    return true;
}

/* 0x10020B94: CgameEngine::ResetAllData */
bool decomp_engine_reset_all_data(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t rfs_va = eng_va + ENG_OFF_RFS;

    call_guest_fn(cpu, 0x10093CBCu, rfs_va, LIT_STS_BIN_PATH, 0, 0);
    call_guest_fn(cpu, 0x10093CBCu, rfs_va, LIT_SNO_BIN_PATH, 0, 0);
    call_guest_fn(cpu, 0x10093CCCu, rfs_va, LIT_SAVE_DIR_PATH, 0, 0);

    mem_w8(eng_va + ENG_OFF_SFX_ON, 1);
    mem_w8(eng_va + ENG_OFF_MUSIC_ON, 1);
    mem_w32(eng_va + ENG_OFF_MASTER_VOL, 4u);
    mem_w32(eng_va + ENG_OFF_SFX_VOL, 8u);
    mem_w32(eng_va + ENG_OFF_MUSIC_VOL, 6u);

    engine_apply_audio_settings(cpu, eng_va);

    uint32_t mixer = mem_r32(eng_va + ENG_OFF_MIXER);
    if (mixer != 0) {
        audio_mixer_set_volume(cpu, mixer, (int32_t)mem_r32(eng_va + ENG_OFF_MASTER_VOL));
        audio_mixer_set_groove(mixer, mem_r32(eng_va + ENG_OFF_MENU_GROOVE));
    }
    engine_init_default_keys(eng_va);
    return true;
}

/* 0x10020C34: CgameEngine::CheckFreeDiskSpace */
bool decomp_engine_check_disk_space(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t needed = cpu->r[1];
    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 0x230u;
    cpu->r[13] = sp;

    uint32_t vol_va = sp + 8u;
    call_guest_fn(cpu, 0x10093CDCu, vol_va, 0, 0, 0); /* TVolumeInfo() */

    bool low_space = true;
    if (call_guest_fn(cpu, 0x10093CECu, 2u, 0, 0, 0) != 0) { /* IsValidDrive(EDriveC=2) */
        if (call_guest_fn(cpu, 0x10093CFCu, eng_va + ENG_OFF_RFS, vol_va, 2u, 0) == 0) {
            mem_w32(sp + 0u, needed);
            mem_w32(sp + 4u, 0u);
            uint32_t lt = call_guest_fn(cpu, 0x100932DCu, sp + 0x24u, sp, 0, 0);
            low_space = (lt != 0);
        }
    }

    cpu->r[13] = saved_sp;

    if (!low_space) {
        cpu->r[0] = 1u;
        return true;
    }

    uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
    uint32_t page = call_guest_fn(cpu, 0x100501E8u, menu_mgr, 0x456u, 0, 0);
    call_guest_fn(cpu, 0x100500B8u, menu_mgr, page, 1u, 0);
    cpu->r[0] = 0u;
    return true;
}

/* 0x10020CF8: CgameEngine::SaveGameState */
bool decomp_engine_save_game_state(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    if ((call_guest_fn(cpu, 0x10020C34u, eng_va, 0x4000u, 0, 0) & 0xFFu) == 0)
        return true;
    if (engine_is_mp_active(eng_va))
        return true;

    if (mem_r32(eng_va + 0x838Cu) == 0u) {
        call_guest_fn(cpu, 0x10020B80u, eng_va, 0, 0, 0);
        return true;
    }

    uint32_t rfs_va = eng_va + ENG_OFF_RFS;
    uint32_t stream_va = 0;
    int32_t err = trap_call(cpu, 0x1004A2F0u, eng_va, rfs_va, LIT_STS_BIN_PATH, 0, &stream_va);
    if (stream_va != 0 && err == 0)
        trap_call(cpu, 0x10020F9Cu, eng_va, stream_va, 0, 0, NULL);
    call_guest_fn(cpu, 0x1004A394u, eng_va, rfs_va, stream_va, 0);
    return true;
}

/* 0x10020E1C: CgameEngine::LoadGameState */
bool decomp_engine_load_game_state(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t rfs_va = eng_va + ENG_OFF_RFS;
    mem_w32(eng_va + 0x199Cu, 0u);

    uint32_t stream_va = 0;
    int32_t err = trap_call(cpu, 0x1004A4B0u, eng_va, rfs_va, LIT_STS_BIN_PATH, 0, &stream_va);
    if (stream_va == 0 || err != 0) {
        call_guest_fn(cpu, 0x1004A700u, eng_va, rfs_va, stream_va, 0);
        if (err != -1) {
            mem_w32(eng_va + 0x199Cu, 1u);
            call_guest_fn(cpu, 0x10093CBCu, rfs_va, LIT_STS_BIN_PATH, 0, 0);
        }
        cpu->r[0] = 0u;
        return true;
    }

    call_guest_fn(cpu, 0x100132E4u, eng_va, 0, 0, 0);
    int32_t err2 = trap_call(cpu, 0x10021144u, eng_va, stream_va, 0, 0, NULL);
    mem_w8(eng_va + 0x19A8u, 1);
    call_guest_fn(cpu, 0x1004A700u, eng_va, rfs_va, stream_va, 0);
    cpu->r[0] = (err2 == 0) ? 1u : 0u;
    return true;
}

/* 0x10020F40: CgameEngine::HasSavedGame */
bool decomp_engine_has_saved_game(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t saved_sp = cpu->r[13];
    uint32_t rfile_va = saved_sp - 8u;
    cpu->r[13] = rfile_va;
    mem_w32(rfile_va + 0u, 0u);
    mem_w32(rfile_va + 4u, 0u);

    uint32_t ok = 0;
    if (call_guest_fn(cpu, 0x10093D0Cu, rfile_va, eng_va + ENG_OFF_RFS, LIT_STS_BIN_PATH, 0u) == 0) {
        call_guest_fn(cpu, 0x10093D1Cu, rfile_va, 0, 0, 0);
        ok = 1;
    }
    cpu->r[13] = saved_sp;
    cpu->r[0] = ok;
    return true;
}

/* 0x10020F9C: CgameEngine::SerializeGameStateL */
bool decomp_engine_serialize_game_state(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t stream_va = cpu->r[1];
    if (engine_is_mp_active(eng_va)) return true;

    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 0x1C0u;
    cpu->r[13] = sp;

    uint32_t pkt_va = sp + 0x0Cu;
    for (uint32_t off = 0x160u; off <= 0x1A0u; off += 0x20u) {
        mem_w32(sp + off + 0x0Cu, 0u);
        mem_w32(sp + off + 0x10u, 0u);
        call_guest_fn(cpu, 0x1009539Cu, sp + off, 1u, 0, 0);
    }

    memcpy(mem_ptr(pkt_va), mem_ptr(eng_va + 0x17ACu), 0x138u);
    mem_w32(sp + 0x144u, mem_r32(eng_va + 0x1D94u));
    mem_w32(sp + 0x148u, mem_r32(eng_va + 0x8378u));
    mem_w32(sp + 0x14Cu, mem_r32(eng_va + 0x837Cu));
    mem_w32(sp + 0x150u, mem_r32(eng_va + 0x8380u));
    mem_w32(sp + 0x154u, mem_r32(eng_va + 0x8384u));
    mem_w32(sp + 0x158u, mem_r32(eng_va + 0x8388u));
    mem_w32(sp + 0x15Cu, mem_r32(eng_va + 0x838Cu));

    memcpy(mem_ptr(sp + 0x160u), mem_ptr(eng_va + 0x18B24u), 0x20u);
    memcpy(mem_ptr(sp + 0x180u), mem_ptr(eng_va + 0x18B44u), 0x20u);
    memcpy(mem_ptr(sp + 0x1A0u), mem_ptr(eng_va + 0x18B64u), 0x20u);

    stream_write_block(cpu, stream_va, pkt_va, 0x1B4u);
    cpu->r[13] = saved_sp;
    return true;
}

/* 0x10021144: CgameEngine::DeserializeGameStateL */
bool decomp_engine_deserialize_game_state(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t stream_va = cpu->r[1];

    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 0x1C0u;
    cpu->r[13] = sp;

    uint32_t pkt_va = sp + 0x0Cu;
    for (uint32_t off = 0x160u; off <= 0x1A0u; off += 0x20u) {
        mem_w32(sp + off + 0x0Cu, 0u);
        mem_w32(sp + off + 0x10u, 0u);
        call_guest_fn(cpu, 0x1009539Cu, sp + off, 1u, 0, 0);
    }

    stream_read_block(cpu, stream_va, pkt_va, 0x1B4u);

    memcpy(mem_ptr(eng_va + 0x17ACu), mem_ptr(pkt_va), 0x138u);
    mem_w32(eng_va + 0x1D94u, mem_r32(sp + 0x144u));
    mem_w32(eng_va + 0x8378u, mem_r32(sp + 0x148u));
    mem_w32(eng_va + 0x837Cu, mem_r32(sp + 0x14Cu));
    mem_w32(eng_va + 0x8380u, mem_r32(sp + 0x150u));
    mem_w32(eng_va + 0x8384u, mem_r32(sp + 0x154u));
    mem_w32(eng_va + 0x8388u, mem_r32(sp + 0x158u));
    mem_w32(eng_va + 0x838Cu, mem_r32(sp + 0x15Cu));

    memcpy(mem_ptr(eng_va + 0x18AA4u), mem_ptr(sp + 0x160u), 0x20u);
    memcpy(mem_ptr(eng_va + 0x18AC4u), mem_ptr(sp + 0x180u), 0x20u);
    memcpy(mem_ptr(eng_va + 0x18AE4u), mem_ptr(sp + 0x1A0u), 0x20u);

    cpu->r[13] = saved_sp;
    return true;
}

/* ================= Pause Menu & Focus Handling ================= */

static void engine_open_pause_menu(Cpu *cpu, uint32_t eng_va, int32_t is_mp) {
    uint32_t view_va = mem_r32(eng_va + ENG_OFF_VIEW);
    if (mem_r8(view_va + 0xDCu) != 0) return;

    uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
    if ((call_guest_fn(cpu, 0x1005057Cu, menu_mgr, 0x45Cu, 0, 0) & 0xFFu) != 0) return;
    if ((call_guest_fn(cpu, 0x1005057Cu, menu_mgr, 0x3F1u, 0, 0) & 0xFFu) != 0) return;

    int32_t state = (int32_t)mem_r32(eng_va + ENG_OFF_STATE);
    if (state == 1) return;
    if ((call_guest_fn(cpu, 0x100507CCu, menu_mgr, 0, 0, 0) & 0xFFu) != 0) return;

    mem_w32(eng_va + ENG_OFF_PREV_STATE, (uint32_t)state);

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    mem_w32(rend_va + 0x2A4u, 1u);
    mem_w32(rend_va + 0x2A8u, 0u);
    mem_w8(rend_va + 0x2ACu, 1);
    mem_w8(rend_va + 0x299u, 0);

    if ((call_guest_fn(cpu, 0x10050390u, menu_mgr, 0, 0, 0) & 0xFFu) == 0) {
        uint32_t bg_sp = mem_r32(eng_va + 0x834Cu);
        call_guest_fn(cpu, 0x1008BB8Cu, bg_sp, mem_r32(rend_va + 0x274u), 0, 0);
        call_guest_fn(cpu, 0x1008D33Cu, bg_sp, mem_r32(rend_va + 0x268u), 8u, 0);
        mem_w8(eng_va + 0x833Cu, 0);
    }

    audio_mixer_stop_all_sfx(mem_r32(eng_va + ENG_OFF_MIXER));
    call_guest_fn(cpu, 0x100503D0u, menu_mgr, 0u, 0, 0);

    state = (int32_t)mem_r32(eng_va + ENG_OFF_STATE);
    if (state == 2 || state == 16) {
        call_guest_fn(cpu, 0x10039AD4u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER),
                      mem_r32(eng_va + 0x18B90u), 0, 0);
    }

    uint32_t page_id = (is_mp != 0) ? 0x45Cu : 0x3F1u;
    uint32_t page = call_guest_fn(cpu, 0x100501E8u, menu_mgr, page_id, 0, 0);
    call_guest_fn(cpu, 0x100500B8u, menu_mgr, page, 1u, 0);
    mem_w8(eng_va + ENG_OFF_ACTIVE_FLAG, 0);
}

/* 0x100212A4: CgameEngine::OpenPauseMenu */
bool decomp_engine_open_pause_menu(Cpu *cpu) {
    engine_open_pause_menu(cpu, cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

static void engine_request_pause(Cpu *cpu, uint32_t eng_va) {
    uint32_t state = mem_r32(eng_va + ENG_OFF_STATE);
    switch (state) {
        case 0: case 1: case 7: case 11: case 13: case 23:
            return;
        case 2: case 16:
            if (engine_is_mp_active(eng_va)) {
                if (mem_r8(eng_va + 0x1724u) != 0) return;
                mem_w8(eng_va + 0x032Cu, mem_r8(eng_va + 0x17A4u));
                call_guest_fn(cpu, 0x1000E2A8u, eng_va, 1u, 0, 0);
                return;
            } else {
                uint32_t p_idx = mem_r32(eng_va + 0x17A4u);
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + p_idx * 4u);
                if (mem_r8(s_va + 0xC6Cu) != 0) return;
                call_guest_fn(cpu, 0x10082684u, s_va, 0, 0, 0);
                engine_open_pause_menu(cpu, eng_va, 0);
                return;
            }
        default:
            engine_open_pause_menu(cpu, eng_va, 0);
            return;
    }
}

/* 0x1002145C: CgameEngine::RequestPause */
bool decomp_engine_request_pause(Cpu *cpu) {
    engine_request_pause(cpu, cpu->r[0]);
    return true;
}

/* 0x100215A8: CgameEngine::OnFocusLost */
bool decomp_engine_on_focus_lost(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t flag = cpu->r[1];
    uint32_t state = mem_r32(eng_va + ENG_OFF_STATE);
    switch (state) {
        case 0: case 1: case 9: case 13: case 18: case 21: case 22: case 23:
            mem_w8(eng_va + ENG_OFF_ACTIVE_FLAG, 0);
            return true;
        case 19: {
            engine_stop_looping_sfx(eng_va);
            uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
            uint32_t page = call_guest_fn(cpu, 0x100501E8u, menu_mgr, 0x3E8u, 0, 0);
            call_guest_fn(cpu, 0x100500B8u, menu_mgr, page, 1u, 0);
            mem_w8(eng_va + ENG_OFF_ACTIVE_FLAG, 0);
            return true;
        }
        default:
            if (flag != 0)
                mem_w8(eng_va + ENG_OFF_ACTIVE_FLAG, 1);
            engine_request_pause(cpu, eng_va);
            return true;
    }
}

/* ================= Scrolling Menu Background ================= */

/* 0x10021680: CgameEngine::DrawMenuBackground */
bool decomp_engine_draw_menu_bg(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t stk[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };

    if (mem_r8(eng_va + 0x833Cu) != 0) {
        mem_w32(rend_va + 0x2A4u, 1u);
        mem_w32(rend_va + 0x2A8u, 0u);
        mem_w8(rend_va + 0x2ACu, 1);

        int32_t x, y;
        uint32_t flip;
        float sub_x = 0.0f, sub_y = 0.0f;

        if (g_interp_subframe && interp_get_menu_bg_scroll(eng_va, &x, &y, &sub_x, &sub_y, &flip)) {
            /* Use smoothly interpolated scroll position without mutating authoritative coordinates */
        } else {
            x = (int32_t)mem_r32(eng_va + 0x8340u) - 2;
            if (x < -0xB0) x += 0xB0;
            mem_w32(eng_va + 0x8340u, (uint32_t)x);

            y = (int32_t)mem_r32(eng_va + 0x8344u) - 2;
            mem_w32(eng_va + 0x8344u, (uint32_t)y);
            flip = mem_r32(eng_va + 0x8348u);
            if (y < -0xCE) {
                flip = (flip == 1u) ? 0u : 1u;
                mem_w32(eng_va + 0x8348u, flip);
                y += 0xCE;
                mem_w32(eng_va + 0x8344u, (uint32_t)y);
            }
        }

        call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0x7FFFFFFFu, 0, 0);

        uint32_t sp_top = (flip == 1u) ? mem_r32(eng_va + 0x834Cu) : mem_r32(eng_va + 0x8350u);
        uint32_t sp_bot = (flip == 1u) ? mem_r32(eng_va + 0x8350u) : mem_r32(eng_va + 0x834Cu);

        if (g_interp_subframe) {
            g_gl_bg_spr_a       = sp_top;
            g_gl_bg_spr_b       = sp_bot;
            g_gl_sprite_subpx_x = sub_x;
            g_gl_sprite_subpx_y = sub_y;
        }
        if (gl_full_aspect_active()) {
            float pl, pr, pt, pb;
            gl_renderer_get_proj_x(&pl, &pr);
            gl_renderer_get_proj_y(&pt, &pb);
            int32_t start_x = x + 0x58;
            while (start_x - 0x58 > (int32_t)floorf(pl) - 2) start_x -= 0xB0;
            int32_t end_x = (int32_t)ceilf(pr) + 0x58 + 2;

            int32_t start_row = 0;
            while (y + start_row * 0xCE > (int32_t)floorf(pt) - 2) start_row--;
            int32_t end_y_edge = (int32_t)ceilf(pb) + 2;

            for (int32_t row = start_row; y + row * 0xCE <= end_y_edge; row++) {
                uint32_t sp = ((row & 1) == 0) ? sp_top : sp_bot;
                int32_t ty = (y + 0x67) + row * 0xCE;
                for (int32_t tx = start_x; tx <= end_x; tx += 0xB0) {
                    call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)tx, (uint32_t)ty, sp, stk, 3);
                }
            }
        } else {
            call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)(x + 0x58),  (uint32_t)(y + 0x67),  sp_top, stk, 3);
            call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)(x + 0x108), (uint32_t)(y + 0x67),  sp_top, stk, 3);
            call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)(x + 0x58),  (uint32_t)(y + 0x135), sp_bot, stk, 3);
            call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)(x + 0x108), (uint32_t)(y + 0x135), sp_bot, stk, 3);
        }
        call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0u, 0, 0);
    } else {
        uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
        if ((call_guest_fn(cpu, 0x100505ECu, menu_mgr, 0x3FBu, 0x404u, 0) & 0xFFu) == 0) {
            call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0x7FFFFFFFu, 0, 0);
            call_guest_fn_stack(cpu, 0x10038B98u, rend_va, 0x58u, 0x67u, mem_r32(eng_va + 0x834Cu), stk, 3);
            call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0u, 0, 0);
        }
    }
    return true;
}

/* 0x1002198C: CgameEngine::BuildMenuBgSprites */
bool decomp_engine_build_menu_bg(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t force = cpu->r[1];
    if (force == 0 && mem_r8(eng_va + 0x833Cu) != 0) return true;

    uint32_t sp_b = mem_r32(eng_va + 0x8350u);
    uint32_t sp_a = mem_r32(eng_va + 0x834Cu);
    uint32_t logo = mem_r32(eng_va + 0x8354u);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t fade_black = mem_r32(rend_va + 0x268u);

    call_guest_fn(cpu, 0x1008CC80u, sp_b, 0xF000u, 0, 0);

    int32_t y = 0x23;
    int32_t row = 0;
    while (y < (int32_t)mem_r32(sp_b + 0x20u)) {
        if (row & 1) {
            call_guest_fn(cpu, 0x1008BBCCu, sp_b, 0u, (uint32_t)y, logo);
            call_guest_fn(cpu, 0x1008BBCCu, sp_b, 0xB0u, (uint32_t)y, logo);
            y += 1;
        } else {
            call_guest_fn(cpu, 0x1008BBCCu, sp_b, 0x58u, (uint32_t)y, logo);
        }
        row++;
        y += 0x45;
    }

    call_guest_fn(cpu, 0x1008D33Cu, sp_b, fade_black, 4u, 0);
    call_guest_fn(cpu, 0x1008BBCCu, sp_a, 0x58u, 0x67u, sp_b);

    y = 0x23;
    row = 0;
    while (y < (int32_t)mem_r32(sp_b + 0x20u)) {
        if (row & 1) {
            call_guest_fn(cpu, 0x1008BBCCu, sp_b, 0x58u, (uint32_t)y, logo);
            y += 1;
        } else {
            call_guest_fn(cpu, 0x1008BBCCu, sp_b, 0u, (uint32_t)y, logo);
            call_guest_fn(cpu, 0x1008BBCCu, sp_b, 0xB0u, (uint32_t)y, logo);
        }
        row++;
        y += 0x45;
    }

    call_guest_fn(cpu, 0x1008D33Cu, sp_b, fade_black, 4u, 0);
    mem_w8(eng_va + 0x833Cu, 1);
    return true;
}

/* ================= HUD Banners (SNAKES / NGAGE / 1UP / Alert) ================= */

static void engine_trigger_hud_banner(Cpu *cpu, uint32_t eng_va, uint32_t event_type, uint32_t arg) {
    uint32_t slot_va = 0;
    int32_t play_sfx = -1;

    if (event_type == 0x20000000u) {
        slot_va = eng_va + 0x18AA4u;
        mem_w8(eng_va + 0x18AC4u, 0);
        uint32_t mask = mem_r32(slot_va + 4u) | arg;
        mem_w32(slot_va + 4u, mask);
        play_sfx = (mask == 0x3Fu) ? 0x12 : 0x10;
    } else if (event_type == 0x40000000u) {
        slot_va = eng_va + 0x18AC4u;
        mem_w8(eng_va + 0x18AA4u, 0);
        uint32_t mask = mem_r32(slot_va + 4u) | arg;
        mem_w32(slot_va + 4u, mask);
        if (mask != 0x1Fu) play_sfx = 0x10;
    } else if (event_type == 0x1B000u) {
        mem_w32(eng_va + 0x838Cu, mem_r32(eng_va + 0x838Cu) + 1u);
        slot_va = eng_va + 0x18AE4u;
        play_sfx = 0x11;
    } else if (event_type == 0x80000000u) {
        slot_va = eng_va + 0x18B04u;
        mem_w32(slot_va + 0x1Cu, arg);
        if (!engine_is_sfx_playing(eng_va, 1))
            play_sfx = 1;
    } else {
        return;
    }

    if (play_sfx >= 0) {
        uint32_t iface = eng_va + 4u;
        uint32_t vtbl = mem_r32(iface);
        call_guest_fn(cpu, mem_r32(vtbl + 0x20u), iface, (uint32_t)play_sfx, 1u, 0);
    }

    mem_w32(slot_va + 4u, mem_r32(slot_va + 4u) | arg);
    mem_w32(slot_va + 8u, mem_r32(slot_va + 8u) | arg);
    mem_w8(slot_va + 0u, 0);
    mem_w32(slot_va + 0x0Cu, 0u);
    mem_w32(slot_va + 0x10u, 0u);
    mem_w32(slot_va + 0x14u, 0u);
    mem_w32(slot_va + 0x18u, 0u);
    mem_w8(slot_va + 0u, 1);
}

/* 0x10021BD4: CgameEngine::OnHudBannerEvent */
bool decomp_engine_hud_banner_event(Cpu *cpu) {
    engine_trigger_hud_banner(cpu, cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

/* 0x10021D3C: CgameEngine::UpdateHudBanners */
bool decomp_engine_update_hud_banners(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    /* Slot 0: SNAKES word banner (+0x18AA4) */
    if (mem_r8(eng_va + 0x18AA4u) != 0) {
        uint32_t tick = mem_r32(eng_va + 0x18AB8u) + 1u;
        mem_w32(eng_va + 0x18AB8u, tick);
        uint32_t phase = mem_r32(eng_va + 0x18ABCu);
        switch (phase) {
            case 0:
                if (tick == 8u) {
                    mem_w32(eng_va + 0x18ABCu, phase + 1u);
                    mem_w32(eng_va + 0x18AB8u, 0u);
                }
                mem_w32(eng_va + 0x18AB0u, mem_r32(eng_va + 0x18AB0u) + 0x600u);
                break;
            case 1:
                if (tick == 0x18u) {
                    mem_w32(eng_va + 0x18ABCu, phase + 1u);
                    mem_w32(eng_va + 0x18AB8u, 0u);
                }
                break;
            case 2:
                if (tick == 8u) {
                    mem_w32(eng_va + 0x18ABCu, phase + 1u);
                    mem_w32(eng_va + 0x18AB8u, 0u);
                }
                mem_w32(eng_va + 0x18AB4u, mem_r32(eng_va + 0x18AB4u) + 0x100u);
                break;
            case 3: {
                if (tick == 8u) {
                    mem_w32(eng_va + 0x18ABCu, phase + 1u);
                    mem_w32(eng_va + 0x18AB8u, 0u);
                }
                int32_t sc = (int32_t)mem_r32(eng_va + 0x18AB0u) + 0x400;
                mem_w32(eng_va + 0x18AB0u, (uint32_t)sc);
                mem_w32(eng_va + 0x18AB4u, mem_r32(eng_va + 0x18AB4u) + 0x100u);
                sc += (sc >> 1);
                mem_w32(eng_va + 0x18AB0u, (uint32_t)sc);
                break;
            }
            case 4:
                mem_w32(eng_va + 0x18AACu, 0u);
                mem_w8(eng_va + 0x18AA4u, 0);
                break;
            default:
                break;
        }
    }

    /* Slot 1: NGAGE word banner (+0x18AC4) */
    if (mem_r8(eng_va + 0x18AC4u) != 0) {
        uint32_t tick = mem_r32(eng_va + 0x18AD8u) + 1u;
        mem_w32(eng_va + 0x18AD8u, tick);
        uint32_t phase = mem_r32(eng_va + 0x18ADCu);
        switch (phase) {
            case 0:
                if (tick == 8u) {
                    mem_w32(eng_va + 0x18ADCu, phase + 1u);
                    mem_w32(eng_va + 0x18AD8u, 0u);
                }
                mem_w32(eng_va + 0x18AD0u, mem_r32(eng_va + 0x18AD0u) + 0x200u);
                break;
            case 1:
                if (tick == 1u && mem_r32(eng_va + 0x18AC8u) == 0x1Fu)
                    engine_trigger_hud_banner(cpu, eng_va, 0x1B000u, 0u);
                if (mem_r32(eng_va + 0x18AD8u) == 0x18u) {
                    mem_w32(eng_va + 0x18ADCu, mem_r32(eng_va + 0x18ADCu) + 1u);
                    mem_w32(eng_va + 0x18AD8u, 0u);
                }
                break;
            case 2:
            case 3:
                if (tick == 8u) {
                    mem_w32(eng_va + 0x18ADCu, phase + 1u);
                    mem_w32(eng_va + 0x18AD8u, 0u);
                }
                mem_w32(eng_va + 0x18AD4u, mem_r32(eng_va + 0x18AD4u) + 0x100u);
                break;
            case 4:
                mem_w32(eng_va + 0x18ACCu, 0u);
                if (mem_r32(eng_va + 0x18AC8u) == 0x1Fu) {
                    uint32_t s = eng_va + 0x18AC4u;
                    mem_w8(s + 0x00u, 0);
                    mem_w32(s + 0x0Cu, 0u);
                    mem_w32(s + 0x10u, 0u);
                    mem_w32(s + 0x14u, 0u);
                    mem_w32(s + 0x18u, 0u);
                    mem_w32(s + 0x04u, 0u);
                    mem_w32(s + 0x08u, 0u);
                    mem_w32(s + 0x1Cu, 0xFFFFu);
                }
                mem_w8(eng_va + 0x18AC4u, 0);
                break;
            default:
                break;
        }
    }

    /* Slot 2: 1UP extra life icon animation (+0x18AE4) */
    if (mem_r8(eng_va + 0x18AE4u) != 0) {
        uint32_t phase = mem_r32(eng_va + 0x18AFCu);
        uint32_t life_copy = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE_COPY);
        uint32_t life_src  = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE);
        uint32_t rend_va   = mem_r32(eng_va + ENG_OFF_RENDERER);

        switch (phase) {
            case 0:
                call_guest_fn(cpu, 0x1008CC80u, life_copy, 0u, 0, 0);
                call_guest_fn(cpu, 0x1008BBC0u, life_copy, life_src, 0, 0);
                mem_w8(life_copy + 0x2Eu, 0);
                mem_w8(life_copy + 0x2Du, 0);
                mem_w32(life_copy + 0x34u, 0u);
                mem_w32(life_copy + 0x30u, 0u);
                mem_w32(life_copy + 0x30u, 0x10u);
                mem_w32(life_copy + 0x34u, 1u);
                mem_w8(life_copy + 0x2Eu, 1);
                mem_w32(eng_va + 0x18AFCu, phase + 1u);
                break;
            case 1:
                call_guest_fn(cpu, 0x1008D280u, life_copy, 0, 0, 0);
                if (mem_r8(life_copy + 0x2Du) == 0) {
                    mem_w32(eng_va + 0x18AFCu, phase + 1u);
                    mem_w32(eng_va + 0x18AF8u, 0u);
                }
                break;
            case 2: {
                call_guest_fn(cpu, 0x1008CC80u, life_copy, 0u, 0, 0);
                call_guest_fn(cpu, 0x1008BBC0u, life_copy, life_src, 0, 0);
                mem_w8(life_copy + 0x2Eu, 0);
                mem_w8(life_copy + 0x2Du, 0);
                mem_w32(life_copy + 0x34u, 0u);
                mem_w32(life_copy + 0x30u, 0u);
                uint32_t tick = mem_r32(eng_va + 0x18AF8u);
                call_guest_fn(cpu, 0x1008D33Cu, life_copy, mem_r32(rend_va + 0x26Cu), 15u - (tick << 1), 0);
                tick++;
                mem_w32(eng_va + 0x18AF8u, tick);
                if (tick == 8u) {
                    mem_w32(eng_va + 0x18AFCu, phase + 1u);
                    mem_w32(eng_va + 0x18AF8u, 0u);
                }
                break;
            }
            case 3: {
                call_guest_fn(cpu, 0x1008CC80u, life_copy, 0u, 0, 0);
                call_guest_fn(cpu, 0x1008BBC0u, life_copy, life_src, 0, 0);
                mem_w8(life_copy + 0x2Eu, 0);
                mem_w8(life_copy + 0x2Du, 0);
                mem_w32(life_copy + 0x34u, 0u);
                mem_w32(life_copy + 0x30u, 0u);
                uint32_t tick = mem_r32(eng_va + 0x18AF8u);
                call_guest_fn(cpu, 0x1008D33Cu, life_copy, mem_r32(rend_va + 0x26Cu), tick << 1, 0);
                tick++;
                mem_w32(eng_va + 0x18AF8u, tick);
                if (tick == 8u) {
                    mem_w8(eng_va + 0x18AE4u, 0);
                    mem_w32(eng_va + 0x18AF8u, 0u);
                }
                break;
            }
            default:
                break;
        }
    }

    /* Slot 3: Death/alert banner (+0x18B04) */
    if (mem_r8(eng_va + 0x18B04u) != 0) {
        uint32_t phase = mem_r32(eng_va + 0x18B1Cu);
        if (phase == 0u || phase == 2u)
            mem_w32(eng_va + 0x18B10u, mem_r32(eng_va + 0x18B10u) + 0x200u);
        if (phase == 0u || phase == 1u || phase == 2u) {
            uint32_t tick = mem_r32(eng_va + 0x18B18u) + 1u;
            mem_w32(eng_va + 0x18B18u, tick);
            if (tick == 8u) {
                phase++;
                mem_w32(eng_va + 0x18B1Cu, phase);
                mem_w32(eng_va + 0x18B18u, 0u);
                mem_w32(eng_va + 0x18B10u, 0u);
            }
        }
        if (mem_r32(eng_va + 0x18B1Cu) == 3u)
            mem_w8(eng_va + 0x18B04u, 0);
    }
    return true;
}
