/*
 * Clean-room C decompilation of Snakes (6r45_1.app) BIX Enemies & HUD Widgets:
 *   - CBixBase, CBixHunter, CBixBlocker (0x10007798..0x1000A36F, 21 funcs)
 *   - CRenderer3D::~CRenderer3D (0x1002C958)
 *   - CProgressBar (0x10038E60..0x10039538, 5 funcs)
 *   - CSpriteBar (0x10039600..0x1003999C, 7 entries)
 *   - CCountdownTimer (0x100399B8..0x10039CB0, 11 entries)
 */
#include "bix_hud.h"
#include "math3d.h"
#include "camera3d.h"
#include "mesh3d.h"
#include "arena.h"
#include "sprite_loc.h"
#include "../runtime/mem.h"
#include "../renderer/gl_renderer.h"
#include "../runtime/hle.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Static Geometry Index Tables (0x10097FAC, 0x10097FC0) ================= */
static const uint32_t kBarBorderIndices[5] = { 0, 1, 3, 2, 0 };
static const uint32_t kBarQuadIndices[6]   = { 0, 2, 1, 1, 3, 2 };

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

static inline void call_vdtor(Cpu *cpu, uint32_t obj_va, uint32_t vtbl_off, uint32_t flags) {
    uint32_t vtbl = mem_r32(obj_va + vtbl_off);
    call_guest_fn(cpu, mem_r32(vtbl + 8u), obj_va, flags, 0, 0);
}

static inline TFixed fx_div_recip(TFixed val, TFixed denom) {
    int32_t k = 0x40000000 / denom;
    return (TFixed)(((int64_t)val * (int64_t)k) >> 18);
}

static inline void vec4_init_zero(TVector4 *v) {
    v->x = 0; v->y = 0; v->z = 0; v->w = FX_ONE;
}

static inline int32_t bix_rotate_dir_cw(int32_t dir) {
    switch (dir) {
        case 1:    return 4;
        case 4:    return 2;
        case 2:    return 8;
        case 8:    return 1;
        case 0x81: return 0x85;
        case 0x85: return 0x86;
        case 0x86: return 0x82;
        case 0x82: return 0x84;
        case 0x84: return 0x83;
        case 0x83: return 0x81;
        default:   return dir;
    }
}

static inline bool bix_dir_to_angle(int32_t dir, bool variant_6ab, TFixed *out) {
    switch (dir) {
        case 1:    *out = 0; return true;
        case 2:    *out = 0x800; return true;
        case 4:
        case 0x81: *out = 0x400; return true;
        case 8:
        case 0x82: *out = -0x400; return true;
        case 0x83: *out = 0x155; return true;
        case 0x84: *out = -0x155; return true;
        case 0x85: *out = variant_6ab ? 0x6AB : 0x6AA; return true;
        case 0x86: *out = variant_6ab ? -0x6AB : -0x6AA; return true;
        default:   return false;
    }
}

/* Choose closest grid direction to angle `ang` matching ARM float comparison thresholds */
static int32_t bix_angle_to_dir(int32_t grid_type, TFixed ang, int32_t fallback_dir) {
    if (grid_type == 3) {
        const float thresh = 0.08337400108575821f * 4096.0f;
        static const struct { TFixed a; int32_t d; } kHex[6] = {
            {  0x155, 0x83 },
            {  0x400, 0x81 },
            {  0x6AA, 0x85 },
            { -0x155, 0x84 },
            { -0x400, 0x82 },
            { -0x6AA, 0x86 }
        };
        for (int i = 0; i < 6; i++) {
            TFixed d = math_angle_diff(kHex[i].a, ang);
            if (d < 0) d = -d;
            if ((float)d < thresh) return kHex[i].d;
        }
    } else {
        const float thresh = 0.125f * 4096.0f;
        static const struct { TFixed a; int32_t d; } kSq[4] = {
            {      0, 1 },
            {  0x800, 2 },
            {  0x400, 4 },
            { -0x400, 8 }
        };
        for (int i = 0; i < 4; i++) {
            TFixed d = math_angle_diff(kSq[i].a, ang);
            if (d < 0) d = -d;
            if ((float)d < thresh) return kSq[i].d;
        }
    }
    return fallback_dir;
}

static TFixed bix_delta_to_angle(TVector4 delta) {
    TFixed len_sq = vec3_dot(&delta, &delta);
    TFixed len = math_fixed_sqrt(len_sq);
    if (len != 0) {
        vec3_div_eq(&delta, len);
    }
    TFixed ang = math_acos(delta.z);
    if (delta.x > 0) ang = -ang;
    return ang;
}

static void bix_wrap_pos(Cpu *cpu, uint32_t arena_va, TVector4 *pos) {
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 16u;
    uint32_t tmp = cpu->r[13];
    *GUEST_PTR(TVector4, tmp) = *pos;
    call_guest_fn(cpu, 0x1003E354u, arena_va, tmp, 0, 0);
    *pos = *GUEST_PTR(TVector4, tmp);
    cpu->r[13] = saved_sp;
}

static uint8_t bix_is_border_or_wall(Cpu *cpu, uint32_t arena_va, const TVector4 *pos) {
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 16u;
    uint32_t tmp = cpu->r[13];
    *GUEST_PTR(TVector4, tmp) = *pos;
    uint32_t res = call_guest_fn(cpu, 0x1003E4CCu, arena_va, tmp, 0, 0);
    cpu->r[13] = saved_sp;
    return (uint8_t)(res & 0xFFu);
}

/* ================= CBixBase (0x10007798..0x10007C04) ================= */

/* sub_10007798 */
static void bixbase_init(CBixBase *b) {
    b->vtable = VTABLE_CBIXBASE;
    for (int i = 0; i < 32; i++) vec4_init_zero(&b->iTrail[i]);
    vec4_init_zero(&b->iPrevGridPos);
    vec4_init_zero(&b->iGridPos);
    vec4_init_zero(&b->iTargetGridPos);
    vec4_init_zero(&b->iStepDelta);
    vec4_init_zero(&b->iWorldPos);
    memset(&b->iWorldMatrix, 0, sizeof(b->iWorldMatrix));
    b->iTargetAngle = 0;
    b->iTurnStep    = 0;
    b->iAngle       = 0;
    animmesh_inst_init(&b->iDieMesh);
    b->iSameSide = 0;
}

/* sub_100078A4 */
static void bixbase_destroy(uint32_t self_va, uint32_t flags) {
    CBixBase *b = GUEST_PTR(CBixBase, self_va);
    b->vtable = VTABLE_CBIXBASE;
    b->iDieMesh.vtable = VTABLE_CANIMMESH_INST;
    if (flags & 1u) guest_free(self_va);
}

/* sub_10007984 */
static void bixbase_clear_trail(CBixBase *b) {
    for (int i = 0; i < 32; i++) {
        b->iTrail[i].x = -FX_ONE;
        b->iTrail[i].y = -FX_ONE;
        b->iTrail[i].z = -FX_ONE;
    }
}

/* sub_1000795C */
static void bixbase_push_trail(CBixBase *b, const TVector4 *pos) {
    b->iTrailHead = (b->iTrailHead + 33) & 31;
    b->iTrail[b->iTrailHead] = *pos;
}

