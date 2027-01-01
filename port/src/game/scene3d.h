#ifndef SNAKES_DECOMP_SCENE3D_H
#define SNAKES_DECOMP_SCENE3D_H

#include "snakes_types.h"
#include "camera3d.h"
#include "../runtime/cpu.h"

/* ================= Exact CQuadNode & CQuadTree Struct Layouts ================= */
#define VTABLE_CQUADNODE 0x1009B730u
#define VTABLE_CQUADTREE 0x1009C6B0u

typedef struct CQuadNode {
    uint32_t   vtable;          /* +0x00 */
    int32_t    iDepth;          /* +0x04 */
    TVector4   iGridPos;        /* +0x08 (x=col<<12, y=0, z=row<<12, w=1.0) */
    TVector4   iLocalOrigin;    /* +0x18 (0, 0, 0, 1.0) */
    TMatrix4x4 iTempMat;        /* +0x28 */
    TVector4   iCorners[4];     /* +0x68..+0xA7 */
    uint32_t   iChildren[4];    /* +0xA8..+0xB7 (guest ptrs to CQuadNode) */
    uint8_t    iIsLeaf;         /* +0xB8 */
    uint8_t    iPadB9[3];
} CQuadNode;

_Static_assert(sizeof(CQuadNode) == 0xBC, "CQuadNode must be 0xBC bytes");
_Static_assert(offsetof(CQuadNode, iCorners)  == 0x68, "iCorners offset");
_Static_assert(offsetof(CQuadNode, iChildren) == 0xA8, "iChildren offset");
_Static_assert(offsetof(CQuadNode, iIsLeaf)   == 0xB8, "iIsLeaf offset");

typedef struct CQuadTree {
    uint32_t  vtable;           /* +0x00 */
    int32_t   iWidth;           /* +0x04 */
    int32_t   iHeight;          /* +0x08 */
    CQuadNode iRoot;            /* +0x0C..+0xC7 */
} CQuadTree;

_Static_assert(sizeof(CQuadTree) == 0xC8, "CQuadTree must be 0xC8 bytes");

/* ================= Standalone Decompiled API ================= */
void     rend_clear_framebuffer(CRenderer3D *r);
void     rend_apply_post_fade(CRenderer3D *r);
void     quadnode_init(CQuadNode *node, int32_t row, int32_t col, int32_t dx, int32_t dz, int32_t depth);
void     quadnode_destroy(CQuadNode *node);
void     quadtree_init(CQuadTree *tree, int32_t width, int32_t height);
void     quadtree_destroy(CQuadTree *tree);
bool     pak_find_entry(uint32_t pak_mgr_addr, const char *filename, uint32_t *out_data_addr, uint32_t *out_size);

/* ================= ARM ABI Bridge Wrappers ================= */
bool decomp_rend_noop_6de20(Cpu *cpu);          /* 0x1006DE20 */
bool decomp_rend_clear_framebuffer(Cpu *cpu);   /* 0x1006DE24 */
bool decomp_rend_apply_post_fade(Cpu *cpu);     /* 0x1006E0D0 */
bool decomp_quadnode_ctor(Cpu *cpu);            /* 0x1006E1C4 */
bool decomp_quadnode_dtor(Cpu *cpu);            /* 0x1006E50C */
bool decomp_quadnode_is_culled(Cpu *cpu);       /* 0x1006E57C */
bool decomp_quadnode_debug_dump(Cpu *cpu);      /* 0x1006E8DC */
bool decomp_quadtree_ctor(Cpu *cpu);            /* 0x1006E9EC */
bool decomp_quadtree_dtor(Cpu *cpu);            /* 0x1006EA44 */
bool decomp_pak_find_des8(Cpu *cpu);            /* 0x1006F700 */
bool decomp_pak_find_des16(Cpu *cpu);           /* 0x1006F864 */
bool decomp_pak_find_cstr16(Cpu *cpu);          /* 0x1006F8DC */

#endif /* SNAKES_DECOMP_SCENE3D_H */
