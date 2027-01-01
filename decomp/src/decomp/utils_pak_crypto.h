#ifndef SNAKES_DECOMP_UTILS_PAK_CRYPTO_H
#define SNAKES_DECOMP_UTILS_PAK_CRYPTO_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest Struct Layouts ================= */
#define VTABLE_CANIMMESH_DATA   0x1009B6B0u
#define VTABLE_CANIMMESH_INST   0x1009C6BCu
#define VTABLE_CMESHMANAGER     0x1009B830u
#define VTABLE_CMESHENTRY       0x1009BE3Cu
#define VTABLE_CLINKEDLIST      0x1009C4F0u
#define VTABLE_CLINKNODE        0x1009C4FCu

/* CAnimMeshData (0x28 bytes) */
typedef struct CAnimMeshData {
    uint32_t vtable;            /* +0x00 (0x1009B6B0) */
    int32_t  iNumFrames;        /* +0x04 */
    uint32_t iFrameVerts;       /* +0x08 (guest TVector4** array[iNumFrames]) */
    int32_t  iNumVerts;         /* +0x0C */
    uint32_t iIndices;          /* +0x10 (guest uint32_t[iNumIndices]) */
    int32_t  iNumIndices;       /* +0x14 (num_tris * 3) */
    int32_t  iOverrideColor;    /* +0x18 (-1 default) */
    uint32_t iMaxBounds;        /* +0x1C (guest TVector4* vec-new) */
    uint32_t iMinBounds;        /* +0x20 (guest TVector4* vec-new) */
    uint32_t iRadiusSq;         /* +0x24 (guest TFixed* vec-new) */
} CAnimMeshData;

_Static_assert(sizeof(CAnimMeshData) == 0x28, "CAnimMeshData must be 0x28 bytes");

/* CAnimMeshInstance (0x20 bytes, vtable at +0x1C!) */
typedef struct CAnimMeshInstance {
    uint32_t iMesh;             /* +0x00 (CAnimMeshData*) */
    int32_t  iCurFrame;         /* +0x04 */
    int32_t  iFlags;            /* +0x08 */
    uint32_t iVertsPtr;         /* +0x0C (current frame TVector4*) */
    int32_t  iNumVerts;         /* +0x10 */
    uint32_t iIndicesPtr;       /* +0x14 */
    int32_t  iNumIndices;       /* +0x18 */
    uint32_t vtable;            /* +0x1C (0x1009C6BC) */
} CAnimMeshInstance;

_Static_assert(sizeof(CAnimMeshInstance) == 0x20, "CAnimMeshInstance must be 0x20 bytes");

/* CLinkNode (0x14 bytes) & CLinkedList (0x0C bytes) */
typedef struct CLinkNode {
    uint32_t vtable;            /* +0x00 (0x1009C4FC) */
    uint32_t iNext;             /* +0x04 */
    uint32_t iPrev;             /* +0x08 */
    uint32_t iList;             /* +0x0C */
    uint32_t iData;             /* +0x10 */
} CLinkNode;

_Static_assert(sizeof(CLinkNode) == 0x14, "CLinkNode must be 0x14 bytes");

typedef struct CLinkedList {
    uint32_t vtable;            /* +0x00 (0x1009C4F0) */
    uint32_t iHead;             /* +0x04 */
    uint32_t iTail;             /* +0x08 */
} CLinkedList;

_Static_assert(sizeof(CLinkedList) == 0x0C, "CLinkedList must be 0x0C bytes");

/* Standard RFC-1321 MD5 Context (0x58 bytes) */
typedef struct TMd5Context {
    uint32_t state[4];          /* +0x00..+0x0F */
    uint32_t count[2];          /* +0x10..+0x17 (bits low, high) */
    uint8_t  buffer[64];        /* +0x18..+0x57 */
} TMd5Context;

_Static_assert(sizeof(TMd5Context) == 0x58, "TMd5Context must be 0x58 bytes");

/* ================= Standalone Decompiled API ================= */
void     md5_init(TMd5Context *ctx);
void     md5_transform(uint32_t state[4], const uint8_t block[64]);
void     md5_update(TMd5Context *ctx, const uint8_t *input, uint32_t len);
void     md5_final(uint8_t digest[16], TMd5Context *ctx);

void     save_prng_seed(uint32_t eng_addr, uint32_t s1, uint32_t s2, uint32_t s3);
uint32_t save_prng_next(uint32_t eng_addr);

void     linkedlist_init(uint32_t list_addr);
uint32_t linkedlist_push_front(uint32_t list_addr, uint32_t data);
uint32_t linkedlist_peek_tail(uint32_t list_addr);
void     linkedlist_pop_tail(uint32_t list_addr);
void     linkedlist_clear(uint32_t list_addr);

void     animmesh_inst_init(CAnimMeshInstance *inst);
void     animmesh_inst_set_mesh(CAnimMeshInstance *inst, uint32_t mesh_addr);
void     animmesh_inst_advance(CAnimMeshInstance *inst);
uint32_t meshmgr_find_by_id(uint32_t mgr_addr, int32_t id);

/* ================= ARM ABI Bridge Wrappers ================= */
/* CAnimMeshData (0x10000004..0x100008AC) */
bool decomp_animmesh_ctor(Cpu *cpu);            /* 0x10000004 */
bool decomp_animmesh_dtor(Cpu *cpu);            /* 0x10000054 */
bool decomp_animmesh_load(Cpu *cpu);            /* 0x100001C8 */
bool decomp_animmesh_compute_bounds(Cpu *cpu);  /* 0x100004F4 */
bool decomp_animmesh_floor_y(Cpu *cpu);         /* 0x100006AC */
bool decomp_animmesh_center_xz(Cpu *cpu);       /* 0x10000794 */