/* sub_100079D0 */
static uint32_t bixbase_is_in_trail(const CBixBase *b, const TVector4 *pos) {
    for (int k = 0; k < 32; k++) {
        int idx = (b->iTrailHead - k + 32) & 31;
        if (b->iTrail[idx].x == pos->x &&
            b->iTrail[idx].y == pos->y &&
            b->iTrail[idx].z == pos->z) {
            return 1u;
        }
    }
    return 0u;
}

/* sub_10007904 */
static void bixbase_init_pos(CBixBase *b, const TVector4 *pos, int32_t dir) {
    b->iAlive         = 1;
    b->iField208      = 0;
    b->iState         = 0;
    b->iWait          = 0;
    b->iGridPos       = *pos;
    b->iTargetGridPos = *pos;
    b->iDir           = dir;
    bixbase_clear_trail(b);
}

/* sub_10007B54 */
static void bixbase_draw(Cpu *cpu, CBixBase *b, CRenderer3D *rend, uint32_t rend_va) {
    if (!b->iAlive) return;
    rend_set_z_bias(rend, b->iSameSide ? 0x600 : -0x600);
    rend->iSaveWorldVerts = 1;
    rend->iFogEnabled     = 1;
    rend->iWindingMode    = 1;
    rend->iModelMatrix    = b->iWorldMatrix;
    uint32_t mesh_va = b->iActiveMesh;
    uint32_t vtbl = mem_r32(mesh_va + 0x1Cu);
    call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), mesh_va, rend_va, 0, 0);
    rend_set_z_bias(rend, 0);
}

/* ================= CBixHunter (0x10007C50..0x10009168) ================= */

/* sub_10007C50 */
static void bixhunter_init(CBixHunter *h, uint32_t self_va, uint32_t mesh_mgr_va) {
    bixbase_init(&h->base);
    h->base.vtable = VTABLE_CBIXHUNTER;
    animmesh_inst_init(&h->iEatMesh);
    animmesh_inst_init(&h->iMoveMesh);
    animmesh_inst_set_mesh(&h->iEatMesh,      meshmgr_find_by_id(mesh_mgr_va, 10));
    animmesh_inst_set_mesh(&h->iMoveMesh,     meshmgr_find_by_id(mesh_mgr_va, 9));
    animmesh_inst_set_mesh(&h->base.iDieMesh, meshmgr_find_by_id(mesh_mgr_va, 11));
    h->base.iActiveMesh = self_va + (uint32_t)offsetof(CBixHunter, iMoveMesh);
}

