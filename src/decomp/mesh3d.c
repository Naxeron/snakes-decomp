#include "mesh3d.h"
#include "math3d.h"
#include "../runtime/mem.h"
#include "../runtime/hooks.h"
#include "../renderer/gl_renderer.h"
#include <math.h>
#include <stdio.h>

/*
 * HD-only metadata packed into unused upper bits of TDlVert::clip (bits 0..5 are Symbian outcodes):
 *   bit 31      (0x80000000): GPU per-pixel fog active
 *   bit 30      (0x40000000): Emissive fog mode (!iFogEnabled)
 *   bit 29      (0x20000000): True 3D geometry marker (always set when iIs3DMode != 0 in HD mode)
 *   bits 27..28 (0x18000000): HD material class:
 *                               0 = plain / 2D UI
 *                               1 = 3D cyber-glass floor tile (quad / hex)
 *                               2 = 3D smooth-lit solid (24-bit diff in bits 8..15, spec/rim in bits 16..23)
 *                               3 = 3D pre-shaded solid (walls / pyramids / cubes)
 */
#define HD_CLIP_FOG_ACTIVE  0x80000000u
#define HD_CLIP_FOG_EMIS    0x40000000u
#define HD_CLIP_IS_3D       0x20000000u
#define HD_CLIP_MAT_SHIFT   27u
#define HD_CLIP_DIFF_SHIFT  8u
#define HD_CLIP_SPEC_SHIFT  16u

static inline bool hd_gpu_fog_active(const CRenderer3D *r) {
    return r->iIs3DMode != 0 && g_cfg.hd_renderer && g_cfg.hd_fog && gl_renderer_is_ready();
}

static inline bool hd_3d_shaders_active(const CRenderer3D *r) {
    return r->iIs3DMode != 0 && g_cfg.hd_renderer && g_cfg.hd_shaders && gl_renderer_is_ready();
}

static inline uint32_t hd_pack_clip_flags(const CRenderer3D *r, uint32_t clip, uint32_t hd_extra) {
    uint32_t out = clip & 0x3Fu;
    if (hd_gpu_fog_active(r)) {
        out |= HD_CLIP_FOG_ACTIVE | (r->iFogEnabled ? 0u : HD_CLIP_FOG_EMIS);
    }
    if (r->iIs3DMode != 0 && g_cfg.hd_renderer && gl_renderer_is_ready()) {
        out |= HD_CLIP_IS_3D | hd_extra;
    }
    return out;
}

static inline uint32_t hd_fog_clip_flags(const CRenderer3D *r, uint32_t clip) {
    return hd_pack_clip_flags(r, clip, 0u);
}

/* ================= Display-List Vertex Layout (20 bytes) ================= */
typedef struct TDlVert {
    TFixed   x;      /* +0x00 */
    TFixed   y;      /* +0x04 */
    TFixed   z;      /* +0x08 */
    uint32_t color;  /* +0x0C */
    uint32_t clip;   /* +0x10 */
} TDlVert;

_Static_assert(sizeof(TDlVert) == 20, "TDlVert must be 20 bytes");

/* ================= Shared Geometry & Material Helpers ================= */

static inline uint32_t fixup_near_outcode(uint32_t code) {
    if (code & 0x10u) {
        if ((code & 0x01u) && !(code & 0x02u))      code |= 0x02u;
        else if ((code & 0x02u) && !(code & 0x01u)) code |= 0x01u;
        if ((code & 0x0Cu) == 0x08u)                code |= 0x04u;
        else if ((code & 0x0Cu) == 0x04u)           code |= 0x08u;
    }
    return code;
}

static inline uint32_t mat_get_color(const TRendMaterial *mat, int32_t idx) {
    if (mat->iColorsPtr == 0) {
        return mat->iColor;
    }
    int32_t n = mat->iNumColors;
    if (idx >= n && n > 0) {
        while (idx >= n) idx -= n;
    }
    const uint32_t *arr = GUEST_PTR(const uint32_t, mat->iColorsPtr);
    return arr[idx];
}

