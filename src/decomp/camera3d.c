/* Clean-room decompilation of Snakes (6r45_1.app) CRenderer3D Core, Camera, Frustum & Submission
 * Covers: 0x1002C398..0x1002D510, 0x100377C4..0x10038E58 (33 functions)
 */
#include "camera3d.h"
#include "math3d.h"
#include "../runtime/hooks.h"
#include "../renderer/gl_renderer.h"
#include <string.h>

static void mat4_set_identity(TMatrix4x4 *m) {
    memset(m, 0, sizeof(*m));
    m->m[0][0] = FX_ONE;
    m->m[1][1] = FX_ONE;
    m->m[2][2] = FX_ONE;
    m->m[3][3] = FX_ONE;
}

/* ================= Initialization, LUTs & Viewport ================= */

/* sub_1002C704 */
void rend_set_light_profile_a(CRenderer3D *r) {
    r->iLightCoef[0] = 0x0AAF; /* 0.6677 */
    r->iLightCoef[1] = 0x0669; /* 0.4006 */
    r->iLightCoef[2] = 0x0446; /* 0.2671 */
    r->iLightCoef[3] = 0x0106; /* 0.0640 */
}

/* sub_1002C738 */
void rend_set_light_profile_b(CRenderer3D *r) {
    r->iLightCoef[0] = 0x0FBB; /* 0.9832 */
    r->iLightCoef[1] = 0x0A77; /* 0.6541 */
    r->iLightCoef[2] = 0x0655; /* 0.3958 */
    r->iLightCoef[3] = 0x0711; /* 0.4417 */
}

/* sub_1002C76C: Allocate and populate 64K EColor4K black-fade and white-fade LUTs */
void rend_build_fade_luts_l(CRenderer3D *r) {
    r->iFadeBlackLut = guest_alloc(0x20000u);
    r->iFadeWhiteLut = guest_alloc(0x20000u);
    uint16_t *black_lut = GUEST_PTR(uint16_t, r->iFadeBlackLut);
    uint16_t *white_lut = GUEST_PTR(uint16_t, r->iFadeWhiteLut);

    for (int32_t i = 0; i < 0x10000; i++) {
        int32_t level = (i >> 12) & 0xF;
        TFixed scale = (level << 12) / 15; /* Q20.12 exact integer div */

        int32_t cr = (i >> 8) & 0xF;
        int32_t cg = (i >> 4) & 0xF;
        int32_t cb =  i       & 0xF;

        /* White fade: saturating addition of (level, level, level) */
        int32_t wr = cr + level; if (wr & 0x10) wr = 0xF;
        int32_t wg = cg + level; if (wg & 0x10) wg = 0xF;
        int32_t wb = cb + level; if (wb & 0x10) wb = 0xF;
        white_lut[i] = (uint16_t)((wr << 8) | (wg << 4) | wb);

        /* Black fade / lighting: multiply each channel by scale (level/15) */
        TFixed br_fp = fx_mul(cr << 12, scale); if ((br_fp >> 12) > 0xF) br_fp = 0xF000;
        TFixed bg_fp = fx_mul(cg << 12, scale); if ((bg_fp >> 12) > 0xF) bg_fp = 0xF000;
        TFixed bb_fp = fx_mul(cb << 12, scale); if ((bb_fp >> 12) > 0xF) bb_fp = 0xF000;
        int32_t br = (br_fp >> 12) & 0xF;
        int32_t bg = (bg_fp >> 12) & 0xF;
        int32_t bb = (bb_fp >> 12) & 0xF;
        black_lut[i] = (uint16_t)((br << 8) | (bg << 4) | bb);
    }
}

/* sub_1002C918 */
void rend_free_fade_luts(CRenderer3D *r) {
    if (r->iFadeBlackLut) { guest_free(r->iFadeBlackLut); r->iFadeBlackLut = 0; }
    if (r->iFadeWhiteLut) { guest_free(r->iFadeWhiteLut); r->iFadeWhiteLut = 0; }
}

/* sub_1002C398: CRenderer3D::ConstructL() */
void rend_construct_l(CRenderer3D *r) {
    rend_build_fade_luts_l(r);
    mat4_set_identity(&r->iProjMatrix);
    mat4_set_identity(&r->iViewMatrix);

    r->iCamTiltX = 0; r->iCamTiltY = 0; r->iCamTiltZ = 0; r->iCamTiltW = FX_ONE;
    r->iCamOffsetX = 0; r->iCamOffsetY = 0; r->iCamOffsetZ = 0; r->iCamOffsetW = FX_ONE;
    r->iCamShakeRotX = 0; r->iCamShakeRotY = 0; r->iCamShakeRotZ = 0; r->iCamShakeRotW = FX_ONE;

    /* Perspective projection setup: focal distance d = 4.1 (0x4199) */
    TFixed focal = 0x4199;
    r->iFocalDist = focal;
    r->iProjMatrix.m[3][2] = fx_div(FX_ONE, focal); /* +0xFC */
    r->iProjMatrix.m[2][2] = 0;                     /* +0xEC */
    r->iProjMatrix.m[1][1] = -FX_ONE;               /* +0xD8 (flip Y for screen coords) */
    r->iCamFollowDistZ = focal;

    /* Allocate GCC new[] arrays with 4-byte count cookies so ~CRenderer3D frees cleanly */
    uint32_t raw_sv = guest_alloc(0x10004u);
    if (raw_sv) {
        mem_w32(raw_sv, 4096u);
        r->iScreenVerts = raw_sv + 4u;
        TVector4 *sv = GUEST_PTR(TVector4, r->iScreenVerts);
        for (int i = 0; i < 4096; i++) { sv[i].x = 0; sv[i].y = 0; sv[i].z = 0; sv[i].w = FX_ONE; }
    } else {
        r->iScreenVerts = 0;
    }

    uint32_t raw_wv = guest_alloc(0x10004u);
    if (raw_wv) {
        mem_w32(raw_wv, 4096u);
        r->iWorldVerts = raw_wv + 4u;
        TVector4 *wv = GUEST_PTR(TVector4, r->iWorldVerts);
        for (int i = 0; i < 4096; i++) { wv[i].x = 0; wv[i].y = 0; wv[i].z = 0; wv[i].w = FX_ONE; }
    } else {
        r->iWorldVerts = 0;
    }

    r->iClipCodes = guest_alloc(0x4000u);

    uint32_t raw_dv = guest_alloc(0x2084u);
    if (raw_dv) {
        mem_w32(raw_dv, 416u);
        r->iDrawVerts = raw_dv + 4u;
        uint8_t *dv = mem_ptr(r->iDrawVerts);
        for (int i = 0; i < 416; i++) {
            memset(dv + i * 20, 0, 12);
        }
    } else {
        r->iDrawVerts = 0;
    }

    r->iField28C = 0;
    r->iCurrentZOrder = -1;
    r->iOwnedObj280 = 0;
    r->iOwnedObj284 = 0;
    r->iDlBase = guest_alloc(REND_DL_CAP_BYTES);
    r->iSortListBase = guest_alloc(REND_SORT_ALLOC_BYTES);
    if (r->iDlBase) {
        mem_w32(r->iDlBase, 0x7000001Au); /* END_OF_LIST sentinel */
    }

    r->iWindingMode = 1;
    r->iClipMode = 1;
    r->iSaveWorldVerts = 0;
    r->iLightDir.x = 0; r->iLightDir.y = FX_ONE; r->iLightDir.z = 0; r->iLightDir.w = FX_ONE;
    r->iLightIntensity = FX_ONE;
    r->iFogEnabled = 0;
    r->iZBias = 0;
    r->iZBuffer = 0;
    r->iVertsTransformed = 0;
    r->iField24C = 1;
    r->iField224 = 0;
    r->iField298 = 0;
    r->iField29A = 0;
    r->iField1D4 = 0;
    r->iClearMode = 1;
    r->iBgCallback = 0;
    r->iField2AC = 1;
    r->iFadeMode = 0;
    r->iFadeStep = 0;
    rend_set_light_profile_a(r);
}

