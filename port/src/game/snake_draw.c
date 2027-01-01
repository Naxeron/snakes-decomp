/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Snake Rendering & Attachments:
 *   - CSnakeAttachBase (0x10005688..0x10005B50, 3 funcs)
 *   - CSnakeCubeFX     (0x10005B54..0x100064AC, 4 funcs)
 *   - CSnakeCompass    (0x100064B0..0x10006DD4, 4 funcs)
 *   - CSnakeOrbitFX    (0x10006DD8..0x10007794, 8 funcs)
 *   - CSnake rendering & world-pose queries (0x10086B24..0x10089A2C, 8 funcs)
 */
#include "snake.h"
#include "math3d.h"
#include "camera3d.h"
#include "mesh3d.h"
#include "arena.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/interp.h"

#include <math.h>
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= RODATA Tables ================= */

/* 0x10095D80: 60 (sin, cos) pairs in Q20.12 for CSnakeOrbitFX */
static const int32_t kOrbitSinCos[60][2] = {
    {     0,  4096 }, {   428,  4073 }, {   851,  4006 }, {  1265,  3895 },
    {  1665,  3741 }, {  2048,  3547 }, {  2407,  3313 }, {  2740,  3043 },
    {  3043,  2740 }, {  3313,  2407 }, {  3547,  2048 }, {  3741,  1665 },
    {  3895,  1265 }, {  4006,   851 }, {  4073,   428 }, {  4096,     0 },
    {  4073,  -429 }, {  4006,  -852 }, {  3895, -1266 }, {  3741, -1666 },
    {  3547, -2048 }, {  3313, -2408 }, {  3043, -2741 }, {  2740, -3044 },
    {  2407, -3314 }, {  2048, -3548 }, {  1665, -3742 }, {  1265, -3896 },
    {   851, -4007 }, {   428, -4074 }, {     0, -4096 }, {  -429, -4074 },
    {  -852, -4007 }, { -1266, -3896 }, { -1666, -3742 }, { -2048, -3548 },
    { -2408, -3314 }, { -2741, -3044 }, { -3044, -2741 }, { -3314, -2408 },
    { -3548, -2048 }, { -3742, -1666 }, { -3896, -1266 }, { -4007,  -852 },
    { -4074,  -429 }, { -4096,    -1 }, { -4074,   428 }, { -4007,   851 },
    { -3896,  1265 }, { -3742,  1665 }, { -3548,  2048 }, { -3314,  2407 },
    { -3044,  2740 }, { -2741,  3043 }, { -2408,  3313 }, { -2048,  3547 },
    { -1666,  3741 }, { -1266,  3895 }, {  -852,  4006 }, {  -429,  4073 }
};

/* 0x10095F60: 60 orbit angle steps (0..4027) */
static const int32_t kOrbitAngles[60] = {
       0,   68,  136,  204,  273,  341,  409,  477,  546,  614,
     682,  750,  819,  887,  955, 1024, 1092, 1160, 1228, 1297,
    1365, 1433, 1501, 1570, 1638, 1706, 1774, 1843, 1911, 1979,
    2048, 2116, 2184, 2252, 2321, 2389, 2457, 2525, 2594, 2662,
    2730, 2798, 2867, 2935, 3003, 3072, 3140, 3208, 3276, 3345,
    3413, 3481, 3549, 3618, 3686, 3754, 3822, 3891, 3959, 4027
};

/* 0x10096050: 32 spline path entries (x=col5, y=col0, z=col6) for CSnakeCubeFX */
static const int32_t kCubeOrbitPath[32][3] = {
    {     0,  4096,  4096 }, {   799,  4017,  4017 }, {  1567,  3784,  3784 }, {  2275,  3405,  3405 },
    {  2896,  2896,  2896 }, {  3405,  2275,  2275 }, {  3784,  1567,  1567 }, {  4017,   799,   799 },
    {  4096,     0,     0 }, {  4017,  -799,  -799 }, {  3784, -1567, -1567 }, {  3405, -2275, -2275 },
    {  2896, -2896, -2896 }, {  2275, -3405, -3405 }, {  1567, -3784, -3784 }, {   799, -4017, -4017 },
    {     0, -4096, -4096 }, {  -799, -4017, -4017 }, { -1567, -3784, -3784 }, { -2275, -3405, -3405 },
    { -2896, -2896, -2896 }, { -3405, -2275, -2275 }, { -3784, -1567, -1567 }, { -4017,  -799,  -799 },
    { -4096,     0,     0 }, { -4017,   799,   799 }, { -3784,  1567,  1567 }, { -3405,  2275,  2275 },
    { -2896,  2896,  2896 }, { -2275,  3405,  3405 }, { -1567,  3784,  3784 }, {  -799,  4017,  4017 }
};

/* CSnake::DrawTileGlows index & color tables (0x10099EFC, 0x10099F1C, 0x10099F4C) */
static const uint32_t kSqTileOutline[8]   = { 0, 1, 1, 2, 2, 3, 3, 0 };
static const uint32_t kHexTileOutline[12] = { 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 0 };
static const uint32_t kGlowFadeColors[5]  = { 0xFFFFu, 0xFAAAu, 0xF888u, 0xF666u, 0xF444u };

/* CSnake::DrawMesh wireframe & body strip tables (0x10099F60..0x1009A018) */
static const uint32_t kBodyEdgeA[4]    = { 2, 3, 3, 4 };
static const uint32_t kBodyEdgeB[4]    = { 2, 7, 4, 9 };
static const uint32_t kHeadEdgeIdx[8]  = { 2, 7, 7, 10, 4, 9, 9, 10 };
static const uint32_t kTailEdgeIdx[4]  = { 2, 5, 4, 5 };
static const uint32_t kBodySegIdx[30]  = {
    0, 5, 1,  5, 6, 1,  1, 6, 2,  6, 7, 2,  7, 3, 2,
    7, 8, 3,  8, 4, 3,  4, 8, 9,  4, 9, 0,  9, 5, 0
};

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