/* sub_10007D2C */
static void bixhunter_update_logic(Cpu *cpu, CBixHunter *h, uint32_t self_va,
                                   CArena *a, uint32_t arena_va) {
    CBixBase *b = &h->base;
    if (!b->iAlive) return;

    arena_or_tile_flags(a, 0x10000000u, &b->iGridPos);
    b->iSameSide = (b->iGridPos.y == (a->iCurrentSide << 12)) ? 1 : 0;

    uint32_t eat_va  = self_va + (uint32_t)offsetof(CBixHunter, iEatMesh);
    uint32_t move_va = self_va + (uint32_t)offsetof(CBixHunter, iMoveMesh);
    uint32_t die_va  = self_va + (uint32_t)offsetof(CBixBase, iDieMesh);

    switch (b->iState) {
        case 0x1000: { /* Dying animation */
            arena_clear_tile_flags(a, 0x10000000u, &b->iGridPos);
            arena_clear_tile_flags(a, 0x10000000u, &b->iTargetGridPos);
            b->iActiveMesh = die_va;
            int32_t nframes = b->iDieMesh.iMesh
                ? GUEST_PTR(const CAnimMeshData, b->iDieMesh.iMesh)->iNumFrames : 0;
            if (b->iDieMesh.iMesh != 0 && (nframes - 1) == b->iDieMesh.iCurFrame) {
                b->iAlive = 0;
            } else {
                uint32_t vtbl = mem_r32(b->iActiveMesh + 0x1Cu);
                call_guest_fn(cpu, mem_r32(vtbl + 0x14u), b->iActiveMesh, 0, 0, 0);
            }
            break;
        }

        case 0: { /* Idle wait */
            b->iActiveMesh = move_va;
            b->iWait--;
            if (b->iWait <= 0) b->iState = 4;
            break;
        }

        case 4: { /* Choose direction toward nearest pickup */
            b->iActiveMesh = move_va;

            /* Call CArena::NearestPickupDelta (0x10042684) */
            uint32_t saved_sp = cpu->r[13];
            cpu->r[13] -= 32u;
            uint32_t out_va = cpu->r[13] + 16u;
            mem_w32(cpu->r[13] + 0u, (uint32_t)b->iWorldPos.z);
            mem_w32(cpu->r[13] + 4u, (uint32_t)b->iWorldPos.w);
            call_guest_fn(cpu, 0x10042684u, out_va, arena_va,
                          (uint32_t)b->iWorldPos.x, (uint32_t)b->iWorldPos.y);
            TVector4 delta = *GUEST_PTR(TVector4, out_va);
            cpu->r[13] = saved_sp;

            TFixed ang = bix_delta_to_angle(delta);
            b->iNextDir = b->iDir;
            b->iTurnStep = (a->iGridType == 3) ? 0xAA : 0x100;
            b->iNextDir = bix_angle_to_dir(a->iGridType, ang, b->iNextDir);

            int32_t start_dir = b->iNextDir;
            bool relaxed = false;
            bool found = false;
            for (;;) {
                TVector4 step_grid = { 0, 0, 0, FX_ONE };
                arena_dir_to_step(a, &step_grid, &b->iStepDelta, &b->iGridPos, b->iNextDir);
                TVector4 cand = {
                    b->iGridPos.x + step_grid.x,
                    b->iGridPos.y + step_grid.y,
                    b->iGridPos.z + step_grid.z,
                    FX_ONE
                };
                uint32_t flags = arena_get_tile_flags(a, &cand);
                uint8_t oob    = (uint8_t)(arena_is_oob(a, &cand) & 0xFF);
                uint8_t border = bix_is_border_or_wall(cpu, arena_va, &cand);
                bool blocked   = ((flags & 0xFFFE0000u) != 0);
                uint8_t trail  = (uint8_t)(bixbase_is_in_trail(b, &cand) & 0xFF);
                if (relaxed) { trail = 0; border = 0; }

                if (!oob && !border && !blocked && !trail) {
                    found = true;
                    break;
                }
                b->iNextDir = bix_rotate_dir_cw(b->iNextDir);
                if (b->iNextDir == start_dir) {
                    if (relaxed) break;
                    relaxed = true;
                }
            }

            if (!found) {
                b->iWait  = 20;
                b->iState = 4;
            } else if (b->iDir == b->iNextDir) {
                b->iState = 2;
            } else {
                TFixed target_ang;
                if (bix_dir_to_angle(b->iNextDir, false, &target_ang)) {
                    b->iTargetAngle = target_ang;
                }
                b->iState = 1;
                if (math_angle_diff(b->iAngle, b->iTargetAngle) < 0) {
                    b->iTurnStep = -b->iTurnStep;
                }
            }
            break;
        }

        case 1: { /* Turn toward iTargetAngle */
            b->iActiveMesh = move_va;
            b->iAngle += b->iTurnStep;
            TFixed diff = math_angle_diff(b->iAngle, b->iTargetAngle);
            if (diff < 0) diff = -diff;
            TFixed step_abs = b->iTurnStep;
            if (step_abs < 0) step_abs = -step_abs;
            if (diff < (step_abs >> 1)) {
                b->iState = 2;
                b->iDir   = b->iNextDir;
            }
            break;
        }

        case 2: { /* Begin step to next tile */
            b->iActiveMesh = move_va;
            arena_grid_to_world(a, &b->iWorldPos, &b->iGridPos);

            TVector4 step_grid = { 0, 0, 0, FX_ONE };
            arena_dir_to_step(a, &step_grid, &b->iStepDelta, &b->iGridPos, b->iDir);
            b->iTargetGridPos.x = b->iGridPos.x + step_grid.x;
            b->iTargetGridPos.y = b->iGridPos.y + step_grid.y;
            b->iTargetGridPos.z = b->iGridPos.z + step_grid.z;
            b->iTargetGridPos.w = FX_ONE;
            bix_wrap_pos(cpu, arena_va, &b->iTargetGridPos);

            uint32_t tflags = arena_get_tile_flags(a, &b->iTargetGridPos);
            if (tflags & 0xFFFE0000u) {
                b->iState = 4;
                break;
            }

            TFixed snap_ang;
            if (bix_dir_to_angle(b->iDir, true, &snap_ang)) {
                b->iAngle = snap_ang;
            }

            TFixed denom;
            if (tflags & 0x10000u) {
                b->iActiveMesh = eat_va;
                b->iState = 5;
                b->iWait = h->iEatMesh.iMesh
                    ? GUEST_PTR(const CAnimMeshData, h->iEatMesh.iMesh)->iNumFrames : 0;
                denom = 0x4000;
            } else {
                b->iActiveMesh = move_va;
                b->iState = 3;
                int32_t nf = h->iMoveMesh.iMesh
                    ? GUEST_PTR(const CAnimMeshData, h->iMoveMesh.iMesh)->iNumFrames : 0;
                b->iWait = nf;
                denom = nf << 12;
            }

            if (denom != 0) {
                b->iStepDelta.x = fx_div_recip(b->iStepDelta.x, denom);
                b->iStepDelta.y = fx_div_recip(b->iStepDelta.y, denom);
                b->iStepDelta.z = fx_div_recip(b->iStepDelta.z, denom);
                b->iStepDelta.w = FX_ONE;
            }
            arena_or_tile_flags(a, 0x10000000u, &b->iTargetGridPos);
            break;
        }

        case 5: { /* Eating pickup animation + mid-anim tile advance */
            b->iActiveMesh = eat_va;
            arena_or_tile_flags(a, 0x10000000u, &b->iTargetGridPos);
            b->iWait--;
            animmesh_inst_advance(&h->iEatMesh);

            int32_t nf = h->iEatMesh.iMesh
                ? GUEST_PTR(const CAnimMeshData, h->iEatMesh.iMesh)->iNumFrames : 0;
            int32_t elapsed = nf - b->iWait;
            if (elapsed == 4) {
                arena_clear_tile_flags(a, 0x10000000u, &b->iGridPos);
                b->iPrevGridPos = b->iGridPos;
                b->iGridPos     = b->iTargetGridPos;
                arena_grid_to_world(a, &b->iWorldPos, &b->iGridPos);
                if (arena_get_tile_flags(a, &b->iGridPos) & 0x10000u) {
                    call_guest_fn(cpu, 0x100427ACu, arena_va,
                                  self_va + (uint32_t)offsetof(CBixBase, iGridPos), 0, 0);
                    bixbase_clear_trail(b);
                } else {
                    bixbase_push_trail(b, &b->iGridPos);
                }
            } else if (elapsed > 4) {
                if (b->iWait <= 0) {
                    b->iState = 4;
                    b->iWait  = 16;
                }
            }
            break;
        }

        case 3:
            b->iActiveMesh = move_va;
            animmesh_inst_advance(&h->iMoveMesh);
            /* fall through */
        case 7: {
            b->iWait--;
            if (b->iWait <= 0) {
                arena_clear_tile_flags(a, 0x10000000u, &b->iGridPos);
                b->iPrevGridPos = b->iGridPos;
                b->iGridPos     = b->iTargetGridPos;
                arena_grid_to_world(a, &b->iWorldPos, &b->iGridPos);
                bixbase_push_trail(b, &b->iGridPos);
                arena_grid_to_world(a, &b->iWorldPos, &b->iGridPos);
                h->iMoveMesh.iCurFrame = 0;
                h->iEatMesh.iCurFrame  = 0;
                b->iState = 4;
                b->iWait  = 8;
            }
            break;
        }

        case 6:
        case 8: { /* Blocked / hit escape */
            TVector4 orig = b->iGridPos;
            arena_clear_tile_flags(a, 0x10000000u, &b->iTargetGridPos);
            arena_clear_tile_flags(a, 0x10000000u, &b->iGridPos);
            b->iGridPos       = b->iPrevGridPos;
            b->iTargetGridPos = b->iPrevGridPos;

            if (arena_get_tile_flags(a, &b->iGridPos) == 0) {
                vec4_init_zero(&b->iStepDelta);
                b->iState = 7;
                arena_grid_to_world(a, &b->iWorldPos, &b->iGridPos);
                b->iWait = 1;
            } else {
                b->iGridPos       = orig;
                b->iTargetGridPos = orig;
                b->iNextDir       = b->iDir;

                TVector4 step_grid = { 0, 0, 0, FX_ONE };
                int attempts = 0;
                for (; attempts <= 5; attempts++) {
                    arena_dir_to_step(a, &step_grid, &b->iStepDelta, &b->iGridPos, b->iNextDir);
                    TVector4 cand = {
                        b->iGridPos.x + step_grid.x,
                        b->iGridPos.y + step_grid.y,
                        b->iGridPos.z + step_grid.z,
                        FX_ONE
                    };
                    bix_wrap_pos(cpu, arena_va, &cand);
                    if (arena_get_tile_flags(a, &cand) == 0) break;
                    b->iNextDir = bix_rotate_dir_cw(b->iNextDir);
                }

                if (attempts == 6) {
                    b->iActiveMesh        = die_va;
                    b->iDieMesh.iCurFrame = 0;
                    b->iState             = 0x1000;
                } else {
                    b->iTargetGridPos.x = b->iGridPos.x + step_grid.x;
                    b->iTargetGridPos.y = b->iGridPos.y + step_grid.y;
                    b->iTargetGridPos.z = b->iGridPos.z + step_grid.z;
                    b->iTargetGridPos.w = FX_ONE;
                    b->iWait  = 4;
                    b->iState = 7;
                    b->iStepDelta.x = fx_div_recip(b->iStepDelta.x, 0x4000);
                    b->iStepDelta.y = fx_div_recip(b->iStepDelta.y, 0x4000);
                    b->iStepDelta.z = fx_div_recip(b->iStepDelta.z, 0x4000);
                    b->iStepDelta.w = FX_ONE;
                    h->iMoveMesh.iCurFrame = 0;
                    h->iEatMesh.iCurFrame  = 0;
                }
            }
            break;
        }

        default:
            break;
    }

    if ((uint32_t)(b->iState - 6) > 2u) {
        uint32_t tf = arena_get_tile_flags(a, &b->iTargetGridPos);
        if ((tf & ~0x10000000u) & 0xFFFE0000u) {
            b->iState = 8;
        }
    }
}