/* sub_1002CAE0: CRenderer3D::SetViewport(const TRect&) */
void rend_set_viewport(CRenderer3D *r, int32_t width, int32_t height) {
    r->iWidth = width;
    r->iHeight = height;
    r->iClipMinX = 0;
    r->iClipMinY = 0;
    r->iClipMaxX = (width - 1) << 12;
    r->iClipMaxY = (height - 2) << 12;
    r->iNearZ = 0x0C00; /* 0.75 */
    r->iFarZ  = 0x9200; /* 9.125 */

    mat4_set_scale(&r->iViewportMatrix, 0x2C000); /* 44.0 */
    r->iViewportMatrix.m[0][3] = (width >> 1) << 12;
    r->iViewportMatrix.m[1][3] = (height >> 1) << 12;

    if (r->iZBuffer) guest_free(r->iZBuffer);
    r->iZBuffer = guest_alloc(0x23EC0u);
}

/* ================= Frame Lifecycle & Painter's Order Sort ================= */

/* sub_1002CB90 */
void rend_begin_frame(CRenderer3D *r) {
    r->iCurrentZOrder = -1;
    r->iDlCursor = r->iDlBase;
    r->iSortListCursor = r->iSortListBase;
    r->iDisplayListWords = 0;
    r->iNumDrawCmds = 0;
    r->iZBias = 0;
}

/* sub_1002CC28: Descending quicksort on packet[0] sort keys (back-to-front painter's order) */
void rend_quicksort_packets(uint32_t *list, int32_t left, int32_t right) {
    int32_t i = left;
    int32_t j = right;
    int32_t pivot = (int32_t)mem_r32(list[(left + right) >> 1]);

    while (i <= j) {
        while ((int32_t)mem_r32(list[i]) > pivot) i++;
        while ((int32_t)mem_r32(list[j]) < pivot) j--;
        if (i <= j) {
            uint32_t tmp = list[i];
            list[i] = list[j];
            list[j] = tmp;
            i++;
            if (j != 0) j--;
        }
    }
    if (left < j) rend_quicksort_packets(list, left, j);
    if (i < right) rend_quicksort_packets(list, i, right);
}

/* sub_1002CBBC */
void rend_end_frame_and_sort(CRenderer3D *r) {
    if (!r->iDlBase || !r->iSortListBase) {
        r->iDisplayListWords = 0;
        r->iNumDrawCmds = 0;
        return;
    }
    uint32_t dl_max = r->iDlBase + (REND_DL_CAP_BYTES - 4u);
    if (r->iDlCursor < r->iDlBase || r->iDlCursor > dl_max) {
        r->iDlCursor = dl_max;
    }
    mem_w32(r->iDlCursor, 0x7000001Au);
    r->iDlCursor += 4u;
    r->iDisplayListWords = (int32_t)(r->iDlCursor - r->iDlBase) >> 2;

    int32_t count = (r->iSortListCursor >= r->iSortListBase)
                  ? ((int32_t)(r->iSortListCursor - r->iSortListBase) >> 2)
                  : 0;
    if (count > (int32_t)REND_SORT_CAP_PACKETS) {
        count = (int32_t)REND_SORT_CAP_PACKETS;
        r->iSortListCursor = r->iSortListBase + (uint32_t)count * 4u;
    }
    r->iNumDrawCmds = count;
    if ((uint32_t)count > 1u) {
        rend_quicksort_packets(GUEST_PTR(uint32_t, r->iSortListBase), 0, count - 1);
    }
    mem_w32(r->iSortListBase + (uint32_t)count * 4u, 0u);
}

/* ================= Frustum Clipping & Outcodes (Widescreen-Aware!) ================= */

static inline void get_effective_x_bounds(const CRenderer3D *r, TFixed *out_min_x, TFixed *out_max_x) {
    if (g_cfg.hd_renderer && g_cfg.widescreen && gl_renderer_is_ready()) {
        float pl, pr;
        gl_renderer_get_proj_x(&pl, &pr);
        *out_min_x = (TFixed)((pl - 48.0f) * 4096.0f);
        *out_max_x = (TFixed)((pr + 48.0f) * 4096.0f);
    } else {
        *out_min_x = r->iClipMinX;
        *out_max_x = r->iClipMaxX;
    }
}

