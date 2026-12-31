/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Arena Subsystem:
 *   - CGridQueue (0x1003CA78..0x1003CB90)
 *   - CArena core, grid, quadtree visibility, tile/wall batch renderer,
 *     pickup & trigger manager, and curved-surface geometry (0x1003CB94..0x10045B6C)
 *   - TPickupConfig::Reset (0x1009519C)
 */
#include "arena.h"
#include "engine.h"
#include "math3d.h"
#include "camera3d.h"
#include "mesh3d.h"
#include "scene3d.h"
#include "utils_pak_crypto.h"
#include "entities.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/interp.h"
#include "../renderer/gl_renderer.h"

#include <string.h>

TFixed g_torus_off_x = 0;
TFixed g_torus_off_z = 0;

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Static Lookup Tables (from 0x100990E8..0x100993DB) ================= */

/* 3D wall/pyramid shading palettes for top (side 0) and bottom (side 1) faces */
static const uint32_t kWallPaletteTop[21] = {
    0x808, 0x808, 0xC0C, 0xD0D, 0x909, 0x404, 0x505,
    0x505, 0x404, 0x808, 0x909, 0xC0C, 0xD0D, 0xC0C,
    0x909, 0x404, 0x404, 0x505, 0x505, 0x505, 0x404
};

static const uint32_t kWallPaletteBot[21] = {
    0xD0D, 0x808, 0xC0C, 0xD0D, 0x909, 0x606, 0x808,
    0x808, 0x606, 0x808, 0x909, 0xC0C, 0xD0D, 0xC0C,
    0x909, 0x606, 0x707, 0x808, 0x808, 0x707, 0x606
};

/* 7x7 pickup floor glow falloff kernels */
static const int32_t kGlowHexEven[49] = {
    0, 1, 1, 1, 1, 0, 0,
    0, 1, 2, 2, 2, 1, 0,
    1, 2, 3, 3, 2, 1, 0,
    1, 2, 3, 4, 3, 2, 1,
    1, 2, 3, 3, 2, 1, 0,
    0, 1, 2, 2, 2, 1, 0,
    0, 1, 1, 1, 1, 0, 0
};

static const int32_t kGlowHexOdd[49] = {
    0, 0, 1, 1, 1, 1, 0,
    0, 1, 2, 2, 2, 1, 0,
    0, 1, 2, 3, 3, 2, 1,
    1, 2, 3, 4, 3, 2, 1,
    0, 1, 2, 3, 3, 2, 1,
    0, 1, 2, 2, 2, 1, 0,
    0, 0, 1, 1, 1, 1, 0
};

static const int32_t kGlowSquare[49] = {
    0, 0, 1, 1, 1, 0, 0,
    0, 1, 2, 2, 2, 1, 0,
    1, 2, 3, 3, 3, 2, 1,
    1, 2, 3, 4, 3, 2, 1,
    1, 2, 3, 3, 3, 2, 1,
    0, 1, 2, 2, 2, 1, 0,
    0, 0, 1, 1, 1, 0, 0
};

/* ================= Helper Utilities ================= */

static inline int32_t fx_trunc_int(TFixed v) {
    return v / 4096;
}

static inline void vec4_set(TVector4 *v, TFixed x, TFixed y, TFixed z, TFixed w) {
    v->x = x; v->y = y; v->z = z; v->w = w;
}

static inline void mat4_identity(TMatrix4x4 *m) {
    memset(m, 0, sizeof(*m));
    m->m[0][0] = FX_ONE;
    m->m[1][1] = FX_ONE;
    m->m[2][2] = FX_ONE;
    m->m[3][3] = FX_ONE;
}

static inline int32_t symbian_math_rand(uint32_t seed_va) {
    uint64_t seed = ((uint64_t)mem_r32(seed_va + 4u) << 32) | mem_r32(seed_va);
    seed = seed * 214013ull + 2531011ull;
    mem_w32(seed_va + 0u, (uint32_t)(seed & 0xFFFFFFFFu));
    mem_w32(seed_va + 4u, (uint32_t)(seed >> 32));
    return (int32_t)((seed >> 16) & 0x7FFFFFFFu);
}