/* sub_10008FEC */
static void bixhunter_step_visual(CBixHunter *h, uint32_t self_va) {
    CBixBase *b = &h->base;
    if (!b->iAlive) return;

    if (b->iState == 5) {
        int32_t nf = h->iEatMesh.iMesh
            ? GUEST_PTR(const CAnimMeshData, h->iEatMesh.iMesh)->iNumFrames : 0;
        if ((nf - b->iWait) > 3) return;
        b->iWorldPos.x += b->iStepDelta.x >> 2;
        b->iWorldPos.y += b->iStepDelta.y >> 2;
        b->iWorldPos.z += b->iStepDelta.z >> 2;
    } else if (b->iState == 3 || b->iState == 7) {
        b->iActiveMesh = self_va + (uint32_t)offsetof(CBixHunter, iMoveMesh);
        b->iWorldPos.x += b->iStepDelta.x >> 2;
        b->iWorldPos.y += b->iStepDelta.y >> 2;
        b->iWorldPos.z += b->iStepDelta.z >> 2;
    }
}

/* sub_10009168 */
static void bixhunter_update_matrix(CBixBase *b, CArena *a, uint32_t arena_va) {
    TMatrix4x4 rot;
    mat4_set_rotate_y(&rot, -b->iAngle);
    if (b->iGridPos.y <= 0) {
        TMatrix4x4 rx, tmp;
        mat4_set_rotate_x(&rx, 0x800);
        mat4_mul(&tmp, &rx, &rot);
        rot = tmp;
    }
    uint32_t mx_va = arena_get_curve_matrix_x(a, arena_va, b->iWorldPos.x);
    b->iWorldMatrix = *GUEST_PTR(const TMatrix4x4, mx_va);
    arena_set_curve_matrix_z(a, &b->iWorldMatrix, b->iWorldPos.z);
    TMatrix4x4 res;
    mat4_mul(&res, &rot, &b->iWorldMatrix);
    b->iWorldMatrix = res;
}

/* ================= CBixBlocker (0x100092F4..0x1000A1C0) ================= */

/* sub_100092F4 */
static void bixblocker_init(CBixBlocker *bl, uint32_t self_va, uint32_t mesh_mgr_va) {
    bixbase_init(&bl->base);
    bl->base.vtable = VTABLE_CBIXBLOCKER;
    animmesh_inst_init(&bl->iMoveMesh);
    animmesh_inst_set_mesh(&bl->iMoveMesh,     meshmgr_find_by_id(mesh_mgr_va, 12));
    animmesh_inst_set_mesh(&bl->base.iDieMesh, meshmgr_find_by_id(mesh_mgr_va, 13));
    bl->base.iActiveMesh = self_va + (uint32_t)offsetof(CBixBlocker, iMoveMesh);
}

/* sub_100093A0 */
static void bixblocker_update_logic(Cpu *cpu, CBixBlocker *bl, uint32_t self_va,
                                    CArena *a, uint32_t arena_va) {
    CBixBase *b = &bl->base;
    arena_or_tile_flags(a, 0x10000000u, &b->iGridPos);
    b->iSameSide = (b->iGridPos.y == (a->iCurrentSide << 12)) ? 1 : 0;

    uint32_t move_va = self_va + (uint32_t)offsetof(CBixBlocker, iMoveMesh);
    uint32_t die_va  = self_va + (uint32_t)offsetof(CBixBase, iDieMesh);

    switch (b->iState) {
        case 0x1000: {
            arena_clear_tile_flags(a, 0x10000000u, &b->iGridPos);
            arena_clear_tile_flags(a, 0x10000000u, &b->iTargetGridPos);
            b->iActiveMesh = die_va;
            int32_t nf = b->iDieMesh.iMesh
                ? GUEST_PTR(const CAnimMeshData, b->iDieMesh.iMesh)->iNumFrames : 0;
            if (b->iDieMesh.iMesh != 0 && (nf - 1) == b->iDieMesh.iCurFrame) {
                b->iAlive = 0;
            } else {
                uint32_t vtbl = mem_r32(b->iActiveMesh + 0x1Cu);
                call_guest_fn(cpu, mem_r32(vtbl + 0x14u), b->iActiveMesh, 0, 0, 0);
            }
            break;
        }

        case 0: {
            b->iActiveMesh = move_va;
            b->iWait--;
            if (b->iWait <= 0) b->iState = 2;
            break;
        }

        case 2: {
            b->iActiveMesh = move_va;
            b->iNextDir = b->iDir;
            int32_t start_dir = b->iDir;
            bool found = false;

            /* Scan adjacent tile (exact ARM quirk @ 0x1000967C: loops only if iNextDir == start_dir) */
            do {
                TVector4 step_grid = { 0, 0, 0, FX_ONE };
                arena_dir_to_step(a, &step_grid, &b->iStepDelta, &b->iGridPos, b->iNextDir);
                TVector4 cand = {
                    b->iGridPos.x + step_grid.x,
                    b->iGridPos.y + step_grid.y,
                    b->iGridPos.z + step_grid.z,
                    FX_ONE
                };
                bix_wrap_pos(cpu, arena_va, &cand);
                uint32_t tf = arena_get_tile_flags(a, &cand);
                if ((tf & 0x0F000000u) && (tf & 0x10000000u)) {
                    found = true;
                    break;
                }
                b->iNextDir = bix_rotate_dir_cw(b->iNextDir);
            } while (!found && b->iNextDir == start_dir);

            if (!found) {
                /* Call CArena::NearestSnakeDelta (0x100424B8) */
                uint32_t saved_sp = cpu->r[13];
                cpu->r[13] -= 32u;
                uint32_t out_va = cpu->r[13] + 16u;
                mem_w32(cpu->r[13] + 0u, (uint32_t)b->iWorldPos.z);
                mem_w32(cpu->r[13] + 4u, (uint32_t)b->iWorldPos.w);
                call_guest_fn(cpu, 0x100424B8u, out_va, arena_va,
                              (uint32_t)b->iWorldPos.x, (uint32_t)b->iWorldPos.y);
                TVector4 delta = *GUEST_PTR(TVector4, out_va);
                cpu->r[13] = saved_sp;

                TFixed ang = bix_delta_to_angle(delta);
                b->iNextDir = bix_angle_to_dir(a->iGridType, ang, b->iDir);

                bool relaxed = false;
                for (;;) {
                    TVector4 step_grid = { 0, 0, 0, FX_ONE };
                    arena_dir_to_step(a, &step_grid, &b->iStepDelta, &b->iGridPos, b->iNextDir);
                    TVector4 cand = {
                        b->iGridPos.x + step_grid.x,
                        b->iGridPos.y + step_grid.y,
                        b->iGridPos.z + step_grid.z,
                        FX_ONE
                    };
                    uint32_t tf    = arena_get_tile_flags(a, &cand);
                    uint8_t oob    = (uint8_t)(arena_is_oob(a, &cand) & 0xFF);
                    uint8_t border = bix_is_border_or_wall(cpu, arena_va, &cand);
                    bool blocked   = ((tf & ~0x0F000000u) != 0);
                    uint8_t trail  = (uint8_t)(bixbase_is_in_trail(b, &cand) & 0xFF);
                    if (relaxed) { trail = 0; border = 0; }

                    if (!oob && !border && !blocked && !trail) {
                        found = true;
                        break;
                    }
                    b->iNextDir = bix_rotate_dir_cw(b->iNextDir);
                    if (b->iNextDir == start_dir) {
                        if (relaxed) break;
                        relaxed = true;
                    }
                }
            }

            if (!found) {
                b->iState = 2;
                break;
            }

            if (b->iDir != b->iNextDir) {
                TFixed tang;
                if (bix_dir_to_angle(b->iNextDir, false, &tang)) {
                    b->iTargetAngle = tang;
                }
                b->iTurnStep = math_angle_diff(b->iAngle, b->iTargetAngle) / 6;
            } else {
                b->iTurnStep = 0;
            }

            arena_grid_to_world(a, &b->iWorldPos, &b->iGridPos);
            b->iDir = b->iNextDir;
            TVector4 step_grid = { 0, 0, 0, FX_ONE };
            arena_dir_to_step(a, &step_grid, &b->iStepDelta, &b->iGridPos, b->iDir);
            b->iTargetGridPos.x = b->iGridPos.x + step_grid.x;
            b->iTargetGridPos.y = b->iGridPos.y + step_grid.y;
            b->iTargetGridPos.z = b->iGridPos.z + step_grid.z;
            b->iTargetGridPos.w = FX_ONE;
            bix_wrap_pos(cpu, arena_va, &b->iTargetGridPos);

            if ((arena_get_tile_flags(a, &b->iTargetGridPos) & ~0x0F000000u) != 0) {
                b->iState = 2;
                break;
            }

            b->iState = 1;
            b->iWait = bl->iMoveMesh.iMesh
                ? GUEST_PTR(const CAnimMeshData, bl->iMoveMesh.iMesh)->iNumFrames : 0;
            b->iStepDelta.x = fx_div_recip(b->iStepDelta.x, 0xA000);
            b->iStepDelta.y = fx_div_recip(b->iStepDelta.y, 0xA000);
            b->iStepDelta.z = fx_div_recip(b->iStepDelta.z, 0xA000);
            b->iStepDelta.w = FX_ONE;
            arena_or_tile_flags(a, 0x10000000u, &b->iTargetGridPos);
            break;
        }

        case 1: {
            b->iActiveMesh = move_va;
            if (bl->iMoveMesh.iCurFrame <= 5) {
                b->iDir = b->iNextDir;
            } else {
                b->iAngle = b->iTargetAngle;
            }
            b->iWait--;
            if (b->iWait <= 0) {
                arena_clear_tile_flags(a, 0x10000000u, &b->iGridPos);
                b->iGridPos = b->iTargetGridPos;
                arena_or_tile_flags(a, 0x10000000u, &b->iGridPos);
                arena_grid_to_world(a, &b->iWorldPos, &b->iGridPos);
                bixbase_push_trail(b, &b->iGridPos);
                b->iState = 2;
                b->iWait  = 8;
            }
            animmesh_inst_advance(&bl->iMoveMesh);
            break;
        }

        default:
            break;
    }
}

