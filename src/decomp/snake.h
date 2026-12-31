#ifndef SNAKES_DECOMP_SNAKE_H
#define SNAKES_DECOMP_SNAKE_H

#include "snakes_types.h"
#include "arena.h"
#include "bix_hud.h"
#include "camera3d.h"
#include "mesh3d.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest VTable Addresses ================= */
#define VTABLE_CSNAKE           0x1009B3A8u
#define VTABLE_CSNAKEATTACHBASE 0x1009C6D4u
#define VTABLE_CSNAKECUBEFX     0x1009C508u
#define VTABLE_CSNAKECOMPASS    0x1009B548u
#define VTABLE_CSNAKEORBITFX    0x1009C29Cu

/* ================= Exact Guest Struct Layouts ================= */

/* CTrigger (0x40 bytes, array owned by CArena::iTriggers) */
typedef struct CTrigger {
    uint32_t iScriptable;     /* +0x00 (guest CTileEffectBase*) */
    int32_t  iType;           /* +0x04 (0=none, 1=done, 2=timer, 3=count) */
    int32_t  iId;             /* +0x08 */
    uint32_t iDeps;           /* +0x0C */
    int32_t  iNumDeps;        /* +0x10 */
    int32_t  iDepOp;          /* +0x14 */
    int32_t  iMinTime;        /* +0x18 */
    int32_t  iMaxTime;        /* +0x1C */
    int32_t  iCurTime;        /* +0x20 */
    int32_t  iActive;         /* +0x24 */
    uint8_t  iEnabled;        /* +0x28 */
    uint8_t  iPad29[3];       /* +0x29..+0x2B */
    int32_t  iTargetCount;    /* +0x2C */
    uint32_t iStartTick;      /* +0x30 */
    uint32_t iNowTick;        /* +0x34 */
    uint8_t  iFired;          /* +0x38 */
    uint8_t  iPad39[3];       /* +0x39..+0x3B */
    int32_t  iCurCount;       /* +0x3C */
} CTrigger;

_Static_assert(sizeof(CTrigger) == 0x40, "CTrigger must be 0x40 bytes");

/* CSnakeAttachBase (0x50 bytes, vtable at +0x4C) */
typedef struct CSnakeAttachBase {
    uint32_t   iSnake;        /* +0x00 (guest CSnake*) */
    TMatrix4x4 iWorldMatrix;  /* +0x04..+0x43 */
    TFixed     iHeadYaw;      /* +0x44 */
    uint8_t    iActive;       /* +0x48 */
    uint8_t    iPad49[3];     /* +0x49..+0x4B */
    uint32_t   vtable;        /* +0x4C */
} CSnakeAttachBase;

_Static_assert(offsetof(CSnakeAttachBase, vtable) == 0x4C, "CSnakeAttachBase::vtable");
_Static_assert(sizeof(CSnakeAttachBase) == 0x50, "CSnakeAttachBase size");

/* CSnakeCubeFX (0x6E4 bytes, vtable 0x1009C508 at +0x4C) */
typedef struct CSnakeCubeFX {
    CSnakeAttachBase base;            /* +0x000..+0x04F */
    TVector4         iCubeVerts[8];   /* +0x050..+0x0CF */
    uint32_t         iCubeTris[36];   /* +0x0D0..+0x15F */
    uint32_t         iCubeEdges[24];  /* +0x160..+0x1BF */
    TVector4         iTrailVerts[32]; /* +0x1C0..+0x3BF */
    int32_t          iTrailHead;      /* +0x3C0 */
    TVector4         iOrbitPath[32];  /* +0x3C4..+0x5C3 */
    TFixed           iField5C4;       /* +0x5C4 */
    TFixed           iOrbitYaw;       /* +0x5C8 */
    TFixed           iField5CC;       /* +0x5CC */
    TFixed           iField5D0;       /* +0x5D0 */
    TFixed           iField5D4;       /* +0x5D4 */
    TFixed           iCubeSpin;       /* +0x5D8 */
    TFixed           iField5DC;       /* +0x5DC */
    TFixed           iField5E0;       /* +0x5E0 */
    uint32_t         iTrailIdx[64];   /* +0x5E4..+0x6E3 */
} CSnakeCubeFX;

