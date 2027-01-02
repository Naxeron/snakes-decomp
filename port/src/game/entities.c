/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Gameplay Entities:
 *   - CPickup (0x1006C174..0x1006DE1C)
 *   - CPowerPath (0x100486A8..0x100493D8)
 *   - CPickupSpawner (0x100493DC..0x10049BBC)
 *   - CWorldAnimEffect (0x10049BC0..0x1004A04C)
 *   - CArena::CheckTileEffects (0x1004860C) & CTileEffectBase accessors
 */
#include "entities.h"
#include "arena.h"
#include "math3d.h"
#include "camera3d.h"
#include "../runtime/mem.h"
#include "../runtime/interp.h"
#include "../runtime/hle.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* =========================================================================
 * Helper Utilities
 * ========================================================================= */
static inline void vec4_set_zero(TVector4 *v) {
    v->x = 0; v->y = 0; v->z = 0; v->w = FX_ONE;
}

static inline void mat4_set_identity(TMatrix4x4 *m) {
    memset(m, 0, sizeof(*m));
    m->m[0][0] = FX_ONE;
    m->m[1][1] = FX_ONE;
    m->m[2][2] = FX_ONE;
    m->m[3][3] = FX_ONE;
}

static inline int32_t clamp_rgb_fp(int32_t v) {
    if (v >= 0xF000) v = 0xF000;
    if (v <= 0)      v = 0;
    return v;
}

static inline uint32_t pack_rgb12_fp(int32_t r, int32_t g, int32_t b) {
    r = clamp_rgb_fp(r);
    g = clamp_rgb_fp(g);
    b = clamp_rgb_fp(b);
    return (uint32_t)(((r >> 4) & 0xF00) | ((g >> 8) & 0x0F0) | ((b >> 12) & 0x00F));
}

/* Fixed-point floor-towards-zero division by 4096 (matches ARM submi/asr/addmi) */
static inline int32_t fx_trunc_int(TFixed v) {
    return v / 4096;
}

/* Compute flat grid tile index for a TVector4 position inside CArena */
static int32_t arena_pos_to_tile(uint32_t arena, const TVector4 *pos) {
    int32_t width  = (int32_t)mem_r32(arena + 0x0Cu);
    int32_t height = (int32_t)mem_r32(arena + 0x14u);
    if (pos->x < 0 || pos->z < 0 || pos->x >= (width << 12) || pos->z >= (height << 12)) {
        return 0;
    }
    int32_t gy = fx_trunc_int(pos->y);
    if (gy < 0) gy = 0;
    int32_t gx = fx_trunc_int(pos->x);
    int32_t gz = fx_trunc_int(pos->z);
    return (height * gy + gz) * width + gx;
}

/* Bridge helpers to call not-yet-decompiled CArena / CRenderer3D functions */
static uint32_t call_guest_fn(Cpu *cpu, uint32_t addr, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[0] = r0; cpu->r[1] = r1; cpu->r[2] = r2; cpu->r[3] = r3;
    cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, addr);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
    return ret;
}

static int32_t call_arena_spawn_pickup(Cpu *cpu, uint32_t arena, int32_t type,
                                       const TVector4 *pos, int32_t a4, int32_t a5) {
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[13] -= 16u;
    mem_w32(cpu->r[13] + 0u,  (uint32_t)pos->z);
    mem_w32(cpu->r[13] + 4u,  (uint32_t)pos->w);
    mem_w32(cpu->r[13] + 8u,  (uint32_t)a4);
    mem_w32(cpu->r[13] + 12u, (uint32_t)a5);
    cpu->r[0] = arena;
    cpu->r[1] = (uint32_t)type;
    cpu->r[2] = (uint32_t)pos->x;
    cpu->r[3] = (uint32_t)pos->y;
    cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, 0x100432B0u);
    int32_t ret = (int32_t)cpu->r[0];
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
    return ret;
}

static void call_arena_pulse_tile(Cpu *cpu, uint32_t arena, const TVector4 *pos,
                                  uint32_t color, int32_t frame) {
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[13] -= 12u;
    mem_w32(cpu->r[13] + 0u, (uint32_t)pos->w);
    mem_w32(cpu->r[13] + 4u, color);
    mem_w32(cpu->r[13] + 8u, (uint32_t)frame);
    cpu->r[0] = arena;
    cpu->r[1] = (uint32_t)pos->x;
    cpu->r[2] = (uint32_t)pos->y;
    cpu->r[3] = (uint32_t)pos->z;
    cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, 0x10042D6Cu);
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
}

static void call_draw_mesh_30620(Cpu *cpu, uint32_t rend, uint32_t mode,
                                 uint32_t verts, uint32_t nverts,
                                 uint32_t idxs, uint32_t nidxs, uint32_t mat) {
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[13] -= 12u;
    mem_w32(cpu->r[13] + 0u, idxs);
    mem_w32(cpu->r[13] + 4u, nidxs);
    mem_w32(cpu->r[13] + 8u, mat);
    cpu->r[0] = rend;
    cpu->r[1] = mode;
    cpu->r[2] = verts;
    cpu->r[3] = nverts;
    cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, 0x10030620u);
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
}

/* =========================================================================
 * 1. CPickup (0x1006C174..0x1006DE1C)
 * ========================================================================= */
static const TVector4 kPickupStarVerts[14] = {
    {  0,      0,     -0x1000, 0x1000 }, /* 0: -Z tip */
    { -0x400, -0x400, -0x400,  0x1000 }, /* 1 */
    {  0x400, -0x400, -0x400,  0x1000 }, /* 2 */
    {  0x400,  0x400, -0x400,  0x1000 }, /* 3 */
    { -0x400,  0x400, -0x400,  0x1000 }, /* 4 */
    { -0x1000, 0,      0,      0x1000 }, /* 5: -X tip */
    { -0x400, -0x400,  0x400,  0x1000 }, /* 6 */
    { -0x400,  0x400,  0x400,  0x1000 }, /* 7 */
    {  0,      0,      0x1000, 0x1000 }, /* 8: +Z tip */
    {  0x400, -0x400,  0x400,  0x1000 }, /* 9 */
    {  0x400,  0x400,  0x400,  0x1000 }, /* 10 */
    {  0x1000, 0,      0,      0x1000 }, /* 11: +X tip */
    {  0,      0x1000, 0,      0x1000 }, /* 12: +Y tip */
    {  0,     -0x1000, 0,      0x1000 }, /* 13: -Y tip */
};

