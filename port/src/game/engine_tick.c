/*
 * Clean-room C decompilation of CgameEngine Language Switch, Authority Check,
 * and Master State Machine Tick (0x1001C5EC, 0x1001C674, 0x1001C6F4).
 * Module 10C-4C: 3 functions, 3,376 ARM instructions.
 */
#include "engine.h"
#include "arena.h"
#include "camera3d.h"
#include "math3d.h"
#include "sprite_loc.h"
#include "../ui/menu_port_options.h"
#include "../runtime/mem.h"
#include "../runtime/hooks.h"
#include "../runtime/i18n.h"
#include "../platform/android_bridge.h"
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= ABI Helpers ================= */

static inline uint32_t call_guest_fn(Cpu *cpu, uint32_t addr,
                                     uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    cpu->r[0] = a0; cpu->r[1] = a1; cpu->r[2] = a2; cpu->r[3] = a3;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, addr);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, s, sizeof(s));
    return ret;
}

static inline void call_vtable(Cpu *cpu, uint32_t obj_va, uint32_t slot_off,
                               uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t fn = mem_r32(mem_r32(obj_va) + slot_off);
    call_guest_fn(cpu, fn, obj_va, a1, a2, a3);
}

static inline void rend_start_fade(uint32_t rend_va, uint32_t mode) {
    mem_w32(rend_va + 0x29Cu, mode);
    mem_w32(rend_va + 0x2A0u, 0u);
}

static inline void rend_set_clear_mode(uint32_t rend_va, uint32_t mode) {
    mem_w32(rend_va + 0x2A4u, mode);
    mem_w32(rend_va + 0x2A8u, 0u);
    mem_w8(rend_va + 0x2ACu, 1);
}

static inline void clear_hud_banner_slot(uint32_t slot_va) {
    mem_w8(slot_va, 0);
    mem_w32(slot_va + 0x0Cu, 0u);
    mem_w32(slot_va + 0x10u, 0u);
    mem_w32(slot_va + 0x14u, 0u);
    mem_w32(slot_va + 0x18u, 0u);
    mem_w32(slot_va + 0x04u, 0u);
    mem_w32(slot_va + 0x08u, 0u);
    mem_w32(slot_va + 0x1Cu, 0xFFFFu);
}

static inline void backup_hud_banner_slots(uint32_t eng_va) {
    memcpy(mem_ptr(eng_va + 0x18B24u), mem_ptr(eng_va + 0x18AA4u), 0x60u);
}

static inline void clear_all_hud_banners(uint32_t eng_va) {
    clear_hud_banner_slot(eng_va + 0x18AA4u);
    clear_hud_banner_slot(eng_va + 0x18AC4u);
    clear_hud_banner_slot(eng_va + 0x18AE4u);
    clear_hud_banner_slot(eng_va + 0x18B04u);
}

static inline void open_menu_by_id(Cpu *cpu, uint32_t ui_va, uint32_t menu_id, uint32_t flag) {
    uint32_t menu = call_guest_fn(cpu, 0x100501E8u, ui_va, menu_id, 0, 0);
    call_guest_fn(cpu, 0x100500B8u, ui_va, menu, flag, 0);
}

static inline void reset_vec4_zero_one(uint32_t va) {
    mem_w32(va + 0x00u, 0u);
    mem_w32(va + 0x04u, 0u);
    mem_w32(va + 0x08u, 0u);
    mem_w32(va + 0x0Cu, FX_ONE);
}

/* ================= 0x1001C5EC: CgameEngine::SetLanguage ================= */

bool decomp_engine_set_language(Cpu *cpu) {
    static const uint32_t LANG_MAP[I18N_LANG_COUNT + 1] = {
        1, 1, 2, 3, 4, 5, I18N_SYMBIAN_RUSSIAN
    };
    uint32_t eng_va = cpu->r[0];
    uint32_t lang = cpu->r[1];
    if (lang < 1u || lang > (uint32_t)I18N_LANG_COUNT) lang = 1u;

    mem_w32(eng_va + ENG_OFF_LANG_ID, lang);
    i18n_set_lang((int)lang);
    uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);
    call_guest_fn(cpu, 0x100503D0u, ui_va, 1u, 0, 0);
    uint32_t menu_obj = call_guest_fn(cpu, 0x100664B8u, ui_va, 0, 0, 0);
    uint32_t loc_obj  = call_guest_fn(cpu, 0x1008D4C8u, menu_obj, 0, 0, 0);
    call_guest_fn(cpu, 0x1008DD44u, loc_obj, LANG_MAP[lang], 0, 0);
    call_guest_fn(cpu, 0x10053460u, ui_va, 0, 0, 0);
    call_guest_fn(cpu, 0x10010C3Cu, eng_va, mem_r32(eng_va + ENG_OFF_LANG_ID), 0, 0);
    return true;
}

/* ================= 0x1001C674: CgameEngine::IsLocalAuthority ================= */

bool decomp_engine_is_local_authority(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    if (mem_r8(eng_va + 0x338u) != 0) {
        cpu->r[0] = 1u;
        return true;
    }
    uint32_t st = mem_r32(eng_va + ENG_OFF_STATE);
    if (st == 19u || st == 13u || st == 5u) {
        cpu->r[0] = 1u;
        return true;
    }
    uint8_t gm = mem_r8(eng_va + ENG_OFF_GAME_MODE);
    cpu->r[0] = (gm == 0u || gm == 1u) ? 1u : 0u;
    return true;
}

/* ================= Per-State Tick Helpers for 0x1001C6F4 ================= */

/* State 22: BT disconnect / reset to lobby */
static void tick_state_bt_reset(Cpu *cpu, uint32_t eng_va) {
    uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);
    uint32_t sub = mem_r32(eng_va + 0x18E8u);
    if (sub == 0u) {
        if ((call_guest_fn(cpu, 0x100507CCu, ui_va, 0, 0, 0) & 0xFFu) == 0) {
            mem_w32(eng_va + 0x18E4u, 0u);
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
        }
    } else if (sub == 1u) {
        call_guest_fn(cpu, 0x1008F37Cu, mem_r32(eng_va + ENG_OFF_MIXER), 0, 0, 0);
        call_guest_fn(cpu, 0x1000BFF4u, eng_va, 0, 0, 0);
        mem_w32(eng_va + ENG_OFF_STATE, 22u);
        mem_w32(eng_va + 0x18E4u, 0u);
        mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
    } else if (sub == 2u) {
        call_guest_fn(cpu, 0x1008F40Cu, mem_r32(eng_va + ENG_OFF_MIXER), 0, 0, 0);
        open_menu_by_id(cpu, ui_va, 0x3E8u, 0u);
        open_menu_by_id(cpu, ui_va, 0x3EAu, 0u);
        open_menu_by_id(cpu, ui_va, 0x3EBu, 0u);
        uint32_t m = call_guest_fn(cpu, 0x100501E8u, ui_va, 0x442u, 0, 0);
        call_guest_fn(cpu, 0x100500B8u, ui_va, m, 0u, 0);
        call_vtable(cpu, m, 0x54u, 0, 0, 0);
        call_guest_fn(cpu, 0x1005021Cu, ui_va, 0u, 0, 0);
        call_guest_fn(cpu, 0x1002198Cu, eng_va, 0u, 0, 0);
    }
}

