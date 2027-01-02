/*
 * Clean-room C decompilation of Snakes (6r45_1.app) CgameEngine Camera,
 * Per-Frame Gameplay Step, 3D Scene Draw & 2D HUD Overlay
 * (0x10014188..0x1001772F, 9 functions, ~3,420 ARM instructions).
 */
#include "engine.h"
#include "math3d.h"
#include "camera3d.h"
#include "arena.h"
#include "snake.h"
#include "bix_hud.h"
#include "sprite_loc.h"
#include "banner_font.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/i18n.h"
#include "../runtime/interp.h"
#include "../renderer/gl_renderer.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Helpers ================= */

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

static inline TFixed fx_div_recip(TFixed val, TFixed denom) {
    int32_t k = 0x40000000 / denom;
    return (TFixed)(((int64_t)val * (int64_t)k) >> 18);
}

static inline int32_t fx_trunc_zero(TFixed v) {
    return (v < 0) ? (((v - 1) >> 12) + 1) : (v >> 12);
}

static inline bool engine_is_mp_active(uint32_t eng_va) {
    uint8_t mode = mem_r8(eng_va + ENG_OFF_GAME_MODE);
    if (mode == 0 || mode == 1) return false;
    return (int32_t)mem_r32(eng_va + ENG_OFF_PREV_STATE) != 0x11;
}

static inline void engine_play_sfx_virt(Cpu *cpu, uint32_t eng_va, uint32_t id, uint32_t loops) {
    uint32_t iface = eng_va + 4u;
    uint32_t vtbl = mem_r32(iface);
    call_guest_fn(cpu, mem_r32(vtbl + 0x20u), iface, id, loops, 0);
}

static inline void cam_set_neg_pos(CRenderer3D *r, const TVector4 *p) {
    r->iCamPosX = -p->x;
    r->iCamPosY = -p->y;
    r->iCamPosZ = -p->z;
    r->iCamPosW = FX_ONE;
}

static inline void cam_lerp_rot(CRenderer3D *r, TFixed tx, TFixed ty, TFixed tz, TFixed alpha) {
    r->iCamRotX += fx_mul(math_angle_diff(r->iCamRotX, tx), alpha);
    r->iCamRotY += fx_mul(math_angle_diff(r->iCamRotY, ty), alpha);
    r->iCamRotZ += fx_mul(math_angle_diff(r->iCamRotZ, tz), alpha);
}

static inline TFixed compute_yaw_from_diff(const TVector4 *head_pos, const TVector4 *diff) {
    TFixed len_sq = fx_mul(diff->x, diff->x) + fx_mul(diff->z, diff->z);
    TFixed len = math_fixed_sqrt(len_sq);
    TFixed yaw;
    if (head_pos->y > 0)
        yaw = -math_acos_ratio(-diff->z, len);
    else
        yaw = math_acos_ratio(diff->z, len);
    if (diff->x > 0)
        yaw = -yaw;
    return yaw;
}

static inline bool timer_check_low_warning(uint32_t eng_va) {
    uint32_t t_va = mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER);
    if (mem_r8(t_va + 0x25u) != 0) return false;
    uint32_t start = mem_r32(t_va + 0x0Cu);
    uint32_t now   = mem_r32(t_va + 0x10u);
    uint32_t dur   = mem_r32(t_va + 0x08u);
    uint32_t rem   = dur - ((now - start) >> 6);
    if (rem <= 4u) {
        mem_w8(t_va + 0x25u, 1);
        return true;
    }
    return false;
}

static inline void trigger_low_time_fx(Cpu *cpu, uint32_t eng_va) {
    engine_play_sfx_virt(cpu, eng_va, 4u, 0xFFu);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    mem_w32(rend_va + 0x290u, 0x800u);
    mem_w32(rend_va + 0x2A4u, 4u);
    mem_w32(rend_va + 0x2A8u, 0u);
    mem_w8(rend_va + 0x2ACu, 1);
}

static inline void trigger_timeout_fx(uint32_t eng_va) {
    if (engine_is_sfx_playing(eng_va, 4))
        engine_stop_sfx(eng_va, 4);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    mem_w32(rend_va + 0x290u, 0x800u);
    mem_w32(rend_va + 0x2A4u, 5u);
    mem_w32(rend_va + 0x2A8u, 0u);
    mem_w8(rend_va + 0x2ACu, 1);
}

static inline void fetch_snake_head_pos(Cpu *cpu, uint32_t snake_va, TVector4 *out) {
    uint32_t sp = cpu->r[13] - 16u;
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] = sp;
    mem_w32(sp + 0u, 0u); mem_w32(sp + 4u, 0u); mem_w32(sp + 8u, 0u); mem_w32(sp + 12u, (uint32_t)FX_ONE);
    call_guest_fn(cpu, 0x10089240u, snake_va, sp, 0, 0);
    memcpy(out, mem_ptr(sp), 16);
    cpu->r[13] = saved_sp;
}

static inline void fetch_snake_tail_pos(Cpu *cpu, uint32_t snake_va, TVector4 *out) {
    uint32_t sp = cpu->r[13] - 16u;
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] = sp;
    mem_w32(sp + 0u, 0u); mem_w32(sp + 4u, 0u); mem_w32(sp + 8u, 0u); mem_w32(sp + 12u, (uint32_t)FX_ONE);
    call_guest_fn(cpu, 0x100895F4u, snake_va, sp, 0, 0);
    memcpy(out, mem_ptr(sp), 16);
    cpu->r[13] = saved_sp;
}

static inline void fetch_snake_head_angles(Cpu *cpu, uint32_t snake_va, TVector4 *out) {
    uint32_t sp = cpu->r[13] - 16u;
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] = sp;
    mem_w32(sp + 0u, 0u); mem_w32(sp + 4u, 0u); mem_w32(sp + 8u, 0u); mem_w32(sp + 12u, (uint32_t)FX_ONE);
    call_guest_fn(cpu, 0x1008988Cu, snake_va, sp, 0, 0);
    memcpy(out, mem_ptr(sp), 16);
    cpu->r[13] = saved_sp;
}

/* ================= 0x10014188: CgameEngine::UpdateCamera ================= */

