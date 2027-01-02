/*
 * Clean-room C decompilation of Snakes (6r45_1.app) CgameEngine Construction,
 * Resource/Sprite/Mesh/LevelDef Loading, Session Lifecycle & Input Dispatch
 * (0x10010544..0x10014187, 25 functions).
 */
#include "engine.h"
#include "scene3d.h"
#include "snake.h"
#include "camera3d.h"
#include "sprite_loc.h"
#include "utils_pak_crypto.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/i18n.h"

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

static inline void delete_field_ptr(Cpu *cpu, uint32_t eng_va, uint32_t off) {
    uint32_t p = mem_r32(eng_va + off);
    if (p != 0) call_vdtor(cpu, p, 3u);
    mem_w32(eng_va + off, 0u);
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

static uint32_t load_sprite_from_pak(Cpu *cpu, uint32_t eng_va, const char *name) {
    uint32_t data_va = 0, data_sz = 0;
    if (!pak_find_entry(eng_va, name, &data_va, &data_sz) || data_va == 0 || data_sz == 0) {
        return 0u;
    }
    uint32_t tptr[3];
    make_tptr8_words(data_va, data_sz, tptr);
    return call_guest_fn(cpu, 0x1008BA5Cu, tptr[0], tptr[1], tptr[2], 0);
}

static uint32_t load_sprite_from_pak_or_blank(Cpu *cpu, uint32_t eng_va, const char *name) {
    uint32_t sp = load_sprite_from_pak(cpu, eng_va, name);
    if (sp != 0) return sp;
    sp = call_guest_fn(cpu, 0x1008BAF8u, 1u, 1u, 0, 0);
    if (sp != 0) {
        call_guest_fn(cpu, 0x1008CC80u, sp, 0x0000u, 0, 0);
        mem_w8(sp + 0x2Eu, 0); /* iVisible = 0 */
    }
    return sp;
}

static uint32_t load_mesh_from_pak(Cpu *cpu, uint32_t eng_va, uint32_t mesh_mgr,
                                   int32_t mesh_id, const char *name) {
    uint32_t data_va = 0, data_sz = 0;
    pak_find_entry(eng_va, name, &data_va, &data_sz);
    uint32_t tptr[3];
    make_tptr8_words(data_va, data_sz, tptr);
    uint32_t stk[1] = { tptr[2] };
    return call_guest_fn_stack(cpu, 0x10000AFCu, mesh_mgr, (uint32_t)mesh_id, tptr[0], tptr[1], stk, 1);
}

static inline void pak_unload_u16_lit(Cpu *cpu, uint32_t eng_va, uint32_t u16_lit_va) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 16u;
    cpu->r[13] = sp;
    call_guest_fn(cpu, 0x1009312Cu, sp, u16_lit_va, 0, 0);
    call_guest_fn(cpu, 0x1006F5D0u, eng_va, sp, 0, 0);
    cpu->r[13] = saved_sp;
}

static inline TFixed fx_div_recip(TFixed val, TFixed denom) {
    int32_t k = 0x40000000 / denom;
    return (TFixed)(((int64_t)val * (int64_t)k) >> 18);
}

/* ================= Standalone Engine State Helpers ================= */

void engine_set_state(Cpu *cpu, uint32_t eng_va, int32_t new_state) {
    if ((int32_t)mem_r32(eng_va + ENG_OFF_STATE) == 1) {
        uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
        call_guest_fn(cpu, 0x100503D0u, menu_mgr, 0u, 0, 0);
    }
    mem_w32(eng_va + ENG_OFF_STATE, (uint32_t)new_state);
    mem_w32(eng_va + 0x18E4u, 0u);
    mem_w32(eng_va + 0x18E8u, 0u);
    mem_w32(eng_va + ENG_OFF_FRAME_COUNTER, 0u);
    if (new_state == 2)
        engine_sync_master_volume(cpu, eng_va);
}

/* ================= ARM ABI Bridge Wrappers ================= */

/* 0x10010544: CgameEngine::MpStartConnect */
bool decomp_engine_mp_start_connect(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    call_guest_fn(cpu, 0x1000D840u, eng_va, 0xFA0u, 0, 0);
    uint32_t ok = call_guest_fn(cpu, 0x1000C020u, eng_va, 3u, 0, 0);
    if ((ok & 0xFFu) == 0) {
        call_guest_fn(cpu, 0x1000D840u, eng_va, 0x1003u, 0, 0);
    } else {
        mem_w8(eng_va + 0x032Eu, 1);
        call_guest_fn(cpu, 0x1000E040u, eng_va, 0u, 0, 0);
    }
    return true;
}

/* 0x100105A4: CgameEngine::CgameEngine */
bool decomp_engine_ctor(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    call_guest_fn(cpu, 0x10092D4Cu, eng_va, 0, 0, 0); /* CBase::CBase() */

    mem_w32(eng_va + 0x00u, VTABLE_CGAMEENGINE);
    mem_w32(eng_va + 0x04u, VTABLE_CGAMEENGINE_IFACE04);
    mem_w32(eng_va + 0x08u, VTABLE_CGAMEENGINE_IFACE08);
    mem_w32(eng_va + 0x0Cu, VTABLE_CGAMEENGINE_IFACE0C);
    mem_w32(eng_va + 0x10u, VTABLE_CGAMEENGINE_IFACE10);
    mem_w32(eng_va + 0x14u, VTABLE_CGAMEENGINE_IFACE14);
    mem_w32(eng_va + 0x18u, VTABLE_CGAMEENGINE_IFACE18);

    call_guest_fn(cpu, 0x10092E0Cu, eng_va + 0x0088u, 0x100u, 0, 0);
    call_guest_fn(cpu, 0x1009426Cu, eng_va + 0x0358u, 0, 0, 0);
    call_guest_fn(cpu, 0x10092E0Cu, eng_va + 0x0380u, 0x100u, 0, 0);
    call_guest_fn(cpu, 0x1009426Cu, eng_va + 0x0588u, 0, 0, 0);
    call_guest_fn(cpu, 0x10092E0Cu, eng_va + 0x05B0u, 0x100u, 0, 0);
    call_guest_fn(cpu, 0x10092E0Cu, eng_va + 0x07B8u, 0x100u, 0, 0);
    call_guest_fn(cpu, 0x10092E0Cu, eng_va + 0x09C4u, 0x100u, 0, 0);
    call_guest_fn(cpu, 0x10092E0Cu, eng_va + 0x0BD0u, 0x100u, 0, 0);

    for (uint32_t i = 0; i < 4; i++) {
        uint32_t slot = eng_va + 0x0DD8u + i * 0x230u;
        call_guest_fn(cpu, 0x1009426Cu, slot, 0, 0, 0);
        call_guest_fn(cpu, 0x10092E0Cu, slot + 0x28u, 0x100u, 0, 0);
    }

    mem_w32(eng_va + 0x1904u, 0u);
    mem_w32(eng_va + 0x1908u, 0u);
    mem_w32(eng_va + 0x1990u, 0u);
    mem_w32(eng_va + 0x19ACu, 0u);
    mem_w32(eng_va + 0x19B0u, 0u);
    call_guest_fn(cpu, 0x100953D0u, eng_va + 0x19B8u, 0, 0, 0);
    mem_w32(eng_va + 0x1D6Cu, 0u);
    mem_w32(eng_va + 0x1D74u, 0u);
    mem_w32(eng_va + 0x1D78u, 0u);

    /* 9 groups x 10 score records (0x2CC bytes each) at +0x839C */
    for (uint32_t g = 0; g < 9; g++) {
        uint32_t base = eng_va + 0x839Cu + g * (10u * 0x2CCu);
        for (uint32_t j = 0; j < 10; j++) {
            call_guest_fn(cpu, 0x1007D9FCu, base + j * 0x2CCu, 0, 0, 0);
        }
    }

    mem_w32(eng_va + 0x17F74u, 0u);
    call_guest_fn(cpu, 0x10092E0Cu, eng_va + 0x17F84u, 0x100u, 0, 0);

    for (uint32_t i = 0; i < 7; i++) {
        uint32_t timer = eng_va + 0x18AA4u + i * 0x20u;
        mem_w32(timer + 0x0Cu, 0u);
        mem_w32(timer + 0x10u, 0u);
        call_guest_fn(cpu, 0x1009539Cu, timer, 1u, 0, 0);
    }

    mem_w32(eng_va + 0x033Cu, 0u);
    mem_w32(eng_va + 0x0340u, 0u);
    mem_w32(eng_va + ENG_OFF_RENDERER, 0u);
    mem_w32(eng_va + ENG_OFF_MIXER, 0u);
    mem_w32(eng_va + ENG_OFF_ARENA, 0u);
    mem_w32(eng_va + ENG_OFF_MENU_MGR, 0u);
    for (uint32_t i = 0; i < 4; i++)
        mem_w32(eng_va + ENG_OFF_SNAKES + i * 4u, 0u);

    cpu->r[0] = eng_va;
    return true;
}