/* sub_1000A0DC */
static void bixblocker_step_visual(CBixBlocker *bl) {
    CBixBase *b = &bl->base;
    if (b->iState != 1) return;
    if (bl->iMoveMesh.iCurFrame <= 5) {
        b->iAngle += b->iTurnStep >> 2;
    }
    if ((uint32_t)(bl->iMoveMesh.iCurFrame - 6) <= 9u) {
        b->iWorldPos.x += b->iStepDelta.x >> 2;
        b->iWorldPos.y += b->iStepDelta.y >> 2;
        b->iWorldPos.z += b->iStepDelta.z >> 2;
    }
}

/* sub_1000A1C0 */
static void bixblocker_update_matrix(CBixBase *b, CArena *a, uint32_t arena_va) {
    TMatrix4x4 rot;
    mat4_set_rotate_y(&rot, -b->iAngle - 0x800);
    if (b->iGridPos.y <= 0) {
        TMatrix4x4 rx, tmp;
        mat4_set_rotate_x(&rx, 0x800);
        mat4_mul(&tmp, &rx, &rot);
        rot = tmp;
    }
    uint32_t mx_va = arena_get_curve_matrix_x(a, arena_va, b->iWorldPos.x);
    b->iWorldMatrix = *GUEST_PTR(const TMatrix4x4, mx_va);
    arena_set_curve_matrix_z(a, &b->iWorldMatrix, b->iWorldPos.z);
    TMatrix4x4 res;
    mat4_mul(&res, &rot, &b->iWorldMatrix);
    b->iWorldMatrix = res;
}

/* ================= CProgressBar (0x10038E60..0x10039538) ================= */

/* sub_10038E60 */
static void progbar_init(CProgressBar *pb, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                         uint32_t color, TFixed max_val, uint8_t centered) {
    pb->vtable = VTABLE_CPROGRESSBAR;
    for (int i = 0; i < 4; i++)  vec4_init_zero(&pb->iOuterVerts[i]);
    for (int i = 0; i < 4; i++)  vec4_init_zero(&pb->iInnerVerts[i]);
    pb->iField84 = 0;
    for (int i = 0; i < 20; i++) vec4_init_zero(&pb->iExtraVertsA[i]);
    for (int i = 0; i < 20; i++) vec4_init_zero(&pb->iExtraVertsB[i]);

    pb->iColor    = color;
    pb->iMaxVal   = max_val;
    pb->iScale    = 0;
    pb->iCurVal   = 0;
    pb->iMidX     = 0;
    pb->iCentered = centered;
    pb->iFlash    = 0;

    pb->iOuterVerts[0] = (TVector4){ x0 << 12, y0 << 12, 0, FX_ONE };
    pb->iOuterVerts[1] = (TVector4){ x0 << 12, y1 << 12, 0, FX_ONE };
    pb->iOuterVerts[2] = (TVector4){ x1 << 12, y0 << 12, 0, FX_ONE };
    pb->iOuterVerts[3] = (TVector4){ x1 << 12, y1 << 12, 0, FX_ONE };

    pb->iInnerVerts[0] = (TVector4){ (x0 + 1) << 12, (y0 + 1) << 12, 0, FX_ONE };
    pb->iInnerVerts[1] = (TVector4){ (x0 + 1) << 12, (y1 - 1) << 12, 0, FX_ONE };
    pb->iInnerVerts[2] = (TVector4){ (x1 - 1) << 12, (y0 + 1) << 12, 0, FX_ONE };
    pb->iInnerVerts[3] = (TVector4){ (x1 - 1) << 12, (y1 - 1) << 12, 0, FX_ONE };

    TFixed inner_w = pb->iInnerVerts[2].x - pb->iInnerVerts[1].x;
    pb->iMidX   = pb->iInnerVerts[1].x + (inner_w >> 1);
    pb->iScale  = fx_div_recip(inner_w, pb->iMaxVal);
    pb->iCurVal = -FX_ONE;

    pb->iBaseR  = (TFixed)((color & 0xF00u) << 4);
    pb->iBaseG  = (TFixed)((color & 0x0F0u) << 8);
    pb->iBaseB  = (TFixed)((color & 0x00Fu) << 12);
    pb->iFlashR = 0xF000;
    pb->iFlashG = 0xF000;
    pb->iFlashB = 0xF000;
}

/* sub_10039278 */
static void progbar_set_value(CProgressBar *pb, TFixed val) {
    if (val == pb->iCurVal) return;
    if (val >= 0) {
        if (pb->iCentered) {
            TFixed half = fx_mul(pb->iScale, val >> 1);
            pb->iInnerVerts[0].x = pb->iMidX - half;
            pb->iInnerVerts[1].x = pb->iMidX - half;
            pb->iInnerVerts[2].x = pb->iMidX + half;
            pb->iInnerVerts[3].x = pb->iMidX + half;
        } else {
            TFixed w = fx_mul(pb->iScale, val);
            pb->iInnerVerts[2].x = pb->iInnerVerts[0].x + w;
            pb->iInnerVerts[3].x = pb->iInnerVerts[0].x + w;
        }
    }
    pb->iCurVal = val;
}