bool decomp_engine_update_camera(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    if (mem_r8(eng_va + ENG_OFF_IN_GAME_ACTIVE) != 0) {
        uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
        uint32_t mode = mem_r32(arena_va + 0xF3E8u);
        mem_w32(eng_va + ENG_OFF_PAUSE_STATE, mode);
        if (mode != 0u && mode != 6u && mode != 7u && mode != 10u)
            mem_w32(eng_va + ENG_OFF_PAUSE_STATE, 7u);
    }

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    uint32_t cam_mode = mem_r32(eng_va + ENG_OFF_PAUSE_STATE);
    uint32_t view_snake_idx = mem_r32(eng_va + 0x17A8u);
    uint32_t view_snake = mem_r32(eng_va + ENG_OFF_SNAKES + view_snake_idx * 4u);

    bool in_play = ((int32_t)mem_r32(eng_va + ENG_OFF_STATE) == 2);
    bool fixed_yaw = (in_play && g_cfg.ctrl_steer_mode == 1);
    TFixed cam_alpha = 0x599;
    if (in_play && g_cfg.ctrl_cam_stiffness > 35) {
        cam_alpha = (g_cfg.ctrl_cam_stiffness >= 100)
                  ? FX_ONE
                  : (TFixed)((g_cfg.ctrl_cam_stiffness * FX_ONE) / 100);
    }

    switch (cam_mode) {
        case 0:
            if (mem_r8(eng_va + ENG_OFF_NEED_REDRAW) != 0) {
                mem_w32(rend_va + 0x294u, 1u);
                mem_w32(eng_va + ENG_OFF_PLAY_SUBSTATE, 1u);
                TVector4 ang;
                fetch_snake_head_angles(cpu, view_snake, &ang);
                r->iCamRotX = ang.x - 1024;
                r->iCamRotY = fixed_yaw ? 0 : ang.y;
                r->iCamRotZ = ang.z;
                mem_w32(eng_va + 0x1908u, 0x9C40u);
                r->iCamFollowDistZ = 0x1D466;
                mem_w32(eng_va + 0x1904u, 0x1000000u);
                r->iFocalDist = 0x1000000;
                r->iProjMatrix.m[3][2] = fx_div_recip(FX_ONE, r->iFocalDist);
                r->iProjMatrix.m[2][2] = 0;
                r->iProjMatrix.m[1][1] = -FX_ONE;
                mat4_set_scale(&r->iViewportMatrix, 0x9C40);
                r->iViewportMatrix.m[0][3] = (r->iWidth >> 1) << 12;
                r->iViewportMatrix.m[1][3] = ((r->iHeight >> 3) + (r->iHeight >> 1) + (r->iHeight >> 4)) << 12;
            }
            break;

        case 10:
            if (mem_r8(eng_va + ENG_OFF_NEED_REDRAW) != 0) {
                mem_w32(eng_va + 0x1904u, 0x2F00u);
                r->iFocalDist = 0x2F00;
                r->iProjMatrix.m[3][2] = fx_div_recip(FX_ONE, 0x2F00);
                r->iCamFollowDistZ = 0x2F34;
                mem_w32(eng_va + 0x1908u, 0x2C000u);
                mat4_set_scale(&r->iViewportMatrix, 0x2C000);
                r->iViewportMatrix.m[0][3] = (r->iWidth >> 1) << 12;
                r->iViewportMatrix.m[1][3] = 0x95480;
                r->iCamShakeRotX = 0;
                r->iCamOffsetX = 0;
                r->iCamOffsetY = 0;
                r->iCamOffsetZ = 0;
                r->iCamTiltX = 0;
                mem_w32(eng_va + ENG_OFF_PLAY_SUBSTATE, 2u);
            }
            break;

        case 6: {
            if (mem_r8(eng_va + ENG_OFF_NEED_REDRAW) != 0) {
                r->iCamFollowDistZ = 0x7119;
                r->iFocalDist = 0x2080;
                r->iProjMatrix.m[3][2] = fx_div_recip(FX_ONE, 0x2080);
                r->iProjMatrix.m[2][2] = 0;
                r->iProjMatrix.m[1][1] = -FX_ONE;
                mem_w32(eng_va + 0x1908u, 0x2C0B2u);
                mat4_set_scale(&r->iViewportMatrix, 0x2C0B2);
                r->iViewportMatrix.m[0][3] = (r->iWidth >> 1) << 12;
                r->iViewportMatrix.m[1][3] = fixed_yaw
                        ? ((r->iHeight >> 1) << 12)
                        : (((r->iHeight >> 1) + 0x14) << 12);
                r->iCamShakeRotX = fixed_yaw ? -800 : -696;
                r->iCamOffsetX = 0;
                r->iCamOffsetY = 0x200;
                r->iCamOffsetZ = fixed_yaw ? -4096 : -13696;
                r->iCamTiltX = 0;
                mem_w32(eng_va + ENG_OFF_PLAY_SUBSTATE, 0u);
            }
            TVector4 pos, ang;
            fetch_snake_head_pos(cpu, view_snake, &pos);
            fetch_snake_head_angles(cpu, view_snake, &ang);
            cam_set_neg_pos(r, &pos);
            cam_lerp_rot(r, ang.x, fixed_yaw ? 0 : ang.y, ang.z, cam_alpha);
            break;
        }

        case 7: {
            TVector4 pos, ang;
            fetch_snake_head_pos(cpu, view_snake, &pos);
            fetch_snake_head_angles(cpu, view_snake, &ang);
            cam_set_neg_pos(r, &pos);
            if (mem_r8(eng_va + ENG_OFF_NEED_REDRAW) != 0) {
                r->iCamFollowDistZ = fixed_yaw ? 0x5A00 : 0x4268;
                r->iFocalDist = 0x2F80;
                r->iProjMatrix.m[3][2] = fx_div_recip(FX_ONE, 0x2F80);
                r->iProjMatrix.m[2][2] = 0;
                r->iProjMatrix.m[1][1] = -FX_ONE;
                mem_w32(eng_va + 0x1908u, 0x29632u);
                mat4_set_scale(&r->iViewportMatrix, 0x29632);
                r->iViewportMatrix.m[0][3] = (r->iWidth >> 1) << 12;
                r->iViewportMatrix.m[1][3] = fixed_yaw ? ((r->iHeight >> 1) << 12) : 0x88780;
                r->iCamShakeRotX = fixed_yaw ? -760 : -600;
                r->iCamOffsetX = 0;
                r->iCamOffsetY = 0x280;
                r->iCamOffsetZ = fixed_yaw ? -1024 : -2048;
                r->iCamTiltX = 0;
                mem_w32(eng_va + ENG_OFF_PLAY_SUBSTATE, 0u);
                cam_lerp_rot(r, ang.x, fixed_yaw ? 0 : ang.y, ang.z, cam_alpha);
            }
            break;
        }

        default:
            break;
    }

    uint32_t submode = mem_r32(eng_va + ENG_OFF_PLAY_SUBSTATE);
    switch (submode) {
        case 1:
        case 6: {
            TVector4 pos;
            fetch_snake_head_pos(cpu, view_snake, &pos);
            cam_set_neg_pos(r, &pos);
            if (fixed_yaw && submode == 1) {
                r->iCamRotY += fx_mul(math_angle_diff(r->iCamRotY, 0), cam_alpha);
            }
            break;
        }

        case 2: {
            TVector4 pos, ang;
            fetch_snake_head_pos(cpu, view_snake, &pos);
            fetch_snake_head_angles(cpu, view_snake, &ang);
            cam_set_neg_pos(r, &pos);
            cam_lerp_rot(r, ang.x - 327, fixed_yaw ? 0 : ang.y, ang.z, cam_alpha);
            break;
        }

        case 3: {
            uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
            uint32_t saved_sp = cpu->r[13];
            uint32_t sp = saved_sp - 16u;
            cpu->r[13] = sp;
            call_guest_fn(cpu, 0x10042388u, sp, arena_va, 0u, 0u);
            TVector4 origin;
            memcpy(&origin, mem_ptr(sp), 16);
            cpu->r[13] = saved_sp;

            TVector4 pos, ang, diff;
            fetch_snake_head_pos(cpu, view_snake, &pos);
            diff.x = pos.x - origin.x;
            diff.y = pos.y - origin.y;
            diff.z = pos.z - origin.z;
            diff.w = FX_ONE;

            TFixed yaw = compute_yaw_from_diff(&pos, &diff);
            r->iCamRotY += fx_mul(math_angle_diff(r->iCamRotY, yaw), cam_alpha);
            fetch_snake_head_angles(cpu, view_snake, &ang);
            r->iCamRotX = ang.x - 327;
            cam_set_neg_pos(r, &pos);
            break;
        }

        case 4: {
            TVector4 pos, ang;
            fetch_snake_head_pos(cpu, view_snake, &pos);
            fetch_snake_head_angles(cpu, view_snake, &ang);
            cam_set_neg_pos(r, &pos);
            r->iCamRotX += fx_mul(math_angle_diff(r->iCamRotX, ang.x - 327), cam_alpha);
            r->iCamRotY += fx_mul(math_angle_diff(r->iCamRotY - 327, fixed_yaw ? 0 : ang.y), cam_alpha);
            r->iCamRotZ += fx_mul(math_angle_diff(r->iCamRotZ, ang.z), cam_alpha);
            break;
        }

        case 5: {
            TVector4 head, tail, diff, ang;
            fetch_snake_head_pos(cpu, view_snake, &head);
            fetch_snake_tail_pos(cpu, view_snake, &tail);
            diff.x = head.x - tail.x;
            diff.y = head.y - tail.y;
            diff.z = head.z - tail.z;
            diff.w = FX_ONE;

            TFixed yaw = compute_yaw_from_diff(&head, &diff);
            r->iCamRotY += fx_mul(math_angle_diff(r->iCamRotY, yaw), 0x599);
            fetch_snake_head_angles(cpu, view_snake, &ang);
            r->iCamRotX = ang.x - 327;
            r->iCamRotZ -= 2;
            if (r->iCamFollowDistZ < 0x8000)
                r->iCamFollowDistZ += 0x800;
            cam_set_neg_pos(r, &head);
            break;
        }

        case 7: {
            uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
            uint32_t bix0 = mem_r32(mem_r32(arena_va + 0xF3C8u));
            uint32_t saved_sp = cpu->r[13];
            uint32_t sp = saved_sp - 0x80u;
            cpu->r[13] = sp;
            uint32_t pos_va = sp;
            uint32_t ang_va = sp + 0x10u;
            uint32_t mat_va = sp + 0x20u;
            uint32_t out_va = sp + 0x60u;

            mem_w32(pos_va, 0); mem_w32(pos_va + 4, 0); mem_w32(pos_va + 8, 0); mem_w32(pos_va + 12, FX_ONE);
            mem_w32(ang_va, 0); mem_w32(ang_va + 4, 0); mem_w32(ang_va + 8, 0); mem_w32(ang_va + 12, FX_ONE);
            call_guest_fn(cpu, 0x10007A54u, bix0, pos_va, 0, 0);
            call_guest_fn(cpu, 0x10007A68u, bix0, ang_va, 0, 0);
            uint32_t side_mat = call_guest_fn(cpu, 0x10045490u, arena_va, mem_r32(pos_va), 0, 0);
            memcpy(mem_ptr(mat_va), mem_ptr(side_mat), 64);
            call_guest_fn(cpu, 0x100459CCu, arena_va, mat_va, mem_r32(pos_va + 8u), 0);
            mem_w32(out_va, 0); mem_w32(out_va + 4, 0); mem_w32(out_va + 8, 0); mem_w32(out_va + 12, FX_ONE);
            call_guest_fn(cpu, 0x1003C848u, mat_va, pos_va, out_va, 0);

            TVector4 pos, ang;
            memcpy(&pos, mem_ptr(pos_va), 16);
            memcpy(&ang, mem_ptr(ang_va), 16);
            cpu->r[13] = saved_sp;

            cam_set_neg_pos(r, &pos);
            cam_lerp_rot(r, ang.x - 327, ang.y, ang.z, 0x599);
            break;
        }

        case 8: {
            uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
            uint32_t bix0 = mem_r32(mem_r32(arena_va + 0xF3C8u));
            uint32_t saved_sp = cpu->r[13];
            uint32_t sp = saved_sp - 0x70u;
            cpu->r[13] = sp;
            uint32_t pos_va = sp;
            uint32_t mat_va = sp + 0x10u;
            uint32_t out_va = sp + 0x50u;

            mem_w32(pos_va, 0); mem_w32(pos_va + 4, 0); mem_w32(pos_va + 8, 0); mem_w32(pos_va + 12, FX_ONE);
            call_guest_fn(cpu, 0x10007A54u, bix0, pos_va, 0, 0);
            uint32_t side_mat = call_guest_fn(cpu, 0x10045490u, arena_va, mem_r32(pos_va), 0, 0);
            memcpy(mem_ptr(mat_va), mem_ptr(side_mat), 64);
            call_guest_fn(cpu, 0x100459CCu, arena_va, mat_va, mem_r32(pos_va + 8u), 0);
            mem_w32(out_va, 0); mem_w32(out_va + 4, 0); mem_w32(out_va + 8, 0); mem_w32(out_va + 12, FX_ONE);
            call_guest_fn(cpu, 0x1003C848u, mat_va, pos_va, out_va, 0);

            TVector4 pos;
            memcpy(&pos, mem_ptr(pos_va), 16);
            cpu->r[13] = saved_sp;

            cam_set_neg_pos(r, &pos);
            break;
        }

        default:
            break;
    }

    call_guest_fn(cpu, 0x10037F6Cu, rend_va, 0, 0, 0);
    return true;
}

