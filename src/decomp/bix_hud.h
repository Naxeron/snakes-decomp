#ifndef SNAKES_DECOMP_BIX_HUD_H
#define SNAKES_DECOMP_BIX_HUD_H

#include "snakes_types.h"
#include "utils_pak_crypto.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest VTable Addresses ================= */
#define VTABLE_CBIXBASE         0x1009C524u
#define VTABLE_CBIXHUNTER       0x1009BA8Cu
#define VTABLE_CBIXBLOCKER      0x1009B950u
#define VTABLE_CPROGRESSBAR     0x1009B57Cu
#define VTABLE_CSPRITEBAR       0x1009B3B4u
#define VTABLE_CCOUNTDOWNTIMER  0x1009B698u

/* ================= Exact Guest Struct Layouts ================= */

/* CBixBase (0x2E0 bytes, vtable at +0x2DC) */
typedef struct CBixBase {
    int32_t           iTrailHead;      /* +0x000 */
    TVector4          iTrail[32];      /* +0x004..+0x203 */
    int32_t           iState;          /* +0x204 */
    int32_t           iField208;       /* +0x208 */
    int32_t           iDir;            /* +0x20C */
    int32_t           iNextDir;        /* +0x210 */
    TVector4          iPrevGridPos;    /* +0x214..+0x223 */
    TVector4          iGridPos;        /* +0x224..+0x233 */
    TVector4          iTargetGridPos;  /* +0x234..+0x243 */
    int32_t           iWait;           /* +0x244 */
    TVector4          iStepDelta;      /* +0x248..+0x257 */
    TVector4          iWorldPos;       /* +0x258..+0x267 */
    TMatrix4x4        iWorldMatrix;    /* +0x268..+0x2A7 */
    TFixed            iTargetAngle;    /* +0x2A8 */
    TFixed            iTurnStep;       /* +0x2AC */
    TFixed            iAngle;          /* +0x2B0 */
    uint32_t          iActiveMesh;     /* +0x2B4 (guest CAnimMeshInstance*) */
    CAnimMeshInstance iDieMesh;        /* +0x2B8..+0x2D7 */
    uint8_t           iAlive;          /* +0x2D8 */
    uint8_t           iSameSide;       /* +0x2D9 */
    uint8_t           iPad2DA[2];      /* +0x2DA..+0x2DB */
    uint32_t          vtable;          /* +0x2DC */
} CBixBase;

_Static_assert(offsetof(CBixBase, iState)       == 0x204, "CBixBase::iState");
_Static_assert(offsetof(CBixBase, iGridPos)     == 0x224, "CBixBase::iGridPos");
_Static_assert(offsetof(CBixBase, iWorldMatrix) == 0x268, "CBixBase::iWorldMatrix");
_Static_assert(offsetof(CBixBase, iDieMesh)     == 0x2B8, "CBixBase::iDieMesh");
_Static_assert(offsetof(CBixBase, vtable)       == 0x2DC, "CBixBase::vtable");
_Static_assert(sizeof(CBixBase)                 == 0x2E0, "CBixBase size");

/* CBixHunter (0x320 bytes, layer 8, eats pickups) */
typedef struct CBixHunter {
    CBixBase          base;            /* +0x000..+0x2DF */
    CAnimMeshInstance iEatMesh;        /* +0x2E0..+0x2FF */
    CAnimMeshInstance iMoveMesh;       /* +0x300..+0x31F */
} CBixHunter;

_Static_assert(sizeof(CBixHunter) == 0x320, "CBixHunter size");

/* CBixBlocker (0x300 bytes, layer 9, chases/blocks snake) */
typedef struct CBixBlocker {
    CBixBase          base;            /* +0x000..+0x2DF */
    CAnimMeshInstance iMoveMesh;       /* +0x2E0..+0x2FF */
} CBixBlocker;

_Static_assert(sizeof(CBixBlocker) == 0x300, "CBixBlocker size");