/* CAnimMeshInstance & CMeshManager (0x100008C0..0x10000BF4) */
bool decomp_animmesh_inst_ctor(Cpu *cpu);       /* 0x100008C0 */
bool decomp_animmesh_inst_ctor_mesh(Cpu *cpu);  /* 0x100008F0 */
bool decomp_animmesh_inst_set_mesh(Cpu *cpu);   /* 0x10000920 */
bool decomp_animmesh_inst_dtor(Cpu *cpu);       /* 0x10000958 */
bool decomp_animmesh_inst_draw(Cpu *cpu);       /* 0x10000970 */
bool decomp_animmesh_inst_draw_mat(Cpu *cpu);   /* 0x100009D4 */
bool decomp_animmesh_inst_advance(Cpu *cpu);    /* 0x10000A10 */
bool decomp_meshmgr_ctor(Cpu *cpu);             /* 0x10000A54 */
bool decomp_meshmgr_dtor(Cpu *cpu);             /* 0x10000A7C */
bool decomp_meshmgr_load(Cpu *cpu);             /* 0x10000AFC */
bool decomp_meshmgr_load_inner(Cpu *cpu);       /* 0x10000B00 */
bool decomp_meshmgr_find(Cpu *cpu);             /* 0x10000BC4 */

/* CLinkNode & CLinkedList (0x1004A050..0x1004A2EC) */
bool decomp_linknode_ctor(Cpu *cpu);            /* 0x1004A050 */
bool decomp_linknode_dtor(Cpu *cpu);            /* 0x1004A0B0 */
bool decomp_linkedlist_ctor(Cpu *cpu);          /* 0x1004A108 */
bool decomp_linkedlist_dtor(Cpu *cpu);          /* 0x1004A13C */
bool decomp_linkedlist_push_front(Cpu *cpu);    /* 0x1004A194 */
bool decomp_linkedlist_insert_second(Cpu *cpu); /* 0x1004A1C0 */
bool decomp_linkedlist_peek_tail(Cpu *cpu);     /* 0x1004A230 */
bool decomp_linkedlist_pop_tail(Cpu *cpu);      /* 0x1004A248 */
bool decomp_linkedlist_pop_head(Cpu *cpu);      /* 0x1004A278 */
bool decomp_linkedlist_clear(Cpu *cpu);         /* 0x1004A2A8 */

/* MD5 & Save Encryption (0x1004A2F0..0x1004B76C) */
bool decomp_save_open_encrypt_l(Cpu *cpu);      /* 0x1004A2F0 */
bool decomp_save_close_encrypt_l(Cpu *cpu);     /* 0x1004A394 */
bool decomp_save_open_decrypt_l(Cpu *cpu);      /* 0x1004A4B0 */
bool decomp_save_close_decrypt_l(Cpu *cpu);     /* 0x1004A700 */
bool decomp_md5_transform(Cpu *cpu);            /* 0x1004A780 */
bool decomp_md5_init(Cpu *cpu);                 /* 0x1004B244 */
bool decomp_md5_update(Cpu *cpu);               /* 0x1004B284 */
bool decomp_md5_final(Cpu *cpu);                /* 0x1004B3E4 */
bool decomp_save_encrypt_and_hash(Cpu *cpu);    /* 0x1004B4A4 */
bool decomp_save_prng_next(Cpu *cpu);           /* 0x1004B5C0 */
bool decomp_save_prng_seed(Cpu *cpu);           /* 0x1004B628 */
bool decomp_save_md5_file(Cpu *cpu);            /* 0x1004B670 */

/* CIniParser, CPakManager & CRenderer3D::SetTargetBitmap (0x1006EA8C..0x1006F97C) */
bool decomp_ini_ctor(Cpu *cpu);                 /* 0x1006EA8C */
bool decomp_ini_dtor(Cpu *cpu);                 /* 0x1006EADC */
bool decomp_ini_open_file(Cpu *cpu);            /* 0x1006EB00 */
bool decomp_ini_open_des(Cpu *cpu);             /* 0x1006EBBC */
bool decomp_ini_close(Cpu *cpu);                /* 0x1006EC2C */
bool decomp_ini_parse(Cpu *cpu);                /* 0x1006EC6C */
bool decomp_ini_get_int(Cpu *cpu);              /* 0x1006EE58 */
bool decomp_ini_get_des16(Cpu *cpu);            /* 0x1006EEEC */
bool decomp_ini_get_cstr(Cpu *cpu);             /* 0x1006EF64 */
bool decomp_pak_mount_all_l(Cpu *cpu);          /* 0x1006F01C */
bool decomp_pak_load_dir_l(Cpu *cpu);           /* 0x1006F1C0 */
bool decomp_pak_load_file_l(Cpu *cpu);          /* 0x1006F35C */
bool decomp_pak_unload(Cpu *cpu);               /* 0x1006F5D0 */
bool decomp_pak_close_all(Cpu *cpu);            /* 0x1006F674 */
bool decomp_rend_set_target_bitmap(Cpu *cpu);   /* 0x1006F91C */

#endif /* SNAKES_DECOMP_UTILS_PAK_CRYPTO_H */