_Static_assert(offsetof(CSnakeCubeFX, iTrailVerts) == 0x1C0, "CSnakeCubeFX::iTrailVerts");
_Static_assert(offsetof(CSnakeCubeFX, iOrbitPath)  == 0x3C4, "CSnakeCubeFX::iOrbitPath");
_Static_assert(offsetof(CSnakeCubeFX, iCubeSpin)   == 0x5D8, "CSnakeCubeFX::iCubeSpin");
_Static_assert(offsetof(CSnakeCubeFX, iTrailIdx)   == 0x5E4, "CSnakeCubeFX::iTrailIdx");
_Static_assert(sizeof(CSnakeCubeFX)                == 0x6E4, "CSnakeCubeFX size");

/* CSnakeCompass (0x168 bytes, vtable 0x1009B548 at +0x4C) */
typedef struct CSnakeCompass {
    CSnakeAttachBase base;            /* +0x000..+0x04F */
    uint32_t         iDirFlags[4];    /* +0x050..+0x05F */
    TVector4         iDirVecs[4];     /* +0x060..+0x09F */
    int32_t          iNumTargets;     /* +0x0A0 */
    uint32_t         iLineIdx[6];     /* +0x0A4..+0x0BB */
    TVector4         iArrowVerts[5];  /* +0x0BC..+0x10B */
    uint32_t         iArrowTris[6];   /* +0x10C..+0x123 */
    uint32_t         iArrowEdges[12]; /* +0x124..+0x153 */
    int32_t          iSweepDir;       /* +0x154 */
    TFixed           iSpinAngle;      /* +0x158 */
    TFixed           iSweepAngle;     /* +0x15C */
    uint8_t          iLockedOn;       /* +0x160 */
    uint8_t          iPad161[7];      /* +0x161..+0x167 */
} CSnakeCompass;

_Static_assert(offsetof(CSnakeCompass, iArrowVerts) == 0x0BC, "CSnakeCompass::iArrowVerts");
_Static_assert(offsetof(CSnakeCompass, iLockedOn)   == 0x160, "CSnakeCompass::iLockedOn");
_Static_assert(sizeof(CSnakeCompass)                == 0x168, "CSnakeCompass size");

/* CSnakeOrbitFX (0xEC bytes, vtable 0x1009C29C at +0x4C) */
typedef struct CSnakeOrbitFX {
    CSnakeAttachBase base;            /* +0x000..+0x04F */
    TVector4         iPyrVerts[5];    /* +0x050..+0x09F */
    uint32_t         iPyrEdges[16];   /* +0x0A0..+0x0DF */
    int32_t          iOrbitPhase;     /* +0x0E0 */
    int32_t          iCount;          /* +0x0E4 */
    int32_t          iPhaseStep;      /* +0x0E8 */
} CSnakeOrbitFX;

_Static_assert(offsetof(CSnakeOrbitFX, iPyrEdges) == 0x0A0, "CSnakeOrbitFX::iPyrEdges");
_Static_assert(offsetof(CSnakeOrbitFX, iCount)    == 0x0E4, "CSnakeOrbitFX::iCount");
_Static_assert(sizeof(CSnakeOrbitFX)              == 0x0EC, "CSnakeOrbitFX size");

/* TSnakeNode (0x58 bytes) */
typedef struct TSnakeNode {
    TVector4 iGridPos;   /* +0x00..+0x0F */
    TVector4 iWorldPos;  /* +0x10..+0x1F */
    TVector4 iRot;       /* +0x20..+0x2F */
    TVector4 iPosDelta;  /* +0x30..+0x3F */
    TVector4 iRotDelta;  /* +0x40..+0x4F */
    uint32_t iFlags;     /* +0x50 (0x8000=new, 0x4000=tp, 0x1000=spline, 0x800=grid, 0x400=bulge) */
    TFixed   iScale;     /* +0x54 */
} TSnakeNode;