/* ================= 0x100157B4: CgameEngine::ResetCamera ================= */

bool decomp_engine_reset_camera(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    if (mem_r8(eng_va + ENG_OFF_IN_GAME_ACTIVE) != 0) {
        uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
        uint32_t mode = mem_r32(arena_va + 0xF3E8u);
        mem_w32(eng_va + ENG_OFF_PAUSE_STATE, mode);
        if (mode != 0u && mode != 6u && mode != 7u && mode != 10u)
            mem_w32(eng_va + ENG_OFF_PAUSE_STATE, 7u);
    }

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    r->iCamOffsetX = 0; r->iCamOffsetY = 0; r->iCamOffsetZ = 0; r->iCamOffsetW = FX_ONE;
    r->iCamTiltX   = 0; r->iCamTiltY   = 0; r->iCamTiltZ   = 0; r->iCamTiltW   = FX_ONE;
    r->iCamShakeRotX = 0; r->iCamShakeRotY = 0; r->iCamShakeRotZ = 0; r->iCamShakeRotW = FX_ONE;

    mem_w8(eng_va + ENG_OFF_NEED_REDRAW, 1);
    call_guest_fn(cpu, 0x10037F6Cu, rend_va, 0, 0, 0);
    return true;
}

/* ================= 0x10015904: CgameEngine::StepGameplayFrame ================= */

