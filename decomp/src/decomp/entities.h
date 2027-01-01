#ifndef SNAKES_DECOMP_ENTITIES_H
#define SNAKES_DECOMP_ENTITIES_H

#include "snakes_types.h"
#include "utils_pak_crypto.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest VTable Addresses ================= */
#define VTABLE_CPICKUP          0x1009C380u
#define VTABLE_CTILEEFFECT_BASE 0x1009B4FCu
#define VTABLE_CPOWERPATH       0x1009B408u
#define VTABLE_CPICKUPSPAWNER   0x1009B854u
#define VTABLE_CWORLDANIMEFFECT 0x1009B808u

/* ================= Exact Guest Struct Layouts ================= */

/* TMaterial (0x24 bytes) */
typedef struct TMaterial {
    uint32_t iPalettePtr;       /* +0x00 (guest uint32_t* palette) */
    uint32_t iField04;          /* +0x04 */
    int32_t  iNumColors;        /* +0x08 */
    int32_t  iFlags;            /* +0x0C */
    uint32_t iField10;          /* +0x10 */
    uint32_t iField14;          /* +0x14 */
    uint32_t iField18;          /* +0x18 */
    uint32_t iField1C;          /* +0x1C */
    uint32_t iField20;          /* +0x20 */
} TMaterial;

_Static_assert(sizeof(TMaterial) == 0x24, "TMaterial must be 0x24 bytes");

/* CPickup (0x740 bytes, inherits CBase) */
typedef struct CPickup {
    uint32_t          vtable;               /* +0x000 (0x1009C380) */
    TVector4          iGridPos;             /* +0x004 */
    TVector4          iWorldPos;            /* +0x014 */
    TVector4          iRot;                 /* +0x024 */
    uint8_t           iDead;                /* +0x034 */
    uint8_t           iCollected;           /* +0x035 */
    uint8_t           iFromSpawner;         /* +0x036 */
    uint8_t           iPad37;               /* +0x037 */
    TFixed            iSpawnScale;          /* +0x038 */
    uint32_t          iColor;               /* +0x03C */
    int32_t           iSpawnPulseFrame;     /* +0x040 */
    TMaterial         iMaterial;            /* +0x044 */
    uint32_t          iPalettePtr;          /* +0x068 */
    TVector4          iVerts[14];           /* +0x06C..+0x14B */
    uint32_t          iIndices[72];         /* +0x14C..+0x26B */
    CAnimMeshInstance iIdleMesh;            /* +0x26C..+0x28B */
    CAnimMeshInstance iCollectMesh;         /* +0x28C..+0x2AB */
    int32_t           iType;                /* +0x2AC */
    uint8_t           iSpawning;            /* +0x2B0 */
    uint8_t           iPad2B1[3];           /* +0x2B1..+0x2B3 */
    TVector4          iShardNegCenter[24];  /* +0x2B4..+0x433 */
    TFixed            iShardSpinAngle;      /* +0x434 */
    TVector4          iShardOffset[24];     /* +0x438..+0x5B7 */
    TVector4          iShardVel[24];        /* +0x5B8..+0x737 */
    int32_t           iCollectFrame;        /* +0x738 */
    uint8_t           iSameLayer;           /* +0x73C */
    uint8_t           iPad73D[3];           /* +0x73D..+0x73F */
} CPickup;

_Static_assert(offsetof(CPickup, iMaterial)       == 0x044, "CPickup::iMaterial");
_Static_assert(offsetof(CPickup, iVerts)          == 0x06C, "CPickup::iVerts");
_Static_assert(offsetof(CPickup, iIndices)        == 0x14C, "CPickup::iIndices");
_Static_assert(offsetof(CPickup, iIdleMesh)       == 0x26C, "CPickup::iIdleMesh");
_Static_assert(offsetof(CPickup, iType)           == 0x2AC, "CPickup::iType");
_Static_assert(offsetof(CPickup, iShardNegCenter) == 0x2B4, "CPickup::iShardNegCenter");
_Static_assert(offsetof(CPickup, iShardSpinAngle) == 0x434, "CPickup::iShardSpinAngle");
_Static_assert(offsetof(CPickup, iShardOffset)    == 0x438, "CPickup::iShardOffset");
_Static_assert(offsetof(CPickup, iShardVel)       == 0x5B8, "CPickup::iShardVel");
_Static_assert(offsetof(CPickup, iSameLayer)      == 0x73C, "CPickup::iSameLayer");
_Static_assert(sizeof(CPickup)                    == 0x740, "CPickup size");

