/*
 * Clean-room C decompilation of CgameEngine::DrawFrame (0x10017730).
 * Module 10C-4B: Master per-state frame renderer (24 game states, 5,039 ARM insns).
 */
#include "engine.h"
#include "camera3d.h"
#include "math3d.h"
#include "sprite_loc.h"
#include "bix_hud.h"
#include "../runtime/mem.h"
#include "../runtime/interp.h"
#include "../renderer/gl_renderer.h"
#include <math.h>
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

static inline uint32_t call_guest_fn_stack(Cpu *cpu, uint32_t addr,
                                           uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3,
                                           const uint32_t *stk, int nstk) {
    uint32_t s[16];
    memcpy(s, cpu->r, sizeof(s));
    uint32_t sp = cpu->r[13] - (uint32_t)(nstk * 4);
    for (int i = 0; i < nstk; i++)
        mem_w32(sp + (uint32_t)(i * 4), stk[i]);
    cpu->r[13] = sp;
    cpu->r[0] = a0; cpu->r[1] = a1; cpu->r[2] = a2; cpu->r[3] = a3;
    cpu->r[14] = 0xDEAD0000u;
    recomp_call(cpu, addr);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, s, sizeof(s));
    return ret;
}

static inline uint32_t get_loc_mgr(uint32_t eng_va) {
    return mem_r32(mem_r32(eng_va + ENG_OFF_MENU_MGR) + 0x28Cu);
}

static inline uint32_t get_vec_font(uint32_t eng_va) {
    return mem_r32(mem_r32(eng_va + ENG_OFF_MENU_MGR) + 0x284u);
}

static inline uint32_t loc_get(Cpu *cpu, uint32_t loc_va, uint32_t id) {
    return call_guest_fn(cpu, 0x1008D7F4u, loc_va, id, 0, 0);
}

static inline uint32_t arena_lang_slot(uint32_t eng_va) {
    uint32_t lang = mem_r32(eng_va + ENG_OFF_LANG_ID);
    return (lang >= 1u && lang <= 5u) ? lang : 0u;
}

static inline uint32_t fade_gray(uint32_t n) {
    n &= 0xFu;
    return (n << 8) | (n << 4) | n;
}

static inline void submit_text_des(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                                   uint32_t des_va, uint32_t color, int32_t w, int32_t h,
                                   int32_t align, int32_t flag, int32_t scroll) {
    uint32_t stk[6] = { color, (uint32_t)w, (uint32_t)h, (uint32_t)align, (uint32_t)flag, (uint32_t)scroll };
    call_guest_fn_stack(cpu, 0x10038934u, rend_va, (uint32_t)x, (uint32_t)y, des_va, stk, 6);
}

static inline void submit_text_cstr(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                                    uint32_t cstr_va, uint32_t color, int32_t w, int32_t h,
                                    int32_t align, int32_t flag, int32_t scroll) {
    uint32_t stk[6] = { color, (uint32_t)w, (uint32_t)h, (uint32_t)align, (uint32_t)flag, (uint32_t)scroll };
    call_guest_fn_stack(cpu, 0x100388D8u, rend_va, (uint32_t)x, (uint32_t)y, cstr_va, stk, 6);
}

static inline void submit_sprite(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                                 uint32_t spr_va, uint32_t tint, uint32_t frame, uint32_t alpha) {
    uint32_t stk[3] = { tint, frame, alpha };
    call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)x, (uint32_t)y, spr_va, stk, 3);
}

static inline void submit_sprite_cropped(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                                         TFixed crop_fp, uint32_t spr_va,
                                         uint32_t tint, uint32_t frame, uint32_t alpha) {
    uint32_t stk[4] = { spr_va, tint, frame, alpha };
    call_guest_fn_stack(cpu, 0x10038A70u, rend_va, (uint32_t)x, (uint32_t)y, (uint32_t)crop_fp, stk, 4);
}

static inline void draw_vec_string(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                                   TFixed scale, uint32_t font_va, uint32_t cstr_va,
                                   uint32_t color, uint32_t flag) {
    uint32_t stk[4] = { font_va, cstr_va, color, flag };
    call_guest_fn_stack(cpu, 0x10038508u, rend_va, (uint32_t)x, (uint32_t)y, (uint32_t)scale, stk, 4);
}

static inline void draw_vec_number(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                                   TFixed scale, uint32_t font_va, uint32_t value,
                                   uint32_t digits, uint32_t color, uint32_t flag) {
    uint32_t stk[5] = { font_va, value, digits, color, flag };
    call_guest_fn_stack(cpu, 0x10038700u, rend_va, (uint32_t)x, (uint32_t)y, (uint32_t)scale, stk, 5);
}

static inline void submit_sprite_number(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                                        uint32_t spr_va, int32_t val, int32_t digits,
                                        uint32_t color, uint32_t flag) {
    uint32_t stk[4] = { (uint32_t)val, (uint32_t)digits, color, flag };
    call_guest_fn_stack(cpu, 0x10038C98u, rend_va, (uint32_t)x, (uint32_t)y, spr_va, stk, 4);
}

/* Format unsigned decimal integer into UTF-16LE buffer on guest stack and format via loc_format1_l */
static uint32_t format_level_header(Cpu *cpu, uint32_t loc_va, uint32_t level_num) {
    uint32_t saved_sp = cpu->r[13];
    uint32_t buf_va = saved_sp - 48u;  /* 32 bytes for uint16_t[16], 16 bytes for TPtrC16 */
    uint32_t ptrc_va = buf_va + 32u;
    cpu->r[13] = buf_va;

    memset(mem_ptr(buf_va), 0, 32);
    uint32_t digits = 0;
    uint32_t tmp = level_num;
    while (tmp != 0) {
        tmp /= 10u;
        digits++;
    }
    if (digits <= 16u && level_num != 0) {
        uint32_t pos = digits;
        uint32_t v = level_num;
        while (v != 0) {
            pos--;
            mem_w16(buf_va + pos * 2u, (uint16_t)((v % 10u) + '0'));
            v /= 10u;
        }
    }
    /* TPtrC16::TPtrC16(const TUint16*) */
    call_guest_fn(cpu, 0x1009312Cu, ptrc_va, buf_va, 0, 0);
    uint32_t res = call_guest_fn(cpu, 0x1008D81Cu, loc_va, 0x5DED8284u, ptrc_va, 0);
    cpu->r[13] = saved_sp;
    return res;
}

static inline uint32_t get_cur_level_display_num(uint32_t eng_va) {
    uint32_t idx = mem_r32(eng_va + 0x1D94u);
    return mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + idx * 4u) + 1u;
}

static inline void set_timer_sprite_frame(uint32_t eng_va, int32_t frame) {
    uint32_t spr = mem_r32(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 4u);
    int32_t max_frames = (int32_t)mem_r32(spr + 0x18u);
    if (frame < 0) frame = 0;
    else if (frame >= max_frames) frame = max_frames - 1;
    mem_w32(spr + 0x28u, (uint32_t)frame);
}

/* ================= Static Data Tables ================= */

/* Life icon X coordinates for 1, 2, 3, and 4+ lives (0x10097BD4..0x10097C03) */
static const int32_t LIFE_ICON_X[5][3] = {
    {  0,   0,   0 },   /* 0 (unused directly) */
    { 88,   0,   0 },   /* 1 life */
    { 44, 132,   0 },   /* 2 lives */
    { 31,  88, 145 },   /* 3 lives */
    { 71, 102, 114 },   /* 4+ lives: [0]=icon, [1]="x", [2]=count */
};

/* Campaign progress arrow geometry indices (0x100977FC, 0x1009783C) */
static const uint32_t PROG_EDGE_INDICES[16] = {
    0, 1, 0, 2, 1, 3, 2, 4, 3, 5, 4, 6, 5, 7, 6, 7
};

static const uint32_t PROG_TRI_INDICES[18] = {
    0, 1, 2, 1, 3, 2, 3, 4, 2, 3, 5, 4, 5, 6, 4, 5, 7, 6
};