static inline float u32_as_f32(uint32_t u) {
    float f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static inline void vec4_set(TVector4 *v, TFixed x, TFixed y, TFixed z) {
    v->x = x; v->y = y; v->z = z; v->w = FX_ONE;
}

static inline void mat4_set_identity(TMatrix4x4 *m) {
    memset(m, 0, sizeof(*m));
    m->m[0][0] = FX_ONE;
    m->m[1][1] = FX_ONE;
    m->m[2][2] = FX_ONE;
    m->m[3][3] = FX_ONE;
}

static inline uint32_t pack_rgb444(TFixed r, TFixed g, TFixed b) {
    return (((uint32_t)(r >> 4) & 0xF00u) |
            ((uint32_t)(g >> 8) & 0x0F0u) |
            ((uint32_t)(b >> 12) & 0x00Fu));
}

static inline bool vec3_eq(const TVector4 *a, const TVector4 *b) {
    return a->x == b->x && a->y == b->y && a->z == b->z;
}

/* ================= CSnakeAttachBase (0x10005688..0x10005B50) ================= */

static void attachbase_ctor(CSnakeAttachBase *b, uint32_t snake_va) {
    b->vtable = VTABLE_CSNAKEATTACHBASE;
    b->iSnake = snake_va;
    memset(&b->iWorldMatrix, 0, sizeof(b->iWorldMatrix));
    b->iHeadYaw = 0;
}

static void attachbase_update(CSnakeAttachBase *b) {
    CSnake *s = GUEST_PTR(CSnake, b->iSnake);
    CArena *a = GUEST_PTR(CArena, s->iArena);

    TMatrix4x4 m_scale, m_roty, m_rotx, m_tmp, m_trans, m_prod;
    memset(&m_scale, 0, sizeof(m_scale));
    mat4_set_scale(&m_scale, 0x1400);
    memset(&m_roty, 0, sizeof(m_roty));
    memset(&m_rotx, 0, sizeof(m_rotx));
    mat4_set_identity(&m_tmp);
    mat4_set_identity(&m_trans);

    TVector4 pos, rot;
    if (!(g_interp_subframe && interp_get_snake_cam_target(s, &pos))) {
        pos = s->iCamTargetPos;
    }
    if (!(g_interp_subframe && interp_get_snake_head(s, NULL, &rot))) {
        vec4_set(&rot,
                 fx_mul(s->iDeltaNode.iRot.x, s->iSubFrac) + s->iHeadNode.iRot.x,
                 fx_mul(s->iDeltaNode.iRot.y, s->iSubFrac) + s->iHeadNode.iRot.y,
                 fx_mul(s->iDeltaNode.iRot.z, s->iSubFrac) + s->iHeadNode.iRot.z);
    }

    mat4_set_rotate_y(&m_roty, -rot.y);
    mat4_set_rotate_x(&m_rotx, -rot.x);
    mat4_mul(&m_prod, &m_rotx, &m_roty);
    m_tmp = m_prod;
    mat4_mul(&m_prod, &m_scale, &m_tmp);
    m_tmp = m_prod;

    const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                         arena_get_curve_matrix_x(a, s->iArena, pos.x));
    mat4_mul(&m_prod, &m_tmp, curveX);
    TMatrix4x4 m_step = m_prod;

    arena_set_curve_matrix_z(a, &m_trans, pos.z);
    m_trans.m[1][3] = pos.y >> 1;
    mat4_mul(&m_prod, &m_step, &m_trans);
    b->iWorldMatrix = m_prod;

    b->iHeadYaw = rot.y;
}

/* 0x10005688: CSnakeAttachBase::CSnakeAttachBase */
bool decomp_attachbase_ctor(Cpu *cpu) {
    attachbase_ctor(GUEST_PTR(CSnakeAttachBase, cpu->r[0]), cpu->r[1]);
    return true;
}

/* 0x100056EC: CSnakeAttachBase::~CSnakeAttachBase */
bool decomp_attachbase_dtor(Cpu *cpu) {
    GUEST_PTR(CSnakeAttachBase, cpu->r[0])->vtable = VTABLE_CSNAKEATTACHBASE;
    if (cpu->r[1] & 1u) guest_free(cpu->r[0]);
    return true;
}

/* 0x10005704: CSnakeAttachBase::Update */
bool decomp_attachbase_update(Cpu *cpu) {
    attachbase_update(GUEST_PTR(CSnakeAttachBase, cpu->r[0]));
    return true;
}

/* ================= CSnakeCubeFX (0x10005B54..0x100064AC) ================= */

/* 0x10005B54: CSnakeCubeFX::CSnakeCubeFX */
bool decomp_cubefx_ctor(Cpu *cpu) {
    uint32_t fx_va = cpu->r[0];
    CSnakeCubeFX *fx = GUEST_PTR(CSnakeCubeFX, fx_va);
    attachbase_ctor(&fx->base, cpu->r[1]);
    fx->base.vtable = VTABLE_CSNAKECUBEFX;

    for (int i = 0; i < 8; i++) vec4_set(&fx->iCubeVerts[i], 0, 0, 0);
    for (int i = 0; i < 32; i++) vec4_set(&fx->iTrailVerts[i], 0, 0, 0);
    for (int i = 0; i < 32; i++) vec4_set(&fx->iOrbitPath[i], 0, 0, 0);

    fx->iField5C4 = 0;
    fx->iOrbitYaw = 0;
    fx->iField5CC = 0;
    fx->iField5D0 = FX_ONE;
    fx->iField5D4 = 0;
    fx->iCubeSpin = 0;
    fx->iField5DC = 0;
    fx->iField5E0 = FX_ONE;

    for (int i = 0; i < 32; i++) {
        vec4_set(&fx->iOrbitPath[i],
                 kCubeOrbitPath[i][0], kCubeOrbitPath[i][1], kCubeOrbitPath[i][2]);
        fx->iTrailIdx[i * 2]     = (uint32_t)i;
        fx->iTrailIdx[i * 2 + 1] = (uint32_t)((i + 1) & 31);
    }

    vec4_set(&fx->iCubeVerts[0],  FX_ONE,  FX_ONE,  FX_ONE);
    vec4_set(&fx->iCubeVerts[1],  FX_ONE,  FX_ONE, -FX_ONE);
    vec4_set(&fx->iCubeVerts[2], -FX_ONE,  FX_ONE, -FX_ONE);
    vec4_set(&fx->iCubeVerts[3], -FX_ONE,  FX_ONE,  FX_ONE);
    vec4_set(&fx->iCubeVerts[4],  FX_ONE, -FX_ONE,  FX_ONE);
    vec4_set(&fx->iCubeVerts[5],  FX_ONE, -FX_ONE, -FX_ONE);
    vec4_set(&fx->iCubeVerts[6], -FX_ONE, -FX_ONE, -FX_ONE);
    vec4_set(&fx->iCubeVerts[7], -FX_ONE, -FX_ONE,  FX_ONE);

    static const uint32_t kCubeTris[36] = {
        0, 1, 2,  2, 3, 0,  1, 0, 4,  4, 5, 1,
        0, 3, 7,  7, 4, 0,  7, 3, 2,  7, 2, 6,
        2, 1, 5,  5, 6, 2,  4, 7, 6,  6, 5, 4
    };
    static const uint32_t kCubeEdges[24] = {
        0, 1, 1, 2, 2, 3, 3, 0, 0, 4, 1, 5,
        2, 6, 3, 7, 4, 5, 5, 6, 6, 7, 7, 4
    };
    memcpy(fx->iCubeTris, kCubeTris, sizeof(kCubeTris));
    memcpy(fx->iCubeEdges, kCubeEdges, sizeof(kCubeEdges));
    cpu->r[0] = fx_va;
    return true;
}

/* 0x10005F10: CSnakeCubeFX::~CSnakeCubeFX */
bool decomp_cubefx_dtor(Cpu *cpu) {
    GUEST_PTR(CSnakeCubeFX, cpu->r[0])->base.vtable = VTABLE_CSNAKECUBEFX;
    return decomp_attachbase_dtor(cpu);
}