/* CTileEffectBase (0x10 bytes, vtable at +0x0C) */
typedef struct CTileEffectBase {
    int32_t  iTileIdx;          /* +0x00 */
    uint8_t  iCompleted;        /* +0x04 */
    uint8_t  iActive;           /* +0x05 */
    uint8_t  iPad06[2];         /* +0x06 */
    uint32_t iArena;            /* +0x08 (guest CArena*) */
    uint32_t vtable;            /* +0x0C */
} CTileEffectBase;

_Static_assert(sizeof(CTileEffectBase) == 0x10, "CTileEffectBase must be 0x10 bytes");

/* CPowerPath (0xA54 bytes, inherits CTileEffectBase) */
typedef struct CPowerPath {
    CTileEffectBase base;           /* +0x000..+0x00F */
    TVector4        iPathPos[128];  /* +0x010..+0x80F */
    int32_t         iPathTiles[128];/* +0x810..+0xA0F */
    int32_t         iPathLen;       /* +0xA10 */
    TVector4        iStartPos;      /* +0xA14..+0xA23 */
    int32_t         iRingBuf[8];    /* +0xA24..+0xA43 */
    int32_t         iRingHead;      /* +0xA44 */
    int32_t         iCurStep;       /* +0xA48 */
    int32_t         iStepDir;       /* +0xA4C */
    uint8_t         iNeedsReset;    /* +0xA50 */
    uint8_t         iPadA51[3];     /* +0xA51..+0xA53 */
} CPowerPath;

_Static_assert(offsetof(CPowerPath, iPathTiles)  == 0x810, "CPowerPath::iPathTiles");
_Static_assert(offsetof(CPowerPath, iPathLen)    == 0xA10, "CPowerPath::iPathLen");
_Static_assert(offsetof(CPowerPath, iRingBuf)    == 0xA24, "CPowerPath::iRingBuf");
_Static_assert(offsetof(CPowerPath, iNeedsReset) == 0xA50, "CPowerPath::iNeedsReset");
_Static_assert(sizeof(CPowerPath)                == 0xA54, "CPowerPath size");

/* CPickupSpawner (0x34 bytes, inherits CTileEffectBase) */
typedef struct CPickupSpawner {
    CTileEffectBase base;               /* +0x00..+0x0F */
    int32_t         iPickupType;        /* +0x10 */
    TVector4        iPos;               /* +0x14..+0x23 */
    int32_t         iSpawnedPickupIdx;  /* +0x24 */
    int32_t         iPulseVal;          /* +0x28 */
    int32_t         iPulseDir;          /* +0x2C */
    int32_t         iTag;               /* +0x30 */
} CPickupSpawner;

_Static_assert(sizeof(CPickupSpawner) == 0x34, "CPickupSpawner must be 0x34 bytes");

/* CWorldAnimEffect (0x94 bytes, inherits CAnimMeshInstance) */
typedef struct CWorldAnimEffect {
    CAnimMeshInstance base;         /* +0x00..+0x1F (vtable 0x1009B808 at +0x1C) */
    TMatrix4x4        iWorldMatrix; /* +0x20..+0x5F */
    TVector4          iRot;         /* +0x60..+0x6F */
    TVector4          iSurfacePos;  /* +0x70..+0x7F */
    uint8_t           iActive;      /* +0x80 */
    uint8_t           iPad81[3];    /* +0x81..+0x83 */
    int32_t           iLoop;        /* +0x84 */
    uint8_t           iBillboard;   /* +0x88 */
    uint8_t           iPad89[3];    /* +0x89..+0x8B */
    int32_t           iColorMode;   /* +0x8C */
    int32_t           iColorTimer;  /* +0x90 */
} CWorldAnimEffect;

