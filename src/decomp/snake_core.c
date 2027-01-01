/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Core Gameplay:
 *   - CTrigger (0x1007DD18..0x1007DF24, 3 funcs)
 *   - CSnake core lifecycle, input, AI, movement, spline turning, collisions,
 *     powerups, scoring, CScoreCounter, TSnakeNode (56 funcs)
 */
#include "snake.h"
#include "math3d.h"
#include "arena.h"
#include "bix_hud.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/interp.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Controls Lab Sidecar State (Host-Only, Preserves sizeof(CSnake)) ================= */

typedef struct SnakeCtrlExt {
    uint8_t  latched_press[9];     /* pressed between 21.33Hz ticks, awaiting ProcessInput */
    uint8_t  rel_queue_side[2];    /* 0 = key 0 (Left), 1 = key 1 (Right) */
    uint8_t  rel_queue_wide[2];    /* key 4 (hex wide/sharp modifier) held at press time */
    int      rel_queue_len;        /* 0..2 */
    int32_t  abs_queue_dir[2];     /* absolute arena directions for 4-Way Fixed Cam */
    int      abs_queue_len;        /* 0..2 */
    uint8_t  fourway_down[4];      /* 0=Left, 1=Right, 2=Up, 3=Down currently held */
    int      fourway_last;         /* most recently pressed 4-way index (0..3, -1=none) */
    uint8_t  grace_used_this_tile; /* prevent double corner-grace snap on one tile */
    uint8_t  prev_tile_had_event;  /* true if current tile entry already triggered pickup/combo/pad */
    uint8_t  fresh_turn_press;     /* 1 if a new rising-edge manual turn arrived since last ProcessInput */
    uint8_t  grace_eligible;       /* 1 only if a brand-new turn arrived at iSubStep 1..ctrl_corner_grace */
    uint8_t  t0_pivot_armed;       /* 1 on the T0 tick while visual head approaches iHeadNode center */
    uint8_t  t0_pivot_pending;     /* 1 on T1 sub=0 when a turn arrived during T0 visual-approach window */
} SnakeCtrlExt;

static SnakeCtrlExt s_ctrl_ext[4];

void snake_ctrl_reset(int32_t player_idx) {
    if (player_idx < 0 || player_idx >= 4) {
        memset(s_ctrl_ext, 0, sizeof(s_ctrl_ext));
        for (int i = 0; i < 4; i++) s_ctrl_ext[i].fourway_last = -1;
        return;
    }
    memset(&s_ctrl_ext[player_idx], 0, sizeof(s_ctrl_ext[player_idx]));
    s_ctrl_ext[player_idx].fourway_last = -1;
}

static inline SnakeCtrlExt *snake_ext(const CSnake *s) {
    int idx = (s && s->iPlayerIdx < 4) ? (int)s->iPlayerIdx : 0;
    return &s_ctrl_ext[idx];
}

static inline bool snake_is_human_active(const CSnake *s) {
    if (!s || s->iIsAI || s->iPlaybackMode || s->iGhostMode) return false;
    /* In Multiplayer lockstep (game_mode >= 2), all peers must run the exact same
     * original Symbian steering rules to prevent simulation desync across devices. */
    if (s->iEngine && mem_r8(s->iEngine + 0x17ACu) >= 2u) return false;
    return true;
}

bool snake_is_t0_pivot_armed(const CSnake *s) {
    if (!g_cfg.ctrl_low_latency || !snake_is_human_active(s)) return false;
    if (!s->iActive || s->iDying || s->iDead || s->iFlipping || s->iSubStep != 0) return false;
    return snake_ext(s)->t0_pivot_armed != 0;
}

static int32_t snake_apply_relative_turn(int32_t dir, bool turn_left, bool wide) {
    if (turn_left) {
        if (wide) {
            switch (dir) {
                case 1: return 4;   case 2: return 8;   case 4: return 2;   case 8: return 1;
                case 0x81: return 0x86; case 0x82: return 0x83; case 0x83: return 0x85;
                case 0x84: return 0x81; case 0x85: return 0x82; case 0x86: return 0x84;
                default: return dir;
            }
        } else {
            switch (dir) {
                case 1: return 4;   case 2: return 8;   case 4: return 2;   case 8: return 1;
                case 0x81: return 0x85; case 0x82: return 0x84; case 0x83: return 0x81;
                case 0x84: return 0x83; case 0x85: return 0x86; case 0x86: return 0x82;
                default: return dir;
            }
        }
    } else {
        if (wide) {
            switch (dir) {
                case 1: return 8;   case 2: return 4;   case 4: return 1;   case 8: return 2;
                case 0x81: return 0x84; case 0x82: return 0x85; case 0x83: return 0x82;
                case 0x84: return 0x86; case 0x85: return 0x83; case 0x86: return 0x81;
                default: return dir;
            }
        } else {
            switch (dir) {
                case 1: return 8;   case 2: return 4;   case 4: return 1;   case 8: return 2;
                case 0x81: return 0x83; case 0x82: return 0x86; case 0x83: return 0x84;
                case 0x84: return 0x82; case 0x85: return 0x81; case 0x86: return 0x85;
                default: return dir;
            }
        }
    }
}

static TFixed snake_dir_to_yaw(int32_t dir) {
    switch (dir) {
        case 1:    return 0;
        case 2:    return 0x800;
        case 4:
        case 0x81: return 0x400;
        case 8:
        case 0x82: return -0x400;
        case 0x83: return 0x155;
        case 0x84: return -0x155;
        case 0x85: return 0x6AB;
        case 0x86: return -0x6AB;
        default:   return 0;
    }
}

static int32_t snake_resolve_4way_dir(const CSnake *s, int32_t dir4, TFixed cam_yaw, int32_t ref_dir) {
    if (!s || s->iArena == 0) return 0;
    const CArena *a = GUEST_PTR(const CArena, s->iArena);
    bool top = (s->iHeadNode.iGridPos.y > 0);
    bool is_hex = (a->iGridType == 3);

    TFixed target_yaw = cam_yaw;
    switch (dir4) {
        case 0: target_yaw = cam_yaw + (top ?  0x400 : -0x400); break; /* Screen Left */
        case 1: target_yaw = cam_yaw + (top ? -0x400 :  0x400); break; /* Screen Right */
        case 2: target_yaw = cam_yaw;                           break; /* Screen Up */
        case 3: target_yaw = cam_yaw + 0x800;                   break; /* Screen Down */
        default: return 0;
    }

    static const int32_t sq_dirs[4]  = { 1, 2, 4, 8 };
    static const int32_t hex_dirs[6] = { 0x81, 0x82, 0x83, 0x84, 0x85, 0x86 };
    const int32_t *cands = is_hex ? hex_dirs : sq_dirs;
    int n_cands = is_hex ? 6 : 4;

    TFixed ref_yaw = snake_dir_to_yaw(ref_dir);
    int32_t best_dir = 0;
    int32_t best_err = 0x7FFFFFFF;
    int32_t best_ref_err = 0x7FFFFFFF;

    for (int i = 0; i < n_cands; i++) {
        int32_t d = cands[i];
        TFixed dy = snake_dir_to_yaw(d);
        TFixed ref_diff = math_angle_diff(ref_yaw, dy);
        if (ref_diff < 0) ref_diff = -ref_diff;
        /* Never reverse 180 degrees directly into own neck */
        if (ref_diff > 0x700) continue;

        TFixed err = math_angle_diff(target_yaw, dy);
        if (err < 0) err = -err;
        if (err < best_err || (err == best_err && ref_diff < best_ref_err)) {
            best_err = err;
            best_ref_err = ref_diff;
            best_dir = d;
        }
    }
    /* Reject if desired direction was the forbidden 180-degree opposite (valid Square=0 deg, Hex<=30 deg) */
    if (best_dir == 0 || best_err > 0x280) return 0;
    return best_dir;
}

static void snake_rel_queue_push(SnakeCtrlExt *ext, uint8_t side, uint8_t wide, bool allow_two) {
    if (!allow_two) {
        ext->rel_queue_side[0] = side;
        ext->rel_queue_wide[0] = wide;
        ext->rel_queue_len = 1;
        return;
    }
    if (ext->rel_queue_len < 2) {
        ext->rel_queue_side[ext->rel_queue_len] = side;
        ext->rel_queue_wide[ext->rel_queue_len] = wide;
        ext->rel_queue_len++;
    } else {
        ext->rel_queue_side[1] = side;
        ext->rel_queue_wide[1] = wide;
    }
}

static void snake_abs_queue_push(SnakeCtrlExt *ext, int32_t dir, bool allow_two) {
    if (!allow_two) {
        ext->abs_queue_dir[0] = dir;
        ext->abs_queue_len = 1;
        return;
    }
    if (ext->abs_queue_len < 2) {
        ext->abs_queue_dir[ext->abs_queue_len++] = dir;
    } else {
        ext->abs_queue_dir[1] = dir;
    }
}

/* ================= RODATA Constants ================= */

/* 0x10099E74: Player colors (12-bit RGB444: orange, blue, green, magenta) */
static const uint32_t kPlayerColors[4] = {
    0x0F60u, 0x009Fu, 0x01F0u, 0x0E0Fu
};

/* 0x10099E84: Snake segment tube triangle strip indices (30 indices = 10 tris) */
static const uint32_t kSegIndices[30] = {
    0, 1, 5,  5, 1, 6,  1, 2, 6,  6, 2, 7,  7, 2, 3,
    7, 3, 8,  8, 3, 4,  4, 9, 8,  4, 0, 9,  9, 0, 5
};

/* ================= Internal Guest Call Helpers ================= */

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
                                    const uint32_t *stk, int nstk) {
    uint32_t saved[6] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[13], cpu->r[14] };
    if (nstk > 0) {
        cpu->r[13] -= (uint32_t)(nstk * 4);
        for (int i = 0; i < nstk; i++)
            mem_w32(cpu->r[13] + (uint32_t)(i * 4), stk[i]);
    }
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