static inline void get_effective_y_bounds(const CRenderer3D *r, TFixed *out_min_y, TFixed *out_max_y) {
    if (g_cfg.hd_renderer && g_cfg.widescreen && gl_renderer_is_ready()) {
        float pt, pb;
        gl_renderer_get_proj_y(&pt, &pb);
        *out_min_y = (TFixed)((pt - 48.0f) * 4096.0f);
        *out_max_y = (TFixed)((pb + 48.0f) * 4096.0f);
    } else {
        *out_min_y = r->iClipMinY;
        *out_max_y = r->iClipMaxY;
    }
}

static inline TFixed get_effective_far_z(const CRenderer3D *r) {
    if (g_cfg.hd_renderer && g_cfg.hd_fog && gl_renderer_is_ready()) {
        return r->iFarZ + (r->iFarZ >> 2) + (r->iFarZ >> 3); /* 1.375x: clip strictly past 100% fog */
    }
    return r->iFarZ;
}

/* sub_1002CD34 */
uint32_t rend_compute_outcode_3d(const CRenderer3D *r, const TVector4 *pt) {
    TFixed min_x, max_x, min_y, max_y;
    get_effective_x_bounds(r, &min_x, &max_x);
    get_effective_y_bounds(r, &min_y, &max_y);
    TFixed far_z = get_effective_far_z(r);
    uint32_t code = 0;
    if (pt->y < min_y)             code |= 0x08u;
    else if (pt->y > max_y)        code |= 0x04u;
    if (pt->x < min_x)             code |= 0x02u;
    else if (pt->x > max_x)        code |= 0x01u;
    if (pt->w > far_z)             code |= 0x20u;
    if (pt->w < r->iNearZ)         code |= 0x10u;
    return code;
}

/* sub_1002CDB8 */
uint32_t rend_compute_outcode_2d(const CRenderer3D *r, TFixed x, TFixed y) {
    TFixed min_x, max_x, min_y, max_y;
    get_effective_x_bounds(r, &min_x, &max_x);
    get_effective_y_bounds(r, &min_y, &max_y);
    uint32_t code = 0;
    if (y < min_y)                 code |= 0x08u;
    else if (y > max_y)            code |= 0x04u;
    if (x < min_x)                 code |= 0x02u;
    else if (x > max_x)            code |= 0x01u;
    return code;
}

/* sub_1002CE20: Project a single world-space point and return its frustum outcode */
uint32_t rend_test_point_frustum(const CRenderer3D *r, const TVector4 *world_pt) {
    TVector4 clip;
    mat4_mul_vec4(&r->iViewProjMatrix, &clip, world_pt);
    TFixed orig_w = clip.w;
    if (clip.w == 0) clip.w = 1;
    clip.x = fx_div(clip.x, clip.w);
    clip.y = fx_div(clip.y, clip.w);
    clip.z = fx_div(clip.z, clip.w);
    clip.w = FX_ONE;

    TVector4 scr;
    mat4_mul_vec4(&r->iViewportMatrix, &scr, &clip);
    scr.w = orig_w;

    uint32_t code = rend_compute_outcode_3d(r, &scr);
    if (code & 0x10u) {
        if ((code & 0x01u) && !(code & 0x02u))      code |= 0x02u;
        else if ((code & 0x02u) && !(code & 0x01u)) code |= 0x01u;
    }
    return code;
}

/* sub_1002CF94 */
int32_t rend_is_poly_clipped_seq(const CRenderer3D *r, const uint32_t *codes, int32_t count) {
    if (r->iClipMode == 0) {
        uint32_t acc = 0;
        for (int32_t i = 0; i < count; i++) acc |= codes[i];
        return acc != 0 ? 1 : 0;
    }
    uint32_t all_bits = 0xFFFFu;
    uint32_t any_bits = 0;
    for (int32_t i = 0; i < count; i++) {
        all_bits &= codes[i];
        any_bits |= codes[i];
    }
    return ((any_bits & 0x20u) | all_bits) != 0 ? 1 : 0;
}

/* sub_1002D01C */
int32_t rend_is_poly_clipped_idx(const CRenderer3D *r, const uint32_t *codes, const uint32_t *indices, int32_t count) {
    if (r->iClipMode == 0) {
        uint32_t acc = 0;
        for (int32_t i = 0; i < count; i++) acc |= codes[indices[i]];
        return acc != 0 ? 1 : 0;
    }
    uint32_t all_bits = 0xFFFFu;
    uint32_t any_bits = 0;
    for (int32_t i = 0; i < count; i++) {
        uint32_t c = codes[indices[i]];
        all_bits &= c;
        any_bits |= c;
    }
    return ((any_bits & 0x20u) | all_bits) != 0 ? 1 : 0;
}

/* ================= Vertex Transform & Perspective Projection ================= */

/* sub_1002D0B8 / sub_1002D0CC */
void rend_set_z_bias(CRenderer3D *r, int32_t z_bias) {
    r->iZBias = z_bias;
}

/* sub_1002D0E8 */
void rend_set_z_order(CRenderer3D *r, int32_t z_order) {
    r->iCurrentZOrder = z_order;
    if (!r->iVertsTransformed) return;
    TVector4 *sv = GUEST_PTR(TVector4, r->iScreenVerts);
    for (int32_t i = 0; i < r->iNumVerts; i++) {
        sv[i].w = z_order;
    }
}

static inline uint32_t fixup_near_outcode(uint32_t code) {
    if (code & 0x10u) {
        if ((code & 0x01u) && !(code & 0x02u))      code |= 0x02u;
        else if ((code & 0x02u) && !(code & 0x01u)) code |= 0x01u;
        if ((code & 0x0Cu) == 0x08u)                code |= 0x04u;
        else if ((code & 0x0Cu) == 0x04u)           code |= 0x08u;
    }
    return code;
}

