#ifndef SNAKES_DECOMP_ARENA_H
#define SNAKES_DECOMP_ARENA_H

#include "snakes_types.h"
#include "entities.h"
#include "mesh3d.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest VTable & Struct Layouts ================= */
#define VTABLE_CARENA 0x1009C228u

/* CGridQueue (0x08 bytes): FIFO queue backed by CLinkedList */
typedef struct CGridQueue {
    uint32_t iList;   /* +0x00 (guest CLinkedList*) */
    int32_t  iCount;  /* +0x04 */
} CGridQueue;

_Static_assert(sizeof(CGridQueue) == 0x08, "CGridQueue must be 0x08 bytes");

/* TPickupConfig (0x24 bytes) */
typedef struct TPickupConfig {
    int32_t  iMinCount;      /* +0x00 */
    int32_t  iMaxCount;      /* +0x04 */
    int32_t  iSpawnChance;   /* +0x08 */
    int32_t  iLifetime;      /* +0x0C */
    uint8_t  iUseFixedSpots; /* +0x10 */
    uint8_t  iPad11[3];      /* +0x11..+0x13 */
    uint32_t iSpotTiles;     /* +0x14 (guest int32_t*) */
    uint32_t iSpotPositions; /* +0x18 (guest TVector4*) */
    int32_t  iNumSpots;      /* +0x1C */
    int32_t  iField20;       /* +0x20 */
} TPickupConfig;

_Static_assert(sizeof(TPickupConfig) == 0x24, "TPickupConfig must be 0x24 bytes");

/* Dynamic mesh batch buffers embedded inside CArena */
typedef struct TArenaMeshBuf384 {
    TVector4  iVerts[384];
    uint32_t  iIndices[768];
    uint32_t  iColors[256];
    TMaterial iMat;
    TMeshDesc iDesc;
} TArenaMeshBuf384;

typedef struct TArenaMeshBuf448 {
    TVector4  iVerts[448];
    uint32_t  iIndices[1152];
    uint32_t  iColors[384];
    TMaterial iMat;
    TMeshDesc iDesc;
} TArenaMeshBuf448;

typedef struct TArenaMeshBuf768 {
    TVector4  iVerts[768];
    uint32_t  iIndices[3072];
    uint32_t  iColors[384];
    TMaterial iMat;
    TMeshDesc iDesc;
} TArenaMeshBuf768;