static inline float u32_as_f32(uint32_t u) {
    float f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static inline TFixed fx_div_recip(TFixed val, TFixed denom) {
    int32_t k = (int32_t)(0x40000000 / denom);
    return (TFixed)(((int64_t)val * (int64_t)k) >> 18);
}

static inline int32_t fp12_trunc_arm(TFixed v) {
    return (v < 0) ? (((v - 1) >> 12) + 1) : (v >> 12);
}

static inline void vec4_set(TVector4 *v, TFixed x, TFixed y, TFixed z) {
    v->x = x; v->y = y; v->z = z; v->w = FX_ONE;
}

static inline bool vec3_eq(const TVector4 *a, const TVector4 *b) {
    return a->x == b->x && a->y == b->y && a->z == b->z;
}

static inline TSnakeNode *snake_ring(const CSnake *s) {
    return GUEST_PTR(TSnakeNode, s->iRingBuf);
}

static inline TSnakeNode *snake_saved_ring(const CSnake *s) {
    return GUEST_PTR(TSnakeNode, s->iSavedRing);
}

/* ================= CTrigger (0x1007DD18..0x1007DF24) ================= */

/* 0x1007DD18: CTrigger::SetStartTick */
bool decomp_trigger_set_start(Cpu *cpu) {
    CTrigger *t = GUEST_PTR(CTrigger, cpu->r[0]);
    uint32_t tick = cpu->r[1];
    t->iNowTick = tick;
    t->iStartTick = tick;
    return true;
}

/* 0x1007DD24: CTrigger::Update */
bool decomp_trigger_update(Cpu *cpu) {
    CTrigger *t = GUEST_PTR(CTrigger, cpu->r[0]);
    uint32_t tick = cpu->r[1];
    if (!t->iEnabled) return true;

    t->iNowTick = tick;
    int32_t elapsed = (int32_t)((uint32_t)(tick - t->iStartTick) >> 6);

    switch (t->iType) {
        case 0:
            call_guest_fn(cpu, 0x100950ECu, 0x10099DC0u, 0, 0, 0);
            break;
        case 1:
            if (t->iScriptable != 0)
                t->iFired = mem_r8(t->iScriptable + 4u);
            break;
        case 2: {
            int32_t cond = 1;
            int32_t fired = 0;
            if (t->iScriptable != 0) {
                uint32_t vtbl = mem_r32(t->iScriptable + 0x0Cu);
                uint32_t ret = call_guest_fn(cpu, mem_r32(vtbl + 0x1Cu),
                                             t->iScriptable, 0, 0, 0);
                cond = (ret & 0xFFu) ? 1 : 0;
            }
            if (cond != 0 && elapsed >= t->iCurTime)
                fired = 1;
            if (fired != 0)
                t->iFired = 1;
            break;
        }
        case 3:
            if (t->iCurCount >= t->iTargetCount) {
                t->iFired = 1;
            } else if (t->iScriptable != 0) {
                t->iFired = mem_r8(t->iScriptable + 4u);
            }
            break;
        default:
            break;
    }
    return true;
}

/* 0x1007DE0C: CTrigger::SetActive */
bool decomp_trigger_set_active(Cpu *cpu) {
    CTrigger *t = GUEST_PTR(CTrigger, cpu->r[0]);
    int32_t active = (int32_t)cpu->r[1];
    uint32_t arena_va = cpu->r[2];
    uint32_t tick = cpu->r[3];

    if (!t->iEnabled) return true;

    if (t->iActive == 0 && active != 0) {
        if (t->iType == 2) {
            if (t->iMinTime == t->iMaxTime) {
                t->iCurTime = t->iMinTime;
            } else {
                int32_t range = t->iMaxTime - t->iMinTime;
                int32_t rnd = 0;
                if (range > 1) {
                    uint32_t eng = mem_r32(arena_va + 0xF3E0u);
                    int32_t rval = (int32_t)call_guest_fn(cpu, 0x1009300Cu,
                                                          eng + 0x1D08u, 0, 0, 0);
                    rnd = (int32_t)call_guest_fn(cpu, 0x1009301Cu,
                                                 (uint32_t)rval, (uint32_t)range, 0, 0);
                }
                t->iCurTime = t->iMinTime + rnd;
            }
            t->iStartTick = tick;
        } else if (t->iType == 3) {
            t->iCurCount = 0;
        }
    }

    t->iActive = active;
    t->iFired = 0;
    if (t->iScriptable != 0) {
        uint32_t vtbl = mem_r32(t->iScriptable + 0x0Cu);
        call_guest_fn(cpu, mem_r32(vtbl + 8u), t->iScriptable, (uint32_t)active, 0, 0);
    }
    if (t->iActive != 0 && t->iType == 3) {
        t->iCurCount++;
    }
    return true;
}

/* ================= TSnakeNode & CScoreCounter (0x10089BC8..0x1008A110) ================= */

void snakenode_reset(TSnakeNode *n) {
    vec4_set(&n->iWorldPos, 0, 0, 0);
    vec4_set(&n->iGridPos, 0, 0, 0);
    vec4_set(&n->iRot, 0, 0, 0);
    vec4_set(&n->iPosDelta, 0, 0, 0);
    vec4_set(&n->iRotDelta, 0, 0, 0);
    n->iFlags = 0;
}

/* 0x1008A110: TSnakeNode::Reset */
bool decomp_snakenode_reset(Cpu *cpu) {
    snakenode_reset(GUEST_PTR(TSnakeNode, cpu->r[0]));
    return true;
}

/* 0x10089EFC: TSnakeNode::DebugPrint */
bool decomp_snakenode_debug_print(Cpu *cpu) {
    /* Formats 12 floats + flags and calls debug no-op sub_100950EC */
    TSnakeNode *n = GUEST_PTR(TSnakeNode, cpu->r[0]);
    call_guest_fn(cpu, 0x100950ECu, 0x1009A028u, n->iFlags, 0, 0);
    return true;
}

void score_reset(CScoreCounter *sc) {
    memset(sc->iPopupVals, 0, 0x40);
    memset(sc->iPopupScales, 0, 0x40);
    sc->iPopupHead = 0;
    sc->iPopupTail = 0;
    sc->iTotalScore = 0;
    sc->iDisplayScore = 0;
    sc->iRawScore = 0;
    sc->iMultiplier = 1;
    sc->iMaxMultiplier = 1;
    sc->iPopupTimer = 0;
    sc->iAddedThisTick = 0;
    sc->iLastPoints = 0;
    sc->iLastColor = 0xFFFFu;
    sc->iFlashTimer = 0;
    sc->iEnabled = 1;
}

void score_update(CScoreCounter *sc) {
    if (sc->iFlashTimer != 0)
        sc->iFlashTimer--;
    if (sc->iPopupTimer != 0)
        sc->iPopupTimer--;

    if (sc->iPopupTimer == 0) {
        sc->iPopupTimer = 16;
        if (sc->iPopupVals[sc->iPopupHead] != 0) {
            sc->iPopupVals[sc->iPopupHead] = 0;
            sc->iPopupHead = (sc->iPopupHead + 1) & 15;
        }
    }

    if (sc->iDisplayScore != sc->iTotalScore) {
        if ((uint32_t)sc->iFlashTimer <= 15u)
            sc->iFlashTimer = 16;
        int32_t diff = sc->iTotalScore - sc->iDisplayScore;
        int32_t shift = 0;
        uint32_t mask = 0x80u;
        uint32_t mult = (uint32_t)sc->iMultiplier;
        do {
            mask >>= 1;
            if (mult > mask) shift++;
        } while (mask != 0);

        int32_t step = diff >> shift;
        if (step == 0)
            sc->iDisplayScore = sc->iTotalScore;
        else
            sc->iDisplayScore += step;

        if (step > 0) {
            if (sc->iDisplayScore > sc->iTotalScore)
                sc->iDisplayScore = sc->iTotalScore;
        } else {
            if (sc->iDisplayScore < sc->iTotalScore)
                sc->iDisplayScore = sc->iTotalScore;
        }
    }

    for (int i = 0; i < 16; i++) {
        if (sc->iPopupScales[i] > FX_ONE)
            sc->iPopupScales[i] -= 0x200;
    }
    sc->iAddedThisTick = 0;
}

void score_add(CScoreCounter *sc, int32_t points, uint32_t color, int32_t show_popup) {
    if (!sc->iEnabled || points == 0) return;

    if (sc->iAddedThisTick != 0)
        score_update(sc);

    int32_t scaled = points * sc->iMultiplier;
    sc->iLastPoints = scaled;
    sc->iLastColor = color;

    if (show_popup != 0) {
        uint32_t h = (uint32_t)sc->iPopupHead;
        uint32_t t = (uint32_t)sc->iPopupTail;
        uint32_t count = (h > t) ? (t - (h - 16u)) : (t - h);
        if (count == 0)
            sc->iPopupTimer = 16;

        sc->iRawScore += points;
        sc->iTotalScore += scaled;
        sc->iPopupVals[sc->iPopupTail] = scaled;
        sc->iPopupScales[sc->iPopupTail] = 0x2000;
        sc->iPopupColors[sc->iPopupTail] = color;
        sc->iPopupTail = (sc->iPopupTail + 1) & 15;
        sc->iFlashTimer = 32;
    } else {
        sc->iRawScore += points;
        sc->iTotalScore += scaled;
    }

    if (sc->iRawScore < 0) sc->iRawScore = 0;
    if (sc->iTotalScore < 0) sc->iTotalScore = 0;
    sc->iAddedThisTick = 1;
}

/* 0x10089BC8: CScoreCounter::CScoreCounter */
bool decomp_score_ctor(Cpu *cpu) {
    CScoreCounter *sc = GUEST_PTR(CScoreCounter, cpu->r[0]);
    for (int i = 0; i < 16; i++) sc->iPopupScales[i] = 0;
    score_reset(sc);
    return true;
}

/* 0x10089C00: CScoreCounter::~CScoreCounter */
bool decomp_score_dtor(Cpu *cpu) {
    if (cpu->r[1] & 1u)
        guest_free(cpu->r[0]);
    return true;
}

/* 0x10089C2C: CScoreCounter::Reset */
bool decomp_score_reset(Cpu *cpu) {
    score_reset(GUEST_PTR(CScoreCounter, cpu->r[0]));
    return true;
}

/* 0x10089C9C: CScoreCounter::Add */
bool decomp_score_add(Cpu *cpu) {
    score_add(GUEST_PTR(CScoreCounter, cpu->r[0]),
              (int32_t)cpu->r[1], cpu->r[2], (int32_t)cpu->r[3]);
    return true;
}

/* 0x10089DC0: CScoreCounter::Update */
bool decomp_score_update(Cpu *cpu) {
    score_update(GUEST_PTR(CScoreCounter, cpu->r[0]));
    return true;
}

/* ================= CSnake Internal Helpers ================= */

bool snake_has_powerup(const CSnake *s, int32_t powerup_id) {
    for (int i = 0; i < 4; i++) {
        if (s->iActivePowerups[i] == powerup_id)
            return true;
    }
    return false;
}

static int32_t snake_get_powerup_timer(const CSnake *s, int32_t powerup_id) {
    for (int i = 0; i < 4; i++) {
        if (s->iActivePowerups[i] == powerup_id)
            return s->iPowerupTimers[i];
    }
    return 0;
}

static bool snake_is_invuln(const CSnake *s) {
    return (s->iGhostMode != 0) || (s->iSpawnInvuln > 0);
}

static void snake_play_sfx(Cpu *cpu, CSnake *s, int32_t sfx_id, int32_t loop_flag) {
    if (s->iDying != 0 && sfx_id != 1) return;
    if (sfx_id == 1) {
        uint32_t playing = call_guest_fn(cpu, 0x1000B738u, s->iEngine, 1, 0, 0);
        if (playing & 0xFFu) return;
    }
    uint32_t local_idx = mem_r32(s->iEngine + 0x17A8u);
    if (local_idx != (uint32_t)s->iPlayerIdx) return;
    if (s->iGhostMode != 0) return;

    if (loop_flag != 0) {
        uint32_t playing = call_guest_fn(cpu, 0x1000B738u, s->iEngine, (uint32_t)sfx_id, 0, 0);
        if (playing & 0xFFu) return;
        uint32_t audio_iface = s->iEngine + 4u;
        uint32_t vtbl = mem_r32(audio_iface);
        call_guest_fn(cpu, mem_r32(vtbl + 0x20u), audio_iface, (uint32_t)sfx_id, 0xFFu, 0);
    } else {
        uint32_t audio_iface = s->iEngine + 4u;
        uint32_t vtbl = mem_r32(audio_iface);
        call_guest_fn(cpu, mem_r32(vtbl + 0x20u), audio_iface, (uint32_t)sfx_id, 1u, 0);
    }
}

static void snake_set_dir_angles(CSnake *s, int32_t dir) {
    if (s->iDeltaNode.iGridPos.y != 0) {
        s->iFlipping = 1;
        s->iFlipStep = 0;
        s->iTargetNode.iRot.x = (s->iDeltaNode.iGridPos.y > 0) ? 0x400 : 0xC00;
    } else {
        s->iTargetNode.iRot.x = (s->iTargetNode.iGridPos.y > 0) ? 0 : 0x800;
        if (s->iHeadNode.iRot.x != s->iTargetNode.iRot.x) {
            s->iFlipping = 1;
            s->iFlipStep = 0;
        }
    }

    switch (dir) {
        case 1:    s->iTargetNode.iRot.y = 0;       break;
        case 2:    s->iTargetNode.iRot.y = 0x800;   break;
        case 4:
        case 0x81: s->iTargetNode.iRot.y = 0x400;   break;
        case 8:
        case 0x82: s->iTargetNode.iRot.y = -0x400;  break;
        case 0x83: s->iTargetNode.iRot.y = 0x155;   break;
        case 0x84: s->iTargetNode.iRot.y = -0x155;  break;
        case 0x85: s->iTargetNode.iRot.y = 0x6AB;   break;
        case 0x86: s->iTargetNode.iRot.y = -0x6AB;  break;
        default:   break;
    }
}

static void snake_wrapped_delta(const CSnake *s, TVector4 *out,
                                const TVector4 *dst, const TVector4 *src) {
    const CArena *a = GUEST_PTR(CArena, s->iArena);
    out->x = dst->x - src->x;
    out->y = dst->y - src->y;
    out->z = dst->z - src->z;
    out->w = FX_ONE;

    int32_t hw = (a->iWidth >> 1) << 12;
    if (out->x > hw)
        out->x -= (a->iWidth << 12);
    else if (out->x < -hw)
        out->x += (a->iWidth << 12);

    int32_t hh = (a->iHeight >> 1) << 12;
    if (out->z > hh)
        out->z -= (a->iHeight << 12);
    else if (out->z < -hh)
        out->z += (a->iHeight << 12);
}

static void snake_angle_delta_vec(TVector4 *out, const TVector4 *dst, const TVector4 *src) {
    out->y = math_angle_diff(src->y, dst->y);
    TFixed dx = math_angle_diff(src->x, dst->x);
    if (dx < 0)
        out->x = dx;
    else
        out->x = -dx;
    out->z = math_angle_diff(src->z, dst->z);
}

static int32_t snake_rotate_dir(int32_t dir, int32_t clockwise, int32_t wide_step) {
    if (wide_step == 0) {
        switch (dir) {
            case 1:    return clockwise ? 4 : 8;
            case 2:    return clockwise ? 8 : 4;
            case 4:    return clockwise ? 2 : 1;
            case 8:    return clockwise ? 1 : 2;
            case 0x81: return clockwise ? 0x86 : 0x84;
            case 0x82: return clockwise ? 0x83 : 0x85;
            case 0x83: return clockwise ? 0x85 : 0x82;
            case 0x84: return clockwise ? 0x81 : 0x86;
            case 0x85: return clockwise ? 0x82 : 0x83;
            case 0x86: return clockwise ? 0x84 : 0x81;
            default:   return dir;
        }
    } else {
        switch (dir) {
            case 1:    return clockwise ? 4 : 8;
            case 2:    return clockwise ? 8 : 4;
            case 4:    return clockwise ? 2 : 1;
            case 8:    return clockwise ? 1 : 2;
            case 0x81: return clockwise ? 0x85 : 0x83;
            case 0x82: return clockwise ? 0x84 : 0x86;
            case 0x83: return clockwise ? 0x81 : 0x84;
            case 0x84: return clockwise ? 0x83 : 0x82;
            case 0x85: return clockwise ? 0x86 : 0x81;
            case 0x86: return clockwise ? 0x82 : 0x85;
            default:   return dir;
        }
    }
}

static void snake_start_dying(CSnake *s) {
    s->iSavedSubFrac = s->iSubFrac;
    s->iLastPickupEvent = 5;
    s->iDying = 1;
    s->iHitWallThisTile = 0;
    s->iPendingGrow = 0;
    s->iGrowForever = 0;
    s->iPendingTeleport = 0;
    s->iSpeed = FX_ONE;
    s->iInitGrowing = 0;
    snake_ctrl_reset(s->iPlayerIdx);
}

static void snake_shrink_tail(Cpu *cpu, CSnake *s, int32_t count) {
    if (!s->iCanCollide) return;
    if (s->iGrowForever) {
        s->iGrowForever = 0;
        return;
    }
    if (s->iLength > 4 && (s->iLength - count) <= 4)
        count = s->iLength - 4;

    TSnakeNode *ring = snake_ring(s);
    for (int32_t i = 0; i <= count; i++) {
        int32_t seg = s->iLength - (i + 1);
        int32_t idx = (s->iRingHead - seg) & 0x3F;
        uint32_t node_va = s->iRingBuf + (uint32_t)(idx * (int32_t)sizeof(TSnakeNode));
        call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, node_va, 0);
    }
    s->iLength -= count;
    (void)ring;
}

static void snake_award_slice(CSnake *s, int32_t count, uint8_t victim_idx) {
    if (victim_idx == s->iPlayerIdx) return;
    score_add(&s->iTotalScore, count * 50, kPlayerColors[victim_idx], 1);
    s->iTotalSliced += count;
}

static void snake_award_kill(Cpu *cpu, CSnake *s, int32_t seg_count, uint8_t victim_idx) {
    uint32_t col = kPlayerColors[victim_idx];
    if (victim_idx == s->iPlayerIdx) {
        uint8_t mode = mem_r8(s->iEngine + 0x17AEu);
        int32_t penalty = 0;
        if (mode == 0) {
            penalty = 0;
        } else if (mode != 1) {
            int32_t gtype = (int32_t)mem_r32(s->iEngine + 0x1738u);
            if (gtype == 2 || gtype == 16)
                penalty = 1;
        }
        if (penalty)
            score_add(&s->iTotalScore, -250, col, 1);
    } else {
        snake_award_slice(s, seg_count, victim_idx);
        score_add(&s->iTotalScore, 500, col, 1);
        s->iTotalKills++;
        if (s->iFirstKillTime == 0)
            s->iFirstKillTime = (uint32_t)(s->iNowTick - s->iStartTick) >> 6;
        uint32_t local_idx = mem_r32(s->iEngine + 0x17A8u);
        if ((uint32_t)s->iPlayerIdx == local_idx)
            call_guest_fn(cpu, 0x10021BD4u, s->iEngine, 0x80000000u, col, 0);
    }
}

static int32_t snake_find_body_hit(const CSnake *s, const TVector4 *pos) {
    const CArena *a = GUEST_PTR(CArena, s->iArena);
    const TSnakeNode *ring = snake_ring(s);
    const float f_thresh = u32_as_f32(0x3D7AE148u) * 4096.0f;

    for (int32_t i = 0; i < s->iLength - 1; i++) {
        int32_t idx = (s->iRingHead - i) & 0x3F;
        TVector4 delta;
        arena_wrapped_delta(a, &delta, pos, &ring[idx].iWorldPos);
        TFixed d2 = vec3_dot(&delta, &delta);
        if ((float)d2 <= f_thresh)
            return i;
    }
    return -1;
}

static int32_t snake_slice_at_index(Cpu *cpu, CSnake *s, int32_t cut_idx, int32_t drop_pickups) {
    if (!s->iCanCollide) return 0;
    s->iGrowForever = 0;
    if (cut_idx <= 4) {
        if (s->iLength <= 4) {
            snake_start_dying(s);
            return -1;
        }
        cut_idx = 4;
    }

    s->iDamageFlash = 1;
    s->iFlashPhase = FX_ONE;
    s->iFlashDir = 0;
    s->iSavedScale = FX_ONE;
    s->iGhostActive = 1;
    s->iSavedLen = s->iLength - (cut_idx - 1);
    s->iLength = cut_idx;

    TSnakeNode *ring = snake_ring(s);
    TSnakeNode *saved = snake_saved_ring(s);
    int32_t dropped = 0;

    for (int32_t i = 0; i < s->iSavedLen; i++) {
        int32_t ridx = (s->iRingHead - (cut_idx + i)) & 0x3F;
        saved[i] = ring[ridx];
        uint32_t saved_va = s->iSavedRing + (uint32_t)(i * (int32_t)sizeof(TSnakeNode));

        if (!vec3_eq(&saved[i].iGridPos, &s->iTargetNode.iGridPos)) {
            call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, saved_va, 0);
        }
        if (drop_pickups != 0 && (saved[i].iFlags & 0x800u) != 0 && dropped <= 9) {
            dropped++;
            uint32_t stk[4] = {
                (uint32_t)saved[i].iGridPos.z,
                (uint32_t)saved[i].iGridPos.w,
                100u,
                0u
            };
            call_guest_fn_stack(cpu, 0x100432B0u,
                                s->iArena, 0x1D000u,
                                (uint32_t)saved[i].iGridPos.x,
                                (uint32_t)saved[i].iGridPos.y,
                                stk, 4);
        }
    }
    return s->iSavedLen;
}

static void snake_bounce_off(Cpu *cpu, CSnake *s, CSnake *other, int32_t head_on) {
    if (!snake_has_powerup(s, 0x16000)) {
        if (other != NULL && snake_has_powerup(other, 0x16000)) {
            snake_award_kill(cpu, other, s->iLength, s->iPlayerIdx);
            snake_start_dying(s);
            return;
        }
        snake_shrink_tail(cpu, s, 1);
        if (s->iLength <= 4) {
            if (other != NULL)
                snake_award_kill(cpu, other, 4, s->iPlayerIdx);
            snake_start_dying(s);
            return;
        }
    }

    CArena *a = GUEST_PTR(CArena, s->iArena);
    int32_t wide_step = 0;
    int32_t clockwise = 0;
    int32_t dir = s->iDir;
    int32_t steps = 0;

    if (other != NULL) {
        uint32_t other_bit = 0x01000000u << other->iPlayerIdx;
        do {
            dir = snake_rotate_dir(dir, 1, 1);
            TVector4 step_g, step_w;
            arena_dir_to_step(a, &step_g, &step_w, &s->iTargetNode.iGridPos, dir);
            TVector4 probe = s->iTargetNode.iGridPos;
            probe.x += step_g.x;
            probe.y += step_g.y;
            probe.z += step_g.z;
            /* Call arena_wrap_pos_a via guest to match exact wrapping */
            uint32_t tmp_sp = cpu->r[13] - 16u;
            memcpy(mem_ptr(tmp_sp), &probe, 16);
            call_guest_fn(cpu, 0x1003E230u, s->iArena, tmp_sp, 0, 0);
            memcpy(&probe, mem_ptr(tmp_sp), 16);
            uint32_t fl = arena_get_tile_flags(a, &probe);
            steps++;
            if (fl & other_bit) break;
        } while (steps <= 5);

        if (dir & 0x80)
            clockwise = (steps > 2) ? 1 : 0;
        else
            clockwise = (steps > 1) ? 1 : 0;
    }

    if (head_on == 0)
        wide_step = 1;

    int32_t blocked = 0;
    do {
        dir = snake_rotate_dir(s->iDir, clockwise, wide_step);
        TVector4 step_g, step_w;
        arena_dir_to_step(a, &step_g, &step_w, &s->iTargetNode.iGridPos, dir);
        TVector4 probe = s->iTargetNode.iGridPos;
        probe.x += step_g.x;
        probe.y += step_g.y;
        probe.z += step_g.z;
        uint32_t tmp_sp = cpu->r[13] - 16u;
        memcpy(mem_ptr(tmp_sp), &probe, 16);
        call_guest_fn(cpu, 0x1003E230u, s->iArena, tmp_sp, 0, 0);
        memcpy(&probe, mem_ptr(tmp_sp), 16);
        uint32_t fl = arena_get_tile_flags(a, &probe);

        if (other != NULL) {
            uint32_t other_bit = (1u << other->iPlayerIdx) << 24;
            blocked = (fl & other_bit) ? 1 : 0;
        }
        clockwise ^= 1;
        if (clockwise == 0)
            wide_step = (wide_step ^ 1) & 0xFF;
    } while (blocked != 0 && (clockwise != 0 || wide_step == 0));

    s->iNextDir = dir;
    if (other != NULL)
        s->iCollideCooldown[other->iPlayerIdx] = 2;
    s->iBouncedThisTile = 1;
}