/* State 21: Language switch splash transition */
static void tick_state_lang_switch(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);

    if (mem_r32(eng_va + 0x18E4u) == 0u) {
        switch (mem_r32(eng_va + 0x18E8u)) {
        case 0: {
            uint32_t canvas = mem_r32(eng_va + 0x834Cu);
            call_guest_fn(cpu, 0x1008CC80u, canvas, 0xF000u, 0, 0);
            uint32_t logo = mem_r32(eng_va + 0x8354u);
            if (logo != 0) {
                int32_t y = 0x67 - ((int32_t)mem_r32(logo + 0x20u) >> 3);
                call_guest_fn(cpu, 0x1008BBCCu, canvas, 0x58u, (uint32_t)y, logo);
            }
            rend_start_fade(rend_va, 2u);
            break;
        }
        case 2:
            call_guest_fn(cpu, 0x10050734u, ui_va, 0u, 0, 0);
            call_guest_fn(cpu, 0x1001C5ECu, eng_va, mem_r32(eng_va + 0x19A4u), 0, 0);
            mem_w32(eng_va + ENG_OFF_STATE, 21u);
            break;
        case 4:
            rend_start_fade(rend_va, 1u);
            break;
        case 6: {
            open_menu_by_id(cpu, ui_va, 0x3E8u, 0u);
            open_menu_by_id(cpu, ui_va, 0x3EAu, 0u);
            open_menu_by_id(cpu, ui_va, 0x3EBu, 0u);
            uint32_t m = call_guest_fn(cpu, 0x100501E8u, ui_va, 0x3EFu, 0, 0);
            call_guest_fn(cpu, 0x100500B8u, ui_va, m, 0u, 0);
            call_vtable(cpu, m, 0x54u, 0, 0, 0);
            call_guest_fn(cpu, 0x1005021Cu, ui_va, 0u, 0, 0);
            call_guest_fn(cpu, 0x1002198Cu, eng_va, 1u, 0, 0);
            rend_start_fade(rend_va, 2u);
            break;
        }
        default:
            break;
        }
    }

    int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 2;
    mem_w32(eng_va + 0x18E4u, (uint32_t)t);
    if (t > 15) {
        mem_w32(eng_va + 0x18E4u, 0u);
        mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
    }
}

/* State 0: Boot Splash & Staged Asset Loading ("whizzosplasho") */
static void tick_state_boot_splash(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    if (g_cfg.skip_intro) {
        /* Run all required staged loaders in original order, skipping splash logo delays */
        uint32_t step = mem_r32(eng_va + 0x18E8u);
        if (step <= 1u) {
            call_guest_fn(cpu, 0x10010C8Cu, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10010D6Cu, eng_va, 0, 0, 0);
        }
        if (step <= 7u) {
            call_guest_fn(cpu, 0x10012AACu, eng_va, eng_va + ENG_OFF_RFS, 0, 0);
        }
        if (step <= 13u) {
            call_guest_fn(cpu, 0x10012968u, eng_va, 0, 0, 0);
        }
        if (step <= 19u) {
            call_guest_fn(cpu, 0x100112A0u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x100120E8u, eng_va, 0, 0, 0);
        }
        if (step <= 25u) {
            call_guest_fn(cpu, 0x1000AAACu, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x1000B408u, eng_va, 0, 0, 0);
        }
        if (step <= 30u) {
            call_guest_fn(cpu, 0x1002198Cu, eng_va, 0u, 0, 0);
            uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);
            uint32_t menu_id = (mem_r32(eng_va + 0x1998u) != 0) ? 0x461u : 0x3E8u;
            open_menu_by_id(cpu, ui_va, menu_id, 1u);
            rend_start_fade(rend_va, 2u);
        }
        mem_w32(eng_va + 0x18E8u, 31u);
        mem_w32(eng_va + 0x18E4u, 0u);
        return;
    }

    if (mem_r32(eng_va + 0x18E4u) == 0u) {
        uint32_t step = mem_r32(eng_va + 0x18E8u);
        mem_w32(eng_va + 0x18E8u, step + 1u);
        uint32_t canvas = mem_r32(eng_va + 0x834Cu);

        switch (step) {
        case 0: {
            uint32_t ng_logo = mem_r32(eng_va + 0x8364u);
            if (ng_logo == 0) {
                call_guest_fn(cpu, 0x10010C8Cu, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x10010D6Cu, eng_va, 0, 0, 0);
                mem_w32(eng_va + 0x18E8u, 6u);
                mem_w32(eng_va + 0x18E4u, 0u);
                return;
            }
            call_guest_fn(cpu, 0x1008CC80u, canvas, 0xF000u, 0, 0);
            call_guest_fn(cpu, 0x1008BBCCu, canvas, 0x57u, 0x40u, ng_logo);
            uint32_t sub_spr = mem_r32(eng_va + 0x8374u);
            if (sub_spr != 0) {
                int32_t y = 0xCE - ((int32_t)mem_r32(sub_spr + 0x20u) >> 1);
                call_guest_fn(cpu, 0x1008BBCCu, canvas, 0x58u, (uint32_t)y, sub_spr);
            }
            rend_start_fade(rend_va, 4u);
            break;
        }
        case 1:
            call_guest_fn(cpu, 0x10010C8Cu, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10010D6Cu, eng_va, 0, 0, 0);
            break;
        case 6: {
            uint32_t nokia_logo = mem_r32(eng_va + 0x836Cu);
            if (nokia_logo == 0) {
                call_guest_fn(cpu, 0x10012AACu, eng_va, eng_va + ENG_OFF_RFS, 0, 0);
                mem_w32(eng_va + 0x18E8u, 12u);
                mem_w32(eng_va + 0x18E4u, 0u);
                return;
            }
            call_guest_fn(cpu, 0x1008CC80u, canvas, 0xF000u, 0, 0);
            call_guest_fn(cpu, 0x1008BBCCu, canvas, 0x58u, 0x67u, nokia_logo);
            rend_start_fade(rend_va, 2u);
            break;
        }
        case 7:
            call_guest_fn(cpu, 0x10012AACu, eng_va, eng_va + ENG_OFF_RFS, 0, 0);
            break;
        case 12: {
            uint32_t iomo_logo = mem_r32(eng_va + 0x8368u);
            if (iomo_logo == 0) {
                call_guest_fn(cpu, 0x10012968u, eng_va, 0, 0, 0);
                mem_w32(eng_va + 0x18E8u, 18u);
                mem_w32(eng_va + 0x18E4u, 0u);
                return;
            }
            call_guest_fn(cpu, 0x1008CC80u, canvas, 0xF05Cu, 0, 0);
            call_guest_fn(cpu, 0x1008BBCCu, canvas, 0x58u, 0x67u, iomo_logo);
            rend_start_fade(rend_va, 2u);
            break;
        }
        case 13:
            call_guest_fn(cpu, 0x10012968u, eng_va, 0, 0, 0);
            break;
        case 18: {
            uint32_t arena_logo = mem_r32(eng_va + 0x8360u);
            if (arena_logo == 0) {
                call_guest_fn(cpu, 0x100112A0u, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x100120E8u, eng_va, 0, 0, 0);
                mem_w32(eng_va + 0x18E8u, 24u);
                mem_w32(eng_va + 0x18E4u, 0u);
                return;
            }
            call_guest_fn(cpu, 0x1008CC80u, canvas, 0xF000u, 0, 0);
            call_guest_fn(cpu, 0x1008BBCCu, canvas, 0x58u, 0x67u, arena_logo);
            rend_start_fade(rend_va, 2u);
            break;
        }
        case 19:
            call_guest_fn(cpu, 0x100112A0u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x100120E8u, eng_va, 0, 0, 0);
            break;
        case 24: {
            uint32_t main_logo = mem_r32(eng_va + 0x8354u);
            if (main_logo == 0) {
                call_guest_fn(cpu, 0x1000AAACu, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x1000B408u, eng_va, 0, 0, 0);
                mem_w32(eng_va + 0x18E8u, 30u);
                mem_w32(eng_va + 0x18E4u, 0u);
                return;
            }
            call_guest_fn(cpu, 0x1008CC80u, canvas, 0xF000u, 0, 0);
            call_guest_fn(cpu, 0x1008BBCCu, canvas, 0x58u, 0x67u, main_logo);
            uint32_t corner = mem_r32(eng_va + 0x8370u);
            if (corner != 0) {
                int32_t x = 0xB0 - ((int32_t)mem_r32(corner + 0x1Cu) >> 1);
                int32_t y = (int32_t)mem_r32(corner + 0x20u) >> 1;
                call_guest_fn(cpu, 0x1008BBCCu, canvas, (uint32_t)x, (uint32_t)y, corner);
            }
            rend_start_fade(rend_va, 2u);
            break;
        }
        case 25:
            call_guest_fn(cpu, 0x1000AAACu, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x1000B408u, eng_va, 0, 0, 0);
            break;
        case 5: case 11: case 17: case 23: case 29:
            rend_start_fade(rend_va, 1u);
            break;
        case 30: {
            call_guest_fn(cpu, 0x1002198Cu, eng_va, 0u, 0, 0);
            uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);
            uint32_t menu_id = (mem_r32(eng_va + 0x1998u) != 0) ? 0x461u : 0x3E8u;
            open_menu_by_id(cpu, ui_va, menu_id, 1u);
            rend_start_fade(rend_va, 2u);
            break;
        }
        default:
            break;
        }
    }

    int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
    if (t > 15) t = 0;
    mem_w32(eng_va + 0x18E4u, (uint32_t)t);
}