/* 0x100109C0: CgameEngine::ConstructL */
bool decomp_engine_construct_l(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 0x228u;
    cpu->r[13] = sp;

    /* Connect RFs and ensure C:\SYSTEM\apps\6R45\ exists */
    uint32_t rfs_va = eng_va + ENG_OFF_RFS;
    call_guest_fn(cpu, 0x10093BECu, rfs_va, 4u, 0, 0);      /* RFs::Connect(4) */
    uint32_t tentry_va = sp + 8u;
    call_guest_fn(cpu, 0x10093C1Cu, tentry_va, 0, 0, 0);    /* TEntry::TEntry() */
    uint32_t dir_lit = 0x10097BA4u;                         /* "C:\\SYSTEM\\apps\\6R45\\" */
    if (call_guest_fn(cpu, 0x10093C2Cu, rfs_va, dir_lit, tentry_va, 0) != 0)
        call_guest_fn(cpu, 0x10093C3Cu, rfs_va, dir_lit, 0, 0); /* RFs::MkDirAll */

    mem_w8(eng_va + 0x030Cu, 1);
    uint32_t active = call_guest_fn(cpu, 0x1000B818u, eng_va + 0x18u, 0, 0, 0);
    mem_w32(eng_va + ENG_OFF_GAME_LOOP_ACTIVE, active);

    mem_w8(eng_va + 0x833Cu, 0);
    mem_w32(eng_va + ENG_OFF_ARENA_ONLINE, 0u);

    /* Load all *.PAK archives */
    call_guest_fn(cpu, 0x1009312Cu, sp, 0x100970ECu, 0, 0); /* TPtrC16("*.PAK") */
    call_guest_fn(cpu, 0x1006F01Cu, eng_va, sp, 0, 0);      /* CPakManager::LoadPaksL */

    mem_w32(eng_va + ENG_OFF_LANG_ID, 0u);

    call_guest_fn(cpu, 0x1000BD7Cu, eng_va, eng_va + 0x07B8u, 0, 0); /* BTGetName */
    uint32_t bt_pwr = call_guest_fn(cpu, 0x1000BF44u, eng_va, 0, 0, 0); /* BTIsPowerOn */
    mem_w8(eng_va + 0x09C0u, (uint8_t)bt_pwr);
    mem_w8(eng_va + 0x09C1u, 0);

    call_guest_fn(cpu, 0x10020488u, eng_va, 0, 0, 0); /* InitKeyBindings */
    mem_w32(eng_va + 0x1CF8u, 0u);

    uint32_t arena_online = call_guest_fn(cpu, 0x10000C38u, 0u, 0, 0, 0);
    mem_w32(eng_va + ENG_OFF_ARENA_ONLINE, arena_online);
    {
        uint32_t vtbl = mem_r32(arena_online);
        call_guest_fn(cpu, mem_r32(vtbl + 0x38u), arena_online, eng_va + 0x19B8u, 0, 0);
    }

    mem_w32(eng_va + 0x0290u, 0u);
    mem_w8(eng_va + 0x0294u, 0);
    mem_w8(eng_va + ENG_OFF_SFX_ON, 1);
    mem_w8(eng_va + ENG_OFF_MUSIC_ON, 1);
    mem_w32(eng_va + ENG_OFF_MASTER_VOL, 4u);
    mem_w32(eng_va + ENG_OFF_SFX_VOL, 8u);
    mem_w32(eng_va + ENG_OFF_MUSIC_VOL, 6u);

    call_guest_fn(cpu, 0x10020660u, eng_va, 0, 0, 0); /* LoadSettings/Saves */

    /* Create two 176x206 blank scratch sprites for screen transitions */
    uint32_t sp_a = call_guest_fn(cpu, 0x1008BAF8u, 0xB0u, 0xCEu, 0, 0);
    mem_w32(eng_va + 0x834Cu, sp_a);
    uint32_t sp_b = call_guest_fn(cpu, 0x1008BAF8u, 0xB0u, 0xCEu, 0, 0);
    mem_w32(eng_va + 0x8350u, sp_b);

    mem_w32(sp_a + 4u, 0x58u);
    mem_w32(sp_a + 8u, 0x67u);
    mem_w32(sp_b + 4u, 0x58u);
    mem_w32(sp_b + 8u, 0x67u);
    call_guest_fn(cpu, 0x1008CC80u, sp_a, 0xF000u, 0, 0);
    call_guest_fn(cpu, 0x1008CC80u, sp_b, 0xF000u, 0, 0);

    mem_w32(eng_va + 0x8340u, 0u);
    mem_w32(eng_va + 0x8344u, 0u);
    mem_w32(eng_va + 0x8348u, 0u);
    mem_w32(eng_va + ENG_OFF_BT_COMM, 0u);
    mem_w8(eng_va + 0x032Eu, 0);
    mem_w8(eng_va + ENG_OFF_SPLASH_FLAG, 1);
    mem_w32(eng_va + ENG_OFF_MIXER, 0u);

    mem_w32(eng_va + 0x0348u, 0x100970F8u); /* "-- 1 --" */
    mem_w32(eng_va + 0x034Cu, 0x10097108u); /* "-- 2 --" */
    mem_w32(eng_va + 0x0350u, 0x10097118u); /* "-- 3 --" */
    mem_w32(eng_va + 0x0354u, 0x10097128u); /* "-- 4 --" */

    call_guest_fn(cpu, 0x10010F3Cu, eng_va, 0, 0, 0); /* LoadSplashSprites */

    mem_w32(eng_va + 0x8334u, 0u);
    mem_w32(eng_va + 0x8338u, 0u);
    mem_w8(eng_va + 0x18B84u, 0);
    mem_w32(eng_va + 0x18B88u, 0u);
    mem_w8(eng_va + ENG_OFF_ACTIVE_FLAG, 0);
    mem_w8(eng_va + 0x19A8u, 0);
    mem_w32(eng_va + 0x1D94u, 0u);

    cpu->r[13] = saved_sp;
    return true;
}

/* 0x10010C3C: CgameEngine::SelectTutorialSpritesByLang */
bool decomp_engine_select_tut_lang(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    int32_t lang = (int32_t)cpu->r[1];
    uint32_t off;
    switch (lang) {
        case 2:  off = ENG_OFF_TUT_SPRITES_FR; break;
        case 3:  off = ENG_OFF_TUT_SPRITES_DE; break;
        case 4:  off = ENG_OFF_TUT_SPRITES_ES; break;
        case 5:  off = ENG_OFF_TUT_SPRITES_IT; break;
        default: off = ENG_OFF_TUT_SPRITES_EN; break;
    }
    mem_w32(eng_va + ENG_OFF_CUR_TUT_SPRITES, mem_r32(eng_va + off));
    call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);
    return true;
}