/* sub_1002D12C: Transform vertex array into screen space + compute clip outcodes */
void rend_transform_vertices(CRenderer3D *r, const TVector4 *src, int32_t count) {
    r->iVertsTransformed = 1;
    TVector4 *sv = GUEST_PTR(TVector4, r->iScreenVerts);
    TVector4 *wv = GUEST_PTR(TVector4, r->iWorldVerts);
    uint32_t *codes = GUEST_PTR(uint32_t, r->iClipCodes);

    if (!r->iIs3DMode) {
        /* 2D orthographic / UI mesh transform */
        for (int32_t i = 0; i < count; i++) {
            mat4_mul_vec4(&r->iModelMatrix, &sv[i], &src[i]);
            codes[i] = rend_compute_outcode_3d(r, &sv[i]);
            sv[i].w = r->iCurrentZOrder;
        }
    } else if (r->iSaveWorldVerts) {
        /* 3D mode retaining world-space positions (used for dynamic lighting) */
        for (int32_t i = 0; i < count; i++) {
            mat4_mul_vec4(&r->iModelMatrix, &wv[i], &src[i]);
            mat4_mul_vec4(&r->iViewProjMatrix, &sv[i], &wv[i]);
            if (sv[i].w != 0) {
                sv[i].x = fx_div(sv[i].x, sv[i].w);
                sv[i].y = fx_div(sv[i].y, sv[i].w);
            }
            mat4_mul_vec2_affine(&r->iViewportMatrix, &sv[i], &sv[i]);
            codes[i] = fixup_near_outcode(rend_compute_outcode_3d(r, &sv[i]));
        }
    } else {
        /* Fast 3D path: pre-multiply MVP = iViewProjMatrix * iModelMatrix */
        TMatrix4x4 mvp;
        mat4_mul(&mvp, &r->iModelMatrix, &r->iViewProjMatrix);
        TFixed vp_sx = r->iViewportMatrix.m[0][0];
        TFixed vp_tx = r->iViewportMatrix.m[0][3];
        TFixed vp_sy = r->iViewportMatrix.m[1][1];
        TFixed vp_ty = r->iViewportMatrix.m[1][3];

        for (int32_t i = 0; i < count; i++) {
            int64_t vx = src[i].x, vy = src[i].y, vz = src[i].z;
            TFixed cx = (TFixed)((mvp.m[0][0] * vx + mvp.m[0][1] * vy + mvp.m[0][2] * vz) >> 12) + mvp.m[0][3];
            TFixed cy = (TFixed)((mvp.m[1][0] * vx + mvp.m[1][1] * vy + mvp.m[1][2] * vz) >> 12) + mvp.m[1][3];
            TFixed cw = (TFixed)((mvp.m[3][0] * vx + mvp.m[3][1] * vy + mvp.m[3][2] * vz) >> 12) + mvp.m[3][3];
            if (cw != 0) {
                int32_t inv = (int32_t)(0x40000000 / cw);
                cx = (TFixed)(((int64_t)cx * (int64_t)inv) >> 18);
                cy = (TFixed)(((int64_t)cy * (int64_t)inv) >> 18);
            }
            sv[i].x = fx_mul(vp_sx, cx) + vp_tx;
            sv[i].y = fx_mul(vp_sy, cy) + vp_ty;
            sv[i].w = cw;
        }
        for (int32_t i = 0; i < count; i++) {
            codes[i] = fixup_near_outcode(rend_compute_outcode_3d(r, &sv[i]));
        }
    }

    r->iNumVerts = count;
}

/* sub_1002D504 */
void rend_end_vertices(CRenderer3D *r) {
    r->iVertsTransformed = 0;
}

/* ================= Depth Fog & Face Normals ================= */

/* sub_100377C4: Distance fog darkened through iFadeBlackLut */
uint32_t rend_apply_depth_fog(const CRenderer3D *r, uint32_t color4k, TFixed z) {
    if (!r->iFogEnabled) return color4k;
    TFixed dist = r->iFogRange - (z - r->iNearZ);
    TFixed scaled = fx_mul(dist, r->iFogScale);
    int32_t level = scaled >> 14;
    if (level < 0) level = 0;
    else if (level > 15) level = 15;

    const uint16_t *lut = GUEST_PTR(const uint16_t, r->iFadeBlackLut);
    uint32_t lit = lut[(level << 12) | (color4k & 0xFFFu)];
    return lit | (color4k & 0xF000u);
}

/* sub_1003788C: Compute unit face normals for tri/quad/hex index buffer */
void rend_compute_face_normals(const CRenderer3D *r, TVector4 *out_normals, int32_t max_faces,
                               int32_t poly_type, const TVector4 *verts, const uint32_t *indices, int32_t num_indices) {
    int32_t stride = 3;
    if (poly_type == 0x41) stride = 4;
    else if (poly_type == 0x61) stride = 6;

    int32_t face = 0;
    int32_t idx_pos = 0;
    while (idx_pos < num_indices && face < max_faces) {
        const TVector4 *v0 = &verts[indices[idx_pos + 0]];
        const TVector4 *v1 = &verts[indices[idx_pos + 1]];
        const TVector4 *v2 = &verts[indices[idx_pos + 2]];

        TVector4 e1 = { v1->x - v0->x, v1->y - v0->y, v1->z - v0->z, FX_ONE };
        TVector4 e2 = { v2->x - v0->x, v2->y - v0->y, v2->z - v0->z, FX_ONE };
        TVector4 a, b;
        if (r->iWindingMode == 2) { a = e1; b = e2; }
        else                      { a = e2; b = e1; }

        TVector4 n = {
            fx_mul(a.y, b.z) - fx_mul(a.z, b.y),
            fx_mul(a.z, b.x) - fx_mul(a.x, b.z),
            fx_mul(a.x, b.y) - fx_mul(a.y, b.x),
            FX_ONE
        };
        TFixed len = math_fixed_sqrt(vec3_dot(&n, &n));
        if (len != 0) vec3_div_eq(&n, len);
        out_normals[face] = n;

        face++;
        idx_pos += stride;
    }
}

/* ================= 3D Camera Matrix Builder ================= */