/* CArena (0x12FFC bytes, inherits CBase) */
typedef struct CArena {
    uint32_t         vtable;              /* +0x0000 (0x1009C228) */
    uint8_t          iNeedsRespawn;       /* +0x0004 */
    uint8_t          iPad05[3];           /* +0x0005..+0x0007 */
    int32_t          iCurrentSide;        /* +0x0008 (0=top, 1=bottom) */
    int32_t          iWidth;              /* +0x000C */
    int32_t          iDepth;              /* +0x0010 (2) */
    int32_t          iHeight;             /* +0x0014 */
    int32_t          iHalfWidth;          /* +0x0018 */
    int32_t          iHalfHeight;         /* +0x001C */
    TFixed           iField20;            /* +0x0020 */
    TFixed           iField24;            /* +0x0024 */
    uint32_t         iTileFlags;          /* +0x0028 (guest uint32_t*) */
    uint32_t         iTileBaseColors;     /* +0x002C (guest uint32_t*) */
    uint32_t         iTileColors;         /* +0x0030 (guest uint32_t*) */
    uint32_t         iPickups;            /* +0x0034 (guest CPickup*[512]) */
    uint32_t         iPickupTimers;       /* +0x0038 (guest int32_t[512]) */
    TPickupConfig    iPickupConfigs[16];  /* +0x003C..+0x027B */
    int32_t          iPickupCounts[16];   /* +0x027C..+0x02BB */
    uint32_t         iScriptables;        /* +0x02BC (guest CTileEffectBase**) */
    int32_t          iNumScriptables;     /* +0x02C0 */
    uint32_t         iField2C4[4];        /* +0x02C4..+0x02D3 */
    int32_t          iField2D4;           /* +0x02D4 */
    int32_t          iField2D8;           /* +0x02D8 */
    int32_t          iField2DC;           /* +0x02DC */
    TVector4         iCenterPos;          /* +0x02E0..+0x02EF */
    int32_t          iArenaShape;         /* +0x02F0 */
    int32_t          iTargetShape;        /* +0x02F4 */
    int32_t          iMorphFrames;        /* +0x02F8 */
    uint8_t          iMorphing;           /* +0x02FC */
    uint8_t          iPad2FD[3];          /* +0x02FD..+0x02FF */
    TFixed           iMorphParam;         /* +0x0300 */
    TFixed           iMorphStep;          /* +0x0304 */
    uint32_t         iCurveMatrices;      /* +0x0308 (guest TMatrix4x4[iWidth + 3]) */
    TMatrix4x4       iTempMatrix;         /* +0x030C..+0x034B */
    uint32_t         iShapeQueue;         /* +0x034C (guest CGridQueue*) */
    TVector4         iSquareVerts[20];    /* +0x0350..+0x048F */
    TVector4         iHexVerts[40];       /* +0x0490..+0x070F */
    uint32_t         iQuadTree;           /* +0x0710 (guest CQuadTree*) */
    uint32_t         iVisibleLeaves;      /* +0x0714 (guest CLinkedList*) */
    TArenaMeshBuf384 iFloorMesh;          /* +0x0718..+0x2F53 */
    TArenaMeshBuf384 iGlowMesh;           /* +0x2F54..+0x578F */
    TArenaMeshBuf448 iPyramidMesh;        /* +0x5790..+0x8BCB */
    TArenaMeshBuf768 iWallMesh;           /* +0x8BCC..+0xF207 */
    uint32_t         iVisPickupIds[64];   /* +0xF208..+0xF307 */
    int32_t          iNumVisPickups;      /* +0xF308 */
    int32_t          iFieldF30C;          /* +0xF30C */
    int32_t          iGridType;           /* +0xF310 (2=square, 3=hex) */
    int32_t          iFieldF314;          /* +0xF314 */
    int32_t          iWallStyle;          /* +0xF318 (3=3D walls) */
    TFixed           iPulseBase;          /* +0xF31C */
    TFixed           iPulseVal;           /* +0xF320 */
    int32_t          iPulseDir;           /* +0xF324 */
    TMatrix4x4       iPulseScaleMat;      /* +0xF328..+0xF367 */
    uint32_t         iPulseGreen;         /* +0xF368 */
    uint32_t         iPulseRed;           /* +0xF36C */
    uint32_t         iWorldAnims;         /* +0xF370 (guest CWorldAnimEffect[64]) */
    int32_t          iFieldF374;          /* +0xF374 */
    TVector4         iSpawnPoints[4];     /* +0xF378..+0xF3B7 */
    uint32_t         iSpawnDirs[4];       /* +0xF3B8..+0xF3C7 */
    uint32_t         iDynamicObjs;        /* +0xF3C8 (guest void**) */
    int32_t          iNumDynamicObjs;     /* +0xF3CC */
    int32_t          iFieldF3D0;          /* +0xF3D0 */
    uint32_t         iFieldF3D4;          /* +0xF3D4 (guest buf) */
    int32_t          iNumTriggers;        /* +0xF3D8 */
    uint32_t         iTriggers;           /* +0xF3DC (guest TTrigger[iNumTriggers], 0x40 ea) */
    uint32_t         iEngine;             /* +0xF3E0 (guest CgameEngine*) */
    uint8_t          iFieldF3E4;          /* +0xF3E4 */
    uint8_t          iDrawTiles;          /* +0xF3E5 */
    uint8_t          iDrawPickups;        /* +0xF3E6 */
    uint8_t          iFieldF3E7;          /* +0xF3E7 */
    int32_t          iFieldF3E8;          /* +0xF3E8 */
    TFixed           iFieldF3EC;          /* +0xF3EC */
    TFixed           iFieldF3F0;          /* +0xF3F0 */
    TFixed           iFieldF3F4;          /* +0xF3F4 */
    uint8_t          iTailBuf[0x3C00];    /* +0xF3F8..+0x12FF7 */
    uint8_t          iWireframe;          /* +0x12FF8 */
    uint8_t          iPad12FF9[3];        /* +0x12FF9..+0x12FFB */
} CArena;

