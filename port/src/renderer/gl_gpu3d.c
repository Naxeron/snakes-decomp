#include "gl_gpu3d.h"
#include "../runtime/mem.h"
#include "../runtime/hooks.h"
#include "../runtime/interp.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

Gpu3DScene g_gpu3d;

/* Staging buffer for rend_transform_vertices -> rend_draw_* calls */
typedef struct StageVec3 {
    float x, y, z;
} StageVec3;

static StageVec3 *s_stage     = NULL;
static uint32_t   s_stage_cap = 0;
static int32_t    s_stage_cnt = 0;

/* Scratch buffer for on-the-fly transforms when !r->iVertsTransformed */
static StageVec3 *s_scratch     = NULL;
static uint32_t   s_scratch_cap = 0;

/* Persistent Arena VBO cache validation key */
typedef struct ArenaCacheKey {
    bool          valid;
    const CArena *arena_ptr;
    uint64_t      tick_gen;
    int32_t       w, h, grid_type, shape, side, wall_style, wireframe;
    uint8_t       morphing;
    TFixed        morph_param;
    TFixed        pulse_val;
    bool          has_pulsing_tiles;
    TFixed        anchor_cx, anchor_cz;
    bool          hd_renderer, hd_shaders, hd_fog, torus_wrap;
    bool          low_latency_sub;
    uint32_t      vis_pickups[512];
    int32_t       num_vis_pickups;
} ArenaCacheKey;

static ArenaCacheKey s_arena_cache;

/* Exact wall/pyramid shading palettes from arena.c */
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

static const float INV_4096 = 1.0f / 4096.0f;
static const float INV_15   = 1.0f / 15.0f;

/* ================= Compact Vertex Packing Helpers ================= */

static inline void unpack_4k_u8(uint32_t c, uint8_t *r, uint8_t *g, uint8_t *b) {
    *r = (uint8_t)(((c >> 8) & 0xFu) * 17u);
    *g = (uint8_t)(((c >> 4) & 0xFu) * 17u);
    *b = (uint8_t)((c & 0xFu) * 17u);
}

static inline void unpack_4k_f32(uint32_t c, float *r, float *g, float *b) {
    *r = (float)((c >> 8) & 0xFu) * INV_15;
    *g = (float)((c >> 4) & 0xFu) * INV_15;
    *b = (float)(c & 0xFu) * INV_15;
}

static inline int16_t pack_s16_norm(float v) {
    if (v >  1.0f) v =  1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int16_t)(v * 32767.0f);
}

#define S16_ZERO   ((int16_t)0)
#define S16_ONE    ((int16_t)32767)
#define S16_NEG1   ((int16_t)-32767)
#define S16_005    ((int16_t)1638)   /* 0.05 */
#define S16_060    ((int16_t)19660)  /* 0.60 */
#define S16_NEG060 ((int16_t)-19660) /* -0.60 */
#define S16_070    ((int16_t)22937)  /* 0.70 */
#define S16_085    ((int16_t)27852)  /* 0.85 */

/* ================= Dynamic Buffer Helpers ================= */

static bool grow_buf(void **ptr, uint32_t *cap, uint32_t needed, size_t elem_sz) {
    if (needed <= *cap) return true;
    uint32_t ncap = (*cap == 0) ? 1024u : *cap;
    while (ncap < needed) ncap *= 2u;
    void *np = realloc(*ptr, (size_t)ncap * elem_sz);
    if (!np) return false;
    *ptr = np;
    *cap = ncap;
    return true;
}

static inline Gpu3DVert *alloc_mesh3d(int bucket, uint32_t n) {
    if (bucket < 0 || bucket > 2) bucket = 0;
    uint32_t cur = g_gpu3d.mesh3d_cnt[bucket];
    if (cur + n > g_gpu3d.mesh3d_cap[bucket]) {
        if (!grow_buf((void **)&g_gpu3d.mesh3d[bucket], &g_gpu3d.mesh3d_cap[bucket],
                      cur + n, sizeof(Gpu3DVert))) {
            return NULL;
        }
    }
    g_gpu3d.mesh3d_cnt[bucket] = cur + n;
    g_gpu3d.has_3d = true;
    return &g_gpu3d.mesh3d[bucket][cur];
}

static inline Gpu3DVert *alloc_arena_mesh(int bucket, uint32_t n) {
    if (bucket < 0 || bucket > 2) bucket = 0;
    uint32_t cur = g_gpu3d.arena_mesh_cnt[bucket];
    if (cur + n > g_gpu3d.arena_mesh_cap[bucket]) {
        if (!grow_buf((void **)&g_gpu3d.arena_mesh[bucket], &g_gpu3d.arena_mesh_cap[bucket],
                      cur + n, sizeof(Gpu3DVert))) {
            return NULL;
        }
    }
    g_gpu3d.arena_mesh_cnt[bucket] = cur + n;
    return &g_gpu3d.arena_mesh[bucket][cur];
}

static inline Gpu3DLineVert *alloc_lines3d(uint32_t n_verts) {
    uint32_t cur = g_gpu3d.lines3d_cnt;
    if (cur + n_verts > g_gpu3d.lines3d_cap) {
        if (!grow_buf((void **)&g_gpu3d.lines3d, &g_gpu3d.lines3d_cap,
                      cur + n_verts, sizeof(Gpu3DLineVert))) {
            return NULL;
        }
    }
    g_gpu3d.lines3d_cnt = cur + n_verts;
    g_gpu3d.has_3d = true;
    return &g_gpu3d.lines3d[cur];
}

static inline Gpu3DLineVert *alloc_arena_lines(uint32_t n_verts) {
    uint32_t cur = g_gpu3d.arena_lines_cnt;
    if (cur + n_verts > g_gpu3d.arena_lines_cap) {
        if (!grow_buf((void **)&g_gpu3d.arena_lines, &g_gpu3d.arena_lines_cap,
                      cur + n_verts, sizeof(Gpu3DLineVert))) {
            return NULL;
        }
    }
    g_gpu3d.arena_lines_cnt = cur + n_verts;
    return &g_gpu3d.arena_lines[cur];
}

static inline Gpu3DPointVert *alloc_points3d(uint32_t n_verts) {
    uint32_t cur = g_gpu3d.points3d_cnt;
    if (cur + n_verts > g_gpu3d.points3d_cap) {
        if (!grow_buf((void **)&g_gpu3d.points3d, &g_gpu3d.points3d_cap,
                      cur + n_verts, sizeof(Gpu3DPointVert))) {
            return NULL;
        }
    }
    g_gpu3d.points3d_cnt = cur + n_verts;
    g_gpu3d.has_3d = true;
    return &g_gpu3d.points3d[cur];
}

static inline Gpu2DVert *alloc_verts2d(uint32_t n) {
    uint32_t cur = g_gpu3d.verts2d_cnt;
    if (cur + n > g_gpu3d.verts2d_cap) {
        if (!grow_buf((void **)&g_gpu3d.verts2d, &g_gpu3d.verts2d_cap,
                      cur + n, sizeof(Gpu2DVert))) {
            return NULL;
        }
    }
    g_gpu3d.verts2d_cnt = cur + n;
    return &g_gpu3d.verts2d[cur];
}

static inline Gpu2DCmd *alloc_cmd2d(int32_t z_order) {
    Gpu2DCmd **arr = (z_order > 0) ? &g_gpu3d.bg_cmds     : &g_gpu3d.fg_cmds;
    uint32_t  *cnt = (z_order > 0) ? &g_gpu3d.bg_cmds_cnt : &g_gpu3d.fg_cmds_cnt;
    uint32_t  *cap = (z_order > 0) ? &g_gpu3d.bg_cmds_cap : &g_gpu3d.fg_cmds_cap;
    if (*cnt + 1u > *cap) {
        if (!grow_buf((void **)arr, cap, *cnt + 1u, sizeof(Gpu2DCmd))) {
            return NULL;
        }
    }
    Gpu2DCmd *c = &(*arr)[(*cnt)++];
    c->z_order = z_order;
    c->seq     = g_gpu3d.next_seq++;
    return c;
}

static inline uint32_t mat_get_color(const TRendMaterial *mat, int32_t idx) {
    if (mat->iColorsPtr == 0) {
        return mat->iColor;
    }
    int32_t n = mat->iNumColors;
    if (idx >= n && n > 0) {
        idx %= n;
    }
    const uint32_t *arr = GUEST_PTR(const uint32_t, mat->iColorsPtr);
    return arr[idx];
}

static inline void transform_verts_model_f32(const TMatrix4x4 *m, const TVector4 *src,
                                             StageVec3 *dst, int32_t count) {
    if (m->m[0][0] == FX_ONE && m->m[1][1] == FX_ONE && m->m[2][2] == FX_ONE &&
        m->m[0][1] == 0 && m->m[0][2] == 0 && m->m[0][3] == 0 &&
        m->m[1][0] == 0 && m->m[1][2] == 0 && m->m[1][3] == 0 &&
        m->m[2][0] == 0 && m->m[2][1] == 0 && m->m[2][3] == 0) {
        for (int32_t i = 0; i < count; i++) {
            dst[i].x = (float)src[i].x * INV_4096;
            dst[i].y = (float)src[i].y * INV_4096;
            dst[i].z = (float)src[i].z * INV_4096;
        }
        return;
    }

    float m00 = (float)m->m[0][0] * INV_4096, m01 = (float)m->m[0][1] * INV_4096,
          m02 = (float)m->m[0][2] * INV_4096, m03 = (float)m->m[0][3] * INV_4096;
    float m10 = (float)m->m[1][0] * INV_4096, m11 = (float)m->m[1][1] * INV_4096,
          m12 = (float)m->m[1][2] * INV_4096, m13 = (float)m->m[1][3] * INV_4096;
    float m20 = (float)m->m[2][0] * INV_4096, m21 = (float)m->m[2][1] * INV_4096,
          m22 = (float)m->m[2][2] * INV_4096, m23 = (float)m->m[2][3] * INV_4096;

    for (int32_t i = 0; i < count; i++) {
        float vx = (float)src[i].x * INV_4096;
        float vy = (float)src[i].y * INV_4096;
        float vz = (float)src[i].z * INV_4096;
        dst[i].x = m00 * vx + m01 * vy + m02 * vz + m03;
        dst[i].y = m10 * vx + m11 * vy + m12 * vz + m13;
        dst[i].z = m20 * vx + m21 * vy + m22 * vz + m23;
    }
}

static inline void compute_unit_normal_s16(int32_t winding,
                                           StageVec3 v0, StageVec3 v1, StageVec3 v2,
                                           int16_t *onx, int16_t *ony, int16_t *onz) {
    float e1x = v1.x - v0.x, e1y = v1.y - v0.y, e1z = v1.z - v0.z;
    float e2x = v2.x - v0.x, e2y = v2.y - v0.y, e2z = v2.z - v0.z;
    float nx, ny, nz;
    if (winding == 1) {
        nx = e1y * e2z - e1z * e2y;
        ny = e1z * e2x - e1x * e2z;
        nz = e1x * e2y - e1y * e2x;
    } else {
        nx = e2y * e1z - e2z * e1y;
        ny = e2z * e1x - e2x * e1z;
        nz = e2x * e1y - e2y * e1x;
    }
    float len2 = nx * nx + ny * ny + nz * nz;
    if (len2 > 1e-10f) {
        float inv = 32767.0f / sqrtf(len2);
        *onx = (int16_t)(nx * inv);
        *ony = (int16_t)(ny * inv);
        *onz = (int16_t)(nz * inv);
    } else {
        *onx = S16_ZERO;
        *ony = S16_ONE;
        *onz = S16_ZERO;
    }
}