/* sub_10039370 */
static void progbar_update(CProgressBar *pb) {
    TFixed t  = pb->iFlash;
    TFixed nt = FX_ONE - t;
    TFixed r = fx_mul(pb->iFlashR, t) + fx_mul(pb->iBaseR, nt);
    TFixed g = fx_mul(pb->iFlashG, t) + fx_mul(pb->iBaseG, nt);
    TFixed b = fx_mul(pb->iFlashB, t) + fx_mul(pb->iBaseB, nt);
    pb->iColor = (uint32_t)(((r >> 4) & 0xF00) | ((g >> 8) & 0x0F0) | ((b >> 12) & 0x00F));
    pb->iFlash = (t > 0) ? (t - 0x400) : 0;
}

/* sub_10039538 */
static void progbar_draw(CProgressBar *pb, CRenderer3D *rend) {
    rend->iOverrideColor    = 0;
    rend->iUseOverrideColor = 1;
    rend_draw_indexed(rend, 0x31, pb->iOuterVerts, 4, kBarQuadIndices, 6, NULL, true);

    rend->iOverrideColor    = pb->iColor;
    rend->iUseOverrideColor = 1;
    rend_draw_indexed(rend, 0x31, pb->iInnerVerts, 4, kBarQuadIndices, 6, NULL, true);

    rend->iOverrideColor    = 0x0FFFu;
    rend->iUseOverrideColor = 1;
    rend_draw_indexed(rend, 0x122, pb->iOuterVerts, 4, kBarBorderIndices, 5, NULL, true);
}

/* ================= CSpriteBar & CCountdownTimer Helpers ================= */

static uint32_t create_sprite_from_tptr8_words(Cpu *cpu, uint32_t w0, uint32_t w1, uint32_t w2) {
    return call_guest_fn(cpu, 0x1008BA5Cu, w0, w1, w2, 0u);
}

static void submit_dl_sprite(Cpu *cpu, uint32_t rend_va, int32_t x, int32_t y,
                             uint32_t spr_va, int32_t p0, int32_t p1, int32_t p2) {
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 12u;
    mem_w32(cpu->r[13] + 0u, (uint32_t)p0);
    mem_w32(cpu->r[13] + 4u, (uint32_t)p1);
    mem_w32(cpu->r[13] + 8u, (uint32_t)p2);
    call_guest_fn(cpu, 0x10038B98u, rend_va, (uint32_t)x, (uint32_t)y, spr_va);
    cpu->r[13] = saved_sp;
}

static inline void sprite_set_frame_clamped(uint32_t spr_va, int32_t frame) {
    if (frame < 0) frame = 0;
    int32_t nf = (int32_t)mem_r32(spr_va + 0x18u);
    if (frame >= nf) frame = nf - 1;
    mem_w32(spr_va + 0x28u, (uint32_t)frame);
}

/* ================= ARM ABI Bridge Wrappers ================= */

/* CBixBase */
bool decomp_bixbase_ctor(Cpu *cpu) {
    bixbase_init(GUEST_PTR(CBixBase, cpu->r[0]));
    return true;
}

bool decomp_bixbase_dtor(Cpu *cpu) {
    bixbase_destroy(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_bixbase_init_pos(Cpu *cpu) {
    bixbase_init_pos(GUEST_PTR(CBixBase, cpu->r[0]),
                     GUEST_PTR(const TVector4, cpu->r[1]),
                     (int32_t)cpu->r[2]);
    return true;
}

bool decomp_bixbase_push_trail(Cpu *cpu) {
    bixbase_push_trail(GUEST_PTR(CBixBase, cpu->r[0]),
                       GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

bool decomp_bixbase_clear_trail(Cpu *cpu) {
    bixbase_clear_trail(GUEST_PTR(CBixBase, cpu->r[0]));
    return true;
}

bool decomp_bixbase_is_in_trail(Cpu *cpu) {
    cpu->r[0] = bixbase_is_in_trail(GUEST_PTR(const CBixBase, cpu->r[0]),
                                    GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

bool decomp_bixbase_get_world_pos(Cpu *cpu) {
    *GUEST_PTR(TVector4, cpu->r[1]) = GUEST_PTR(const CBixBase, cpu->r[0])->iWorldPos;
    return true;
}

bool decomp_bixbase_get_next_angle(Cpu *cpu) {
    const CBixBase *b = GUEST_PTR(const CBixBase, cpu->r[0]);
    TVector4 *out = GUEST_PTR(TVector4, cpu->r[1]);
    out->x = 0;
    out->z = 0;
    TFixed ang;
    if (bix_dir_to_angle(b->iNextDir, false, &ang)) {
        out->y = ang;
    }
    return true;
}

bool decomp_bixbase_draw(Cpu *cpu) {
    bixbase_draw(cpu, GUEST_PTR(CBixBase, cpu->r[0]),
                 GUEST_PTR(CRenderer3D, cpu->r[1]), cpu->r[1]);
    return true;
}

bool decomp_bixbase_overlaps_mask(Cpu *cpu) {
    const CBixBase *b = GUEST_PTR(const CBixBase, cpu->r[0]);
    const CArena   *a = GUEST_PTR(const CArena,   cpu->r[1]);
    uint32_t mask = cpu->r[2];
    uint32_t hit = 0;
    if ((arena_get_tile_flags(a, &b->iGridPos) & mask) ||
        (arena_get_tile_flags(a, &b->iTargetGridPos) & mask)) {
        hit = 1;
    }
    cpu->r[0] = hit;
    return true;
}

/* CBixHunter */
bool decomp_bixhunter_ctor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    bixhunter_init(GUEST_PTR(CBixHunter, self_va), self_va, cpu->r[1]);
    cpu->r[0] = self_va;
    return true;
}

bool decomp_bixhunter_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    CBixHunter *h = GUEST_PTR(CBixHunter, self_va);
    h->base.vtable      = VTABLE_CBIXHUNTER;
    h->iMoveMesh.vtable = VTABLE_CANIMMESH_INST;
    h->iEatMesh.vtable  = VTABLE_CANIMMESH_INST;
    bixbase_destroy(self_va, cpu->r[1]);
    return true;
}

bool decomp_bixhunter_update_logic(Cpu *cpu) {
    bixhunter_update_logic(cpu, GUEST_PTR(CBixHunter, cpu->r[0]), cpu->r[0],
                           GUEST_PTR(CArena, cpu->r[1]), cpu->r[1]);
    return true;
}

bool decomp_bixhunter_on_hit(Cpu *cpu) {
    CBixBase *b = GUEST_PTR(CBixBase, cpu->r[0]);
    if (b->iState != 7 && b->iState != 8 && b->iState != 6) {
        b->iState = 6;
    }
    return true;
}

bool decomp_bixhunter_step_visual(Cpu *cpu) {
    bixhunter_step_visual(GUEST_PTR(CBixHunter, cpu->r[0]), cpu->r[0]);
    return true;
}

bool decomp_bixhunter_update_matrix(Cpu *cpu) {
    bixhunter_update_matrix(GUEST_PTR(CBixBase, cpu->r[0]),
                            GUEST_PTR(CArena, cpu->r[1]), cpu->r[1]);
    return true;
}

/* CBixBlocker */
bool decomp_bixblocker_ctor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    bixblocker_init(GUEST_PTR(CBixBlocker, self_va), self_va, cpu->r[1]);
    cpu->r[0] = self_va;
    return true;
}

bool decomp_bixblocker_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    CBixBlocker *bl = GUEST_PTR(CBixBlocker, self_va);
    bl->base.vtable      = VTABLE_CBIXBLOCKER;
    bl->iMoveMesh.vtable = VTABLE_CANIMMESH_INST;
    bixbase_destroy(self_va, cpu->r[1]);
    return true;
}

bool decomp_bixblocker_update_logic(Cpu *cpu) {
    bixblocker_update_logic(cpu, GUEST_PTR(CBixBlocker, cpu->r[0]), cpu->r[0],
                            GUEST_PTR(CArena, cpu->r[1]), cpu->r[1]);
    return true;
}

bool decomp_bixblocker_step_visual(Cpu *cpu) {
    bixblocker_step_visual(GUEST_PTR(CBixBlocker, cpu->r[0]));
    return true;
}

bool decomp_bixblocker_update_matrix(Cpu *cpu) {
    bixblocker_update_matrix(GUEST_PTR(CBixBase, cpu->r[0]),
                             GUEST_PTR(CArena, cpu->r[1]), cpu->r[1]);
    return true;
}

/* CRenderer3D::~CRenderer3D (0x1002C958) */
bool decomp_rend_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t flags   = cpu->r[1];
    mem_w32(self_va, 0x1009B3ECu);

    uint32_t p;
    if ((p = mem_r32(self_va + 0x22Cu)) != 0) guest_free(p - 4u);
    mem_w32(self_va + 0x22Cu, 0);
    if ((p = mem_r32(self_va + 0x230u)) != 0) guest_free(p - 4u);
    mem_w32(self_va + 0x230u, 0);
    if ((p = mem_r32(self_va + 0x234u)) != 0) guest_free(p);
    mem_w32(self_va + 0x234u, 0);
    if ((p = mem_r32(self_va + 0x238u)) != 0) guest_free(p - 4u);
    mem_w32(self_va + 0x238u, 0);
    if ((p = mem_r32(self_va + 0x23Cu)) != 0) guest_free(p);
    mem_w32(self_va + 0x23Cu, 0);
    if ((p = mem_r32(self_va + 0x240u)) != 0) guest_free(p);
    mem_w32(self_va + 0x240u, 0);
    if ((p = mem_r32(self_va + 0x248u)) != 0) guest_free(p);
    mem_w32(self_va + 0x248u, 0);
    if ((p = mem_r32(self_va + 0x284u)) != 0) call_vdtor(cpu, p, 0u, 3u);
    mem_w32(self_va + 0x284u, 0);
    if ((p = mem_r32(self_va + 0x280u)) != 0) call_vdtor(cpu, p, 0u, 3u);
    mem_w32(self_va + 0x280u, 0);
    call_guest_fn(cpu, 0x1002C918u, self_va, 0, 0, 0);
    if (flags & 1u) guest_free(self_va);
    return true;
}

/* CProgressBar (0x10038E60..0x10039538) */
bool decomp_progbar_ctor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t sp = cpu->r[13];
    progbar_init(GUEST_PTR(CProgressBar, self_va),
                 (int32_t)cpu->r[1], (int32_t)cpu->r[2],
                 (int32_t)cpu->r[3], (int32_t)mem_r32(sp + 0u),
                 mem_r32(sp + 4u), (TFixed)mem_r32(sp + 8u),
                 (uint8_t)mem_r8(sp + 12u));
    cpu->r[0] = self_va;
    return true;
}