/* CProgressBar (0x340 bytes, inherits CBase) */
typedef struct CProgressBar {
    uint32_t vtable;              /* +0x000 (0x1009B57C) */
    TVector4 iOuterVerts[4];      /* +0x004..+0x043 */
    TVector4 iInnerVerts[4];      /* +0x044..+0x083 */
    int32_t  iField84;            /* +0x084 */
    TVector4 iExtraVertsA[20];    /* +0x088..+0x1C7 */
    TVector4 iExtraVertsB[20];    /* +0x1C8..+0x307 */
    int32_t  iPad308;             /* +0x308 */
    uint32_t iColor;              /* +0x30C */
    TFixed   iMaxVal;             /* +0x310 */
    TFixed   iScale;              /* +0x314 */
    TFixed   iCurVal;             /* +0x318 */
    TFixed   iMidX;               /* +0x31C */
    uint8_t  iCentered;           /* +0x320 */
    uint8_t  iPad321[3];          /* +0x321..+0x323 */
    TFixed   iFlash;              /* +0x324 */
    TFixed   iBaseR, iBaseG, iBaseB;   /* +0x328..+0x333 */
    TFixed   iFlashR, iFlashG, iFlashB;/* +0x334..+0x33F */
} CProgressBar;

_Static_assert(offsetof(CProgressBar, iColor)   == 0x30C, "CProgressBar::iColor");
_Static_assert(offsetof(CProgressBar, iCentered)== 0x320, "CProgressBar::iCentered");
_Static_assert(sizeof(CProgressBar)             == 0x340, "CProgressBar size");

/* CSpriteBar (0x28 bytes, inherits CBase) */
typedef struct CSpriteBar {
    uint32_t vtable;              /* +0x00 (0x1009B3B4) */
    TFixed   iScale;              /* +0x04 */
    TFixed   iCurVal;             /* +0x08 */
    int32_t  iFlashFrames;        /* +0x0C */
    int32_t  iY;                  /* +0x10 */
    int32_t  iX;                  /* +0x14 */
    uint32_t iMainSprite;         /* +0x18 (guest CSprite*) */
    uint32_t iGlowSprite;         /* +0x1C (guest CSprite*) */
    uint32_t iMainSpriteRef;      /* +0x20 */
    uint32_t iGlowSpriteRef;      /* +0x24 */
} CSpriteBar;

_Static_assert(sizeof(CSpriteBar) == 0x28, "CSpriteBar size");

/* CCountdownTimer (0x28 bytes, inherits CBase) */
typedef struct CCountdownTimer {
    uint32_t vtable;              /* +0x00 (0x1009B698) */
    uint32_t iSprite;             /* +0x04 (guest CSprite*) */
    int32_t  iDuration;           /* +0x08 */
    uint32_t iStartTicks;         /* +0x0C */
    uint32_t iNowTicks;           /* +0x10 */
    uint32_t iPauseTicks;         /* +0x14 */
    int32_t  iBlinkCnt;           /* +0x18 */
    int32_t  iY;                  /* +0x1C */
    int32_t  iX;                  /* +0x20 */
    uint8_t  iExpired;            /* +0x24 */
    uint8_t  iField25;            /* +0x25 */
    uint8_t  iPaused;             /* +0x26 */
    uint8_t  iPad27;              /* +0x27 */
} CCountdownTimer;

_Static_assert(sizeof(CCountdownTimer) == 0x28, "CCountdownTimer size");

/* ================= ARM ABI Bridge Wrappers ================= */
/* CBixBase (0x10007798..0x10007C04) */
bool decomp_bixbase_ctor(Cpu *cpu);               /* 0x10007798 */
bool decomp_bixbase_dtor(Cpu *cpu);               /* 0x100078A4 */
bool decomp_bixbase_init_pos(Cpu *cpu);           /* 0x10007904 */
bool decomp_bixbase_push_trail(Cpu *cpu);         /* 0x1000795C */
bool decomp_bixbase_clear_trail(Cpu *cpu);        /* 0x10007984 */
bool decomp_bixbase_is_in_trail(Cpu *cpu);        /* 0x100079D0 */
bool decomp_bixbase_get_world_pos(Cpu *cpu);      /* 0x10007A54 */
bool decomp_bixbase_get_next_angle(Cpu *cpu);     /* 0x10007A68 */
bool decomp_bixbase_draw(Cpu *cpu);               /* 0x10007B54 */
bool decomp_bixbase_overlaps_mask(Cpu *cpu);      /* 0x10007C04 */