/* 0x10010C8C: CgameEngine::InitLocalizationL */
bool decomp_engine_init_loc(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 0x404u;
    cpu->r[13] = sp;

    uint32_t lang = mem_r32(eng_va + ENG_OFF_LANG_ID);
    if (i18n_get_cli_lang() > 0) {
        lang = (uint32_t)i18n_get_cli_lang();
        mem_w32(eng_va + ENG_OFF_LANG_ID, lang);
    }

    uint32_t coe = call_guest_fn(cpu, 0x1009250Cu, 0, 0, 0, 0);       /* CCoeEnv::Static() */
    uint32_t doc = mem_r32(coe + 0x18u);
    uint32_t app = call_guest_fn(cpu, 0x1009284Cu, doc, 0, 0, 0);     /* CEikDocument::Application() */
    uint32_t vtbl = mem_r32(app);
    uint32_t tfn_va = sp + 0x1FCu;
    call_guest_fn(cpu, mem_r32(vtbl + 0x34u), tfn_va, app, 0, 0);     /* AppFullName(sret) */

    uint32_t use_lang = (lang == 0)
        ? call_guest_fn(cpu, 0x1009327Cu, 0, 0, 0, 0) /* User::Language() */
        : (uint32_t)i18n_lang_to_symbian((int)lang);

    /* Pass TFileName by value (first 4 words in r0..r3, rest on stack) + lang at [sp+0x1F8] */
    mem_w32(sp + 0x1F8u, use_lang);
    memcpy(mem_ptr(sp), mem_ptr(sp + 0x20Cu), 0x1F8u);
    call_guest_fn(cpu, 0x1008D544u,
                  mem_r32(tfn_va + 0u), mem_r32(tfn_va + 4u),
                  mem_r32(tfn_va + 8u), mem_r32(tfn_va + 12u));

    if (lang == 0) {
        uint32_t loc = call_guest_fn(cpu, 0x1008D4C8u, 0, 0, 0, 0);   /* CLocalization::Static() */
        mem_w32(eng_va + ENG_OFF_LANG_ID, mem_r32(loc + 0x18u));
    }

    cpu->r[13] = saved_sp;
    return true;
}

/* 0x10010D6C: CgameEngine::LoadFontsAndMenusL */
bool decomp_engine_load_fonts_menus(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    uint32_t fset = call_guest_fn(cpu, 0x10092DECu, 0x14u, 0, 0, 0); /* CBase::operator new(0x14) */
    if (fset != 0)
        fset = call_guest_fn(cpu, 0x10052F3Cu, fset, 0, 0, 0);
    mem_w32(eng_va + ENG_OFF_FONT_SET, fset);

    uint32_t life_sp = load_sprite_from_pak_or_blank(cpu, eng_va, "life.spt");
    mem_w32(eng_va + ENG_OFF_LIFE_SPRITE, life_sp);
    uint32_t life_copy = call_guest_fn(cpu, 0x1008BAF8u,
                                       mem_r32(life_sp + 0x1Cu), mem_r32(life_sp + 0x20u), 0, 0);
    mem_w32(eng_va + ENG_OFF_LIFE_SPRITE_COPY, life_copy);
    mem_w32(life_copy + 4u, mem_r32(life_sp + 4u));
    mem_w32(life_copy + 8u, mem_r32(life_sp + 8u));

    mem_w32(fset + 0x04u, load_sprite_from_pak_or_blank(cpu, eng_va, "123.spt"));
    mem_w32(fset + 0x08u, load_sprite_from_pak_or_blank(cpu, eng_va, "low_abc.spt"));
    mem_w32(fset + 0x0Cu, load_sprite_from_pak_or_blank(cpu, eng_va, "upper_abc.spt"));
    mem_w32(fset + 0x10u, load_sprite_from_pak_or_blank(cpu, eng_va, "autocomplete_abc.spt"));

    uint32_t menu_mgr = call_guest_fn(cpu, 0x10092DECu, 0x2A0u, 0, 0, 0);
    if (menu_mgr != 0) {
        uint32_t cb_iface = (eng_va != 0) ? (eng_va + 4u) : 0u;
        menu_mgr = call_guest_fn(cpu, 0x1004FC5Cu, menu_mgr, cb_iface, fset, 0);
    }
    mem_w32(eng_va + ENG_OFF_MENU_MGR, menu_mgr);

    uint32_t arena_online = mem_r32(eng_va + ENG_OFF_ARENA_ONLINE);
    {
        uint32_t vtbl = mem_r32(arena_online);
        call_guest_fn(cpu, mem_r32(vtbl + 0x48u), arena_online, menu_mgr, 0, 0);
    }
    call_guest_fn(cpu, 0x100507ACu, menu_mgr, mem_r32(eng_va + ENG_OFF_RENDERER), 0, 0);
    return true;
}

/* 0x10010F3C: CgameEngine::LoadSplashSpritesL */
bool decomp_engine_load_splash_sprites(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    uint32_t main_logo = load_sprite_from_pak(cpu, eng_va, "mainlogo.spt");
    mem_w32(eng_va + 0x8358u, main_logo);
    mem_w32(eng_va + 0x835Cu, load_sprite_from_pak(cpu, eng_va, "mastlogo.spt"));
    mem_w32(eng_va + 0x8354u, main_logo);
    mem_w32(eng_va + 0x8368u, load_sprite_from_pak(cpu, eng_va, "iomobmp.spt"));
    mem_w32(eng_va + 0x8364u, load_sprite_from_pak(cpu, eng_va, "ngage_logo.spt"));
    mem_w32(eng_va + 0x8360u, load_sprite_from_pak(cpu, eng_va, "arena.spt"));
    mem_w32(eng_va + 0x836Cu, load_sprite_from_pak(cpu, eng_va, "splashN.spt"));

    const char *legal_name;
    const char *splash_name;
    switch ((int32_t)mem_r32(eng_va + ENG_OFF_LANG_ID)) {
        case 2:  legal_name = "legal_text_FR.spt"; splash_name = "splashFR.spt"; break;
        case 3:  legal_name = "legal_text_GE.spt"; splash_name = "splashDE.spt"; break;
        case 4:  legal_name = "legal_text_SP.spt"; splash_name = "splashSP.spt"; break;
        case 5:  legal_name = "legal_text_IT.spt"; splash_name = "splashIT.spt"; break;
        default: legal_name = "legal_text_EN.spt"; splash_name = "splashO.spt";  break;
    }

    mem_w32(eng_va + 0x8374u, load_sprite_from_pak(cpu, eng_va, legal_name));
    mem_w32(eng_va + 0x8370u, load_sprite_from_pak(cpu, eng_va, splash_name));
    return true;
}