/* sub_10037CC8: Apply primary camera Z -> Y -> X Euler rotation + shake angles */
void rend_apply_camera_primary_rot(const CRenderer3D *r, TMatrix4x4 *m) {
    TMatrix4x4 rot, tmp;
    if (r->iCamRotZ != 0 || r->iCamShakeRotZ != 0) {
        mat4_set_rotate_z(&rot, r->iCamRotZ + r->iCamShakeRotZ);
        mat4_mul(&tmp, m, &rot);
        *m = tmp;
    }
    if (r->iCamRotY != 0 || r->iCamShakeRotY != 0) {
        mat4_set_rotate_y(&rot, r->iCamRotY + r->iCamShakeRotY);
        mat4_mul(&tmp, m, &rot);
        *m = tmp;
    }
    if (r->iCamRotX != 0 || r->iCamShakeRotX != 0) {
        mat4_set_rotate_x(&rot, r->iCamRotX + r->iCamShakeRotX);
        mat4_mul(&tmp, m, &rot);
        *m = tmp;
    }
}

/* sub_10037F6C: Rebuild iViewMatrix and iViewProjMatrix from camera position/angles/shake */
void rend_update_camera(CRenderer3D *r) {
    TMatrix4x4 rot, trans, tz, tmp;

    mat4_set_identity(&rot);
    mat4_set_translate(&trans, r->iCamPosX, r->iCamPosY, r->iCamPosZ);
    rend_apply_camera_primary_rot(r, &rot);

    /* Apply Z orbit offset after primary rotation */
    mat4_set_identity(&tz);
    tz.m[2][3] = r->iCamOffsetZ;
    mat4_mul(&tmp, &rot, &tz);
    rot = tmp;

    /* Combine with world translation + follow-arm Z distance */
    mat4_mul(&r->iViewMatrix, &trans, &rot);
    mat4_set_identity(&tz);
    tz.m[2][3] = r->iCamFollowDistZ;
    mat4_mul(&tmp, &r->iViewMatrix, &tz);
    r->iViewMatrix = tmp;

    /* Apply secondary camera tilt/bank (Z -> Y -> X) */
    mat4_set_identity(&rot);
    if (r->iCamTiltZ != 0) {
        mat4_set_rotate_z(&tz, r->iCamTiltZ);
        mat4_mul(&tmp, &rot, &tz);
        rot = tmp;
    }
    if (r->iCamTiltY != 0) {
        mat4_set_rotate_y(&tz, r->iCamTiltY);
        mat4_mul(&tmp, &rot, &tz);
        rot = tmp;
    }
    if (r->iCamRotX != 0) {
        mat4_set_rotate_x(&tz, r->iCamTiltX);
        mat4_mul(&tmp, &rot, &tz);
        rot = tmp;
    }
    mat4_mul(&tmp, &r->iViewMatrix, &rot);
    r->iViewMatrix = tmp;

    /* Apply final XY screen offset + horizontal shake */
    mat4_set_identity(&tz);
    tz.m[0][3] = r->iCamOffsetX + r->iCamShakeX;
    tz.m[1][3] = r->iCamOffsetY;
    mat4_mul(&tmp, &r->iViewMatrix, &tz);
    r->iViewMatrix = tmp;

    /* Final combined View-Projection matrix */
    mat4_mul(&r->iViewProjMatrix, &r->iViewMatrix, &r->iProjMatrix);
}

/* ================= Display-List Text, Sprite & Vector-HUD Submission ================= */

/* sub_10038934: Emit display-list opcode 0x7000001B (Text) */
void rend_submit_text(CRenderer3D *r, int32_t x, int32_t y, const uint16_t *chars, int32_t len,
                      int32_t color, int32_t box_w, int32_t box_h, int32_t font_id, int32_t align, int32_t scroll) {
    if (len < 0 || len > 0x10000) return;
    uint32_t pkt_bytes = 8u + 0x24u + (((uint32_t)len * 2u + 3u) & ~3u) + 4u;
    if (!rend_dl_has_space(r, pkt_bytes)) return;

    uint32_t pkt = r->iDlCursor;
    mem_w32(r->iSortListCursor, pkt);
    r->iSortListCursor += 4u;

    mem_w32(pkt + 0x00u, 0x80000000u); /* frontmost sort key */
    mem_w32(pkt + 0x04u, 0x7000001Bu); /* opcode 26: Text */
    uint32_t pay = pkt + 8u;
    mem_w32(pay + 0x00u, (uint32_t)x);
    mem_w32(pay + 0x04u, (uint32_t)box_w);
    mem_w32(pay + 0x08u, (uint32_t)scroll);
    mem_w32(pay + 0x0Cu, (uint32_t)y);
    mem_w32(pay + 0x10u, (uint32_t)box_h);
    mem_w32(pay + 0x14u, (uint32_t)font_id);
    mem_w32(pay + 0x18u, (uint32_t)align);
    mem_w32(pay + 0x1Cu, (uint32_t)color);
    mem_w32(pay + 0x20u, (uint32_t)len);

    uint32_t cur = pay + 0x24u;
    for (int32_t i = 0; i < len; i++) {
        mem_w16(cur, chars[i]);
        cur += 2u;
    }
    while (((cur - pay) & 3u) != 0) {
        mem_w8(cur++, 0u);
    }
    mem_w32(cur, 0x7000001Au);
    r->iDlCursor = cur + 4u;
}