static void snake_build_turn_spline(CSnake *s) {
    bool apply_snap = (g_cfg.ctrl_turn_snap > 0 && snake_is_human_active(s));
    bool turning_flat = (s->iDir != s->iNextDir && s->iDeltaNode.iGridPos.y == 0);

    snake_set_dir_angles(s, s->iNextDir);
    snake_angle_delta_vec(&s->iDeltaNode.iRot, &s->iTargetNode.iRot, &s->iHeadNode.iRot);

    if (apply_snap && turning_flat) {
        TFixed snap_fx = (TFixed)((g_cfg.ctrl_turn_snap * FX_ONE) / 100);
        TFixed lead_y = fx_mul(s->iDeltaNode.iRot.y, fx_mul(snap_fx, 0x0800));
        s->iHeadNode.iRot.y += lead_y;
        snake_angle_delta_vec(&s->iDeltaNode.iRot, &s->iTargetNode.iRot, &s->iHeadNode.iRot);
    }

    s->iDeltaNode.iWorldPos.x = fx_div_recip(s->iDeltaNode.iWorldPos.x, 0x4000);
    s->iDeltaNode.iWorldPos.y = fx_div_recip(s->iDeltaNode.iWorldPos.y, 0x4000);
    s->iDeltaNode.iWorldPos.z = fx_div_recip(s->iDeltaNode.iWorldPos.z, 0x4000);
    s->iDeltaNode.iWorldPos.w = FX_ONE;

    s->iDeltaNode.iRot.x = fx_div_recip(s->iDeltaNode.iRot.x, 0x4000);
    s->iDeltaNode.iRot.y = fx_div_recip(s->iDeltaNode.iRot.y, 0x4000);
    s->iDeltaNode.iRot.z = fx_div_recip(s->iDeltaNode.iRot.z, 0x4000);
    s->iDeltaNode.iRot.w = FX_ONE;

    s->iHeadNode.iPosDelta = s->iDeltaNode.iWorldPos;
    s->iHeadNode.iRotDelta = s->iDeltaNode.iRot;

    TSnakeNode *ring = snake_ring(s);
    ring[s->iRingHead].iPosDelta = s->iDeltaNode.iWorldPos;
    ring[s->iRingHead].iRotDelta = s->iDeltaNode.iRot;

    if (s->iDir != s->iNextDir) {
        s->iFlipping = 1;
        s->iPrevDir = s->iDir;
        s->iDir = s->iNextDir;
        s->iFlipStep = 0;
    }

    int32_t idx_m2 = (s->iRingHead - 2) & 0x3F;
    int32_t idx_m1 = (s->iRingHead - 1) & 0x3F;

    s->iFlipNodesA[0] = ring[idx_m2];
    s->iFlipNodesB[0] = s->iFlipNodesA[0];
    s->iFlipNodesA[1] = ring[idx_m1];
    s->iFlipNodesB[1] = s->iFlipNodesA[1];

    TVector4 p1;
    vec4_set(&p1,
             ring[idx_m2].iWorldPos.x + ring[idx_m2].iPosDelta.x,
             ring[idx_m2].iWorldPos.y + ring[idx_m2].iPosDelta.y,
             ring[idx_m2].iWorldPos.z + ring[idx_m2].iPosDelta.z);
    s->iFlipNodesA[1].iWorldPos = p1;
    s->iFlipNodesB[1].iWorldPos = p1;

    s->iFlipNodesA[2] = s->iHeadNode;
    s->iFlipNodesB[2] = s->iFlipNodesA[2];

    TVector4 p2;
    vec4_set(&p2,
             s->iFlipNodesA[1].iWorldPos.x + s->iFlipNodesA[1].iPosDelta.x,
             s->iFlipNodesA[1].iWorldPos.y + s->iFlipNodesA[1].iPosDelta.y,
             s->iFlipNodesA[1].iWorldPos.z + s->iFlipNodesA[1].iPosDelta.z);
    s->iFlipNodesA[2].iWorldPos = p2;
    s->iFlipNodesB[2].iWorldPos = p2;

    for (int i = 3; i <= 6; i++) {
        s->iFlipNodesA[i] = s->iFlipNodesA[i - 1];
        s->iFlipNodesA[i].iGridPos = s->iHeadNode.iGridPos;
        s->iFlipNodesA[i].iWorldPos.x += s->iDeltaNode.iWorldPos.x;
        s->iFlipNodesA[i].iWorldPos.y += s->iDeltaNode.iWorldPos.y;
        s->iFlipNodesA[i].iWorldPos.z += s->iDeltaNode.iWorldPos.z;
        s->iFlipNodesA[i].iRot.x += s->iDeltaNode.iRot.x;
        s->iFlipNodesA[i].iRot.y += s->iDeltaNode.iRot.y;
        s->iFlipNodesA[i].iRot.z += s->iDeltaNode.iRot.z;
        s->iFlipNodesB[i] = s->iFlipNodesA[i];
        s->iFlipNodesA[i - 2].iRot = s->iFlipNodesA[i].iRot;
    }

    s->iFlipNodesA[2].iFlags |= 0x800u;
    s->iFlipNodesA[6].iFlags |= 0x800u;
    s->iFlipNodesA[5].iRot = s->iFlipNodesA[6].iRot;

    /* Corner smoothing pass on iFlipNodesA[1..3].iWorldPos */
    TVector4 mid;
    vec4_set(&mid,
             (s->iFlipNodesA[1].iWorldPos.x + s->iFlipNodesA[3].iWorldPos.x) >> 1,
             (s->iFlipNodesA[1].iWorldPos.y + s->iFlipNodesA[3].iWorldPos.y) >> 1,
             (s->iFlipNodesA[1].iWorldPos.z + s->iFlipNodesA[3].iWorldPos.z) >> 1);
    s->iFlipNodesA[2].iWorldPos = mid;

    vec4_set(&mid,
             (s->iFlipNodesA[0].iWorldPos.x + s->iFlipNodesA[2].iWorldPos.x) >> 1,
             (s->iFlipNodesA[0].iWorldPos.y + s->iFlipNodesA[2].iWorldPos.y) >> 1,
             (s->iFlipNodesA[0].iWorldPos.z + s->iFlipNodesA[2].iWorldPos.z) >> 1);
    s->iFlipNodesA[1].iWorldPos = mid;

    vec4_set(&mid,
             (s->iFlipNodesA[2].iWorldPos.x + s->iFlipNodesA[4].iWorldPos.x) >> 1,
             (s->iFlipNodesA[2].iWorldPos.y + s->iFlipNodesA[4].iWorldPos.y) >> 1,
             (s->iFlipNodesA[2].iWorldPos.z + s->iFlipNodesA[4].iWorldPos.z) >> 1);
    s->iFlipNodesA[3].iWorldPos = mid;

    vec4_set(&mid,
             (s->iFlipNodesA[1].iWorldPos.x + s->iFlipNodesA[2].iWorldPos.x +
              s->iFlipNodesA[2].iWorldPos.x + s->iFlipNodesA[3].iWorldPos.x) >> 2,
             (s->iFlipNodesA[1].iWorldPos.y + s->iFlipNodesA[2].iWorldPos.y +
              s->iFlipNodesA[2].iWorldPos.y + s->iFlipNodesA[3].iWorldPos.y) >> 2,
             (s->iFlipNodesA[1].iWorldPos.z + s->iFlipNodesA[2].iWorldPos.z +
              s->iFlipNodesA[2].iWorldPos.z + s->iFlipNodesA[3].iWorldPos.z) >> 2);
    s->iFlipNodesA[2].iWorldPos = mid;

    if (apply_snap && turning_flat) {
        TFixed snap_fx = (TFixed)((g_cfg.ctrl_turn_snap * FX_ONE) / 100);
        for (int k = 1; k <= 3; k++) {
            s->iFlipNodesA[k].iWorldPos.x += fx_mul(s->iFlipNodesB[k].iWorldPos.x - s->iFlipNodesA[k].iWorldPos.x, snap_fx);
            s->iFlipNodesA[k].iWorldPos.y += fx_mul(s->iFlipNodesB[k].iWorldPos.y - s->iFlipNodesA[k].iWorldPos.y, snap_fx);
            s->iFlipNodesA[k].iWorldPos.z += fx_mul(s->iFlipNodesB[k].iWorldPos.z - s->iFlipNodesA[k].iWorldPos.z, snap_fx);
        }
    }

    for (int i = 0; i <= 5; i++) {
        snake_angle_delta_vec(&s->iFlipNodesA[i].iRotDelta,
                              &s->iFlipNodesA[i + 1].iRot,
                              &s->iFlipNodesA[i].iRot);
        snake_wrapped_delta(s, &s->iFlipNodesA[i].iPosDelta,
                            &s->iFlipNodesA[i + 1].iWorldPos,
                            &s->iFlipNodesA[i].iWorldPos);
        snake_wrapped_delta(s, &s->iFlipNodesB[i].iPosDelta,
                            &s->iFlipNodesA[i].iWorldPos,
                            &s->iFlipNodesB[i].iWorldPos);
        s->iFlipNodesA[i].iFlags |= 0x1000u;
        snake_angle_delta_vec(&s->iFlipNodesB[i].iRotDelta,
                              &s->iFlipNodesA[i].iRot,
                              &s->iFlipNodesB[i].iRot);
    }
    s->iFlipNodesA[6].iPosDelta = s->iHeadNode.iPosDelta;
}

static void snake_destroy_explosion(Cpu *cpu, CSnake *s) {
    if (s->iExplosionFX != 0) {
        uint32_t vtbl = mem_r32(s->iExplosionFX);
        call_guest_fn(cpu, mem_r32(vtbl + 8u), s->iExplosionFX, 3u, 0, 0);
    }
    s->iExplosionFX = 0;
}

static void snake_trigger_explosion(Cpu *cpu, CSnake *s, uint32_t snake_va) {
    if (s->iExploded) return;
    s->iExploded = 1;
    call_guest_fn(cpu, 0x100435B0u, s->iArena, s->iPlayerIdx, 0, 0);
    if (s->iExplosionFX != 0) return;

    if (mem_r8(s->iEngine + 0x17AEu) != 2)
        call_guest_fn(cpu, 0x1000B6ACu, s->iEngine, 0, 0, 0);
    snake_play_sfx(cpu, s, 1, 0);
    if (snake_is_human_active(s)) hooks_push_haptic(HAPTIC_DEATH);

    uint32_t fx = guest_alloc_zero(0x0F88u);
    if (fx != 0) {
        uint32_t stk[1] = { s->iSnakeColor };
        fx = call_guest_fn_stack(cpu, 0x1006A0C4u,
                                 fx, snake_va + 0x7Cu,
                                 (uint32_t)s->iHeadNode.iRot.y, s->iArena,
                                 stk, 1);
    }
    s->iExplosionFX = fx;

    uint32_t stk[3] = { 0u, 1u, 1u };
    call_guest_fn_stack(cpu, 0x1004209Cu,
                        s->iArena, 16u,
                        snake_va + 0x7Cu, snake_va + 0x8Cu,
                        stk, 3);
}

static int32_t snake_get_energy(const CSnake *s) {
    if (mem_r8(s->iEngine + 0x17AEu) == 1)
        return 100;
    return s->iEnergy;
}

static void snake_boost_speed(CSnake *s) {
    s->iSpeed += 0x200;
    if (s->iSpeed > 0x3000)
        s->iSpeed = 0x3000;
}

static void snake_decay_speed(CSnake *s) {
    TFixed excess = s->iSpeed - FX_ONE;
    TFixed dec = fx_div_recip(excess, 0x10000);
    const float f_min = u32_as_f32(0x3D7AE148u) * 4096.0f;
    if ((float)dec < f_min)
        dec = 0xFA;

    /* In High-FPS interpolated single-player/demo mode, clamp cleanly to iBaseSpeed instead
     * of oscillating +0x200 / -0xFA around it every ~3 ticks (which caused a 7 Hz +/-20%
     * forward speed sawtooth visible at 60/120 Hz). Keep bit-exact original decay in
     * software/headless/MP modes. */
    bool smooth_clamp = interp_is_active() && !s->iPlaybackMode &&
                        (s->iEngine == 0 || mem_r8(s->iEngine + 0x17AEu) != 2u);
    if (smooth_clamp) {
        if (s->iSpeed < s->iBaseSpeed) {
            s->iSpeed += 0x200;
            if (s->iSpeed > s->iBaseSpeed) s->iSpeed = s->iBaseSpeed;
        } else if (s->iSpeed > s->iBaseSpeed) {
            s->iSpeed -= dec;
            if (s->iSpeed < s->iBaseSpeed) s->iSpeed = s->iBaseSpeed;
        }
        return;
    }

    if (s->iSpeed < s->iBaseSpeed)
        s->iSpeed += 0x200;
    else
        s->iSpeed -= dec;
}

static void snake_activate_powerup(Cpu *cpu, CSnake *s, int32_t powerup_id) {
    if (powerup_id == -1 || s->iDying != 0) return;

    int32_t slot = 0;
    for (; slot < 4; slot++) {
        if (s->iActivePowerups[slot] == -1 || s->iActivePowerups[slot] == powerup_id)
            break;
    }

    if (powerup_id == 0x16000) {
        snake_play_sfx(cpu, s, 2, 1);
        s->iFlashPhase = 0;
        s->iActivePowerups[slot] = 0x16000;
        s->iPowerupTimers[slot] = 0xA0;
    } else if (powerup_id == 0x17000) {
        snake_play_sfx(cpu, s, 8, 0);
        s->iPendingFlip = 1;
    } else if (powerup_id == 0x18000) {
        snake_play_sfx(cpu, s, 14, 0);
        s->iPendingTeleport = 1;
    }
}

/* ================= CSnake Bridge Wrappers ================= */

/* 0x1007FB4C: CSnake::ConstructL */
bool decomp_snake_construct_l(Cpu *cpu) {
    uint32_t s_va = cpu->r[0];
    CSnake *s = GUEST_PTR(CSnake, s_va);

    s->iVisible = 1;
    s->iFrozen = 0;
    s->iFieldB48 = 0;
    s->iPlayerIdx = 0;
    s->iExplosionFX = 0;
    s->iDying = 0;
    s->iDead = 0;
    s->iFieldC68 = 0;

    /* new TVector4[325] (cookie + 325*16 = 0x1454) */
    uint32_t p = guest_alloc_zero(0x1454u);
    if (p != 0) {
        mem_w32(p, 325u);
        p += 4u;
        TVector4 *v = GUEST_PTR(TVector4, p);
        for (int i = 0; i < 325; i++) vec4_set(&v[i], 0, 0, 0);
    }
    s->iMeshVerts = p;

    s->iMeshIndices = guest_alloc_zero(0x1E00u);

    /* new TSnakeNode[64] (cookie + 64*0x58 = 0x1604) */
    p = guest_alloc_zero(0x1604u);
    if (p != 0) {
        mem_w32(p, 64u);
        p += 4u;
        TSnakeNode *n = GUEST_PTR(TSnakeNode, p);
        for (int i = 0; i < 64; i++) {
            vec4_set(&n[i].iGridPos, 0, 0, 0);
            vec4_set(&n[i].iWorldPos, 0, 0, 0);
            vec4_set(&n[i].iRot, 0, 0, 0);
            vec4_set(&n[i].iPosDelta, 0, 0, 0);
            vec4_set(&n[i].iRotDelta, 0, 0, 0);
            n[i].iScale = 0;
        }
    }
    s->iRingBuf = p;

    p = guest_alloc_zero(0x1604u);
    if (p != 0) {
        mem_w32(p, 64u);
        p += 4u;
        TSnakeNode *n = GUEST_PTR(TSnakeNode, p);
        for (int i = 0; i < 64; i++) {
            vec4_set(&n[i].iGridPos, 0, 0, 0);
            vec4_set(&n[i].iWorldPos, 0, 0, 0);
            vec4_set(&n[i].iRot, 0, 0, 0);
            vec4_set(&n[i].iPosDelta, 0, 0, 0);
            vec4_set(&n[i].iRotDelta, 0, 0, 0);
            n[i].iScale = 0;
        }
    }
    s->iSavedRing = p;

    s->iVertCount = 0;
    s->iIndexCount = 0;
    s->iLength = 0;
    s->iDir = 1;

    /* Body cross-section template (5 verts) */
    vec4_set(&s->iCrossSec[0], -0xC00,  -0x1800, 0);
    vec4_set(&s->iCrossSec[1],  0xC00,  -0x1800, 0);
    vec4_set(&s->iCrossSec[2],  0x1800, -0x800,  0);
    vec4_set(&s->iCrossSec[3],  0,       0x800,  0);
    vec4_set(&s->iCrossSec[4], -0x1800, -0x800,  0);

    /* Square glow tile template (4 verts) */
    vec4_set(&s->iSqTileVerts[0], -0xE66, 0,  0xE66);
    vec4_set(&s->iSqTileVerts[1], -0xE66, 0, -0xE66);
    vec4_set(&s->iSqTileVerts[2],  0xE66, 0, -0xE66);
    vec4_set(&s->iSqTileVerts[3],  0xE66, 0,  0xE66);

    /* Hex glow tile template (6 verts, scaled by 0xE66) */
    const TFixed h_pos_z = (TFixed)u32_as_f32(0x4593CD3Au); /* 4729 */
    vec4_set(&s->iHexTileVerts[0], 0,                       0, fx_mul(-4729,   0xE66));
    vec4_set(&s->iHexTileVerts[1], fx_mul(-0x1000, 0xE66),  0, fx_mul(-2364,   0xE66));
    vec4_set(&s->iHexTileVerts[2], fx_mul(-0x1000, 0xE66),  0, fx_mul( 2364,   0xE66));
    vec4_set(&s->iHexTileVerts[3], 0,                       0, fx_mul(h_pos_z, 0xE66));
    vec4_set(&s->iHexTileVerts[4], fx_mul( 0x1000, 0xE66),  0, fx_mul( 2364,   0xE66));
    vec4_set(&s->iHexTileVerts[5], fx_mul( 0x1000, 0xE66),  0, fx_mul(-2364,   0xE66));

    /* Head mesh template (15 verts: 3 rings of 5) */
    for (int i = 0; i < 5; i++) s->iHeadVerts[i] = s->iCrossSec[i];
    vec4_set(&s->iHeadVerts[5],  -0x2000, -0x2000, 0x2C00);
    vec4_set(&s->iHeadVerts[6],   0x2000, -0x2000, 0x2C00);
    vec4_set(&s->iHeadVerts[7],   0x3000, -0x1000, 0x2C00);
    vec4_set(&s->iHeadVerts[8],   0,       0x1000, 0x2C00);
    vec4_set(&s->iHeadVerts[9],  -0x3000, -0x1000, 0x2C00);
    for (int i = 10; i < 15; i++)
        vec4_set(&s->iHeadVerts[i], 0, -0x400, 0x7000);

    s->iHeadForwardOff = fx_mul(0x400, 0x3800) >> 1; /* 0x700 */

    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < 30; i++)
            s->iHeadIndices[r * 30 + i] = kSegIndices[i] + (uint32_t)(r * 5);
    }

    /* Tail mesh template (10 verts: 2 rings of 5) */
    for (int i = 0; i < 5; i++) s->iTailVerts[i] = s->iCrossSec[i];
    for (int i = 5; i < 10; i++)
        vec4_set(&s->iTailVerts[i], 0, -0x400, -0x7000);
    memcpy(s->iTailIndices, kSegIndices, sizeof(kSegIndices));

    score_reset(&s->iTotalScore);
    score_reset(&s->iChainScore);
    s->iLastPickupEvent = -1;

    uint32_t comp = guest_alloc_zero(0x168u);
    if (comp != 0)
        comp = call_guest_fn(cpu, 0x100064B0u, comp, s_va, 0, 0);
    s->iCompass = comp;

    uint32_t orb = guest_alloc_zero(0xECu);
    if (orb != 0)
        orb = call_guest_fn(cpu, 0x10006DD8u, orb, s_va, 0, 0);
    s->iOrbitFX = orb;

    s->iFieldCFE = 0;
    return true;
}