/* 0x100112A0: CgameEngine::LoadGameSpritesL */
bool decomp_engine_load_game_sprites(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    /* 3 powerup HUD icon sprites */
    uint32_t pwr_arr = guest_alloc(12u);
    mem_w32(eng_va + ENG_OFF_POWERUP_SPRITES, pwr_arr);
    mem_w32(pwr_arr + 0u, load_sprite_from_pak_or_blank(cpu, eng_va, "shield.spt"));
    mem_w32(pwr_arr + 4u, load_sprite_from_pak_or_blank(cpu, eng_va, "tele.spt"));
    mem_w32(pwr_arr + 8u, load_sprite_from_pak_or_blank(cpu, eng_va, "tunnel.spt"));
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t sp = mem_r32(pwr_arr + i * 4u);
        if (sp != 0) {
            mem_w8(sp + 0x25u, 1);
            mem_w8(sp + 0x2Cu, 1);
        }
    }

    uint32_t win_sp = load_sprite_from_pak_or_blank(cpu, eng_va, "window.spt");
    mem_w32(eng_va + ENG_OFF_WINDOW_SPRITE, win_sp);
    if (win_sp != 0) {
        mem_w8(win_sp + 0x25u, 1);
        mem_w8(win_sp + 0x2Cu, 1);
    }

    /* 5 languages x 11 tutorial slide sprites (EN, FR, DE, ES, IT) */
    static const struct { uint32_t off; const char *pfx; } kTutLangs[5] = {
        { ENG_OFF_TUT_SPRITES_EN, "en" },
        { ENG_OFF_TUT_SPRITES_FR, "fr" },
        { ENG_OFF_TUT_SPRITES_DE, "de" },
        { ENG_OFF_TUT_SPRITES_ES, "es" },
        { ENG_OFF_TUT_SPRITES_IT, "it" }
    };
    for (int l = 0; l < 5; l++) {
        uint32_t arr = guest_alloc(44u);
        mem_w32(eng_va + kTutLangs[l].off, arr);
        for (int i = 0; i <= 10; i++) {
            char name[16];
            snprintf(name, sizeof(name), "%si%d.spt", kTutLangs[l].pfx, i);
            mem_w32(arr + (uint32_t)(i * 4), load_sprite_from_pak_or_blank(cpu, eng_va, name));
        }
    }

    call_guest_fn(cpu, 0x10010C3Cu, eng_va, mem_r32(eng_va + ENG_OFF_LANG_ID), 0, 0);
    call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);

    uint32_t empty_tptr[3];
    make_tptr8_words(0u, 0u, empty_tptr);

    /* Health bar (CSpriteBar @ +0x48) */
    uint32_t hbar = call_guest_fn(cpu, 0x10092DECu, 0x28u, 0, 0, 0);
    if (hbar != 0) {
        uint32_t d1 = 0, s1 = 0, d2 = 0, s2 = 0;
        uint32_t t1[3], t2[3];
        pak_find_entry(eng_va, "health_normal.spt", &d1, &s1);
        pak_find_entry(eng_va, "Health_Bold.spt", &d2, &s2);
        make_tptr8_words(d1, s1, t1);
        make_tptr8_words(d2, s2, t2);
        uint32_t stk[6] = { t1[1], t1[2], t2[0], t2[1], t2[2], 0x40000u };
        hbar = call_guest_fn_stack(cpu, 0x10039600u, hbar, 0x80u, 0xBEu, t1[0], stk, 6);
    }
    mem_w32(eng_va + ENG_OFF_HEALTH_BAR, hbar);

    /* Boost bar (CSpriteBar @ +0x4C) */
    uint32_t bbar = call_guest_fn(cpu, 0x10092DECu, 0x28u, 0, 0, 0);
    if (bbar != 0) {
        uint32_t d1 = 0, s1 = 0;
        uint32_t t1[3];
        pak_find_entry(eng_va, "Boost.spt", &d1, &s1);
        make_tptr8_words(d1, s1, t1);
        uint32_t stk[6] = { t1[1], t1[2], empty_tptr[0], empty_tptr[1], empty_tptr[2], 0x64000u };
        bbar = call_guest_fn_stack(cpu, 0x10039600u, bbar, 0x7Du, 0xBAu, t1[0], stk, 6);
    }
    mem_w32(eng_va + ENG_OFF_BOOST_BAR, bbar);

    /* Countdown timer (CCountdownTimer @ +0x50) */
    uint32_t ctimer = call_guest_fn(cpu, 0x10092DECu, 0x28u, 0, 0, 0);
    if (ctimer != 0) {
        uint32_t d1 = 0, s1 = 0;
        uint32_t t1[3];
        pak_find_entry(eng_va, "clock.spt", &d1, &s1);
        make_tptr8_words(d1, s1, t1);
        uint32_t stk[2] = { t1[1], t1[2] };
        ctimer = call_guest_fn_stack(cpu, 0x100399B8u, ctimer, 3u, 0xB6u, t1[0], stk, 2);
    }
    mem_w32(eng_va + ENG_OFF_COUNTDOWN_TIMER, ctimer);

    mem_w32(eng_va + ENG_OFF_FATNUMBERS, load_sprite_from_pak_or_blank(cpu, eng_va, "fatnumbers.spt"));
    mem_w32(eng_va + ENG_OFF_BIGFATNUMBERS, load_sprite_from_pak_or_blank(cpu, eng_va, "bigfatnumbers.spt"));

    uint32_t ev_empty = load_sprite_from_pak_or_blank(cpu, eng_va, "evolver_bar-empty.spt");
    mem_w32(eng_va + ENG_OFF_EVOLVER_EMPTY, ev_empty);
    if (ev_empty != 0) {
        mem_w32(ev_empty + 4u, 0u);
        mem_w32(ev_empty + 8u, 0u);
    }

    uint32_t ev_full = load_sprite_from_pak_or_blank(cpu, eng_va, "evolver_bar-full.spt");
    mem_w32(eng_va + ENG_OFF_EVOLVER_FULL, ev_full);
    if (ev_full != 0) {
        mem_w32(ev_full + 4u, 0u);
        mem_w32(ev_full + 8u, 0u);
    }

    pak_unload_u16_lit(cpu, eng_va, 0x100975D8u); /* "6R45-ZZ01.PAK" */
    return true;
}

/* 0x100120E8: CgameEngine::LoadMeshesAndCreateSnakesL */
bool decomp_engine_load_meshes_snakes(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    uint32_t mesh_mgr = call_guest_fn(cpu, 0x10092DECu, 0x0Cu, 0, 0, 0);
    if (mesh_mgr != 0)
        mesh_mgr = call_guest_fn(cpu, 0x10000A54u, mesh_mgr, 0, 0, 0);
    mem_w32(eng_va + ENG_OFF_MESH_MGR, mesh_mgr);

    static const struct {
        const char *name;
        int32_t id;
        int32_t override_col; /* -1 = none */
        bool center_xz;
    } kMeshes[25] = {
        { "pickup.bix",             0x00, -1,     false },
        { "pickup_explosion.bix",   0x01, -1,     false },
        { "trigger_pickup.bix",     0x08, -1,     false },
        { "seeker.bix",             0x09, 0x0F00, false },
        { "seeker_eat.bix",         0x0A, 0x0F00, false },
        { "seeker_explode.bix",     0x0B, 0x0F00, false },
        { "sheild.bix",             0x02, -1,     false },
        { "sheild_explosion.bix",   0x03, -1,     false },
        { "snake_seeker.bix",       0x0C, 0x80D7, true  },
        { "snake_explosion.bix",    0x0D, 0x80D7, true  },
        { "teleport.bix",           0x04, -1,     false },
        { "teleport_effect.bix",    0x0E, 0x0FFF, false },
        { "teleport_explosion.bix", 0x05, -1,     false },
        { "tunnel.bix",             0x06, -1,     false },
        { "tunnel_explosion.bix",   0x07, -1,     false },
        { "wall_explosion.bix",     0x0F, 0x0808, false },
        { "snake_death_effect.bix", 0x10, 0xFFFF, false },
        { "slice_effect.bix",       0x11, 0xFFFF, false },
        { "letter_S.bix",           0x12, -1,     false },
        { "letter_N.bix",           0x13, -1,     false },
        { "letter_A.bix",           0x14, -1,     false },
        { "letter_K.bix",           0x15, -1,     false },
        { "letter_E.bix",           0x16, -1,     false },
        { "letter_G.bix",           0x17, -1,     false },
        { "1up.bix",                0x18, -1,     false }
    };

    for (int i = 0; i < 25; i++) {
        uint32_t m = load_mesh_from_pak(cpu, eng_va, mesh_mgr, kMeshes[i].id, kMeshes[i].name);
        if (kMeshes[i].override_col != -1)
            mem_w32(m + 0x18u, (uint32_t)kMeshes[i].override_col);
        if (kMeshes[i].center_xz)
            call_guest_fn(cpu, 0x10000794u, m, 0, 0, 0);
    }

    pak_unload_u16_lit(cpu, eng_va, 0x100977B0u); /* "6R45-ZZ03.PAK" */

    /* Create 4 CSnake instances (0x1524 bytes each) */
    for (uint32_t idx = 0; idx < 4; idx++) {
        uint32_t s_va = call_guest_fn(cpu, 0x1009317Cu, 0x1524u, 0, 0, 0);
        if (s_va != 0) {
            call_guest_fn(cpu, 0x10092D4Cu, s_va, 0, 0, 0);
            mem_w32(s_va + 0x00u, VTABLE_CSNAKE);
            snakenode_reset(GUEST_PTR(TSnakeNode, s_va + 0x14u));
            snakenode_reset(GUEST_PTR(TSnakeNode, s_va + 0x6Cu));
            snakenode_reset(GUEST_PTR(TSnakeNode, s_va + 0xC4u));

            mem_w32(s_va + 0x11Cu, 0u);
            mem_w32(s_va + 0x120u, 0u);
            mem_w32(s_va + 0x128u, 0u);
            mem_w32(s_va + 0x12Cu, 0u);
            mem_w32(s_va + 0x130u, 0u);
            mem_w32(s_va + 0x134u, 0u);
            mem_w32(s_va + 0x138u, (uint32_t)FX_ONE);
            mem_w32(s_va + 0x13Cu, 0u);
            mem_w32(s_va + 0x140u, 0u);
            mem_w32(s_va + 0x144u, 0u);
            mem_w32(s_va + 0x148u, (uint32_t)FX_ONE);
            mem_w32(s_va + 0x14Cu, 0u);
            mem_w32(s_va + 0x150u, 0u);
            mem_w32(s_va + 0x154u, 0u);
            mem_w32(s_va + 0x158u, (uint32_t)FX_ONE);
            mem_w32(s_va + 0x15Cu, 0u);

            for (uint32_t j = 0; j < 7; j++)
                snakenode_reset(GUEST_PTR(TSnakeNode, s_va + 0x184u + j * 0x58u));
            for (uint32_t j = 0; j < 7; j++)
                snakenode_reset(GUEST_PTR(TSnakeNode, s_va + 0x3ECu + j * 0x58u));

            mem_w32(s_va + 0x660u, 0u);
            static const struct { uint32_t off; int cnt; } kVecArrays[5] = {
                { 0x668u, 5 }, { 0x6B8u, 4 }, { 0x6F8u, 6 }, { 0x758u, 15 }, { 0x938u, 10 }
            };
            for (int a = 0; a < 5; a++) {
                for (int k = 0; k < kVecArrays[a].cnt; k++) {
                    uint32_t v = s_va + kVecArrays[a].off + (uint32_t)(k * 16);
                    mem_w32(v + 0u, 0u);
                    mem_w32(v + 4u, 0u);
                    mem_w32(v + 8u, 0u);
                    mem_w32(v + 12u, (uint32_t)FX_ONE);
                }
            }

            call_guest_fn(cpu, 0x10089BC8u, s_va + 0xA50u, 0, 0, 0);
            call_guest_fn(cpu, 0x10089BC8u, s_va + 0xB5Cu, 0, 0, 0);
            mem_w32(s_va + 0xC60u, 0u);
            mem_w32(s_va + 0xC64u, 0u);
            mem_w32(s_va + 0xC80u, 0u);
            mem_w32(s_va + 0xC84u, 0u);
            mem_w32(s_va + 0xCB0u, 0u);
            mem_w32(s_va + 0xCB4u, 0u);
        }

        call_guest_fn(cpu, 0x1009318Cu, s_va, 0, 0, 0);
        call_guest_fn(cpu, 0x1007FB4Cu, s_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10092E5Cu, 0, 0, 0, 0);

        mem_w32(eng_va + ENG_OFF_SNAKES + idx * 4u, s_va);
        mem_w8(s_va + 0xC5Cu, (uint8_t)idx);
        mem_w32(s_va + 0xC74u, eng_va);
        mem_w8(eng_va + 0x18F0u + idx, 0);
    }
    return true;
}