bool decomp_engine_step_gameplay(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);

    /* Respawn any MP snakes flagged ready in eng+0x18F0[0..3] */
    for (uint32_t i = 0; i <= 3; i++) {
        uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
        if (mem_r8(s_va + 0xCFFu) == 0 || mem_r8(eng_va + 0x18F0u + i) == 0)
            continue;

        uint32_t saved_c50 = mem_r32(s_va + 0xC50u);
        uint32_t saved_c54 = mem_r32(s_va + 0xC54u);
        uint32_t saved_c58 = mem_r32(s_va + 0xC58u);
        uint32_t saved_b54 = mem_r32(s_va + 0xB54u);
        uint8_t saved_bonus[0xF4];
        memcpy(saved_bonus, mem_ptr(s_va + 0xB5Cu), 0xF4u);

        call_guest_fn(cpu, 0x10080FB4u, s_va, arena_va, 0u, 0);

        mem_w32(s_va + 0xC50u, saved_c50);
        mem_w32(s_va + 0xC54u, saved_c54);
        mem_w32(s_va + 0xC58u, saved_c58);
        mem_w32(s_va + 0xB54u, saved_b54);
        memcpy(mem_ptr(s_va + 0xB5Cu), saved_bonus, 0xF4u);

        if (engine_is_mp_active(eng_va))
            mem_w8(s_va + 0xCD8u, 1);

        if (mem_r32(eng_va + 0x17A4u) == i) {
            call_guest_fn(cpu, 0x100176FCu, eng_va, 0, 0, 0);
            call_guest_fn(cpu, 0x100157B4u, eng_va, 0, 0, 0);
        }
    }

    call_guest_fn(cpu, 0x100161BCu, eng_va, 0, 0, 0);

    uint32_t tick_now = mem_r32(eng_va + 0x18B90u);
    call_guest_fn(cpu, 0x10041524u, arena_va, tick_now, 0, 0);

    for (uint32_t i = 0; i <= 3; i++)
        call_guest_fn(cpu, 0x10082D0Cu, mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u), tick_now, 0, 0);

    for (uint32_t i = 0; i <= 3; i++)
        call_guest_fn(cpu, 0x100856A4u, mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u), 0, 0, 0);

    /* 4 physics substeps per frame */
    for (int sub = 0; sub <= 3; sub++) {
        call_guest_fn(cpu, 0x10041DE8u, arena_va, 0, 0, 0);
        for (uint32_t i = 0; i <= 3; i++) {
            uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
            if (s_va != 0)
                call_guest_fn(cpu, 0x10083140u, s_va, 0, 0, 0);
        }
        for (uint32_t i = 0; i <= 3; i++) {
            uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
            if (s_va == 0) continue;
            for (uint32_t j = 0; j <= 3; j++) {
                uint32_t o_va = mem_r32(eng_va + ENG_OFF_SNAKES + j * 4u);
                call_guest_fn(cpu, 0x100860E4u, s_va, o_va, 0, 0);
                call_guest_fn(cpu, 0x1008571Cu, s_va, o_va, 0, 0);
            }
            call_guest_fn(cpu, 0x10041E4Cu, arena_va, s_va, 0, 0);
        }
    }

    for (uint32_t i = 0; i <= 3; i++)
        call_guest_fn(cpu, 0x100855F0u, mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u), 0, 0, 0);

    call_guest_fn(cpu, 0x10041EA8u, arena_va, tick_now, 0, 0);

    if ((int32_t)mem_r32(eng_va + ENG_OFF_STATE) != 2) return true;

    uint8_t mode = mem_r8(eng_va + ENG_OFF_GAME_MODE);
    uint32_t local_idx = mem_r32(eng_va + 0x17A4u);
    uint32_t local_snake = mem_r32(eng_va + ENG_OFF_SNAKES + local_idx * 4u);

    if (mode == 0) {
        /* Single-player */
        if ((int32_t)mem_r32(eng_va + 0x1D94u) >= (int32_t)mem_r32(eng_va + 0x1D9Cu)) {
            uint32_t elapsed = call_guest_fn(cpu, 0x10039C8Cu, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), 0, 0, 0);
            if (elapsed > 15u) {
                engine_set_state(cpu, eng_va, 9);
                return true;
            }
        }

        if (mem_r8(local_snake + 0xC6Du) != 0) {
            mem_w32(eng_va + 0x838Cu, mem_r32(eng_va + 0x838Cu) - 1u);
            call_guest_fn(cpu, 0x10020CF8u, eng_va, 0, 0, 0);
            engine_set_state(cpu, eng_va, 10);
        }

        if (mem_r8(local_snake + 0xC6Cu) == 0 &&
            mem_r8(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 0x24u) != 0 &&
            mem_r8(eng_va + 0x54u) == 0) {
            call_guest_fn(cpu, 0x10082984u, local_snake, 0, 0, 0);
            mem_w32(local_snake + 0xCE8u, 9u);
            mem_w8(eng_va + 0x54u, 1);
        }

        if (mem_r8(local_snake + 0xC6Cu) != 0) {
            uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
            uint32_t rot = (mem_r32(rend_va + 0x1B0u) + 0x11u) & 0xFFFu;
            mem_w32(rend_va + 0x1B0u, rot);
        }

        if (timer_check_low_warning(eng_va))
            trigger_low_time_fx(cpu, eng_va);

        if (mem_r8(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 0x24u) != 0)
            trigger_timeout_fx(eng_va);

        int32_t collected = (int32_t)mem_r32(local_snake + 0xC38u);
        int32_t required  = (int32_t)mem_r32(arena_va + 0x2D8u);
        if (collected >= required) {
            engine_play_sfx_virt(cpu, eng_va, 0x13u, 1u);
            call_guest_fn(cpu, 0x10081A54u, local_snake, 1u, 0, 0);
            engine_set_state(cpu, eng_va, 6);
        }
    } else if (mode == 1) {
        /* Bonus level */
        if (timer_check_low_warning(eng_va))
            trigger_low_time_fx(cpu, eng_va);
        if (mem_r8(local_snake + 0xC6Du) != 0 ||
            mem_r8(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 0x24u) != 0) {
            engine_set_state(cpu, eng_va, 15);
        }
    } else if (mode == 2) {
        /* Multiplayer */
        if (timer_check_low_warning(eng_va))
            trigger_low_time_fx(cpu, eng_va);

        if (mem_r8(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 0x24u) != 0) {
            for (uint32_t i = 0; i <= 3; i++) {
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
                if (mem_r8(s_va + 0xCFFu) != 0)
                    call_guest_fn(cpu, 0x10081A54u, s_va, 0u, 0, 0);
            }
            if (mem_r8(eng_va + 0x54u) == 0) {
                uint32_t pop = mem_r32(mem_r32(eng_va + ENG_OFF_CUR_TUT_SPRITES) + 0x24u);
                mem_w8(pop + 0x2Cu, 1);
                mem_w32(pop + 0x30u, 0u);
                mem_w32(pop + 0x34u, 0x14u);
                mem_w8(pop + 0x2Eu, 0);
                trigger_timeout_fx(eng_va);
                mem_w8(eng_va + 0x54u, 1);
            } else {
                uint32_t pop = mem_r32(mem_r32(eng_va + ENG_OFF_CUR_TUT_SPRITES) + 0x24u);
                if (mem_r8(pop + 0x2Cu) == 0 && mem_r8(eng_va + 0x0338u) != 0)
                    call_guest_fn(cpu, 0x1000E718u, eng_va, 0, 0, 0);
            }
        } else {
            for (uint32_t i = 0; i <= 3; i++) {
                uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
                if (mem_r8(s_va + 0xCFFu) == 0) continue;
                mem_w8(eng_va + 0x18F0u + i, (mem_r8(s_va + 0xC6Du) != 0) ? 1 : 0);
            }
        }
    }
    return true;
}