/* 0x10080980: CSnake::InitPlayer */
bool decomp_snake_init_player(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    uint8_t idx = (uint8_t)cpu->r[1];

    s->iFrozen = 0;
    s->iFieldB48 = 0;
    s->iPlayerIdx = idx;
    s->iDying = 0;
    s->iDead = 0;
    s->iFieldC68 = 0;
    s->iVertCount = 0;
    s->iIndexCount = 0;
    s->iLength = 0;
    s->iDir = 1;
    s->iSpeed = s->iBaseSpeed;
    s->iFieldCAC = 0;
    for (int i = 0; i < 4; i++) {
        s->iActivePowerups[i] = -1;
        s->iPowerupTimers[i] = 0;
    }
    s->iHeldPowerup = -1;
    s->iFieldC68 = 0;
    snakenode_reset(&s->iTargetNode);
    snakenode_reset(&s->iHeadNode);
    snakenode_reset(&s->iDeltaNode);
    s->iMoveAccum = 0;
    s->iSubStep = 0;
    s->iFlipping = 0;
    s->iFlipStep = 0;
    s->iVertCount = 0;
    s->iIndexCount = 0;
    s->iLength = 0;
    s->iPrevDir = 0;
    s->iNextDir = 0;
    memset(mem_ptr(s->iMeshVerts), 0, 0x1450);
    memset(mem_ptr(s->iMeshIndices), 0, 0x1E00);
    memset(mem_ptr(s->iRingBuf), 0, 0x1600);
    s->iDir = 0;
    s->iPrevDir = 0;
    s->iNextDir = 0;
    s->iRingHead = -1;
    score_reset(&s->iTotalScore);
    score_reset(&s->iChainScore);
    s->iGhostMode = 0;
    memset(s->iReplayBuf, 0, sizeof(s->iReplayBuf));
    s->iReplayWriteIdx = 0;
    s->iReplayReadIdx = 0;
    s->iPlaybackMode = 0;
    s->iCanCollide = 1;
    s->iFirstKillTime = 0;
    s->iTotalSliced = 0;
    s->iExploded = 0;
    s->iFrozen = 0;
    s->iBouncedThisTile = 0;
    for (int i = 0; i < 4; i++) s->iCollideCooldown[i] = 0;
    snake_ctrl_reset(idx);
    return true;
}

/* 0x10080B3C: CSnake::~CSnake */
bool decomp_snake_dtor(Cpu *cpu) {
    uint32_t s_va = cpu->r[0];
    uint32_t flags = cpu->r[1];
    CSnake *s = GUEST_PTR(CSnake, s_va);

    s->vtable = VTABLE_CSNAKE;
    if (s->iMeshVerts != 0) {
        guest_free(s->iMeshVerts - 4u);
        s->iMeshVerts = 0;
    }
    if (s->iMeshIndices != 0) {
        guest_free(s->iMeshIndices);
        s->iMeshIndices = 0;
    }
    if (s->iRingBuf != 0) {
        guest_free(s->iRingBuf - 4u);
        s->iRingBuf = 0;
    }
    if (s->iSavedRing != 0) {
        guest_free(s->iSavedRing - 4u);
        s->iSavedRing = 0;
    }
    if (s->iCompass != 0) {
        uint32_t vtbl = mem_r32(s->iCompass + 0x4Cu);
        call_guest_fn(cpu, mem_r32(vtbl + 8u), s->iCompass, 3u, 0, 0);
        s->iCompass = 0;
    }
    if (s->iOrbitFX != 0) {
        uint32_t vtbl = mem_r32(s->iOrbitFX + 0x4Cu);
        call_guest_fn(cpu, mem_r32(vtbl + 8u), s->iOrbitFX, 3u, 0, 0);
        s->iOrbitFX = 0;
    }
    if (flags & 1u)
        guest_free(s_va);
    return true;
}