/* 0x10012968: CgameEngine::InitArenaAndGameplayL */
bool decomp_engine_init_arena_gameplay(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    uint32_t arena_va = call_guest_fn(cpu, 0x1009317Cu, 0x12FFCu, 0, 0, 0);
    if (arena_va != 0)
        arena_va = call_guest_fn(cpu, 0x1003CB94u, arena_va, eng_va, 0, 0);
    call_guest_fn(cpu, 0x1009318Cu, arena_va, 0, 0, 0);
    call_guest_fn(cpu, 0x1003CF30u, arena_va, 0, 0, 0);
    call_guest_fn(cpu, 0x10092E5Cu, 0, 0, 0, 0);
    mem_w32(eng_va + ENG_OFF_ARENA, arena_va);

    call_guest_fn(cpu, 0x10012D28u, eng_va, 0, 0, 0); /* LoadLevelDefs */

    memset(mem_ptr(eng_va + 0x1750u), 0, 0x50u);
    memset(mem_ptr(eng_va + 0x17ACu), 0, 0x138u);
    mem_w8(eng_va + 0x183Cu, 1);

    uint32_t t1 = call_guest_fn(cpu, 0x10092E8Cu, 0, 0, 0, 0);
    uint32_t t2 = ~call_guest_fn(cpu, 0x10092E8Cu, 0, 0, 0, 0);
    mem_w32(eng_va + 0x17B4u, t2);
    mem_w32(eng_va + 0x17B8u, t1);
    mem_w32(eng_va + ENG_OFF_RNG_SEED + 0u, t2);
    mem_w32(eng_va + ENG_OFF_RNG_SEED + 4u, t1);

    mem_w8(eng_va + ENG_OFF_GAME_MODE, 2);
    mem_w8(eng_va + 0x17AFu, 0);
    mem_w16(eng_va + 0x17B2u, 0x3Cu);
    mem_w16(eng_va + 0x17B0u, 3u);
    mem_w32(eng_va + 0x17A0u, 0u);
    mem_w32(eng_va + 0x17A4u, 0u);
    mem_w32(eng_va + 0x17A8u, 0u);
    mem_w32(eng_va + 0x1908u, 0x5060u);
    mem_w32(eng_va + 0x1D68u, 0u);

    call_guest_fn(cpu, 0x1001FFF8u, eng_va, 0, 0, 0);
    return true;
}

/* 0x10012AAC: CgameEngine::CopyGameMgrFilesL(RFs&) */
bool decomp_engine_copy_gamemgr_files(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t rfs_va = cpu->r[1];
    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 0x640u;
    cpu->r[13] = sp;

    uint32_t gm_dir   = 0x10097C64u; /* "c:\\system\\apps\\GameMgr\\" */
    uint32_t icon_dir = 0x10097C98u; /* "c:\\system\\apps\\GameMgr\\icons\\" */
    call_guest_fn(cpu, 0x10093C3Cu, rfs_va, gm_dir, 0, 0);
    call_guest_fn(cpu, 0x10093C3Cu, rfs_va, icon_dir, 0, 0);

    uint32_t parse_va = sp + 0x420u;
    uint32_t src_buf  = sp + 0x218u;
    uint32_t dst_buf  = sp + 0x010u;

    call_guest_fn(cpu, 0x10093C4Cu, parse_va, 0, 0, 0);             /* TParse() */
    uint32_t coe = call_guest_fn(cpu, 0x1009250Cu, 0, 0, 0, 0);
    uint32_t app = call_guest_fn(cpu, 0x1009284Cu, mem_r32(coe + 0x18u), 0, 0, 0);
    call_guest_fn(cpu, mem_r32(mem_r32(app) + 0x20u), src_buf, app, 0, 0);
    call_guest_fn(cpu, 0x10093C5Cu, parse_va, src_buf, 0, 0);       /* TParse::Set */

    call_guest_fn(cpu, 0x10092E0Cu, src_buf, 0x100u, 0, 0);
    uint32_t saved0 = cpu->r[0], saved1 = cpu->r[1];
    cpu->r[0] = parse_va;
    recomp_call(cpu, 0x10093C6Cu); /* DriveAndPath -> returns TPtrC16 in r0,r1 */
    mem_w32(sp + 8u, cpu->r[0]);
    mem_w32(sp + 12u, cpu->r[1]);
    cpu->r[0] = saved0; cpu->r[1] = saved1;

    call_guest_fn(cpu, 0x100931FCu, src_buf, sp + 8u, 0, 0);
    call_guest_fn(cpu, 0x100931FCu, src_buf, 0x10097C04u, 0, 0);    /* "6R45_" */
    call_guest_fn(cpu, 0x1009328Cu, src_buf, mem_r32(eng_va + ENG_OFF_LANG_ID), 0, 0);
    call_guest_fn(cpu, 0x100931FCu, src_buf, 0x10097C14u, 0, 0);    /* ".cfg" */

    call_guest_fn(cpu, 0x10092E0Cu, dst_buf, 0x100u, 0, 0);
    call_guest_fn(cpu, 0x100931FCu, dst_buf, gm_dir, 0, 0);
    call_guest_fn(cpu, 0x100931FCu, dst_buf, 0x10097C24u, 0, 0);    /* "6R45.cfg" */

    uint32_t fman = call_guest_fn(cpu, 0x10093C7Cu, rfs_va, 0, 0, 0); /* CFileMan::NewL */
    call_guest_fn(cpu, 0x1009318Cu, fman, 0, 0, 0);
    call_guest_fn(cpu, 0x10093C8Cu, fman, src_buf, dst_buf, 1u);

    call_guest_fn(cpu, 0x1009325Cu, src_buf, 0u, mem_r32(src_buf) & 0x0FFFFFFFu, 0);
    call_guest_fn(cpu, 0x1009325Cu, dst_buf, 0u, mem_r32(dst_buf) & 0x0FFFFFFFu, 0);

    call_guest_fn(cpu, 0x10093C9Cu, parse_va, 0, 0, 0);             /* PopDir */
    call_guest_fn(cpu, 0x10093CACu, parse_va, 0x10097C3Cu, 0, 0);   /* AddDir("6R45") */

    cpu->r[0] = parse_va;
    recomp_call(cpu, 0x10093C6Cu);
    mem_w32(sp + 0u, cpu->r[0]);
    mem_w32(sp + 4u, cpu->r[1]);
    cpu->r[0] = saved0; cpu->r[1] = saved1;

    call_guest_fn(cpu, 0x100931FCu, src_buf, sp, 0, 0);
    call_guest_fn(cpu, 0x100931FCu, src_buf, 0x10097C4Cu, 0, 0);    /* "6R45.MBM" */
    call_guest_fn(cpu, 0x100931FCu, dst_buf, icon_dir, 0, 0);
    call_guest_fn(cpu, 0x100931FCu, dst_buf, 0x10097C4Cu, 0, 0);    /* "6R45.MBM" */
    call_guest_fn(cpu, 0x10093C8Cu, fman, src_buf, dst_buf, 1u);
    call_guest_fn(cpu, 0x1009329Cu, 0, 0, 0, 0);                    /* PopAndDestroy */

    cpu->r[13] = saved_sp;
    return true;
}

