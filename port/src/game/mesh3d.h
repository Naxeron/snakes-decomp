#ifndef SNAKES_DECOMP_MESH3D_H
#define SNAKES_DECOMP_MESH3D_H

#include "snakes_types.h"
#include "camera3d.h"
#include "../runtime/cpu.h"

/* ================= Exact Material & Mesh Descriptor Layouts ================= */

typedef struct TRendMaterial {
    uint32_t iColorsPtr;   /* +0x00 (guest ptr -> uint32_t[], 0 = use scalar iColor) */
    uint32_t iColor;       /* +0x04 (fallback 12-bit/16-bit color) */
    int32_t  iColorMode;   /* +0x08 (1 = per-vertex/gouraud, 2 = per-face/flat) */
    int32_t  iNumColors;   /* +0x0C (color array count for modulo wrap) */
} TRendMaterial;

typedef struct TMeshDesc {
    int32_t  iMode;        /* +0x00 (0x21, 0x22, 0x31, 0x41, 0x61, 0x121, 0x122) */
    uint32_t iVerts;       /* +0x04 (guest ptr -> TVector4[]) */
    int32_t  iNumVerts;    /* +0x08 */
    uint32_t iIndices;     /* +0x0C (guest ptr -> uint32_t[]) */
    int32_t  iNumIndices;  /* +0x10 */
    uint32_t iMaterial;    /* +0x14 (guest ptr -> TRendMaterial; defaulted to rend+0x1D4 if 0) */
} TMeshDesc;

/* ================= Standalone Decompiled CRenderer3D::DrawMesh API ================= */
void rend_draw_primitives(CRenderer3D *r, int32_t mode, const TVector4 *verts,
                          int32_t nverts, const TRendMaterial *mat);
void rend_draw_indexed(CRenderer3D *r, int32_t mode, const TVector4 *verts,
                       int32_t nverts, const uint32_t *indices, int32_t nindices,
                       const TRendMaterial *mat, bool hex_double_inc_quirk);
void rend_draw_mesh_desc(CRenderer3D *r, uint32_t rend_va, TMeshDesc *desc);

/* ================= ARM ABI Bridge Wrappers ================= */
bool decomp_rend_draw_primitives(Cpu *cpu); /* 0x1002D514 */
bool decomp_rend_draw_indexed(Cpu *cpu);    /* 0x10030620 */
bool decomp_rend_draw_mesh_desc(Cpu *cpu);  /* 0x10033EC8 */
bool decomp_rend_draw_asm_stub(Cpu *cpu);   /* 6 internal inline-ASM labels */

#endif /* SNAKES_DECOMP_MESH3D_H */