/* State 13: Arena Intermission / Preview Showcase */
static void tick_state_arena_preview(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);

    if (mem_r32(eng_va + 0x18E8u) == 0u) {
        reset_vec4_zero_one(rend_va + 0x164u);
        reset_vec4_zero_one(rend_va + 0x178u);
        reset_vec4_zero_one(rend_va + 0x18Cu);
        reset_vec4_zero_one(rend_va + 0x19Cu);
        reset_vec4_zero_one(rend_va + 0x1ACu);
        reset_vec4_zero_one(rend_va + 0x1BCu);
        call_guest_fn(cpu, 0x1002198Cu, eng_va, 0u, 0, 0);
        rend_start_fade(rend_va, 4u);
        mem_w32(eng_va + 0x18E8u, 1u);
    }
    if (mem_r32(eng_va + 0x18E8u) == 2u) {
        rend_start_fade(rend_va, 3u);
        mem_w32(eng_va + 0x18E8u, 3u);
        mem_w32(eng_va + 0x18E4u, 0u);
    }
    if (mem_r32(eng_va + 0x18E8u) == 3u) {
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
        mem_w32(eng_va + 0x18E4u, (uint32_t)t);
        if (t > 15) {
            mem_w32(eng_va + 0x1D94u, mem_r32(eng_va + 0x1D94u) + 1u);
            call_guest_fn(cpu, 0x10014114u, eng_va, 12u, 0, 0);
        }
    }

    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    r->iCamFollowDistZ = 0x2F00;
    r->iCamShakeRotX = -392;
    r->iCamShakeRotY = (r->iCamShakeRotY + 0x20) & 0xFFF;
    mem_w32(eng_va + 0x1904u, 0x26D00u);
    r->iFocalDist = 0x26D00;
    r->iProjMatrix.m[3][2] = fx_div(FX_ONE, r->iFocalDist);
    r->iProjMatrix.m[2][2] = 0;
    r->iProjMatrix.m[1][1] = -FX_ONE;
    mem_w32(eng_va + 0x1908u, 35000u);
    mat4_set_scale(&r->iViewportMatrix, 35000);
    r->iViewportMatrix.m[0][3] = (r->iWidth >> 1) << 12;
    r->iViewportMatrix.m[1][3] = ((r->iHeight >> 3) + (r->iHeight >> 1)) << 12;

    r->iCamPosX = FX_ONE;
    r->iCamPosZ = (mem_r32(arena_va + 0xF310u) == 3u) ? 0x34F3 : FX_ONE;
    call_guest_fn(cpu, 0x10037F6Cu, rend_va, 0, 0, 0);

    uint32_t tick = mem_r32(eng_va + 0x18B90u);
    call_guest_fn(cpu, 0x10041524u, arena_va, tick, 0, 0);
    for (int i = 0; i <= 3; i++)
        call_guest_fn(cpu, 0x10041DE8u, arena_va, 0, 0, 0);
    call_guest_fn(cpu, 0x10041EA8u, arena_va, tick, 0, 0);
}

/* States 5, 8, 14: Level Intro Sequence (with skip-fast-forward loop) */
static void tick_state_level_intro(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);

    do {
        uint32_t sub = mem_r32(eng_va + 0x18E8u);
        if (sub == 0u) {
            call_guest_fn(cpu, 0x10039810u, mem_r32(eng_va + ENG_OFF_HEALTH_BAR), 0u, 0, 0);
            call_guest_fn(cpu, 0x10039810u, mem_r32(eng_va + ENG_OFF_BOOST_BAR), 0u, 0, 0);

            if (mem_r32(eng_va + ENG_OFF_STATE) == 14u) {
                clear_hud_banner_slot(eng_va + 0x18AA4u);
                mem_w8(eng_va + ENG_OFF_GAME_MODE, 1);
            } else {
                mem_w8(eng_va + ENG_OFF_GAME_MODE, 0);
            }

            mem_w8(mem_r32(eng_va + ENG_OFF_SNAKES) + 0xCFFu, 1);
            for (uint32_t i = 1; i <= 3; i++)
                mem_w8(mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u) + 0xCFFu, 0);

            uint32_t cur_lvl = mem_r32(eng_va + 0x1D94u);
            mem_w32(eng_va + 0x1D98u, cur_lvl);
            uint32_t flag = mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + cur_lvl * 4u);
            call_guest_fn(cpu, 0x1000B2C4u, eng_va, flag + 1u, 0, 0);

            rend_start_fade(rend_va, 4u);
            uint32_t local_p = mem_r8(eng_va + 0x17ADu);
            mem_w32(eng_va + 0x17A8u, local_p);
            mem_w32(eng_va + 0x17A4u, local_p);

            call_guest_fn(cpu, 0x10039A90u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER),
                          mem_r32(arena_va + 0x2DCu), 0, 0);

            uint32_t ls = mem_r32(eng_va + ENG_OFF_SNAKES + local_p * 4u);
            call_guest_fn(cpu, 0x10089C2Cu, ls + 0xB5Cu, 0, 0, 0);
            call_guest_fn(cpu, 0x10089C2Cu, ls + 0xA50u, 0, 0, 0);

            for (uint32_t i = 0; i <= 3; i++) {
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
                if (mem_r8(s_va + 0xCFFu) != 0) {
                    call_guest_fn(cpu, 0x10080FB4u, s_va, arena_va, 1u, 0);
                    mem_w8(s_va + 0xCD8u, 0);
                }
            }
            call_guest_fn(cpu, 0x10081A7Cu, mem_r32(eng_va + ENG_OFF_SNAKES + 4u), 1u, 0, 0);
            call_guest_fn(cpu, 0x10081A7Cu, mem_r32(eng_va + ENG_OFF_SNAKES + 8u), 1u, 0, 0);
            call_guest_fn(cpu, 0x10081A7Cu, mem_r32(eng_va + ENG_OFF_SNAKES + 12u), 1u, 0, 0);

            call_guest_fn(cpu, 0x100157B4u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10037F6Cu, rend_va, 0, 0, 0);

            mem_w8(arena_va + 0x12FF8u, 1);
            uint32_t s0 = mem_r32(eng_va + ENG_OFF_SNAKES);
            mem_w8(s0 + 0x1508u, 1);
            mem_w8(s0 + 0x1509u, 1);
            mem_w32(s0 + 0x1504u, 0u);
            mem_w32(rend_va + 0x1B0u, 0x600u);
            mem_w8(eng_va + 0x54u, 0);

            if ((int32_t)mem_r32(eng_va + 0x1D94u) >= (int32_t)mem_r32(eng_va + 0x1D9Cu)) {
                mem_w8(eng_va + 0x18B84u, 0);
                call_guest_fn(cpu, 0x10014114u, eng_va, 8u, 0, 0);
            }
            mem_w32(eng_va + 0x18E8u, 1u);
        } else if (sub == 1u) {
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x14u) & 0xFFFu);
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            if ((int32_t)mem_r32(eng_va + 0x18E4u) == 0x50)
                mem_w8(eng_va + 0x18B84u, 0);
            if ((int32_t)mem_r32(eng_va + 0x18E4u) > 0x63) {
                rend_set_clear_mode(rend_va, 2u);
                mem_w32(eng_va + 0x18E8u, 2u);
                mem_w32(eng_va + 0x18E4u, 0u);
            }
        } else if (sub == 2u) {
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x11u) & 0xFFFu);
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            uint32_t old_t = mem_r32(eng_va + 0x18E4u);
            mem_w32(eng_va + 0x18E4u, old_t + 1u);
            if (old_t == 0x20u) {
                rend_set_clear_mode(rend_va, 1u);
                mem_w8(arena_va + 0x12FF8u, 0);
                uint32_t s0 = mem_r32(eng_va + ENG_OFF_SNAKES);
                mem_w8(s0 + 0x1508u, 0);
                mem_w8(s0 + 0x1509u, 0);
                mem_w32(s0 + 0x1504u, 0u);
                mem_w32(s0 + 0x1500u, 0u);
                uint32_t tick = mem_r32(eng_va + 0x18B90u);
                call_guest_fn(cpu, 0x100828B0u, s0, tick, 0, 0);
                mem_w8(eng_va + 0x18B84u, 0);
                mem_w32(rend_va + 0x1B0u, 0u);
                call_guest_fn(cpu, 0x10039AB0u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), tick, 0, 0);
                call_guest_fn(cpu, 0x10014114u, eng_va, 2u, 0, 0);
            }
        }
    } while (mem_r8(eng_va + 0x18B84u) != 0);
}