/* Scrolling credits table: 71 (loc_id, align) entries (0x10097884) */
static const struct {
    uint32_t loc_id;
    int32_t  align;
} CREDITS_TABLE[71] = {
    { 0x5DED8296u, 1 }, { 0x5DED8202u, 1 }, { 0x5DED8202u, 1 }, { 0x5DED8297u, 1 },
    { 0x5DED82A7u, 2 }, { 0x5DED8202u, 1 }, { 0x5DED8202u, 1 }, { 0x5DED8298u, 1 },
    { 0x5DED82A8u, 2 }, { 0x5DED8202u, 1 }, { 0x5DED8202u, 1 }, { 0x5DED8299u, 1 },
    { 0x5DED82A9u, 2 }, { 0x5DED82ACu, 2 }, { 0x5DED82AAu, 2 }, { 0x5DED82ABu, 2 },
    { 0x5DED82C0u, 2 }, { 0x5DED82AFu, 2 }, { 0x5DED82ADu, 2 }, { 0x5DED82AEu, 2 },
    { 0x5DED82B0u, 2 }, { 0x5DED82B3u, 2 }, { 0x5DED82B1u, 2 }, { 0x5DED82B2u, 2 },
    { 0x5DED8202u, 1 }, { 0x5DED8202u, 1 }, { 0x5DED829Au, 1 }, { 0x5DED829Bu, 1 },
    { 0x5DED82B4u, 2 }, { 0x5DED82B5u, 2 }, { 0x5DED82C3u, 2 }, { 0x5DED82CAu, 2 },
    { 0x5DED8202u, 2 }, { 0x5DED829Cu, 1 }, { 0x5DED829Du, 1 }, { 0x5DED8202u, 1 },
    { 0x5DED829Eu, 1 }, { 0x5DED82B6u, 2 }, { 0x5DED8202u, 1 }, { 0x5DED829Fu, 1 },
    { 0x5DED82B7u, 2 }, { 0x5DED8202u, 1 }, { 0x5DED82A0u, 1 }, { 0x5DED82C4u, 2 },
    { 0x5DED82B8u, 2 }, { 0x5DED82B9u, 2 }, { 0x5DED82BAu, 2 }, { 0x5DED82C1u, 2 },
    { 0x5DED82C5u, 2 }, { 0x5DED82C2u, 2 }, { 0x5DED82BBu, 2 }, { 0x5DED8202u, 1 },
    { 0x5DED82A1u, 1 }, { 0x5DED82C6u, 2 }, { 0x5DED82BCu, 2 }, { 0x5DED82BDu, 2 },
    { 0x5DED82BEu, 2 }, { 0x5DED8202u, 1 }, { 0x5DED8202u, 1 }, { 0x5DED82A2u, 1 },
    { 0x5DED82A3u, 1 }, { 0x5DED8202u, 1 }, { 0x5DED82BFu, 2 }, { 0x5DED8202u, 1 },
    { 0x5DED82A4u, 1 }, { 0x5DED82A5u, 1 }, { 0x5DED82A6u, 1 }, { 0x5DED8202u, 1 },
    { 0x5DED82C7u, 2 }, { 0x5DED82C8u, 2 }, { 0x5DED82C9u, 2 },
};

/* ================= Per-State Draw Helpers ================= */

/* Helper: draw life icon with white-fade animation during [t_start+1 .. t_end] */
static void draw_life_icon_faded(Cpu *cpu, uint32_t eng_va, int32_t x,
                                 int32_t t, int32_t t_end) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t life_spr = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE);
    if (t <= t_end) {
        uint32_t copy_spr = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE_COPY);
        call_guest_fn(cpu, 0x1008CC80u, copy_spr, 0, 0, 0);
        call_guest_fn(cpu, 0x1008BBC0u, copy_spr, life_spr, 0, 0);
        mem_w8(copy_spr + 0x2Eu, 0);
        mem_w8(copy_spr + 0x2Du, 0);
        mem_w32(copy_spr + 0x34u, 0);
        mem_w32(copy_spr + 0x30u, 0);
        uint32_t lut = mem_r32(rend_va + 0x26Cu);
        uint32_t step = (uint32_t)(((t_end + 1 - t) << 1) - 1);
        call_guest_fn(cpu, 0x1008D33Cu, copy_spr, lut, step, 0);
        submit_sprite(cpu, rend_va, x, 0xAC, copy_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    } else {
        submit_sprite(cpu, rend_va, x, 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    }
}