/* 0x10080E38: CSnake::ActivatePowerup */
bool decomp_snake_activate_powerup(Cpu *cpu) {
    snake_activate_powerup(cpu, GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

/* 0x10080F38: CSnake::HasPowerup */
bool decomp_snake_has_powerup(Cpu *cpu) {
    cpu->r[0] = snake_has_powerup(GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1]) ? 1u : 0u;
    return true;
}

/* 0x10080F6C: CSnake::GetPowerupTimer */
bool decomp_snake_get_powerup_timer(Cpu *cpu) {
    cpu->r[0] = (uint32_t)snake_get_powerup_timer(GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

/* 0x10080FB4: CSnake::ResetForArena */
bool decomp_snake_reset_for_arena(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    uint32_t arena_va = cpu->r[1];
    int32_t clear_replay = (int32_t)cpu->r[2];
    CArena *a = GUEST_PTR(CArena, arena_va);

    s->iSpeed = FX_ONE;
    if (s->iOrbitFX != 0)
        snake_orbit_reset(GUEST_PTR(CSnakeOrbitFX, s->iOrbitFX));
    s->iFieldCAC = 0;
    for (int i = 0; i < 4; i++) {
        s->iActivePowerups[i] = -1;
        s->iPowerupTimers[i] = 0;
    }
    s->iHeldPowerup = -1;
    s->iFieldC68 = 0;
    s->iInCombo = 0;
    s->iComboHasStart = 0;
    s->iFieldB48 = 0;
    s->iComboStartTile = 0;
    s->iComboEndTile = 0;
    snakenode_reset(&s->iTargetNode);
    snakenode_reset(&s->iHeadNode);
    snakenode_reset(&s->iDeltaNode);
    s->iMoveAccum = 0;
    s->iSubStep = 0;
    s->iFlipping = 0;
    s->iFlipStep = 0;
    score_reset(&s->iTotalScore);
    score_reset(&s->iChainScore);
    s->iDying = 0;
    s->iDead = 0;
    s->iArena = arena_va;
    s->iVertCount = 0;
    s->iIndexCount = 0;
    s->iLength = 0;

    s->iTargetNode.iGridPos = a->iSpawnPoints[s->iPlayerIdx];
    int32_t dir = (int32_t)a->iSpawnDirs[s->iPlayerIdx];
    s->iDir = dir;
    if (dir & 0x80) {
        if (a->iGridType != 3) s->iDir = 4;
    } else {
        if (a->iGridType == 3) s->iDir = 0x81;
    }

    s->iPrevDir = 0;
    s->iNextDir = 0;
    memset(mem_ptr(s->iMeshVerts), 0, 0x1450);
    memset(mem_ptr(s->iMeshIndices), 0, 0x1E00);
    memset(mem_ptr(s->iRingBuf), 0, 0x1600);

    snake_set_dir_angles(s, s->iDir);
    s->iPrevDir = s->iDir;
    s->iNextDir = s->iDir;
    s->iRingHead = -1;

    call_guest_fn(cpu, 0x100435B0u, s->iArena, s->iPlayerIdx, 0, 0);
    arena_grid_to_world(a, &s->iTargetNode.iWorldPos, &s->iTargetNode.iGridPos);
    s->iPrevHeadGridPos = s->iTargetNode.iGridPos;
    s->iHeadNode.iGridPos = s->iTargetNode.iGridPos;
    arena_grid_to_world(a, &s->iHeadNode.iWorldPos, &s->iHeadNode.iGridPos);
    s->iHeadNode.iRot = s->iTargetNode.iRot;

    arena_dir_to_step(a, &s->iDeltaNode.iGridPos, &s->iDeltaNode.iWorldPos,
                      &s->iTargetNode.iGridPos, s->iDir);
    s->iTargetNode.iGridPos.x += s->iDeltaNode.iGridPos.x;
    s->iTargetNode.iGridPos.y += s->iDeltaNode.iGridPos.y;
    s->iTargetNode.iGridPos.z += s->iDeltaNode.iGridPos.z;
    s->iTargetNode.iWorldPos.x += s->iDeltaNode.iWorldPos.x;
    s->iTargetNode.iWorldPos.y += s->iDeltaNode.iWorldPos.y;
    s->iTargetNode.iWorldPos.z += s->iDeltaNode.iWorldPos.z;

    s->iDeltaNode.iWorldPos.x = fx_div_recip(s->iDeltaNode.iWorldPos.x, 0x4000);
    s->iDeltaNode.iWorldPos.y = fx_div_recip(s->iDeltaNode.iWorldPos.y, 0x4000);
    s->iDeltaNode.iWorldPos.z = fx_div_recip(s->iDeltaNode.iWorldPos.z, 0x4000);
    s->iDeltaNode.iGridPos.x  = fx_div_recip(s->iDeltaNode.iGridPos.x,  0x4000);
    s->iDeltaNode.iGridPos.y  = fx_div_recip(s->iDeltaNode.iGridPos.y,  0x4000);
    s->iDeltaNode.iGridPos.z  = fx_div_recip(s->iDeltaNode.iGridPos.z,  0x4000);

    s->iHeadNode.iPosDelta = s->iDeltaNode.iWorldPos;
    s->iHeadNode.iScale = 0x400;

    TSnakeNode *ring = snake_ring(s);
    for (int i = 0; i < 4; i++) {
        s->iLength++;
        s->iRingHead = (s->iRingHead + 1) & 0x3F;
        ring[s->iRingHead] = s->iHeadNode;
        if (i == 0)
            ring[s->iRingHead].iFlags = 0x800u;
        ring[s->iRingHead].iScale = 0x400;
        s->iHeadNode.iWorldPos.x += s->iDeltaNode.iWorldPos.x;
        s->iHeadNode.iWorldPos.y += s->iDeltaNode.iWorldPos.y;
        s->iHeadNode.iWorldPos.z += s->iDeltaNode.iWorldPos.z;
    }

    s->iInitTargetLen = 16;
    s->iInitGrowing = 1;
    s->iLength++;
    s->iRingHead = (s->iRingHead + 1) & 0x3F;
    ring[s->iRingHead] = s->iHeadNode;
    ring[s->iRingHead].iFlags = 0x800u;

    arena_dir_to_step(a, &s->iDeltaNode.iGridPos, &s->iDeltaNode.iWorldPos,
                      &s->iTargetNode.iGridPos, s->iDir);
    s->iTargetNode.iGridPos.x += s->iDeltaNode.iGridPos.x;
    s->iTargetNode.iGridPos.y += s->iDeltaNode.iGridPos.y;
    s->iTargetNode.iGridPos.z += s->iDeltaNode.iGridPos.z;
    s->iTargetNode.iWorldPos.x += s->iDeltaNode.iWorldPos.x;
    s->iTargetNode.iWorldPos.y += s->iDeltaNode.iWorldPos.y;
    s->iTargetNode.iWorldPos.z += s->iDeltaNode.iWorldPos.z;

    s->iDeltaNode.iWorldPos.x = fx_div_recip(s->iDeltaNode.iWorldPos.x, 0x4000);
    s->iDeltaNode.iWorldPos.y = fx_div_recip(s->iDeltaNode.iWorldPos.y, 0x4000);
    s->iDeltaNode.iWorldPos.z = fx_div_recip(s->iDeltaNode.iWorldPos.z, 0x4000);
    s->iDeltaNode.iGridPos.x  = fx_div_recip(s->iDeltaNode.iGridPos.x,  0x4000);
    s->iDeltaNode.iGridPos.y  = fx_div_recip(s->iDeltaNode.iGridPos.y,  0x4000);
    s->iDeltaNode.iGridPos.z  = fx_div_recip(s->iDeltaNode.iGridPos.z,  0x4000);

    s->iDeltaNode.iFlags = (uint32_t)s->iDir;
    s->iMoveAccum = 0;
    s->iDying = 0;
    s->iDead = 0;
    s->iSpawnInvuln = 6;
    s->iFieldB48 = 0;
    s->iTotalScore.iMultiplier = 1;
    s->iEnergy = 100;
    s->iEnergyRegenTick = 0;
    for (int i = 0; i < 9; i++) {
        s->iKeyDown[i] = 0;
        s->iKeyHandled[i] = 0;
    }
    snake_ctrl_reset(s->iPlayerIdx);

    s->iCamTargetPos = s->iHeadNode.iWorldPos;
    s->iPrevCamTargetPos = s->iHeadNode.iWorldPos;
    s->iHitWallThisTile = 0;
    s->iPendingFlip = 0;
    s->iPendingTeleport = 0;
    s->iBaseSpeed = a->iFieldF3F4;
    s->iGhostMode = 0;
    s->iPlaybackMode = 0;
    if (clear_replay != 0) {
        memset(s->iReplayBuf, 0, sizeof(s->iReplayBuf));
        s->iReplayWriteIdx = 0;
        s->iReplayReadIdx = 0;
    }
    s->iFirstKillTime = 0;
    s->iTotalSliced = 0;
    s->iTotalKills = 0;
    s->iShowCompass = 0;
    s->iExploded = 0;
    s->iCanCollide = 1;

    if (s->iPlayerIdx == 0)
        s->iSnakeColor = 0x0F00u;
    else
        s->iSnakeColor = kPlayerColors[s->iPlayerIdx];

    uint8_t mode = mem_r8(s->iEngine + 0x17AEu);
    int32_t use_mp_color = 0;
    if (mode != 0 && mode != 1) {
        if ((int32_t)mem_r32(s->iEngine + 0x173Cu) != 17)
            use_mp_color = 1;
    }
    if (use_mp_color)
        s->iSnakeColor = kPlayerColors[s->iPlayerIdx];

    s->iDying = 0;
    s->iHitWallThisTile = 0;
    s->iPendingGrow = 0;
    s->iGrowForever = 0;
    s->iPendingTeleport = 0;
    s->iPendingFlip = 0;
    s->iFieldCF5 = 0;
    s->iVisible = 1;
    s->iTiltAngle = 0;
    memset(s->iFlipNodesA, 0, sizeof(s->iFlipNodesA));
    memset(s->iFlipNodesB, 0, sizeof(s->iFlipNodesB));
    s->iGhostActive = 0;
    memset(mem_ptr(s->iSavedRing), 0, 0x1600);
    s->iSavedLen = 0;
    s->iSavedScale = 0;
    s->iStartTick = 0;
    s->iNowTick = 0;
    s->iMultFlashActive = 0;
    s->iMultFlashScale = 0;
    s->iMultFlashTimer = 0;
    if (s->iExplosionFX != 0)
        snake_destroy_explosion(cpu, s);

    s->iSubFrac = 0;
    s->iSavedSubFrac = 0;
    s->iFlashPhase = 0;
    s->iFlashStep = 0;
    s->iFlashDir = 0;
    s->iDamageFlash = 0;
    s->iBouncedThisTile = 0;
    for (int i = 0; i < 4; i++) s->iCollideCooldown[i] = 0;
    s->iLastPickupEvent = -1;
    return true;
}

/* 0x10081900: CSnake::SetDirAngles */
bool decomp_snake_set_dir_angles(Cpu *cpu) {
    snake_set_dir_angles(GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

/* 0x10081A54: CSnake::DisableScoring */
bool decomp_snake_disable_scoring(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    uint8_t en = (uint8_t)cpu->r[1];
    s->iCanCollide = 0;
    s->iTotalScore.iEnabled = en;
    s->iChainScore.iEnabled = en;
    return true;
}

/* 0x10081A7C: CSnake::SetAI */
bool decomp_snake_set_ai(Cpu *cpu) {
    GUEST_PTR(CSnake, cpu->r[0])->iIsAI = (uint8_t)cpu->r[1];
    return true;
}

/* 0x10081A8C: CSnake::UpdateAI */
bool decomp_snake_update_ai(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    uint32_t tmp_sp = cpu->r[13] - 16u;
    call_guest_fn(cpu, 0x10042388u, tmp_sp, s->iArena, s->iPlayerIdx, 1u);
    TVector4 target;
    memcpy(&target, mem_ptr(tmp_sp), 16);

    TVector4 diff;
    vec4_set(&diff,
             target.x - s->iTargetNode.iWorldPos.x,
             target.y - s->iTargetNode.iWorldPos.y,
             target.z - s->iTargetNode.iWorldPos.z);

    s->iKeyDown[3] = 1;
    s->iKeyHandled[3] = 0;

    TFixed ax = (diff.x < 0) ? -diff.x : diff.x;
    if (ax <= FX_ONE) return true;

    int32_t steered = 0;
    if (diff.x < 0) {
        steered = 1;
        switch (s->iDir) {
            case 1: case 2: s->iNextDir = 4; break;
            case 8:         s->iNextDir = 1; break;
            case 0x82:      s->iNextDir = 0x86; break;
            case 0x84:      s->iNextDir = 0x83; break;
            case 0x86:      s->iNextDir = 0x85; break;
            case 0x81: case 0x83: case 0x85: steered = 0; break;
            default: break;
        }
    }
    if (!steered && diff.x > 0) {
        steered = 1;
        switch (s->iDir) {
            case 1: case 2: s->iNextDir = 8; break;
            case 4:         s->iNextDir = 1; break;
            case 0x81:      s->iNextDir = 0x83; break;
            case 0x83:      s->iNextDir = 0x84; break;
            case 0x85:      s->iNextDir = 0x86; break;
            case 0x82: case 0x84: case 0x86: steered = 0; break;
            default: break;
        }
    }
    if (!steered && diff.z < 0) {
        steered = 1;
        switch (s->iDir) {
            case 1:         s->iNextDir = 8; break;
            case 4: case 8: s->iNextDir = 2; break;
            case 0x81:      s->iNextDir = 0x85; break;
            case 0x82:      s->iNextDir = 0x86; break;
            case 0x83:      s->iNextDir = 0x81; break;
            case 0x84:      s->iNextDir = 0x82; break;
            case 0x85: case 0x86: steered = 0; break;
            default: break;
        }
    }
    if (!steered && diff.z > 0) {
        switch (s->iDir) {
            case 2:         s->iNextDir = 8; break;
            case 4: case 8: s->iNextDir = 1; break;
            case 0x81:      s->iNextDir = 0x83; break;
            case 0x82:      s->iNextDir = 0x84; break;
            case 0x85:      s->iNextDir = 0x81; break;
            case 0x86:      s->iNextDir = 0x82; break;
            default: break;
        }
    }
    return true;
}

/* Check whether stepping from target tile in cand_dir is open (not wall/OOB/own body) */
static bool snake_probe_dir_safe(Cpu *cpu, const CSnake *s, int32_t cand_dir) {
    if (!s || s->iArena == 0) return false;
    const CArena *a = GUEST_PTR(const CArena, s->iArena);
    TVector4 step_g, step_w;
    arena_dir_to_step(a, &step_g, &step_w, &s->iTargetNode.iGridPos, cand_dir);
    TVector4 probe = s->iTargetNode.iGridPos;
    probe.x += step_g.x;
    probe.y += step_g.y;
    probe.z += step_g.z;
    uint32_t tmp_sp = cpu->r[13] - 16u;
    memcpy(mem_ptr(tmp_sp), &probe, 16);
    call_guest_fn(cpu, 0x1003E230u, s->iArena, tmp_sp, 0, 0);
    memcpy(&probe, mem_ptr(tmp_sp), 16);
    if (arena_is_oob(a, &probe)) return false;
    uint32_t fl = arena_get_tile_flags(a, &probe);
    uint32_t own_bit = (1u << s->iPlayerIdx) << 24;
    if ((fl & 0x00020200u) == 0x00020200u ||
        (fl & 0x00020100u) == 0x00020100u ||
        (fl & own_bit) != 0) {
        return false;
    }
    return true;
}

void snake_handle_4way_key(Cpu *cpu, CSnake *s, int32_t dir4, uint8_t pressed) {
    if (!snake_is_human_active(s) || dir4 < 0 || dir4 > 3) return;
    SnakeCtrlExt *ext = snake_ext(s);
    bool rising = (pressed != 0 && ext->fourway_down[dir4] == 0);
    ext->fourway_down[dir4] = pressed ? 1 : 0;
    if (rising) {
        ext->fourway_last = dir4;
    } else if (!pressed && ext->fourway_last == dir4) {
        ext->fourway_last = -1;
        for (int i = 0; i < 4; i++) {
            if (ext->fourway_down[i]) { ext->fourway_last = i; break; }
        }
    }
    if (!rising) return;

    if (g_cfg.ctrl_steer_mode == 1) {
        /* 4-Way Fixed Camera: map screen U/D/L/R directly to world directions (cam_yaw = 0) */
        int32_t ref_dir = s->iDir;
        if (ext->abs_queue_len > 0) {
            ref_dir = ext->abs_queue_dir[ext->abs_queue_len - 1];
        } else if (s->iNextDir != s->iDir) {
            ref_dir = s->iNextDir;
        }
        int32_t cand = snake_resolve_4way_dir(s, dir4, 0, ref_dir);
        if (cand != 0 && cand != ref_dir) {
            ext->fresh_turn_press = 1;
            if (g_cfg.ctrl_turn_queue && ext->abs_queue_len >= 2) {
                /* Re-evaluate slot 1 against slot 0 so overwriting never creates a 180 reversal */
                int32_t ref0 = ext->abs_queue_dir[0];
                int32_t cand2 = snake_resolve_4way_dir(s, dir4, 0, ref0);
                if (cand2 != 0 && cand2 != ref0)
                    ext->abs_queue_dir[1] = cand2;
            } else {
                snake_abs_queue_push(ext, cand, g_cfg.ctrl_turn_queue);
            }
        }
    } else if (g_cfg.ctrl_steer_mode == 2) {
        /* 4-Way Chase Camera: Left/Right turn relative, Up cancels pending turn, Down = smart 180 U-turn */
        uint8_t wide = s->iKeyDown[4] ? 1 : 0;
        if (dir4 == 0) {
            ext->fresh_turn_press = 1;
            snake_rel_queue_push(ext, 0, wide, g_cfg.ctrl_turn_queue);
        } else if (dir4 == 1) {
            ext->fresh_turn_press = 1;
            snake_rel_queue_push(ext, 1, wide, g_cfg.ctrl_turn_queue);
        } else if (dir4 == 2) {
            /* Up = stay straight / cancel any unexecuted buffered turn */
            ext->rel_queue_len = 0;
            ext->latched_press[0] = 0;
            ext->latched_press[1] = 0;
            ext->fresh_turn_press = 0;
            ext->grace_eligible = 0;
            s->iNextDir = s->iDir;
        } else if (dir4 == 3) {
            /* Down = smart 180-degree hairpin U-turn choosing open side away from walls */
            bool top = (s->iHeadNode.iGridPos.y > 0);
            int32_t dir_l = snake_apply_relative_turn(s->iDir, top, wide != 0);
            int32_t dir_r = snake_apply_relative_turn(s->iDir, !top, wide != 0);
            bool l_safe = snake_probe_dir_safe(cpu, s, dir_l);
            bool r_safe = snake_probe_dir_safe(cpu, s, dir_r);
            uint8_t chosen_side = (!l_safe && r_safe) ? 1 : 0;
            ext->rel_queue_len = 0;
            ext->fresh_turn_press = 1;
            snake_rel_queue_push(ext, chosen_side, wide, true);
            snake_rel_queue_push(ext, chosen_side, wide, true);
        }
    }
}

/* 0x10081E7C: CSnake::ProcessInput */
bool decomp_snake_process_input(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);

    if (s->iPlaybackMode) {
        uint32_t word = s->iReplayBuf[s->iReplayReadIdx];
        for (int i = 0; i < 9; i++) {
            uint8_t bit = (word & (1u << i)) ? 1 : 0;
            if (s->iKeyDown[i] != bit) {
                s->iKeyDown[i] = bit;
                s->iKeyHandled[i] = 0;
            }
        }
        s->iReplayReadIdx++;
        if (s->iReplayReadIdx >= 512u) s->iReplayReadIdx = 0;
        if (s->iReplayReadIdx >= s->iReplayWriteIdx)
            s->iReplayReadIdx -= s->iReplayWriteIdx;
    } else {
        for (int i = 0; i < 9; i++) {
            if (s->iKeyDown[i])
                s->iReplayBuf[s->iReplayWriteIdx] |= (1u << i);
            else
                s->iReplayBuf[s->iReplayWriteIdx] &= ~(1u << i);
        }
        if (s->iReplayWriteIdx >= 512u) s->iReplayWriteIdx = 0;
        s->iReplayWriteIdx = (s->iReplayWriteIdx + 1u) & 0x1FFu;
    }

    bool human = snake_is_human_active(s);
    SnakeCtrlExt *ext = snake_ext(s);
    bool had_fresh_turn = (human && ext->fresh_turn_press != 0);
    bool was_t0_armed   = (human && ext->t0_pivot_armed != 0);
    int32_t prev_next_dir = s->iNextDir;
    ext->fresh_turn_press = 0;
    ext->grace_eligible   = 0;
    ext->t0_pivot_armed   = 0;
    ext->t0_pivot_pending = 0;

    if (human && g_cfg.ctrl_steer_mode == 1) {
        /* 4-Way Fixed Camera steering */
        s->iKeyHandled[0] = 1;
        s->iKeyHandled[1] = 1;
        ext->rel_queue_len = 0;

        if (ext->abs_queue_len > 0) {
            if (!g_cfg.ctrl_turn_queue || s->iNextDir == s->iDir) {
                int32_t next_d = ext->abs_queue_dir[0];
                ext->abs_queue_dir[0] = ext->abs_queue_dir[1];
                ext->abs_queue_len--;
                TFixed cur_yaw = snake_dir_to_yaw(s->iDir);
                TFixed nxt_yaw = snake_dir_to_yaw(next_d);
                TFixed diff = math_angle_diff(cur_yaw, nxt_yaw);
                if (diff < 0) diff = -diff;
                if (next_d != 0 && next_d != s->iDir && diff < 0x700) {
                    s->iNextDir = next_d;
                }
            }
        } else if (s->iNextDir == s->iDir && ext->fourway_last >= 0 && ext->fourway_down[ext->fourway_last]) {
            /* Continuous held direction support when sliding thumb across D-pad */
            int32_t cand = snake_resolve_4way_dir(s, ext->fourway_last, 0, s->iDir);
            if (cand != 0 && cand != s->iDir) {
                s->iNextDir = cand;
            }
        }
    } else if (human && (g_cfg.ctrl_steer_mode == 2 || g_cfg.ctrl_turn_queue)) {
        /* Relative 2-step turn queue (used by both Relative + Turn Queue and 4-Way Chase Cam) */
        s->iKeyHandled[0] = 1;
        s->iKeyHandled[1] = 1;
        ext->latched_press[0] = 0;
        ext->latched_press[1] = 0;
        ext->abs_queue_len = 0;

        if (ext->rel_queue_len > 0 && (s->iNextDir == s->iDir || !g_cfg.ctrl_turn_queue)) {
            uint8_t side = ext->rel_queue_side[0];
            uint8_t wide = ext->rel_queue_wide[0];
            ext->rel_queue_side[0] = ext->rel_queue_side[1];
            ext->rel_queue_wide[0] = ext->rel_queue_wide[1];
            ext->rel_queue_len--;
            bool top = (s->iHeadNode.iGridPos.y > 0);
            bool turn_left = (side == 0) ? top : !top;
            s->iNextDir = snake_apply_relative_turn(s->iDir, turn_left, wide != 0);
        }
    } else {
        /* Authentic Relative steering (optionally with tap-latch fix for short <47ms taps) */
        ext->rel_queue_len = 0;
        ext->abs_queue_len = 0;
        bool p0 = (s->iKeyDown[0] && !s->iKeyHandled[0]) || (human && g_cfg.ctrl_tap_latch && ext->latched_press[0]);
        bool p1 = (s->iKeyDown[1] && !s->iKeyHandled[1]) || (human && g_cfg.ctrl_tap_latch && ext->latched_press[1]);

        int32_t turn_right = 0;
        int32_t turn_left = 0;
        if (s->iHeadNode.iGridPos.y > 0) {
            if (p0) { s->iKeyHandled[0] = 1; ext->latched_press[0] = 0; turn_left = 1; }
            if (p1) { s->iKeyHandled[1] = 1; ext->latched_press[1] = 0; turn_right = 1; }
        } else {
            if (p0) { s->iKeyHandled[0] = 1; ext->latched_press[0] = 0; turn_right = 1; }
            if (p1) { s->iKeyHandled[1] = 1; ext->latched_press[1] = 0; turn_left = 1; }
        }

        if (turn_left)
            s->iNextDir = snake_apply_relative_turn(s->iDir, true, s->iKeyDown[4] != 0);
        if (turn_right)
            s->iNextDir = snake_apply_relative_turn(s->iDir, false, s->iKeyDown[4] != 0);
    }

    /* Visual-synced T0 center pivot: if the visual head was still approaching tile center
     * during T0 (while the current tile stayed lit) and a turn arrived before T1, redirect
     * right at iSubStep == 0 with zero rewind and zero next-tile flicker. */
    if (human && was_t0_armed && g_cfg.ctrl_low_latency &&
        s->iSubStep == 0 && s->iNextDir != s->iDir) {
        ext->t0_pivot_pending = 1;
    }

    /* Corner grace (if explicitly enabled) may only fire when a brand-new manual tap arrives
     * after the snake has already passed tile center (iSubStep 1..ctrl_corner_grace) with no
     * turn previously queued — never on turns pressed at iSubStep 0 or popped from turn queue. */
    if (human && g_cfg.ctrl_corner_grace > 0 &&
        had_fresh_turn &&
        prev_next_dir == s->iDir &&
        s->iNextDir != s->iDir &&
        s->iSubStep >= 1 && s->iSubStep <= g_cfg.ctrl_corner_grace) {
        ext->grace_eligible = 1;
    }

    /* Camera peek left/right (keys 6 & 7) */
    if (s->iKeyDown[6])
        s->iTiltAngle = (s->iHeadNode.iWorldPos.y > 0) ? 0x38E : -0x38E;
    if (s->iKeyDown[7])
        s->iTiltAngle = (s->iHeadNode.iWorldPos.y > 0) ? -0x38E : 0x38E;
    if (!s->iKeyDown[6] && !s->iKeyDown[7])
        s->iTiltAngle = 0;

    /* Speed boost (key 2) / brake (key 5) */
    bool boost_active = (s->iKeyDown[2] && !s->iKeyHandled[2]) || (human && g_cfg.ctrl_tap_latch && ext->latched_press[2]);
    if (human) ext->latched_press[2] = 0;
    if (boost_active) {
        uint32_t prev_idx = (s->iReplayWriteIdx - 2u) & 0x1FFu;
        bool boost_onset = ((s->iReplayBuf[prev_idx] & 4u) == 0);
        if (boost_onset)
            snake_play_sfx(cpu, s, 12, 0);
        if (snake_get_energy(s) > 0) {
            if (human && boost_onset) hooks_push_haptic(HAPTIC_BOOST);
            snake_boost_speed(s);
            s->iEnergy--;
        } else {
            snake_play_sfx(cpu, s, 7, 0);
            snake_decay_speed(s);
            s->iKeyHandled[2] = 1;
        }
    } else {
        if (s->iKeyDown[5] && !s->iKeyHandled[5]) {
            if (snake_get_energy(s) > 0) {
                s->iBaseSpeed = 0x800;
                s->iEnergy -= 2;
            }
            if (snake_get_energy(s) < 0) {
                s->iKeyHandled[5] = 1;
                snake_play_sfx(cpu, s, 7, 0);
            }
        }
        snake_decay_speed(s);
    }

    /* Use held powerup (key 3) */
    bool use_item = (s->iKeyDown[3] && !s->iKeyHandled[3]) || (human && g_cfg.ctrl_tap_latch && ext->latched_press[3]);
    if (use_item) {
        snake_activate_powerup(cpu, s, s->iHeldPowerup);
        s->iHeldPowerup = -1;
        s->iKeyHandled[3] = 1;
        if (human) ext->latched_press[3] = 0;
    }

    /* Tick active powerup timers */
    for (int i = 0; i < 4; i++) {
        if (s->iPowerupTimers[i] > 0)
            s->iPowerupTimers[i]--;
        if (s->iPowerupTimers[i] <= 0) {
            if (s->iActivePowerups[i] == 0x16000)
                call_guest_fn(cpu, 0x1000B718u, s->iEngine, 2u, 0, 0);
            s->iPowerupTimers[i] = 0;
            s->iActivePowerups[i] = -1;
        }
    }
    return true;
}

/* 0x10082624: CSnake::GetEnergy */
bool decomp_snake_get_energy(Cpu *cpu) {
    cpu->r[0] = (uint32_t)snake_get_energy(GUEST_PTR(CSnake, cpu->r[0]));
    return true;
}

/* 0x1008264C: CSnake::SetKey */
bool decomp_snake_set_key(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    int32_t key = (int32_t)cpu->r[1];
    uint8_t down = (uint8_t)cpu->r[2];
    if (s->iIsAI || key < 0 || key >= 9) return true;
    uint8_t prev = s->iKeyDown[key];
    s->iKeyDown[key] = down;
    s->iKeyHandled[key] = 0;

    if (down != 0 && snake_is_human_active(s)) {
        SnakeCtrlExt *ext = snake_ext(s);
        if (g_cfg.ctrl_tap_latch) {
            ext->latched_press[key] = 1;
        }
        if ((key == 0 || key == 1) && prev == 0) {
            ext->fresh_turn_press = 1;
            if (g_cfg.ctrl_turn_queue && g_cfg.ctrl_steer_mode == 0) {
                snake_rel_queue_push(ext, (uint8_t)key, s->iKeyDown[4] ? 1 : 0, true);
            }
        }
    }
    return true;
}

/* 0x10082684: CSnake::ClearKeys */
bool decomp_snake_clear_keys(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    for (int i = 0; i < 9; i++) {
        s->iKeyDown[i] = 0;
        s->iKeyHandled[i] = 0;
    }
    snake_ctrl_reset(s->iPlayerIdx);
    return true;
}

/* 0x100826B4: CSnake::PlaySfx */
bool decomp_snake_play_sfx(Cpu *cpu) {
    snake_play_sfx(cpu, GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

/* 0x10082784: CSnake::AwardKill */
bool decomp_snake_award_kill(Cpu *cpu) {
    snake_award_kill(cpu, GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1], (uint8_t)cpu->r[2]);
    return true;
}

/* 0x100828B0: CSnake::ResetScores */
bool decomp_snake_reset_scores(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    uint32_t tick = cpu->r[1];
    s->iStartTick = tick;
    s->iNowTick = tick;
    score_reset(&s->iTotalScore);
    score_reset(&s->iChainScore);
    s->iFirstKillTime = 0;
    s->iTotalSliced = 0;
    s->iTotalKills = 0;
    return true;
}

/* 0x100828EC: CSnake::AwardSlice */
bool decomp_snake_award_slice(Cpu *cpu) {
    snake_award_slice(GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1], (uint8_t)cpu->r[2]);
    return true;
}

/* 0x1008294C: CSnake::AwardBixKill */
bool decomp_snake_award_bix_kill(Cpu *cpu) {
    score_add(&GUEST_PTR(CSnake, cpu->r[0])->iTotalScore, 200, 0xFFFFu, 1);
    return true;
}

/* 0x10082984: CSnake::StartDying */
bool decomp_snake_start_dying(Cpu *cpu) {
    snake_start_dying(GUEST_PTR(CSnake, cpu->r[0]));
    return true;
}

/* 0x100829E8: CSnake::TriggerExplosion */
bool decomp_snake_trigger_explosion(Cpu *cpu) {
    snake_trigger_explosion(cpu, GUEST_PTR(CSnake, cpu->r[0]), cpu->r[0]);
    return true;
}

/* 0x10082AD4: CSnake::DestroyExplosion */
bool decomp_snake_destroy_explosion(Cpu *cpu) {
    snake_destroy_explosion(cpu, GUEST_PTR(CSnake, cpu->r[0]));
    return true;
}

/* 0x10082B08: CSnake::WrappedDelta */
bool decomp_snake_wrapped_delta(Cpu *cpu) {
    snake_wrapped_delta(GUEST_PTR(CSnake, cpu->r[0]),
                        GUEST_PTR(TVector4, cpu->r[1]),
                        GUEST_PTR(TVector4, cpu->r[2]),
                        GUEST_PTR(TVector4, cpu->r[3]));
    return true;
}

/* 0x10082C48: CSnake::AngleDeltaVec */
bool decomp_snake_angle_delta_vec(Cpu *cpu) {
    snake_angle_delta_vec(GUEST_PTR(TVector4, cpu->r[1]),
                          GUEST_PTR(TVector4, cpu->r[2]),
                          GUEST_PTR(TVector4, cpu->r[3]));
    return true;
}

/* 0x10082D0C: CSnake::PreStep */
bool decomp_snake_pre_step(Cpu *cpu) {
    uint32_t s_va = cpu->r[0];
    CSnake *s = GUEST_PTR(CSnake, s_va);
    if (!s->iActive) return true;

    s->iNowTick = cpu->r[1];
    score_update(&s->iTotalScore);
    score_update(&s->iChainScore);
    s->iLastPickupEvent = -1;
    s->iFlashStep = 0x200;

    int32_t inv_timer = snake_get_powerup_timer(s, 0x16000);
    if (inv_timer > 0) {
        if (inv_timer <= 40) s->iFlashStep = 0x400;
        if (!(call_guest_fn(cpu, 0x1000B738u, s->iEngine, 2u, 0, 0) & 0xFFu))
            snake_play_sfx(cpu, s, 2, 1);
    }

    if (s->iFlashDir) {
        s->iFlashPhase += s->iFlashStep;
        if (s->iFlashPhase >= FX_ONE) {
            s->iDamageFlash = 0;
            s->iFlashPhase = FX_ONE;
            s->iFlashDir = 0;
        }
    } else {
        s->iFlashPhase -= s->iFlashStep;
        if (s->iFlashPhase <= 0) {
            s->iFlashPhase = 0;
            s->iFlashDir = 1;
        }
    }

    s->iPrevHeadGridPos = s->iTargetNode.iGridPos;
    if (s->iFrozen) return true;

    if (s->iIsAI) {
        uint32_t saved_r0 = cpu->r[0];
        cpu->r[0] = s_va;
        decomp_snake_update_ai(cpu);
        cpu->r[0] = saved_r0;
    }
    {
        uint32_t saved_r0 = cpu->r[0];
        cpu->r[0] = s_va;
        decomp_snake_process_input(cpu);
        cpu->r[0] = saved_r0;
    }

    if (s->iGhostActive) {
        s->iSavedScale -= 0x200;
        if (s->iSavedScale <= 0)
            s->iGhostActive = 0;
    }

    if (s->iPendingTeleport) {
        CArena *a = GUEST_PTR(CArena, s->iArena);
        TSnakeNode *ring = snake_ring(s);

        uint32_t tmp_sp = cpu->r[13] - 32u;
        call_guest_fn(cpu, 0x10042B80u, s->iArena, tmp_sp, 0, 0);
        TVector4 new_grid;
        memcpy(&new_grid, mem_ptr(tmp_sp), 16);

        TVector4 old_w, new_w;
        arena_grid_to_world(a, &old_w, &ring[s->iRingHead].iGridPos);
        arena_grid_to_world(a, &new_w, &new_grid);

        s->iHeadNode.iWorldPos.x += new_w.x - old_w.x;
        s->iHeadNode.iWorldPos.y += new_w.y - old_w.y;
        s->iHeadNode.iWorldPos.z += new_w.z - old_w.z;
        s->iHeadNode.iFlags |= 0x4000u;
        ring[s->iRingHead].iFlags |= 0x4000u;

        s->iTargetNode.iGridPos = new_grid;
        arena_grid_to_world(a, &s->iTargetNode.iWorldPos, &s->iTargetNode.iGridPos);

        uint32_t ring_head_va = s->iRingBuf + (uint32_t)(s->iRingHead * (int32_t)sizeof(TSnakeNode));
        uint32_t stk[3] = { 0u, 0u, 0u };
        call_guest_fn_stack(cpu, 0x1004209Cu, s->iArena, 14u,
                            ring_head_va + 0x10u, s_va + 0x8Cu, stk, 3);

        TVector4 next_w;
        vec4_set(&next_w,
                 s->iHeadNode.iWorldPos.x + s->iDeltaNode.iWorldPos.x,
                 s->iHeadNode.iWorldPos.y + s->iDeltaNode.iWorldPos.y,
                 s->iHeadNode.iWorldPos.z + s->iDeltaNode.iWorldPos.z);
        memcpy(mem_ptr(tmp_sp), &next_w, 16);
        call_guest_fn_stack(cpu, 0x1004209Cu, s->iArena, 14u,
                            tmp_sp, s_va + 0x8Cu, stk, 3);

        s->iPendingTeleport = 0;
    }

    s->iEnergyRegenTick = (s->iEnergyRegenTick + 1) & 7;
    if (s->iEnergyRegenTick == 0 && s->iEnergy <= 99)
        s->iEnergy++;

    TSnakeNode *ring = snake_ring(s);
    int32_t k = 0;
    for (;;) {
        int32_t idx = (s->iRingHead - k) & 0x3F;
        if ((ring[idx].iFlags & 0x8000u) == 0) break;
        ring[idx].iFlags &= ~0x8000u;
        k++;
    }
    return true;
}

static void snake_on_enter_target_tile(Cpu *cpu, CSnake *s, uint32_t s_va, CArena *a, uint32_t next_flags) {
    /* Speed-up / slow-down pad tiles */
    if (next_flags & 0x40000u) {
        s->iBaseSpeed += 0x800;
        if (s->iBaseSpeed > 0x6000) s->iBaseSpeed = 0x6000;
    } else if (next_flags & 0x80000u) {
        s->iBaseSpeed = 0x800;
    } else if (s->iBaseSpeed < a->iFieldF3F4) {
        s->iBaseSpeed += 0x200;
        if (s->iBaseSpeed > a->iFieldF3F4) s->iBaseSpeed = a->iFieldF3F4;
    } else if (s->iBaseSpeed > a->iFieldF3F4) {
        s->iBaseSpeed -= 0x200;
        if (s->iBaseSpeed < FX_ONE) s->iBaseSpeed = a->iFieldF3F4;
    }

    /* Stop combo sound if combo ended */
    if (call_guest_fn(cpu, 0x1000B738u, s->iEngine, 6u, 0, 0) & 0xFFu) {
        if (s->iGhostMode || !s->iInCombo)
            call_guest_fn(cpu, 0x1000B718u, s->iEngine, 6u, 0, 0);
    }

    if (s->iGhostMode) return;

    /* Pickup collection */
    if ((next_flags & 0x10800u) == 0x10000u) {
        int32_t pts = (int32_t)call_guest_fn(cpu, 0x100427ACu, s->iArena, s_va + 0x14u, 0, 0);
        uint32_t ptype = next_flags & 0x6001F000u;

        if (ptype != 0x19000u)
            snake_play_sfx(cpu, s, 0, 0);
        if (snake_is_human_active(s))
            hooks_push_haptic(HAPTIC_PICKUP);

        if (ptype & 0x20000000u) {
            int32_t bit = ((int32_t)(ptype & 0xF000u) >> 12) - 1;
            call_guest_fn(cpu, 0x10021BD4u, s->iEngine, 0x20000000u, 1u << bit, 0);
        }
        if (ptype & 0x40000000u) {
            int32_t bit = ((int32_t)(ptype & 0xF000u) >> 12) - 1;
            call_guest_fn(cpu, 0x10021BD4u, s->iEngine, 0x40000000u, 1u << bit, 0);
        }
        if (ptype == 0x1B000u) {
            call_guest_fn(cpu, 0x10021BD4u, s->iEngine, 0x1B000u, 0, 0);
        }

        s->iTargetNode.iFlags |= 0x400u;
        if (ptype == 0x19000u)
            s->iTargetNode.iFlags &= ~0x400u;

        score_add(&s->iTotalScore, pts, 0xFFFFu, 1);

        switch (ptype) {
            case 0x11000u:
            case 0x1A000u:
            case 0x1D000u:
                s->iLastPickupEvent = 4;
                s->iPendingGrow = 1;
                s->iSavedSubFrac = s->iSubFrac;
                break;
            case 0x12000u:
                s->iLastPickupEvent = 6;
                s->iGrowForever = 1;
                s->iSavedSubFrac = s->iSubFrac;
                break;
            case 0x13000u:
                s->iLastPickupEvent = 7;
                s->iEnergy += 10;
                if (s->iEnergy > 100) s->iEnergy = 100;
                break;
            case 0x14000u:
                s->iLastPickupEvent = 8;
                s->iEnergy = 100;
                break;
            case 0x15000u:
                s->iLastPickupEvent = 1;
                if (s->iOrbitFX != 0)
                    snake_orbit_add(GUEST_PTR(CSnakeOrbitFX, s->iOrbitFX));
                break;
            case 0x16000u:
                s->iLastPickupEvent = 0;
                s->iHeldPowerup = (int32_t)ptype;
                break;
            case 0x17000u:
                s->iLastPickupEvent = 2;
                s->iHeldPowerup = (int32_t)ptype;
                break;
            case 0x18000u:
                s->iLastPickupEvent = 3;
                s->iHeldPowerup = (int32_t)ptype;
                break;
            default:
                break;
        }
    }

    /* Glow-chain / combo pads */
    int32_t tier = s->iLength >> 4;
    if (next_flags & 0x100000u) {
        snake_play_sfx(cpu, s, 6, 1);
        int32_t tile_idx = 0;
        const TVector4 *gp = &s->iTargetNode.iGridPos;
        if (gp->x >= 0 && gp->z >= 0 &&
            gp->x < (a->iWidth << 12) && gp->z < (a->iHeight << 12)) {
            int32_t ty = fp12_trunc_arm(gp->y);
            if (ty < 0) ty = 0;
            int32_t tx = fp12_trunc_arm(gp->x);
            int32_t tz = fp12_trunc_arm(gp->z);
            tile_idx = (ty * a->iHeight + tz) * a->iWidth + tx;
        }

        if (s->iInCombo) {
            s->iComboEndTile = tile_idx;
            s->iInCombo = 0;
            int32_t pts = (int32_t)a->iField2C4[tier];
            score_add(&s->iChainScore, pts, 0xFFFFu, 1);
            score_add(&s->iTotalScore, pts, 0, 0);

            if (s->iComboHasStart) {
                snake_play_sfx(cpu, s, 5, 0);
                if (snake_is_human_active(s))
                    hooks_push_haptic(HAPTIC_COMBO);
                score_add(&s->iChainScore, a->iField2D4, 0xFFFFu, 1);
                score_add(&s->iTotalScore, a->iField2D4, 0, 0);
                call_guest_fn(cpu, 0x1004860Cu, s->iArena,
                              (uint32_t)s->iComboStartTile,
                              (uint32_t)s->iComboEndTile, 0);
                s->iTotalScore.iMultiplier++;
                if ((uint32_t)s->iTotalScore.iMultiplier > (uint32_t)s->iTotalScore.iMaxMultiplier)
                    s->iTotalScore.iMaxMultiplier = s->iTotalScore.iMultiplier;
                s->iMultFlashActive = 1;
                s->iMultFlashScale = FX_ONE;
                s->iMultFlashTimer = 0;
            } else {
                s->iTotalScore.iMultiplier = 1;
            }
        } else {
            s->iComboStartTile = tile_idx;
            s->iComboEndTile = -1;
            score_reset(&s->iChainScore);
            s->iChainScore.iMultiplier = s->iTotalScore.iMultiplier;
            int32_t pts = (int32_t)a->iField2C4[tier];
            score_add(&s->iChainScore, pts, 0xFFFFu, 1);
            score_add(&s->iTotalScore, pts, 0, 0);
            s->iComboHasStart = 1;
            s->iInCombo = 1;
        }
    } else if (next_flags & 0x200000u) {
        snake_play_sfx(cpu, s, 6, 1);
        int32_t pts = (int32_t)a->iField2C4[tier];
        if (s->iInCombo) {
            score_add(&s->iTotalScore, pts, 0, 0);
            score_add(&s->iChainScore, pts, 0xFFFFu, 1);
        } else {
            s->iComboStartTile = -1;
            s->iComboEndTile = -1;
            score_reset(&s->iChainScore);
            s->iChainScore.iMultiplier = s->iTotalScore.iMultiplier;
            score_add(&s->iChainScore, pts, 0xFFFFu, 1);
            score_add(&s->iTotalScore, pts, 0, 0);
            s->iInCombo = 1;
            s->iComboHasStart = 0;
        }
    } else if (s->iInCombo) {
        snake_play_sfx(cpu, s, 6, 1);
        s->iTotalScore.iMultiplier = 1;
        s->iMultFlashActive = 0;
        s->iMultFlashScale = 0;
        s->iMultFlashTimer = 0;
        s->iInCombo = 0;
        s->iComboHasStart = 0;
    }
}

/* Late-turn corner grace: if a human turn arrives 1..2 substeps after passing a tile center
 * on plain straight floor, cleanly pivot from that tile center onto the new safe tile so the
 * player does not wait a full extra 187.5 ms tile. */
static void snake_try_corner_grace(Cpu *cpu, CSnake *s, uint32_t s_va, CArena *a, TSnakeNode *ring) {
    if (g_cfg.ctrl_corner_grace <= 0 || !snake_is_human_active(s)) return;
    SnakeCtrlExt *ext = snake_ext(s);
    if (!ext->grace_eligible) return;
    ext->grace_eligible = 0;

    if (s->iDying || s->iDead || s->iFlipping || s->iPendingFlip || s->iPendingTeleport) return;
    if (s->iSubStep < 1 || s->iSubStep > g_cfg.ctrl_corner_grace) return;
    if (s->iNextDir == s->iDir || s->iLength <= 4) return;
    if (ext->grace_used_this_tile || ext->prev_tile_had_event) return;

    int32_t k = s->iSubStep;
    int32_t anchor_idx = (s->iRingHead - k) & 0x3F;
    if ((ring[anchor_idx].iFlags & 0x800u) == 0) return;

    TVector4 cur_grid = ring[anchor_idx].iGridPos;
    if (arena_is_oob(a, &cur_grid)) return;
    if (arena_get_tile_flags(a, &cur_grid) & 0x400000u) return;

    TVector4 step_g, step_w;
    arena_dir_to_step(a, &step_g, &step_w, &cur_grid, s->iNextDir);
    if (step_g.y != 0) return;

    TVector4 new_next_grid = cur_grid;
    new_next_grid.x += step_g.x;
    new_next_grid.y += step_g.y;
    new_next_grid.z += step_g.z;

    uint32_t tmp_sp = cpu->r[13] - 16u;
    memcpy(mem_ptr(tmp_sp), &new_next_grid, 16);
    call_guest_fn(cpu, 0x1003E230u, s->iArena, tmp_sp, 0, 0);
    memcpy(&new_next_grid, mem_ptr(tmp_sp), 16);
    if (arena_is_oob(a, &new_next_grid)) return;

    uint32_t new_flags = arena_get_tile_flags(a, &new_next_grid);
    uint32_t own_bit = (1u << s->iPlayerIdx) << 24;
    if ((new_flags & 0x00020200u) == 0x00020200u ||
        (new_flags & 0x00020100u) == 0x00020100u ||
        (new_flags & own_bit) != 0) {
        return; /* Never snap into a wall or self; fall back to normal next-tile turn */
    }

    /* Clear old straight-ahead target tile occupancy if no body segment sits on it */
    bool body_on_old = false;
    for (int32_t bi = k; bi < s->iLength; bi++) {
        int32_t ridx = (s->iRingHead - bi) & 0x3F;
        if (vec3_eq(&ring[ridx].iGridPos, &s->iTargetNode.iGridPos)) {
            body_on_old = true;
            break;
        }
    }
    if (!body_on_old) {
        call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x14u, 0u);
    }

    /* Capture pre-rewind head world pos so High-FPS camera can absorb only the actual rewind jump */
    TVector4 pre_rewind_head = {
        fx_mul(s->iDeltaNode.iWorldPos.x, s->iSubFrac) + s->iHeadNode.iWorldPos.x,
        fx_mul(s->iDeltaNode.iWorldPos.y, s->iSubFrac) + s->iHeadNode.iWorldPos.y,
        fx_mul(s->iDeltaNode.iWorldPos.z, s->iSubFrac) + s->iHeadNode.iWorldPos.z,
        FX_ONE
    };

    /* Rewind ring head to tile center anchor and redirect along iNextDir */
    s->iRingHead = anchor_idx;
    s->iHeadNode = ring[anchor_idx];
    s->iHeadNode.iFlags = 0;

    s->iTargetNode = s->iHeadNode;
    s->iTargetNode.iFlags = 0;
    s->iTargetNode.iGridPos = new_next_grid;
    arena_grid_to_world(a, &s->iTargetNode.iWorldPos, &new_next_grid);

    s->iDeltaNode.iGridPos = step_g;
    s->iDeltaNode.iWorldPos = step_w;

    call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x6Cu, 1u);
    call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x14u, 1u);

    snake_build_turn_spline(s);

    /* Re-advance k substeps along the new turn spline without altering tail or length */
    for (int32_t step = 0; step < k; step++) {
        s->iHeadNode.iWorldPos.x += s->iDeltaNode.iWorldPos.x;
        s->iHeadNode.iWorldPos.y += s->iDeltaNode.iWorldPos.y;
        s->iHeadNode.iWorldPos.z += s->iDeltaNode.iWorldPos.z;
        s->iHeadNode.iRot.x += s->iDeltaNode.iRot.x;
        s->iHeadNode.iRot.y += s->iDeltaNode.iRot.y;
        s->iHeadNode.iRot.z += s->iDeltaNode.iRot.z;
        ring[s->iRingHead].iRot = s->iHeadNode.iRot;

        if (s->iFlipping) {
            int32_t i0 = s->iRingHead & 0x3F;
            int32_t i1 = (s->iRingHead - 1) & 0x3F;
            int32_t i2 = (s->iRingHead - 2) & 0x3F;
            uint32_t f0 = ring[i0].iFlags;
            uint32_t f1 = ring[i1].iFlags;
            uint32_t f2 = ring[i2].iFlags;

            ring[i2] = s->iFlipNodesA[s->iFlipStep];
            s->iFlipStep++;
            ring[i1] = s->iFlipNodesA[s->iFlipStep];
            ring[i0] = s->iFlipNodesA[s->iFlipStep + 1];

            ring[i0].iFlags = f0;
            ring[i1].iFlags = f1;
            ring[i2].iFlags = f2;
        }

        s->iRingHead = (s->iRingHead + 1) & 0x3F;
        ring[s->iRingHead] = s->iHeadNode;
        ring[s->iRingHead].iFlags |= 0x8000u;
    }

    {
        TVector4 post_rewind_head = {
            fx_mul(s->iDeltaNode.iWorldPos.x, s->iSubFrac) + s->iHeadNode.iWorldPos.x,
            fx_mul(s->iDeltaNode.iWorldPos.y, s->iSubFrac) + s->iHeadNode.iWorldPos.y,
            fx_mul(s->iDeltaNode.iWorldPos.z, s->iSubFrac) + s->iHeadNode.iWorldPos.z,
            FX_ONE
        };
        interp_notify_snake_rewind(s_va, &pre_rewind_head, &post_rewind_head);
    }

    snake_on_enter_target_tile(cpu, s, s_va, a, new_flags);
    ext->grace_used_this_tile = 1;
    ext->prev_tile_had_event = ((new_flags & 0x3D0000u) != 0) ? 1 : 0;
}

/* Visual-synced T0 center pivot: in 60/120 Hz interpolated mode, while the visual head is
 * still approaching tile center (T0, iSubStep == 0), the current tile stays lit and the next
 * straight tile is held provisional. If a turn arrives before T1, redirect right at the exact
 * tile center with zero rewind, zero backward jump, and zero next-tile flicker. */
static void snake_try_t0_pivot(Cpu *cpu, CSnake *s, uint32_t s_va, CArena *a, TSnakeNode *ring) {
    SnakeCtrlExt *ext = snake_ext(s);
    if (!ext->t0_pivot_pending) return;
    ext->t0_pivot_pending = 0;

    if (!g_cfg.ctrl_low_latency || !snake_is_human_active(s)) return;
    if (s->iDying || s->iDead || s->iFlipping || s->iPendingFlip || s->iPendingTeleport) return;
    if (s->iSubStep != 0 || s->iNextDir == s->iDir || s->iLength <= 4) return;
    if (ext->prev_tile_had_event) return;
    if ((ring[s->iRingHead].iFlags & 0x800u) == 0) return;

    TVector4 cur_grid = s->iHeadNode.iGridPos;
    if (arena_is_oob(a, &cur_grid)) return;
    if (arena_get_tile_flags(a, &cur_grid) & 0x400000u) return;

    TVector4 step_g, step_w;
    arena_dir_to_step(a, &step_g, &step_w, &cur_grid, s->iNextDir);
    if (step_g.y != 0) return;

    TVector4 new_next_grid = cur_grid;
    new_next_grid.x += step_g.x;
    new_next_grid.y += step_g.y;
    new_next_grid.z += step_g.z;

    uint32_t tmp_sp = cpu->r[13] - 16u;
    memcpy(mem_ptr(tmp_sp), &new_next_grid, 16);
    call_guest_fn(cpu, 0x1003E230u, s->iArena, tmp_sp, 0, 0);
    memcpy(&new_next_grid, mem_ptr(tmp_sp), 16);
    if (arena_is_oob(a, &new_next_grid)) return;

    uint32_t new_flags = arena_get_tile_flags(a, &new_next_grid);
    uint32_t own_bit = (1u << s->iPlayerIdx) << 24;
    if ((new_flags & 0x00020200u) == 0x00020200u ||
        (new_flags & 0x00020100u) == 0x00020100u ||
        (new_flags & own_bit) != 0) {
        return; /* Never pivot into a wall or self; continue straight to normal tile turn */
    }

    /* Clear provisional straight-ahead target tile occupancy if no body segment sits on it */
    bool body_on_old = false;
    for (int32_t bi = 0; bi < s->iLength; bi++) {
        int32_t ridx = (s->iRingHead - bi) & 0x3F;
        if (vec3_eq(&ring[ridx].iGridPos, &s->iTargetNode.iGridPos)) {
            body_on_old = true;
            break;
        }
    }
    if (!body_on_old) {
        call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x14u, 0u);
    }

    /* Redirect cleanly at tile center (k = 0: zero rewind, zero ring mutation) */
    s->iHeadNode.iFlags = 0;
    s->iTargetNode = s->iHeadNode;
    s->iTargetNode.iFlags = 0;
    s->iTargetNode.iGridPos = new_next_grid;
    arena_grid_to_world(a, &s->iTargetNode.iWorldPos, &new_next_grid);

    s->iDeltaNode.iGridPos = step_g;
    s->iDeltaNode.iWorldPos = step_w;

    call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x6Cu, 1u);
    call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x14u, 1u);

    snake_build_turn_spline(s);
    snake_on_enter_target_tile(cpu, s, s_va, a, new_flags);
    ext->grace_used_this_tile = 1;
    ext->prev_tile_had_event = ((new_flags & 0x3D0000u) != 0) ? 1 : 0;
}