/* sub_10038A70 / sub_10038B98: Emit display-list opcode 0x7000001C (2D Sprite) */
void rend_submit_sprite(CRenderer3D *r, int32_t x, int32_t y, uint32_t spr_addr,
                        bool has_crop, TFixed crop_fp, int32_t tint, int32_t frame, int32_t alpha) {
    if (!spr_addr) return;
    if (!rend_dl_has_space(r, 8u + 0x20u + 4u)) return;

    uint32_t pkt = r->iDlCursor;
    mem_w32(r->iSortListCursor, pkt);
    r->iSortListCursor += 4u;

    mem_w32(pkt + 0x00u, (uint32_t)r->iCurrentZOrder);
    mem_w32(pkt + 0x04u, 0x7000001Cu); /* opcode 27: Sprite */
    uint32_t pay = pkt + 8u;

    mem_w32(pay + 0x00u, (uint32_t)x);
    mem_w32(pay + 0x04u, (uint32_t)y);
    mem_w32(pay + 0x1Cu, spr_addr);

    uint32_t flags = 0;
    if (has_crop) {
        flags |= 0x20u;
        mem_w32(pay + 0x08u, (uint32_t)crop_fp);
    }
    if (tint != -1) {
        flags |= 0x01u;
        mem_w32(pay + 0x0Cu, (uint32_t)tint);
    }
    if (frame != -1) {
        flags |= 0x02u;
        mem_w32(pay + 0x14u, (uint32_t)frame);
    }
    if (alpha != -1) {
        flags |= 0x10u;
        mem_w32(pay + 0x10u, (uint32_t)alpha);
    }
    mem_w32(pay + 0x18u, flags);

    uint32_t end = pay + 0x20u;
    mem_w32(end, 0x7000001Au);
    r->iDlCursor = end + 4u;
}

/* Format integer as reversed digits (zero-padded if min_digits > 0, space-padded if < 0) */
static int format_digits_rev(char *buf, int32_t value, int32_t min_digits) {
    memset(buf, 0, 128);
    if (value < 0) value = -value;
    int len = 0;
    if (min_digits > 0) {
        while (len < min_digits || value > 0) {
            buf[len++] = (char)('0' + (value % 10));
            value /= 10;
        }
    } else {
        int pad = -min_digits;
        while (len < pad || value > 0) {
            buf[len++] = (value > 0) ? (char)('0' + (value % 10)) : ' ';
            value /= 10;
        }
    }
    return len;
}

/* ================= ARM ABI Bridge Wrappers ================= */