/* 0x10005F84: CSnakeCubeFX::Draw */
bool decomp_cubefx_draw(Cpu *cpu) {
    uint32_t fx_va = cpu->r[0];
    uint32_t rend_va = cpu->r[1];
    CSnakeCubeFX *fx = GUEST_PTR(CSnakeCubeFX, fx_va);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);

    TMeshDesc desc;
    desc.iMode = 0x121;
    desc.iVerts = fx_va + 0x1C0u;
    desc.iNumVerts = 9;
    desc.iIndices = fx_va + 0x5E4u;
    desc.iNumIndices = 16;
    desc.iMaterial = 0;

    r->iOverrideColor = 0x0FFFu;
    r->iUseOverrideColor = 1;

    TMatrix4x4 m_orbit, m_trans, m_scale, m_prod;
    memset(&m_orbit, 0, sizeof(m_orbit));
    memset(&m_trans, 0, sizeof(m_trans));
    memset(&m_scale, 0, sizeof(m_scale));

    mat4_set_rotate_y(&m_orbit, fx->iOrbitYaw);
    mat4_mul(&m_prod, &m_orbit, &fx->base.iWorldMatrix);
    r->iModelMatrix = m_prod;
    rend_draw_mesh_desc(r, rend_va, &desc);

    TVector4 cube_pos;
    vec4_set(&cube_pos, 0, 0, 0);
    mat4_mul_vec4(&m_orbit, &cube_pos, &fx->iTrailVerts[8]);

    mat4_set_identity(&m_trans);
    mat4_set_translate(&m_trans, cube_pos.x, cube_pos.y, cube_pos.z);
    mat4_set_scale(&m_scale, 0x200);

    TMatrix4x4 rx1, rx2, rx3, m_tmp1, m_tmp2;
    memset(&rx1, 0, sizeof(rx1));
    memset(&rx2, 0, sizeof(rx2));
    memset(&rx3, 0, sizeof(rx3));
    mat4_set_rotate_x(&rx1, fx->iCubeSpin);
    mat4_set_rotate_x(&rx2, fx->iCubeSpin);
    mat4_set_rotate_x(&rx3, fx->iCubeSpin);

    mat4_mul(&m_tmp1, &rx1, &rx3);
    mat4_mul(&m_tmp2, &m_tmp1, &rx2);
    rx1 = m_tmp2;
    mat4_mul(&m_tmp1, &rx1, &m_scale);
    m_scale = m_tmp1;
    mat4_mul(&m_tmp1, &m_scale, &m_orbit);
    mat4_mul(&m_tmp2, &m_tmp1, &m_trans);
    mat4_mul(&m_prod, &m_tmp2, &fx->base.iWorldMatrix);
    r->iModelMatrix = m_prod;

    r->iWindingMode = 2;
    rend_transform_vertices(r, fx->iCubeVerts, 8);
    r->iOverrideColor = 0x000Fu;
    r->iUseOverrideColor = 1;

    desc.iMode = 0x31;
    desc.iVerts = 0;
    desc.iNumVerts = 8;
    desc.iIndices = fx_va + 0x0D0u;
    desc.iNumIndices = 36;
    rend_draw_mesh_desc(r, rend_va, &desc);

    rend_set_z_bias(r, 0x33);
    r->iOverrideColor = 0x0FFFu;
    r->iUseOverrideColor = 1;

    desc.iMode = 0x121;
    desc.iVerts = 0;
    desc.iNumVerts = 8;
    desc.iIndices = fx_va + 0x160u;
    desc.iNumIndices = 24;
    rend_draw_mesh_desc(r, rend_va, &desc);

    rend_set_z_bias(r, 0);
    rend_end_vertices(r);
    return true;
}

/* 0x10006444: CSnakeCubeFX::Update */
bool decomp_cubefx_update(Cpu *cpu) {
    CSnakeCubeFX *fx = GUEST_PTR(CSnakeCubeFX, cpu->r[0]);
    attachbase_update(&fx->base);
    fx->iCubeSpin += 0x200;
    for (int i = 0; i <= 8; i++) {
        fx->iTrailVerts[i] = fx->iOrbitPath[(fx->iTrailHead + i) & 31];
    }
    fx->iTrailHead = (fx->iTrailHead + 1) & 31;
    return true;
}

/* ================= CSnakeCompass (0x100064B0..0x10006DD4) ================= */

/* 0x100064B0: CSnakeCompass::CSnakeCompass */
bool decomp_compass_ctor(Cpu *cpu) {
    uint32_t c_va = cpu->r[0];
    CSnakeCompass *c = GUEST_PTR(CSnakeCompass, c_va);
    attachbase_ctor(&c->base, cpu->r[1]);
    c->base.vtable = VTABLE_CSNAKECOMPASS;

    c->iSpinAngle = 0;
    c->iSweepAngle = 0;
    for (int i = 0; i < 4; i++) {
        vec4_set(&c->iDirVecs[i], 0, 0, 0);
        c->iDirFlags[i] = 0;
    }

    static const uint32_t kLineIdx[6] = { 0, 1, 0, 2, 0, 3 };
    memcpy(c->iLineIdx, kLineIdx, sizeof(kLineIdx));

    vec4_set(&c->iDirVecs[0], 0,       0, 0);
    vec4_set(&c->iDirVecs[1], 0,       0, FX_ONE);
    vec4_set(&c->iDirVecs[2], -FX_ONE, 0, 0);
    vec4_set(&c->iDirVecs[3], FX_ONE,  0, 0);

    vec4_set(&c->iArrowVerts[0],  0,       0,      0xC00);
    vec4_set(&c->iArrowVerts[1],  0x800,   0,      0);
    vec4_set(&c->iArrowVerts[2], -0x800,   0,      0);
    vec4_set(&c->iArrowVerts[3],  0,       0x800,  0);
    vec4_set(&c->iArrowVerts[4],  0,      -0x800,  0);

    static const uint32_t kArrowTris[6]   = { 0, 1, 2, 0, 3, 4 };
    static const uint32_t kArrowEdges[12] = { 0, 1, 0, 2, 0, 3, 0, 4, 1, 2, 3, 4 };
    memcpy(c->iArrowTris, kArrowTris, sizeof(kArrowTris));
    memcpy(c->iArrowEdges, kArrowEdges, sizeof(kArrowEdges));

    c->iSpinAngle = 0;
    c->iSweepAngle = 0;
    c->iSweepDir = 1;
    cpu->r[0] = c_va;
    return true;
}

/* 0x100067AC: CSnakeCompass::~CSnakeCompass */
bool decomp_compass_dtor(Cpu *cpu) {
    GUEST_PTR(CSnakeCompass, cpu->r[0])->base.vtable = VTABLE_CSNAKECOMPASS;
    return decomp_attachbase_dtor(cpu);
}

/* 0x100067FC: CSnakeCompass::Draw */
bool decomp_compass_draw(Cpu *cpu) {
    CSnakeCompass *c = GUEST_PTR(CSnakeCompass, cpu->r[0]);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[1]);

    TMatrix4x4 m_scale, m_roty, m_rotz, m_tmp1, m_tmp2, m_prod;
    memset(&m_scale, 0, sizeof(m_scale));
    memset(&m_roty, 0, sizeof(m_roty));
    memset(&m_rotz, 0, sizeof(m_rotz));

    r->iWindingMode = 0;
    mat4_set_rotate_z(&m_rotz, c->iSpinAngle);
    mat4_set_scale(&m_scale, c->iLockedOn ? 0x1200 : 0xC00);
    mat4_mul(&m_prod, &m_rotz, &m_scale);
    m_rotz = m_prod;

    mat4_set_translate(&m_scale, 0, 0, 0x1800);
    mat4_set_rotate_y(&m_roty, c->iSweepAngle);
    mat4_mul(&m_tmp1, &m_rotz, &m_scale);
    mat4_mul(&m_tmp2, &m_tmp1, &m_roty);
    mat4_mul(&m_prod, &m_tmp2, &c->base.iWorldMatrix);
    r->iModelMatrix = m_prod;

    r->iSaveWorldVerts = 1;
    rend_set_z_bias(r, 0);
    rend_transform_vertices(r, c->iArrowVerts, 5);

    r->iOverrideColor = c->iLockedOn ? 0x0F00u : 0x0777u;
    r->iUseOverrideColor = 1;
    rend_draw_indexed(r, 0x31, NULL, 0, c->iArrowTris, 6, NULL, true);

    r->iSaveWorldVerts = 0;
    rend_set_z_bias(r, 100);
    r->iOverrideColor = c->iLockedOn ? 0x0F00u : 0x0FFFu;
    r->iUseOverrideColor = 1;
    rend_draw_indexed(r, 0x121, NULL, 5, c->iArrowEdges, 12, NULL, true);

    rend_end_vertices(r);
    return true;
}