static void mesh_transform_vertices(CRenderer3D *r, const TVector4 *src, int32_t count) {
    if (count <= 0) return;

    TVector4 *sv = GUEST_PTR(TVector4, r->iScreenVerts);
    TVector4 *wv = GUEST_PTR(TVector4, r->iWorldVerts);
    uint32_t *codes = GUEST_PTR(uint32_t, r->iClipCodes);

    if (!r->iIs3DMode) {
        for (int32_t i = 0; i < count; i++) {
            mat4_mul_vec4(&r->iModelMatrix, &sv[i], &src[i]);
            codes[i] = rend_compute_outcode_3d(r, &sv[i]);
            sv[i].w = r->iCurrentZOrder;
        }
    } else if (r->iSaveWorldVerts) {
        for (int32_t i = 0; i < count; i++) {
            mat4_mul_vec4(&r->iModelMatrix, &wv[i], &src[i]);
            mat4_mul_vec4(&r->iViewProjMatrix, &sv[i], &wv[i]);
            if (sv[i].w != 0) {
                int32_t inv_w = (int32_t)(0x40000000 / sv[i].w);
                sv[i].x = (TFixed)(((int64_t)sv[i].x * (int64_t)inv_w) >> 18);
                sv[i].y = (TFixed)(((int64_t)sv[i].y * (int64_t)inv_w) >> 18);
            }
            mat4_mul_vec2_affine(&r->iViewportMatrix, &sv[i], &sv[i]);
            codes[i] = fixup_near_outcode(rend_compute_outcode_3d(r, &sv[i]));
        }
    } else {
        /* Inline-ASM fast MVP path: exact 64-bit smlal accumulation before >> 12 */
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
                int32_t inv_w = (int32_t)(0x40000000 / cw);
                cx = (TFixed)(((int64_t)cx * (int64_t)inv_w) >> 18);
                cy = (TFixed)(((int64_t)cy * (int64_t)inv_w) >> 18);
            }
            sv[i].x = fx_mul(vp_sx, cx) + vp_tx;
            sv[i].y = fx_mul(vp_sy, cy) + vp_ty;
            sv[i].w = cw;
        }
        for (int32_t i = 0; i < count; i++) {
            codes[i] = fixup_near_outcode(rend_compute_outcode_3d(r, &sv[i]));
        }
    }
}

static inline bool line_is_clipped(const CRenderer3D *r, uint32_t c0, uint32_t c1) {
    if ((c0 & 0x20u) || (c1 & 0x20u)) return true;
    if (r->iClipMode == 0) return (c0 | c1) != 0;
    return (c0 & c1) != 0;
}

static inline bool tri_is_clipped(const CRenderer3D *r, uint32_t c0, uint32_t c1, uint32_t c2) {
    if ((c0 & 0x20u) || (c1 & 0x20u) || (c2 & 0x20u)) return true;
    if (r->iClipMode == 0) return (c0 | c1 | c2) != 0;
    return (c0 & c1 & c2) != 0;
}

static inline bool is_backface_culled(const CRenderer3D *r,
                                      const TVector4 *v0, const TVector4 *v1, const TVector4 *v2) {
    if (r->iWindingMode == 0) return false;
    int32_t x0 = v0->x >> 12, y0 = v0->y >> 12;
    int32_t cross = ((v1->x >> 12) - x0) * ((v2->y >> 12) - y0)
                  - ((v2->x >> 12) - x0) * ((v1->y >> 12) - y0);
    if (r->iWindingMode == 1) return cross >= 0;
    return cross < 0;
}