/* States 6 & 15: Level Complete & Score Rollup */
static void tick_state_level_complete(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);

    do {
        uint32_t sub = mem_r32(eng_va + 0x18E8u);
        switch (sub) {
        case 0: {
            mem_w8(eng_va + 0x18B84u, 0);
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 8u) & 0xFFFu);
            uint32_t t = mem_r32(eng_va + 0x18E4u);
            if (t == 0u) {
                mem_w8(rend_va + 0x299u, 0);
                uint32_t li = mem_r32(eng_va + 0x17A4u);
                uint32_t ls = mem_r32(eng_va + ENG_OFF_SNAKES + li * 4u);
                mem_w32(eng_va + 0x8378u, mem_r32(ls + 0xC3Cu));

                uint32_t timer_va = mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER);
                int32_t elapsed = (int32_t)call_guest_fn(cpu, 0x10039C8Cu, timer_va, 0, 0, 0);
                int32_t rem = (int32_t)mem_r32(arena_va + 0x2DCu) - elapsed;
                if (rem < 0) rem = 0;
                int32_t bonus = rem * 10;
                mem_w32(eng_va + 0x837Cu, (uint32_t)bonus);
                mem_w32(eng_va + 0x8388u, mem_r32(eng_va + 0x8388u) + (uint32_t)bonus);

                int32_t el2 = (int32_t)call_guest_fn(cpu, 0x10039C8Cu, timer_va, 0, 0, 0);
                mem_w32(eng_va + 0x8384u, mem_r32(eng_va + 0x8384u) + (uint32_t)el2);

                if (mem_r32(eng_va + ENG_OFF_STATE) == 6u) {
                    uint32_t sp = mem_r32(mem_r32(eng_va + ENG_OFF_CUR_TUT_SPRITES) + 0x28u);
                    mem_w8(sp + 0x2Cu, 1);
                    mem_w32(sp + 0x30u, 0u);
                    mem_w32(sp + 0x34u, 0x1Eu);
                    mem_w8(sp + 0x2Eu, 0);
                }
                mem_w32(eng_va + 0x18E4u, 1u);
            } else {
                uint32_t tut_arr = mem_r32(eng_va + ENG_OFF_CUR_TUT_SPRITES);
                uint32_t sp = mem_r32(tut_arr + ((mem_r32(eng_va + ENG_OFF_STATE) == 6u) ? 0x28u : 0x24u));
                if (mem_r8(sp + 0x2Cu) == 0) {
                    mem_w32(eng_va + 0x18E4u, 0u);
                    mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
                }
            }
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10016508u, eng_va, 0, 0, 0);
            break;
        }
        case 1: {
            mem_w8(eng_va + 0x18B84u, 0);
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x10u) & 0xFFFu);
            if (mem_r32(eng_va + 0x18E4u) == 0u) {
                call_guest_fn(cpu, 0x1000B764u, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);
                rend_start_fade(rend_va, 1u);
            }
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 15) {
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
                mem_w32(eng_va + 0x18E4u, 0u);
            }
            break;
        }
        case 2: {
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x10u) & 0xFFFu);
            if (mem_r32(eng_va + 0x18E4u) == 0u) {
                uint32_t li = mem_r32(eng_va + 0x17A4u);
                uint32_t ls = mem_r32(eng_va + ENG_OFF_SNAKES + li * 4u);
                mem_w32(eng_va + 0x8378u, mem_r32(ls + 0xC3Cu));
                rend_set_clear_mode(rend_va, 1u);
                rend_start_fade(rend_va, 2u);
            }
            mem_w8(arena_va + 0x12FF8u, 1);
            uint32_t s0 = mem_r32(eng_va + ENG_OFF_SNAKES);
            mem_w8(s0 + 0x1508u, 1);
            mem_w8(s0 + 0x1509u, 1);
            mem_w32(s0 + 0x1504u, 0u);
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 15) {
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
                mem_w32(eng_va + 0x18E4u, 0u);
            }
            break;
        }
        case 3: {
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x18u) & 0xFFFu);
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
            if (t <= 15) {
                t++;
                mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            }
            if ((int32_t)mem_r32(eng_va + 0x18E4u) == 16)
                mem_w8(eng_va + 0x18B84u, 0);
            t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 0x2F) {
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
                mem_w32(eng_va + 0x18E4u, 0u);
                if (call_guest_fn(cpu, 0x10039CB0u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), 0, 0, 0) == 0u)
                    mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            }
            break;
        }
        case 4: {
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x18u) & 0xFFFu);
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
            if (t <= 15) {
                t++;
                mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            }
            t = (int32_t)mem_r32(eng_va + 0x18E4u);
            if (t == 16)
                call_vtable(cpu, eng_va + 4u, 0x20u, 15u, 0xFFu, 0);
            else if (t > 0x2F)
                call_guest_fn(cpu, 0x1000B718u, eng_va, 15u, 0, 0);
            int32_t old_t = (int32_t)mem_r32(eng_va + 0x18E4u);
            mem_w32(eng_va + 0x18E4u, (uint32_t)(old_t + 1));
            if (old_t > 0x2F) {
                mem_w8(eng_va + 0x18B84u, 0);
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
                mem_w32(eng_va + 0x18E4u, 0u);
            }
            break;
        }
        case 5: {
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x10u) & 0xFFFu);
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
            if (t == 16)
                call_vtable(cpu, eng_va + 4u, 0x20u, 15u, 0xFFu, 0);
            else if (t > 0x1F)
                call_guest_fn(cpu, 0x1000B718u, eng_va, 15u, 0, 0);
            if ((int32_t)mem_r32(eng_va + 0x18E4u) == 0x30)
                mem_w8(eng_va + 0x18B84u, 0);
            if ((int32_t)mem_r32(eng_va + 0x18E4u) == 0x50)
                rend_start_fade(rend_va, 3u);
            t = (int32_t)mem_r32(eng_va + 0x18E4u);
            if (t <= 15) {
                t++;
                mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            }
            t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 0x5F) {
                mem_w8(eng_va + 0x18B84u, 0);
                uint32_t s = mem_r32(eng_va + 0x8378u) + mem_r32(eng_va + 0x837Cu);
                mem_w32(eng_va + 0x8378u, s);
                mem_w32(eng_va + 0x8380u, mem_r32(eng_va + 0x8380u) + s);
                backup_hud_banner_slots(eng_va);
                mem_w32(eng_va + 0x1D94u, mem_r32(eng_va + 0x1D94u) + 1u);
                call_guest_fn(cpu, 0x10014114u, eng_va, 12u, 0, 0);
            }
            break;
        }
        default:
            break;
        }
    } while (mem_r8(eng_va + 0x18B84u) != 0);
}