/* 0x10006ACC: CSnakeCompass::Update */
bool decomp_compass_update(Cpu *cpu) {
    CSnakeCompass *c = GUEST_PTR(CSnakeCompass, cpu->r[0]);
    uint32_t eng_va = cpu->r[1];

    attachbase_update(&c->base);

    if (c->iSweepDir == 1) {
        c->iSpinAngle = (c->iSpinAngle - 0x100) & 0xFFF;
        c->iSweepAngle += 0x80;
        if (c->iSweepAngle > 0x555) {
            c->iSweepAngle = 0x555;
            c->iSweepDir = 0;
        }
    } else {
        c->iSpinAngle = (c->iSpinAngle + 0x100) & 0xFFF;
        c->iSweepAngle -= 0x80;
        if (c->iSweepAngle < -0x555) {
            c->iSweepAngle = -0x555;
            c->iSweepDir = 1;
        }
    }

    c->iLockedOn = 0;
    CSnake *me = GUEST_PTR(CSnake, c->base.iSnake);
    CArena *arena = GUEST_PTR(CArena, mem_r32(eng_va + 0x174Cu));

    TVector4 self_delta, other_delta;
    vec4_set(&self_delta, 0, 0, 0);
    vec4_set(&other_delta, 0, 0, 0);
    arena_wrapped_delta(arena, &self_delta, &me->iCamTargetPos, &me->iCamTargetPos);

    c->iNumTargets = 0;
    int32_t num_players = (int32_t)mem_r8(eng_va + 0x183Cu);
    int32_t slot = 1;
    const float f_thresh = u32_as_f32(0x3D7AE148u) * 4096.0f;

    for (int32_t i = 0; i < num_players; i++) {
        if (i == (int32_t)me->iPlayerIdx) continue;
        c->iNumTargets += 2;
        CSnake *other = GUEST_PTR(CSnake, mem_r32(eng_va + 0x18F4u + (uint32_t)(i * 4)));
        arena_wrapped_delta(arena, &other_delta, &other->iCamTargetPos, &me->iCamTargetPos);

        TVector4 *dv = &c->iDirVecs[slot];
        vec4_set(dv,
                 other_delta.x - self_delta.x,
                 other_delta.y - self_delta.y,
                 other_delta.z - self_delta.z);

        TFixed len = math_fixed_sqrt(vec3_dot(dv, dv));
        if (len != 0)
            vec3_div_eq(dv, len);

        TFixed ang = math_acos(dv->z);
        if (dv->x > 0) ang = -ang;
        TFixed diff = math_angle_diff(c->base.iHeadYaw - c->iSweepAngle, ang);
        if (diff < 0) diff = -diff;
        if ((float)diff < f_thresh)
            c->iLockedOn = 1;
        slot++;
    }
    return true;
}

/* ================= CSnakeOrbitFX (0x10006DD8..0x10007794) ================= */

void snake_orbit_reset(CSnakeOrbitFX *fx) {
    fx->iCount = 0;
    fx->iOrbitPhase = 0;
    fx->base.iActive = 0;
}

void snake_orbit_get_pos(const CSnakeOrbitFX *fx, int32_t idx, TVector4 *out) {
    const CSnake *s = GUEST_PTR(const CSnake, fx->base.iSnake);

    TFixed yaw = fx_mul(s->iDeltaNode.iRot.y, s->iSubFrac) + s->iHeadNode.iRot.y;
    TMatrix4x4 m_roty;
    memset(&m_roty, 0, sizeof(m_roty));
    mat4_set_rotate_y(&m_roty, -yaw);

    int32_t phase = fx->iPhaseStep * idx + fx->iOrbitPhase;
    while (phase > 59) phase -= 60;

    TVector4 local;
    vec4_set(&local, kOrbitSinCos[phase][0] << 1, 0, kOrbitSinCos[phase][1] << 1);
    mat4_mul_vec4(&m_roty, out, &local);

    out->x += s->iCamTargetPos.x;
    out->y += s->iCamTargetPos.y;
    out->z += s->iCamTargetPos.z;
}

void snake_orbit_add(CSnakeOrbitFX *fx) {
    if (fx->iCount == 0) fx->iOrbitPhase = 0;
    fx->iCount++;
    if (fx->iCount > 6) fx->iCount = 6;
    fx->iPhaseStep = 60 / fx->iCount;
    fx->base.iActive = 1;
}

void snake_orbit_remove(CSnakeOrbitFX *fx) {
    fx->iCount--;
    if (fx->iCount == 0) {
        fx->base.iActive = 0;
        return;
    }
    fx->iPhaseStep = 60 / fx->iCount;
}

/* 0x10006DD8: CSnakeOrbitFX::CSnakeOrbitFX */
bool decomp_orbitfx_ctor(Cpu *cpu) {
    uint32_t fx_va = cpu->r[0];
    CSnakeOrbitFX *fx = GUEST_PTR(CSnakeOrbitFX, fx_va);
    attachbase_ctor(&fx->base, cpu->r[1]);
    fx->base.vtable = VTABLE_CSNAKEORBITFX;

    vec4_set(&fx->iPyrVerts[0], -FX_ONE,  0x800, 0);
    vec4_set(&fx->iPyrVerts[1],  FX_ONE,  0x800, 0);
    vec4_set(&fx->iPyrVerts[2],  FX_ONE, -0x800, 0);
    vec4_set(&fx->iPyrVerts[3], -FX_ONE, -0x800, 0);
    vec4_set(&fx->iPyrVerts[4],  0,       0,     0x800);

    static const uint32_t kPyrEdges[16] = {
        0, 4, 1, 4, 2, 4, 3, 4, 0, 1, 1, 2, 2, 3, 3, 0
    };
    memcpy(fx->iPyrEdges, kPyrEdges, sizeof(kPyrEdges));

    fx->iCount = 0;
    fx->iOrbitPhase = 0;
    fx->base.iActive = 0;
    cpu->r[0] = fx_va;
    return true;
}

/* 0x10006F88: CSnakeOrbitFX::Reset */
bool decomp_orbitfx_reset(Cpu *cpu) {
    snake_orbit_reset(GUEST_PTR(CSnakeOrbitFX, cpu->r[0]));
    return true;
}

/* 0x10006F9C: CSnakeOrbitFX::~CSnakeOrbitFX */
bool decomp_orbitfx_dtor(Cpu *cpu) {
    GUEST_PTR(CSnakeOrbitFX, cpu->r[0])->base.vtable = VTABLE_CSNAKEORBITFX;
    return decomp_attachbase_dtor(cpu);
}