_Static_assert(sizeof(TSnakeNode) == 0x58, "TSnakeNode must be 0x58 bytes");

/* CScoreCounter (0xF4 bytes, embedded at CSnake+0xA50 and CSnake+0xB5C) */
typedef struct CScoreCounter {
    int32_t  iLastPoints;       /* +0x00 */
    uint32_t iLastColor;        /* +0x04 */
    int32_t  iPopupVals[16];    /* +0x08..+0x47 */
    uint32_t iPopupColors[16];  /* +0x48..+0x87 */
    TFixed   iPopupScales[16];  /* +0x88..+0xC7 */
    int32_t  iPopupTimer;       /* +0xC8 */
    int32_t  iPopupHead;        /* +0xCC */
    int32_t  iPopupTail;        /* +0xD0 */
    uint8_t  iAddedThisTick;    /* +0xD4 */
    uint8_t  iPadD5[3];         /* +0xD5..+0xD7 */
    int32_t  iFlashTimer;       /* +0xD8 */
    int32_t  iRawScore;         /* +0xDC */
    int32_t  iTotalScore;       /* +0xE0 */
    int32_t  iDisplayScore;     /* +0xE4 */
    int32_t  iMultiplier;       /* +0xE8 */
    int32_t  iMaxMultiplier;    /* +0xEC */
    uint8_t  iEnabled;          /* +0xF0 */
    uint8_t  iPadF1[3];         /* +0xF1..+0xF3 */
} CScoreCounter;

_Static_assert(offsetof(CScoreCounter, iPopupScales)   == 0x88, "CScoreCounter::iPopupScales");
_Static_assert(offsetof(CScoreCounter, iTotalScore)    == 0xE0, "CScoreCounter::iTotalScore");
_Static_assert(offsetof(CScoreCounter, iMultiplier)    == 0xE8, "CScoreCounter::iMultiplier");
_Static_assert(offsetof(CScoreCounter, iEnabled)       == 0xF0, "CScoreCounter::iEnabled");
_Static_assert(sizeof(CScoreCounter)                   == 0xF4, "CScoreCounter must be 0xF4 bytes");