/* 0x10083140: CSnake::StepMovement */
bool decomp_snake_step_movement(Cpu *cpu) {
    uint32_t s_va = cpu->r[0];
    CSnake *s = GUEST_PTR(CSnake, s_va);
    if (!s->iActive || s->iFrozen) return true;

    CArena *a = GUEST_PTR(CArena, s->iArena);
    TSnakeNode *ring = snake_ring(s);

    /* Apply visual-synced T0 center pivot (zero rewind) or opt-in late-turn corner grace */
    snake_try_t0_pivot(cpu, s, s_va, a, ring);
    snake_try_corner_grace(cpu, s, s_va, a, ring);

    s->iMoveAccum += (s->iSpeed >> 2);

    while ((s->iMoveAccum - (s->iSubStep << 12)) >= FX_ONE) {
        s->iSubStep++;
        snake_ext(s)->t0_pivot_armed = 0;
        if (s->iDying) return true;

        s->iHeadNode.iWorldPos.x += s->iDeltaNode.iWorldPos.x;
        s->iHeadNode.iWorldPos.y += s->iDeltaNode.iWorldPos.y;
        s->iHeadNode.iWorldPos.z += s->iDeltaNode.iWorldPos.z;
        s->iHeadNode.iRot.x += s->iDeltaNode.iRot.x;
        s->iHeadNode.iRot.y += s->iDeltaNode.iRot.y;
        s->iHeadNode.iRot.z += s->iDeltaNode.iRot.z;
        ring[s->iRingHead].iRot = s->iHeadNode.iRot;

        if (s->iFlipping) {
            int32_t i0 = s->iRingHead & 0x3F;
            int32_t i1 = (s->iRingHead - 1) & 0x3F;
            int32_t i2 = (s->iRingHead - 2) & 0x3F;
            uint32_t f0 = ring[i0].iFlags;
            uint32_t f1 = ring[i1].iFlags;
            uint32_t f2 = ring[i2].iFlags;

            ring[i2] = s->iFlipNodesA[s->iFlipStep];
            s->iFlipStep++;
            ring[i1] = s->iFlipNodesA[s->iFlipStep];
            ring[i0] = s->iFlipNodesA[s->iFlipStep + 1];

            ring[i0].iFlags = f0;
            ring[i1].iFlags = f1;
            ring[i2].iFlags = f2;
        }

        /* Clear snake occupancy on departing tail tile */
        int32_t tail_prev = (s->iRingHead - s->iLength) & 0x3F;
        if (ring[tail_prev].iFlags & 0x800u) {
            int32_t tail_cur = (s->iRingHead - (s->iLength - 1)) & 0x3F;
            uint32_t tail_va = s->iRingBuf + (uint32_t)(tail_cur * (int32_t)sizeof(TSnakeNode));
            call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, tail_va, 0);
        }

        /* Handle growth */
        if (s->iGrowForever || s->iInitGrowing || s->iPendingGrow > 0) {
            if (s->iInitGrowing) {
                if (s->iLength + 1 < s->iInitTargetLen)
                    s->iLength++;
                else
                    s->iInitGrowing = 0;
            } else if (s->iPendingGrow > 0 || s->iGrowForever) {
                if (s->iLength + 1 <= 63)
                    s->iLength++;
                else
                    s->iGrowForever = 0;
            }
            if (s->iPendingGrow > 0)
                s->iPendingGrow--;
        }

        int32_t tail_drop = (s->iRingHead - s->iLength) & 0x3F;
        ring[tail_drop].iFlags &= ~0x400u;

        s->iRingHead = (s->iRingHead + 1) & 0x3F;
        ring[s->iRingHead] = s->iHeadNode;
        ring[s->iRingHead].iFlags |= 0x8000u;

        if (s->iHeadNode.iFlags & 0x400u)
            s->iHeadNode.iFlags &= ~0x400u;

        if (s->iSubStep <= 3) continue;

        /* ---- Reached tile center (4 substeps complete) ---- */
        SnakeCtrlExt *ext = snake_ext(s);
        ext->grace_used_this_tile = 0;
        ext->prev_tile_had_event = 0;
        ext->grace_eligible = 0;

        s->iBouncedThisTile = 0;
        for (int i = 0; i < 4; i++) {
            if (s->iCollideCooldown[i] > 0)
                s->iCollideCooldown[i]--;
        }
        s->iHitWallThisTile = 0;
        s->iHeadNode.iFlags = 0;
        s->iFlipping = 0;
        s->iMoveAccum -= 0x4000;
        s->iSubStep = 0;

        s->iHeadNode = s->iTargetNode;
        ring[s->iRingHead] = s->iHeadNode;
        ring[s->iRingHead].iFlags |= 0x8800u;

        if (s->iHeadNode.iFlags & 0x400u) {
            int32_t prev = (s->iRingHead - 1) & 0x3F;
            ring[prev].iFlags |= 0x400u;
        }
        s->iTargetNode.iFlags = 0;

        if (!s->iGhostMode && s->iSpawnInvuln != 0)
            s->iSpawnInvuln--;

        TVector4 cur_grid = s->iHeadNode.iGridPos;
        uint32_t cur_flags = arena_get_tile_flags(a, &cur_grid);
        if (cur_flags & 0x400000u) {
            s->iNextDir = s->iDir;
            int32_t back4 = (s->iRingHead - 4) & 0x3F;
            int32_t cur_idx = s->iRingHead & 0x3F;
            if (ring[back4].iGridPos.y == ring[cur_idx].iGridPos.y)
                s->iPendingFlip = 1;
        }
        if (arena_is_oob(a, &cur_grid))
            s->iNextDir = s->iDir;

        /* Random initial bounce direction */
        int32_t rval = (int32_t)call_guest_fn(cpu, 0x1009300Cu, s->iEngine + 0x1D08u, 0, 0, 0);
        int32_t rmod = (int32_t)call_guest_fn(cpu, 0x1009301Cu, (uint32_t)rval, 10u, 0, 0);
        int32_t bounce_cw = (rmod <= 4) ? 1 : 0;

        int32_t bounced_wall = 0;
        int32_t attempts = 0;
        TVector4 next_grid;
        uint32_t next_flags = 0;
        int32_t retry = 0;

        do {
            int32_t step_dir;
            if (s->iPendingFlip) {
                s->iPendingFlip = 0;
                step_dir = 0x2000;
            } else {
                step_dir = s->iNextDir;
            }
            arena_dir_to_step(a, &s->iDeltaNode.iGridPos, &s->iDeltaNode.iWorldPos,
                              &s->iHeadNode.iGridPos, step_dir);

            next_grid = s->iTargetNode.iGridPos;
            next_grid.x += s->iDeltaNode.iGridPos.x;
            next_grid.y += s->iDeltaNode.iGridPos.y;
            next_grid.z += s->iDeltaNode.iGridPos.z;

            retry = 0;
            uint32_t tmp_sp = cpu->r[13] - 16u;
            memcpy(mem_ptr(tmp_sp), &next_grid, 16);
            call_guest_fn(cpu, 0x1003E230u, s->iArena, tmp_sp, 0, 0);
            memcpy(&next_grid, mem_ptr(tmp_sp), 16);
            next_flags = arena_get_tile_flags(a, &next_grid);

            int32_t wall_damage = 0;
            if ((next_flags & 0x00020200u) == 0x00020200u && bounced_wall == 0) {
                bounced_wall = 1;
                if (!s->iGhostMode) {
                    snake_play_sfx(cpu, s, 11, 0);
                    wall_damage = snake_has_powerup(s, 0x16000) ? 0 : 16;
                }
            }
            if ((next_flags & 0x00020100u) == 0x00020100u) {
                if (!s->iGhostMode) {
                    snake_play_sfx(cpu, s, 9, 0);
                    if (!snake_has_powerup(s, 0x16000) && bounced_wall == 0)
                        wall_damage = 2;
                }
                memcpy(mem_ptr(tmp_sp), &next_grid, 16);
                call_guest_fn(cpu, 0x10043488u, s->iArena, tmp_sp, 0, 0);
            }

            if (wall_damage != 0) {
                if (snake_is_human_active(s)) hooks_push_haptic(HAPTIC_WALL);
                s->iDamageFlash = 1;
                s->iFlashPhase = FX_ONE;
                s->iFlashDir = 0;
                s->iHitWallThisTile = 1;
                snake_shrink_tail(cpu, s, wall_damage);
                if (s->iLength <= 3) {
                    uint8_t mode = mem_r8(s->iEngine + 0x17AEu);
                    int32_t pen = 0;
                    if (mode != 0 && mode != 1) {
                        int32_t gtype = (int32_t)mem_r32(s->iEngine + 0x1738u);
                        if (gtype == 2 || gtype == 16) pen = 1;
                    }
                    if (pen)
                        score_add(&s->iTotalScore, -250, kPlayerColors[s->iPlayerIdx], 1);
                    snake_start_dying(s);
                    break;
                }
                s->iSpeed = 0x800;
            }

            uint32_t own_bit = (1u << s->iPlayerIdx) << 24;
            if (((next_flags & own_bit) != 0 && bounced_wall != 0) ||
                ((next_flags & 0x00020200u) == 0x00020200u)) {
                retry = 1;
                if (attempts <= 1)
                    s->iNextDir = s->iDir;

                switch (s->iNextDir) {
                    case 1:    s->iNextDir = bounce_cw ? 4 : 8; break;
                    case 2:    s->iNextDir = bounce_cw ? 8 : 4; break;
                    case 4:    s->iNextDir = bounce_cw ? 2 : 1; break;
                    case 8:    s->iNextDir = bounce_cw ? 1 : 2; break;
                    case 0x81: s->iNextDir = bounce_cw ? 0x86 : 0x84; break;
                    case 0x82: s->iNextDir = bounce_cw ? 0x83 : 0x85; break;
                    case 0x83: s->iNextDir = bounce_cw ? 0x85 : 0x82; break;
                    case 0x84: s->iNextDir = bounce_cw ? 0x81 : 0x86; break;
                    case 0x85: s->iNextDir = bounce_cw ? 0x82 : 0x83; break;
                    case 0x86: s->iNextDir = bounce_cw ? 0x84 : 0x81; break;
                    default:   break;
                }
                if (attempts <= 1)
                    bounce_cw ^= 1;
                attempts++;
            }
        } while (retry != 0 && attempts <= 5);

        if (attempts > 5)
            snake_start_dying(s);

        s->iTargetNode.iGridPos = next_grid;
        arena_grid_to_world(a, &s->iTargetNode.iWorldPos, &s->iTargetNode.iGridPos);

        if (!s->iGhostMode) {
            call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x6Cu, 1u);
            call_guest_fn(cpu, 0x10043660u, s->iArena, s->iPlayerIdx, s_va + 0x14u, 1u);
        }

        snake_build_turn_spline(s);

        bool was_in_combo = (s->iInCombo != 0);
        bool tile_event = (bounced_wall != 0 || (cur_flags & 0x400000u) != 0 ||
                           (next_flags & 0x3D0000u) != 0 || was_in_combo);
        ext->prev_tile_had_event = tile_event ? 1 : 0;

        snake_on_enter_target_tile(cpu, s, s_va, a, next_flags);

        ext->t0_pivot_armed = (interp_is_active() &&
                               g_cfg.ctrl_low_latency &&
                               snake_is_human_active(s) &&
                               !s->iDying && !s->iDead &&
                               !s->iFlipping && !s->iPendingFlip && !s->iPendingTeleport &&
                               !tile_event &&
                               s->iLength > 4 &&
                               s->iSubStep == 0) ? 1 : 0;
    }

    /* Post-substep interpolation & camera target update */
    if (s->iDying || s->iDead) {
        s->iSubFrac = s->iSavedSubFrac;
        return true;
    }

    s->iSubFrac = s->iMoveAccum - (s->iSubStep << 12);
    s->iPrevCamTargetPos = s->iCamTargetPos;

    TVector4 interp_rot;
    vec4_set(&interp_rot,
             fx_mul(s->iDeltaNode.iRot.x, s->iSubFrac) + s->iHeadNode.iRot.x,
             fx_mul(s->iDeltaNode.iRot.y, s->iSubFrac) + s->iHeadNode.iRot.y,
             fx_mul(s->iDeltaNode.iRot.z, s->iSubFrac) + s->iHeadNode.iRot.z);

    TMatrix4x4 rotY;
    memset(&rotY, 0, sizeof(rotY));
    mat4_set_rotate_y(&rotY, -interp_rot.y);

    TVector4 fwd;
    if (s->iHeadNode.iGridPos.y <= 0)
        vec4_set(&fwd, 0, 0, -s->iHeadForwardOff);
    else
        vec4_set(&fwd, 0, 0, s->iHeadForwardOff);

    mat4_mul_vec4(&rotY, &s->iCamTargetPos, &fwd);

    TVector4 delta_pos;
    vec4_set(&delta_pos,
             fx_mul(s->iDeltaNode.iWorldPos.x, s->iSubFrac),
             fx_mul(s->iDeltaNode.iWorldPos.y, s->iSubFrac),
             fx_mul(s->iDeltaNode.iWorldPos.z, s->iSubFrac));

    s->iCamTargetPos.x += delta_pos.x + s->iHeadNode.iWorldPos.x;
    s->iCamTargetPos.y += delta_pos.y + s->iHeadNode.iWorldPos.y;
    s->iCamTargetPos.z += delta_pos.z + s->iHeadNode.iWorldPos.z;

    if (s->iFlipping) {
        int32_t head_i = s->iRingHead & 0x3F;
        int32_t step = s->iFlipStep;
        TSnakeNode *fb = &s->iFlipNodesB[step + 2];

        vec4_set(&ring[head_i].iRot,
                 fb->iRot.x + fx_mul(fb->iRotDelta.x, s->iSubFrac),
                 fb->iRot.y + fx_mul(fb->iRotDelta.y, s->iSubFrac),
                 fb->iRot.z + fx_mul(fb->iRotDelta.z, s->iSubFrac));
        vec4_set(&ring[head_i].iWorldPos,
                 fb->iWorldPos.x + fx_mul(fb->iPosDelta.x, s->iSubFrac),
                 fb->iWorldPos.y + fx_mul(fb->iPosDelta.y, s->iSubFrac),
                 fb->iWorldPos.z + fx_mul(fb->iPosDelta.z, s->iSubFrac));

        int32_t prev_i = (s->iRingHead - 1) & 0x3F;
        snake_wrapped_delta(s, &ring[prev_i].iPosDelta,
                            &ring[head_i].iWorldPos, &ring[prev_i].iWorldPos);

        if (s->iFlipStep == 0) {
            TSnakeNode *fb1 = &s->iFlipNodesB[1];
            vec4_set(&ring[prev_i].iWorldPos,
                     fb1->iWorldPos.x + fx_mul(fb1->iPosDelta.x, s->iSubFrac),
                     fb1->iWorldPos.y + fx_mul(fb1->iPosDelta.y, s->iSubFrac),
                     fb1->iWorldPos.z + fx_mul(fb1->iPosDelta.z, s->iSubFrac));
            vec4_set(&ring[prev_i].iRot,
                     fb1->iRot.x + fx_mul(fb1->iRotDelta.x, s->iSubFrac),
                     fb1->iRot.y + fx_mul(fb1->iRotDelta.y, s->iSubFrac),
                     fb1->iRot.z + fx_mul(fb1->iRotDelta.z, s->iSubFrac));
            int32_t prev2_i = (s->iRingHead - 2) & 0x3F;
            snake_wrapped_delta(s, &ring[prev2_i].iPosDelta,
                                &ring[prev_i].iWorldPos, &ring[prev2_i].iWorldPos);
        }
    }
    return true;
}