/* 0x10006FCC: CSnakeOrbitFX::Draw */
bool decomp_orbitfx_draw(Cpu *cpu) {
    CSnakeOrbitFX *fx = GUEST_PTR(CSnakeOrbitFX, cpu->r[0]);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[1]);
    if (!fx->base.iActive) return true;

    r->iOverrideColor = 0x0FFFu;
    r->iUseOverrideColor = 1;
    r->iFogEnabled = 0;
    r->iSaveWorldVerts = 0;

    TMatrix4x4 m_trans, m_scale, m_rotx, m_roty, m_rot, m_tmp1, m_tmp2, m_prod;
    mat4_set_identity(&m_trans);
    mat4_set_identity(&m_scale);
    mat4_set_identity(&m_rotx);
    mat4_set_identity(&m_roty);
    mat4_set_identity(&m_rot);
    mat4_set_scale(&m_scale, 0x800);

    float phase_f = 0.0f;
    bool smooth_orbit = (g_interp_subframe && interp_get_orbit_phase(fx, &phase_f));
    int32_t phase = fx->iOrbitPhase;
    for (int32_t i = 0; i < fx->iCount; i++) {
        TFixed ox, oz, yaw, pitch;
        if (smooth_orbit) {
            double rad = (double)phase_f * (6.2831853071795864769 / 60.0);
            ox  = (TFixed)llround(sin(rad) * 4096.0);
            oz  = (TFixed)llround(cos(rad) * 4096.0);
            yaw = (TFixed)llround((double)phase_f * (4096.0 / 60.0));
            pitch = (phase_f > 30.0f) ? (TFixed)llround((double)(60.0f - phase_f) * (4096.0 / 60.0)) : yaw;
        } else {
            ox = kOrbitSinCos[phase][0];
            oz = kOrbitSinCos[phase][1];
            yaw = kOrbitAngles[phase];
            pitch = (phase > 29) ? kOrbitAngles[60 - phase] : yaw;
        }

        mat4_set_rotate_y(&m_roty, yaw);
        mat4_set_rotate_x(&m_rotx, pitch);
        mat4_mul(&m_rot, &m_rotx, &m_roty);

        mat4_set_translate(&m_trans, ox << 1, 0x800, oz << 1);
        mat4_mul(&m_tmp1, &m_scale, &m_rot);
        mat4_mul(&m_tmp2, &m_tmp1, &m_trans);
        mat4_mul(&m_prod, &m_tmp2, &fx->base.iWorldMatrix);
        r->iModelMatrix = m_prod;

        rend_draw_indexed(r, 0x121, fx->iPyrVerts, 5, fx->iPyrEdges, 16, NULL, true);

        if (smooth_orbit) {
            phase_f += (float)fx->iPhaseStep;
            if (phase_f >= 60.0f) phase_f -= 60.0f;
        } else {
            phase += fx->iPhaseStep;
            if (phase > 59) phase -= 60;
        }
    }
    return true;
}

/* 0x10007380: CSnakeOrbitFX::Update */
bool decomp_orbitfx_update(Cpu *cpu) {
    CSnakeOrbitFX *fx = GUEST_PTR(CSnakeOrbitFX, cpu->r[0]);
    if (!fx->base.iActive) return true;

    attachbase_update(&fx->base);
    fx->iOrbitPhase += fx->iCount;
    if (fx->iOrbitPhase > 59) fx->iOrbitPhase -= 60;
    return true;
}

/* 0x10007514: CSnakeOrbitFX::GetOrbPos */
bool decomp_orbitfx_get_pos(Cpu *cpu) {
    snake_orbit_get_pos(GUEST_PTR(CSnakeOrbitFX, cpu->r[0]),
                        (int32_t)cpu->r[1],
                        GUEST_PTR(TVector4, cpu->r[2]));
    return true;
}

/* 0x10007714: CSnakeOrbitFX::AddOrb */
bool decomp_orbitfx_add(Cpu *cpu) {
    snake_orbit_add(GUEST_PTR(CSnakeOrbitFX, cpu->r[0]));
    return true;
}

/* 0x10007760: CSnakeOrbitFX::RemoveOrb */
bool decomp_orbitfx_remove(Cpu *cpu) {
    snake_orbit_remove(GUEST_PTR(CSnakeOrbitFX, cpu->r[0]));
    return true;
}

/* ================= CSnake Draw & World Pose Queries (0x10086B24..0x10089A2C) ================= */

/* 0x10086B24: CSnake::DrawTileGlows */
static void snake_draw_tile_glows(CSnake *s, CRenderer3D *r) {
    CArena *a = GUEST_PTR(CArena, s->iArena);
    const TSnakeNode *ring = GUEST_PTR(const TSnakeNode, s->iRingBuf);

    TVector4 tile_grid = s->iTargetNode.iGridPos;
    if (g_interp_subframe) {
        interp_get_snake_glow_tile(s, &tile_grid);
    }
    TVector4 tile_world;
    vec4_set(&tile_world, 0, 0, 0);

    TMatrix4x4 m_trans;
    memset(&m_trans, 0, sizeof(m_trans));
    r->iFogEnabled = 0;

    int32_t glow_idx = 0;
    int32_t seg = 0;

    while (seg < s->iLength) {
        r->iOverrideColor = kGlowFadeColors[glow_idx];
        r->iUseOverrideColor = 1;

        mat4_set_identity(&m_trans);
        arena_grid_to_world(a, &tile_world, &tile_grid);
        arena_set_curve_matrix_z(a, &m_trans, tile_world.z);
        m_trans.m[1][3] = (tile_grid.y == FX_ONE) ? 0x200 : -0x200;

        const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                             arena_get_curve_matrix_x(a, s->iArena, tile_world.x));
        mat4_mul(&r->iModelMatrix, curveX, &m_trans);

        if (a->iGridType == 3) {
            rend_draw_indexed(r, 0x121, s->iHexTileVerts, 6, kHexTileOutline, 12, NULL, true);
        } else {
            rend_draw_indexed(r, 0x121, s->iSqTileVerts, 4, kSqTileOutline, 8, NULL, true);
        }

        glow_idx++;
        while (seg < s->iLength) {
            int32_t idx = (s->iRingHead - seg) & 0x3F;
            if (!vec3_eq(&ring[idx].iGridPos, &tile_grid)) {
                tile_grid = ring[idx].iGridPos;
                break;
            }
            seg++;
        }
        if (glow_idx > 4) break;
    }
}

bool decomp_snake_draw_tile_glows(Cpu *cpu) {
    snake_draw_tile_glows(GUEST_PTR(CSnake, cpu->r[0]), GUEST_PTR(CRenderer3D, cpu->r[1]));
    return true;
}

/* Helper for building a snake segment transform matrix */
static void snake_build_seg_matrix(CArena *a, uint32_t arena_va,
                                   const TVector4 *pos, const TVector4 *rot,
                                   TFixed scale, bool rotx_is_roty_quirk,
                                   TMatrix4x4 *out) {
    TMatrix4x4 m_scale, m_roty, m_rotx, m_tmp, m_trans, m_prod;
    memset(&m_scale, 0, sizeof(m_scale));
    memset(&m_roty, 0, sizeof(m_roty));
    memset(&m_rotx, 0, sizeof(m_rotx));
    mat4_set_identity(&m_tmp);
    mat4_set_identity(&m_trans);

    mat4_set_scale(&m_scale, scale);
    mat4_set_rotate_y(&m_roty, -rot->y);
    if (rotx_is_roty_quirk)
        mat4_set_rotate_y(&m_rotx, -rot->x);
    else
        mat4_set_rotate_x(&m_rotx, -rot->x);

    mat4_mul(&m_prod, &m_rotx, &m_roty);
    m_tmp = m_prod;
    mat4_mul(&m_prod, &m_scale, &m_tmp);
    m_tmp = m_prod;

    m_trans.m[0][3] = 0;
    m_trans.m[1][3] = pos->y;
    arena_set_curve_matrix_z(a, &m_trans, pos->z);

    mat4_mul(&m_prod, &m_tmp, &m_trans);
    m_tmp = m_prod;

    const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                         arena_get_curve_matrix_x(a, arena_va, pos->x));
    mat4_mul(out, &m_tmp, curveX);
}