static const uint32_t kPickupStarIndices[72] = {
     2,  1,  0,   3,  2,  0,   4,  3,  0,   1,  4,  0,
     1,  6,  5,   4,  1,  5,   7,  4,  5,   6,  7,  5,
     6,  9,  8,   7,  6,  8,  10,  7,  8,   9, 10,  8,
     9,  2, 11,  10,  9, 11,   3, 10, 11,   2,  3, 11,
     4,  7, 12,   3,  4, 12,  10,  3, 12,   7, 10, 12,
     6,  1, 13,   9,  6, 13,   2,  9, 13,   1,  2, 13,
};

bool decomp_pickup_ctor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    CPickup *p = GUEST_PTR(CPickup, self_addr);
    p->vtable = VTABLE_CPICKUP;
    vec4_set_zero(&p->iGridPos);
    vec4_set_zero(&p->iWorldPos);
    vec4_set_zero(&p->iRot);
    p->iSpawnScale = 0;

    p->iMaterial.iPalettePtr = 0;
    p->iMaterial.iNumColors  = 2;
    p->iMaterial.iFlags      = 0;
    p->iMaterial.iField10    = 0;
    p->iMaterial.iField14    = 0;
    p->iMaterial.iField20    = 0;

    memcpy(p->iVerts, kPickupStarVerts, sizeof(kPickupStarVerts));
    animmesh_inst_init(&p->iIdleMesh);
    animmesh_inst_init(&p->iCollectMesh);
    p->iShardSpinAngle = 0;

    memcpy(p->iIndices, kPickupStarIndices, sizeof(kPickupStarIndices));

    const int32_t inv3_q18 = 0x40000000 / 0x3000; /* 87381 (0x15555) */
    for (int i = 0; i < 24; i++) {
        const TVector4 *v0 = &p->iVerts[p->iIndices[i * 3 + 0]];
        const TVector4 *v1 = &p->iVerts[p->iIndices[i * 3 + 1]];
        const TVector4 *v2 = &p->iVerts[p->iIndices[i * 3 + 2]];
        int32_t nx = -(v0->x + v1->x + v2->x);
        int32_t ny = -(v0->y + v1->y + v2->y);
        int32_t nz = -(v0->z + v1->z + v2->z);
        int32_t cx = (int32_t)(((int64_t)nx * inv3_q18) >> 18);
        int32_t cy = (int32_t)(((int64_t)ny * inv3_q18) >> 18);
        int32_t cz = (int32_t)(((int64_t)nz * inv3_q18) >> 18);

        p->iShardNegCenter[i].x = cx;
        p->iShardNegCenter[i].y = cy;
        p->iShardNegCenter[i].z = cz;
        p->iShardNegCenter[i].w = FX_ONE;

        TVector4 pos_center = { -cx, -cy, -cz, FX_ONE };
        p->iShardOffset[i] = pos_center;
        p->iShardVel[i]    = pos_center;
    }

    p->iCollectFrame = 0;
    p->iDead         = 0;
    p->iCollected    = 0;
    p->iFromSpawner  = 0;
    p->iRot.x        = 0x200;
    p->iRot.z        = 0x200;

    uint32_t pal = guest_alloc(0x20u);
    p->iPalettePtr = pal;
    mem_w32(pal + 0u, 0x0FFFu);
    mem_w32(pal + 4u, 0x000Fu);

    p->iMaterial.iPalettePtr = pal;
    p->iMaterial.iNumColors  = 1;
    p->iMaterial.iFlags      = 2;
    p->iMaterial.iField10    = 0;
    p->iMaterial.iField14    = 0;
    p->iMaterial.iField20    = 0;

    p->iSpawnPulseFrame = 0;
    p->iSpawnScale      = 0;
    p->iSpawning        = 1;
    cpu->r[0] = self_addr;
    return true;
}

bool decomp_pickup_dtor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    uint32_t flags     = cpu->r[1];
    CPickup *p = GUEST_PTR(CPickup, self_addr);
    p->vtable = VTABLE_CPICKUP;
    if (p->iPalettePtr != 0) {
        guest_free(p->iPalettePtr);
    }
    p->iCollectMesh.vtable = VTABLE_CANIMMESH_INST;
    p->iIdleMesh.vtable    = VTABLE_CANIMMESH_INST;
    if (flags & 1u) {
        guest_free(self_addr);
    }
    cpu->r[0] = self_addr;
    return true;
}