/* CSnake (0x1524 bytes, inherits CBase) */
typedef struct CSnake {
    uint32_t      vtable;               /* +0x0000 (0x1009B3A8) */
    int32_t       iRingHead;            /* +0x0004 (0..63, -1 before spawn) */
    int32_t       iDir;                 /* +0x0008 */
    int32_t       iPrevDir;             /* +0x000C */
    int32_t       iNextDir;             /* +0x0010 */
    TSnakeNode    iTargetNode;          /* +0x0014..+0x006B */
    TSnakeNode    iHeadNode;            /* +0x006C..+0x00C3 */
    TSnakeNode    iDeltaNode;           /* +0x00C4..+0x011B */
    TFixed        iMoveAccum;           /* +0x011C */
    TFixed        iSpeed;               /* +0x0120 */
    int32_t       iSubStep;             /* +0x0124 (0..3) */
    TFixed        iBaseSpeed;           /* +0x0128 */
    TVector4      iCamTargetPos;        /* +0x012C..+0x013B */
    TVector4      iPrevCamTargetPos;    /* +0x013C..+0x014B */
    TVector4      iPrevHeadGridPos;     /* +0x014C..+0x015B */
    TFixed        iHeadForwardOff;      /* +0x015C */
    TFixed        iTiltAngle;           /* +0x0160 */
    uint8_t       iFlipping;            /* +0x0164 */
    uint8_t       iPad165[3];           /* +0x0165..+0x0167 */
    int32_t       iFlipStep;            /* +0x0168 */
    uint32_t      iMeshVerts;           /* +0x016C (guest TVector4[325]) */
    uint32_t      iMeshIndices;         /* +0x0170 (guest uint32_t[]) */
    int32_t       iVertCount;           /* +0x0174 */
    int32_t       iIndexCount;          /* +0x0178 */
    uint32_t      iRingBuf;             /* +0x017C (guest TSnakeNode[64]) */
    int32_t       iLength;              /* +0x0180 */
    TSnakeNode    iFlipNodesA[7];       /* +0x0184..+0x03EB */
    TSnakeNode    iFlipNodesB[7];       /* +0x03EC..+0x0653 */
    uint8_t       iGhostActive;         /* +0x0654 */
    uint8_t       iPad655[3];           /* +0x0655..+0x0657 */
    uint32_t      iSavedRing;           /* +0x0658 (guest TSnakeNode[64]) */
    int32_t       iSavedLen;            /* +0x065C */
    TFixed        iSavedScale;          /* +0x0660 */
    uint32_t      iArena;               /* +0x0664 (guest CArena*) */
    TVector4      iCrossSec[5];         /* +0x0668..+0x06B7 */
    TVector4      iSqTileVerts[4];      /* +0x06B8..+0x06F7 */
    TVector4      iHexTileVerts[6];     /* +0x06F8..+0x0757 */
    TVector4      iHeadVerts[15];       /* +0x0758..+0x0847 */
    uint32_t      iHeadIndices[60];     /* +0x0848..+0x0937 */
    TVector4      iTailVerts[10];       /* +0x0938..+0x09D7 */
    uint32_t      iTailIndices[30];     /* +0x09D8..+0x0A4F */
    CScoreCounter iChainScore;          /* +0x0A50..+0x0B43 */
    uint8_t       iInCombo;             /* +0x0B44 */
    uint8_t       iComboHasStart;       /* +0x0B45 */
    uint8_t       iPadB46[2];           /* +0x0B46..+0x0B47 */
    int32_t       iFieldB48;            /* +0x0B48 */
    int32_t       iComboStartTile;      /* +0x0B4C */
    int32_t       iComboEndTile;        /* +0x0B50 */
    uint32_t      iStartTick;           /* +0x0B54 */
    uint32_t      iNowTick;             /* +0x0B58 */
    CScoreCounter iTotalScore;          /* +0x0B5C..+0x0C4F */
    uint32_t      iFirstKillTime;       /* +0x0C50 */
    int32_t       iTotalSliced;         /* +0x0C54 */
    int32_t       iTotalKills;          /* +0x0C58 */
    uint8_t       iPlayerIdx;           /* +0x0C5C */
    uint8_t       iMultFlashActive;     /* +0x0C5D */
    uint8_t       iPadC5E[2];           /* +0x0C5E..+0x0C5F */
    TFixed        iMultFlashScale;      /* +0x0C60 */
    int32_t       iMultFlashTimer;      /* +0x0C64 */
    int32_t       iFieldC68;            /* +0x0C68 */
    uint8_t       iDying;               /* +0x0C6C */
    uint8_t       iDead;                /* +0x0C6D */
    uint8_t       iExploded;            /* +0x0C6E */
    uint8_t       iPadC6F;              /* +0x0C6F */
    int32_t       iSpawnInvuln;         /* +0x0C70 */
    uint32_t      iEngine;              /* +0x0C74 (guest CgameEngine*) */
    uint32_t      iFieldC78;            /* +0x0C78 */
    uint32_t      iExplosionFX;         /* +0x0C7C (guest CExplosionFX*) */
    TFixed        iSubFrac;             /* +0x0C80 */
    TFixed        iSavedSubFrac;        /* +0x0C84 */
    int32_t       iHeldPowerup;         /* +0x0C88 */
    int32_t       iActivePowerups[4];   /* +0x0C8C..+0x0C9B */
    int32_t       iPowerupTimers[4];    /* +0x0C9C..+0x0CAB */
    int32_t       iFieldCAC;            /* +0x0CAC */
    TFixed        iFlashPhase;          /* +0x0CB0 */
    TFixed        iFlashStep;           /* +0x0CB4 */
    uint8_t       iFlashDir;            /* +0x0CB8 */
    uint8_t       iIsAI;                /* +0x0CB9 */
    uint8_t       iPadCBA[2];           /* +0x0CBA..+0x0CBB */
    int32_t       iEnergy;              /* +0x0CBC */
    int32_t       iEnergyRegenTick;     /* +0x0CC0 */
    uint8_t       iKeyDown[9];          /* +0x0CC4..+0x0CCC */
    uint8_t       iKeyHandled[9];       /* +0x0CCD..+0x0CD5 */
    uint8_t       iFrozen;              /* +0x0CD6 */
    uint8_t       iDamageFlash;         /* +0x0CD7 */
    uint8_t       iShowCompass;         /* +0x0CD8 */
    uint8_t       iPadCD9[3];           /* +0x0CD9..+0x0CDB */
    uint32_t      iCompass;             /* +0x0CDC (guest CSnakeCompass*) */
    uint32_t      iOrbitFX;             /* +0x0CE0 (guest CSnakeOrbitFX*) */
    uint8_t       iHitWallThisTile;     /* +0x0CE4 */
    uint8_t       iPadCE5[3];           /* +0x0CE5..+0x0CE7 */
    int32_t       iLastPickupEvent;     /* +0x0CE8 */
    uint8_t       iGrowForever;         /* +0x0CEC */
    uint8_t       iPadCED[3];           /* +0x0CED..+0x0CEF */
    int32_t       iPendingGrow;         /* +0x0CF0 */
    uint8_t       iPendingFlip;         /* +0x0CF4 */
    uint8_t       iFieldCF5;            /* +0x0CF5 */
    uint8_t       iPendingTeleport;     /* +0x0CF6 */
    uint8_t       iPadCF7;              /* +0x0CF7 */
    int32_t       iInitTargetLen;       /* +0x0CF8 */
    uint8_t       iInitGrowing;         /* +0x0CFC */
    uint8_t       iVisible;             /* +0x0CFD */
    uint8_t       iFieldCFE;            /* +0x0CFE */
    uint8_t       iActive;              /* +0x0CFF */
    uint32_t      iReplayBuf[512];      /* +0x0D00..+0x14FF */
    uint32_t      iReplayWriteIdx;      /* +0x1500 */
    uint32_t      iReplayReadIdx;       /* +0x1504 */
    uint8_t       iGhostMode;           /* +0x1508 */
    uint8_t       iPlaybackMode;        /* +0x1509 */
    uint8_t       iBouncedThisTile;     /* +0x150A */
    uint8_t       iPad150B;             /* +0x150B */
    int32_t       iCollideCooldown[4];  /* +0x150C..+0x151B */
    uint32_t      iSnakeColor;          /* +0x151C */
    uint8_t       iCanCollide;          /* +0x1520 */
    uint8_t       iPad1521[3];          /* +0x1521..+0x1523 */
} CSnake;