_Static_assert(offsetof(CWorldAnimEffect, iWorldMatrix) == 0x20, "CWorldAnimEffect::iWorldMatrix");
_Static_assert(offsetof(CWorldAnimEffect, iActive)      == 0x80, "CWorldAnimEffect::iActive");
_Static_assert(offsetof(CWorldAnimEffect, iColorMode)   == 0x8C, "CWorldAnimEffect::iColorMode");
_Static_assert(sizeof(CWorldAnimEffect)                 == 0x94, "CWorldAnimEffect size");

/* ================= ARM ABI Bridge Wrappers ================= */
/* CPickup (0x1006C174..0x1006DE1C) */
bool decomp_pickup_ctor(Cpu *cpu);               /* 0x1006C174 */
bool decomp_pickup_dtor(Cpu *cpu);               /* 0x1006C9C8 */
bool decomp_pickup_set_type(Cpu *cpu);           /* 0x1006CAB8 */
bool decomp_pickup_draw(Cpu *cpu);               /* 0x1006D0EC */
bool decomp_pickup_update(Cpu *cpu);             /* 0x1006DB10 */

/* CArena::CheckTileEffects & CPowerPath (0x1004860C..0x100493D8) */
bool decomp_arena_check_tile_effects(Cpu *cpu);  /* 0x1004860C */
bool decomp_powerpath_ctor(Cpu *cpu);            /* 0x100486A8 */
bool decomp_powerpath_dtor(Cpu *cpu);            /* 0x100487D4 */
bool decomp_powerpath_update(Cpu *cpu);          /* 0x1004880C */
bool decomp_powerpath_init(Cpu *cpu);            /* 0x10048E88 */
bool decomp_powerpath_contains_tile(Cpu *cpu);   /* 0x100492C0 */
bool decomp_powerpath_set_active(Cpu *cpu);      /* 0x10049310 */
bool decomp_powerpath_set_start_pos(Cpu *cpu);   /* 0x1004933C */
bool decomp_powerpath_is_clear(Cpu *cpu);        /* 0x10049384 */

/* CPickupSpawner (0x100493DC..0x10049BBC) */
bool decomp_spawner_ctor(Cpu *cpu);              /* 0x100493DC */
bool decomp_spawner_dtor(Cpu *cpu);              /* 0x1004945C */
bool decomp_spawner_set_active(Cpu *cpu);        /* 0x10049474 */
bool decomp_spawner_update(Cpu *cpu);            /* 0x1004948C */
bool decomp_spawner_init(Cpu *cpu);              /* 0x10049AE8 */
bool decomp_spawner_set_pos(Cpu *cpu);           /* 0x10049B9C */
bool decomp_spawner_matches_tile(Cpu *cpu);      /* 0x10049BAC */

/* CWorldAnimEffect (0x10049BC0..0x1004A04C) */
bool decomp_worldanim_ctor(Cpu *cpu);            /* 0x10049BC0 */
bool decomp_worldanim_dtor(Cpu *cpu);            /* 0x10049C78 */
bool decomp_worldanim_start(Cpu *cpu);           /* 0x10049C88 */
bool decomp_worldanim_set_colormode(Cpu *cpu);   /* 0x10049CC4 */
bool decomp_worldanim_draw(Cpu *cpu);            /* 0x10049CF4 */
bool decomp_worldanim_update(Cpu *cpu);          /* 0x10049F94 */

/* CTileEffectBase / CPowerPath / CPickupSpawner inline vtable accessors */
bool decomp_tilefx_get_tile(Cpu *cpu);           /* 0x10095464 */
bool decomp_powerpath_get_tag(Cpu *cpu);         /* 0x1009546C */
bool decomp_spawner_get_tag(Cpu *cpu);           /* 0x10095474 */
bool decomp_spawner_is_clear(Cpu *cpu);          /* 0x1009547C */
bool decomp_tilefx_noop_1(Cpu *cpu);             /* 0x10095484 */
bool decomp_spawner_set_type(Cpu *cpu);          /* 0x10095488 */
bool decomp_tilefx_noop_2(Cpu *cpu);             /* 0x10095490 */
bool decomp_spawner_set_tag(Cpu *cpu);           /* 0x10095494 */

#endif /* SNAKES_DECOMP_ENTITIES_H */