static uint32_t apply_face_lighting(const CRenderer3D *r, const TRendMaterial *mat,
                                    const TVector4 *w0, const TVector4 *w1, const TVector4 *w2,
                                    uint32_t *colors, int32_t nverts) {
    TVector4 e1 = { w1->x - w0->x, w1->y - w0->y, w1->z - w0->z, FX_ONE };
    TVector4 e2 = { w2->x - w0->x, w2->y - w0->y, w2->z - w0->z, FX_ONE };
    TVector4 a, b;
    if (r->iWindingMode == 1) { a = e1; b = e2; }
    else                      { a = e2; b = e1; }

    TVector4 n = {
        fx_mul(a.y, b.z) - fx_mul(a.z, b.y),
        fx_mul(a.z, b.x) - fx_mul(a.x, b.z),
        fx_mul(a.x, b.y) - fx_mul(a.y, b.x),
        FX_ONE
    };

    /* Smooth 24-bit floating-point directional + hemisphere + specular/rim lighting for HD GL */
    if (hd_3d_shaders_active(r) && (mat->iColorMode == 1 || mat->iColorMode == 2)) {
        float fnx = (float)n.x, fny = (float)n.y, fnz = (float)n.z;
        float flen = sqrtf(fnx * fnx + fny * fny + fnz * fnz);
        if (flen > 1e-4f) {
            float inv = 1.0f / flen;
            fnx *= inv; fny *= inv; fnz *= inv;
        } else {
            fnx = 0.0f; fny = 1.0f; fnz = 0.0f;
        }
        float lx = (float)r->iLightDir.x / 4096.0f;
        float ly = (float)r->iLightDir.y / 4096.0f;
        float lz = (float)r->iLightDir.z / 4096.0f;
        float llen = sqrtf(lx * lx + ly * ly + lz * lz);
        if (llen > 1e-4f) { lx /= llen; ly /= llen; lz /= llen; }
        else              { lx = 0.35f; ly = 0.85f; lz = -0.39f; }

        float l_int = (float)r->iLightIntensity / 4096.0f;
        if (l_int < 0.25f) l_int = 0.25f;
        if (l_int > 1.50f) l_int = 1.50f;

        float ndotl = fnx * lx + fny * ly + fnz * lz;
        /* Rich 24-bit directional contrast + subtle hemisphere lift for sculpted 3D snake & pickups */
        float diff = 0.54f + 0.52f * l_int * ndotl + 0.10f * fny;
        if (diff < 0.22f) diff = 0.22f;
        if (diff > 1.25f) diff = 1.25f;

        /* Blinn-Phong glossy highlight + subtle top/grazing neon rim */
        float vx = 0.16f, vy = 0.72f, vz = -0.68f;
        float hx = lx + vx, hy = ly + vy, hz = lz + vz;
        float hlen = sqrtf(hx * hx + hy * hy + hz * hz);
        if (hlen > 1e-4f) { hx /= hlen; hy /= hlen; hz /= hlen; }
        float ndoth = fnx * hx + fny * hy + fnz * hz;
        if (ndoth < 0.0f) ndoth = 0.0f;
        float spec = powf(ndoth, 8.0f) * 0.54f;
        float rim_f = 1.0f - fabsf(fnz);
        float rim = (rim_f * rim_f) * 0.26f * (fny > -0.2f ? (0.45f + 0.55f * (fny > 0.0f ? fny : 0.0f)) : 0.2f);
        float sheen = spec + rim;
        if (sheen > 0.95f) sheen = 0.95f;

        if (mat->iColorMode == 2) {
            uint32_t c0 = colors[0];
            for (int32_t k = 1; k < nverts; k++) colors[k] = c0;
        }
        uint32_t diff8 = (uint32_t)(int)(diff * (255.0f / 1.35f) + 0.5f);
        if (diff8 > 255u) diff8 = 255u;
        uint32_t spec8 = (uint32_t)(int)(sheen * 255.0f + 0.5f);
        if (spec8 > 255u) spec8 = 255u;
        return (2u << HD_CLIP_MAT_SHIFT) | (diff8 << HD_CLIP_DIFF_SHIFT) | (spec8 << HD_CLIP_SPEC_SHIFT);
    }

    TFixed len = math_fixed_sqrt(vec3_dot(&n, &n));
    if (len != 0) vec3_div_eq(&n, len);

    TFixed half_int = fx_mul(r->iLightIntensity, 0x800);
    TFixed ndotl = fx_mul(n.x, r->iLightDir.x) + fx_mul(n.y, r->iLightDir.y) + fx_mul(n.z, r->iLightDir.z);
    TFixed lum = fx_mul(half_int, ndotl) + 0x800;
    TFixed shade = fx_mul(0x800, lum + 0x1000);
    int32_t level = shade >> 8;
    if (level < 0) level = 0;
    else if (level > 15) level = 15;

    const uint16_t *lut = GUEST_PTR(const uint16_t, r->iFadeBlackLut);
    if (mat->iColorMode == 1) {
        for (int32_t k = 0; k < nverts; k++) {
            uint32_t c = colors[k];
            colors[k] = (uint32_t)lut[(level << 12) | (c & 0xFFFu)] | (c & 0xF000u);
        }
    } else if (mat->iColorMode == 2) {
        uint32_t c = colors[0];
        uint32_t lit = (uint32_t)lut[(level << 12) | (c & 0xFFFu)] | (c & 0xF000u);
        for (int32_t k = 0; k < nverts; k++) colors[k] = lit;
    }
    return 0u;
}