bool decomp_pickup_set_type(Cpu *cpu) {
    CPickup *p       = GUEST_PTR(CPickup, cpu->r[0]);
    int32_t  type    = (int32_t)cpu->r[1];
    uint32_t meshmgr = cpu->r[2];
    p->iType = type;

    int32_t idle_id = -1, collect_id = 1;
    switch ((uint32_t)type) {
        case 0x11000u:
        case 0x13000u:
        case 0x15000u:
        case 0x1D000u: idle_id = 0;    collect_id = 1; break;
        case 0x16000u: idle_id = 2;    collect_id = 3; break;
        case 0x17000u: idle_id = 6;    collect_id = 7; break;
        case 0x18000u: idle_id = 4;    collect_id = 5; break;
        case 0x19000u:
        case 0x1A000u: idle_id = 8;    collect_id = 1; break;
        case 0x1B000u: idle_id = 0x18; collect_id = 1; break;
        case 0x20011000u:
        case 0x20016000u: idle_id = 0x12; collect_id = 1; break;
        case 0x20012000u:
        case 0x40011000u: idle_id = 0x13; collect_id = 1; break;
        case 0x20013000u:
        case 0x40013000u: idle_id = 0x14; collect_id = 1; break;
        case 0x20014000u: idle_id = 0x15; collect_id = 1; break;
        case 0x20015000u:
        case 0x40015000u: idle_id = 0x16; collect_id = 1; break;
        case 0x40012000u:
        case 0x40014000u: idle_id = 0x17; collect_id = 1; break;
        default: break;
    }
    if (idle_id >= 0) {
        animmesh_inst_set_mesh(&p->iIdleMesh,    meshmgr_find_by_id(meshmgr, idle_id));
        animmesh_inst_set_mesh(&p->iCollectMesh, meshmgr_find_by_id(meshmgr, collect_id));
    }

    if ((uint32_t)type != 0x1C000u) {
        uint32_t col;
        switch ((uint32_t)type) {
            case 0x11000u:
            case 0x1D000u: col = 0x00F0u; break;
            case 0x12000u: col = 0x088Fu; break;
            case 0x13000u: col = 0x0F52u; break;
            case 0x14000u: col = 0x0FCAu; break;
            case 0x15000u: col = 0x0C99u; break;
            case 0x16000u: col = 0x0B9Cu; break;
            case 0x17000u: col = 0x0349u; break;
            case 0x18000u: col = 0x0E90u; break;
            case 0x19000u: col = 0x000Fu; break;
            case 0x1A000u: col = 0x00F0u; break;
            case 0x1B000u: col = 0x0FC8u; break;
            case 0x20011000u:
            case 0x20012000u:
            case 0x20013000u:
            case 0x20014000u:
            case 0x20015000u:
            case 0x20016000u: col = 0x08F8u; break;
            case 0x40011000u:
            case 0x40012000u:
            case 0x40013000u:
            case 0x40014000u:
            case 0x40015000u: col = 0x0C8Fu; break;
            default:          col = 0x0FFFu; break;
        }
        p->iColor = col;
    }

    p->iSpawnPulseFrame = 0;
    p->iSpawnScale      = 0;
    p->iSpawning        = 1;
    return true;
}

bool decomp_pickup_draw(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    uint32_t rend_addr = cpu->r[1];
    CPickup     *p    = GUEST_PTR(CPickup, self_addr);
    CRenderer3D *rend = GUEST_PTR(CRenderer3D, rend_addr);

    if (p->iDead) return true;

    TMatrix4x4 base_m, rx, ry, rz;
    mat4_set_identity(&base_m);
    if (!p->iCollected) {
        mat4_set_scale(&base_m, p->iSpawnScale);
    }
    rend->iFogEnabled = 0;

    mat4_set_identity(&rx);
    mat4_set_identity(&ry);
    mat4_set_identity(&rz);

    bool use_mesh = true;
    mem_w32(p->iPalettePtr + 4u, p->iColor);

    mat4_set_rotate_x(&rx, p->iRot.y);
    mat4_set_rotate_y(&ry, p->iRot.y);
    mat4_set_rotate_z(&rz, p->iRot.y);

    switch ((uint32_t)p->iType) {
        case 0x12000u:
        case 0x14000u:
            use_mesh = false;
            break;
        case 0x1B000u:
        case 0x20011000u:
        case 0x20012000u:
        case 0x20013000u:
        case 0x20014000u:
        case 0x20015000u:
        case 0x20016000u:
        case 0x40011000u:
        case 0x40012000u:
        case 0x40013000u:
        case 0x40014000u:
        case 0x40015000u:
            mat4_set_rotate_x(&rx, (p->iGridPos.y <= 0) ? 0x400 : -0x400);
            mat4_set_identity(&rz);
            break;
        case 0x16000u:
        case 0x17000u:
            if (p->iGridPos.y <= 0) mat4_set_rotate_x(&rx, 0x800);
            else                    mat4_set_identity(&rx);
            mat4_set_identity(&rz);
            break;
        case 0x18000u:
            mat4_set_identity(&rx);
            mat4_set_identity(&ry);
            break;
        default:
            break;
    }

    TMatrix4x4 t1, t2;
    mat4_mul(&t1, &base_m, &rz);
    mat4_mul(&t2, &t1, &rx);
    mat4_mul(&base_m, &t2, &ry);
    base_m.m[0][3] = p->iWorldPos.x + g_torus_off_x;
    base_m.m[1][3] = p->iWorldPos.y;
    base_m.m[2][3] = p->iWorldPos.z + g_torus_off_z;

    if (use_mesh) {
        rend->iWindingMode      = 1;
        rend->iModelMatrix      = base_m;
        rend->iOverrideColor    = p->iColor;
        rend->iUseOverrideColor = 1;

        if (p->iCollected) {
            rend_set_z_bias(rend, 0);
            call_guest_fn(cpu, 0x10000970u, self_addr + 0x28Cu, rend_addr, 0, 0);
            if (!g_interp_subframe && g_torus_off_x == 0 && g_torus_off_z == 0) {
                animmesh_inst_advance(&p->iCollectMesh);
                if (p->iCollectMesh.iCurFrame == 0) {
                    p->iDead = 1;
                }
            }
        } else {
            rend_set_z_bias(rend, p->iSameLayer ? 0x600 : -0x600);
            call_guest_fn(cpu, 0x10000970u, self_addr + 0x26Cu, rend_addr, 0, 0);
        }
    } else {
        rend->iSaveWorldVerts = 1;
        if (p->iCollected) {
            rend_set_z_bias(rend, 0);

            /* Allocate temporary mesh descriptor + 3 verts + 3 indices on guest stack */
            uint32_t saved_sp = cpu->r[13];
            cpu->r[13] -= 0x60u;
            uint32_t desc_va  = cpu->r[13];        /* +0x00: 24B mesh desc */
            uint32_t idx_va   = cpu->r[13] + 0x18u;/* +0x18: 12B indices {0,1,2} */
            uint32_t verts_va = cpu->r[13] + 0x28u;/* +0x28: 48B 3x TVector4 */

            mem_w32(idx_va + 0u, 0u);
            mem_w32(idx_va + 4u, 1u);
            mem_w32(idx_va + 8u, 2u);

            mem_w32(desc_va + 0x00u, 0x31u);
            mem_w32(desc_va + 0x04u, verts_va);
            mem_w32(desc_va + 0x08u, 3u);
            mem_w32(desc_va + 0x0Cu, idx_va);
            mem_w32(desc_va + 0x10u, 3u);
            mem_w32(desc_va + 0x14u, self_addr + 0x44u);

            TMatrix4x4 sm, tm, rm, tmp;
            mat4_set_identity(&tm);

            for (int i = 0; i < 24; i++) {
                mat4_set_identity(&sm);
                sm.m[0][3] = p->iShardNegCenter[i].x;
                sm.m[1][3] = p->iShardNegCenter[i].y;
                sm.m[2][3] = p->iShardNegCenter[i].z;

                mat4_set_scale(&rm, p->iSpawnScale);
                mat4_mul(&tmp, &sm, &rm);
                sm = tmp;

                mat4_set_rotate_z(&rm, p->iShardSpinAngle);
                mat4_mul(&tmp, &sm, &rm);
                sm = tmp;

                tm.m[0][3] = p->iShardOffset[i].x;
                tm.m[1][3] = p->iShardOffset[i].y;
                tm.m[2][3] = p->iShardOffset[i].z;
                mat4_mul(&tmp, &sm, &tm);
                sm = tmp;

                mat4_mul(&rend->iModelMatrix, &sm, &base_m);
                rend->iWindingMode = 0;

                TVector4 *tv = GUEST_PTR(TVector4, verts_va);
                tv[0] = p->iVerts[p->iIndices[i * 3 + 0]];
                tv[1] = p->iVerts[p->iIndices[i * 3 + 1]];
                tv[2] = p->iVerts[p->iIndices[i * 3 + 2]];

                call_guest_fn(cpu, 0x10033EC8u, rend_addr, desc_va, 0, 0);
            }
            cpu->r[13] = saved_sp;
        } else {
            rend_set_z_bias(rend, p->iSameLayer ? 0x600 : -0x600);
            rend->iWindingMode = 2;
            rend->iModelMatrix = base_m;
            call_draw_mesh_30620(cpu, rend_addr, 0x31u,
                                 self_addr + 0x6Cu, 14u,
                                 self_addr + 0x14Cu, 72u,
                                 self_addr + 0x44u);
        }
    }

    rend_set_z_bias(rend, 0);
    return true;
}