/* 0x10012C88: CgameEngine::BtSaveAndSetLocalName */
bool decomp_engine_bt_save_and_set(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    if (mem_r8(eng_va + 0x09C1u) == 0) {
        uint32_t ok = call_guest_fn(cpu, 0x1000BD7Cu, eng_va, eng_va + 0x09C4u, 0, 0);
        mem_w8(eng_va + 0x09C1u, (uint8_t)ok);
    }
    uint32_t pwr = call_guest_fn(cpu, 0x1000BF44u, eng_va, 0, 0, 0);
    mem_w8(eng_va + 0x0BCCu, (uint8_t)pwr);
    call_guest_fn(cpu, 0x1000BFACu, eng_va, mem_r8(eng_va + 0x09C0u), 0, 0);
    call_guest_fn(cpu, 0x1000BEE8u, eng_va, eng_va + 0x07B8u, 0, 0);
    return true;
}

/* 0x10012CF4: CgameEngine::BtRestoreLocalName */
bool decomp_engine_bt_restore_name(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    call_guest_fn(cpu, 0x1000BFACu, eng_va, mem_r8(eng_va + 0x0BCCu), 0, 0);
    call_guest_fn(cpu, 0x1000BEE8u, eng_va, eng_va + 0x09C4u, 0, 0);
    return true;
}

/* 0x10012D28: CgameEngine::LoadLevelDefs */
bool decomp_engine_load_level_defs(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    mem_w32(eng_va + 0x1D94u, 0u);
    mem_w32(eng_va + 0x1D84u, 0u);

    uint32_t data_va = 0, data_sz = 0;
    pak_find_entry(eng_va, "levelDefs.txt", &data_va, &data_sz);
    if (data_va == 0) return true;

    mem_w32(eng_va + 0x1DA0u, 0u);          /* iNumSpLevels */
    mem_w32(eng_va + 0x1D90u, 0u);          /* iNumTotalLevels */
    mem_w32(eng_va + 0x1D88u, 0xFFFFFFFFu); /* iFirstMpLevel */
    mem_w32(eng_va + 0x1D8Cu, 0xFFFFFFFFu); /* iLastMpLevel */
    mem_w32(eng_va + 0x1D9Cu, 0u);          /* iLastNonMpLevel */

    const uint8_t *buf = mem_ptr(data_va);
    uint32_t pos = 0;
    int32_t sp_idx = 0;

    while (pos < data_sz) {
        /* Read up to '\r' (0x0D) matching RReadStream::ReadL(des, '\r') */
        uint8_t line[512];
        int n = 0;
        while (pos < data_sz && n < 511) {
            uint8_t b = buf[pos++];
            line[n++] = b;
            if (b == 0x0Du) break;
        }
        line[n] = 0;
        if (n == 0) break;

        /* Skip leading control/space chars (1..0x20) */
        int p = 0;
        while (line[p] >= 1u && line[p] <= 0x20u) p++;
        uint8_t first = line[p];
        if (first == ';' || first == 0) continue;

        int32_t total = (int32_t)mem_r32(eng_va + 0x1D90u);
        if (total >= 100) break;
        uint32_t name_va = eng_va + ENG_OFF_LEVEL_NAMES + (uint32_t)(total << 8);
        uint16_t *dst = GUEST_PTR(uint16_t, name_va);

        int k = 0;
        dst[0] = first;
        p++;
        if (first > 0x1Fu) {
            for (;;) {
                uint8_t c = line[p++];
                dst[++k] = c;
                if (c <= 0x1Fu) break;
            }
        }
        while (k >= 0 && dst[k] >= 1u && dst[k] <= 0x20u) {
            dst[k] = 0;
            k--;
        }

        uint16_t ch0 = dst[0];
        uint32_t flag_slot = eng_va + ENG_OFF_LEVEL_FLAGS + (uint32_t)(total * 4);
        if (ch0 == 'L' || ch0 == 'l') {
            mem_w32(flag_slot, (uint32_t)sp_idx);
            sp_idx++;
            mem_w32(eng_va + 0x1D9Cu, (uint32_t)total);
            mem_w32(eng_va + 0x1DA0u, mem_r32(eng_va + 0x1DA0u) + 1u);
        } else if (ch0 == 'B' || ch0 == 'b') {
            mem_w32(flag_slot, 0x2000u);
            mem_w32(eng_va + 0x1D9Cu, (uint32_t)total);
        } else if (ch0 == 'I' || ch0 == 'i') {
            mem_w32(flag_slot, 0x1000u);
            mem_w32(eng_va + 0x1D9Cu, (uint32_t)total);
        } else if (ch0 == 'M' || ch0 == 'm') {
            mem_w32(flag_slot, 0x4000u);
            if ((int32_t)mem_r32(eng_va + 0x1D88u) == -1) {
                mem_w32(eng_va + 0x1D88u, (uint32_t)total);
                mem_w32(eng_va + 0x1D84u, (uint32_t)total);
            }
            mem_w32(eng_va + 0x1D8Cu, (uint32_t)total);
        }

        total++;
        mem_w32(eng_va + 0x1D90u, (uint32_t)total);
        if (total >= 100) break;
    }

    /* S60 3rd Edition packs omit m_*.dat multiplayer arenas in levelDefs.txt.
     * Append single-player levels as playable MP arenas (flag 0x4000) so MP
     * Game Setup, arena cycling, and hosting work cleanly without OOB indices. */
    if ((int32_t)mem_r32(eng_va + 0x1D88u) == -1) {
        int32_t orig_total = (int32_t)mem_r32(eng_va + 0x1D90u);
        int32_t total = orig_total;
        for (int32_t i = 0; i < orig_total && total < 100; i++) {
            uint32_t flg = mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + (uint32_t)(i * 4));
            if ((flg & 0xF000u) != 0u) continue; /* only standard L/l levels */
            uint32_t src_va = eng_va + ENG_OFF_LEVEL_NAMES + (uint32_t)(i << 8);
            uint32_t dst_va = eng_va + ENG_OFF_LEVEL_NAMES + (uint32_t)(total << 8);
            memcpy(mem_ptr(dst_va), mem_ptr(src_va), 0x100u);
            mem_w32(eng_va + ENG_OFF_LEVEL_FLAGS + (uint32_t)(total * 4), 0x4000u);
            if ((int32_t)mem_r32(eng_va + 0x1D88u) == -1) {
                mem_w32(eng_va + 0x1D88u, (uint32_t)total);
                mem_w32(eng_va + 0x1D84u, (uint32_t)total);
            }
            mem_w32(eng_va + 0x1D8Cu, (uint32_t)total);
            total++;
        }
        mem_w32(eng_va + 0x1D90u, (uint32_t)total);
    }
    return true;
}