static inline void emit_line3d_to(Gpu3DLineVert *v, StageVec3 a, StageVec3 b,
                                  float r0, float g0, float b0,
                                  float r1, float g1, float b1,
                                  float width_virt, float z_bias, float fog_kind) {
    v[0] = (Gpu3DLineVert){ a.x, a.y, a.z, b.x, b.y, b.z, r0, g0, b0, 1.0f, 0.0f, -1.0f, width_virt, z_bias, fog_kind };
    v[1] = (Gpu3DLineVert){ a.x, a.y, a.z, b.x, b.y, b.z, r0, g0, b0, 1.0f, 0.0f,  1.0f, width_virt, z_bias, fog_kind };
    v[2] = (Gpu3DLineVert){ a.x, a.y, a.z, b.x, b.y, b.z, r1, g1, b1, 1.0f, 1.0f,  1.0f, width_virt, z_bias, fog_kind };
    v[3] = (Gpu3DLineVert){ a.x, a.y, a.z, b.x, b.y, b.z, r1, g1, b1, 1.0f, 1.0f, -1.0f, width_virt, z_bias, fog_kind };
}

static inline void emit_line3d(StageVec3 a, StageVec3 b,
                               float r0, float g0, float b0,
                               float r1, float g1, float b1,
                               float width_virt, float z_bias, float fog_kind) {
    Gpu3DLineVert *v = alloc_lines3d(4u);
    if (v) emit_line3d_to(v, a, b, r0, g0, b0, r1, g1, b1, width_virt, z_bias, fog_kind);
}

static inline void emit_arena_line3d(StageVec3 a, StageVec3 b,
                                     float r0, float g0, float b0,
                                     float width_virt, float z_bias, float fog_kind) {
    Gpu3DLineVert *v = alloc_arena_lines(4u);
    if (v) emit_line3d_to(v, a, b, r0, g0, b0, r0, g0, b0, width_virt, z_bias, fog_kind);
}

static inline void emit_line2d_quad(Gpu2DVert **dst_p,
                                    float x0, float y0, float r0, float g0, float b0,
                                    float x1, float y1, float r1, float g1, float b1,
                                    float thickness, bool aa) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    bool use_neon  = aa && g_cfg.hd_renderer && g_cfg.hd_shaders;
    bool use_crisp = !use_neon && g_cfg.hd_renderer;
    float eff_t = use_neon ? (thickness * 1.25f) : (use_crisp ? (thickness * 1.14f) : thickness);
    float half_t = eff_t * 0.5f;
    float nx, ny;
    if (len < 1e-4f) {
        nx = half_t; ny = 0.0f;
        x0 -= half_t; x1 += half_t;
    } else {
        nx = (-dy / len) * half_t;
        ny = ( dx / len) * half_t;
    }
    float mat = use_neon ? 4.0f : (use_crisp ? 5.0f : 0.0f);
    Gpu2DVert *d = *dst_p;
    Gpu2DVert v0 = { x0 - nx, y0 - ny, r0, g0, b0, 1.0f, -1.0f, 0.0f, mat };
    Gpu2DVert v1 = { x0 + nx, y0 + ny, r0, g0, b0, 1.0f,  1.0f, 0.0f, mat };
    Gpu2DVert v2 = { x1 + nx, y1 + ny, r1, g1, b1, 1.0f,  1.0f, 0.0f, mat };
    Gpu2DVert v3 = { x1 - nx, y1 - ny, r1, g1, b1, 1.0f, -1.0f, 0.0f, mat };
    d[0] = v0; d[1] = v1; d[2] = v2;
    d[3] = v0; d[4] = v2; d[5] = v3;
    *dst_p = d + 6;
}

/*
 * Seamless miter-joined 2D polyline emitter for CVectorFont glyphs ("X1", "200",
 * "3 2 1", "snakes"/"ngage" banners, score tallies) and 2D UI borders/wings.
 * Compacts degenerate duplicate vertices (present in original vector_font_data.h),
 * detects closed contours so start/end corners miter cleanly, and tags ribbon edges
 * with fx_u = -1/+1 for exact screen-space analytical AA in FS_UI2D.
 */
static void emit_polyline2d_cmd(const CRenderer3D *r,
                                const float *px, const float *py,
                                const float *pr, const float *pg, const float *pb,
                                int32_t count, float thickness, bool aa) {
    if (count < 2) return;

    /* Compact consecutive near-duplicate vertices */
    float cx[64], cy[64], cr[64], cg[64], cb[64];
    if (count > 64) {
        /* Fallback for unusually long polylines */
        uint32_t nsegs = (uint32_t)(count - 1);
        uint32_t first_v = g_gpu3d.verts2d_cnt;
        Gpu2DVert *dst = alloc_verts2d(nsegs * 6u);
        if (!dst) return;
        for (int32_t i = 1; i < count; i++) {
            emit_line2d_quad(&dst, px[i - 1], py[i - 1], pr[i - 1], pg[i - 1], pb[i - 1],
                             px[i], py[i], pr[i], pg[i], pb[i], thickness, aa);
        }
        Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
        if (cmd) {
            cmd->kind = GPU2D_TRIS;
            cmd->u.tris.first_vert = first_v;
            cmd->u.tris.num_verts  = nsegs * 6u;
        }
        return;
    }

    int32_t m = 0;
    for (int32_t i = 0; i < count; i++) {
        if (m > 0) {
            float dx = px[i] - cx[m - 1];
            float dy = py[i] - cy[m - 1];
            if (dx * dx + dy * dy < 1e-6f) continue;
        }
        cx[m] = px[i]; cy[m] = py[i];
        cr[m] = pr[i]; cg[m] = pg[i]; cb[m] = pb[i];
        m++;
    }
    if (m < 2) return;

    bool closed = false;
    if (m >= 3) {
        float dx = cx[m - 1] - cx[0];
        float dy = cy[m - 1] - cy[0];
        if (dx * dx + dy * dy < 1e-4f) {
            closed = true;
            m--;
        }
    }

    bool use_neon  = aa && g_cfg.hd_renderer && g_cfg.hd_shaders;
    bool use_crisp = !use_neon && g_cfg.hd_renderer;
    float eff_t = use_neon ? (thickness * 1.25f) : (use_crisp ? (thickness * 1.14f) : thickness);
    float half_t = eff_t * 0.5f;
    float mat_fx = use_neon ? 4.0f : (use_crisp ? 5.0f : 0.0f);

    float ox[64], oy[64], ix[64], iy[64];
    for (int32_t i = 0; i < m; i++) {
        float n0x = 0.0f, n0y = 0.0f, n1x = 0.0f, n1y = 0.0f;
        bool has0 = false, has1 = false;

        if (closed || i > 0) {
            int32_t prev = (i == 0) ? (m - 1) : (i - 1);
            float dx = cx[i] - cx[prev], dy = cy[i] - cy[prev];
            float len = sqrtf(dx * dx + dy * dy);
            if (len > 1e-4f) { n0x = -dy / len; n0y = dx / len; has0 = true; }
        }
        if (closed || i + 1 < m) {
            int32_t next = (i + 1 == m) ? 0 : (i + 1);
            float dx = cx[next] - cx[i], dy = cy[next] - cy[i];
            float len = sqrtf(dx * dx + dy * dy);
            if (len > 1e-4f) { n1x = -dy / len; n1y = dx / len; has1 = true; }
        }

        if (has0 && has1) {
            float mx = n0x + n1x, my = n0y + n1y;
            float mlen = sqrtf(mx * mx + my * my);
            if (mlen < 1e-3f) {
                ox[i] = cx[i] + n0x * half_t; oy[i] = cy[i] + n0y * half_t;
                ix[i] = cx[i] - n0x * half_t; iy[i] = cy[i] - n0y * half_t;
            } else {
                mx /= mlen; my /= mlen;
                float denom = mx * n0x + my * n0y;
                float sc = (fabsf(denom) > 0.35f) ? (half_t / denom) : (half_t * 1.8f);
                if (sc >  half_t * 2.2f) sc =  half_t * 2.2f;
                if (sc < -half_t * 2.2f) sc = -half_t * 2.2f;
                ox[i] = cx[i] + mx * sc; oy[i] = cy[i] + my * sc;
                ix[i] = cx[i] - mx * sc; iy[i] = cy[i] - my * sc;
            }
        } else if (has0) {
            ox[i] = cx[i] + n0x * half_t; oy[i] = cy[i] + n0y * half_t;
            ix[i] = cx[i] - n0x * half_t; iy[i] = cy[i] - n0y * half_t;
        } else if (has1) {
            ox[i] = cx[i] + n1x * half_t; oy[i] = cy[i] + n1y * half_t;
            ix[i] = cx[i] - n1x * half_t; iy[i] = cy[i] - n1y * half_t;
        } else {
            ox[i] = ix[i] = cx[i]; oy[i] = iy[i] = cy[i];
        }
    }

    int32_t nsegs = closed ? m : (m - 1);
    if (nsegs <= 0) return;

    uint32_t first_v = g_gpu3d.verts2d_cnt;
    Gpu2DVert *dst = alloc_verts2d((uint32_t)nsegs * 6u);
    if (!dst) return;

    for (int32_t i = 0; i < nsegs; i++) {
        int32_t j = (i + 1 == m) ? 0 : (i + 1);
        Gpu2DVert v0 = { ix[i], iy[i], cr[i], cg[i], cb[i], 1.0f, -1.0f, 0.0f, mat_fx };
        Gpu2DVert v1 = { ox[i], oy[i], cr[i], cg[i], cb[i], 1.0f,  1.0f, 0.0f, mat_fx };
        Gpu2DVert v2 = { ox[j], oy[j], cr[j], cg[j], cb[j], 1.0f,  1.0f, 0.0f, mat_fx };
        Gpu2DVert v3 = { ix[j], iy[j], cr[j], cg[j], cb[j], 1.0f, -1.0f, 0.0f, mat_fx };
        dst[0] = v0; dst[1] = v1; dst[2] = v2;
        dst[3] = v0; dst[4] = v2; dst[5] = v3;
        dst += 6;
    }

    Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
    if (cmd) {
        cmd->kind = GPU2D_TRIS;
        cmd->u.tris.first_vert = first_v;
        cmd->u.tris.num_verts  = (uint32_t)nsegs * 6u;
    }
}

static inline bool is_backface_2d(int32_t winding, StageVec3 v0, StageVec3 v1, StageVec3 v2) {
    if (winding == 0) return false;
    float cross = (v1.x - v0.x) * (v2.y - v0.y) - (v2.x - v0.x) * (v1.y - v0.y);
    return (winding == 1) ? (cross >= 0.0f) : (cross < 0.0f);
}

static void capture_camera_state(const CRenderer3D *r) {
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {
            g_gpu3d.view_proj_row[row][col] = (float)r->iViewProjMatrix.m[row][col] * INV_4096;
        }
    }
    g_gpu3d.vp_sx = (float)r->iViewportMatrix.m[0][0] * INV_4096;
    g_gpu3d.vp_sy = (float)r->iViewportMatrix.m[1][1] * INV_4096;
    g_gpu3d.vp_tx = (float)r->iViewportMatrix.m[0][3] * INV_4096;
    g_gpu3d.vp_ty = (float)r->iViewportMatrix.m[1][3] * INV_4096;
    if (fabsf(g_gpu3d.vp_sx) < 1e-3f) g_gpu3d.vp_sx = 44.0f;
    if (fabsf(g_gpu3d.vp_sy) < 1e-3f) g_gpu3d.vp_sy = 44.0f;

    float lx = (float)r->iLightDir.x * INV_4096;
    float ly = (float)r->iLightDir.y * INV_4096;
    float lz = (float)r->iLightDir.z * INV_4096;
    float llen = sqrtf(lx * lx + ly * ly + lz * lz);
    if (llen > 1e-4f) { lx /= llen; ly /= llen; lz /= llen; }
    else              { lx = 0.35f; ly = 0.85f; lz = -0.39f; }
    g_gpu3d.light_x = lx;
    g_gpu3d.light_y = ly;
    g_gpu3d.light_z = lz;
    g_gpu3d.light_intensity = (float)r->iLightIntensity * INV_4096;

    float nz = (float)r->iNearZ * INV_4096;
    float fz = (float)r->iFarZ  * INV_4096;
    g_gpu3d.near_z    = (nz >= 0.1f) ? nz : 0.75f;
    g_gpu3d.far_z     = (fz >= 2.0f) ? fz : 9.125f;
    g_gpu3d.fog_range = (float)r->iFogRange * INV_4096;
    g_gpu3d.fog_scale = (float)r->iFogScale * INV_4096;
}