bool decomp_pickup_update(Cpu *cpu) {
    uint32_t self_addr  = cpu->r[0];
    uint32_t arena_addr = cpu->r[1];
    CPickup *p = GUEST_PTR(CPickup, self_addr);

    if (p->iDead) return true;

    int32_t cur_layer = (int32_t)mem_r32(arena_addr + 8u);
    p->iSameLayer = (p->iGridPos.y == (cur_layer << 12)) ? 1u : 0u;

    if (p->iSpawning) {
        p->iSpawnScale += 0x200;
        if (p->iSpawnScale >= FX_ONE) {
            p->iSpawnScale = FX_ONE;
            p->iSpawning   = 0;
        }
        if ((uint32_t)p->iType != 0x19000u) {
            if (p->iSpawnPulseFrame <= 5) {
                call_arena_pulse_tile(cpu, arena_addr, &p->iGridPos, p->iColor, p->iSpawnPulseFrame);
            }
            p->iSpawnPulseFrame++;
            if (p->iSpawnScale >= FX_ONE) {
                call_arena_pulse_tile(cpu, arena_addr, &p->iGridPos, p->iColor, 100);
                p->iSpawnPulseFrame = 0;
            }
        }
    }

    /* Project grid position onto curved arena surface */
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 0x50u;
    uint32_t mat_va = cpu->r[13];
    uint32_t pos_va = cpu->r[13] + 0x40u;

    TMatrix4x4 *m   = GUEST_PTR(TMatrix4x4, mat_va);
    TVector4   *pos = GUEST_PTR(TVector4, pos_va);
    mat4_set_identity(m);
    vec4_set_zero(pos);

    call_guest_fn(cpu, 0x1003E794u, arena_addr, pos_va, self_addr + 4u, 0);
    m->m[0][3] = 0;
    m->m[1][3] = pos->y;
    call_guest_fn(cpu, 0x100459CCu, arena_addr, mat_va, (uint32_t)pos->z, 0);
    uint32_t mat_x_va = call_guest_fn(cpu, 0x10045490u, arena_addr, (uint32_t)pos->x, 0, 0);

    TMatrix4x4 combined;
    mat4_mul(&combined, m, GUEST_PTR(const TMatrix4x4, mat_x_va));
    cpu->r[13] = saved_sp;

    TVector4 origin = { 0, 0, 0, FX_ONE };
    mat4_mul_vec4(&combined, &p->iWorldPos, &origin);

    if (p->iCollected) {
        p->iShardSpinAngle = (p->iShardSpinAngle + 0x80) & 0xFFF;
        for (int i = 0; i < 24; i++) {
            p->iShardOffset[i].x += p->iShardVel[i].x;
            p->iShardOffset[i].y += p->iShardVel[i].y;
            p->iShardOffset[i].z += p->iShardVel[i].z;
        }
        if (p->iCollectFrame > 15) {
            p->iDead = 1;
        } else {
            p->iCollectFrame++;
            if (p->iCollectFrame > 8) {
                p->iSpawnScale -= 0x200;
            }
        }
    } else {
        p->iRot.y = (p->iRot.y + 0x80) & 0xFFF;
        p->iRot.z += 0x100;
    }
    return true;
}

/* =========================================================================
 * 2. CArena::CheckTileEffects (0x1004860C) & CPowerPath (0x100486A8..0x100493D8)
 * ========================================================================= */