/* States 0 & 21: Boot / Splash screen */
static void draw_state_splash(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0, 0, 0);

    uint32_t state  = mem_r32(eng_va + ENG_OFF_STATE);
    uint32_t sub    = mem_r32(eng_va + 0x18E8u);
    uint32_t canvas = mem_r32(eng_va + 0x834Cu);

    if (gl_full_aspect_active() && state == 0u && sub >= 25u) {
        /* Snakes title splash: keep logo centered, anchor "ONLY ON N-GAGE" ribbon to top-right */
        uint32_t logo   = mem_r32(eng_va + 0x8354u);
        uint32_t corner = mem_r32(eng_va + 0x8370u);
        submit_sprite(cpu, rend_va, 0x58, 0x67, logo,
                      0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        if (corner != 0) {
            float pl, pr, pt, pb;
            gl_renderer_get_proj_x(&pl, &pr);
            gl_renderer_get_proj_y(&pt, &pb);
            int32_t cw = (int32_t)mem_r32(corner + 0x1Cu);
            int32_t ch = (int32_t)mem_r32(corner + 0x20u);
            int32_t cx = (int32_t)ceilf(pr) - (cw >> 1);
            int32_t cy = (int32_t)floorf(pt) + (ch >> 1);
            submit_sprite(cpu, rend_va, cx, cy, corner,
                          0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        }
    } else {
        if (gl_full_aspect_active() && canvas != 0) {
            /* Extend uniform solid splash backdrop color (e.g. iomo blue 0x05C) edge-to-edge */
            uint32_t frms = mem_r32(canvas + 0x0Cu);
            int32_t  w    = (int32_t)mem_r32(canvas + 0x1Cu);
            int32_t  h    = (int32_t)mem_r32(canvas + 0x20u);
            if (frms != 0 && w > 1 && h > 1) {
                uint32_t pix = mem_r32(frms);
                if (pix != 0) {
                    uint16_t c0 = mem_r16(pix) & 0x0FFFu;
                    uint16_t c1 = mem_r16(pix + (uint32_t)(w - 1) * 2u) & 0x0FFFu;
                    uint16_t c2 = mem_r16(pix + (uint32_t)((h - 1) * w) * 2u) & 0x0FFFu;
                    uint16_t c3 = mem_r16(pix + (uint32_t)(h * w - 1) * 2u) & 0x0FFFu;
                    if (c0 != 0 && c0 == c1 && c0 == c2 && c0 == c3) {
                        gl_renderer_set_clear_override(true,
                                                       (float)((c0 >> 8) & 0xFu) / 15.0f,
                                                       (float)((c0 >> 4) & 0xFu) / 15.0f,
                                                       (float)(c0 & 0xFu) / 15.0f);
                    }
                }
            }
        }
        submit_sprite(cpu, rend_va, 0x58, 0x67, canvas,
                      0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    }

    if (sub - 7u <= 5u) {
        uint32_t des = loc_get(cpu, get_loc_mgr(eng_va), 0x5DED82E3u);
        submit_text_des(cpu, rend_va, 0, 0x3F, des, 0xFAAAu, 0xB0, 0x14, 0, 0, 0);
    }
    sub = mem_r32(eng_va + 0x18E8u);
    if (sub - 13u <= 5u) {
        uint32_t des = loc_get(cpu, get_loc_mgr(eng_va), 0x5DED82E4u);
        submit_text_des(cpu, rend_va, 0, 0x25, des, 0xFAAAu, 0xB0, 0x14, 0, 0, 0);
    }
}

/* State 13: Level Select / Arena Preview */
static void draw_state_arena_preview(Cpu *cpu, uint32_t eng_va) {
    if (mem_r32(eng_va + 0x18E8u) == 0) return;

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);

    r->iFogEnabled = 1;
    mem_w8(arena_va + 0x12FF8u, 0);

    TVector4 light = { 0x800, -0x1000, 0xC00, FX_ONE };
    r->iLightDir = light;
    TFixed len = math_fixed_sqrt(vec3_dot(&r->iLightDir, &r->iLightDir));
    if (len != 0) vec3_div_eq(&r->iLightDir, len);

    mem_w32(arena_va + 8u, 1u);
    call_guest_fn(cpu, 0x1003F08Cu, arena_va, rend_va, 0, 0);

    uint32_t lslot = arena_lang_slot(eng_va);
    int32_t y = 5;
    for (int32_t i = 0; i <= 8; i++) {
        uint32_t base = mem_r32(eng_va + ENG_OFF_ARENA) + 0xF9F8u + (uint32_t)(i * 0x600);
        if (base != 0) {
            submit_text_cstr(cpu, rend_va, 0, y, base + (lslot << 8),
                             0x0FFFu, 0xB0, 0x14, 0, 0, 0);
            y += 15;
        }
    }
    call_guest_fn(cpu, 0x1002198Cu, eng_va, 0, 0, 0);
    call_guest_fn(cpu, 0x10021680u, eng_va, 0, 0, 0);
}

/* State 14: Tutorial Level Intro */
static void draw_state_tutorial_intro(Cpu *cpu, uint32_t eng_va) {
    uint32_t sub = mem_r32(eng_va + 0x18E8u);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);

    if (sub == 1u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        uint32_t loc_va = get_loc_mgr(eng_va);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        uint32_t fade = fade_gray((uint32_t)t);

        if (t > 15) {
            uint32_t s1 = loc_get(cpu, loc_va, 0x5DED8285u);
            uint32_t s2 = loc_get(cpu, loc_va, 0x5DED8286u);
            uint32_t col = (t <= 31) ? fade : 0x0FFFu;
            submit_text_des(cpu, rend_va, 0, 0x1C, s1, col, 0xB0, 0x14, 2, 0, 0);
            submit_text_des(cpu, rend_va, 0, 0x30, s2, col, 0xB0, 0x14, 2, 0, 0);
        }
        if (t > 31) {
            int32_t par = (int32_t)mem_r32(arena_va + 0x2DCu);
            int32_t val = par;
            if (t <= 63) val = ((t - 48) * val) >> 5;
            int32_t step = (int32_t)((uint32_t)par >> 3);
            int32_t frame = 8 - ((step != 0) ? (val / step) : 0);
            set_timer_sprite_frame(eng_va, frame);

            uint32_t spr = mem_r32(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 4u);
            uint32_t font = get_vec_font(eng_va);
            uint32_t s3 = loc_get(cpu, loc_va, 0x5DED8289u);
            if (t <= 47) {
                submit_sprite(cpu, rend_va, 0x2F, 0x72, spr, 0xFFFFFFFFu, 0xFFFFFFFFu, fade);
                draw_vec_number(cpu, rend_va, 0x46, 0x72, 0x2000, font, (uint32_t)val, 3, fade, 0);
                submit_text_des(cpu, rend_va, 0, 0x82, s3, fade, 0xB0, 0x14, 0, 0, 0);
            } else {
                submit_sprite(cpu, rend_va, 0x2F, 0x72, spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
                draw_vec_number(cpu, rend_va, 0x46, 0x72, 0x2000, font, (uint32_t)val, 3, 0x0FFFu, 0);
                submit_text_des(cpu, rend_va, 0, 0x82, s3, 0x0FFFu, 0xB0, 0x14, 0, 0, 0);
            }
        }
    } else if (sub == 2u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        uint32_t loc_va = get_loc_mgr(eng_va);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        uint32_t fade_out = fade_gray((uint32_t)(t ^ 0xF));
        uint32_t spr = mem_r32(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 4u);

        if (t <= 15) {
            uint32_t s1 = loc_get(cpu, loc_va, 0x5DED8285u);
            submit_text_des(cpu, rend_va, 0, 0x1C, s1, fade_out, 0xB0, 0x14, 2, 0, 0);
            uint32_t s2 = loc_get(cpu, loc_va, 0x5DED8286u);
            submit_text_des(cpu, rend_va, 0, 0x30, s2, fade_out, 0xB0, 0x14, 2, 0, 0);
            draw_vec_number(cpu, rend_va, 0x46, 0x72, 0x2000, get_vec_font(eng_va),
                            mem_r32(arena_va + 0x2DCu), 3, fade_out, 0);
            uint32_t s3 = loc_get(cpu, loc_va, 0x5DED8289u);
            submit_text_des(cpu, rend_va, 0, 0x82, s3, fade_out, 0xB0, 0x14, 0, 0, 0);
            submit_sprite(cpu, rend_va, 0x2F, 0x72, spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        } else {
            int32_t d = t - 16;
            int32_t ws = gl_widescreen_hud_shift();
            int32_t yb = gl_portrait_hud_bot_shift();
            int32_t sx = 0x2F + ((d * (-44 - ws)) >> 4);
            int32_t sy = 0x72 + ((d * (0x44 + yb)) >> 4);
            submit_sprite(cpu, rend_va, sx, sy, spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        }
    }
}

/* State 5: Normal Level Intro */
static void draw_state_level_intro(Cpu *cpu, uint32_t eng_va) {
    uint32_t sub = mem_r32(eng_va + 0x18E8u);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);

    if (sub == 1u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        uint32_t loc_va = get_loc_mgr(eng_va);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        uint32_t n = (uint32_t)(t & 0xF);
        uint32_t fade = fade_gray(n);

        if (t > 15) {
            uint32_t hdr = format_level_header(cpu, loc_va, get_cur_level_display_num(eng_va));
            uint32_t col = (t <= 31) ? fade : 0x0FFFu;
            submit_text_des(cpu, rend_va, 0, 4, hdr, col, 0xB0, 0x14, 0, 0, 0);
            uint32_t name_va = arena_va + 0xF3F8u + (arena_lang_slot(eng_va) << 8);
            submit_text_cstr(cpu, rend_va, 0, 0x1B, name_va, col, 0xB0, 0x14, 1, 0, 0);
        }

        if (t > 31) {
            uint32_t s_tgt = loc_get(cpu, loc_va, 0x5DED8287u);
            uint32_t col = (t <= 47) ? fade : 0x0FFFu;
            submit_text_des(cpu, rend_va, 0, 0x34, s_tgt, col, 0xB0, 0x14, 0, 0, 0);

            int32_t target = (int32_t)mem_r32(arena_va + 0x2D8u);
            int32_t cur = target;
            if (t <= 63) cur = ((t - 32) * cur) >> 5;
            int32_t den = target;
            int32_t shift = 0;
            while (den > 0x2000) {
                shift++;
                den >>= 1;
            }
            TFixed frac = fx_div(cur << 12, den << 12) >> shift;
            uint32_t sp_alpha = (t <= 47) ? n : 0xFFFFFFFFu;
            submit_sprite(cpu, rend_va, 0x2A, 0x48, mem_r32(eng_va + ENG_OFF_EVOLVER_EMPTY),
                          0xFFFFFFFFu, 0xFFFFFFFFu, sp_alpha);
            submit_sprite_cropped(cpu, rend_va, 0x2A, 0x48, frac,
                                  mem_r32(eng_va + ENG_OFF_EVOLVER_FULL),
                                  0xFFFFFFFFu, 0xFFFFFFFFu, sp_alpha);

            uint32_t s_sub = loc_get(cpu, loc_va, 0x5DED8288u);
            submit_text_des(cpu, rend_va, 0, 0x4A, s_sub, col, 0xB0, 0x14, 0, 0, 0);
        }

        if (t > 47) {
            int32_t par = (int32_t)mem_r32(arena_va + 0x2DCu);
            int32_t val = par;
            if (t <= 79) val = ((t - 48) * val) >> 5;
            int32_t step = (int32_t)((uint32_t)par >> 3);
            int32_t frame = 8 - ((step != 0) ? (val / step) : 0);
            set_timer_sprite_frame(eng_va, frame);

            uint32_t spr = mem_r32(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 4u);
            uint32_t font = get_vec_font(eng_va);
            uint32_t s_time = loc_get(cpu, loc_va, 0x5DED8289u);
            if (t <= 63) {
                submit_sprite(cpu, rend_va, 0x2F, 0x72, spr, 0xFFFFFFFFu, 0xFFFFFFFFu, fade);
                draw_vec_number(cpu, rend_va, 0x46, 0x72, 0x2000, font, (uint32_t)val, 3, fade, 0);
                submit_text_des(cpu, rend_va, 0, 0x82, s_time, fade, 0xB0, 0x14, 0, 0, 0);
            } else {
                submit_sprite(cpu, rend_va, 0x2F, 0x72, spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
                draw_vec_number(cpu, rend_va, 0x46, 0x72, 0x2000, font, (uint32_t)val, 3, 0x0FFFu, 0);
                submit_text_des(cpu, rend_va, 0, 0x82, s_time, 0x0FFFu, 0xB0, 0x14, 0, 0, 0);
            }
        }

        if (t > 63) {
            uint32_t lives = mem_r32(eng_va + 0x838Cu);
            if (lives != 0) {
                const int32_t *pos = (lives <= 3u) ? LIFE_ICON_X[lives] : LIFE_ICON_X[4];
                switch (lives) {
                case 3:
                    if (t > 79) draw_life_icon_faded(cpu, eng_va, pos[2], t, 87);
                    /* fallthrough */
                case 2:
                    if (t > 71) draw_life_icon_faded(cpu, eng_va, pos[1], t, 79);
                    /* fallthrough */
                case 1:
                    if (t > 63) draw_life_icon_faded(cpu, eng_va, pos[0], t, 71);
                    break;
                default:
                    if (t <= 71) {
                        draw_life_icon_faded(cpu, eng_va, pos[0], t, 71);
                    } else {
                        submit_sprite(cpu, rend_va, pos[0], 0xAC, mem_r32(eng_va + ENG_OFF_LIFE_SPRITE),
                                      0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
                        uint32_t disp = (t <= 79) ? ((lives * (uint32_t)((t - 72) << 1)) >> 4) : lives;
                        uint32_t font = get_vec_font(eng_va);
                        draw_vec_string(cpu, rend_va, pos[1], 0xA7, 0x1000, font, 0x100977F8u, 0xFFFFu, 0);
                        draw_vec_number(cpu, rend_va, pos[2], 0xA2, 0x2000, font, disp, 0, 0xFFFFu, 0);
                    }
                    break;
                }
            }
        }
    } else if (sub == 2u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        uint32_t loc_va = get_loc_mgr(eng_va);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        uint32_t fade_out = fade_gray((uint32_t)(t ^ 0xF));
        uint32_t timer_spr = mem_r32(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 4u);

        if (t <= 15) {
            uint32_t name_va = arena_va + 0xF3F8u + (arena_lang_slot(eng_va) << 8);
            submit_text_cstr(cpu, rend_va, 0, 0x1B, name_va, fade_out, 0xB0, 0x14, 1, 0, 0);
            uint32_t hdr = format_level_header(cpu, loc_va, get_cur_level_display_num(eng_va));
            submit_text_des(cpu, rend_va, 0, 4, hdr, fade_out, 0xB0, 0x14, 0, 0, 0);
            submit_text_des(cpu, rend_va, 0, 0x34, loc_get(cpu, loc_va, 0x5DED8287u),
                            fade_out, 0xB0, 0x14, 0, 0, 0);
            submit_text_des(cpu, rend_va, 0, 0x4A, loc_get(cpu, loc_va, 0x5DED8288u),
                            fade_out, 0xB0, 0x14, 0, 0, 0);
            draw_vec_number(cpu, rend_va, 0x46, 0x72, 0x2000, get_vec_font(eng_va),
                            mem_r32(arena_va + 0x2DCu), 3, fade_out, 0);
            submit_text_des(cpu, rend_va, 0, 0x82, loc_get(cpu, loc_va, 0x5DED8289u),
                            fade_out, 0xB0, 0x14, 0, 0, 0);

            submit_sprite(cpu, rend_va, 0x2F, 0x72, timer_spr, 0xFFFFFFFFu, 0, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, 0x2A, 0x48, mem_r32(eng_va + ENG_OFF_EVOLVER_EMPTY),
                          0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, 0x2A, 0x48, mem_r32(eng_va + ENG_OFF_EVOLVER_FULL),
                          0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);

            uint32_t lives = mem_r32(eng_va + 0x838Cu);
            if (lives >= 1u && lives <= 3u) {
                const int32_t *pos = LIFE_ICON_X[lives];
                uint32_t life_spr = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE);
                switch (lives) {
                case 3: submit_sprite(cpu, rend_va, pos[2], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, fade_out); /* fallthrough */
                case 2: submit_sprite(cpu, rend_va, pos[1], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, fade_out); /* fallthrough */
                case 1: submit_sprite(cpu, rend_va, pos[0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, fade_out); break;
                }
            }
        } else {
            int32_t d = t - 16;
            int32_t ws = gl_widescreen_hud_shift();
            int32_t yt = gl_portrait_hud_top_shift();
            int32_t yb = gl_portrait_hud_bot_shift();
            int32_t sx = 0x2F + ((d * (-44 - ws)) >> 4);
            int32_t sy = 0x72 + ((d * (0x44 + yb)) >> 4);
            submit_sprite(cpu, rend_va, sx, sy, timer_spr, 0xFFFFFFFFu, 0, 0xFFFFFFFFu);

            int32_t by = 0x48 + ((d * (-55 + yt)) >> 4);
            submit_sprite(cpu, rend_va, 0x2A, by, mem_r32(eng_va + ENG_OFF_EVOLVER_EMPTY),
                          0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, 0x2A, by, mem_r32(eng_va + ENG_OFF_EVOLVER_FULL),
                          0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);

            uint32_t fade_in = (~fade_out) & 0xFFFu;
            call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-1000, 0, 0);
            submit_sprite(cpu, rend_va, 0x80 + ws, 0xBE + yb,
                          mem_r32(mem_r32(eng_va + ENG_OFF_HEALTH_BAR) + 0x20u),
                          0xFFFFFFFFu, 0, fade_in);
            submit_sprite(cpu, rend_va, 0x7D + ws, 0xBA + yb,
                          mem_r32(mem_r32(eng_va + ENG_OFF_BOOST_BAR) + 0x20u),
                          0xFFFFFFFFu, 0, fade_in);
        }
    }
}

/* State 8: MP Level Intro */
static void draw_state_mp_level_intro(Cpu *cpu, uint32_t eng_va) {
    uint32_t sub = mem_r32(eng_va + 0x18E8u);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);

    if (sub == 1u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        if (t > 15) {
            uint32_t col = (t <= 31) ? fade_gray((uint32_t)t) : 0x0FFFu;
            uint32_t hdr = format_level_header(cpu, get_loc_mgr(eng_va), get_cur_level_display_num(eng_va));
            submit_text_des(cpu, rend_va, 0, 4, hdr, col, 0xB0, 0x14, 0, 0, 0);
            uint32_t name_va = arena_va + 0xF3F8u + (arena_lang_slot(eng_va) << 8);
            submit_text_cstr(cpu, rend_va, 0, 0x1B, name_va, col, 0xB0, 0x14, 1, 0, 0);
        }
    } else if (sub == 2u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        if (t <= 15) {
            uint32_t fade_out = fade_gray((uint32_t)(t ^ 0xF));
            uint32_t name_va = arena_va + 0xF3F8u + (arena_lang_slot(eng_va) << 8);
            submit_text_cstr(cpu, rend_va, 0, 0x1B, name_va, fade_out, 0xB0, 0x14, 1, 0, 0);
            uint32_t hdr = format_level_header(cpu, get_loc_mgr(eng_va), get_cur_level_display_num(eng_va));
            submit_text_des(cpu, rend_va, 0, 4, hdr, fade_out, 0xB0, 0x14, 0, 0, 0);
        }
    }
}

/* State 9: Story / Demo Outro Cutscene */
static void draw_state_story_cutscene(Cpu *cpu, uint32_t eng_va) {
    uint32_t loc_va = get_loc_mgr(eng_va);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);

    uint32_t col = fade_gray(mem_r32(eng_va + 0x18E4u));
    uint32_t sub = mem_r32(eng_va + 0x18E8u);
    if (sub >= 6u && sub <= 20u) {
        switch (sub - 6u) {
        case 2: case 6: case 10:
            col ^= 0x0FFFu;
            break;
        case 3: case 7: case 11:
            break;
        default:
            col = 0x0FFFu;
            break;
        }
    }

    if (sub >= 5u && sub <= 8u) {
        submit_text_des(cpu, rend_va, 0, 0x1F, loc_get(cpu, loc_va, 0x5DED82D4u), col, 0xB0, 0x14, 1, 0, 0);
        submit_text_des(cpu, rend_va, 0, 0x33, loc_get(cpu, loc_va, 0x5DED82D5u), col, 0xB0, 0x14, 1, 0, 0);
    } else if (sub >= 9u && sub <= 12u) {
        submit_text_des(cpu, rend_va, 0, 0x15, loc_get(cpu, loc_va, 0x5DED82D6u), col, 0xB0, 0x14, 1, 0, 0);
        submit_text_des(cpu, rend_va, 0, 0x29, loc_get(cpu, loc_va, 0x5DED82D7u), col, 0xB0, 0x14, 1, 0, 0);
        submit_text_des(cpu, rend_va, 0, 0x3D, loc_get(cpu, loc_va, 0x5DED82D8u), col, 0xB0, 0x14, 1, 0, 0);
    } else if (sub >= 13u && sub <= 16u) {
        submit_text_des(cpu, rend_va, 0, 0x1F, loc_get(cpu, loc_va, 0x5DED82D9u), col, 0xB0, 0x14, 1, 0, 0);
        submit_text_des(cpu, rend_va, 0, 0x33, loc_get(cpu, loc_va, 0x5DED82DAu), col, 0xB0, 0x14, 1, 0, 0);
    } else if (sub >= 17u && sub <= 20u) {
        submit_text_des(cpu, rend_va, 0, 0x1F, loc_get(cpu, loc_va, 0x5DED82DBu), col, 0xB0, 0x14, 1, 0, 0);
        submit_text_des(cpu, rend_va, 0, 0x33, loc_get(cpu, loc_va, 0x5DED82DCu), col, 0xB0, 0x14, 1, 0, 0);
    }
}

/* States 6 & 15: Level Complete / Score Tally */
static void draw_state_level_complete(Cpu *cpu, uint32_t eng_va) {
    uint32_t sub = mem_r32(eng_va + 0x18E8u);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t loc_va = get_loc_mgr(eng_va);
    uint32_t font = get_vec_font(eng_va);
    uint32_t timer_spr = mem_r32(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 4u);

    if (sub <= 2u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10016704u, eng_va, 0, 0, 0);
        return;
    }

    if (sub == 3u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        uint32_t hdr_id = (mem_r32(eng_va + ENG_OFF_STATE) == 6u) ? 0x5DED828Au : 0x5DED828Bu;

        int32_t ws = gl_widescreen_hud_shift();
        int32_t yt = gl_portrait_hud_top_shift();
        int32_t yb = gl_portrait_hud_bot_shift();
        if (t <= 15) {
            uint32_t inv_a = (uint32_t)(15 - t);
            call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-1000, 0, 0);
            submit_sprite(cpu, rend_va, 0x80 + ws, 0xBE + yb,
                          mem_r32(mem_r32(eng_va + ENG_OFF_HEALTH_BAR) + 0x20u),
                          0xFFFFFFFFu, 0xFFFFFFFFu, inv_a);
            submit_sprite(cpu, rend_va, 0x7D + ws, 0xBA + yb,
                          mem_r32(mem_r32(eng_va + ENG_OFF_BOOST_BAR) + 0x20u),
                          0xFFFFFFFFu, 0xFFFFFFFFu, inv_a);

            uint32_t fade = fade_gray((uint32_t)t);
            uint32_t saved_sp = cpu->r[13];
            uint32_t buf_va = saved_sp - 32u;
            cpu->r[13] = buf_va;
            uint32_t local_idx = mem_r32(eng_va + 0x17A4u);
            uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + local_idx * 4u);
            call_guest_fn(cpu, 0x10089BA0u, s_va, buf_va, 0, 0);
            draw_vec_string(cpu, rend_va, 0x90, 3 + yt, 0x1000, font, buf_va, (~fade) & 0xFFFu, 0);
            cpu->r[13] = saved_sp;

            submit_text_des(cpu, rend_va, 0, 0x1C, loc_get(cpu, loc_va, hdr_id),
                            fade, 0xB0, 0x14, 1, 0, 0);

            int32_t sx = 0x28 + ((t * -13) >> 4);
            int32_t sy = (-1 + yt) + ((t * (0x4E - yt)) >> 4);
            TFixed scale = 0x1800 + ((t << 11) >> 4);
            draw_vec_number(cpu, rend_va, sx, sy, scale, font, mem_r32(eng_va + 0x8378u), 6, 0x0FFFu, 0);
        } else {
            draw_vec_number(cpu, rend_va, 0x1B, 0x4D, 0x2000, font, mem_r32(eng_va + 0x8378u), 6, 0x0FFFu, 0);
            submit_text_des(cpu, rend_va, 0, 0x1C, loc_get(cpu, loc_va, hdr_id),
                            0x0FFFu, 0xB0, 0x14, 1, 0, 0);
        }
        submit_sprite(cpu, rend_va, 3 - ws, 0xB6 + yb, timer_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        return;
    }

    if (sub == 4u) {
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        uint32_t fade = fade_gray((uint32_t)t);
        uint32_t hdr_col = 0x0FFFu;
        uint32_t bonus_col = fade;
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);

        int32_t score = (int32_t)mem_r32(eng_va + 0x8378u);
        uint32_t bonus_time = 0;
        int32_t sx = 0x2F, sy = 0x82;

        if (t <= 15) {
            int32_t start_x = 3 - gl_widescreen_hud_shift();
            int32_t start_y = 0xB6 + gl_portrait_hud_bot_shift();
            sx = start_x + ((t * (0x2F - start_x)) >> 4);
            sy = start_y + ((t * (0x82 - start_y)) >> 4);
            submit_sprite(cpu, rend_va, sx, sy, timer_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            hdr_col = fade;
        } else if (t <= 31) {
            uint32_t timer_va = mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER);
            uint32_t rem = call_guest_fn(cpu, 0x10039CB0u, timer_va, 0, 0, 0);
            bonus_time = ((uint32_t)(t - 16) * rem) >> 4;
            uint32_t par_step = mem_r32(mem_r32(eng_va + ENG_OFF_ARENA) + 0x2DCu) >> 3;
            uint32_t rem2 = call_guest_fn(cpu, 0x10039CB0u, timer_va, 0, 0, 0);
            int32_t frame = 8 - (int32_t)((par_step != 0) ? ((rem2 - bonus_time) / par_step) : 0);
            set_timer_sprite_frame(eng_va, frame);
            bonus_col = 0x0FFFu;
        } else if (t <= 47) {
            score += ((t - 32) * (int32_t)mem_r32(eng_va + 0x837Cu)) >> 4;
            uint32_t rem = call_guest_fn(cpu, 0x10039CB0u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), 0, 0, 0);
            bonus_time = (rem * (uint32_t)(48 - t)) >> 4;
            set_timer_sprite_frame(eng_va, 8);
            bonus_col = 0x0FFFu;
        } else {
            set_timer_sprite_frame(eng_va, 8);
            score += (int32_t)mem_r32(eng_va + 0x837Cu);
            bonus_col = 0x0FFFu;
            hdr_col = 0x0FFFu;
        }

        submit_sprite(cpu, rend_va, sx, sy, timer_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        draw_vec_number(cpu, rend_va, 0x46, 0x82, 0x2000, font, bonus_time, 3, bonus_col, 0);
        draw_vec_number(cpu, rend_va, 0x1B, 0x4D, 0x2000, font, (uint32_t)score, 6, 0x0FFFu, 0);
        submit_text_des(cpu, rend_va, 0, 0x1C, loc_get(cpu, loc_va, 0x5DED828Cu),
                        hdr_col, 0xB0, 0x14, 1, 0, 0);
        return;
    }

    if (sub == 5u) {
        int32_t score_y = 0x43;
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        uint32_t lvl_col = 0x0FFFu;
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        uint32_t fade = fade_gray((uint32_t)t);
        uint32_t fade_inv = (~fade) & 0xFFFu;
        int32_t lvl_score = (int32_t)mem_r32(eng_va + 0x8378u) + (int32_t)mem_r32(eng_va + 0x837Cu);
        int32_t total_score = (int32_t)mem_r32(eng_va + 0x8380u);
        uint32_t total_col = 0x0FFFu;

        if (t <= 15) {
            draw_vec_number(cpu, rend_va, 0x46, 0x82, 0x2000, font, 0, 3, fade_inv, 0);
            submit_text_des(cpu, rend_va, 0, 0x1C, loc_get(cpu, loc_va, 0x5DED828Cu),
                            fade_inv, 0xB0, 0x14, 1, 0, 0);
            submit_sprite(cpu, rend_va, 0x2F, 0x82, timer_spr, 0xFFFFFFFFu, 8, fade_inv & 0xFu);
            score_y += ((15 - t) * 10) >> 4;
            total_col = fade;
        } else if (t <= 31) {
            total_score += (lvl_score * (t - 16)) >> 4;
            lvl_score = ((32 - t) * lvl_score) >> 4;
        } else {
            lvl_col = (t <= 47) ? ((~fade) & 0xFFFu) : 0u;
            total_score = (int32_t)mem_r32(eng_va + 0x8378u) +
                          (int32_t)mem_r32(eng_va + 0x837Cu) +
                          (int32_t)mem_r32(eng_va + 0x8380u);
            lvl_score = 0;
        }

        submit_text_des(cpu, rend_va, 0, 0x1C, loc_get(cpu, loc_va, 0x5DED828Du),
                        total_col, 0xB0, 0x14, 1, 0, 0);
        if (lvl_col != 0)
            draw_vec_number(cpu, rend_va, 0x1B, score_y, 0x2000, font, (uint32_t)lvl_score, 6, lvl_col, 0);
        if (total_score > 999999)
            draw_vec_number(cpu, rend_va, -1, 0x61, 0x2800, font, (uint32_t)total_score, 7, total_col, 0);
        else
            draw_vec_number(cpu, rend_va, 0x0B, 0x61, 0x2800, font, (uint32_t)total_score, 6, total_col, 0);
    }
}

