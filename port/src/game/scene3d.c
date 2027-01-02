/* Clean-room decompilation of Snakes (6r45_1.app) Scene Quadtree, Frame Clear/Fade & PAK Lookup
 * Covers: 0x1006DE20..0x1006EA7C, 0x1006F700..0x1006F918 (12 functions)
 */
#include "scene3d.h"
#include "math3d.h"
#include "../runtime/hooks.h"
#include "../renderer/gl_renderer.h"
#include <string.h>

/* ================= Software Framebuffer Clear, Trails & Post-Fade ================= */

/* sub_1006DE24: CRenderer3D::ClearFramebuffer() */
void rend_clear_framebuffer(CRenderer3D *r) {
    uint32_t rend_addr = (uint32_t)((uint8_t *)r - g_ram_mem) + GUEST_RAM_BASE;
    uint32_t fb_addr = mem_r32(rend_addr + 0x274u);
    uint32_t stride  = mem_r32(rend_addr + 0x27Cu); /* width * 2 = 352 */
    uint32_t bytes   = stride * 208u;               /* 13 * 16 = 208 rows */
    uint32_t pixels  = bytes >> 1;
    uint8_t *fb      = mem_ptr(fb_addr);

    switch (r->iClearMode) {
        case 1:
            memset(fb, r->iClearWhite ? 0xFF : 0x00, bytes);
            break;

        case 2: { /* Motion-trail darken via iFadeBlackLut[level 14] */
            const uint16_t *lut = GUEST_PTR(const uint16_t, r->iFadeBlackLut);
            uint16_t *p = (uint16_t *)fb;
            for (uint32_t i = 0; i < pixels; i++) {
                p[i] = lut[0xE000u | (p[i] & 0x0FFFu)];
            }
            break;
        }

        case 3: { /* Motion-trail brighten via iFadeWhiteLut[level 1] */
            const uint16_t *lut = GUEST_PTR(const uint16_t, r->iFadeWhiteLut);
            uint16_t *p = (uint16_t *)fb;
            for (uint32_t i = 0; i < pixels; i++) {
                p[i] = lut[0x1000u | (p[i] & 0x0FFFu)];
            }
            break;
        }

        case 4: { /* Pulsing background color */
            if (r->iField2AC) {
                r->iBgCallback++;
                if (r->iBgCallback == 15u) r->iField2AC = 0;
            } else {
                r->iBgCallback--;
                if (r->iBgCallback == 0u) r->iField2AC = 1;
            }
            uint32_t bg_col = mem_r32(rend_addr + 0x290u);
            const uint16_t *lut = GUEST_PTR(const uint16_t, r->iFadeBlackLut);
            uint16_t fill16 = r->iClearWhite ? 0xFFFFu : lut[(r->iBgCallback << 12) | bg_col];
            uint16_t *p = (uint16_t *)fb;
            for (uint32_t i = 0; i < pixels; i++) p[i] = fill16;
            break;
        }

        case 5: { /* Solid background color */
            uint32_t bg_col = mem_r32(rend_addr + 0x290u);
            uint16_t fill16 = r->iClearWhite ? 0xFFFFu : (uint16_t)bg_col;
            uint16_t *p = (uint16_t *)fb;
            for (uint32_t i = 0; i < pixels; i++) p[i] = fill16;
            break;
        }

        default:
            break;
    }
}

