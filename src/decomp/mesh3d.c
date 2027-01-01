#include "mesh3d.h"
#include "../runtime/mem.h"
#include "../renderer/gl_gpu3d.h"
#include <stdio.h>

/* ================= Native Float32 GPU Mesh Submission ================= */

void rend_draw_primitives(CRenderer3D *r, int32_t mode, const TVector4 *verts,
                          int32_t nverts, const TRendMaterial *mat) {
    r->iField24C = 0;
    gpu3d_draw_primitives(r, mode, verts, nverts, mat);
}

void rend_draw_indexed(CRenderer3D *r, int32_t mode, const TVector4 *verts,
                       int32_t nverts, const uint32_t *indices, int32_t nindices,
                       const TRendMaterial *mat, bool hex_double_inc_quirk) {
    r->iField24C = 0;
    gpu3d_draw_indexed(r, mode, verts, nverts, indices, nindices, mat, hex_double_inc_quirk);
}

void rend_draw_mesh_desc(CRenderer3D *r, uint32_t rend_va, TMeshDesc *desc) {
    r->iField24C = 0;
    if (desc->iMaterial == 0) {
        desc->iMaterial = rend_va + 0x1D4u;
    }
    if (!r->iVertsTransformed && desc->iNumVerts == 0) {
        return;
    }
    const TVector4 *verts = desc->iVerts ? GUEST_PTR(const TVector4, desc->iVerts) : NULL;
    const uint32_t *indices = desc->iIndices ? GUEST_PTR(const uint32_t, desc->iIndices) : NULL;
    const TRendMaterial *mat = GUEST_PTR(const TRendMaterial, desc->iMaterial);
    gpu3d_draw_indexed(r, desc->iMode, verts, desc->iNumVerts, indices, desc->iNumIndices, mat, false);
}

/* ================= ARM ABI Bridge Wrappers ================= */

/* 0x1002D514 */
bool decomp_rend_draw_primitives(Cpu *cpu) {
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[0]);
    int32_t mode = (int32_t)cpu->r[1];
    const TVector4 *verts = cpu->r[2] ? GUEST_PTR(const TVector4, cpu->r[2]) : NULL;
    int32_t nverts = (int32_t)cpu->r[3];
    uint32_t mat_va = mem_r32(cpu->r[13] + 0);
    const TRendMaterial *mat = mat_va ? GUEST_PTR(const TRendMaterial, mat_va) : NULL;
    rend_draw_primitives(r, mode, verts, nverts, mat);
    return true;
}

/* 0x10030620 */
bool decomp_rend_draw_indexed(Cpu *cpu) {
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[0]);
    int32_t mode = (int32_t)cpu->r[1];
    const TVector4 *verts = cpu->r[2] ? GUEST_PTR(const TVector4, cpu->r[2]) : NULL;
    int32_t nverts = (int32_t)cpu->r[3];
    uint32_t idxs_va = mem_r32(cpu->r[13] + 0);
    int32_t nindices = (int32_t)mem_r32(cpu->r[13] + 4);
    uint32_t mat_va = mem_r32(cpu->r[13] + 8);
    const uint32_t *indices = idxs_va ? GUEST_PTR(const uint32_t, idxs_va) : NULL;
    const TRendMaterial *mat = mat_va ? GUEST_PTR(const TRendMaterial, mat_va) : NULL;
    rend_draw_indexed(r, mode, verts, nverts, indices, nindices, mat, true);
    return true;
}

/* 0x10033EC8 */
bool decomp_rend_draw_mesh_desc(Cpu *cpu) {
    uint32_t rend_va = cpu->r[0];
    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_va);
    TMeshDesc *desc = GUEST_PTR(TMeshDesc, cpu->r[1]);
    rend_draw_mesh_desc(r, rend_va, desc);
    return true;
}

/* Internal inline-ASM split labels inside DrawMesh (0 direct callers) */
bool decomp_rend_draw_asm_stub(Cpu *cpu) {
    (void)cpu;
    fprintf(stderr, "[DECOMP] ERROR: unexpected direct call to DrawMesh inline-ASM label\n");
    return true;
}