/* State 9: Story Outro / Victory Cutscene */
static void tick_state_story_outro(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t sub = mem_r32(eng_va + 0x18E8u);

    switch (sub) {
    case 0: {
        mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 8u) & 0xFFFu);
        if (mem_r32(eng_va + 0x18E4u) == 0u)
            mem_w8(rend_va + 0x299u, 0);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10016508u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
        mem_w32(eng_va + 0x18E4u, (uint32_t)t);
        if (t > 15) {
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            mem_w32(eng_va + 0x18E4u, 0u);
        }
        break;
    }
    case 1: {
        mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x10u) & 0xFFFu);
        if (mem_r32(eng_va + 0x18E4u) == 0u) {
            call_guest_fn(cpu, 0x1000B764u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);
            rend_start_fade(rend_va, 1u);
        }
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
        mem_w32(eng_va + 0x18E4u, (uint32_t)t);
        if (t > 15) {
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            mem_w32(eng_va + 0x18E4u, 0u);
        }
        break;
    }
    case 2: {
        mem_w8(mem_r32(eng_va + ENG_OFF_ARENA) + 0x12FF8u, 1);
        uint32_t s0 = mem_r32(eng_va + ENG_OFF_SNAKES);
        mem_w8(s0 + 0x1508u, 1);
        mem_w8(s0 + 0x1509u, 1);
        mem_w32(s0 + 0x1504u, 0u);
        if (mem_r32(eng_va + 0x18E4u) == 0u) {
            rend_set_clear_mode(rend_va, 1u);
            rend_start_fade(rend_va, 2u);
        }
        /* fallthrough */
    }
    default: {
        if (sub == 20u) {
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x10u) & 0xFFFu);
            call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            if (mem_r32(eng_va + 0x18E4u) == 0x50u)
                rend_start_fade(rend_va, 3u);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 0x5F) {
                mem_w8(eng_va + 0x294u, 1);
                call_guest_fn(cpu, 0x10020948u, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x10020B80u, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x10013298u, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x10014114u, eng_va, 7u, 0, 0);
                mem_w32(eng_va + 0x18E8u, 3u);
                rend_start_fade(rend_va, 4u);
            }
            break;
        }
        mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x10u) & 0xFFFu);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
        mem_w32(eng_va + 0x18E4u, (uint32_t)t);
        if (t > 15) {
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            mem_w32(eng_va + 0x18E4u, 0u);
        }
        break;
    }
    }
}

/* State 10: Life Lost Animation */
static void tick_state_life_lost(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);

    do {
        mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x11u) & 0xFFFu);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);

        uint32_t sub = mem_r32(eng_va + 0x18E8u);
        switch (sub) {
        case 0:
            if (mem_r32(eng_va + 0x18E4u) == 0u)
                rend_start_fade(rend_va, 1u);
            break;
        case 1:
            if (mem_r32(eng_va + 0x18E4u) == 0u) {
                rend_start_fade(rend_va, 2u);
                rend_set_clear_mode(rend_va, 1u);
            }
            break;
        case 2:
            if (mem_r32(eng_va + 0x18E4u) == 0u) {
                uint32_t copy_spr = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE_COPY);
                call_guest_fn(cpu, 0x1008CC80u, copy_spr, 0u, 0, 0);
                call_guest_fn(cpu, 0x1008BBC0u, copy_spr, mem_r32(eng_va + ENG_OFF_LIFE_SPRITE), 0, 0);
                mem_w8(copy_spr + 0x2Eu, 0);
                mem_w8(copy_spr + 0x2Du, 0);
                mem_w32(copy_spr + 0x34u, 0u);
                mem_w32(copy_spr + 0x30u, 0u);
            }
            break;
        case 4: {
            uint32_t copy_spr = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE_COPY);
            if (mem_r32(eng_va + 0x18E4u) == 0u) {
                call_guest_fn(cpu, 0x1008CC80u, copy_spr, 0u, 0, 0);
                call_guest_fn(cpu, 0x1008BBC0u, copy_spr, mem_r32(eng_va + ENG_OFF_LIFE_SPRITE), 0, 0);
                mem_w8(copy_spr + 0x2Eu, 0);
                mem_w8(copy_spr + 0x2Du, 0);
                mem_w32(copy_spr + 0x30u, 0u);
                mem_w32(copy_spr + 0x34u, 1u);
            }
            call_guest_fn(cpu, 0x1008D280u, copy_spr, 0, 0, 0);
            break;
        }
        case 5: {
            mem_w8(eng_va + 0x18B84u, 0);
            if (mem_r32(eng_va + 0x18E4u) == 0u)
                rend_start_fade(rend_va, 3u);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 15) {
                if (mem_r32(eng_va + 0x838Cu) != 0u) {
                    rend_start_fade(rend_va, 4u);
                    call_guest_fn(cpu, 0x10014114u, eng_va, 3u, 0, 0);
                } else {
                    call_guest_fn(cpu, 0x10014114u, eng_va, 7u, 0, 0);
                }
            }
            break;
        }
        default:
            break;
        }

        if (mem_r32(eng_va + ENG_OFF_STATE) == 10u && (int32_t)mem_r32(eng_va + 0x18E8u) <= 4) {
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 15) {
                mem_w8(eng_va + 0x18B84u, 0);
                mem_w32(eng_va + 0x18E4u, 0u);
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            }
        }
    } while (mem_r8(eng_va + 0x18B84u) != 0);
}

/* State 7: Game Over & Campaign Results Tick */
static void tick_state_game_over(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);

    do {
        uint32_t mixer = mem_r32(eng_va + ENG_OFF_MIXER);
        if (mixer != 0 && mem_r8(eng_va + ENG_OFF_MUSIC_ON) != 0)
            call_guest_fn(cpu, 0x1008F4B0u, mixer, mem_r32(eng_va + ENG_OFF_GAME_END_GROOVE), 0, 0);

        uint32_t sub = mem_r32(eng_va + 0x18E8u);
        switch (sub) {
        case 0:
            mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 8u) & 0xFFFu);
            if (mem_r32(eng_va + 0x18E4u) == 0u) {
                uint32_t li = mem_r32(eng_va + 0x17A4u);
                uint32_t ls = mem_r32(eng_va + ENG_OFF_SNAKES + li * 4u);
                uint32_t sc = mem_r32(ls + 0xC3Cu);
                mem_w32(eng_va + 0x8378u, sc);
                mem_w32(eng_va + 0x837Cu, 0u);
                mem_w32(eng_va + 0x8380u, mem_r32(eng_va + 0x8380u) + sc);
                uint32_t el = call_guest_fn(cpu, 0x10039C8Cu, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), 0, 0, 0);
                mem_w32(eng_va + 0x8384u, mem_r32(eng_va + 0x8384u) + el);
                backup_hud_banner_slots(eng_va);
                rend_set_clear_mode(rend_va, 2u);
                call_guest_fn(cpu, 0x1000B764u, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x10020B80u, eng_va, 0, 0, 0);
            }
            /* fallthrough */
        case 1:
        case 2:
        case 4:
        case 5: {
            uint32_t t = mem_r32(eng_va + 0x18E4u) + 1u;
            mem_w32(eng_va + 0x18E4u, t);
            if (t == 16u) {
                mem_w8(eng_va + 0x18B84u, 0);
                mem_w32(eng_va + 0x18E4u, 0u);
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            }
            break;
        }
        case 3: {
            uint32_t t = mem_r32(eng_va + 0x18E4u) + 1u;
            mem_w32(eng_va + 0x18E4u, t);
            if (t == 16u) {
                rend_set_clear_mode(rend_va, 1u);
                mem_w32(eng_va + 0x18E4u, 0u);
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            }
            break;
        }
        case 6: {
            mem_w8(eng_va + 0x18B84u, 0);
            uint32_t t = mem_r32(eng_va + 0x18E4u) + 1u;
            mem_w32(eng_va + 0x18E4u, t);
            if (t == 0x30u)
                rend_start_fade(rend_va, 3u);
            if (mem_r32(eng_va + 0x18E4u) == 0x3Fu) {
                call_guest_fn(cpu, 0x1001FC18u, eng_va, 0, 0, 0);
                call_guest_fn(cpu, 0x100503D0u, ui_va, 0u, 0, 0);
                if ((int32_t)mem_r32(eng_va + 0x1D94u) >= (int32_t)mem_r32(eng_va + 0x1D9Cu)) {
                    rend_start_fade(rend_va, 4u);
                    call_guest_fn(cpu, 0x10014114u, eng_va, 18u, 0, 0);
                } else if (mem_r8(eng_va + 0x1994u) != 0) {
                    open_menu_by_id(cpu, ui_va, 0x3E8u, 0u);
                    open_menu_by_id(cpu, ui_va, 0x419u, 1u);
                } else {
                    open_menu_by_id(cpu, ui_va, 0x3E8u, 1u);
                }
            }
            break;
        }
        default:
            break;
        }
    } while (mem_r8(eng_va + 0x18B84u) != 0);
}