bool decomp_arena_check_tile_effects(Cpu *cpu) {
    uint32_t arena  = cpu->r[0];
    uint32_t tile_a = cpu->r[1];
    uint32_t tile_b = cpu->r[2];

    int32_t count = (int32_t)mem_r32(arena + 0x2C0u);
    for (int32_t i = 0; i < count; i++) {
        uint32_t list = mem_r32(arena + 0x2BCu);
        uint32_t fx   = mem_r32(list + (uint32_t)i * 4u);
        if (!fx) continue;

        uint32_t vtbl = mem_r32(fx + 0x0Cu);
        uint32_t vfn  = mem_r32(vtbl + 0x18u);
        if ((call_guest_fn(cpu, vfn, fx, tile_a, 0, 0) & 0xFFu) != 0) {
            fx   = mem_r32(mem_r32(arena + 0x2BCu) + (uint32_t)i * 4u);
            vtbl = mem_r32(fx + 0x0Cu);
            vfn  = mem_r32(vtbl + 0x18u);
            if ((call_guest_fn(cpu, vfn, fx, tile_b, 0, 0) & 0xFFu) != 0) {
                uint32_t fx2 = mem_r32(mem_r32(arena + 0x2BCu) + (uint32_t)i * 4u);
                mem_w8(fx2 + 4u, 1u);
            }
        }
        count = (int32_t)mem_r32(arena + 0x2C0u);
    }
    return true;
}

bool decomp_powerpath_ctor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    CPowerPath *pp = GUEST_PTR(CPowerPath, self_addr);
    pp->base.iTileIdx   = 0;
    pp->base.iCompleted = 0;
    pp->base.iActive    = 0;
    pp->base.iArena     = 0;
    pp->base.vtable     = VTABLE_CPOWERPATH;

    memset(pp->iPathPos,   0, sizeof(pp->iPathPos));
    memset(pp->iPathTiles, 0, sizeof(pp->iPathTiles));
    pp->iPathLen    = 0;
    vec4_set_zero(&pp->iStartPos);
    for (int i = 0; i < 8; i++) pp->iRingBuf[i] = -1;
    pp->iRingHead   = 0;
    pp->iCurStep    = 0;
    pp->iStepDir    = 0;
    pp->iNeedsReset = 0;

    cpu->r[0] = self_addr;
    return true;
}

bool decomp_powerpath_dtor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    GUEST_PTR(CPowerPath, self_addr)->base.vtable = VTABLE_CPOWERPATH;
    if (cpu->r[1] & 1u) guest_free(self_addr);
    return true;
}

bool decomp_powerpath_update(Cpu *cpu) {
    CPowerPath *pp = GUEST_PTR(CPowerPath, cpu->r[0]);
    uint32_t arena = pp->base.iArena;

    if (!pp->base.iActive) {
        if (!pp->iNeedsReset) return true;
        for (int32_t i = 0; i < pp->iPathLen; i++) {
            uint32_t tile = (uint32_t)pp->iPathTiles[i];
            uint32_t colors      = mem_r32(arena + 0x30u);
            uint32_t orig_colors = mem_r32(arena + 0x2Cu);
            mem_w32(colors + tile * 4u, mem_r32(orig_colors + tile * 4u));

            uint32_t tiles_arr = mem_r32(arena + 0x28u);
            uint32_t flags = mem_r32(tiles_arr + tile * 4u) & ~0x00300000u;
            mem_w32(tiles_arr + tile * 4u, flags);

            if (flags & 0x10000u) {
                uint32_t p_idx  = flags & 0x7FFu;
                uint32_t timers = mem_r32(arena + 0x38u);
                mem_w32(timers + p_idx * 4u, 8u);
            }
        }
        pp->iNeedsReset = 0;
        return true;
    }

    int32_t  step     = pp->iCurStep;
    uint32_t cur_tile = (uint32_t)pp->iPathTiles[step];
    uint32_t tiles    = mem_r32(arena + 0x28u);
    uint32_t flag_bit = (step == 0 || step == pp->iPathLen - 1) ? 0x00100000u : 0x00200000u;
    mem_w32(tiles + cur_tile * 4u, mem_r32(tiles + cur_tile * 4u) | flag_bit);
    mem_w32(mem_r32(arena + 0x30u) + cur_tile * 4u, 8u);

    step     = pp->iCurStep;
    cur_tile = (uint32_t)pp->iPathTiles[step];
    if ((mem_r32(mem_r32(arena + 0x28u) + cur_tile * 4u) & 0x10000u) == 0) {
        call_arena_spawn_pickup(cpu, arena, 0x19000, &pp->iPathPos[step], -1, 0);
    }

    if (pp->iRingHead == -1) {
        pp->iRingHead   = 0;
        pp->iRingBuf[0] = (int32_t)cur_tile;
    }

    pp->iCurStep += pp->iStepDir;
    if (pp->iCurStep >= pp->iPathLen) {
        pp->iCurStep = pp->iPathLen - 2;
        pp->iStepDir = -1;
    }
    if (pp->iCurStep < 0) {
        pp->iCurStep = 1;
        pp->iStepDir = 1;
    }

    pp->iRingHead = (pp->iRingHead + 1) & 7;
    pp->iRingBuf[pp->iRingHead] = (int32_t)cur_tile;

    /* Animate 8-tile white-to-blue wave along ring buffer */
    for (int32_t s = 7; s >= 0; s--) {
        int32_t  step_fp  = (7 - s) << 12;
        int32_t  ring_idx = (pp->iRingHead - (s - 8)) & 7;
        uint32_t tile     = (uint32_t)pp->iRingBuf[ring_idx];
        uint32_t tflags   = mem_r32(mem_r32(arena + 0x28u) + tile * 4u);
        if ((tflags & 0x00300000u) == 0) continue;

        int32_t t1 = step_fp >> 3;
        int32_t d1 = fx_mul(0xF000, t1);
        uint32_t tile_col = pack_rgb12_fp(d1, d1, 0x8000 + d1);
        mem_w32(mem_r32(arena + 0x30u) + tile * 4u, tile_col);

        tflags = mem_r32(mem_r32(arena + 0x28u) + tile * 4u);
        if (tflags & 0x10000u) {
            int32_t t2 = (0x7000 - step_fp) >> 3;
            int32_t d2 = fx_mul(0xF000, t2);
            uint32_t p_idx   = tflags & 0x7FFu;
            uint32_t pickups = mem_r32(arena + 0x34u);
            uint32_t pickup  = mem_r32(pickups + p_idx * 4u);
            if (pickup != 0) {
                mem_w32(pickup + 0x3Cu, pack_rgb12_fp(d2, d2, 0x8000 + d2));
            }
        }
    }
    return true;
}