bool decomp_progbar_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    GUEST_PTR(CProgressBar, self_va)->vtable = VTABLE_CPROGRESSBAR;
    if (cpu->r[1] & 1u) guest_free(self_va);
    return true;
}

bool decomp_progbar_set_value(Cpu *cpu) {
    progbar_set_value(GUEST_PTR(CProgressBar, cpu->r[0]), (TFixed)cpu->r[1]);
    return true;
}

bool decomp_progbar_update(Cpu *cpu) {
    progbar_update(GUEST_PTR(CProgressBar, cpu->r[0]));
    return true;
}

bool decomp_progbar_draw(Cpu *cpu) {
    progbar_draw(GUEST_PTR(CProgressBar, cpu->r[0]),
                 GUEST_PTR(CRenderer3D, cpu->r[1]));
    return true;
}

/* CSpriteBar (0x10039600..0x1003999C) */
bool decomp_spritebar_ctor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t sp = cpu->r[13];
    CSpriteBar *sb = GUEST_PTR(CSpriteBar, self_va);
    sb->vtable = VTABLE_CSPRITEBAR;
    sb->iScale = 0;
    sb->iCurVal = 0;
    sb->iX = (int32_t)cpu->r[1];
    sb->iY = (int32_t)cpu->r[2];

    uint32_t s1_w0 = cpu->r[3];
    uint32_t s1_w1 = mem_r32(sp + 0u);
    uint32_t s1_w2 = mem_r32(sp + 4u);
    uint32_t s2_w0 = mem_r32(sp + 8u);
    uint32_t s2_w1 = mem_r32(sp + 12u);
    uint32_t s2_w2 = mem_r32(sp + 16u);
    TFixed max_val = (TFixed)mem_r32(sp + 20u);

    uint32_t spr1 = create_sprite_from_tptr8_words(cpu, s1_w0, s1_w1, s1_w2);
    sb->iMainSprite = spr1;
    mem_w8(spr1 + 0x25u, 0);
    mem_w8(spr1 + 0x2Cu, 1);
    sb->iMainSpriteRef = spr1;

    uint32_t spr2 = 0;
    /* Check if spr2 TPtr8 has non-null data pointer (EPtr -> word2) */
    uint32_t s2_type = s2_w0 >> 28;
    uint32_t s2_ptr  = (s2_type == 2u || s2_type == 1u) ? s2_w2 : 0u;
    if (s2_ptr != 0) {
        spr2 = create_sprite_from_tptr8_words(cpu, s2_w0, s2_w1, s2_w2);
    }
    sb->iGlowSprite = spr2;
    if (spr2 != 0) {
        sb->iGlowSpriteRef = spr2;
        mem_w8(spr2 + 0x25u, 0);
        mem_w8(spr2 + 0x2Cu, 1);
    } else {
        sb->iGlowSpriteRef = spr1;
    }

    int32_t nf = (int32_t)mem_r32(spr1 + 0x18u);
    sb->iScale       = fx_div_recip(nf << 12, max_val);
    sb->iCurVal      = -FX_ONE;
    sb->iFlashFrames = 0;
    cpu->r[0] = self_va;
    return true;
}

bool decomp_spritebar_set_max(Cpu *cpu) {
    CSpriteBar *sb = GUEST_PTR(CSpriteBar, cpu->r[0]);
    TFixed max_val = (TFixed)cpu->r[1];
    if (max_val > 0) {
        int32_t nf = (int32_t)mem_r32(sb->iMainSprite + 0x18u);
        sb->iScale = fx_div_recip(nf << 12, max_val);
    }
    return true;
}