/* sub_1006E0D0: CRenderer3D::ApplyPostFade() */
void rend_apply_post_fade(CRenderer3D *r) {
    uint32_t lut_addr = 0;
    uint32_t level_mask = 0;

    switch (r->iFadeMode) {
        case 1: /* Fade to white */
            lut_addr = r->iFadeWhiteLut;
            level_mask = r->iFadeStep << 12;
            break;
        case 2: /* Fade from white */
            lut_addr = r->iFadeWhiteLut;
            level_mask = (15u - r->iFadeStep) << 12;
            break;
        case 3: /* Fade to black */
            lut_addr = r->iFadeBlackLut;
            level_mask = (15u - r->iFadeStep) << 12;
            break;
        case 4: /* Fade from black */
            lut_addr = r->iFadeBlackLut;
            level_mask = r->iFadeStep << 12;
            break;
        default:
            return;
    }

    if (!lut_addr) return;
    uint32_t rend_addr = (uint32_t)((uint8_t *)r - g_ram_mem) + GUEST_RAM_BASE;
    uint32_t fb_addr = mem_r32(rend_addr + 0x274u);
    uint32_t stride  = mem_r32(rend_addr + 0x27Cu);
    uint32_t pixels  = (stride * 208u) >> 1;

    const uint16_t *lut = GUEST_PTR(const uint16_t, lut_addr);
    uint16_t *p = GUEST_PTR(uint16_t, fb_addr);
    for (uint32_t i = 0; i < pixels; i++) {
        p[i] = lut[level_mask | (p[i] & 0x0FFFu)];
    }

    r->iFadeStep++;
    if ((int32_t)r->iFadeStep > 15) {
        r->iFadeMode = 0;
        r->iFadeStep = 0;
    }
}

/* ================= 3D Arena Spatial Quadtree (CQuadNode / CQuadTree) ================= */

static inline TFixed tile_corner_fx(int32_t coord) {
    return (TFixed)(((float)coord - 0.5f) * 4096.0f);
}

/* sub_1006E1C4: Recursive quadtree node constructor (subdivides while dx > 4 && dz > 4) */
void quadnode_init(CQuadNode *node, int32_t row, int32_t col, int32_t dx, int32_t dz, int32_t depth) {
    node->vtable = VTABLE_CQUADNODE;
    node->iDepth = depth;
    node->iGridPos.x = col << 12;
    node->iGridPos.y = 0;
    node->iGridPos.z = row << 12;
    node->iGridPos.w = FX_ONE;

    node->iLocalOrigin.x = 0;
    node->iLocalOrigin.y = 0;
    node->iLocalOrigin.z = 0;
    node->iLocalOrigin.w = FX_ONE;

    memset(&node->iTempMat, 0, sizeof(node->iTempMat));
    node->iTempMat.m[0][0] = FX_ONE;
    node->iTempMat.m[1][1] = FX_ONE;
    node->iTempMat.m[2][2] = FX_ONE;
    node->iTempMat.m[3][3] = FX_ONE;

    TFixed x0 = tile_corner_fx(col);
    TFixed z0 = tile_corner_fx(row);
    TFixed x1 = tile_corner_fx(col + dx);
    TFixed z1 = tile_corner_fx(row + dz);

    node->iCorners[0] = (TVector4){ x0, 0, z0, FX_ONE };
    node->iCorners[1] = (TVector4){ x1, 0, z0, FX_ONE };
    node->iCorners[2] = (TVector4){ x0, 0, z1, FX_ONE };
    node->iCorners[3] = (TVector4){ x1, 0, z1, FX_ONE };

    node->iChildren[0] = node->iChildren[1] = node->iChildren[2] = node->iChildren[3] = 0;

    if (dx > 4 && dz > 4) {
        int32_t hw = dx >> 1;
        int32_t hh = dz >> 1;
        const int32_t c_row[4] = { row,      row,      row + hh, row + hh };
        const int32_t c_col[4] = { col,      col + hw, col,      col + hw };
        for (int i = 0; i < 4; i++) {
            uint32_t child_addr = guest_alloc_zero(sizeof(CQuadNode));
            if (child_addr) {
                quadnode_init(GUEST_PTR(CQuadNode, child_addr), c_row[i], c_col[i], hw, hh, depth + 1);
            }
            node->iChildren[i] = child_addr;
        }
        node->iIsLeaf = 0;
    } else {
        node->iIsLeaf = 1;
    }
}