/* ================= 0x100161BC: CgameEngine::UpdateArenaFocusPoint ================= */

bool decomp_engine_update_arena_focus(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
    if (arena_va == 0) return true;

    CRenderer3D *r = GUEST_PTR(CRenderer3D, mem_r32(eng_va + ENG_OFF_RENDERER));
    TMatrix4x4 mat;
    memset(&mat, 0, sizeof(mat));
    mat4_set_rotate_y(&mat, -(r->iCamRotY + r->iCamShakeRotY));

    uint32_t view_idx = mem_r32(eng_va + 0x17A8u);
    uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + view_idx * 4u);

    int32_t grid_w = (int32_t)mem_r32(arena_va + 0x0Cu);
    TVector4 local_v = { 0, 0, (grid_w >> 3) << 12, FX_ONE };
    local_v.z = fx_mul(local_v.z, (TFixed)mem_r32(s_va + 0x130u));
    if (grid_w > 32) local_v.z = 0;

    TVector4 focus;
    mat4_mul_vec4(&mat, &focus, &local_v);
    focus.x += (TFixed)mem_r32(s_va + 0x12Cu);
    focus.y += (TFixed)mem_r32(s_va + 0x130u);
    focus.z += (TFixed)mem_r32(s_va + 0x134u);

    uint32_t saved_sp = cpu->r[13];
    uint32_t sp = saved_sp - 16u;
    cpu->r[13] = sp;
    memcpy(mem_ptr(sp), &focus, 16);
    call_guest_fn(cpu, 0x10043804u, arena_va, sp, 0, 0);
    cpu->r[13] = saved_sp;
    return true;
}

/* ================= 0x10016348: CgameEngine::DrawScene3D ================= */

bool decomp_engine_draw_scene3d(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);

    if (!g_interp_subframe && (int32_t)mem_r32(eng_va + ENG_OFF_STATE) == 2) {
        uint32_t local_idx = mem_r32(eng_va + 0x17A4u);
        uint32_t local_snake = mem_r32(eng_va + ENG_OFF_SNAKES + local_idx * 4u);
        if (mem_r8(local_snake + 0xCE4u) != 0) {
            r->iClearWhite = 1;
            r->iCamShakeX = (r->iCamShakeX == 512) ? -512 : 512;
        } else {
            r->iClearWhite = 0;
            r->iCamShakeX = 0;
        }
    }

    uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
    if (mem_r8(arena_va + 0xF3E7u) == 0) return true;

    uint32_t view_idx = mem_r32(eng_va + 0x17A8u);
    uint32_t view_snake = mem_r32(eng_va + ENG_OFF_SNAKES + view_idx * 4u);
    int32_t head_y = (int32_t)mem_r32(view_snake + 0x80u);
    mem_w32(arena_va + 8u, (head_y >= 0) ? 1u : 0u);

    call_guest_fn(cpu, 0x1003F08Cu, arena_va, rend_va, 0, 0);

    bool in_game = ((int32_t)mem_r32(eng_va + ENG_OFF_STATE) == 2);
    for (uint32_t i = 0; i <= 3; i++) {
        uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
        call_guest_fn(cpu, 0x100890B8u, s_va, rend_va, 0, 0);
        if (in_game)
            call_guest_fn(cpu, 0x100891B4u, s_va, rend_va, 0, 0);
    }
    return true;
}

/* ================= 0x10016508: CgameEngine::UpdateHudWidgets ================= */

bool decomp_engine_update_hud_widgets(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];

    call_guest_fn(cpu, 0x10039B74u, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER),
                  mem_r32(eng_va + 0x18B90u), 0, 0);

    uint32_t bbar = mem_r32(eng_va + ENG_OFF_BOOST_BAR);
    call_guest_fn(cpu, 0x1003999Cu, bbar, 0, 0, 0);

    uint32_t view_idx = mem_r32(eng_va + 0x17A8u);
    uint32_t view_snake = mem_r32(eng_va + ENG_OFF_SNAKES + view_idx * 4u);
    call_guest_fn(cpu, 0x10039810u, bbar, mem_r32(view_snake + 0xCBCu) << 12, 0, 0);

    uint32_t hbar = mem_r32(eng_va + ENG_OFF_HEALTH_BAR);
    if (mem_r8(view_snake + 0xC6Du) != 0) {
        call_guest_fn(cpu, 0x10039810u, hbar, 0u, 0, 0);
    } else {
        call_guest_fn(cpu, 0x1003999Cu, hbar, 0, 0, 0);
        call_guest_fn(cpu, 0x10039810u, hbar, mem_r32(view_snake + 0x180u) << 12, 0, 0);
    }

    uint32_t tut_arr = mem_r32(eng_va + ENG_OFF_CUR_TUT_SPRITES);
    for (uint32_t i = 0; i <= 10; i++) {
        uint32_t sp = mem_r32(tut_arr + i * 4u);
        if (mem_r8(sp + 0x2Cu) != 0)
            call_guest_fn(cpu, 0x1008D280u, sp, 0, 0, 0);
    }

    int32_t evt = (int32_t)mem_r32(view_snake + 0xCE8u);
    if (evt != -1) {
        uint32_t sp = mem_r32(tut_arr + (uint32_t)evt * 4u);
        mem_w8(sp + 0x2Cu, 1);
        mem_w32(sp + 0x30u, 0u);
        mem_w32(sp + 0x34u, (evt == 5 || evt == 9) ? 0x64u : 0x14u);
        mem_w8(sp + 0x2Eu, 0);
    }

    uint32_t pwr_arr = mem_r32(eng_va + ENG_OFF_POWERUP_SPRITES);
    for (uint32_t i = 0; i <= 2; i++) {
        uint32_t sp = mem_r32(pwr_arr + i * 4u);
        if (mem_r8(sp + 0x2Cu) != 0)
            call_guest_fn(cpu, 0x1008D280u, sp, 0, 0, 0);
    }

    if (mem_r8(eng_va + ENG_OFF_GAME_MODE) == 2) {
        int32_t best_wins = 0;
        int32_t leader = -1;
        for (int32_t i = 0; i <= 3; i++) {
            uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + (uint32_t)i * 4u);
            if (mem_r8(s_va + 0xCFFu) == 0) continue;
            int32_t w = (int32_t)mem_r32(s_va + 0xC3Cu);
            if (w > best_wins) {
                leader = i;
                best_wins = w;
            }
        }
        if (leader != (int32_t)mem_r32(eng_va + 0x60u)) {
            mem_w32(eng_va + 0x60u, (uint32_t)leader);
            engine_play_sfx_virt(cpu, eng_va, 3u, 1u);
        }
    }
    return true;
}

/* ================= Synthesized Localized HUD Banner Sprites ================= */

static uint32_t s_synth_banners[I18N_BANNER_COUNT];
static int      s_synth_lang = -1;
static uint32_t s_synth_eng_va = 0u;

void engine_free_synth_banners(Cpu *cpu) {
    for (int i = 0; i < I18N_BANNER_COUNT; i++) {
        uint32_t sp = s_synth_banners[i];
        if (sp != 0u) {
            if (cpu && mem_r32(sp) == VTABLE_CSPRITE) {
                uint32_t vtbl = mem_r32(sp);
                call_guest_fn(cpu, mem_r32(vtbl + 8u), sp, 3u, 0, 0);
            }
            s_synth_banners[i] = 0u;
        }
    }
    s_synth_lang = -1;
    s_synth_eng_va = 0u;
}