bool decomp_powerpath_init(Cpu *cpu) {
    CPowerPath *pp = GUEST_PTR(CPowerPath, cpu->r[0]);
    uint32_t arena = cpu->r[1];

    pp->base.iArena   = arena;
    pp->base.iTileIdx = arena_pos_to_tile(arena, &pp->iStartPos);
    pp->iCurStep      = 0;
    pp->iStepDir      = 1;

    int32_t done  = 0;
    int32_t cur_x = fx_trunc_int(pp->iStartPos.x);
    int32_t cur_y = fx_trunc_int(pp->iStartPos.y);
    int32_t cur_z = fx_trunc_int(pp->iStartPos.z);

    int32_t width  = (int32_t)mem_r32(arena + 0x0Cu);
    int32_t height = (int32_t)mem_r32(arena + 0x14u);
    int32_t tile   = (height * cur_y + cur_z) * width + cur_x;

    pp->iPathLen    = 0;
    pp->base.iActive = 0;

    int32_t y_fp = cur_y << 12;
    while (!done) {
        int32_t idx = pp->iPathLen;
        pp->iPathPos[idx].x = cur_x << 12;
        pp->iPathPos[idx].y = y_fp;
        pp->iPathPos[idx].z = cur_z << 12;
        pp->iPathPos[idx].w = FX_ONE;
        pp->iPathTiles[idx] = tile;
        pp->iPathLen        = idx + 1;

        int32_t arena_type = (int32_t)mem_r32(arena + 0xF310u);
        int32_t dir, tries;
        if (arena_type == 3) {
            dir   = 0x81;
            tries = 6;
        } else {
            dir   = 4;
            tries = 4;
        }

        int32_t odd_row = cur_z % 2;
        int32_t next_x  = cur_x;
        int32_t next_z  = cur_z;

        while (tries > 0) {
            tries--;
            int32_t dx = 0, dz = 0;
            switch (dir) {
                case 0x81: dx = -1; dz = 0; dir = 0x82; break;
                case 0x82: dx =  1; dz = 0; dir = 0x83; break;
                case 0x83: dz =  1; if (odd_row == 0) dx = -1; dir = 0x84; break;
                case 0x84: dz =  1; if (odd_row != 0) dx =  1; dir = 0x85; break;
                case 0x85: dz = -1; if (odd_row == 0) dx = -1; dir = 0x86; break;
                case 0x86: dz = -1; if (odd_row != 0) dx =  1; dir = 0x81; break;
                case 1:    dz =  1; dir = 2; break;
                case 2:    dz = -1; dir = 4; break;
                case 4:    dx = -1; dir = 8; break;
                case 8:    dx =  1; dir = 1; break;
                default: break;
            }
            next_x = cur_x + dx;
            next_z = cur_z + dz;
            if (next_z < 0) continue;
            height = (int32_t)mem_r32(arena + 0x14u);
            if (next_z >= height) continue;
            if (next_x < 0) continue;
            width  = (int32_t)mem_r32(arena + 0x0Cu);
            if (next_x >= width) continue;

            tile = (height * cur_y + next_z) * width + next_x;
            bool seen = false;
            for (int32_t k = 0; k < pp->iPathLen; k++) {
                if (pp->iPathTiles[k] == tile) { seen = true; break; }
            }
            if (seen) continue;

            uint32_t tflags = mem_r32(mem_r32(arena + 0x28u) + (uint32_t)tile * 4u);
            if (tflags & 0x00300000u) break;
            tile = -1;
        }

        if (tile != -1) {
            cur_x = next_x;
            cur_z = next_z;
            uint32_t tflags = mem_r32(mem_r32(arena + 0x28u) + (uint32_t)tile * 4u);
            if (tflags & 0x00100000u) {
                int32_t idx2 = pp->iPathLen;
                pp->iPathPos[idx2].x = cur_x << 12;
                pp->iPathPos[idx2].y = y_fp;
                pp->iPathPos[idx2].z = cur_z << 12;
                pp->iPathPos[idx2].w = FX_ONE;
                pp->iPathTiles[idx2] = tile;
                pp->iPathLen         = idx2 + 1;
                done = 1;
            }
        }
    }

    pp->iNeedsReset = 1;
    return true;
}

bool decomp_powerpath_contains_tile(Cpu *cpu) {
    const CPowerPath *pp = GUEST_PTR(const CPowerPath, cpu->r[0]);
    int32_t tile = (int32_t)cpu->r[1];
    int32_t mode = (int32_t)cpu->r[2];
    if (mode != 0) { cpu->r[0] = 0; return true; }
    for (int32_t i = 0; i < pp->iPathLen; i++) {
        if (pp->iPathTiles[i] == tile) { cpu->r[0] = 1; return true; }
    }
    cpu->r[0] = 0;
    return true;
}

bool decomp_powerpath_set_active(Cpu *cpu) {
    CPowerPath *pp = GUEST_PTR(CPowerPath, cpu->r[0]);
    pp->base.iActive = (uint8_t)cpu->r[1];
    if (pp->base.iActive) pp->base.iCompleted = 0;
    pp->iNeedsReset = 1;
    pp->iCurStep    = 0;
    return true;
}

bool decomp_powerpath_set_start_pos(Cpu *cpu) {
    CPowerPath *pp = GUEST_PTR(CPowerPath, cpu->r[0]);
    pp->iStartPos = *GUEST_PTR(const TVector4, cpu->r[1]);
    for (int i = 0; i < 8; i++) pp->iRingBuf[i] = -1;
    pp->iRingHead = -1;
    return true;
}

bool decomp_powerpath_is_clear(Cpu *cpu) {
    const CPowerPath *pp = GUEST_PTR(const CPowerPath, cpu->r[0]);
    uint32_t tiles = mem_r32(pp->base.iArena + 0x28u);
    for (int32_t i = 0; i < pp->iPathLen; i++) {
        if (mem_r32(tiles + (uint32_t)pp->iPathTiles[i] * 4u) & 0x0F000000u) {
            cpu->r[0] = 0;
            return true;
        }
    }
    cpu->r[0] = 1;
    return true;
}