/* State 10: Life Lost / Respawn Animation */
static void draw_state_life_lost(Cpu *cpu, uint32_t eng_va) {
    call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t life_spr = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE);
    uint32_t fly_spr = mem_r32(eng_va + ENG_OFF_LIFE_SPRITE_COPY);
    uint32_t font = get_vec_font(eng_va);

    uint32_t lives = mem_r32(eng_va + 0x838Cu);
    const int32_t *pos = (lives <= 3u) ? LIFE_ICON_X[lives + 1u] : LIFE_ICON_X[4];
    uint32_t sub = mem_r32(eng_va + 0x18E8u);

    switch (sub) {
    case 0:
        call_guest_fn(cpu, 0x10016704u, eng_va, 0, 0, 0);
        break;
    case 1:
        mem_w8(mem_r32(eng_va + ENG_OFF_ARENA) + 0x12FF8u, 1);
        break;
    case 2: {
        uint32_t t = mem_r32(eng_va + 0x18E4u);
        switch (lives + 1u) {
        case 3:
            submit_sprite(cpu, rend_va, pos[2], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, t);
            /* fallthrough */
        case 2:
            submit_sprite(cpu, rend_va, pos[1], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, t);
            /* fallthrough */
        case 1:
            submit_sprite(cpu, rend_va, pos[0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, t);
            break;
        default: {
            submit_sprite(cpu, rend_va, pos[0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, t);
            uint32_t col = (t << 8) | (t << 4) | t;
            draw_vec_string(cpu, rend_va, pos[1], 0xA7, 0x1000, font, 0x100977F8u, col, 0);
            draw_vec_number(cpu, rend_va, pos[2], 0xA2, 0x2000, font, lives + 1u, 0, col, 0);
            break;
        }
        }
        break;
    }
    case 3: {
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        int32_t fly_idx = 0;
        switch (lives) {
        case 0:
            fly_idx = 0;
            break;
        case 1:
            fly_idx = 1;
            submit_sprite(cpu, rend_va, pos[0] + ((t * (LIFE_ICON_X[1][0] - pos[0])) >> 4),
                          0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            break;
        case 2:
            fly_idx = 2;
            submit_sprite(cpu, rend_va, pos[1] + ((t * (LIFE_ICON_X[2][1] - pos[1])) >> 4),
                          0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, pos[0] + ((t * (LIFE_ICON_X[2][0] - pos[0])) >> 4),
                          0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            break;
        case 3: {
            fly_idx = 0;
            submit_sprite(cpu, rend_va, pos[0] + ((t * (LIFE_ICON_X[3][2] - pos[0])) >> 4),
                          0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, pos[0] + ((t * (LIFE_ICON_X[3][1] - pos[0])) >> 4),
                          0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, pos[0] + ((t * (LIFE_ICON_X[3][0] - pos[0])) >> 4),
                          0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            uint32_t inv = (uint32_t)(15 - t);
            uint32_t col = (inv << 8) | (inv << 4) | inv;
            draw_vec_string(cpu, rend_va, pos[1], 0xA7, 0x1000, font, 0x100977F8u, col, 0);
            draw_vec_number(cpu, rend_va, pos[2], 0xA2, 0x2000, font, lives + 1u, 0, col, 0);
            break;
        }
        default:
            fly_idx = 0;
            submit_sprite(cpu, rend_va, pos[0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            draw_vec_string(cpu, rend_va, pos[1], 0xA7, 0x1000, font, 0x100977F8u, 0xFFFFu, 0);
            draw_vec_number(cpu, rend_va, pos[2], 0xA2, 0x2000, font, lives + 1u, 0, 0xFFFFu, 0);
            break;
        }
        int32_t fx = pos[fly_idx] + ((t * (0x58 - pos[fly_idx])) >> 4);
        int32_t fy = 0xAC + ((t * -69) >> 4);
        submit_sprite(cpu, rend_va, fx, fy, fly_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        break;
    }
    case 4:
        submit_sprite(cpu, rend_va, 0x58, 0x67, fly_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        /* fallthrough */
    case 5:
        switch (lives) {
        case 0:
            break;
        case 1:
            submit_sprite(cpu, rend_va, LIFE_ICON_X[1][0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            break;
        case 2:
            submit_sprite(cpu, rend_va, LIFE_ICON_X[2][1], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, LIFE_ICON_X[2][0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            break;
        case 3:
            submit_sprite(cpu, rend_va, LIFE_ICON_X[3][2], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, LIFE_ICON_X[3][1], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            submit_sprite(cpu, rend_va, LIFE_ICON_X[3][0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            break;
        default:
            submit_sprite(cpu, rend_va, pos[0], 0xAC, life_spr, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
            draw_vec_string(cpu, rend_va, pos[1], 0xA7, 0x1000, font, 0x100977F8u, 0xFFFFu, 0);
            draw_vec_number(cpu, rend_va, pos[2], 0xA2, 0x2000, font, lives, 0, 0xFFFFu, 0);
            break;
        }
        break;
    default:
        break;
    }
}

/* Helper for State 7: draw the 2D vector progress arrow */
static void draw_campaign_progress_arrow(Cpu *cpu, uint32_t rend_va,
                                         uint32_t outline_va, uint32_t fill_va,
                                         uint32_t edge_idx_va, uint32_t tri_idx_va,
                                         uint32_t outline_color) {
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0, 0, 0);
    r->iSaveWorldVerts = 0;
    r->iIs3DMode = 0;
    mat4_set_scale(&r->iModelMatrix, 0x10000);
    mat4_set_translation_xyz(&r->iModelMatrix, 0xF000, 0x2A000, 0);

    r->iOverrideColor = outline_color;
    r->iUseOverrideColor = 1;
    uint32_t stk_e[3] = { edge_idx_va, 16u, 0u };
    call_guest_fn_stack(cpu, 0x10030620u, rend_va, 0x121u, outline_va, 8u, stk_e, 3);

    call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0xFFFFFFFFu, 0, 0);
    call_guest_fn(cpu, 0x1002D12Cu, rend_va, fill_va, 8u, 0);

    r->iOverrideColor = 0x0F00u;
    r->iUseOverrideColor = 1;
    uint32_t stk_t[3] = { tri_idx_va, 18u, 0u };
    call_guest_fn_stack(cpu, 0x10030620u, rend_va, 0x31u, 0u, 8u, stk_t, 3);

    call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0xFFFFFFFEu, 0, 0);
    r->iOverrideColor = 0x0FFFu;
    r->iUseOverrideColor = 1;
    call_guest_fn_stack(cpu, 0x10030620u, rend_va, 0x121u, 0u, 8u, stk_e, 3);

    call_guest_fn(cpu, 0x1002D504u, rend_va, 0, 0, 0);
}

/* State 7: Game Over / Campaign Progress Screen */
static void draw_state_game_over(Cpu *cpu, uint32_t eng_va) {
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t loc_va = get_loc_mgr(eng_va);
    uint32_t font = get_vec_font(eng_va);
    int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
    uint32_t fade = fade_gray((uint32_t)t);
    uint32_t fade_inv = (~fade) & 0xFFFu;
    uint32_t sub = mem_r32(eng_va + 0x18E8u);

    uint32_t saved_sp = cpu->r[13];
    /* Reserve 400 bytes on guest stack for outline[8], fill[8], edge_idx[16], tri_idx[18] */
    uint32_t base_va     = saved_sp - 400u;
    uint32_t outline_va  = base_va;
    uint32_t fill_va     = base_va + 128u;
    uint32_t edge_idx_va = base_va + 256u;
    uint32_t tri_idx_va  = base_va + 320u;
    cpu->r[13] = base_va;

    TVector4 outline[8] = {
        { 0x0000,  0x000, 0, FX_ONE },
        { 0x1000,  0x400, 0, FX_ONE },
        { 0x1000, -0x400, 0, FX_ONE },
        { 0x8000,  0x400, 0, FX_ONE },
        { 0x8000, -0x400, 0, FX_ONE },
        { 0x8600,  0x800, 0, FX_ONE },
        { 0x8600, -0x800, 0, FX_ONE },
        { 0x9000,  0x000, 0, FX_ONE },
    };
    uint32_t prog_idx = mem_r32(eng_va + 0x1D98u);
    int32_t num_val = (int32_t)mem_r32(eng_va + ENG_OFF_LEVEL_FLAGS + prog_idx * 4u) * 7 + 7;
    int32_t den_val = (int32_t)mem_r32(eng_va + 0x1DA0u);
    TFixed bar_len = fx_div(num_val << 12, den_val << 12);

    TVector4 fill[8];
    memcpy(fill, outline, sizeof(outline));
    fill[3].x = bar_len + 0x1000;
    fill[4].x = bar_len + 0x1000;
    fill[5].x = bar_len + 0x1600;
    fill[6].x = bar_len + 0x1600;
    fill[7].x = bar_len + 0x2000;

    memcpy(mem_ptr(outline_va), outline, sizeof(outline));
    memcpy(mem_ptr(fill_va), fill, sizeof(fill));
    memcpy(mem_ptr(edge_idx_va), PROG_EDGE_INDICES, sizeof(PROG_EDGE_INDICES));
    memcpy(mem_ptr(tri_idx_va), PROG_TRI_INDICES, sizeof(PROG_TRI_INDICES));

    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    r->iIs3DMode = 0;
    r->iWindingMode = 0;

    if ((int32_t)sub > 3) {
        draw_campaign_progress_arrow(cpu, rend_va, outline_va, fill_va,
                                     edge_idx_va, tri_idx_va, 0x0888u);
    }

    switch (sub) {
    case 0:
        submit_text_des(cpu, rend_va, 0, 0x5D, loc_get(cpu, loc_va, 0x5DED808Du),
                        fade, 0xB0, 0x14, 2, 0, 0);
        break;
    case 1:
        submit_text_des(cpu, rend_va, 0, 0x5D, loc_get(cpu, loc_va, 0x5DED808Du),
                        0x0FFFu, 0xB0, 0x14, 2, 0, 0);
        break;
    case 2:
        submit_text_des(cpu, rend_va, 0, 0x5D, loc_get(cpu, loc_va, 0x5DED808Du),
                        fade_inv, 0xB0, 0x14, 2, 0, 0);
        break;
    case 3: {
        submit_text_des(cpu, rend_va, 0, 0x0C, loc_get(cpu, loc_va, 0x5DED828Fu),
                        fade, 0xB0, 0x14, 1, 0, 0);
        /* Match exact order: outline drawn first, then bar_len scaled, then fill drawn */
        call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0, 0, 0);
        r->iSaveWorldVerts = 0;
        r->iIs3DMode = 0;
        mat4_set_scale(&r->iModelMatrix, 0x10000);
        mat4_set_translation_xyz(&r->iModelMatrix, 0xF000, 0x2A000, 0);
        r->iOverrideColor = fade;
        r->iUseOverrideColor = 1;
        uint32_t stk_e[3] = { edge_idx_va, 16u, 0u };
        call_guest_fn_stack(cpu, 0x10030620u, rend_va, 0x121u, outline_va, 8u, stk_e, 3);

        TFixed cur_len = fx_mul(bar_len, t << 12) >> 4;
        fill[3].x = cur_len + 0x1000;
        fill[4].x = cur_len + 0x1000;
        fill[5].x = cur_len + 0x1600;
        fill[6].x = cur_len + 0x1600;
        fill[7].x = cur_len + 0x2000;
        memcpy(mem_ptr(fill_va), fill, sizeof(fill));

        call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0xFFFFFFFFu, 0, 0);
        call_guest_fn(cpu, 0x1002D12Cu, rend_va, fill_va, 8u, 0);
        r->iOverrideColor = 0x0F00u;
        r->iUseOverrideColor = 1;
        uint32_t stk_t[3] = { tri_idx_va, 18u, 0u };
        call_guest_fn_stack(cpu, 0x10030620u, rend_va, 0x31u, 0u, 8u, stk_t, 3);
        call_guest_fn(cpu, 0x1002D0E8u, rend_va, 0xFFFFFFFEu, 0, 0);
        r->iOverrideColor = 0x0FFFu;
        r->iUseOverrideColor = 1;
        call_guest_fn_stack(cpu, 0x10030620u, rend_va, 0x121u, 0u, 8u, stk_e, 3);
        call_guest_fn(cpu, 0x1002D504u, rend_va, 0, 0, 0);
        break;
    }
    case 4: {
        submit_text_des(cpu, rend_va, 0, 0x0C, loc_get(cpu, loc_va, 0x5DED828Fu),
                        0x0FFFu, 0xB0, 0x14, 1, 0, 0);
        int32_t bonus = (t * (int32_t)mem_r32(eng_va + 0x8384u)) >> 4;
        submit_text_des(cpu, rend_va, 0, 0x51, loc_get(cpu, loc_va, 0x5DED8291u),
                        fade, 0xB0, 0x14, 1, 0, 0);
        draw_vec_number(cpu, rend_va, 0x11, 0x65, 0x2000, font, (uint32_t)bonus, 7, fade, 0);
        break;
    }
    case 5: {
        submit_text_des(cpu, rend_va, 0, 0x0C, loc_get(cpu, loc_va, 0x5DED828Fu),
                        0x0FFFu, 0xB0, 0x14, 1, 0, 0);
        submit_text_des(cpu, rend_va, 0, 0x51, loc_get(cpu, loc_va, 0x5DED8291u),
                        0x0FFFu, 0xB0, 0x14, 1, 0, 0);
        draw_vec_number(cpu, rend_va, 0x11, 0x65, 0x2000, font, mem_r32(eng_va + 0x8384u), 7, 0x0FFFu, 0);
        int32_t total = (t * (int32_t)mem_r32(eng_va + 0x8380u)) >> 4;
        submit_text_des(cpu, rend_va, 0, 0x96, loc_get(cpu, loc_va, 0x5DED8292u),
                        fade, 0xB0, 0x14, 1, 0, 0);
        draw_vec_number(cpu, rend_va, 0x11, 0xAA, 0x2000, font, (uint32_t)total, 7, fade, 0);
        break;
    }
    case 6:
        submit_text_des(cpu, rend_va, 0, 0x0C, loc_get(cpu, loc_va, 0x5DED828Fu),
                        0x0FFFu, 0xB0, 0x14, 1, 0, 0);
        submit_text_des(cpu, rend_va, 0, 0x51, loc_get(cpu, loc_va, 0x5DED8291u),
                        0x0FFFu, 0xB0, 0x14, 1, 0, 0);
        draw_vec_number(cpu, rend_va, 0x11, 0x65, 0x2000, font, mem_r32(eng_va + 0x8384u), 7, 0x0FFFu, 0);
        submit_text_des(cpu, rend_va, 0, 0x96, loc_get(cpu, loc_va, 0x5DED8292u),
                        0x0FFFu, 0xB0, 0x14, 1, 0, 0);
        draw_vec_number(cpu, rend_va, 0x11, 0xAA, 0x2000, font, mem_r32(eng_va + 0x8380u), 7, 0x0FFFu, 0);
        break;
    default:
        break;
    }

    cpu->r[13] = saved_sp;
}

/* State 18: Scrolling Credits */
static void draw_state_credits(Cpu *cpu, uint32_t eng_va) {
    uint32_t loc_va = get_loc_mgr(eng_va);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    int32_t y = 0xCE - ((int32_t)mem_r32(eng_va + 0x18E4u) << 1);
    int32_t i = 0;

    while (y < 0 && i <= 70) {
        int32_t align = CREDITS_TABLE[i].align;
        uint32_t des = loc_get(cpu, loc_va, CREDITS_TABLE[i].loc_id);
        i++;
        if (des != 0 && (mem_r32(des) & 0x0FFFFFFFu) != 0)
            y += (align == 1) ? 0x14 : 0x1E;
    }

    if (y < 0) {
        if (!g_interp_subframe) {
            uint32_t ui = mem_r32(eng_va + ENG_OFF_MENU_MGR);
            uint32_t menu = call_guest_fn(cpu, 0x100501E8u, ui, 0x3E8u, 0, 0);
            call_guest_fn(cpu, 0x100500B8u, ui, menu, 1u, 0);
        }
    } else {
        while (y <= 0xCD && i <= 70) {
            int32_t align = CREDITS_TABLE[i].align;
            int32_t step = (align == 1) ? 0x14 : 0x1E;
            uint32_t id = CREDITS_TABLE[i].loc_id;
            if (id == 0x5DED8202u) {
                y += step;
            } else {
                uint32_t des = loc_get(cpu, loc_va, id);
                if (des != 0 && (mem_r32(des) & 0x0FFFFFFFu) != 0) {
                    uint32_t col = mem_r32(rend_va + 0x2B0u);
                    submit_text_des(cpu, rend_va, 0, y, des, col, 0xB0, step, align, 0, 0);
                    y += step;
                }
            }
            i++;
        }
    }
    call_guest_fn(cpu, 0x10021680u, eng_va, 0, 0, 0);
}

/* State 16: MP Countdown */
static void draw_state_mp_countdown(Cpu *cpu, uint32_t eng_va) {
    uint32_t sub = mem_r32(eng_va + 0x18E8u);
    switch (sub) {
    case 0:
    case 1:
        call_guest_fn(cpu, 0x10021680u, eng_va, 0, 0, 0);
        break;
    case 2: {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
        int32_t digit = (0x6E - t) / 10;
        if ((uint32_t)digit <= 9u) {
            uint32_t saved_sp = cpu->r[13];
            uint32_t str_va = saved_sp - 8u;
            cpu->r[13] = str_va;
            mem_w8(str_va, (uint8_t)(digit + '0'));
            mem_w8(str_va + 1u, 0);
            uint32_t n = (uint32_t)(0x73 - digit * 10 - t);
            uint32_t col = (n << 8) | (n << 4) | n;
            draw_vec_string(cpu, mem_r32(eng_va + ENG_OFF_RENDERER), 0x3A, 0x49, 0x6000,
                            get_vec_font(eng_va), str_va, col, 0);
            cpu->r[13] = saved_sp;
        }
        break;
    }
    case 3:
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        break;
    default:
        break;
    }
}

/* Helper for State 17: draw winner / tie player list (sub 13 and 22) */
static void draw_mp_winners_list(Cpu *cpu, uint32_t eng_va, uint32_t fade,
                                 uint32_t id_single, uint32_t id_tie, int32_t line_h) {
    call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
    int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
    uint32_t alpha_idx = (uint32_t)t;
    if (t > 15) {
        fade = 0x0FFFu;
        alpha_idx = 15u;
    }

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t loc_va = get_loc_mgr(eng_va);
    uint32_t tie_cnt = mem_r32(eng_va + 0x17F6Cu);
    uint32_t hdr = loc_get(cpu, loc_va, (tie_cnt == 0) ? id_single : id_tie);
    submit_text_des(cpu, rend_va, 0, 0, hdr, fade, 0xB0, 0x14, 1, 0, 0);

    uint32_t count = mem_r32(eng_va + 0x17F6Cu) + 1u;
    uint32_t row_h = 0xBCu / count;
    int32_t y = (int32_t)(row_h >> 2) + 0x14;

    for (uint32_t i = 0; i < mem_r32(eng_va + 0x17F6Cu) + 1u; i++) {
        uint32_t p = mem_r32(eng_va + 0x17F5Cu + i * 4u);
        uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + p * 4u);
        if (mem_r8(s_va + 0xCFFu) == 0) continue;

        uint32_t name_va = call_guest_fn(cpu, 0x1009321Cu, eng_va + 0xE00u + p * 0x230u, 0, 0, 0);
        uint32_t lut = mem_r32(rend_va + 0x268u);
        uint32_t col_idx = mem_r32(eng_va + 0x1850u + p * 4u) | (alpha_idx << 12);
        uint32_t pcol = mem_r16(lut + (col_idx << 1));
        submit_text_cstr(cpu, rend_va, 0, y, name_va, pcol, 0xB0, line_h, 2, 0,
                         (int32_t)mem_r32(eng_va + 0x18ECu));
        y += (int32_t)row_h;
    }
}

/* State 17: Multiplayer Round / Match Results Scoreboard */
static void draw_state_mp_results(Cpu *cpu, uint32_t eng_va) {
    int32_t t = (int32_t)mem_r32(eng_va + 0x18E4u);
    uint32_t fade = fade_gray((uint32_t)t);
    uint32_t sub = mem_r32(eng_va + 0x18E8u);

    if (sub == 0u || sub == 1u) {
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        return;
    }
    if (sub == 13u) {
        draw_mp_winners_list(cpu, eng_va, fade, 0x5DED82CEu, 0x5DED82CFu, 0x20);
        return;
    }
    if (sub == 22u) {
        draw_mp_winners_list(cpu, eng_va, fade, 0x5DED82D2u, 0x5DED82D3u, 0x40);
        return;
    }
    if (sub != 10u && sub != 11u && sub != 12u && sub != 20u && sub != 21u)
        return;

    call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t loc_va = get_loc_mgr(eng_va);
    uint32_t font = get_vec_font(eng_va);

    uint32_t alpha_idx = (uint32_t)t;
    if (t > 15) {
        fade = 0x0FFFu;
        alpha_idx = 15u;
    }

    uint32_t title_id = 0;
    if (sub == 10u) title_id = 0x5DED82CBu;
    else if (sub == 11u) title_id = 0x5DED82CCu;
    else if (sub == 12u) title_id = 0x5DED82CDu;
    else if (sub == 20u) title_id = 0x5DED82D0u;
    else if (sub == 21u) title_id = 0x5DED82D1u;

    if (title_id != 0) {
        uint32_t hdr = loc_get(cpu, loc_va, title_id);
        submit_text_des(cpu, rend_va, 0, 0, hdr, fade, 0xB0, 0x14, 1, 0,
                        (int32_t)mem_r32(eng_va + 0x18ECu));
    }

    int32_t num_players = (int32_t)mem_r8(eng_va + 0x183Cu);
    int32_t row_h = (num_players != 0) ? (0xBC / num_players) : 0xBC;
    int32_t y = (int32_t)((uint32_t)row_h >> 2) + 0x14;
    uint32_t order[4] = { 0, 1, 2, 3 };
    TFixed num_scale = (sub == 12u) ? 0x1900 : 0x2000;

    for (int i = 0; i <= 2; i++) {
        for (int j = i + 1; j <= 3; j++) {
            uint32_t sa = mem_r32(eng_va + ENG_OFF_SNAKES + order[i] * 4u);
            uint32_t sb = mem_r32(eng_va + ENG_OFF_SNAKES + order[j] * 4u);
            bool swap = false;
            if (sub == 10u) {
                uint32_t wa = mem_r32(sa + 0xC58u);
                uint32_t wb = mem_r32(sb + 0xC58u);
                if (wa != 0 && wb != 0)
                    swap = (mem_r32(sa + 0xC50u) > mem_r32(sb + 0xC50u));
                else
                    swap = (wa == 0 && wb != 0);
            } else if (sub == 11u) {
                swap = (mem_r32(sa + 0xC58u) < mem_r32(sb + 0xC58u));
            } else if (sub == 12u) {
                swap = ((int32_t)mem_r32(sa + 0xC3Cu) < (int32_t)mem_r32(sb + 0xC3Cu));
            }
            if (swap) {
                uint32_t tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    for (int idx = 0; idx <= 3; idx++) {
        uint32_t p = order[idx];
        uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + p * 4u);
        if (mem_r8(s_va + 0xCFFu) == 0) continue;

        uint32_t name_va = call_guest_fn(cpu, 0x1009321Cu, eng_va + 0xE00u + p * 0x230u, 0, 0, 0);
        uint32_t lut = mem_r32(rend_va + 0x268u);
        uint32_t col_idx = mem_r32(eng_va + 0x1850u + p * 4u) | (alpha_idx << 12);
        uint32_t pcol = mem_r16(lut + (col_idx << 1));
        submit_text_cstr(cpu, rend_va, 0, y, name_va, pcol, 0x58, 0x14, 1, 0,
                         (int32_t)mem_r32(eng_va + 0x18ECu));

        if (sub == 10u) {
            if (mem_r32(s_va + 0xC58u) != 0) {
                uint32_t val = (mem_r32(s_va + 0xC50u) * (alpha_idx + 1u)) >> 4;
                draw_vec_number(cpu, rend_va, 0x64, y, num_scale, font, val, 3, pcol, 0);
            } else {
                draw_vec_string(cpu, rend_va, 0x64, y, num_scale, font, 0x10097ACCu, pcol, 0);
            }
        } else if (sub == 11u) {
            uint32_t val = (mem_r32(s_va + 0xC58u) * (alpha_idx + 1u)) >> 4;
            draw_vec_number(cpu, rend_va, 0x6E, y, num_scale, font, val, 2, pcol, 0);
        } else if (sub == 12u) {
            call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-3000, 0, 0);
            int32_t val = ((int32_t)mem_r32(s_va + 0xC3Cu) * (int32_t)(alpha_idx + 1u)) >> 4;
            submit_sprite_number(cpu, rend_va, 0x64, y + 9, mem_r32(eng_va + ENG_OFF_BIGFATNUMBERS),
                                 val, 5, pcol, 0xF);
        }
        y += row_h;
    }
}

/* ================= 0x10017730: CgameEngine::DrawFrame ================= */

bool decomp_engine_draw_frame(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t view_va = mem_r32(eng_va + ENG_OFF_VIEW);
    if (view_va != 0 && mem_r8(view_va + 0xDCu) != 0)
        return true;

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    call_guest_fn(cpu, 0x1002CB90u, rend_va, 0, 0, 0);

    uint32_t state = mem_r32(eng_va + ENG_OFF_STATE);
    switch (state) {
    case 0:
    case 21:
        draw_state_splash(cpu, eng_va);
        break;
    case 1:
    case 4:
    case 22:
        call_guest_fn(cpu, 0x10021680u, eng_va, 0, 0, 0);
        break;
    case 2:
        call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
        if ((int32_t)mem_r32(eng_va + 0x1D94u) < (int32_t)mem_r32(eng_va + 0x1D9Cu))
            call_guest_fn(cpu, 0x10016704u, eng_va, 0, 0, 0);
        call_guest_fn(cpu, 0x10022348u, eng_va, 0, 0, 0);
        break;
    case 3:
    case 12:
        break;
    case 5:
        draw_state_level_intro(cpu, eng_va);
        break;
    case 6:
    case 15:
        draw_state_level_complete(cpu, eng_va);
        break;
    case 7:
        draw_state_game_over(cpu, eng_va);
        break;
    case 8:
        draw_state_mp_level_intro(cpu, eng_va);
        break;
    case 9:
        draw_state_story_cutscene(cpu, eng_va);
        break;
    case 10:
        draw_state_life_lost(cpu, eng_va);
        break;
    case 11:
        if ((int32_t)mem_r32(eng_va + 0x18E4u) > 2) {
            uint32_t des = loc_get(cpu, get_loc_mgr(eng_va), 0x5DED8024u);
            submit_text_des(cpu, rend_va, 0, 0x5D, des, 0xFFFFu, 0xB0, 0x14, 0, 0, 0);
        }
        break;
    case 13:
        draw_state_arena_preview(cpu, eng_va);
        break;
    case 14:
        draw_state_tutorial_intro(cpu, eng_va);
        break;
    case 16:
        draw_state_mp_countdown(cpu, eng_va);
        break;
    case 17:
        draw_state_mp_results(cpu, eng_va);
        break;
    case 18:
        draw_state_credits(cpu, eng_va);
        break;
    case 19: {
        int32_t sub = (int32_t)mem_r32(eng_va + 0x18E8u);
        if (sub == 0) {
            call_guest_fn(cpu, 0x10021680u, eng_va, 0, 0, 0);
        } else if (sub >= 0 && sub <= 2) {
            call_guest_fn(cpu, 0x10016348u, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x10016704u, eng_va, 0, 0, 0);
        }
        break;
    }
    case 23:
        if (mem_r32(eng_va + 0x18E8u) == 0)
            call_guest_fn(cpu, 0x10021680u, eng_va, 0, 0, 0);
        break;
    case 20:
    default:
        call_guest_fn(cpu, 0x10014188u, eng_va, 0, 0, 0);
        break;
    }

    uint32_t ui = mem_r32(eng_va + ENG_OFF_MENU_MGR);
    if (ui != 0 && (call_guest_fn(cpu, 0x10050390u, ui, 0, 0, 0) & 0xFFu) != 0)
        call_guest_fn(cpu, 0x10050058u, ui, 0, 0, 0);

    call_guest_fn(cpu, 0x1001FF18u, eng_va, 0, 0, 0);
    call_guest_fn(cpu, 0x1002CBBCu, rend_va, 0, 0, 0);
    mem_w8(rend_va + 0x288u, 1);
    return true;
}