/* 0x10086E00: CSnake::DrawMesh */
static void snake_draw_mesh(CSnake *s, CRenderer3D *r) {
    CArena *a = GUEST_PTR(CArena, s->iArena);
    const TSnakeNode *ring = GUEST_PTR(const TSnakeNode, s->iRingBuf);

    uint32_t wire_col = 0x0FFFu;
    uint32_t body_col1 = 0;
    uint32_t body_col2 = 0;

    if (s->iGhostMode) {
        body_col1 = 0;
        body_col2 = 0;
        wire_col = 0x0888u;
    } else if (snake_has_powerup(s, 0x16000)) {
        uint32_t col = s->iSnakeColor;
        TFixed br = (TFixed)((col & 0xF00u) << 4);
        TFixed bg = (TFixed)((col & 0x0F0u) << 8);
        TFixed bb = (TFixed)((col & 0x00Fu) << 12);
        TFixed t = s->iFlashPhase;
        TFixed inv_t = FX_ONE - t;
        TFixed cr = fx_mul(0xF000, t) + fx_mul(br, inv_t);
        TFixed cg = fx_mul(0xF000, t) + fx_mul(bg, inv_t);
        TFixed cb = fx_mul(0xF000, t) + fx_mul(bb, inv_t);
        body_col1 = pack_rgb444(cr, cg, cb);
        body_col2 = pack_rgb444(fx_mul(cr, 0xC00), fx_mul(cg, 0xC00), fx_mul(cb, 0xC00));
    } else if (s->iLength <= 4 || s->iDamageFlash != 0) {
        uint32_t col = s->iSnakeColor;
        TFixed br = (TFixed)((col & 0xF00u) << 4);
        TFixed bg = (TFixed)((col & 0x0F0u) << 8);
        TFixed bb = (TFixed)((col & 0x00Fu) << 12);
        TFixed dr = fx_mul(br, 0x400);
        TFixed dg = fx_mul(bg, 0x400);
        TFixed db = fx_mul(bb, 0x400);
        TFixed t = s->iFlashPhase;
        TFixed inv_t = FX_ONE - t;
        TFixed cr = fx_mul(br, t) + fx_mul(dr, inv_t);
        TFixed cg = fx_mul(bg, t) + fx_mul(dg, inv_t);
        TFixed cb = fx_mul(bb, t) + fx_mul(db, inv_t);
        body_col1 = pack_rgb444(cr, cg, cb);
        body_col2 = pack_rgb444(fx_mul(cr, 0xC00), fx_mul(cg, 0xC00), fx_mul(cb, 0xC00));
    } else {
        uint32_t col = s->iSnakeColor;
        TFixed br = (TFixed)((col & 0xF00u) << 4);
        TFixed bg = (TFixed)((col & 0x0F0u) << 8);
        TFixed bb = (TFixed)((col & 0x00Fu) << 12);
        body_col1 = (((uint32_t)br >> 4) | ((uint32_t)bg >> 8) | ((uint32_t)bb >> 12));
        body_col2 = pack_rgb444(fx_mul(br, 0xC00), fx_mul(bg, 0xC00), fx_mul(bb, 0xC00));
    }

    r->iOverrideColor = wire_col;
    r->iUseOverrideColor = 1;

    /* Head position & rotation */
    TVector4 pos, rot;
    if (!(g_interp_subframe && interp_get_snake_head(s, &pos, &rot))) {
        vec4_set(&pos,
                 fx_mul(s->iDeltaNode.iWorldPos.x, s->iSubFrac) + s->iHeadNode.iWorldPos.x,
                 fx_mul(s->iDeltaNode.iWorldPos.y, s->iSubFrac) + s->iHeadNode.iWorldPos.y,
                 fx_mul(s->iDeltaNode.iWorldPos.z, s->iSubFrac) + s->iHeadNode.iWorldPos.z);
        vec4_set(&rot,
                 fx_mul(s->iDeltaNode.iRot.x, s->iSubFrac) + s->iHeadNode.iRot.x,
                 fx_mul(s->iDeltaNode.iRot.y, s->iSubFrac) + s->iHeadNode.iRot.y,
                 fx_mul(s->iDeltaNode.iRot.z, s->iSubFrac) + s->iHeadNode.iRot.z);
    }

    snake_build_seg_matrix(a, s->iArena, &pos, &rot, 0x400, false, &r->iModelMatrix);

    /* Draw head mesh + wireframe edges */
    r->iSaveWorldVerts = 1;
    r->iWindingMode = 2;
    r->iOverrideColor = body_col1;
    r->iUseOverrideColor = 1;
    rend_set_z_bias(r, 10);
    rend_transform_vertices(r, s->iHeadVerts, 15);
    rend_draw_indexed(r, 0x31, NULL, 15, s->iHeadIndices, 60, NULL, true);

    rend_set_z_bias(r, 0x200);
    r->iOverrideColor = wire_col;
    r->iUseOverrideColor = 1;
    rend_draw_indexed(r, 0x121, NULL, 15, kHeadEdgeIdx, 8, NULL, true);
    rend_end_vertices(r);

    /* Seed body tube front ring [0..4] from head matrix */
    TVector4 ring_verts[10];
    for (int i = 0; i < 10; i++) vec4_set(&ring_verts[i], 0, 0, 0);
    for (int i = 0; i < 5; i++)
        mat4_mul_vec4(&r->iModelMatrix, &ring_verts[i], &s->iCrossSec[i]);

    TMatrix4x4 last_mat = r->iModelMatrix;
    mat4_set_identity(&r->iModelMatrix);
    r->iOverrideColor = body_col1;
    r->iUseOverrideColor = 1;

    uint32_t seg_col = body_col1;
    for (int32_t i = 2; i < s->iLength - 1; i++) {
        if (i & 1) continue;
        seg_col = (seg_col == body_col1) ? body_col2 : body_col1;

        int32_t idx = (s->iRingHead - i) & 0x3F;
        int32_t ring_slot = (i - 2) >> 1;
        TFixed sc = (ring[idx].iFlags & 0x400u) ? 0x666 : 0x400;
        if (!(g_interp_subframe && interp_get_snake_ring(s, ring_slot, &pos, &rot, &sc))) {
            pos = ring[idx].iWorldPos;
            rot = ring[idx].iRot;

            if (s->iGrowForever && i == s->iLength - 2) {
                pos.x += ring[idx].iPosDelta.x;
                pos.y += ring[idx].iPosDelta.y;
                pos.z += ring[idx].iPosDelta.z;
                rot.x += ring[idx].iRotDelta.x;
                rot.y += ring[idx].iRotDelta.y;
                rot.z += ring[idx].iRotDelta.z;
            } else {
                pos.x += fx_mul(ring[idx].iPosDelta.x, s->iSubFrac);
                pos.y += fx_mul(ring[idx].iPosDelta.y, s->iSubFrac);
                pos.z += fx_mul(ring[idx].iPosDelta.z, s->iSubFrac);
                rot.x += fx_mul(ring[idx].iRotDelta.x, s->iSubFrac);
                rot.y += fx_mul(ring[idx].iRotDelta.y, s->iSubFrac);
                rot.z += fx_mul(ring[idx].iRotDelta.z, s->iSubFrac);
            }
        }

        snake_build_seg_matrix(a, s->iArena, &pos, &rot, sc, false, &last_mat);

        for (int v = 0; v < 5; v++)
            mat4_mul_vec4(&last_mat, &ring_verts[5 + v], &s->iCrossSec[v]);

        TFixed dx = ring_verts[5].x - ring_verts[0].x;
        TFixed dz = ring_verts[5].z - ring_verts[0].z;
        if (dx < 0) dx = -dx;
        if (dz < 0) dz = -dz;
        if (dx < 0x4000 && dz < 0x4000) {
            rend_set_z_bias(r, 0x600);
            rend_transform_vertices(r, ring_verts, 10);
            r->iOverrideColor = seg_col;
            r->iUseOverrideColor = 1;
            rend_draw_indexed(r, 0x31, NULL, 10, kBodySegIdx, 30, NULL, true);

            rend_set_z_bias(r, 0xC00);
            r->iOverrideColor = wire_col;
            r->iUseOverrideColor = 1;
            rend_draw_indexed(r, 0x121, NULL, 5, kBodyEdgeA, 4, NULL, true);
            rend_draw_indexed(r, 0x121, NULL, 10, kBodyEdgeB, 4, NULL, true);
            rend_end_vertices(r);
        }

        for (int v = 0; v < 5; v++)
            ring_verts[v] = ring_verts[5 + v];
    }

    /* Final connecting ring + tail cone */
    for (int v = 0; v < 5; v++)
        mat4_mul_vec4(&last_mat, &ring_verts[5 + v], &s->iCrossSec[v]);

    {
        TFixed dx = ring_verts[5].x - ring_verts[0].x;
        TFixed dz = ring_verts[5].z - ring_verts[0].z;
        if (dx < 0) dx = -dx;
        if (dz < 0) dz = -dz;
        if (dx < 0x4000 && dz < 0x4000) {
            rend_set_z_bias(r, 0xFA);
            rend_transform_vertices(r, ring_verts, 10);
            r->iOverrideColor = body_col1;
            r->iUseOverrideColor = 1;
            rend_draw_indexed(r, 0x31, NULL, 10, kBodySegIdx, 30, NULL, true);

            rend_set_z_bias(r, 0x200);
            r->iOverrideColor = wire_col;
            r->iUseOverrideColor = 1;
            rend_draw_indexed(r, 0x121, NULL, 5, kBodyEdgeA, 4, NULL, true);
            rend_draw_indexed(r, 0x121, NULL, 10, kBodyEdgeB, 4, NULL, true);
            rend_end_vertices(r);
        }
    }

    for (int v = 0; v < 5; v++)
        ring_verts[v] = ring_verts[5 + v];

    r->iModelMatrix = last_mat;
    r->iWindingMode = 1;
    r->iOverrideColor = body_col1;
    r->iUseOverrideColor = 1;
    rend_set_z_bias(r, 0);
    rend_transform_vertices(r, s->iTailVerts, 10);
    rend_draw_indexed(r, 0x31, NULL, 10, s->iTailIndices, 30, NULL, true);

    rend_set_z_bias(r, 0x200);
    r->iOverrideColor = wire_col;
    r->iUseOverrideColor = 1;
    rend_draw_indexed(r, 0x121, NULL, 15, kTailEdgeIdx, 4, NULL, true);
    rend_end_vertices(r);

    mat4_set_identity(&r->iModelMatrix);
    rend_set_z_bias(r, 0xFA);
    rend_transform_vertices(r, ring_verts, 10);
    rend_set_z_bias(r, 0x200);
    r->iOverrideColor = wire_col;
    r->iUseOverrideColor = 1;
    rend_end_vertices(r);
    rend_set_z_bias(r, 0);
    mat4_set_identity(&r->iModelMatrix);

    /* Shrinking sliced-off tail ghost (when iGhostActive != 0) */
    if (!s->iGhostActive) return;

    const TSnakeNode *saved = GUEST_PTR(const TSnakeNode, s->iSavedRing);
    body_col1 = s->iSnakeColor;
    r->iWindingMode = 2;

    /* Ghost node 0 (note original quirks: rotx uses rotate_y, matrix written to iModelMatrix while ring_verts uses last_mat) */
    pos = saved[0].iWorldPos;
    rot = saved[0].iRot;
    TFixed gsc0 = fx_mul(s->iSavedScale, (saved[0].iFlags & 0x400u) ? 0x666 : 0x400);
    snake_build_seg_matrix(a, s->iArena, &pos, &rot, gsc0, true, &r->iModelMatrix);

    for (int v = 0; v < 5; v++)
        mat4_mul_vec4(&last_mat, &ring_verts[v], &s->iCrossSec[v]);

    r->iOverrideColor = body_col1;
    r->iUseOverrideColor = 1;

    int32_t g = 1;
    for (; g < s->iSavedLen - 1; g++) {
        pos = saved[g].iWorldPos;
        rot = saved[g].iRot;
        TFixed gsc = fx_mul(s->iSavedScale, (saved[g].iFlags & 0x400u) ? 0x666 : 0x400);
        snake_build_seg_matrix(a, s->iArena, &pos, &rot, gsc, false, &last_mat);

        for (int v = 0; v < 5; v++)
            mat4_mul_vec4(&last_mat, &ring_verts[5 + v], &s->iCrossSec[v]);

        TFixed dx = ring_verts[5].x - ring_verts[0].x;
        TFixed dz = ring_verts[5].z - ring_verts[0].z;
        if (dx < 0) dx = -dx;
        if (dz < 0) dz = -dz;
        if (dx < 0x4000 && dz < 0x4000) {
            rend_set_z_bias(r, 0);
            rend_transform_vertices(r, ring_verts, 10);
            r->iOverrideColor = body_col1;
            r->iUseOverrideColor = 1;
            rend_draw_indexed(r, 0x31, NULL, 10, kBodySegIdx, 30, NULL, true);

            rend_set_z_bias(r, 0x200);
            r->iOverrideColor = wire_col;
            r->iUseOverrideColor = 1;
            rend_draw_indexed(r, 0x121, NULL, 5, kBodyEdgeA, 4, NULL, true);
            rend_draw_indexed(r, 0x121, NULL, 10, kBodyEdgeB, 4, NULL, true);
            rend_end_vertices(r);
        }

        for (int v = 0; v < 5; v++)
            ring_verts[v] = ring_verts[5 + v];
    }

    /* Ghost last node + tail cone (note original quirk: rotx uses rotate_y) */
    pos = saved[g].iWorldPos;
    rot = saved[g].iRot;
    TFixed gsc_last = fx_mul(s->iSavedScale, (saved[g].iFlags & 0x400u) ? 0x666 : 0x400);
    snake_build_seg_matrix(a, s->iArena, &pos, &rot, gsc_last, true, &last_mat);

    for (int v = 0; v < 5; v++)
        mat4_mul_vec4(&last_mat, &ring_verts[5 + v], &s->iCrossSec[v]);

    r->iModelMatrix = last_mat;
    r->iWindingMode = 1;
    r->iOverrideColor = body_col1;
    r->iUseOverrideColor = 1;
    rend_set_z_bias(r, 0);
    rend_transform_vertices(r, s->iTailVerts, 10);
    rend_draw_indexed(r, 0x31, NULL, 10, s->iTailIndices, 30, NULL, true);

    rend_set_z_bias(r, 0x200);
    r->iOverrideColor = wire_col;
    r->iUseOverrideColor = 1;
    rend_draw_indexed(r, 0x121, NULL, 15, kTailEdgeIdx, 4, NULL, true);
    rend_end_vertices(r);

    {
        TFixed dx = ring_verts[5].x - ring_verts[0].x;
        TFixed dz = ring_verts[5].z - ring_verts[0].z;
        if (dx < 0) dx = -dx;
        if (dz < 0) dz = -dz;
        if (dx < 0x4000 && dz < 0x4000) {
            mat4_set_identity(&r->iModelMatrix);
            rend_set_z_bias(r, 0xFA);
            rend_transform_vertices(r, ring_verts, 10);
            r->iOverrideColor = body_col1;
            r->iUseOverrideColor = 1;
            rend_draw_indexed(r, 0x31, NULL, 10, kBodySegIdx, 30, NULL, true);
            rend_set_z_bias(r, 0x200);
            rend_end_vertices(r);
        }
    }
}