/* 0x10013118: CgameEngine::StartGameSession */
bool decomp_engine_start_game_session(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    mem_w8(eng_va + 0x1D7Cu, 0);
    mem_w32(eng_va + ENG_OFF_PLAY_SUBSTATE, 2u);

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    r->iFogEnabled = 1;
    TFixed fstep = fx_div_recip(0x28000, r->iCamFollowDistZ);
    r->iFogRange = (fstep == 0) ? 1 : fstep;
    r->iFogScale = 0x40000000 / r->iFogRange;

    mem_w32(eng_va + 0x1D78u, 0x28000u);
    engine_set_state(cpu, eng_va, 0);

    mem_w32(eng_va + 0x18E4u, 0u);
    mem_w32(eng_va + ENG_OFF_FRAME_COUNTER, 0u);
    mem_w8(eng_va + ENG_OFF_IN_GAME_ACTIVE, 1);
    mem_w8(eng_va + ENG_OFF_NEED_REDRAW, 1);

    engine_sync_master_volume(cpu, eng_va);

    if (mem_r8(eng_va + 0x09C1u) != 0)
        call_guest_fn(cpu, 0x1000BEE8u, eng_va, eng_va + 0x09C4u, 0, 0);
    else
        call_guest_fn(cpu, 0x10092F0Cu, eng_va + 0x09C4u, eng_va + 0x07B8u, 0, 0);

    mem_w32(eng_va + ENG_OFF_PAUSE_STATE, 7u);
    if (mem_r8(eng_va + 0x0294u) != 0)
        call_guest_fn(cpu, 0x10013298u, eng_va, 0, 0, 0);
    return true;
}

/* 0x10013298: CgameEngine::InitRendererSplashBg */
bool decomp_engine_init_renderer_bg(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    call_guest_fn(cpu, 0x1002C738u, mem_r32(eng_va + ENG_OFF_RENDERER), 0, 0, 0);
    mem_w32(eng_va + 0x8354u, mem_r32(eng_va + 0x835Cu));
    return true;
}

/* 0x100132D4: CgameEngine::NotifyViewReady */
bool decomp_engine_notify_view_ready(Cpu *cpu) {
    uint32_t view_va = mem_r32(cpu->r[0] + ENG_OFF_VIEW);
    call_guest_fn(cpu, 0x10023FC8u, view_va, 0, 0, 0);
    return true;
}

/* 0x100132E4: CgameEngine::ResetSnakesAndView */
bool decomp_engine_reset_snakes_view(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
        call_guest_fn(cpu, 0x10080980u, s_va, i, 0, 0);
    }
    call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    mem_w32(rend_va + 0x178u, 0xFFFFFEB9u); /* -327 */
    return true;
}

/* 0x10013340: CgameEngine::StopLoopAndComms */
bool decomp_engine_stop_loop_comms(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    call_guest_fn(cpu, 0x10092E9Cu, mem_r32(eng_va + ENG_OFF_GAME_LOOP_ACTIVE), 0, 0, 0);
    call_guest_fn(cpu, 0x1000D96Cu, eng_va, 0, 0, 0);
    return true;
}

/* 0x10013360: CgameEngine::ShutdownSession */
bool decomp_engine_shutdown_session(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    uint32_t arena_online = mem_r32(eng_va + ENG_OFF_ARENA_ONLINE);
    call_guest_fn(cpu, mem_r32(mem_r32(arena_online) + 0x2Cu), arena_online, 0, 0, 0);

    uint32_t bt_comm = mem_r32(eng_va + ENG_OFF_BT_COMM);
    if (bt_comm != 0)
        call_guest_fn(cpu, 0x10069290u, bt_comm, 0, 0, 0);

    int32_t state = (int32_t)mem_r32(eng_va + ENG_OFF_STATE);
    bool end_mp = false;
    if (state == 1) {
        uint32_t res = call_guest_fn(cpu, 0x10050638u, mem_r32(eng_va + ENG_OFF_MENU_MGR), 0x45Cu, 0, 0);
        end_mp = ((res & 0xFFu) != 0);
    } else {
        uint8_t mode = mem_r8(eng_va + ENG_OFF_GAME_MODE);
        if (mode != 0 && mode != 1 && (state == 2 || state == 16))
            end_mp = true;
    }
    if (end_mp)
        call_guest_fn(cpu, 0x1000D4E0u, eng_va, 0, 0, 0);

    call_guest_fn(cpu, 0x10012C88u, eng_va, 0, 0, 0);
    return true;
}

/* 0x1001343C: CgameEngine::~CgameEngine */
bool decomp_engine_dtor(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t flags = cpu->r[1];

    mem_w32(eng_va + 0x00u, VTABLE_CGAMEENGINE);
    mem_w32(eng_va + 0x04u, VTABLE_CGAMEENGINE_IFACE04);
    mem_w32(eng_va + 0x08u, VTABLE_CGAMEENGINE_IFACE08);
    mem_w32(eng_va + 0x0Cu, VTABLE_CGAMEENGINE_IFACE0C);
    mem_w32(eng_va + 0x10u, VTABLE_CGAMEENGINE_IFACE10);
    mem_w32(eng_va + 0x14u, VTABLE_CGAMEENGINE_IFACE14);
    mem_w32(eng_va + 0x18u, VTABLE_CGAMEENGINE_IFACE18);

    delete_field_ptr(cpu, eng_va, ENG_OFF_GAME_LOOP_ACTIVE);
    delete_field_ptr(cpu, eng_va, ENG_OFF_ARENA);

    for (uint32_t i = 0; i < 4; i++)
        delete_field_ptr(cpu, eng_va, ENG_OFF_SNAKES + i * 4u);

    delete_field_ptr(cpu, eng_va, 0x834Cu);
    delete_field_ptr(cpu, eng_va, 0x8350u);
    delete_field_ptr(cpu, eng_va, ENG_OFF_HEALTH_BAR);
    delete_field_ptr(cpu, eng_va, ENG_OFF_BOOST_BAR);
    delete_field_ptr(cpu, eng_va, ENG_OFF_COUNTDOWN_TIMER);
    delete_field_ptr(cpu, eng_va, ENG_OFF_FATNUMBERS);
    delete_field_ptr(cpu, eng_va, ENG_OFF_BIGFATNUMBERS);
    delete_field_ptr(cpu, eng_va, ENG_OFF_EVOLVER_EMPTY);
    delete_field_ptr(cpu, eng_va, ENG_OFF_EVOLVER_FULL);
    delete_field_ptr(cpu, eng_va, ENG_OFF_LIFE_SPRITE);
    delete_field_ptr(cpu, eng_va, ENG_OFF_LIFE_SPRITE_COPY);

    engine_free_synth_banners(cpu);

    static const uint32_t kTutOffs[5] = {
        ENG_OFF_TUT_SPRITES_EN, ENG_OFF_TUT_SPRITES_FR, ENG_OFF_TUT_SPRITES_DE,
        ENG_OFF_TUT_SPRITES_ES, ENG_OFF_TUT_SPRITES_IT
    };
    for (int l = 0; l < 5; l++) {
        uint32_t arr = mem_r32(eng_va + kTutOffs[l]);
        if (arr != 0) {
            mem_w32(eng_va + ENG_OFF_CUR_TUT_SPRITES, arr);
            for (int i = 0; i <= 10; i++) {
                uint32_t sp = mem_r32(arr + (uint32_t)(i * 4));
                if (sp != 0) {
                    call_vdtor(cpu, sp, 3u);
                    mem_w32(arr + (uint32_t)(i * 4), 0u);
                }
            }
            guest_free(arr);
            mem_w32(eng_va + ENG_OFF_CUR_TUT_SPRITES, 0u);
        }
    }

    uint32_t pwr_arr = mem_r32(eng_va + ENG_OFF_POWERUP_SPRITES);
    if (pwr_arr != 0) {
        for (int i = 0; i <= 2; i++) {
            uint32_t sp = mem_r32(pwr_arr + (uint32_t)(i * 4));
            if (sp != 0) {
                call_vdtor(cpu, sp, 3u);
                mem_w32(pwr_arr + (uint32_t)(i * 4), 0u);
            }
        }
        guest_free(pwr_arr);
        mem_w32(eng_va + ENG_OFF_POWERUP_SPRITES, 0u);
    }

    delete_field_ptr(cpu, eng_va, 0x8358u);
    delete_field_ptr(cpu, eng_va, 0x835Cu);
    delete_field_ptr(cpu, eng_va, 0x8368u);
    delete_field_ptr(cpu, eng_va, 0x8364u);
    delete_field_ptr(cpu, eng_va, 0x836Cu);
    delete_field_ptr(cpu, eng_va, 0x8360u);
    delete_field_ptr(cpu, eng_va, 0x8370u);
    delete_field_ptr(cpu, eng_va, 0x8374u);
    delete_field_ptr(cpu, eng_va, ENG_OFF_WINDOW_SPRITE);

    uint32_t fset = mem_r32(eng_va + ENG_OFF_FONT_SET);
    for (int i = 0; i <= 3; i++) {
        uint32_t sp = mem_r32(fset + 4u + (uint32_t)(i * 4));
        if (sp != 0) call_vdtor(cpu, sp, 3u);
        mem_w32(fset + 4u + (uint32_t)(i * 4), 0u);
    }
    delete_field_ptr(cpu, eng_va, ENG_OFF_FONT_SET);
    delete_field_ptr(cpu, eng_va, ENG_OFF_MENU_MGR);
    delete_field_ptr(cpu, eng_va, ENG_OFF_MESH_MGR);

    call_guest_fn(cpu, 0x10000C5Cu, mem_r32(eng_va + ENG_OFF_ARENA_ONLINE), 0, 0, 0);
    mem_w32(eng_va + ENG_OFF_ARENA_ONLINE, 0u);

    call_guest_fn(cpu, 0x1000B13Cu, eng_va, 0, 0, 0); /* FreeAudio */
    call_guest_fn(cpu, 0x1006F674u, eng_va, 0, 0, 0); /* CPakManager::UnloadAll */
    call_guest_fn(cpu, 0x10092E7Cu, eng_va + ENG_OFF_RFS, 0, 0, 0); /* RFs::Close */
    delete_field_ptr(cpu, eng_va, ENG_OFF_BT_COMM);

    call_guest_fn(cpu, 0x10092D6Cu, eng_va, flags, 0, 0); /* CBase::~CBase */
    return true;
}