static inline uint32_t *dl_begin_packet(CRenderer3D *r, uint32_t tag, uint32_t dl_bytes) {
    if (!rend_dl_has_space(r, dl_bytes)) return NULL;
    uint32_t pkt_va = r->iDlCursor;
    uint32_t *sort_cur = GUEST_PTR(uint32_t, r->iSortListCursor);
    *sort_cur = pkt_va;
    r->iSortListCursor += 4u;

    uint32_t *pkt = GUEST_PTR(uint32_t, pkt_va);
    pkt[1] = tag;
    r->iDlCursor = pkt_va + 8u;
    return pkt;
}

static inline void dl_emit_vert_ex(CRenderer3D *r, uint32_t *pkt, bool first,
                                   TFixed x, TFixed y, TFixed z, uint32_t color,
                                   uint32_t clip, uint32_t hd_extra) {
    TDlVert *dv = GUEST_PTR(TDlVert, r->iDlCursor);
    dv->x = x;
    dv->y = y;
    dv->z = z;
    bool gpu_fog = hd_gpu_fog_active(r);
    dv->color = gpu_fog ? color : rend_apply_depth_fog(r, color, z);
    dv->clip  = (r->iIs3DMode != 0 && g_cfg.hd_renderer && gl_renderer_is_ready())
                ? hd_pack_clip_flags(r, clip, hd_extra)
                : clip;
    if (first || z < (int32_t)pkt[0]) {
        pkt[0] = (uint32_t)z;
    }
    r->iDlCursor += sizeof(TDlVert);
}

static inline void dl_emit_vert(CRenderer3D *r, uint32_t *pkt, bool first,
                                TFixed x, TFixed y, TFixed z, uint32_t color, uint32_t clip) {
    dl_emit_vert_ex(r, pkt, first, x, y, z, color, clip, 0u);
}

static inline uint32_t line_packet_tag(const CRenderer3D *r, const TRendMaterial *mat, bool aa) {
    if (aa) {
        return r->iField24C ? 0x70000010u : 0x70000011u;
    }
    if (r->iField24C) {
        return (mat->iColorMode == 1) ? 0x7000000Cu : 0x70000009u;
    }
    return (mat->iColorMode == 1) ? 0x70000006u : 0x70000003u;
}

static inline uint32_t poly_packet_tag(const CRenderer3D *r, const TRendMaterial *mat, int32_t sides) {
    if (sides == 3) {
        if (mat->iColorMode == 1) {
            if (r->iField24C) return r->iField224 ? 0x7000000Eu : 0x7000000Du;
            return r->iField224 ? 0x70000008u : 0x70000007u;
        }
        if (r->iField24C) return r->iField224 ? 0x7000000Bu : 0x7000000Au;
        return r->iField224 ? 0x70000005u : 0x70000004u;
    }
    if (sides == 4) {
        if (mat->iColorMode == 1) return r->iField224 ? 0x70000015u : 0x70000013u;
        return r->iField224 ? 0x70000014u : 0x70000012u;
    }
    /* sides == 6 */
    if (mat->iColorMode == 1) return r->iField224 ? 0x70000019u : 0x70000017u;
    return r->iField224 ? 0x70000018u : 0x70000016u;
}