bool decomp_snake_draw_mesh(Cpu *cpu) {
    snake_draw_mesh(GUEST_PTR(CSnake, cpu->r[0]), GUEST_PTR(CRenderer3D, cpu->r[1]));
    return true;
}

/* 0x1008907C: CSnake::DrawVisible */
bool decomp_snake_draw_visible(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[1]);
    if (!s->iVisible) return true;
    snake_draw_tile_glows(s, r);
    snake_draw_mesh(s, r);
    return true;
}

/* 0x100890B8: CSnake::Draw */
bool decomp_snake_draw(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[1]);
    if (!s->iActive) return true;

    if (s->iDying && s->iLength <= 0) {
        if (s->iExplosionFX != 0)
            call_guest_fn(cpu, 0x1006AF14u, s->iExplosionFX, cpu->r[1], 0, 0);
        return true;
    }

    r->iFogEnabled = 1;
    vec4_set(&r->iLightDir, 0x800, -FX_ONE, 0xC00);
    TFixed len = math_fixed_sqrt(vec3_dot(&r->iLightDir, &r->iLightDir));
    if (len != 0)
        vec3_div_eq(&r->iLightDir, len);

    if (s->iVisible) {
        snake_draw_tile_glows(s, r);
        snake_draw_mesh(s, r);
    }
    return true;
}