static uint32_t engine_get_synth_banner(Cpu *cpu, uint32_t eng_va, int cur_lang, int idx) {
    if (idx < 0 || idx >= I18N_BANNER_COUNT) return 0u;
    if (s_synth_lang != cur_lang || s_synth_eng_va != eng_va) {
        engine_free_synth_banners(cpu);
        s_synth_lang = cur_lang;
        s_synth_eng_va = eng_va;
    }
    uint32_t cached = s_synth_banners[idx];
    if (cached != 0u && mem_r32(cached) == VTABLE_CSPRITE) {
        return cached;
    }

    const char *btxt = i18n_banner(cur_lang, idx);
    if (!btxt || !btxt[0]) return 0u;

    uint16_t u16[64];
    int blen = (int)i18n_utf8_to_u16(btxt, u16, 64u);
    if (blen <= 0) return 0u;

    int W = 0, H = 0, nlines = 0;
    int line_off[2] = { 0, 0 }, line_len[2] = { 0, 0 };
    int line_w[2]   = { 0, 0 }, line_h[2]   = { 0, 0 };
    bool line_acc[2] = { false, false };
    banner_layout(u16, blen, &W, &H, &nlines, line_off, line_len, line_w, line_h, line_acc);
    if (W <= 0 || H <= 0 || nlines <= 0) return 0u;

    uint32_t spr_va = call_guest_fn(cpu, 0x1008BAF8u, (uint32_t)W, (uint32_t)H, 0, 0);
    if (spr_va == 0u) return 0u;

    CSprite *s = GUEST_PTR(CSprite, spr_va);
    s->iOriginX  = W >> 1;
    s->iOriginY  = H >> 1;
    s->iHasAlpha = 1;
    s->iVisible  = 0;

    uint32_t pix_va = mem_r32(s->iFrames);
    if (pix_va != 0u) {
        banner_rasterize(GUEST_PTR(uint16_t, pix_va), W, H, u16,
                         nlines, line_off, line_len, line_w, line_h, line_acc,
                         k_banner_top_rgb444[idx]);
    }

    s_synth_banners[idx] = spr_va;
    return spr_va;
}

/* ================= 0x10016704: CgameEngine::DrawHudOverlay ================= */