_Static_assert(offsetof(CArena, iPickupConfigs) == 0x003C, "iPickupConfigs offset");
_Static_assert(offsetof(CArena, iPickupCounts)  == 0x027C, "iPickupCounts offset");
_Static_assert(offsetof(CArena, iCenterPos)     == 0x02E0, "iCenterPos offset");
_Static_assert(offsetof(CArena, iTempMatrix)    == 0x030C, "iTempMatrix offset");
_Static_assert(offsetof(CArena, iSquareVerts)   == 0x0350, "iSquareVerts offset");
_Static_assert(offsetof(CArena, iHexVerts)      == 0x0490, "iHexVerts offset");
_Static_assert(offsetof(CArena, iQuadTree)      == 0x0710, "iQuadTree offset");
_Static_assert(offsetof(CArena, iFloorMesh)     == 0x0718, "iFloorMesh offset");
_Static_assert(offsetof(CArena, iFloorMesh.iMat)  == 0x2F18, "iFloorMesh.iMat offset");
_Static_assert(offsetof(CArena, iFloorMesh.iDesc) == 0x2F3C, "iFloorMesh.iDesc offset");
_Static_assert(offsetof(CArena, iGlowMesh)      == 0x2F54, "iGlowMesh offset");
_Static_assert(offsetof(CArena, iGlowMesh.iMat)   == 0x5754, "iGlowMesh.iMat offset");
_Static_assert(offsetof(CArena, iGlowMesh.iDesc)  == 0x5778, "iGlowMesh.iDesc offset");
_Static_assert(offsetof(CArena, iPyramidMesh)   == 0x5790, "iPyramidMesh offset");
_Static_assert(offsetof(CArena, iPyramidMesh.iMat)  == 0x8B90, "iPyramidMesh.iMat offset");
_Static_assert(offsetof(CArena, iPyramidMesh.iDesc) == 0x8BB4, "iPyramidMesh.iDesc offset");
_Static_assert(offsetof(CArena, iWallMesh)      == 0x8BCC, "iWallMesh offset");
_Static_assert(offsetof(CArena, iWallMesh.iMat)   == 0xF1CC, "iWallMesh.iMat offset");
_Static_assert(offsetof(CArena, iWallMesh.iDesc)  == 0xF1F0, "iWallMesh.iDesc offset");
_Static_assert(offsetof(CArena, iVisPickupIds)  == 0xF208, "iVisPickupIds offset");
_Static_assert(offsetof(CArena, iGridType)      == 0xF310, "iGridType offset");
_Static_assert(offsetof(CArena, iWorldAnims)    == 0xF370, "iWorldAnims offset");
_Static_assert(offsetof(CArena, iEngine)        == 0xF3E0, "iEngine offset");
_Static_assert(offsetof(CArena, iWireframe)     == 0x12FF8, "iWireframe offset");
_Static_assert(sizeof(CArena) == 0x12FFC, "CArena must be 0x12FFC bytes");

/* ================= Standalone Decompiled CArena API ================= */
void       arena_grid_to_world(const CArena *a, TVector4 *out, const TVector4 *grid_pos);
void       arena_wrapped_delta(const CArena *a, TVector4 *out, const TVector4 *dst, const TVector4 *src);
void       arena_dir_to_step(const CArena *a, TVector4 *step_grid, TVector4 *step_world,
                             const TVector4 *pos, int32_t dir);
int32_t    arena_is_oob(const CArena *a, const TVector4 *pos);
uint32_t   arena_get_tile_flags(const CArena *a, const TVector4 *pos);
void       arena_or_tile_flags(CArena *a, uint32_t mask, const TVector4 *pos);
void       arena_clear_tile_flags(CArena *a, uint32_t mask, const TVector4 *pos);
void       arena_update_curve_matrices(CArena *a);
void       arena_rebuild_curve_matrices_readonly(CArena *a);
uint32_t   arena_get_curve_matrix_x(CArena *a, uint32_t arena_va, TFixed x);
TFixed     arena_get_roll_angle(const CArena *a, TFixed x);
void       arena_set_curve_matrix_z(const CArena *a, TMatrix4x4 *mat, TFixed z);
void       arena_update_tile_glow(CArena *a, TVector4 pos, uint32_t color, int32_t radius);

/* Host-side world-space offset for seamless HD toroidal wrapping passes (always 0 in SW mode) */
extern TFixed g_torus_off_x;
extern TFixed g_torus_off_z;