/* 0x10013C38: CgameEngine::TogglePauseState */
bool decomp_engine_toggle_pause(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    mem_w8(eng_va + ENG_OFF_IN_GAME_ACTIVE, 0);
    mem_w8(eng_va + ENG_OFF_NEED_REDRAW, 1);

    uint32_t pstate = mem_r32(eng_va + ENG_OFF_PAUSE_STATE);
    switch (pstate) {
        case 0:  mem_w32(eng_va + ENG_OFF_PAUSE_STATE, 6u); break;
        case 6:  mem_w32(eng_va + ENG_OFF_PAUSE_STATE, 7u); break;
        case 7:  mem_w32(eng_va + ENG_OFF_PAUSE_STATE, 10u); break;
        case 10: mem_w32(eng_va + ENG_OFF_PAUSE_STATE, 0u); break;
        default: break;
    }
    return true;
}

/* 0x10013CF0: CgameEngine::HandleKeyEvent */
bool decomp_engine_handle_key(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t key = cpu->r[1] & 0xFFFFu;
    uint32_t pressed = cpu->r[2];

    uint32_t view_va = mem_r32(eng_va + ENG_OFF_VIEW);
    if (mem_r8(view_va + 0xDCu) != 0) {
        cpu->r[0] = 1u;
        return true;
    }

    uint32_t mapped = call_guest_fn(cpu, 0x10020088u, eng_va, key, 0, 0);
    if (mapped != 0)
        mem_w8(eng_va + 0x1D18u + mapped, (uint8_t)pressed);

    int32_t state = (int32_t)mem_r32(eng_va + ENG_OFF_STATE);
    switch (state) {
        case 1: {
            uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
            cpu->r[0] = call_guest_fn(cpu, 0x10050800u, menu_mgr, key, pressed, 0u);
            return true;
        }
        case 2: {
            if (key == 0xA4u || key == 0xA5u) {
                if (pressed != 0)
                    call_guest_fn(cpu, 0x1002145Cu, eng_va, 0, 0, 0);
                break;
            }
            uint8_t mode = mem_r8(eng_va + ENG_OFF_GAME_MODE);
            bool mp_queue = (mode != 0 && mode != 1 && (int32_t)mem_r32(eng_va + ENG_OFF_PREV_STATE) != 0x11);
            if (!mp_queue && g_cfg.ctrl_steer_mode != 0 &&
                (key == 0x0Eu || key == 0x0Fu || key == 0x10u || key == 0x11u)) {
                int32_t dir4 = (key == 0x0Eu) ? 0 : (key == 0x0Fu) ? 1 : (key == 0x10u) ? 2 : 3;
                uint32_t p_idx = mem_r32(eng_va + 0x17A4u);
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + p_idx * 4u);
                if (s_va != 0) {
                    snake_handle_4way_key(cpu, GUEST_PTR(CSnake, s_va), dir4, (uint8_t)pressed);
                }
                break;
            }
            int32_t btn = (int32_t)call_guest_fn(cpu, 0x10020468u, eng_va, key, 0, 0);
            if (btn == -1) break;
            if (btn == 8) {
                if (pressed != 0)
                    decomp_engine_toggle_pause(cpu);
                break;
            }
            if (mp_queue && btn <= 7) {
                engine_mp_on_local_key(cpu, eng_va, (uint32_t)btn, pressed);
            } else {
                uint32_t p_idx = mem_r32(eng_va + 0x17A4u);
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + p_idx * 4u);
                call_guest_fn(cpu, 0x1008264Cu, s_va, (uint32_t)btn, pressed, 0);
            }
            break;
        }
        case 13: {
            if (key == 0xA4u || key == 0xA5u || key == 0x35u || key == 0x37u || key == 0xA7u) {
                if (pressed != 0 && mem_r32(eng_va + 0x18E8u) == 1u)
                    mem_w32(eng_va + 0x18E8u, 2u);
            }
            break;
        }
        case 18: {
            if ((key == 0x37u || key == 0xA5u) && pressed != 0) {
                uint32_t menu_mgr = mem_r32(eng_va + ENG_OFF_MENU_MGR);
                call_guest_fn(cpu, 0x100503D0u, menu_mgr, 1u, 0, 0);
                uint32_t p0 = call_guest_fn(cpu, 0x100501E8u, menu_mgr, 0x3E8u, 0, 0);
                call_guest_fn(cpu, 0x100500B8u, menu_mgr, p0, 0u, 0);
                uint32_t p1 = call_guest_fn(cpu, 0x100501E8u, menu_mgr, 0x3EAu, 0, 0);
                call_guest_fn(cpu, 0x100500B8u, menu_mgr, p1, 0u, 0);
                call_guest_fn(cpu, 0x10052788u, p1, 0, 0, 0);
            }
            break;
        }
        case 19: {
            if (pressed != 0 && mem_r32(eng_va + 0x18E8u) != 2u) {
                mem_w32(eng_va + 0x18E4u, 0u);
                mem_w32(eng_va + 0x18E8u, 2u);
            }
            break;
        }
        case 21:
        case 22:
            break;
        default: {
            if (key == 0xA4u || key == 0x35u || key == 0xA7u) {
                if (pressed != 0)
                    mem_w8(eng_va + 0x18B84u, 1);
            } else if (key == 0xA5u) {
                if (pressed != 0)
                    call_guest_fn(cpu, 0x1002145Cu, eng_va, 0, 0, 0);
            }
            break;
        }
    }

    cpu->r[0] = 1u;
    return true;
}

/* 0x10014020: CgameEngine::ResumeFromMenu */
bool decomp_engine_resume_from_menu(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    call_guest_fn(cpu, 0x100503D0u, mem_r32(eng_va + ENG_OFF_MENU_MGR), 0u, 0, 0);

    int32_t prev = (int32_t)mem_r32(eng_va + ENG_OFF_PREV_STATE);
    if (prev == 2) {
        engine_set_state(cpu, eng_va, 2);
        call_guest_fn(cpu, 0x10039AECu, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER),
                      mem_r32(eng_va + 0x18B90u), 0, 0);
    }
    if (prev == 2 || prev == 3 || prev == 4 || prev == 5 || prev == 6 || prev == 13 || prev == 15) {
        uint32_t lvl_idx = mem_r32(eng_va + 0x1D94u);
        int32_t lvl_flag = (int32_t)mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + lvl_idx * 4u);
        engine_play_level_groove(eng_va, lvl_flag + 1);
    }

    uint32_t local_idx = mem_r32(eng_va + 0x17A8u);
    uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + local_idx * 4u);
    call_guest_fn(cpu, 0x10089A30u, s_va, 0, 0, 0);
    mem_w32(eng_va + ENG_OFF_STATE, (uint32_t)prev);
    return true;
}

/* 0x10014114: CgameEngine::SetState */
bool decomp_engine_set_state(Cpu *cpu) {
    engine_set_state(cpu, cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}