/* State 19: Attract / Demo Gameplay Mode */
static void tick_state_attract_demo(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
    uint32_t sub = mem_r32(eng_va + 0x18E8u);

    if (sub == 0u) {
        if (mem_r32(eng_va + 0x18E4u) == 0u)
            rend_start_fade(rend_va, 3u);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
        mem_w32(eng_va + 0x18E4u, (uint32_t)t);
        if (t > 15) {
            mem_w32(eng_va + 0x18E4u, 0u);
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
        }
    } else if (sub == 1u) {
        uint32_t s0 = mem_r32(eng_va + ENG_OFF_SNAKES);
        if (mem_r32(eng_va + 0x18E4u) == 0u) {
            mem_w8(eng_va + 0x338u, 1);
            mem_w8(eng_va + 0x183Cu, 1);
            mem_w8(eng_va + 0x17ADu, 0);
            mem_w8(eng_va + ENG_OFF_GAME_MODE, 0);
            call_guest_fn(cpu, 0x10045B70u, arena_va, 0x10097B04u, 1u, 0);
            rend_start_fade(rend_va, 4u);
            call_guest_fn(cpu, 0x10080FB4u, s0, arena_va, 0u, 0);
            uint32_t timer_va = mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER);
            call_guest_fn(cpu, 0x10039A90u, timer_va, 0x28u, 0, 0);
            call_guest_fn(cpu, 0x10039AB0u, timer_va, mem_r32(eng_va + 0x18B90u), 0, 0);
            mem_w8(s0 + 0xCFFu, 1);
            mem_w8(s0 + 0xCD6u, 0);
            for (uint32_t i = 1; i <= 3; i++)
                mem_w8(mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u) + 0xCFFu, 0);

            uint32_t saved_sp = cpu->r[13];
            uint32_t pos_va = saved_sp - 16u;
            cpu->r[13] = pos_va;
            reset_vec4_zero_one(pos_va);
            call_guest_fn(cpu, 0x10089240u, s0, pos_va, 0, 0);
            call_guest_fn(cpu, 0x10043804u, arena_va, pos_va, 0, 0);
            call_guest_fn(cpu, 0x10043BF8u, arena_va, 0, 0, 0);
            cpu->r[13] = saved_sp;

            mem_w8(arena_va + 0x12FF8u, 0);
            call_guest_fn(cpu, 0x100157B4u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10037F6Cu, rend_va, 0, 0, 0);
            mem_w32(eng_va + 0x17A4u, 0u);
            mem_w32(eng_va + 0x17A8u, 0u);
        }

        uint32_t cur_t = mem_r32(eng_va + 0x18E4u);
        if ((cur_t & 0x3Du) == 0u) {
            if ((cur_t & 2u) == 0u)
                call_guest_fn(cpu, 0x1008264Cu, s0, 0u, 1u, 0);
            else
                call_guest_fn(cpu, 0x1008264Cu, s0, 1u, 1u, 0);
        } else {
            call_guest_fn(cpu, 0x1008264Cu, s0, 0u, 0u, 0);
            call_guest_fn(cpu, 0x1008264Cu, s0, 1u, 0u, 0);
        }

        call_vtable(cpu, eng_va + 4u, 0x1Cu, 0, 0, 0);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10016508u, eng_va, 0, 0, 0);

        int32_t old_t = (int32_t)mem_r32(eng_va + 0x18E4u);
        mem_w32(eng_va + 0x18E4u, (uint32_t)(old_t + 1));
        if (old_t >= 0x258) {
            mem_w32(eng_va + 0x18E4u, 0u);
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
        }
    } else if (sub == 2u) {
        call_vtable(cpu, eng_va + 4u, 0x1Cu, 0, 0, 0);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10016508u, eng_va, 0, 0, 0);
        if (mem_r32(eng_va + 0x18E4u) == 0u)
            rend_start_fade(rend_va, 1u);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
        mem_w32(eng_va + 0x18E4u, (uint32_t)t);
        if (t > 15) {
            call_guest_fn(cpu, 0x1000B764u, eng_va, 0, 0, 0);
            rend_start_fade(rend_va, 2u);
            open_menu_by_id(cpu, mem_r32(eng_va + ENG_OFF_MENU_MGR), 0x3E8u, 1u);
        }
    }
}

/* State 16: Multiplayer Match Init & Countdown */
static void tick_state_mp_start(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
    uint32_t sub = mem_r32(eng_va + 0x18E8u);

    switch (sub) {
    case 0: {
        mem_w32(eng_va + 0x60u, 0xFFFFFFFFu);
        for (uint32_t i = 0; i <= 3; i++) {
            uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
            if (mem_r8(s_va + 0xCFFu) != 0)
                mem_w8(eng_va + 0x18F0u + i, 0);
        }
        mem_w32(eng_va + 0x8378u, 0u);
        mem_w32(eng_va + 0x837Cu, 0u);
        mem_w32(eng_va + 0x8380u, 0u);
        mem_w32(eng_va + 0x8384u, 0u);
        mem_w32(eng_va + 0x8388u, 0u);
        mem_w32(eng_va + 0x17F6Cu, 0u);
        clear_all_hud_banners(eng_va);
        call_guest_fn(cpu, 0x1001FFF8u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);

        uint32_t mp_dur = mem_r16(eng_va + 0x17B2u);
        call_guest_fn(cpu, 0x10039A90u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), mp_dur, 0, 0);
        mem_w8(eng_va + 0x54u, 0);
        call_guest_fn(cpu, 0x10045B70u, arena_va, eng_va + 0x17BCu, 1u, 0);

        for (uint32_t i = 0; i <= 3; i++) {
            uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
            mem_w8(s_va + 0xCFFu, 0);
            uint32_t ptype = mem_r32(eng_va + 0x1840u + i * 4u);
            if (ptype == 3u) {
                call_guest_fn(cpu, 0x10080FB4u, s_va, arena_va, 1u, 0);
                mem_w32(s_va + 0xC78u, 0u);
                call_guest_fn(cpu, 0x10081A7Cu, s_va, 1u, 0, 0);
                mem_w8(s_va + 0xCFFu, 1);
                mem_w8(s_va + 0xCD8u, 0);
            } else if (ptype == 2u) {
                call_guest_fn(cpu, 0x10080FB4u, s_va, arena_va, 1u, 0);
                mem_w32(s_va + 0xC78u, 0u);
                call_guest_fn(cpu, 0x10081A7Cu, s_va, 0u, 0, 0);
                mem_w8(s_va + 0xCFFu, 1);
                mem_w8(s_va + 0xCD8u, (mem_r32(eng_va + 0x17A4u) == i) ? 1 : 0);
            }
            mem_w8(s_va + 0xCD6u, 1);
        }

        uint32_t cur_lvl = mem_r32(eng_va + 0x1D94u);
        uint32_t flag = mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + cur_lvl * 4u);
        call_guest_fn(cpu, 0x1000B388u, eng_va, flag + 1u, 0, 0);

        uint32_t saved_sp = cpu->r[13];
        uint32_t pos_va = saved_sp - 16u;
        cpu->r[13] = pos_va;
        reset_vec4_zero_one(pos_va);
        uint32_t li = mem_r32(eng_va + 0x17A4u);
        call_guest_fn(cpu, 0x10089240u, mem_r32(eng_va + ENG_OFF_SNAKES + li * 4u), pos_va, 0, 0);
        call_guest_fn(cpu, 0x10043804u, arena_va, pos_va, 0, 0);
        call_guest_fn(cpu, 0x10043BF8u, arena_va, 0, 0, 0);
        cpu->r[13] = saved_sp;

        call_guest_fn(cpu, 0x100157B4u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10037F6Cu, rend_va, 0, 0, 0);
        mem_w32(eng_va + 0x17A8u, mem_r32(eng_va + 0x17A4u));
        mem_w32(eng_va + 0x18E8u, 1u);
        break;
    }
    case 1: {
        uint32_t old_t = mem_r32(eng_va + 0x18E4u);
        mem_w32(eng_va + 0x18E4u, old_t + 1u);
        if (old_t == 0u) {
            rend_start_fade(rend_va, 3u);
        } else if (old_t == 8u) {
            rend_start_fade(rend_va, 4u);
            mem_w32(rend_va + 0x1B0u, 0x600u);
            mem_w8(arena_va + 0x12FF8u, 1);
            mem_w32(eng_va + 0x18E4u, 0u);
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
        }
        break;
    }
    case 2: {
        mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x14u) & 0xFFFu);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        uint32_t old_t = mem_r32(eng_va + 0x18E4u);
        mem_w32(eng_va + 0x18E4u, old_t + 1u);
        if (old_t == 0x64u) {
            rend_set_clear_mode(rend_va, 2u);
            for (uint32_t i = 0; i <= 3; i++)
                mem_w8(mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u) + 0xCD6u, 0);
            mem_w32(eng_va + 0x18E4u, 0u);
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
        }
        break;
    }
    case 3: {
        mem_w32(rend_va + 0x1B0u, (mem_r32(rend_va + 0x1B0u) + 0x11u) & 0xFFFu);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
        mem_w32(eng_va + 0x18E4u, (uint32_t)t);
        if (t > 0x1F) {
            rend_set_clear_mode(rend_va, 1u);
            mem_w8(arena_va + 0x12FF8u, 0);
            mem_w32(rend_va + 0x1B0u, 0u);
            call_guest_fn(cpu, 0x10014114u, eng_va, 2u, 0, 0);
            uint32_t tick = mem_r32(eng_va + 0x18B90u);
            call_guest_fn(cpu, 0x10039AB0u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), tick, 0, 0);
            for (uint32_t i = 0; i <= 3; i++) {
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
                if (s_va != 0 && mem_r8(s_va + 0xCFFu) != 0)
                    call_guest_fn(cpu, 0x100828B0u, s_va, tick, 0, 0);
            }
        }
        break;
    }
    default:
        break;
    }
}