/* ================= ARM ABI Bridge Wrappers ================= */
bool decomp_gridqueue_ctor(Cpu *cpu);              /* 0x1003CA78 */
bool decomp_gridqueue_dtor(Cpu *cpu);              /* 0x1003CAA8 */
bool decomp_gridqueue_push(Cpu *cpu);              /* 0x1003CAE4 */
bool decomp_gridqueue_pop(Cpu *cpu);               /* 0x1003CB08 */
bool decomp_gridqueue_clear(Cpu *cpu);             /* 0x1003CB48 */
bool decomp_arena_ctor(Cpu *cpu);                  /* 0x1003CB94 */
bool decomp_arena_construct_l(Cpu *cpu);           /* 0x1003CF30 */
bool decomp_arena_dtor(Cpu *cpu);                  /* 0x1003D740 */
bool decomp_arena_free_grid(Cpu *cpu);             /* 0x1003DA8C */
bool decomp_arena_alloc_grid(Cpu *cpu);            /* 0x1003DB90 */
bool decomp_arena_free_dyn_objs(Cpu *cpu);         /* 0x1003DCD0 */
bool decomp_arena_reset(Cpu *cpu);                 /* 0x1003DD7C */
bool decomp_arena_wrap_pos_a(Cpu *cpu);            /* 0x1003E230 */
bool decomp_arena_wrap_pos_b(Cpu *cpu);            /* 0x1003E354 */
bool decomp_arena_is_border_or_wall(Cpu *cpu);     /* 0x1003E4CC */
bool decomp_arena_has_neighbor_mask(Cpu *cpu);     /* 0x1003E53C */
bool decomp_arena_grid_to_world(Cpu *cpu);         /* 0x1003E794 */
bool decomp_arena_wrapped_delta(Cpu *cpu);         /* 0x1003E840 */
bool decomp_arena_dir_to_step(Cpu *cpu);           /* 0x1003EB0C */
bool decomp_arena_is_oob(Cpu *cpu);                /* 0x1003EF38 */
bool decomp_arena_collect_quad_leaves(Cpu *cpu);   /* 0x1003EFDC */
bool decomp_arena_draw(Cpu *cpu);                  /* 0x1003F08C */
bool decomp_arena_draw_tiles(Cpu *cpu);            /* 0x1003F22C */
bool decomp_arena_update(Cpu *cpu);                /* 0x10041524 */
bool decomp_arena_update_dyn_a(Cpu *cpu);          /* 0x10041DE8 */
bool decomp_arena_collide_dyn(Cpu *cpu);           /* 0x10041E4C */
bool decomp_arena_update_dyn_b(Cpu *cpu);          /* 0x10041EA8 */
bool decomp_arena_find_scriptable(Cpu *cpu);       /* 0x10041F14 */
bool decomp_arena_find_dyn_at_pos(Cpu *cpu);       /* 0x10041F84 */
bool decomp_arena_spawn_world_anim(Cpu *cpu);      /* 0x1004209C */
bool decomp_arena_get_tile_flags(Cpu *cpu);        /* 0x10042180 */
bool decomp_arena_or_tile_flags(Cpu *cpu);         /* 0x10042240 */
bool decomp_arena_clear_tile_flags(Cpu *cpu);      /* 0x100422E4 */
bool decomp_arena_get_nth_pickup_pos(Cpu *cpu);    /* 0x10042388 */
bool decomp_arena_nearest_snake_delta(Cpu *cpu);   /* 0x100424B8 / 0x100424BC */
bool decomp_arena_nearest_pickup_delta(Cpu *cpu);  /* 0x10042684 / 0x10042688 */
bool decomp_arena_collect_pickup_at(Cpu *cpu);     /* 0x100427AC */
bool decomp_arena_collect_pickup_id(Cpu *cpu);     /* 0x100427D0 */
bool decomp_arena_respawn_pickups(Cpu *cpu);       /* 0x10042A4C */
bool decomp_arena_find_free_pickup_slot(Cpu *cpu); /* 0x10042B44 */
bool decomp_arena_find_random_empty_tile(Cpu *cpu);/* 0x10042B80 */
bool decomp_arena_is_tile_free_pos(Cpu *cpu);      /* 0x10042CE4 */
bool decomp_arena_is_tile_free_idx(Cpu *cpu);      /* 0x10042D38 */
bool decomp_arena_update_tile_glow(Cpu *cpu);      /* 0x10042D6C / 0x10042D70 */
bool decomp_arena_spawn_pickup_auto(Cpu *cpu);     /* 0x10042FE0 */
bool decomp_arena_spawn_pickup_pos(Cpu *cpu);      /* 0x100432B0 / 0x100432B4 */
bool decomp_arena_destroy_wall(Cpu *cpu);          /* 0x10043488 */
bool decomp_arena_mark_all_tiles_snake(Cpu *cpu);  /* 0x100435B0 */
bool decomp_arena_set_tile_snake_bit(Cpu *cpu);    /* 0x10043660 */
bool decomp_arena_has_tile_snake_bit(Cpu *cpu);    /* 0x10043730 / 0x10043734 */
bool decomp_arena_set_center_pos(Cpu *cpu);        /* 0x10043804 */
bool decomp_arena_set_shape_immediate(Cpu *cpu);   /* 0x100438AC */
bool decomp_arena_queue_shape_transition(Cpu *cpu);/* 0x100438E4 */
bool decomp_arena_update_curve_matrices(Cpu *cpu); /* 0x10043BF8 */
bool decomp_arena_get_curve_matrix_x(Cpu *cpu);    /* 0x10045490 */
bool decomp_arena_get_roll_angle(Cpu *cpu);        /* 0x100457E0 */
bool decomp_arena_set_curve_matrix_z(Cpu *cpu);    /* 0x100459CC */
bool decomp_arena_load_level_l(Cpu *cpu);          /* 0x10045B70 */
bool decomp_pickup_config_reset(Cpu *cpu);         /* 0x1009519C */

#endif /* SNAKES_DECOMP_ARENA_H */