static inline uint32_t call_guest_fn(Cpu *cpu, uint32_t addr,
                                     uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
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

static inline void call_vdtor(Cpu *cpu, uint32_t obj_va, uint32_t vtbl_off, uint32_t flags) {
    if (!obj_va) return;
    uint32_t vtbl = mem_r32(obj_va + vtbl_off);
    uint32_t fn = mem_r32(vtbl + 8u);
    call_guest_fn(cpu, fn, obj_va, flags, 0, 0);
}

static inline uint32_t brighten_rgb12_mul2(uint32_t c) {
    int32_t r = (int32_t)((c & 0xF00u) << 4) << 1;
    int32_t g = (int32_t)((c & 0x0F0u) << 8) << 1;
    int32_t b = (int32_t)((c & 0x00Fu) << 12) << 1;
    if (r >= 0xF000) r = 0xF000;
    if (r <= 0) r = 0;
    if (g >= 0xF000) g = 0xF000;
    if (g <= 0) g = 0;
    if (b >= 0xF000) b = 0xF000;
    if (b <= 0) b = 0;
    return (uint32_t)(((r >> 4) & 0xF00) | ((g >> 8) & 0x0F0) | ((b >> 12) & 0x00F));
}

static inline uint32_t brighten_rgb12_mul15(uint32_t c) {
    int32_t r = (int32_t)((c & 0xF00u) << 4);
    int32_t g = (int32_t)((c & 0x0F0u) << 8);
    int32_t b = (int32_t)((c & 0x00Fu) << 12);
    r += (r >> 1);
    g += (g >> 1);
    b += (b >> 1);
    if (r >= 0xF000) r = 0xF000;
    if (r <= 0) r = 0;
    if (g >= 0xF000) g = 0xF000;
    if (g <= 0) g = 0;
    if (b >= 0xF000) b = 0xF000;
    if (b <= 0) b = 0;
    return (uint32_t)(((r >> 4) & 0xF00) | ((g >> 8) & 0x0F0) | ((b >> 12) & 0x00F));
}

/* ================= CGridQueue (0x1003CA78..0x1003CB90) ================= */

/* sub_1003CA78 */
static void gridqueue_ctor(CGridQueue *q) {
    uint32_t list_va = guest_alloc_zero(0x0Cu);
    if (list_va) {
        linkedlist_init(list_va);
    }
    q->iList = list_va;
    q->iCount = 0;
}

/* sub_1003CAA8 */
static void gridqueue_dtor(Cpu *cpu, uint32_t q_va, uint32_t flags) {
    CGridQueue *q = GUEST_PTR(CGridQueue, q_va);
    if (q->iList) {
        call_vdtor(cpu, q->iList, 0u, 3u);
    }
    if (flags & 1u) {
        guest_free(q_va);
    }
}

/* sub_1003CAE4 */
static void gridqueue_push(CGridQueue *q, uint32_t val) {
    linkedlist_push_front(q->iList, val);
    q->iCount++;
}

/* sub_1003CB08 */
static uint32_t gridqueue_pop(CGridQueue *q) {
    uint32_t val = linkedlist_peek_tail(q->iList);
    if (val != 0) {
        q->iCount--;
        linkedlist_pop_tail(q->iList);
        return val;
    }
    return 0x40u;
}

/* sub_1003CB48 */
static void gridqueue_clear(Cpu *cpu, CGridQueue *q) {
    while (true) {
        uint32_t head = mem_r32(q->iList + 4u);
        if (!head) break;
        call_vdtor(cpu, head, 0u, 3u);
    }
    q->iCount = 0;
}

/* ================= TPickupConfig::Reset (0x1009519C) ================= */

static void pickup_config_reset(TPickupConfig *cfg) {
    if (cfg->iSpotTiles) {
        guest_free(cfg->iSpotTiles);
    }
    cfg->iSpotTiles = 0;
    if (cfg->iSpotPositions) {
        guest_free(cfg->iSpotPositions - 4u);
    }
    cfg->iSpotPositions = 0;
    cfg->iNumSpots = 0;
    cfg->iUseFixedSpots = 0;
    cfg->iField20 = 0;
}

/* ================= CArena Lifecycle (0x1003CB94..0x1003E22C) ================= */

static void init_mesh_mat_defaults(TMaterial *m) {
    m->iPalettePtr = 0;
    m->iFlags = 0;
    m->iNumColors = 2;
    m->iField10 = 0;
    m->iField14 = 0;
    m->iField20 = 0;
}

/* sub_1003CB94 */
static void arena_ctor(CArena *a, uint32_t engine_va) {
    a->vtable = VTABLE_CARENA;
    a->iField20 = 0;
    a->iField24 = 0;

    for (int i = 0; i < 16; i++) {
        TPickupConfig *c = &a->iPickupConfigs[i];
        c->iMinCount = 0;
        c->iMaxCount = 0;
        c->iSpawnChance = 0;
        c->iLifetime = 0;
        c->iUseFixedSpots = 0;
        c->iSpotTiles = 0;
        c->iNumSpots = 0;
        c->iField20 = 0;
    }

    vec4_set(&a->iCenterPos, 0, 0, 0, FX_ONE);
    a->iMorphParam = 0;
    a->iMorphStep = 0;
    memset(&a->iTempMatrix, 0, sizeof(a->iTempMatrix));

    for (int i = 0; i < 20; i++)  vec4_set(&a->iSquareVerts[i], 0, 0, 0, FX_ONE);
    for (int i = 0; i < 40; i++)  vec4_set(&a->iHexVerts[i], 0, 0, 0, FX_ONE);
    for (int i = 0; i < 384; i++) vec4_set(&a->iFloorMesh.iVerts[i], 0, 0, 0, FX_ONE);
    init_mesh_mat_defaults(&a->iFloorMesh.iMat);
    for (int i = 0; i < 384; i++) vec4_set(&a->iGlowMesh.iVerts[i], 0, 0, 0, FX_ONE);
    init_mesh_mat_defaults(&a->iGlowMesh.iMat);
    for (int i = 0; i < 448; i++) vec4_set(&a->iPyramidMesh.iVerts[i], 0, 0, 0, FX_ONE);
    init_mesh_mat_defaults(&a->iPyramidMesh.iMat);
    for (int i = 0; i < 768; i++) vec4_set(&a->iWallMesh.iVerts[i], 0, 0, 0, FX_ONE);
    init_mesh_mat_defaults(&a->iWallMesh.iMat);

    a->iPulseBase = 0;
    a->iPulseVal = 0;
    memset(&a->iPulseScaleMat, 0, sizeof(a->iPulseScaleMat));
    for (int i = 0; i < 4; i++) vec4_set(&a->iSpawnPoints[i], 0, 0, 0, FX_ONE);

    a->iEngine = engine_va;
    a->iFieldF3EC = 0;
    a->iFieldF3F0 = 0;
    a->iFieldF3F4 = 0;
    a->iTileFlags = 0;
    a->iTileBaseColors = 0;
    a->iTileColors = 0;
    a->iPickups = 0;
    a->iPickupTimers = 0;
    a->iShapeQueue = 0;
    a->iWorldAnims = 0;
    a->iFieldF3D4 = 0;
}

/* sub_1003CF30 */
static void arena_construct_l(Cpu *cpu, CArena *a, uint32_t arena_va) {
    a->iDrawTiles = 1;
    a->iDrawPickups = 1;

    a->iPickups = guest_alloc_zero(0x800u);
    a->iPickupTimers = guest_alloc_zero(0x800u);

    a->iField20 = 0xD00;
    a->iField24 = 0;
    a->iFieldF3E4 = 0;

    /* Square tile/wall base vertices (+0x350) */
    vec4_set(&a->iSquareVerts[0], -FX_ONE, 0,         -FX_ONE, FX_ONE);
    vec4_set(&a->iSquareVerts[1],  FX_ONE, 0,         -FX_ONE, FX_ONE);
    vec4_set(&a->iSquareVerts[2],  FX_ONE, 0,          FX_ONE, FX_ONE);
    vec4_set(&a->iSquareVerts[3], -FX_ONE, 0,          FX_ONE, FX_ONE);
    vec4_set(&a->iSquareVerts[4],  0,      2 * FX_ONE, 0,      FX_ONE);
    vec4_set(&a->iSquareVerts[5], -FX_ONE, 2 * FX_ONE, -FX_ONE, FX_ONE);
    vec4_set(&a->iSquareVerts[6],  FX_ONE, 2 * FX_ONE, -FX_ONE, FX_ONE);
    vec4_set(&a->iSquareVerts[7],  FX_ONE, 2 * FX_ONE,  FX_ONE, FX_ONE);
    vec4_set(&a->iSquareVerts[8], -FX_ONE, 2 * FX_ONE,  FX_ONE, FX_ONE);

    /* Hex tile/wall base vertices (+0x490) */
    const TFixed H  =  0x093C; /* +0.5771 */
    const TFixed NH = -0x093C; /* -0.5771 */
    const TFixed L  =  0x1279; /* +1.1545 */
    const TFixed NL = -0x1279; /* -1.1545 */
    vec4_set(&a->iHexVerts[0],  -FX_ONE, 0,         NH, FX_ONE);
    vec4_set(&a->iHexVerts[1],  -FX_ONE, 0,          H, FX_ONE);
    vec4_set(&a->iHexVerts[2],   0,      0,         NL, FX_ONE);
    vec4_set(&a->iHexVerts[3],   0,      0,          L, FX_ONE);
    vec4_set(&a->iHexVerts[4],   FX_ONE, 0,         NH, FX_ONE);
    vec4_set(&a->iHexVerts[5],   FX_ONE, 0,          H, FX_ONE);
    vec4_set(&a->iHexVerts[6],   0,      2 * FX_ONE, 0, FX_ONE);
    vec4_set(&a->iHexVerts[7],  -FX_ONE, 2 * FX_ONE, NH, FX_ONE);
    vec4_set(&a->iHexVerts[8],  -FX_ONE, 2 * FX_ONE,  H, FX_ONE);
    vec4_set(&a->iHexVerts[9],   0,      2 * FX_ONE, NL, FX_ONE);
    vec4_set(&a->iHexVerts[10],  0,      2 * FX_ONE,  L, FX_ONE);
    vec4_set(&a->iHexVerts[11],  FX_ONE, 2 * FX_ONE, NH, FX_ONE);
    vec4_set(&a->iHexVerts[12],  FX_ONE, 2 * FX_ONE,  H, FX_ONE);

    uint32_t q_va = guest_alloc(8u);
    if (q_va) gridqueue_ctor(GUEST_PTR(CGridQueue, q_va));
    a->iShapeQueue = q_va;

    uint32_t l_va = guest_alloc_zero(0x0Cu);
    if (l_va) linkedlist_init(l_va);
    a->iVisibleLeaves = l_va;

    /* Wire up 4 embedded mesh batch descriptors */
    a->iFloorMesh.iMat.iPalettePtr = arena_va + offsetof(CArena, iFloorMesh.iColors);
    a->iFloorMesh.iMat.iFlags      = 0;
    a->iFloorMesh.iMat.iNumColors  = 2;
    a->iFloorMesh.iDesc.iIndices   = arena_va + offsetof(CArena, iFloorMesh.iIndices);
    a->iFloorMesh.iDesc.iNumIndices = 0;
    a->iFloorMesh.iDesc.iVerts     = arena_va + offsetof(CArena, iFloorMesh.iVerts);
    a->iFloorMesh.iDesc.iNumVerts  = 0;
    a->iFloorMesh.iDesc.iMaterial  = arena_va + offsetof(CArena, iFloorMesh.iMat);
    a->iFloorMesh.iDesc.iMode      = 0x31;

    a->iGlowMesh.iMat.iPalettePtr  = arena_va + offsetof(CArena, iGlowMesh.iColors);
    a->iGlowMesh.iMat.iFlags       = 0;
    a->iGlowMesh.iMat.iNumColors   = 2;
    a->iGlowMesh.iDesc.iIndices    = arena_va + offsetof(CArena, iGlowMesh.iIndices);
    a->iGlowMesh.iDesc.iNumIndices = 0;
    a->iGlowMesh.iDesc.iVerts      = arena_va + offsetof(CArena, iGlowMesh.iVerts);
    a->iGlowMesh.iDesc.iNumVerts   = 0;
    a->iGlowMesh.iDesc.iMaterial   = arena_va + offsetof(CArena, iGlowMesh.iMat);
    a->iGlowMesh.iDesc.iMode       = 0x31;

    a->iPyramidMesh.iMat.iPalettePtr  = arena_va + offsetof(CArena, iPyramidMesh.iColors);
    a->iPyramidMesh.iMat.iFlags       = 0;
    a->iPyramidMesh.iMat.iNumColors   = 2;
    a->iPyramidMesh.iDesc.iIndices    = arena_va + offsetof(CArena, iPyramidMesh.iIndices);
    a->iPyramidMesh.iDesc.iNumIndices = 0;
    a->iPyramidMesh.iDesc.iVerts      = arena_va + offsetof(CArena, iPyramidMesh.iVerts);
    a->iPyramidMesh.iDesc.iNumVerts   = 0;
    a->iPyramidMesh.iDesc.iMaterial   = arena_va + offsetof(CArena, iPyramidMesh.iMat);
    a->iPyramidMesh.iDesc.iMode       = 0x31;

    a->iWallMesh.iMat.iPalettePtr  = arena_va + offsetof(CArena, iWallMesh.iColors);
    a->iWallMesh.iMat.iFlags       = 0;
    a->iWallMesh.iMat.iNumColors   = 2;
    a->iWallMesh.iDesc.iIndices    = arena_va + offsetof(CArena, iWallMesh.iIndices);
    a->iWallMesh.iDesc.iNumIndices = 0;
    a->iWallMesh.iDesc.iVerts      = arena_va + offsetof(CArena, iWallMesh.iVerts);
    a->iWallMesh.iDesc.iNumVerts   = 0;
    a->iWallMesh.iDesc.iMaterial   = arena_va + offsetof(CArena, iWallMesh.iMat);
    a->iWallMesh.iDesc.iMode       = 0x31;

    memset(a->iVisPickupIds, 0, sizeof(a->iVisPickupIds));
    a->iNumVisPickups = 0;
    a->iPulseVal = FX_ONE;
    a->iPulseDir = 0;
    mat4_identity(&a->iPulseScaleMat);
    a->iDynamicObjs = 0;
    a->iNumDynamicObjs = 0;

    /* Allocate CWorldAnimEffect[64] with 4-byte count prefix (0x2504 bytes) */
    uint32_t raw_va = guest_alloc(0x2504u);
    uint32_t arr_va = 0;
    if (raw_va) {
        mem_w32(raw_va, 64u);
        arr_va = raw_va + 4u;
        for (int i = 0; i < 64; i++) {
            call_guest_fn(cpu, 0x10049BC0u, arr_va + (uint32_t)i * 0x94u, 0, 0, 0);
        }
    }
    a->iWorldAnims = arr_va;
    a->iFieldF374 = 0;
    a->iScriptables = 0;
    a->iNumScriptables = 0;
}

/* sub_1003DA8C */
static void arena_free_grid(Cpu *cpu, CArena *a) {
    if (a->iQuadTree) {
        call_vdtor(cpu, a->iQuadTree, 0u, 3u);
    }
    a->iQuadTree = 0;

    if (a->iTileFlags)      guest_free(a->iTileFlags);
    a->iTileFlags = 0;
    if (a->iTileBaseColors) guest_free(a->iTileBaseColors);
    a->iTileBaseColors = 0;
    if (a->iTileColors)     guest_free(a->iTileColors);
    a->iTileColors = 0;

    if (a->iCurveMatrices) {
        guest_free(a->iCurveMatrices - 4u);
    }
    a->iCurveMatrices = 0;

    if (a->iScriptables) {
        uint32_t *arr = GUEST_PTR(uint32_t, a->iScriptables);
        for (int32_t i = 0; i < a->iNumScriptables; i++) {
            if (arr[i]) guest_free(arr[i]);
            arr[i] = 0;
        }
        guest_free(a->iScriptables);
    }
    a->iScriptables = 0;
}

/* sub_1003DB90 */
static void arena_alloc_grid(CArena *a, int32_t w, int32_t h) {
    a->iWidth = w;
    a->iHeight = h;
    a->iDepth = 2;

    uint32_t qt_va = guest_alloc_zero(0xC8u);
    if (qt_va) {
        quadtree_init(GUEST_PTR(CQuadTree, qt_va), a->iWidth, a->iHeight);
    }
    a->iQuadTree = qt_va;

    a->iHalfWidth  = a->iWidth >> 1;
    a->iHalfHeight = a->iHeight >> 1;

    uint32_t nbytes = (uint32_t)((a->iHeight + 1) * (a->iWidth + 1) * (a->iDepth + 1)) * 4u;
    a->iTileFlags      = guest_alloc_zero(nbytes);
    a->iTileBaseColors = guest_alloc_zero(nbytes);
    a->iTileColors     = guest_alloc_zero(nbytes);

    int32_t nmats = a->iWidth + 3;
    uint32_t raw_va = guest_alloc_zero((uint32_t)nmats * 0x40u + 4u);
    uint32_t mat_va = 0;
    if (raw_va) {
        mem_w32(raw_va, (uint32_t)nmats);
        mat_va = raw_va + 4u;
    }
    a->iCurveMatrices = mat_va;
}

/* sub_1003DCD0 */
static void arena_free_dyn_objs(Cpu *cpu, CArena *a) {
    if (a->iDynamicObjs) {
        uint32_t *arr = GUEST_PTR(uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            if (arr[i]) {
                call_vdtor(cpu, arr[i], 0x2DCu, 3u);
                arr[i] = 0;
            }
        }
        guest_free(a->iDynamicObjs);
    }
    a->iDynamicObjs = 0;
    a->iNumDynamicObjs = 0;
}

static void arena_queue_shape_transition(CArena *a, int32_t target);

/* sub_1003DD7C */
static void arena_reset(Cpu *cpu, CArena *a) {
    if (a->iWorldAnims) {
        for (int i = 0; i < 64; i++) {
            mem_w8(a->iWorldAnims + (uint32_t)i * 0x94u + 0x80u, 0);
        }
    }
    a->iFieldF374 = 0;

    arena_free_grid(cpu, a);
    arena_free_dyn_objs(cpu, a);

    if (a->iFieldF3D4) {
        guest_free(a->iFieldF3D4);
    }
    a->iFieldF3D4 = 0;

    if (a->iTriggers) {
        uint32_t cnt = mem_r32(a->iTriggers - 4u);
        for (int32_t i = (int32_t)cnt - 1; i >= 0; i--) {
            uint32_t trig = a->iTriggers + (uint32_t)i * 0x40u;
            uint32_t sub = mem_r32(trig + 0x0Cu);
            if (sub) guest_free(sub);
            mem_w32(trig + 0x0Cu, 0);
        }
        guest_free(a->iTriggers - 4u);
    }
    a->iTriggers = 0;
    a->iFieldF3D0 = 0;
    a->iNumTriggers = 0;

    a->iWidth = 0;
    a->iDepth = 0;
    a->iHeight = 0;
    a->iHalfWidth = 0;
    a->iHalfHeight = 0;
    a->iField20 = FX_ONE;
    a->iField24 = -0x200;
    a->iField2D4 = 0;
    a->iField2D8 = 0;
    a->iField2DC = 0;
    vec4_set(&a->iCenterPos, 0, 0, 0, FX_ONE);
    a->iTargetShape = 0;
    a->iArenaShape = 0;
    a->iMorphFrames = 0;
    a->iMorphParam = 0;
    a->iMorphStep = 0;
    mat4_identity(&a->iTempMatrix);

    a->iFieldF30C = 0;
    a->iGridType = 2;
    a->iFieldF314 = 0;
    a->iWallStyle = 3;
    a->iPulseBase = FX_ONE;
    a->iPulseVal = FX_ONE;
    a->iPulseDir = 0;
    mat4_identity(&a->iPulseScaleMat);

    int32_t pulse_n = fx_trunc_int(fx_mul(0xF000, a->iPulseVal));
    a->iPulseGreen = (uint32_t)(pulse_n << 4);
    a->iPulseRed   = (uint32_t)(pulse_n << 8);

    a->iFieldF3E8 = 10;
    a->iFieldF3EC = 0x32000;
    a->iFieldF3F0 = fx_div(a->iFieldF3EC, 0xA000);
    a->iFieldF3F4 = fx_div(a->iFieldF3F0, 0x5000);

    a->iMorphing = 0;
    a->iFieldF3E7 = 0;
    a->iWireframe = 0;

    memset(a->iSpawnPoints, 0, sizeof(a->iSpawnPoints));
    memset(a->iSpawnDirs,   0, sizeof(a->iSpawnDirs));
    memset(a->iField2C4,    0, sizeof(a->iField2C4));

    for (int i = 0; i < 8; i++) {
        pickup_config_reset(&a->iPickupConfigs[i]);
    }
    memset(a->iPickupConfigs, 0, sizeof(a->iPickupConfigs));
    memset(a->iPickupCounts,  0, sizeof(a->iPickupCounts));

    uint32_t *pickups = GUEST_PTR(uint32_t, a->iPickups);
    int32_t  *timers  = GUEST_PTR(int32_t,  a->iPickupTimers);
    for (int i = 0; i < 512; i++) {
        if (pickups[i]) {
            call_vdtor(cpu, pickups[i], 0u, 3u);
            pickups[i] = 0;
        }
        timers[i] = -1;
    }

    gridqueue_clear(cpu, GUEST_PTR(CGridQueue, a->iShapeQueue));
    arena_queue_shape_transition(a, 1);
    a->iMorphing = 0;
    a->iMorphFrames = 1;
    a->iMorphParam = FX_ONE;
    a->iMorphStep = 0;
    arena_update_curve_matrices(a);
    a->iNeedsRespawn = 0;
}

/* sub_1003D740 */
static void arena_dtor(Cpu *cpu, uint32_t arena_va, uint32_t flags) {
    CArena *a = GUEST_PTR(CArena, arena_va);
    a->vtable = VTABLE_CARENA;
    arena_reset(cpu, a);

    if (a->iPickups) {
        uint32_t *pickups = GUEST_PTR(uint32_t, a->iPickups);
        for (int i = 0; i < 512; i++) {
            if (pickups[i]) call_vdtor(cpu, pickups[i], 0u, 3u);
        }
        guest_free(a->iPickups);
    }
    a->iPickups = 0;

    if (a->iFieldF3D4) guest_free(a->iFieldF3D4);
    a->iFieldF3D4 = 0;

    if (a->iPickupTimers) guest_free(a->iPickupTimers);
    a->iPickupTimers = 0;

    if (a->iShapeQueue) gridqueue_dtor(cpu, a->iShapeQueue, 3u);
    a->iShapeQueue = 0;

    if (a->iWorldAnims) {
        uint32_t cnt = mem_r32(a->iWorldAnims - 4u);
        for (int32_t i = (int32_t)cnt - 1; i >= 0; i--) {
            call_vdtor(cpu, a->iWorldAnims + (uint32_t)i * 0x94u, 0x1Cu, 2u);
        }
        guest_free(a->iWorldAnims - 4u);
    }
    a->iWorldAnims = 0;

    if (a->iVisibleLeaves) {
        call_vdtor(cpu, a->iVisibleLeaves, 0u, 3u);
    }
    a->iVisibleLeaves = 0;

    arena_free_grid(cpu, a);
    arena_free_dyn_objs(cpu, a);

    if (a->iFieldF3D4) guest_free(a->iFieldF3D4);
    a->iFieldF3D4 = 0;

    if (a->iTriggers) {
        uint32_t cnt = mem_r32(a->iTriggers - 4u);
        for (int32_t i = (int32_t)cnt - 1; i >= 0; i--) {
            uint32_t trig = a->iTriggers + (uint32_t)i * 0x40u;
            uint32_t sub = mem_r32(trig + 0x0Cu);
            if (sub) guest_free(sub);
            mem_w32(trig + 0x0Cu, 0);
        }
        guest_free(a->iTriggers - 4u);
    }
    a->iTriggers = 0;

    for (int i = 15; i >= 0; i--) {
        pickup_config_reset(&a->iPickupConfigs[i]);
    }

    if (flags & 1u) {
        guest_free(arena_va);
    }
}

/* ================= Grid Wrapping, Topology & Coordinates ================= */

/* sub_1003E230 */
static void arena_wrap_pos_a(const CArena *a, TVector4 *pos) {
    switch (a->iArenaShape) {
        case 1:
        case 2:
        case 8:
            pos->x = ((fx_trunc_int(pos->x) + a->iWidth) % a->iWidth) << 12;
            pos->z = ((fx_trunc_int(pos->z) + a->iHeight) % a->iHeight) << 12;
            break;
        case 4:
            if (!a->iMorphing) {
                pos->x = ((fx_trunc_int(pos->x) + a->iWidth) % a->iWidth) << 12;
            }
            break;
        case 9:
            if (a->iCenterPos.x != (a->iHalfWidth << 12)) {
                pos->x = ((fx_trunc_int(pos->x) + a->iWidth) % a->iWidth) << 12;
            }
            if (a->iCenterPos.z != (a->iHalfHeight << 12)) {
                pos->z = ((fx_trunc_int(pos->z) + a->iHeight) % a->iHeight) << 12;
            }
            break;
        default:
            break;
    }
}

/* sub_1003E354 */
static void arena_wrap_pos_b(const CArena *a, TVector4 *pos) {
    switch (a->iArenaShape) {
        case 1:
        case 2:
        case 8:
            pos->x = ((fx_trunc_int(pos->x) + a->iWidth) % a->iWidth) << 12;
            pos->z = ((fx_trunc_int(pos->z) + a->iHeight) % a->iHeight) << 12;
            break;
        case 3:
        case 6:
        case 7:
            if (pos->x < 0) pos->x = 0;
            if (pos->z < 0) pos->z = 0;
            if (pos->x >= (a->iWidth << 12))  pos->x = (a->iWidth - 1) << 12;
            if (pos->z >= (a->iHeight << 12)) pos->z = (a->iHeight - 1) << 12;
            break;
        case 4:
            if (!a->iMorphing) {
                pos->x = ((fx_trunc_int(pos->x) + a->iWidth) % a->iWidth) << 12;
            }
            break;
        case 9:
            if (a->iCenterPos.x != (a->iHalfWidth << 12)) {
                pos->x = ((fx_trunc_int(pos->x) + a->iWidth) % a->iWidth) << 12;
            }
            if (a->iCenterPos.z != (a->iHalfHeight << 12)) {
                pos->z = ((fx_trunc_int(pos->z) + a->iHeight) % a->iHeight) << 12;
            }
            break;
        default:
            break;
    }
}

/* sub_1003E53C */
static int32_t arena_has_neighbor_mask(const CArena *a, const TVector4 *pos, uint32_t mask) {
    int32_t gy = fx_trunc_int(pos->y);
    int32_t gz = fx_trunc_int(pos->z);
    if (gy < 0) gy = 0;
    int32_t gx = fx_trunc_int(pos->x);
    int32_t base = (a->iHeight * gy + gz) * a->iWidth + gx;

    int32_t dx_neg = 0, dx_pos = 0, dz_neg = 0, dz_pos = 0;
    if (a->iArenaShape == 3 || a->iArenaShape == 6 || a->iArenaShape == 7) {
        if (pos->x > 0) dx_neg = -1;
        if (pos->x < ((a->iWidth - 1) << 12)) dx_pos = 1;
        if (pos->z > 0) dz_neg = -a->iWidth;
        if (pos->z < ((a->iHeight - 1) << 12)) dz_pos = a->iWidth;
    } else {
        /* Preserve exact original arithmetic for wrapping shapes */
        dx_neg = -1;
        if (pos->x <= 0) dx_neg += a->iWidth;
        dx_pos = 1;
        if (pos->x >= ((a->iWidth - 1) << 12)) dx_pos -= a->iWidth;
        dz_neg = -1;
        if (pos->z <= 0) dx_neg += a->iHeight + a->iWidth;
        dz_pos = 1;
        if (pos->z >= ((a->iHeight - 1) << 12)) dx_pos -= a->iHeight + a->iWidth;
    }

    const uint32_t *flags = GUEST_PTR(const uint32_t, a->iTileFlags);
    if (flags[base + dx_pos] & mask) return 1;
    if (flags[base + dx_neg] & mask) return 1;

    if (a->iGridType == 3) {
        if (gy != 0 && (gz & 1)) {
            if (flags[base + dz_pos + dx_pos] & mask) return 1;
            if (flags[base + dz_pos] & mask) return 1;
            if (flags[base + dz_neg + dx_pos] & mask) return 1;
            if (flags[base + dz_neg] & mask) return 1;
        } else {
            if (flags[base + dz_pos] & mask) return 1;
            if (flags[base + dz_pos + dx_neg] & mask) return 1;
            if (flags[base + dz_neg] & mask) return 1;
            if (flags[base + dz_neg + dx_neg] & mask) return 1;
        }
    } else {
        if (flags[base + dz_pos] & mask) return 1;
        if (flags[base + dz_neg] & mask) return 1;
    }
    return 0;
}

/* sub_1003E4CC */
static int32_t arena_is_border_or_wall(const CArena *a, const TVector4 *pos) {
    if (a->iArenaShape == 3 || a->iArenaShape == 6 || a->iArenaShape == 7) {
        if (pos->x == 0 || pos->z == 0 ||
            pos->x >= ((a->iWidth - 1) << 12) ||
            pos->z >= ((a->iHeight - 1) << 12)) {
            return 1;
        }
    }
    return arena_has_neighbor_mask(a, pos, 0x400000u);
}

/* sub_1003E794 */
void arena_grid_to_world(const CArena *a, TVector4 *out, const TVector4 *grid_pos) {
    *out = *grid_pos;
    TFixed z = grid_pos->z;
    out->y = (grid_pos->y == 0) ? -FX_ONE : FX_ONE;
    if (a->iGridType == 3) {
        if (fx_trunc_int(z) & 1) {
            out->x += 0x800;
        }
        out->z = fx_mul(out->z, 0x0DDB); /* sqrt(3)/2 = 0.8660 */
    }
}

/* sub_1003E840 */
void arena_wrapped_delta(const CArena *a, TVector4 *out, const TVector4 *dst, const TVector4 *src) {
    *out = *dst;
    TFixed z_span = a->iHeight << 12;
    out->y = dst->y - src->y;
    if (a->iGridType == 3) {
        z_span = fx_mul(z_span, 0x0DDB);
    }

    if (a->iArenaShape == 2 || a->iArenaShape == 8) {
        TFixed dz = dst->z - src->z;
        TFixed half_z = z_span >> 1;
        if (dz < -half_z) dz += z_span;
        if (dz >  half_z) dz -= z_span;
        out->z = dz;

        TFixed dx = dst->x - src->x;
        TFixed half_x = (a->iWidth / 2) << 12;
        if (dx < -half_x) dx += (a->iWidth << 12);
        if (dx >  half_x) dx -= (a->iWidth << 12);
        out->x = dx;
    } else if (a->iArenaShape == 9) {
        if (src->z != (a->iHalfHeight << 12)) {
            TFixed dz = dst->z - src->z;
            TFixed half_z = z_span >> 1;
            if (dz < -half_z) dz += z_span;
            if (dz >  half_z) dz -= z_span;
            out->z = dz;
        } else {
            out->z = dst->z - src->z;
        }
        if (src->x != (a->iHalfWidth << 12)) {
            TFixed dx = dst->x - src->x;
            TFixed half_x = (a->iWidth / 2) << 12;
            if (dx < -half_x) dx += (a->iWidth << 12);
            if (dx >  half_x) dx -= (a->iWidth << 12);
            out->x = dx;
        } else {
            out->x = dst->x - src->x;
        }
    } else {
        out->z = dst->z - src->z;
        out->x = dst->x - src->x;
    }
}

/* sub_1003EB0C */
void arena_dir_to_step(const CArena *a, TVector4 *step_grid, TVector4 *step_world,
                       const TVector4 *pos, int32_t dir) {
    step_grid->x = step_grid->y = step_grid->z = 0;
    step_world->x = step_world->y = step_world->z = 0;

    TFixed abs_z = pos->z < 0 ? -pos->z : pos->z;
    int32_t parity = fx_trunc_int(abs_z) % 2;
    if (pos->y == 0) {
        parity = (parity != 1) ? 1 : 0;
    }

    int32_t flip = 0;
    switch (dir) {
        case 1:
            step_world->z = FX_ONE;
            step_grid->z  = FX_ONE;
            break;
        case 2:
            step_world->z = -FX_ONE;
            step_grid->z  = -FX_ONE;
            break;
        case 4:
        case 0x81:
            step_world->x = -FX_ONE;
            step_grid->x  = -FX_ONE;
            break;
        case 8:
        case 0x82:
            step_world->x = FX_ONE;
            step_grid->x  = FX_ONE;
            break;
        case 0x83:
            step_world->z = 0x0DDB;
            step_world->x = -0x800;
            step_grid->z  = FX_ONE;
            if (parity == 0) step_grid->x = -FX_ONE;
            break;
        case 0x84:
            step_world->z = 0x0DDB;
            step_world->x = 0x800;
            step_grid->z  = FX_ONE;
            if (parity != 0) step_grid->x = FX_ONE;
            break;
        case 0x85:
            step_world->z = -0x0DDB;
            step_world->x = -0x800;
            step_grid->z  = -FX_ONE;
            if (parity == 0) step_grid->x = -FX_ONE;
            break;
        case 0x86:
            step_world->z = -0x0DDB;
            step_world->x = 0x800;
            step_grid->z  = -FX_ONE;
            if (parity != 0) step_grid->x = FX_ONE;
            break;
        case 0x2000:
            flip = 1;
            break;
        default:
            break;
    }

    if (pos->y == 0) {
        step_world->x = -step_world->x;
        step_world->y = -step_world->y;
        step_world->z = -step_world->z;
        step_world->w = FX_ONE;
        step_grid->x  = -step_grid->x;
        step_grid->y  = -step_grid->y;
        step_grid->z  = -step_grid->z;
        step_grid->w  = FX_ONE;
    }

    TFixed nx = pos->x + step_grid->x;
    TFixed nz = pos->z + step_grid->z;

    switch (a->iArenaShape) {
        case 3:
        case 4:
        case 6:
        case 7:
        case 9:
            if (nz < -FX_ONE || nz > (a->iHeight << 12)) flip = 1;
            if (nx < -FX_ONE || nx > (a->iWidth << 12))  flip = 1;
            break;
        default:
            break;
    }

    if (flip) {
        step_world->x = step_grid->x = 0;
        step_world->z = step_grid->z = 0;
        if (pos->y == FX_ONE) {
            step_world->y = -2 * FX_ONE;
            step_grid->y  = -FX_ONE;
        } else {
            step_world->y = 2 * FX_ONE;
            step_grid->y  = FX_ONE;
        }
    }
}

/* sub_1003EF38 */
int32_t arena_is_oob(const CArena *a, const TVector4 *pos) {
    switch (a->iArenaShape) {
        case 3:
        case 4:
        case 6:
        case 7:
        case 9:
            if (pos->z < 0 || pos->z >= (a->iHeight << 12)) return 1;
            if (pos->x < 0 || pos->x >= (a->iWidth << 12))  return 1;
            return 0;
        default:
            return 0;
    }
}

/* ================= Quadtree Visibility & Tile/Wall Batch Rendering ================= */

/* sub_1003EFDC */
static void arena_collect_quad_leaves(Cpu *cpu, CArena *a, uint32_t arena_va, uint32_t rend_va, uint32_t node_va) {
    CQuadNode *node = GUEST_PTR(CQuadNode, node_va);
    if (node->iDepth > 1) {
        if (call_guest_fn(cpu, 0x1006E57Cu, node_va, arena_va, rend_va, 0) != 0) return;
    }
    if (!node->iIsLeaf) {
        arena_collect_quad_leaves(cpu, a, arena_va, rend_va, node->iChildren[0]);
        arena_collect_quad_leaves(cpu, a, arena_va, rend_va, node->iChildren[1]);
        arena_collect_quad_leaves(cpu, a, arena_va, rend_va, node->iChildren[2]);
        arena_collect_quad_leaves(cpu, a, arena_va, rend_va, node->iChildren[3]);
    } else if (a->iDrawTiles) {
        linkedlist_push_front(a->iVisibleLeaves, node_va);
    }
}

static inline void push_tri_idx(uint32_t **idxp, uint32_t **colp,
                                uint32_t i0, uint32_t i1, uint32_t i2, uint32_t col) {
    uint32_t *ip = *idxp;
    ip[0] = i0; ip[1] = i1; ip[2] = i2;
    *idxp = ip + 3;
    *(*colp)++ = col;
}

/* sub_1003F22C */
static void arena_draw_tiles(Cpu *cpu, CArena *a, uint32_t arena_va, CRenderer3D *rend, uint32_t rend_va) {
    CLinkedList *vis_list = GUEST_PTR(CLinkedList, a->iVisibleLeaves);
    linkedlist_clear(a->iVisibleLeaves);
    arena_collect_quad_leaves(cpu, a, arena_va, rend_va, a->iQuadTree + 0x0Cu);

    bool filled = (a->iWireframe == 0);
    const uint32_t *flags_arr = GUEST_PTR(const uint32_t, a->iTileFlags);
    const uint32_t *color_arr = GUEST_PTR(const uint32_t, a->iTileColors);

    const uint32_t *cur_flags, *other_flags, *cur_colors;
    const uint32_t *pal;
    int32_t plane_stride = a->iWidth * a->iHeight;
    if (a->iCurrentSide == 0) {
        cur_flags   = flags_arr;
        cur_colors  = color_arr;
        other_flags = flags_arr + plane_stride;
        pal         = kWallPaletteTop;
    } else {
        cur_flags   = flags_arr + plane_stride;
        cur_colors  = color_arr + plane_stride;
        other_flags = flags_arr;
        pal         = kWallPaletteBot;
    }

    uint32_t link_va = vis_list->iHead;
    while (link_va != 0) {
        CLinkNode *link = GUEST_PTR(CLinkNode, link_va);
        const CQuadNode *leaf = GUEST_PTR(const CQuadNode, link->iData);

        TMatrix4x4 matZ, matXZ, matScale75, matTmp, matY, matScale70;
        mat4_identity(&matZ);
        mat4_identity(&matXZ);
        mat4_identity(&matScale75);
        mat4_identity(&matTmp);
        mat4_identity(&matY);
        mat4_set_scale(&matScale75, 0x0C00); /* 0.75 */
        memset(&matScale70, 0, sizeof(matScale70));
        mat4_set_scale(&matScale70, 0x0B33); /* 0.70 */

        TVector4 world_pos = { 0, 0, 0, FX_ONE };
        TVector4 grid_pos  = { 0, 0, 0, FX_ONE };

        a->iFloorMesh.iMat.iFlags        = 0;
        a->iFloorMesh.iDesc.iNumIndices  = 0;
        a->iFloorMesh.iDesc.iNumVerts    = 0;
        a->iGlowMesh.iMat.iFlags         = 0;
        a->iGlowMesh.iDesc.iNumIndices   = 0;
        a->iGlowMesh.iDesc.iNumVerts     = 0;
        a->iPyramidMesh.iMat.iFlags      = 0;
        a->iPyramidMesh.iDesc.iNumIndices = 0;
        a->iPyramidMesh.iDesc.iNumVerts  = 0;
        a->iWallMesh.iMat.iFlags         = 0;
        a->iWallMesh.iDesc.iNumIndices   = 0;
        a->iWallMesh.iDesc.iNumVerts     = 0;
        a->iNumVisPickups                = 0;

        if (a->iGridType == 3) {
            /* Hexagonal grid */
            int32_t floor_mode = filled ? 0x61 : 0x261;
            a->iFloorMesh.iDesc.iMode = floor_mode;
            a->iGlowMesh.iDesc.iMode  = floor_mode;

            for (int32_t lz = 0; lz < 4; lz++) {
                TFixed tz = leaf->iGridPos.z + (lz << 12);
                grid_pos.z = tz;
                if (tz >= (a->iHeight << 12)) continue;

                int32_t tile_idx = fx_trunc_int(leaf->iGridPos.x + ((a->iWidth * fx_trunc_int(tz)) << 12));
                for (int32_t lx = 0; lx < 4; lx++) {
                    grid_pos.x = leaf->iGridPos.x + (lx << 12);
                    grid_pos.z = leaf->iGridPos.z + (lz << 12);
                    if (grid_pos.x >= (a->iWidth << 12)) continue;

                    uint32_t col = filled ? cur_colors[tile_idx] : 0x0888u;
                    uint32_t oflags = other_flags[tile_idx];
                    uint32_t cflags = cur_flags[tile_idx];
                    tile_idx++;
                    if (g_torus_off_x != 0 || g_torus_off_z != 0) {
                        cflags &= ~0x0F000000u; /* don't ghost snake-body floor highlight on distant wrap copies */
                    } else if (g_interp_subframe && (cflags & 0x0F000000u)) {
                        cflags &= ~interp_suppressed_tile_bits(a->iCurrentSide, grid_pos.x, grid_pos.z);
                    }

                    if (cflags & 0x400000u) continue;
                    if (cflags & 0x10000u) {
                        a->iVisPickupIds[a->iNumVisPickups++] = cflags & 0x7FFu;
                    }
                    if (oflags & 0x10000u) {
                        a->iVisPickupIds[a->iNumVisPickups++] = oflags & 0x7FFu;
                    }

                    arena_grid_to_world(a, &world_pos, &grid_pos);
                    arena_set_curve_matrix_z(a, &matZ, world_pos.z);

                    if (a->iWallStyle == 3 && (cflags & 0x20000u)) {
                        const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                        mat4_mul(&matXZ, mx, &matZ);
                        matY.m[1][1] = (a->iCurrentSide == 0) ? -0x800 : 0x800;
                        TMatrix4x4 m_wall;
                        mat4_mul(&m_wall, &matY, &matXZ);
                        matXZ = m_wall;

                        if (cflags & 0x100u) {
                            /* Hex pyramid wall */
                            int32_t vbase = a->iPyramidMesh.iDesc.iNumVerts;
                            TVector4 *vp = &a->iPyramidMesh.iVerts[vbase];
                            a->iPyramidMesh.iDesc.iNumVerts = vbase + 7;

                            uint32_t *ip = &a->iPyramidMesh.iIndices[a->iPyramidMesh.iDesc.iNumIndices];
                            a->iPyramidMesh.iDesc.iNumIndices += 18;

                            uint32_t *cp = &a->iPyramidMesh.iColors[a->iPyramidMesh.iMat.iFlags];
                            a->iPyramidMesh.iMat.iFlags += 6;

                            for (int k = 0; k < 7; k++) {
                                mat4_mul_vec4(&matXZ, &vp[k], &a->iHexVerts[k]);
                            }
                            uint32_t b = (uint32_t)vbase;
                            push_tri_idx(&ip, &cp, b + 0, b + 1, b + 6, pal[17]);
                            push_tri_idx(&ip, &cp, b + 1, b + 3, b + 6, pal[16]);
                            push_tri_idx(&ip, &cp, b + 3, b + 5, b + 6, pal[15]);
                            push_tri_idx(&ip, &cp, b + 5, b + 4, b + 6, pal[20]);
                            push_tri_idx(&ip, &cp, b + 4, b + 2, b + 6, pal[19]);
                            push_tri_idx(&ip, &cp, b + 2, b + 0, b + 6, pal[18]);
                        } else {
                            /* Hex block wall */
                            int32_t vbase = a->iWallMesh.iDesc.iNumVerts;
                            TVector4 *vp = &a->iWallMesh.iVerts[vbase];
                            a->iWallMesh.iDesc.iNumVerts = vbase + 12;

                            uint32_t *ip = &a->iWallMesh.iIndices[a->iWallMesh.iDesc.iNumIndices];
                            uint32_t *cp = &a->iWallMesh.iColors[a->iWallMesh.iMat.iFlags];

                            for (int k = 0; k < 6; k++) mat4_mul_vec4(&matXZ, &vp[k],     &a->iHexVerts[k]);
                            for (int k = 0; k < 6; k++) mat4_mul_vec4(&matXZ, &vp[k + 6], &a->iHexVerts[k + 7]);

                            uint32_t b = (uint32_t)vbase;
                            if (cflags & 0x02u) {
                                push_tri_idx(&ip, &cp, b + 0, b + 1, b + 6, pal[11]);
                                push_tri_idx(&ip, &cp, b + 6, b + 1, b + 7, pal[11]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x10u) {
                                push_tri_idx(&ip, &cp, b + 1, b + 3, b + 7, pal[10]);
                                push_tri_idx(&ip, &cp, b + 9, b + 7, b + 3, pal[10]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x04u) {
                                push_tri_idx(&ip, &cp, b + 3, b + 11, b + 9, pal[9]);
                                push_tri_idx(&ip, &cp, b + 3, b + 5,  b + 11, pal[9]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x01u) {
                                push_tri_idx(&ip, &cp, b + 5,  b + 10, b + 11, pal[14]);
                                push_tri_idx(&ip, &cp, b + 10, b + 5,  b + 4,  pal[14]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x08u) {
                                push_tri_idx(&ip, &cp, b + 10, b + 2, b + 8, pal[13]);
                                push_tri_idx(&ip, &cp, b + 10, b + 4, b + 2, pal[13]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x20u) {
                                push_tri_idx(&ip, &cp, b + 0, b + 8, b + 2, pal[12]);
                                push_tri_idx(&ip, &cp, b + 0, b + 6, b + 8, pal[12]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            /* Top cap (4 triangles) */
                            push_tri_idx(&ip, &cp, b + 8, b + 6, b + 7,  pal[0]);
                            push_tri_idx(&ip, &cp, b + 8, b + 7, b + 9,  pal[0]);
                            push_tri_idx(&ip, &cp, b + 8, b + 9, b + 10, pal[0]);
                            push_tri_idx(&ip, &cp, b + 9, b + 11, b + 10, pal[0]);
                            a->iWallMesh.iDesc.iNumIndices += 12;
                            a->iWallMesh.iMat.iFlags += 4;
                        }
                    } else {
                        /* Hex floor tile */
                        TVector4 *vp;
                        uint32_t *cp;
                        if (cflags & 0xC0000u) {
                            const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                            mat4_mul(&matTmp, &a->iPulseScaleMat, mx);
                            mat4_mul(&matXZ, &matTmp, &matZ);
                            vp = &a->iGlowMesh.iVerts[a->iGlowMesh.iDesc.iNumVerts];
                            a->iGlowMesh.iDesc.iNumVerts += 6;
                            cp = &a->iGlowMesh.iColors[a->iGlowMesh.iMat.iFlags++];
                            col = (cflags & 0x80000u) ? a->iPulseRed : a->iPulseGreen;
                        } else if (cflags & 0x300000u) {
                            const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                            if (cflags & 0x0F000000u) {
                                mat4_mul(&matXZ, mx, &matZ);
                                col = brighten_rgb12_mul2(col);
                            } else {
                                mat4_mul(&matTmp, &matScale75, mx);
                                mat4_mul(&matXZ, &matTmp, &matZ);
                            }
                            vp = &a->iGlowMesh.iVerts[a->iGlowMesh.iDesc.iNumVerts];
                            a->iGlowMesh.iDesc.iNumVerts += 6;
                            cp = &a->iGlowMesh.iColors[a->iGlowMesh.iMat.iFlags++];
                        } else {
                            const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                            if (cflags & 0x0F000000u) {
                                col = brighten_rgb12_mul15(col);
                                mat4_mul(&matTmp, &matScale70, mx);
                            } else {
                                mat4_mul(&matTmp, &matScale75, mx);
                            }
                            mat4_mul(&matXZ, &matTmp, &matZ);
                            vp = &a->iFloorMesh.iVerts[a->iFloorMesh.iDesc.iNumVerts];
                            a->iFloorMesh.iDesc.iNumVerts += 6;
                            cp = &a->iFloorMesh.iColors[a->iFloorMesh.iMat.iFlags++];
                        }

                        mat4_mul_vec4(&matXZ, &vp[0], &a->iHexVerts[0]);
                        mat4_mul_vec4(&matXZ, &vp[1], &a->iHexVerts[1]);
                        mat4_mul_vec4(&matXZ, &vp[2], &a->iHexVerts[3]);
                        mat4_mul_vec4(&matXZ, &vp[3], &a->iHexVerts[5]);
                        mat4_mul_vec4(&matXZ, &vp[4], &a->iHexVerts[4]);
                        mat4_mul_vec4(&matXZ, &vp[5], &a->iHexVerts[2]);
                        *cp = col;
                    }
                }
            }
        } else if (a->iGridType != 0) {
            /* Square grid */
            int32_t floor_mode = filled ? 0x41 : 0x241;
            a->iFloorMesh.iDesc.iMode = floor_mode;
            a->iGlowMesh.iDesc.iMode  = floor_mode;

            for (int32_t lz = 0; lz < 4; lz++) {
                TFixed tz = leaf->iGridPos.z + (lz << 12);
                grid_pos.z = tz;
                if (tz >= (a->iHeight << 12)) continue;

                int32_t tile_idx = fx_trunc_int(leaf->iGridPos.x + ((a->iWidth * fx_trunc_int(tz)) << 12));
                for (int32_t lx = 0; lx < 4; lx++) {
                    grid_pos.x = leaf->iGridPos.x + (lx << 12);
                    grid_pos.z = leaf->iGridPos.z + (lz << 12);
                    if (grid_pos.x >= (a->iWidth << 12)) continue;

                    uint32_t col = filled ? cur_colors[tile_idx] : 0x0888u;
                    uint32_t oflags = other_flags[tile_idx];
                    uint32_t cflags = cur_flags[tile_idx];
                    tile_idx++;
                    if (g_torus_off_x != 0 || g_torus_off_z != 0) {
                        cflags &= ~0x0F000000u; /* don't ghost snake-body floor highlight on distant wrap copies */
                    } else if (g_interp_subframe && (cflags & 0x0F000000u)) {
                        cflags &= ~interp_suppressed_tile_bits(a->iCurrentSide, grid_pos.x, grid_pos.z);
                    }

                    if (cflags & 0x400000u) continue;
                    if (cflags & 0x10000u) {
                        a->iVisPickupIds[a->iNumVisPickups++] = cflags & 0x7FFu;
                    }
                    if (oflags & 0x10000u) {
                        a->iVisPickupIds[a->iNumVisPickups++] = oflags & 0x7FFu;
                    }

                    arena_grid_to_world(a, &world_pos, &grid_pos);
                    arena_set_curve_matrix_z(a, &matZ, world_pos.z);

                    if (a->iWallStyle == 3 && (cflags & 0x20000u)) {
                        const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                        mat4_mul(&matXZ, mx, &matZ);
                        matY.m[1][1] = (a->iCurrentSide == 0) ? -0x800 : 0x800;
                        TMatrix4x4 m_wall;
                        mat4_mul(&m_wall, &matY, &matXZ);
                        matXZ = m_wall;

                        if (cflags & 0x100u) {
                            /* Square pyramid wall */
                            int32_t vbase = a->iPyramidMesh.iDesc.iNumVerts;
                            TVector4 *vp = &a->iPyramidMesh.iVerts[vbase];
                            a->iPyramidMesh.iDesc.iNumVerts = vbase + 5;

                            uint32_t *ip = &a->iPyramidMesh.iIndices[a->iPyramidMesh.iDesc.iNumIndices];
                            a->iPyramidMesh.iDesc.iNumIndices += 12;

                            uint32_t *cp = &a->iPyramidMesh.iColors[a->iPyramidMesh.iMat.iFlags];
                            a->iPyramidMesh.iMat.iFlags += 4;

                            for (int k = 0; k < 5; k++) {
                                mat4_mul_vec4(&matXZ, &vp[k], &a->iSquareVerts[k]);
                            }
                            uint32_t b = (uint32_t)vbase;
                            push_tri_idx(&ip, &cp, b + 0, b + 4, b + 1, pal[7]);
                            push_tri_idx(&ip, &cp, b + 1, b + 4, b + 2, pal[8]);
                            push_tri_idx(&ip, &cp, b + 2, b + 4, b + 3, pal[5]);
                            push_tri_idx(&ip, &cp, b + 3, b + 4, b + 0, pal[6]);
                        } else {
                            /* Square block wall */
                            int32_t vbase = a->iWallMesh.iDesc.iNumVerts;
                            TVector4 *vp = &a->iWallMesh.iVerts[vbase];
                            a->iWallMesh.iDesc.iNumVerts = vbase + 8;

                            uint32_t *ip = &a->iWallMesh.iIndices[a->iWallMesh.iDesc.iNumIndices];
                            uint32_t *cp = &a->iWallMesh.iColors[a->iWallMesh.iMat.iFlags];

                            for (int k = 0; k < 4; k++) mat4_mul_vec4(&matXZ, &vp[k],     &a->iSquareVerts[k]);
                            for (int k = 0; k < 4; k++) mat4_mul_vec4(&matXZ, &vp[k + 4], &a->iSquareVerts[k + 5]);

                            uint32_t b = (uint32_t)vbase;
                            if (cflags & 0x08u) {
                                push_tri_idx(&ip, &cp, b + 0, b + 5, b + 1, pal[3]);
                                push_tri_idx(&ip, &cp, b + 0, b + 4, b + 5, pal[3]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x01u) {
                                push_tri_idx(&ip, &cp, b + 1, b + 5, b + 2, pal[4]);
                                push_tri_idx(&ip, &cp, b + 2, b + 5, b + 6, pal[4]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x04u) {
                                push_tri_idx(&ip, &cp, b + 2, b + 6, b + 7, pal[1]);
                                push_tri_idx(&ip, &cp, b + 2, b + 7, b + 3, pal[1]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            if (cflags & 0x02u) {
                                push_tri_idx(&ip, &cp, b + 3, b + 7, b + 4, pal[2]);
                                push_tri_idx(&ip, &cp, b + 3, b + 4, b + 0, pal[2]);
                                a->iWallMesh.iDesc.iNumIndices += 6;
                                a->iWallMesh.iMat.iFlags += 2;
                            }
                            /* Top cap (2 triangles) */
                            push_tri_idx(&ip, &cp, b + 4, b + 7, b + 6, pal[0]);
                            push_tri_idx(&ip, &cp, b + 4, b + 6, b + 5, pal[0]);
                            a->iWallMesh.iDesc.iNumIndices += 6;
                            a->iWallMesh.iMat.iFlags += 2;
                        }
                    } else {
                        /* Square floor tile */
                        TVector4 *vp;
                        uint32_t *cp;
                        if (cflags & 0xC0000u) {
                            const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                            mat4_mul(&matTmp, &a->iPulseScaleMat, mx);
                            mat4_mul(&matXZ, &matTmp, &matZ);
                            vp = &a->iGlowMesh.iVerts[a->iGlowMesh.iDesc.iNumVerts];
                            a->iGlowMesh.iDesc.iNumVerts += 4;
                            cp = &a->iGlowMesh.iColors[a->iGlowMesh.iMat.iFlags++];
                            col = (cflags & 0x80000u) ? a->iPulseRed : a->iPulseGreen;
                        } else if (cflags & 0x300000u) {
                            const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                            if (cflags & 0x0F000000u) {
                                mat4_mul(&matXZ, mx, &matZ);
                                col = brighten_rgb12_mul2(col);
                            } else {
                                mat4_mul(&matTmp, &matScale75, mx);
                                mat4_mul(&matXZ, &matTmp, &matZ);
                            }
                            vp = &a->iGlowMesh.iVerts[a->iGlowMesh.iDesc.iNumVerts];
                            a->iGlowMesh.iDesc.iNumVerts += 4;
                            cp = &a->iGlowMesh.iColors[a->iGlowMesh.iMat.iFlags++];
                        } else {
                            const TMatrix4x4 *mx = GUEST_PTR(const TMatrix4x4, arena_get_curve_matrix_x(a, arena_va, world_pos.x));
                            if (cflags & 0x0F000000u) {
                                col = brighten_rgb12_mul15(col);
                                mat4_mul(&matTmp, &matScale70, mx);
                            } else {
                                mat4_mul(&matTmp, &matScale75, mx);
                            }
                            mat4_mul(&matXZ, &matTmp, &matZ);
                            vp = &a->iFloorMesh.iVerts[a->iFloorMesh.iDesc.iNumVerts];
                            a->iFloorMesh.iDesc.iNumVerts += 4;
                            cp = &a->iFloorMesh.iColors[a->iFloorMesh.iMat.iFlags++];
                        }

                        mat4_mul_vec4(&matXZ, &vp[0], &a->iSquareVerts[2]);
                        mat4_mul_vec4(&matXZ, &vp[1], &a->iSquareVerts[1]);
                        mat4_mul_vec4(&matXZ, &vp[2], &a->iSquareVerts[0]);
                        mat4_mul_vec4(&matXZ, &vp[3], &a->iSquareVerts[3]);
                        *cp = col;
                    }
                }
            }
        }

        /* Submit this leaf's 4 geometry batches */
        mat4_identity(&rend->iModelMatrix);
        rend->iWindingMode    = 0;
        rend->iFogEnabled     = 1;
        rend->iSaveWorldVerts = 0;

        rend_draw_primitives(rend, a->iFloorMesh.iDesc.iMode,
                             GUEST_PTR(const TVector4, a->iFloorMesh.iDesc.iVerts),
                             a->iFloorMesh.iDesc.iNumVerts,
                             GUEST_PTR(const TRendMaterial, a->iFloorMesh.iDesc.iMaterial));

        rend->iFogEnabled = 0;
        rend_draw_primitives(rend, a->iGlowMesh.iDesc.iMode,
                             GUEST_PTR(const TVector4, a->iGlowMesh.iDesc.iVerts),
                             a->iGlowMesh.iDesc.iNumVerts,
                             GUEST_PTR(const TRendMaterial, a->iGlowMesh.iDesc.iMaterial));

        rend->iWindingMode    = (a->iCurrentSide == 1) ? 2 : 1;
        rend->iFogEnabled     = 1;
        rend->iSaveWorldVerts = 0;

        rend_draw_mesh_desc(rend, rend_va, &a->iPyramidMesh.iDesc);
        rend_draw_mesh_desc(rend, rend_va, &a->iWallMesh.iDesc);

        rend->iSaveWorldVerts = 1;

        if (a->iDrawPickups) {
            const uint32_t *pickups = GUEST_PTR(const uint32_t, a->iPickups);
            for (int32_t i = 0; i < a->iNumVisPickups; i++) {
                uint32_t p_va = pickups[a->iVisPickupIds[i]];
                if (p_va) {
                    uint32_t vtbl = mem_r32(p_va);
                    call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), p_va, rend_va, 0, 0);
                }
            }
        }

        link_va = link->iNext;
    }
}

/* sub_1003F08C */
static void arena_draw(Cpu *cpu, CArena *a, uint32_t arena_va, CRenderer3D *rend, uint32_t rend_va) {
    rend->iFogEnabled = 1;
    rend_set_z_bias(rend, 0);
    g_torus_off_x = 0;
    g_torus_off_z = 0;

    if (a->iArenaShape == 2 && (a->iHeight <= 31 || a->iWidth <= 31)) {
        TFixed saved_x = a->iCenterPos.x;
        TFixed saved_z = a->iCenterPos.z;
        arena_draw_tiles(cpu, a, arena_va, rend, rend_va);
        a->iCenterPos.x = saved_x;
        a->iCenterPos.z = saved_z;
    } else {
        arena_draw_tiles(cpu, a, arena_va, rend, rend_va);
    }

    /* HD Fog Seamless Toroidal Wrapping: render adjacent wrapped copies on flat toroidal arenas
     * (16x16 / 24x24 / 32x32, shape == 2, excluding Arena Preview state 13) so widescreen sides
     * and the far horizon dissolve smoothly into fog with zero toroidal wrap seam pop-in. */
    if (g_cfg.hd_renderer && g_cfg.hd_fog && gl_renderer_is_ready() &&
        a->iArenaShape == 2 && a->iWidth > 0 && a->iHeight > 0 &&
        (a->iWidth <= 32 || a->iHeight <= 32) &&
        mem_r32(a->iEngine + ENG_OFF_STATE) != 13u) {
        TFixed span_x = a->iWidth << 13;
        TFixed z_span = a->iHeight << 12;
        if (a->iGridType == 3) z_span = fx_mul(z_span, 0x0DDB);
        TFixed span_z = z_span << 1;

        for (int oz = -1; oz <= 1; oz++) {
            for (int ox = -1; ox <= 1; ox++) {
                if (ox == 0 && oz == 0) continue;
                g_torus_off_x = ox * span_x;
                g_torus_off_z = oz * span_z;
                arena_draw_tiles(cpu, a, arena_va, rend, rend_va);
            }
        }
        g_torus_off_x = 0;
        g_torus_off_z = 0;
    }

    rend_set_z_bias(rend, 0);

    const uint32_t *pickups = GUEST_PTR(const uint32_t, a->iPickups);
    for (int i = 0; i < 512; i++) {
        uint32_t p_va = pickups[i];
        if (p_va && mem_r8(p_va + 0x35u) != 0) {
            uint32_t vtbl = mem_r32(p_va);
            call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), p_va, rend_va, 0, 0);
        }
    }

    if (a->iNumDynamicObjs > 0) {
        const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            uint32_t obj = objs[i];
            uint32_t vtbl = mem_r32(obj + 0x2DCu);
            call_guest_fn(cpu, mem_r32(vtbl + 0x10u), obj, rend_va, 0, 0);
        }
    }

    if (a->iWorldAnims) {
        for (int i = 0; i < 64; i++) {
            uint32_t wa = a->iWorldAnims + (uint32_t)i * 0x94u;
            if (mem_r8(wa + 0x80u) != 0) {
                uint32_t vtbl = mem_r32(wa + 0x1Cu);
                call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), wa, rend_va, 0, 0);
            }
        }
    }
}

/* ================= Update, Pickups, Triggers & Tile Ops ================= */

static int32_t arena_collect_pickup_id(Cpu *cpu, CArena *a, int32_t id);

/* sub_10041524 */
static void arena_update(Cpu *cpu, CArena *a, uint32_t arena_va, uint32_t engine_arg) {
    arena_update_curve_matrices(a);

    if (a->iPulseDir != 0) {
        a->iPulseVal += 0x200;
        if (a->iPulseVal >= FX_ONE) {
            a->iPulseVal = FX_ONE;
            a->iPulseDir = 0;
        }
    } else {
        a->iPulseVal -= 0x200;
        if ((float)a->iPulseVal <= 2048.0f) {
            a->iPulseVal = 0x800;
            a->iPulseDir = 1;
        }
    }

    int32_t pulse_n = fx_trunc_int(fx_mul(0xF000, a->iPulseVal));
    a->iPulseGreen = (uint32_t)(pulse_n << 4);
    a->iPulseRed   = (uint32_t)(pulse_n << 8);
    mat4_set_scale(&a->iPulseScaleMat, (a->iPulseVal + 0x800) >> 1);

    if (a->iWorldAnims) {
        for (int i = 0; i < 64; i++) {
            uint32_t wa = a->iWorldAnims + (uint32_t)i * 0x94u;
            if (mem_r8(wa + 0x80u) != 0) {
                uint32_t vtbl = mem_r32(wa + 0x1Cu);
                call_guest_fn(cpu, mem_r32(vtbl + 0x18u), wa, arena_va, 0, 0);
            }
        }
    }

    uint32_t *pickups = GUEST_PTR(uint32_t, a->iPickups);
    int32_t  *timers  = GUEST_PTR(int32_t,  a->iPickupTimers);
    uint32_t *tflags  = GUEST_PTR(uint32_t, a->iTileFlags);

    for (int32_t i = 0; i < 512; i++) {
        uint32_t p_va = pickups[i];
        if (!p_va) continue;
        CPickup *p = GUEST_PTR(CPickup, p_va);

        if (p->iDead != 0) {
            int32_t ptype = p->iType;
            int32_t idx = (ptype > 0) ? (((ptype - 1) & 0xF000) >> 12) : -1;
            if ((uint32_t)idx <= 15u) {
                a->iPickupCounts[idx]--;
                if (a->iPickupCounts[idx] < 0) a->iPickupCounts[idx] = 0;
            }
            call_vdtor(cpu, p_va, 0u, 3u);
            pickups[i] = 0;
            timers[i] = -1;
            continue;
        }

        if (p->iCollected != 0) {
            call_guest_fn(cpu, 0x1006DB10u, p_va, arena_va, 0, 0);
            continue;
        }

        uint32_t f = arena_get_tile_flags(a, &p->iGridPos);
        if (f & 0x20000u) {
            arena_collect_pickup_id(cpu, a, i);
            p->iDead = 0;
            p->iCollected = 1;
            timers[i] = 0;
            continue;
        }

        if (timers[i] == 0) {
            arena_collect_pickup_id(cpu, a, i);
            continue;
        }

        if (timers[i] > 0) {
            timers[i]--;
            if (timers[i] <= 8) {
                p->iSpawnScale = (timers[i] << 12) / 8;
            }
        }

        if (!(f & 0x800u)) {
            uint32_t masked = f & 0x0001FFFFu;
            uint32_t expected = (uint32_t)p->iType | (uint32_t)i;
            if (masked != expected) {
                int32_t gx = fx_trunc_int(p->iGridPos.x);
                int32_t gy = fx_trunc_int(p->iGridPos.y);
                int32_t gz = fx_trunc_int(p->iGridPos.z);
                if (gy < 0) gy = 0;
                int32_t tidx = (a->iHeight * gy + gz) * a->iWidth + gx;
                tflags[tidx] = (tflags[tidx] & ~0x1FFFFu) | expected;
            }
        }

        call_guest_fn(cpu, 0x1006DB10u, p_va, arena_va, 0, 0);
    }

    if (a->iNumDynamicObjs > 0) {
        const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            uint32_t obj = objs[i];
            uint32_t vtbl = mem_r32(obj + 0x2DCu);
            call_guest_fn(cpu, mem_r32(vtbl + 0x14u), obj, arena_va, 0, 0);
        }
    }

    if (a->iNumScriptables > 0 && a->iScriptables) {
        const uint32_t *scrs = GUEST_PTR(const uint32_t, a->iScriptables);
        for (int32_t i = 0; i < a->iNumScriptables; i++) {
            uint32_t sc = scrs[i];
            if (sc) {
                uint32_t vtbl = mem_r32(sc + 0x0Cu);
                call_guest_fn(cpu, mem_r32(vtbl + 0x0Cu), sc, 0, 0, 0);
            }
        }
    }

    if (a->iTriggers) {
        for (int32_t i = 0; i < a->iNumTriggers; i++) {
            uint32_t trig = a->iTriggers + (uint32_t)i * 0x40u;
            if (a->iWireframe) {
                call_guest_fn(cpu, 0x1007DD18u, trig, engine_arg, 0, 0);
                continue;
            }
            if (mem_r8(trig + 0x28u) == 0 || mem_r32(trig + 0x24u) == 0) continue;
            call_guest_fn(cpu, 0x1007DD24u, trig, engine_arg, 0, 0);
            if (mem_r8(trig + 0x38u) == 0) continue;
            call_guest_fn(cpu, 0x1007DE0Cu, trig, 0, arena_va, engine_arg);

            uint32_t links_va = mem_r32(trig + 0x0Cu);
            if (!links_va) continue;
            int32_t link_mode = (int32_t)mem_r32(trig + 0x14u);
            int32_t num_links = (int32_t)mem_r32(trig + 0x10u);

            switch (link_mode) {
                case 1: {
                    int32_t pick = 0;
                    if (num_links > 1) {
                        pick = symbian_math_rand(a->iEngine + 0x1D08u) % num_links;
                    }
                    uint32_t target_id = mem_r32(links_va + (uint32_t)pick * 4u);
                    for (int32_t j = 0; j < a->iNumTriggers; j++) {
                        uint32_t tj = a->iTriggers + (uint32_t)j * 0x40u;
                        if (mem_r32(tj + 8u) == target_id) {
                            call_guest_fn(cpu, 0x1007DE0Cu, tj, 1, arena_va, engine_arg);
                        }
                    }
                    break;
                }
                case 2:
                    for (int32_t k = 0; k < num_links; k++) {
                        uint32_t target_id = mem_r32(links_va + (uint32_t)k * 4u);
                        for (int32_t j = 0; j < a->iNumTriggers; j++) {
                            uint32_t tj = a->iTriggers + (uint32_t)j * 0x40u;
                            if (mem_r32(tj + 8u) == target_id) {
                                call_guest_fn(cpu, 0x1007DE0Cu, tj, 1, arena_va, engine_arg);
                            }
                        }
                    }
                    break;
                case 3:
                    for (int32_t k = 0; k < num_links; k++) {
                        uint32_t target_id = mem_r32(links_va + (uint32_t)k * 4u);
                        for (int32_t j = 0; j < a->iNumTriggers; j++) {
                            uint32_t tj = a->iTriggers + (uint32_t)j * 0x40u;
                            if (mem_r32(tj + 8u) == target_id) {
                                call_guest_fn(cpu, 0x1007DE0Cu, tj, 0, arena_va, engine_arg);
                            }
                        }
                    }
                    break;
                case 4:
                    for (int32_t k = 0; k < num_links; k++) {
                        uint32_t target_id = mem_r32(links_va + (uint32_t)k * 4u);
                        for (int32_t j = 0; j < a->iNumTriggers; j++) {
                            uint32_t tj = a->iTriggers + (uint32_t)j * 0x40u;
                            if (mem_r32(tj + 8u) == target_id) {
                                call_guest_fn(cpu, 0x1007DE0Cu, tj, 0, arena_va, engine_arg);
                                mem_w8(tj + 0x28u, 0);
                            }
                        }
                    }
                    break;
                default:
                    break;
            }
        }
    } else if (a->iNumScriptables > 0 && a->iScriptables) {
        const uint32_t *scrs = GUEST_PTR(const uint32_t, a->iScriptables);
        for (int32_t i = 0; i < a->iNumScriptables; i++) {
            uint32_t sc = scrs[i];
            if (sc && mem_r8(sc + 4u) != 0) {
                uint32_t vtbl = mem_r32(sc + 0x0Cu);
                call_guest_fn(cpu, mem_r32(vtbl + 8u), sc, 0, 0, 0);
            }
        }
    }
}

/* sub_10042180 */
uint32_t arena_get_tile_flags(const CArena *a, const TVector4 *pos) {
    if (pos->x < 0 || pos->z < 0 ||
        pos->x >= (a->iWidth << 12) || pos->z >= (a->iHeight << 12)) {
        return 0;
    }
    int32_t gy = fx_trunc_int(pos->y);
    if (gy < 0) gy = 0;
    int32_t gx = fx_trunc_int(pos->x);
    int32_t gz = fx_trunc_int(pos->z);
    int32_t idx = (a->iHeight * gy + gz) * a->iWidth + gx;
    const uint32_t *flags = GUEST_PTR(const uint32_t, a->iTileFlags);
    uint32_t v = flags[idx];
    return (a->iWallStyle == 3) ? v : (v & ~0x20000u);
}

/* sub_10042240 */
void arena_or_tile_flags(CArena *a, uint32_t mask, const TVector4 *pos) {
    if (pos->x < 0 || pos->z < 0 ||
        pos->x >= (a->iWidth << 12) || pos->z >= (a->iHeight << 12)) {
        return;
    }
    int32_t gy = fx_trunc_int(pos->y);
    if (gy < 0) gy = 0;
    int32_t gx = fx_trunc_int(pos->x);
    int32_t gz = fx_trunc_int(pos->z);
    int32_t idx = (a->iHeight * gy + gz) * a->iWidth + gx;
    uint32_t *flags = GUEST_PTR(uint32_t, a->iTileFlags);
    flags[idx] |= mask;
}

/* sub_100422E4 */
void arena_clear_tile_flags(CArena *a, uint32_t mask, const TVector4 *pos) {
    if (pos->x < 0 || pos->z < 0 ||
        pos->x >= (a->iWidth << 12) || pos->z >= (a->iHeight << 12)) {
        return;
    }
    int32_t gy = fx_trunc_int(pos->y);
    if (gy < 0) gy = 0;
    int32_t gx = fx_trunc_int(pos->x);
    int32_t gz = fx_trunc_int(pos->z);
    int32_t idx = (a->iHeight * gy + gz) * a->iWidth + gx;
    uint32_t *flags = GUEST_PTR(uint32_t, a->iTileFlags);
    flags[idx] &= ~mask;
}

/* sub_100427D0 */
static int32_t arena_collect_pickup_id(Cpu *cpu, CArena *a, int32_t id) {
    if (id < 0 || id >= 512) return 0;
    uint32_t *pickups = GUEST_PTR(uint32_t, a->iPickups);
    uint32_t p_va = pickups[id];
    if (!p_va) return 0;
    CPickup *p = GUEST_PTR(CPickup, p_va);
    if (p->iCollected != 0) return 0;

    TVector4 pos = p->iGridPos;
    if (pos.y < 0) pos.y = 0;
    int32_t gx = fx_trunc_int(pos.x);
    int32_t gy = fx_trunc_int(pos.y);
    int32_t gz = fx_trunc_int(pos.z);
    int32_t tidx = (a->iHeight * gy + gz) * a->iWidth + gx;

    int32_t *timers = GUEST_PTR(int32_t, a->iPickupTimers);
    int32_t points = -1;
    if (p->iFromSpawner != 0 && timers[id] == -1) {
        if (a->iScriptables) {
            const uint32_t *scrs = GUEST_PTR(const uint32_t, a->iScriptables);
            for (int32_t i = 0; i < a->iNumScriptables; i++) {
                uint32_t sc = scrs[i];
                if (!sc) continue;
                uint32_t vtbl = mem_r32(sc + 0x0Cu);
                uint32_t matched = call_guest_fn(cpu, mem_r32(vtbl + 0x18u), sc, (uint32_t)tidx, 1u, 0);
                if (matched & 0xFFu) {
                    mem_w8(sc + 4u, 1);
                    points = (int32_t)call_guest_fn(cpu, mem_r32(vtbl + 0x28u), sc, 0, 0, 0);
                    break;
                }
            }
        }
    }

    uint32_t *tflags = GUEST_PTR(uint32_t, a->iTileFlags);
    tflags[tidx] &= ~0x1FFFFu;

    int32_t ptype = p->iType;
    if (points == -1) {
        switch (ptype) {
            case 0x11000:
            case 0x13000:
            case 0x15000:
            case 0x1A000:
            case 0x1D000:
                points = 5;
                break;
            case 0x12000:
            case 0x14000:
                points = 200;
                break;
            case 0x16000:
            case 0x17000:
            case 0x18000:
                points = 100;
                break;
            default:
                points = 0;
                break;
        }
    }

    if (timers[id] == 0) {
        p->iDead = 1;
        timers[id] = -1;
        points = 0;
    } else {
        p->iCollected = 1;
        timers[id] = -1;
    }
    a->iNeedsRespawn = 1;
    return points;
}

/* sub_10042B44 */
static int32_t arena_find_free_pickup_slot(const CArena *a) {
    const uint32_t *pickups = GUEST_PTR(const uint32_t, a->iPickups);
    for (int32_t i = 0; i < 512; i++) {
        if (pickups[i] == 0) return i;
    }
    return -1;
}

/* sub_10042B80 */
static int32_t arena_find_random_empty_tile(CArena *a, TVector4 *out_pos) {
    const uint32_t *flags = GUEST_PTR(const uint32_t, a->iTileFlags);
    while (true) {
        int32_t rx = 0;
        if (a->iWidth > 1) {
            rx = symbian_math_rand(a->iEngine + 0x1D08u) % a->iWidth;
        }
        out_pos->x = rx << 12;

        int32_t rz = 0;
        if (a->iHeight > 1) {
            rz = symbian_math_rand(a->iEngine + 0x1D08u) % a->iHeight;
        }
        out_pos->z = rz << 12;

        switch (a->iArenaShape) {
            case 3:
            case 4:
            case 6:
            case 7:
            case 9: {
                int32_t ry = (symbian_math_rand(a->iEngine + 0x1D08u) % 10) << 12;
                out_pos->y = (ry < 0x5000) ? 0 : FX_ONE;
                break;
            }
            default:
                out_pos->y = FX_ONE;
                break;
        }

        int32_t tidx = fx_trunc_int((a->iHeight * out_pos->y + out_pos->z) * a->iWidth + out_pos->x);
        if (flags[tidx] == 0) return tidx;
    }
}

/* sub_10042D38 */
static int32_t arena_is_tile_free_idx(const CArena *a, int32_t idx) {
    if (idx < 0) return 0;
    const uint32_t *flags = GUEST_PTR(const uint32_t, a->iTileFlags);
    uint32_t v = flags[idx];
    v &= ~0xE08C0000u;
    v &= ~0x0000FFFFu;
    return (v == 0) ? 1 : 0;
}

/* sub_10042D70 */
void arena_update_tile_glow(CArena *a, TVector4 pos, uint32_t color, int32_t radius) {
    int32_t total = a->iWidth * a->iHeight * a->iDepth;
    int32_t gx = fx_trunc_int(pos.x);
    int32_t gy = fx_trunc_int(pos.y);
    int32_t gz = fx_trunc_int(pos.z);
    int32_t tidx = (a->iHeight * gy + gz) * a->iWidth + gx;

    const int32_t *kern;
    if (a->iGridType == 3) {
        kern = (gz & 1) ? kGlowHexOdd : kGlowHexEven;
    } else {
        kern = kGlowSquare;
    }

    tidx -= 3 * a->iWidth + 3;

    uint32_t rend_va = mem_r32(a->iEngine + 0x1730u);
    uint32_t lut_va  = mem_r32(rend_va + 0x268u);
    const uint16_t *lut = GUEST_PTR(const uint16_t, lut_va);
    uint32_t c12 = color & 0xFFFu;
    uint16_t shades[5];
    shades[0] = lut[0x9000u | c12];
    shades[1] = lut[0xB000u | c12];
    shades[2] = lut[0xD000u | c12];
    shades[3] = lut[0xF000u | c12];
    shades[4] = lut[0xF000u | c12];

    const uint32_t *tflags = GUEST_PTR(const uint32_t, a->iTileFlags);
    const uint32_t *base_c = GUEST_PTR(const uint32_t, a->iTileBaseColors);
    uint32_t       *out_c  = GUEST_PTR(uint32_t, a->iTileColors);

    for (int row = 0; row < 7; row++) {
        for (int col = 0; col < 7; col++) {
            if (tidx < 0 || tidx >= total) break;
            if (!(tflags[tidx] & 0x300000u)) {
                int32_t kv = *kern;
                if (kv < radius) {
                    out_c[tidx] = base_c[tidx];
                } else {
                    uint16_t sc = shades[kv];
                    uint32_t bc = base_c[tidx];
                    uint32_t r = ((sc >> 8) & 0xFu) + ((bc >> 8) & 0xFu);
                    uint32_t g = ((sc >> 4) & 0xFu) + ((bc >> 4) & 0xFu);
                    uint32_t b = (sc & 0xFu) + (bc & 0xFu);
                    if (r & 0x10u) r = 0xFu;
                    if (g & 0x10u) g = 0xFu;
                    if (b & 0x10u) b = 0xFu;
                    out_c[tidx] = (r << 8) | (g << 4) | b;
                }
            }
            kern++;
            tidx++;
        }
        tidx = tidx - 7 + a->iWidth;
    }
}

/* sub_10042FE0 */
static void arena_spawn_pickup_auto(Cpu *cpu, CArena *a, uint32_t arena_va,
                                    int32_t ptype, int32_t timer, int32_t immediate_scale) {
    if (a->iArenaShape == 2 && ptype == 0x17000) return;
    int32_t cfg_idx = (ptype > 0) ? (((ptype - 1) & 0xF000) >> 12) : -1;
    if (cfg_idx < 0 || cfg_idx > 7) return;
    if (a->iPickupCounts[cfg_idx] >= a->iPickupConfigs[cfg_idx].iMaxCount) return;

    int32_t slot = arena_find_free_pickup_slot(a);
    if (slot == -1) return;

    TVector4 pos = { 0, 0, 0, FX_ONE };
    int32_t tidx = 0;

    TPickupConfig *cfg = &a->iPickupConfigs[cfg_idx];
    if (cfg->iUseFixedSpots != 0) {
        int32_t rem = cfg->iNumSpots;
        if (rem <= 0) return;
        uint32_t tmp_va = guest_alloc((uint32_t)rem * 4u);
        int32_t *order = GUEST_PTR(int32_t, tmp_va);
        for (int32_t i = 0; i < rem; i++) order[i] = i;

        const int32_t  *spot_tiles = GUEST_PTR(const int32_t,  cfg->iSpotTiles);
        const TVector4 *spot_pos   = GUEST_PTR(const TVector4, cfg->iSpotPositions);

        while (rem > 0) {
            int32_t pick = (rem > 1) ? (symbian_math_rand(a->iEngine + 0x1D08u) % rem) : 0;
            int32_t spot = order[pick];
            tidx = spot_tiles[spot];
            pos  = spot_pos[spot];
            for (int32_t j = pick; j < rem - 1; j++) order[j] = order[j + 1];
            if (arena_is_tile_free_idx(a, tidx)) break;
            rem--;
        }
        if (tmp_va) guest_free(tmp_va);
        if (rem <= 0) return;
    } else {
        tidx = arena_find_random_empty_tile(a, &pos);
    }

    uint32_t p_va = guest_alloc_zero(0x740u);
    if (p_va) {
        call_guest_fn(cpu, 0x1006C174u, p_va, 0, 0, 0);
    }
    uint32_t *pickups = GUEST_PTR(uint32_t, a->iPickups);
    pickups[slot] = p_va;

    uint32_t *tflags = GUEST_PTR(uint32_t, a->iTileFlags);
    tflags[tidx] |= (uint32_t)ptype | (uint32_t)slot;

    CPickup *p = GUEST_PTR(CPickup, p_va);
    vec4_set(&p->iWorldPos, 0, 0, 0, FX_ONE);
    p->iGridPos = pos;
    p->iGridPos.w = FX_ONE;

    uint32_t mesh_mgr = mem_r32(a->iEngine + 0x1734u);
    call_guest_fn(cpu, 0x1006CAB8u, p_va, (uint32_t)ptype, mesh_mgr, 0);

    int32_t *timers = GUEST_PTR(int32_t, a->iPickupTimers);
    timers[slot] = timer;
    if (immediate_scale != 0) {
        p->iSpawnScale = FX_ONE;
    }
    call_guest_fn(cpu, 0x1006DB10u, p_va, arena_va, 0, 0);
    a->iPickupCounts[cfg_idx]++;
}

/* sub_100432B4 */
static int32_t arena_spawn_pickup_pos(Cpu *cpu, CArena *a, uint32_t arena_va,
                                      int32_t ptype, TVector4 pos, int32_t timer, uint8_t immediate_scale) {
    if (a->iArenaShape == 2 && ptype == 0x17000) return -1;

    int32_t tidx = fx_trunc_int((a->iHeight * pos.y + pos.z) * a->iWidth + pos.x);
    uint32_t *tflags = GUEST_PTR(uint32_t, a->iTileFlags);
    if ((tflags[tidx] & 0x10000u) || (tflags[tidx] & 0x0F000000u) || (tflags[tidx] & 0x20000u)) {
        return -1;
    }

    int32_t slot = arena_find_free_pickup_slot(a);
    if (slot == -1) return -1;

    uint32_t p_va = guest_alloc_zero(0x740u);
    if (p_va) {
        call_guest_fn(cpu, 0x1006C174u, p_va, 0, 0, 0);
    }
    uint32_t *pickups = GUEST_PTR(uint32_t, a->iPickups);
    pickups[slot] = p_va;
    tflags[tidx] |= (uint32_t)ptype | (uint32_t)slot;

    CPickup *p = GUEST_PTR(CPickup, p_va);
    vec4_set(&p->iWorldPos, 0, 0, 0, FX_ONE);
    p->iGridPos = pos;
    p->iGridPos.w = FX_ONE;

    uint32_t mesh_mgr = mem_r32(a->iEngine + 0x1734u);
    call_guest_fn(cpu, 0x1006CAB8u, p_va, (uint32_t)ptype, mesh_mgr, 0);

    int32_t *timers = GUEST_PTR(int32_t, a->iPickupTimers);
    timers[slot] = timer;
    if (immediate_scale != 0) {
        p->iSpawnScale = FX_ONE;
    }
    call_guest_fn(cpu, 0x1006DB10u, p_va, arena_va, 0, 0);

    int32_t cfg_idx = (ptype > 0) ? (((ptype - 1) & 0xF000) >> 12) : -1;
    if ((uint32_t)cfg_idx <= 15u) {
        a->iPickupCounts[cfg_idx]++;
    }
    return slot;
}

/* sub_10042A4C */
static void arena_respawn_pickups(Cpu *cpu, CArena *a, uint32_t arena_va) {
    if (!a->iNeedsRespawn) return;
    a->iNeedsRespawn = 0;

    for (int32_t i = 0; i < 8; i++) {
        if (a->iPickupCounts[i] < a->iPickupConfigs[i].iMinCount) {
            int32_t ptype = (((i + 1) & 0x7FF) << 12) | 0x10000;
            arena_spawn_pickup_auto(cpu, a, arena_va, ptype, a->iPickupConfigs[i].iLifetime, 1);
        } else if (a->iPickupCounts[i] < a->iPickupConfigs[i].iMaxCount) {
            int32_t roll = symbian_math_rand(a->iEngine + 0x1D08u) % 100;
            if (roll <= a->iPickupConfigs[i].iSpawnChance) {
                int32_t ptype = (((i + 1) & 0x7FF) << 12) | 0x10000;
                arena_spawn_pickup_auto(cpu, a, arena_va, ptype, a->iPickupConfigs[i].iLifetime, 1);
            }
        }
    }
}

/* sub_10043660 */
static void arena_set_tile_snake_bit(CArena *a, uint8_t snake_idx, const TVector4 *pos, int32_t set) {
    if (pos->x < 0 || pos->z < 0 ||
        pos->x >= (a->iWidth << 12) || pos->z >= (a->iHeight << 12)) {
        return;
    }
    int32_t gy = fx_trunc_int(pos->y);
    if (pos->y == -FX_ONE) gy = 0;
    int32_t gx = fx_trunc_int(pos->x);
    int32_t gz = fx_trunc_int(pos->z);
    int32_t idx = (a->iHeight * gy + gz) * a->iWidth + gx;
    uint32_t bit = 0x01000000u << snake_idx;
    uint32_t *tflags = GUEST_PTR(uint32_t, a->iTileFlags);
    if (set != 0) tflags[idx] |= bit;
    else          tflags[idx] &= ~bit;
}

/* ================= Shape Morph Queue & Curved Surface Matrices ================= */

/* sub_100438E4 */
static void arena_queue_shape_transition(CArena *a, int32_t target) {
    a->iTargetShape = target;
    CGridQueue *q = GUEST_PTR(CGridQueue, a->iShapeQueue);

    switch (a->iArenaShape) {
        case 1:
            switch (target) {
                case 2:
                    gridqueue_push(q, 2);
                    break;
                case 3:
                    gridqueue_push(q, 2);
                    gridqueue_push(q, 9);
                    gridqueue_push(q, 3);
                    break;
                case 4: case 6: case 7: case 8:
                    gridqueue_push(q, 2);
                    gridqueue_push(q, 9);
                    gridqueue_push(q, 3);
                    gridqueue_push(q, (uint32_t)target);
                    break;
                default:
                    break;
            }
            break;

        case 2:
            switch (target) {
                case 1:
                    gridqueue_push(q, 0x82);
                    break;
                case 3:
                    gridqueue_push(q, 9);
                    gridqueue_push(q, 3);
                    break;
                case 4: case 6: case 7: case 8:
                    gridqueue_push(q, 3);
                    gridqueue_push(q, (uint32_t)target);
                    break;
                default:
                    break;
            }
            break;

        case 3:
        case 5:
            gridqueue_push(q, (uint32_t)target);
            break;

        case 4:
            switch (target) {
                case 1:
                    gridqueue_push(q, 0x84);
                    gridqueue_push(q, 0x82);
                    break;
                case 2:
                    gridqueue_push(q, 0x84);
                    gridqueue_push(q, 0x82);
                    break;
                case 3:
                    gridqueue_push(q, 0x84);
                    break;
                case 6: case 7: case 8:
                    gridqueue_push(q, 0x84);
                    gridqueue_push(q, (uint32_t)target);
                    break;
                default:
                    break;
            }
            /* Intentional fallthrough matching original binary @ 0x10043AC0! */
            /* fall through */
        case 6:
            switch (target) {
                case 1:
                    gridqueue_push(q, 0x86);
                    gridqueue_push(q, 0x82);
                    break;
                case 2:
                    gridqueue_push(q, 0x86);
                    gridqueue_push(q, 0x82);
                    break;
                case 3:
                    gridqueue_push(q, 0x86);
                    break;
                case 4: case 7: case 8:
                    gridqueue_push(q, 0x86);
                    gridqueue_push(q, (uint32_t)target);
                    break;
                default:
                    break;
            }
            break;

        case 7:
            switch (target) {
                case 1:
                    gridqueue_push(q, 0x87);
                    gridqueue_push(q, 0x82);
                    gridqueue_push(q, 0x81);
                    break;
                case 2:
                    gridqueue_push(q, 0x87);
                    gridqueue_push(q, 0x82);
                    break;
                case 3:
                    gridqueue_push(q, 0x87);
                    break;
                case 4: case 6: case 8:
                    gridqueue_push(q, 0x87);
                    gridqueue_push(q, (uint32_t)target);
                    break;
                default:
                    break;
            }
            break;

        default:
            break;
    }
}

static void fill_curve_flat_translated(CArena *a) {
    TMatrix4x4 *mats = GUEST_PTR(TMatrix4x4, a->iCurveMatrices);
    for (int32_t x = -1; x <= a->iWidth + 1; x++) {
        TMatrix4x4 *m = &mats[x + 1];
        mat4_identity(m);
        m->m[0][3] = (x - a->iHalfWidth) << 13;
    }
}

static void fill_curve_arc(CArena *a, TFixed param, bool blend, TFixed blend_t) {
    TMatrix4x4 *mats = GUEST_PTR(TMatrix4x4, a->iCurveMatrices);
    TFixed circumference = a->iWidth << 13;
    TFixed step_ang = param / a->iWidth;
    TFixed two_pi_param = fx_mul(param, 0x648B);
    TFixed radius = fx_div(circumference, two_pi_param);

    TMatrix4x4 t_down, rot, t_up, tmp;
    mat4_identity(&t_down);
    mat4_identity(&t_up);
    t_down.m[1][3] = radius;
    t_up.m[1][3]   = -radius;

    for (int32_t x = -1; x <= a->iWidth + 1; x++) {
        TFixed dx = (x - a->iHalfWidth) << 12;
        TFixed ang = fx_mul(-step_ang, dx);
        memset(&rot, 0, sizeof(rot));
        mat4_set_rotate_z(&rot, ang);

        TMatrix4x4 *dst = &mats[x + 1];
        mat4_mul(&tmp, &t_down, &rot);
        *dst = tmp;
        mat4_mul(&tmp, dst, &t_up);
        *dst = tmp;

        if (blend) {
            TMatrix4x4 flat, flat_s, cur_s;
            mat4_identity(&flat);
            flat.m[0][3] = (x - a->iHalfWidth) << 13;
            mat4_scale_scalar(&flat_s, &flat, FX_ONE - blend_t);
            mat4_scale_scalar(&cur_s, dst, blend_t);
            mat4_add(&tmp, &cur_s, &flat_s);
            *dst = tmp;
        }
    }
}

static void fill_curve_wave(CArena *a, bool centered_on_player) {
    TMatrix4x4 *mats = GUEST_PTR(TMatrix4x4, a->iCurveMatrices);
    TFixed amp = 0x400;
    TFixed max_rot = math_atan(amp);
    TFixed x_acc = 0;

    for (int32_t x = -1; x <= a->iWidth + 1; x++) {
        TFixed dx = centered_on_player ? ((x << 12) - a->iCenterPos.x) : ((x - a->iHalfWidth) << 12);
        TFixed ang = dx >> 3;
        TFixed s = math_sin(ang);
        TFixed c = math_cos(ang);
        TFixed y = fx_mul(amp, s);
        TFixed rot_ang = fx_mul(max_rot, c);

        TMatrix4x4 rot;
        mat4_identity(&rot);
        mat4_set_rotate_z(&rot, rot_ang);

        TMatrix4x4 *dst = &mats[x + 1];
        *dst = rot;
        dst->m[0][3] = x_acc;
        dst->m[1][3] = 2 * y;

        TFixed step = 2 * math_cos(rot_ang);
        if (step < 0) step = -step;
        x_acc += step;
    }
}

/* sub_10043BF8 */
void arena_update_curve_matrices(CArena *a) {
    switch (a->iArenaShape) {
        case 1:
        case 2: {
            a->iMorphing = 0;
            TMatrix4x4 *mats = GUEST_PTR(TMatrix4x4, a->iCurveMatrices);
            for (int32_t x = -1; x <= a->iWidth + 1; x++) {
                mat4_identity(&mats[x + 1]);
            }
            break;
        }

        case 9: {
            if (a->iCenterPos.x == (a->iHalfWidth << 12) &&
                a->iCenterPos.z == (a->iHalfHeight << 12)) {
                a->iMorphing = 0;
            }
            TMatrix4x4 *mats = GUEST_PTR(TMatrix4x4, a->iCurveMatrices);
            for (int32_t x = -1; x <= a->iWidth + 1; x++) {
                mat4_identity(&mats[x + 1]);
            }
            break;
        }

        case 3:
            a->iMorphing = 0;
            fill_curve_flat_translated(a);
            break;

        case 4: {
            a->iMorphParam += a->iMorphStep;
            a->iMorphFrames--;
            if (a->iMorphFrames == 0) a->iMorphing = 0;

            TFixed param = a->iMorphParam;
            if (param == 0) {
                fill_curve_flat_translated(a);
            } else if ((float)param < 512.0f) {
                TFixed t = fx_div(param, 0x200);
                fill_curve_arc(a, 0x200, true, t);
            } else {
                fill_curve_arc(a, param, false, 0);
            }
            break;
        }

        case 6:
            a->iMorphParam += a->iMorphStep;
            a->iMorphFrames--;
            if (a->iMorphFrames == 0) a->iMorphing = 0;
            fill_curve_wave(a, false);
            break;

        case 8:
            a->iMorphParam += a->iMorphStep;
            a->iMorphFrames--;
            if (a->iMorphFrames == 0) a->iMorphing = 0;
            fill_curve_wave(a, true);
            break;

        case 7: {
            a->iMorphParam += a->iMorphStep;
            a->iMorphFrames--;
            if (a->iMorphFrames == 0) a->iMorphing = 0;

            TFixed neg_p = -a->iMorphParam;
            if (neg_p < -0x400) neg_p = -0x400;
            if (neg_p == 0) {
                fill_curve_flat_translated(a);
            } else if ((float)a->iMorphParam < 512.0f) {
                TFixed t = fx_div(a->iMorphParam, 0x200);
                fill_curve_arc(a, -0x200, true, t);
            } else {
                fill_curve_arc(a, neg_p, false, 0);
            }
            break;
        }

        default:
            break;
    }
}

/* Read-only curve rebuild for high-FPS 3D interpolation (never mutates iMorphParam/iMorphFrames) */
void arena_rebuild_curve_matrices_readonly(CArena *a) {
    switch (a->iArenaShape) {
        case 1:
        case 2:
        case 9: {
            TMatrix4x4 *mats = GUEST_PTR(TMatrix4x4, a->iCurveMatrices);
            for (int32_t x = -1; x <= a->iWidth + 1; x++) {
                mat4_identity(&mats[x + 1]);
            }
            break;
        }
        case 3:
            fill_curve_flat_translated(a);
            break;
        case 4: {
            TFixed param = a->iMorphParam;
            if (param == 0) {
                fill_curve_flat_translated(a);
            } else if ((float)param < 512.0f) {
                TFixed t = fx_div(param, 0x200);
                fill_curve_arc(a, 0x200, true, t);
            } else {
                fill_curve_arc(a, param, false, 0);
            }
            break;
        }
        case 6:
            fill_curve_wave(a, false);
            break;
        case 8:
            fill_curve_wave(a, true);
            break;
        case 7: {
            TFixed neg_p = -a->iMorphParam;
            if (neg_p < -0x400) neg_p = -0x400;
            if (neg_p == 0) {
                fill_curve_flat_translated(a);
            } else if ((float)a->iMorphParam < 512.0f) {
                TFixed t = fx_div(a->iMorphParam, 0x200);
                fill_curve_arc(a, -0x200, true, t);
            } else {
                fill_curve_arc(a, neg_p, false, 0);
            }
            break;
        }
        default:
            break;
    }
}

/* sub_10045490 */
uint32_t arena_get_curve_matrix_x(CArena *a, uint32_t arena_va, TFixed x) {
    int32_t xi = x >> 12;
    int32_t shape = a->iArenaShape;
    if (shape != 9 && (uint32_t)(shape - 1) > 1u) {
        if (x == (xi << 12)) {
            return a->iCurveMatrices + (uint32_t)(xi + 1) * 0x40u;
        }
    }

    switch (shape) {
        case 2: {
            mat4_identity(&a->iTempMatrix);
            TFixed dx = x - a->iCenterPos.x;
            TFixed half_w = (a->iWidth / 2) << 12;
            if (dx < -half_w) dx += (a->iWidth << 12);
            if (dx >  half_w) dx -= (a->iWidth << 12);
            a->iTempMatrix.m[0][3] = (dx << 1) + g_torus_off_x;
            break;
        }
        case 9: {
            if (a->iCenterPos.x != (a->iHalfWidth << 12)) {
                mat4_identity(&a->iTempMatrix);
                TFixed dx = x - a->iCenterPos.x;
                TFixed half_w = (a->iWidth / 2) << 12;
                if (dx < -half_w) dx += (a->iWidth << 12);
                if (dx >  half_w) dx -= (a->iWidth << 12);
                a->iTempMatrix.m[0][3] = dx << 1;
            } else {
                mat4_identity(&a->iTempMatrix);
                a->iTempMatrix.m[0][3] = (x - (a->iHalfWidth << 12)) << 1;
            }
            break;
        }
        case 4:
        case 6:
        case 7:
        case 8: {
            const TMatrix4x4 *mats = GUEST_PTR(const TMatrix4x4, a->iCurveMatrices);
            const TMatrix4x4 *m0 = &mats[xi + 1];
            const TMatrix4x4 *m1 = &mats[xi + 2];
            TMatrix4x4 diff, scaled;
            mat4_sub(&diff, m1, m0);
            TFixed frac = x - (xi << 12);
            mat4_scale_scalar(&scaled, &diff, frac);
            mat4_add(&a->iTempMatrix, m0, &scaled);
            break;
        }
        default: {
            mat4_identity(&a->iTempMatrix);
            a->iTempMatrix.m[0][3] = (x - (a->iHalfWidth << 12)) << 1;
            break;
        }
    }

    return arena_va + offsetof(CArena, iTempMatrix);
}

/* sub_100457E0 */
TFixed arena_get_roll_angle(const CArena *a, TFixed x) {
    switch (a->iArenaShape) {
        case 4: {
            TFixed param = a->iMorphing ? a->iMorphParam : FX_ONE;
            TFixed step = param / a->iWidth;
            TFixed dx = x - (a->iHalfWidth << 12);
            return fx_mul(-step, dx);
        }
        case 6: {
            TFixed max_rot = math_atan(0x400);
            TFixed dx = x - (a->iHalfWidth << 12);
            return fx_mul(max_rot, math_cos(dx >> 3));
        }
        case 7: {
            /* Original preserves -0x400 even when iMorphing */
            TFixed step = (-0x400) / a->iWidth;
            TFixed dx = x - (a->iHalfWidth << 12);
            return fx_mul(-step, dx);
        }
        default:
            return 0;
    }
}

/* sub_100459CC */
void arena_set_curve_matrix_z(const CArena *a, TMatrix4x4 *mat, TFixed z) {
    TFixed z_span = a->iHeight << 12;
    if (a->iGridType == 3) {
        z_span = fx_mul(z_span, 0x0DDB);
    }

    TFixed dz;
    if (a->iArenaShape == 2 || a->iArenaShape == 8) {
        dz = z - (a->iCenterPos.z + 0x800);
        TFixed half_z = z_span >> 1;
        if (dz < -half_z) dz += z_span;
        if (dz >  half_z) dz -= z_span;
        dz <<= 1;
        if (a->iArenaShape == 2) dz += g_torus_off_z;
    } else if (a->iArenaShape == 9 && a->iCenterPos.z != (a->iHalfHeight << 12)) {
        dz = z - a->iCenterPos.z;
        TFixed half_z = z_span >> 1;
        if (dz < -half_z) dz += z_span;
        if (dz >  half_z) dz -= z_span;
        dz <<= 1;
    } else {
        dz = (z - (a->iHalfHeight << 12)) << 1;
    }
    mat->m[2][3] = dz;
}

/* ================= ARM ABI Bridge Wrappers ================= */

/* 0x1003CA78 */
bool decomp_gridqueue_ctor(Cpu *cpu) {
    gridqueue_ctor(GUEST_PTR(CGridQueue, cpu->r[0]));
    return true;
}

/* 0x1003CAA8 */
bool decomp_gridqueue_dtor(Cpu *cpu) {
    gridqueue_dtor(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* 0x1003CAE4 */
bool decomp_gridqueue_push(Cpu *cpu) {
    gridqueue_push(GUEST_PTR(CGridQueue, cpu->r[0]), cpu->r[1]);
    return true;
}

/* 0x1003CB08 */
bool decomp_gridqueue_pop(Cpu *cpu) {
    cpu->r[0] = gridqueue_pop(GUEST_PTR(CGridQueue, cpu->r[0]));
    return true;
}

/* 0x1003CB48 */
bool decomp_gridqueue_clear(Cpu *cpu) {
    gridqueue_clear(cpu, GUEST_PTR(CGridQueue, cpu->r[0]));
    return true;
}

/* 0x1003CB94 */
bool decomp_arena_ctor(Cpu *cpu) {
    arena_ctor(GUEST_PTR(CArena, cpu->r[0]), cpu->r[1]);
    return true;
}

/* 0x1003CF30 */
bool decomp_arena_construct_l(Cpu *cpu) {
    arena_construct_l(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0]);
    return true;
}

/* 0x1003D740 */
bool decomp_arena_dtor(Cpu *cpu) {
    arena_dtor(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

/* 0x1003DA8C */
bool decomp_arena_free_grid(Cpu *cpu) {
    arena_free_grid(cpu, GUEST_PTR(CArena, cpu->r[0]));
    return true;
}

/* 0x1003DB90 */
bool decomp_arena_alloc_grid(Cpu *cpu) {
    arena_alloc_grid(GUEST_PTR(CArena, cpu->r[0]), (int32_t)cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

/* 0x1003DCD0 */
bool decomp_arena_free_dyn_objs(Cpu *cpu) {
    arena_free_dyn_objs(cpu, GUEST_PTR(CArena, cpu->r[0]));
    return true;
}

/* 0x1003DD7C */
bool decomp_arena_reset(Cpu *cpu) {
    arena_reset(cpu, GUEST_PTR(CArena, cpu->r[0]));
    return true;
}

/* 0x1003E230 */
bool decomp_arena_wrap_pos_a(Cpu *cpu) {
    arena_wrap_pos_a(GUEST_PTR(const CArena, cpu->r[0]), GUEST_PTR(TVector4, cpu->r[1]));
    return true;
}

/* 0x1003E354 */
bool decomp_arena_wrap_pos_b(Cpu *cpu) {
    arena_wrap_pos_b(GUEST_PTR(const CArena, cpu->r[0]), GUEST_PTR(TVector4, cpu->r[1]));
    return true;
}

/* 0x1003E4CC */
bool decomp_arena_is_border_or_wall(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_is_border_or_wall(GUEST_PTR(const CArena, cpu->r[0]),
                                                  GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

/* 0x1003E53C */
bool decomp_arena_has_neighbor_mask(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_has_neighbor_mask(GUEST_PTR(const CArena, cpu->r[0]),
                                                  GUEST_PTR(const TVector4, cpu->r[1]),
                                                  cpu->r[2]);
    return true;
}

/* 0x1003E794 */
bool decomp_arena_grid_to_world(Cpu *cpu) {
    arena_grid_to_world(GUEST_PTR(const CArena, cpu->r[0]),
                        GUEST_PTR(TVector4, cpu->r[1]),
                        GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

/* 0x1003E840 */
bool decomp_arena_wrapped_delta(Cpu *cpu) {
    arena_wrapped_delta(GUEST_PTR(const CArena, cpu->r[0]),
                        GUEST_PTR(TVector4, cpu->r[1]),
                        GUEST_PTR(const TVector4, cpu->r[2]),
                        GUEST_PTR(const TVector4, cpu->r[3]));
    return true;
}

/* 0x1003EB0C */
bool decomp_arena_dir_to_step(Cpu *cpu) {
    int32_t dir = (int32_t)mem_r32(cpu->r[13] + 0u);
    arena_dir_to_step(GUEST_PTR(const CArena, cpu->r[0]),
                      GUEST_PTR(TVector4, cpu->r[1]),
                      GUEST_PTR(TVector4, cpu->r[2]),
                      GUEST_PTR(const TVector4, cpu->r[3]),
                      dir);
    return true;
}

/* 0x1003EF38 */
bool decomp_arena_is_oob(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_is_oob(GUEST_PTR(const CArena, cpu->r[0]),
                                       GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

/* 0x1003EFDC */
bool decomp_arena_collect_quad_leaves(Cpu *cpu) {
    arena_collect_quad_leaves(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0],
                              cpu->r[1], cpu->r[2]);
    return true;
}

/* 0x1003F08C */
bool decomp_arena_draw(Cpu *cpu) {
    arena_draw(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0],
               GUEST_PTR(CRenderer3D, cpu->r[1]), cpu->r[1]);
    return true;
}

/* 0x1003F22C */
bool decomp_arena_draw_tiles(Cpu *cpu) {
    arena_draw_tiles(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0],
                     GUEST_PTR(CRenderer3D, cpu->r[1]), cpu->r[1]);
    return true;
}

/* 0x10041524 */
bool decomp_arena_update(Cpu *cpu) {
    arena_update(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0], cpu->r[1]);
    return true;
}

/* 0x10041DE8 */
bool decomp_arena_update_dyn_a(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    if (a->iNumDynamicObjs > 0) {
        const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            uint32_t obj = objs[i];
            uint32_t vtbl = mem_r32(obj + 0x2DCu);
            call_guest_fn(cpu, mem_r32(vtbl + 0x18u), obj, cpu->r[0], 0, 0);
        }
    }
    return true;
}

/* 0x10041E4C */
bool decomp_arena_collide_dyn(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    uint32_t snake_va = cpu->r[1];
    if (a->iNumDynamicObjs > 0) {
        const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            call_guest_fn(cpu, 0x10085904u, snake_va, objs[i], 0, 0);
        }
    }
    return true;
}

/* 0x10041EA8 */
bool decomp_arena_update_dyn_b(Cpu *cpu) {
    uint32_t arena_va = cpu->r[0];
    CArena *a = GUEST_PTR(CArena, arena_va);
    if (a->iNumDynamicObjs > 0) {
        const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            uint32_t obj = objs[i];
            uint32_t vtbl = mem_r32(obj + 0x2DCu);
            call_guest_fn(cpu, mem_r32(vtbl + 0x1Cu), obj, arena_va, 0, 0);
        }
    }
    arena_respawn_pickups(cpu, a, arena_va);
    return true;
}

/* 0x10041F14 */
bool decomp_arena_find_scriptable(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    uint32_t tag = cpu->r[1];
    if (a->iScriptables) {
        const uint32_t *scrs = GUEST_PTR(const uint32_t, a->iScriptables);
        for (int32_t i = 0; i < a->iNumScriptables; i++) {
            uint32_t sc = scrs[i];
            if (!sc) continue;
            uint32_t vtbl = mem_r32(sc + 0x0Cu);
            if (call_guest_fn(cpu, mem_r32(vtbl + 0x2Cu), sc, 0, 0, 0) == tag) {
                cpu->r[0] = sc;
                return true;
            }
        }
    }
    cpu->r[0] = 0;
    return true;
}

/* 0x10041F84 */
bool decomp_arena_find_dyn_at_pos(Cpu *cpu) {
    const CArena *a = GUEST_PTR(const CArena, cpu->r[0]);
    const TVector4 *pos = GUEST_PTR(const TVector4, cpu->r[1]);
    if (a->iNumDynamicObjs > 0) {
        const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            uint32_t obj = objs[i];
            if (mem_r32(obj + 0x204u) == FX_ONE) continue;
            const TVector4 *p0 = GUEST_PTR(const TVector4, obj + 0x224u);
            const TVector4 *p1 = GUEST_PTR(const TVector4, obj + 0x234u);
            if ((p0->x == pos->x && p0->y == pos->y && p0->z == pos->z) ||
                (p1->x == pos->x && p1->y == pos->y && p1->z == pos->z)) {
                cpu->r[0] = obj;
                return true;
            }
        }
    }
    cpu->r[0] = 0;
    return true;
}

/* 0x1004209C */
bool decomp_arena_spawn_world_anim(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    int32_t mesh_id = (int32_t)cpu->r[1];
    uint32_t pos_va = cpu->r[2];
    uint32_t rot_va = cpu->r[3];
    uint32_t speed  = mem_r32(cpu->r[13] + 0u);
    uint8_t  flag88 = (uint8_t)mem_r32(cpu->r[13] + 4u);
    uint32_t cmode  = mem_r32(cpu->r[13] + 8u);

    if (!a->iWorldAnims) return true;
    for (int i = 0; i < 64; i++) {
        uint32_t wa = a->iWorldAnims + (uint32_t)i * 0x94u;
        if (mem_r8(wa + 0x80u) != 0) continue;
        uint32_t mesh_mgr = mem_r32(a->iEngine + 0x1734u);
        uint32_t mesh = call_guest_fn(cpu, 0x10000BC4u, mesh_mgr, (uint32_t)mesh_id, 0, 0);
        if (!mesh) continue;
        call_guest_fn(cpu, 0x10000920u, wa, mesh, 0, 0);
        call_guest_fn(cpu, 0x10049C88u, wa, pos_va, rot_va, speed);
        mem_w8(wa + 0x88u, flag88);
        call_guest_fn(cpu, 0x10049CC4u, wa, cmode, 0, 0);
        break;
    }
    return true;
}

/* 0x10042180 */
bool decomp_arena_get_tile_flags(Cpu *cpu) {
    cpu->r[0] = arena_get_tile_flags(GUEST_PTR(const CArena, cpu->r[0]),
                                     GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

/* 0x10042240 */
bool decomp_arena_or_tile_flags(Cpu *cpu) {
    arena_or_tile_flags(GUEST_PTR(CArena, cpu->r[0]), cpu->r[1],
                        GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

/* 0x100422E4 */
bool decomp_arena_clear_tile_flags(Cpu *cpu) {
    arena_clear_tile_flags(GUEST_PTR(CArena, cpu->r[0]), cpu->r[1],
                           GUEST_PTR(const TVector4, cpu->r[2]));
    return true;
}

/* 0x10042388 */
bool decomp_arena_get_nth_pickup_pos(Cpu *cpu) {
    TVector4 *ret_out = GUEST_PTR(TVector4, cpu->r[0]);
    const CArena *a   = GUEST_PTR(const CArena, cpu->r[1]);
    int32_t target_n  = (int32_t)cpu->r[2];
    int32_t want_grid = (int32_t)cpu->r[3];
    const uint32_t *pickups = GUEST_PTR(const uint32_t, a->iPickups);

    int32_t seen = 0;
    for (int i = 0; i < 512; i++) {
        uint32_t p_va = pickups[i];
        if (!p_va) continue;
        const CPickup *p = GUEST_PTR(const CPickup, p_va);
        if (p->iDead || p->iCollected || p->iType != 0x13000) continue;
        if (seen++ == target_n) {
            *ret_out = want_grid ? p->iGridPos : p->iWorldPos;
            return true;
        }
    }
    for (int i = 0; i < 512; i++) {
        uint32_t p_va = pickups[i];
        if (!p_va) continue;
        const CPickup *p = GUEST_PTR(const CPickup, p_va);
        if (p->iDead || p->iCollected) continue;
        if (seen++ == target_n) {
            *ret_out = want_grid ? p->iGridPos : p->iWorldPos;
            return true;
        }
    }
    vec4_set(ret_out, 0, 0, 0, FX_ONE);
    return true;
}

/* 0x100424B8 / 0x100424BC */
bool decomp_arena_nearest_snake_delta(Cpu *cpu) {
    TVector4 *ret_out = GUEST_PTR(TVector4, cpu->r[0]);
    const CArena *a   = GUEST_PTR(const CArena, cpu->r[1]);
    TVector4 pos = {
        (TFixed)cpu->r[2],
        (TFixed)cpu->r[3],
        (TFixed)mem_r32(cpu->r[13] + 0u),
        (TFixed)mem_r32(cpu->r[13] + 4u)
    };

    TVector4 best = { 0, 0, 0, FX_ONE };
    TFixed best_d2 = 0x02710000;
    int32_t found = 0;
    uint32_t eng = a->iEngine;
    int32_t nsnakes = (int32_t)mem_r8(eng + 0x183Cu);
    for (int32_t i = 0; i < nsnakes; i++) {
        uint32_t snk = mem_r32(eng + 0x18F4u + (uint32_t)i * 4u);
        if (!snk || mem_r8(snk + 0xCFFu) == 0) continue;
        found = 1;
        TVector4 delta;
        arena_wrapped_delta(a, &delta, GUEST_PTR(const TVector4, snk + 0x12Cu), &pos);
        TFixed d2 = fx_mul(delta.x, delta.x) + fx_mul(delta.y, delta.y) + fx_mul(delta.z, delta.z);
        if (d2 <= best_d2) {
            best_d2 = d2;
            best = delta;
        }
    }
    if (!found) {
        TVector4 sp_w;
        arena_grid_to_world(a, &sp_w, &a->iSpawnPoints[0]);
        arena_wrapped_delta(a, &best, &sp_w, &pos);
    }
    *ret_out = best;
    return true;
}

/* 0x10042684 / 0x10042688 */
bool decomp_arena_nearest_pickup_delta(Cpu *cpu) {
    TVector4 *ret_out = GUEST_PTR(TVector4, cpu->r[0]);
    const CArena *a   = GUEST_PTR(const CArena, cpu->r[1]);
    TVector4 pos = {
        (TFixed)cpu->r[2],
        (TFixed)cpu->r[3],
        (TFixed)mem_r32(cpu->r[13] + 0u),
        (TFixed)mem_r32(cpu->r[13] + 4u)
    };

    TVector4 best = { 0, 0, 0, FX_ONE };
    TFixed best_d2 = 0x02710000;
    const uint32_t *pickups = GUEST_PTR(const uint32_t, a->iPickups);
    for (int i = 0; i < 512; i++) {
        uint32_t p_va = pickups[i];
        if (!p_va) continue;
        const CPickup *p = GUEST_PTR(const CPickup, p_va);
        if (p->iDead || p->iCollected) continue;
        TVector4 wp, delta;
        arena_grid_to_world(a, &wp, &p->iGridPos);
        arena_wrapped_delta(a, &delta, &wp, &pos);
        TFixed d2 = vec3_dot(&delta, &delta);
        if (d2 <= best_d2) {
            best_d2 = d2;
            best = delta;
        }
    }
    *ret_out = best;
    return true;
}

/* 0x100427AC */
bool decomp_arena_collect_pickup_at(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    uint32_t f = arena_get_tile_flags(a, GUEST_PTR(const TVector4, cpu->r[1]));
    cpu->r[0] = (uint32_t)arena_collect_pickup_id(cpu, a, (int32_t)(f & 0x7FFu));
    return true;
}

/* 0x100427D0 */
bool decomp_arena_collect_pickup_id(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_collect_pickup_id(cpu, GUEST_PTR(CArena, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

/* 0x10042A4C */
bool decomp_arena_respawn_pickups(Cpu *cpu) {
    arena_respawn_pickups(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0]);
    return true;
}

/* 0x10042B44 */
bool decomp_arena_find_free_pickup_slot(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_find_free_pickup_slot(GUEST_PTR(const CArena, cpu->r[0]));
    return true;
}

/* 0x10042B80 */
bool decomp_arena_find_random_empty_tile(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_find_random_empty_tile(GUEST_PTR(CArena, cpu->r[0]),
                                                       GUEST_PTR(TVector4, cpu->r[1]));
    return true;
}

/* 0x10042CE4 */
bool decomp_arena_is_tile_free_pos(Cpu *cpu) {
    const CArena *a = GUEST_PTR(const CArena, cpu->r[0]);
    const TVector4 *pos = GUEST_PTR(const TVector4, cpu->r[1]);
    int32_t tidx = fx_trunc_int((a->iHeight * pos->y + pos->z) * a->iWidth + pos->x);
    cpu->r[0] = (uint32_t)arena_is_tile_free_idx(a, tidx);
    return true;
}

/* 0x10042D38 */
bool decomp_arena_is_tile_free_idx(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_is_tile_free_idx(GUEST_PTR(const CArena, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

/* 0x10042D6C / 0x10042D70 */
bool decomp_arena_update_tile_glow(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    TVector4 pos = {
        (TFixed)cpu->r[1],
        (TFixed)cpu->r[2],
        (TFixed)cpu->r[3],
        (TFixed)mem_r32(cpu->r[13] + 0u)
    };
    uint32_t color  = mem_r32(cpu->r[13] + 4u);
    int32_t  radius = (int32_t)mem_r32(cpu->r[13] + 8u);
    arena_update_tile_glow(a, pos, color, radius);
    return true;
}

/* 0x10042FE0 */
bool decomp_arena_spawn_pickup_auto(Cpu *cpu) {
    arena_spawn_pickup_auto(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0],
                            (int32_t)cpu->r[1], (int32_t)cpu->r[2], (int32_t)cpu->r[3]);
    return true;
}

/* 0x100432B0 / 0x100432B4 */
bool decomp_arena_spawn_pickup_pos(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    int32_t ptype = (int32_t)cpu->r[1];
    TVector4 pos = {
        (TFixed)cpu->r[2],
        (TFixed)cpu->r[3],
        (TFixed)mem_r32(cpu->r[13] + 0u),
        (TFixed)mem_r32(cpu->r[13] + 4u)
    };
    int32_t timer = (int32_t)mem_r32(cpu->r[13] + 8u);
    uint8_t imm   = (uint8_t)mem_r32(cpu->r[13] + 12u);
    cpu->r[0] = (uint32_t)arena_spawn_pickup_pos(cpu, a, cpu->r[0], ptype, pos, timer, imm);
    return true;
}

/* 0x10043488 */
bool decomp_arena_destroy_wall(Cpu *cpu) {
    uint32_t arena_va = cpu->r[0];
    CArena *a = GUEST_PTR(CArena, arena_va);
    const TVector4 *pos = GUEST_PTR(const TVector4, cpu->r[1]);
    if (pos->x < 0 || pos->z < 0 ||
        pos->x >= (a->iWidth << 12) || pos->z >= (a->iHeight << 12)) {
        return true;
    }
    int32_t gy = fx_trunc_int(pos->y);
    if (pos->y == -FX_ONE) gy = 0;
    int32_t gx = fx_trunc_int(pos->x);
    int32_t gz = fx_trunc_int(pos->z);
    int32_t idx = (a->iHeight * gy + gz) * a->iWidth + gx;
    uint32_t *tflags = GUEST_PTR(uint32_t, a->iTileFlags);
    tflags[idx] &= ~0x20000u;

    /* Spawn wall-destruction animation (mesh 15) */
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 44u;
    uint32_t wp_va  = cpu->r[13] + 12u;
    uint32_t rot_va = cpu->r[13] + 28u;
    TVector4 *wp  = GUEST_PTR(TVector4, wp_va);
    TVector4 *rot = GUEST_PTR(TVector4, rot_va);
    vec4_set(wp,  0, 0, 0, FX_ONE);
    arena_grid_to_world(a, wp, pos);
    vec4_set(rot, 0, 0, 0, FX_ONE);
    mem_w32(cpu->r[13] + 0u, 0);
    mem_w32(cpu->r[13] + 4u, 0);
    mem_w32(cpu->r[13] + 8u, 0);
    call_guest_fn(cpu, 0x1004209Cu, arena_va, 15u, wp_va, rot_va);
    cpu->r[13] = saved_sp;
    return true;
}

/* 0x100435B0 */
bool decomp_arena_mark_all_tiles_snake(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    uint8_t snake_idx = (uint8_t)(cpu->r[1] & 0xFFu);
    for (int32_t y = 0; y < a->iDepth; y++) {
        for (int32_t z = 0; z < a->iHeight; z++) {
            for (int32_t x = 0; x < a->iWidth; x++) {
                TVector4 p = { x << 12, y << 12, z << 12, FX_ONE };
                arena_set_tile_snake_bit(a, snake_idx, &p, 0);
            }
        }
    }
    return true;
}

/* 0x10043660 */
bool decomp_arena_set_tile_snake_bit(Cpu *cpu) {
    arena_set_tile_snake_bit(GUEST_PTR(CArena, cpu->r[0]),
                             (uint8_t)(cpu->r[1] & 0xFFu),
                             GUEST_PTR(const TVector4, cpu->r[2]),
                             (int32_t)cpu->r[3]);
    return true;
}

/* 0x10043730 / 0x10043734 */
bool decomp_arena_has_tile_snake_bit(Cpu *cpu) {
    const CArena *a = GUEST_PTR(const CArena, cpu->r[0]);
    TVector4 pos = {
        (TFixed)cpu->r[1],
        (TFixed)cpu->r[2],
        (TFixed)cpu->r[3],
        (TFixed)mem_r32(cpu->r[13] + 0u)
    };
    uint32_t snake_idx = mem_r32(cpu->r[13] + 4u);
    if (pos.x < 0 || pos.z < 0 ||
        pos.x >= (a->iWidth << 12) || pos.z >= (a->iHeight << 12)) {
        cpu->r[0] = 0;
        return true;
    }
    int32_t gy = fx_trunc_int(pos.y);
    if (gy < 0) gy = 0;
    int32_t gx = fx_trunc_int(pos.x);
    int32_t gz = fx_trunc_int(pos.z);
    int32_t idx = (a->iHeight * gy + gz) * a->iWidth + gx;
    const uint32_t *tflags = GUEST_PTR(const uint32_t, a->iTileFlags);
    uint32_t bit = (1u << snake_idx) << 24;
    cpu->r[0] = (tflags[idx] & bit) ? 1u : 0u;
    return true;
}

/* 0x10043804 */
bool decomp_arena_set_center_pos(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    const TVector4 *pos = GUEST_PTR(const TVector4, cpu->r[1]);
    if (a->iArenaShape == 2 || a->iArenaShape == 8) {
        a->iCenterPos.x = pos->x;
        a->iCenterPos.y = 0;
        a->iCenterPos.z = pos->z;
    } else if (a->iArenaShape == 9) {
        if (a->iCenterPos.x != (a->iHalfWidth << 12))  a->iCenterPos.x = pos->x;
        if (a->iCenterPos.z != (a->iHalfHeight << 12)) a->iCenterPos.z = pos->z;
        a->iCenterPos.y = 0;
    }
    return true;
}

/* 0x100438AC */
bool decomp_arena_set_shape_immediate(Cpu *cpu) {
    CArena *a = GUEST_PTR(CArena, cpu->r[0]);
    int32_t shape = (int32_t)cpu->r[1];
    gridqueue_clear(cpu, GUEST_PTR(CGridQueue, a->iShapeQueue));
    a->iTargetShape = shape;
    a->iArenaShape  = shape;
    a->iMorphing    = 1;
    arena_update_curve_matrices(a);
    return true;
}

/* 0x100438E4 */
bool decomp_arena_queue_shape_transition(Cpu *cpu) {
    arena_queue_shape_transition(GUEST_PTR(CArena, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

/* 0x10043BF8 */
bool decomp_arena_update_curve_matrices(Cpu *cpu) {
    arena_update_curve_matrices(GUEST_PTR(CArena, cpu->r[0]));
    return true;
}

/* 0x10045490 */
bool decomp_arena_get_curve_matrix_x(Cpu *cpu) {
    cpu->r[0] = arena_get_curve_matrix_x(GUEST_PTR(CArena, cpu->r[0]), cpu->r[0], (TFixed)cpu->r[1]);
    return true;
}

/* 0x100457E0 */
bool decomp_arena_get_roll_angle(Cpu *cpu) {
    cpu->r[0] = (uint32_t)arena_get_roll_angle(GUEST_PTR(const CArena, cpu->r[0]), (TFixed)cpu->r[1]);
    return true;
}

/* 0x100459CC */
bool decomp_arena_set_curve_matrix_z(Cpu *cpu) {
    arena_set_curve_matrix_z(GUEST_PTR(const CArena, cpu->r[0]),
                             GUEST_PTR(TMatrix4x4, cpu->r[1]),
                             (TFixed)cpu->r[2]);
    return true;
}

/* 0x1009519C */
bool decomp_pickup_config_reset(Cpu *cpu) {
    pickup_config_reset(GUEST_PTR(TPickupConfig, cpu->r[0]));
    return true;
}