_Static_assert(offsetof(CSnake, iTargetNode)      == 0x0014, "CSnake::iTargetNode");
_Static_assert(offsetof(CSnake, iHeadNode)        == 0x006C, "CSnake::iHeadNode");
_Static_assert(offsetof(CSnake, iDeltaNode)       == 0x00C4, "CSnake::iDeltaNode");
_Static_assert(offsetof(CSnake, iMoveAccum)       == 0x011C, "CSnake::iMoveAccum");
_Static_assert(offsetof(CSnake, iCamTargetPos)    == 0x012C, "CSnake::iCamTargetPos");
_Static_assert(offsetof(CSnake, iFlipNodesA)      == 0x0184, "CSnake::iFlipNodesA");
_Static_assert(offsetof(CSnake, iFlipNodesB)      == 0x03EC, "CSnake::iFlipNodesB");
_Static_assert(offsetof(CSnake, iGhostActive)     == 0x0654, "CSnake::iGhostActive");
_Static_assert(offsetof(CSnake, iArena)           == 0x0664, "CSnake::iArena");
_Static_assert(offsetof(CSnake, iCrossSec)        == 0x0668, "CSnake::iCrossSec");
_Static_assert(offsetof(CSnake, iSqTileVerts)     == 0x06B8, "CSnake::iSqTileVerts");
_Static_assert(offsetof(CSnake, iHexTileVerts)    == 0x06F8, "CSnake::iHexTileVerts");
_Static_assert(offsetof(CSnake, iHeadVerts)       == 0x0758, "CSnake::iHeadVerts");
_Static_assert(offsetof(CSnake, iHeadIndices)     == 0x0848, "CSnake::iHeadIndices");
_Static_assert(offsetof(CSnake, iTailVerts)       == 0x0938, "CSnake::iTailVerts");
_Static_assert(offsetof(CSnake, iTailIndices)     == 0x09D8, "CSnake::iTailIndices");
_Static_assert(offsetof(CSnake, iChainScore)      == 0x0A50, "CSnake::iChainScore");
_Static_assert(offsetof(CSnake, iInCombo)         == 0x0B44, "CSnake::iInCombo");
_Static_assert(offsetof(CSnake, iTotalScore)      == 0x0B5C, "CSnake::iTotalScore");
_Static_assert(offsetof(CSnake, iPlayerIdx)       == 0x0C5C, "CSnake::iPlayerIdx");
_Static_assert(offsetof(CSnake, iDying)           == 0x0C6C, "CSnake::iDying");
_Static_assert(offsetof(CSnake, iEngine)          == 0x0C74, "CSnake::iEngine");
_Static_assert(offsetof(CSnake, iHeldPowerup)     == 0x0C88, "CSnake::iHeldPowerup");
_Static_assert(offsetof(CSnake, iActivePowerups)  == 0x0C8C, "CSnake::iActivePowerups");
_Static_assert(offsetof(CSnake, iPowerupTimers)   == 0x0C9C, "CSnake::iPowerupTimers");
_Static_assert(offsetof(CSnake, iKeyDown)         == 0x0CC4, "CSnake::iKeyDown");
_Static_assert(offsetof(CSnake, iKeyHandled)      == 0x0CCD, "CSnake::iKeyHandled");
_Static_assert(offsetof(CSnake, iCompass)         == 0x0CDC, "CSnake::iCompass");
_Static_assert(offsetof(CSnake, iActive)          == 0x0CFF, "CSnake::iActive");
_Static_assert(offsetof(CSnake, iReplayBuf)       == 0x0D00, "CSnake::iReplayBuf");
_Static_assert(offsetof(CSnake, iReplayWriteIdx)  == 0x1500, "CSnake::iReplayWriteIdx");
_Static_assert(offsetof(CSnake, iCollideCooldown) == 0x150C, "CSnake::iCollideCooldown");
_Static_assert(offsetof(CSnake, iSnakeColor)      == 0x151C, "CSnake::iSnakeColor");
_Static_assert(offsetof(CSnake, iCanCollide)      == 0x1520, "CSnake::iCanCollide");
_Static_assert(sizeof(CSnake)                     == 0x1524, "CSnake must be 0x1524 bytes");