bool decomp_engine_draw_hud_overlay(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    if (mem_r8(eng_va + ENG_OFF_SPLASH_FLAG) == 0) return true;

    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    r->iField24C = 0;
    r->iSaveWorldVerts = 0;
    r->iIs3DMode = 0;
    mat4_set_scale(&r->iModelMatrix, FX_ONE);

    /* Center-stacked active tutorial/event popup banners */
    uint32_t tut_arr = mem_r32(eng_va + ENG_OFF_CUR_TUT_SPRITES);
    int cur_lang = (int)mem_r32(eng_va + ENG_OFF_LANG_ID);
    bool use_synth_banners = i18n_banner_use_text(cur_lang);
    int32_t total_h = 0;
    for (uint32_t i = 0; i <= 10; i++) {
        uint32_t sp = mem_r32(tut_arr + i * 4u);
        if (sp != 0 && mem_r32(sp + 0x1Cu) > 1u && mem_r8(sp + 0x2Cu) != 0 && mem_r8(sp + 0x2Du) == 0)
            total_h += 1 + (int32_t)mem_r32(mem_r32(tut_arr) + 0x20u);
    }

    int32_t y_cur = 0x3F - (total_h >> 1);
    for (uint32_t i = 0; i <= 10; i++) {
        uint32_t sp = mem_r32(tut_arr + i * 4u);
        if (sp != 0 && mem_r32(sp + 0x1Cu) > 1u && mem_r8(sp + 0x2Cu) != 0) {
            uint32_t draw_sp = sp;
            if (use_synth_banners) {
                uint32_t synth_sp = engine_get_synth_banner(cpu, eng_va, cur_lang, (int)i);
                if (synth_sp != 0u) {
                    mem_w8 (synth_sp + 0x2Cu, mem_r8 (sp + 0x2Cu)); /* iVisible */
                    mem_w8 (synth_sp + 0x2Du, mem_r8 (sp + 0x2Du)); /* iFading */
                    mem_w8 (synth_sp + 0x2Eu, mem_r8 (sp + 0x2Eu)); /* iFadeIn */
                    mem_w32(synth_sp + 0x30u, mem_r32(sp + 0x30u)); /* iFadeStep (zoom scale) */
                    mem_w32(synth_sp + 0x34u, mem_r32(sp + 0x34u)); /* iFadeDelay */
                    draw_sp = synth_sp;
                }
            }
            uint32_t stk[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 12u };
            call_guest_fn_stack(cpu, 0x10038B98u, rend_va, 0x58u, (uint32_t)y_cur, draw_sp, stk, 3);
            y_cur += 1 + (int32_t)mem_r32(draw_sp + 0x20u);
        }
    }

    uint8_t mode = mem_r8(eng_va + ENG_OFF_GAME_MODE);
    if (mode != 1) {
        call_guest_fn(cpu, 0x10039914u, mem_r32(eng_va + ENG_OFF_BOOST_BAR), rend_va, 0, 0);
        call_guest_fn(cpu, 0x10039914u, mem_r32(eng_va + ENG_OFF_HEALTH_BAR), rend_va, 0, 0);
    }
    call_guest_fn(cpu, 0x10039B1Cu, mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER), rend_va, 0, 0);

    /* Powerup window & held powerup icon */
    uint32_t local_idx = mem_r32(eng_va + 0x17A4u);
    uint32_t local_snake = mem_r32(eng_va + ENG_OFF_SNAKES + local_idx * 4u);
    int32_t held = (int32_t)mem_r32(local_snake + 0xC88u);
    uint32_t win_sp = mem_r32(eng_va + ENG_OFF_WINDOW_SPRITE);
    int32_t win_frame = (int32_t)mem_r32(win_sp + 0x28u);

    int32_t pt_top = gl_portrait_hud_top_shift();
    int32_t pt_bot = gl_portrait_hud_bot_shift();

    if (held != -1 || win_frame > 0) {
        int32_t ws = gl_widescreen_hud_shift();
        call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-3000, 0, 0);
        int32_t adv_win = 0;
        if (win_frame == 4 || win_frame == 5 || win_frame == 6) {
            if (win_frame == 4 || win_frame == 6) adv_win = 1;
            int32_t icon_idx = -1;
            if (held == 0x16000) icon_idx = 0;
            else if (held == 0x18000) icon_idx = 1;
            else if (held == 0x17000) icon_idx = 2;

            if (icon_idx >= 0) {
                uint32_t icon_sp = mem_r32(mem_r32(eng_va + ENG_OFF_POWERUP_SPRITES) + (uint32_t)icon_idx * 4u);
                uint32_t stk[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 12u };
                call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)(0x23 - ws), (uint32_t)(0xB8 + pt_bot), icon_sp, stk, 3);
                if (!g_interp_subframe)
                    call_guest_fn(cpu, 0x1008D280u, icon_sp, 0, 0, 0);
            } else {
                adv_win = 1;
            }
        } else {
            adv_win = 1;
        }
        uint32_t stk[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 12u };
        call_guest_fn_stack(cpu, 0x10038B98u, rend_va, (uint32_t)(0x23 - ws), (uint32_t)(0xB8 + pt_bot), win_sp, stk, 3);
        if (adv_win && !g_interp_subframe)
            call_guest_fn(cpu, 0x1008D280u, win_sp, 0, 0, 0);
    }

    if (mode == 0 || mode == 1) {
        if (mode == 0) {
            /* Single-player Evolver progress bar */
            uint32_t arena_va = mem_r32(eng_va + ENG_OFF_ARENA);
            int32_t req = (int32_t)mem_r32(arena_va + 0x2D8u);
            int32_t sh = 0;
            while (req > 0x2000) { sh++; req >>= 1; }
            int32_t got = (int32_t)mem_r32(local_snake + 0xC38u);
            TFixed frac = fx_div_recip(got << 12, req << 12) >> sh;
            TFixed crop = FX_ONE - frac;

            call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-3000, 0, 0);
            uint32_t stk3[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
            call_guest_fn_stack(cpu, 0x10038B98u, rend_va, 0x2Au, (uint32_t)(0x11 + pt_top),
                                mem_r32(eng_va + ENG_OFF_EVOLVER_EMPTY), stk3, 3);
            uint32_t stk4[4] = { mem_r32(eng_va + ENG_OFF_EVOLVER_FULL), 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
            call_guest_fn_stack(cpu, 0x10038A70u, rend_va, 0x2Au, (uint32_t)(0x11 + pt_top), (uint32_t)crop, stk4, 4);
        }

        call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-1000, 0, 0);
        r->iOverrideColor = 0x0FFFu;
        r->iUseOverrideColor = 1u;
        call_guest_fn(cpu, 0x10016F70u, eng_va, 5u, (uint32_t)(3 + pt_top), 1u);

        call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-3000, 0, 0);
        {
            uint32_t stk[4] = { mem_r32(local_snake + 0xC40u), 6u, 0xFFFFFFFFu, 12u };
            call_guest_fn_stack(cpu, 0x10038C98u, rend_va, 0x32u, (uint32_t)(8 + pt_top),
                                mem_r32(eng_va + ENG_OFF_BIGFATNUMBERS), stk, 4);
        }

        /* Multiplier string (top-right + optional combo zoom popup) */
        uint32_t saved_sp = cpu->r[13];
        uint32_t str_va = saved_sp - 16u;
        cpu->r[13] = str_va;
        call_guest_fn(cpu, 0x10089BA0u, local_snake, str_va, 0, 0);

        uint32_t vec_font = mem_r32(mem_r32(eng_va + ENG_OFF_MENU_MGR) + 0x284u);
        {
            uint32_t stk[4] = { vec_font, str_va, 0x0FFFu, 0u };
            call_guest_fn_stack(cpu, 0x10038508u, rend_va, 0x90u, (uint32_t)(3 + pt_top), (uint32_t)FX_ONE, stk, 4);
        }

        if (mem_r8(local_snake + 0xC5Du) != 0) {
            if (mem_r8(mem_r32(eng_va + ENG_OFF_COUNTDOWN_TIMER) + 0x24u) != 0) {
                if (!g_interp_subframe)
                    mem_w8(local_snake + 0xC5Du, 0);
            } else {
                TFixed sc = (TFixed)mem_r32(local_snake + 0xC60u);
                TFixed vel = (TFixed)mem_r32(local_snake + 0xC64u);
                if (!g_interp_subframe) {
                    mem_w32(local_snake + 0xC60u, (uint32_t)(sc + vel));
                    mem_w32(local_snake + 0xC64u, (uint32_t)(vel + 0x800));
                }

                int32_t shade = ((sc + 0xFFF) >> 12) + 7;
                if (shade >= 15) shade = 15;
                uint32_t col = (uint32_t)(shade | (shade << 4) | (shade << 8));
                int32_t dx = fx_trunc_zero(sc * 10);
                int32_t dy = fx_trunc_zero(sc * 5);

                uint32_t stk[4] = { vec_font, str_va, col, 0u };
                call_guest_fn_stack(cpu, 0x10038508u, rend_va, (uint32_t)(0x58 - dx), (uint32_t)(0x67 - dy),
                                    (uint32_t)sc, stk, 4);

                if (!g_interp_subframe && (TFixed)mem_r32(local_snake + 0xC60u) > 0x3C000) {
                    mem_w8(local_snake + 0xC5Du, 0);
                    mem_w32(local_snake + 0xC60u, (uint32_t)FX_ONE);
                }
            }
        }
        cpu->r[13] = saved_sp;
    } else if (mode == 2) {
        /* Multiplayer scores HUD */
        call_guest_fn(cpu, 0x1002D0E8u, rend_va, (uint32_t)-3000, 0, 0);
        int32_t opp_scores[4] = { -1, -1, -1, -1 };
        int32_t opp_ids[4]    = { -1, -1, -1, -1 };
        uint32_t local_score = 0;
        uint32_t opp_cnt = 0;

        for (uint32_t i = 0; i <= 3; i++) {
            uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + i * 4u);
            if (mem_r8(s_va + 0xCFFu) == 0) continue;
            if (i == local_idx) {
                local_score = mem_r32(s_va + 0xC40u);
            } else {
                opp_ids[opp_cnt] = (int32_t)i;
                opp_scores[opp_cnt] = (int32_t)mem_r32(s_va + 0xC40u);
                opp_cnt++;
            }
        }

        uint32_t vec_font = mem_r32(mem_r32(eng_va + ENG_OFF_MENU_MGR) + 0x284u);
        int32_t ws = gl_widescreen_hud_shift();
        {
            uint32_t stk[5] = { vec_font, local_score, 5u, 0xFFFFu, 0u };
            call_guest_fn_stack(cpu, 0x10038700u, rend_va, (uint32_t)(4 - ws), (uint32_t)(5 + pt_top), 0x2000u, stk, 5);
        }

        int32_t y_opp = ((30 - (int32_t)(opp_cnt * 10u)) >> 1) + 5 + pt_top;
        for (uint32_t i = 0; i < opp_cnt; i++) {
            if (opp_scores[i] == -1) continue;
            uint32_t col = mem_r32(eng_va + 0x1850u + (uint32_t)opp_ids[i] * 4u);
            uint32_t stk[4] = { (uint32_t)opp_scores[i], 5u, col, 0xFFFFFFFFu };
            call_guest_fn_stack(cpu, 0x10038C98u, rend_va, (uint32_t)(0x7F + ws), (uint32_t)y_opp,
                                mem_r32(eng_va + ENG_OFF_FATNUMBERS), stk, 4);
            y_opp += 10;
        }
        call_guest_fn(cpu, 0x10016F70u, eng_va, (uint32_t)(5 - ws), (uint32_t)(0x1E + pt_top), 0u);
    }

    r->iField24C = 0;
    return true;
}

/* ================= 0x10016F70: CgameEngine::DrawFloatingScores ================= */

static inline TFixed shift_x_for_digits(TFixed x_fp, int32_t val, uint32_t do_shift) {
    if (!do_shift) return x_fp;
    if (val <= 9) return x_fp + 0xA000;
    if (val <= 99) return x_fp + 0x5000;
    if (val > 1000) return x_fp - 0x5000;
    return x_fp;
}