/* 0x100891B4: CSnake::DrawAttachments */
bool decomp_snake_draw_attachments(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    uint32_t rend_va = cpu->r[1];
    if (!s->iActive || s->iDying) return true;

    if (s->iShowCompass && s->iCompass != 0) {
        uint32_t vtbl = mem_r32(s->iCompass + 0x4Cu);
        call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), s->iCompass, rend_va, 0, 0);
    }
    if (s->iOrbitFX != 0) {
        uint32_t vtbl = mem_r32(s->iOrbitFX + 0x4Cu);
        call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), s->iOrbitFX, rend_va, 0, 0);
    }
    return true;
}

/* 0x10089240: CSnake::GetHeadWorldPos */
bool decomp_snake_get_head_world_pos(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    TVector4 *out = GUEST_PTR(TVector4, cpu->r[1]);
    if (s->iArena == 0) return true;

    CArena *a = GUEST_PTR(CArena, s->iArena);
    TMatrix4x4 m_acc, m_rotx, m_roty, m_tmp1, m_tmp2;
    mat4_set_identity(&m_acc);
    mat4_set_identity(&m_rotx);
    mat4_set_identity(&m_roty);

    TVector4 pos, rot;
    if (!(g_interp_subframe && interp_get_snake_head(s, &pos, &rot))) {
        vec4_set(&pos,
                 fx_mul(s->iDeltaNode.iWorldPos.x, s->iSubFrac) + s->iHeadNode.iWorldPos.x,
                 fx_mul(s->iDeltaNode.iWorldPos.y, s->iSubFrac) + s->iHeadNode.iWorldPos.y,
                 fx_mul(s->iDeltaNode.iWorldPos.z, s->iSubFrac) + s->iHeadNode.iWorldPos.z);
        vec4_set(&rot,
                 fx_mul(s->iDeltaNode.iRot.x, s->iSubFrac) + s->iHeadNode.iRot.x,
                 fx_mul(s->iDeltaNode.iRot.y, s->iSubFrac) + s->iHeadNode.iRot.y,
                 fx_mul(s->iDeltaNode.iRot.z, s->iSubFrac) + s->iHeadNode.iRot.z);
    }

    TFixed yaw = rot.y + s->iTiltAngle;
    mat4_set_rotate_x(&m_rotx, -rot.x);
    mat4_set_rotate_y(&m_roty, -yaw);

    mat4_mul(&m_tmp1, &m_acc, &m_rotx);
    mat4_mul(&m_tmp2, &m_tmp1, &m_roty);
    m_acc = m_tmp2;

    m_acc.m[0][3] = 0;
    m_acc.m[1][3] = pos.y;
    arena_set_curve_matrix_z(a, &m_acc, pos.z);

    const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                         arena_get_curve_matrix_x(a, s->iArena, pos.x));
    mat4_mul(&m_tmp1, &m_acc, curveX);
    m_acc = m_tmp1;

    TVector4 origin;
    vec4_set(&origin, 0, 0, 0);
    mat4_mul_vec4(&m_acc, out, &origin);
    return true;
}

/* 0x100895F4: CSnake::GetTailWorldPos */
bool decomp_snake_get_tail_world_pos(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    TVector4 *out = GUEST_PTR(TVector4, cpu->r[1]);
    if (s->iArena == 0) return true;

    CArena *a = GUEST_PTR(CArena, s->iArena);
    const TSnakeNode *ring = GUEST_PTR(const TSnakeNode, s->iRingBuf);
    int32_t idx = (s->iRingHead - (s->iLength - 1)) & 0x3F;
    const TVector4 *pos = &ring[idx].iWorldPos;
    const TVector4 *rot = &ring[idx].iRot;

    TMatrix4x4 m_acc, m_rotx, m_roty, m_tmp1, m_tmp2;
    mat4_set_identity(&m_acc);
    mat4_set_identity(&m_rotx);
    mat4_set_identity(&m_roty);

    mat4_set_rotate_x(&m_rotx, -rot->x);
    mat4_set_rotate_y(&m_roty, -rot->y);
    mat4_mul(&m_tmp1, &m_acc, &m_rotx);
    mat4_mul(&m_tmp2, &m_tmp1, &m_roty);
    m_acc = m_tmp2;

    m_acc.m[0][3] = 0;
    m_acc.m[1][3] = pos->y;
    arena_set_curve_matrix_z(a, &m_acc, pos->z);

    const TMatrix4x4 *curveX = GUEST_PTR(const TMatrix4x4,
                                         arena_get_curve_matrix_x(a, s->iArena, pos->x));
    mat4_mul(&m_tmp1, &m_acc, curveX);
    m_acc = m_tmp1;

    TVector4 origin;
    vec4_set(&origin, 0, 0, 0);
    mat4_mul_vec4(&m_acc, out, &origin);
    return true;
}

/* 0x1008988C: CSnake::GetHeadAngles */
bool decomp_snake_get_head_angles(Cpu *cpu) {
    CSnake *s = GUEST_PTR(CSnake, cpu->r[0]);
    TVector4 *out = GUEST_PTR(TVector4, cpu->r[1]);
    if (s->iArena == 0) return true;

    CArena *a = GUEST_PTR(CArena, s->iArena);
    TVector4 pos, rot;
    TFixed pos_x, rot_x, rot_y;
    if (g_interp_subframe && interp_get_snake_head(s, &pos, &rot)) {
        pos_x = pos.x;
        rot_x = rot.x;
        rot_y = rot.y;
    } else {
        pos_x = fx_mul(s->iDeltaNode.iWorldPos.x, s->iSubFrac) + s->iHeadNode.iWorldPos.x;
        rot_x = fx_mul(s->iDeltaNode.iRot.x, s->iSubFrac) + s->iHeadNode.iRot.x;
        rot_y = fx_mul(s->iDeltaNode.iRot.y, s->iSubFrac) + s->iHeadNode.iRot.y;
    }

    out->x = rot_x;
    out->y = rot_y + s->iTiltAngle;
    out->z = -arena_get_roll_angle(a, pos_x);
    return true;
}