bool decomp_spritebar_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    CSpriteBar *sb = GUEST_PTR(CSpriteBar, self_va);
    sb->vtable = VTABLE_CSPRITEBAR;
    if (sb->iGlowSprite) call_vdtor(cpu, sb->iGlowSprite, 0u, 3u);
    sb->iGlowSprite = 0;
    if (sb->iMainSprite) call_vdtor(cpu, sb->iMainSprite, 0u, 3u);
    sb->iMainSprite = 0;
    if (cpu->r[1] & 1u) guest_free(self_va);
    return true;
}

bool decomp_spritebar_set_value(Cpu *cpu) {
    CSpriteBar *sb = GUEST_PTR(CSpriteBar, cpu->r[0]);
    TFixed val = (TFixed)cpu->r[1];
    if (val == sb->iCurVal) return true;
    int32_t frame = 0;
    if (val >= 0) {
        TFixed p = fx_mul(sb->iScale, val);
        frame = (p + 0xFFF) >> 12;
    }
    sprite_set_frame_clamped(sb->iMainSpriteRef, frame);
    sprite_set_frame_clamped(sb->iGlowSpriteRef, frame);
    if (val != sb->iCurVal) sb->iFlashFrames = 2;
    sb->iCurVal = val;
    return true;
}

bool decomp_spritebar_draw(Cpu *cpu) {
    const CSpriteBar *sb = GUEST_PTR(const CSpriteBar, cpu->r[0]);
    uint32_t rend_va = cpu->r[1];
    int32_t ws = gl_widescreen_hud_shift();
    int32_t yb = gl_portrait_hud_bot_shift();
    if (sb->iGlowSprite != 0 && sb->iFlashFrames != 0) {
        submit_dl_sprite(cpu, rend_va, sb->iX + ws + 19, sb->iY + yb + 1,
                         sb->iGlowSpriteRef, -1, -1, -1);
    }
    submit_dl_sprite(cpu, rend_va, sb->iX + ws, sb->iY + yb,
                     sb->iMainSpriteRef, -1, -1, 12);
    return true;
}

bool decomp_spritebar_update(Cpu *cpu) {
    CSpriteBar *sb = GUEST_PTR(CSpriteBar, cpu->r[0]);
    sb->iFlashFrames = (sb->iFlashFrames > 0) ? (sb->iFlashFrames - 1) : 0;
    return true;
}

/* CCountdownTimer (0x100399B8..0x10039CB0) */
bool decomp_timer_ctor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t sp = cpu->r[13];
    CCountdownTimer *t = GUEST_PTR(CCountdownTimer, self_va);
    t->vtable      = VTABLE_CCOUNTDOWNTIMER;
    t->iX          = (int32_t)cpu->r[1];
    t->iY          = (int32_t)cpu->r[2];
    t->iSprite     = create_sprite_from_tptr8_words(cpu, cpu->r[3],
                                                    mem_r32(sp + 0u),
                                                    mem_r32(sp + 4u));
    t->iDuration   = 180;
    t->iStartTicks = 0;
    t->iBlinkCnt   = 0;
    t->iExpired    = 0;
    t->iField25    = 0;
    t->iPaused     = 0;
    cpu->r[0] = self_va;
    return true;
}

bool decomp_timer_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    CCountdownTimer *t = GUEST_PTR(CCountdownTimer, self_va);
    t->vtable = VTABLE_CCOUNTDOWNTIMER;
    if (t->iSprite) call_vdtor(cpu, t->iSprite, 0u, 3u);
    t->iSprite = 0;
    if (cpu->r[1] & 1u) guest_free(self_va);
    return true;
}

bool decomp_timer_set_duration(Cpu *cpu) {
    CCountdownTimer *t = GUEST_PTR(CCountdownTimer, cpu->r[0]);
    t->iExpired    = 0;
    t->iField25    = 0;
    t->iDuration   = (int32_t)cpu->r[1];
    t->iStartTicks = 0;
    t->iNowTicks   = 0;
    t->iPauseTicks = 0;
    return true;
}

bool decomp_timer_start(Cpu *cpu) {
    CCountdownTimer *t = GUEST_PTR(CCountdownTimer, cpu->r[0]);
    uint32_t now = cpu->r[1];
    t->iStartTicks = now;
    t->iNowTicks   = now;
    t->iPauseTicks = now;
    t->iExpired    = 0;
    t->iField25    = 0;
    t->iPaused     = 0;
    t->iBlinkCnt   = 0;
    return true;
}

bool decomp_timer_pause(Cpu *cpu) {
    CCountdownTimer *t = GUEST_PTR(CCountdownTimer, cpu->r[0]);
    if (!t->iPaused) {
        t->iPaused     = 1;
        t->iPauseTicks = cpu->r[1];
    }
    return true;
}

bool decomp_timer_resume(Cpu *cpu) {
    CCountdownTimer *t = GUEST_PTR(CCountdownTimer, cpu->r[0]);
    if (!t->iPaused) return true;
    t->iPaused = 0;
    uint32_t now = cpu->r[1];
    t->iStartTicks += (now - t->iPauseTicks);
    t->iNowTicks    = now;
    return true;
}

bool decomp_timer_draw(Cpu *cpu) {
    const CCountdownTimer *t = GUEST_PTR(const CCountdownTimer, cpu->r[0]);
    uint32_t elapsed = (t->iNowTicks - t->iStartTicks) >> 6;
    int32_t alpha = (elapsed <= 5u) ? -1 : 12;
    int32_t ws = gl_widescreen_hud_shift();
    int32_t yb = gl_portrait_hud_bot_shift();
    submit_dl_sprite(cpu, cpu->r[1], t->iX - ws, t->iY + yb, t->iSprite, -1, -1, alpha);
    return true;
}

bool decomp_timer_update(Cpu *cpu) {
    CCountdownTimer *t = GUEST_PTR(CCountdownTimer, cpu->r[0]);
    if (t->iPaused) return true;
    uint32_t now = cpu->r[1];
    if (now < t->iNowTicks) return true;
    t->iNowTicks = now;

    if (t->iExpired) {
        sprite_set_frame_clamped(t->iSprite, 9);
        return true;
    }

    int32_t elapsed = (int32_t)((t->iNowTicks - t->iStartTicks) >> 6);
    if (elapsed >= t->iDuration) {
        t->iExpired = 1;
    }

    int32_t step = t->iDuration >> 3;
    int32_t seg = 0;
    while (step != 0 && elapsed > step) {
        seg++;
        elapsed -= step;
    }

    int32_t rem = step - elapsed;
    if (t->iBlinkCnt > (rem >> 1)) {
        t->iBlinkCnt = 0;
        sprite_set_frame_clamped(t->iSprite, seg + 1);
    } else {
        t->iBlinkCnt++;
        sprite_set_frame_clamped(t->iSprite, seg);
    }
    return true;
}

bool decomp_timer_get_elapsed(Cpu *cpu) {
    const CCountdownTimer *t = GUEST_PTR(const CCountdownTimer, cpu->r[0]);
    cpu->r[0] = (t->iNowTicks - t->iStartTicks) >> 6;
    return true;
}

bool decomp_timer_get_remaining(Cpu *cpu) {
    const CCountdownTimer *t = GUEST_PTR(const CCountdownTimer, cpu->r[0]);
    if (t->iExpired) {
        cpu->r[0] = 0;
    } else {
        uint32_t elapsed = (t->iNowTicks - t->iStartTicks) >> 6;
        cpu->r[0] = (uint32_t)t->iDuration - elapsed;
    }
    return true;
}