/* =========================================================================
 * 3. CPickupSpawner (0x100493DC..0x10049BBC)
 * ========================================================================= */
bool decomp_spawner_ctor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    CPickupSpawner *sp = GUEST_PTR(CPickupSpawner, self_addr);
    sp->base.iTileIdx     = 0;
    sp->base.iCompleted   = 0;
    sp->base.iActive      = 0;
    sp->base.iArena       = 0;
    sp->base.vtable       = VTABLE_CPICKUPSPAWNER;
    sp->iPickupType       = 0x1A000;
    vec4_set_zero(&sp->iPos);
    sp->iSpawnedPickupIdx = -1;
    sp->iPulseVal         = 0;
    sp->iPulseDir         = 1;
    sp->iTag              = -1;
    cpu->r[0] = self_addr;
    return true;
}

bool decomp_spawner_dtor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    GUEST_PTR(CPickupSpawner, self_addr)->base.vtable = VTABLE_CPICKUPSPAWNER;
    if (cpu->r[1] & 1u) guest_free(self_addr);
    return true;
}

bool decomp_spawner_set_active(Cpu *cpu) {
    CPickupSpawner *sp = GUEST_PTR(CPickupSpawner, cpu->r[0]);
    sp->base.iActive = (uint8_t)cpu->r[1];
    if (sp->base.iActive) sp->base.iCompleted = 0;
    return true;
}

bool decomp_spawner_update(Cpu *cpu) {
    CPickupSpawner *sp = GUEST_PTR(CPickupSpawner, cpu->r[0]);
    uint32_t arena = sp->base.iArena;

    if (sp->iSpawnedPickupIdx == -1) {
        if (sp->base.iActive) {
            int32_t idx = call_arena_spawn_pickup(cpu, arena, sp->iPickupType, &sp->iPos, -1, 0);
            sp->iSpawnedPickupIdx = idx;
            if (idx != -1) {
                uint32_t pickup = mem_r32(mem_r32(arena + 0x34u) + (uint32_t)idx * 4u);
                mem_w8(pickup + 0x36u, 1u);
                if (mem_r8(arena + 0x12FF8u) == 0 &&
                    ((uint32_t)sp->iPickupType == 0x1B000u || ((uint32_t)sp->iPickupType & 0x60000000u) != 0)) {
                    uint32_t eng  = mem_r32(arena + 0xF3E0u);
                    uint32_t sub  = eng + 4u;
                    uint32_t vtbl = mem_r32(sub);
                    uint32_t vfn  = mem_r32(vtbl + 0x20u);
                    call_guest_fn(cpu, vfn, sub, 0x14u, 1u, 0u);
                }
            }
        }
    } else if (sp->base.iCompleted) {
        uint32_t tile = (uint32_t)sp->base.iTileIdx;
        mem_w32(mem_r32(arena + 0x30u) + tile * 4u, mem_r32(mem_r32(arena + 0x2Cu) + tile * 4u));
        sp->iSpawnedPickupIdx = -1;
        sp->base.iActive      = 0;
    } else if (!sp->base.iActive) {
        uint32_t tile  = (uint32_t)sp->base.iTileIdx;
        uint32_t tiles = mem_r32(arena + 0x28u);
        mem_w32(tiles + tile * 4u, mem_r32(tiles + tile * 4u) | 0x800u);
        mem_w32(mem_r32(arena + 0x30u) + tile * 4u, mem_r32(mem_r32(arena + 0x2Cu) + tile * 4u));
        mem_w32(mem_r32(arena + 0x38u) + (uint32_t)sp->iSpawnedPickupIdx * 4u, 8u);
        sp->iSpawnedPickupIdx = -1;
    }

    if (sp->iSpawnedPickupIdx == -1) return true;
    uint32_t pickup = mem_r32(mem_r32(arena + 0x34u) + (uint32_t)sp->iSpawnedPickupIdx * 4u);
    if (!pickup) return true;

    sp->iPulseVal += sp->iPulseDir;
    if (sp->iPulseVal <= 0)  { sp->iPulseDir =  2; sp->iPulseVal = 0;  }
    if (sp->iPulseVal > 14)  { sp->iPulseDir = -2; sp->iPulseVal = 15; }

    int32_t d1 = fx_mul(0xF000, sp->iPulseVal << 12) >> 4;
    mem_w32(mem_r32(arena + 0x30u) + (uint32_t)sp->base.iTileIdx * 4u,
            pack_rgb12_fp(d1, 0x8000 + d1, d1));

    if ((uint32_t)sp->iPickupType == 0x1A000u) {
        int32_t d2 = fx_mul(0xF000, (16 - sp->iPulseVal) << 12) >> 4;
        uint32_t p = mem_r32(mem_r32(arena + 0x34u) + (uint32_t)sp->iSpawnedPickupIdx * 4u);
        mem_w32(p + 0x3Cu, pack_rgb12_fp(d2, 0x8000 + d2, d2));
    }
    return true;
}

bool decomp_spawner_init(Cpu *cpu) {
    CPickupSpawner *sp = GUEST_PTR(CPickupSpawner, cpu->r[0]);
    sp->base.iArena   = cpu->r[1];
    sp->base.iTileIdx = arena_pos_to_tile(cpu->r[1], &sp->iPos);
    return true;
}

bool decomp_spawner_set_pos(Cpu *cpu) {
    GUEST_PTR(CPickupSpawner, cpu->r[0])->iPos = *GUEST_PTR(const TVector4, cpu->r[1]);
    return true;
}

bool decomp_spawner_matches_tile(Cpu *cpu) {
    cpu->r[0] = (GUEST_PTR(const CPickupSpawner, cpu->r[0])->base.iTileIdx == (int32_t)cpu->r[1]) ? 1u : 0u;
    return true;
}

/* =========================================================================
 * 4. CWorldAnimEffect (0x10049BC0..0x1004A04C)
 * ========================================================================= */