bool decomp_engine_draw_floating_scores(Cpu *cpu) {
    uint32_t eng_va = cpu->r[0];
    int32_t x_px = (int32_t)cpu->r[1];
    TFixed y_fp = ((TFixed)cpu->r[2]) << 12;
    uint32_t do_shift = cpu->r[3];

    uint32_t view_idx = mem_r32(eng_va + 0x17A8u);
    uint32_t s_va = mem_r32(eng_va + ENG_OFF_SNAKES + view_idx * 4u);
    uint32_t rend_va = mem_r32(eng_va + ENG_OFF_RENDERER);
    uint32_t fade_black = mem_r32(rend_va + 0x268u);
    uint32_t vec_font = mem_r32(mem_r32(eng_va + ENG_OFF_MENU_MGR) + 0x284u);

    /* 1. Primary score counter (iTotalScore @ snake+0xA50) */
    if (mem_r32(s_va + 0xB28u) != 0) {
        uint32_t sc_va = s_va + 0xA50u;
        int32_t cur_val = (int32_t)mem_r32(s_va + 0xB34u);
        TFixed x_fp = shift_x_for_digits(x_px << 12, cur_val, do_shift);

        int32_t disp_val = (int32_t)mem_r32(sc_va + 0xE4u);
        if (disp_val < 1) disp_val = 1;
        {
            uint32_t stk[5] = { vec_font, (uint32_t)disp_val, 0u, 0xFFFFFFFFu, 0u };
            call_guest_fn_stack(cpu, 0x10038700u, rend_va,
                                (uint32_t)fx_trunc_zero(x_fp), (uint32_t)fx_trunc_zero(y_fp),
                                (uint32_t)FX_ONE, stk, 5);
        }

        uint32_t head = mem_r32(sc_va + 0xCCu);
        uint32_t tail = mem_r32(sc_va + 0xD0u);
        int32_t cnt = (head > tail) ? (int32_t)(tail - (head - 16u)) : (int32_t)(tail - head);

        if (cnt != 0) {
            for (int32_t i = 0; i < cnt; i++) {
                uint32_t slot = ((uint32_t)i + mem_r32(sc_va + 0xCCu)) & 0xFu;
                int32_t val = (int32_t)mem_r32(sc_va + 8u + slot * 4u);
                if (val == 0) break;

                TFixed age = (TFixed)mem_r32(sc_va + 0x88u + slot * 4u);
                if (age > FX_ONE) {
                    TFixed t = 0x2000 - age;
                    TFixed px = 0x1C000 - fx_mul(t, 0x1C000 - x_fp);
                    TFixed py = 0x53000 - fx_mul(t, 0x53000 - y_fp);
                    int32_t fade_lv = fx_trunc_zero(0x10000 - (((age - FX_ONE) << 4) >> 1));
                    if (fade_lv < 0) fade_lv = 0;
                    if (fade_lv > 15) fade_lv = 15;
                    uint32_t col = mem_r16(fade_black + (((uint32_t)fade_lv << 12) | 0xFFFu) * 2u);
                    if (col != 0) {
                        TFixed scale = ((3 * (age - FX_ONE)) / 2) + FX_ONE;
                        uint32_t stk[5] = { vec_font, (uint32_t)val, 0u, col, 0u };
                        call_guest_fn_stack(cpu, 0x10038700u, rend_va,
                                            (uint32_t)(px >> 12), (uint32_t)(py >> 12),
                                            (uint32_t)scale, stk, 5);
                    }
                }
            }
        }
        y_fp += 0xA000;
    }

    /* 2. Secondary/bonus score counter (iBonusScore @ snake+0xB5C) */
    if (engine_is_mp_active(eng_va)) {
        uint32_t b_head = mem_r32(s_va + 0xC28u);
        if (mem_r32(s_va + 0xB64u + b_head * 4u) != 0)
            mem_w32(s_va + 0xC34u, 16u);
    }

    if (mem_r32(s_va + 0xC34u) == 0) return true;

    uint32_t bc_va = s_va + 0xB5Cu;
    uint32_t head = mem_r32(bc_va + 0xCCu);
    uint32_t tail = mem_r32(bc_va + 0xD0u);
    int32_t cnt = (head > tail) ? (int32_t)(tail - (head - 16u)) : (int32_t)(tail - head);

    if (cnt != 0) {
        for (int32_t i = 0; i < cnt; i++) {
            uint32_t slot = ((uint32_t)i + mem_r32(bc_va + 0xCCu)) & 0xFu;
            int32_t val = (int32_t)mem_r32(bc_va + 8u + slot * 4u);
            if (val == 0) break;

            TFixed x_fp = shift_x_for_digits(x_px << 12, val, do_shift);
            uint32_t base_col = mem_r32(bc_va + 0x48u + slot * 4u);
            if (base_col == 0) continue;

            TFixed age = (TFixed)mem_r32(bc_va + 0x88u + slot * 4u);
            TFixed t = 0x2000 - age;
            TFixed px = 0x1C000 - fx_mul(t, 0x1C000 - x_fp);
            TFixed py = 0x53000 - fx_mul(t, 0x53000 - y_fp);
            int32_t fade_lv = fx_trunc_zero(0x10000 - (((age - FX_ONE) << 4) >> 1));
            if (fade_lv < 0) fade_lv = 0;
            if (fade_lv > 15) fade_lv = 15;
            uint32_t lut_idx = ((uint32_t)fade_lv << 12) | (base_col & 0xFFFu);
            uint32_t col = (uint32_t)mem_r16(fade_black + lut_idx * 2u) | (base_col & 0xF000u);

            TFixed scale = ((3 * (age - FX_ONE)) / 2) + FX_ONE;
            uint32_t stk[5] = { vec_font, (uint32_t)val, 0u, col, 0u };
            call_guest_fn_stack(cpu, 0x10038700u, rend_va,
                                (uint32_t)(px >> 12), (uint32_t)(py >> 12),
                                (uint32_t)scale, stk, 5);
            if (age == FX_ONE)
                y_fp += 0xA000;
        }
    } else {
        int32_t val = (int32_t)mem_r32(bc_va + 0x00u);
        uint32_t col = mem_r32(bc_va + 0x04u);
        TFixed x_fp = shift_x_for_digits(x_px << 12, val, do_shift);
        if (col != 0) {
            uint32_t stk[5] = { vec_font, (uint32_t)val, 0u, col, 0u };
            call_guest_fn_stack(cpu, 0x10038700u, rend_va,
                                (uint32_t)fx_trunc_zero(x_fp), (uint32_t)fx_trunc_zero(y_fp),
                                (uint32_t)FX_ONE, stk, 5);
        }
    }
    return true;
}

/* ================= 0x100176FC: CgameEngine::HideAllPopupSprites ================= */

bool decomp_engine_hide_popup_sprites(Cpu *cpu) {
    uint32_t arr = mem_r32(cpu->r[0] + ENG_OFF_CUR_TUT_SPRITES);
    for (uint32_t i = 0; i <= 10; i++) {
        uint32_t sp = mem_r32(arr + i * 4u);
        if (sp != 0) {
            mem_w8(sp + 0x25u, 0);
            mem_w8(sp + 0x2Cu, 0);
        }
    }
    return true;
}