/* ================= Shared Standalone Helpers ================= */
bool     snake_has_powerup(const CSnake *s, int32_t powerup_id);
void     snake_orbit_reset(CSnakeOrbitFX *fx);
void     snake_orbit_get_pos(const CSnakeOrbitFX *fx, int32_t idx, TVector4 *out);
void     snake_orbit_add(CSnakeOrbitFX *fx);
void     snake_orbit_remove(CSnakeOrbitFX *fx);
void     score_reset(CScoreCounter *sc);
void     score_add(CScoreCounter *sc, int32_t points, uint32_t color, int32_t show_popup);
void     score_update(CScoreCounter *sc);
void     snakenode_reset(TSnakeNode *n);
void     snake_ctrl_reset(int32_t player_idx);
void     snake_handle_4way_key(Cpu *cpu, CSnake *s, int32_t dir4, uint8_t pressed);

/* ================= ARM ABI Bridge Wrappers: CTrigger ================= */
bool decomp_trigger_set_start(Cpu *cpu);          /* 0x1007DD18 */
bool decomp_trigger_update(Cpu *cpu);             /* 0x1007DD24 */
bool decomp_trigger_set_active(Cpu *cpu);         /* 0x1007DE0C */

/* ================= ARM ABI Bridge Wrappers: CSnake Attachments ================= */
bool decomp_attachbase_ctor(Cpu *cpu);            /* 0x10005688 */
bool decomp_attachbase_dtor(Cpu *cpu);            /* 0x100056EC */
bool decomp_attachbase_update(Cpu *cpu);          /* 0x10005704 */
bool decomp_cubefx_ctor(Cpu *cpu);                /* 0x10005B54 */
bool decomp_cubefx_dtor(Cpu *cpu);                /* 0x10005F10 */
bool decomp_cubefx_draw(Cpu *cpu);                /* 0x10005F84 */
bool decomp_cubefx_update(Cpu *cpu);              /* 0x10006444 */
bool decomp_compass_ctor(Cpu *cpu);               /* 0x100064B0 */
bool decomp_compass_dtor(Cpu *cpu);               /* 0x100067AC */
bool decomp_compass_draw(Cpu *cpu);               /* 0x100067FC */
bool decomp_compass_update(Cpu *cpu);             /* 0x10006ACC */
bool decomp_orbitfx_ctor(Cpu *cpu);               /* 0x10006DD8 */
bool decomp_orbitfx_reset(Cpu *cpu);              /* 0x10006F88 */
bool decomp_orbitfx_dtor(Cpu *cpu);               /* 0x10006F9C */
bool decomp_orbitfx_draw(Cpu *cpu);               /* 0x10006FCC */
bool decomp_orbitfx_update(Cpu *cpu);             /* 0x10007380 */
bool decomp_orbitfx_get_pos(Cpu *cpu);            /* 0x10007514 */
bool decomp_orbitfx_add(Cpu *cpu);                /* 0x10007714 */
bool decomp_orbitfx_remove(Cpu *cpu);             /* 0x10007760 */