bool decomp_worldanim_ctor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    CWorldAnimEffect *fx = GUEST_PTR(CWorldAnimEffect, self_addr);
    animmesh_inst_init(&fx->base);
    fx->base.vtable = VTABLE_CWORLDANIMEFFECT;
    mat4_set_identity(&fx->iWorldMatrix);
    vec4_set_zero(&fx->iRot);
    vec4_set_zero(&fx->iSurfacePos);
    fx->iActive     = 0;
    fx->iLoop       = 0;
    fx->iBillboard  = 0;
    fx->iColorMode  = 0;
    fx->iColorTimer = 0;
    cpu->r[0] = self_addr;
    return true;
}

bool decomp_worldanim_dtor(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    GUEST_PTR(CWorldAnimEffect, self_addr)->base.vtable = VTABLE_CANIMMESH_INST;
    if (cpu->r[1] & 1u) guest_free(self_addr);
    return true;
}

bool decomp_worldanim_start(Cpu *cpu) {
    CWorldAnimEffect *fx = GUEST_PTR(CWorldAnimEffect, cpu->r[0]);
    fx->iSurfacePos = *GUEST_PTR(const TVector4, cpu->r[1]);
    fx->iRot        = *GUEST_PTR(const TVector4, cpu->r[2]);
    fx->iActive     = 1;
    fx->iLoop       = (int32_t)cpu->r[3];
    return true;
}

bool decomp_worldanim_set_colormode(Cpu *cpu) {
    CWorldAnimEffect *fx = GUEST_PTR(CWorldAnimEffect, cpu->r[0]);
    int32_t mode = (int32_t)cpu->r[1];
    fx->iColorMode = mode;
    if (mode == 1) {
        fx->iColorTimer = 0;
        if (fx->base.iMesh != 0) {
            GUEST_PTR(CAnimMeshData, fx->base.iMesh)->iOverrideColor = -1;
        }
    }
    return true;
}

bool decomp_worldanim_draw(Cpu *cpu) {
    uint32_t self_addr = cpu->r[0];
    uint32_t rend_addr = cpu->r[1];
    CWorldAnimEffect *fx   = GUEST_PTR(CWorldAnimEffect, self_addr);
    CRenderer3D      *rend = GUEST_PTR(CRenderer3D, rend_addr);

    TMatrix4x4 m;
    if (fx->iBillboard) {
        TMatrix4x4 rx, ry;
        mat4_set_rotate_x(&rx, -(rend->iCamRotX + rend->iCamShakeRotX));
        mat4_set_rotate_y(&ry, -(rend->iCamRotY + rend->iCamShakeRotY));
        mat4_mul(&m, &rx, &ry);
    } else {
        mat4_set_rotate_y(&m, -fx->iRot.y);
    }

    mat4_mul(&rend->iModelMatrix, &m, &fx->iWorldMatrix);
    rend->iWindingMode    = 0;
    rend->iSaveWorldVerts = 0;
    rend->iFogEnabled     = 0;

    if (fx->iColorMode == 1) {
        int32_t f = fx->base.iCurFrame;
        uint32_t col;
        if (f <= 5) {
            col = 0x0FFFu;
        } else if (f <= 13) {
            uint32_t c = (uint32_t)(21 - f);
            col = (c << 8) | (c << 4) | 0xFu;
        } else if (f <= 15) {
            uint32_t d = (uint32_t)(f - 14) << 2;
            col = ((d - 8u) << 8) | ((8u - d) << 4) | (15u - (d << 1));
        } else {
            int32_t d = f - 16;
            col = (d < 0) ? 0u : ((uint32_t)(15 - (d << 1)) << 8);
        }
        rend->iOverrideColor    = col;
        rend->iUseOverrideColor = 1;
    }

    call_guest_fn(cpu, 0x10000970u, self_addr, rend_addr, 0, 0);
    return true;
}

bool decomp_worldanim_update(Cpu *cpu) {
    uint32_t self_addr  = cpu->r[0];
    uint32_t arena_addr = cpu->r[1];
    CWorldAnimEffect *fx = GUEST_PTR(CWorldAnimEffect, self_addr);

    if (!fx->iActive) return true;

    if (fx->iLoop == 0) {
        int32_t nframes = fx->base.iMesh ? GUEST_PTR(const CAnimMeshData, fx->base.iMesh)->iNumFrames : 0;
        if (nframes == fx->base.iCurFrame + 1) {
            fx->iActive = 0;
        }
    }

    uint32_t mx_va = call_guest_fn(cpu, 0x10045490u, arena_addr, (uint32_t)fx->iSurfacePos.x, 0, 0);
    fx->iWorldMatrix = *GUEST_PTR(const TMatrix4x4, mx_va);
    call_guest_fn(cpu, 0x100459CCu, arena_addr, self_addr + 0x20u, (uint32_t)fx->iSurfacePos.z, 0);
    fx->iWorldMatrix.m[1][1] = (fx->iSurfacePos.y <= 0) ? -FX_ONE : FX_ONE;
    animmesh_inst_advance(&fx->base);
    return true;
}

/* =========================================================================
 * 5. Inline VTable Accessors (0x10095464..0x10095494)
 * ========================================================================= */
bool decomp_tilefx_get_tile(Cpu *cpu)     { cpu->r[0] = mem_r32(cpu->r[0]); return true; }
bool decomp_powerpath_get_tag(Cpu *cpu)   { cpu->r[0] = 0; return true; }
bool decomp_spawner_get_tag(Cpu *cpu)     { cpu->r[0] = mem_r32(cpu->r[0] + 0x30u); return true; }
bool decomp_spawner_is_clear(Cpu *cpu)    { cpu->r[0] = 1; return true; }
bool decomp_tilefx_noop_1(Cpu *cpu)       { (void)cpu; return true; }
bool decomp_spawner_set_type(Cpu *cpu)    { mem_w32(cpu->r[0] + 0x10u, cpu->r[1]); return true; }
bool decomp_tilefx_noop_2(Cpu *cpu)       { (void)cpu; return true; }
bool decomp_spawner_set_tag(Cpu *cpu)     { mem_w32(cpu->r[0] + 0x30u, cpu->r[1]); return true; }