/* State 17: Multiplayer Results Sequence */
static void tick_state_mp_results(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    mem_w32(eng_va + 0x18ECu, mem_r32(eng_va + 0x18ECu) + 1u);
    uint32_t sub = mem_r32(eng_va + 0x18E8u);

    switch (sub) {
    case 0: {
        if (mem_r32(eng_va + 0x18E4u) == 0u) {
            mem_w32(eng_va + 0x18ECu, 0u);
            rend_set_clear_mode(rend_va, 1u);
            rend_start_fade(rend_va, 1u);
            for (uint32_t i = 0; i <= 3; i++) {
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
                if (s_va != 0 && mem_r8(s_va + 0xCFFu) != 0)
                    call_guest_fn(cpu, 0x10081A54u, s_va, 0u, 0, 0);
            }
        }
        uint32_t t = mem_r32(eng_va + 0x18E4u) + 1u;
        mem_w32(eng_va + 0x18E4u, t);
        if (t == 16u) {
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            mem_w32(eng_va + 0x18E4u, 0u);
            rend_start_fade(rend_va, 2u);
            reset_vec4_zero_one(rend_va + 0x178u);
            reset_vec4_zero_one(rend_va + 0x1ACu);
            mem_w8(mem_r32(eng_va + ENG_OFF_ARENA) + 0x12FF8u, 1);
            mem_w8(rend_va + 0x299u, 0);
            call_guest_fn(cpu, 0x1000B764u, eng_va, 0, 0, 0);
            for (uint32_t i = 0; i <= 3; i++) {
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
                if (mem_r8(s_va + 0xCFFu) != 0) {
                    mem_w8(s_va + 0x1508u, 1);
                    mem_w8(s_va + 0x1509u, 1);
                    mem_w32(s_va + 0x1504u, 0u);
                }
            }
            if (mem_r8(eng_va + 0x338u) != 0)
                call_guest_fn(cpu, 0x1000DA80u, eng_va, 0, 0, 0);
        }
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        break;
    }
    case 1: {
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        uint32_t t = mem_r32(eng_va + 0x18E4u) + 1u;
        mem_w32(eng_va + 0x18E4u, t);
        if (t == 16u) {
            mem_w32(eng_va + 0x18E8u, 10u);
            mem_w32(eng_va + 0x18E4u, 0u);
        }
        break;
    }
    case 10:
    case 11:
    case 12: {
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        uint32_t t = mem_r32(eng_va + 0x18E4u) + 1u;
        mem_w32(eng_va + 0x18E4u, t);
        if (t == 0x40u) {
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
            mem_w32(eng_va + 0x18E4u, 0u);
        }
        break;
    }
    case 13: {
        if (mem_r32(eng_va + 0x18E4u) == 0u)
            call_guest_fn(cpu, 0x1001FAACu, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        uint32_t t = mem_r32(eng_va + 0x18E4u) + 1u;
        mem_w32(eng_va + 0x18E4u, t);
        if (t == 0x80u)
            rend_start_fade(rend_va, 3u);
        if (mem_r32(eng_va + 0x18E4u) == 0x90u) {
            call_guest_fn(cpu, 0x1002198Cu, eng_va, 1u, 0, 0);
            uint32_t menu_id = (mem_r8(eng_va + 0x338u) != 0) ? 0x40Du : 0x451u;
            open_menu_by_id(cpu, mem_r32(eng_va + ENG_OFF_MENU_MGR), menu_id, 1u);
        }
        break;
    }
    default:
        break;
    }
}

/* ================= 0x1001C6F4: CgameEngine::TickFrame ================= */

bool decomp_engine_tick_frame(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t ui_va = mem_r32(eng_va + ENG_OFF_MENU_MGR);

    if (mem_r32(eng_va + ENG_OFF_STATE) == 1u ||
        (call_guest_fn(cpu, 0x10050390u, ui_va, 0, 0, 0) & 0xFFu) != 0) {
        call_guest_fn(cpu, 0x1004FE38u, ui_va, 0, 0, 0);
    }

    uint32_t state = mem_r32(eng_va + ENG_OFF_STATE);
    switch (state) {
    case 0:
        tick_state_boot_splash(cpu, eng_va);
        break;
    case 1:
    case 20:
        break;
    case 2:
        call_guest_fn(cpu, 0x10015904u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10016508u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10021D3Cu, eng_va, 0, 0, 0);
        break;
    case 3: {
        call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);
        uint32_t old_t = mem_r32(eng_va + 0x18E4u);
        mem_w32(eng_va + 0x18E4u, old_t + 1u);
        if (old_t == 0u) {
            clear_hud_banner_slot(eng_va + 0x18AA4u);
            mem_w8(eng_va + 0x54u, 0);
            uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
            rend_start_fade(rend_va, 3u);
            mem_w8(rend_va + 0x299u, 0);
        }
        if ((int32_t)mem_r32(eng_va + 0x18E4u) > 3) {
            uint32_t cur_lvl = mem_r32(eng_va + 0x1D94u);
            call_guest_fn(cpu, 0x10045B70u, mem_r32(eng_va + ENG_OFF_ARENA),
                          eng_va + ENG_OFF_LEVEL_NAMES + (cur_lvl << 8), 1u, 0);
            call_guest_fn(cpu, 0x10014114u, eng_va, 5u, 0, 0);
        }
        break;
    }
    case 4: {
        call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);
        uint32_t old_t = mem_r32(eng_va + 0x18E4u);
        mem_w32(eng_va + 0x18E4u, old_t + 1u);
        if (old_t == 0u) {
            mem_w32(eng_va + 0x8380u, 0u);
            mem_w32(eng_va + 0x8388u, 0u);
            mem_w32(eng_va + 0x8384u, 0u);
            mem_w32(eng_va + 0x838Cu, 3u);
            clear_all_hud_banners(eng_va);
            backup_hud_banner_slots(eng_va);
            mem_w8(eng_va + 0x54u, 0);
            uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
            rend_start_fade(rend_va, 3u);
            mem_w8(rend_va + 0x299u, 0);
            mem_w8(eng_va + ENG_OFF_IN_GAME_ACTIVE, 1);
            call_guest_fn(cpu, 0x10020B80u, eng_va, 0, 0, 0);
        }
        if ((int32_t)mem_r32(eng_va + 0x18E4u) > 3)
            call_guest_fn(cpu, 0x10014114u, eng_va, 12u, 0, 0);
        break;
    }
    case 5:
    case 8:
    case 14:
        tick_state_level_intro(cpu, eng_va);
        break;
    case 6:
    case 15:
        tick_state_level_complete(cpu, eng_va);
        break;
    case 7:
        tick_state_game_over(cpu, eng_va);
        break;
    case 9:
        tick_state_story_outro(cpu, eng_va);
        break;
    case 10:
        tick_state_life_lost(cpu, eng_va);
        break;
    case 11: {
        uint32_t old_t = mem_r32(eng_va + 0x18E4u);
        mem_w32(eng_va + 0x18E4u, old_t + 1u);
        if (old_t == 0u) {
            rend_start_fade(mem_r32(eng_va + ENG_OFF_RENDERER), 4u);
            uint32_t cur_lvl = mem_r32(eng_va + 0x1D94u);
            uint32_t flag = mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + cur_lvl * 4u);
            if (flag == 0u || mem_r8(eng_va + 0x19A8u) != 0) {
                mem_w8(eng_va + 0x19A8u, 0);
                call_guest_fn(cpu, 0x10014114u, eng_va, 5u, 0, 0);
            }
        } else if (old_t == 16u) {
            call_guest_fn(cpu, 0x10020CF8u, eng_va, 0, 0, 0);
            int32_t cur_lvl = (int32_t)mem_r32(eng_va + 0x1D94u);
            if (cur_lvl > (int32_t)mem_r32(eng_va + 0x290u))
                mem_w32(eng_va + 0x290u, (uint32_t)cur_lvl);
            call_guest_fn(cpu, 0x10020948u, eng_va, 0, 0, 0);
            rend_start_fade(mem_r32(eng_va + ENG_OFF_RENDERER), 3u);
        } else if (old_t == 32u) {
            call_guest_fn(cpu, 0x10014114u, eng_va, 5u, 0, 0);
        }
        break;
    }
    case 12: {
        mem_w8(eng_va + 0x18B84u, 0);
        backup_hud_banner_slots(eng_va);
        if (mem_r32(eng_va + 0x18AA8u) != 0x3Fu) {
            while (mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + mem_r32(eng_va + 0x1D94u) * 4u) == 0x2000u) {
                clear_hud_banner_slot(eng_va + 0x18AA4u);
                mem_w32(eng_va + 0x1D94u, mem_r32(eng_va + 0x1D94u) + 1u);
            }
        }
        uint32_t cur_lvl = mem_r32(eng_va + 0x1D94u);
        uint32_t name_va = eng_va + ENG_OFF_LEVEL_NAMES + (cur_lvl << 8);
        call_guest_fn(cpu, 0x10045B70u, mem_r32(eng_va + ENG_OFF_ARENA), name_va, 1u, 0);
        uint32_t flag = mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + cur_lvl * 4u);
        if (flag == 0x1000u) {
            call_guest_fn(cpu, 0x10014114u, eng_va, 13u, 0, 0);
        } else if (flag == 0x2000u) {
            call_guest_fn(cpu, 0x10014114u, eng_va, 14u, 0, 0);
            clear_hud_banner_slot(eng_va + 0x18AA4u);
        } else {
            call_guest_fn(cpu, 0x10014114u, eng_va, 11u, 0, 0);
            uint32_t src = eng_va + ENG_OFF_LEVEL_NAMES + (mem_r32(eng_va + 0x1D94u) << 8);
            uint32_t dst = eng_va + 0x17BCu;
            for (;;) {
                uint16_t ch = mem_r16(src);
                mem_w16(dst, ch);
                src += 2u;
                dst += 2u;
                if (ch == 0) break;
            }
        }
        break;
    }
    case 13:
        tick_state_arena_preview(cpu, eng_va);
        break;
    case 16:
        tick_state_mp_start(cpu, eng_va);
        break;
    case 17:
        tick_state_mp_results(cpu, eng_va);
        break;
    case 18:
        if (mem_r32(eng_va + 0x18E4u) == 0u)
            call_guest_fn(cpu, 0x1002198Cu, eng_va, 1u, 0, 0);
        mem_w32(eng_va + 0x18E4u, mem_r32(eng_va + 0x18E4u) + 1u);
        call_guest_fn(cpu, 0x100932CCu, 0, 0, 0, 0);
        break;
    case 19:
        tick_state_attract_demo(cpu, eng_va);
        break;
    case 21:
        tick_state_lang_switch(cpu, eng_va);
        break;
    case 22:
        tick_state_bt_reset(cpu, eng_va);
        break;
    case 23: {
        uint32_t sub = mem_r32(eng_va + 0x18E8u);
        if (sub == 0u) {
            uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
            if (mem_r32(eng_va + 0x18E4u) == 8u)
                rend_start_fade(rend_va, 1u);
            int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u) + 1;
            mem_w32(eng_va + 0x18E4u, (uint32_t)t);
            if (t > 24) {
                mem_w32(rend_va + 0x290u, 0xFFFFu);
                rend_set_clear_mode(rend_va, 5u);
                mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
                mem_w32(eng_va + 0x18E4u, 0u);
            }
        } else if (sub == 1u) {
            call_guest_fn(cpu, 0x100132D4u, eng_va, 0, 0, 0);
            mem_w32(eng_va + 0x18E8u, mem_r32(eng_va + 0x18E8u) + 1u);
        }
        break;
    }
    default:
        break;
    }

    /* Copy current key state -> previous key state (24 bytes) */
    memcpy(mem_ptr(eng_va + 0x1D30u), mem_ptr(eng_va + 0x1D18u), 24);
    if (mem_r8(eng_va + ENG_OFF_ACTIVE_FLAG) != 0)
        call_guest_fn(cpu, 0x100215A8u, eng_va, 0u, 0, 0);

    menu_port_set_engine_va(eng_va);

    bool menu_active = (ui_va != 0 &&
                        (call_guest_fn(cpu, 0x10050390u, ui_va, 0, 0, 0) & 0xFFu) != 0);
    uint32_t cur_state = mem_r32(eng_va + ENG_OFF_STATE);

    int rt_flags = 0;
    if (cur_state == 2u && !menu_active) {
        rt_flags |= ANDROID_RT_FLAG_IN_GAMEPLAY;
    }
    uint32_t arena_va_rt = mem_r32(eng_va + ENG_OFF_ARENA);
    if (arena_va_rt != 0 && GUEST_PTR(const CArena, arena_va_rt)->iGridType == 3) {
        rt_flags |= ANDROID_RT_FLAG_HEX_ARENA;
    }
    if (menu_active || cur_state == 1u) {
        rt_flags |= ANDROID_RT_FLAG_IN_MENU;
    } else if (cur_state == 13u && mem_r32(eng_va + 0x18E8u) == 1u) {
        rt_flags |= ANDROID_RT_FLAG_PROMPT_CONTINUE;
    } else if (cur_state == 18u) {
        rt_flags |= ANDROID_RT_FLAG_PROMPT_BACK;
    }
    android_bridge_set_runtime_flags(rt_flags);
    return true;
}