/* ================= ARM ABI Bridge Wrappers: CSnake Core ================= */
bool decomp_snake_construct_l(Cpu *cpu);          /* 0x1007FB4C */
bool decomp_snake_init_player(Cpu *cpu);          /* 0x10080980 */
bool decomp_snake_dtor(Cpu *cpu);                 /* 0x10080B3C */
bool decomp_snake_activate_powerup(Cpu *cpu);     /* 0x10080E38 */
bool decomp_snake_has_powerup(Cpu *cpu);          /* 0x10080F38 */
bool decomp_snake_get_powerup_timer(Cpu *cpu);    /* 0x10080F6C */
bool decomp_snake_reset_for_arena(Cpu *cpu);      /* 0x10080FB4 */
bool decomp_snake_set_dir_angles(Cpu *cpu);       /* 0x10081900 */
bool decomp_snake_disable_scoring(Cpu *cpu);      /* 0x10081A54 */
bool decomp_snake_set_ai(Cpu *cpu);               /* 0x10081A7C */
bool decomp_snake_update_ai(Cpu *cpu);            /* 0x10081A8C */
bool decomp_snake_process_input(Cpu *cpu);        /* 0x10081E7C */
bool decomp_snake_get_energy(Cpu *cpu);           /* 0x10082624 */
bool decomp_snake_set_key(Cpu *cpu);              /* 0x1008264C */
bool decomp_snake_clear_keys(Cpu *cpu);           /* 0x10082684 */
bool decomp_snake_play_sfx(Cpu *cpu);             /* 0x100826B4 */
bool decomp_snake_award_kill(Cpu *cpu);           /* 0x10082784 */
bool decomp_snake_reset_scores(Cpu *cpu);         /* 0x100828B0 */
bool decomp_snake_award_slice(Cpu *cpu);          /* 0x100828EC */
bool decomp_snake_award_bix_kill(Cpu *cpu);       /* 0x1008294C */
bool decomp_snake_start_dying(Cpu *cpu);          /* 0x10082984 */
bool decomp_snake_trigger_explosion(Cpu *cpu);    /* 0x100829E8 */
bool decomp_snake_destroy_explosion(Cpu *cpu);    /* 0x10082AD4 */
bool decomp_snake_wrapped_delta(Cpu *cpu);        /* 0x10082B08 */
bool decomp_snake_angle_delta_vec(Cpu *cpu);      /* 0x10082C48 */
bool decomp_snake_pre_step(Cpu *cpu);             /* 0x10082D0C */
bool decomp_snake_step_movement(Cpu *cpu);        /* 0x10083140 */
bool decomp_snake_build_turn_spline(Cpu *cpu);    /* 0x10084C90 */
bool decomp_snake_update_dying(Cpu *cpu);         /* 0x100855F0 */
bool decomp_snake_update_attachments(Cpu *cpu);   /* 0x100856A4 */
bool decomp_snake_collide_orbit_vs_snake(Cpu *cpu);/* 0x1008571C */
bool decomp_snake_collide_bix(Cpu *cpu);          /* 0x10085904 */
bool decomp_snake_find_body_hit(Cpu *cpu);        /* 0x10085B38 */
bool decomp_snake_rotate_dir(Cpu *cpu);           /* 0x10085C14 */
bool decomp_snake_bounce_off(Cpu *cpu);           /* 0x10085DF8 */
bool decomp_snake_collide_snake(Cpu *cpu);        /* 0x100860E4 */
bool decomp_snake_shrink_tail(Cpu *cpu);          /* 0x1008668C */
bool decomp_snake_slice_at_pos(Cpu *cpu);         /* 0x10086750 */
bool decomp_snake_slice_at_index(Cpu *cpu);       /* 0x1008684C */
bool decomp_snake_boost_speed(Cpu *cpu);          /* 0x10086A38 */
bool decomp_snake_decay_speed(Cpu *cpu);          /* 0x10086A54 */
bool decomp_snake_resume_powerup_sfx(Cpu *cpu);   /* 0x10089A30 */
bool decomp_snake_verify_checksum(Cpu *cpu);      /* 0x10089A88 */
bool decomp_snake_compute_checksum(Cpu *cpu);     /* 0x10089AB0 */
bool decomp_snake_get_max_mult(Cpu *cpu);         /* 0x10089B04 */
bool decomp_snake_get_cur_mult(Cpu *cpu);         /* 0x10089B0C */
bool decomp_snake_format_mult(Cpu *cpu);          /* 0x10089B14 */
bool decomp_snake_format_max_mult(Cpu *cpu);      /* 0x10089B78 */
bool decomp_snake_format_cur_mult(Cpu *cpu);      /* 0x10089BA0 */
bool decomp_score_ctor(Cpu *cpu);                 /* 0x10089BC8 */
bool decomp_score_dtor(Cpu *cpu);                 /* 0x10089C00 */
bool decomp_score_reset(Cpu *cpu);                /* 0x10089C2C */
bool decomp_score_add(Cpu *cpu);                  /* 0x10089C9C */
bool decomp_score_update(Cpu *cpu);               /* 0x10089DC0 */
bool decomp_snakenode_debug_print(Cpu *cpu);      /* 0x10089EFC */
bool decomp_snakenode_reset(Cpu *cpu);            /* 0x1008A110 */

/* ================= ARM ABI Bridge Wrappers: CSnake Draw & Queries ================= */
bool decomp_snake_draw_tile_glows(Cpu *cpu);      /* 0x10086B24 */
bool decomp_snake_draw_mesh(Cpu *cpu);            /* 0x10086E00 */
bool decomp_snake_draw_visible(Cpu *cpu);         /* 0x1008907C */
bool decomp_snake_draw(Cpu *cpu);                 /* 0x100890B8 */
bool decomp_snake_draw_attachments(Cpu *cpu);     /* 0x100891B4 */
bool decomp_snake_get_head_world_pos(Cpu *cpu);   /* 0x10089240 */
bool decomp_snake_get_tail_world_pos(Cpu *cpu);   /* 0x100895F4 */
bool decomp_snake_get_head_angles(Cpu *cpu);      /* 0x1008988C */

/* Host-only Controls Lab query for visual-synced T0 tile highlighting */
bool snake_is_t0_pivot_armed(const CSnake *s);

#endif /* SNAKES_DECOMP_SNAKE_H */