/* sub_1006E50C */
void quadnode_destroy(CQuadNode *node) {
    node->vtable = VTABLE_CQUADNODE;
    for (int i = 0; i < 4; i++) {
        if (node->iChildren[i]) {
            quadnode_destroy(GUEST_PTR(CQuadNode, node->iChildren[i]));
            guest_free(node->iChildren[i]);
            node->iChildren[i] = 0;
        }
    }
}

/* sub_1006E9EC */
void quadtree_init(CQuadTree *tree, int32_t width, int32_t height) {
    tree->vtable  = VTABLE_CQUADTREE;
    tree->iWidth  = width;
    tree->iHeight = height;
    quadnode_init(&tree->iRoot, 0, 0, width, height, 0);
}

/* sub_1006EA44 */
void quadtree_destroy(CQuadTree *tree) {
    tree->vtable = VTABLE_CQUADTREE;
    quadnode_destroy(&tree->iRoot);
}

/* ================= PAK Archive Case-Insensitive Lookup ================= */

static inline uint8_t ascii_lower(uint8_t c) {
    return (c > 'A' - 1 && c <= 'Z') ? (uint8_t)(c + 0x20u) : c;
}

static bool ascii_streq_nocase(const uint8_t *a, const char *b) {
    for (;;) {
        uint8_t ca = ascii_lower(*a++);
        uint8_t cb = ascii_lower((uint8_t)*b++);
        if (ca != cb) return false;
        if (ca == 0)  return true;
    }
}

/* sub_1006F700 core: scan all loaded PAKs in CPakManager's CArrayFixBase (+0x17F70) */
bool pak_find_entry(uint32_t pak_mgr_addr, const char *filename, uint32_t *out_data_addr, uint32_t *out_size) {
    uint32_t arr_addr = mem_r32(pak_mgr_addr + 0x17F70u);
    if (!arr_addr) return false;
    int32_t count = (int32_t)mem_r32(arr_addr + 4u);
    uint32_t cbuf = mem_r32(arr_addr + 16u);
    if (!cbuf || count <= 0) return false;
    uint32_t elem_buf = mem_r32(cbuf + 16u);

    for (int32_t i = 0; i < count; i++) {
        uint32_t pak_entry = mem_r32(elem_buf + (uint32_t)i * 4u);
        if (!pak_entry) continue;
        /* pak_entry + 0 is TPtr8: +0 len|type, +4 max, +8 data_ptr */
        uint32_t base = mem_r32(pak_entry + 8u);
        if (!base) continue;

        uint32_t cur = base;
        while (cur) {
            uint32_t name_off = mem_r32(cur + 0x04u);
            if (ascii_streq_nocase(mem_ptr(base + name_off), filename)) {
                *out_size = mem_r32(cur + 0x0Cu);
                *out_data_addr = base + mem_r32(cur + 0x10u);
                return true;
            }
            uint32_t next_delta = mem_r32(cur + 0x1Cu);
            if (next_delta == 0) break;
            cur += 0x20u;
        }
    }
    return false;
}

/* ================= ARM ABI Bridge Wrappers ================= */

bool decomp_rend_noop_6de20(Cpu *cpu) { (void)cpu; return true; }