bool decomp_rend_construct_l(Cpu *cpu) {
    rend_construct_l(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_set_light_profile_a(Cpu *cpu) {
    rend_set_light_profile_a(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_set_light_profile_b(Cpu *cpu) {
    rend_set_light_profile_b(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_build_fade_luts_l(Cpu *cpu) {
    rend_build_fade_luts_l(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_free_fade_luts(Cpu *cpu) {
    rend_free_fade_luts(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_set_viewport(Cpu *cpu) {
    /* TRect = { iTl.iX, iTl.iY, iBr.iX, iBr.iY } */
    uint32_t rc = cpu->r[1];
    int32_t w = (int32_t)mem_r32(rc + 8u) - (int32_t)mem_r32(rc + 0u);
    int32_t h = (int32_t)mem_r32(rc + 12u) - (int32_t)mem_r32(rc + 4u);
    rend_set_viewport(GUEST_PTR(CRenderer3D, cpu->r[0]), w, h);
    return true;
}

bool decomp_rend_begin_frame(Cpu *cpu) {
    rend_begin_frame(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_end_frame_and_sort(Cpu *cpu) {
    rend_end_frame_and_sort(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_quicksort_packets(Cpu *cpu) {
    int32_t right = (int32_t)mem_r32(cpu->r[13]);
    rend_quicksort_packets(GUEST_PTR(uint32_t, cpu->r[1]), (int32_t)cpu->r[3], right);
    return true;
}

bool decomp_rend_sort_packets(Cpu *cpu) {
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[0]);
    rend_quicksort_packets(GUEST_PTR(uint32_t, r->iSortListBase), 0, (int32_t)cpu->r[1]);
    return true;
}

bool decomp_rend_compute_outcode_3d(Cpu *cpu) {
    cpu->r[0] = rend_compute_outcode_3d(GUEST_PTR(const CRenderer3D, cpu->r[0]), GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

bool decomp_rend_compute_outcode_2d(Cpu *cpu) {
    cpu->r[0] = rend_compute_outcode_2d(GUEST_PTR(const CRenderer3D, cpu->r[0]),
                                        (TFixed)mem_r32(cpu->r[1]), (TFixed)mem_r32(cpu->r[2]));
    return true;
}

bool decomp_rend_test_point_frustum(Cpu *cpu) {
    cpu->r[0] = rend_test_point_frustum(GUEST_PTR(const CRenderer3D, cpu->r[0]), GUEST_PTR(const TVector4, cpu->r[1]));
    return true;
}

/* sub_1002CF38: Draw an array of meshes via sub_1002D514 */
bool decomp_rend_draw_mesh_list(Cpu *cpu) {
    uint32_t rend_addr = cpu->r[0];
    uint32_t flags = cpu->r[1];
    uint32_t verts_arr = cpu->r[2];
    uint32_t norms_arr = cpu->r[3];
    int32_t  count = (int32_t)mem_r32(cpu->r[13] + 0u);
    uint32_t mat_ptr = mem_r32(cpu->r[13] + 4u);

    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 4u;
    for (int32_t i = 0; i < count; i++) {
        mem_w32(cpu->r[13], mat_ptr);
        cpu->r[0] = rend_addr;
        cpu->r[1] = flags;
        cpu->r[2] = mem_r32(verts_arr + (uint32_t)i * 4u);
        cpu->r[3] = mem_r32(norms_arr + (uint32_t)i * 4u);
        recomp_call(cpu, 0x1002D514u);
    }
    cpu->r[13] = saved_sp;
    return true;
}

bool decomp_rend_is_poly_clipped_seq(Cpu *cpu) {
    cpu->r[0] = (uint32_t)rend_is_poly_clipped_seq(
        GUEST_PTR(const CRenderer3D, cpu->r[0]),
        GUEST_PTR(const uint32_t, cpu->r[1]),
        (int32_t)cpu->r[2]);
    return true;
}

bool decomp_rend_is_poly_clipped_idx(Cpu *cpu) {
    cpu->r[0] = (uint32_t)rend_is_poly_clipped_idx(
        GUEST_PTR(const CRenderer3D, cpu->r[0]),
        GUEST_PTR(const uint32_t, cpu->r[1]),
        GUEST_PTR(const uint32_t, cpu->r[2]),
        (int32_t)cpu->r[3]);
    return true;
}

bool decomp_rend_set_z_bias(Cpu *cpu) {
    rend_set_z_bias(GUEST_PTR(CRenderer3D, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

bool decomp_rend_set_z_bias_wrap(Cpu *cpu) {
    rend_set_z_bias(GUEST_PTR(CRenderer3D, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

bool decomp_rend_set_z_order(Cpu *cpu) {
    rend_set_z_order(GUEST_PTR(CRenderer3D, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

bool decomp_rend_transform_vertices(Cpu *cpu) {
    rend_transform_vertices(GUEST_PTR(CRenderer3D, cpu->r[0]),
                            GUEST_PTR(const TVector4, cpu->r[1]),
                            (int32_t)cpu->r[2]);
    return true;
}

bool decomp_rend_end_vertices(Cpu *cpu) {
    rend_end_vertices(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_apply_depth_fog(Cpu *cpu) {
    cpu->r[0] = rend_apply_depth_fog(GUEST_PTR(const CRenderer3D, cpu->r[0]),
                                     cpu->r[1], (TFixed)mem_r32(cpu->r[2]));
    return true;
}

bool decomp_rend_compute_face_normals(Cpu *cpu) {
    uint32_t sp = cpu->r[13];
    rend_compute_face_normals(
        GUEST_PTR(const CRenderer3D, cpu->r[0]),
        GUEST_PTR(TVector4, cpu->r[1]),
        (int32_t)cpu->r[2],
        (int32_t)cpu->r[3],
        GUEST_PTR(const TVector4, mem_r32(sp + 0u)),
        GUEST_PTR(const uint32_t, mem_r32(sp + 8u)),
        (int32_t)mem_r32(sp + 12u));
    return true;
}

bool decomp_rend_apply_camera_rot(Cpu *cpu) {
    rend_apply_camera_primary_rot(GUEST_PTR(const CRenderer3D, cpu->r[0]), GUEST_PTR(TMatrix4x4, cpu->r[1]));
    return true;
}

bool decomp_rend_update_camera(Cpu *cpu) {
    rend_update_camera(GUEST_PTR(CRenderer3D, cpu->r[0]));
    return true;
}

bool decomp_rend_noop(Cpu *cpu) {
    (void)cpu;
    return true;
}

/* sub_10038508: Render an ASCII string using a 2D vector-mesh glyph font (e.g., HUD "X1") */
bool decomp_rend_draw_vector_string(Cpu *cpu) {
    uint32_t rend_addr = cpu->r[0];
    int32_t  x_px = (int32_t)cpu->r[1];
    int32_t  y_px = (int32_t)cpu->r[2];
    TFixed   scale = (TFixed)cpu->r[3];
    uint32_t sp = cpu->r[13];
    uint32_t font_addr = mem_r32(sp + 0u);
    uint32_t str_addr  = mem_r32(sp + 4u);
    int32_t  color     = (int32_t)mem_r32(sp + 8u);
    uint8_t  aa_flag   = mem_r8(sp + 12u);

    CRenderer3D *r = GUEST_PTR(CRenderer3D, rend_addr);
    TMatrix4x4 mat;
    mat4_set_scale(&mat, scale);
    TFixed adv = fx_mul(scale, 0xA000); /* 10.0 * scale */
    mat.m[1][1] = -mat.m[1][1];
    mat.m[0][3] = (adv >> 1) + (x_px << 12);
    mat.m[1][3] = (adv >> 1) + (y_px << 12);
    mat.m[2][3] = 0;

    uint8_t saved_3d = r->iIs3DMode;
    r->iIs3DMode = 0;

    /* Temporary guest-stack material struct (36 bytes) when color != -1 */
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 48u;
    uint32_t mat_guest = cpu->r[13] + 12u;
    uint32_t v_table = mem_r32(font_addr + 0x04u);
    uint32_t n_table = mem_r32(font_addr + 0x08u);
    uint32_t c_table = mem_r32(font_addr + 0x0Cu);
    uint32_t draw_flags = aa_flag ? 0x122u : 0x22u;

    for (uint32_t i = 0; ; i++) {
        uint8_t ch = mem_r8(str_addr + i);
        if (!ch) break;

        r->iModelMatrix = mat;

        uint32_t mat_arg = 0;
        if (color != -1) {
            mem_w32(mat_guest + 0x00u, 0u);
            mem_w32(mat_guest + 0x04u, (uint32_t)color);
            mem_w32(mat_guest + 0x08u, 2u);
            mem_w32(mat_guest + 0x0Cu, 1u);
            mem_w32(mat_guest + 0x10u, 0u);
            mem_w32(mat_guest + 0x14u, 0u);
            mem_w32(mat_guest + 0x20u, 0u);
            mat_arg = mat_guest;
        }
        uint32_t sub_cnt = mem_r32(c_table + (uint32_t)ch * 4u);
        uint32_t v_list  = mem_r32(v_table + (uint32_t)ch * 4u);
        uint32_t n_list  = mem_r32(n_table + (uint32_t)ch * 4u);

        mem_w32(cpu->r[13] + 0u, sub_cnt);
        mem_w32(cpu->r[13] + 4u, mat_arg);
        cpu->r[0] = rend_addr;
        cpu->r[1] = draw_flags;
        cpu->r[2] = v_list;
        cpu->r[3] = n_list;
        decomp_rend_draw_mesh_list(cpu);

        mat.m[0][3] += adv;
    }

    cpu->r[13] = saved_sp;
    r->iIs3DMode = saved_3d;
    return true;
}

/* sub_10038700: Format integer and render via vector-mesh glyph font */
bool decomp_rend_draw_vector_number(Cpu *cpu) {
    uint32_t rend_addr = cpu->r[0];
    int32_t  x_px      = (int32_t)cpu->r[1];
    int32_t  y_px      = (int32_t)cpu->r[2];
    TFixed   scale     = (TFixed)cpu->r[3];
    uint32_t sp        = cpu->r[13];
    uint32_t font_addr = mem_r32(sp + 0u);
    int32_t  val       = (int32_t)mem_r32(sp + 4u);
    int32_t  min_dig   = (int32_t)mem_r32(sp + 8u);
    int32_t  color     = (int32_t)mem_r32(sp + 12u);
    uint8_t  aa_flag   = mem_r8(sp + 16u);

    char rev[128], fwd[128];
    int len = format_digits_rev(rev, val, min_dig);
    int pad = (min_dig < 0) ? -min_dig : min_dig;
    int out_len = (pad >= len) ? pad : len;
    for (int i = 0; i < out_len; i++) {
        fwd[i] = rev[len - 1 - i];
    }
    fwd[out_len] = '\0';

    /* Pass formatted string on guest stack into decomp_rend_draw_vector_string */
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 160u;
    uint32_t str_guest = cpu->r[13] + 16u;
    memcpy(mem_ptr(str_guest), fwd, (size_t)out_len + 1u);

    mem_w32(cpu->r[13] + 0u, font_addr);
    mem_w32(cpu->r[13] + 4u, str_guest);
    mem_w32(cpu->r[13] + 8u, (uint32_t)color);
    mem_w32(cpu->r[13] + 12u, (uint32_t)aa_flag);
    cpu->r[0] = rend_addr;
    cpu->r[1] = (uint32_t)x_px;
    cpu->r[2] = (uint32_t)y_px;
    cpu->r[3] = (uint32_t)scale;
    decomp_rend_draw_vector_string(cpu);

    cpu->r[13] = saved_sp;
    return true;
}

/* sub_100388D8: Submit null-terminated UTF-16 C-string */
bool decomp_rend_submit_text_cstr(Cpu *cpu) {
    uint32_t cstr = cpu->r[3];
    if (!cstr) return true;
    uint32_t sp = cpu->r[13];
    int32_t len = 0;
    while (mem_r16(cstr + (uint32_t)len * 2u) != 0 && len < 256) len++;
    rend_submit_text(GUEST_PTR(CRenderer3D, cpu->r[0]), (int32_t)cpu->r[1], (int32_t)cpu->r[2],
                     GUEST_PTR(const uint16_t, cstr), len,
                     (int32_t)mem_r32(sp + 0u), (int32_t)mem_r32(sp + 4u),
                     (int32_t)mem_r32(sp + 8u), (int32_t)mem_r32(sp + 12u),
                     (int32_t)mem_r32(sp + 16u), (int32_t)mem_r32(sp + 20u));
    return true;
}

/* sub_10038934: Submit Symbian TDesC16 descriptor */
static const uint16_t *des16_ptr_len(uint32_t des_addr, int32_t *out_len) {
    uint32_t hdr = mem_r32(des_addr);
    int32_t len = (int32_t)(hdr & 0x0FFFFFFFu);
    uint32_t type = hdr >> 28;
    uint32_t data = des_addr + 4u;
    if (type == 1u)      data = mem_r32(des_addr + 4u); /* EPtrC */
    else if (type == 2u) data = mem_r32(des_addr + 8u); /* EPtr */
    else if (type == 3u) data = des_addr + 8u;          /* EBuf */
    else if (type == 4u) data = mem_r32(des_addr + 8u) + 4u; /* EBufCPtr */
    *out_len = len;
    return GUEST_PTR(const uint16_t, data);
}

bool decomp_rend_submit_text_des(Cpu *cpu) {
    uint32_t des = cpu->r[3];
    if (!des) return true;
    uint32_t sp = cpu->r[13];
    int32_t len = 0;
    const uint16_t *chars = des16_ptr_len(des, &len);
    rend_submit_text(GUEST_PTR(CRenderer3D, cpu->r[0]), (int32_t)cpu->r[1], (int32_t)cpu->r[2],
                     chars, len,
                     (int32_t)mem_r32(sp + 0u), (int32_t)mem_r32(sp + 4u),
                     (int32_t)mem_r32(sp + 8u), (int32_t)mem_r32(sp + 12u),
                     (int32_t)mem_r32(sp + 16u), (int32_t)mem_r32(sp + 20u));
    return true;
}

/* sub_10038A70 */
bool decomp_rend_submit_sprite_cropped(Cpu *cpu) {
    uint32_t sp = cpu->r[13];
    rend_submit_sprite(GUEST_PTR(CRenderer3D, cpu->r[0]),
                       (int32_t)cpu->r[1], (int32_t)cpu->r[2],
                       mem_r32(sp + 0u),
                       true, (TFixed)cpu->r[3],
                       (int32_t)mem_r32(sp + 4u),
                       (int32_t)mem_r32(sp + 8u),
                       (int32_t)mem_r32(sp + 12u));
    return true;
}

/* sub_10038B98 */
bool decomp_rend_submit_sprite(Cpu *cpu) {
    uint32_t sp = cpu->r[13];
    rend_submit_sprite(GUEST_PTR(CRenderer3D, cpu->r[0]),
                       (int32_t)cpu->r[1], (int32_t)cpu->r[2],
                       cpu->r[3],
                       false, 0,
                       (int32_t)mem_r32(sp + 0u),
                       (int32_t)mem_r32(sp + 4u),
                       (int32_t)mem_r32(sp + 8u));
    return true;
}

/* sub_10038C98: Render integer using a digit-frame sprite sheet (e.g. score digits) */
bool decomp_rend_submit_sprite_number(Cpu *cpu) {
    CRenderer3D *r = GUEST_PTR(CRenderer3D, cpu->r[0]);
    int32_t  x        = (int32_t)cpu->r[1];
    int32_t  y        = (int32_t)cpu->r[2];
    uint32_t spr_addr = cpu->r[3];
    uint32_t sp       = cpu->r[13];
    int32_t  val      = (int32_t)mem_r32(sp + 0u);
    int32_t  min_dig  = (int32_t)mem_r32(sp + 4u);
    int32_t  tint     = (int32_t)mem_r32(sp + 8u);
    int32_t  alpha    = (int32_t)mem_r32(sp + 12u);

    char rev[128];
    int len = format_digits_rev(rev, val, min_dig);
    int32_t spr_w = (int32_t)mem_r32(spr_addr + 0x1Cu);

    for (int i = len - 1; i >= 0; i--) {
        int32_t frame = (int32_t)(uint8_t)rev[i] - '0';
        rend_submit_sprite(r, x, y, spr_addr, false, 0, tint, frame, alpha);
        x += spr_w + 1;
    }
    return true;
}