/* 0x10084C90: CSnake::BuildTurnSpline */
bool decomp_snake_build_turn_spline(Cpu *cpu) {
    snake_build_turn_spline(GUEST_PTR(CSnake, cpu->r[0]));
    return true;
}

/* 0x100855F0: CSnake::UpdateDying */
bool decomp_snake_update_dying(Cpu *cpu) {
    uint32_t s_va = cpu->r[0];
    CSnake *s = GUEST_PTR(CSnake, s_va);
    if (!s->iActive || !s->iDying) return true;

    snake_shrink_tail(cpu, s, (s->iLength > 4) ? 4 : 1);
    if (s->iLength <= 1)
        snake_trigger_explosion(cpu, s, s_va);

    if (s->iExplosionFX != 0) {
        if (mem_r8(s->iExplosionFX + 0xF70u) != 0)
            s->iDead = 1;
        call_guest_fn(cpu, 0x1006ACE4u, s->iExplosionFX, 0, 0, 0);
    }
    if (s->iDead)
        snake_destroy_explosion(cpu, s);
    return true;
}

/* 0x100856A4: CSnake::UpdateAttachments */
bool decomp_snake_update_attachments(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    if (!s->iActive) return true;

    if (s->iShowCompass && s->iCompass != 0) {
        uint32_t vtbl = mem_r32(s->iCompass + 0x4Cu);
        call_guest_fn(cpu, mem_r32(vtbl + 0x10u), s->iCompass, s->iEngine, 0, 0);
    }
    if (s->iOrbitFX != 0) {
        uint32_t vtbl = mem_r32(s->iOrbitFX + 0x4Cu);
        call_guest_fn(cpu, mem_r32(vtbl + 0x10u), s->iOrbitFX, s->iEngine, 0, 0);
    }
    return true;
}