/* ================= sub_1002D514: Non-Indexed DrawPrimitives ================= */

void rend_draw_primitives(CRenderer3D *r, int32_t mode, const TVector4 *verts,
                          int32_t nverts, const TRendMaterial *mat) {
    r->iField24C = 0;
    if (!mat) mat = (const TRendMaterial *)((const uint8_t *)r + 0x1D4);

    if (!r->iVertsTransformed) {
        mesh_transform_vertices(r, verts, nverts);
    }

    const TVector4 *sv = GUEST_PTR(const TVector4, r->iScreenVerts);
    const TVector4 *wv = GUEST_PTR(const TVector4, r->iWorldVerts);
    const uint32_t *codes = GUEST_PTR(const uint32_t, r->iClipCodes);

    switch (mode) {
        case 0x11: {
            /* Points */
            for (int32_t i = 0; i < nverts; i++) {
                if (codes[i] != 0) continue;
                uint32_t *pkt = dl_begin_packet(r, 0x7000000Fu, 8u + (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                TDlVert *dv = GUEST_PTR(TDlVert, r->iDlCursor);
                dv->x = sv[i].x;
                dv->y = sv[i].y;
                dv->z = sv[i].w;
                dv->color = 0x0FFFu;
                if (g_cfg.hd_renderer && gl_renderer_is_ready()) {
                    dv->clip = hd_fog_clip_flags(r, codes[i]);
                }
                pkt[0] = (uint32_t)(sv[i].w - r->iZBias);
                r->iDlCursor += sizeof(TDlVert);
            }
            break;
        }

        case 0x21: {
            /* Disconnected lines */
            uint32_t tag = line_packet_tag(r, mat, false);
            for (int32_t i = 0; i < nverts; i += 2) {
                if (line_is_clipped(r, codes[i], codes[i + 1])) continue;
                uint32_t *pkt = dl_begin_packet(r, tag, 8u + 2u * (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                int32_t cidx0 = (mat->iColorMode == 1) ? i : (i >> 1);
                int32_t cidx1 = (mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                dl_emit_vert(r, pkt, true,  sv[i].x,     sv[i].y,     sv[i].w,     mat_get_color(mat, cidx0), codes[i]);
                dl_emit_vert(r, pkt, false, sv[i + 1].x, sv[i + 1].y, sv[i + 1].w, mat_get_color(mat, cidx1), codes[i + 1]);
                pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
            }
            break;
        }

        case 0x22:
        case 0x122: {
            /* Line strip (normal or AA) */
            uint32_t tag = line_packet_tag(r, mat, mode == 0x122);
            TFixed px = sv[0].x, py = sv[0].y, pz = sv[0].w;
            for (int32_t i = 1; i < nverts; i++) {
                if (line_is_clipped(r, codes[i - 1], codes[i])) {
                    px = sv[i].x; py = sv[i].y; pz = sv[i].w;
                    continue;
                }
                uint32_t *pkt = dl_begin_packet(r, tag, 8u + 2u * (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                int32_t cidx0 = (mat->iColorMode == 1) ? i : (i >> 1);
                int32_t cidx1 = (mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                dl_emit_vert(r, pkt, true,  px,      py,      pz,      mat_get_color(mat, cidx0), codes[i - 1]);
                px = sv[i].x; py = sv[i].y; pz = sv[i].w;
                dl_emit_vert(r, pkt, false, px,      py,      pz,      mat_get_color(mat, cidx1), codes[i]);
                pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
            }
            break;
        }

        case 0x41:
        case 0x61: {
            /* Filled quads / hexagons */
            int32_t sides = (mode == 0x41) ? 4 : 6;
            uint32_t tag = poly_packet_tag(r, mat, sides);
            int32_t face = 0;
            for (int32_t i = 0; i < nverts; i += sides, face++) {
                if (rend_is_poly_clipped_seq(r, &codes[i], sides)) continue;
                if (is_backface_culled(r, &sv[i], &sv[i + 1], &sv[i + 2])) continue;

                uint32_t colors[6] = { 0 };
                if (mat->iColorMode == 1) {
                    for (int32_t k = 0; k < sides; k++) colors[k] = mat_get_color(mat, k);
                } else if (mat->iColorMode == 2) {
                    uint32_t c = mat_get_color(mat, face);
                    for (int32_t k = 0; k < sides; k++) colors[k] = c;
                }

                uint32_t hd_extra = 0u;
                if (r->iSaveWorldVerts) {
                    /* Original quirk: r6 stays at worldVerts[0] across faces in non-indexed 0x41/0x61 */
                    hd_extra = apply_face_lighting(r, mat, &wv[0], &wv[1], &wv[2], colors, sides);
                } else if (hd_3d_shaders_active(r)) {
                    hd_extra = (1u << HD_CLIP_MAT_SHIFT);
                }

                uint32_t *pkt = dl_begin_packet(r, tag, 8u + (uint32_t)sides * (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                for (int32_t k = 0; k < sides; k++) {
                    dl_emit_vert_ex(r, pkt, k == 0, sv[i + k].x, sv[i + k].y, sv[i + k].w,
                                    colors[k], codes[i + k], hd_extra);
                }
                pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
            }
            break;
        }

        case 0x241:
        case 0x261: {
            /* Wireframe quads / hexagons (emitted as individual 0x70000011 edges) */
            int32_t sides = (mode == 0x241) ? 4 : 6;
            int32_t face = 0;
            for (int32_t i = 0; i < nverts; i += sides, face++) {
                if (rend_is_poly_clipped_seq(r, &codes[i], sides)) continue;
                if (is_backface_culled(r, &sv[i], &sv[i + 1], &sv[i + 2])) continue;

                uint32_t colors[6] = { 0 };
                if (mat->iColorMode == 1) {
                    for (int32_t k = 0; k < sides; k++) colors[k] = mat_get_color(mat, k);
                } else if (mat->iColorMode == 2) {
                    uint32_t c = mat_get_color(mat, face);
                    for (int32_t k = 0; k < sides; k++) colors[k] = c;
                }

                uint32_t wire_bytes = (g_cfg.hd_renderer && gl_renderer_is_ready())
                                    ? (8u + 2u * (uint32_t)sizeof(TDlVert))
                                    : (8u + (uint32_t)(sides + 1) * (uint32_t)sizeof(TDlVert));
                for (int32_t k = 0; k < sides; k++) {
                    int32_t nk = (k + 1 >= sides) ? 0 : (k + 1);
                    uint32_t *pkt = dl_begin_packet(r, 0x70000011u, wire_bytes);
                    if (!pkt) return;
                    dl_emit_vert(r, pkt, true, sv[i + k].x, sv[i + k].y, sv[i + k].w, colors[k], codes[i + k]);

                    /* Preserve exact original wireframe second-vertex Z slot indexing quirk in SW mode;
                     * write true Z + HD fog tag in GL HD mode so wireframe intros fog smoothly too. */
                    TDlVert *dv = GUEST_PTR(TDlVert, r->iDlCursor);
                    bool gpu_fog = hd_gpu_fog_active(r);
                    dv->color = gpu_fog ? colors[nk] : rend_apply_depth_fog(r, colors[nk], sv[i + nk].w);
                    dv->x = sv[i + nk].x;
                    dv->y = sv[i + nk].y;
                    if (g_cfg.hd_renderer && gl_renderer_is_ready()) {
                        dv->z = sv[i + nk].w;
                        if (dv->z < (int32_t)pkt[0]) {
                            pkt[0] = (uint32_t)dv->z;
                        }
                        dv->clip = hd_fog_clip_flags(r, codes[i + nk]);
                    } else {
                        TDlVert *zslot = &dv[nk];
                        zslot->z = sv[i + nk].w;
                        if (zslot->z < (int32_t)pkt[0]) {
                            pkt[0] = (uint32_t)zslot->z;
                        }
                        dv->clip = codes[i + nk];
                    }
                    r->iDlCursor += sizeof(TDlVert);
                    pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
                }
            }
            break;
        }

        default:
            break;
    }
}

/* ================= sub_10030620 & sub_10033EC8: Indexed Mesh Draw ================= */

void rend_draw_indexed(CRenderer3D *r, int32_t mode, const TVector4 *verts,
                       int32_t nverts, const uint32_t *indices, int32_t nindices,
                       const TRendMaterial *mat, bool hex_double_inc_quirk) {
    r->iField24C = 0;
    if (!mat) mat = (const TRendMaterial *)((const uint8_t *)r + 0x1D4);

    if (!r->iVertsTransformed) {
        mesh_transform_vertices(r, verts, nverts);
    }

    const TVector4 *sv = GUEST_PTR(const TVector4, r->iScreenVerts);
    const TVector4 *wv = GUEST_PTR(const TVector4, r->iWorldVerts);
    const uint32_t *codes = GUEST_PTR(const uint32_t, r->iClipCodes);

    switch (mode) {
        case 0x21:
        case 0x121: {
            /* Indexed lines (normal or AA) */
            bool aa = (mode == 0x121);
            uint32_t tag = line_packet_tag(r, mat, aa);
            for (int32_t i = 0; i < nindices; i += 2) {
                uint32_t i0 = indices[i], i1 = indices[i + 1];
                if (line_is_clipped(r, codes[i0], codes[i1])) continue;
                uint32_t *pkt = dl_begin_packet(r, tag, 8u + 2u * (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                int32_t cidx0 = (aa || mat->iColorMode == 1) ? i : (i >> 1);
                int32_t cidx1 = (aa || mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                dl_emit_vert(r, pkt, true,  sv[i0].x, sv[i0].y, sv[i0].w, mat_get_color(mat, cidx0), codes[i0]);
                dl_emit_vert(r, pkt, false, sv[i1].x, sv[i1].y, sv[i1].w, mat_get_color(mat, cidx1), codes[i1]);
                pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
            }
            break;
        }

        case 0x22:
        case 0x122: {
            /* Indexed line strip (normal or AA) */
            bool aa = (mode == 0x122);
            uint32_t tag = line_packet_tag(r, mat, aa);
            uint32_t first_idx = indices[0];
            TFixed px = sv[first_idx].x, py = sv[first_idx].y, pz = sv[first_idx].w;
            for (int32_t i = 1; i < nindices; i++) {
                uint32_t i0 = indices[i - 1], i1 = indices[i];
                if (line_is_clipped(r, codes[i0], codes[i1])) {
                    /* Original quirk: reloads prev_xyz from sv[0] on clipped segment */
                    px = sv[0].x; py = sv[0].y; pz = sv[0].w;
                    continue;
                }
                uint32_t *pkt = dl_begin_packet(r, tag, 8u + 2u * (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                int32_t cidx0 = (aa || mat->iColorMode == 1) ? i : (i >> 1);
                int32_t cidx1 = (aa || mat->iColorMode == 1) ? (i + 1) : (i >> 1);
                dl_emit_vert(r, pkt, true,  px,       py,       pz,       mat_get_color(mat, cidx0), codes[i0]);
                px = sv[i1].x; py = sv[i1].y; pz = sv[i1].w;
                dl_emit_vert(r, pkt, false, px,       py,       pz,       mat_get_color(mat, cidx1), codes[i1]);
                pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
            }
            break;
        }

        case 0x31: {
            /* Indexed triangles */
            uint32_t tag = poly_packet_tag(r, mat, 3);
            int32_t face = 0;
            for (int32_t i = 0; i < nindices; i += 3, face++) {
                uint32_t i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
                if (tri_is_clipped(r, codes[i0], codes[i1], codes[i2])) continue;
                if (is_backface_culled(r, &sv[i0], &sv[i1], &sv[i2])) continue;

                uint32_t colors[3] = { 0 };
                if (mat->iColorMode == 1) {
                    colors[0] = mat_get_color(mat, (int32_t)i0);
                    colors[1] = mat_get_color(mat, (int32_t)i1);
                    colors[2] = mat_get_color(mat, (int32_t)i2);
                } else if (mat->iColorMode == 2) {
                    uint32_t c = mat_get_color(mat, face);
                    colors[0] = colors[1] = colors[2] = c;
                }

                uint32_t hd_extra = 0u;
                if (r->iSaveWorldVerts) {
                    hd_extra = apply_face_lighting(r, mat, &wv[i0], &wv[i1], &wv[i2], colors, 3);
                } else if (hd_3d_shaders_active(r)) {
                    hd_extra = (3u << HD_CLIP_MAT_SHIFT);
                }

                uint32_t *pkt = dl_begin_packet(r, tag, 8u + 3u * (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                dl_emit_vert_ex(r, pkt, true,  sv[i0].x, sv[i0].y, sv[i0].w, colors[0], codes[i0], hd_extra);
                dl_emit_vert_ex(r, pkt, false, sv[i1].x, sv[i1].y, sv[i1].w, colors[1], codes[i1], hd_extra);
                dl_emit_vert_ex(r, pkt, false, sv[i2].x, sv[i2].y, sv[i2].w, colors[2], codes[i2], hd_extra);
                pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
            }
            break;
        }

        case 0x41:
        case 0x61: {
            /* Indexed quads / hexagons */
            int32_t sides = (mode == 0x41) ? 4 : 6;
            uint32_t tag = poly_packet_tag(r, mat, sides);
            int32_t face = 0;
            for (int32_t i = 0; i < nindices; i += sides, face++) {
                const uint32_t *fidx = &indices[i];
                if (rend_is_poly_clipped_idx(r, codes, fidx, sides)) continue;
                if (is_backface_culled(r, &sv[fidx[0]], &sv[fidx[1]], &sv[fidx[2]])) continue;

                uint32_t colors[6] = { 0 };
                if (mat->iColorMode == 1) {
                    for (int32_t k = 0; k < sides; k++) colors[k] = mat_get_color(mat, (int32_t)fidx[k]);
                } else if (mat->iColorMode == 2) {
                    int32_t cface = face;
                    if (sides == 6 && hex_double_inc_quirk) face++;
                    uint32_t c = mat_get_color(mat, cface);
                    for (int32_t k = 0; k < sides; k++) colors[k] = c;
                }

                uint32_t hd_extra = 0u;
                if (r->iSaveWorldVerts) {
                    hd_extra = apply_face_lighting(r, mat, &wv[fidx[0]], &wv[fidx[1]], &wv[fidx[2]], colors, sides);
                } else if (hd_3d_shaders_active(r)) {
                    hd_extra = (1u << HD_CLIP_MAT_SHIFT);
                }

                uint32_t *pkt = dl_begin_packet(r, tag, 8u + (uint32_t)sides * (uint32_t)sizeof(TDlVert));
                if (!pkt) break;
                for (int32_t k = 0; k < sides; k++) {
                    uint32_t vi = fidx[k];
                    dl_emit_vert_ex(r, pkt, k == 0, sv[vi].x, sv[vi].y, sv[vi].w, colors[k], codes[vi], hd_extra);
                }
                pkt[0] = (uint32_t)((int32_t)pkt[0] - r->iZBias);
            }
            break;
        }

        default:
            break;
    }
}

/* ================= sub_10033EC8: DrawMeshDesc ================= */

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
    rend_draw_indexed(r, desc->iMode, verts, desc->iNumVerts, indices, desc->iNumIndices, mat, false);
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