/* CBixHunter (0x10007C50..0x10009168) */
bool decomp_bixhunter_ctor(Cpu *cpu);             /* 0x10007C50 */
bool decomp_bixhunter_dtor(Cpu *cpu);             /* 0x10007CE4 */
bool decomp_bixhunter_update_logic(Cpu *cpu);     /* 0x10007D2C */
bool decomp_bixhunter_on_hit(Cpu *cpu);           /* 0x10008FC8 */
bool decomp_bixhunter_step_visual(Cpu *cpu);      /* 0x10008FEC */
bool decomp_bixhunter_update_matrix(Cpu *cpu);    /* 0x10009168 */

/* CBixBlocker (0x100092F4..0x1000A1C0) */
bool decomp_bixblocker_ctor(Cpu *cpu);            /* 0x100092F4 */
bool decomp_bixblocker_dtor(Cpu *cpu);            /* 0x10009364 */
bool decomp_bixblocker_update_logic(Cpu *cpu);    /* 0x100093A0 */
bool decomp_bixblocker_step_visual(Cpu *cpu);     /* 0x1000A0DC */
bool decomp_bixblocker_update_matrix(Cpu *cpu);   /* 0x1000A1C0 */

/* CRenderer3D::~CRenderer3D (0x1002C958) */
bool decomp_rend_dtor(Cpu *cpu);                  /* 0x1002C958 */

/* CProgressBar (0x10038E60..0x10039538) */
bool decomp_progbar_ctor(Cpu *cpu);               /* 0x10038E60 */
bool decomp_progbar_dtor(Cpu *cpu);               /* 0x100391E8 */
bool decomp_progbar_set_value(Cpu *cpu);          /* 0x10039278 */
bool decomp_progbar_update(Cpu *cpu);             /* 0x10039370 */
bool decomp_progbar_draw(Cpu *cpu);               /* 0x10039538 */

/* CSpriteBar (0x10039600..0x1003999C) */
bool decomp_spritebar_ctor(Cpu *cpu);             /* 0x10039600 / 0x10039604 */
bool decomp_spritebar_set_max(Cpu *cpu);          /* 0x10039734 */
bool decomp_spritebar_dtor(Cpu *cpu);             /* 0x10039798 */
bool decomp_spritebar_set_value(Cpu *cpu);        /* 0x10039810 */
bool decomp_spritebar_draw(Cpu *cpu);             /* 0x10039914 */
bool decomp_spritebar_update(Cpu *cpu);           /* 0x1003999C */

/* CCountdownTimer (0x100399B8..0x10039CB0) */
bool decomp_timer_ctor(Cpu *cpu);                 /* 0x100399B8 / 0x100399BC */
bool decomp_timer_dtor(Cpu *cpu);                 /* 0x10039A3C */
bool decomp_timer_set_duration(Cpu *cpu);         /* 0x10039A90 */
bool decomp_timer_start(Cpu *cpu);                /* 0x10039AB0 */
bool decomp_timer_pause(Cpu *cpu);                /* 0x10039AD4 */
bool decomp_timer_resume(Cpu *cpu);               /* 0x10039AEC */
bool decomp_timer_draw(Cpu *cpu);                 /* 0x10039B1C */
bool decomp_timer_update(Cpu *cpu);               /* 0x10039B74 */
bool decomp_timer_get_elapsed(Cpu *cpu);          /* 0x10039C8C */
bool decomp_timer_get_remaining(Cpu *cpu);        /* 0x10039CB0 */

#endif /* SNAKES_DECOMP_BIX_HUD_H */