static void sort_2d_cmds(Gpu2DCmd *arr, uint32_t n) {
    if (n <= 1u) return;
    for (uint32_t i = 1u; i < n; i++) {
        Gpu2DCmd key = arr[i];
        int32_t j = (int32_t)i - 1;
        while (j >= 0 &&
               (arr[j].z_order < key.z_order ||
                (arr[j].z_order == key.z_order && arr[j].seq > key.seq))) {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;
    }
}

/* ================= Public Lifecycle ================= */

void gpu3d_shutdown(void) {
    for (int i = 0; i < 3; i++) {
        free(g_gpu3d.mesh3d[i]);
        free(g_gpu3d.arena_mesh[i]);
    }
    free(g_gpu3d.lines3d);
    free(g_gpu3d.arena_lines);
    free(g_gpu3d.points3d);
    free(g_gpu3d.verts2d);
    free(g_gpu3d.text_pool);
    free(g_gpu3d.bg_cmds);
    free(g_gpu3d.fg_cmds);
    free(s_stage);
    free(s_scratch);
    memset(&g_gpu3d, 0, sizeof(g_gpu3d));
    memset(&s_arena_cache, 0, sizeof(s_arena_cache));
    s_stage = NULL; s_stage_cap = 0; s_stage_cnt = 0;
    s_scratch = NULL; s_scratch_cap = 0;
}

void gpu3d_mark_arena_tick(void) {
    g_gpu3d.arena_tick_gen++;
}

void gpu3d_begin_frame(const CRenderer3D *r) {
    g_gpu3d.mesh3d_cnt[0] = 0;
    g_gpu3d.mesh3d_cnt[1] = 0;
    g_gpu3d.mesh3d_cnt[2] = 0;
    g_gpu3d.lines3d_cnt   = 0;
    g_gpu3d.points3d_cnt  = 0;
    g_gpu3d.arena_active  = false;
    g_gpu3d.arena_shift_x = 0.0f;
    g_gpu3d.arena_shift_z = 0.0f;

    g_gpu3d.has_torus_wrap = false;
    g_gpu3d.torus_span_x  = 0.0f;
    g_gpu3d.torus_span_z  = 0.0f;
    for (int i = 0; i < 3; i++) {
        g_gpu3d.torus_mesh_start[i] = 0;
        g_gpu3d.torus_mesh_end[i]   = 0;
    }
    g_gpu3d.torus_line_start = 0;
    g_gpu3d.torus_line_end   = 0;

    g_gpu3d.verts2d_cnt   = 0;
    g_gpu3d.text_pool_cnt = 0;
    g_gpu3d.bg_cmds_cnt   = 0;
    g_gpu3d.fg_cmds_cnt   = 0;
    g_gpu3d.next_seq      = 0;
    g_gpu3d.has_3d        = false;
    s_stage_cnt           = 0;

    if (r) capture_camera_state(r);
}

void gpu3d_end_frame(const CRenderer3D *r) {
    if (r) capture_camera_state(r);
    sort_2d_cmds(g_gpu3d.bg_cmds, g_gpu3d.bg_cmds_cnt);
    sort_2d_cmds(g_gpu3d.fg_cmds, g_gpu3d.fg_cmds_cnt);
}

/* ================= Vertex Staging ================= */

void gpu3d_transform_vertices(const CRenderer3D *r, const TVector4 *src, int32_t count) {
    if (!src || count <= 0) {
        s_stage_cnt = 0;
        return;
    }
    if ((uint32_t)count > s_stage_cap) {
        if (!grow_buf((void **)&s_stage, &s_stage_cap, (uint32_t)count, sizeof(StageVec3))) {
            s_stage_cnt = 0;
            return;
        }
    }
    transform_verts_model_f32(&r->iModelMatrix, src, s_stage, count);
    s_stage_cnt = count;
}

void gpu3d_end_vertices(void) {
    s_stage_cnt = 0;
}

static const StageVec3 *resolve_verts(const CRenderer3D *r, const TVector4 *verts, int32_t nverts) {
    if (r->iVertsTransformed) {
        return s_stage;
    }
    if (!verts || nverts <= 0) return NULL;
    if ((uint32_t)nverts > s_scratch_cap) {
        if (!grow_buf((void **)&s_scratch, &s_scratch_cap, (uint32_t)nverts, sizeof(StageVec3))) {
            return NULL;
        }
    }
    transform_verts_model_f32(&r->iModelMatrix, verts, s_scratch, nverts);
    return s_scratch;
}

/* ================= Non-Indexed Draw Submission ================= */

static void emit_2d_poly_cmd(const CRenderer3D *r, const StageVec3 *pts, int sides,
                             const float cr[6], const float cg[6], const float cb[6],
                             bool uniform_color) {
    if (is_backface_2d(r->iWindingMode, pts[0], pts[1], pts[2])) return;

    bool hex_glass = (sides == 6 && g_cfg.hd_renderer && g_cfg.hd_shaders &&
                      uniform_color && (cr[0] + cg[0] + cb[0] >= 0.04f));
    uint32_t ntris = hex_glass ? 6u : (uint32_t)(sides - 2);
    uint32_t first_v = g_gpu3d.verts2d_cnt;
    Gpu2DVert *dst = alloc_verts2d(ntris * 3u);
    if (!dst) return;

    if (hex_glass) {
        float cx = 0.0f, cy = 0.0f, ymin = pts[0].y, ymax = pts[0].y;
        for (int k = 0; k < 6; k++) {
            cx += pts[k].x; cy += pts[k].y;
            if (pts[k].y < ymin) ymin = pts[k].y;
            if (pts[k].y > ymax) ymax = pts[k].y;
        }
        cx *= (1.0f / 6.0f); cy *= (1.0f / 6.0f);
        float inv_span = (ymax - ymin > 1.0f) ? (1.0f / (ymax - ymin)) : 0.0f;
        Gpu2DVert vc = { cx, cy, cr[0], cg[0], cb[0], 1.0f, 0.0f, (cy - ymin) * inv_span, 6.0f };
        Gpu2DVert pv[6];
        for (int k = 0; k < 6; k++) {
            pv[k] = (Gpu2DVert){ pts[k].x, pts[k].y, cr[0], cg[0], cb[0], 1.0f,
                                 1.0f, (pts[k].y - ymin) * inv_span, 6.0f };
        }
        for (int k = 0; k < 6; k++) {
            dst[k * 3 + 0] = vc;
            dst[k * 3 + 1] = pv[k];
            dst[k * 3 + 2] = pv[(k + 1) % 6];
        }
    } else {
        for (int k = 1; k < sides - 1; k++) {
            dst[(k - 1) * 3 + 0] = (Gpu2DVert){ pts[0].x,     pts[0].y,     cr[0],     cg[0],     cb[0],     1.0f, 0.0f, 0.0f, 0.0f };
            dst[(k - 1) * 3 + 1] = (Gpu2DVert){ pts[k].x,     pts[k].y,     cr[k],     cg[k],     cb[k],     1.0f, 0.0f, 0.0f, 0.0f };
            dst[(k - 1) * 3 + 2] = (Gpu2DVert){ pts[k + 1].x, pts[k + 1].y, cr[k + 1], cg[k + 1], cb[k + 1], 1.0f, 0.0f, 0.0f, 0.0f };
        }
    }

    Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
    if (cmd) {
        cmd->kind = GPU2D_TRIS;
        cmd->u.tris.first_vert = first_v;
        cmd->u.tris.num_verts  = ntris * 3u;
    }
}

void gpu3d_draw_primitives(const CRenderer3D *r, int32_t mode, const TVector4 *verts,
                           int32_t nverts, const TRendMaterial *mat) {
    if (!mat) mat = (const TRendMaterial *)((const uint8_t *)r + 0x1D4);
    const StageVec3 *pts = resolve_verts(r, verts, nverts);
    if (!pts || nverts <= 0) return;

    bool is_3d = (r->iIs3DMode != 0);
    uint8_t fog_u8 = r->iFogEnabled ? 0u : 1u;
    float fog_kind = (float)fog_u8;
    float line_zb  = (r->iZBias > 0) ? 0.05f : 0.015f;

    switch (mode) {
        case 0x11: {
            if (!is_3d) break;
            float rad = (g_cfg.hd_renderer && g_cfg.hd_shaders) ? 2.35f : 1.5f;
            Gpu3DPointVert *pv = alloc_points3d((uint32_t)nverts * 4u);
            if (!pv) break;
            for (int32_t i = 0; i < nverts; i++) {
                StageVec3 p = pts[i];
                pv[0] = (Gpu3DPointVert){ p.x, p.y, p.z, 1.0f, 1.0f, 1.0f, 1.0f, -1.0f, -1.0f, rad, 0.0f };
                pv[1] = (Gpu3DPointVert){ p.x, p.y, p.z, 1.0f, 1.0f, 1.0f, 1.0f,  1.0f, -1.0f, rad, 0.0f };
                pv[2] = (Gpu3DPointVert){ p.x, p.y, p.z, 1.0f, 1.0f, 1.0f, 1.0f,  1.0f,  1.0f, rad, 0.0f };
                pv[3] = (Gpu3DPointVert){ p.x, p.y, p.z, 1.0f, 1.0f, 1.0f, 1.0f, -1.0f,  1.0f, rad, 0.0f };
                pv += 4;
            }
            break;
        }

        case 0x21: {
            if (is_3d) {
                for (int32_t i = 0; i + 1 < nverts; i += 2) {
                    int32_t c0 = (mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line3d(pts[i], pts[i + 1], r0, g0, b0, r1, g1, b1, 1.0f, line_zb, fog_kind);
                }
            } else {
                uint32_t nsegs = (uint32_t)(nverts / 2);
                if (nsegs == 0) break;
                uint32_t first_v = g_gpu3d.verts2d_cnt;
                Gpu2DVert *dst = alloc_verts2d(nsegs * 6u);
                if (!dst) break;
                for (int32_t i = 0; i + 1 < nverts; i += 2) {
                    int32_t c0 = (mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line2d_quad(&dst, pts[i].x, pts[i].y, r0, g0, b0,
                                     pts[i + 1].x, pts[i + 1].y, r1, g1, b1, 1.0f, false);
                }
                Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
                if (cmd) {
                    cmd->kind = GPU2D_TRIS;
                    cmd->u.tris.first_vert = first_v;
                    cmd->u.tris.num_verts  = nsegs * 6u;
                }
            }
            break;
        }

        case 0x22:
        case 0x122: {
            bool aa = (mode == 0x122);
            float w = aa ? 0.90f : 1.00f;
            if (nverts < 2) break;
            if (is_3d) {
                for (int32_t i = 1; i < nverts; i++) {
                    int32_t c0 = (mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line3d(pts[i - 1], pts[i], r0, g0, b0, r1, g1, b1, w, line_zb, fog_kind);
                }
            } else if (g_cfg.hd_renderer && nverts <= 64) {
                float px[64], py[64], pr[64], pg[64], pb[64];
                for (int32_t i = 0; i < nverts; i++) {
                    px[i] = pts[i].x; py[i] = pts[i].y;
                    int32_t ci = (mat->iColorMode == 1) ? i : (i >> 1);
                    unpack_4k_f32(mat_get_color(mat, ci), &pr[i], &pg[i], &pb[i]);
                }
                emit_polyline2d_cmd(r, px, py, pr, pg, pb, nverts, w, aa);
            } else {
                uint32_t nsegs = (uint32_t)(nverts - 1);
                uint32_t first_v = g_gpu3d.verts2d_cnt;
                Gpu2DVert *dst = alloc_verts2d(nsegs * 6u);
                if (!dst) break;
                for (int32_t i = 1; i < nverts; i++) {
                    int32_t c0 = (mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line2d_quad(&dst, pts[i - 1].x, pts[i - 1].y, r0, g0, b0,
                                     pts[i].x, pts[i].y, r1, g1, b1, w, aa);
                }
                Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
                if (cmd) {
                    cmd->kind = GPU2D_TRIS;
                    cmd->u.tris.first_vert = first_v;
                    cmd->u.tris.num_verts  = nsegs * 6u;
                }
            }
            break;
        }

        case 0x41:
        case 0x61: {
            int32_t sides = (mode == 0x41) ? 4 : 6;
            int32_t face = 0;
            int bucket = r->iWindingMode;
            if (bucket < 0 || bucket > 2) bucket = 0;

            for (int32_t i = 0; i + sides <= nverts; i += sides, face++) {
                uint32_t cols4k[6] = { 0 };
                bool uniform = (mat->iColorMode != 1);
                if (mat->iColorMode == 1) {
                    for (int k = 0; k < sides; k++) cols4k[k] = mat_get_color(mat, k);
                } else if (mat->iColorMode == 2) {
                    uint32_t c = mat_get_color(mat, face);
                    for (int k = 0; k < sides; k++) cols4k[k] = c;
                }

                if (!is_3d) {
                    float cr[6], cg[6], cb[6];
                    for (int k = 0; k < sides; k++) unpack_4k_f32(cols4k[k], &cr[k], &cg[k], &cb[k]);
                    emit_2d_poly_cmd(r, &pts[i], sides, cr, cg, cb, uniform);
                    continue;
                }

                int16_t nx = S16_ZERO, ny = S16_ONE, nz = S16_ZERO;
                uint8_t mat_id = 0u;
                if (r->iSaveWorldVerts) {
                    compute_unit_normal_s16(r->iWindingMode, pts[i], pts[i + 1], pts[i + 2], &nx, &ny, &nz);
                    mat_id = 3u;
                } else if (g_cfg.hd_renderer && g_cfg.hd_shaders) {
                    mat_id = (sides == 4) ? 1u : 2u;
                }

                if (sides == 4) {
                    static const int16_t qu[4] = { S16_NEG1, S16_ONE,  S16_ONE, S16_NEG1 };
                    static const int16_t qv[4] = { S16_NEG1, S16_NEG1, S16_ONE, S16_ONE  };
                    Gpu3DVert *v = alloc_mesh3d(bucket, 6u);
                    if (!v) return;
                    Gpu3DVert q[4];
                    for (int k = 0; k < 4; k++) {
                        uint8_t cr, cg, cb;
                        unpack_4k_u8(cols4k[k], &cr, &cg, &cb);
                        q[k] = (Gpu3DVert){ pts[i + k].x, pts[i + k].y, pts[i + k].z,
                                            nx, ny, nz, 0, cr, cg, cb, 255u,
                                            mat_id == 1u ? qu[k] : S16_ZERO,
                                            mat_id == 1u ? qv[k] : S16_ZERO,
                                            mat_id, fog_u8, 100u, 0u };
                    }
                    v[0] = q[0]; v[1] = q[1]; v[2] = q[2];
                    v[3] = q[0]; v[4] = q[2]; v[5] = q[3];
                } else if (mat_id == 2u) {
                    Gpu3DVert *v = alloc_mesh3d(bucket, 18u);
                    if (!v) return;
                    float cx = 0, cy = 0, cz = 0;
                    for (int k = 0; k < 6; k++) { cx += pts[i + k].x; cy += pts[i + k].y; cz += pts[i + k].z; }
                    cx *= (1.0f / 6.0f); cy *= (1.0f / 6.0f); cz *= (1.0f / 6.0f);
                    uint8_t c0r, c0g, c0b;
                    unpack_4k_u8(cols4k[0], &c0r, &c0g, &c0b);
                    Gpu3DVert vc = { cx, cy, cz, nx, ny, nz, 0, c0r, c0g, c0b, 255u,
                                     S16_ZERO, S16_ZERO, 2u, fog_u8, 100u, 0u };
                    Gpu3DVert hv[6];
                    static const int16_t hfv[6] = { S16_NEG060, S16_ZERO, S16_060, S16_060, S16_ZERO, S16_NEG060 };
                    for (int k = 0; k < 6; k++) {
                        uint8_t cr, cg, cb;
                        unpack_4k_u8(cols4k[k], &cr, &cg, &cb);
                        hv[k] = (Gpu3DVert){ pts[i + k].x, pts[i + k].y, pts[i + k].z,
                                             nx, ny, nz, 0, cr, cg, cb, 255u,
                                             S16_ONE, hfv[k], 2u, fog_u8, 100u, 0u };
                    }
                    for (int k = 0; k < 6; k++) {
                        v[k * 3 + 0] = vc;
                        v[k * 3 + 1] = hv[k];
                        v[k * 3 + 2] = hv[(k + 1) % 6];
                    }
                } else {
                    Gpu3DVert *v = alloc_mesh3d(bucket, 12u);
                    if (!v) return;
                    Gpu3DVert hv[6];
                    for (int k = 0; k < 6; k++) {
                        uint8_t cr, cg, cb;
                        unpack_4k_u8(cols4k[k], &cr, &cg, &cb);
                        hv[k] = (Gpu3DVert){ pts[i + k].x, pts[i + k].y, pts[i + k].z,
                                             nx, ny, nz, 0, cr, cg, cb, 255u,
                                             S16_ZERO, S16_ZERO, mat_id, fog_u8, 100u, 0u };
                    }
                    for (int k = 1; k < 5; k++) {
                        v[(k - 1) * 3 + 0] = hv[0];
                        v[(k - 1) * 3 + 1] = hv[k];
                        v[(k - 1) * 3 + 2] = hv[k + 1];
                    }
                }
            }
            break;
        }

        case 0x241:
        case 0x261: {
            int32_t sides = (mode == 0x241) ? 4 : 6;
            int32_t face = 0;
            for (int32_t i = 0; i + sides <= nverts; i += sides, face++) {
                float cr[6], cg[6], cb[6];
                if (mat->iColorMode == 1) {
                    for (int k = 0; k < sides; k++) unpack_4k_f32(mat_get_color(mat, k), &cr[k], &cg[k], &cb[k]);
                } else {
                    float r0 = 0, g0 = 0, b0 = 0;
                    if (mat->iColorMode == 2) unpack_4k_f32(mat_get_color(mat, face), &r0, &g0, &b0);
                    for (int k = 0; k < sides; k++) { cr[k] = r0; cg[k] = g0; cb[k] = b0; }
                }
                if (is_3d) {
                    for (int k = 0; k < sides; k++) {
                        int nk = (k + 1 >= sides) ? 0 : (k + 1);
                        emit_line3d(pts[i + k], pts[i + nk],
                                    cr[k], cg[k], cb[k], cr[nk], cg[nk], cb[nk],
                                    0.90f, line_zb, fog_kind);
                    }
                } else if (g_cfg.hd_renderer) {
                    float px[7], py[7], pr[7], pg[7], pb[7];
                    for (int k = 0; k < sides; k++) {
                        px[k] = pts[i + k].x; py[k] = pts[i + k].y;
                        pr[k] = cr[k]; pg[k] = cg[k]; pb[k] = cb[k];
                    }
                    px[sides] = px[0]; py[sides] = py[0];
                    pr[sides] = pr[0]; pg[sides] = pg[0]; pb[sides] = pb[0];
                    emit_polyline2d_cmd(r, px, py, pr, pg, pb, sides + 1, 0.90f, true);
                } else {
                    uint32_t first_v = g_gpu3d.verts2d_cnt;
                    Gpu2DVert *dst = alloc_verts2d((uint32_t)sides * 6u);
                    if (!dst) return;
                    for (int k = 0; k < sides; k++) {
                        int nk = (k + 1 >= sides) ? 0 : (k + 1);
                        emit_line2d_quad(&dst, pts[i + k].x, pts[i + k].y, cr[k], cg[k], cb[k],
                                         pts[i + nk].x, pts[i + nk].y, cr[nk], cg[nk], cb[nk],
                                         0.90f, true);
                    }
                    Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
                    if (cmd) {
                        cmd->kind = GPU2D_TRIS;
                        cmd->u.tris.first_vert = first_v;
                        cmd->u.tris.num_verts  = (uint32_t)sides * 6u;
                    }
                }
            }
            break;
        }

        default:
            break;
    }
}

/* ================= Indexed Draw Submission ================= */

void gpu3d_draw_indexed(const CRenderer3D *r, int32_t mode, const TVector4 *verts,
                        int32_t nverts, const uint32_t *indices, int32_t nindices,
                        const TRendMaterial *mat, bool hex_double_inc_quirk) {
    if (!mat) mat = (const TRendMaterial *)((const uint8_t *)r + 0x1D4);
    if (!indices || nindices <= 0) return;

    const StageVec3 *pts = resolve_verts(r, verts, nverts);
    if (!pts) return;

    bool is_3d = (r->iIs3DMode != 0);
    uint8_t fog_u8 = r->iFogEnabled ? 0u : 1u;
    float fog_kind = (float)fog_u8;
    float line_zb  = (r->iZBias > 0) ? 0.05f : 0.015f;

    switch (mode) {
        case 0x21:
        case 0x121: {
            bool aa = (mode == 0x121);
            float w = aa ? 0.90f : 1.00f;
            if (is_3d) {
                for (int32_t i = 0; i + 1 < nindices; i += 2) {
                    uint32_t i0 = indices[i], i1 = indices[i + 1];
                    int32_t c0 = (aa || mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (aa || mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line3d(pts[i0], pts[i1], r0, g0, b0, r1, g1, b1, w, line_zb, fog_kind);
                }
            } else {
                uint32_t nsegs = (uint32_t)(nindices / 2);
                if (nsegs == 0) break;
                uint32_t first_v = g_gpu3d.verts2d_cnt;
                Gpu2DVert *dst = alloc_verts2d(nsegs * 6u);
                if (!dst) break;
                for (int32_t i = 0; i + 1 < nindices; i += 2) {
                    uint32_t i0 = indices[i], i1 = indices[i + 1];
                    int32_t c0 = (aa || mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (aa || mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line2d_quad(&dst, pts[i0].x, pts[i0].y, r0, g0, b0,
                                     pts[i1].x, pts[i1].y, r1, g1, b1, w, aa);
                }
                Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
                if (cmd) {
                    cmd->kind = GPU2D_TRIS;
                    cmd->u.tris.first_vert = first_v;
                    cmd->u.tris.num_verts  = nsegs * 6u;
                }
            }
            break;
        }

        case 0x22:
        case 0x122: {
            bool aa = (mode == 0x122);
            float w = aa ? 0.90f : 1.00f;
            if (nindices < 2) break;
            if (is_3d) {
                for (int32_t i = 1; i < nindices; i++) {
                    uint32_t i0 = indices[i - 1], i1 = indices[i];
                    int32_t c0 = (aa || mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (aa || mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line3d(pts[i0], pts[i1], r0, g0, b0, r1, g1, b1, w, line_zb, fog_kind);
                }
            } else if (g_cfg.hd_renderer && nindices <= 64) {
                float px[64], py[64], pr[64], pg[64], pb[64];
                for (int32_t i = 0; i < nindices; i++) {
                    uint32_t vi = indices[i];
                    px[i] = pts[vi].x; py[i] = pts[vi].y;
                    int32_t ci = (aa || mat->iColorMode == 1) ? i : (i >> 1);
                    unpack_4k_f32(mat_get_color(mat, ci), &pr[i], &pg[i], &pb[i]);
                }
                emit_polyline2d_cmd(r, px, py, pr, pg, pb, nindices, w, aa);
            } else {
                uint32_t nsegs = (uint32_t)(nindices - 1);
                uint32_t first_v = g_gpu3d.verts2d_cnt;
                Gpu2DVert *dst = alloc_verts2d(nsegs * 6u);
                if (!dst) break;
                for (int32_t i = 1; i < nindices; i++) {
                    uint32_t i0 = indices[i - 1], i1 = indices[i];
                    int32_t c0 = (aa || mat->iColorMode == 1) ? i : (i >> 1);
                    int32_t c1 = (aa || mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                    float r0, g0, b0, r1, g1, b1;
                    unpack_4k_f32(mat_get_color(mat, c0), &r0, &g0, &b0);
                    unpack_4k_f32(mat_get_color(mat, c1), &r1, &g1, &b1);
                    emit_line2d_quad(&dst, pts[i0].x, pts[i0].y, r0, g0, b0,
                                     pts[i1].x, pts[i1].y, r1, g1, b1, w, aa);
                }
                Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
                if (cmd) {
                    cmd->kind = GPU2D_TRIS;
                    cmd->u.tris.first_vert = first_v;
                    cmd->u.tris.num_verts  = nsegs * 6u;
                }
            }
            break;
        }

        case 0x31: {
            int32_t ntris = nindices / 3;
            if (ntris <= 0) break;
            if (!is_3d) {
                uint32_t first_v = g_gpu3d.verts2d_cnt;
                Gpu2DVert *dst = alloc_verts2d((uint32_t)ntris * 3u);
                if (!dst) break;
                uint32_t emitted = 0;
                int32_t face = 0;
                for (int32_t i = 0; i + 2 < nindices; i += 3, face++) {
                    uint32_t i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
                    if (is_backface_2d(r->iWindingMode, pts[i0], pts[i1], pts[i2])) continue;
                    float cr[3] = {0}, cg[3] = {0}, cb[3] = {0};
                    if (mat->iColorMode == 1) {
                        unpack_4k_f32(mat_get_color(mat, (int32_t)i0), &cr[0], &cg[0], &cb[0]);
                        unpack_4k_f32(mat_get_color(mat, (int32_t)i1), &cr[1], &cg[1], &cb[1]);
                        unpack_4k_f32(mat_get_color(mat, (int32_t)i2), &cr[2], &cg[2], &cb[2]);
                    } else if (mat->iColorMode == 2) {
                        unpack_4k_f32(mat_get_color(mat, face), &cr[0], &cg[0], &cb[0]);
                        cr[1] = cr[2] = cr[0]; cg[1] = cg[2] = cg[0]; cb[1] = cb[2] = cb[0];
                    }
                    dst[emitted++] = (Gpu2DVert){ pts[i0].x, pts[i0].y, cr[0], cg[0], cb[0], 1.0f, 0.0f, 0.0f, 0.0f };
                    dst[emitted++] = (Gpu2DVert){ pts[i1].x, pts[i1].y, cr[1], cg[1], cb[1], 1.0f, 0.0f, 0.0f, 0.0f };
                    dst[emitted++] = (Gpu2DVert){ pts[i2].x, pts[i2].y, cr[2], cg[2], cb[2], 1.0f, 0.0f, 0.0f, 0.0f };
                }
                g_gpu3d.verts2d_cnt = first_v + emitted;
                if (emitted > 0) {
                    Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
                    if (cmd) {
                        cmd->kind = GPU2D_TRIS;
                        cmd->u.tris.first_vert = first_v;
                        cmd->u.tris.num_verts  = emitted;
                    }
                }
                break;
            }

            int bucket = r->iWindingMode;
            if (bucket < 0 || bucket > 2) bucket = 0;
            Gpu3DVert *dst = alloc_mesh3d(bucket, (uint32_t)ntris * 3u);
            if (!dst) break;

            bool lit = (r->iSaveWorldVerts != 0);
            uint8_t mat_id = lit ? 3u : ((g_cfg.hd_renderer && g_cfg.hd_shaders) ? 4u : 0u);
            int16_t fx_v   = lit ? S16_ZERO : ((g_cfg.hd_renderer && g_cfg.hd_shaders) ? S16_070 : S16_ZERO);

            int32_t face = 0;
            for (int32_t i = 0; i + 2 < nindices; i += 3, face++) {
                uint32_t i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
                StageVec3 v0 = pts[i0], v1 = pts[i1], v2 = pts[i2];
                uint8_t cr[3] = {0}, cg[3] = {0}, cb[3] = {0};
                if (mat->iColorMode == 1) {
                    unpack_4k_u8(mat_get_color(mat, (int32_t)i0), &cr[0], &cg[0], &cb[0]);
                    unpack_4k_u8(mat_get_color(mat, (int32_t)i1), &cr[1], &cg[1], &cb[1]);
                    unpack_4k_u8(mat_get_color(mat, (int32_t)i2), &cr[2], &cg[2], &cb[2]);
                } else if (mat->iColorMode == 2) {
                    unpack_4k_u8(mat_get_color(mat, face), &cr[0], &cg[0], &cb[0]);
                    cr[1] = cr[2] = cr[0]; cg[1] = cg[2] = cg[0]; cb[1] = cb[2] = cb[0];
                }
                int16_t nx = S16_ZERO, ny = S16_ONE, nz = S16_ZERO;
                if (lit) {
                    compute_unit_normal_s16(r->iWindingMode, v0, v1, v2, &nx, &ny, &nz);
                }
                dst[0] = (Gpu3DVert){ v0.x, v0.y, v0.z, nx, ny, nz, 0, cr[0], cg[0], cb[0], 255u, S16_ZERO, fx_v, mat_id, fog_u8, 100u, 0u };
                dst[1] = (Gpu3DVert){ v1.x, v1.y, v1.z, nx, ny, nz, 0, cr[1], cg[1], cb[1], 255u, S16_ZERO, fx_v, mat_id, fog_u8, 100u, 0u };
                dst[2] = (Gpu3DVert){ v2.x, v2.y, v2.z, nx, ny, nz, 0, cr[2], cg[2], cb[2], 255u, S16_ZERO, fx_v, mat_id, fog_u8, 100u, 0u };
                dst += 3;
            }
            break;
        }

        case 0x41:
        case 0x61: {
            int32_t sides = (mode == 0x41) ? 4 : 6;
            int32_t face = 0;
            int bucket = r->iWindingMode;
            if (bucket < 0 || bucket > 2) bucket = 0;

            for (int32_t i = 0; i + sides <= nindices; i += sides, face++) {
                StageVec3 fpts[6];
                uint32_t cols4k[6] = { 0 };
                bool uniform = (mat->iColorMode != 1);
                for (int k = 0; k < sides; k++) fpts[k] = pts[indices[i + k]];
                if (mat->iColorMode == 1) {
                    for (int k = 0; k < sides; k++) cols4k[k] = mat_get_color(mat, (int32_t)indices[i + k]);
                } else if (mat->iColorMode == 2) {
                    int32_t cface = face;
                    if (sides == 6 && hex_double_inc_quirk) face++;
                    uint32_t c = mat_get_color(mat, cface);
                    for (int k = 0; k < sides; k++) cols4k[k] = c;
                }

                if (!is_3d) {
                    float cr[6], cg[6], cb[6];
                    for (int k = 0; k < sides; k++) unpack_4k_f32(cols4k[k], &cr[k], &cg[k], &cb[k]);
                    emit_2d_poly_cmd(r, fpts, sides, cr, cg, cb, uniform);
                    continue;
                }

                int16_t nx = S16_ZERO, ny = S16_ONE, nz = S16_ZERO;
                uint8_t mat_id = 0u;
                if (r->iSaveWorldVerts) {
                    compute_unit_normal_s16(r->iWindingMode, fpts[0], fpts[1], fpts[2], &nx, &ny, &nz);
                    mat_id = 3u;
                } else if (g_cfg.hd_renderer && g_cfg.hd_shaders) {
                    mat_id = (sides == 4) ? 1u : 2u;
                }

                if (sides == 4) {
                    static const int16_t qu[4] = { S16_NEG1, S16_ONE,  S16_ONE, S16_NEG1 };
                    static const int16_t qv[4] = { S16_NEG1, S16_NEG1, S16_ONE, S16_ONE  };
                    Gpu3DVert *v = alloc_mesh3d(bucket, 6u);
                    if (!v) return;
                    Gpu3DVert q[4];
                    for (int k = 0; k < 4; k++) {
                        uint8_t cr, cg, cb;
                        unpack_4k_u8(cols4k[k], &cr, &cg, &cb);
                        q[k] = (Gpu3DVert){ fpts[k].x, fpts[k].y, fpts[k].z,
                                            nx, ny, nz, 0, cr, cg, cb, 255u,
                                            mat_id == 1u ? qu[k] : S16_ZERO,
                                            mat_id == 1u ? qv[k] : S16_ZERO,
                                            mat_id, fog_u8, 100u, 0u };
                    }
                    v[0] = q[0]; v[1] = q[1]; v[2] = q[2];
                    v[3] = q[0]; v[4] = q[2]; v[5] = q[3];
                } else if (mat_id == 2u) {
                    Gpu3DVert *v = alloc_mesh3d(bucket, 18u);
                    if (!v) return;
                    float cx = 0, cy = 0, cz = 0;
                    for (int k = 0; k < 6; k++) { cx += fpts[k].x; cy += fpts[k].y; cz += fpts[k].z; }
                    cx *= (1.0f / 6.0f); cy *= (1.0f / 6.0f); cz *= (1.0f / 6.0f);
                    uint8_t c0r, c0g, c0b;
                    unpack_4k_u8(cols4k[0], &c0r, &c0g, &c0b);
                    Gpu3DVert vc = { cx, cy, cz, nx, ny, nz, 0, c0r, c0g, c0b, 255u,
                                     S16_ZERO, S16_ZERO, 2u, fog_u8, 100u, 0u };
                    Gpu3DVert hv[6];
                    static const int16_t hfv[6] = { S16_NEG060, S16_ZERO, S16_060, S16_060, S16_ZERO, S16_NEG060 };
                    for (int k = 0; k < 6; k++) {
                        uint8_t cr, cg, cb;
                        unpack_4k_u8(cols4k[k], &cr, &cg, &cb);
                        hv[k] = (Gpu3DVert){ fpts[k].x, fpts[k].y, fpts[k].z,
                                             nx, ny, nz, 0, cr, cg, cb, 255u,
                                             S16_ONE, hfv[k], 2u, fog_u8, 100u, 0u };
                    }
                    for (int k = 0; k < 6; k++) {
                        v[k * 3 + 0] = vc;
                        v[k * 3 + 1] = hv[k];
                        v[k * 3 + 2] = hv[(k + 1) % 6];
                    }
                } else {
                    Gpu3DVert *v = alloc_mesh3d(bucket, 12u);
                    if (!v) return;
                    Gpu3DVert hv[6];
                    for (int k = 0; k < 6; k++) {
                        uint8_t cr, cg, cb;
                        unpack_4k_u8(cols4k[k], &cr, &cg, &cb);
                        hv[k] = (Gpu3DVert){ fpts[k].x, fpts[k].y, fpts[k].z,
                                             nx, ny, nz, 0, cr, cg, cb, 255u,
                                             S16_ZERO, S16_ZERO, mat_id, fog_u8, 100u, 0u };
                    }
                    for (int k = 1; k < 5; k++) {
                        v[(k - 1) * 3 + 0] = hv[0];
                        v[(k - 1) * 3 + 1] = hv[k];
                        v[(k - 1) * 3 + 2] = hv[k + 1];
                    }
                }
            }
            break;
        }

        default:
            break;
    }
}

/* ================= Text & Sprite Command Submission ================= */

void gpu3d_submit_text(const CRenderer3D *r, int32_t x, int32_t y,
                       const uint16_t *chars, int32_t len, int32_t color,
                       int32_t box_w, int32_t box_h, int32_t font_id,
                       int32_t align, int32_t scroll) {
    (void)r;
    if (!chars || len <= 0) return;
    if (len > 256) len = 256;

    uint32_t off = g_gpu3d.text_pool_cnt;
    if (off + (uint32_t)len > g_gpu3d.text_pool_cap) {
        if (!grow_buf((void **)&g_gpu3d.text_pool, &g_gpu3d.text_pool_cap,
                      off + (uint32_t)len, sizeof(uint16_t))) {
            return;
        }
    }
    memcpy(&g_gpu3d.text_pool[off], chars, (size_t)len * sizeof(uint16_t));
    g_gpu3d.text_pool_cnt = off + (uint32_t)len;

    Gpu2DCmd *cmd = alloc_cmd2d(INT32_MIN);
    if (!cmd) return;
    cmd->kind = GPU2D_TEXT;
    cmd->u.text.box_x    = x;
    cmd->u.text.box_w    = box_w;
    cmd->u.text.box_y    = y;
    cmd->u.text.box_h    = box_h;
    cmd->u.text.scroll   = scroll;
    cmd->u.text.style    = (int8_t)((font_id == 1) ? 1 : ((font_id == 2) ? 2 : 0));
    cmd->u.text.align    = (int8_t)align;
    cmd->u.text.color4k  = (uint16_t)(color & 0x0FFFu);
    cmd->u.text.char_off = off;
    cmd->u.text.len      = (uint16_t)len;
}

void gpu3d_submit_sprite(const CRenderer3D *r, int32_t x, int32_t y, uint32_t spr_addr,
                         bool has_crop, TFixed crop_fp, int32_t tint,
                         int32_t frame, int32_t alpha) {
    if (!spr_addr) return;
    Gpu2DCmd *cmd = alloc_cmd2d(r->iCurrentZOrder);
    if (!cmd) return;

    uint8_t flags = 0;
    if (has_crop)    flags |= 0x20u;
    if (tint != -1)  flags |= 0x01u;
    if (frame != -1) flags |= 0x02u;
    if (alpha != -1) flags |= 0x10u;

    cmd->kind = GPU2D_SPRITE;
    cmd->u.sprite.cmd_x    = x;
    cmd->u.sprite.cmd_y    = y;
    cmd->u.sprite.crop_fp  = crop_fp;
    cmd->u.sprite.tint_val = (uint16_t)(tint & 0xFFFF);
    cmd->u.sprite.alpha_lv = (uint8_t)(alpha & 0x0F);
    cmd->u.sprite.flags    = flags;
    cmd->u.sprite.req_frm  = frame;
    cmd->u.sprite.spr_addr = spr_addr;
    if (g_interp_subframe && (spr_addr == g_gl_bg_spr_a || spr_addr == g_gl_bg_spr_b)) {
        cmd->u.sprite.subpx_x = g_gl_sprite_subpx_x;
        cmd->u.sprite.subpx_y = g_gl_sprite_subpx_y;
    } else {
        cmd->u.sprite.subpx_x = 0.0f;
        cmd->u.sprite.subpx_y = 0.0f;
    }
}

/* ================= Single-Pass Cached Native Float32 Arena Emitter ================= */

void gpu3d_torus_begin(float span_x, float span_z) {
    g_gpu3d.has_torus_wrap = true;
    g_gpu3d.torus_span_x   = span_x;
    g_gpu3d.torus_span_z   = span_z;
    for (int b = 0; b < 3; b++) {
        g_gpu3d.torus_mesh_start[b] = g_gpu3d.mesh3d_cnt[b];
    }
    g_gpu3d.torus_line_start = g_gpu3d.lines3d_cnt;
}

void gpu3d_torus_end(void) {
    for (int b = 0; b < 3; b++) {
        g_gpu3d.torus_mesh_end[b] = g_gpu3d.mesh3d_cnt[b];
    }
    g_gpu3d.torus_line_end = g_gpu3d.lines3d_cnt;
}

typedef struct Mat3x4f {
    float m[3][4];
} Mat3x4f;

static inline StageVec3 xform_tile_pt(const Mat3x4f *mx, float dz,
                                      float lx, float ly, float lz,
                                      float sx, float sy, float sz) {
    float x = lx * sx, y = ly * sy, z = lz * sz;
    return (StageVec3){
        mx->m[0][0] * x + mx->m[0][1] * y + mx->m[0][2] * z + mx->m[0][3],
        mx->m[1][0] * x + mx->m[1][1] * y + mx->m[1][2] * z + mx->m[1][3],
        mx->m[2][0] * x + mx->m[2][1] * y + mx->m[2][2] * z + mx->m[2][3] + dz
    };
}

static void build_col_matrix_f32(const CArena *a, TFixed world_x, Mat3x4f *out) {
    int32_t xi = world_x >> 12;
    int32_t shape = a->iArenaShape;
    bool is_int = (world_x == (xi << 12));

    if (shape != 9 && (uint32_t)(shape - 1) > 1u && is_int) {
        const TMatrix4x4 *mats = GUEST_PTR(const TMatrix4x4, a->iCurveMatrices);
        const TMatrix4x4 *m = &mats[xi + 1];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 4; c++)
                out->m[r][c] = (float)m->m[r][c] * INV_4096;
        return;
    }

    if (shape == 4 || shape == 6 || shape == 7 || shape == 8) {
        const TMatrix4x4 *mats = GUEST_PTR(const TMatrix4x4, a->iCurveMatrices);
        const TMatrix4x4 *m0 = &mats[xi + 1];
        const TMatrix4x4 *m1 = &mats[xi + 2];
        float frac = (float)(world_x - (xi << 12)) * INV_4096;
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 4; c++) {
                float a0 = (float)m0->m[r][c] * INV_4096;
                float a1 = (float)m1->m[r][c] * INV_4096;
                out->m[r][c] = a0 + (a1 - a0) * frac;
            }
        }
        return;
    }

    memset(out, 0, sizeof(*out));
    out->m[0][0] = 1.0f;
    out->m[1][1] = 1.0f;
    out->m[2][2] = 1.0f;

    TFixed tx_fp;
    if (shape == 2 || (shape == 9 && a->iCenterPos.x != (a->iHalfWidth << 12))) {
        TFixed dx = world_x - a->iCenterPos.x;
        TFixed half_w = (a->iWidth / 2) << 12;
        if (dx < -half_w) dx += (a->iWidth << 12);
        if (dx >  half_w) dx -= (a->iWidth << 12);
        tx_fp = dx << 1;
    } else {
        tx_fp = (world_x - (a->iHalfWidth << 12)) << 1;
    }
    out->m[0][3] = (float)tx_fp * INV_4096;
}

static float compute_row_dz_f32(const CArena *a, TFixed world_z) {
    TFixed z_span = a->iHeight << 12;
    if (a->iGridType == 3) {
        z_span = (TFixed)(((int64_t)z_span * 0x0DDB) >> 12);
    }
    TFixed dz;
    if (a->iArenaShape == 2 || a->iArenaShape == 8) {
        dz = world_z - (a->iCenterPos.z + 0x800);
        TFixed half_z = z_span >> 1;
        if (dz < -half_z) dz += z_span;
        if (dz >  half_z) dz -= z_span;
        dz <<= 1;
    } else if (a->iArenaShape == 9 && a->iCenterPos.z != (a->iHalfHeight << 12)) {
        dz = world_z - a->iCenterPos.z;
        TFixed half_z = z_span >> 1;
        if (dz < -half_z) dz += z_span;
        if (dz >  half_z) dz -= z_span;
        dz <<= 1;
    } else {
        dz = (world_z - (a->iHalfHeight << 12)) << 1;
    }
    return (float)dz * INV_4096;
}

static inline void push_arena_wall_tri(int bucket, StageVec3 p0, int16_t v0,
                                       StageVec3 p1, int16_t v1, StageVec3 p2, int16_t v2,
                                       uint32_t col4k, uint8_t mat_id) {
    Gpu3DVert *dst = alloc_arena_mesh(bucket, 3u);
    if (!dst) return;
    uint8_t r, g, b;
    unpack_4k_u8(col4k, &r, &g, &b);
    dst[0] = (Gpu3DVert){ p0.x, p0.y, p0.z, 0, S16_ONE, 0, 0, r, g, b, 255u, S16_ZERO, v0, mat_id, 0u, 100u, 0u };
    dst[1] = (Gpu3DVert){ p1.x, p1.y, p1.z, 0, S16_ONE, 0, 0, r, g, b, 255u, S16_ZERO, v1, mat_id, 0u, 100u, 0u };
    dst[2] = (Gpu3DVert){ p2.x, p2.y, p2.z, 0, S16_ONE, 0, 0, r, g, b, 255u, S16_ZERO, v2, mat_id, 0u, 100u, 0u };
}

static bool try_reuse_arena_cache(const CArena *a, bool torus_wrap,
                                  uint32_t *out_vis_pickups, int32_t *out_num_vis_pickups) {
    /* Only reuse cached VRAM arena on interpolated sub-frames within the same authoritative tick */
    if (!g_interp_subframe || !s_arena_cache.valid) return false;
    if (s_arena_cache.arena_ptr  != a ||
        s_arena_cache.tick_gen   != g_gpu3d.arena_tick_gen ||
        s_arena_cache.w          != a->iWidth ||
        s_arena_cache.h          != a->iHeight ||
        s_arena_cache.grid_type  != a->iGridType ||
        s_arena_cache.shape      != a->iArenaShape ||
        s_arena_cache.side       != a->iCurrentSide ||
        s_arena_cache.wall_style != a->iWallStyle ||
        s_arena_cache.wireframe  != a->iWireframe ||
        s_arena_cache.morphing   != a->iMorphing ||
        s_arena_cache.morph_param != a->iMorphParam ||
        s_arena_cache.hd_renderer != g_cfg.hd_renderer ||
        s_arena_cache.hd_shaders  != g_cfg.hd_shaders ||
        s_arena_cache.hd_fog      != g_cfg.hd_fog ||
        s_arena_cache.torus_wrap  != torus_wrap) {
        return false;
    }
    if (s_arena_cache.has_pulsing_tiles && s_arena_cache.pulse_val != a->iPulseVal) {
        return false;
    }
    if (g_cfg.ctrl_low_latency && !s_arena_cache.low_latency_sub) {
        return false;
    }

    float shift_x = 0.0f, shift_z = 0.0f;
    if (a->iArenaShape == 2 && torus_wrap) {
        TFixed dx = a->iCenterPos.x - s_arena_cache.anchor_cx;
        TFixed half_w = (a->iWidth / 2) << 12;
        if (dx < -half_w) dx += (a->iWidth << 12);
        if (dx >  half_w) dx -= (a->iWidth << 12);

        TFixed z_span = a->iHeight << 12;
        if (a->iGridType == 3) z_span = (TFixed)(((int64_t)z_span * 0x0DDB) >> 12);
        TFixed dz = a->iCenterPos.z - s_arena_cache.anchor_cz;
        TFixed half_z = z_span >> 1;
        if (dz < -half_z) dz += z_span;
        if (dz >  half_z) dz -= z_span;

        shift_x = -(float)(dx << 1) * INV_4096;
        shift_z = -(float)(dz << 1) * INV_4096;
        if (fabsf(shift_x) > 2.5f || fabsf(shift_z) > 2.5f) {
            return false;
        }
    } else if (a->iArenaShape == 2 || a->iArenaShape == 8 || a->iArenaShape == 9) {
        if (a->iCenterPos.x != s_arena_cache.anchor_cx ||
            a->iCenterPos.z != s_arena_cache.anchor_cz) {
            return false;
        }
    }

    g_gpu3d.arena_active  = true;
    g_gpu3d.arena_shift_x = shift_x;
    g_gpu3d.arena_shift_z = shift_z;
    if (g_gpu3d.arena_mesh_cnt[0] || g_gpu3d.arena_mesh_cnt[1] ||
        g_gpu3d.arena_mesh_cnt[2] || g_gpu3d.arena_lines_cnt) {
        g_gpu3d.has_3d = true;
    }
    if (out_vis_pickups && out_num_vis_pickups) {
        int32_t n = s_arena_cache.num_vis_pickups;
        if (n > 0) memcpy(out_vis_pickups, s_arena_cache.vis_pickups, (size_t)n * sizeof(uint32_t));
        *out_num_vis_pickups = n;
    }
    return true;
}

void gpu3d_emit_arena(const CArena *a, const CRenderer3D *r, bool torus_wrap,
                      uint32_t *out_vis_pickups, int32_t *out_num_vis_pickups) {
    if (out_num_vis_pickups) *out_num_vis_pickups = 0;
    if (!a || !a->iDrawTiles || a->iWidth <= 0 || a->iHeight <= 0 || !a->iTileFlags) return;
    (void)r;

    if (try_reuse_arena_cache(a, torus_wrap, out_vis_pickups, out_num_vis_pickups)) {
        return;
    }

    int32_t W = a->iWidth;
    int32_t H = a->iHeight;
    if (W > 256 || H > 256) return;

    g_gpu3d.arena_mesh_cnt[0] = 0;
    g_gpu3d.arena_mesh_cnt[1] = 0;
    g_gpu3d.arena_mesh_cnt[2] = 0;
    g_gpu3d.arena_lines_cnt   = 0;

    bool is_hex   = (a->iGridType == 3);
    bool filled   = (a->iWireframe == 0);
    bool hd_sh    = (g_cfg.hd_renderer && g_cfg.hd_shaders);
    float wall_ys = (a->iCurrentSide == 0) ? -0.5f : 0.5f;
    int wall_bkt  = (a->iCurrentSide == 1) ? 2 : 1;
    uint8_t wall_mat = hd_sh ? 4u : 0u;

    const uint32_t *flags_arr = GUEST_PTR(const uint32_t, a->iTileFlags);
    const uint32_t *color_arr = GUEST_PTR(const uint32_t, a->iTileColors);
    int32_t plane_stride = W * H;

    const uint32_t *cur_flags, *other_flags, *cur_colors, *pal;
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

    Mat3x4f col_even[256];
    Mat3x4f col_odd[256];
    float   row_dz[256];
    for (int32_t gx = 0; gx < W; gx++) {
        build_col_matrix_f32(a, gx << 12, &col_even[gx]);
        if (is_hex) {
            build_col_matrix_f32(a, (gx << 12) + 0x800, &col_odd[gx]);
        }
    }
    for (int32_t gz = 0; gz < H; gz++) {
        TFixed wz = gz << 12;
        if (is_hex) wz = (TFixed)(((int64_t)wz * 0x0DDB) >> 12);
        row_dz[gz] = compute_row_dz_f32(a, wz);
    }

    float pulse_sc = (float)((a->iPulseVal + 0x800) >> 1) * INV_4096;
    const float H_Z = (float)0x093C * INV_4096;
    const float L_Z = (float)0x1279 * INV_4096;
    int32_t n_vis = 0;
    bool has_pulsing = false;

    uint32_t est_floor_verts = (uint32_t)(W * H) * (is_hex ? (hd_sh ? 18u : 12u) : 6u);
    if (filled && est_floor_verts > g_gpu3d.arena_mesh_cap[0]) {
        grow_buf((void **)&g_gpu3d.arena_mesh[0], &g_gpu3d.arena_mesh_cap[0],
                 est_floor_verts, sizeof(Gpu3DVert));
    }

    bool flat_fast = (a->iArenaShape == 1 || a->iArenaShape == 2 || a->iArenaShape == 3 || a->iArenaShape == 9);

    for (int32_t gz = 0; gz < H; gz++) {
        float dz = row_dz[gz];
        const Mat3x4f *col_mats = (is_hex && (gz & 1)) ? col_odd : col_even;
        int32_t row_off = gz * W;

        for (int32_t gx = 0; gx < W; gx++) {
            int32_t tidx = row_off + gx;
            uint32_t cflags = cur_flags[tidx];
            if (cflags & 0x400000u) continue;

            uint32_t oflags = other_flags[tidx];
            if ((cflags & 0x10000u) && n_vis < 512) s_arena_cache.vis_pickups[n_vis++] = cflags & 0x7FFu;
            if ((oflags & 0x10000u) && n_vis < 512) s_arena_cache.vis_pickups[n_vis++] = oflags & 0x7FFu;

            const Mat3x4f *mx = &col_mats[gx];

            if (a->iWallStyle == 3 && (cflags & 0x20000u)) {
                if (is_hex) {
                    static const float hx[6] = { -1.0f, -1.0f,  0.0f, 0.0f,  1.0f, 1.0f };
                    const float hz[6]        = { -H_Z,   H_Z,  -L_Z,  L_Z,  -H_Z,  H_Z  };
                    StageVec3 base[6];
                    for (int k = 0; k < 6; k++) {
                        base[k] = xform_tile_pt(mx, dz, hx[k], 0.0f, hz[k], 1.0f, wall_ys, 1.0f);
                    }
                    if (cflags & 0x100u) {
                        StageVec3 apex = xform_tile_pt(mx, dz, 0.0f, 2.0f, 0.0f, 1.0f, wall_ys, 1.0f);
                        push_arena_wall_tri(wall_bkt, base[0], S16_005, base[1], S16_005, apex, S16_ONE, pal[17], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[1], S16_005, base[3], S16_005, apex, S16_ONE, pal[16], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[3], S16_005, base[5], S16_005, apex, S16_ONE, pal[15], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[5], S16_005, base[4], S16_005, apex, S16_ONE, pal[20], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[4], S16_005, base[2], S16_005, apex, S16_ONE, pal[19], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[2], S16_005, base[0], S16_005, apex, S16_ONE, pal[18], wall_mat);
                    } else {
                        StageVec3 top[6];
                        for (int k = 0; k < 6; k++) {
                            top[k] = xform_tile_pt(mx, dz, hx[k], 2.0f, hz[k], 1.0f, wall_ys, 1.0f);
                        }
                        if (cflags & 0x02u) {
                            push_arena_wall_tri(wall_bkt, base[0], S16_005, base[1], S16_005, top[0], S16_ONE, pal[11], wall_mat);
                            push_arena_wall_tri(wall_bkt, top[0],  S16_ONE, base[1], S16_005, top[1], S16_ONE, pal[11], wall_mat);
                        }
                        if (cflags & 0x10u) {
                            push_arena_wall_tri(wall_bkt, base[1], S16_005, base[3], S16_005, top[1], S16_ONE, pal[10], wall_mat);
                            push_arena_wall_tri(wall_bkt, top[3],  S16_ONE, top[1],  S16_ONE, base[3], S16_005, pal[10], wall_mat);
                        }
                        if (cflags & 0x04u) {
                            push_arena_wall_tri(wall_bkt, base[3], S16_005, top[5],  S16_ONE, top[3], S16_ONE, pal[9], wall_mat);
                            push_arena_wall_tri(wall_bkt, base[3], S16_005, base[5], S16_005, top[5], S16_ONE, pal[9], wall_mat);
                        }
                        if (cflags & 0x01u) {
                            push_arena_wall_tri(wall_bkt, base[5], S16_005, top[4],  S16_ONE, top[5], S16_ONE, pal[14], wall_mat);
                            push_arena_wall_tri(wall_bkt, top[4],  S16_ONE, base[5], S16_005, base[4], S16_005, pal[14], wall_mat);
                        }
                        if (cflags & 0x08u) {
                            push_arena_wall_tri(wall_bkt, top[4],  S16_ONE, base[2], S16_005, top[2], S16_ONE, pal[13], wall_mat);
                            push_arena_wall_tri(wall_bkt, top[4],  S16_ONE, base[4], S16_005, base[2], S16_005, pal[13], wall_mat);
                        }
                        if (cflags & 0x20u) {
                            push_arena_wall_tri(wall_bkt, base[0], S16_005, top[2],  S16_ONE, base[2], S16_005, pal[12], wall_mat);
                            push_arena_wall_tri(wall_bkt, base[0], S16_005, top[0],  S16_ONE, top[2], S16_ONE, pal[12], wall_mat);
                        }
                        push_arena_wall_tri(wall_bkt, top[2], S16_085, top[0], S16_085, top[1], S16_085, pal[0], wall_mat);
                        push_arena_wall_tri(wall_bkt, top[2], S16_085, top[1], S16_085, top[3], S16_085, pal[0], wall_mat);
                        push_arena_wall_tri(wall_bkt, top[2], S16_085, top[3], S16_085, top[4], S16_085, pal[0], wall_mat);
                        push_arena_wall_tri(wall_bkt, top[3], S16_085, top[5], S16_085, top[4], S16_085, pal[0], wall_mat);
                    }
                } else {
                    static const float sx[4] = { -1.0f,  1.0f,  1.0f, -1.0f };
                    static const float sz[4] = { -1.0f, -1.0f,  1.0f,  1.0f };
                    StageVec3 base[4];
                    for (int k = 0; k < 4; k++) {
                        base[k] = xform_tile_pt(mx, dz, sx[k], 0.0f, sz[k], 1.0f, wall_ys, 1.0f);
                    }
                    if (cflags & 0x100u) {
                        StageVec3 apex = xform_tile_pt(mx, dz, 0.0f, 2.0f, 0.0f, 1.0f, wall_ys, 1.0f);
                        push_arena_wall_tri(wall_bkt, base[0], S16_005, apex, S16_ONE, base[1], S16_005, pal[7], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[1], S16_005, apex, S16_ONE, base[2], S16_005, pal[8], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[2], S16_005, apex, S16_ONE, base[3], S16_005, pal[5], wall_mat);
                        push_arena_wall_tri(wall_bkt, base[3], S16_005, apex, S16_ONE, base[0], S16_005, pal[6], wall_mat);
                    } else {
                        StageVec3 top[4];
                        for (int k = 0; k < 4; k++) {
                            top[k] = xform_tile_pt(mx, dz, sx[k], 2.0f, sz[k], 1.0f, wall_ys, 1.0f);
                        }
                        if (cflags & 0x08u) {
                            push_arena_wall_tri(wall_bkt, base[0], S16_005, top[1],  S16_ONE, base[1], S16_005, pal[3], wall_mat);
                            push_arena_wall_tri(wall_bkt, base[0], S16_005, top[0],  S16_ONE, top[1],  S16_ONE, pal[3], wall_mat);
                        }
                        if (cflags & 0x01u) {
                            push_arena_wall_tri(wall_bkt, base[1], S16_005, top[1],  S16_ONE, base[2], S16_005, pal[4], wall_mat);
                            push_arena_wall_tri(wall_bkt, base[2], S16_005, top[1],  S16_ONE, top[2],  S16_ONE, pal[4], wall_mat);
                        }
                        if (cflags & 0x04u) {
                            push_arena_wall_tri(wall_bkt, base[2], S16_005, top[2],  S16_ONE, top[3],  S16_ONE, pal[1], wall_mat);
                            push_arena_wall_tri(wall_bkt, base[2], S16_005, top[3],  S16_ONE, base[3], S16_005, pal[1], wall_mat);
                        }
                        if (cflags & 0x02u) {
                            push_arena_wall_tri(wall_bkt, base[3], S16_005, top[3],  S16_ONE, top[0],  S16_ONE, pal[2], wall_mat);
                            push_arena_wall_tri(wall_bkt, base[3], S16_005, top[0],  S16_ONE, base[0], S16_005, pal[2], wall_mat);
                        }
                        push_arena_wall_tri(wall_bkt, top[0], S16_085, top[3], S16_085, top[2], S16_085, pal[0], wall_mat);
                        push_arena_wall_tri(wall_bkt, top[0], S16_085, top[2], S16_085, top[1], S16_085, pal[0], wall_mat);
                    }
                }
                continue;
            }

            /* Floor or Glow Tile */
            uint32_t col4k = filled ? cur_colors[tidx] : 0x0888u;
            uint32_t snake_bits = cflags & 0x0F000000u;
            if (g_interp_subframe && snake_bits) {
                snake_bits &= ~interp_suppressed_tile_bits(a->iCurrentSide, gx << 12, gz << 12);
            }

            float tile_sc;
            uint8_t fog_u8, hi_enc;
            if (cflags & 0xC0000u) {
                has_pulsing = true;
                tile_sc = pulse_sc;
                fog_u8  = 1u;
                hi_enc  = 100u;
                col4k   = (cflags & 0x80000u) ? a->iPulseRed : a->iPulseGreen;
            } else if (cflags & 0x300000u) {
                tile_sc = snake_bits ? 1.0f : 0.75f;
                fog_u8  = 1u;
                hi_enc  = snake_bits ? 200u : 100u;
            } else {
                tile_sc = snake_bits ? 0.70f : 0.75f;
                fog_u8  = 0u;
                hi_enc  = snake_bits ? 150u : 100u;
            }

            if (is_hex) {
                StageVec3 v[6];
                if (flat_fast) {
                    float tx = mx->m[0][3];
                    float hs = H_Z * tile_sc;
                    float ls = L_Z * tile_sc;
                    v[0] = (StageVec3){ tx - tile_sc, 0.0f, dz - hs };
                    v[1] = (StageVec3){ tx - tile_sc, 0.0f, dz + hs };
                    v[2] = (StageVec3){ tx,           0.0f, dz + ls };
                    v[3] = (StageVec3){ tx + tile_sc, 0.0f, dz + hs };
                    v[4] = (StageVec3){ tx + tile_sc, 0.0f, dz - hs };
                    v[5] = (StageVec3){ tx,           0.0f, dz - ls };
                } else {
                    v[0] = xform_tile_pt(mx, dz, -1.0f, 0.0f, -H_Z, tile_sc, tile_sc, tile_sc);
                    v[1] = xform_tile_pt(mx, dz, -1.0f, 0.0f,  H_Z, tile_sc, tile_sc, tile_sc);
                    v[2] = xform_tile_pt(mx, dz,  0.0f, 0.0f,  L_Z, tile_sc, tile_sc, tile_sc);
                    v[3] = xform_tile_pt(mx, dz,  1.0f, 0.0f,  H_Z, tile_sc, tile_sc, tile_sc);
                    v[4] = xform_tile_pt(mx, dz,  1.0f, 0.0f, -H_Z, tile_sc, tile_sc, tile_sc);
                    v[5] = xform_tile_pt(mx, dz,  0.0f, 0.0f, -L_Z, tile_sc, tile_sc, tile_sc);
                }

                if (!filled) {
                    float cr, cg, cb;
                    unpack_4k_f32(col4k, &cr, &cg, &cb);
                    for (int k = 0; k < 6; k++) {
                        int nk = (k == 5) ? 0 : (k + 1);
                        emit_arena_line3d(v[k], v[nk], cr, cg, cb, 0.90f, 0.015f, (float)fog_u8);
                    }
                } else if (hd_sh) {
                    Gpu3DVert *dst = alloc_arena_mesh(0, 18u);
                    if (!dst) return;
                    uint8_t cr, cg, cb;
                    unpack_4k_u8(col4k, &cr, &cg, &cb);
                    Gpu3DVert cvert = { mx->m[0][3], mx->m[1][3], mx->m[2][3] + dz,
                                        0, S16_ONE, 0, 0, cr, cg, cb, 255u,
                                        S16_ZERO, S16_ZERO, 2u, fog_u8, hi_enc, 0u };
                    static const int16_t hfv[6] = { S16_NEG060, S16_ZERO, S16_060, S16_060, S16_ZERO, S16_NEG060 };
                    Gpu3DVert pvert[6];
                    for (int k = 0; k < 6; k++) {
                        pvert[k] = (Gpu3DVert){ v[k].x, v[k].y, v[k].z,
                                                0, S16_ONE, 0, 0, cr, cg, cb, 255u,
                                                S16_ONE, hfv[k], 2u, fog_u8, hi_enc, 0u };
                    }
                    for (int k = 0; k < 6; k++) {
                        dst[k * 3 + 0] = cvert;
                        dst[k * 3 + 1] = pvert[k];
                        dst[k * 3 + 2] = pvert[(k == 5) ? 0 : (k + 1)];
                    }
                } else {
                    Gpu3DVert *dst = alloc_arena_mesh(0, 12u);
                    if (!dst) return;
                    uint8_t cr, cg, cb;
                    unpack_4k_u8(col4k, &cr, &cg, &cb);
                    Gpu3DVert pvert[6];
                    for (int k = 0; k < 6; k++) {
                        pvert[k] = (Gpu3DVert){ v[k].x, v[k].y, v[k].z,
                                                0, S16_ONE, 0, 0, cr, cg, cb, 255u,
                                                S16_ZERO, S16_ZERO, 0u, fog_u8, hi_enc, 0u };
                    }
                    for (int k = 1; k < 5; k++) {
                        dst[(k - 1) * 3 + 0] = pvert[0];
                        dst[(k - 1) * 3 + 1] = pvert[k];
                        dst[(k - 1) * 3 + 2] = pvert[k + 1];
                    }
                }
            } else {
                StageVec3 v[4];
                if (flat_fast) {
                    float tx = mx->m[0][3];
                    v[0] = (StageVec3){ tx + tile_sc, 0.0f, dz + tile_sc };
                    v[1] = (StageVec3){ tx + tile_sc, 0.0f, dz - tile_sc };
                    v[2] = (StageVec3){ tx - tile_sc, 0.0f, dz - tile_sc };
                    v[3] = (StageVec3){ tx - tile_sc, 0.0f, dz + tile_sc };
                } else {
                    v[0] = xform_tile_pt(mx, dz,  1.0f, 0.0f,  1.0f, tile_sc, tile_sc, tile_sc);
                    v[1] = xform_tile_pt(mx, dz,  1.0f, 0.0f, -1.0f, tile_sc, tile_sc, tile_sc);
                    v[2] = xform_tile_pt(mx, dz, -1.0f, 0.0f, -1.0f, tile_sc, tile_sc, tile_sc);
                    v[3] = xform_tile_pt(mx, dz, -1.0f, 0.0f,  1.0f, tile_sc, tile_sc, tile_sc);
                }

                if (!filled) {
                    float cr, cg, cb;
                    unpack_4k_f32(col4k, &cr, &cg, &cb);
                    emit_arena_line3d(v[0], v[1], cr, cg, cb, 0.90f, 0.015f, (float)fog_u8);
                    emit_arena_line3d(v[1], v[2], cr, cg, cb, 0.90f, 0.015f, (float)fog_u8);
                    emit_arena_line3d(v[2], v[3], cr, cg, cb, 0.90f, 0.015f, (float)fog_u8);
                    emit_arena_line3d(v[3], v[0], cr, cg, cb, 0.90f, 0.015f, (float)fog_u8);
                } else {
                    Gpu3DVert *dst = alloc_arena_mesh(0, 6u);
                    if (!dst) return;
                    uint8_t cr, cg, cb;
                    unpack_4k_u8(col4k, &cr, &cg, &cb);
                    uint8_t mid = hd_sh ? 1u : 0u;
                    Gpu3DVert q0 = { v[0].x, v[0].y, v[0].z, 0, S16_ONE, 0, 0, cr, cg, cb, 255u, S16_NEG1, S16_NEG1, mid, fog_u8, hi_enc, 0u };
                    Gpu3DVert q1 = { v[1].x, v[1].y, v[1].z, 0, S16_ONE, 0, 0, cr, cg, cb, 255u, S16_ONE,  S16_NEG1, mid, fog_u8, hi_enc, 0u };
                    Gpu3DVert q2 = { v[2].x, v[2].y, v[2].z, 0, S16_ONE, 0, 0, cr, cg, cb, 255u, S16_ONE,  S16_ONE,  mid, fog_u8, hi_enc, 0u };
                    Gpu3DVert q3 = { v[3].x, v[3].y, v[3].z, 0, S16_ONE, 0, 0, cr, cg, cb, 255u, S16_NEG1, S16_ONE,  mid, fog_u8, hi_enc, 0u };
                    dst[0] = q0; dst[1] = q1; dst[2] = q2;
                    dst[3] = q0; dst[4] = q2; dst[5] = q3;
                }
            }
        }
    }

    s_arena_cache.valid             = true;
    s_arena_cache.arena_ptr         = a;
    s_arena_cache.tick_gen          = g_gpu3d.arena_tick_gen;
    s_arena_cache.w                 = W;
    s_arena_cache.h                 = H;
    s_arena_cache.grid_type         = a->iGridType;
    s_arena_cache.shape             = a->iArenaShape;
    s_arena_cache.side              = a->iCurrentSide;
    s_arena_cache.wall_style        = a->iWallStyle;
    s_arena_cache.wireframe         = a->iWireframe;
    s_arena_cache.morphing          = a->iMorphing;
    s_arena_cache.morph_param       = a->iMorphParam;
    s_arena_cache.pulse_val         = a->iPulseVal;
    s_arena_cache.has_pulsing_tiles = has_pulsing;
    s_arena_cache.anchor_cx         = a->iCenterPos.x;
    s_arena_cache.anchor_cz         = a->iCenterPos.z;
    s_arena_cache.hd_renderer       = g_cfg.hd_renderer;
    s_arena_cache.hd_shaders        = g_cfg.hd_shaders;
    s_arena_cache.hd_fog            = g_cfg.hd_fog;
    s_arena_cache.torus_wrap        = torus_wrap;
    s_arena_cache.low_latency_sub   = g_interp_subframe && g_cfg.ctrl_low_latency;
    s_arena_cache.num_vis_pickups   = n_vis;

    g_gpu3d.arena_active  = true;
    g_gpu3d.arena_shift_x = 0.0f;
    g_gpu3d.arena_shift_z = 0.0f;
    g_gpu3d.arena_version++;
    if (g_gpu3d.arena_mesh_cnt[0] || g_gpu3d.arena_mesh_cnt[1] ||
        g_gpu3d.arena_mesh_cnt[2] || g_gpu3d.arena_lines_cnt) {
        g_gpu3d.has_3d = true;
    }

    if (out_vis_pickups && out_num_vis_pickups) {
        if (n_vis > 0) memcpy(out_vis_pickups, s_arena_cache.vis_pickups, (size_t)n_vis * sizeof(uint32_t));
        *out_num_vis_pickups = n_vis;
    }
}