/* 0x1008571C: CSnake::CollideOrbitVsSnake */
bool decomp_snake_collide_orbit_vs_snake(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    CSnake *other = GUEST_PTR(CSnake, cpu->r[1]);

    if (!s->iCanCollide || other->iPlayerIdx == s->iPlayerIdx ||
        !s->iActive || !other->iActive || s->iDying || other->iDying ||
        snake_is_invuln(other))
        return true;

    CSnakeOrbitFX *orb = GUEST_PTR(CSnakeOrbitFX, s->iOrbitFX);
    const CArena *a = GUEST_PTR(CArena, s->iArena);
    TFixed head_r2 = fx_mul(s->iHeadForwardOff, s->iHeadForwardOff);

    for (int32_t i = 0; i < orb->iCount; i++) {
        TVector4 orb_pos, delta;
        vec4_set(&orb_pos, 0, 0, 0);
        snake_orbit_get_pos(orb, i, &orb_pos);
        arena_wrapped_delta(a, &delta, &orb_pos, &other->iCamTargetPos);

        int32_t hit_idx;
        if (vec3_dot(&delta, &delta) < head_r2)
            hit_idx = 0;
        else
            hit_idx = snake_find_body_hit(other, &orb_pos);

        if (hit_idx != -1) {
            if (!snake_has_powerup(other, 0x16000)) {
                int32_t sliced = snake_slice_at_index(cpu, other, hit_idx, 1);
                if (sliced == -1)
                    snake_award_kill(cpu, s, 0, other->iPlayerIdx);
                else
                    snake_award_slice(s, sliced, other->iPlayerIdx);
            }
            snake_orbit_remove(orb);
            break;
        }
    }
    return true;
}

/* 0x10085904: CSnake::CollideBix */
bool decomp_snake_collide_bix(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    uint32_t bix_va = cpu->r[1];
    CBixBase *bix = GUEST_PTR(CBixBase, bix_va);

    if (s->iBouncedThisTile || !s->iCanCollide || !s->iActive || s->iDying ||
        bix->iState == FX_ONE || snake_is_invuln(s))
        return true;

    uint32_t mask = 0x01000000u << s->iPlayerIdx;
    uint32_t overlaps = call_guest_fn(cpu, 0x10007C04u, bix_va, s->iArena, mask, 0);
    if (!(overlaps & 0xFFu)) return true;

    TVector4 bix_pos = bix->iWorldPos;
    TFixed head_r2 = fx_mul(s->iHeadForwardOff, s->iHeadForwardOff);
    TVector4 delta;
    arena_wrapped_delta(GUEST_PTR(CArena, s->iArena), &delta, &bix_pos, &s->iCamTargetPos);

    if (vec3_dot(&delta, &delta) < head_r2) {
        if (snake_has_powerup(s, 0x16000)) {
            bix->iActiveMesh = bix_va + 0x2B8u;
            bix->iDieMesh.iCurFrame = 0;
            bix->iState = FX_ONE;
            score_add(&s->iTotalScore, 200, 0xFFFFu, 1);
        } else {
            snake_bounce_off(cpu, s, NULL, 0);
            call_guest_fn(cpu, mem_r32(bix->vtable + 0x20u), bix_va, 0, 0, 0);
        }
    } else {
        uint32_t can_slice = call_guest_fn(cpu, mem_r32(bix->vtable + 0x24u), bix_va, 0, 0, 0);
        if (can_slice & 0xFFu) {
            int32_t hit_idx = snake_find_body_hit(s, &bix_pos);
            if (hit_idx != -1) {
                if (snake_has_powerup(s, 0x16000)) {
                    bix->iActiveMesh = bix_va + 0x2B8u;
                    bix->iDieMesh.iCurFrame = 0;
                    bix->iState = FX_ONE;
                    score_add(&s->iTotalScore, 200, 0xFFFFu, 1);
                } else {
                    s->iBouncedThisTile = 1;
                    snake_slice_at_index(cpu, s, hit_idx, 0);
                }
            }
        }
    }
    return true;
}

/* 0x10085B38: CSnake::FindBodyHit */
bool decomp_snake_find_body_hit(Cpu *cpu) {
    cpu->r[0] = (uint32_t)snake_find_body_hit(GUEST_PTR(CSnake, cpu->r[0]),
                                              GUEST_PTR(TVector4, cpu->r[1]));
    return true;
}

/* 0x10085C14: CSnake::RotateDir */
bool decomp_snake_rotate_dir(Cpu *cpu) {
    cpu->r[0] = (uint32_t)snake_rotate_dir((int32_t)cpu->r[1], (int32_t)cpu->r[2], (int32_t)cpu->r[3]);
    return true;
}

/* 0x10085DF8: CSnake::BounceOff */
bool decomp_snake_bounce_off(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    CSnake *other = (cpu->r[1] != 0) ? GUEST_PTR(CSnake, cpu->r[1]) : NULL;
    snake_bounce_off(cpu, s, other, (int32_t)cpu->r[2]);
    return true;
}

/* 0x100860E4: CSnake::CollideSnake */
bool decomp_snake_collide_snake(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    CSnake *other = GUEST_PTR(CSnake, cpu->r[1]);

    if (!s->iCanCollide || !s->iActive || s->iDying || other->iDying ||
        s->iCollideCooldown[other->iPlayerIdx] > 0)
        return true;

    const CArena *a = GUEST_PTR(CArena, s->iArena);
    const TSnakeNode *other_ring = snake_ring(other);

    if (s->iPlayerIdx != other->iPlayerIdx) {
        if (snake_is_invuln(s) || snake_is_invuln(other))
            return true;

        /* Check if our target or previous tile has other snake's bit */
        uint32_t stk0[2] = { (uint32_t)s->iTargetNode.iGridPos.w, other->iPlayerIdx };
        uint32_t hit = call_guest_fn_stack(cpu, 0x10043730u, s->iArena,
                                           (uint32_t)s->iTargetNode.iGridPos.x,
                                           (uint32_t)s->iTargetNode.iGridPos.y,
                                           (uint32_t)s->iTargetNode.iGridPos.z,
                                           stk0, 2);
        if (!(hit & 0xFFu)) {
            uint32_t stk1[2] = { (uint32_t)s->iPrevHeadGridPos.w, other->iPlayerIdx };
            uint32_t hit2 = call_guest_fn_stack(cpu, 0x10043730u, s->iArena,
                                                (uint32_t)s->iPrevHeadGridPos.x,
                                                (uint32_t)s->iPrevHeadGridPos.y,
                                                (uint32_t)s->iPrevHeadGridPos.z,
                                                stk1, 2);
            if (!(hit2 & 0xFFu)) return true;
        }

        /* Tail tip slowdown check */
        int32_t tail_idx = (other->iRingHead - (other->iLength - 1)) & 0x3F;
        if (vec3_eq(&s->iTargetNode.iGridPos, &other_ring[tail_idx].iGridPos) ||
            vec3_eq(&s->iPrevHeadGridPos, &other_ring[tail_idx].iGridPos)) {
            s->iSpeed = 0x400;
            return true;
        }
    }

    /* Head-to-head collision check */
    TVector4 delta;
    arena_wrapped_delta(a, &delta, &other->iCamTargetPos, &s->iCamTargetPos);
    TFixed head_r2 = fx_mul(s->iHeadForwardOff, s->iHeadForwardOff);

    if (s->iPlayerIdx != other->iPlayerIdx && vec3_dot(&delta, &delta) < head_r2) {
        TFixed dot = fx_mul(other->iDeltaNode.iWorldPos.x, s->iDeltaNode.iWorldPos.x)
                   + fx_mul(other->iDeltaNode.iWorldPos.y, s->iDeltaNode.iWorldPos.y)
                   + fx_mul(other->iDeltaNode.iWorldPos.z, s->iDeltaNode.iWorldPos.z);
        int32_t head_on = (dot < 0) ? 1 : 0;
        snake_bounce_off(cpu, other, s, head_on);
        snake_bounce_off(cpu, s, other, head_on);
        return true;
    }

    /* Head-to-body collision check */
    TVector4 probe = s->iCamTargetPos;
    if (s->iPlayerIdx == other->iPlayerIdx) {
        const TSnakeNode *my_ring = snake_ring(s);
        TVector4 back;
        arena_wrapped_delta(a, &back, &my_ring[s->iRingHead & 0x3F].iWorldPos, &s->iCamTargetPos);
        probe.x += back.x >> 1;
        probe.y += back.y >> 1;
        probe.z += back.z >> 1;
    }

    for (int32_t i = 0; i < other->iLength - 1; i++) {
        int32_t idx = (other->iRingHead - i) & 0x3F;
        if (!vec3_eq(&s->iTargetNode.iGridPos, &other_ring[idx].iGridPos))
            continue;

        arena_wrapped_delta(a, &delta, &other_ring[idx].iWorldPos, &probe);
        if (vec3_dot(&delta, &delta) < 0xFA) {
            if (snake_has_powerup(s, 0x16000)) {
                int32_t sliced = snake_slice_at_index(cpu, other, i, 1);
                if (sliced == -1)
                    snake_award_kill(cpu, s, 0, other->iPlayerIdx);
                else
                    snake_award_slice(s, sliced, other->iPlayerIdx);
            } else {
                snake_award_kill(cpu, other, s->iLength, s->iPlayerIdx);
                snake_start_dying(s);
                return true;
            }
        }
    }
    return true;
}

/* 0x1008668C: CSnake::ShrinkTail */
bool decomp_snake_shrink_tail(Cpu *cpu) {
    snake_shrink_tail(cpu, GUEST_PTR(CSnake, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

/* 0x10086750: CSnake::SliceAtPos */
bool decomp_snake_slice_at_pos(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    const TVector4 *pos = GUEST_PTR(TVector4, cpu->r[1]);
    int32_t drop_pickups = (int32_t)cpu->r[2];

    if (!s->iCanCollide) {
        cpu->r[0] = 0;
        return true;
    }
    s->iGrowForever = 0;
    const TSnakeNode *ring = snake_ring(s);
    for (int32_t i = 0; i < s->iLength; i++) {
        int32_t idx = (s->iRingHead - i) & 0x3F;
        if ((ring[idx].iFlags & 0x800u) && vec3_eq(&ring[idx].iGridPos, pos)) {
            cpu->r[0] = (uint32_t)snake_slice_at_index(cpu, s, i, drop_pickups);
            return true;
        }
    }
    cpu->r[0] = 0;
    return true;
}

/* 0x1008684C: CSnake::SliceAtIndex */
bool decomp_snake_slice_at_index(Cpu *cpu) {
    cpu->r[0] = (uint32_t)snake_slice_at_index(cpu, GUEST_PTR(CSnake, cpu->r[0]),
                                               (int32_t)cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

/* 0x10086A38: CSnake::BoostSpeed */
bool decomp_snake_boost_speed(Cpu *cpu) {
    snake_boost_speed(GUEST_PTR(CSnake, cpu->r[0]));
    return true;
}

/* 0x10086A54: CSnake::DecaySpeed */
bool decomp_snake_decay_speed(Cpu *cpu) {
    snake_decay_speed(GUEST_PTR(CSnake, cpu->r[0]));
    return true;
}

/* 0x10089A30: CSnake::ResumePowerupSfx */
bool decomp_snake_resume_powerup_sfx(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    for (int i = 0; i < 4; i++) {
        if (s->iPowerupTimers[i] > 0 && s->iActivePowerups[i] == 0x16000)
            snake_play_sfx(cpu, s, 2, 1);
    }
    return true;
}

static uint8_t snake_compute_checksum(const CSnake *s) {
    uint32_t x = (uint32_t)s->iHeadNode.iGridPos.x;
    uint32_t y = (uint32_t)s->iHeadNode.iGridPos.y;
    uint32_t z = (uint32_t)s->iHeadNode.iGridPos.z;
    uint32_t bx = (x ^ (uint32_t)((int32_t)x >> 8) ^ (x >> 16)) & 0xFFu;
    bx ^= (x >> 24);
    uint32_t by = (y ^ (uint32_t)((int32_t)y >> 8) ^ (y >> 16)) & 0xFFu;
    by ^= (y >> 24);
    uint32_t bz = (z ^ (uint32_t)((int32_t)z >> 8) ^ (z >> 16)) & 0xFFu;
    bz ^= (z >> 24);
    return (uint8_t)(bx ^ by ^ bz);
}

/* 0x10089A88: CSnake::VerifyChecksum */
bool decomp_snake_verify_checksum(Cpu *cpu) {
    uint8_t expected = (uint8_t)(cpu->r[1] & 0xFFu);
    uint8_t got = snake_compute_checksum(GUEST_PTR(CSnake, cpu->r[0]));
    cpu->r[0] = (got == expected) ? 1u : 0u;
    return true;
}

/* 0x10089AB0: CSnake::ComputeChecksum */
bool decomp_snake_compute_checksum(Cpu *cpu) {
    cpu->r[0] = snake_compute_checksum(GUEST_PTR(CSnake, cpu->r[0]));
    return true;
}

/* 0x10089B04: CSnake::GetMaxMultiplier */
bool decomp_snake_get_max_mult(Cpu *cpu) {
    cpu->r[0] = (uint32_t)GUEST_PTR(CSnake, cpu->r[0])->iTotalScore.iMaxMultiplier;
    return true;
}

/* 0x10089B0C: CSnake::GetCurrentMultiplier */
bool decomp_snake_get_cur_mult(Cpu *cpu) {
    cpu->r[0] = (uint32_t)GUEST_PTR(CSnake, cpu->r[0])->iTotalScore.iMultiplier;
    return true;
}

static void snake_format_mult(char *buf, uint32_t val) {
    buf[0] = 'x';
    if (val <= 9u) {
        buf[1] = (val == 0u) ? '1' : (char)('0' + val);
        buf[2] = '\0';
    } else {
        uint32_t tens = (uint32_t)(((uint64_t)val * 0xCCCCCCCDULL) >> 35);
        uint32_t ones = val - tens * 10u;
        buf[1] = (char)('0' + tens);
        buf[2] = (char)('0' + ones);
        buf[3] = '\0';
    }
}

/* 0x10089B14: CSnake::FormatMultiplier */
bool decomp_snake_format_mult(Cpu *cpu) {
    snake_format_mult(GUEST_PTR(char, cpu->r[1]), cpu->r[2]);
    return true;
}

/* 0x10089B78: CSnake::FormatMaxMultiplier */
bool decomp_snake_format_max_mult(Cpu *cpu) {
    const CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    snake_format_mult(GUEST_PTR(char, cpu->r[1]), (uint32_t)s->iTotalScore.iMaxMultiplier);
    return true;
}

/* 0x10089BA0: CSnake::FormatCurrentMultiplier */
bool decomp_snake_format_cur_mult(Cpu *cpu) {
    const CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    snake_format_mult(GUEST_PTR(char, cpu->r[1]), (uint32_t)s->iTotalScore.iMultiplier);
    return true;
}