bool decomp_rend_clear_framebuffer(Cpu *cpu) {
    rend_clear_framebuffer(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_apply_post_fade(Cpu *cpu) {
    rend_apply_post_fade(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_quadnode_ctor(Cpu *cpu) {
    uint32_t sp = cpu->r[13];
    quadnode_init(GUEST_PTR(CQuadNode, cpu->r[0]),
                  (int32_t)cpu->r[1], (int32_t)cpu->r[2],
                  (int32_t)cpu->r[3],
                  (int32_t)mem_r32(sp + 0u), (int32_t)mem_r32(sp + 4u));
    return true;
}

bool decomp_quadnode_dtor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t flags = cpu->r[1];
    quadnode_destroy(GUEST_PTR(CQuadNode, self));
    if (flags & 1u) guest_free(self);
    return true;
}

/* sub_1006E57C: CQuadNode::IsCulled(CArena *arena, CRenderer3D *rend) */
bool decomp_quadnode_is_culled(Cpu *cpu) {
    uint32_t node_addr  = cpu->r[0];
    uint32_t arena_addr = cpu->r[1];
    uint32_t rend_addr  = cpu->r[2];

    CQuadNode   *node = GUEST_PTR(CQuadNode, node_addr);
    CRenderer3D *rend = GUEST_PTR(CRenderer3D, rend_addr);

    int32_t arena_w = (int32_t)mem_r32(arena_addr + 0x0Cu);
    int32_t arena_h = (int32_t)mem_r32(arena_addr + 0x14u);
    if (node->iGridPos.x >= (arena_w << 12) || node->iGridPos.z >= (arena_h << 12)) {
        cpu->r[0] = 1u;
        return true;
    }

    /* Project all 4 quadtree corners onto the curved arena surface and test frustum */
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 64u;
    uint32_t pts_guest = cpu->r[13];
    TVector4 *pts = GUEST_PTR(TVector4, pts_guest);

    uint32_t any_out = 0;
    uint32_t all_out = 0xFFFFFFFFu;

    for (int i = 0; i < 4; i++) {
        pts[i] = (TVector4){ 0, 0, 0, FX_ONE };
        uint32_t pt_addr = pts_guest + (uint32_t)i * 16u;
        uint32_t corner_addr = node_addr + 0x68u + (uint32_t)i * 16u;

        /* Map grid corner -> curved arena coordinates */
        cpu->r[0] = arena_addr; cpu->r[1] = pt_addr; cpu->r[2] = corner_addr;
        recomp_call(cpu, 0x1003E794u);

        cpu->r[0] = arena_addr; cpu->r[1] = node_addr + 0x28u; cpu->r[2] = (uint32_t)pts[i].z;
        recomp_call(cpu, 0x100459CCu);

        cpu->r[0] = arena_addr; cpu->r[1] = (uint32_t)pts[i].x;
        recomp_call(cpu, 0x10045490u);
        uint32_t col_mat_addr = cpu->r[0];

        mat4_mul(&rend->iModelMatrix, GUEST_PTR(const TMatrix4x4, col_mat_addr), &node->iTempMat);
        mat4_mul_vec4(&rend->iModelMatrix, &pts[i], &node->iLocalOrigin);

        uint32_t code = rend_test_point_frustum(rend, &pts[i]);
        any_out |= code;
        all_out &= code;
    }

    /* Cylindrical/toroidal wrap-around seam guard for deep nodes crossing X clip planes.
     * In HD fog mode on flat toroidal arenas (shape 2), let split leaves pass through to per-tile
     * clipping so no 4x4 chunk pops out along the wrap seam in widescreen. */
    uint32_t culled = 0;
    int32_t arena_shape = (int32_t)mem_r32(arena_addr + 0x2F0u);
    bool skip_wrap_cull = (arena_shape == 2 && g_cfg.hd_renderer && g_cfg.hd_fog && gl_renderer_is_ready());
    if (!skip_wrap_cull && node->iDepth > 2 && (any_out & 3u)) {
        TFixed dx1 = pts[1].x - pts[2].x; if (dx1 < 0) dx1 = -dx1;
        TFixed dx2 = pts[0].x - pts[3].x; if (dx2 < 0) dx2 = -dx2;
        if ((dx1 > dx2 ? dx1 : dx2) > 0x20000) {
            culled = 1u;
        } else {
            TFixed dz1 = pts[1].z - pts[2].z; if (dz1 < 0) dz1 = -dz1;
            TFixed dz2 = pts[0].z - pts[3].z; if (dz2 < 0) dz2 = -dz2;
            if ((dz1 > dz2 ? dz1 : dz2) > 0x20000) culled = 1u;
        }
    }
    if (!culled) culled = (all_out != 0) ? 1u : 0u;

    cpu->r[13] = saved_sp;
    cpu->r[0] = culled;
    return true;
}

bool decomp_quadnode_debug_dump(Cpu *cpu) { (void)cpu; return true; }

bool decomp_quadtree_ctor(Cpu *cpu) {
    quadtree_init(GUEST_PTR(CQuadTree, cpu->r[0]), (int32_t)cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

bool decomp_quadtree_dtor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t flags = cpu->r[1];
    quadtree_destroy(GUEST_PTR(CQuadTree, self));
    if (flags & 1u) guest_free(self);
    return true;
}

static void write_tptr8_ret(uint32_t ret_addr, uint32_t data_addr, uint32_t size) {
    if (data_addr) {
        mem_w32(ret_addr + 0u, (2u << 28) | (size & 0x0FFFFFFFu)); /* EPtr */
        mem_w32(ret_addr + 4u, size);
        mem_w32(ret_addr + 8u, data_addr);
    } else {
        mem_w32(ret_addr + 0u, (2u << 28));
        mem_w32(ret_addr + 4u, 0u);
        mem_w32(ret_addr + 8u, 0u);
    }
}

static void read_des8_cstr(uint32_t des_addr, char *out, int cap) {
    uint32_t hdr = mem_r32(des_addr);
    int len = (int)(hdr & 0x0FFFFFFFu);
    uint32_t type = hdr >> 28;
    uint32_t data = des_addr + 4u;
    if (type == 1u)      data = mem_r32(des_addr + 4u);
    else if (type == 2u) data = mem_r32(des_addr + 8u);
    else if (type == 3u) data = des_addr + 8u;
    else if (type == 4u) data = mem_r32(des_addr + 8u) + 4u;
    if (len >= cap) len = cap - 1;
    memcpy(out, mem_ptr(data), (size_t)len);
    out[len] = '\0';
}

static void read_des16_ascii(uint32_t des_addr, char *out, int cap) {
    uint32_t hdr = mem_r32(des_addr);
    int len = (int)(hdr & 0x0FFFFFFFu);
    uint32_t type = hdr >> 28;
    uint32_t data = des_addr + 4u;
    if (type == 1u)      data = mem_r32(des_addr + 4u);
    else if (type == 2u) data = mem_r32(des_addr + 8u);
    else if (type == 3u) data = des_addr + 8u;
    else if (type == 4u) data = mem_r32(des_addr + 8u) + 4u;
    if (len >= cap) len = cap - 1;
    const uint16_t *p = GUEST_PTR(const uint16_t, data);
    for (int i = 0; i < len; i++) out[i] = (char)(p[i] & 0xFFu);
    out[len] = '\0';
}

/* sub_1006F700: TPtr8 CPakManager::FindFile(const TDesC8 &aName) */
bool decomp_pak_find_des8(Cpu *cpu) {
    char name[256];
    read_des8_cstr(cpu->r[2], name, sizeof(name));
    uint32_t data = 0, sz = 0;
    pak_find_entry(cpu->r[1], name, &data, &sz);
    write_tptr8_ret(cpu->r[0], data, sz);
    return true;
}

/* sub_1006F864: TPtr8 CPakManager::FindFile(const TDesC16 &aName) */
bool decomp_pak_find_des16(Cpu *cpu) {
    char name[256];
    read_des16_ascii(cpu->r[2], name, sizeof(name));
    uint32_t data = 0, sz = 0;
    pak_find_entry(cpu->r[1], name, &data, &sz);
    write_tptr8_ret(cpu->r[0], data, sz);
    return true;
}

/* sub_1006F8DC: TPtr8 CPakManager::FindFile(const TUint16 *aName) */
bool decomp_pak_find_cstr16(Cpu *cpu) {
    char name[256];
    const uint16_t *p = GUEST_PTR(const uint16_t, cpu->r[2]);
    int len = 0;
    while (p[len] && len < 255) { name[len] = (char)(p[len] & 0xFFu); len++; }
    name[len] = '\0';
    uint32_t data = 0, sz = 0;
    pak_find_entry(cpu->r[1], name, &data, &sz);
    write_tptr8_ret(cpu->r[0], data, sz);
    return true;
}
